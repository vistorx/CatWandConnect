# Changelog

What changed in each CatWandConnect firmware version, for owners. Update from your robot: **Settings → Robot → Firmware update** with the `catwandconnect-<chip>-ota.bin` file of the version; settings and Calibration are kept. New robot: the [web flasher](https://vistorx.github.io/CatWandConnect/flasher/).

Beta versions get new features first, to be tested on real robots; stable versions are for everyone.

## Unreleased

## 0.3.0-beta.4 - 2026-12-30

**Bring your own camera, and rely on your robot far from the router.** On an ESP32-S3 with PSRAM, the robot now takes RTSP cameras, the kind most brands sell, without another computer, and every board can look for the cameras of your home network by itself. Firmware updates get through a weak Wi-Fi, and the robot's page reconnects quickly after a restart. The new camera features are experimental: tell us how yours does.

### Highlights

- **RTSP cameras, without another computer (experimental).** Most brand cameras only give an `rtsp://` address. On an ESP32-S3 with PSRAM, paste it in Settings → Hardware → Camera: the robot passes the camera's H.264 video on to your phone, at home and through Remote access. It has only been tried with test servers, not with real cameras yet: whether yours works or not, please send us the Diagnostic report with its brand and model. H.265 cameras still need go2rtc. See [RTSP cameras](https://vistorx.github.io/CatWandConnect/camera/#rtsp-cameras).
- **Cameras with a Digest login.** Many cameras refuse the simple login the robot used so far: it now answers the safer Digest login too, for MJPEG and JPEG cameras as well.
- **Search for your camera (experimental).** Settings → Hardware → Camera has a **Search for cameras** button: the robot lists the ONVIF cameras of your home network, shows their streams and fills in the address for you. It was only tested with simulated cameras, no real one yet: if it doesn't find or read yours, type the address by hand as before, and send us the Diagnostic report with your camera's brand and model. See [Camera](https://vistorx.github.io/CatWandConnect/camera/#let-the-robot-search).

### Fixes

- **The robot's page no longer freezes after a restart.** When the robot restarted or lost its Wi-Fi, an open page kept saying *Connected* with old positions for up to a minute. It now notices within about 10 seconds and reconnects by itself.
- **Updates over a weak Wi-Fi.** The robot dropped an update as soon as nothing arrived for 3 seconds, which happens often far from the router. It now waits up to 20 seconds for the rest. This helps from the update after this one: to install this version, move the robot closer to the router if the upload stops.

### Update

Tap **Update** on the robot's page (Beta channel), or install `catwandconnect-<chip>-v0.3.0-beta.4-ota.bin` from this release in Settings → Firmware update. Settings and Calibration are kept.

### Known issues

- RTSP cameras and the camera search were only tested with simulated cameras. RTSP video runs on a real ESP32-S3, for two viewers at once and through Tailscale; over UDP and on an iPhone, it has not been tested on a real board yet.
- The Schedule starts and ends Play sessions on real boards, but it has not been tested on a built robot yet.
- The Stop button has not been tested with a real button, and the printed parts have no hole for it yet.
- WireGuard was tested on a real ESP32-S3 against a test peer, not with a real server yet. Headscale has not been tested yet.
- The camera image through the robot was tested with one camera, in short streams; long viewing has not been tested yet.
- NetBird connects on a real ESP32-S3, but opening the robot's page from a phone through it has not been tested yet.
- The ESP32-S3 board recommended for Remote access does not fit in the Mk3 body yet.
- The ESP32-C3 build is tested in CI, not yet on a real board.

## 0.3.0-beta.3 - 2026-12-22

**Play with your cat from anywhere, and at the times you choose.** The robot can now start Play sessions by itself on a Schedule. On an ESP32-S3 with PSRAM, the camera image now goes through the robot, so it shows away from home too, even with a camera that asks for a password. Remote access also works with NetBird or your own server, and the robot's page gets a computer layout and the colour you like.

### Highlights

- **Play sessions on a Schedule.** Your robot now plays with your cat by itself at the times you choose: up to 8 Time slots in Settings → Schedule, each with its days and its duration, and a switch that pauses them all while you are away. After a power cut, open the robot's page once so it knows the time again (Home Assistant's Native integration does it for you, from its next version).
- **Rules for your cat's wellbeing.** Sessions the robot starts by itself leave a Rest time after any session (30 minutes), stop at a Daily limit (8 a day) and can respect Quiet hours. Change or turn off each rule as you like; sessions you start yourself are never limited.
- **The Schedule in Home Assistant.** New *Schedule* and *Automatic sessions* switches and a *Next Play session* sensor, over MQTT and with the Native integration (its next version), and on the ready-made dashboards: copy them again to get them.
- **A Stop button on the robot (optional).** Wire a small push button and choose its pin in Settings → Hardware → Wiring: one press Stows the wand at once, without a phone. It is a convenience, not an emergency stop: it doesn't cut the servos' power. See [Stop button](https://vistorx.github.io/CatWandConnect/wiring/#stop-button).
- **Remote access with your own server.** You run a WireGuard server, on your router or elsewhere? Paste a client configuration made for the robot, no account needed. You run Headscale? The robot uses it instead of Tailscale's server. Both need a board with PSRAM. See [WireGuard](https://vistorx.github.io/CatWandConnect/remote-access/#with-your-own-wireguard-server) and [Headscale](https://vistorx.github.io/CatWandConnect/remote-access/#with-tailscale-and-your-own-headscale-server).
- **Pick your colour.** Settings → Robot → Interface colour turns the robot's page blue, green, purple, pink or teal; orange stays the default. Each phone keeps its own choice.
- **The camera on a computer.** In a wide window, the camera image now takes most of the screen with the joystick in its corner, and the controls sit in a column beside it.
- **Full screen with one tap.** With the camera on, a rotate button in the corner of the image turns the view full screen sideways, and back upright (Android; on an iPhone, it reminds you to turn the phone).
- **Your camera away from home, and cameras with a password.** On an ESP32-S3 with PSRAM, the robot now fetches the camera's image and passes it on to your phone: it shows through Remote access too, and a camera that asks for a user name and password works, with the login kept on the robot (never shown on the page or in reports). Two phones at a time; other boards keep loading the image straight from the camera. See [Camera](https://vistorx.github.io/CatWandConnect/camera/#through-the-robot-or-straight-from-the-camera).
- **Remote access with NetBird.** Prefer NetBird to Tailscale, or run your own NetBird server? Settings → Network → Set up remote access now asks which service you use, and walks you through NetBird's account, setup key and phone app (NetBird cloud, or your server's address). Everything goes through NetBird's relay, up to 8 devices; Tailscale stays the simplest choice; the camera image works with all of them. Like Tailscale, it needs a board with PSRAM. See [Remote access](https://vistorx.github.io/CatWandConnect/remote-access/).

### Fixes

- **Safer firmware updates.** An empty update request could restart the robot without the Settings PIN: it is now refused. After an interrupted upload, you can try again without restarting the robot.
- **The camera image comes back by itself.** When it stops, the main screen says why and keeps trying, without a reload.
- **Sessions today counts every session**, even on days with more than about 25 of them.

### Update

Tap **Update** on the robot's page (Beta channel), or install `catwandconnect-<chip>-v0.3.0-beta.3-ota.bin` from this release in Settings → Firmware update. Settings and Calibration are kept.

### Known issues

- The Schedule starts at the right times on a real ESP32-S3, but no whole Play session has been started by it on a built robot yet.
- The Stop button has not been tested with a real button, and the printed parts have no hole for it yet.
- WireGuard was tested on a real ESP32-S3 against a test peer, not with a real server yet. Headscale has not been tested yet. Tell us how it goes.
- NetBird connects on a real ESP32-S3, but opening the robot's page from a phone through it has not been tested yet.
- The camera image through the robot was tested with one camera, in short streams; long viewing has not been tested yet.
- The ESP32-S3 board recommended for Remote access does not fit in the Mk3 body yet.
- The ESP32-C3 build is tested in CI, not yet on a real board.

## 0.3.0-beta.2 - 2026-12-16

**Watch your cat while you play, and set up Remote access in a few taps.** Add your IP camera and its image shows behind the joystick. Remote access gets a step-by-step setup with a QR code, and now runs on an ESP32-S3 with PSRAM: on a classic ESP32 it no longer crashes the robot.

### Highlights

- **See your cat while you play.** Add your IP camera's address in Settings → Hardware → Camera, and its image shows on the main screen with the joystick on top: play from another room and watch where the wand goes. Hold the phone sideways for a full-screen view; a button switches back to the joystick alone. Your phone loads the image straight from the camera: the robot only keeps the address, nothing is recorded, no sound, nothing leaves home. RTSP cameras work through go2rtc, and the Home Assistant dashboards get a camera card. See the [Camera guide](https://vistorx.github.io/CatWandConnect/camera/).
- **Which board for which use.** The parts list now says which board to pick: any ESP32 for home and Home Assistant, an ESP32-S3 with 8 MB of PSRAM (N16R8 or N8R8) for Remote access. The ESP32-S3 firmware now uses that PSRAM. See [Which board?](https://vistorx.github.io/CatWandConnect/bom/#which-board).
- **Remote access in a few taps.** Settings → Network → Set up remote access walks you through the Tailscale account, the key and the phone app, then shows your robot's remote address with a QR code to scan. The main screen warns you two weeks before the robot's key expires, and says what to do. Needs a board with PSRAM, like Remote access itself.

### Fixes

- **Remote access no longer crashes a robot without PSRAM.** On a classic ESP32, turning Remote access on made the robot restart in a loop: the Tailscale client and the robot don't fit in its memory together. Remote access now needs a board with PSRAM, such as an ESP32-S3 with 8 MB of PSRAM (N16R8 or N8R8); on other boards Settings says so and it stays off, even if you had turned it on. See [Which board?](https://vistorx.github.io/CatWandConnect/bom/#which-board).

### Update

Tap **Update** on the robot's page (Beta channel), or install `catwandconnect-<chip>-v0.3.0-beta.2-ota.bin` from this release in Settings → Firmware update. Settings and Calibration are kept. If you turned Remote access on with 0.3.0-beta.1 on a classic ESP32 and the robot keeps restarting, reinstall it over USB with the [web flasher](https://vistorx.github.io/CatWandConnect/flasher/) (Beta channel): your settings stay, and Remote access stays off.

### Known issues

- Remote access and the PSRAM ESP32-S3 build have not run on a real ESP32-S3 yet: this beta is where they get tested.
- The camera has not been tested with a real camera yet.
- The ESP32-C3 build is tested in CI, not yet on a real board.

## 0.3.0-beta.1 - 2026-12-11

**Reach your robot from anywhere.** Turn on Remote access, paste a Tailscale key, and the robot's page opens on your phone away from home, over your own private network. Home Assistant gets the speed slider and a record of every Play session, and everything wears a new look.

### Highlights

- **Remote access with Tailscale.** Turn on Remote access in Settings → Network, paste an auth key from your free Tailscale account, and reach the robot from your phone with the Tailscale app, wherever you are. Settings shows whether it is connected and its address. Off unless you turn it on; turning it off makes the robot forget the key. See the [Remote access guide](https://vistorx.github.io/CatWandConnect/remote-access/).
- **The speed slider in Home Assistant.** A new *Speed* number (`number.catwandconnect_speed`) is the main screen's speed slider: change how fast the wand moves, joystick card included, and see it follow when someone moves it on the robot's page. The ready-made dashboards have it next to the joystick: copy them again to get it.
- **Play session journal.** Settings → Robot → Info → Journal shows the last 50 Play sessions: when each started, ended or was stopped (and by what), the starts the robot refused and why, where it came from (your phone or Home Assistant), and how many sessions your cat had today. The robot takes the time from your phone or from Home Assistant; it still never connects to the internet.
- **Play sessions in Home Assistant.** Over MQTT, a *Play session* event fires on each start, end, stop and refusal, a *Sessions today* sensor counts today's sessions, and *Play session end* shows when the running session ends ("in 7 minutes").
- **A new look.** A new icon (a wand and its feather) and orange colours on the robot's page, the website, the web flasher and Home Assistant. Add the robot to your home screen again to get the new icon there.
- **A newer ESP32 core under the hood.** The firmware now runs on Arduino-ESP32 3.x (ESP-IDF 5), the base remote access needs.
- **Better guides on the website.** A five-step build (print, electronics, software, assembly, Home Assistant) with videos and a photo for each step, a full parts list with screw and wire lengths, the Mk3 as the only Mechanism with its CAD sources, a **Robot page** button on the Home Assistant dashboards, and a Join the Discord button.

### Update

Tap **Update** on the robot's page (Beta channel), or install `catwandconnect-<chip>-v0.3.0-beta.1-ota.bin` from this release in Settings → Firmware update. Settings and Calibration are kept. This version moves to a new ESP32 core: if the update fails, reinstall it over USB with the [web flasher](https://vistorx.github.io/CatWandConnect/flasher/) (Beta channel), your settings stay.

### Known issues

- Remote access has not run on a real robot yet: this beta is where it gets tested.
- The ESP32-S3 and ESP32-C3 builds are tested in CI, not yet on real boards.

## 0.2.1 - 2026-10-16

**Several robots on one network, and a step-by-step build guide.** A new robot gets its own `.local` address, and the wiring guide now walks you through a USB-C powered build.

### Highlights

- **Several robots on one network.** A new robot that keeps the default name answers at its own address, like `catwandconnect-3f9a.local` (shown at the end of setup and in Settings), so two robots no longer clash. Robots already set up keep `catwandconnect.local`, and Home Assistant entities don't change.
- **Step-by-step electronics build.** The wiring guide now walks through the reference build: solder the power boards, check the voltages, then wire both servos and the board on the table with two lever connectors (Wago 221 style) and cut servo extension cables, ready for a first test. The parts list gains those two items.
- **Power it from a USB-C charger.** The wiring guide now shows the USB-C power chain (a 30–45 W charger, a PD trigger board set to 20 V, a buck converter set to 5 V), how to set it up safely, and example parts.
- **Stronger servo option.** The wiring guide now links example MG996R servos and the sturdier DS3218 upgrade (180° version, pulse range and power notes).

### Update

Tap **Update** on the robot's page, or install `catwandconnect-<chip>-v0.2.1-ota.bin` from this release in Settings → Firmware update. Settings and Calibration are kept, and a robot already set up keeps its address.

### Known issues

- The ESP32-S3 and ESP32-C3 builds are tested in CI, not yet on real boards.

## 0.2.0 - 2026-10-16

**The robot plays on its own, and it lives in Home Assistant.** Start a Play session and the wand hunts like prey, then puts itself away. Connect it to Home Assistant without MQTT, set it up in one guided Calibration, and update it in one tap.

### Highlights

- **Play session.** 1 to 60 minutes: each axis moves to random spots within your Travel limits, at random speeds, with short random pauses (0 to 2 s by default), never in step with the other. Touch the joystick to take over at any time.
- **Native Home Assistant integration.** Install [`vistorx/ha-catwandconnect`](https://github.com/vistorx/ha-catwandconnect) from HACS (Home Assistant 2026.10 or later): Play session, duration, Stow, positions, speeds, a joystick card and firmware updates, live within a second, no broker. The MQTT connection stays, now with the Play session too. The [Home Assistant guide](https://vistorx.github.io/CatWandConnect/home-assistant/) presents both, each with a ready-made dashboard.
- **One guided Calibration.** After the limits, the wizard sweeps each axis so you pick its minimum and maximum speed, then lets you feel the acceleration with Snappier or Softer. Also in Settings → Motion → Tune speeds and acceleration.
- **Update in one tap.** When a new version is out, the robot's page says so and installs it, on the Stable or Beta channel you choose. Home Assistant shows it too, and the Native integration installs it. The robot itself still never goes on the Internet.
- **Change Wi-Fi from Settings.** Settings → Network shows the network, IP and `.local` address, with **Change Wi-Fi network**. A wrong password sends the robot back to the network it was on.
- **On your home screen.** On a phone, the robot's page offers its permanent `.local` address, then shows how to add it to your home screen so it opens like an app.
- **Project website in English and French** at <https://vistorx.github.io/CatWandConnect/>: one page per step, from printing the parts to Home Assistant.
- **For scripts and integrations:** API version 1, `_catwandconnect._tcp` announcement, `POST /api/position`. See the [Device API](https://vistorx.github.io/CatWandConnect/api/).

### Update

From 0.1.0: install `catwandconnect-<chip>-v0.2.0-ota.bin` from this release in Settings → Firmware update. From a 0.2.0 beta: tap **Update** on the robot's page. Settings and Calibration are kept. To set the acceleration on a robot calibrated before, open Settings → Motion → Tune speeds and acceleration.

### Known issues

- Home Assistant may not show the robot under *Discovered* ([#175](https://github.com/vistorx/CatWandConnect/issues/175)). Add it by hand: Settings → Devices & services → Add integration → CatWandConnect, and type the robot's address.
- Two robots that both keep the default name share `catwandconnect.local`: give each one its own name in Settings → Robot.
- The ESP32-S3 and ESP32-C3 builds are tested in CI, not yet on real boards.

## 0.2.0-beta.5 - 2026-10-16

**Your robot, one tap away.** Open its page on your phone and it shows you how to put it on your home screen, at an address that doesn't change. And Home Assistant should now find it on its own.

### Highlights

- **Found on its own by Home Assistant.** The robot's Wi-Fi no longer dozes between packets, so it answers Home Assistant's discovery and shows up under Discovered more reliably. Its page and the joystick respond faster too.
- **Your robot on your home screen.** The first time you open the robot's page on an iPhone or Android phone, a short tip shows how to add it to your home screen so it opens like an app. Find it again any time in Help.
- **The robot's permanent address first.** Open the robot's page by its IP address and it offers to switch to its `.local` address, which keeps working when your router changes the IP, before you add it to your home screen. The home-screen tip is now also in Settings → Robot.

### Update

Your robot's page offers this version: tap **Update** on the banner, or Settings → Robot → Firmware update. Your settings and Calibration are kept.

## 0.2.0-beta.4 - 2026-10-15

**Updates in one tap.** No more downloading files from GitHub: when a new version is out, your robot's page tells you and installs it for you. Pick Stable or Beta once, the robot remembers.

### Highlights

- **Update in one tap.** When a new version is out, the robot's main screen says so, with what's new and an **Update** button: your phone downloads the right file and installs it. Installing a file by hand is still there, in Settings → Robot → Firmware update.
- **Stable or Beta, your choice.** Choose the Update channel in Settings → Robot → Firmware update. The robot remembers it across restarts and updates; it starts on the channel of the version you installed.
- **Updates in Home Assistant.** With the Native integration (0.2.0 or later), a **Firmware** entity shows the installed and latest versions, and **Install** updates the robot from Home Assistant. With the MQTT connection, the Firmware entity shows when an update is out. Both ready-made dashboards show a Firmware badge when there is one.
- **Your robot stays private.** The robot still never goes on the Internet: your phone or Home Assistant checks for updates and brings the file.

### Update

This is the last update you install by hand: download `catwandconnect-<chip>-v0.2.0-beta.4-ota.bin` from the release and install it in Settings → Robot → Firmware update. From then on, the robot's page offers the next ones by itself. Settings and Calibration are kept.

## 0.2.0-beta.3 - 2026-10-14

**Set up a new robot in one go, and feel every setting before you keep it.** The Calibration wizard now goes on after the limits: it sweeps each axis so you pick its minimum and maximum speed, then makes short moves while you tap Snappier or Softer to set its acceleration. No more guessing numbers.

### Highlights

- **Calibration sets the speeds.** After saving the limits, pick each axis's minimum and maximum speed with Faster and Slower while the wand sweeps, or skip to keep the current one.
- **Feel the acceleration.** Right after each maximum speed, the wand makes short moves while you tap Snappier or Softer, so you choose how sharply it starts and stops. Also in Settings → Motion → Tune speeds and acceleration.
- **Change the robot's Wi-Fi from Settings.** Settings → Network shows the network, the robot's IP address and its `.local` address, with a **Change Wi-Fi network** button. A wrong password sends the robot back to the network it was on, so it never disappears.
- **Livelier Play sessions out of the box.** Default pauses are now 0 to 2 s on both axes, so the wand rests less. Pauses you already set are kept.
- **Home Assistant dashboards, upgraded.** The ready-made dashboards get a big Play session button (tap to start, tap again to stop), and the Native integration's adds the joystick (integration 0.1.1 or later). Screenshots of both are in the [Home Assistant guide](https://vistorx.github.io/CatWandConnect/home-assistant/).
- **Robot not under *Discovered*?** The guide now covers Home Assistant in a virtual machine (use a bridged network adapter) and how to check whether it hears the robot.

### Update

Update by OTA from 0.2.0-beta.2, 0.2.0-beta.1 or 0.1.0: settings and Calibration are kept. To set the new acceleration on an already calibrated robot, open Settings → Motion → Tune speeds and acceleration, or run the Calibration again.

## 0.2.0-beta.2 - 2026-10-14

**Home Assistant without MQTT.** The new CatWandConnect integration for Home Assistant finds your robot on the network by itself: click **Add**, and the Play session, Stow, positions and speeds are on your dashboard. No broker, no extra user, live updates within a second.

### Highlights

- **Native Home Assistant integration.** Install it from HACS ([`vistorx/ha-catwandconnect`](https://github.com/vistorx/ha-catwandconnect)), and the robot shows up under *Discovered*. Type the Settings PIN only if you set one. Needs Home Assistant 2026.10 or later.
- **The MQTT connection stays.** Already running MQTT? Nothing changes. The [Home Assistant guide](https://vistorx.github.io/CatWandConnect/home-assistant/) now presents both ways side by side, each with a ready-made dashboard to copy and paste.
- **Clearer docs, one topic per page.** Print the parts, assemble, wire, install, then connect to Home Assistant, in order, in English and French.
- **For scripts and integrations:** the API is versioned (version 1), the robot announces itself as `_catwandconnect._tcp`, and `POST /api/position` moves an axis to an angle. See the [Device API](https://vistorx.github.io/CatWandConnect/api/).

### Update

Update by OTA from 0.2.0-beta.1 or 0.1.0. If you use the MQTT connection, keep it or switch to the Native integration, but not both for the same robot.

## 0.2.0-beta.1 - 2026-10-14

**The robot plays on its own.** Start a Play session and the wand hunts like prey for the time you choose, then puts itself away.

### Highlights

- **Play session.** 1 to 60 minutes. Each axis moves to random spots within your Travel limits, at random speeds, with random pauses, never in step with the other. Touch the joystick to take over at any time.
- **Play session in Home Assistant.** A switch to start or stop it, and a number for its duration, through the MQTT connection.
- **Speed tuning.** Settings → Motion → Tune speeds: the robot sweeps an axis while you tap Faster or Slower, so you find the fastest speed before it shakes and the slowest before it stutters.
- **Minimum speed per axis.** The speed slider now runs from each axis's minimum to its maximum, for smooth slow moves.
- **Project website in English and French** at <https://vistorx.github.io/CatWandConnect/>, with search, the Mk2 video and a ready-made Home Assistant dashboard.

## 0.1.0 - 2026-10-13

**First stable release.** An ESP32 drives a wand on two servos, controlled from your phone or Home Assistant.

### Highlights

- **Setup:** install from the web flasher, Wi-Fi over USB or through the robot's own hotspot, or continue without Wi-Fi.
- **Phone interface** in English and French: joystick with speed control, Stow, optional Settings PIN, home-screen icon.
- **Calibration wizard** with Travel limits and "Reverse this axis"; settings in four tabs; firmware updates over the air.
- **Home Assistant over MQTT:** Stow, positions, maximum speeds and Activity.
- **Help built in:** a redacted Diagnostic report, and "Send to support" files an issue without a GitHub account, followed on [Discord](https://discord.gg/Rbqge3v9dk).

Tested on a classic ESP32 (125/125 checklist items). ESP32-S3 and ESP32-C3 are built and tested in CI, not yet on real hardware.

Earlier betas (0.1.0-beta.1 to beta.6): see the [GitHub releases](https://github.com/vistorx/CatWandConnect/releases).