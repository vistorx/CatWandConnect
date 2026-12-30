#include "onvif/client.h"

#include <camera/http_auth.h>

#include <algorithm>
#include <cstdio>

#include "onvif/address.h"
#include "onvif/xml.h"

namespace onvif {

namespace {

// Used for the login when nobody knows the time: 2026-01-01. Many cameras
// don't compare it with their own.
constexpr int64_t kSomeTime = 1767225600;
// Lines the picture needs to be readable on a phone: 360, or the 352 some
// cameras round it to.
constexpr int kEnoughLines = 350;
constexpr size_t kCodecsPerLogLine = 4;

const char* failureText(Failure failure) {
  switch (failure) {
    case Failure::NoConnection: return "no connection";
    case Failure::NoAnswer: return "no answer";
    case Failure::NotHttp: return "not http";
    case Failure::OutOfTime: return "out of time";
    case Failure::None: break;
  }
  return "";
}

bool isSoap(std::string_view xml) {
  XmlReader reader(xml);
  return reader.next() == XmlReader::Event::Open && reader.name() == "Envelope";
}

struct Answer {
  Failure failure = Failure::None;
  int status = 0;
  std::string fault;       // its code, "" for none
  bool soap = false;
  bool httpLogin = false;  // HTTP authentication was sent
  bool wantsHttpLogin = false;  // it asked for one, which could not be given
  std::string date;
  std::string_view body;

  bool ok() const { return failure == Failure::None && status >= 200 && status < 300 && soap && fault.empty(); }
  bool refused() const { return failure == Failure::None && (status == 401 || status == 403 || authFault(fault)); }

  // What the log says of it.
  std::string text() const {
    if (failure != Failure::None) return failureText(failure);
    std::string out = "http " + std::to_string(status);
    if (!fault.empty()) out += " " + fault;
    else if (!soap && status >= 200 && status < 300) out += " not soap";
    if (httpLogin) out += ", with http login";
    if (wantsHttpLogin) out += ", wants an http login";
    return out;
  }
};

class Conversation {
 public:
  Conversation(const camera::Target& service, const Login& login, const Tools& tools) : service_(service), login_(login), tools_(tools) {}

  ReadError run(std::vector<Stream>& streams) {
    ReadError error = readClock();
    if (error == ReadError::None) error = findMedia();
    if (error == ReadError::None) error = readProfiles();
    if (error == ReadError::None) error = readAddresses(streams);
    return error;
  }

 private:
  struct Item {
    Profile profile;
    bool media2;
  };

  void log(const std::string& line) { tools_.log(line); }

  Answer call(const camera::Target& target, const std::string& body, bool withLogin) {
    Answer answer;
    if (tools_.outOfTime()) {
      answer.failure = Failure::OutOfTime;
      return answer;
    }
    const std::string header = withLogin && !login_.user.empty() ? security() : "";
    const std::string soap = envelope(header, body);
    HttpResponse response;
    answer.failure = tools_.transport.exchange(target, postText(target, soap, ""), false, response);
    if (answer.failure == Failure::None && response.status == 401 && !response.challenge.empty() && !login_.user.empty()) {
      // The hook for HTTP Digest: see Tools::authorize.
      std::string authorization = tools_.authorize ? tools_.authorize(response.challenge, "POST", target.path, login_) : "";
      if (authorization.empty()) {
        answer.wantsHttpLogin = true;
      } else {
        answer.httpLogin = true;
        answer.failure = tools_.transport.exchange(target, postText(target, soap, authorization), false, response);
      }
    }
    if (answer.failure != Failure::None) return answer;
    answer.status = response.status;
    answer.date = response.date;
    answer.body = response.body;
    answer.soap = isSoap(response.body);
    if (answer.soap) answer.fault = faultCode(response.body);
    return answer;
  }

  std::string security() {
    std::string nonce;
    for (int word = 0; word < 4; ++word) {
      uint32_t value = tools_.random();
      for (int shift = 0; shift < 32; shift += 8) nonce += static_cast<char>(value >> shift & 255);
    }
    return securityHeader(login_.user, login_.password, nonce, createdAt(time_ + (tools_.nowMs() - timeAtMs_) / 1000));
  }

  // The login's time must be the camera's: its clock is asked first, which
  // needs no login.
  ReadError readClock() {
    Answer answer = call(service_, dateTimeBody(), false);
    timeAtMs_ = tools_.nowMs();
    std::string source = ", no time";
    if (answer.ok()) {
      CameraClock clock = parseClock(answer.body);
      time_ = clock.utc != 0 ? clock.utc : clock.local;
      if (clock.utc == 0 && clock.local != 0) source = ", local time only";
      else if (clock.utc != 0) source = "";
    }
    if (time_ == 0 && (time_ = parseHttpDate(answer.date)) != 0) source = ", time from http";
    if (time_ != 0) {
      char offset[48];
      if (tools_.robotClock != 0) snprintf(offset, sizeof offset, ", camera %+lld s", static_cast<long long>(time_ - tools_.robotClock));
      else snprintf(offset, sizeof offset, ", robot clock not set");
      source += offset;
    } else if ((time_ = tools_.robotClock) != 0) {
      source = ", time from the robot";
    } else {
      time_ = kSomeTime;
    }
    log("clock: " + answer.text() + (answer.failure == Failure::None ? source : ""));
    if (answer.failure == Failure::NoConnection) return ReadError::Unreachable;
    if (answer.httpLogin && answer.refused()) return ReadError::Auth;
    return ReadError::None;
  }

  ReadError findMedia() {
    media_ = media2_ = service_;
    Services found;
    bool soap = false, answered = false;
    for (const bool capabilities : {false, true}) {
      Answer answer = call(service_, capabilities ? capabilitiesBody() : servicesBody(), true);
      std::string line = (capabilities ? "capabilities: " : "services: ") + answer.text();
      soap = soap || answer.soap;
      answered = answered || answer.failure == Failure::None;
      if (answer.ok()) {
        found = parseServices(answer.body);
        line += found.media.empty() ? ", no media" : ", media" + place(found.media);
        if (!found.media2.empty()) line += ", media2" + place(found.media2);
      }
      log(line);
      if (answer.refused()) return ReadError::Auth;
      if (!found.media.empty() || !found.media2.empty()) break;
    }
    if (!answered) return ReadError::Unreachable;
    if (!soap) return ReadError::BadAnswer;
    hasMedia2_ = setTarget(found.media2, media2_);
    // Without any address, the device service often answers for media too.
    hasMedia_ = setTarget(found.media, media_) || !hasMedia2_;
    return ReadError::None;
  }

  // " on another port": the only thing the log says of an address.
  static std::string place(const std::string& address) {
    Uri uri;
    if (!splitUri(address, uri)) return " (unreadable address)";
    if (uri.scheme != "http") return " (https only)";
    return uri.port != 0 && uri.port != 80 ? " on other port" : "";
  }

  bool setTarget(const std::string& address, camera::Target& target) const {
    Uri uri;
    if (address.empty()) return false;
    if (!splitUri(address, uri) || uri.scheme != "http") return true;  // the device service is tried
    target.host = service_.host;  // whatever host the camera says
    target.port = uri.port != 0 ? uri.port : 80;
    target.path = uri.path;
    return true;
  }

  Answer askProfiles(camera::Target& target, bool media2) {
    Answer answer = call(target, profilesBody(media2), true);
    if (answer.failure == Failure::NoConnection && target.port != service_.port) {
      target.port = service_.port;  // a camera set up behind another address
      answer = call(target, profilesBody(media2), true);
    }
    return answer;
  }

  void logProfiles(const char* step, const Answer& answer, const std::vector<Profile>& profiles) {
    std::string line = std::string(step) + ": " + answer.text();
    if (answer.ok()) line += ", " + std::to_string(profiles.size());
    for (size_t i = 0; i < profiles.size(); ++i) {
      const Profile& p = profiles[i];
      line += i % kCodecsPerLogLine == 0 ? ": " : ", ";
      line += std::string(codecName(p.codec)) + " " + std::to_string(p.width) + "x" + std::to_string(p.height) + "@" + std::to_string(p.fps);
      if (i % kCodecsPerLogLine == kCodecsPerLogLine - 1 && i + 1 < profiles.size()) {
        log(line);
        line = std::string(step) + ", next";
      }
    }
    log(line);
  }

  ReadError readProfiles() {
    Answer first;
    if (hasMedia_) {
      first = askProfiles(media_, false);
      std::vector<Profile> profiles;
      if (first.ok()) profiles = parseProfiles(first.body);
      logProfiles("profiles", first, profiles);
      if (first.refused()) return ReadError::Auth;
      for (const Profile& p : profiles) items_.push_back({p, false});
    }
    if (hasMedia2_) {
      Answer second = askProfiles(media2_, true);
      std::vector<Profile> profiles;
      if (second.ok()) profiles = parseProfiles(second.body);
      logProfiles("profiles2", second, profiles);
      if (second.refused() && items_.empty()) return ReadError::Auth;
      if (!hasMedia_) first = second;
      // The first service can't name H.265: the second one is right.
      for (const Profile& p : profiles) {
        auto known = std::find_if(items_.begin(), items_.end(), [&](const Item& item) { return item.profile.token == p.token; });
        if (known == items_.end()) {
          if (items_.size() < kMaxProfiles) items_.push_back({p, true});
        } else if (p.codec != Codec::Unknown) {
          known->profile.codec = p.codec;
        }
      }
      if (second.ok()) first = second;
    }
    if (!items_.empty()) return ReadError::None;
    if (first.ok()) return ReadError::NoStream;
    return first.failure == Failure::None ? ReadError::BadAnswer : ReadError::Unreachable;
  }

  ReadError readAddresses(std::vector<Stream>& streams) {
    for (const Item& item : items_) {
      Stream stream;
      stream.name = item.profile.name;
      stream.codec = item.profile.codec;
      stream.width = item.profile.width;
      stream.height = item.profile.height;
      stream.fps = item.profile.fps;
      streams.push_back(stream);
    }
    int playable = 0, addresses = 0, snapshots = 0, open = 0, dropped = 0;
    std::string problem;
    bool refused = false, late = false;
    // The streams first: if the time runs out, they matter most.
    for (const bool snapshot : {false, true}) {
      for (size_t i = 0; i < items_.size() && !refused && !late; ++i) {
        Stream& stream = streams[i];
        if (!snapshot && !stream.playable()) continue;
        playable += !snapshot;
        const bool media2 = items_[i].media2;
        const std::string& token = items_[i].profile.token;
        Answer answer = call(media2 ? media2_ : media_, snapshot ? snapshotUriBody(token, media2) : streamUriBody(token, media2), true);
        late = answer.failure == Failure::OutOfTime;
        refused = answer.refused();
        if (!answer.ok()) {
          problem = answer.text();
          continue;
        }
        std::string address;
        switch (cameraUri(parseUri(answer.body), snapshot ? "http" : "rtsp", service_.host, address)) {
          case UriCheck::Ok:
            (snapshot ? stream.snapshot : stream.address) = address;
            ++(snapshot ? snapshots : addresses);
            break;
          case UriCheck::LoginInside:
            stream.loginInside = true;
            ++dropped;
            break;
          case UriCheck::Invalid:
            ++dropped;
            break;
        }
      }
    }
    for (size_t i = 0; i < streams.size() && !late; ++i) {
      if (streams[i].snapshot.empty()) continue;
      auto same = std::find_if(streams.begin(), streams.begin() + i, [&](const Stream& s) { return s.snapshot == streams[i].snapshot; });
      if (same != streams.begin() + i) streams[i].snapshotLogin = same->snapshotLogin;
      else if (tools_.outOfTime()) late = true;
      else streams[i].snapshotLogin = !snapshotOpen(streams[i].snapshot);
      open += !streams[i].snapshotLogin;
    }
    std::string line = "addresses: " + std::to_string(addresses) + " of " + std::to_string(playable) + " streams, " + std::to_string(snapshots) +
                       " snapshots, " + std::to_string(open) + " without login";
    if (dropped > 0) line += ", " + std::to_string(dropped) + " unusable";
    if (!problem.empty()) line += "; last problem: " + problem;
    else if (late) line += "; out of time";
    log(line);
    if (refused && addresses + snapshots == 0) return ReadError::Auth;
    recommend(streams);
    return ReadError::None;
  }

  // Whether the snapshot shows without a login.
  bool snapshotOpen(const std::string& address) {
    camera::Target target;
    HttpResponse response;
    if (!camera::parseTarget(address, target) || tools_.transport.exchange(target, getText(target), true, response) != Failure::None) return false;
    return response.status == 200 && response.contentType.compare(0, 6, "image/") == 0;
  }

  const camera::Target service_;
  const Login& login_;
  const Tools& tools_;
  int64_t time_ = 0;  // the camera's, at timeAtMs_
  uint32_t timeAtMs_ = 0;
  camera::Target media_, media2_;
  bool hasMedia_ = false, hasMedia2_ = false;
  std::vector<Item> items_;
};

}  // namespace

const char* readErrorName(ReadError error) {
  switch (error) {
    case ReadError::Unreachable: return "camera_unreachable";
    case ReadError::BadAnswer: return "camera_bad_response";
    case ReadError::Auth: return "camera_auth";
    case ReadError::NoStream: return "camera_no_stream";
    case ReadError::None: break;
  }
  return "";
}

ReadError readCamera(const camera::Target& service, const Login& login, const Tools& tools, std::vector<Stream>& streams) {
  return Conversation(service, login, tools).run(streams);
}

Authorizer httpAuthorizer(std::function<uint32_t()> random) {
  return [random](const std::string& challenge, const std::string& method, const std::string& path, const Login& login) {
    camera::Authenticator auth(login.user, login.password);
    if (!auth.challenged({challenge}) || auth.scheme() != camera::Authenticator::Scheme::Digest) return std::string();
    char cnonce[17];
    snprintf(cnonce, sizeof cnonce, "%08x%08x", unsigned(random()), unsigned(random()));
    // The whole header line: only its value is wanted here.
    const std::string line = auth.header(method, path, cnonce);
    const size_t start = line.find(": ");
    const size_t end = line.find("\r\n");
    if (start == std::string::npos || end == std::string::npos) return std::string();
    return line.substr(start + 2, end - start - 2);
  };
}

bool answersOnvif(const camera::Target& service, Transport& transport) {
  HttpResponse response;
  if (transport.exchange(service, postText(service, envelope("", dateTimeBody()), ""), false, response) != Failure::None) return false;
  return isSoap(response.body) || (response.status == 401 && response.contentType.find("soap") != std::string::npos);
}

void recommend(std::vector<Stream>& streams) {
  for (const Codec codec : {Codec::H264, Codec::Jpeg}) {
    Stream* best = nullptr;
    auto lines = [](const Stream& s) { return std::min(s.width, s.height); };
    for (Stream& s : streams) {
      if (s.codec != codec || s.address.empty()) continue;
      const bool enough = lines(s) >= kEnoughLines;
      if (!best || (enough && lines(*best) < kEnoughLines) || (enough && lines(s) < lines(*best)) ||
          (!enough && lines(*best) < kEnoughLines && lines(s) > lines(*best))) {
        best = &s;
      }
    }
    if (best) {
      best->recommended = true;
      return;
    }
  }
}

}  // namespace onvif
