# Features

Everything the robot does, grouped by what you use it for. Each guide has the details.

## Play

- **Phone joystick.** Open the robot's page in any browser on your Wi-Fi and drag the joystick: the wand follows, and stops when you let go. Upright or sideways, and several phones can watch or play at once.
- **Speed slider.** Sets how lively the wand is, between each axis's minimum and maximum speed.
- **Play session.** Pick a duration (1 to 60 minutes) and tap **Start**: the robot plays with your cat on its own, with random moves and pauses within your limits, then Stows. Touch the joystick to take over; **Stop** or **Stow** ends it. It keeps going when you close the page. The robot must be calibrated first.
- **Schedule.** Play sessions start by themselves at up to 8 Time slots, each with its days and its duration. Set them in Settings → Schedule; the main screen shows when the next one starts.
- **Rules for automatic sessions.** They leave a Rest time after any session (30 minutes), stop at a Daily limit (8 sessions) and can respect Quiet hours. You can change or turn off each rule. Sessions you start yourself are never limited.
- **Play session journal.** Info → Journal lists the last 50 events (started, ended, stopped or refused, by what and why) and how many sessions started today.
- **Camera (optional).** Your own IP camera's image shows behind the joystick: MJPEG, JPEG, or RTSP in H.264. The robot can also search for the ONVIF cameras of your home network. RTSP and the search are experimental. See [Camera](camera.md).

<details markdown="1">
<summary>How the Schedule and the clock behave</summary>

- The robot has no clock of its own. It takes the time from your phone when you open its page, or from Home Assistant's Native integration when it connects.
- After a power cut, the Schedule waits until one of them gives it the time again. Until then, the journal shows how long ago things happened, and today's count is unknown.
- A Time slot starts at its exact minute, if the robot is calibrated and idle. A missed slot is skipped, never caught up; the journal says why.
- The time zone comes from your phone and can be changed in Settings → Schedule. The robot follows summer time by itself.
- One switch pauses the Schedule without deleting its slots, for the holidays. Another, **Automatic sessions**, blocks every session the robot would start by itself.

</details>

## Safety

- **Travel limits.** The wand never goes beyond the limits you set, whoever sends the command. Before Calibration, it stays in a safe range (60° to 120° on each axis).
- **Stow.** A big button, always visible, puts the wand back to its rest position. Nothing can interrupt it. The servos are then released, so they don't buzz or heat up.
- **Stop button (optional).** A push button on the robot that Stows the wand without a phone. It is a convenience, not an emergency stop: it doesn't cut the servos' power. See [Stop button](wiring.md#stop-button).
- **Stops if your phone drops out.** With no news from the phone for half a second, the wand stops.
- **Smooth motion.** Soft starts and stops, and no jump at power-up: the wand slowly returns to its Stow position.
- **Settings PIN (optional).** Guests can play and Stow, but changing the settings or the firmware asks for the PIN.

## Setup

- **Install from the browser.** The [web flasher](https://vistorx.github.io/CatWandConnect/flasher/) picks the right firmware for your board. See [Install the software](install.md).
- **Wi-Fi in two ways.** From the web flasher, or from the robot's own hotspot. You can also use the robot without Wi-Fi, from its hotspot.
- **Never lost.** If your network disappears, the hotspot comes back. Moving the robot to another network that doesn't work brings it back to the previous one.
- **Calibration wizard.** Step by step, you set the Travel limits, the Stow position, then each axis's speeds and acceleration while the robot shows them. You can redo any of them later in Settings → Motion.
- **Your wiring.** Choose the servos' pins, reverse an axis or adjust how far a servo turns in Settings → Hardware → Wiring.

## Everyday use

- **Updates in one tap.** The main screen says when a new version is out, and **Update** installs it over Wi-Fi. Settings and Calibration are kept, and a failed update leaves the current firmware running. Each robot follows the Stable or the Beta channel.
- **Remote access (optional).** Open the robot's page away from home, over a private network of your own: Tailscale, NetBird, or your own WireGuard or Headscale server. Needs a board with PSRAM. See [Remote access](remote-access.md).
- **Make it yours.** Name the robot (its address and its hotspot follow), pick the page's colour, use it in English or French, and add it to your phone's home screen.
- **Several robots.** Each one has its own address, like `http://catwandconnect-3f9a.local/`.

## Home Assistant and other tools

- **Home Assistant (optional).** Control the robot, see its activity and its next session, and use it in automations, through the Native integration or MQTT. Each has a ready-made dashboard. See [Set up Home Assistant](home-assistant.md).
- **Open API.** Everything the page does is available to your own scripts over HTTP, WebSocket and MQTT. See [Device API](api.md).

## Help

- **Help page.** Settings → Robot → Help takes you to Discord, or prepares a bug report for you to check, then sends it with or without a GitHub account.
- **Diagnostic report.** The Info page has a ready-made report on the robot's state. Your Wi-Fi name, addresses and other personal details are hidden in it.
- **Nothing is sent by itself.** A problem you describe on the setup hotspot is kept on the robot until you send it.

More in [Getting help](../SUPPORT.md).

## Hardware

- **Boards:** ESP32, ESP32-S3 and ESP32-C3 ([Which board?](bom.md#which-board)). ESP8266 boards are not supported ([ADR 0008](adr/0008-no-esp8266-support.md)).
- **Mechanism:** the Mk3, with two MG996R servos. The electronics fit inside and a single USB-C connector powers it.

## Planned

- **Bluetooth control.**
