# Remote access

Remote access opens the robot's page when you are away from home: check on it, start a Play session or Stow it from work or on holiday. It is optional and off until you turn it on.

The robot does it with [Tailscale](https://tailscale.com/), a free private network for your own devices (a *tailnet*). The robot joins your tailnet as a device of its own, and your phone joins it with the Tailscale app. Only your devices can reach the robot; nothing is opened on your router and no CatWandConnect service sits in the middle.

## What you need

| What | Notes |
|------|-------|
| A board with PSRAM | An ESP32-S3 with 8 MB of PSRAM, like the ESP32-S3-DevKitC-1 **N16R8** or **N8R8** (the **R8** in the name is the PSRAM). Remote access needs the extra memory: on a board without PSRAM it stays off and the setup is not offered. See [Which board?](bom.md#which-board). |
| A phone or computer on the robot's Wi-Fi | For the setup, about ten minutes. |
| A Tailscale account | Free for personal use. The setup creates it with you. |
| The Tailscale app on your phone | The setup links to the App Store and Google Play. |

## Set it up

On the robot's page, open **Settings → Network → Remote access** and tap **Set up remote access**. The setup walks you through six steps; **Back** returns to the previous one and **Cancel** leaves it at any time.

### 1. Create a free Tailscale account

Tap **Create a Tailscale account** and sign up with a Google, Microsoft, Apple or GitHub account. Already have one? Tap **Next**.

<!-- screenshot: step 1 -->

### 2. Create an auth key

Tap **Open the Tailscale keys page**, then follow the list on the screen: **Generate auth key**, leave **Reusable** and **Ephemeral** off, turn **Pre-approved** on if it is shown, set the expiry as long as you can (90 days at most), then **Generate key** and copy the key. It starts with `tskey-auth-`.

<!-- screenshot: step 2 -->

### 3. Paste the key

Paste the key and tap **Connect** (type the Settings PIN if one is set). A wrong key is refused right there, with what is wrong.

<!-- screenshot: step 3 -->

### 4. Wait for the robot to join

The robot joins your tailnet, usually within a few seconds, at most a minute. The step says how it is connected, or what to do if it does not connect (see [If it does not connect](#if-it-does-not-connect)).

If it shows when the robot's key expires, tap **Open the Machines page**, find the robot (named like its `.local` address, e.g. `catwandconnect-3f9a`), open its **⋯** menu and choose **Disable key expiry**. Otherwise the robot drops off your tailnet on that date.

<!-- screenshot: step 4 -->

!!! note "Direct or through a relay"
    *Connected (direct)* means your devices reach the robot straight through the internet. *Connected (through a relay)* means it goes through one of Tailscale's relays, which works everywhere but is a little slower. Both are encrypted end to end.

### 5. Install Tailscale on your phone

Install the app from the **App Store** or **Google Play**, open it and sign in with the same account as in step 1.

<!-- screenshot: step 5 -->

### 6. Your robot's remote address

The last step shows the robot's remote address, like `http://100.101.102.103/`, with its QR code: scan it with your phone's camera, or tap **Open this address**. Opened from that address, the step offers to add the page to your home screen.

<!-- screenshot: step 6 -->

Away from home, turn the Tailscale app on and open the address. Once remote access is on, **Settings → Network → Remote access** has **Show the remote address and QR code** to find them again.

## If the key expires

Two weeks before the robot's key expires, the main screen shows a banner with the date. **What to do** opens the step where you turn its expiry off. If the key has expired, the banner says so and **New key** opens the key step: create a new key and paste it. **×** hides the banner for a day. There is no banner when remote access is off or the key never expires.

<!-- screenshot: banner -->

## Turn it off

In **Settings → Network → Remote access**, untick **Enabled** and tap **Save**. The robot leaves your tailnet at once and forgets its key and its device keys. Remove the robot from the Tailscale admin console too. To use Remote access again, run the setup with a new key.

## Good to know

- **Firmware updates from afar ask twice.** If the update goes wrong, nobody may be near the robot to power it back. You can still update; the page asks you to confirm a second time.
- **The key stays on the robot.** It is stored in the robot's flash like your Wi-Fi password, and never shown again, never in the robot's log and never in the Diagnostic report. The report hides the robot's tailnet address and name too.
- **The camera works too.** When the robot relays the camera's image (a board with PSRAM and an `http://` camera, see [Camera](camera.md#through-the-robot-or-straight-from-the-camera)), the main screen shows it away from home as at home: the robot fetches it from the camera on your home network. Your phone needs nothing more than Tailscale.
- **The QR code is made on the page.** No outside service sees the robot's address.
- **What the robot connects to.** When it is on, and only then, the robot connects to Tailscale's servers to find your devices, and to your devices. When it is off, it connects to nothing outside your home ([ADR 0015](adr/0015-the-robot-connects-to-the-owners-remote-access-provider.md)).
- **Up to 32 devices.** The robot keeps the address of up to 32 devices of your tailnet. With more, use [access controls](https://tailscale.com/kb/1018/acls) so that only your phone can reach the robot: the robot then only gets told about the devices allowed to reach it.

## If it does not connect

| Status | What to do |
|------|-------|
| *Connecting…* for more than 2 minutes | Check that the robot's Wi-Fi reaches the internet. Some guest or school networks block Tailscale. |
| *Key expired: paste a new key* | The key was already used, expired or revoked. Tap **Create a new key** and paste the new one. |
| *Error, retrying* | The robot retries every 30 seconds. If it lasts, [open an issue](https://github.com/vistorx/CatWandConnect/issues/new/choose) with the Diagnostic report from the Info page. |
| *Needs a board with PSRAM* | Your board has no PSRAM, so Remote access stays off. It needs an ESP32-S3 with PSRAM: see [Which board?](bom.md#which-board). |
