# Vision Audio

**Vision Audio** is an Android-and-ESP32 prototype that combines a wireless camera, tactile controls, AI-assisted image interpretation, and spoken responses. The Android application coordinates capture, provider requests, local session state, and text-to-speech; the ESP32 firmware operates the camera and exposes local HTTP endpoints.

> **Prototype and safety scope:** This repository describes an experimental personal-assistant / wearable-camera prototype. It is not a medical, emergency-response, accessibility certification, or safety-critical system. Follow local recording, privacy, and consent requirements before capturing or transmitting images or audio.

## Project overview

The prototype is designed around two cooperating components:

- **Android app** (`app/`) — Kotlin application, AI-provider configuration, image upload, local session handling, Android text-to-speech, Wi-Fi service handling, and the ESP listener foreground service.
- **ESP32 firmware** (`firmware/`) — PlatformIO/Arduino firmware for ESP32-CAM AI Thinker and Seeed XIAO ESP32S3 Sense camera configurations, camera controls, trigger handling, power states, and local HTTP endpoints.

The original implementation notes describe a Samsung Galaxy A04s as the target phone and include board-specific wiring examples. Other Android devices or ESP32 camera variants may require adjustments.

## What it does

- Captures images on an ESP32 camera module and serves the latest image over its local Wi-Fi access point.
- Uses a physical button or configured touch pad to trigger capture, send, repeat, and clear actions.
- Sends image/context requests from the Android phone to a selected AI provider (OpenAI, Gemini, or Claude/Anthropic configuration paths are present in the Android build).
- Keeps ESP32 traffic on the local Wi-Fi network while routing external AI traffic over the phone's internet connection when available.
- Reads answers aloud with Android Text-to-Speech and supports Bluetooth audio output.
- Includes listener keep-alive behavior, camera orientation handling, sleep/power controls, and battery-status telemetry paths.

The exact supported features depend on the selected hardware, firmware build flags, Android permissions, provider/model capabilities, and app settings.

## Architecture

```text
ESP32 camera + tactile trigger
        |
        | local Wi-Fi / HTTP
        v
Android application
  - capture and session state
  - image and prompt preparation
  - provider selection / API requests
  - response handling and Android TTS
        |
        | mobile data / HTTPS
        v
Configured AI provider
```

The ESP32 is a camera/trigger endpoint; the Android phone performs AI requests and speech output. The firmware does not need to hold an AI-provider API key.

### Main components

| Path | Responsibility |
|---|---|
| `app/src/main/java/com/example/visionaudio/MainActivity.kt` | Main Android UI, camera/AI workflow, settings, TTS, and device/network coordination |
| `app/src/main/java/com/example/visionaudio/EspListenerKeepAliveService.kt` | Foreground service for the ESP button listener lifecycle |
| `app/src/main/java/com/example/visionaudio/ContextAwareTtsNormalizer.kt` | Text normalization for spoken output |
| `firmware/vision_esp32_camera/vision_esp32_camera.ino` | Main ESP32 camera firmware and local HTTP interface |
| `firmware/vision_esp32_camera/camera_tweak_config.h` | Camera configuration/tuning definitions |
| `firmware/platformio.ini` | PlatformIO environments and board build flags |
| `docs/` | Hardware, battery, implementation, and engineering reference notes |

## Requirements

### Android

- Android Studio with Android SDK Platform 35 installed.
- JDK 21 (the repository's Gradle daemon toolchain is pinned to Java 21).
- Android device running Android 8.0 / API 26 or later.
- Microphone/audio permissions and network permissions as requested by the app.
- Internet access for the configured AI provider.

The project currently declares `compileSdk = 35`, `minSdk = 26`, and `targetSdk = 35`. The active build uses Android Gradle Plugin 8.7.3, Kotlin Android plugin 2.0.21, and Gradle 8.9 through the wrapper.

### Firmware

- PlatformIO Core / PlatformIO IDE.
- An ESP32-CAM AI Thinker or Seeed XIAO ESP32S3 Sense-compatible board and camera module.
- Suitable USB programming interface/cable and a stable regulated power source.
- Wiring appropriate to the selected board and the active trigger mode.

## Build the Android app

1. Clone the repository and open the project root in Android Studio.
2. Allow Gradle sync to complete and install the Android SDK Platform 35 if prompted.
3. Copy `local.properties.example` to `local.properties`.
4. Set `sdk.dir` to the Android SDK location on your machine and configure only the provider/model settings you need.
5. Build from Android Studio or run:

   ```bash
   ./gradlew :app:assembleDebug
   ```

   On Windows PowerShell / Command Prompt:

   ```bat
   gradlew.bat :app:assembleDebug
   ```

The debug APK is normally written to `app/build/outputs/apk/debug/`.

## Build and flash ESP32 firmware

From the repository root:

```bash
cd firmware
pio run -e esp32cam_ai_thinker
pio run -e xiao_esp32s3_sense
```

Upload to the board selected for your hardware:

```bash
pio run -e esp32cam_ai_thinker -t upload
# or
pio run -e xiao_esp32s3_sense -t upload
```

Review `firmware/platformio.ini` before building. Pin assignments, battery-monitor inputs, camera modules, and trigger modes must match the physical board and wiring. Do not assume one environment's pin map is safe for another board.

## First-run hardware flow

1. Flash the matching firmware environment and power the camera board.
2. Connect the phone to the ESP32 access point shown by the firmware.
3. Keep mobile data available for external AI requests; the ESP32 access point itself is a local camera network.
4. Install and open the Android app, configure the AI provider/model, and grant requested permissions.
5. Start the ESP button listener and verify that a capture can be retrieved before testing provider requests.
6. Pair Bluetooth earbuds only after local capture and basic app operation are confirmed.

Board wiring, trigger gestures, sleep behavior, and battery monitor setup are described in:

- [Phase 3/4 implementation notes](docs/implementation-notes/phase-3-4.md)
- [Battery status setup](docs/reference/battery-status-setup.md)
- [Hardware assembly notes](docs/hardware/assembly-notes/)

## Configuration and security

- `local.properties` is local-only and ignored by Git. Start from `local.properties.example`; never replace its placeholders with real credentials in a commit.
- The Android Gradle build reads provider keys from `local.properties` and environment variables, then writes configured values into `BuildConfig` fields. **Any key supplied this way is embedded in the built APK and can be extracted.** This is acceptable only for private prototype testing; it is not a production secret-management design.
- For public distribution, use a backend proxy with server-side credentials, authentication, quotas, and appropriate abuse controls. Do not ship personal or production API keys in an APK.
- The ESP32 firmware currently contains a default access-point password (`vision1234`). Change it in `firmware/vision_esp32_camera/vision_esp32_camera.ino` before field use or public demonstrations, and do not reuse a personal Wi-Fi password.
- The Android manifest enables cleartext traffic because the phone communicates with the local ESP32 HTTP endpoint. Keep that traffic restricted to the trusted local device/network; do not expose the camera endpoint to an untrusted network.
- Image/audio capture and provider uploads may involve personal data. Obtain consent and review the provider's privacy, retention, and data-processing terms before use.

See [SECURITY.md](SECURITY.md) for reporting guidance and the security checklist.

## Repository layout

```text
vision-audio/
├── app/                    # Android application
├── firmware/               # PlatformIO ESP32 firmware
├── docs/
│   ├── engineering-notes/  # Original project notes
│   ├── hardware/           # Wiring/assembly references
│   ├── implementation-notes/
│   └── reference/          # Battery and device-operation notes
├── gradle/                 # Gradle wrapper and version catalog
├── local.properties.example
├── settings.gradle.kts
└── README.md
```

## Validation status

This package is a source/documentation cleanup of the supplied project archive. It does not claim a successful Android build, firmware flash, or hardware test. Verify both build environments and the actual board/phone combination before relying on the prototype.

## License

Released under the MIT License. See [LICENSE](LICENSE).
