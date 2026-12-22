# The robot connects to the owner's remote access provider, only when he turns it on

Owners want to open the robot's page away from home (#251). The robot only answers on the home network, and it makes no outbound connection ([ADR 0009](0009-support-flows-end-in-github-issues.md), [ADR 0012](0012-the-browser-fetches-updates-for-the-robot.md), [ADR 0013](0013-the-robot-clock-comes-from-the-browser-and-home-assistant.md)). Opening a port on the router would put the robot's unauthenticated page on the internet. A cloud relay run by the project would be a service between owners and their robot, with accounts and secrets to keep.

We decided the robot may make **outbound connections to the owner's own Remote access provider**, and only once he has turned Remote access on (Settings → Network, behind the settings PIN) with a key from his account. The first provider is Tailscale: the robot runs a Tailscale client ([microlink](https://github.com/CamM2325/microlink), MIT) and joins the owner's tailnet as its own device, reachable at its `100.x` address by his devices and no one else. Remote access is off by default. Turning it off disconnects the robot, erases its device keys and forgets the auth key. Everything else stays as ADRs 0009, 0012 and 0013 say: no telemetry, no update check by the robot, no NTP.

The Remote access module has a provider interface (start, stop, forget, status with address and key expiry, routes supported), so other providers can be added later, each with its own ticket. Its logic (setting, states, retries) is a pure library tested on the host; the provider client is ESP32 glue.

## Consequences

- When it is on, the robot connects to Tailscale's coordination server (`controlplane.tailscale.com`) and DERP relays over TLS, and to the owner's devices over WireGuard (UDP). That is the only outbound traffic, and only the owner's choice starts it.
- The auth key is stored in the robot's flash (NVS, like the Wi-Fi password), never returned by the API, never logged and never in the Diagnostic report. The tailnet address and `*.ts.net` names are redacted in the redacted report.
- A firmware update started from a page opened over remote access needs a second confirmation: nobody may be near the robot to power it back if it goes wrong. The robot refuses the upload (`428 remote_confirm_required`) without it.
- microlink is built against the Arduino core's precompiled ESP-IDF, as a PlatformIO library with its build options in a header (`firmware/lib/microlink/`), not with an ESP-IDF build. It adds about 270 KB of flash on every chip; the classic ESP32 app uses 79 % of its 1.9 MB slot (the ESP32-C3, 84 %). When off it takes no heap; when on, its map and HTTP/2 buffers take 64 KB each, sized for a small tailnet on boards without PSRAM.
- The setup wizard (#270) and other providers (NetBird, #266) come later. The camera through remote access was planned as a subnet route (#271); the robot relays the camera image instead ([ADR 0016](0016-the-robot-relays-the-camera-image.md)).

## Amendment: boards with PSRAM only (#284)

On the owner's classic ESP32 (no PSRAM), microlink and the robot firmware don't fit in RAM together: free heap falls from about 110 KB to about 20 KB once the client's tasks start, registration fails on a 16 KB buffer, and the robot restarts in a loop (the Diagnostic report and firmware updates fail first). Cutting buffers and stacks got registration through, but the map fetch and the relay's TLS session still did not fit (#285). So Remote access runs only on boards with PSRAM: the Tailscale provider reports itself unavailable when the chip has none (`unsupported`), and a robot that had it on stays off. microlink's large buffers and its peer tables (32 devices) then live in PSRAM. The recommended board is an ESP32-S3 with 8 MB of octal PSRAM (N16R8 / N8R8); the ESP32-S3 build enables octal PSRAM.

## Amendment: NetBird, the second provider (#266)

The owner picks one Remote access provider at a time: Tailscale or NetBird, NetBird cloud or his own NetBird server (he types its management URL). The robot runs a NetBird client, [netbird_lite](https://github.com/insight-it-gmbh/netbird-esp32) 0.3.0 (Apache-2.0), vendored in `firmware/lib/netbird_lite/` like microlink: unchanged upstream files, its Kconfig values in a header, built against the Arduino core's precompiled ESP-IDF. Both clients carry a copy of wireguard-lwip; netbird_lite's is renamed by a force-included header so both link into one firmware. The same rules hold: off by default, only the owner's choice starts any connection, boards with PSRAM only, the setup key stored like the auth key and never returned, logged or reported.

Consequences:

- When NetBird is on, the robot connects to the NetBird management server (`api.netbird.io` for NetBird cloud, or the owner's), the signal server and the relay it announces (NetBird cloud's `*.relay.netbird.io`, or the owner's), all over TLS, and carries WireGuard inside the relay connection. netbird_lite makes no direct peer-to-peer connection: every packet goes through the relay.
- TLS and WireGuard's handshakes need the real time, and the robot has no clock of its own (ADR 0013). While NetBird is on and the system time is not set, netbird_lite asks an NTP server (`pool.ntp.org`). That is part of the provider's traffic the owner turned on; the Robot clock still only comes from the browser and Home Assistant, and nothing else uses NTP.
- netbird_lite has no routes; the camera doesn't need any, since the robot relays its image with every provider ([ADR 0016](0016-the-robot-relays-the-camera-image.md)). It keeps 8 devices of the network (its maximum), IPv4 only, setup keys only. Requests from the robot's NetBird network count as over remote access (the firmware update's second confirmation), also when a self-hosted server uses another range than `100.64.0.0/10`.
- netbird_lite starts once per boot: after it stops, its network interface stays and it can't start again. A new NetBird key, or a switch to Tailscale, after it ran in this boot reports `restart_required` and the robot restarts by itself to apply it.
- It adds about 90 KB of flash on the chips that can have PSRAM: the classic ESP32 app uses 86 % of its 1.9 MB slot, the ESP32-S3 83 %. The ESP32-C3 can't have PSRAM, so its firmware leaves the NetBird client out (86 %). The redacted Diagnostic report hides the robot's NetBird address and says only "self-hosted" for an owner's management server.

## Amendment: the owner's own Headscale server

Tailscale's client can log in to another coordination server, and owners who run [Headscale](https://headscale.net/) want theirs. It is the Tailscale provider with an optional server address, not a third provider: same client, same relays and direct paths, another server and its pre-auth keys.

- **HTTPS only, with a certificate from a public authority**, on any port. Before the first login of each start, the robot reads the server's public key from `https://<server>/key`; that key is what the encrypted login then authenticates the server with. Over plain HTTP, anyone on the way could answer with a key of theirs, so `http://` and self-signed certificates are refused. The client keeps a host name of 63 characters at most, and has no notion of a path.
- **Never Tailscale's server instead.** While an own server is set, an address that can't be used refuses the change, a saved one that can't be read back leaves Remote access off, and a server that doesn't answer is retried and reported (`server_unreachable`).
- Another server forgets the device keys, as another provider does.
- microlink chooses TLS or plain port 80 when it is built. `lib/microlink/extra/control_server.c` chooses at run time, so that Tailscale's server keeps the plain connection tested so far; upstream's files stay unchanged. It costs about 5 KB of flash.
- The robot asks for the device list as a stream, since Headscale doesn't answer microlink's usual one-shot request.
- Relays and address discovery (STUN) don't change with the server: Headscale announces Tailscale's relays unless its owner set up others, and microlink asks Tailscale's and Google's STUN servers for the robot's public address.
- The Diagnostic report says only "self-hosted".
- Not tried on a real Headscale server yet (acceptance checklist).
