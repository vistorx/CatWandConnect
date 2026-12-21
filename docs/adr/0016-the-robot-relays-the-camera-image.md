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
