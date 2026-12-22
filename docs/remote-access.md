# Remote access

Open the robot's page when you are away from home: start a Play session, watch the camera or Stow the wand from work or on holiday. It is optional, off until you turn it on, and takes about ten minutes to set up.

The robot and your phone join the same private network, run by a service you pick. Only your devices can reach the robot, and no CatWandConnect service sits in the middle.

## Which service?

**Not sure? Take Tailscale.** You can switch later.

| Service | Pick it if | Good to know |
|---|---|---|
| [Tailscale](#with-tailscale) | You want the simplest | Free account for personal use. Direct connection when possible, up to 32 devices. |
| [NetBird](#with-netbird) | You already use NetBird, or want to host everything yourself | Free account, or your own NetBird server. Always through its relay, a little slower, up to 8 devices. |
| [WireGuard](#with-your-own-wireguard-server) | You already run a WireGuard server | No account, but you create the configurations and open the server's UDP port. |
| [Headscale](#with-tailscale-and-your-own-headscale-server) | You already run a Headscale server | Works like Tailscale, without a Tailscale account. |

<details markdown="1">
<summary>What has been tested on a real robot</summary>

- **Tailscale:** tested, including from a phone away from home.
- **NetBird:** the robot connects; opening its page from a phone has not been tested yet.
- **WireGuard:** tested against a test WireGuard peer, not yet with a real server (a router or a home server).
- **Headscale:** not tested yet.

Tried one of the last three? [Tell us how it went](../SUPPORT.md).

</details>

## What you need

| What | Notes |
|------|-------|
| A board with PSRAM | An ESP32-S3 with 8 MB of PSRAM, like the ESP32-S3-DevKitC-1 **N16R8** or **N8R8**. It doesn't fit inside the Mk3 body yet. On other boards, Remote access stays off. See [Which board?](bom.md#which-board). |
| A phone or computer on the robot's Wi-Fi | For the setup. |
| Your phone | The setup links to the service's app. |

## Set it up

On the robot's page, open **Settings → Network → Remote access** and tap **Set up remote access**. The robot guides you through seven steps.

### 1. Choose a service

Pick **Tailscale**, **NetBird** or **WireGuard** and tap **Next**. For Headscale, pick **Tailscale**.

<!-- screenshot: step 1 -->

Then follow the part for your service:

- [With Tailscale](#with-tailscale)
- [With Tailscale and your own Headscale server](#with-tailscale-and-your-own-headscale-server)
- [With NetBird](#with-netbird)
- [With your own WireGuard server](#with-your-own-wireguard-server)

### With Tailscale

#### 2. Create a free Tailscale account

Tap **Create a Tailscale account** and sign up. Already have one? Tap **Next**.

<!-- screenshot: step 2 -->

#### 3. Create an auth key

Tap **Open the Tailscale keys page**, then:

1. Tap **Generate auth key**.
2. Leave **Reusable** and **Ephemeral** off. Turn **Pre-approved** on if it is shown.
3. Set the longest expiry you can (90 days at most).
4. Tap **Generate key** and copy the key. It starts with `tskey-auth-`.

<!-- screenshot: step 3 -->

#### 4. Paste the key

Paste the key and tap **Connect**.

<!-- screenshot: step 4 -->

#### 5. Wait for the robot to join

It takes a few seconds, at most a minute. *Connected (direct)* and *Connected (through a relay)* are both fine and both encrypted; a relay is only a little slower.

If the step shows a key expiry date, turn it off, or the robot leaves your network on that date: tap **Open the Machines page**, find the robot (like `catwandconnect-3f9a`), open its **⋯** menu and choose **Disable key expiry**.

<!-- screenshot: step 5 -->

#### 6. Install Tailscale on your phone

Install the app from the **App Store** or **Google Play** and sign in with the same account.

<!-- screenshot: step 6 -->

#### 7. Your robot's remote address

Scan the QR code with your phone, or tap **Open this address**. The page then offers to add itself to your home screen.

<!-- screenshot: step 7 -->

Away from home, turn the Tailscale app on and open that address. To find it again: **Settings → Network → Remote access → Show the remote address and QR code**.

### With Tailscale and your own Headscale server

[Headscale](https://headscale.net/) is an open-source server that replaces Tailscale's. Not tested on a real server yet.

<details markdown="1">
<summary>Show the Headscale steps</summary>

Your server needs an `https://` address with a certificate from a public authority, such as Let's Encrypt. The robot refuses `http://`, a self-signed certificate, an address with a path, or a server name longer than 63 characters.

Follow the [Tailscale steps](#with-tailscale), with these differences:

- **Step 2:** no account to create; tap **Next**.
- **Step 3:** create the key on your server, for the user your phone is on: `headscale preauthkeys create --user <user>`. It starts with `hskey-auth-` (before Headscale 0.28: 48 characters without that start).
- **Step 4:** open **Your own Headscale server** and type its address, like `https://headscale.example.com` (add the port if it isn't 443), then paste the key.
- **Step 5:** if a key expiry date is shown, turn it off on your server.
- **Step 6:** before you sign in, open the app's accounts menu and choose the alternate (or custom) coordination server, then type your server's address.

The robot then never logs in to Tailscale's server, even when yours doesn't answer.

</details>

### With NetBird

[NetBird](https://netbird.io/) is open source: use NetBird cloud, or your own NetBird server.

<details markdown="1">
<summary>Show the NetBird steps</summary>

#### 2. Create a free NetBird account

Tap **Create a NetBird account** and sign up. Already have an account, or your own server? Tap **Next**.

#### 3. Create a setup key

Tap **Open the NetBird setup keys page** (with your own server, open its dashboard instead), then:

1. Tap **Create Setup Key** and give it a name.
2. Keep it one-off (not reusable) and leave **Ephemeral Peers** off. Any expiry works: the key is only used once.
3. Tap **Create Setup Key** and copy the key. It looks like `A616097E-FCF0-48FA-9354-CA4A61142761`.

#### 4. Paste the setup key

Paste the key and tap **Connect**. With your own server, first type its management URL, like `https://netbird.example.com`; with NetBird cloud, leave that field empty.

#### 5. Wait for the robot to join

It takes a few seconds, at most a minute. The status is always *Connected (through a relay)*: the robot makes no direct connections with NetBird.

#### 6. Install NetBird on your phone

Install the app from the **App Store** or **Google Play** and sign in with the same account (with your own server, set its address in the app first).

If your network has access policies, allow your phone to reach the robot on TCP port 80.

#### 7. Your robot's remote address

Scan the QR code with your phone. Away from home, turn NetBird on and open that address.

</details>

### With your own WireGuard server

The robot and your phone both connect to a [WireGuard](https://www.wireguard.com/) server you already run: a router, a home server or a rented one. No server yet? Tailscale is much simpler.

<details markdown="1">
<summary>Show the WireGuard steps</summary>

#### 2 and 3. Create the robot's configuration

On your server, add a client (a *peer*) **just for the robot**, the way you do for a phone:

```ini
[Interface]
PrivateKey = (the robot's private key)
Address = 10.8.0.5/24

[Peer]
PublicKey = (your server's public key)
PresharedKey = (optional)
AllowedIPs = 10.8.0.0/24
Endpoint = vpn.example.com:51820
```

- **`Address`**: one free IPv4 address on the tunnel's network, which must not be your home network.
- **`AllowedIPs`**: the tunnel's network.
- **`Endpoint`**: your server's name or IPv4 address, and its UDP port, open to the internet.
- **On the server**, let clients reach each other, or your phone won't reach the robot.

#### 4. Paste the configuration

Paste the whole text and tap **Connect**. If something is wrong, the page says what.

#### 5. Wait for your server to answer

*Connected to your server* means it really answered. After a minute and a half without an answer, the page says what to check, and the robot keeps trying.

#### 6 and 7. Your phone, and the robot's address

Install the WireGuard app and add **another** configuration, made on your server for the phone. Away from home, turn it on and open the robot's `Address`, like `http://10.8.0.5/`.

#### What goes through the tunnel

The robot stays reachable at home, whatever the configuration says:

- **Only `AllowedIPs` use the tunnel**, not the robot's other traffic (Home Assistant, the camera). Devices in those ranges can open the robot's page; the robot only calls devices on the tunnel's own network.
- **The tunnel stops at the robot.** It gives no access to the other devices of your home.
- **`0.0.0.0/0` counts as the tunnel's own network**, here `10.8.0.0/24`. If `Address` ends with `/32`, it is refused: write the network in `AllowedIPs`.
- **Ranges that overlap your home network are left out**, and the page says so. If the tunnel itself uses your home network's addresses, the robot doesn't open it.

Limits: one server, one IPv4 address, at most 8 ranges in `AllowedIPs`, no IPv6. `ListenPort`, `MTU` and `PersistentKeepalive` are optional; `DNS` and the lines only `wg-quick` uses are ignored.

</details>

## If the key expires

Only with Tailscale or Headscale, if you left the key's expiry on. Two weeks before the date, the main screen shows a banner:

- **What to do** opens the step that turns the expiry off.
- **New key** (once it has expired) opens the step to create and paste a new one.

<!-- screenshot: banner -->

## Change the service or the key

Run the setup again. With NetBird, the robot may restart by itself first (about 20 seconds). Then remove the old robot from the service you left.

## Turn it off

In **Settings → Network → Remote access**, untick **Enabled** and tap **Save**. The robot leaves the network and forgets its key. Remove it from your service's console or your server too.

## Good to know

- **The camera works too**, when the robot relays its image: see [Camera](camera.md#through-the-robot-or-straight-from-the-camera).
- **The key stays on the robot**, like your Wi-Fi password: never shown again, never in the log or the Diagnostic report.
- **Firmware updates from afar ask twice**: if one goes wrong, nobody may be near the robot.

<details markdown="1">
<summary>More than 32 devices (Tailscale) or 8 (NetBird)</summary>

The robot only keeps that many devices of your network. With more, use access controls ([Tailscale](https://tailscale.com/kb/1018/acls), [NetBird](https://docs.netbird.io/manage/access-control)) so that only your phone can reach the robot: it is then only told about that one.

</details>

<details markdown="1">
<summary>What the robot connects to on the internet</summary>

Nothing while Remote access is off. While it is on ([ADR 0015](adr/0015-the-robot-connects-to-the-owners-remote-access-provider.md)):

- **Tailscale:** its coordination server (or your Headscale server), the relays that server announces, and Tailscale's and Google's STUN servers, which tell the robot its public address.
- **NetBird:** its management, signal and relay servers (NetBird cloud's or yours), and a time server (`pool.ntp.org`) when the robot doesn't know the time.
- **WireGuard:** your server, a name lookup to find it, and the same time server when the robot doesn't know the time.

The QR code is made on the page: no outside service sees the robot's address.

</details>

## If it does not connect

| Status | What to do |
|------|-------|
| *Connecting…* for more than 2 minutes | Check that the robot's Wi-Fi reaches the internet: some guest or school networks block these services. With your own server, check its address. |
| *Key expired: paste a new key* | The key was already used, has expired or was revoked, or the robot was removed from your NetBird network. Tap **Create a new key** and paste the new one. |
| *Restarting the robot…* | Normal with NetBird. If it stays, reload the page after a minute. |
| *Error, retrying* | With WireGuard, the page says why: check that the server runs, that its UDP port is open, that the keys match and that no other device uses the robot's configuration. With another service, if it lasts, [open an issue](https://github.com/vistorx/CatWandConnect/issues/new/choose) with the Diagnostic report. |
| *Needs a board with PSRAM* | See [Which board?](bom.md#which-board). |
