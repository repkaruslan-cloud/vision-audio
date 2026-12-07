# Locked-screen and ESP orientation fixes

## What changed

### Android locked-screen button use
- Added `EspListenerKeepAliveService`.
- When **Start ESP Button Listener** is enabled, Android starts a foreground service.
- The service holds a CPU partial wake lock and a Wi-Fi lock.
- This keeps the ESP polling/local camera connection alive when the phone screen is locked.
- The app asks for notification permission on Android 13+ because foreground services require a notification.
- AI errors spoken through TTS are more specific for mobile-data/network/API-key failures instead of always saying only "error processing the image."

### Firmware-owned image inversion/orientation
- Android app-side ESP correction now defaults to `none`.
- Existing saved app setting `rotate180` is migrated to `none` because firmware now owns the correction.
- Firmware defaults to:
  ```cpp
  #define VISIONCAM_DEFAULT_ORIENTATION VISIONCAM_ORIENTATION_UPSIDE_DOWN
  ```
- That sets:
  ```text
  hmirror=1
  vflip=1
  ```
- The ESP applies that before JPEG encoding, so the JPEG served at `/capture.jpg` and `/latest.jpg` is already corrected.
- New runtime endpoint examples:
  ```text
  http://192.168.4.1/config?orientation=upside_down
  http://192.168.4.1/config?orientation=normal
  http://192.168.4.1/config?orientation=hmirror
  http://192.168.4.1/config?orientation=vflip
  ```

## Important install notes

1. Flash the patched ESP firmware.
2. Rebuild and reinstall the Android app.
3. On the phone, open the app and press **Start ESP Button Listener**.
4. Allow notification permission if Android asks.
5. Leave **Legacy Android ESP image correction** as `none`.
6. Keep mobile data enabled while connected to `VisionCam-AP`.
7. On Samsung/One UI, set the app battery mode to **Unrestricted** if Android still kills the listener after a few minutes locked.

## If the image is now upside down the other way

Your camera module may be mounted upright instead of upside down. Change this in
`firmware/vision_esp32_camera/camera_tweak_config.h`:

```cpp
#define VISIONCAM_DEFAULT_ORIENTATION VISIONCAM_ORIENTATION_NORMAL
```

Then rebuild/flash the ESP firmware.

## Security note

If your project archive contains `local.properties` with real API keys, do not share
that archive. Rotate keys that have already been shared.
