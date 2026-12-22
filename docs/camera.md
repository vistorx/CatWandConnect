# Camera

Play with your cat from another room: with an IP camera aimed at the play area, the robot's main screen shows the camera's image with the joystick on top. You see the cat, the wand and where it goes, and you drag the joystick over the picture.

The camera is optional and yours: any camera that gives an MJPEG stream or a JPEG snapshot over http works, with or without a login (a user name and password), and cameras that only give RTSP work through the free [go2rtc](https://github.com/AlexxIT/go2rtc). The robot has no camera mount: place the camera on a shelf or a wall nearby.

!!! note "Privacy"
    On a robot with PSRAM, the robot fetches the image from the camera and passes it on to your phone ([through the robot](#through-the-robot-or-straight-from-the-camera)); on other boards, your phone loads it straight from the camera. Either way, nothing is recorded and there is no sound. The robot connects to the camera only while a page shows the image, on your home network, and keeps the camera's login to itself: it never shows it again, never logs it and leaves it out of the Diagnostic report. Anyone who can open the robot's page can see the camera and read its address (never its login): set a [Settings PIN](features.md#safety) to keep guests from changing it, and don't aim the camera where people want privacy.

## What you need

| What | Notes |
|------|-------|
| An IP camera on your Wi-Fi | One that gives an **MJPEG** stream or a **JPEG** snapshot at an `http://` address, with or without a login. For a camera that only gives **RTSP** (most recent brand cameras), add go2rtc ([below](#rtsp-cameras)). An old Android phone with an IP camera app, or an ESP32-CAM, works too. |
| For a camera with a login, or to see it away from home | A robot with PSRAM (ESP32-S3 **N16R8** or **N8R8**, see [Which board?](bom.md#which-board)): it relays the image. On other boards, use a camera address without a login, or go2rtc. |
| Its address | From its manual, its app, or its web page: see [Find the camera's address](#find-the-cameras-address). |

## Set it up

1. Check the address in your phone's browser first: it must show the camera's image (a moving one for a stream).
2. On the robot's page, open **Settings → Hardware → Camera**.
3. Paste the address in **Camera address**, and pick the **Image type**: **Video stream (MJPEG)** for a stream, **Snapshot (JPEG, every second)** for a still image the page reloads every second.
4. If the camera asks for a login, type its **Camera user name** and **Camera password**. Leave **Show the image through the robot** ticked.
5. Tap **Save** (type the Settings PIN if one is set).
6. Go back to the main screen: the camera's image is behind the joystick.

The robot never shows the password again: to change the path or the image type later, leave the login fields empty and the robot keeps the saved login. For another camera (another IP address, name or port), type the login again: the robot never sends one camera's login to another. **Forget the camera login** removes it. To stop using the camera, tap **Remove the camera** in the same place; the robot forgets its login too.

## Through the robot or straight from the camera

On a robot with PSRAM (ESP32-S3 N16R8 or N8R8), **Show the image through the robot** is ticked by default: your phone loads the image from the robot, and the robot fetches it from the camera with the saved login and passes it on as it comes, without keeping it. That way:

- **The login stays on the robot.** Your phone never sees it, and browsers that refuse images with a password in their address show it anyway.
- **It works away from home.** Through [Remote access](remote-access.md), your phone reaches the robot, and the robot reaches the camera on your home network.
- **Two phones at a time.** The robot relays the image to two phones at once; a third one shows "Too many phones are showing the camera".

The robot connects to the camera only while a page shows the image, and closes the connection as soon as the page closes or switches to **Joystick only**. It relays `http://` addresses only: with an `https://` camera, or with the box unticked, or on a board without PSRAM, your phone loads the image straight from the camera, as before, and only at home.

## On the main screen

- **The joystick on the image.** The joystick turns see-through over the camera's image and works as usual: drag, the wand follows; let go, it stops. The speed slider, the Play session and Stow stay below.
- **Joystick only.** The button in the image's corner switches to the joystick alone, and back with **Show camera**. Each phone remembers its choice. With the joystick alone, the page stops loading the image.
- **On a computer.** In a wide window the image takes most of the screen, the joystick sits in its bottom right corner, and the positions, speed, Play session and **Stow** stay in a column on the right.
- **Phone held sideways.** The image fills the screen, the joystick sits on the right and **Stow** at the bottom left. Turn the phone upright for the Play session and the speed slider. On a phone, the rotate button in the top right corner of the image does it for you: it switches to full screen sideways, and back upright. Where the browser can't turn the view (iPhone), it reminds you to turn the phone.
- **Away from home.** Through [Remote access](remote-access.md), the image shows when the robot relays it ([through the robot](#through-the-robot-or-straight-from-the-camera)). When your phone loads it straight from the camera, it can't reach the camera from outside: tap **Joystick only**.

## Find the camera's address

Search the web for your camera's model with "MJPEG URL" or "snapshot URL", or look in its app or web page. Some common ones:

| Camera | Stream (MJPEG) | Snapshot (JPEG) |
|---|---|---|
| Android phone with the *IP Webcam* app | `http://<phone-ip>:8080/video` | `http://<phone-ip>:8080/shot.jpg` |
| ESP32-CAM (CameraWebServer example) | `http://<camera-ip>:81/stream` | `http://<camera-ip>/capture` |
| Through go2rtc | `http://<go2rtc-ip>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` | `http://<go2rtc-ip>:1984/api/frame.jpeg?src=cat_cam_mjpeg` |

Use the camera's IP address and give it a fixed address in your router (a *DHCP reservation*), so it doesn't change. An `https://` address works only if the camera has a certificate your phone trusts.

## RTSP cameras

Browsers can't play RTSP, and the robot doesn't relay it. Put [go2rtc](https://github.com/AlexxIT/go2rtc) in between: it is free, runs on a computer that stays on (a Home Assistant server as an app, a Raspberry Pi, a NAS with Docker), connects to the camera with its password, and gives your phones an MJPEG stream without one. On a robot without PSRAM, go2rtc is also the way to use a camera that asks for a login: most browsers refuse an image whose address holds a user name and password (`http://user:password@…`), Chrome and Edge for example.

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

The camera's password then stays in go2rtc. go2rtc's page is open to your home network by default; see its README to protect it.

## Where to put the camera

- **Fixed, aimed at the play area**, wide enough to see the wand's whole reach and the cat around it.
- **Out of the cat's reach**: on a high shelf or a wall, cable tucked away, so it isn't knocked over or chewed.
- **Not facing a window**, or the cat shows as a dark shape against the light.
- **Close to your Wi-Fi**: a stream needs a steady signal.

## In Home Assistant

Home Assistant shows the camera through its own integration (the camera's brand, MJPEG IP Camera or Generic camera), not through the robot: the robot doesn't send the camera's address to Home Assistant. The ready-made dashboards have a camera card to point at it: see [Add your camera](home-assistant.md#add-your-camera-optional).

## Troubleshooting

| Problem | What to check |
|---------|---------------|
| *The camera image doesn't load* | Open the address in the same phone's browser. If it doesn't show there either, the address, the camera's IP or its port is wrong, or the camera is off. If it shows there but not on the robot's page, see the next rows. |
| *The camera refused the robot's login* | The user name or password saved for the camera is wrong: type them again in Settings → Hardware → Camera and Save. |
| *The robot can't reach the camera* | The camera is off, or its address or port is wrong. The robot gives up after 3 seconds; the page tries again when you reload it. |
| *The camera's answer isn't an image* | The address gives a web page, not the image: check its path (for example `/stream` or `/capture`) and the Image type. |
| *Too many phones are showing the camera* | The robot relays the image to two phones at a time: close it on another phone (or tap **Joystick only** there). |
| The address holds `user:password@` | Settings moves the user name and password to their own fields, and the robot keeps them. On a robot without PSRAM, a login can't be used: use [go2rtc](#rtsp-cameras), or a camera address that needs no password. |
| RTSP address (`rtsp://…`) | Settings refuses it: browsers can't play RTSP. Go through [go2rtc](#rtsp-cameras). |
| A still image that never moves | The address gives a snapshot: pick **Snapshot (JPEG, every second)** as the Image type. |
| *Snapshot* blinks or shows an error now and then | The camera is slow to answer: use its MJPEG stream instead if it has one. |
| The image shows on one phone and not on another | The camera serves only one stream at a time (many cheap ones do): close the page on the other phone, or go through go2rtc, which shares one stream with every phone. |
| `https://` address | The robot doesn't relay https, and the phone may not trust the camera's certificate: use its `http://` address. |
| Away from home | The image shows only when the robot relays it: a robot with PSRAM, an `http://` address and **Show the image through the robot** ticked. |
