# Remote access

Remote access opens the robot's page when you are away from home: check on it, start a Play session or Stow it from work or on holiday. It is optional and off until you turn it on.

The robot joins a private network for your own devices, run by a service you pick: [Tailscale](https://tailscale.com/) or [NetBird](https://netbird.io/). The robot joins your network as a device of its own, and your phone joins it with the service's app. Only your devices can reach the robot; nothing is opened on your router and no CatWandConnect service sits in the middle.

## Which service?

Pick one; you can switch later with a key from the other one.

| | Tailscale | NetBird |
|---|---|---|
| Account | Free for personal use, or your own [Headscale](https://headscale.net/) server (open source) | Free NetBird cloud plan, or your own NetBird server (open source) |
| Path | Direct when possible, else through Tailscale's relays | Always through your NetBird relay |
| Devices the robot knows | Up to 32 | Up to 8 |
| Camera through remote access | Yes, relayed by the robot | Yes, relayed by the robot |
| Key | Auth key, `tskey-auth-…` | Setup key, like `A616097E-FCF0-48FA-9354-CA4A61142761` |

Not sure? Take Tailscale: it is the simplest. Take NetBird if you already use it. Both let you run your own server: Headscale for Tailscale, NetBird's for NetBird.

## What you need

| What | Notes |
|------|-------|
| A board with PSRAM | An ESP32-S3 with 8 MB of PSRAM, like the ESP32-S3-DevKitC-1 **N16R8** or **N8R8** (the **R8** in the name is the PSRAM). Remote access needs the extra memory, with either service: on a board without PSRAM it stays off and the setup is not offered. See [Which board?](bom.md#which-board). |
| A phone or computer on the robot's Wi-Fi | For the setup, about ten minutes. |
| A Tailscale or NetBird account | The setup creates it with you. |
| The service's app on your phone | The setup links to the App Store and Google Play. |

## Set it up

On the robot's page, open **Settings → Network → Remote access** and tap **Set up remote access**. The setup walks you through seven steps; **Back** returns to the previous one and **Cancel** leaves it at any time.

### 1. Choose a service

Pick **Tailscale** or **NetBird** (see [Which service?](#which-service)) and tap **Next**. The next steps are for that service.

<!-- screenshot: step 1 -->

### With Tailscale

#### 2. Create a free Tailscale account

Tap **Create a Tailscale account** and sign up with a Google, Microsoft, Apple or GitHub account. Already have one? Tap **Next**.

<!-- screenshot: step 2 -->

#### 3. Create an auth key

Tap **Open the Tailscale keys page**, then follow the list on the screen: **Generate auth key**, leave **Reusable** and **Ephemeral** off, turn **Pre-approved** on if it is shown, set the expiry as long as you can (90 days at most), then **Generate key** and copy the key. It starts with `tskey-auth-`.

<!-- screenshot: step 3 -->

#### 4. Paste the key

Paste the key and tap **Connect** (type the Settings PIN if one is set). A wrong key is refused right there, with what is wrong.

<!-- screenshot: step 4 -->

#### 5. Wait for the robot to join

The robot joins your tailnet, usually within a few seconds, at most a minute. The step says how it is connected, or what to do if it does not connect (see [If it does not connect](#if-it-does-not-connect)).

If it shows when the robot's key expires, tap **Open the Machines page**, find the robot (named like its `.local` address, e.g. `catwandconnect-3f9a`), open its **⋯** menu and choose **Disable key expiry**. Otherwise the robot drops off your tailnet on that date.

<!-- screenshot: step 5 -->

!!! note "Direct or through a relay"
    *Connected (direct)* means your devices reach the robot straight through the internet. *Connected (through a relay)* means it goes through one of Tailscale's relays, which works everywhere but is a little slower. Both are encrypted end to end.

#### 6. Install Tailscale on your phone

Install the app from the **App Store** or **Google Play**, open it and sign in with the same account as in step 2.

<!-- screenshot: step 6 -->

#### 7. Your robot's remote address

The last step shows the robot's remote address, like `http://100.101.102.103/`, with its QR code: scan it with your phone's camera, or tap **Open this address**. Opened from that address, the step offers to add the page to your home screen.

<!-- screenshot: step 7 -->

Away from home, turn the Tailscale app on and open the address. Once remote access is on, **Settings → Network → Remote access** has **Show the remote address and QR code** to find them again.

### With Tailscale and your own Headscale server

[Headscale](https://headscale.net/) replaces Tailscale's coordination server with one you run; the robot and your phone keep using the Tailscale client. Follow the Tailscale steps, with these differences:

- **Step 2:** no Tailscale account; tap **Next**.
- **Step 3:** create the key on your server, for the user your phone is on: `headscale preauthkeys create --user <user>`. It starts with `hskey-auth-` (48 characters without that start before Headscale 0.28).
- **Step 4:** open **Your own Headscale server** and type its address, like `https://headscale.example.com` (with its port if it isn't 443), then paste the key.
- **Step 5:** if the step shows a key expiry date, turn it off on your server instead of the Machines page.
- **Step 6:** in the Tailscale app, set your server's address before you sign in: in its accounts menu, choose the alternate (or custom) coordination server.

Your server needs an `https://` address with a certificate from a public authority, such as Let's Encrypt: the robot refuses `http://`, a self-signed certificate and an address with a path. The server name is 63 characters at most. With an own server set, the robot never logs in to Tailscale's: if yours doesn't answer, it keeps trying and says so.

!!! note "Not tested on a real server yet"
    The robot's connection to a Headscale server has not been tried on a real one yet. Tell us how it goes.

### With NetBird

#### 2. Create a free NetBird account

Tap **Create a NetBird account** and sign up at NetBird cloud. Already have an account, or your own NetBird server? Tap **Next**.

#### 3. Create a setup key

Tap **Open the NetBird setup keys page** (with your own server, open its dashboard instead), then follow the list on the screen: **Create Setup Key**, give it a name, keep it one-off (not reusable), leave **Ephemeral Peers** off, then **Create Setup Key** and copy the key. Any expiry works: NetBird only asks for it at the robot's first login.

#### 4. Paste the key

Paste the setup key. With your own NetBird server, type its management URL too, like `https://netbird.example.com` (with its port if it has one); leave the field empty with NetBird cloud. Tap **Connect** (type the Settings PIN if one is set). A wrong key or URL is refused right there.

#### 5. Wait for the robot to join

The robot joins your NetBird network, usually within a few seconds, at most a minute, and shows up in the dashboard's **Peers** under its name (like `catwandconnect-3f9a`). It always says *Connected (through a relay)*: with NetBird, everything goes through your NetBird relay. A setup key is only used once: after that, the robot logs in with its own device key, which doesn't expire.

#### 6. Install NetBird on your phone

Install the NetBird app from the **App Store** or **Google Play**, open it and sign in with the same account as in step 2 (with your own server, set its address in the app first).

#### 7. Your robot's remote address

As with Tailscale, the last step shows the robot's remote address and its QR code. Away from home, turn NetBird on in the app and open the address.

If your NetBird network uses access control policies, allow your phone to reach the robot (TCP port 80, or all).

## If the key expires

Tailscale only: NetBird's setup key is used once, and the robot's NetBird device key doesn't expire.

Two weeks before the robot's key expires, the main screen shows a banner with the date. **What to do** opens the step where you turn its expiry off. If the key has expired, the banner says so and **New key** opens the key step: create a new key and paste it. **×** hides the banner for a day. There is no banner when remote access is off or the key never expires.

<!-- screenshot: banner -->

## Change the service or the key

Run the setup again and pick the other service, or paste a new key: the robot leaves the network it was on, then joins with the new key. With NetBird, the robot restarts by itself to start the new connection (*Restarting the robot…*), then joins: about 20 seconds. Remove the robot from the old network's admin console or dashboard too.

## Turn it off

In **Settings → Network → Remote access**, untick **Enabled** and tap **Save**. The robot leaves your network at once and forgets its key and its device keys. Remove the robot from the Tailscale admin console or the NetBird dashboard too. To use Remote access again, run the setup with a new key.

## Good to know

- **Firmware updates from afar ask twice.** If the update goes wrong, nobody may be near the robot to power it back. You can still update; the page asks you to confirm a second time.
- **The key stays on the robot.** It is stored in the robot's flash like your Wi-Fi password, and never shown again, never in the robot's log and never in the Diagnostic report. The report hides the robot's address and name on your private network too, and the address of your own server.
- **The camera works too.** When the robot relays the camera's image (a board with PSRAM and an `http://` camera, see [Camera](camera.md#through-the-robot-or-straight-from-the-camera)), the main screen shows it away from home as at home: the robot fetches it from the camera on your home network. Your phone needs nothing more than the Tailscale or NetBird app.
- **The QR code is made on the page.** No outside service sees the robot's address.
- **What the robot connects to.** When it is on, and only then, the robot connects to your service's servers to find your devices, and to your devices: with Tailscale, its coordination server (or your Headscale server), the relays it announces (Tailscale's, unless your server has its own), and Tailscale's and Google's address-discovery (STUN) servers, which tell the robot its public address; with NetBird, its management, signal and relay servers (NetBird cloud's or yours), and an internet time server (`pool.ntp.org`) when the robot doesn't know the time yet, which NetBird needs for its encryption. When it is off, it connects to nothing outside your home ([ADR 0015](adr/0015-the-robot-connects-to-the-owners-remote-access-provider.md)).
- **Up to 32 devices with Tailscale, 8 with NetBird.** The robot keeps the address of that many devices of your network. With more, use access controls ([Tailscale](https://tailscale.com/kb/1018/acls), [NetBird](https://docs.netbird.io/manage/access-control)) so that only your phone can reach the robot: the robot then only gets told about the devices allowed to reach it.
- **NetBird always goes through its relay.** The robot's NetBird client makes no direct connections, so the page is a little slower than over a direct Tailscale path.

## If it does not connect

| Status | What to do |
|------|-------|
| *Connecting…* for more than 2 minutes | Check that the robot's Wi-Fi reaches the internet. Some guest or school networks block Tailscale or NetBird. With your own server, check its address: the page says so when a Headscale server can't be reached. |
| *Key expired: paste a new key* | The key was already used, expired or revoked (with NetBird, also: the robot was removed from your network). Tap **Create a new key** and paste the new one. |
| *Restarting the robot…* | Normal after changing the NetBird key or the service: the robot restarts, then joins. If it stays, reload the page after a minute. |
| *Error, retrying* | The robot retries every 30 seconds. If it lasts, [open an issue](https://github.com/vistorx/CatWandConnect/issues/new/choose) with the Diagnostic report from the Info page. |
| *Needs a board with PSRAM* | Your board has no PSRAM, so Remote access stays off. It needs an ESP32-S3 with PSRAM: see [Which board?](bom.md#which-board). |
