# The robot relays the camera image

The camera image (#252) was loaded by the browser straight from the camera, and the robot carried nothing. Two things did not work that way: away from home through Remote access, the phone can't reach a camera on the home network; and cameras that need a login could not be used, since most browsers refuse images with `user:password@` in their address and anyone opening the robot's page could read it. The first plan for Remote access (#271) was a Tailscale subnet route to the camera: the owner approves a route in his admin console, and the camera's address is still handed to the browser with its login.

We decided the **robot relays the camera image** (the Camera relay). The page loads `/api/camera/stream`, a relative address that works at home and through Remote access alike. The robot connects to the camera on the home network, with the saved login (HTTP Basic auth) if there is one, and passes the camera's answer on as it comes: the MJPEG stream as is, or one JPEG per request for a snapshot camera. The login is set in Settings with the PIN, kept on the robot and never sent back to a browser. This amends #252's "the browser loads the image straight from the camera; the robot carries nothing" and replaces the subnet route.

## Consequences

- The robot connects to the camera only while a page shows the image, on the home network, and closes the connection as soon as the page goes away. That is not an outbound connection to the internet: [ADR 0009](0009-support-flows-end-in-github-issues.md), [0012](0012-the-browser-fetches-updates-for-the-robot.md), [0013](0013-the-robot-clock-comes-from-the-browser-and-home-assistant.md) and [0015](0015-the-robot-connects-to-the-owners-remote-access-provider.md) still hold. Nothing is recorded; no image is kept beyond a small buffer per viewer.
- Boards with PSRAM only, as for Remote access: each relayed image has its own task and a 32 KB buffer in PSRAM, and at most two images are relayed at once (a third gets `503 camera_busy`). On boards without PSRAM the page loads the image straight from the camera, as before, and a login can't be saved.
- `http://` cameras only: the relay speaks no TLS. An `https://` camera keeps the direct mode.
- The owner can turn the relay off for an `http://` camera (the phone then loads it directly, at home only); a login always relays.
- The camera's login is personal data like the MQTT password: never returned by `GET /api/camera` (only `credentials: true/false`), never logged, never in the Diagnostic report; the user name is redacted in the redacted report.
- Every relayed byte goes through the robot's Wi-Fi twice, and through Remote access's tunnel when away: a snapshot camera, or a small MJPEG resolution, suits it best.
- Tailscale's subnet route is not used; the Remote access provider interface keeps its `routes` flag for later.

## Amendment: RTSP cameras, repackaged but never converted

Most brand cameras only speak RTSP, which no browser plays. Until now their owners needed go2rtc on a computer that stays on. The robot can't convert video, but it doesn't have to: browsers play H.264 when it comes as fragmented MP4 through Media Source Extensions (on iPhones, ManagedMediaSource, iOS 17.1 and later), on a plain `http://` page too. So the relay is a **transparent bridge**: it takes the camera's H.264 out of its RTP packets and puts the same bytes in MP4 fragments, one per picture. RTSP cameras that send JPEG come out as an MJPEG stream.

- **Always through the robot**, on an ESP32-S3 with PSRAM only: there is no direct mode to fall back on. The other builds leave the code out: the ESP32-C3 cannot have PSRAM, and the classic ESP32 has almost no flash left while its boards hardly ever have PSRAM (`rtspAvailable` in the API).
- **No H.265.** Chrome on a plain `http://` page and most others don't play it, and the robot can't convert it. The page says to choose H.264 or the camera's second stream. go2rtc stays the answer for H.265 cameras and boards without PSRAM.
- **TCP first, then UDP**, when the camera refuses TCP or sends nothing over it. Only packets from the camera's address are taken over UDP. No RTSP over TLS and no RTSP over HTTP.
- **Whole pictures or nothing.** After a lost packet, or when the phone falls behind, the image skips to the camera's next key picture. Memory is fixed: per phone, 512 KB for one picture, 768 KB towards the phone and 72 KB from the camera, plus 100 KB over UDP, all in PSRAM. A larger picture is left out.
- **One continuous MP4 timeline**, made from the RTP timestamps: browsers drop everything up to the next key picture when one doesn't start where the last one ended, and real cameras are irregular.
- **The login waits to be asked for.** Over HTTP and RTSP alike, the first request carries none; the robot then answers with Digest (MD5) if the camera offers it, else Basic. Before, HTTP cameras always got a Basic login, readable on the network even when they could do better. A camera that refuses without saying how gets Basic, as before.
- **Pure logic, tested on the host.** Everything but the sockets is in `lib/camera`, tested against RFC examples, synthetic habits of common cameras and hostile input. The sockets are plain BSD ones, so `tools/rtsp_bridge.cpp` runs the same code on a computer.
- **Experimental.** The project has no RTSP camera: it was only tried against test servers. So each stage leaves one line in the log (what the camera answered, transport, codec, size, losses), written by the robot and never quoting the camera, whose answers can repeat its address or the login. Owners are asked to send their Diagnostic report with the camera's brand and model.
- The web server only looks at the relay's buffer on the phone's acknowledgements and every half second. Between small H.264 pictures nothing is left to acknowledge, so the relay raises that half-second event early, holding lwIP's lock.
- **A refused login is not sent again** until the owner saves the camera, or for 30 minutes: pages try again by themselves, and cameras lock an account after a few wrong logins.
- It adds about 60 KB of flash on the ESP32-S3.

## Amendment: the Camera search

When the owner asks, the robot also searches the home network for ONVIF cameras and reads the streams of the one they pick (the Camera search), to fill in the Camera address. It does so only on its own Wi-Fi subnet, never through Remote access, one search at a time, with a login used for that request only and saved only with the Camera address, and never sent in clear (WS-UsernameToken or Digest): any device can claim to be a camera. An address the camera gives is only used on the camera that gave it. Experimental, like RTSP: tested with simulated cameras only.
