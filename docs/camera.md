# Camera

Play with your cat from another room: aim an IP camera at the play area, and the robot's main screen shows its image behind the joystick. The camera is optional, and nothing is recorded.

## What you need

| What | Notes |
|------|-------|
| An IP camera on your Wi-Fi | One that gives an **MJPEG** stream or a **JPEG** snapshot at an `http://` address. An old Android phone or an ESP32-CAM works too. Your camera only gives **RTSP** (most recent brand cameras)? Add the free [go2rtc](#rtsp-cameras). |
| Its address | See [Find the camera's address](#find-the-cameras-address). |
| A robot with PSRAM, if the camera asks for a password or you want to see it away from home | An ESP32-S3 **N16R8** or **N8R8**: see [Which board?](bom.md#which-board). |

The robot has no camera mount: put the camera on a shelf or a wall nearby.

## Set it up

1. Open the camera's address in your phone's browser: it must show the image.
2. On the robot's page, open **Settings → Hardware → Camera**.
3. Paste the address in **Camera address** and pick the **Image type**: **Video stream (MJPEG)** or **Snapshot (JPEG, every second)**.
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

Your phone loads the image straight from the camera, at home only and without a login, when the board has no PSRAM, when the address starts with `https://` or when you untick the box.

<details markdown="1">
<summary>Privacy: who can see what</summary>

- Nothing is recorded and there is no sound. The robot connects to the camera only while a page shows the image.
- Anyone who can open the robot's page can see the image and read the camera's address, but never its login. The login is never in the log or the Diagnostic report either.
- A [Settings PIN](features.md#safety) keeps guests from changing the camera.

</details>

## Find the camera's address

Search the web for your camera's model with "MJPEG URL" or "snapshot URL", or look in its app or web page. Some common ones:

| Camera | Stream (MJPEG) | Snapshot (JPEG) |
|---|---|---|
| Android phone with the *IP Webcam* app | `http://<phone-ip>:8080/video` | `http://<phone-ip>:8080/shot.jpg` |
| ESP32-CAM (CameraWebServer example) | `http://<camera-ip>:81/stream` | `http://<camera-ip>/capture` |
| Through go2rtc | `http://<go2rtc-ip>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` | `http://<go2rtc-ip>:1984/api/frame.jpeg?src=cat_cam_mjpeg` |

Use the camera's IP address and give it a fixed address in your router (a *DHCP reservation*), so it doesn't change. An `https://` address works only if your phone trusts the camera's certificate.

## RTSP cameras

Browsers can't play RTSP. The free [go2rtc](https://github.com/AlexxIT/go2rtc) turns it into an MJPEG stream; it runs on a computer that stays on, such as a Home Assistant server, a Raspberry Pi or a NAS. The camera's password stays in go2rtc, so this also works on a robot without PSRAM.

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
4. In the robot's Settings, use `http://<go2rtc-ip>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` as a **Video stream (MJPEG)**.

go2rtc's page is open to your home network by default; see its README to protect it.

</details>

## Where to put the camera

- **Aimed at the play area**, wide enough to see the wand's whole reach.
- **Out of the cat's reach**, cable tucked away.
- **Not facing a window**, or the cat shows as a dark shape.
- **Close to your Wi-Fi.**

## In Home Assistant

The robot doesn't send its camera to Home Assistant: add the camera there with its own integration, then point the ready-made dashboard's camera card at it. See [Add your camera](home-assistant.md#add-your-camera-optional).

## Troubleshooting

| Problem | What to do |
|---------|---------------|
| *The camera image doesn't load* | Open the address in the same phone's browser. No image there either: the address is wrong or the camera is off. Away from home: the image needs [the robot to relay it](#through-the-robot-or-straight-from-the-camera). |
| *The camera refused the robot's login* | Type the user name and password again in Settings → Hardware → Camera. |
| *The robot can't reach the camera* | Check that the camera is on and that its address and port are right. The page keeps trying by itself. |
| *The camera's answer isn't an image* | The address gives a web page: check its path (for example `/stream` or `/capture`) and the image type. |
| *Too many phones are showing the camera* | Tap **Joystick only** on another phone. |
| The image shows on one phone but not on another | Without the relay, many cheap cameras serve one phone at a time: close the page on the other one, or use [go2rtc](#rtsp-cameras). |
| The image never moves | The address gives a snapshot: pick **Snapshot (JPEG, every second)**. |
| A snapshot shows an error now and then | The camera is slow to answer: use its MJPEG stream if it has one. |
| Settings refuses the address or the login | `rtsp://` needs [go2rtc](#rtsp-cameras). A login needs a board with PSRAM and an `http://` address. |
