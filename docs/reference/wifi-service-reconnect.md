# Locked-screen ESP Wi-Fi reconnect patch

This patch is app-level only. It does not change ESP firmware and does not stop
the ESP from turning off/on as needed.

## Problem addressed

Some Android/OEM Wi-Fi stacks stop searching for the ESP AP after their Wi-Fi
search threshold while the screen is locked. The app then reconnects only after
the user presses the phone unlock/power button.

## App-side fix

The foreground keep-alive service now owns the locked-screen ESP Wi-Fi reconnect
loop while the ESP Button Listener is enabled:

- foreground service notification stays active;
- partial CPU wake lock stays active;
- Wi-Fi lock stays active;
- service-owned WifiNetworkSpecifier request targets the ESP AP;
- requestNetwork uses a 30 second timeout;
- onUnavailable retries from the service;
- onLost re-arms the Wi-Fi request from the service;
- a watchdog refreshes stale requests while the display is off.

The Activity still owns ESP polling, image requests, AI/mobile-data routing, and
TTS. The service only keeps Android actively re-requesting/searching for the ESP
AP while the phone is locked.

## First-run reminder

On Android 10+ the user must still approve Android's Wi-Fi permission/connection
flow at least once while the ESP AP is awake and visible.
