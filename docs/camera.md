# Camera

Play with your cat from another room: aim an IP camera at the play area, and the robot's main screen shows its image behind the joystick. The camera is optional, and nothing is recorded.

## What you need

| What | Notes |
|------|-------|
| An IP camera on your Wi-Fi | One that gives an **MJPEG** stream or a **JPEG** snapshot at an `http://` address, or **H.264** at an `rtsp://` address (most brand cameras; [experimental](#rtsp-cameras)). An old Android phone or an ESP32-CAM works too. |
| Its address | See [Find the camera's address](#find-the-cameras-address). |
| A robot with PSRAM, for an `rtsp://` camera, one that asks for a password, or to see it away from home | An ESP32-S3 **N16R8** or **N8R8**: see [Which board?](bom.md#which-board). |

The robot has no camera mount: put the camera on a shelf or a wall nearby.

## Set it up

### Let the robot search

The robot can look for the cameras that speak **ONVIF**, a standard of IP cameras, on your home network.

> **Experimental.** The search was only tested with simulated cameras: we had no real ONVIF camera. It may not find yours, or not read it. In that case, set it up [by hand](#by-hand) and [tell us](#the-search-doesnt-find-or-read-your-camera): your report is how we fix it.

1. In the camera's app, turn on ONVIF if there is a setting for it. Some cameras want a separate ONVIF account, created there.
2. On the robot's page, open **Settings → Hardware → Camera** and tap **Search for cameras**. It takes about 4 seconds.
3. Tap your camera, type its login and tap **See its streams**.
4. Tap a stream. The robot recommends a small one, since the image goes through its Wi-Fi.
5. The address is filled in: tap **Save**, then go back to the main screen.

<details markdown="1">
<summary>What you can choose, and why some streams are greyed out</summary>

- **RTSP streams** need an ESP32-S3 with PSRAM. On a board without PSRAM, only a snapshot that asks for no login can be used.
- **H.265 streams can't be used.** In the camera's app, choose H.264 for this stream, or use the secondary stream.
- **Your camera isn't in the list?** Type its IP address (see its app or your router) and tap **Ask this address**. Add the port if you know it, like `192.168.1.50:8000`.
- **The login** goes only to the camera you picked, and is saved only when you tap **Save**.
- The robot searches on your home network only, never through Remote access, and only when you ask.

</details>

### By hand

1. Open the camera's address in your phone's browser: it must show the image. (Not for `rtsp://`: browsers can't open it. Try it in [VLC](https://www.videolan.org/), **Open network stream**.)
2. On the robot's page, open **Settings → Hardware → Camera**.
3. Paste the address in **Camera address** and pick the **Image type**: **Video stream (MJPEG or RTSP)** or **Snapshot (JPEG, every second)**.
4. If the camera asks for a login, type its user name and password.
5. Tap **Save**, then go back to the main screen: the image is behind the joystick.

<details markdown="1">
<summary>Change or remove the camera later</summary>

- **New path or image type:** leave the login fields empty, the robot keeps the saved login.
- **Another camera** (another IP address, name or port): type its login again. The robot never sends one camera's login to another.
- **Forget the camera login** removes the login, **Remove the camera** removes everything.

</details>

## On the main screen

- **Drag the joystick on the image**, as usual. **Joystick only** hides the image and **Show camera** brings it back; each phone remembers its choice.
- **Phone held sideways:** the image fills the screen, with the joystick and **Stow** on it. The rotate button in the image's corner does it for you (on an iPhone, it reminds you to turn the phone).
- **On a computer**, in a wide window, the image takes most of the screen and the controls sit in a column on the right.

## Through the robot or straight from the camera

On a board with PSRAM, **Show the image through the robot** is ticked by default: the robot fetches the image and passes it on to your phone. This way:

- **The camera's login stays on the robot**: your phone never sees it.
- **It works away from home**, through [Remote access](remote-access.md).
- **Two phones at a time** can show the image.

Your phone loads the image straight from the camera, at home only and without a login, when the board has no PSRAM, when the address starts with `https://` or when you untick the box. An `rtsp://` camera always goes through the robot.

<details markdown="1">
<summary>Privacy: who can see what</summary>

- Nothing is recorded and there is no sound. The robot connects to the camera only while a page shows the image.
- Anyone who can open the robot's page can see the image and read the camera's address, but never its login. The login is never in the log or the Diagnostic report either.
- A few cameras want the password inside the address's path (`…user=admin&password=…`): then everyone who opens the page can read it. Give the camera a password of its own.
- A [Settings PIN](features.md#safety) keeps guests from changing the camera.

</details>

## Find the camera's address

Search the web for your camera's model with "MJPEG URL" or "snapshot URL", or look in its app or web page. Some common ones:

| Camera | Stream (MJPEG) | Snapshot (JPEG) |
|---|---|---|
| Android phone with the *IP Webcam* app | `http://<phone-ip>:8080/video` | `http://<phone-ip>:8080/shot.jpg` |
| ESP32-CAM (CameraWebServer example) | `http://<camera-ip>:81/stream` | `http://<camera-ip>/capture` |
| Through go2rtc | `http://<go2rtc-ip>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` | `http://<go2rtc-ip>:1984/api/frame.jpeg?src=cat_cam_mjpeg` |

For an `rtsp://` address, search for "RTSP URL": see [RTSP cameras](#rtsp-cameras).

Use the camera's IP address and give it a fixed address in your router (a *DHCP reservation*), so it doesn't change. An `https://` address works only if your phone trusts the camera's certificate.

## RTSP cameras

> [!WARNING]
> RTSP is **experimental**: it has only been tried with test servers, never with a real camera. Yours may work or not. Either way, [tell us](#tell-us-how-it-goes): that is how it gets better.

On an [ESP32-S3 with PSRAM](bom.md#which-board), the robot opens the camera's RTSP stream and passes its video on to your phone as it is, without converting it. So the camera decides what works:

- **H.264, not H.265.** Most browsers can't show H.265 (also called HEVC, or "smart" or "+" encoding). Choose H.264 in the camera's app.
- **The second stream is often the better one.** Cameras usually have a main stream (large) and a second one, called sub, secondary or low quality. It starts faster, copes with weaker Wi-Fi, and is often H.264 when the main one isn't.
- **A recent browser.** On an iPhone, iOS 17.1 or later.

**The address** looks like `rtsp://<camera-ip>:554/<path>`; the path is in the camera's manual, or search the web for its model with "RTSP URL". Many cameras need RTSP (or ONVIF) turned on in their app first, sometimes with its own user name and password.

No sound, and no control of the camera itself.

### Tell us how it goes

Whether the image shows or not, tell us: open the robot's **Info** page after trying for a minute, and send the **Diagnostic report** with your camera's **brand and model** ([Getting help](../SUPPORT.md)). The report says how far the robot got with the camera, never its address or login.

### Another way: go2rtc

For an H.265 camera, a robot without PSRAM, or if the robot can't show yours, the free [go2rtc](https://github.com/AlexxIT/go2rtc) turns RTSP into an MJPEG stream. It runs on a computer that stays on, such as a Home Assistant server, a Raspberry Pi or a NAS. The camera's password stays in go2rtc.

<details markdown="1">
<summary>Set up go2rtc</summary>

1. Install go2rtc: on Home Assistant OS, add the go2rtc app from [AlexxIT's apps repository](https://github.com/AlexxIT/hassio-addons); elsewhere, use its Docker image or its single binary (see its README).
2. In its `go2rtc.yaml`, add your camera, and a second stream that converts it to MJPEG:

    ```yaml
    streams:
      cat_cam: rtsp://user:password@192.168.1.50:554/stream1
      cat_cam_mjpeg: ffmpeg:cat_cam#video=mjpeg
    ```

    The RTSP address and its path (`/stream1` here) come from your camera's manual.
3. Open go2rtc's page, `http://<go2rtc-ip>:1984/`, and check that `cat_cam_mjpeg` plays.
4. In the robot's Settings, use `http://<go2rtc-ip>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` as a **Video stream (MJPEG or RTSP)**.

go2rtc's page is open to your home network by default; see its README to protect it.

</details>

## Where to put the camera

- **Aimed at the play area**, wide enough to see the wand's whole reach.
- **Out of the cat's reach**, cable tucked away.
- **Not facing a window**, or the cat shows as a dark shape.
- **Close to your Wi-Fi.**

## In Home Assistant

The robot doesn't send its camera to Home Assistant: add the camera there with its own integration, then point the ready-made dashboard's camera card at it. See [Add your camera](home-assistant.md#add-your-camera-optional).

## The search doesn't find or read your camera

The search is experimental, and each brand has its own way of speaking ONVIF. To help us support yours:

1. Search again, so that the robot's log holds what happened.
2. Open **Settings → Info** and tap **Copy the report**. The search writes no address, name or login in it.
3. Send it with your camera's **brand and model**: [open an issue](https://github.com/vistorx/CatWandConnect/issues/new/choose) or post it on [Discord](https://discord.gg/Rbqge3v9dk) (see [Getting help](../SUPPORT.md)).

If it works, tell us the brand and model too. Meanwhile, set the camera up [by hand](#by-hand).

## Troubleshooting

| Problem | What to do |
|---------|---------------|
| **Search for cameras** finds nothing | Check that the camera is on the same Wi-Fi network (not a guest network) and that ONVIF is on in its app, then type its IP address and tap **Ask this address**. Still nothing: set it up [by hand](#by-hand). |
| The camera refuses the login during the search | Use its ONVIF account if its app has one. Many cameras block logins for a few minutes after several wrong ones. |
| *The camera image doesn't load* | Open the address in the same phone's browser. No image there either: the address is wrong or the camera is off. Away from home: the image needs [the robot to relay it](#through-the-robot-or-straight-from-the-camera). |
| *The camera refused the robot's login* | Type the user name and password again in Settings → Hardware → Camera. So as not to lock your account on the camera, the robot tries a refused login again only after 30 minutes, or once you save it again. |
| *The robot can't reach the camera* | Check that the camera is on and that its address and port are right. The page keeps trying by itself. |
| *The camera's answer isn't an image* | The address gives a web page, or its path is wrong: check it (for example `/stream` or `/capture`) and the image type. |
| *This camera sends H.265* | Choose H.264 in the camera's app, or use the address of its second stream. See [RTSP cameras](#rtsp-cameras). |
| *The camera answers but its video doesn't come*, or *its images are too large* | Use the address of its second stream. Then [tell us](#tell-us-how-it-goes). |
| *This browser can't show the camera's video* | Update it, or use a recent Chrome, Safari (iOS 17.1 or later) or Firefox. |
| *Tap the page to start the image* | An iPhone saving its battery doesn't start videos by itself: tap once. |
| An RTSP image freezes, then jumps | Packets get lost or your phone doesn't keep up: use the second stream, or bring the camera and the robot closer to your Wi-Fi. |
| *Too many phones are showing the camera* | Tap **Joystick only** on another phone. |
| The image shows on one phone but not on another | Without the relay, many cheap cameras serve one phone at a time: close the page on the other one, or use [go2rtc](#another-way-go2rtc). |
| The image never moves | The address gives a snapshot: pick **Snapshot (JPEG, every second)**. |
| A snapshot shows an error now and then | The camera is slow to answer: use its MJPEG stream if it has one. |
| Settings refuses the address or the login | An `rtsp://` address needs an ESP32-S3 with PSRAM; without one, see [go2rtc](#another-way-go2rtc). A login needs a board with PSRAM, and an `http://` or `rtsp://` address. |
