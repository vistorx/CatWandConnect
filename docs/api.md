# Device API

The robot's HTTP and WebSocket API, served on port 80 at `http://<device-name>.local/`. The Device interface uses only this API, and it is open to third parties: scripts, dashboards and the Native integration for Home Assistant.

Every command goes through the Robot core, so Travel limits, speed limits and priorities apply whatever the source.

Angles are in degrees, as sent to the servos (0–180).

## API version

The current API version is **1**. `GET /api/info` returns it as `api`, and the robot announces it on the network (see [Discovery](#discovery-mdns)), so an integration can check it before using the robot.

The API version goes up only when a change would break an existing integration: a route or field removed or renamed, a meaning or a unit changed. Additive changes (a new route, a new field, a new value) keep it; clients ignore fields they don't know.

| API version | First firmware | What it has |
|-------------|----------------|-------------|
| 1 | 0.2.0-beta.2 | Everything on this page. A robot whose `/api/info` has no `api` predates it. |

Added since, without a new API version:

| Firmware | Added |
|----------|-------|
| 0.2.0-beta.4 | `channel` and `chipFamily` in `/api/info`, `channel` in the settings, `POST /api/update/available`. |
| 0.3.0-beta.1 | `GET /api/journal`, `POST /api/time`, the `journal` and `hello` WebSocket messages, `sessionsToday` in `state`, the `X-CatWandConnect-Client` header, the Play session event topic, `/api/remote-access`. |
| 0.3.0-beta.2 | `/api/camera`. |
| 0.3.0-beta.3 | `GET /api/camera/stream` and the camera login; NetBird, WireGuard and Headscale in `/api/remote-access`; `/api/schedule`, `schedule` in `state`, `offsets` in `POST /api/time` and the Schedule's MQTT topics; `stopButtonPin` in `/api/hardware` and the journal source `stop_button`. |
| Unreleased | `rtsp://` addresses in `/api/camera`, `video/mp4` and new errors from `GET /api/camera/stream`; `/api/camera/search` and `/api/camera/search/read`. |

## Discovery (mDNS)

Once on Wi-Fi, the robot answers at `<hostname>.local` and advertises two services on port 80:

- `_http._tcp`, for browsers and network tools;
- `_catwandconnect._tcp`, which the Native integration looks for (Home Assistant's zeroconf), with these TXT records:

| Key | Value | Example |
|-----|-------|---------|
| `id` | Device ID: 8 hex digits, drawn once and kept in flash. Stable across renames, IP changes and updates; use it to tell robots apart. | `3f9a12c4` |
| `api` | API version. | `1` |
| `version` | Firmware version. | `0.2.0` |
| `name` | The robot's name, as the owner typed it (UTF-8). | `CatWandConnect` |

The records are set at boot; renaming the robot restarts it, so `name` follows.

## Settings PIN

The owner can set an optional PIN (off by default). While it is on, the requests marked 🔒 below answer `401 {"error":"pin_required"}` unless they carry a session token in an `Authorization: Bearer <token>` header. Manual control (including `/api/position`), Stow, the speed slider (`playSpeed`), the Play session (`/api/play` and `sessionMinutes`), the Robot clock (`/api/time`) and every `GET` except `/api/camera/search` never need it.

| Request | Response |
|---------|----------|
| `GET /api/auth` | `{"enabled":true,"authorized":false,"lockedFor":0}`. `authorized` says whether the token sent, if any, is valid. |
| `POST /api/auth/unlock` with `{"pin":"2468"}` | `200 {"token":"…"}`. A wrong PIN returns `401 {"error":"wrong_pin"}`. After 5 wrong PINs, unlocking is refused for 30 s, doubling with each further failure up to 15 min: `429 {"error":"locked_out","retryAfter":30}`. |
| 🔒 `PUT /api/auth/pin` with `{"pin":"2468"}` | Sets or changes the PIN (4–8 digits) and returns `{"enabled":true,"token":"…"}`, a fresh token for the caller. `{"pin":""}` removes it. An invalid PIN returns `400 invalid_pin`. |

Tokens live in the robot's memory. They end after 12 h without use, when the PIN changes, or when the robot restarts. A forgotten PIN can only be cleared by erasing and reflashing the robot. Over plain HTTP the PIN and tokens are not encrypted, so the PIN keeps guests from changing the setup but is no defence against someone sniffing your Wi-Fi.

## WebSocket: `/ws`

JSON text messages, one per frame, each with a type in `t`.

### Client → robot

| Message | Effect |
|---------|--------|
| `{"t":"move","h":0.5,"v":-1}` | Manual control. `h` and `v` are joystick deflections in [-1, 1] for the Horizontal and Vertical Axis, as a fraction of the maximum speed. Values outside the range are capped. |
| `{"t":"stop"}` | Ends Manual control. The wand decelerates and stops. |
| `{"t":"stow"}` | Stow: stops everything else, moves the wand to the Stow position and releases the servos there. `move` is ignored until Stow completes. |
| `{"t":"hello","client":"home_assistant"}` | Sent once by the Native integration after connecting, so the Play session journal credits this connection's commands to Home Assistant. Any other client counts as the Device interface. |

**Dead-man rule:** while moving, resend `move` at least every 500 ms; the interface sends it every 100 ms. If no `move` arrives for 500 ms, or if any client disconnects, the robot stops.

### Robot → client

`state` is sent when a client connects, whenever something changes (at most every 100 ms), and every 2 s otherwise. A robot that restarts or loses its Wi-Fi doesn't close the connection: after about 8 s without a message, reconnect.

```json
{"t":"state","h":92.5,"v":88.0,"activity":"playing","held":true,"playSpeed":0.6,"sessionMinutes":10,"play":{"remaining":587}}
```

| Field | Meaning |
|-------|---------|
| `h`, `v` | Current position of each Axis. |
| `activity` | `idle`, `manual`, `stowing`, `calibrating`, `tuning_speed` or `playing`. |
| `held` | Whether the servos are being driven. They are released only once the wand rests at the Stow position. |
| `playSpeed` | The speed slider's value, so every open interface stays in sync. |
| `calibrated` | Whether Calibration has been completed. |
| `calibration` | The current Calibration step, `none` when not calibrating (see below). |
| `tuning` | Only while `activity` is `tuning_speed`: the Speed tuning object (see below), Acceleration tuning included. |
| `sessionMinutes` | The Session duration, in minutes, so every open interface stays in sync. |
| `play` | Only while `activity` is `playing`: `{"remaining": <seconds>}`, the time left in the Play session, rounded up. |
| `name` | The robot's name. |
| `sessionsToday` | Play sessions started since local midnight, `null` while the Robot clock is unset (see [Play session journal](#play-session-journal)). |
| `schedule` | `{"enabled": true, "automatic": true, "next": 1792771200}`: the Schedule and Automatic sessions switches, and the Next Play session in seconds since 1970 UTC, `null` when unknown (see [Schedule](#schedule)). |

`journal` is sent to every client when a Play session event is recorded, with the event as in [`GET /api/journal`](#play-session-journal):

```json
{"t":"journal","event":{"id":42,"what":"refused","source":"home_assistant_mqtt","reason":"busy","at":1792771200,"ago":0}}
```

## HTTP

### Stow

`POST /api/stow` (no body) does the same as the `stow` WebSocket message and returns `202`.

### Position

`POST /api/position` with `{"axis":"horizontal","degrees":90}` moves one Axis to a position and returns `202`: Manual control by position, the same as setting a position from Home Assistant over MQTT. The axis goes there at the Manual control speed and stops; the target is clamped into the Travel limits (before Calibration, into the default 60–120°). Like any Manual control, it ends a Play session without Stow, and it is ignored while the robot stows. `axis` is `horizontal` or `vertical`; any other axis, or a `degrees` that is not a number, returns `400 {"error":"invalid_request"}`. No PIN.

### Priorities

At power-up the robot commands the position where it last rested (clamped into the Travel limits) and then Stows at the slowest speed, 10 °/s; `activity` is `stowing` meanwhile.

Stow beats every other command and cannot be interrupted. Manual control, from any source, cancels any other activity, a Play session included. Nothing resumes on its own afterwards.

### Play session

The wand plays on its own for the Session duration, then Stows. Each Axis loops on its own, never in step with the other: it moves to a random position anywhere within its Travel limits, at a random speed within its Speed range (`minSpeed`–`maxSpeed`), then rests for a random time within its Pause range (`pauseMin`–`pauseMax`), and starts again.

`GET /api/play` returns:

```json
{"active":true,"remaining":587,"minutes":10}
```

`active` says whether a session runs, `remaining` is the time left in seconds (0 when none runs) and `minutes` the Session duration.

`POST /api/play` (no PIN) with `{"action": …}` drives it and returns the same object:

| Action | Effect |
|--------|--------|
| `{"action":"start"}` | Starts a session of the Session duration, from zero even if one is running. |
| `{"action":"start","sessionMinutes":20}` | Same with that duration (1–60), which becomes the Session duration. |
| `{"action":"stop"}` | Ends the session with Stow, without finishing the move in progress. Does nothing when no session runs. |

Errors: `409 {"error":"not_calibrated"}` before Calibration, `409 {"error":"busy"}` while stowing, calibrating or tuning a speed, `400 session_duration_out_of_range`, `400 invalid_request` for an unknown action.

A session ends with Stow when its time is up, on `stop` and on Stow from any source. Manual control (the joystick, or a position from Home Assistant) ends it at once, without Stow, leaving the wand to the person. Closing the page or losing the connection does not stop it. It never resumes, and it does not survive a restart.

Every start, end, early stop and refusal is recorded in the [Play session journal](#play-session-journal).

To change the Session duration without starting a session, send `PUT /api/settings` with only `{"sessionMinutes": 15}` (no PIN, like `playSpeed`). It is written to flash once the robot is idle, and only when it changed.

### Schedule

The robot starts Play sessions by itself at up to 8 Time slots. `GET /api/schedule` (no PIN) returns:

```json
{
  "enabled": true,
  "automatic": true,
  "slots": [
    {"start": "18:00", "days": 127, "minutes": 15},
    {"start": "10:00", "days": 96, "minutes": null}
  ],
  "restMinutes": 30,
  "dailyLimit": 8,
  "quietHours": {"enabled": false, "from": "22:00", "to": "07:00"},
  "zone": "Europe/Paris",
  "clockSet": true,
  "next": 1792771200
}
```

| Field | Meaning |
|-------|---------|
| `enabled` | The Schedule switch: `false` pauses every slot without deleting them. |
| `automatic` | Automatic sessions: `false` refuses every start the robot would make by itself (journal reason `automatic_off`). |
| `slots` | Up to 8. `start` is a local time, `HH:MM`; `days` the days it runs, as a sum: Monday 1, Tuesday 2, Wednesday 4, Thursday 8, Friday 16, Saturday 32, Sunday 64 (127 = every day); `minutes` its duration, 1–60, or `null` for the Session duration, which a slot never changes. |
| `restMinutes` | Rest time after any session, 0–240 minutes, 0 = none (`rest_time`). |
| `dailyLimit` | Sessions per local day, whoever started them, 0–50, 0 = none (`daily_limit`). |
| `quietHours` | From `from` until `to`, possibly across midnight (`quiet_hours`). |
| `zone` | The robot's time zone (IANA name), empty until one is saved. |
| `clockSet` | Whether the robot knows the time. Read only. |
| `next` | The Next Play session, in seconds since 1970 UTC. `null` when nothing will start (a switch is off, no slot, all in Quiet hours) or the clock is unset. Rest time and the Daily limit may still refuse it. Read only. |

🔒 `PUT /api/schedule` with any of these fields changes them and returns the whole; `slots` replaces the list. A `zone` comes with its `offsets`, as in [`POST /api/time`](#robot-clock); once saved, it wins over the zone of whoever sets the clock. Errors, with nothing changed: `400` with `too_many_slots`, `slot_start_invalid`, `slot_days_invalid`, `slot_minutes_invalid`, `slot_duplicate` (the same time on a same day), `rest_time_out_of_range`, `daily_limit_out_of_range`, `quiet_hours_invalid`, `invalid_zone` or `invalid_request`; `500 storage`.

A slot starts once, as the clock reaches its minute, if the robot is calibrated, `idle` and no firmware is being uploaded. Otherwise it is skipped, without retry, and the journal records `refused` with `source` `schedule`; when a Play session already runs, it carries on and nothing is recorded. A start already past when the clock is set or moved is not caught up. A slot in the hour skipped in spring doesn't start that day; one in the repeated hour in autumn starts the first time only. The rules never apply to `POST /api/play` or Home Assistant's Play session switch.

### Play session journal

The robot keeps its last 50 Play session events in flash, across restarts. No personal data: only what happened, when, from where and why.

`GET /api/journal` (no PIN) returns them newest first:

```json
{
  "clock": {"set": true, "offset": 120, "zone": "Europe/Paris"},
  "sessionsToday": 2,
  "events": [
    {"id": 42, "what": "started", "source": "device_interface", "reason": null, "at": 1792771200, "ago": 30},
    {"id": 41, "what": "refused", "source": "home_assistant_mqtt", "reason": "not_calibrated", "at": null, "ago": 80},
    {"id": 40, "what": "ended", "source": "device_interface", "reason": null, "at": null, "ago": null}
  ]
}
```

| Field | Meaning |
|-------|---------|
| `clock` | The Robot clock: `set`, and once set the UTC `offset` in minutes (east positive) and the IANA `zone` name it was given (may be empty). `offset` and `zone` are `null` while unset. |
| `sessionsToday` | Play sessions started since local midnight (the clock's offset), `null` while the clock is unset. It includes sessions the journal has already dropped, and stays right across restarts once the clock is set again. |
| `id` | One more for each event, kept across restarts. |
| `what` | `started`; `ended` (the Session duration is over); `stopped` (ended early, see `reason`); `refused` (a start that did not happen, see `reason`). Starting while a session runs records another `started`. |
| `source` | Where the command came from: `device_interface` (the Device interface or any other API client), `home_assistant_mqtt`, `home_assistant_native`, `stop_button` (the Stop button on the robot; its `reason` is `stow`), or `schedule` for a Time slot. `ended` keeps the source of the start. Reserved for later: `paw_tap`. |
| `reason` | `null`, or for `refused`: `busy` (stowing, calibrating or tuning a speed), `not_calibrated`, and for automatic starts only (see [Schedule](#schedule)) `rest_time`, `daily_limit`, `quiet_hours`, `automatic_off`; for `stopped`: `stop`, `stow`, `manual_control`, `calibration`, `speed_tuning`. |
| `at` | When, in seconds since 1970 UTC, or `null` when not known. |
| `ago` | Seconds since the event, or `null` when not known (an undated event from before a restart). |

A start with a Session duration out of range (`400`) is not a refusal and is not recorded. Values may be added: show unknown ones as they come.

### Robot clock

The robot has no clock of its own and never takes the time from the internet ([ADR 0013](adr/0013-the-robot-clock-comes-from-the-browser-and-home-assistant.md)). The NTP time that NetBird and WireGuard need for their encryption doesn't set it. After every boot its clock is unset until it is given the time:

`POST /api/time` (no PIN) with `{"epochMs":1792771200000,"offset":120,"zone":"Europe/Paris"}` sets it and returns `{"set":true,"sessionsToday":2}`. `epochMs` is milliseconds since 1970 UTC, `offset` the current UTC offset in minutes (UTC+02:00 is `120`, UTC-05:00 is `-300`), `zone` the IANA time zone name, optional. `offsets`, optional, is the zone's UTC offsets for the years to come, so the robot follows summer-time changes on its own: 1 to 12 pairs `[from, offset]` in order, each offset holding from that moment (seconds since 1970 UTC) until the next, for example `[[1792166400,120],[1792890000,60],[1806195600,120]]`. Without it, `offset` is kept until the next call. Once the [Schedule](#schedule) has a zone, a call for another zone only sets the time. The Device interface sends it on every page load, the Native integration when it connects. A time before 2024 or after 2099, an offset outside -720…840 or a zone with other characters than letters, digits, `/`, `_`, `+` and `-` (64 at most) or a bad `offsets` list returns `400 {"error":"invalid_time"}`; a missing or mistyped field `400 {"error":"invalid_request"}`.

The clock lives in memory only. Events recorded before it is set keep their age (`ago`) and get their time (`at`) once it is; undated events from before a restart stay undated.

### Which source

The journal's `source` comes from who sent the command: an HTTP request with the header `X-CatWandConnect-Client: home_assistant`, or a `/ws` connection that sent `{"t":"hello","client":"home_assistant"}`, counts as `home_assistant_native`; MQTT commands as `home_assistant_mqtt`; anything else as `device_interface`.

### Calibration

`GET /api/calibration` returns the current step and the values recorded so far:

```json
{"step":"horizontal_max","draft":{"horizontal":{"min":32,"max":120,"stow":90},"vertical":{"min":60,"max":120,"stow":90}}}
```

🔒 `POST /api/calibration` with `{"action": …}` drives it and returns the same object:

| Action | Effect |
|--------|--------|
| `{"action":"start"}` | Starts Calibration from the current Travel limits. |
| `{"action":"nudge","axis":"horizontal","degrees":-5}` | Moves the step's axis (both axes in the `stow` step) by that many degrees, at 20 °/s, anywhere in 0–180°. |
| `{"action":"mark"}` | Records the current position for the step and moves to the next. Returns `400` with `travel_order` or `stow_out_of_travel` (and `axis`) when the position is not acceptable. |
| `{"action":"confirm"}` | In the `confirm` step, saves the new limits and Stow position, marks the robot calibrated and Stows. |
| `{"action":"cancel"}` | Abandons Calibration, keeping the previous settings, and Stows. |
| `{"action":"reverse","axis":"horizontal"}` | Only on that axis's minimum or maximum step. Reverses the axis's direction without moving the wand or restarting: every angle of the axis (draft, saved limits and Stow position) is mirrored (`a` → `180 − a`), the wiring is saved with the new direction, and the axis starts over at its minimum step. `400 invalid_request` on any other step. |

The steps are, in order: `horizontal_min`, `horizontal_max`, `vertical_min`, `vertical_max`, `stow`, then `sweep` (the robot visits the four corners of the new envelope and returns to Stow by itself), then `confirm`. Stow and Manual control abandon Calibration too.

### Speed tuning

`GET /api/speed-tuning` returns `{"active":false}`, or while tuning:

```json
{"active":true,"target":"speed","axis":"horizontal","bound":"max","speed":110}
```

During Acceleration tuning, `target` is `accel`, `speed` is the axis's maximum speed (the speed of the moves) and `accel` the trial acceleration in °/s²:

```json
{"active":true,"target":"accel","axis":"horizontal","bound":"max","speed":90,"accel":410}
```

🔒 `POST /api/speed-tuning` with `{"action": …}` drives it and returns the same object:

| Action | Effect |
|--------|--------|
| `{"action":"start","axis":"horizontal","bound":"max"}` | Starts sweeping the axis between its Travel limits at its current maximum (`max`) or minimum (`min`) speed; the other axis holds still. `400 invalid_request` before Calibration, while stowing or calibrating. |
| `{"action":"start","axis":"horizontal","target":"accel"}` | Acceleration tuning: starts short back-and-forth moves across the middle half of the axis's Travel limits, each from a stop with a 0.6 s pause at each end, at the axis's maximum speed and its current acceleration; the other axis holds still. Refused like a speed. `target` defaults to `speed`. |
| `{"action":"faster"}` / `{"action":"slower"}` | One step: 2 °/s below 30 °/s, 5 °/s up to 90 °/s, 10 °/s above. A maximum stays within 10–360 °/s, a minimum within 1–360 °/s. During Acceleration tuning, snappier / softer: 20 °/s² below 200 °/s², 50 °/s² up to 500 °/s², 100 °/s² above, within 20–2000 °/s². |
| `{"action":"keep"}` | Saves the trial speed (or acceleration, as `maxAccel`) and Stows. Keeping a maximum at or below the minimum resets the minimum to a tenth of the new maximum. A minimum not below the maximum returns `400 min_speed_out_of_range` and the tuning goes on. |
| `{"action":"cancel"}` | Keeps the previous value and Stows. |

Stow and Manual control end Speed tuning and Acceleration tuning too, without saving.

### Identity and info

`GET /api/info` returns what the Info page shows:

```json
{"name":"CatWandConnect","hostname":"catwandconnect-3f9a.local","defaultHostname":"catwandconnect-3f9a.local","version":"0.2.0","api":1,"id":"3f9a12c4","channel":"stable",
 "chipFamily":"ESP32","chip":"ESP32-D0WD-V3",
 "chipRevision":3,"cores":2,"cpuMhz":240,"flashMb":4,"freeHeap":182000,"mac":"24:6F:28:00:00:01",
 "ssid":"Home","ip":"192.168.1.20","rssi":-61,"uptime":3600,"temperature":47.5}
```

`api` is the [API version](#api-version) and `id` the Device ID (the same as the `id` TXT record). `channel` is the robot's Update channel (`stable` or `beta`, see [Settings](#settings)) and `chipFamily` its chip family as the [Update feed](#update-feed) names it: `ESP32`, `ESP32-S3` or `ESP32-C3`; `chip` is the exact model. `uptime` is in seconds, `rssi` in dBm and `temperature` in °C. The internal sensor is rough, so treat it as a trend.

`GET /api/diagnostics` returns the Diagnostic report as plain text (`text/plain`): firmware version, chip, a random Device ID (drawn once, kept in flash, not personal, so support can group the reports of one robot without its MAC address), last reset reason, uptime, memory, settings PIN state, Wi-Fi and Home Assistant (MQTT) state, settings, wiring and the last 200 log lines (at most 12 KB). It is redacted by default: the robot's name and hostname (unless they are the default), the Wi-Fi network, IP and MAC addresses, the broker address and the MQTT user are replaced by placeholders such as `<wifi-network>`, in the log lines too. `GET /api/diagnostics?full=1` keeps them, for local use only. The MQTT password is never included.

`/api/diagnostics/pending` holds the Pending report, a problem described on the hotspot and sent later:

| Method | Body | Answer |
|---|---|---|
| `GET` | | `{"pending": true, "description": "...", "report": "..."}` or `{"pending": false}` |
| `PUT` | `{"description": "..."}` | Saves the description (600 characters at most) with the redacted report the robot builds itself, replacing any previous one. The report keeps its summary and its most recent log lines within 3 KB. `400` without a description. |
| `DELETE` | | Discards it. |

The robot never sends it: the Device interface offers it on the main screen once the robot is on the owner's network.

```text
CatWandConnect diagnostic report
Redacted: yes

Firmware: 0.1.0-beta.2
Last reset: power-on
Wi-Fi network: <wifi-network>
...
Recent log:
[    1.204] [wifi] connecting to "<wifi-network>"
```

🔒 `PUT /api/device` with `{"name":"CatWandConnect salon"}` renames the robot and returns `{"name":…,"hostname":"catwandconnect-salon.local","restart":true}`. The robot restarts about a second later.

- **Valid names:** 1 to 32 bytes, no control characters, at least one letter or digit. Otherwise the request returns `400` with `invalid_name`.
- **Derived names:** the hostname is the name in lowercase ASCII, with accents removed and other characters turned into hyphens. The hotspot is called `<name>-XXXX`.

### Firmware update

🔒 `POST /api/update` with a `multipart/form-data` body holding the app image (`firmware.bin`, the `-ota.bin` file of a release).

- **Before writing**, the robot checks that the file is an ESP image built for its chip. It refuses `not_firmware` and `wrong_chip` with `400`.
- **Over remote access** (the request comes from `100.64.0.0/10`, a tailnet address, or from the robot's NetBird network), the upload also needs the header `X-Remote-Confirm: 1`, which the Device interface sends after a second confirmation. Without it: `428 {"error":"remote_confirm_required"}`, nothing written.
- **While writing**, it stops Manual control and writes the image to the inactive OTA slot. Only a complete, verified image is marked bootable.
- **Success:** `200 {"ok":true,"restart":true}`, and the robot restarts on the new firmware about a second later.
- **Failure:** `400 {"error":"update_failed","detail":"…"}`, also while another update is being received. A request with no file gets `not_firmware`, and nothing restarts. If the upload is interrupted, the robot keeps running its current firmware and takes a new upload at once. An upload that stops sending is dropped after 20 seconds, or after 3 seconds if a new valid one starts.

Settings, Calibration, Wi-Fi, name, PIN and Update channel live in NVS and are kept. A Play session in progress ends when the update starts. Example: `curl -F firmware=@catwandconnect-esp32-ota.bin http://catwandconnect-3f9a.local/api/update`.

#### Update feed

The robot never fetches updates itself ([ADR 0012](adr/0012-the-browser-fetches-updates-for-the-robot.md)). The Device interface and the Native integration read the **Update feed**, `https://vistorx.github.io/CatWandConnect/flasher/channels.json` (served with `Access-Control-Allow-Origin: *`), pick the entry of the robot's `channel`, and offer it when its `version` is strictly newer than the robot's (SemVer with pre-releases, a leading `v` ignored: `0.2.0-beta.3` < `0.2.0-beta.10` < `0.2.0`). They download `ota[chipFamily]`, relative to the feed's URL, and send it to `POST /api/update`:

```json
{
  "stable": {"version": "0.2.0", "tag": "v0.2.0",
             "notes": "https://github.com/vistorx/CatWandConnect/releases/tag/v0.2.0",
             "summary": "First paragraph of the version's changelog, plain text, may be empty",
             "ota": {"ESP32": "stable/catwandconnect-esp32-ota.bin",
                     "ESP32-S3": "stable/catwandconnect-esp32s3-ota.bin",
                     "ESP32-C3": "stable/catwandconnect-esp32c3-ota.bin"}},
  "beta": {"version": "0.3.0-beta.1", "tag": "v0.3.0-beta.1", "notes": "…", "summary": "…", "ota": {"…": "…"}}
}
```

A channel with no release is missing. The images are the releases' `-ota.bin` files, copied next to the feed because GitHub release downloads can't be fetched from a browser (no CORS).

`POST /api/update/available` with `{"version":"0.2.0-beta.4","notes":"https://…"}` tells the robot the newest version the feed offers for its channel, for the MQTT Firmware entity; `{"version":""}` clears it. No PIN: it only changes what Home Assistant shows. The robot keeps it in memory until it restarts and returns `200` with what it stored; `400 invalid_request` without a `version` string (32 characters at most, `notes` 200). The Device interface sends it after each check.

### Home Assistant (MQTT) settings

`GET /api/mqtt` returns `{"enabled":false,"host":"","port":1883,"user":"","passwordSet":false,"connected":false,"error":"","baseTopic":"catwandconnect/catwandconnect"}`. The password is never returned.

🔒 `PUT /api/mqtt` with any of `enabled`, `host`, `port`, `user` and `password` saves them and reconnects; a missing `password` keeps the current one. Returns the same object as `GET`.

- **Invalid:** `400` with `mqtt_host_required` (when enabling without a host) or `mqtt_port_invalid`.
- **`error`** reports the last connection failure: `unreachable`, `bad_credentials` or `refused`.

### Remote access

Off by default ([ADR 0015](adr/0015-the-robot-connects-to-the-owners-remote-access-provider.md)). The owner picks one Remote access provider: Tailscale, NetBird or WireGuard. `GET /api/remote-access` returns:

```json
{"enabled": true, "state": "connected_relay", "provider": "netbird", "managementUrl": "https://api.netbird.io",
 "providers": [{"id": "tailscale", "available": true, "routes": true}, {"id": "netbird", "available": true, "routes": false},
               {"id": "wireguard", "available": true, "routes": false}],
 "address": "100.92.4.7", "deviceName": "catwandconnect-3f9a", "keyExpiry": null, "problem": null, "routes": false, "viaRemoteAccess": false}
```

| Field | Meaning |
|---|---|
| `enabled` | The owner turned it on. |
| `state` | `off`, `connecting`, `connected` (WireGuard: the owner's server answered the handshake), `connected_direct` (at least one device reaches the robot without the provider's relay; never with NetBird or WireGuard), `connected_relay`, `key_expired` (the provider refused the key: paste a new one), `error` (the client could not start, or the WireGuard server doesn't answer; retried), `unsupported` (the board has no PSRAM, which Remote access needs; it stays off even if it was turned on) or `restart_required` (NetBird's client starts once per boot: after it ran, turning Remote access on again, with a new key or another provider, takes a restart; the robot restarts by itself about 3 s later and joins after the restart). |
| `provider` | The chosen provider, also when off: `tailscale` (the default), `netbird` or `wireguard`. |
| `managementUrl` | NetBird's management server: `https://api.netbird.io` for NetBird cloud, or the owner's own. With Tailscale, the owner's own Headscale server, or `""` for Tailscale's. Always `""` with WireGuard: the server is in its configuration, never returned. |
| `providers` | Every provider this firmware has: `id`, `available` (`false` on a board without PSRAM) and `routes`. |
| `address` | The robot's IPv4 address on the private network (the tailnet, the NetBird network or the WireGuard tunnel), `""` until known. Open `http://<address>/` from a device on the same network. |
| `deviceName` | The robot's name on the private network: its hostname. |
| `keyExpiry` | When the robot's key expires (Unix time), `null` for never or not known (always with NetBird and WireGuard). |
| `problem` | What keeps it from connecting, when the robot knows, else `null`: `server_unreachable` (the owner's Headscale server hasn't answered as one after 30 s: wrong address, not reachable, or a certificate that isn't from a public authority; the robot keeps trying). With WireGuard: `no_time` (no NTP server gave the time), `server_not_found` (the server's name), `no_handshake` (the server hasn't answered for 90 s), `overlaps_home` (the tunnel uses the home network's addresses, so the robot doesn't open it), and, while connected, `ranges_left_out` (some `AllowedIPs` overlap the home network and aren't used). |
| `routes` | The chosen provider can offer routes to other devices of the home network (Tailscale yes, the others no). Not used: the robot relays the camera's image itself ([Camera](#camera)). |
| `viaRemoteAccess` | This request came over remote access: from `100.64.0.0/10` (Tailscale, and NetBird by default) from the NetBird network the robot is on, or through the WireGuard tunnel. |

The key is never returned, logged or put in the Diagnostic report. The redacted report hides the robot's address and name on the private network, and says only `self-hosted` for the owner's own server (Headscale, or a NetBird management server other than NetBird cloud).

🔒 `PUT /api/remote-access`:

- `{"enabled":true,"provider":"tailscale","key":"tskey-auth-…"}` saves the key and joins the tailnet. With `"managementUrl":"https://headscale.example.com"`, it joins through the owner's Headscale server instead, with one of its pre-auth keys (`hskey-auth-…`); `""` is Tailscale's own server, and a missing one keeps the current server when Tailscale already is the provider. The robot never uses Tailscale's server while another one is set.
- `{"enabled":true,"provider":"netbird","key":"A616097E-FCF0-48FA-9354-CA4A61142761","managementUrl":"https://netbird.example.com"}` saves the setup key and joins the NetBird network. `managementUrl` is optional: `""` or missing is NetBird cloud (a missing one keeps the current server when NetBird already is the provider).
- `{"enabled":true,"provider":"wireguard","key":"[Interface]\nPrivateKey = …"}` saves the WireGuard client configuration (the whole text, 4096 characters at most) and connects to the server. See [what goes through the tunnel](remote-access.md#what-goes-through-the-tunnel). `managementUrl` is ignored.
- `provider` is optional: missing, the chosen one. A new key, another provider or another server while on replaces the device: the robot leaves, then joins again with it. `{"enabled":true}` without a key keeps the current key.
- `{"enabled":false}` disconnects, erases the robot's device keys and forgets the key. The choice of provider and its server stay.
- Returns the same object as `GET`, with `state` `connecting` or `off` right away; joining takes a few seconds.
- **Invalid:** `400` with `invalid_request` (no boolean `enabled`), `invalid_provider` (not `tailscale`, `netbird` or `wireguard`), `key_required` (turning on without a key, or with another provider or server), `invalid_key` (Tailscale: not `tskey-` then letters, digits and dashes, 120 characters at most; with a Headscale server: not `hskey-auth-…` nor an older 48-character key; NetBird: not a setup key, a UUID like `A616097E-FCF0-48FA-9354-CA4A61142761`), `invalid_url` (not `https://` then a host name or IPv4 address, an optional port and an optional final `/`, 127 characters at most), for a Headscale server also `url_not_https`, `url_path` (something after the host and port) and `url_too_long` (a host name of more than 63 characters), or `unsupported` (no PSRAM). For a WireGuard configuration, one of: `wg_empty`, `wg_too_long`, `wg_syntax`, `wg_private_key`, `wg_public_key`, `wg_preshared_key`, `wg_no_address`, `wg_address`, `wg_several_addresses`, `wg_no_peer`, `wg_several_peers`, `wg_no_endpoint`, `wg_endpoint`, `wg_endpoint_ipv6`, `wg_no_allowed_ips`, `wg_allowed_ips`, `wg_too_many_ranges` (more than 8), `wg_allowed_everything` (`0.0.0.0/0` with a `/32` address), `wg_number` (`ListenPort`, `MTU` or `PersistentKeepalive`).

### Camera

The Camera address: an IP camera whose image the Device interface shows behind the joystick ([Camera](camera.md)), with the camera's optional login. On a board with PSRAM the robot relays the image (the Camera relay, below); otherwise the browser loads it straight from the camera. `GET /api/camera` (no PIN: the main screen needs it) returns:

```json
{"address": "http://192.168.1.50:8080/video", "mode": "stream", "relay": true, "credentials": true, "relayAvailable": true, "rtspAvailable": true, "relayed": true}
```

| Field | Meaning |
|---|---|
| `address` | The image's address, `""` for no camera. Never holds a login. |
| `mode` | `stream`: an MJPEG stream, shown as is, or an RTSP camera (always `stream`). `snapshot`: a JPEG image, fetched again about every second. |
| `relay` | The owner's choice: show the image through the robot (on by default). |
| `credentials` | Whether a camera login (user name and password) is saved. The login itself is never returned. |
| `relayAvailable` | Whether this board can relay: it has PSRAM. Without it, no relay and no login. |
| `rtspAvailable` | Whether it can relay `rtsp://` cameras: an ESP32-S3 with PSRAM. |
| `relayed` | Whether the page loads the image from `GET /api/camera/stream`: the board can relay, the address is `http://` or `rtsp://`, and the relay is on (a login or `rtsp://` always turns it on). Otherwise it loads `address` itself. |

Anyone who can open the robot's page can read the address, never the login. The address is personal data: the redacted Diagnostic report shows it as `<camera>`, its host as `<camera-host>` and the user name as `<camera-user>`; the password is never in the report. The robot never logs them, and doesn't send them to Home Assistant.

🔒 `PUT /api/camera` with `{"address":"http://192.168.1.50:8080/video","mode":"stream","user":"admin","password":"…"}` saves it (kept in flash across restarts and updates) and returns the same object as `GET`. `{"address":""}` removes the camera and its login. `mode` is optional (`stream` when left out); `relay` (`true`/`false`) is optional, kept when left out. `user` and `password` are optional: left out or empty, the saved ones are kept as long as the address stays on the same camera (same scheme, host and port); another one never receives them. `"credentials": false` forgets the login. A `user:password@` in the address is moved to the login.

- **Invalid:** `400` with `invalid_camera_address` (not empty and not `http://`, `https://` or `rtsp://` with a host, more than 200 characters, or spaces, quotes, `<`, `>`, `\`, `` ` `` or non-ASCII characters), `invalid_camera_mode`, `invalid_camera_user` (more than 64 characters, a colon, non-ASCII characters, or a password without a user name), `invalid_camera_password` (more than 64 characters or non-ASCII characters), `camera_relay_unsupported` (a login on a board without PSRAM), `camera_rtsp_unsupported` (an `rtsp://` address on a board without PSRAM) or `camera_relay_https` (a login with an `https://` address: the relay speaks no TLS). `500 {"error":"storage"}` if the flash write failed.

`GET /api/camera/stream` (no PIN, like `GET /api/camera`) is the Camera relay: the robot connects to the camera (3 s timeout), with the saved login once the camera asks for it (Digest with MD5, or Basic), and passes its answer on with the camera's `Content-Type`: the MJPEG stream as it comes for `stream`, one JPEG per request for `snapshot` (the page adds `?_=<time>` to skip the cache). The robot closes the camera connection as soon as the browser goes away. At most two relayed images at once.

For an `rtsp://` camera, the robot opens its RTSP stream (RTP over TCP, or over UDP when the camera refuses TCP or sends nothing over it) and repackages its video without decoding it:

- **H.264**: `Content-Type: video/mp4; codecs="avc1.…"`, a live fragmented MP4 for Media Source Extensions: a header, then one `moof` + `mdat` per picture, from a key picture on. When the browser doesn't keep up, whole pictures are left out up to the next key one. The header comes again if the camera changes its parameters on the way.
- **JPEG**: `multipart/x-mixed-replace`, like an MJPEG camera.

The answer can take up to about 20 s to start, while the robot waits for a key picture. Experimental: only tested with test servers.

- **Errors:** `404 camera_not_relayed` (no camera, or `relayed` is `false`), `503 camera_busy` (two images already relayed, or the robot is short of memory), `502 camera_auth` (the camera refused the login; the robot then sends it again only after `PUT /api/camera`, or 30 minutes later), `502 camera_unreachable` (no connection, or no answer within 3 s), `502 camera_bad_response` (another status, or not an image). For `rtsp://` also `502 camera_h265` (the camera sends H.265), `502 camera_codec` (another video the robot can't pass on, or none), `502 camera_silent` (the camera accepted, then no usable picture came) and `502 camera_too_large` (its pictures are over 512 KB).

#### Camera search

Finds the ONVIF cameras of the home network and reads their streams, to fill in the Camera address. **Experimental:** only tested with simulated cameras. Every request needs the PIN, the `GET` too: it lists devices of the owner's network. One search at a time, only when asked, and only with devices of the robot's Wi-Fi subnet, never through Remote access.

| Request | Effect |
|---|---|
| 🔒 `POST /api/camera/search` with `{}` | Asks the whole network (WS-Discovery, about 4 s). |
| 🔒 `POST /api/camera/search` with `{"address":"192.168.1.50"}` | Asks one camera by its IPv4 address, with `:port` if known: first WS-Discovery, then the ports ONVIF often uses (6 s at most). |
| 🔒 `POST /api/camera/search/read` with `{"address":"192.168.1.50:2020","user":"admin","password":"…"}` | Reads the streams of a camera of the last search, named by its `address` in `cameras` (15 s at most). `user` and `password` are optional; they are used for this request only, never saved, returned or logged. |
| 🔒 `GET /api/camera/search` | The state and the results. |

Both `POST` answer `202` with the same object as `GET`; ask `GET` about twice a second until `state` is `done` or `error`:

```json
{
  "state": "done", "error": null,
  "cameras": [{"address": "192.168.1.50:2020", "name": "Living room", "hardware": "C1"}],
  "camera": {"address": "192.168.1.50:2020", "streams": [
    {"name": "subStream", "codec": "h264", "width": 640, "height": 360, "fps": 15,
     "address": "rtsp://192.168.1.50/sub", "snapshot": "http://192.168.1.50/snap.jpg", "snapshotLogin": true,
     "loginInside": false, "playable": true, "recommended": true}]}
}
```

- `state`: `idle`, `searching`, `reading`, `done` or `error`. `error`, with that state only: `camera_auth` (wrong login, or one is needed), `camera_unreachable`, `camera_bad_response` (not an ONVIF answer), `camera_no_stream`, `no_wifi` or `low_memory`.
- `cameras`: 16 at most; `name` and `hardware` may be empty. `camera`: the last camera read, 12 streams at most, else `null`. The robot forgets the results after 10 minutes.
- `codec`: `h264`, `h265`, `jpeg`, `mpeg4` or `unknown`; `playable` is `true` for `h264` and `jpeg`. `width`, `height` and `fps` are `0` when the camera doesn't say.
- `address` (`rtsp://`) and `snapshot` (`http://`) are `""` when the camera gave none that can be used. They always point to the camera that answered, whatever host it wrote, and never hold a login; `loginInside` says that one was dropped because its path holds a login. `snapshotLogin` is `false` when the snapshot was seen without a login.
- `recommended`: the smallest H.264 stream of about 360 lines or more, else the biggest one below, else the same among JPEG streams.
- **Invalid:** `400` with `invalid_search_address`, `not_home_network` (an address outside the robot's Wi-Fi subnet), `invalid_camera_user` or `invalid_camera_password`; `404 camera_not_found` (not in the last search); `409` with `camera_search_busy` or `no_wifi`; `503 low_memory`.

Names, addresses and the login are personal data: the search never logs them. Each step leaves one log line starting with `[onvif]` (probes and answers counted, HTTP status, fault code, clock difference, codecs and sizes), so a failure can be understood from a Diagnostic report.

### Hardware

`GET /api/hardware` returns the wiring and the pins this chip allows:

```json
{
  "chip": "ESP32",
  "allowedPins": [4, 13, 14, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33],
  "stopButtonPin": null,
  "axes": {
    "horizontal": {"pin": 18, "inverted": false, "minPulse": 400, "maxPulse": 2200},
    "vertical":   {"pin": 19, "inverted": false, "minPulse": 600, "maxPulse": 2400}
  }
}
```

🔒 `PUT /api/hardware` with any subset of `axes`, `stopButtonPin` or both changes it.

- **Allowed pins** are those the chip can safely use. Flash, PSRAM, USB, serial-console, strapping and input-only pins are excluded, and the two servos can't share a pin.
- **`stopButtonPin`** is the GPIO of the optional [Stop button](wiring.md#stop-button), wired to GND (the robot turns on the pin's internal pull-up), or `null` for none, the default. It must be an allowed pin that drives no servo. Left out of a `PUT`, it stays as it is. Changing it never resets Calibration. A press Stows like `POST /api/stow`; during a Stow it does nothing.
- **Pulses** (`minPulse` at 0°, `maxPulse` at 180°) must be between 300 and 2700 µs, at least 500 µs apart.
- **Valid:** `200` with the new wiring plus `"restart": true`, and the robot restarts about a second later to apply it. `"calibrationReset": true` means the change in direction or pulse range made the old Travel limits meaningless: Calibration is forgotten and movement is back to 60°–120°.
- **Invalid:** `400` with `pin_not_allowed`, `pin_duplicate` or `pulse_out_of_range`, plus `axis`; or `stop_button_pin_not_allowed` or `stop_button_pin_duplicate` (the pin drives a servo), without `axis`.

### Settings

`GET /api/settings` returns the Robot core's settings:

```json
{
  "playSpeed": 0.6,
  "calibrated": false,
  "axes": {
    "horizontal": {"min": 60, "max": 120, "stow": 90, "maxSpeed": 90, "minSpeed": 9, "maxAccel": 360, "pauseMin": 0, "pauseMax": 2},
    "vertical":   {"min": 60, "max": 120, "stow": 90, "maxSpeed": 90, "minSpeed": 9, "maxAccel": 360, "pauseMin": 0, "pauseMax": 2}
  },
  "sessionMinutes": 10,
  "channel": "stable"
}
```

| Field | Meaning | Valid range |
|-------|---------|-------------|
| `playSpeed` | The main screen's speed slider: Manual control runs at `minSpeed` at 0.1 and at `maxSpeed` at 1, linearly in between. | 0.1–1 |
| `calibrated` | Whether Calibration has been completed. Until then, movement stays within 60°–120° whatever `min` and `max` say. Read-only: only Calibration sets it. | |
| `min`, `max` | Travel limits, in degrees. | 0–180, `min` < `max` |
| `stow` | Stow position, in degrees. | within `min`–`max` |
| `maxSpeed` | Maximum speed, in °/s. | 10–360 |
| `minSpeed` | Minimum speed, in °/s: Manual control's speed at the bottom of the speed slider. Defaults to a tenth of `maxSpeed`. | 1 to below `maxSpeed` |
| `maxAccel` | Acceleration, in °/s². | 20–2000 |
| `pauseMin`, `pauseMax` | Pause range, in seconds: how long the axis rests between two moves of a Play session. `0` means non-stop. | 0–60, `pauseMin` ≤ `pauseMax` |
| `sessionMinutes` | Session duration: how long a Play session lasts, in minutes. Whole numbers. | 1–60 |
| `channel` | Update channel: which versions the robot is offered. Kept in NVS, apart from the Robot core's settings, across restarts and updates. Until set, it follows the running firmware: `beta` for a `-beta` version, `stable` otherwise. | `stable`, `beta` |

🔒 `PUT /api/settings` (except a body containing only `playSpeed` and/or `sessionMinutes`) with a JSON body containing any subset of these fields changes them; the fields left out keep their values. The settings are validated as a whole:

- **Valid:** `200` with the full new settings. They are saved and survive reboots and firmware updates.
- **Invalid:** `400` with `{"error":"<code>","axis":"horizontal"|"vertical"}`, and nothing changes. The codes are `travel_order`, `travel_out_of_range`, `stow_out_of_travel`, `speed_out_of_range`, `min_speed_out_of_range`, `accel_out_of_range`, `pause_out_of_range`, `pause_order`, `play_speed_out_of_range` and `session_duration_out_of_range` (these two without `axis`), `invalid_channel` (alone, without `axis`) and `invalid_json`.

Each successful `PUT` writes to flash, so send it when a value is settled, not on every slider step.

### Wi-Fi

| Request | Response |
|---------|----------|
| `GET /api/wifi/status` | `{"mode":"hotspot"\|"connecting"\|"connected","failed":bool,"ssid":"…","ip":"…","host":"catwandconnect-3f9a.local","hotspot":bool,"failedSsid":"…"}`. `failed` is true when the last attempt failed. `hotspot` is true while the `CatWandConnect-XXXX` hotspot is up. `failedSsid` names the network a change from the home network could not join while the robot rejoins (then is back on) the previous one; empty otherwise. |
| `GET /api/wifi/networks` | `{"scanning":true}` while a scan runs (poll again), then `{"scanning":false,"networks":[{"ssid":"…","rssi":-60,"secure":true}]}`. |
| 🔒 `POST /api/wifi` | Form fields `ssid` and `password`. Returns 202 and connects in the background (about 1 s later when asked from the home network, so the answer gets out); follow progress with `/api/wifi/status`. Accepted from the hotspot and from the home network. The new network is saved only once joined; if a change asked from the home network fails, the robot rejoins the previous network, then opens its hotspot if that fails too ([ADR 0011](adr/0011-wifi-change-falls-back-to-the-previous-network.md)). |

### Interface files

`/` serves the Wi-Fi setup page while the robot is not on a Wi-Fi network, and the main screen once it is. The interface's files (`/app.js`, `/lang/en.json`, `/manifest.webmanifest`, …) are served gzip-compressed.

## Home Assistant (MQTT)

When enabled in Settings, the robot connects to an MQTT broker and announces itself with Home Assistant MQTT discovery. Setup is described in [Home Assistant](home-assistant.md). Topics use the robot's hostname, for example `catwandconnect/catwandconnect-salon`, written `<base>` below.

| Topic | Direction | Payload |
|-------|-----------|---------|
| `<base>/status` | robot → | `online` / `offline` (retained; `offline` is the last will) |
| `<base>/state` | robot → | `{"h":92,"v":88,"hs":90,"vs":90,"activity":"idle","play":"OFF","sm":10,"sp":60,"today":2,"sched":"ON","auto":"ON","next":1792771200}` (retained): positions in degrees, maximum speeds in °/s; `activity` as in `/ws` (`playing` during a Play session); `play` is `ON` while a Play session runs; `sm` is the Session duration in minutes; `sp` the speed slider (`playSpeed`) in whole percent; `today` the Play sessions started today, `null` while the Robot clock is unset; `sched` and `auto` the Schedule and Automatic sessions switches; `next` the Next Play session in seconds since 1970 UTC, `null` when unknown |
| `<base>/stow/set` | → robot | `PRESS` |
| `<base>/horizontal/position/set`, `<base>/vertical/position/set` | → robot | A number of degrees. The axis moves there at the Manual control speed, clamped into the Travel limits. |
| `<base>/horizontal/max_speed/set`, `<base>/vertical/max_speed/set` | → robot | A number of °/s. Validated like the Settings value. |
| `<base>/play_session/set` | → robot | `ON` starts a Play session for the Session duration, `OFF` stops it (Stow). A refused start (not calibrated, busy) is recorded in the Play session journal and the state is republished with `play` still `OFF`. |
| `<base>/play_session/event` | robot → | `{"event_type":"refused","source":"home_assistant_mqtt","reason":"busy"}` (not retained), one per new Play session journal event, for the Play session event entity. `event_type` and `reason` as `what` and `reason` in [`GET /api/journal`](#play-session-journal); `reason` is always there, `null` when none. |
| `<base>/speed/set` | → robot | The speed slider in percent, 10–100, like `playSpeed` × 100. Saved like the slider; other values are ignored. Every open page follows. |
| `<base>/schedule/set`, `<base>/automatic_sessions/set` | → robot | `ON` / `OFF`: the Schedule and Automatic sessions switches. No PIN, like the other MQTT commands. |
| `<base>/session_duration/set` | → robot | Whole minutes, 1–60. Saved once the robot is idle; other values are ignored. |
| `<base>/play_session/remaining` | robot → | The Play session time left in whole seconds, `0` when no session runs (retained). Sent when a session starts or ends, when its end moves (a new session started during one), on connection and when Home Assistant comes back online (`online` on `homeassistant/status`, which the robot subscribes to); not every second. The Play session end sensor's template adds it to Home Assistant's clock: the robot has no clock of its own. |
| `<base>/update` | robot → | `{"installed_version":"0.2.0-beta.3","latest_version":"0.2.0-beta.4","release_url":"https://…","title":"CatWandConnect firmware"}` (retained), for the Firmware update entity. `latest_version` is the one reported by `POST /api/update/available` when newer than the installed one, else the installed version (up to date, no `release_url`). There is no install command: the robot can't download. |
| `homeassistant/<component>/catwandconnect_<mac>/<object>/config` | robot → | Discovery messages (retained) for the Stow button, the six numbers (positions, maximum speeds, Speed, Session duration), the activity sensor, the Play session switch, the Firmware update entity, the Play session end sensor (`device_class: timestamp`), the Play session event entity, the Sessions today sensor, the Schedule and Automatic sessions switches and the Next Play session sensor (`device_class: timestamp`). |

Commands go through the Robot core like Manual control: Travel limits, speed limits and priorities apply, and Stow beats everything.