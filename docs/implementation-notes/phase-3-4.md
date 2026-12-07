# Vision Audio Prototype — Phase 3/4 implementation

This folder extends the original Android prototype with:

- ESP32 wireless camera support over a local Wi‑Fi access point.
- Physical tactile-button gestures on the camera unit.
- Mobile-data routing for OpenAI/Gemini/Claude API calls, while ESP32 camera traffic stays on local Wi‑Fi.
- Locked-screen ESP listener keep-alive using a foreground Android service, CPU wake lock, and Wi‑Fi lock.
- Local Android Text-to-Speech output for Bluetooth earbuds.
- Firmware-side camera orientation correction (`hmirror`/`vflip`) so Android normally uploads ESP JPEGs unchanged.
- Moderate/deep sleep controls for battery operation.
- Image-size, JPEG, prompt, timeout, and context optimizations.

> Security note: `local.properties` is intentionally not included. Add your own `openai.api.key=...`, `gemini.api.key=...`, or `anthropic.api.key=...` locally and do not commit it. If an API key was ever shared in a project archive, rotate it.

---

## 1. System architecture

```text
ESP32 camera + tactile button
        |
        | local Wi‑Fi AP: VisionCam-AP, http://192.168.4.1
        v
Samsung A04S Android app
        |
        | mobile data only
        v
Selected AI API over mobile data
(OpenAI Responses, Gemini Studio GenerateContent, or Claude/Anthropic Messages)
        |
        v
Android TTS -> Bluetooth earbuds
```

The ESP32 never calls the AI API. It only captures photos and exposes HTTP endpoints to the phone. The phone performs all AI/API/TTS work.

---

## 2. Button gesture behavior

The firmware maps the physical momentary button / tactile pad as follows:

| Gesture on camera button | Firmware event | Android app action |
|---|---|---|
| 1 tap | `capture` | Fetches `/latest.jpg`, stores it as a pending photo, speaks “Photo ready.” |
| Hold / long press | `send` | Sends pending photo(s) to the AI API over mobile data. If none are pending, the app captures one first. |
| 2 taps | `repeat` | Rereads the last AI answer through Android TTS / Bluetooth earbuds. |
| 3 taps | `clear` | Clears pending photos, local transcript, previous AI response id, and last answer. |

The Android app also includes TTS speed controls for rereading answers at 0.5x, 0.75x, 1.0x, 1.25x, 1.5x, or 2.0x speed.

Timing is set in `firmware/vision_esp32_camera/vision_esp32_camera.ino`:

```cpp
LONG_PRESS_MS = 850
MULTI_TAP_WINDOW_MS = 480
DEBOUNCE_MS = 35
```

Tune these constants if the tactile button feels too sensitive or too slow.

---

## 3. ESP32 wiring

### ESP32-CAM / AI Thinker + OV2640

Recommended for the ESP32-CAM prototype shown in your supplied material:

| Item | Connection |
|---|---|
| Camera | OV2640 ribbon camera in ESP32-CAM connector |
| Button leg 1 | GPIO13 |
| Button leg 2 | GND |
| Button pull-up | Internal `INPUT_PULLUP` in firmware |
| Power | 5 V pin and GND from a protected LiPo charger + 5 V boost converter |
| Flash LED | GPIO4 is forced LOW; do not use flash for wearable/pinhole use |

Notes:

- GPIO13 is chosen because it is RTC-capable for deep-sleep wake and is relatively safe if the SD card is not used.
- Do **not** use the SD card at the same time; GPIO13 is shared with SD_DATA3.
- Do **not** feed 5 V into any GPIO. GPIO logic is 3.3 V.
- GPIO0 is only for flashing/boot mode. Do not use it as the user trigger.

### XIAO ESP32S3 Sense / XIAO camera

Recommended for the XIAO prototype:

| Item | Connection |
|---|---|
| Camera | XIAO Sense camera connector / compatible OV2640 or OV5640 module |
| Button leg 1 | XIAO D1 / GPIO2 |
| Button leg 2 | GND |
| Button pull-up | Internal `INPUT_PULLUP` in firmware |
| Power | XIAO battery connector/BAT pads if present, or protected LiPo + regulated 5 V input |

Notes:

- GPIO2 is RTC-capable and avoids the camera pins used by the XIAO ESP32S3 camera interface.
- The OV5640 can do high resolutions, but this prototype intentionally defaults to SVGA for latency and power.

---



### Optional copper tactile-pad / capacitive touch trigger v2

The ESP32 trigger can be a copper pad, foil tape, coin, exposed jumper-wire end,
or small metal plate instead of a mechanical push button.

| Board | Touch pad connection | Notes |
|---|---|---|
| XIAO ESP32S3 Sense | XIAO **D1 / GPIO2 / TOUCH2** | The Seeed XIAO ESP32S3 pin table lists D1 as GPIO2/TOUCH2. Touch the bare metal, not the plastic insulation. |
| ESP32-CAM / AI Thinker | GPIO13 / TOUCH4 | Same GPIO as the old trigger. Do not use the SD card at the same time. |

Rules:

- Connect the copper pad / bare jumper to the touch GPIO only.
- Do **not** connect the touch electrode to 5 V.
- In capacitive-touch mode, do **not** wire the touch electrode to GND either.
- A second wire is not required; your body provides the counterpart capacitance.
- The firmware now performs a final touch calibration automatically on every
  boot/reboot after camera/WiFi/AP startup has settled. Keep the pad released
  during power-up/reset and for the first few seconds after the AP appears.
- You can still recalibrate manually any time with:
  `http://192.168.4.1/config?touch_calibrate=1`
- For a tiny jumper-wire electrode, start with:
  `http://192.168.4.1/config?touch_threshold_percent=97&touch_calibrate=1`
- More sensitive:
  `http://192.168.4.1/config?touch_threshold_percent=99`
- Less sensitive / fewer false triggers:
  `http://192.168.4.1/config?touch_threshold_percent=90`
- Diagnostics:
  `http://192.168.4.1/health` and `http://192.168.4.1/touch`


### Optional copper tactile-pad / capacitive touch trigger

This source tree can be patched so the trigger is a copper pad, foil tape, coin,
small metal plate, or stripped jumper wire instead of a mechanical push button.

| Board | Touch pad connection | Notes |
|---|---|---|
| ESP32-CAM / AI Thinker | GPIO13 / touch T4 | Same GPIO as the old trigger. Do not use the SD card at the same time. |
| XIAO ESP32S3 Sense | XIAO D1 / GPIO2 | Touch-capable on ESP32-S3 and avoids the camera bus pins. |

Wiring rules:

- Connect the copper pad to the touch GPIO only.
- Do **not** connect the touch pad to 5 V.
- A second wire is not required for capacitive touch; your body acts as the
  counterpart capacitance.
- If the pad is noisy, keep the wire short, use a bigger pad, and optionally put
  a nearby GND guard/counter-pad that does **not** touch the signal pad.
- The firmware performs a delayed final calibration on every boot/reboot, so
  keep the pad untouched for the first few seconds after reset.
- Recalibrate manually while the pad is untouched:
  `http://192.168.4.1/config?touch_calibrate=1`
- Check values:
  `http://192.168.4.1/health`
- Tune sensitivity:
  `http://192.168.4.1/config?touch_threshold_percent=80` = more sensitive,
  `http://192.168.4.1/config?touch_threshold_percent=60` = less sensitive.


## 4. Power and battery guidance

### ESP32-CAM prototype

Use this chain:

```text
LiPo cell -> charger/protection board -> 5 V boost converter -> ESP32-CAM 5V + GND
```

Recommended:

- 1000 mAh LiPo for practical testing.
- 250 mAh LiPo only for short proof-of-concept tests.
- A physical slide switch between booster output and ESP32 5 V input.
- A charger/protection board with over-discharge cutoff.
- Short, thicker power wires for the 5 V/ground path. ESP32-CAM current spikes can cause brownouts.

Approximate active current depends on board/camera/AP quality:

- ESP32-CAM AP + camera active: often ~160–260 mA with peaks.
- 250 mAh: can be well under 1 hour in always-awake AP mode.
- 1000 mAh: several hours in mixed use, much longer if deep sleep is used between sessions.

### XIAO ESP32S3 Sense

If the specific XIAO variant includes battery charging, use its BAT/JST connection. If not, use the same protected charger + regulator strategy. Verify with the XIAO board schematic and silkscreen before connecting a LiPo.

---

## 5. Sleep modes

Sleep mode is controlled from the Android app buttons or HTTP:

| Mode | HTTP | Behavior |
|---|---|---|
| Off | `/config?sleep_mode=off` | Wi‑Fi power save disabled. Fastest/reliable, highest current. |
| Moderate | `/config?sleep_mode=moderate` | Keeps AP/server alive, enables Wi‑Fi modem power save. Best default. |
| Deep idle | `/config?sleep_mode=deep` | Runs like moderate while active, then enters deep sleep after idle timeout. AP disappears during sleep. |
| Deep now | `/sleepNow` | Immediately sleeps. Press the camera button to wake. |

Default deep-idle timeout is 180 seconds. Change it with:

```text
http://192.168.4.1/config?sleep_mode=deep&idle_ms=300000
```

Deep sleep is excellent for battery storage/rest, but it is not instant:

1. ESP32 turns off Wi‑Fi.
2. Phone loses the camera AP.
3. Press the button to wake.
4. Wait for `VisionCam-AP` to return.
5. Reconnect phone Wi‑Fi if Android does not reconnect automatically.

For the main usage flow, **moderate sleep** is the most ergonomic default.

---

## 6. Android setup on Samsung A04S

1. Install/open the Android project in Android Studio.
2. Create `local.properties` in the project root:

   ```properties
   sdk.dir=C\:\\Users\\YOUR_USER\\AppData\\Local\\Android\\Sdk
   openai.api.key=YOUR_OPENAI_API_KEY
   # Optional. Example:
   openai.model=gpt-5.2

   # Or use Claude / Anthropic:
   # ai.provider=claude
   # ai.model=claude-3-5-sonnet-20241022
   # anthropic.api.key=YOUR_ANTHROPIC_API_KEY
   ```

3. Build and install on the Samsung A04S.
   The Android app omits/retries unsupported optional API settings, such as `temperature`, when the selected model rejects them. Claude uses Anthropic's `/v1/messages` endpoint; if `ai.max.output.tokens=0`, the app sends a safe default `max_tokens=1024` because Anthropic requires that field.
4. Pair Bluetooth earbuds with the phone.
5. Turn **mobile data ON**.
6. Power the ESP32 camera.
7. Connect phone Wi‑Fi to:

   ```text
   SSID: VisionCam-AP
   password: vision1234
   ```

8. If Android warns “Wi‑Fi has no internet,” choose the option that keeps the Wi‑Fi connection, but keep mobile data enabled.
9. Open the app and press **Start ESP Button Listener**.
10. Allow the notification permission if Android asks. The app uses a foreground keep-alive notification while the listener is enabled so button events and AI requests can continue after the phone screen is locked.
11. Use the physical button on the camera.

---

## 7. Network routing implementation

The Android app uses two different OkHttp clients:

- ESP32 local HTTP client:
  - Uses the Wi‑Fi `Network.socketFactory`.
  - Calls `http://192.168.4.1/...`.
  - Never sends API data.

- AI API client (OpenAI or Gemini):
  - Uses a cellular `Network.socketFactory` when available.
  - Fails early if only the ESP AP is available and mobile data cannot be found.
  - Does not bind the whole Android process to the ESP Wi‑Fi network.

This is important because Android may otherwise try to send Internet traffic through the no-internet ESP AP.

---

## 8. Phase 4 performance defaults

### Firmware defaults

```cpp
currentFrameSize = FRAMESIZE_SVGA;  // 800x600
jpegQuality = 16;                   // esp32-camera scale: lower = larger/better
```

To make it faster:

```text
http://192.168.4.1/config?framesize=VGA&jpeg_quality=18
```

For very fast testing:

```text
http://192.168.4.1/config?framesize=QVGA&jpeg_quality=20
```

### Android defaults

AI defaults are controlled from `local.properties`, but image resize/quality is
not. The ESP firmware owns the captured frame size, JPEG quality, and orientation;
Android uploads the captured JPEG bytes unchanged and only uses
`image.display.max.dimension` for the on-screen preview bitmap. If you are
running old firmware only, the Android legacy correction field can still be set
manually, but the patched default is `none`.

```properties
image.display.max.dimension=1600

openai.max.output.tokens=0
openai.answer.max.chars=0
openai.image.detail=high
openai.reasoning.effort=high
openai.text.verbosity=high
```

`openai.max.output.tokens=0` means the app omits `max_output_tokens` so the
API/model is not constrained by an app-imposed output-token cap. Lower the ESP
camera profile/frame size/JPEG quality, or lower `openai.image.detail`, if you
need faster/cheaper requests.

---

## 9. Included files

```text
app/src/main/java/com/example/visionaudio/MainActivity.kt
    Updated Android app with ESP polling, gesture handling, mobile routing, context clear/repeat, sleep controls.

app/src/main/AndroidManifest.xml
    Adds network permissions and cleartext local HTTP support.

firmware/vision_esp32_camera/vision_esp32_camera.ino
    ESP32-CAM/XIAO ESP32S3 camera AP + HTTP + button firmware.

firmware/platformio.ini
    PlatformIO environments for ESP32-CAM AI Thinker and XIAO ESP32S3 Sense.
```

---

## 10. Testing checklist

### ESP32 only

Connect to `VisionCam-AP` and open in a browser:

```text
http://192.168.4.1/health
http://192.168.4.1/capture.jpg
http://192.168.4.1/event?after=0
```

Press the camera button:

- 1 tap → `/event?after=0` should eventually show `"type":"capture"`.
- Long press → `"type":"send"`.
- 2 taps → `"type":"repeat"`.
- 3 taps → `"type":"clear"`.

### Android + ESP32

- Start ESP listener.
- 1 tap button: app should show a photo preview and pending count should increase.
- Long press: app should send to the selected AI provider over mobile data, then speak answer.
- 2 taps: last answer rereads through earbuds.
- 3 taps: pending count and AI context reset.

### Failure handling

- If ESP is off: app status shows ESP polling error.
- If mobile data is off: app refuses API request instead of sending through ESP Wi‑Fi.
- If API fails: app speaks a short error and keeps UI responsive.
- If camera capture fails: firmware emits `capture_error`, and app status shows camera error.


---

## Locked-screen operation

When **Start ESP Button Listener** is enabled, the Android app starts a foreground
keep-alive service (`EspListenerKeepAliveService`). The service holds:

- a partial CPU wake lock, so the polling/AI/TTS pipeline is not suspended as
  soon as the screen is locked;
- a Wi‑Fi lock, so the local ESP AP connection is kept alive for
  `http://192.168.4.1`;
- a normal Android foreground-service notification, required by recent Android
  versions for reliable background work.

Keep **mobile data on**. The ESP AP is still only for camera traffic; AI traffic
must use cellular/mobile data.

On Samsung/One UI, also set the app battery mode to **Unrestricted** if the
listener is still killed after several minutes with the screen locked.

---

## Firmware-side camera orientation

The ESP firmware now owns the upside-down/inverted image fix. The default in
`firmware/vision_esp32_camera/camera_tweak_config.h` is:

```cpp
#define VISIONCAM_DEFAULT_ORIENTATION VISIONCAM_ORIENTATION_UPSIDE_DOWN
```

Runtime tests:

```text
http://192.168.4.1/health
http://192.168.4.1/config?orientation=upside_down
http://192.168.4.1/config?orientation=normal
http://192.168.4.1/config?orientation=hmirror
http://192.168.4.1/config?orientation=vflip
```

If your camera module is already mounted upright, change the firmware default to
`VISIONCAM_ORIENTATION_NORMAL` or call `/config?orientation=normal` after boot.

Note: OV sensor `hmirror`/`vflip` can correct normal, mirrored, vertically
flipped, or upside-down images. A physical 90-degree rotation is a different
problem; the ESP32 camera driver does not rotate JPEGs by 90 degrees without
software re-encoding.

### Touch boot calibration timing

To avoid an over-estimated touch baseline immediately after reboot, firmware
builds patched with `VISION_AUDIO_TOUCH_BOOT_STABLE_CALIBRATION_V1` do the final
boot calibration after camera/WiFi/AP/server startup has settled. Defaults:

- `TOUCH_PAD_BOOT_CALIBRATION_SETTLE_MS=1500`
- `TOUCH_PAD_CALIBRATION_SAMPLES=240`
- `TOUCH_PAD_CALIBRATION_DELAY_MS=10`

That is roughly a 1.5 s settle delay plus a 2.4 s sample window. You can verify
the active values at `/touch` in the `boot_calibration_settle_ms`,
`calibration_samples`, and `calibration_delay_ms` fields.

---

## Gemini Studio note (GEMINI_STUDIO_MOBILE_FIX_PATCH_V2)

Gemini Studio / Google AI Studio is selected with:

```properties
ai.provider=gemini
ai.model=gemini-2.5-flash
gemini.api.key=YOUR_GEMINI_API_KEY
```

After rebuilding/reinstalling, use **Reset AI Settings to Config Defaults** in
the app if the phone still shows old saved `openai` / `gpt-*` values. The app
routes both OpenAI and Gemini API calls over cellular/mobile data while ESP32
camera traffic stays on the local no-internet Wi-Fi AP.

