# Physical acceptance checklist

Checks that need the real robot, run before each release on a Mk3 Mechanism. The automated tests cover the Robot core; everything here is the hardware and network around it. Note the board, chip and firmware version you tested with. Each ticket that adds behaviour tests can't cover adds its section here.

Keep a serial monitor open (`pio device monitor` in `firmware/`) to read the `[wifi]` log lines.

## Wi-Fi provisioning

Start each section from a board with no saved Wi-Fi: erase it with `pio run -e <chip> -t erase`, then flash it.

### Improv over USB

- [ ] Flash the board with the web flasher (or with PlatformIO, then open the web flasher and connect to the board). It offers "Connect to Wi-Fi" and shows the device as CatWandConnect with the right version.
- [ ] The client lists nearby networks.
- [ ] Entering a wrong password reports "unable to connect", and the robot opens its hotspot.
- [ ] Entering the right credentials connects, and the client shows a link to the robot's address. The link opens the robot's page.
- [ ] Rebooting the board (unplug and replug) reconnects without asking again.

### Hotspot and setup page

- [ ] With no saved Wi-Fi, a `CatWandConnect-XXXX` network appears within a few seconds of power-up.
- [ ] Joining it from a phone opens the setup page automatically, on both iOS and Android. If not, `http://192.168.4.1/` opens it.
- [ ] The setup page lists nearby networks, strongest first and preselected, with a lock on secured ones. Tapping one fills the network name; "Rescan" searches again; a hidden network can still be typed.
- [ ] On the setup page, "Continue without Wi-Fi" opens the main screen through the hotspot; the joystick and Settings work, and Settings → Network → Wi-Fi → "Connect to Wi-Fi" brings the setup page back.
- [ ] A wrong password shows "Could not connect" and the hotspot stays up.
- [ ] The right password shows "Connected" with the robot's address. The hotspot disappears about 30 s later.
- [ ] Rebooting reconnects to that network without the hotspot.

### Change Wi-Fi network (from Settings)

Needs a second 2.4 GHz network (a phone's personal hotspot works).

- [ ] On the home Wi-Fi, Settings → Network → Wi-Fi shows the network name, the IP address (same as the Info page) and `http://<hostname>.local/`, with **Change Wi-Fi network**. "Connect to Wi-Fi" is not shown.
- [ ] **Change Wi-Fi network** shows the warning (address may change, falls back to the current network, then the hotspot) with Continue and Cancel; Cancel hides it.
- [ ] With a settings PIN set, connecting from the setup page asks for the PIN first; Cancel leaves the robot on its network.
- [ ] Continue opens the setup page saying which network the robot is on, without "Continue without Wi-Fi", preselecting the strongest other network, with "Back to Settings".
- [ ] A wrong password for the second network: the page says it is going back, then "back on <home network>, nothing changed" within about a minute; the serial log shows `back to the saved network`; the robot answers at its usual address and no hotspot appears.
- [ ] The right password: the robot joins the second network (serial log `connected`); after joining that network the phone opens it at the IP shown and at `<hostname>.local`. Home Assistant (MQTT or Native) reconnects there if reachable.
- [ ] Rebooting keeps the second network. Changing back to the home network the same way works.
- [ ] With the home router switched off right after a wrong password, the robot opens its `CatWandConnect-XXXX` hotspot after the rejoin attempt (about 40 s), and joining it brings back the setup page.

### Name and recovery

- [ ] From a computer or phone on the home network, the robot's `.local` address shown at the end of setup (`http://catwandconnect-XXXX.local/` with the default name) opens the robot's page.
- [ ] Two freshly flashed robots that keep the default name, on the same network, each open at their own `catwandconnect-XXXX.local` address.
- [ ] A robot that answered at `catwandconnect.local` before updating to 0.2.1 still answers there after the update, and its Home Assistant entities are unchanged.
- [ ] Switching the router off: within about a minute the hotspot reappears.
- [ ] Switching the router back on: within about 2 minutes, with no phone on the hotspot, the robot rejoins the home network and the hotspot disappears.
- [ ] Changing the router password: the hotspot appears, and the new password can be entered on the setup page.

## Manual control

Wire the servos to the default pins: GPIO 18 (Horizontal) and 19 (Vertical) on ESP32, GPIO 4 and 5 on ESP32-S3 and ESP32-C3. Power the servos from their own 5 V supply, sharing ground with the board.

- [ ] At power-up, both servos move to the middle position (90°) and hold it.
- [ ] `http://catwandconnect.local/` opens the main screen on a phone, showing "Connected" and both positions.
- [ ] Dragging the joystick moves the wand smoothly in the dragged direction. A small drag moves it slowly; a full drag moves it at full speed.
- [ ] The positions on screen follow the wand.
- [ ] Letting go stops the wand within a fraction of a second.
- [ ] Holding the joystick at full deflection in each direction: the wand stops at the default Travel limits (60°–120°) and never hits the Mechanism.
- [ ] While moving, switching off the phone's Wi-Fi or closing the tab stops the wand within about a second.
- [ ] A second phone on the main screen sees the positions move too.
- [ ] The page is usable on a phone in portrait orientation, without zooming or scrolling the joystick off screen.
- [ ] In landscape, the joystick, positions, speed slider and Stow fit on screen without scrolling; dragging the joystick never scrolls the page.

## Speed and settings

- [ ] The speed slider changes how fast the joystick moves the wand. At 10 % the wand moves at the minimum speed; at 100 % it reaches the maximum speed.
- [ ] Moving the slider on one phone updates it on a second phone.
- [ ] In Settings, lowering the Horizontal maximum speed slows only the horizontal motion.
- [ ] Lowering the acceleration makes starts and stops visibly softer; raising it makes them snappier, without the Mechanism jerking or skipping.
- [ ] Entering 5 °/s as the maximum speed shows an error and keeps the previous value.
- [ ] Setting the Horizontal minimum speed to 20 °/s makes the slider's 10 % move the wand noticeably faster than before; a minimum equal to the maximum shows an error.
- [ ] After updating from 0.1.0 by OTA, settings and Calibration are kept, and each minimum speed is a tenth of its maximum.
- [ ] Settings → Motion → Tune speeds and acceleration, Horizontal maximum: the wand sweeps smoothly between the Travel limits and the vertical axis stays still. Faster/Slower change the sweep speed within a second; the number shown matches what you see.
- [ ] Keep this speed saves it (Settings → Motion shows it) and Stows; Cancel, Stow from another phone or Home Assistant, and touching the joystick all end the tuning and keep the previous value.
- [ ] Tuning the minimum speed of an SG90 axis: at 2–4 °/s the motion visibly jerks; the kept value makes the speed slider's 10 % smooth.
- [ ] Settings → Motion → Tune speeds and acceleration, Horizontal acceleration: the wand makes short back-and-forth moves around the middle of its travel, pausing at each end, and the vertical axis stays still. Snappier makes starts and stops visibly sharper, Softer visibly gentler; Keep this acceleration saves it (Settings → Motion → Acceleration shows it) and Stows; Cancel, Stow and the joystick keep the previous value.
- [ ] After a power cycle, the slider and Settings values are kept.

## Play session

Use the Play session block under the speed slider on the main screen.

- [x] Before Calibration, Start shows "Run Calibration first" with a Calibrate link, and nothing moves.
- [x] − and + change the duration by one minute, within 1–60. After a page reload, and on a second phone, the last duration chosen is shown.
- [x] Once calibrated, Start moves both axes on their own rhythm: they rarely start or stop together, small hops happen, and the wand never passes the Travel limits.
- [x] While it plays, the button reads Stop and the time left counts down smoothly, second by second; a second phone shows the same session and time left.
- [x] In Settings → Motion, set both Pause ranges to 0–0 s and save: the wand never stops moving during a session. A minimum above the maximum shows an error and keeps the previous values.
- [x] A 1-minute session Stows by itself after a minute; Stop and the Stow button end it with Stow without finishing the current move, and the block goes back to Start.
- [x] Touching the joystick during a session gives control at once, without Stow, and the block goes back to Start.
- [x] Closing the page does not stop the session; reopening it shows Stop and the time left. A power cut during a session ends it, and the robot Stows gently at power-up instead of playing.
- [x] After updating from a build without Play session by OTA, settings and Calibration are kept, and Settings → Motion shows the default Pause ranges (0–2 s on both axes).

### Play session journal

- [ ] Info → Journal lists, newest first, a session started and left to end (Started, then Ended), one stopped with Stop, with Stow and with the joystick (Stopped, with the reason), and a Start while stowing (Refused, busy), each with the time and "Device interface". Sessions today counts the starts.
- [ ] A second phone with Info open shows a new event within a second.
- [ ] After a power cut, the events are still listed, those from before the restart with their time; new events show "… min ago, before the clock was set" only until a page is opened, then their time.
- [ ] The Diagnostic report has a "Play session journal" section with the clock state and the events, and no time zone name.
- [ ] With the phone's language set to French, the Journal is in French.

### Schedule

Set these up in Settings → Schedule on a calibrated robot, with slots a few minutes ahead.

- [ ] A slot starts a session at its exact minute with its own duration, and the main screen's duration does not change. The main screen says "Next session: today 18:00" before, and the following start after. Info → Journal shows Started, Schedule.
- [ ] A slot due while a session runs changes nothing. One due while the joystick is held, during Stow or Calibration is skipped (Refused, busy) and does not start later.
- [ ] Rest time: a slot 5 minutes after a session started by hand is refused (rest time); Start by hand works right away. Same with the Daily limit reached and inside Quiet hours. The page shows the warning under a slot that would break one.
- [ ] Automatic sessions off, then Schedule off: no slot starts, Start by hand still works, the slots are still there.
- [ ] Power cut, no page opened and no Native integration: no slot starts. Opening the page makes the next session known again; the slots missed meanwhile do not start.
- [ ] A slot starts with every page closed for several hours, and on the robot's hotspot.
- [ ] With a settings PIN, saving asks for it; the tab can be read without it.
- [ ] A slot due during a firmware upload does not start.
- [ ] After the update from a version without the Schedule, settings, Calibration and the journal are kept, and the Schedule is empty.

## Stow, priority, hold and release

- [ ] The Stow button stays visible at the bottom of the main screen, including on a small phone.
- [ ] Pressing Stow while the wand is away moves it back to the Stow position. The button shows "Stowing…" until it arrives.
- [ ] At the Stow position the servos go limp: the arm can be moved by hand with little resistance. Note whether the Mk3 stays in place without torque (see the spec's note on hold and release).
- [ ] Pushing the joystick while stowing does nothing; the wand still reaches the Stow position.
- [ ] After Stow, the joystick works again and the servos hold firmly while moving and after letting go away from Stow.
- [ ] `curl -X POST http://catwandconnect.local/api/stow` stows the wand.

## Power-up

- [ ] Move the wand away from Stow with the joystick, let go and wait 2 s, then unplug the power. When you plug it back in, the servos don't jump: the wand starts where it was and crawls back to the Stow position, then the servos go limp.
- [ ] Repeat, but cut the power while the wand is moving. At power-up, it starts from the last position where it rested, so expect a small jump at most, then crawls to Stow.
- [ ] On a freshly erased board (`pio run -e <chip> -t erase`), power-up goes straight to the Stow position.
- [ ] While the robot crawls to Stow after power-up, the main screen shows "Stowing…" and the joystick does nothing.

## Calibration

- [ ] On a robot that was never calibrated, the main screen shows the "Not calibrated yet" banner, and the joystick is limited to 60°–120°.
- [ ] The wizard walks through Horizontal minimum, Horizontal maximum, Vertical minimum, Vertical maximum, Stow, sweep, confirm, then Horizontal minimum speed, Horizontal maximum speed, Horizontal acceleration, Vertical minimum speed, Vertical maximum speed, Vertical acceleration and "Your robot is ready", showing "Step n of 12".
- [ ] From the second step on, "Marked so far" shows the values already marked; the Stow step shows each axis's allowed range; a maximum below the minimum names the minimum in the error.
- [ ] The ±1° and ±5° buttons move only the step's axis, slowly, and the position on screen follows.
- [ ] The nudges can go beyond 60°–120°.
- [ ] Each minimum/maximum step says which joystick position it matches (Horizontal minimum = fully left, maximum = fully right; Vertical minimum = fully down, maximum = fully up).
- [ ] On the Horizontal minimum step, the "Reverse this axis" checkbox shows the current wiring (ticked when Settings → Hardware → Wiring says reversed). If − moves the arm right, ticking it keeps the arm where it is, restarts the axis at its minimum, and − now moves it left. The robot does not restart; Settings → Hardware → Wiring shows the axis as reversed, still after a power cycle, and the joystick moves that axis the right way.
- [ ] Marking a maximum at or below its minimum shows an error and stays on the step.
- [ ] Marking a Stow position outside the new limits shows an error and stays on the step.
- [ ] The sweep visits the four corners of the new envelope slowly and ends at the Stow position, without touching anything.
- [ ] "Nothing touched: save" saves; the banner disappears and the joystick now reaches the new limits but not beyond.
- [ ] After saving, the robot Stows, then the Horizontal minimum speed step sweeps that axis by itself between the new limits; Faster/Slower change the speed and "Keep this speed" saves it and moves on to the next speed.
- [ ] On a speed step, "Skip (keep N °/s)" keeps that speed unchanged (Settings → Motion shows the same value) and moves on.
- [ ] The maximum speed steps start the sweep from the current maximum speed.
- [ ] Each acceleration step makes short moves at the maximum speed just kept; Snappier / Softer visibly change the starts and stops; "Keep this acceleration" saves it and moves on; "Skip (keep N °/s²)" keeps it unchanged.
- [ ] Stow from the main screen during a speed step stops the sweep without saving; "Sweep again" restarts it.
- [ ] Leaving the wizard with Back during a speed step stops the sweep; the new limits stay saved, and the speeds already kept stay too.
- [ ] "Your robot is ready" lists each axis's Speed range and acceleration; Done goes back to the main screen.
- [ ] Settings shows the new limits and Stow position. Changing them there is validated the same way.
- [ ] Pressing Cancel at any step, or Stow on the main screen, keeps the previous limits and Stows.
- [ ] After a power cycle the robot is still calibrated, with the same limits.
- [ ] Running Calibration again starts from the current limits.
- [ ] Once a Calibration is saved (including when reopening the wizard right after one), the wizard's button reads "Recalibrate"; during a new Calibration the cancel button reads "Cancel the new Calibration", keeps the saved limits, Stows and goes back to the main screen.

## Hardware configuration

- [ ] Settings opens on the Motion tab and has five tabs (Motion, Schedule, Hardware, Network, Robot) that fit a phone screen; each section is in one tab, and reloading keeps the tab.
- [ ] Settings → Hardware → Wiring lists only pins allowed on the board's chip, and shows the current wiring.
- [ ] Choosing the same pin for both servos shows an error and saves nothing.
- [ ] Rewire the Horizontal servo to another allowed pin, select it and save: the robot restarts, and after boot the servo works on the new pin.
- [ ] Ticking "Reverse direction" on an axis and saving: the robot restarts, the joystick moves that axis the other way, and the "Not calibrated yet" banner is back.
- [ ] The pulse range sits under "Servo travel (advanced)", collapsed, with an explanation, the defaults and "Reset to default".
- [ ] Narrowing a pulse range (for example 600–2000 µs) and saving reduces that servo's travel, and resets Calibration.
- [ ] A pulse range under 500 µs wide shows an error and saves nothing.
- [ ] The wiring survives a power cycle.

### Stop button

With a momentary push button between a free allowed pin and GND.

- [ ] After an update over the air from the previous version, Settings → Hardware → Wiring shows the same servo pins, directions and pulse ranges as before, and Stop button → Button pin is None. Calibration is kept.
- [ ] Choosing a servo's pin for the Stop button shows an error and saves nothing.
- [ ] Choosing the button's pin and saving restarts the robot; the serial log shows `[stop button] on GPIO …`, and Calibration is kept.
- [ ] A press Stows the wand at once, on press rather than on release: from rest away from Stow, with the joystick held, during a Play session, a Calibration, a Speed tuning and an Acceleration tuning.
- [ ] Pressing again during that Stow, or during the slow Stow after power-up, changes nothing: same speed, same end.
- [ ] Holding the button for 10 s Stows once. Once the wand rests, the joystick works while the button is still held.
- [ ] Powering up with the button held: the robot starts and Stows as usual, and the button does nothing until it is released, then works.
- [ ] A 10-minute Play session with the button wired, wires routed next to the servos' ones, is never stopped by itself.
- [ ] A Play session stopped by the button shows "Stopped (Stow) · Stop button" in Info → Journal, and fires the Play session event in Home Assistant with `source` `stop_button` and `reason` `stow`, over MQTT and with the Native integration.
- [ ] On each chip tested, the button works on the pin the wiring guide suggests (GPIO 27 on an ESP32, GPIO 6 on an S3 or C3).
- [ ] Setting the pin back to None and saving: the button does nothing.

## Identity, Info, language and home screen

- [ ] In Settings, the address preview follows the name as you type ("Salon d'été" → `salon-d-ete.local`).
- [ ] Saving a new name restarts the robot. Afterwards the main screen title shows it, `http://<new-name>.local/` opens, and the old address no longer does.
- [ ] With the robot's Wi-Fi forgotten, the hotspot is called `<name>-XXXX`.
- [ ] An empty name, or a name made only of emoji, is refused with a message.
- [ ] The Info page shows name, address, firmware version, chip, Wi-Fi network, IP, signal, uptime, temperature, free memory and MAC, refreshing every few seconds. "Copy" copies them, or selects them if the browser refuses.
- [ ] The Info page shows a Diagnostic report with the firmware version, "Last reset: power-on" after unplugging and replugging, the settings, the wiring and recent log lines such as `[wifi] connected`.
- [ ] In the report, the Wi-Fi network, the IP and MAC addresses, and the broker and MQTT user (with Home Assistant set up) appear only as `<wifi-network>`, `<ip>`, `<mac>`, `<broker>` and `<mqtt-user>`, including inside the log lines. A robot renamed "Salon" shows `<name>` and `<hostname>`. The MQTT password never appears.
- [ ] "Copy the report" copies it, or selects it if the browser refuses; "Download the report" saves a `.txt` file on the phone and on a computer.
- [ ] "Download the full report" saves a version with the real Wi-Fi name and addresses, and its file name ends in `-full`.
- [ ] After a restart from Settings (renaming the robot), the report says "Last reset: software restart".
- [ ] Settings → Robot and the Info page link to Help. "Open Discord" opens the server invite; "Common problems" opens the troubleshooting doc.
- [ ] On Help, "Prepare the report" with an empty description asks for one; with a description, it shows the exact public text (description + redacted report) and a warning that it will be public.
- [ ] With the robot unplugged for 10 s, the main screen shows "Need help?" under the header, opening the "The robot stopped responding" troubleshooting section on GitHub in a new tab. A failed firmware upload and a failed Wi-Fi attempt show "Need help?" leading to the robot's Help page.
- [ ] With the main screen open, restart the robot (unplug it for 2 s): within about 10 s the page says *Reconnecting…*, then *Connected*, and the joystick works without reloading. Same on the Calibration page: the positions follow again.
- [ ] "Open the issue on GitHub" downloads the report and opens GitHub's bug form with the description, the report, the firmware version and the chip already filled in.
- [ ] With internet on the phone, after "Prepare the report", Help offers "Send to support" with an optional Contact field. Sending shows "Sent: issue #N was created" and a link to that issue on GitHub, labelled `from-device`, containing the description, the Device ID and the full redacted report. Sending a saved hotspot report the same way removes it.
- [ ] With "Follow it on Discord" ticked and a Discord username in Contact, sending also opens a `#support` post tagged bug that mentions that user and links to the issue; the page shows "Open the Discord thread", and the issue links back to the post.
- [ ] In a `#support` post, a moderator's `/issue` creates a `needs-triage` issue with the first message and attached report, and answers with its link; running it again answers with the same issue; a member without Manage Threads is refused.
- [ ] After a release that closes an issue linked to a `#support` post, the post receives a message with the version and how to update, once.
- [ ] With the phone offline or the support service disabled, "Send to support" is not offered, or shows that the service is unavailable, and "Open the issue on GitHub" stays available.
- [ ] On the setup hotspot, "A problem?" downloads the redacted report; Help shows "Save for later" and saves a description.
- [ ] After a restart and once on Wi-Fi, the main screen shows "A problem report saved on the hotspot is waiting"; Help → "Review and send" prepares the same issue, "Discard" removes it and the banner goes away.
- [ ] A phone set to French shows the interface in French. Choosing English in Settings switches it at once and the choice is remembered after a reload. "Automatic" goes back to the phone's language.
- [ ] Settings → Robot → Interface colour: Orange (default) is selected on a fresh phone. Picking Blue turns buttons, links, sliders and checkboxes blue at once, on every page, in light and dark mode, and stays after a reload; another phone keeps orange. Orange again goes back to the default.
- [ ] iPhone (Safari) → Share → Add to Home Screen: the icon appears, and opening it shows the interface full screen without the Safari bars.
- [ ] Android (Chrome) → menu → Add to Home screen: the icon appears and opens the interface.
- [ ] First visit on an iPhone in Safari, on the home Wi-Fi: once the main screen loads, a tip "Put the robot on your home screen" shows the Share → Add to Home Screen → Add steps; "Show the steps for Android" switches them. Opened by IP address, it also suggests the `.local` address.
- [ ] First visit on an Android phone in Chrome: the tip shows the ⋮ menu → Add to Home screen (or Install app) → Add steps.
- [ ] After **Got it**, the tip never shows again, even after reloads; Help → "Add to your home screen" still shows it. After **Later** (or a tap outside), it does not come back the same day.
- [ ] Opened from the home-screen icon, on a computer, or on the setup hotspot, the tip never shows.
- [ ] iPhone in Safari, robot's page opened by IP on the home Wi-Fi: "Use the robot's permanent address" shows the `http://<name>.local/` address first; **Go** opens the same page at that address, where the home-screen tip then shows. Reopening the IP page afterwards shows neither.
- [ ] Same on a computer: the permanent-address step shows, and after **Not now** no home-screen tip follows.
- [ ] After **Not now** on a phone, the home-screen tip shows on the IP page with the note that the address can change; the permanent-address step doesn't come back the same day.
- [ ] Android phone that doesn't open `.local` names (or a network that blocks them), page opened by IP: no permanent-address step; the home-screen tip shows with the hint to reserve the robot's address in the router, and its link opens the troubleshooting doc.
- [ ] Opened at the `.local` address or from the setup hotspot: the permanent-address step never shows.
- [ ] Settings → Robot → "Add to your home screen" shows the tip again, even after **Got it**.

## Settings PIN

- [ ] On a fresh robot, Settings → Robot → Settings PIN says "Off", and every setting can be changed without a PIN.
- [ ] Set a PIN of 4 digits. You stay signed in on that phone.
- [ ] On a second phone (or a private window), the joystick, the speed slider and Stow work without a PIN.
- [ ] On that second phone, saving any setting (limits, speed and acceleration, wiring, name), starting Calibration or changing Wi-Fi from the hotspot asks for the PIN. With the right PIN the change goes through.
- [ ] Five wrong PINs in a row show "Too many wrong PINs" with a countdown; the right PIN is refused until it ends.
- [ ] After a restart, the PIN is asked again.
- [ ] Changing the PIN signs out other phones. Removing it makes everything open again.
- [ ] A 3-digit or non-numeric PIN is refused.

## Firmware update (OTA)

Build two versions that differ visibly (for example change `CWC_VERSION` in `platformio.ini`) and use the `firmware.bin` of the second.

- [ ] Settings → Robot → Firmware update shows the installed version.
- [ ] Uploading the new file shows progress, then "Installed". The robot restarts, the page reloads and the Info page shows the new version.
- [ ] Wi-Fi, name, Calibration, speed, wiring and PIN are unchanged after the update.
- [ ] Uploading a file built for another chip is refused with "for another chip", and nothing changes.
- [ ] Uploading a non-firmware file (a photo) is refused with "not an ESP32 firmware".
- [ ] From the hotspot (Continue without Wi-Fi), Settings → Robot → Firmware update explains to open `http://192.168.4.1/settings.html#robot` in the regular browser; from there, the update works.
- [ ] Unplugging the robot's Wi-Fi (or closing the tab) halfway through: the robot keeps running its old firmware, and a new upload then works.
- [ ] On a weak Wi-Fi (Info page: about -75 dBm or lower), the update completes. Taking the phone out of Wi-Fi range for 5 s and back during the upload doesn't stop it.
- [ ] With a PIN set, uploading from a phone that hasn't entered it asks for it.

### One-tap update

On a robot running a release older than the newest one of its channel, with the phone on the Internet.

- [ ] The main screen shows *Version X available* with **What's new** (opens the release notes) and **Update**. On the newest version, no banner, and Settings → Robot → Firmware update says *Your robot is up to date*.
- [ ] **Update** opens Settings → Robot → Firmware update with the confirmation; **Install now** shows the download, then the upload progress, then *The robot is back with version X*. Wi-Fi, name, Calibration, speed, wiring, PIN and Update channel are unchanged.
- [ ] During a Play session or Calibration, **Update** says why it must wait, and nothing is installed.
- [ ] With a PIN set, **Install now** asks for it before uploading.
- [ ] With the phone offline (mobile data and Internet off, robot still reachable), the main screen shows no banner and Settings shows *Couldn't check for updates* with **Retry**.
- [ ] A robot never set keeps its firmware's channel: a beta shows Update channel *Beta*. Switching to *Stable* survives a restart and an update; a beta robot on Stable is not offered an older stable.
- [ ] `GET /api/info` contains `"channel"` and `"chipFamily"` (`ESP32`, `ESP32-S3` or `ESP32-C3`, matching the board).
- [ ] With the MQTT connection, once the robot's page has been opened, Home Assistant's `update.catwandconnect_firmware` shows the installed and latest versions and an update notification, with a release notes link and no Install button; after updating it shows up to date.

## Home Assistant (MQTT)

Use a Home Assistant with the Mosquitto add-on and the MQTT integration ([setup](home-assistant.md)).

- [ ] On a fresh robot, Settings → Network → Home Assistant is off and the robot makes no MQTT connection.
- [ ] Enabling it with the broker address, user and password shows "Connected" within a few seconds.
- [ ] A wrong password shows "refused the user or password"; a wrong address shows "Can't reach the broker". The joystick stays smooth while the robot keeps retrying.
- [ ] The device appears in Home Assistant under the robot's name, with Stow, Horizontal/Vertical position, Horizontal/Vertical maximum speed and Activity.
- [ ] Moving the wand with the joystick updates the positions and Activity in Home Assistant.
- [ ] Setting a position in Home Assistant moves the axis there smoothly. A value beyond the Travel limits stops at the limit.
- [ ] Pressing Stow in Home Assistant stows, even while someone is using the joystick.
- [ ] Changing a maximum speed in Home Assistant shows in the robot's Settings, and a value of 5 °/s is ignored.
- [ ] Unplugging the robot makes its entities unavailable in Home Assistant within about a minute. Plugging it back makes them available again.
- [ ] Renaming the robot: after its restart, Home Assistant shows the new name.
- [ ] The device also shows a Play session switch and a Session duration number (1–60 min) matching the main screen's duration.
- [ ] On a calibrated robot, turning Play session on starts a session for the Session duration; Activity shows `playing`. Turning it off Stows and the switch stays off.
- [ ] A session started from the main screen turns the switch on in Home Assistant; when its time is up (try 1 min), the switch turns off by itself. Touching the joystick or pressing Stow also turns it off.
- [ ] Before Calibration, turning Play session on does nothing: the switch flips back off and the robot's log shows "[play] Play session refused: not_calibrated, from home_assistant_mqtt".
- [ ] The device also shows a Play session event and Sessions today. Starting, stopping and refusing sessions from the main screen and from Home Assistant each fire the event with the right `event_type`, `source` and `reason` (Developer tools → States), and never an old event again when Home Assistant or the robot restarts.
- [ ] After a robot restart, Sessions today is unknown until the robot's page is opened on a phone, then shows the sessions started today.
- [ ] Changing Session duration in Home Assistant updates the main screen's duration, and it is still there after a restart. A value of 0 or 61 is refused.
- [ ] Speed (`number.catwandconnect_speed`) matches the main screen's speed slider; moving it in Home Assistant moves the slider on an open robot page, moving the slider changes it in Home Assistant, and the joystick goes faster or slower accordingly.
- [ ] During a Play session, `sensor.catwandconnect_play_session_end` (Play session end) shows when it ends (*in 9 minutes* for a 10-minute session, matching the main screen's countdown to within a few seconds); after Stop or when the time is up it shows *Unknown*. Restarting Home Assistant during a session brings the same end time back.
- [ ] Schedule and Automatic sessions switches follow the robot's page both ways within a second or so. Next Play session shows the same start as the main screen, and *Unknown* with a switch off or, after a robot restart, until its page is opened.

## Native integration (discovery and API)

- [ ] The robot is visible as `_catwandconnect._tcp` to Home Assistant's zeroconf: with the Native integration installed it shows under Settings → Devices & services → Discovered; without it, `avahi-browse -rt _catwandconnect._tcp` (Linux) or `dns-sd -B _catwandconnect._tcp` (macOS) on the same network lists it on port 80 with TXT records `id` (the Device ID of the Diagnostic report), `api=1`, `version` (the Info page's) and `name` (the robot's name).
- [ ] `GET /api/info` contains `"api":1` and `"id"` equal to the Device ID of the Diagnostic report.
- [ ] `curl -X POST -H 'Content-Type: application/json' -d '{"axis":"horizontal","degrees":90}' http://<name>.local/api/position` moves the wand there smoothly and answers `202`. A value beyond the Travel limits stops at the limit; during a Play session it ends the session without Stow; `{"axis":"up","degrees":90}` answers `400`.

## Native integration (Home Assistant)

Use a Home Assistant 2026.10 or later with HACS, on the robot's network, and a robot without the MQTT connection ([setup](home-assistant.md#native-integration)). Check the entities on the device page under Settings → Devices & services → CatWandConnect.

- [ ] The install button of the [Home Assistant guide](home-assistant.md#1-install-the-integration) opens CatWandConnect in the Marketplace and offers to add it (after connecting GitHub if needed); the setup link starts its setup. The integration's page in the Marketplace doesn't show the install steps.
- [x] HACS → Custom repositories accepts `https://github.com/vistorx/ha-catwandconnect` as an Integration; CatWandConnect downloads, and after a restart it is in Add integration.
- [ ] The robot shows under Discovered with its name. Without a Settings PIN, Add then Submit creates the device with no PIN asked: name, manufacturer CatWandConnect, model, chip, firmware version, and a Visit link that opens the robot's interface.
- [x] Discovering the robot again (restart Home Assistant or the robot) creates no second device.
- [x] Add integration → CatWandConnect with the robot's IP address, then with its `.local` name, adds it (remove it in between).
- [x] With a Settings PIN set, adding the robot asks for it: a wrong PIN shows "Wrong PIN" and lets you retry; enough wrong PINs show the wait in seconds; the right PIN adds it.
- [x] A robot on a firmware older than 0.2.0-beta.2 is refused with "firmware is too old", the minimum version and a link to the update steps.
- [x] The device has 8 entities with the default ids (`sensor.catwandconnect_activity`, `switch.catwandconnect_play_session`, `number.catwandconnect_session_duration`, `button.catwandconnect_stow`, `number.catwandconnect_horizontal_position`, `number.catwandconnect_vertical_position`, `number.catwandconnect_horizontal_maximum_speed`, `number.catwandconnect_vertical_maximum_speed`), named in French when Home Assistant is in French.
- [x] Activity follows the robot within a second: `manual` with the joystick, `stowing`, `calibrating`, `tuning_speed`, `playing`, then `idle`.
- [x] Moving the wand with the joystick updates both positions within a second. Setting a position in Home Assistant moves the axis there smoothly; the slider only spans the Travel limits.
- [x] Changing a maximum speed in Home Assistant shows in the robot's Settings → Motion; a change in the robot's Settings shows in Home Assistant after a reload of the device page.
- [x] Session duration matches the main screen; changing it in Home Assistant updates the main screen, and 0 or 61 is refused.
- [ ] With an integration newer than 0.2.0, Speed (`number.catwandconnect_speed`) matches the main screen's speed slider; moving it in Home Assistant moves the slider on an open robot page, and the other way round; the joystick card follows the new speed.
- [ ] With an integration newer than 0.2.0, Play session end (`sensor.catwandconnect_play_session_end`) shows when the running Play session ends, matching the main screen's countdown to within a few seconds, and stays put while it counts down; after Stop or when the time is up it shows *Unknown*.
- [x] On a calibrated robot, Play session on starts a session for the Session duration; off Stows and the switch stays off. A session started from the main screen turns the switch on, and it turns off by itself when the session ends.
- [x] Before Calibration, Play session on shows an error saying the robot isn't calibrated, and the switch stays off.
- [x] Stow in Home Assistant stows, even while someone is using the joystick.
- [x] Unplugging the robot makes every entity unavailable within a few seconds; plugging it back makes them available again by themselves, with current values.
- [x] Restarting Home Assistant with the robot on brings the entities back without any action.
- [x] Renaming the robot: after its restart, the device name in Home Assistant follows.
- [x] Changing the robot's Settings PIN: the next command that needs it (a maximum speed) fails and Home Assistant asks to Reconfigure; typing the new PIN makes the commands work again.
- [x] Download diagnostics on the device page: the file has the firmware, settings and state, with the Wi-Fi name, IP and MAC addresses, broker address and MQTT credentials redacted, and no PIN.
- [x] With the MQTT connection also on, a second device appears with ids ending in `_2`, as the guide warns; turning MQTT off in the robot and deleting the MQTT device leaves one.
- [x] The ready-made Native integration dashboard from the guide, pasted as is, shows every card with no "Entity not available".
- [ ] With integration 0.3.0+ and a firmware with the journal, the device has a Play session event and Sessions today. Starting a session from the main screen fires `started` with `source` `device_interface`; Play session off in Home Assistant fires `stopped` with `source` `home_assistant_native` and `reason` `stop`. Restarting the robot makes Sessions today known again once the integration reconnects, without opening the robot's page. With an older firmware, neither entity is created and the others work.
- [ ] With an integration newer than 0.2.0 and a firmware with the Schedule, the device has the Schedule and Automatic sessions switches (they follow the robot's page both ways, with a Settings PIN too) and Next Play session, the same start as the main screen. After a robot restart it is known again without opening the robot's page, and a slot then starts. With an older firmware, none of the three is created; they appear by themselves after the robot's update.
- [x] The joystick card (integration 0.1.1+) is in the card picker; holding and dragging moves the wand, letting go stops it; it greys out while the robot is offline.

## Web flasher and releases

- [ ] The release page has a `-factory.bin` and an `-ota.bin` per chip, and the version in the Info page matches the tag.
- [ ] The web flasher opens in Chrome or Edge on a computer and shows the release's version. In Safari or Firefox it explains that it needs Chrome or Edge.
- [ ] With an ESP32, an ESP32-S3 and an ESP32-C3 board in turn: "Connect and install" detects the chip and installs. Erasing on a first install works.
- [ ] After installing, "Connect to Wi-Fi" provisions the robot and "Visit device" opens its interface.
- [ ] Installing over an existing robot without erasing keeps its settings.

## Arduino-ESP32 3.x migration

Once, on a classic ESP32 running the current stable, for the first firmware built on Arduino-ESP32 3.x (ADR 0014). Keep the serial monitor open: a boot loop or a panic shows there first.

- [ ] Settings → Robot → Firmware update with this build's `-ota.bin`: progress, then "Installed"; the robot restarts on the new version (Info page) and does not go back to the old one after a second restart.
- [ ] After that update: Wi-Fi, name, PIN, Calibration, speed, Pause range, Session duration, wiring, Update channel and the Play session journal are unchanged.
- [ ] The robot rejoins its saved Wi-Fi after a power cycle; Settings → Network → Wi-Fi shows its network, IP and `.local` address.
- [ ] `http://<hostname>.local/` opens the Device interface from a computer and a phone, and still does a few minutes after the last page load (the radio does not fall asleep and miss mDNS).
- [ ] With the saved network out of reach (router off) for 30 s: the hotspot opens with the same name as before the update (`<name>-XXXX`, the last 4 hex digits of the MAC, never `-0000` or random), the setup page lists networks and joining one works.
- [ ] Both servos hold still at power-up until a command; manual control moves each axis smoothly over its whole range, with no jitter at rest; Stow and release work.
- [ ] A new Calibration (min, max, Stow position, Speed and Acceleration tuning) runs to the end; Reverse this axis still flips it in place.
- [ ] A Play session starts, moves both axes with pauses, ends at its duration and stows.
- [ ] Home Assistant, MQTT connection: the device and all its entities come back after the update; Play session on/off, Session duration and Stow work from Home Assistant.
- [ ] Home Assistant, Native integration: the robot stays connected after the update (or is discovered again), the joystick card moves the wand, Play session on/off works.
- [ ] Web flasher, with this build published on the Beta channel: a USB install over the robot without erasing keeps its settings; an install with erase on a blank board, then Improv Wi-Fi setup, works.

## Remote access (Tailscale)

On an ESP32-S3 with 8 MB of PSRAM (N16R8 or N8R8), with a free Tailscale account and the Tailscale app on a phone. Keep the serial monitor open.

- [ ] On a classic ESP32 without PSRAM: Settings → Network → Remote access says it needs a board with PSRAM, Enabled is greyed out, Status reads "Needs a board with PSRAM"; a robot that had Remote access on before the update stays off, answers normally and shows no Tailscale line in its log.
- [ ] On the S3: the Info page shows free memory well above 1 MB (PSRAM counted); the boot log has no PSRAM error.
- [ ] A freshly flashed robot: Settings → Network → Remote access shows Status "Off"; the serial log shows no connection attempt to Tailscale.
- [ ] Without the PIN (one set), saving the Remote access block asks for it.
- [ ] Paste a one-use auth key, tick Enabled, Save: Status goes from "Connecting…" to "Connected" within a minute; Remote address shows a `100.x` address; Name on your private network is the robot's hostname; the robot appears in the Tailscale admin console under that name.
- [ ] From the phone on mobile data (Wi-Fi off) with the Tailscale app connected, `http://<remote address>/` opens the Device interface; the joystick moves the wand and Stow works.
- [ ] Status says "Connected (direct)" or "Connected (through a relay)", matching `tailscale ping <address>` from a computer on the tailnet (direct, or via DERP).
- [ ] The robot keeps the connection for an hour with the page closed, and comes back by itself after a power cycle and after the router restarts (Wi-Fi lost and back).
- [ ] Info page shows Remote access with its state and address; the Diagnostic report shows "Remote access: connected … (tailscale)"; the redacted report shows `<tailnet-ip>` and no `100.x` address, no `.ts.net` name; neither report nor the serial log contains the key (`tskey-`).
- [ ] Settings → Robot → Firmware update from the page opened at the remote address asks a second time ("You opened this page through remote access…"); Cancel leaves the firmware as it is; OK installs it, and the robot comes back on the tailnet after the restart. From the `.local` address there is no second question.
- [ ] With Key expiry left on in the admin console, Key expires shows a date; after Disable key expiry, it disappears within a few minutes or after a restart.
- [ ] A revoked or already used key: Status "Key expired: paste a new key"; pasting a new key joins again.
- [ ] Untick Enabled, Save: "Remote access is off. The robot forgot the key."; the robot goes offline in the admin console within a minute; after a restart Status stays "Off" and the key field is empty.
- [ ] With a tailnet of more than 8 devices, the robot connects and stays connected for an hour.
- [ ] On a classic ESP32 without PSRAM: Settings → Network → Remote access has no Set up remote access button; opening `remote.html` by hand shows only that Remote access needs a board with PSRAM, with Which board? and Back to Settings.
- [ ] Settings → Network → Remote access → Set up remote access opens the setup at "Step 1 of 7" (Choose a remote access service, Tailscale picked); Next and Back move between the steps, Cancel returns to Settings → Network; the Tailscale links (sign-up, keys page, Machines page, App Store, Google Play) open in a new tab.
- [ ] Setup step 4: a key that does not start with `tskey-` is refused under the field; with a PIN set, Connect asks for it; a real key goes to step 5, which shows "Connecting…" then "Connected" within a minute and enables Next.
- [ ] Setup step 7 shows `http://<remote address>/` and a QR code; the phone's camera reads it as that address and, with Tailscale on, opens the robot's page. Opened from that address, the step says remote access works and offers Add to your home screen.
- [ ] With Key expiry left on and less than 14 days left (or a key that expired): the main screen shows the remote access banner; × hides it, and it is back the next day; its link opens the setup on the right step. No banner after Disable key expiry, nor with remote access off.
- [ ] While connected: free heap on the Info page stays above 40 KB during a Play session with the page open over remote access, and motion is as smooth as over the home Wi-Fi.

## Remote access (Tailscale with a Headscale server)

Not tested on a real server yet. On an ESP32-S3 with 8 MB of PSRAM, with a Headscale server on an `https://` address with a public certificate, and a phone whose Tailscale app uses that server. Keep the serial monitor open.

- [ ] Setup step 4, **Your own Headscale server** open: `http://headscale.example.com`, an address with a path, and a name of more than 63 characters are each refused with their own message; a Tailscale key (`tskey-auth-…`) with the server's address is refused, and so is a Headscale key without it.
- [ ] With the server's address and a pre-auth key: the serial log shows the robot connecting to that server on its port and never to `controlplane.tailscale.com`; step 5 goes to "Connected" within a minute; `headscale nodes list` shows the robot under its hostname.
- [ ] From the phone on mobile data, `http://<remote address>/` opens the Device interface and the joystick moves the wand.
- [ ] The robot comes back by itself after a power cycle, after the router restarts, and after the Headscale server restarts.
- [ ] Turned on with the server stopped, or with an address that isn't a Headscale server: Status stays "Connecting…" and, after 30 seconds, says the server can't be reached; the log still shows no connection to `controlplane.tailscale.com`.
- [ ] A used or expired pre-auth key: "Key expired: paste a new key".
- [ ] The redacted Diagnostic report says "(tailscale, self-hosted)" and contains neither the server's name nor the key.
- [ ] Empty the server's address and paste a Tailscale key: the robot joins the tailnet as a new device. Tailscale without a server still connects as before (section above).

## Remote access (NetBird)

On an ESP32-S3 with 8 MB of PSRAM (N16R8 or N8R8), with a free NetBird cloud account (app.netbird.io) and the NetBird app on a phone; if possible, also a self-hosted NetBird server. Keep the serial monitor open.

- [ ] A freshly flashed robot: the serial log shows no connection attempt to NetBird or to an NTP server.
- [ ] Settings → Network → Remote access → Set up remote access, step 1: pick NetBird. Steps 2–7 talk about NetBird; its links (sign-up, setup keys page, App Store, Google Play) open in a new tab.
- [ ] Setup step 4: a Tailscale key is refused ("This is not a NetBird setup key…"); `netbird.example.com` in the management URL field is refused ("This is not a management URL…"); a one-off setup key with the field empty goes to step 5, which shows "Connecting…" then "Connected (through a relay)" within a minute. The robot appears in the NetBird dashboard's Peers under its hostname.
- [ ] Settings shows Service NetBird, Status "Connected (through a relay)", a `100.x` remote address, the hostname as Name on your private network, and no Key expires row.
- [ ] From the phone on mobile data (Wi-Fi off) with the NetBird app connected to the same account, `http://<remote address>/` opens the Device interface; the joystick moves the wand and Stow works.
- [ ] Setup step 7 shows `http://<remote address>/` and a QR code; scanned with NetBird on, it opens the robot's page.
- [ ] The robot keeps the connection for an hour with the page closed, and comes back by itself after a power cycle and after the router restarts.
- [ ] The Diagnostic report shows "Remote access: connected through the relay (netbird)"; the redacted report shows `<netbird-ip>` and no `100.x` address; neither report nor the serial log contains the setup key.
- [ ] Settings → Robot → Firmware update from the page opened at the NetBird address asks a second time; from the `.local` address there is no second question.
- [ ] Untick Enabled, Save: the robot shows offline in the NetBird dashboard within a minute. Then run the setup again with a new setup key: Status shows "Restarting the robot…", the robot restarts by itself and joins as a new peer within a minute.
- [ ] With NetBird on, switch Service to Tailscale in the setup (paste a Tailscale key): the robot restarts, joins the tailnet, and leaves the NetBird network.
- [ ] Delete the robot's peer in the NetBird dashboard: Status becomes "Key expired: paste a new key"; a new setup key joins again (after the restart).
- [ ] Self-hosted server: the setup with its management URL (e.g. `https://netbird.example.com`) joins it; the redacted Diagnostic report says "(netbird, self-hosted)" and doesn't contain the server's name.
- [ ] With access control policies that allow only the phone to reach the robot: the phone opens the page, another peer doesn't.
- [ ] While connected: free heap on the Info page stays above 40 KB during a Play session with the page open over remote access.

## Remote access (WireGuard)

Tested on a real ESP32-S3 against a test WireGuard peer, not with a real server yet. On an ESP32-S3 with 8 MB of PSRAM, with a WireGuard server reachable from the internet, one client configuration for the robot, another for a phone, and clients allowed to reach each other. Keep the serial monitor open.

- [ ] Setup step 1: pick WireGuard. Step 4: "hello", a configuration without its Endpoint line, and one with two `[Peer]` parts are each refused with their own message.
- [ ] With the robot's configuration: "Connected to your server" within 30 seconds; the server's `wg show` has a recent handshake; the serial log says "[wireguard] handshake done, lwIP stack left: …" with more than 500 bytes left.
- [ ] From the phone on mobile data with the tunnel on, `http://<tunnel address>/` opens the Device interface, the joystick moves the wand, and the camera's image shows. From home, the `.local` address and the home IP still open it.
- [ ] Settings → Robot → Firmware update from the tunnel address asks a second time; from the `.local` address there is no second question.
- [ ] Power cycle, router restart, server restart: the robot reconnects by itself each time.
- [ ] Unplug the robot for 10 minutes, plug it back: it reconnects (the server accepts its new handshake).
- [ ] The connection holds for an hour with the page closed.
- [ ] Server stopped: within 5 minutes, "Error, retrying" with "Your server doesn't answer"; server started again: connected within a minute and a half.
- [ ] `AllowedIPs = 0.0.0.0/0` with a `/24` address: connects, and the robot stays reachable at home; Home Assistant stays connected.
- [ ] `AllowedIPs` with a range that covers the home network: connects, and the page says some ranges aren't used. A tunnel address in the home network: "The tunnel uses the same addresses as your home network", and the robot stays reachable at home.
- [ ] From the phone through the tunnel, another device of the robot's home network doesn't answer.
- [ ] Switch to Tailscale and back to WireGuard, and turn Remote access off then on 5 times: it connects each time without a restart, and free heap on the Info page comes back to the same level.
- [ ] Neither Diagnostic report nor the serial log contains a key or the server's name; the redacted one shows `<wireguard-ip>`.

## Camera

With an IP camera on the same Wi-Fi that serves an MJPEG stream, and if possible a second one (or the same) with a JPEG snapshot address. Keep the serial monitor open.

- [ ] Settings → Hardware → Camera, without the PIN (one set): Save asks for it. With it: paste the stream address, Image type "Video stream (MJPEG)", Save: "Saved."; the serial log shows `[camera] address saved` and never the address.
- [ ] The main screen shows the camera's live image, shaped like the camera's picture, with the joystick see-through on top; dragging the joystick moves the wand as without the camera, and you see it move in the image; the speed slider, the Play session and Stow below work.
- [ ] Tap "Joystick only": the image goes, the usual joystick comes back, and the camera stops serving the page (its own page or LED shows no viewer, or a second phone can now open the stream on a one-stream camera). Reload: still joystick only. "Show camera" brings the image back. Another phone keeps its own choice.
- [ ] Phone held sideways with the camera on: the image fills the screen, the joystick on the right, Stow at the bottom left, the switch at the top left; all three work. Upright again, the normal layout comes back.
- [ ] On a computer, window at least 1000 px wide, camera on: the image fills the left of the window without scrolling, the joystick in its bottom right corner moves the wand with the mouse, "Joystick only" bottom left; positions, speed, Play session and Stow in a column on the right. Narrowing the window goes back to the phone layout.
- [ ] Phone upright with the camera on: a rotate button sits in the image's top right corner (not on a computer). On Android Chrome, tapping it goes full screen sideways; tapping it again comes back upright, and the phone turns freely afterwards. On an iPhone, it shows "Turn your phone sideways for the full-screen view." for a few seconds.
- [ ] A snapshot address with Image type "Snapshot (JPEG, every second)": the image refreshes about every second, without flashing blank.
- [ ] Unplug the camera: the page says "The camera image doesn't load." with a "Why?" link to the guide; the joystick still works. Plug it back: the image comes back by itself.
- [ ] An address with `user:password@` typed or pasted: the user name and password move to their own fields (on a board with PSRAM, Save keeps them on the robot; on a classic ESP32, Save says a login needs a board with PSRAM).
- [ ] An address with a space, or `rtsps://`: Save says to use http://, https:// or rtsp://, and nothing changes. On a classic ESP32, an `rtsp://` address: Save says it needs a board with PSRAM.
- [ ] Restart the robot: the camera is still set. Remove the camera: the main screen is back to the joystick alone, with no switch button.
- [ ] Info page: the full Diagnostic report shows "Camera: stream, <the address>, …"; the redacted one shows "Camera: stream, <camera>, …" and nowhere the camera's address, host or password.
- [ ] Home Assistant: the robot's entities (MQTT and Native integration) are unchanged, with no camera entity; the ready-made dashboard's Camera card, pointed at the camera's own Home Assistant entity, shows it live.

## Camera search

**Experimental:** so far only tested with simulated cameras. Needs an ONVIF camera on the same Wi-Fi; note its brand and model, and join the Diagnostic report to the result, good or bad. Keep the serial monitor open.

- [ ] Settings → Hardware → Camera → "Search for cameras", with a PIN set: it asks for it. After about 4 seconds, the camera is listed with its name and address. The serial log shows `[onvif] search: … probes sent, … answers, … cameras`, without any name or address.
- [ ] During the search, the joystick on another phone still moves the wand smoothly.
- [ ] Tap the camera, type its login, "See its streams": the streams show with codec, size and images per second, as in the camera's app. A small H.264 one is "Recommended"; H.265 ones can't be tapped and say what to change.
- [ ] Tap the recommended stream: the address, user name and password are filled in below. Save: "Saved.", and the image shows on the main screen.
- [ ] A wrong password: "The camera refused this login…", once in the log (`NotAuthorized` or `http 401`), and "Type the image's address by hand" leads to the address field.
- [ ] Turn the camera off and search: "No camera answered…". Back on, type its IP address and "Ask this address": it is found. An address of another network, like `8.8.8.8`, is refused.
- [ ] With Remote access connected, search again: the camera is still found, and no device of the remote network is listed.
- [ ] On a board without PSRAM: video streams say they need PSRAM; a snapshot that asks for no login can be chosen, saved and shown.
- [ ] Search and read 10 times: free memory on the Info page comes back to the same level.
- [ ] Both Diagnostic reports hold the `[onvif]` lines, and nowhere in them the camera's name, address (unless saved, and only in the full one) or login.

## Camera relay

On an ESP32-S3 with PSRAM (N16R8 / N8R8), with an `http://` camera that asks for a login (an ESP32-CAM serving `/stream` and `/capture` with Basic auth, for example), Remote access set up, and a second phone if possible. Keep the serial monitor open.

- [ ] Settings → Hardware → Camera: "Show the image through the robot" is ticked. Type the address, the user name and the password, Save: "Saved."; the login fields come back empty with "unchanged if empty", and "Forget the camera login" shows. The serial log shows `[camera] address and login saved`, never the address or the login.
- [ ] Open `http://<robot>/api/camera` in a browser: `"credentials":true`, `"relayed":true`, and neither the user name nor the password anywhere.
- [ ] Main screen at home: the camera's live image shows behind the joystick, loaded from the robot (the image's address is `/api/camera/stream`, not the camera's).
- [ ] Phone on mobile data, Wi-Fi off, Tailscale on, page opened at the robot's remote address: the camera's image shows as at home, and the joystick moves the wand.
- [ ] Snapshot: the `/capture` address with Image type "Snapshot (JPEG, every second)": the image refreshes about every second, at home and through Remote access.
- [ ] Wrong password (type another one and Save): the main screen says "The camera refused the robot's login: check the user name and password…"; the serial log shows `[camera] relay: camera answered 401 (camera_auth), login: Basic` (or `Digest`, as the camera asks). Leave the page open for 2 minutes: the camera gets no other attempt (no new line in the log). The right password brings the image back at once.
- [ ] Camera unplugged: within about 3 seconds, the main screen says "The robot can't reach the camera…"; the joystick still works.
- [ ] Two phones show the image at once; a third one says "Too many phones are showing the camera…". Tap "Joystick only" on one of the two, reload the third: it shows the image.
- [ ] Close the page (or tap "Joystick only"): within a couple of seconds the serial log shows `[camera] relay closed after … phone gone`, and the camera shows no viewer.
- [ ] After 10 minutes of streaming to two phones: the Info page's free memory stays above 40 KB (note the value, and the value with no camera shown), the joystick stays smooth, and the robot has not restarted (uptime).
- [ ] Info page: the full Diagnostic report shows "Camera: stream, <the address>, through the robot, login saved (<the user name>)" and never the password; the redacted one shows `<camera>` and `<camera-user>` instead, and nowhere the address, host, user name or password.
- [ ] Untick "Show the image through the robot" (with no login saved), Save: the phone loads the image straight from the camera at home; through Remote access it doesn't load.
- [ ] An `https://` address: the relay box is greyed out and the hint says the robot relays http:// and rtsp:// only; typing a user name and saving says a login only works with http:// or rtsp://.
- [ ] Update from 0.3.0-beta.2 with a camera saved: the camera is still set after the update; an address saved with `user:password@` now shows without it, with the login saved.
- [ ] On a classic ESP32 (no PSRAM): the hint says the relay and a login need a board with PSRAM, the box and the login fields are greyed out, and the phone loads the image straight from the camera as before.

## RTSP cameras (experimental)

On an ESP32-S3 with PSRAM. Without an RTSP camera, `python3 firmware/tools/rtsp_camera.py` pretends to be one on a computer of the same network (it needs ffmpeg; `--help` lists its options); note which of the two was used, and the brand and model of a real one. Keep the serial monitor open.

- [ ] Settings → Hardware → Camera: an `rtsp://` address greys out the image type and the relay box, and the hint says RTSP is experimental. Save: "Saved."
- [ ] The main screen shows the video within a few seconds, less than about a second late, upright, sideways and on a computer; the joystick stays smooth on it. The serial log has one line each for the connection, OPTIONS, DESCRIBE, SETUP, PLAY and the first picture, with neither the address nor the login.
- [ ] The same on an iPhone (iOS 17.1 or later) and on Android Chrome; an iPhone in Low Power Mode may ask for a tap.
- [ ] With a login (`--user cat --password whiskers`): the video shows with the right one; with a wrong one, the page says the camera refused it.
- [ ] Over UDP (`--transport udp`): the video shows, and the log says `SETUP over UDP 200`. With `--mute-tcp`: it shows after about 3 seconds more.
- [ ] With lost packets (`--transport udp --loss 0.5`): the image freezes and jumps, but never shows broken pictures and always comes back.
- [ ] An H.265 stream (`--codec h265`): the page says to choose H.264. A JPEG one (`--codec jpeg`): the image shows.
- [ ] Stop the camera for a while, then start it again: the page says so and the video comes back by itself. "Joystick only", or closing the page: the log shows `RTSP: closed after … phone gone`, and the camera has no viewer left.
- [ ] Phone on mobile data, through Remote access: the video shows; on a slow connection it skips, but doesn't fall further and further behind.
- [ ] Two phones for 10 minutes: the Info page's free memory stays above 40 KB (note it), the joystick stays smooth, the robot has not restarted. A third phone is told there are too many.
- [ ] The Diagnostic report has the `[camera] RTSP:` lines, few of them even after minutes of failed tries, and nowhere the camera's password; the redacted one has neither its address nor its user name.
- [ ] An MJPEG and a JPEG camera with a Digest login, if one is at hand: the image shows.
