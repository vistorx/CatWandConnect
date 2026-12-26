#include "camera/fmp4.h"

#include <algorithm>
#include <cstdlib>

namespace camera {

namespace {

void put(std::string& out, uint64_t value, int bytes) {
  for (int shift = 8 * (bytes - 1); shift >= 0; shift -= 8) out += static_cast<char>(value >> shift);
}

std::string box(const char* type, const std::string& body) {
  std::string out;
  put(out, body.size() + 8, 4);
  return out + std::string(type, 4) + body;
}

std::string fullBox(const char* type, uint8_t version, uint32_t flags, const std::string& body) {
  std::string head;
  put(head, static_cast<uint32_t>(version) << 24 | flags, 4);
  return box(type, head + body);
}

void putMatrix(std::string& out) {
  for (uint32_t value : {0x10000u, 0u, 0u, 0u, 0x10000u, 0u, 0u, 0u, 0x40000000u}) put(out, value, 4);
}

std::string avcC(const ParameterSets& sets) {
  const SpsInfo& info = sets.info();
  std::string out;
  put(out, 1, 1);
  put(out, info.profile, 1);
  put(out, info.constraints, 1);
  put(out, info.level, 1);
  put(out, 0xff, 1);  // 4-byte lengths
  put(out, 0xe1, 1);  // one SPS
  put(out, sets.sps().size(), 2);
  out += sets.sps();
  put(out, sets.pps().size(), 1);
  for (const std::string& pps : sets.pps()) {
    put(out, pps.size(), 2);
    out += pps;
  }
  if (info.profile == 100 || info.profile == 110 || info.profile == 122 || info.profile == 144 ||
      info.profile == 244) {
    put(out, 0xfc | info.chromaFormat, 1);
    put(out, 0xf8 | (info.bitDepthLuma - 8), 1);
    put(out, 0xf8 | (info.bitDepthChroma - 8), 1);
    put(out, 0, 1);
  }
  return box("avcC", out);
}

std::string sampleEntry(const ParameterSets& sets) {
  std::string out(6, '\0');
  put(out, 1, 2);  // data reference
  out += std::string(16, '\0');
  put(out, static_cast<uint32_t>(sets.info().width), 2);
  put(out, static_cast<uint32_t>(sets.info().height), 2);
  put(out, 0x480000, 4);
  put(out, 0x480000, 4);
  put(out, 0, 4);
  put(out, 1, 2);
  out += std::string(32, '\0');  // compressor name
  put(out, 0x18, 2);
  put(out, 0xffff, 2);
  return box("avc1", out + avcC(sets));
}

}  // namespace

Timeline::Slot Timeline::next(uint32_t timestamp) {
  Slot slot;
  bool leap = false;  // maybe the first picture sent ahead of others shown before it
  if (!started_) {
    started_ = true;
  } else {
    const int64_t step = static_cast<int32_t>(timestamp - last_);
    shown_ += step;
    leap = step > interval_ * 3 / 2;
    if (step < 0 && step > -clock_) {
      if (!reordered_) interval_ = std::min(interval_, -step);
      reordered_ = true;
    }
    if (step != 0 && std::llabs(step) < clock_) {
      if (reordered_) interval_ = std::min<int64_t>(interval_, std::llabs(step));
      else if (!measured_) interval_ = step;
      else interval_ += (step - interval_) / 8;
      measured_ = true;
    }
    interval_ = std::max(interval_, clock_ / 240);
    // Pictures are missing, or the camera set its clock: go on from here.
    const int64_t reference = reordered_ ? std::max(shown_, latest_) : shown_;
    if (std::llabs(reference - decode_) > 3 * interval_ + clock_ / 10 + (reordered_ ? clock_ / 2 : 0)) {
      shown_ = latest_ = decode_;
    }
  }
  last_ = timestamp;
  latest_ = std::max(latest_, shown_);
  slot.decode = static_cast<uint64_t>(decode_);
  int64_t duration;
  if (reordered_) {
    // In decoding order the timestamps go back and forth: a steady pace,
    // gently kept near the latest one shown.
    slot.offset = static_cast<int32_t>(shown_ - decode_);
    duration = interval_ + std::clamp((latest_ - decode_) / 16, -interval_ / 4, interval_ / 4);
  } else {
    latest_ = shown_;
    if (leap) slot.offset = static_cast<int32_t>(shown_ - decode_);
    duration = std::clamp(interval_ + shown_ - decode_, interval_ / 2, interval_ + clock_ / 2);
  }
  slot.duration = static_cast<uint32_t>(std::max<int64_t>(duration, 1));
  decode_ += slot.duration;
  return slot;
}

std::string Fmp4Muxer::header(const ParameterSets& sets) const {
  const uint32_t width = static_cast<uint32_t>(sets.info().width), height = static_cast<uint32_t>(sets.info().height);

  std::string mvhd(8, '\0');
  put(mvhd, clockRate_, 4);
  put(mvhd, 0, 4);
  put(mvhd, 0x10000, 4);
  put(mvhd, 0x100, 2);
  mvhd += std::string(10, '\0');
  putMatrix(mvhd);
  mvhd += std::string(24, '\0');
  put(mvhd, 2, 4);

  std::string tkhd(8, '\0');
  put(tkhd, 1, 4);  // track 1
  tkhd += std::string(24, '\0');
  putMatrix(tkhd);
  put(tkhd, width << 16, 4);
  put(tkhd, height << 16, 4);

  std::string mdhd(8, '\0');
  put(mdhd, clockRate_, 4);
  put(mdhd, 0, 4);
  put(mdhd, 0x55c4, 2);  // no language
  put(mdhd, 0, 2);

  std::string hdlr(4, '\0');
  hdlr += "vide";
  hdlr += std::string(12, '\0');
  hdlr += std::string("video", 6);

  std::string dref;
  put(dref, 1, 4);
  dref += fullBox("url ", 0, 1, "");

  std::string stsd;
  put(stsd, 1, 4);
  stsd += sampleEntry(sets);

  const std::string none(4, '\0');
  const std::string stbl = box("stbl", fullBox("stsd", 0, 0, stsd) + fullBox("stts", 0, 0, none) +
                                           fullBox("stsc", 0, 0, none) + fullBox("stsz", 0, 0, none + none) +
                                           fullBox("stco", 0, 0, none));
  const std::string minf = box("minf", fullBox("vmhd", 0, 1, none + none) +
                                           box("dinf", fullBox("dref", 0, 0, dref)) + stbl);
  const std::string mdia = box("mdia", fullBox("mdhd", 0, 0, mdhd) + fullBox("hdlr", 0, 0, hdlr) + minf);

  std::string trex;
  put(trex, 1, 4);
  put(trex, 1, 4);
  trex += std::string(12, '\0');

  std::string brands = "iso5";
  put(brands, 512, 4);
  brands += "iso5iso6mp41";
  return box("ftyp", brands) + box("moov", fullBox("mvhd", 0, 0, mvhd) +
                                               box("trak", fullBox("tkhd", 0, 3, tkhd) + mdia) +
                                               box("mvex", fullBox("trex", 0, 0, trex)));
}

std::string Fmp4Muxer::fragment(size_t size, bool key, uint32_t timestamp) {
  const Timeline::Slot slot = timeline_.next(timestamp);
  std::string mfhd;
  put(mfhd, ++sequence_, 4);
  std::string tfhd;
  put(tfhd, 1, 4);
  std::string tfdt;
  put(tfdt, slot.decode, 8);
  std::string trun;
  put(trun, 1, 4);
  // From the start of moof to the picture: moof 8, mfhd 16, traf 8, tfhd 16,
  // tfdt 20, trun 36, then mdat's own 8.
  put(trun, 8 + 16 + 8 + 16 + 20 + 36 + 8, 4);
  put(trun, slot.duration, 4);
  put(trun, size, 4);
  put(trun, key ? 0x02000000 : 0x01010000, 4);
  put(trun, static_cast<uint32_t>(slot.offset), 4);
  // tfhd: offsets count from moof. trun: data offset, then duration, size, flags and offset per picture.
  std::string out = box("moof", fullBox("mfhd", 0, 0, mfhd) +
                                    box("traf", fullBox("tfhd", 0, 0x020000, tfhd) + fullBox("tfdt", 1, 0, tfdt) +
                                                    fullBox("trun", 1, 0x000f01, trun)));
  put(out, size + 8, 4);
  return out + "mdat";
}

}  // namespace camera
