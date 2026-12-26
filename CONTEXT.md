# CatWandConnect

An open-source robot that plays with a cat by moving a toy wand. It runs on its own, with a dedicated interface served by the robot itself, and can optionally be connected to Home Assistant.

## Language

**CatWandConnect**:
The robot as a whole: the printed mechanism, its two servos and the ESP32 that drives them.
_Avoid_: Cat Playing Platform, Platform, Cat-Bot

**Standalone mode**:
The robot operating with no Home Assistant instance: all play logic and its user interface live on the robot.
_Avoid_: Offline mode

**Device interface**:
The user interface served by the robot itself, usable by people without Home Assistant.
_Avoid_: Web UI, app

**Axis**:
One of the wand's two motions, each driven by its own servo: **Horizontal** (left–right) and **Vertical** (up–down).
_Avoid_: Pan, tilt, X, Y

**Manual control**:
A person moving the wand directly, in real time, from the Device interface.
_Avoid_: Shake, jog

**Travel limits**:
The user-set minimum and maximum position of each axis, which the robot never exceeds whatever the source of the command, so the mechanism never hits anything.
_Avoid_: Endstops, butées

**Stow**:
Moving the wand to its rest position and stopping everything else. Takes priority over any other command.
_Avoid_: Park, home

**Stop button**:
An optional push button on the robot, wired between a GPIO and GND, that Stows the wand from any activity, without a phone. None by default; its pin is set in Settings → Hardware → Wiring. A convenience, not a safety device: it doesn't cut the servos' power.
_Avoid_: Emergency stop, kill switch, Stow button (that is the Device interface's and Home Assistant's)

**Minimum speed**:
The slowest speed of an axis under Manual control, at the bottom of the speed slider: the slowest it still moves smoothly. Set per axis, below the maximum speed.
_Avoid_: Crawl speed, low speed

**Speed range**:
An axis's speeds from its Minimum speed to its maximum speed. The main screen's speed slider moves within it.
_Avoid_: Speed limits (Travel limits are positions, not speeds)

**Speed tuning**:
The guided process in which the robot sweeps one axis between its Travel limits while the owner makes it faster or slower, then keeps that speed as the axis's Minimum speed or maximum speed. Distinct from Calibration, which sets positions: the Calibration wizard goes on with Speed tuning steps once the Travel limits are saved, but skipping or leaving them does not undo the Calibration.
_Avoid_: Speed calibration

**Acceleration tuning**:
The Speed tuning variant for an axis's maximum acceleration: the robot makes short back-and-forth moves at the axis's maximum speed, each from a stop, while the owner makes them snappier or softer, then keeps the value. The Calibration wizard runs it right after each axis's maximum speed.
_Avoid_: Accel calibration, ramp tuning

**Play session**:
The robot playing on its own for the Session duration: each Axis loops, independently of the other, through a move to a random position within its Travel limits at a random speed within its Speed range, then a pause within its Pause range. Ends with Stow when time is up, on Stop or on Stow; Manual control ends it at once, without Stow. Never resumes and does not survive a restart.
_Avoid_: Auto mode, automatic play, program, routine

**Pause range**:
How long an axis rests between two moves of a Play session: a minimum and a maximum in seconds (0–60), set per axis. 0 means non-stop.
_Avoid_: Delay, wait time, idle time

**Session duration**:
How long a Play session lasts, in minutes (1–60). Remembered for the next session.
_Avoid_: Timer, play time

**Play session journal**:
The robot's record of its last 50 Play session events (started, ended, stopped early, refused), each with when, its source (Device interface, Home Assistant over the MQTT connection or the Native integration, the Stop button, the Schedule) and, for a stop or a refusal, its reason. Kept in flash across restarts, with no personal data. Shown under Info → Journal, sent to Home Assistant as the Play session event entity, and counted by Sessions today (Play sessions started since local midnight).
_Avoid_: History, log (the log is the firmware's text lines), activity log

**Schedule**:
The robot starting Play sessions by itself at the owner's Time slots, set in Settings → Schedule. Its switch pauses every slot without deleting them. A slot starts only at its exact minute, with the robot calibrated and its Activity idle; a missed or refused one is skipped, never caught up. Waits while the Robot clock is unset.
_Avoid_: Timer, planner, programme, calendar

**Time slot**:
One entry of the Schedule, 8 at most: a local start time, the days of the week it runs, and its own duration (1–60 min) or the Session duration.
_Avoid_: Schedule (the whole), event, alarm

**Next Play session**:
When the next Time slot will start, leaving out those inside Quiet hours. Unknown when nothing will start (Schedule or Automatic sessions off, no slot) or while the Robot clock is unset.
_Avoid_: Next run, next event

**Automatic sessions**:
Play sessions the robot starts by itself, today from the Schedule; and the switch, on by default, that refuses them all. The guards below apply to them only, never to a start by hand (Device interface, API, Home Assistant and its automations).
_Avoid_: Auto mode, automatic mode

**Rest time**:
A guard of Automatic sessions: how long after any Play session none starts by itself (0–240 min, 30 by default, 0 = none).
_Avoid_: Cooldown, Pause range (between two moves of one session)

**Daily limit**:
A guard of Automatic sessions: none starts by itself once this many Play sessions, started by anyone, ran on the local day (0–50, 8 by default, 0 = none).
_Avoid_: Quota, cap

**Quiet hours**:
A guard of Automatic sessions: a daily time span, possibly across midnight, in which none starts by itself. Off by default. A session already running goes on.
_Avoid_: Night mode, do not disturb

**Robot clock**:
The robot's idea of the current time and UTC offset, given by the Device interface (the browser's time, on every page load) or by the Native integration (Home Assistant's, when it connects). With its time zone's offsets for the years to come, so local time stays right across summer-time changes (ADR 0017); the zone saved with the Schedule wins over the one of whoever sets the clock. Never from the internet (ADR 0013): the NTP time that NetBird and WireGuard need for their encryption doesn't set it. In memory only: unset after every boot until one of them sets it.
_Avoid_: RTC, NTP time, system time

**Calibration**:
The guided process in which the user sets each axis's Travel limits and the Stow position, then confirms the robot can sweep that envelope without hitting anything.
_Avoid_: Setup, homing

**MQTT connection**:
Connecting the robot to Home Assistant through an MQTT broker and MQTT discovery: the robot publishes its entities, Home Assistant's MQTT integration picks them up. Available since V1, kept alongside the Native integration.
_Avoid_: MQTT mode, legacy integration

**Native integration**:
The CatWandConnect Home Assistant integration (V2, installed from Home Assistant's Marketplace, HACS before Home Assistant 2026.11, from `vistorx/ha-catwandconnect`), which finds the robot on the network and talks to it directly, with no broker. Its bugs are reported in its own repository.
_Avoid_: HACS integration, custom component, add-on, app (an add-on/app is something else in Home Assistant)

**API version**:
The version number of the documented Device API contract (`docs/api.md`), starting at 1, returned by `GET /api/info` and announced in the robot's `_catwandconnect._tcp` mDNS service. Goes up only on a change that would break an existing integration; additive changes keep it. Distinct from the firmware version.
_Avoid_: Protocol version, firmware version (that is `version`)

**Remote access**:
Opening the robot's page away from home: the robot joins the owner's private network at his Remote access provider (a tailnet for Tailscale, a NetBird network for NetBird, the tunnel of his own server for WireGuard) as its own device, and his phone, with the provider's app, reaches it there. Off by default; the owner turns it on in Settings → Network with a key from his account (for WireGuard, a client configuration from his server), and turning it off disconnects the robot and forgets the key. The only connection the robot makes to the internet (ADR 0015).
_Avoid_: VPN (the mechanism, not the feature), cloud access, port forwarding, remote control

**Remote access provider**:
The service that runs the owner's private network and that the robot's client connects to: Tailscale (or the owner's own Headscale server), NetBird (NetBird cloud or the owner's own NetBird server), or the owner's own WireGuard server, which the robot reaches through one tunnel. The owner picks one at a time. The owner's account or server, not the project's.
_Avoid_: Headscale as a provider of its own (it is Tailscale with another server), VPN server, relay (a relay is the provider's fallback path when no direct one works), backend

**Camera address**:
The address of the owner's IP camera image (an MJPEG stream, a JPEG snapshot, or an RTSP stream), with the camera's optional login (user name and password), kept on the robot and set in Settings → Hardware → Camera with the PIN. The Device interface shows the image behind the joystick, through the Camera relay or, without it, loaded straight from the camera. Nothing is recorded and Home Assistant is not told the address. Personal data: hidden in the redacted Diagnostic report; the login is never sent back to a browser, logged or reported.
_Avoid_: Camera stream (it may be a snapshot), video feed, webcam, camera URL

**Camera search**:
The robot looking for the ONVIF cameras of the home network when the owner asks (Settings → Hardware → Camera), and reading the streams of the one they pick, to fill in the Camera address. Never through Remote access, never by itself. Experimental until it has worked with real cameras. What it finds is personal data: never logged or reported.
_Avoid_: Camera discovery (Discovery is how Home Assistant finds the robot), camera scan, ONVIF setup

**Camera relay**:
The robot fetching the camera's image on the home network, with the saved login, and passing it on to the Device interface (`/api/camera/stream`), so the image shows through Remote access too and the login never reaches a browser. Only on boards with PSRAM, for `http://` and `rtsp://` cameras, while a page shows the image, two phones at a time; the owner can turn it off (a login or `rtsp://` always relays). It never decodes or re-encodes: an RTSP camera's video is only repackaged. ADR 0016.
_Avoid_: Camera proxy, camera route, subnet route (the plan it replaced), restream, transcoding

## Hardware

**Mechanism**:
A printed mechanical design of the robot, identified by a Mark number (Mk1, Mk2, Mk3). Independent from firmware version numbers.
_Avoid_: Version, V1, V2 (reserved for firmware releases)

**Mk1**:
The first Mechanism, retired because its vertical servo overheated under load. Its files were removed from the repo; they remain in the Git history.

**Mk2**:
The second Mechanism, retired: reinforced with a 608 skateboard bearing and a 4 mm steel-ball track, with the electronics outside the robot. Its files were removed from the repo; they remain in the Git history.

**Mk3**:
The current and only Mechanism, standalone: the board and the power chain (USB-C PD trigger board, buck converter, wiring) sit inside the clamp's technical cavity, closed by a printed door, and a single USB-C connector powers the robot. Its two axes turn on servo horns: the rotor plate rides on 6 mm balls in the top plate's ball groove, and the arm carries a 608 bearing in its bearing holder.
_Avoid_: Mk2.5, standalone version

**Servo horn**:
The small plastic or metal arm supplied with a servo that fits on its output axis; the rotor plate and the arm each hold one, screwed into the servo's axis.
_Avoid_: Palonnier (in English text), servo arm (the arm is a printed part)

## Releases

**Release channel**:
Which firmware releases a user is offered: **Stable** (`vX.Y.Z`, the default) or **Beta** (`vX.Y.Z-beta.N` pre-releases, tested on real robots before going stable).
_Avoid_: Nightly, dev build, preview (a dev build is an untagged local or CI build, not a channel)

**Update channel**:
The Release channel a given robot follows: a robot setting (Settings → Robot → Firmware update), stored on the robot and kept across restarts and updates, so every phone and Home Assistant offer it the same versions. Never set, it is the channel of the firmware it runs (a `-beta` version is on Beta).
_Avoid_: Update track, branch

**Update feed**:
The file listing the newest version of each Release channel, its release notes and the OTA image per chip family: the web flasher's `channels.json` on GitHub Pages. The Device interface and the Native integration read it to offer a one-tap update; the robot never reads it itself (ADR 0012).
_Avoid_: Update server, manifest (the manifest is the web flasher's per-channel install file)

## Support

**Diagnostic report**:
The text the robot generates about itself to diagnose a problem: firmware version, chip, last reset reason, settings, Calibration, Wi-Fi, MQTT, Remote access and camera state, and recent log lines. Redacted (Wi-Fi name, IP and MAC addresses, broker address and credentials, the robot's address and names on the Remote access network, the owner's own Remote access server, Camera address and the camera's user name; never the camera's password) whenever it is sent to support.
_Avoid_: Crash report, dump, telemetry (the robot never sends anything by itself)

**Pending report**:
A problem described while the phone had no internet (on the hotspot), kept in the robot's flash with its redacted Diagnostic report until the owner sends or discards it once the robot is on their network. One at a time; never sent by itself.
_Avoid_: Queued report, outbox, offline report

**Support relay**:
A small online service that receives a Diagnostic report from the user's browser and creates the GitHub issue, so people without a GitHub account can report bugs. It holds the secrets the open-source firmware cannot.
_Avoid_: Backend, cloud, server (the robot has none)

**Device ID**:
A random 8-hex-digit identifier the robot draws once and keeps in flash, shown in the Diagnostic report so support can group the reports of one robot. Not personal data, unlike the MAC address, so it stays in the redacted report.
_Avoid_: Serial number, MAC, UUID