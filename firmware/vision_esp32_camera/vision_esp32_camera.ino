/*
 * Vision Audio Prototype — ESP32 wireless camera firmware
 *
 * Purpose:
 *   ESP32-CAM / XIAO ESP32S3 Sense hosts a local Wi-Fi AP and HTTP camera API.
 *   The Android app connects to this local AP for snapshots and button events.
 *   The Android app must perform all AI API calls over mobile data, not through this AP.
 *
 * Physical trigger mapping:
 *   1 tap: capture one photo and make it available as /latest.jpg
 *   long press: ask Android app to send pending photo(s) to the AI API
 *   2 taps: ask Android app to reread the last answer by TTS
 *   3 taps: ask Android app to clear pending photos + AI context
 *   4 taps: ask Android app to cancel the active AI request
 *
 * Board selection:
 *   - Arduino IDE: uncomment exactly one board define below, or define it in build flags.
 *   - PlatformIO: use the environments in ../platformio.ini.
 */

// Uncomment one if compiling directly in Arduino IDE:
// #define BOARD_AI_THINKER
// #define BOARD_XIAO_ESP32S3

#if !defined(BOARD_AI_THINKER) && !defined(BOARD_XIAO_ESP32S3)
#define BOARD_AI_THINKER
#endif

#include <Arduino.h>
#include "battery_status_forward.h"
#include "esp_camera.h"
#include "ESP32_OV5640_AF.h"  // VISIONCAM_OV5640_AF_COMPAT_INCLUDE_V1
#include "camera_tweak_config.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include "esp_wifi.h"
#include "esp_sleep.h"
#include "driver/rtc_io.h"
#include <stdarg.h>
#include <string.h>
#include <algorithm>
#include "soc/soc_caps.h"

/* VISION_AUDIO_BOARD_SELECTION_REPAIR_FOR_BATTERY_PATCH_V1
 * If a stale/default BOARD_AI_THINKER define is still present while building
 * the xiao_esp32s3_sense environment, prefer the XIAO pin map and prevent
 * duplicate camera/button macro definitions.
 */
#if defined(BOARD_XIAO_ESP32S3) && defined(BOARD_AI_THINKER)
#undef BOARD_AI_THINKER
#endif



#ifndef SOC_TOUCH_SENSOR_SUPPORTED
#define SOC_TOUCH_SENSOR_SUPPORTED 0
#endif

#if defined(BOARD_XIAO_ESP32S3) && defined(BOARD_AI_THINKER)
// If both board macros are present, prefer the XIAO pin map for the
// xiao_esp32s3_sense build. This prevents duplicate pin macro definitions.
#undef BOARD_AI_THINKER
#endif


/* VISION_AUDIO_BOARD_SELECTION_REPAIR_V1
 * PlatformIO selects the board through build flags. If a board macro was also
 * uncommented manually in the Arduino-IDE section above, both board macros can
 * become defined. Prefer the XIAO pin map for the xiao_esp32s3_sense build and
 * prevent duplicate BOARD_NAME / GPIO macro definitions.
 */
#if defined(BOARD_XIAO_ESP32S3) && defined(BOARD_AI_THINKER)
#undef BOARD_AI_THINKER
#endif

/* VISION_AUDIO_XIAO_BOARD_SELECTION_HARDENING_V2
 * If PlatformIO/manual flags leave both board macros defined, prefer the XIAO
 * pin map for xiao_esp32s3_sense and prevent duplicate AI-Thinker definitions.
 */
#if defined(BOARD_XIAO_ESP32S3) && defined(BOARD_AI_THINKER)
#undef BOARD_AI_THINKER
#endif

#if defined(BOARD_AI_THINKER) && !defined(BOARD_XIAO_ESP32S3)
/*
 * AI-Thinker ESP32-CAM / common OV2640 module.
 * Reference notes from supplied ESP32-CAM product material:
 *   - Module is powered from 5 V.
 *   - ESP32-CAM GPIOs are 3.3 V logic; do not feed 5 V into GPIO.
 * Recommended trigger pin here: GPIO13 to GND, using internal pull-up.
 * GPIO13 is also SD_DATA3; do not use the SD card at the same time.
 */
#define BOARD_NAME "ESP32-CAM AI Thinker"
#define CAMERA_SENSOR_NAME "OV2640"
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22
/* VISION_AUDIO_TRIGGER_PIN_OVERRIDE_V1
 * Default push-button pin for ESP32-CAM AI Thinker.
 * Override from build_flags with -DBUTTON_PIN=<gpio>.
 */
#ifndef BUTTON_PIN
#define BUTTON_PIN        13
#endif
#define FLASH_LED_PIN      4

#elif defined(BOARD_XIAO_ESP32S3)
/*
 * Seeed Studio XIAO ESP32S3 Sense camera pinout used by esp32-camera examples.
 * The supplied XIAO/OV5640 material indicates the camera accessory can support
 * high resolutions, but this prototype intentionally uses low/medium resolution
 * for speed, battery life, and API upload size.
 * Recommended trigger pin: XIAO D1 / GPIO2 to GND, using internal pull-up.
 */
#define BOARD_NAME "XIAO ESP32S3 Sense"
#define CAMERA_SENSOR_NAME "OV2640/OV3660/OV5640"
#define PWDN_GPIO_NUM     -1
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM     10
#define SIOD_GPIO_NUM     40
#define SIOC_GPIO_NUM     39
#define Y9_GPIO_NUM       48
#define Y8_GPIO_NUM       11
#define Y7_GPIO_NUM       12
#define Y6_GPIO_NUM       14
#define Y5_GPIO_NUM       16
#define Y4_GPIO_NUM       18
#define Y3_GPIO_NUM       17
#define Y2_GPIO_NUM       15
#define VSYNC_GPIO_NUM    38
#define HREF_GPIO_NUM     47
#define PCLK_GPIO_NUM     13
/* VISION_AUDIO_TRIGGER_PIN_OVERRIDE_V1
 * Default push-button pin for XIAO ESP32S3 Sense.
 * Override from build_flags with -DBUTTON_PIN=<gpio> or -DBUTTON_PIN=XIAO_Dn.
 */
#ifndef BUTTON_PIN
#define BUTTON_PIN         2
#endif
#define FLASH_LED_PIN     -1
#endif


/* VISION_AUDIO_XIAO_D_PIN_ALIASES_V1
 * Use GPIO numbers internally, but these aliases make PlatformIO build_flags
 * readable. Examples:
 *   -DBUTTON_PIN=XIAO_D2       // D2 / GPIO3, active-low push button to GND
 *   -DTOUCH_PAD_PIN=XIAO_D4    // D4 / GPIO5 / TOUCH5, capacitive electrode
 *
 * XIAO ESP32S3 pin map from the Seeed pin table:
 *   D0=GPIO1  TOUCH1
 *   D1=GPIO2  TOUCH2
 *   D2=GPIO3  TOUCH3
 *   D3=GPIO4  TOUCH4
 *   D4=GPIO5  TOUCH5 / SDA
 *   D5=GPIO6  TOUCH6 / SCL
 *   D6=GPIO43 UART TX, digital only
 *   D7=GPIO44 UART RX, digital only
 *   D8=GPIO7  TOUCH7 / SCK
 *   D9=GPIO8  TOUCH8 / MISO
 *   D10=GPIO9 TOUCH9 / MOSI
 */
#if defined(BOARD_XIAO_ESP32S3)
#ifndef XIAO_D0
#define XIAO_D0 1
#endif
#ifndef XIAO_D1
#define XIAO_D1 2
#endif
#ifndef XIAO_D2
#define XIAO_D2 3
#endif
#ifndef XIAO_D3
#define XIAO_D3 4
#endif
#ifndef XIAO_D4
#define XIAO_D4 5
#endif
#ifndef XIAO_D5
#define XIAO_D5 6
#endif
#ifndef XIAO_D6
#define XIAO_D6 43
#endif
#ifndef XIAO_D7
#define XIAO_D7 44
#endif
#ifndef XIAO_D8
#define XIAO_D8 7
#endif
#ifndef XIAO_D9
#define XIAO_D9 8
#endif
#ifndef XIAO_D10
#define XIAO_D10 9
#endif
#endif

/* VISION_AUDIO_TOUCH_PAD_TRIGGER_PATCH_V2
 * Capacitive tactile-pad trigger, v2
 * ----------------------------------
 * A copper foil pad, metal plate, coin, or the stripped end of a jumper wire can
 * act like the existing trigger button. Connect the pad to TOUCH_PAD_PIN only.
 *
 * VISION_AUDIO_TRIGGER_BOTH_DOC_V1
 * XIAO ESP32S3 Sense:
 *   Default button: D1 / GPIO2 to GND, using the internal pull-up.
 *   Default BOTH-mode touch pad: D0 / GPIO1 / TOUCH1, capacitive electrode only.
 *   Override examples:
 *     -DBUTTON_PIN=XIAO_D2     // D2 / GPIO3 as the push button
 *     -DTOUCH_PAD_PIN=XIAO_D4  // D4 / GPIO5 / TOUCH5 as the touch pad
 *
 * ESP32-CAM AI Thinker:
 *   Button: GPIO13 to GND, using the internal pull-up.
 *   BOTH-mode touch pad: GPIO14 / TOUCH6, capacitive electrode only.
 *   GPIO13/GPIO14 are SD-related pins; do not use the SD card at the same time.
 *
 * Do NOT connect the capacitive pad to 5 V. In touch mode, do NOT wire it to
 * GND either; one bare electrode is enough. Your finger/body supplies the
 * counterpart capacitance. If you use an insulated jumper, touch the exposed
 * metal end, not the plastic.
 *
 * Runtime tuning:
 *   /health                 shows touch diagnostics.
 *   /touch                  streams a short raw-sample diagnostic.
 *   /config?touch_calibrate=1
 *                           recalibrates. Release the pad while doing this.
 *   /config?touch_threshold_percent=97
 *                           high sensitivity, good first value for a bare wire.
 *   /config?touch_threshold_percent=99
 *                           maximum sensitivity.
 *   /config?touch_threshold_percent=90
 *                           less sensitive / fewer false triggers.
 *   /config?touch_activation_delta=35
 *   /config?activation_delta=35
 *                           force the raw activation delta from the phone/app; 0 returns to automatic.
 *
 * touch_threshold_percent semantics:
 *   Higher number = more sensitive. v2 computes an activation delta from
 *   (100 - percent)% of the untouched baseline and accepts raw movement in
 *   either direction. This is more reliable across ESP32, ESP32-S2/S3 Arduino
 *   core versions, and tiny electrodes.
 */
#define VISIONCAM_TRIGGER_BUTTON 0
#define VISIONCAM_TRIGGER_TOUCH  1
#define VISIONCAM_TRIGGER_BOTH   2

#ifndef VISIONCAM_TRIGGER_MODE
#define VISIONCAM_TRIGGER_MODE VISIONCAM_TRIGGER_BOTH
#endif

#ifndef TOUCH_PAD_PIN
/* VISION_AUDIO_TOUCH_SINGLE_PIN_ONLY_V1
 * Tactile-pad scanning is intentionally single-pin.
 *
 * Defaults:
 *   XIAO ESP32S3 Sense: XIAO_D0 / GPIO1 / TOUCH1
 *   ESP32-CAM AI Thinker: GPIO14 / TOUCH6
 *
 * Override from PlatformIO if your electrode is wired elsewhere:
 *   -DTOUCH_PAD_PIN=XIAO_D4
 *   -DTOUCH_PAD_PIN=14
 */
#if defined(BOARD_XIAO_ESP32S3)
#define TOUCH_PAD_PIN XIAO_D0
#elif defined(BOARD_AI_THINKER)
#define TOUCH_PAD_PIN 14
#else
#define TOUCH_PAD_PIN BUTTON_PIN
#endif
#endif

/* VISION_AUDIO_TRIGGER_BOTH_SAME_PIN_GUARD_V1
 * BOTH mode cannot reliably use the same GPIO for a digital pull-up button and
 * a floating capacitive pad. If this warning appears, set TOUCH_PAD_PIN to a
 * different touch-capable GPIO or build with TOUCH-only/BUTTON-only mode.
 */
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH && TOUCH_PAD_PIN == BUTTON_PIN
#warning "VISIONCAM_TRIGGER_BOTH is using one shared GPIO for BUTTON_PIN and TOUCH_PAD_PIN. The runtime fix keeps the button pull-up and also samples touchRead(), but separate GPIOs are still recommended for reliable simultaneous button+pad use."
#endif

#ifndef TOUCH_PAD_READ_SAMPLES
#define TOUCH_PAD_READ_SAMPLES 5
#endif

#ifndef TOUCH_PAD_READ_DELAY_US
#define TOUCH_PAD_READ_DELAY_US 250
#endif

#ifndef TOUCH_PAD_CALIBRATION_SAMPLES
#define TOUCH_PAD_CALIBRATION_SAMPLES 64
#endif

#ifndef TOUCH_PAD_CALIBRATION_DELAY_MS
#define TOUCH_PAD_CALIBRATION_DELAY_MS 2
#endif

#ifndef TOUCH_PAD_CALIBRATION_MAX_SAMPLES
/* VISION_AUDIO_TOUCH_AUTOCAL_PY_PATCH_V1
 * Keep a bounded sample buffer so calibration can use a sorted trimmed mean
 * instead of trusting occasional ESP32 touchRead() startup spikes.
 */
#define TOUCH_PAD_CALIBRATION_MAX_SAMPLES 512
#endif

#if TOUCH_PAD_CALIBRATION_MAX_SAMPLES < 4
#undef TOUCH_PAD_CALIBRATION_MAX_SAMPLES
#define TOUCH_PAD_CALIBRATION_MAX_SAMPLES 4
#endif

#ifndef TOUCH_PAD_CALIBRATION_TRIM_PERCENT
/* Drop this percentage from each end of the sorted calibration sample set. */
#define TOUCH_PAD_CALIBRATION_TRIM_PERCENT 10
#endif

#ifndef TOUCH_PAD_CALIBRATION_VERIFY_SAMPLES
#define TOUCH_PAD_CALIBRATION_VERIFY_SAMPLES 16
#endif

#ifndef TOUCH_PAD_CALIBRATION_VERIFY_DELAY_MS
#define TOUCH_PAD_CALIBRATION_VERIFY_DELAY_MS 2
#endif

#ifndef TOUCH_PAD_CALIBRATION_VERIFY_MULTIPLIER
#define TOUCH_PAD_CALIBRATION_VERIFY_MULTIPLIER 1
#endif

#ifndef TOUCH_PAD_CALIBRATION_VERIFY_MIN_DELTA
#define TOUCH_PAD_CALIBRATION_VERIFY_MIN_DELTA 250
#endif

#ifndef TOUCH_PAD_CALIBRATION_VERIFY_BASELINE_PERCENT
#define TOUCH_PAD_CALIBRATION_VERIFY_BASELINE_PERCENT 2
#endif

#ifndef TOUCH_PAD_BOOT_AUTOCALIBRATION_SUPPRESS_TOUCH_INPUT
/* While the delayed boot auto-calibration is pending, ignore capacitive touch
 * as a trigger/power-hold source. This prevents a stale baseline from putting
 * the device back to sleep before the new per-boot baseline is learned.
 */
#define TOUCH_PAD_BOOT_AUTOCALIBRATION_SUPPRESS_TOUCH_INPUT 1
#endif

#ifndef TOUCH_PAD_BOOT_CALIBRATION_SETTLE_MS
/* VISION_AUDIO_TOUCH_BOOT_STABLE_CALIBRATION_V1
 * After camera/WiFi/AP/server startup, wait this long before the final
 * boot/reboot touch baseline capture. This helps avoid an over-estimated
 * baseline caused by very early ESP32 startup readings.
 */
#define TOUCH_PAD_BOOT_CALIBRATION_SETTLE_MS 1000
#endif


/* VISION_AUDIO_TOUCH_AUTOCAL_AWAKE_FAST_V1
 * Final boot auto-calibration should not average the whole wake/startup drift.
 * After normal startup, wait until touchRead() looks awake/stable, discard the
 * first few reads, take a short sample window, then snap the accepted baseline
 * to the immediate verify/tail average. Existing touch deep-sleep/wake behavior
 * is intentionally left unchanged.
 */
#ifndef TOUCH_PAD_AWAKE_STABLE_WAIT_ENABLE
#define TOUCH_PAD_AWAKE_STABLE_WAIT_ENABLE 1
#endif

#ifndef TOUCH_PAD_AWAKE_STABLE_TIMEOUT_MS
#define TOUCH_PAD_AWAKE_STABLE_TIMEOUT_MS 3500
#endif

#ifndef TOUCH_PAD_AWAKE_STABLE_SAMPLE_MS
#define TOUCH_PAD_AWAKE_STABLE_SAMPLE_MS 50
#endif

#ifndef TOUCH_PAD_AWAKE_STABLE_REQUIRED_SAMPLES
#define TOUCH_PAD_AWAKE_STABLE_REQUIRED_SAMPLES 6
#endif

#ifndef TOUCH_PAD_AWAKE_STABLE_ABS_DELTA
#define TOUCH_PAD_AWAKE_STABLE_ABS_DELTA 120
#endif

#ifndef TOUCH_PAD_AWAKE_STABLE_PERCENT_MILLIS
/* 6 = 0.6 percent of the raw reading. The allowed stable-window movement is
 * max(TOUCH_PAD_AWAKE_STABLE_ABS_DELTA, raw * this / 1000).
 */
#define TOUCH_PAD_AWAKE_STABLE_PERCENT_MILLIS 6
#endif

#ifndef TOUCH_PAD_CALIBRATION_PREROLL_SAMPLES
#define TOUCH_PAD_CALIBRATION_PREROLL_SAMPLES 12
#endif

#ifndef TOUCH_PAD_CALIBRATION_PREROLL_DELAY_MS
#define TOUCH_PAD_CALIBRATION_PREROLL_DELAY_MS 2
#endif

#ifndef TOUCH_PAD_CALIBRATION_SNAP_TO_VERIFY
#define TOUCH_PAD_CALIBRATION_SNAP_TO_VERIFY 1
#endif

/* USER_REPORTED_STABILITY_V3_FIRMWARE:
 * Safer defaults for new/reset touch configuration. Higher threshold percent
 * is more sensitive; 97% plus min_delta=2 accepted noise on some builds.
 */
#ifndef TOUCH_PAD_THRESHOLD_PERCENT
#define TOUCH_PAD_THRESHOLD_PERCENT 93
#endif

#ifndef TOUCH_PAD_MIN_DELTA
#define TOUCH_PAD_MIN_DELTA 8
#endif

#ifndef TOUCH_PAD_ACTIVE_CONFIRM_SAMPLES
#define TOUCH_PAD_ACTIVE_CONFIRM_SAMPLES 3
#endif

#ifndef TOUCH_PAD_ACTIVE_CONFIRM_DELAY_MS
#define TOUCH_PAD_ACTIVE_CONFIRM_DELAY_MS 4
#endif

/*
 * Direction:
 *   0 = auto: trigger when raw moves far enough below OR above baseline.
 *   1 = lower only: classic ESP32 behavior.
 *   2 = higher only: useful for some ESP32-S2/S3/core combinations.
 */
#ifndef TOUCH_PAD_DIRECTION
#define TOUCH_PAD_DIRECTION 0
#endif

/*
 * VISION_AUDIO_TOUCH_PAD_POWER_SLEEP_WAKE_V1
 * The tactile pad now doubles as a soft power control. Keep touch wake enabled
 * so deep sleep can be exited by holding the pad again. Override to 0 only if
 * your exact board/core combination cannot wake reliably from capacitive touch.
 */
#ifndef TOUCH_PAD_DEEP_SLEEP_WAKE
#define TOUCH_PAD_DEEP_SLEEP_WAKE 1
#endif

#ifndef TOUCH_PAD_RECALIBRATE_RETRY_MS
/* VISION_AUDIO_TOUCH_CALIBRATION_RETRY_GUARD_V1
 * When touch calibration fails, do not retry on every loop iteration. In BOTH
 * mode this prevents a bad/missing touch pad from starving the push button.
 */
#define TOUCH_PAD_RECALIBRATE_RETRY_MS 1000
#endif

#ifndef TOUCH_PAD_CALIBRATE_ON_BOOT
/* VISION_AUDIO_TOUCH_CALIBRATE_ON_BOOT_V1
 * Match /config?touch_calibrate=1 automatically every time the ESP32 starts.
 * Leave the touch pad/electrode released during power-up or reset so the boot
 * baseline is measured from the untouched state.
 */
#define TOUCH_PAD_CALIBRATE_ON_BOOT 1
#endif
/* VISION_AUDIO_TOUCH_PAD_POWER_SLEEP_WAKE_V1
 * Soft power behavior for the capacitive tactile pad:
 *   - hold while awake for about 5 s -> enter ESP32 deep sleep
 *   - from deep sleep, hold the pad through touch wake for about 3 s -> boot
 *
 * The post-wake hold is enforced after reset because ESP32 touch wake itself is
 * edge/threshold based and cannot time a 3 s hold while the CPU is fully asleep.
 */
#ifndef TOUCH_PAD_POWER_SLEEP_ENABLE
#define TOUCH_PAD_POWER_SLEEP_ENABLE 1
#endif

#ifndef TOUCH_PAD_POWER_SLEEP_HOLD_MS
#define TOUCH_PAD_POWER_SLEEP_HOLD_MS 5000
#endif

#ifndef TOUCH_PAD_POWER_WAKE_HOLD_MS
#define TOUCH_PAD_POWER_WAKE_HOLD_MS 750
#endif

#ifndef TOUCH_PAD_POWER_WAKE_SAMPLE_MS
#define TOUCH_PAD_POWER_WAKE_SAMPLE_MS 25
#endif

#ifndef TOUCH_PAD_POWER_WAKE_RELEASE_GRACE_MS
#define TOUCH_PAD_POWER_WAKE_RELEASE_GRACE_MS 120
#endif

#ifndef TOUCH_PAD_BOOT_RECALIBRATION_RELEASE_TIMEOUT_MS
#define TOUCH_PAD_BOOT_RECALIBRATION_RELEASE_TIMEOUT_MS 15000
#endif

#ifndef TOUCH_PAD_BOOT_RECALIBRATION_RELEASE_SETTLE_MS
#define TOUCH_PAD_BOOT_RECALIBRATION_RELEASE_SETTLE_MS 500
#endif


/* VISION_AUDIO_TOUCH_DEEP_WAKE_MONITOR_V1
 * Touch deep-sleep wake reliability + diagnostics.
 * TOUCH_PAD_WAKE_PRIORITY_OVER_BUTTON=1 configures touch wake before EXT0.
 * TOUCH_PAD_DEEP_SLEEP_WAKE_THRESHOLD_MODE:
 *   0=auto lower/upper, 1=force lower, 2=force upper, 3=activation-delta.
 */
#ifndef TOUCH_PAD_WAKE_PRIORITY_OVER_BUTTON
#define TOUCH_PAD_WAKE_PRIORITY_OVER_BUTTON 1
#endif

#ifndef TOUCH_PAD_DEEP_SLEEP_WAKE_THRESHOLD_MODE
#define TOUCH_PAD_DEEP_SLEEP_WAKE_THRESHOLD_MODE 0
#endif

#ifndef DEVICE_MONITOR_LOG_ENTRIES
#define DEVICE_MONITOR_LOG_ENTRIES 24
#endif
#if DEVICE_MONITOR_LOG_ENTRIES < 4
#undef DEVICE_MONITOR_LOG_ENTRIES
#define DEVICE_MONITOR_LOG_ENTRIES 4
#endif

#ifndef DEVICE_MONITOR_LOG_MESSAGE_LEN
#define DEVICE_MONITOR_LOG_MESSAGE_LEN 144
#endif
#if DEVICE_MONITOR_LOG_MESSAGE_LEN < 80
#undef DEVICE_MONITOR_LOG_MESSAGE_LEN
#define DEVICE_MONITOR_LOG_MESSAGE_LEN 80
#endif

/* VISION_AUDIO_TOUCH_DEEP_SLEEP_TIMER_BACKUP_WAKE_V1
 * Backup wake path for boards/cores where capacitive touch wake does not fire
 * after the tactile pad has successfully put the ESP32 into deep sleep.
 *
 * The original touch wake path remains enabled. This only adds an RTC timer
 * wake while "off": on each timer wake the firmware checks the saved touch
 * calibration before camera/Wi-Fi startup. If the pad is not held, it goes
 * straight back to deep sleep. If the pad is held, the normal post-wake hold
 * gate accepts the wake. This preserves the existing auto-calibration flow.
 */
#ifndef TOUCH_PAD_DEEP_SLEEP_TIMER_BACKUP_WAKE
#define TOUCH_PAD_DEEP_SLEEP_TIMER_BACKUP_WAKE 1
#endif

#ifndef TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MS
#define TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MS 750
#endif

#ifndef TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MIN_MS
#define TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MIN_MS 250
#endif

/* VISION_AUDIO_POWER_COUNTDOWN_CAMERA_WIFI_TTS_V1
 * Phone-configurable power countdown + Wi-Fi power controls.
 *
 * power_countdown_ms:
 *   0 disables countdown. A positive value starts/restarts from the last
 *   physical push-button press or tactile-pad press, not from HTTP/app traffic.
 *
 * wifi_tx_power_dbm:
 *   Runtime requested soft-AP TX power in dBm. The ESP-IDF driver stores this
 *   internally in quarter-dBm units; very low requested values are attempted and
 *   reported in /health.
 *
 * wifi_power_save:
 *   0/auto = latency-safe AP default (no Wi-Fi PS unless overridden),
 *   1/none = no Wi-Fi PS, 2/min = WIFI_PS_MIN_MODEM,
 *   3/max = WIFI_PS_MAX_MODEM.
 */
#ifndef VISIONCAM_DEFAULT_POWER_COUNTDOWN_MS
#define VISIONCAM_DEFAULT_POWER_COUNTDOWN_MS 0UL
#endif

#ifndef VISIONCAM_POWER_COUNTDOWN_MIN_MS
#define VISIONCAM_POWER_COUNTDOWN_MIN_MS 10000UL
#endif

#ifndef VISIONCAM_POWER_COUNTDOWN_MAX_MS
#define VISIONCAM_POWER_COUNTDOWN_MAX_MS 86400000UL
#endif

#ifndef VISIONCAM_POWER_EVENT_GRACE_MS
#define VISIONCAM_POWER_EVENT_GRACE_MS 1200UL
#endif

#ifndef VISIONCAM_DEFAULT_WIFI_TX_POWER_DBM
#define VISIONCAM_DEFAULT_WIFI_TX_POWER_DBM 20
#endif

#ifndef VISIONCAM_WIFI_TX_POWER_MIN_DBM
#define VISIONCAM_WIFI_TX_POWER_MIN_DBM 1
#endif

#ifndef VISIONCAM_WIFI_TX_POWER_MAX_DBM
#define VISIONCAM_WIFI_TX_POWER_MAX_DBM 20
#endif

/* VISION_AUDIO_WIFI_LATENCY_RESILIENCE_PATCH_V1: AP and JPEG-transfer stability knobs.
 *
 * The ESP soft-AP is a local camera link, not an Internet router. For a phone
 * that is polling /event while also downloading large JPEGs, the lowest-latency
 * default is to avoid Wi-Fi modem sleep while awake. Explicit runtime
 * /config?wifi_power_save=min|max still works for battery tests.
 */
#ifndef VISIONCAM_WIFI_AUTO_DISABLE_PS_FOR_AP
#define VISIONCAM_WIFI_AUTO_DISABLE_PS_FOR_AP 1
#endif

#ifndef VISIONCAM_AP_CHANNEL
#define VISIONCAM_AP_CHANNEL 6
#endif

/* VISION_AUDIO_AP_TUNING_PATCH_V1
 * Runtime AP channel/bandwidth tuning. The phone UI can persist one of the
 * non-overlapping 2.4 GHz channels 1/6/11 and can force HT20 width for lower
 * interference. 20 means force HT20; 0 means driver default/auto.
 */
#ifndef VISIONCAM_AP_BANDWIDTH_MHZ
#define VISIONCAM_AP_BANDWIDTH_MHZ 20
#endif

#ifndef VISIONCAM_AP_MAX_CLIENTS
#define VISIONCAM_AP_MAX_CLIENTS 2
#endif

#ifndef VISIONCAM_HTTP_SEND_CHUNK_SIZE
#define VISIONCAM_HTTP_SEND_CHUNK_SIZE 4096
#endif

#ifndef VISIONCAM_HTTP_CLIENT_TIMEOUT_MS
#define VISIONCAM_HTTP_CLIENT_TIMEOUT_MS 45000UL
#endif

#ifndef BUTTON_POWER_SLEEP_ENABLE
#define BUTTON_POWER_SLEEP_ENABLE 1
#endif

/* VISION_AUDIO_FAST_POWER_ON_LATENCY_FIRMWARE_V1
 * Keep every existing setup/wake function, but remove fixed conservative waits
 * from the power-on path. Override these from build_flags if a specific board
 * needs more settle time.
 */
#ifndef VISIONCAM_BOOT_START_DELAY_MS
#define VISIONCAM_BOOT_START_DELAY_MS 40
#endif

#ifndef VISIONCAM_TIMER_BACKUP_BOOT_START_DELAY_MS
#define VISIONCAM_TIMER_BACKUP_BOOT_START_DELAY_MS 10
#endif

#ifndef VISIONCAM_AP_START_SETTLE_MS
#define VISIONCAM_AP_START_SETTLE_MS 50
#endif




/* VISION_AUDIO_BATTERY_STATUS_V1
 * Voltage-based LiPo/Li-ion battery monitor.
 *
 * The ESP32 has no built-in fuel gauge. This monitor estimates state of charge
 * from a 1-cell battery voltage read through an ADC pin, estimates runtime from
 * a rolling state-based current model, and separately reports a voltage-trend
 * time-to-empty estimate. It is intentionally disabled by default because each
 * board/prototype can wire BAT/VBAT differently and the default XIAO tactile
 * pad already uses D0/GPIO1.
 *
 * Hardware:
 *   LiPo/BAT+ -> resistor divider -> free ADC GPIO, LiPo/BAT- -> GND.
 *   Never connect a 4.2 V LiPo directly to an ESP32 GPIO.
 *   A 100 kΩ / 100 kΩ divider uses BATTERY_DIVIDER_MULTIPLIER_MILLIS=2000.
 *
 * Example PlatformIO build flags for XIAO ESP32S3 using D8/GPIO7 as ADC:
 *   -DBATTERY_ADC_PIN=XIAO_D8
 *   -DBATTERY_DIVIDER_MULTIPLIER_MILLIS=2000
 *   -DBATTERY_CAPACITY_MAH=500
 *   -DBATTERY_IDLE_CURRENT_MA=170
 *   -DBATTERY_MODERATE_IDLE_CURRENT_MA=120
 *   -DBATTERY_CAPTURE_CURRENT_MA=260
 *   -DBATTERY_WIFI_TRANSFER_CURRENT_MA=210
 */
#ifndef BATTERY_ADC_PIN
#define BATTERY_ADC_PIN -1
#endif

#ifndef BATTERY_ADC_SAMPLES
#define BATTERY_ADC_SAMPLES 16
#endif

#ifndef BATTERY_ADC_SAMPLE_DELAY_US
#define BATTERY_ADC_SAMPLE_DELAY_US 1200
#endif

#ifndef BATTERY_ADC_ATTENUATION
#define BATTERY_ADC_ATTENUATION ADC_11db
#endif

#ifndef BATTERY_DIVIDER_MULTIPLIER_MILLIS
#define BATTERY_DIVIDER_MULTIPLIER_MILLIS 2000
#endif

#ifndef BATTERY_CALIBRATION_OFFSET_MV
#define BATTERY_CALIBRATION_OFFSET_MV 0
#endif

#ifndef BATTERY_PRESENT_MIN_MV
#define BATTERY_PRESENT_MIN_MV 2500
#endif

#ifndef BATTERY_EMPTY_MV
#define BATTERY_EMPTY_MV 3300
#endif

#ifndef BATTERY_LOW_MV
#define BATTERY_LOW_MV 3650
#endif

#ifndef BATTERY_CRITICAL_MV
#define BATTERY_CRITICAL_MV 3400
#endif

#ifndef BATTERY_FULL_MV
#define BATTERY_FULL_MV 4200
#endif

#ifndef BATTERY_USE_LIPO_SOC_TABLE
#define BATTERY_USE_LIPO_SOC_TABLE 1
#endif

#ifndef BATTERY_CAPACITY_MAH
#define BATTERY_CAPACITY_MAH 500
#endif

#ifndef BATTERY_ACTIVE_CURRENT_MA
#if defined(BOARD_XIAO_ESP32S3)
#define BATTERY_ACTIVE_CURRENT_MA 170
#else
#define BATTERY_ACTIVE_CURRENT_MA 220
#endif
#endif

#ifndef BATTERY_MODERATE_CURRENT_MA
#define BATTERY_MODERATE_CURRENT_MA BATTERY_ACTIVE_CURRENT_MA
#endif

#ifndef BATTERY_IDLE_CURRENT_MA
#define BATTERY_IDLE_CURRENT_MA BATTERY_ACTIVE_CURRENT_MA
#endif

#ifndef BATTERY_MODERATE_IDLE_CURRENT_MA
#define BATTERY_MODERATE_IDLE_CURRENT_MA BATTERY_MODERATE_CURRENT_MA
#endif

#ifndef BATTERY_DEEP_IDLE_AWAKE_CURRENT_MA
#define BATTERY_DEEP_IDLE_AWAKE_CURRENT_MA BATTERY_MODERATE_CURRENT_MA
#endif

#ifndef BATTERY_HTTP_CURRENT_MA
#define BATTERY_HTTP_CURRENT_MA BATTERY_ACTIVE_CURRENT_MA
#endif

#ifndef BATTERY_CAPTURE_CURRENT_MA
#if defined(BOARD_XIAO_ESP32S3)
#define BATTERY_CAPTURE_CURRENT_MA 260
#else
#define BATTERY_CAPTURE_CURRENT_MA 300
#endif
#endif

#ifndef BATTERY_WIFI_TRANSFER_CURRENT_MA
#if defined(BOARD_XIAO_ESP32S3)
#define BATTERY_WIFI_TRANSFER_CURRENT_MA 210
#else
#define BATTERY_WIFI_TRANSFER_CURRENT_MA 260
#endif
#endif

#ifndef BATTERY_ACTIVITY_WINDOW_SECONDS
#define BATTERY_ACTIVITY_WINDOW_SECONDS 600
#endif

#if BATTERY_ACTIVITY_WINDOW_SECONDS < 30
#undef BATTERY_ACTIVITY_WINDOW_SECONDS
#define BATTERY_ACTIVITY_WINDOW_SECONDS 30
#endif

#ifndef BATTERY_ACTIVITY_BUCKET_SECONDS
#define BATTERY_ACTIVITY_BUCKET_SECONDS 10
#endif

#if BATTERY_ACTIVITY_BUCKET_SECONDS < 1
#undef BATTERY_ACTIVITY_BUCKET_SECONDS
#define BATTERY_ACTIVITY_BUCKET_SECONDS 10
#endif

#define BATTERY_ACTIVITY_BUCKET_COUNT ((BATTERY_ACTIVITY_WINDOW_SECONDS + BATTERY_ACTIVITY_BUCKET_SECONDS - 1) / BATTERY_ACTIVITY_BUCKET_SECONDS)

#ifndef BATTERY_VOLTAGE_TREND_SAMPLE_INTERVAL_MS
#define BATTERY_VOLTAGE_TREND_SAMPLE_INTERVAL_MS 30000
#endif

#ifndef BATTERY_VOLTAGE_TREND_MIN_SPAN_MS
#define BATTERY_VOLTAGE_TREND_MIN_SPAN_MS 180000
#endif

#ifndef BATTERY_VOLTAGE_TREND_MIN_DROP_MV
#define BATTERY_VOLTAGE_TREND_MIN_DROP_MV 12
#endif

#ifndef BATTERY_VOLTAGE_TREND_MAX_SAMPLES
#define BATTERY_VOLTAGE_TREND_MAX_SAMPLES 24
#endif

#if BATTERY_VOLTAGE_TREND_MAX_SAMPLES < 2
#undef BATTERY_VOLTAGE_TREND_MAX_SAMPLES
#define BATTERY_VOLTAGE_TREND_MAX_SAMPLES 2
#endif

#ifndef BATTERY_VOLTAGE_TREND_EMPTY_MV
#define BATTERY_VOLTAGE_TREND_EMPTY_MV BATTERY_EMPTY_MV
#endif

#ifndef BATTERY_CHARGE_CURRENT_MA
#define BATTERY_CHARGE_CURRENT_MA 100
#endif

#ifndef BATTERY_CHARGE_STATUS_PIN
#define BATTERY_CHARGE_STATUS_PIN -1
#endif

#ifndef BATTERY_CHARGE_STATUS_ACTIVE_LOW
#define BATTERY_CHARGE_STATUS_ACTIVE_LOW 1
#endif


/* VISION_AUDIO_TOUCH_SUPPORTED_FIX_V1
 * Arduino-ESP32 / IDF packages can disagree about SOC_TOUCH_SENSOR_SUPPORTED.
 * XIAO ESP32S3 and ESP32 targets used here have touchRead()/touch wake support,
 * so keep the tactile-pad code enabled for them.
 */
#ifndef VISIONCAM_TOUCH_SUPPORTED
#if defined(SOC_TOUCH_SENSOR_SUPPORTED) && SOC_TOUCH_SENSOR_SUPPORTED
#define VISIONCAM_TOUCH_SUPPORTED 1
#elif defined(BOARD_XIAO_ESP32S3) || defined(BOARD_AI_THINKER)
#define VISIONCAM_TOUCH_SUPPORTED 1
#elif defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32S2) || defined(CONFIG_IDF_TARGET_ESP32S3)
#define VISIONCAM_TOUCH_SUPPORTED 1
#else
#define VISIONCAM_TOUCH_SUPPORTED 0
#endif
#endif

/* VISION_AUDIO_TOUCH_SUPPORTED_XIAO_FORCE_V2
 * Final safety override: for the xiao_esp32s3_sense environment, never leave
 * VISIONCAM_TOUCH_SUPPORTED as 0 or deep-sleep touch wake code is compiled out.
 */
#if (defined(BOARD_XIAO_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32S3)) && !VISIONCAM_TOUCH_SUPPORTED
#undef VISIONCAM_TOUCH_SUPPORTED
#define VISIONCAM_TOUCH_SUPPORTED 1
#endif

/* VISION_AUDIO_HARDCODED_TRIGGER_PIN_POOLS_V1
 * VISION_AUDIO_TOUCH_SINGLE_PIN_ONLY_V1
 * Board-specific trigger pins.
 *
 * The physical button side can still keep its fallback pool, but the tactile
 * pad side is deliberately single-pin:
 *
 *   TOUCH_TRIGGER_PINS_TOUCH_ONLY = { TOUCH_PAD_PIN }
 *   TOUCH_TRIGGER_PINS_BOTH       = { TOUCH_PAD_PIN }
 *
 * This prevents duplicate/fallback touch slots from being calibrated/read and
 * makes /touch report exactly one tactile GPIO. To move the tactile electrode,
 * override TOUCH_PAD_PIN instead of scanning every touch-capable pin.
 */

#define VISIONCAM_PIN_COUNT(a) ((uint8_t)(sizeof(a) / sizeof((a)[0])))
#define VISIONCAM_NO_PIN ((int8_t)-1)
#define VISIONCAM_NO_SLOT ((uint8_t)255)

#ifndef VISIONCAM_ENABLE_BUTTON_FALLBACK_PINS
/* VISION_AUDIO_STABILITY_NETWORK_EVENT_PATCH_V1:
 * Default to the configured primary BUTTON_PIN only. The old fallback button
 * pools can read unrelated/floating pins and create commands even when the
 * capacitive touch activation_delta is not active. Set
 * -DVISIONCAM_ENABLE_BUTTON_FALLBACK_PINS=1 to restore fallback scanning.
 */
#define VISIONCAM_ENABLE_BUTTON_FALLBACK_PINS 0
#endif

#if defined(BOARD_XIAO_ESP32S3)
/*
 * XIAO ESP32S3 exposed pin aliases:
 *   D0=GPIO1  TOUCH1
 *   D1=GPIO2  TOUCH2
 *   D2=GPIO3  TOUCH3
 *   D3=GPIO4  TOUCH4
 *   D4=GPIO5  TOUCH5 / SDA
 *   D5=GPIO6  TOUCH6 / SCL
 *   D6=GPIO43 digital only / UART TX
 *   D7=GPIO44 digital only / UART RX
 *   D8=GPIO7  TOUCH7 / SCK
 *   D9=GPIO8  TOUCH8 / MISO
 *   D10=GPIO9 TOUCH9 / MOSI
 */
#ifndef XIAO_D0
#define XIAO_D0 1
#endif
#ifndef XIAO_D1
#define XIAO_D1 2
#endif
#ifndef XIAO_D2
#define XIAO_D2 3
#endif
#ifndef XIAO_D3
#define XIAO_D3 4
#endif
#ifndef XIAO_D4
#define XIAO_D4 5
#endif
#ifndef XIAO_D5
#define XIAO_D5 6
#endif
#ifndef XIAO_D6
#define XIAO_D6 43
#endif
#ifndef XIAO_D7
#define XIAO_D7 44
#endif
#ifndef XIAO_D8
#define XIAO_D8 7
#endif
#ifndef XIAO_D9
#define XIAO_D9 8
#endif
#ifndef XIAO_D10
#define XIAO_D10 9
#endif

#if VISIONCAM_ENABLE_BUTTON_FALLBACK_PINS
static const int8_t BUTTON_TRIGGER_PINS_BUTTON_ONLY[] = {
  BUTTON_PIN,
  XIAO_D0, XIAO_D1, XIAO_D2, XIAO_D3, XIAO_D4, XIAO_D5,
  XIAO_D6, XIAO_D7, XIAO_D8, XIAO_D9, XIAO_D10
};
#else
/* VISION_AUDIO_STABILITY_NETWORK_EVENT_PATCH_V1: strict default avoids false commands from fallback pins. */
static const int8_t BUTTON_TRIGGER_PINS_BUTTON_ONLY[] = { BUTTON_PIN };
#endif

/*
 * VISION_AUDIO_TOUCH_SINGLE_PIN_ONLY_V1
 * BOTH-mode XIAO:
 *   - BUTTON_PIN is still honored first for the physical button.
 *   - The tactile pad no longer scans all XIAO touch-capable GPIOs.
 *   - Only TOUCH_PAD_PIN is sampled/calibrated; default is XIAO_D0/GPIO1.
 *   - If your electrode is wired elsewhere, set -DTOUCH_PAD_PIN=XIAO_Dn.
 */

#if VISIONCAM_ENABLE_BUTTON_FALLBACK_PINS
static const int8_t BUTTON_TRIGGER_PINS_BOTH[] = {
  BUTTON_PIN, XIAO_D1, XIAO_D2, XIAO_D3, XIAO_D6, XIAO_D7
};
#else
/* VISION_AUDIO_STABILITY_NETWORK_EVENT_PATCH_V1: strict default avoids false commands from fallback pins. */
static const int8_t BUTTON_TRIGGER_PINS_BOTH[] = { BUTTON_PIN };
#endif

static const int8_t TOUCH_TRIGGER_PINS_TOUCH_ONLY[] = { TOUCH_PAD_PIN };

static const int8_t TOUCH_TRIGGER_PINS_BOTH[] = { TOUCH_PAD_PIN };

#elif defined(BOARD_AI_THINKER)
/*
 * ESP32-CAM AI Thinker:
 *   Good defaults: GPIO13 button, GPIO14 touch.
 *   Possible when not using SD: GPIO2, GPIO15, GPIO33 if accessible.
 *   Avoid by default: GPIO4 flash LED/SD, GPIO0 camera XCLK/boot, GPIO12
 *   flash-voltage boot strap, GPIO27 camera SIOD, GPIO32 camera PWDN.
 */
#if VISIONCAM_ENABLE_BUTTON_FALLBACK_PINS
static const int8_t BUTTON_TRIGGER_PINS_BUTTON_ONLY[] = {
  BUTTON_PIN, 13, 14, 15, 2, 33
};
#else
/* VISION_AUDIO_STABILITY_NETWORK_EVENT_PATCH_V1: strict default avoids false commands from fallback pins. */
static const int8_t BUTTON_TRIGGER_PINS_BUTTON_ONLY[] = { BUTTON_PIN };
#endif

#if VISIONCAM_ENABLE_BUTTON_FALLBACK_PINS
static const int8_t BUTTON_TRIGGER_PINS_BOTH[] = {
  BUTTON_PIN, 13, 15, 2, 33
};
#else
/* VISION_AUDIO_STABILITY_NETWORK_EVENT_PATCH_V1: strict default avoids false commands from fallback pins. */
static const int8_t BUTTON_TRIGGER_PINS_BOTH[] = { BUTTON_PIN };
#endif

static const int8_t TOUCH_TRIGGER_PINS_TOUCH_ONLY[] = { TOUCH_PAD_PIN };

static const int8_t TOUCH_TRIGGER_PINS_BOTH[] = { TOUCH_PAD_PIN };

#else
static const int8_t BUTTON_TRIGGER_PINS_BUTTON_ONLY[] = { BUTTON_PIN };
static const int8_t BUTTON_TRIGGER_PINS_BOTH[] = { BUTTON_PIN };
static const int8_t TOUCH_TRIGGER_PINS_TOUCH_ONLY[] = { TOUCH_PAD_PIN };
static const int8_t TOUCH_TRIGGER_PINS_BOTH[] = { TOUCH_PAD_PIN };
#endif

#ifndef TOUCH_PAD_MAX_SCAN_PINS
#define TOUCH_PAD_MAX_SCAN_PINS 1
#endif

#ifndef TOUCH_PAD_RECALIBRATE_RETRY_MS
#define TOUCH_PAD_RECALIBRATE_RETRY_MS 1000
#endif

static const char *AP_SSID = "VisionCam-AP";
static const char *AP_PASS = "vision1234";   // 8+ chars; change before field use.

IPAddress apIp(192, 168, 4, 1);
IPAddress apGateway(192, 168, 4, 1);
IPAddress apSubnet(255, 255, 255, 0);

WebServer server(80);

enum SleepMode {
  SLEEP_OFF,
  SLEEP_MODERATE,
  SLEEP_DEEP_IDLE
};

SleepMode sleepMode = SLEEP_MODERATE;

static const uint32_t DEEP_IDLE_TIMEOUT_DEFAULT_MS = 180000UL;
static const uint32_t DEEP_IDLE_TIMEOUT_MIN_MS = 30000UL;
static const uint32_t DEEP_IDLE_TIMEOUT_MAX_MS = 86400000UL;  // 24 h safety clamp.

/*
 * ESP camera capture quality is controlled by camera_tweak_config.h and by the
 * runtime /config endpoint. These are the exact JPEG bytes that the Android
 * app uploads unchanged to OpenAI.
 *
 * esp32-camera JPEG quality is inverted:
 *   lower number = better image / larger file
 *   higher number = smaller file / lower quality
 *
 * Profiles are proportional to the sensor that was actually detected:
 *   tiny   -> smallest/thumbnail transfer tier
 *   low    -> low-latency/smaller image tier (replacement for former typo "x")
 *   medium -> recommended default tier
 *   high   -> higher-detail tier without forcing the sensor max
 *   max    -> max usable still resolution for OV2640/OV3660/OV5640
 */
enum CameraProfile {
  CAMERA_PROFILE_TINY,
  CAMERA_PROFILE_LOW,
  CAMERA_PROFILE_MEDIUM,
  CAMERA_PROFILE_HIGH,
  CAMERA_PROFILE_MAX,
  CAMERA_PROFILE_CUSTOM
};

CameraProfile cameraProfile = CAMERA_PROFILE_MEDIUM;
int jpegQuality = VISIONCAM_MEDIUM_JPEG_QUALITY;
framesize_t currentFrameSize = VISIONCAM_SENSOR_PROBE_FRAMESIZE;

int cameraBrightness = VISIONCAM_MEDIUM_BRIGHTNESS;
int cameraContrast = VISIONCAM_MEDIUM_CONTRAST;
int cameraSaturation = VISIONCAM_MEDIUM_SATURATION;
int cameraSharpness = VISIONCAM_MEDIUM_SHARPNESS;
int cameraAeLevel = VISIONCAM_MEDIUM_AE_LEVEL;
int cameraWhitebal = VISIONCAM_MEDIUM_WHITEBAL;
int cameraAwbGain = VISIONCAM_MEDIUM_AWB_GAIN;
int cameraExposureCtrl = VISIONCAM_MEDIUM_EXPOSURE_CTRL;
int cameraAec2 = VISIONCAM_MEDIUM_AEC2;
int cameraGainCtrl = VISIONCAM_MEDIUM_GAIN_CTRL;
int cameraBpc = VISIONCAM_MEDIUM_BPC;
int cameraWpc = VISIONCAM_MEDIUM_WPC;
int cameraRawGma = VISIONCAM_MEDIUM_RAW_GMA;
int cameraLenc = VISIONCAM_MEDIUM_LENC;
int cameraHmirror = VISIONCAM_MEDIUM_HMIRROR;
int cameraVflip = VISIONCAM_MEDIUM_VFLIP;
gainceiling_t cameraGainCeiling = VISIONCAM_MEDIUM_GAINCEILING;

/* VISIONCAM_RELIABLE_CAPTURE_PATCH_V1
 * Multi-candidate capture and optional assist-light state.
 */
int cameraReliableCaptureEnabled = VISIONCAM_RELIABLE_CAPTURE_DEFAULT ? 1 : 0;
int cameraReliableCaptureCandidateCount = VISIONCAM_RELIABLE_CAPTURE_CANDIDATE_COUNT;
int cameraReliableCaptureCandidateDelayMs = VISIONCAM_RELIABLE_CAPTURE_CANDIDATE_DELAY_MS;
int cameraCaptureAssistLightEnabled = VISIONCAM_CAPTURE_ASSIST_LIGHT_DEFAULT ? 1 : 0;
int cameraCaptureAssistLightWarmupMs = VISIONCAM_CAPTURE_ASSIST_LIGHT_WARMUP_MS;
int cameraCaptureAssistLightHoldAfterMs = VISIONCAM_CAPTURE_ASSIST_LIGHT_HOLD_AFTER_MS;
uint32_t cameraReliableLastCandidateCount = 0;
uint32_t cameraReliableLastBestBytes = 0;
uint32_t cameraReliableLastWorstBytes = 0;
uint8_t cameraReliableLastBestIndex = 0;

/* VISIONCAM_ADAPTIVE_TONE_PATCH_V1
 * Boot/first-capture auto calibration state. These variables are intentionally
 * independent of the existing camera profile variables.
 */
int cameraAdaptiveToneEnabled = VISIONCAM_ADAPTIVE_TONE_DEFAULT ? 1 : 0;
int cameraAdaptiveToneLockAfterAuto = VISIONCAM_ADAPTIVE_TONE_LOCK_AFTER_AUTO ? 1 : 0;
int cameraAdaptiveToneRecalibrateEachCapture = VISIONCAM_ADAPTIVE_TONE_RECALIBRATE_EACH_CAPTURE ? 1 : 0;
int cameraAdaptiveToneSettleFrames = VISIONCAM_ADAPTIVE_TONE_SETTLE_FRAME_COUNT;
int cameraAdaptiveToneSettleDelayMs = VISIONCAM_ADAPTIVE_TONE_SETTLE_FRAME_DELAY_MS;
int cameraAdaptiveToneLockDiscardFrames = VISIONCAM_ADAPTIVE_TONE_LOCK_DISCARD_FRAME_COUNT;
int cameraAdaptiveToneLockDiscardDelayMs = VISIONCAM_ADAPTIVE_TONE_LOCK_DISCARD_DELAY_MS;
int cameraAdaptiveToneAeLevel = VISIONCAM_ADAPTIVE_TONE_AE_LEVEL;
gainceiling_t cameraAdaptiveToneGainCeiling = VISIONCAM_ADAPTIVE_TONE_GAINCEILING;
bool cameraAdaptiveToneCalibrated = false;
uint32_t cameraAdaptiveToneCalibratedAtMs = 0;
uint32_t cameraAdaptiveToneCalibrationCount = 0;

String detectedSensorName = "not_initialized";
uint16_t detectedSensorPid = 0;
framesize_t detectedMaxFrameSize = VISIONCAM_UNKNOWN_SENSOR_MAX_FRAMESIZE;
uint32_t detectedMaxPixels = 0;
bool cameraCapabilitiesReady = false;

framesize_t cameraInitFrameSize = VISIONCAM_SENSOR_PROBE_FRAMESIZE;
uint8_t cameraFrameBufferCount = 0;
uint32_t latestCaptureDurationMs = 0;

uint32_t deepIdleTimeoutMs = DEEP_IDLE_TIMEOUT_DEFAULT_MS;  // After last activity in deep-idle mode.

uint8_t *latestJpeg = nullptr;
size_t latestJpegLen = 0;
uint32_t latestPhotoId = 0;

uint32_t lastActivityMs = 0;

/* VISION_AUDIO_POWER_COUNTDOWN_CAMERA_WIFI_TTS_V1
 * Runtime power-saving state. The countdown baseline is intentionally separate
 * from lastActivityMs so app/HTTP polling does not keep the wearable awake.
 */
uint32_t powerCountdownMs = VISIONCAM_DEFAULT_POWER_COUNTDOWN_MS;
uint32_t powerCountdownLastInputMs = 0;
bool deepSleepRequestPending = false;
uint32_t deepSleepRequestDueMs = 0;
String deepSleepRequestReason = "";
bool sleepEventQueuedForCurrentPowerOff = false;

int wifiTxPowerDbm = VISIONCAM_DEFAULT_WIFI_TX_POWER_DBM;
int wifiTxPowerAppliedQuarterDbm = 0;
int wifiPowerSaveMode = 0;  // 0=auto, 1=none, 2=min, 3=max

/* VISION_AUDIO_AP_TUNING_PATCH_V1 */
int wifiApChannel = VISIONCAM_AP_CHANNEL;
int wifiApBandwidthMhz = VISIONCAM_AP_BANDWIDTH_MHZ;  // 20=force HT20, 0=driver default/auto.
bool wifiApReconfigurePending = false;
uint32_t wifiApReconfigureDueMs = 0;

bool cameraDriverInitialized = false;
bool cameraConfigExplicitlySet = false;


/* VISIONCAM_OV5640_AF_COMPAT_GLOBALS_V1
 * Runtime state for the OV5640 autofocus firmware. This is intentionally kept
 * independent of the existing camera/profile/touch/power state so the patch
 * does not change any non-AF behavior.
 */
OV5640 ov5640Af = OV5640();
bool ov5640AfSensorPresent = false;
bool ov5640AfFirmwareReady = false;
bool ov5640AfContinuousActive = false;
bool ov5640AfRuntimeEnabled = (VISIONCAM_OV5640_AF_ENABLE != 0);
uint8_t ov5640AfLastFwStatus = 0xFF;
uint8_t ov5640AfLastError = 0;
uint32_t ov5640AfLastInitMs = 0;
uint32_t ov5640AfLastCommandMs = 0;

/* VISIONCAM_OV5640_AF_LIVE_STATUS_GLOBALS_V1
 * Derived live focus state. "is_focusing" means the OV5640 AF firmware status
 * register is currently in one of the documented focusing ranges.
 */
bool ov5640AfIsFocusingNow = false;
bool ov5640AfFocusedNow = false;
bool ov5640AfFocusCommandActive = false;
bool ov5640AfFocusActivitySeen = false;
bool ov5640AfLastSingleActivitySeen = false;
bool ov5640AfLastSingleFocusReached = false;
uint8_t ov5640AfLastFocusResult = 0;
uint32_t ov5640AfLastStatusPollMs = 0;
uint32_t ov5640AfLastFocusRequestMs = 0;
uint32_t ov5640AfFocusStartedMs = 0;
uint32_t ov5640AfFocusCompletedMs = 0;
uint32_t ov5640AfLastFocusStateChangeMs = 0;
uint32_t ov5640AfLastFocusDurationMs = 0;

#if BUTTON_POWER_SLEEP_ENABLE
bool buttonPowerHoldTriggered = false;
bool buttonPowerHoldInhibitUntilRelease = false;
uint32_t buttonPowerHoldStartMs = 0;
bool buttonLongPressPendingUntilRelease = false;
#endif


/* Button gesture timing. */
static const uint32_t DEBOUNCE_MS = 35;
static const uint32_t LONG_PRESS_MS = 850;
static const uint32_t MULTI_TAP_WINDOW_MS = 480;

#ifndef VISIONCAM_TRIGGER_BOOT_COMMAND_GUARD_MS
/* VISION_AUDIO_USER_REPORTED_STABILITY_PATCH_V2:
 * Ignore gesture commands briefly after boot/wake. This prevents the same
 * touch/button hold used to wake the ESP from also being interpreted as a
 * photo/send/clear command while the app still thinks the unit was off.
 */
#define VISIONCAM_TRIGGER_BOOT_COMMAND_GUARD_MS 3000
#endif

bool rawButtonState = HIGH;
bool stableButtonState = HIGH;
uint32_t lastDebounceMs = 0;
uint32_t pressStartMs = 0;
bool longPressAlreadySent = false;
uint8_t tapCount = 0;
uint32_t lastReleaseMs = 0;


/* VISION_AUDIO_TOUCH_PAD_TRIGGER_STATE_V2
 * Capacitive tactile-pad state. The values are exported through /health.
 *
 * Use 32-bit values. Some ESP32-S2/S3 Arduino core versions expose larger touch
 * raw values than the original ESP32 examples.
 */
uint32_t touchPadRaw = 0;
uint32_t touchPadBaseline = 0;
uint32_t touchPadThreshold = 0;       // compatibility alias: lower threshold
uint32_t touchPadLowerThreshold = 0;
uint32_t touchPadUpperThreshold = 0;
uint32_t touchPadActivationDelta = 0;
uint32_t touchPadActivationDeltaOverride = 0;  // 0 = compute from percent/min_delta
uint32_t touchPadDelta = 0;
uint16_t touchPadThresholdPercent = TOUCH_PAD_THRESHOLD_PERCENT;
uint32_t touchPadMinDelta = TOUCH_PAD_MIN_DELTA;
bool touchPadReady = false;
bool touchPadActive = false;
bool touchPadLastWentLower = false;
/* VISION_AUDIO_HARDCODED_MULTI_TRIGGER_STATE_V1
 * Per-pin touch calibration and independent source debounce.
 */
uint32_t touchPadRawByIndex[TOUCH_PAD_MAX_SCAN_PINS] = {};
uint32_t touchPadBaselineByIndex[TOUCH_PAD_MAX_SCAN_PINS] = {};
uint32_t touchPadLowerThresholdByIndex[TOUCH_PAD_MAX_SCAN_PINS] = {};
uint32_t touchPadUpperThresholdByIndex[TOUCH_PAD_MAX_SCAN_PINS] = {};
uint32_t touchPadActivationDeltaByIndex[TOUCH_PAD_MAX_SCAN_PINS] = {};
uint32_t touchPadDeltaByIndex[TOUCH_PAD_MAX_SCAN_PINS] = {};
bool touchPadReadyByIndex[TOUCH_PAD_MAX_SCAN_PINS] = {};
bool touchPadActiveByIndex[TOUCH_PAD_MAX_SCAN_PINS] = {};
bool touchPadLastWentLowerByIndex[TOUCH_PAD_MAX_SCAN_PINS] = {};

uint8_t touchPadReadyCount = 0;
uint8_t touchPadActiveSlot = VISIONCAM_NO_SLOT;
int8_t touchPadActiveGpio = VISIONCAM_NO_PIN;

uint32_t touchPadLastCalibrationAttemptMs = 0;

/* VISION_AUDIO_TOUCH_AUTOCAL_PY_PATCH_V1
 * Delayed per-boot touch calibration state.
 *
 * The firmware still loads any saved NVS baseline early so touch wake
 * validation and existing boot behavior keep working. The final baseline is
 * learned later, after camera/WiFi/AP/HTTP startup and a settle delay.
 */
bool touchBootAutoCalibrationPending = false;
bool touchBootAutoCalibrationRunning = false;
bool touchBootAutoCalibrationCompleted = false;
uint32_t touchBootAutoCalibrationDueMs = 0;

/* VISION_AUDIO_TOUCH_PERSISTENT_CALIBRATION_V1
 * Stored in ESP32 NVS Preferences after /config?touch_calibrate=1. With
 * TOUCH_PAD_CALIBRATE_ON_BOOT enabled, the firmware refreshes the calibration
 * automatically on every boot/reboot before saving it again. Disable that
 * macro if you want to load the last saved baseline instead. The pad must be
 * released while calibration runs.
 */
bool touchPadCalibrationLoaded = false;
bool touchPadCalibrationSaved = false;
uint32_t touchPadCalibrationSaveCount = 0;

bool physicalButtonActive = false;
int8_t buttonActiveGpio = VISIONCAM_NO_PIN;

bool rawPhysicalButtonState = HIGH;
bool stablePhysicalButtonState = HIGH;
uint32_t lastPhysicalButtonDebounceMs = 0;

bool rawTouchPadState = HIGH;
bool stableTouchPadState = HIGH;
uint32_t lastTouchPadDebounceMs = 0;
/* VISION_AUDIO_TOUCH_PAD_POWER_SLEEP_WAKE_V1
 * Runtime state for tactile-pad soft power and touch-wake validation.
 */
esp_sleep_wakeup_cause_t bootWakeCause = ESP_SLEEP_WAKEUP_UNDEFINED;
bool bootedFromTouchWake = false;
bool bootedFromTouchTimerWake = false;
bool touchWakeHoldValidated = false;
bool touchWakeHoldRejected = false;
bool touchPowerHoldTriggered = false;
bool touchPowerHoldInhibitUntilRelease = false;
bool triggerGestureInhibitUntilRelease = false;
uint32_t triggerGestureQuietUntilMs = 0;
bool touchLongPressPendingUntilRelease = false;
uint32_t touchPowerHoldStartMs = 0;
RTC_DATA_ATTR uint32_t touchPowerDeepSleepCount = 0;
RTC_DATA_ATTR uint32_t touchPowerTimerWakeCount = 0;


/* VISION_AUDIO_TOUCH_DEEP_WAKE_MONITOR_V1
 * VISION_AUDIO_TOUCH_MONITOR_COMPILE_FIX_V2
 * Data declarations only. Function definitions are intentionally placed after
 * struct VisionEvent so Arduino/PlatformIO auto-generated prototypes do not
 * reference VisionEvent before it is declared.
 */
uint32_t touchPowerSleepHoldMs = TOUCH_PAD_POWER_SLEEP_HOLD_MS;
uint32_t touchPowerWakeHoldMs = TOUCH_PAD_POWER_WAKE_HOLD_MS;
uint32_t touchPowerTimerWakeMs = TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MS;

static const uint32_t DEVICE_MONITOR_MAGIC = 0x56414D31UL;

struct DeviceMonitorEntry {
  uint32_t seq;
  uint32_t boot;
  uint32_t ms;
  char tag[16];
  char msg[DEVICE_MONITOR_LOG_MESSAGE_LEN];
};

RTC_DATA_ATTR uint32_t deviceMonitorMagic = 0;
RTC_DATA_ATTR uint32_t deviceMonitorBootCount = 0;
RTC_DATA_ATTR uint32_t deviceMonitorSeq = 0;
RTC_DATA_ATTR uint8_t deviceMonitorHead = 0;
RTC_DATA_ATTR uint8_t deviceMonitorCount = 0;
RTC_DATA_ATTR uint32_t deviceMonitorLastWakeCause = 0;
RTC_DATA_ATTR uint32_t deviceMonitorLastSleepWakeMask = 0;  // bit0=button, bit1=touch
RTC_DATA_ATTR int32_t deviceMonitorLastButtonPin = -1;
RTC_DATA_ATTR int32_t deviceMonitorLastTouchPin = -1;
RTC_DATA_ATTR int32_t deviceMonitorLastTouchThreshold = 0;
RTC_DATA_ATTR int32_t deviceMonitorLastButtonErr = 0;
RTC_DATA_ATTR int32_t deviceMonitorLastTouchErr = 0;
RTC_DATA_ATTR DeviceMonitorEntry deviceMonitorEntries[DEVICE_MONITOR_LOG_ENTRIES];

/* Small event ring buffer so the Android app can poll without missing quick gestures. */
struct VisionEvent {
  uint32_t id;
  uint32_t ms;
  String type;
  String message;
};

static const uint8_t EVENT_QUEUE_SIZE = 10;
VisionEvent eventQueue[EVENT_QUEUE_SIZE];
uint8_t eventHead = 0;
uint8_t eventCount = 0;
/* ESP_RECONNECT_EVENT_REPLAY_PATCH_V1:
 * Keep event IDs monotonic across ESP deep sleep so an already-running Android
 * listener does not keep polling after an old, higher event_id.
 */
RTC_DATA_ATTR uint32_t nextEventId = 1;

/* VISION_AUDIO_TOUCH_MONITOR_COMPILE_FIX_V2
 * Keep monitor functions after VisionEvent. This avoids the Arduino .ino
 * preprocessor error: "'VisionEvent' has not been declared".
 */
const char *wakeCauseName(esp_sleep_wakeup_cause_t cause) {
  switch (cause) {
    case ESP_SLEEP_WAKEUP_UNDEFINED: return "undefined";
    case ESP_SLEEP_WAKEUP_EXT0: return "ext0_button";
    case ESP_SLEEP_WAKEUP_EXT1: return "ext1";
    case ESP_SLEEP_WAKEUP_TIMER: return "timer";
    case ESP_SLEEP_WAKEUP_TOUCHPAD: return "touchpad";
    case ESP_SLEEP_WAKEUP_ULP: return "ulp";
    default: return "other";
  }
}

const char *espErrLabel(int32_t err) {
  return err == (int32_t)ESP_OK ? "ESP_OK" : "ESP_ERR";
}

void deviceMonitorClear() {
  deviceMonitorMagic = DEVICE_MONITOR_MAGIC;
  deviceMonitorSeq = 0;
  deviceMonitorHead = 0;
  deviceMonitorCount = 0;
  deviceMonitorLastWakeCause = 0;
  deviceMonitorLastSleepWakeMask = 0;
  deviceMonitorLastButtonPin = -1;
  deviceMonitorLastTouchPin = -1;
  deviceMonitorLastTouchThreshold = 0;
  deviceMonitorLastButtonErr = 0;
  deviceMonitorLastTouchErr = 0;
  memset(deviceMonitorEntries, 0, sizeof(deviceMonitorEntries));
}

void deviceMonitorEnsure() {
  if (deviceMonitorMagic != DEVICE_MONITOR_MAGIC ||
      deviceMonitorHead >= DEVICE_MONITOR_LOG_ENTRIES ||
      deviceMonitorCount > DEVICE_MONITOR_LOG_ENTRIES) {
    deviceMonitorClear();
  }
}

void deviceMonitorLog(const char *tag, const char *msg) {
  deviceMonitorEnsure();
  uint8_t slot = deviceMonitorHead;
  DeviceMonitorEntry &entry = deviceMonitorEntries[slot];
  entry.seq = ++deviceMonitorSeq;
  entry.boot = deviceMonitorBootCount;
  entry.ms = millis();
  snprintf(entry.tag, sizeof(entry.tag), "%s", (tag && tag[0]) ? tag : "log");
  snprintf(entry.msg, sizeof(entry.msg), "%s", msg ? msg : "");
  deviceMonitorHead = (uint8_t)((deviceMonitorHead + 1) % DEVICE_MONITOR_LOG_ENTRIES);
  if (deviceMonitorCount < DEVICE_MONITOR_LOG_ENTRIES) deviceMonitorCount++;

  Serial.print("[device-monitor] #");
  Serial.print(entry.seq);
  Serial.print(" boot=");
  Serial.print(entry.boot);
  Serial.print(" ms=");
  Serial.print(entry.ms);
  Serial.print(" ");
  Serial.print(entry.tag);
  Serial.print(": ");
  Serial.println(entry.msg);
}

void deviceMonitorLogf(const char *tag, const char *fmt, ...) {
  char buf[DEVICE_MONITOR_LOG_MESSAGE_LEN];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  buf[sizeof(buf) - 1] = '\0';
  deviceMonitorLog(tag, buf);
}

void deviceMonitorBeginBoot(esp_sleep_wakeup_cause_t cause) {
  deviceMonitorEnsure();
  deviceMonitorBootCount++;
  deviceMonitorLastWakeCause = (uint32_t)cause;
  deviceMonitorLogf("boot", "wake_cause=%s(%u) board=%s", wakeCauseName(cause), (unsigned int)cause, BOARD_NAME);
}


void markActivity() {
  lastActivityMs = millis();
}

String sleepModeName() {
  switch (sleepMode) {
    case SLEEP_OFF:
      return "off";
    case SLEEP_MODERATE:
      return "moderate";
    case SLEEP_DEEP_IDLE:
      return "deep";
  }
  return "moderate";
}

enum BatteryPowerState : uint8_t {
  BATTERY_POWER_IDLE_OFF = 0,
  BATTERY_POWER_IDLE_MODERATE,
  BATTERY_POWER_IDLE_DEEP_AWAKE,
  BATTERY_POWER_HTTP,
  BATTERY_POWER_CAPTURE,
  BATTERY_POWER_WIFI_TRANSFER,
  BATTERY_POWER_STATE_COUNT
};

framesize_t parseFrameSize(String value);
String compactConfigValue(String value);
String cameraOrientationName();
bool applyCameraOrientationValue(String value);
void applyCameraRuntimeSettings();

/* VISIONCAM_OV5640_AF_COMPAT_PROTOTYPES_V1 */
String statusJson();
void sendJson(const String &json);
void resetOv5640AfState();
bool isOv5640SensorPid(uint16_t pid);
String ov5640AfStatusName(uint8_t status);
String ov5640AfErrorName(uint8_t code);
bool initOv5640Autofocus(bool force);
bool applyOv5640AfRequestArgs();
String ov5640AfJson();
void handleFocus();

/* VISIONCAM_OV5640_AF_LIVE_STATUS_PROTOTYPES_V1 */
bool ov5640AfStatusIsFocusing(uint8_t status);
bool ov5640AfStatusIsFocused(uint8_t status);
String ov5640AfLiveStateName(uint8_t status);  // VISIONCAM_OV5640_AF_LIVE_STATUS_PROTOTYPE_LIVESTATE_V2
String ov5640AfFocusResultName(uint8_t code);
uint32_t ov5640AfRequestedWaitMs();
void resetOv5640AfLiveStatus();
void updateOv5640AfLiveStatus(uint8_t status, bool countActivity);
void pollOv5640AfLiveStatus(bool force);
uint8_t waitOv5640AfFocusStatus(uint32_t waitMs);
bool pinReservedForBatteryAdc(int8_t pin);
void setupBatteryStatus();
String batteryStatusJson();
void batteryPowerTrackerBegin();
void batteryUpdatePowerAccounting();
BatteryPowerState batteryIdlePowerStateForCurrentSleepMode();
BatteryPowerState batteryBeginPowerState(BatteryPowerState newState);
void batteryEndPowerState(BatteryPowerState previousState);
void batterySwitchToIdlePowerState();

/* VISION_AUDIO_POWER_COUNTDOWN_CAMERA_WIFI_TTS_V1 */
int clampIntValue(int value, int minValue, int maxValue);
void enqueueEvent(const String &type, const String &message);
bool touchPadBootAutoCalibrationIsPendingOrRunning();
void enterDeepSleepNow();
bool initCamera();
void loadPowerSaveSettings();
void savePowerSaveSettings();
void applyPowerSaveConfigArgsFromRequest();
void applyWiFiPowerSettings();
String wifiPowerSaveModeName();
int normalizeWifiApChannel(int value, int fallback);
int parseWifiApChannel(String value);
int normalizeWifiApBandwidthMhz(int value, int fallback);
int parseWifiApBandwidthMhz(String value);
String wifiApBandwidthModeName();
int actualWifiApBandwidthMhz();
void applyWifiApBandwidthSetting();
void applyWifiApConfigArgsFromRequest();
void scheduleWifiApReconfigure(const char *reason);
void handlePendingWifiApReconfigure();
void startAccessPoint();
uint32_t powerCountdownRemainingMs();
void markPowerCountdownInput(const char *source);
void requestDeepSleep(const char *reason, uint32_t graceMs);
void handlePendingDeepSleep();
void handlePowerCountdownDeepSleep();
void powerDownCameraHardware(const char *reason);
bool ensureCameraReady();


/* VISION_AUDIO_POWER_COUNTDOWN_CAMERA_WIFI_TTS_V1 */
void markPowerCountdownInput(const char *source) {
  powerCountdownLastInputMs = millis();
  markActivity();

  deviceMonitorLogf("power", "countdown baseline reset by %s; countdown_ms=%lu",
                    (source && source[0]) ? source : "input",
                    (unsigned long)powerCountdownMs);
}

uint32_t powerCountdownRemainingMs() {
  if (powerCountdownMs == 0UL) {
    return 0UL;
  }

  uint32_t now = millis();
  uint32_t elapsed = now - powerCountdownLastInputMs;

  if (elapsed >= powerCountdownMs) {
    return 0UL;
  }

  return powerCountdownMs - elapsed;
}

String wifiPowerSaveModeName() {
  switch (wifiPowerSaveMode) {
    case 1:
      return "none";
    case 2:
      return "min";
    case 3:
      return "max";
    default:
      return "auto";
  }
}

int parseWifiPowerSaveMode(String value) {
  String normalized = compactConfigValue(value);

  if (normalized == "0" || normalized == "auto" || normalized == "follow" ||
      normalized == "sleepmode" || normalized == "default") {
    return 0;
  }

  if (normalized == "1" || normalized == "none" || normalized == "off" ||
      normalized == "disabled" || normalized == "false") {
    return 1;
  }

  if (normalized == "2" || normalized == "min" || normalized == "minimum" ||
      normalized == "modem" || normalized == "modemsleep" || normalized == "powersave") {
    return 2;
  }

  if (normalized == "3" || normalized == "max" || normalized == "maximum" ||
      normalized == "maxmodem" || normalized == "strong") {
    return 3;
  }

  return wifiPowerSaveMode;
}

/* VISION_AUDIO_AP_TUNING_PATCH_V1 */
int normalizeWifiApChannel(int value, int fallback) {
  if (value == 1 || value == 6 || value == 11) {
    return value;
  }

  if (fallback == 1 || fallback == 6 || fallback == 11) {
    return fallback;
  }

  int buildDefault = (int)VISIONCAM_AP_CHANNEL;
  if (buildDefault == 1 || buildDefault == 6 || buildDefault == 11) {
    return buildDefault;
  }

  return 6;
}

int parseWifiApChannel(String value) {
  String normalized = compactConfigValue(value);

  if (normalized == "ch1" || normalized == "channel1") return 1;
  if (normalized == "ch6" || normalized == "channel6") return 6;
  if (normalized == "ch11" || normalized == "channel11") return 11;

  return normalizeWifiApChannel(normalized.toInt(), wifiApChannel);
}

int normalizeWifiApBandwidthMhz(int value, int fallback) {
  if (value == 20 || value == 0) {
    return value;
  }

  if (fallback == 20 || fallback == 0) {
    return fallback;
  }

  return 20;
}

int parseWifiApBandwidthMhz(String value) {
  String normalized = compactConfigValue(value);

  if (normalized == "20" || normalized == "20mhz" || normalized == "ht20" ||
      normalized == "force20" || normalized == "force20mhz" ||
      normalized == "forced20" || normalized == "forced20mhz" ||
      normalized == "1" || normalized == "true" || normalized == "yes" ||
      normalized == "on" || normalized == "enable" || normalized == "enabled") {
    return 20;
  }

  if (normalized == "0" || normalized == "auto" || normalized == "default" ||
      normalized == "driver" || normalized == "off" || normalized == "false" ||
      normalized == "no" || normalized == "none" || normalized == "disable" ||
      normalized == "disabled") {
    return 0;
  }

  return normalizeWifiApBandwidthMhz(normalized.toInt(), wifiApBandwidthMhz);
}

String wifiApBandwidthModeName() {
  return wifiApBandwidthMhz == 20 ? "ht20" : "auto";
}

int actualWifiApBandwidthMhz() {
  wifi_bandwidth_t actualBandwidth = WIFI_BW_HT20;
  esp_err_t err = esp_wifi_get_bandwidth(WIFI_IF_AP, &actualBandwidth);

  if (err == ESP_OK && actualBandwidth == WIFI_BW_HT40) {
    return 40;
  }

  return 20;
}

void applyWifiApBandwidthSetting() {
  if (wifiApBandwidthMhz == 20) {
    esp_err_t bwErr = esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20);
    deviceMonitorLogf("wifi", "ap_bandwidth=force_ht20 actual_mhz=%d err=%d/%s",
                      actualWifiApBandwidthMhz(),
                      (int)bwErr,
                      espErrLabel((int32_t)bwErr));
  } else {
    deviceMonitorLogf("wifi", "ap_bandwidth=auto actual_mhz=%d",
                      actualWifiApBandwidthMhz());
  }
}

void scheduleWifiApReconfigure(const char *reason) {
  wifiApReconfigurePending = true;
  wifiApReconfigureDueMs = millis() + 900UL;

  deviceMonitorLogf("wifi", "AP reconfigure scheduled: reason=%s channel=%d bandwidth_mode=%s",
                    (reason && reason[0]) ? reason : "ap settings changed",
                    wifiApChannel,
                    wifiApBandwidthModeName().c_str());
}

void applyWifiApConfigArgsFromRequest() {
  bool changed = false;
  bool channelChanged = false;
  bool bandwidthChanged = false;

  if (server.hasArg("ap_channel") ||
      server.hasArg("wifi_ap_channel") ||
      server.hasArg("wifi_channel")) {
    String value =
      server.hasArg("ap_channel") ? server.arg("ap_channel") :
      server.hasArg("wifi_ap_channel") ? server.arg("wifi_ap_channel") :
      server.arg("wifi_channel");

    int requestedChannel = parseWifiApChannel(value);
    if (requestedChannel != wifiApChannel) {
      wifiApChannel = requestedChannel;
      changed = true;
      channelChanged = true;
      deviceMonitorLogf("config", "ap_channel=%d", wifiApChannel);
    }
  }

  if (server.hasArg("ap_bandwidth_mhz") ||
      server.hasArg("wifi_ap_bandwidth_mhz") ||
      server.hasArg("ap_bandwidth") ||
      server.hasArg("force_20mhz")) {
    String value =
      server.hasArg("ap_bandwidth_mhz") ? server.arg("ap_bandwidth_mhz") :
      server.hasArg("wifi_ap_bandwidth_mhz") ? server.arg("wifi_ap_bandwidth_mhz") :
      server.hasArg("ap_bandwidth") ? server.arg("ap_bandwidth") :
      server.arg("force_20mhz");

    int requestedBandwidthMhz = parseWifiApBandwidthMhz(value);
    if (requestedBandwidthMhz != wifiApBandwidthMhz) {
      wifiApBandwidthMhz = requestedBandwidthMhz;
      changed = true;
      bandwidthChanged = true;
      deviceMonitorLogf("config", "ap_bandwidth_mhz=%d mode=%s",
                        wifiApBandwidthMhz,
                        wifiApBandwidthModeName().c_str());
    }
  }

  if (changed) {
    savePowerSaveSettings();
    scheduleWifiApReconfigure(channelChanged ? "ap channel changed" :
                              bandwidthChanged ? "ap bandwidth changed" :
                              "ap rf settings changed");
  }
}

void handlePendingWifiApReconfigure() {
  if (!wifiApReconfigurePending) {
    return;
  }

  uint32_t now = millis();
  if ((int32_t)(now - wifiApReconfigureDueMs) < 0) {
    return;
  }

  wifiApReconfigurePending = false;
  deviceMonitorLogf("wifi", "Restarting softAP for AP tuning: channel=%d bandwidth_mode=%s",
                    wifiApChannel,
                    wifiApBandwidthModeName().c_str());

  WiFi.softAPdisconnect(true);
  delay(300);
  startAccessPoint();
}

void loadPowerSaveSettings() {
  Preferences prefs;
  uint32_t savedSleepMode = (uint32_t)SLEEP_MODERATE;
  uint32_t savedDeepIdleTimeoutMs = DEEP_IDLE_TIMEOUT_DEFAULT_MS;

  if (prefs.begin("visionPower", true)) {
    powerCountdownMs = prefs.getUInt("pcms", VISIONCAM_DEFAULT_POWER_COUNTDOWN_MS);
    wifiTxPowerDbm = (int)prefs.getInt("txdb", VISIONCAM_DEFAULT_WIFI_TX_POWER_DBM);
    wifiPowerSaveMode = (int)prefs.getInt("psm", 0);
    wifiApChannel = (int)prefs.getInt("apch", VISIONCAM_AP_CHANNEL);
    wifiApBandwidthMhz = (int)prefs.getInt("apbw", VISIONCAM_AP_BANDWIDTH_MHZ);

    // These two were previously runtime-only, so deep-idle reverted to moderate
    // after ESP reset/deep-sleep wake.
    savedSleepMode = prefs.getUInt("smode", (uint32_t)SLEEP_MODERATE);
    savedDeepIdleTimeoutMs = prefs.getUInt("idlems", DEEP_IDLE_TIMEOUT_DEFAULT_MS);
    prefs.end();
  }

  if (savedSleepMode <= (uint32_t)SLEEP_DEEP_IDLE) {
    sleepMode = (SleepMode)savedSleepMode;
  } else {
    sleepMode = SLEEP_MODERATE;
  }

  deepIdleTimeoutMs = savedDeepIdleTimeoutMs;
  if (deepIdleTimeoutMs < DEEP_IDLE_TIMEOUT_MIN_MS) {
    deepIdleTimeoutMs = DEEP_IDLE_TIMEOUT_MIN_MS;
  }
  if (deepIdleTimeoutMs > DEEP_IDLE_TIMEOUT_MAX_MS) {
    deepIdleTimeoutMs = DEEP_IDLE_TIMEOUT_MAX_MS;
  }

  if (powerCountdownMs != 0UL && powerCountdownMs < VISIONCAM_POWER_COUNTDOWN_MIN_MS) {
    powerCountdownMs = VISIONCAM_POWER_COUNTDOWN_MIN_MS;
  }
  if (powerCountdownMs > VISIONCAM_POWER_COUNTDOWN_MAX_MS) {
    powerCountdownMs = VISIONCAM_POWER_COUNTDOWN_MAX_MS;
  }

  wifiTxPowerDbm = clampIntValue(wifiTxPowerDbm,
                                 VISIONCAM_WIFI_TX_POWER_MIN_DBM,
                                 VISIONCAM_WIFI_TX_POWER_MAX_DBM);

  if (wifiPowerSaveMode < 0 || wifiPowerSaveMode > 3) {
    wifiPowerSaveMode = 0;
  }

  wifiApChannel = normalizeWifiApChannel(wifiApChannel, (int)VISIONCAM_AP_CHANNEL);
  wifiApBandwidthMhz = normalizeWifiApBandwidthMhz(wifiApBandwidthMhz, (int)VISIONCAM_AP_BANDWIDTH_MHZ);

  powerCountdownLastInputMs = millis();
}

void savePowerSaveSettings() {
  Preferences prefs;

  if (prefs.begin("visionPower", false)) {
    prefs.putUInt("pcms", (uint32_t)powerCountdownMs);
    prefs.putInt("txdb", wifiTxPowerDbm);
    prefs.putInt("psm", wifiPowerSaveMode);
    prefs.putInt("apch", wifiApChannel);
    prefs.putInt("apbw", wifiApBandwidthMhz);
    prefs.putUInt("smode", (uint32_t)sleepMode);
    prefs.putUInt("idlems", (uint32_t)deepIdleTimeoutMs);
    prefs.end();
  }
}

void applyWiFiPowerSettings() {
  int effectivePsMode = wifiPowerSaveMode;

  if (effectivePsMode == 0) {
#if VISIONCAM_WIFI_AUTO_DISABLE_PS_FOR_AP
    effectivePsMode = 1;  // AP latency/stability default while awake.
#else
    effectivePsMode = (sleepMode == SLEEP_OFF) ? 1 : 2;
#endif
  }

  if (effectivePsMode == 1) {
    WiFi.setSleep(false);
    esp_wifi_set_ps(WIFI_PS_NONE);
  } else if (effectivePsMode == 3) {
    WiFi.setSleep(true);
    esp_wifi_set_ps(WIFI_PS_MAX_MODEM);
  } else {
    WiFi.setSleep(true);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
  }

  int requestedQuarterDbm = wifiTxPowerDbm * 4;
  esp_err_t txErr = esp_wifi_set_max_tx_power((int8_t)requestedQuarterDbm);

  /*
   * Some ESP-IDF builds reject sub-2 dBm quarter-dBm values even though the UI
   * lets the user request 1 dBm. If the exact low request fails, fall back to
   * the lowest commonly accepted 2 dBm setting while still reporting the user's
   * requested dBm separately.
   */
  if (txErr != ESP_OK && requestedQuarterDbm < 8) {
    txErr = esp_wifi_set_max_tx_power((int8_t)8);
  }

  int8_t appliedQuarterDbm = 0;
  if (esp_wifi_get_max_tx_power(&appliedQuarterDbm) == ESP_OK) {
    wifiTxPowerAppliedQuarterDbm = (int)appliedQuarterDbm;
  }

  deviceMonitorLogf("wifi", "ps=%s effective=%d tx_request_dbm=%d tx_applied_qdbm=%d tx_err=%d/%s",
                    wifiPowerSaveModeName().c_str(),
                    effectivePsMode,
                    wifiTxPowerDbm,
                    wifiTxPowerAppliedQuarterDbm,
                    (int)txErr,
                    espErrLabel((int32_t)txErr));
}

void applyPowerSaveConfigArgsFromRequest() {
  bool changed = false;
  bool wifiChanged = false;

  if (server.hasArg("power_countdown_ms") ||
      server.hasArg("auto_off_ms") ||
      server.hasArg("countdown_ms") ||
      server.hasArg("shutdown_countdown_ms")) {
    String value =
      server.hasArg("power_countdown_ms") ? server.arg("power_countdown_ms") :
      server.hasArg("auto_off_ms") ? server.arg("auto_off_ms") :
      server.hasArg("countdown_ms") ? server.arg("countdown_ms") :
      server.arg("shutdown_countdown_ms");

    long requested = value.toInt();
    if (requested < 0L) requested = 0L;

    if (requested > 0L && requested < (long)VISIONCAM_POWER_COUNTDOWN_MIN_MS) {
      requested = (long)VISIONCAM_POWER_COUNTDOWN_MIN_MS;
    }
    if (requested > (long)VISIONCAM_POWER_COUNTDOWN_MAX_MS) {
      requested = (long)VISIONCAM_POWER_COUNTDOWN_MAX_MS;
    }

    powerCountdownMs = (uint32_t)requested;
    powerCountdownLastInputMs = millis();
    changed = true;
    deviceMonitorLogf("config", "power_countdown_ms=%lu", (unsigned long)powerCountdownMs);
  }

  if (server.hasArg("power_countdown_s") ||
      server.hasArg("power_countdown_sec") ||
      server.hasArg("auto_off_s") ||
      server.hasArg("countdown_s") ||
      server.hasArg("shutdown_countdown_s")) {
    String value =
      server.hasArg("power_countdown_s") ? server.arg("power_countdown_s") :
      server.hasArg("power_countdown_sec") ? server.arg("power_countdown_sec") :
      server.hasArg("auto_off_s") ? server.arg("auto_off_s") :
      server.hasArg("countdown_s") ? server.arg("countdown_s") :
      server.arg("shutdown_countdown_s");

    long requestedSeconds = value.toInt();
    if (requestedSeconds < 0L) requestedSeconds = 0L;

    uint32_t requestedMs =
      requestedSeconds == 0L ? 0UL : (uint32_t)min((long)VISIONCAM_POWER_COUNTDOWN_MAX_MS, requestedSeconds * 1000L);

    if (requestedMs > 0UL && requestedMs < VISIONCAM_POWER_COUNTDOWN_MIN_MS) {
      requestedMs = VISIONCAM_POWER_COUNTDOWN_MIN_MS;
    }

    powerCountdownMs = requestedMs;
    powerCountdownLastInputMs = millis();
    changed = true;
    deviceMonitorLogf("config", "power_countdown_s=%ld -> %lu ms",
                      requestedSeconds,
                      (unsigned long)powerCountdownMs);
  }

  if (server.hasArg("wifi_tx_power_dbm") ||
      server.hasArg("tx_power_dbm") ||
      server.hasArg("wifi_power_dbm")) {
    String value =
      server.hasArg("wifi_tx_power_dbm") ? server.arg("wifi_tx_power_dbm") :
      server.hasArg("tx_power_dbm") ? server.arg("tx_power_dbm") :
      server.arg("wifi_power_dbm");

    wifiTxPowerDbm = clampIntValue(value.toInt(),
                                   VISIONCAM_WIFI_TX_POWER_MIN_DBM,
                                   VISIONCAM_WIFI_TX_POWER_MAX_DBM);
    changed = true;
    wifiChanged = true;
    deviceMonitorLogf("config", "wifi_tx_power_dbm=%d", wifiTxPowerDbm);
  }

  if (server.hasArg("wifi_power_save") ||
      server.hasArg("wifi_ps") ||
      server.hasArg("wifi_sleep")) {
    String value =
      server.hasArg("wifi_power_save") ? server.arg("wifi_power_save") :
      server.hasArg("wifi_ps") ? server.arg("wifi_ps") :
      server.arg("wifi_sleep");

    wifiPowerSaveMode = parseWifiPowerSaveMode(value);
    changed = true;
    wifiChanged = true;
    deviceMonitorLogf("config", "wifi_power_save=%s", wifiPowerSaveModeName().c_str());
  }

  if (changed) {
    savePowerSaveSettings();
  }

  if (wifiChanged) {
    applyWiFiPowerSettings();
  }
}

void clearEventQueuePreservingIds() {
  eventHead = 0;
  eventCount = 0;
}

void suppressTriggerCommandsForPowerTransition() {
  tapCount = 0;
  lastReleaseMs = 0;
  pressStartMs = 0;
  longPressAlreadySent = true;
  touchLongPressPendingUntilRelease = false;
  buttonLongPressPendingUntilRelease = false;

  if (stableButtonState == LOW || stablePhysicalButtonState == LOW || stableTouchPadState == LOW) {
    triggerGestureInhibitUntilRelease = true;
  }

#if TOUCH_PAD_POWER_SLEEP_ENABLE
  if (stableTouchPadState == LOW) {
    touchPowerHoldInhibitUntilRelease = true;
  }
#endif

#if BUTTON_POWER_SLEEP_ENABLE
  if (stablePhysicalButtonState == LOW) {
    buttonPowerHoldInhibitUntilRelease = true;
  }
#endif

  deviceMonitorLog("power", "command gestures suppressed for power transition");
}

void queueDevicePowerOffEvent(const char *reason) {
  if (sleepEventQueuedForCurrentPowerOff) {
    return;
  }

  suppressTriggerCommandsForPowerTransition();
  clearEventQueuePreservingIds();
  sleepEventQueuedForCurrentPowerOff = true;
  enqueueEvent("sleep", (reason && reason[0]) ? reason : "device turned off");
}

void requestDeepSleep(const char *reason, uint32_t graceMs) {
  if (deepSleepRequestPending) {
    return;
  }

  deepSleepRequestPending = true;
  deepSleepRequestDueMs = millis() + graceMs;
  deepSleepRequestReason = (reason && reason[0]) ? reason : "device turned off";
  queueDevicePowerOffEvent(deepSleepRequestReason.c_str());
  deviceMonitorLogf("sleep", "deep sleep requested: %s; grace_ms=%lu",
                    deepSleepRequestReason.c_str(),
                    (unsigned long)graceMs);
}

void handlePendingDeepSleep() {
  if (!deepSleepRequestPending) {
    return;
  }

  uint32_t now = millis();
  if ((int32_t)(now - deepSleepRequestDueMs) < 0) {
    return;
  }

  deviceMonitorLogf("sleep", "deep sleep grace complete: %s", deepSleepRequestReason.c_str());
  enterDeepSleepNow();
}

void handlePowerCountdownDeepSleep() {
  if (powerCountdownMs == 0UL || deepSleepRequestPending) {
    return;
  }

  if (touchPadBootAutoCalibrationIsPendingOrRunning()) {
    return;
  }

  uint32_t now = millis();

  if ((now - powerCountdownLastInputMs) >= powerCountdownMs) {
    requestDeepSleep("power countdown expired", VISIONCAM_POWER_EVENT_GRACE_MS);
  }
}

void powerDownCameraHardware(const char *reason) {
  if (cameraDriverInitialized) {
    esp_camera_deinit();
    cameraDriverInitialized = false;
  }

  cameraFrameBufferCount = 0;

  /* VISIONCAM_OV5640_AF_COMPAT_POWERDOWN_V1 */
  resetOv5640AfState();
  resetAdaptiveToneCalibration();

  /*
   * PWDN powers down OV2640 on AI-Thinker ESP32-CAM. On boards where PWDN is
   * -1 (for example many XIAO ESP32S3 Sense camera modules), esp_camera_deinit()
   * stops the driver/XCLK, but a true rail-level power cut requires hardware
   * PWDN/regulator support.
   */
  if (PWDN_GPIO_NUM >= 0) {
    pinMode(PWDN_GPIO_NUM, OUTPUT);
    digitalWrite(PWDN_GPIO_NUM, HIGH);
  }

  deviceMonitorLogf("camera", "camera powered down: %s", (reason && reason[0]) ? reason : "idle");
}

bool ensureCameraReady() {
  if (cameraDriverInitialized) {
    applyCameraRuntimeSettings();
    /* VISIONCAM_OV5640_AF_COMPAT_ENSURE_V1 */
    initOv5640Autofocus(false);
    return true;
  }

  if (PWDN_GPIO_NUM >= 0) {
    pinMode(PWDN_GPIO_NUM, OUTPUT);
    digitalWrite(PWDN_GPIO_NUM, LOW);
    delay(20);
  }

  bool ok = initCamera();

  if (!ok) {
    powerDownCameraHardware("init failed");
  }

  return ok;
}


struct FrameSizeInfo {
  framesize_t size;
  const char *name;
  uint16_t width;
  uint16_t height;
};

/*
 * Extended frame-size constants. esp32-camera exposes these as enum constants,
 * not preprocessor macros, so #ifdef cannot reliably test for them. They are
 * consecutive after FRAMESIZE_UXGA in current esp32-camera builds.
 */
#define VISIONCAM_FRAMESIZE_FHD    ((framesize_t)(FRAMESIZE_UXGA + 1))
#define VISIONCAM_FRAMESIZE_P_HD   ((framesize_t)(FRAMESIZE_UXGA + 2))
#define VISIONCAM_FRAMESIZE_P_3MP  ((framesize_t)(FRAMESIZE_UXGA + 3))
#define VISIONCAM_FRAMESIZE_QXGA   ((framesize_t)(FRAMESIZE_UXGA + 4))
#define VISIONCAM_FRAMESIZE_QHD    ((framesize_t)(FRAMESIZE_UXGA + 5))
#define VISIONCAM_FRAMESIZE_WQXGA  ((framesize_t)(FRAMESIZE_UXGA + 6))
#define VISIONCAM_FRAMESIZE_P_FHD  ((framesize_t)(FRAMESIZE_UXGA + 7))
#define VISIONCAM_FRAMESIZE_QSXGA  ((framesize_t)(FRAMESIZE_UXGA + 8))

/*
 * Ordered by pixel count. The extended frame sizes are required for OV3660 and
 * OV5640 max still capture on current esp32-camera builds.
 */
static const FrameSizeInfo FRAME_SIZE_TABLE[] = {
  {FRAMESIZE_QQVGA, "QQVGA", 160, 120},
  {FRAMESIZE_QVGA, "QVGA", 320, 240},
  {FRAMESIZE_VGA, "VGA", 640, 480},
  {FRAMESIZE_SVGA, "SVGA", 800, 600},
  {FRAMESIZE_XGA, "XGA", 1024, 768},
  {FRAMESIZE_HD, "HD", 1280, 720},
  {VISIONCAM_FRAMESIZE_P_HD, "P_HD", 720, 1280},
  {FRAMESIZE_SXGA, "SXGA", 1280, 1024},
  {VISIONCAM_FRAMESIZE_P_3MP, "P_3MP", 864, 1536},
  {FRAMESIZE_UXGA, "UXGA", 1600, 1200},
  {VISIONCAM_FRAMESIZE_FHD, "FHD", 1920, 1080},
  {VISIONCAM_FRAMESIZE_P_FHD, "P_FHD", 1080, 1920},
  {VISIONCAM_FRAMESIZE_QXGA, "QXGA", 2048, 1536},
  {VISIONCAM_FRAMESIZE_QHD, "QHD", 2560, 1440},
  {VISIONCAM_FRAMESIZE_WQXGA, "WQXGA", 2560, 1600},
  {VISIONCAM_FRAMESIZE_QSXGA, "QSXGA", 2560, 1920},
};

static const size_t FRAME_SIZE_TABLE_COUNT = sizeof(FRAME_SIZE_TABLE) / sizeof(FRAME_SIZE_TABLE[0]);

const FrameSizeInfo *findFrameSizeInfo(framesize_t size) {
  for (size_t i = 0; i < FRAME_SIZE_TABLE_COUNT; i++) {
    if (FRAME_SIZE_TABLE[i].size == size) {
      return &FRAME_SIZE_TABLE[i];
    }
  }

  return nullptr;
}

int frameSizeIndex(framesize_t size) {
  for (size_t i = 0; i < FRAME_SIZE_TABLE_COUNT; i++) {
    if (FRAME_SIZE_TABLE[i].size == size) {
      return (int)i;
    }
  }

  return -1;
}

uint32_t frameSizePixels(framesize_t size) {
  const FrameSizeInfo *info = findFrameSizeInfo(size);

  if (info == nullptr) {
    return 0;
  }

  return (uint32_t)info->width * (uint32_t)info->height;
}

String frameSizeName(framesize_t size) {
  const FrameSizeInfo *info = findFrameSizeInfo(size);

  if (info != nullptr) {
    return String(info->name);
  }

  return String("UNKNOWN(") + String((int)size) + String(")");
}

framesize_t highestFrameSizeAtOrBelow(framesize_t maxSize) {
  uint32_t maxPixels = frameSizePixels(maxSize);
  framesize_t best = FRAME_SIZE_TABLE[0].size;
  uint32_t bestPixels = 0;

  if (maxPixels == 0) {
    return maxSize;
  }

  for (size_t i = 0; i < FRAME_SIZE_TABLE_COUNT; i++) {
    uint32_t pixels = (uint32_t)FRAME_SIZE_TABLE[i].width * (uint32_t)FRAME_SIZE_TABLE[i].height;

    if (pixels <= maxPixels && pixels > bestPixels) {
      best = FRAME_SIZE_TABLE[i].size;
      bestPixels = pixels;
    }
  }

  return best;
}

framesize_t chooseFrameSizeForPercent(uint8_t percentOfMax) {
  if (percentOfMax >= 100) {
    return highestFrameSizeAtOrBelow(detectedMaxFrameSize);
  }

  uint32_t maxPixels = detectedMaxPixels;

  if (maxPixels == 0) {
    maxPixels = frameSizePixels(detectedMaxFrameSize);
  }

  if (maxPixels == 0) {
    return VISIONCAM_SENSOR_PROBE_FRAMESIZE;
  }

  uint32_t targetPixels = ((uint64_t)maxPixels * (uint64_t)percentOfMax) / 100;

  if (targetPixels == 0) {
    targetPixels = maxPixels;
  }

  framesize_t best = FRAME_SIZE_TABLE[0].size;
  uint32_t bestPixels = 0;

  for (size_t i = 0; i < FRAME_SIZE_TABLE_COUNT; i++) {
    uint32_t pixels = (uint32_t)FRAME_SIZE_TABLE[i].width * (uint32_t)FRAME_SIZE_TABLE[i].height;

    if (pixels <= maxPixels && pixels <= targetPixels && pixels > bestPixels) {
      best = FRAME_SIZE_TABLE[i].size;
      bestPixels = pixels;
    }
  }

  if (bestPixels == 0) {
    for (size_t i = 0; i < FRAME_SIZE_TABLE_COUNT; i++) {
      uint32_t pixels = (uint32_t)FRAME_SIZE_TABLE[i].width * (uint32_t)FRAME_SIZE_TABLE[i].height;

      if (pixels <= maxPixels) {
        best = FRAME_SIZE_TABLE[i].size;
        break;
      }
    }
  }

  return best;
}

framesize_t clampFrameSizeToDetectedMax(framesize_t requested) {
  uint32_t requestedPixels = frameSizePixels(requested);
  uint32_t maxPixels = detectedMaxPixels;

  if (maxPixels == 0) {
    maxPixels = frameSizePixels(detectedMaxFrameSize);
  }

  if (requestedPixels == 0 || maxPixels == 0 || requestedPixels <= maxPixels) {
    return requested;
  }

  return highestFrameSizeAtOrBelow(detectedMaxFrameSize);
}

/* VISIONCAM_OV3660_PID_PATCH_BEGIN */
/*
 * Sensor PID compatibility patch.
 *
 * Some esp32-camera builds expose sensor->id.PID as a full 16-bit value:
 *   OV2640 may appear as 0x2640/0x2642 or family byte 0x26
 *   OV3660 appears as 0x3660 / decimal 13920
 *   OV5640 appears as 0x5640
 *
 * Other builds expose symbolic PID constants as preprocessor macros, enum
 * constants, or family bytes. #if defined(OV3660_PID) is therefore not a
 * reliable test, and direct equality can miss 0x3660.
 *
 * Match numerically against both the full 16-bit PID and the family high byte
 * so an OV3660 is correctly allowed to use QXGA (2048x1536), not downgraded to
 * the unknown-sensor UXGA fallback (1600x1200).
 */
bool sensorPidMatches(uint16_t pid, uint16_t fullPid, uint8_t familyPid) {
  if (pid == fullPid || pid == (uint16_t)familyPid) {
    return true;
  }

  uint8_t pidHighByte = (uint8_t)((pid >> 8) & 0xFF);
  return pidHighByte == familyPid;
}

String sensorNameFromPid(uint16_t pid) {
  if (sensorPidMatches(pid, 0x2642, 0x26) || sensorPidMatches(pid, 0x2640, 0x26)) return "OV2640";
  if (sensorPidMatches(pid, 0x3660, 0x36)) return "OV3660";
  if (sensorPidMatches(pid, 0x5640, 0x56)) return "OV5640";

  return String("unknown(0x") + String(pid, HEX) + String(")");
}

framesize_t maxFrameSizeForSensorPid(uint16_t pid) {
  if (sensorPidMatches(pid, 0x5640, 0x56)) return VISIONCAM_FRAMESIZE_QSXGA;
  if (sensorPidMatches(pid, 0x3660, 0x36)) return VISIONCAM_FRAMESIZE_QXGA;
  if (sensorPidMatches(pid, 0x2642, 0x26) || sensorPidMatches(pid, 0x2640, 0x26)) return FRAMESIZE_UXGA;

  return VISIONCAM_UNKNOWN_SENSOR_MAX_FRAMESIZE;
}
/* VISIONCAM_OV3660_PID_PATCH_END */



void detectCameraSensorCapabilities() {
  sensor_t *sensor = esp_camera_sensor_get();

  if (sensor == nullptr) {
    detectedSensorName = "not_detected";
    detectedSensorPid = 0;
    detectedMaxFrameSize = VISIONCAM_UNKNOWN_SENSOR_MAX_FRAMESIZE;
    detectedMaxPixels = frameSizePixels(detectedMaxFrameSize);
    cameraCapabilitiesReady = false;
    Serial.println("Camera sensor not detected.");
    return;
  }

  detectedSensorPid = sensor->id.PID;
  detectedSensorName = sensorNameFromPid(detectedSensorPid);
  /* VISIONCAM_OV5640_AF_COMPAT_DETECT_V1 */
  ov5640AfSensorPresent = isOv5640SensorPid(detectedSensorPid);
  if (!ov5640AfSensorPresent) {
    ov5640AfFirmwareReady = false;
    ov5640AfContinuousActive = false;
    ov5640AfLastFwStatus = 0xFF;
  }
  detectedMaxFrameSize = maxFrameSizeForSensorPid(detectedSensorPid);
  detectedMaxPixels = frameSizePixels(detectedMaxFrameSize);

  if (detectedMaxPixels == 0) {
    detectedMaxFrameSize = VISIONCAM_UNKNOWN_SENSOR_MAX_FRAMESIZE;
    detectedMaxPixels = frameSizePixels(detectedMaxFrameSize);
  }

  if (!psramFound()) {
    framesize_t noPsramMax = highestFrameSizeAtOrBelow(VISIONCAM_NO_PSRAM_FRAMESIZE);
    uint32_t noPsramPixels = frameSizePixels(noPsramMax);

    if (detectedMaxPixels == 0 || (noPsramPixels > 0 && detectedMaxPixels > noPsramPixels)) {
      detectedMaxFrameSize = noPsramMax;
      detectedMaxPixels = noPsramPixels;
    }
  }

  cameraCapabilitiesReady = true;

  Serial.printf("Detected camera sensor PID 0x%04x (%s), max frame %s (%lu px)\n",
                (unsigned int)detectedSensorPid,
                detectedSensorName.c_str(),
                frameSizeName(detectedMaxFrameSize).c_str(),
                (unsigned long)detectedMaxPixels);
}

String cameraProfileName() {
  switch (cameraProfile) {
    case CAMERA_PROFILE_TINY:
      return "tiny";
    case CAMERA_PROFILE_LOW:
      return "low";
    case CAMERA_PROFILE_MEDIUM:
      return "medium";
    case CAMERA_PROFILE_HIGH:
      return "high";
    case CAMERA_PROFILE_MAX:
      return "max";
    case CAMERA_PROFILE_CUSTOM:
      return "custom";
  }

  return "custom";
}

String compactConfigValue(String value) {
  value.trim();
  value.toLowerCase();
  value.replace(" ", "");
  value.replace("_", "");
  value.replace("-", "");
  return value;
}

/*
 * Firmware-owned inversion/orientation correction.
 *
 * OV sensors expose hmirror and vflip controls. Enabling both is a true 180
 * degree correction done before JPEG encoding, so it fixes an upside-down module
 * in both landscape and portrait captures without Android re-encoding the image.
 */
String cameraOrientationName() {
  if (cameraHmirror != 0 && cameraVflip != 0) {
    return "upside_down";
  }

  if (cameraHmirror != 0) {
    return "hmirror";
  }

  if (cameraVflip != 0) {
    return "vflip";
  }

  return "normal";
}

bool applyCameraOrientationValue(String value) {
  String normalized = compactConfigValue(value);

  int newHmirror = cameraHmirror;
  int newVflip = cameraVflip;

  if (normalized == "normal" || normalized == "upright" ||
      normalized == "none" || normalized == "off" ||
      normalized == "original" || normalized == "passthrough" ||
      normalized == "nochange") {
    newHmirror = 0;
    newVflip = 0;
  } else if (normalized == "upsidedown" || normalized == "inverted" ||
             normalized == "rotate180" || normalized == "rot180" ||
             normalized == "180" || normalized == "flipboth" ||
             normalized == "hmirrorvflip" || normalized == "vfliphmirror") {
    newHmirror = 1;
    newVflip = 1;
  } else if (normalized == "hmirror" || normalized == "hflip" ||
             normalized == "mirrorhorizontal" ||
             normalized == "horizontalmirror" ||
             normalized == "fliphorizontal" ||
             normalized == "horizontalflip") {
    newHmirror = 1;
    newVflip = 0;
  } else if (normalized == "vflip" || normalized == "vfliponly" ||
             normalized == "mirrorvertical" ||
             normalized == "verticalmirror" ||
             normalized == "flipvertical" ||
             normalized == "verticalflip") {
    newHmirror = 0;
    newVflip = 1;
  } else {
    return false;
  }

  bool changed = (cameraHmirror != newHmirror) || (cameraVflip != newVflip);
  cameraHmirror = newHmirror;
  cameraVflip = newVflip;

  if (changed) {
    cameraProfile = CAMERA_PROFILE_CUSTOM;
  }

  return changed;
}




int clampIntValue(int value, int minValue, int maxValue) {
  if (value < minValue) return minValue;
  if (value > maxValue) return maxValue;
  return value;
}

int clampBoolValue(int value) {
  return value == 0 ? 0 : 1;
}

void clampCameraTweakValues() {
  jpegQuality = clampIntValue(jpegQuality, VISIONCAM_JPEG_QUALITY_MIN, VISIONCAM_JPEG_QUALITY_MAX);
  cameraBrightness = clampIntValue(cameraBrightness, -2, 2);
  cameraContrast = clampIntValue(cameraContrast, -2, 2);
  cameraSaturation = clampIntValue(cameraSaturation, -2, 2);
  cameraSharpness = clampIntValue(cameraSharpness, -2, 2);
  cameraAeLevel = clampIntValue(cameraAeLevel, -2, 2);
  cameraWhitebal = clampBoolValue(cameraWhitebal);
  cameraAwbGain = clampBoolValue(cameraAwbGain);
  cameraExposureCtrl = clampBoolValue(cameraExposureCtrl);
  cameraAec2 = clampBoolValue(cameraAec2);
  cameraGainCtrl = clampBoolValue(cameraGainCtrl);
  cameraBpc = clampBoolValue(cameraBpc);
  cameraWpc = clampBoolValue(cameraWpc);
  cameraRawGma = clampBoolValue(cameraRawGma);
  cameraLenc = clampBoolValue(cameraLenc);
  cameraHmirror = clampBoolValue(cameraHmirror);
  cameraVflip = clampBoolValue(cameraVflip);

  /* VISIONCAM_ADAPTIVE_TONE_PATCH_V1 */
  cameraAdaptiveToneEnabled = clampBoolValue(cameraAdaptiveToneEnabled);
  cameraAdaptiveToneLockAfterAuto = clampBoolValue(cameraAdaptiveToneLockAfterAuto);
  cameraAdaptiveToneRecalibrateEachCapture = clampBoolValue(cameraAdaptiveToneRecalibrateEachCapture);
  cameraAdaptiveToneSettleFrames = clampIntValue(cameraAdaptiveToneSettleFrames, 0, 40);
  cameraAdaptiveToneSettleDelayMs = clampIntValue(cameraAdaptiveToneSettleDelayMs, 0, 750);
  cameraAdaptiveToneLockDiscardFrames = clampIntValue(cameraAdaptiveToneLockDiscardFrames, 0, 10);
  cameraAdaptiveToneLockDiscardDelayMs = clampIntValue(cameraAdaptiveToneLockDiscardDelayMs, 0, 750);
  cameraAdaptiveToneAeLevel = clampIntValue(cameraAdaptiveToneAeLevel, -2, 2);

  /* VISIONCAM_RELIABLE_CAPTURE_PATCH_V1 */
  cameraReliableCaptureEnabled = clampBoolValue(cameraReliableCaptureEnabled);
  cameraReliableCaptureCandidateCount = clampIntValue(cameraReliableCaptureCandidateCount, 1, 8);
  cameraReliableCaptureCandidateDelayMs = clampIntValue(cameraReliableCaptureCandidateDelayMs, 0, 500);
  cameraCaptureAssistLightEnabled = clampBoolValue(cameraCaptureAssistLightEnabled);
  cameraCaptureAssistLightWarmupMs = clampIntValue(cameraCaptureAssistLightWarmupMs, 0, 2000);
  cameraCaptureAssistLightHoldAfterMs = clampIntValue(cameraCaptureAssistLightHoldAfterMs, 0, 1000);
}

void enforceCameraMemoryLimits() {
  currentFrameSize = clampFrameSizeToDetectedMax(currentFrameSize);

  if (!psramFound()) {
    uint32_t currentPixels = frameSizePixels(currentFrameSize);
    uint32_t noPsramPixels = frameSizePixels(VISIONCAM_NO_PSRAM_FRAMESIZE);

    if (currentPixels == 0 || (noPsramPixels > 0 && currentPixels > noPsramPixels)) {
      currentFrameSize = VISIONCAM_NO_PSRAM_FRAMESIZE;
      cameraProfile = CAMERA_PROFILE_CUSTOM;
    }

    if (jpegQuality < VISIONCAM_NO_PSRAM_JPEG_QUALITY) {
      jpegQuality = VISIONCAM_NO_PSRAM_JPEG_QUALITY;
      cameraProfile = CAMERA_PROFILE_CUSTOM;
    }
  }
}

void applyCommonCameraTuning(int brightness,
                             int contrast,
                             int saturation,
                             int sharpness,
                             int aeLevel,
                             int whitebal,
                             int awbGain,
                             int exposureCtrl,
                             int aec2,
                             int gainCtrl,
                             int bpc,
                             int wpc,
                             int rawGma,
                             int lenc,
                             int hmirror,
                             int vflip,
                             gainceiling_t gainCeiling) {
  cameraBrightness = brightness;
  cameraContrast = contrast;
  cameraSaturation = saturation;
  cameraSharpness = sharpness;
  cameraAeLevel = aeLevel;
  cameraWhitebal = whitebal;
  cameraAwbGain = awbGain;
  cameraExposureCtrl = exposureCtrl;
  cameraAec2 = aec2;
  cameraGainCtrl = gainCtrl;
  cameraBpc = bpc;
  cameraWpc = wpc;
  cameraRawGma = rawGma;
  cameraLenc = lenc;
  cameraHmirror = hmirror;
  cameraVflip = vflip;
  cameraGainCeiling = gainCeiling;
}

/* VISIONCAM_NAMED_PROFILE_PATCH_V1: named proportional camera profile helpers. */
void setCameraProfileValues(CameraProfile profile,
                            uint8_t percentOfMax,
                            int profileJpegQuality,
                            int brightness,
                            int contrast,
                            int saturation,
                            int sharpness,
                            int aeLevel,
                            int whitebal,
                            int awbGain,
                            int exposureCtrl,
                            int aec2,
                            int gainCtrl,
                            int bpc,
                            int wpc,
                            int rawGma,
                            int lenc,
                            int hmirror,
                            int vflip,
                            gainceiling_t gainCeiling) {
  cameraProfile = profile;
  currentFrameSize = chooseFrameSizeForPercent(percentOfMax);
  jpegQuality = profileJpegQuality;
  applyCommonCameraTuning(brightness,
                          contrast,
                          saturation,
                          sharpness,
                          aeLevel,
                          whitebal,
                          awbGain,
                          exposureCtrl,
                          aec2,
                          gainCtrl,
                          bpc,
                          wpc,
                          rawGma,
                          lenc,
                          hmirror,
                          vflip,
                          gainCeiling);
  clampCameraTweakValues();
  enforceCameraMemoryLimits();
}

void setTinyCameraProfileValues() {
  setCameraProfileValues(CAMERA_PROFILE_TINY,
                         VISIONCAM_TINY_PROFILE_MAX_PIXEL_PERCENT,
                         VISIONCAM_TINY_JPEG_QUALITY,
                         VISIONCAM_TINY_BRIGHTNESS,
                         VISIONCAM_TINY_CONTRAST,
                         VISIONCAM_TINY_SATURATION,
                         VISIONCAM_TINY_SHARPNESS,
                         VISIONCAM_TINY_AE_LEVEL,
                         VISIONCAM_TINY_WHITEBAL,
                         VISIONCAM_TINY_AWB_GAIN,
                         VISIONCAM_TINY_EXPOSURE_CTRL,
                         VISIONCAM_TINY_AEC2,
                         VISIONCAM_TINY_GAIN_CTRL,
                         VISIONCAM_TINY_BPC,
                         VISIONCAM_TINY_WPC,
                         VISIONCAM_TINY_RAW_GMA,
                         VISIONCAM_TINY_LENC,
                         VISIONCAM_TINY_HMIRROR,
                         VISIONCAM_TINY_VFLIP,
                         VISIONCAM_TINY_GAINCEILING);
}

void setLowCameraProfileValues() {
  setCameraProfileValues(CAMERA_PROFILE_LOW,
                         VISIONCAM_LOW_PROFILE_MAX_PIXEL_PERCENT,
                         VISIONCAM_LOW_JPEG_QUALITY,
                         VISIONCAM_LOW_BRIGHTNESS,
                         VISIONCAM_LOW_CONTRAST,
                         VISIONCAM_LOW_SATURATION,
                         VISIONCAM_LOW_SHARPNESS,
                         VISIONCAM_LOW_AE_LEVEL,
                         VISIONCAM_LOW_WHITEBAL,
                         VISIONCAM_LOW_AWB_GAIN,
                         VISIONCAM_LOW_EXPOSURE_CTRL,
                         VISIONCAM_LOW_AEC2,
                         VISIONCAM_LOW_GAIN_CTRL,
                         VISIONCAM_LOW_BPC,
                         VISIONCAM_LOW_WPC,
                         VISIONCAM_LOW_RAW_GMA,
                         VISIONCAM_LOW_LENC,
                         VISIONCAM_LOW_HMIRROR,
                         VISIONCAM_LOW_VFLIP,
                         VISIONCAM_LOW_GAINCEILING);
}

void setMediumCameraProfileValues() {
  setCameraProfileValues(CAMERA_PROFILE_MEDIUM,
                         VISIONCAM_MEDIUM_PROFILE_MAX_PIXEL_PERCENT,
                         VISIONCAM_MEDIUM_JPEG_QUALITY,
                         VISIONCAM_MEDIUM_BRIGHTNESS,
                         VISIONCAM_MEDIUM_CONTRAST,
                         VISIONCAM_MEDIUM_SATURATION,
                         VISIONCAM_MEDIUM_SHARPNESS,
                         VISIONCAM_MEDIUM_AE_LEVEL,
                         VISIONCAM_MEDIUM_WHITEBAL,
                         VISIONCAM_MEDIUM_AWB_GAIN,
                         VISIONCAM_MEDIUM_EXPOSURE_CTRL,
                         VISIONCAM_MEDIUM_AEC2,
                         VISIONCAM_MEDIUM_GAIN_CTRL,
                         VISIONCAM_MEDIUM_BPC,
                         VISIONCAM_MEDIUM_WPC,
                         VISIONCAM_MEDIUM_RAW_GMA,
                         VISIONCAM_MEDIUM_LENC,
                         VISIONCAM_MEDIUM_HMIRROR,
                         VISIONCAM_MEDIUM_VFLIP,
                         VISIONCAM_MEDIUM_GAINCEILING);
}

void setHighCameraProfileValues() {
  setCameraProfileValues(CAMERA_PROFILE_HIGH,
                         VISIONCAM_HIGH_PROFILE_MAX_PIXEL_PERCENT,
                         VISIONCAM_HIGH_JPEG_QUALITY,
                         VISIONCAM_HIGH_BRIGHTNESS,
                         VISIONCAM_HIGH_CONTRAST,
                         VISIONCAM_HIGH_SATURATION,
                         VISIONCAM_HIGH_SHARPNESS,
                         VISIONCAM_HIGH_AE_LEVEL,
                         VISIONCAM_HIGH_WHITEBAL,
                         VISIONCAM_HIGH_AWB_GAIN,
                         VISIONCAM_HIGH_EXPOSURE_CTRL,
                         VISIONCAM_HIGH_AEC2,
                         VISIONCAM_HIGH_GAIN_CTRL,
                         VISIONCAM_HIGH_BPC,
                         VISIONCAM_HIGH_WPC,
                         VISIONCAM_HIGH_RAW_GMA,
                         VISIONCAM_HIGH_LENC,
                         VISIONCAM_HIGH_HMIRROR,
                         VISIONCAM_HIGH_VFLIP,
                         VISIONCAM_HIGH_GAINCEILING);
}

void setMaxCameraProfileValues() {
  setCameraProfileValues(CAMERA_PROFILE_MAX,
                         VISIONCAM_MAX_PROFILE_MAX_PIXEL_PERCENT,
                         VISIONCAM_MAX_JPEG_QUALITY,
                         VISIONCAM_MAX_BRIGHTNESS,
                         VISIONCAM_MAX_CONTRAST,
                         VISIONCAM_MAX_SATURATION,
                         VISIONCAM_MAX_SHARPNESS,
                         VISIONCAM_MAX_AE_LEVEL,
                         VISIONCAM_MAX_WHITEBAL,
                         VISIONCAM_MAX_AWB_GAIN,
                         VISIONCAM_MAX_EXPOSURE_CTRL,
                         VISIONCAM_MAX_AEC2,
                         VISIONCAM_MAX_GAIN_CTRL,
                         VISIONCAM_MAX_BPC,
                         VISIONCAM_MAX_WPC,
                         VISIONCAM_MAX_RAW_GMA,
                         VISIONCAM_MAX_LENC,
                         VISIONCAM_MAX_HMIRROR,
                         VISIONCAM_MAX_VFLIP,
                         VISIONCAM_MAX_GAINCEILING);
}

/* Backward-compatible function names. */
void setXCameraProfileValues() {
  setLowCameraProfileValues();
}

void setBalancedCameraProfileValues() {
  setMediumCameraProfileValues();
}

void setTopQualityCameraProfileValues() {
  setMaxCameraProfileValues();
}

void setConfiguredDefaultCameraProfileValues() {
#if VISIONCAM_DEFAULT_CAMERA_PROFILE_TOP_QUALITY
  setMaxCameraProfileValues();
#else
#if VISIONCAM_DEFAULT_CAMERA_PROFILE == VISIONCAM_PROFILE_MAX
  setMaxCameraProfileValues();
#elif VISIONCAM_DEFAULT_CAMERA_PROFILE == VISIONCAM_PROFILE_HIGH
  setHighCameraProfileValues();
#elif VISIONCAM_DEFAULT_CAMERA_PROFILE == VISIONCAM_PROFILE_MEDIUM
  setMediumCameraProfileValues();
#elif VISIONCAM_DEFAULT_CAMERA_PROFILE == VISIONCAM_PROFILE_LOW
  setLowCameraProfileValues();
#elif VISIONCAM_DEFAULT_CAMERA_PROFILE == VISIONCAM_PROFILE_TINY
  setTinyCameraProfileValues();
#else
  setMediumCameraProfileValues();
#endif
#endif
}

bool applyCameraProfileValue(String value) {
  value.toLowerCase();

  if (value == "max" || value == "maximum" || value == "top" ||
      value == "best" || value == "top_quality" || value == "top-quality" ||
      value == "full" || value == "fullres" || value == "full_res" ||
      value == "original") {
    setMaxCameraProfileValues();
    return true;
  }

  if (value == "high" || value == "hi" || value == "detail" ||
      value == "detailed" || value == "sharp" || value == "quality") {
    setHighCameraProfileValues();
    return true;
  }

  if (value == "medium" || value == "med" || value == "balanced" ||
      value == "default" || value == "normal" || value == "wearable") {
    setMediumCameraProfileValues();
    return true;
  }

  if (value == "low" || value == "lo" || value == "fast" ||
      value == "quick" || value == "small" || value == "compact" ||
      value == "lite" || value == "x") {
    setLowCameraProfileValues();
    return true;
  }

  if (value == "tiny" || value == "min" || value == "minimum" ||
      value == "smallest" || value == "thumbnail" || value == "thumb" ||
      value == "micro" || value == "mini") {
    setTinyCameraProfileValues();
    return true;
  }

  return false;
}

framesize_t parseFrameSize(String value) {
  value.toUpperCase();
  value.replace('-', '_');

  if (value == "TOP" || value == "MAX" || value == "BEST" ||
      value == "TOP_QUALITY" || value == "MAXIMUM" || value == "FULL" ||
      value == "FULLRES" || value == "FULL_RES" || value == "ORIGINAL") {
    return chooseFrameSizeForPercent(VISIONCAM_MAX_PROFILE_MAX_PIXEL_PERCENT);
  }

  if (value == "HIGH" || value == "HI" || value == "DETAIL" ||
      value == "DETAILED" || value == "SHARP" || value == "QUALITY") {
    return chooseFrameSizeForPercent(VISIONCAM_HIGH_PROFILE_MAX_PIXEL_PERCENT);
  }

  if (value == "MEDIUM" || value == "MED" || value == "BALANCED" ||
      value == "DEFAULT" || value == "NORMAL" || value == "WEARABLE") {
    return chooseFrameSizeForPercent(VISIONCAM_MEDIUM_PROFILE_MAX_PIXEL_PERCENT);
  }

  if (value == "LOW" || value == "LO" || value == "FAST" ||
      value == "QUICK" || value == "SMALL" || value == "COMPACT" ||
      value == "LITE" || value == "X") {
    return chooseFrameSizeForPercent(VISIONCAM_LOW_PROFILE_MAX_PIXEL_PERCENT);
  }

  if (value == "TINY" || value == "MIN" || value == "MINIMUM" ||
      value == "SMALLEST" || value == "THUMBNAIL" || value == "THUMB" ||
      value == "MICRO" || value == "MINI") {
    return chooseFrameSizeForPercent(VISIONCAM_TINY_PROFILE_MAX_PIXEL_PERCENT);
  }

  for (size_t i = 0; i < FRAME_SIZE_TABLE_COUNT; i++) {
    if (value == FRAME_SIZE_TABLE[i].name) {
      return FRAME_SIZE_TABLE[i].size;
    }
  }

  return currentFrameSize;
}


bool parseBoolLike(String value, bool defaultValue) {
  value.trim();
  value.toLowerCase();

  if (value == "1" || value == "true" || value == "yes" ||
      value == "y" || value == "on" || value == "enable" ||
      value == "enabled") {
    return true;
  }

  if (value == "0" || value == "false" || value == "no" ||
      value == "n" || value == "off" || value == "disable" ||
      value == "disabled") {
    return false;
  }

  return defaultValue;
}


bool applyIntCameraArg(const char *name, int &target, int minValue, int maxValue) {
  if (!server.hasArg(name)) {
    return false;
  }

  target = clampIntValue(server.arg(name).toInt(), minValue, maxValue);
  cameraProfile = CAMERA_PROFILE_CUSTOM;
  return true;
}

bool applyBoolCameraArg(const char *name, int &target) {
  if (!server.hasArg(name)) {
    return false;
  }

  target = parseBoolLike(server.arg(name), target != 0) ? 1 : 0;
  cameraProfile = CAMERA_PROFILE_CUSTOM;
  return true;
}

/* VISIONCAM_RELIABLE_CAPTURE_PATCH_V1: runtime /config parsers. */
bool applyReliableCaptureBoolArg(const char *name, int &target) {
  if (!server.hasArg(name)) {
    return false;
  }

  target = parseBoolLike(server.arg(name), target != 0) ? 1 : 0;
  return true;
}

bool applyReliableCaptureIntArg(const char *name, int &target, int minValue, int maxValue) {
  if (!server.hasArg(name)) {
    return false;
  }

  target = clampIntValue(server.arg(name).toInt(), minValue, maxValue);
  return true;
}


/* VISIONCAM_ADAPTIVE_TONE_PATCH_V1: runtime /config parsers. */
bool adaptiveToneStringLooksInteger(String value) {
  value.trim();

  if (value.length() == 0) {
    return false;
  }

  for (size_t i = 0; i < value.length(); i++) {
    char c = value.charAt(i);

    if (i == 0 && (c == '+' || c == '-')) {
      continue;
    }

    if (c < '0' || c > '9') {
      return false;
    }
  }

  return true;
}

gainceiling_t parseAdaptiveToneGainCeilingValue(String value, gainceiling_t fallback) {
  String normalized = compactConfigValue(value);

  if (normalized == "0" || normalized == "2x") return GAINCEILING_2X;
  if (normalized == "1" || normalized == "4" || normalized == "4x") return GAINCEILING_4X;
  if (normalized == "2" || normalized == "8" || normalized == "8x") return GAINCEILING_8X;
  if (normalized == "3" || normalized == "16" || normalized == "16x") return GAINCEILING_16X;
  if (normalized == "4" || normalized == "32" || normalized == "32x") return GAINCEILING_32X;
  if (normalized == "5" || normalized == "64" || normalized == "64x") return GAINCEILING_64X;
  if (normalized == "6" || normalized == "128" || normalized == "128x") return GAINCEILING_128X;

  if (adaptiveToneStringLooksInteger(value)) {
    return (gainceiling_t)clampIntValue(value.toInt(), 0, 6);
  }

  return fallback;
}

String adaptiveToneGainCeilingName(gainceiling_t value) {
  switch ((int)value) {
    case 0:
      return "2x";
    case 1:
      return "4x";
    case 2:
      return "8x";
    case 3:
      return "16x";
    case 4:
      return "32x";
    case 5:
      return "64x";
    case 6:
      return "128x";
    default:
      return "custom";
  }
}

bool applyAdaptiveToneBoolArg(const char *name, int &target) {
  if (!server.hasArg(name)) {
    return false;
  }

  target = parseBoolLike(server.arg(name), target != 0) ? 1 : 0;
  return true;
}

bool applyAdaptiveToneIntArg(const char *name, int &target, int minValue, int maxValue) {
  if (!server.hasArg(name)) {
    return false;
  }

  target = clampIntValue(server.arg(name).toInt(), minValue, maxValue);
  return true;
}

bool applyAdaptiveToneGainCeilingArg(const char *name, gainceiling_t &target) {
  if (!server.hasArg(name)) {
    return false;
  }

  target = parseAdaptiveToneGainCeilingValue(server.arg(name), target);
  return true;
}

void resetAdaptiveToneCalibration() {
  cameraAdaptiveToneCalibrated = false;
  cameraAdaptiveToneCalibratedAtMs = 0;
}

/* VISIONCAM_PERSIST_ADAPTIVE_TONE_SETTINGS_V1
 * Persist adaptive-tone settings across deep sleep/reboot.
 */
static const char *ADAPTIVE_TONE_PREFS_NAMESPACE = "visionTone";

void loadPersistentAdaptiveToneSettings() {
  Preferences prefs;

  if (!prefs.begin(ADAPTIVE_TONE_PREFS_NAMESPACE, true)) {
    Serial.println("Adaptive tone NVS: open read failed; using compiled defaults.");
    return;
  }

  uint32_t version = prefs.getUInt("ver", 0);

  if (version != 1U) {
    prefs.end();
    Serial.println("Adaptive tone NVS: no saved settings; using compiled defaults.");
    return;
  }

  cameraAdaptiveToneEnabled = prefs.getInt("at_en", cameraAdaptiveToneEnabled);
  cameraAdaptiveToneLockAfterAuto = prefs.getInt("at_lock", cameraAdaptiveToneLockAfterAuto);
  cameraAdaptiveToneRecalibrateEachCapture = prefs.getInt("at_each", cameraAdaptiveToneRecalibrateEachCapture);
  cameraAdaptiveToneSettleFrames = prefs.getInt("at_settle", cameraAdaptiveToneSettleFrames);
  cameraAdaptiveToneSettleDelayMs = prefs.getInt("at_sdelay", cameraAdaptiveToneSettleDelayMs);
  cameraAdaptiveToneLockDiscardFrames = prefs.getInt("at_ldisc", cameraAdaptiveToneLockDiscardFrames);
  cameraAdaptiveToneLockDiscardDelayMs = prefs.getInt("at_ldelay", cameraAdaptiveToneLockDiscardDelayMs);
  cameraAdaptiveToneAeLevel = prefs.getInt("at_ae", cameraAdaptiveToneAeLevel);
  cameraAdaptiveToneGainCeiling = (gainceiling_t)clampIntValue(
    prefs.getInt("at_gc", (int)cameraAdaptiveToneGainCeiling),
    0,
    6);

#ifdef VISIONCAM_RELIABLE_CAPTURE_DEFAULT
  cameraReliableCaptureEnabled = prefs.getInt("rc_en", cameraReliableCaptureEnabled);
  cameraReliableCaptureCandidateCount = prefs.getInt("rc_count", cameraReliableCaptureCandidateCount);
  cameraReliableCaptureCandidateDelayMs = prefs.getInt("rc_delay", cameraReliableCaptureCandidateDelayMs);
  cameraCaptureAssistLightEnabled = prefs.getInt("cl_en", cameraCaptureAssistLightEnabled);
  cameraCaptureAssistLightWarmupMs = prefs.getInt("cl_warm", cameraCaptureAssistLightWarmupMs);
  cameraCaptureAssistLightHoldAfterMs = prefs.getInt("cl_hold", cameraCaptureAssistLightHoldAfterMs);
#endif

  prefs.end();

  clampCameraTweakValues();
  resetAdaptiveToneCalibration();

  Serial.printf("Adaptive tone NVS loaded: enabled=%d lock=%d each_capture=%d settle=%d/%d ae=%d gainceiling=%s\n",
                cameraAdaptiveToneEnabled,
                cameraAdaptiveToneLockAfterAuto,
                cameraAdaptiveToneRecalibrateEachCapture,
                cameraAdaptiveToneSettleFrames,
                cameraAdaptiveToneSettleDelayMs,
                cameraAdaptiveToneAeLevel,
                adaptiveToneGainCeilingName(cameraAdaptiveToneGainCeiling).c_str());
}

void savePersistentAdaptiveToneSettings() {
  Preferences prefs;

  if (!prefs.begin(ADAPTIVE_TONE_PREFS_NAMESPACE, false)) {
    Serial.println("Adaptive tone NVS: open write failed; settings remain runtime-only.");
    return;
  }

  prefs.putUInt("ver", 1U);
  prefs.putInt("at_en", cameraAdaptiveToneEnabled);
  prefs.putInt("at_lock", cameraAdaptiveToneLockAfterAuto);
  prefs.putInt("at_each", cameraAdaptiveToneRecalibrateEachCapture);
  prefs.putInt("at_settle", cameraAdaptiveToneSettleFrames);
  prefs.putInt("at_sdelay", cameraAdaptiveToneSettleDelayMs);
  prefs.putInt("at_ldisc", cameraAdaptiveToneLockDiscardFrames);
  prefs.putInt("at_ldelay", cameraAdaptiveToneLockDiscardDelayMs);
  prefs.putInt("at_ae", cameraAdaptiveToneAeLevel);
  prefs.putInt("at_gc", (int)cameraAdaptiveToneGainCeiling);

#ifdef VISIONCAM_RELIABLE_CAPTURE_DEFAULT
  prefs.putInt("rc_en", cameraReliableCaptureEnabled);
  prefs.putInt("rc_count", cameraReliableCaptureCandidateCount);
  prefs.putInt("rc_delay", cameraReliableCaptureCandidateDelayMs);
  prefs.putInt("cl_en", cameraCaptureAssistLightEnabled);
  prefs.putInt("cl_warm", cameraCaptureAssistLightWarmupMs);
  prefs.putInt("cl_hold", cameraCaptureAssistLightHoldAfterMs);
#endif

  prefs.end();

  Serial.printf("Adaptive tone NVS saved: enabled=%d lock=%d each_capture=%d settle=%d/%d ae=%d gainceiling=%s\n",
                cameraAdaptiveToneEnabled,
                cameraAdaptiveToneLockAfterAuto,
                cameraAdaptiveToneRecalibrateEachCapture,
                cameraAdaptiveToneSettleFrames,
                cameraAdaptiveToneSettleDelayMs,
                cameraAdaptiveToneAeLevel,
                adaptiveToneGainCeilingName(cameraAdaptiveToneGainCeiling).c_str());
}



bool applyCameraConfigArgsFromRequest() {
  bool changedCamera = false;

  if (server.hasArg("camera_profile")) {
    changedCamera = applyCameraProfileValue(server.arg("camera_profile")) || changedCamera;
  }

  if (server.hasArg("profile")) {
    changedCamera = applyCameraProfileValue(server.arg("profile")) || changedCamera;
  }

  if (server.hasArg("top_quality")) {
    if (parseBoolLike(server.arg("top_quality"), false)) {
      setTopQualityCameraProfileValues();
    } else {
      setBalancedCameraProfileValues();
    }
    changedCamera = true;
  }

  if (server.hasArg("framesize")) {
    currentFrameSize = parseFrameSize(server.arg("framesize"));
    cameraProfile = CAMERA_PROFILE_CUSTOM;
    changedCamera = true;
  }

  if (server.hasArg("jpeg_quality")) {
    jpegQuality = clampIntValue(server.arg("jpeg_quality").toInt(), VISIONCAM_JPEG_QUALITY_MIN, VISIONCAM_JPEG_QUALITY_MAX);
    cameraProfile = CAMERA_PROFILE_CUSTOM;
    changedCamera = true;
  }

  changedCamera = applyIntCameraArg("brightness", cameraBrightness, -2, 2) || changedCamera;
  changedCamera = applyIntCameraArg("contrast", cameraContrast, -2, 2) || changedCamera;
  changedCamera = applyIntCameraArg("saturation", cameraSaturation, -2, 2) || changedCamera;
  changedCamera = applyIntCameraArg("sharpness", cameraSharpness, -2, 2) || changedCamera;
  changedCamera = applyIntCameraArg("ae_level", cameraAeLevel, -2, 2) || changedCamera;

  changedCamera = applyBoolCameraArg("whitebal", cameraWhitebal) || changedCamera;
  changedCamera = applyBoolCameraArg("awb_gain", cameraAwbGain) || changedCamera;
  changedCamera = applyBoolCameraArg("exposure_ctrl", cameraExposureCtrl) || changedCamera;
  changedCamera = applyBoolCameraArg("aec2", cameraAec2) || changedCamera;
  changedCamera = applyBoolCameraArg("gain_ctrl", cameraGainCtrl) || changedCamera;
  changedCamera = applyBoolCameraArg("bpc", cameraBpc) || changedCamera;
  changedCamera = applyBoolCameraArg("wpc", cameraWpc) || changedCamera;
  changedCamera = applyBoolCameraArg("raw_gma", cameraRawGma) || changedCamera;
  changedCamera = applyBoolCameraArg("lenc", cameraLenc) || changedCamera;


  /* VISIONCAM_RELIABLE_CAPTURE_PATCH_V1
   * Optional dark/blurry-frame guards. These do not change the named camera
   * profile; they only affect how the final JPEG is captured.
   */
  bool changedReliableCapture = false;
  changedReliableCapture = applyReliableCaptureBoolArg("reliable_capture", cameraReliableCaptureEnabled) || changedReliableCapture;
  changedReliableCapture = applyReliableCaptureBoolArg("anti_dark", cameraReliableCaptureEnabled) || changedReliableCapture;
  changedReliableCapture = applyReliableCaptureBoolArg("multi_capture", cameraReliableCaptureEnabled) || changedReliableCapture;

  changedReliableCapture = applyReliableCaptureIntArg("candidate_count", cameraReliableCaptureCandidateCount, 1, 8) || changedReliableCapture;
  changedReliableCapture = applyReliableCaptureIntArg("reliable_candidate_count", cameraReliableCaptureCandidateCount, 1, 8) || changedReliableCapture;
  changedReliableCapture = applyReliableCaptureIntArg("candidate_delay_ms", cameraReliableCaptureCandidateDelayMs, 0, 500) || changedReliableCapture;
  changedReliableCapture = applyReliableCaptureIntArg("reliable_candidate_delay_ms", cameraReliableCaptureCandidateDelayMs, 0, 500) || changedReliableCapture;

  changedReliableCapture = applyReliableCaptureBoolArg("capture_light", cameraCaptureAssistLightEnabled) || changedReliableCapture;
  changedReliableCapture = applyReliableCaptureBoolArg("assist_light", cameraCaptureAssistLightEnabled) || changedReliableCapture;
  changedReliableCapture = applyReliableCaptureBoolArg("flash", cameraCaptureAssistLightEnabled) || changedReliableCapture;
  changedReliableCapture = applyReliableCaptureIntArg("light_warmup_ms", cameraCaptureAssistLightWarmupMs, 0, 2000) || changedReliableCapture;
  changedReliableCapture = applyReliableCaptureIntArg("light_hold_after_ms", cameraCaptureAssistLightHoldAfterMs, 0, 1000) || changedReliableCapture;

  if (changedReliableCapture) {
    changedCamera = true;
  }



  /* VISIONCAM_ADAPTIVE_TONE_PATCH_V1
   * Optional adaptive-tone controls. These do not modify the named camera
   * profile; they only affect the calibration/lock phase before capture.
   */
  bool changedAdaptiveTone = false;
  changedAdaptiveTone = applyAdaptiveToneBoolArg("adaptive_tone", cameraAdaptiveToneEnabled) || changedAdaptiveTone;
  changedAdaptiveTone = applyAdaptiveToneBoolArg("auto_tone", cameraAdaptiveToneEnabled) || changedAdaptiveTone;
  changedAdaptiveTone = applyAdaptiveToneBoolArg("boot_tone", cameraAdaptiveToneEnabled) || changedAdaptiveTone;

  changedAdaptiveTone = applyAdaptiveToneBoolArg("adaptive_lock", cameraAdaptiveToneLockAfterAuto) || changedAdaptiveTone;
  changedAdaptiveTone = applyAdaptiveToneBoolArg("lock_after_auto", cameraAdaptiveToneLockAfterAuto) || changedAdaptiveTone;

  changedAdaptiveTone = applyAdaptiveToneBoolArg("adaptive_recalibrate_each_capture", cameraAdaptiveToneRecalibrateEachCapture) || changedAdaptiveTone;
  changedAdaptiveTone = applyAdaptiveToneBoolArg("auto_tone_each_capture", cameraAdaptiveToneRecalibrateEachCapture) || changedAdaptiveTone;

  changedAdaptiveTone = applyAdaptiveToneIntArg("adaptive_settle_frames", cameraAdaptiveToneSettleFrames, 0, 40) || changedAdaptiveTone;
  changedAdaptiveTone = applyAdaptiveToneIntArg("adaptive_settle_delay_ms", cameraAdaptiveToneSettleDelayMs, 0, 750) || changedAdaptiveTone;
  changedAdaptiveTone = applyAdaptiveToneIntArg("adaptive_lock_discard_frames", cameraAdaptiveToneLockDiscardFrames, 0, 10) || changedAdaptiveTone;
  changedAdaptiveTone = applyAdaptiveToneIntArg("adaptive_lock_discard_delay_ms", cameraAdaptiveToneLockDiscardDelayMs, 0, 750) || changedAdaptiveTone;
  changedAdaptiveTone = applyAdaptiveToneIntArg("adaptive_ae_level", cameraAdaptiveToneAeLevel, -2, 2) || changedAdaptiveTone;
  changedAdaptiveTone = applyAdaptiveToneGainCeilingArg("adaptive_gainceiling", cameraAdaptiveToneGainCeiling) || changedAdaptiveTone;

  if (server.hasArg("adaptive_recalibrate") ||
      server.hasArg("recalibrate_tone") ||
      server.hasArg("recalibrate_camera")) {
    bool recalibrateNow = true;

    if (server.hasArg("adaptive_recalibrate")) {
      recalibrateNow = parseBoolLike(server.arg("adaptive_recalibrate"), true);
    } else if (server.hasArg("recalibrate_tone")) {
      recalibrateNow = parseBoolLike(server.arg("recalibrate_tone"), true);
    } else if (server.hasArg("recalibrate_camera")) {
      recalibrateNow = parseBoolLike(server.arg("recalibrate_camera"), true);
    }

    if (recalibrateNow) {
      resetAdaptiveToneCalibration();
      changedAdaptiveTone = true;
    }
  }

  if (changedAdaptiveTone) {
    resetAdaptiveToneCalibration();
    savePersistentAdaptiveToneSettings();
    changedCamera = true;
  }


  if (server.hasArg("orientation")) {
    changedCamera = applyCameraOrientationValue(server.arg("orientation")) || changedCamera;
  }

  if (server.hasArg("camera_orientation")) {
    changedCamera = applyCameraOrientationValue(server.arg("camera_orientation")) || changedCamera;
  }

  if (server.hasArg("mount")) {
    changedCamera = applyCameraOrientationValue(server.arg("mount")) || changedCamera;
  }

  changedCamera = applyBoolCameraArg("hmirror", cameraHmirror) || changedCamera;
  changedCamera = applyBoolCameraArg("vflip", cameraVflip) || changedCamera;

  if (server.hasArg("gainceiling")) {
    int rawGainCeiling = clampIntValue(server.arg("gainceiling").toInt(), 0, 6);
    cameraGainCeiling = (gainceiling_t)rawGainCeiling;
    cameraProfile = CAMERA_PROFILE_CUSTOM;
    changedCamera = true;
  }

  if (changedCamera) {
    cameraConfigExplicitlySet = true;
    resetAdaptiveToneCalibration();
    clampCameraTweakValues();
    enforceCameraMemoryLimits();
  }

  return changedCamera;
}

void enqueueEvent(const String &type, const String &message) {
  if (nextEventId == 0) {
    nextEventId = 1;
  }

  VisionEvent event;
  event.id = nextEventId++;
  event.ms = millis();
  event.type = type;
  event.message = message;

  uint8_t index = (eventHead + eventCount) % EVENT_QUEUE_SIZE;
  eventQueue[index] = event;

  if (eventCount < EVENT_QUEUE_SIZE) {
    eventCount++;
  } else {
    eventHead = (eventHead + 1) % EVENT_QUEUE_SIZE;
  }

  Serial.printf("Event %lu: %s - %s\n",
                (unsigned long)event.id,
                event.type.c_str(),
                event.message.c_str());
}

bool findEventAfter(uint32_t afterId, VisionEvent &out) {
  for (uint8_t i = 0; i < eventCount; i++) {
    uint8_t index = (eventHead + i) % EVENT_QUEUE_SIZE;
    if (eventQueue[index].id > afterId) {
      out = eventQueue[index];
      return true;
    }
  }
  return false;
}

void clearLatestJpeg() {
  if (latestJpeg != nullptr) {
    free(latestJpeg);
    latestJpeg = nullptr;
  }
  latestJpegLen = 0;
  latestCaptureDurationMs = 0;
}

/* VISIONCAM_RELIABLE_CAPTURE_PATCH_V1: assist light + multi-candidate JPEG selection. */
class ReliableCaptureAssistLightGuard {
public:
  ReliableCaptureAssistLightGuard() : active(false) {
    if (cameraCaptureAssistLightEnabled == 0) {
      return;
    }

    if (FLASH_LED_PIN < 0) {
      return;
    }

    pinMode((uint8_t)FLASH_LED_PIN, OUTPUT);
    digitalWrite((uint8_t)FLASH_LED_PIN, HIGH);
    active = true;

    uint16_t warmupMs = (uint16_t)clampIntValue(cameraCaptureAssistLightWarmupMs, 0, 2000);

    if (warmupMs > 0) {
      delay(warmupMs);
    }
  }

  ~ReliableCaptureAssistLightGuard() {
    if (!active) {
      return;
    }

    uint16_t holdAfterMs = (uint16_t)clampIntValue(cameraCaptureAssistLightHoldAfterMs, 0, 1000);

    if (holdAfterMs > 0) {
      delay(holdAfterMs);
    }

    digitalWrite((uint8_t)FLASH_LED_PIN, LOW);
  }

private:
  bool active;
};

uint8_t *allocateReliableJpegCopy(size_t length) {
  uint8_t *buffer = nullptr;

  if (psramFound()) {
    buffer = (uint8_t *)ps_malloc(length);
  }

  if (buffer == nullptr) {
    buffer = (uint8_t *)malloc(length);
  }

  return buffer;
}

bool captureReliableFrameToLatest() {
  cameraReliableLastCandidateCount = 0;
  cameraReliableLastBestBytes = 0;
  cameraReliableLastWorstBytes = 0;
  cameraReliableLastBestIndex = 0;

  uint8_t candidateCount = 1;

  if (cameraReliableCaptureEnabled != 0) {
    candidateCount = (uint8_t)clampIntValue(cameraReliableCaptureCandidateCount, 1, 8);
  }

  uint16_t candidateDelayMs = (uint16_t)clampIntValue(cameraReliableCaptureCandidateDelayMs, 0, 500);
  uint8_t *bestBuffer = nullptr;
  size_t bestLen = 0;
  size_t worstLen = 0;
  bool haveBest = false;

  for (uint8_t candidateIndex = 0; candidateIndex < candidateCount; candidateIndex++) {
    camera_fb_t *candidateFb = esp_camera_fb_get();

    if (candidateFb == nullptr) {
      if (bestBuffer != nullptr) {
        free(bestBuffer);
      }

      return false;
    }

    size_t candidateLen = candidateFb->len;

    if (!haveBest || candidateLen > bestLen) {
      uint8_t *candidateBuffer = allocateReliableJpegCopy(candidateLen);

      if (candidateBuffer == nullptr) {
        esp_camera_fb_return(candidateFb);

        if (bestBuffer != nullptr) {
          free(bestBuffer);
        }

        return false;
      }

      memcpy(candidateBuffer, candidateFb->buf, candidateLen);

      if (bestBuffer != nullptr) {
        free(bestBuffer);
      }

      bestBuffer = candidateBuffer;
      bestLen = candidateLen;
      cameraReliableLastBestIndex = candidateIndex;
      haveBest = true;
    }

    if (cameraReliableLastCandidateCount == 0 || candidateLen < worstLen) {
      worstLen = candidateLen;
    }

    cameraReliableLastCandidateCount++;
    esp_camera_fb_return(candidateFb);

    if (candidateDelayMs > 0 && candidateIndex + 1 < candidateCount) {
      delay(candidateDelayMs);
    }
  }

  if (!haveBest || bestBuffer == nullptr || bestLen == 0) {
    if (bestBuffer != nullptr) {
      free(bestBuffer);
    }

    return false;
  }

  clearLatestJpeg();

  latestJpeg = bestBuffer;
  latestJpegLen = bestLen;
  cameraReliableLastBestBytes = (uint32_t)bestLen;
  cameraReliableLastWorstBytes = (uint32_t)worstLen;

  if (candidateCount > 1) {
    Serial.printf("Reliable capture selected candidate %u/%u: best=%lu bytes worst=%lu bytes delay=%u ms\n",
                  (unsigned int)(cameraReliableLastBestIndex + 1),
                  (unsigned int)candidateCount,
                  (unsigned long)cameraReliableLastBestBytes,
                  (unsigned long)cameraReliableLastWorstBytes,
                  (unsigned int)candidateDelayMs);
  }

  return true;
}


/* VISIONCAM_ADAPTIVE_TONE_PATCH_V1: first-capture/boot auto tone calibration. */
void applyAdaptiveToneAutoSensorSettings(sensor_t *sensor) {
  if (sensor == nullptr || cameraAdaptiveToneEnabled == 0) {
    return;
  }

  /*
   * Keep the normal profile's brightness/contrast/etc., but force the three
   * unstable tone controls into auto while calibration frames are discarded.
   */
  if (sensor->set_ae_level != nullptr) sensor->set_ae_level(sensor, cameraAdaptiveToneAeLevel);
  if (sensor->set_whitebal != nullptr) sensor->set_whitebal(sensor, 1);
  if (sensor->set_awb_gain != nullptr) sensor->set_awb_gain(sensor, 1);
  if (sensor->set_exposure_ctrl != nullptr) sensor->set_exposure_ctrl(sensor, 1);
  if (sensor->set_aec2 != nullptr) sensor->set_aec2(sensor, 1);
  if (sensor->set_gain_ctrl != nullptr) sensor->set_gain_ctrl(sensor, 1);
  if (sensor->set_gainceiling != nullptr) sensor->set_gainceiling(sensor, cameraAdaptiveToneGainCeiling);
}

void applyAdaptiveToneLockedSensorSettings(sensor_t *sensor) {
  if (sensor == nullptr || cameraAdaptiveToneEnabled == 0 || cameraAdaptiveToneLockAfterAuto == 0) {
    return;
  }

  /*
   * Do NOT push a fixed aec_value/agc_gain here. The point of this mode is to
   * let the sensor choose for the current light, then stop AEC/AGC/AWB from
   * hunting. On OV sensors, turning these controls off after settle generally
   * preserves the current sensor registers.
   */
  if (sensor->set_ae_level != nullptr) sensor->set_ae_level(sensor, cameraAdaptiveToneAeLevel);
  if (sensor->set_whitebal != nullptr) sensor->set_whitebal(sensor, 1);
  if (sensor->set_awb_gain != nullptr) sensor->set_awb_gain(sensor, 0);
  if (sensor->set_exposure_ctrl != nullptr) sensor->set_exposure_ctrl(sensor, 0);
  if (sensor->set_aec2 != nullptr) sensor->set_aec2(sensor, 0);
  if (sensor->set_gain_ctrl != nullptr) sensor->set_gain_ctrl(sensor, 0);
  if (sensor->set_gainceiling != nullptr) sensor->set_gainceiling(sensor, cameraAdaptiveToneGainCeiling);
}

bool discardCameraFramesForAdaptiveTone(uint8_t count, uint16_t delayMs) {
  for (uint8_t i = 0; i < count; i++) {
    camera_fb_t *toneFb = esp_camera_fb_get();

    if (toneFb == nullptr) {
      return false;
    }

    esp_camera_fb_return(toneFb);

    if (delayMs > 0) {
      delay(delayMs);
    }
  }

  return true;
}

bool prepareAdaptiveToneBeforeCapture() {
  if (cameraAdaptiveToneEnabled == 0) {
    resetAdaptiveToneCalibration();
    return true;
  }

  clampCameraTweakValues();

  bool mustCalibrate = !cameraAdaptiveToneCalibrated ||
                       cameraAdaptiveToneRecalibrateEachCapture != 0;

  sensor_t *sensor = esp_camera_sensor_get();

  if (sensor == nullptr) {
    return false;
  }

  if (!mustCalibrate) {
    if (cameraAdaptiveToneLockAfterAuto != 0) {
      applyAdaptiveToneLockedSensorSettings(sensor);
    }
    return true;
  }

  applyAdaptiveToneAutoSensorSettings(sensor);

  uint8_t settleFrames = (uint8_t)clampIntValue(cameraAdaptiveToneSettleFrames, 0, 40);
  uint16_t settleDelayMs = (uint16_t)clampIntValue(cameraAdaptiveToneSettleDelayMs, 0, 750);

  if (!discardCameraFramesForAdaptiveTone(settleFrames, settleDelayMs)) {
    resetAdaptiveToneCalibration();
    return false;
  }

  sensor = esp_camera_sensor_get();

  if (sensor == nullptr) {
    resetAdaptiveToneCalibration();
    return false;
  }

  if (cameraAdaptiveToneLockAfterAuto != 0) {
    applyAdaptiveToneLockedSensorSettings(sensor);

    uint8_t lockDiscardFrames = (uint8_t)clampIntValue(cameraAdaptiveToneLockDiscardFrames, 0, 10);
    uint16_t lockDiscardDelayMs = (uint16_t)clampIntValue(cameraAdaptiveToneLockDiscardDelayMs, 0, 750);

    if (!discardCameraFramesForAdaptiveTone(lockDiscardFrames, lockDiscardDelayMs)) {
      resetAdaptiveToneCalibration();
      return false;
    }
  }

  cameraAdaptiveToneCalibrated = true;
  cameraAdaptiveToneCalibratedAtMs = millis();
  cameraAdaptiveToneCalibrationCount++;

  Serial.printf("Adaptive tone calibrated: lock=%d recal_each=%d ae_level=%d gainceil=%s settle_frames=%u lock_discard=%d count=%lu\n",
                cameraAdaptiveToneLockAfterAuto,
                cameraAdaptiveToneRecalibrateEachCapture,
                cameraAdaptiveToneAeLevel,
                adaptiveToneGainCeilingName(cameraAdaptiveToneGainCeiling).c_str(),
                (unsigned int)settleFrames,
                cameraAdaptiveToneLockAfterAuto ? cameraAdaptiveToneLockDiscardFrames : 0,
                (unsigned long)cameraAdaptiveToneCalibrationCount);

  return true;
}


bool captureToLatest() {
  markActivity();
  BatteryPowerState previousPowerState = batteryBeginPowerState(BATTERY_POWER_CAPTURE);

  /* VISIONCAM_RELIABLE_CAPTURE_PATCH_V1 */
  ReliableCaptureAssistLightGuard reliableCaptureAssistLightGuard;

  if (!ensureCameraReady()) {
    Serial.println("Camera capture failed: camera could not be initialized.");
    batteryEndPowerState(previousPowerState);
    return false;
  }

  /* VISIONCAM_ADAPTIVE_TONE_PATCH_V1 */
  if (!prepareAdaptiveToneBeforeCapture()) {
    Serial.println("Camera capture failed: adaptive tone calibration failed.");
    powerDownCameraHardware("adaptive tone prepare failed");
    batteryEndPowerState(previousPowerState);
    return false;
  }

  /*
   * Fresh-capture mode is configured in initCameraDriver() by using one frame
   * buffer. That makes esp_camera_fb_get() wait for a new sensor frame instead
   * of returning an old frame that was already queued before /capture.jpg was
   * requested.
   */
  uint32_t captureStartedMs = millis();

#if VISIONCAM_STALE_FRAME_DISCARD_COUNT > 0
  /*
   * FRESH_CAPTURE_TTS_AS_IS_PATCH_V1:
   * esp_camera can return an older queued sensor frame. Discard a small number
   * of frames first, then save the next frame captured after this request began.
   */
  for (uint8_t discardIndex = 0; discardIndex < VISIONCAM_STALE_FRAME_DISCARD_COUNT; discardIndex++) {
    camera_fb_t *staleFb = esp_camera_fb_get();

    if (!staleFb) {
      Serial.println("Camera capture failed while discarding stale frame.");
      powerDownCameraHardware("discard failed");
      batteryEndPowerState(previousPowerState);
      return false;
    }

    esp_camera_fb_return(staleFb);

    if (VISIONCAM_STALE_FRAME_DISCARD_DELAY_MS > 0) {
      delay(VISIONCAM_STALE_FRAME_DISCARD_DELAY_MS);
    }
  }
#endif

  /* VISIONCAM_RELIABLE_CAPTURE_PATCH_V1 */
  if (!captureReliableFrameToLatest()) {
    Serial.println("Camera capture failed or could not allocate selected JPEG.");
    powerDownCameraHardware("capture failed");
    batteryEndPowerState(previousPowerState);
    return false;
  }

  latestPhotoId++;
  latestCaptureDurationMs = millis() - captureStartedMs;

  Serial.printf("Captured photo %lu: %u bytes in %lu ms (sensor=%s, profile=%s, frame=%s, orientation=%s, hmirror=%d, vflip=%d, fresh=%s, fb_count=%u)\n",
                (unsigned long)latestPhotoId,
                (unsigned int)latestJpegLen,
                (unsigned long)latestCaptureDurationMs,
                detectedSensorName.c_str(),
                cameraProfileName().c_str(),
                frameSizeName(currentFrameSize).c_str(),
                cameraOrientationName().c_str(),
                cameraHmirror,
                cameraVflip,
#if VISIONCAM_FRESH_CAPTURE_MODE
                "yes",
#else
                "no",
#endif
                (unsigned int)cameraFrameBufferCount);

#if VISIONCAM_POWER_DOWN_AFTER_CAPTURE
  powerDownCameraHardware("after capture");
#else
  if (!psramFound()) {
    powerDownCameraHardware("after capture (no PSRAM)");
  } else {
    deviceMonitorLog("camera", "camera kept warm after capture");
  }
#endif
  batteryEndPowerState(previousPowerState);
  return true;
}


void sendCorsHeaders() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0");
  server.sendHeader("Pragma", "no-cache");
  server.sendHeader("Expires", "0");
}

String jsonEscape(const String &value) {
  String out;
  out.reserve(value.length() + 8);

  for (size_t i = 0; i < value.length(); i++) {
    char c = value[i];

    if (c == '\"') out += "\\\"";
    else if (c == '\\') out += "\\\\";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else out += c;
  }

  return out;
}




/* VISIONCAM_OV5640_AF_COMPAT_FUNCTIONS_V1
 * OV5640 autofocus integration.
 *
 * The code is defensive:
 *   - It checks the esp32-camera sensor object before touching registers.
 *   - It confirms the OV5640 chip ID before uploading the AF firmware.
 *   - It only runs for OV5640 sensors; OV2640/OV3660 paths remain unchanged.
 *   - Failed AF attempts are rate-limited so a module without AF-VCC wired does
 *     not stall every capture.
 */


/* VISIONCAM_OV5640_AF_LIVE_STATUS_FUNCTIONS_V2
 * V2 semantics:
 *   - is_focusing/current_* are instantaneous values from OV5640 register 0x3029.
 *   - last_single_* and last_focus_result are ONLY about the last
 *     /focus?mode=single request.
 *   - Generic /health polling and continuous AF polling no longer set
 *     last_single_* flags.
 *
 * This still reports OV5640 firmware status, not optical proof. A module can
 * report "focused" even if the physical VCM/lens is disconnected, stuck, or not
 * powered. Optical verification requires comparing image sharpness.
 */
bool ov5640AfStatusIsFocusing(uint8_t status) {
  return (status <= 0x0F) ||
         (status >= 0x80 && status <= 0x8F) ||
         (status == FW_STATUS_S_ZONE_CONFIG);
}

bool ov5640AfStatusIsFocused(uint8_t status) {
  return status == FW_STATUS_S_FOCUSED;
}

String ov5640AfLiveStateName(uint8_t status) {
  if (status == 0xFF) return "unavailable";
  if (status == 0xFE) return "register_io_error";
  if (ov5640AfStatusIsFocusing(status)) return "focusing";
  if (ov5640AfStatusIsFocused(status)) return "focused";
  if (status == FW_STATUS_S_IDLE) return "idle";
  if (status == FW_STATUS_S_FIRMWARE) return "firmware";
  if (status == FW_STATUS_S_STARTUP) return "startup";
  return ov5640AfStatusName(status);
}

String ov5640AfFocusResultName(uint8_t code) {
  switch (code) {
    case 0: return "none";
    case 1: return "command_failed";
    case 2: return "focused";
    case 3: return "focusing";
    case 4: return "no_focus_activity_seen";
    case 5: return "ended_idle_after_activity";
    case 6: return "not_ready";
    case 7: return "timeout";
    case 8: return "status_io_error";
  }

  return String("unknown_") + String((unsigned int)code);
}

uint32_t ov5640AfRequestedWaitMs() {
  uint32_t waitMs = (uint32_t)VISIONCAM_OV5640_AF_SINGLE_WAIT_MS;

  if (server.hasArg("wait_ms")) {
    long parsed = server.arg("wait_ms").toInt();

    if (parsed < 0) {
      parsed = 0;
    }

    if (parsed > 10000) {
      parsed = 10000;
    }

    waitMs = (uint32_t)parsed;
  }

  if (server.hasArg("wait") && !parseBoolLike(server.arg("wait"), true)) {
    waitMs = 0;
  }

  return waitMs;
}

void resetOv5640AfLiveStatus() {
  ov5640AfIsFocusingNow = false;
  ov5640AfFocusedNow = false;
  ov5640AfFocusCommandActive = false;
  ov5640AfFocusActivitySeen = false;
  ov5640AfLastSingleActivitySeen = false;
  ov5640AfLastSingleFocusReached = false;
  ov5640AfLastFocusResult = 0;
  ov5640AfLastStatusPollMs = 0;
  ov5640AfLastFocusRequestMs = 0;
  ov5640AfFocusStartedMs = 0;
  ov5640AfFocusCompletedMs = 0;
  ov5640AfLastFocusStateChangeMs = 0;
  ov5640AfLastFocusDurationMs = 0;
}

void updateOv5640AfLiveStatus(uint8_t status, bool countContinuousActivity) {
  uint32_t now = millis();
  bool focusing = ov5640AfStatusIsFocusing(status);
  bool focused = ov5640AfStatusIsFocused(status);

  ov5640AfLastFwStatus = status;

  if (focusing != ov5640AfIsFocusingNow || focused != ov5640AfFocusedNow) {
    ov5640AfLastFocusStateChangeMs = now;
  }

  ov5640AfIsFocusingNow = focusing;
  ov5640AfFocusedNow = focused;

  /*
   * Deliberately do NOT set ov5640AfLastSingleActivitySeen or
   * ov5640AfLastSingleFocusReached here. Those fields are historical results
   * for the last explicit single-focus command only.
   */
  if (countContinuousActivity && focusing) {
    ov5640AfFocusActivitySeen = true;

    if (ov5640AfFocusStartedMs == 0) {
      ov5640AfFocusStartedMs = now;
    }
  }

  if (focused) {
    ov5640AfFocusCompletedMs = now;

    if (ov5640AfFocusStartedMs != 0) {
      ov5640AfLastFocusDurationMs = (uint32_t)(now - ov5640AfFocusStartedMs);
    }
  }
}

void pollOv5640AfLiveStatus(bool force) {
  uint32_t now = millis();

  if (!force && ov5640AfLastStatusPollMs != 0 &&
      (uint32_t)(now - ov5640AfLastStatusPollMs) < (uint32_t)VISIONCAM_OV5640_AF_LIVE_POLL_MS) {
    return;
  }

  ov5640AfLastStatusPollMs = now;

  if (!cameraDriverInitialized || !ov5640AfSensorPresent || !ov5640AfFirmwareReady) {
    ov5640AfIsFocusingNow = false;
    ov5640AfFocusedNow = false;
    ov5640AfFocusCommandActive = false;
    return;
  }

  uint8_t status = ov5640Af.getFWStatus();

  if (status == 0xFF || status == 0xFE) {
    ov5640AfLastFwStatus = status;
    ov5640AfIsFocusingNow = false;
    ov5640AfFocusedNow = false;
    return;
  }

  updateOv5640AfLiveStatus(status, true);
}

uint8_t waitOv5640AfFocusStatus(uint32_t waitMs) {
  if (!cameraDriverInitialized || !ov5640AfSensorPresent || !ov5640AfFirmwareReady) {
    ov5640AfFocusCommandActive = false;
    ov5640AfLastSingleActivitySeen = false;
    ov5640AfLastSingleFocusReached = false;
    ov5640AfLastFocusResult = 6;
    return ov5640AfLastFocusResult;
  }

  uint32_t started = millis();
  bool sawActivity = false;
  bool sawFocused = false;
  bool sawValidStatus = false;
  uint8_t result = 7;

  ov5640AfFocusCommandActive = true;
  ov5640AfLastFocusRequestMs = started;
  ov5640AfFocusStartedMs = 0;
  ov5640AfFocusCompletedMs = 0;
  ov5640AfLastFocusDurationMs = 0;
  ov5640AfFocusActivitySeen = false;
  ov5640AfLastSingleActivitySeen = false;
  ov5640AfLastSingleFocusReached = false;
  ov5640AfLastFocusResult = 7;

  do {
    uint8_t status = ov5640Af.getFWStatus();
    uint32_t now = millis();
    ov5640AfLastStatusPollMs = now;

    if (status == 0xFF || status == 0xFE) {
      ov5640AfLastFwStatus = status;
      ov5640AfIsFocusingNow = false;
      ov5640AfFocusedNow = false;
      result = 8;
      break;
    }

    sawValidStatus = true;
    updateOv5640AfLiveStatus(status, false);

    if (ov5640AfStatusIsFocusing(status)) {
      sawActivity = true;
      ov5640AfFocusActivitySeen = true;

      if (ov5640AfFocusStartedMs == 0) {
        ov5640AfFocusStartedMs = now;
      }
    }

    if (ov5640AfStatusIsFocused(status)) {
      sawFocused = true;
      ov5640AfFocusCompletedMs = now;

      if (ov5640AfFocusStartedMs != 0) {
        ov5640AfLastFocusDurationMs = (uint32_t)(now - ov5640AfFocusStartedMs);
      } else {
        ov5640AfLastFocusDurationMs = (uint32_t)(now - started);
      }

      result = 2;
      break;
    }

    if (sawActivity && status == FW_STATUS_S_IDLE &&
        (uint32_t)(now - started) >= (uint32_t)VISIONCAM_OV5640_AF_MIN_ACTIVITY_MS) {
      result = 5;
      break;
    }

    if (waitMs == 0) {
      result = ov5640AfStatusIsFocusing(status) ? 3 : 4;
      break;
    }

    delay((uint32_t)VISIONCAM_OV5640_AF_STATUS_SAMPLE_MS);
  } while ((uint32_t)(millis() - started) < waitMs);

  if (result == 7) {
    if (!sawValidStatus) {
      result = 8;
    } else if (sawFocused || ov5640AfFocusedNow) {
      result = 2;
    } else if (sawActivity || ov5640AfIsFocusingNow) {
      result = 3;
    } else {
      result = 4;
    }
  }

  uint32_t finished = millis();
  ov5640AfFocusCommandActive = false;
  ov5640AfLastSingleActivitySeen = sawActivity;
  ov5640AfLastSingleFocusReached = sawFocused;

  if (result == 2 || result == 5) {
    ov5640AfFocusCompletedMs = finished;

    if (ov5640AfFocusStartedMs != 0) {
      ov5640AfLastFocusDurationMs = (uint32_t)(finished - ov5640AfFocusStartedMs);
    } else {
      ov5640AfLastFocusDurationMs = (uint32_t)(finished - started);
    }
  }

  ov5640AfLastFocusResult = result;
  return result;
}


String ov5640AfStatusName(uint8_t status) {
  if (status == 0xFF) return "unavailable";
  if (status == 0xFE) return "register_io_error";
  if (status == FW_STATUS_S_FIRMWARE) return "firmware";
  if (status == FW_STATUS_S_STARTUP) return "startup";
  if (status == FW_STATUS_S_IDLE) return "idle";
  if (status == FW_STATUS_S_FOCUSED) return "focused";
  if (status == FW_STATUS_S_ZONE_CONFIG) return "zone_config";
  if (status == FW_STATUS_S_FOCUSING) return "focusing";

  if (status <= 0x0F || (status >= 0x80 && status <= 0x8F)) {
    return "focusing";
  }

  return String("unknown_0x") + String(status, HEX);
}

String ov5640AfErrorName(uint8_t code) {
  switch (code) {
    case 0: return "ok";
    case 1: return "firmware_timeout";
    case 2: return "command_timeout";
    case 3: return "not_ov5640";
    case 4: return "sensor_api_unavailable";
    case 5: return "register_io_error";
  }

  return String("unknown_") + String((unsigned int)code);
}

bool isOv5640SensorPid(uint16_t pid) {
  return sensorPidMatches(pid, 0x5640, 0x56);
}

void resetOv5640AfState() {
  ov5640AfSensorPresent = false;
  ov5640AfFirmwareReady = false;
  ov5640AfContinuousActive = false;
  ov5640AfLastFwStatus = 0xFF;
  /* VISIONCAM_OV5640_AF_LIVE_STATUS_RESET_V1 */
  resetOv5640AfLiveStatus();
}

bool ov5640AfRetryWindowActive(uint32_t now) {
  if (ov5640AfLastError == 0 || ov5640AfLastInitMs == 0) {
    return false;
  }

  return ((uint32_t)(now - ov5640AfLastInitMs) < (uint32_t)VISIONCAM_OV5640_AF_RETRY_MS);
}

bool initOv5640Autofocus(bool force) {
  if (!force && !ov5640AfRuntimeEnabled) {
    return false;
  }

  if (!force && (VISIONCAM_OV5640_AF_AUTO_START == 0)) {
    return false;
  }

  if (!cameraDriverInitialized) {
    return false;
  }

  uint32_t now = millis();

  if (!force && ov5640AfRetryWindowActive(now)) {
    return false;
  }

  sensor_t *sensor = esp_camera_sensor_get();

  if (sensor == nullptr) {
    ov5640AfSensorPresent = false;
    ov5640AfFirmwareReady = false;
    ov5640AfContinuousActive = false;
    ov5640AfLastError = 4;
    ov5640AfLastFwStatus = 0xFF;
    return false;
  }

  bool pidLooksOv5640 = isOv5640SensorPid(sensor->id.PID) || isOv5640SensorPid(detectedSensorPid);
  bool chipIdConfirmed = ov5640Af.start(sensor);
  ov5640AfSensorPresent = pidLooksOv5640 || chipIdConfirmed;

  if (!ov5640AfSensorPresent) {
    ov5640AfFirmwareReady = false;
    ov5640AfContinuousActive = false;
    ov5640AfLastError = 3;
    ov5640AfLastFwStatus = 0xFF;
    return false;
  }

  if (!chipIdConfirmed) {
    ov5640AfFirmwareReady = false;
    ov5640AfContinuousActive = false;
    ov5640AfLastError = 3;
    ov5640AfLastFwStatus = 0xFF;
    deviceMonitorLogf("camera", "OV5640 AF skipped: PID=0x%04x looked OV5640=%u but chip ID did not confirm 0x5640",
                      (unsigned int)sensor->id.PID,
                      pidLooksOv5640 ? 1U : 0U);
    return false;
  }

  if (!force && ov5640AfFirmwareReady && ov5640AfContinuousActive) {
    ov5640AfLastFwStatus = ov5640Af.getFWStatus();
    return true;
  }

  ov5640AfLastInitMs = now;
  ov5640AfLastCommandMs = now;

  uint8_t rc = ov5640Af.focusInit();
  ov5640AfLastError = rc;
  ov5640AfLastFwStatus = ov5640Af.getFWStatus();

  if (rc != 0) {
    ov5640AfFirmwareReady = false;
    ov5640AfContinuousActive = false;
    deviceMonitorLogf("camera", "OV5640 AF firmware init failed: rc=%u (%s), fw_status=0x%02x (%s). Check AF-VCC/3.3V wiring on AF modules.",
                      (unsigned int)rc,
                      ov5640AfErrorName(rc).c_str(),
                      (unsigned int)ov5640AfLastFwStatus,
                      ov5640AfStatusName(ov5640AfLastFwStatus).c_str());
    return false;
  }

  ov5640AfFirmwareReady = true;

  rc = ov5640Af.autoFocusMode();
  ov5640AfLastError = rc;
  ov5640AfLastFwStatus = ov5640Af.getFWStatus();
  ov5640AfLastCommandMs = millis();

  if (rc != 0) {
    ov5640AfContinuousActive = false;
    deviceMonitorLogf("camera", "OV5640 continuous AF command failed: rc=%u (%s), fw_status=0x%02x (%s)",
                      (unsigned int)rc,
                      ov5640AfErrorName(rc).c_str(),
                      (unsigned int)ov5640AfLastFwStatus,
                      ov5640AfStatusName(ov5640AfLastFwStatus).c_str());
    return false;
  }

  ov5640AfContinuousActive = true;
  deviceMonitorLogf("camera", "OV5640 continuous AF enabled: fw_status=0x%02x (%s)",
                    (unsigned int)ov5640AfLastFwStatus,
                    ov5640AfStatusName(ov5640AfLastFwStatus).c_str());
  return true;
}

/* VISIONCAM_OV5640_AF_LIVE_STATUS_SINGLE_FUNCTION_V1 */
/* VISIONCAM_OV5640_AF_LIVE_STATUS_SINGLE_FUNCTION_V2 */
bool runOv5640SingleAutofocus(bool forceEnsureCamera) {
  ov5640AfRuntimeEnabled = true;

  if (!cameraDriverInitialized) {
    if (!forceEnsureCamera || !ensureCameraReady()) {
      ov5640AfLastSingleActivitySeen = false;
      ov5640AfLastSingleFocusReached = false;
      ov5640AfLastFocusResult = 6;
      return false;
    }
  }

  if (!ov5640AfFirmwareReady) {
    if (!initOv5640Autofocus(true)) {
      ov5640AfLastSingleActivitySeen = false;
      ov5640AfLastSingleFocusReached = false;
      ov5640AfLastFocusResult = 6;
      return false;
    }
  }

  uint32_t commandStarted = millis();
  ov5640AfLastFocusRequestMs = commandStarted;
  ov5640AfFocusStartedMs = 0;
  ov5640AfFocusCompletedMs = 0;
  ov5640AfLastFocusDurationMs = 0;
  ov5640AfFocusCommandActive = true;
  ov5640AfFocusActivitySeen = false;
  ov5640AfLastSingleActivitySeen = false;
  ov5640AfLastSingleFocusReached = false;
  ov5640AfLastFocusResult = 7;

  uint8_t rc = ov5640Af.singleFocusMode();
  ov5640AfLastError = rc;
  ov5640AfLastFwStatus = ov5640Af.getFWStatus();
  ov5640AfLastCommandMs = millis();
  updateOv5640AfLiveStatus(ov5640AfLastFwStatus, false);

  if (rc != 0) {
    ov5640AfFocusCommandActive = false;
    ov5640AfLastSingleActivitySeen = false;
    ov5640AfLastSingleFocusReached = false;
    ov5640AfLastFocusResult = 1;
    deviceMonitorLogf("camera", "OV5640 single AF command failed: rc=%u (%s), fw_status=0x%02x (%s)",
                      (unsigned int)rc,
                      ov5640AfErrorName(rc).c_str(),
                      (unsigned int)ov5640AfLastFwStatus,
                      ov5640AfStatusName(ov5640AfLastFwStatus).c_str());
    return false;
  }

  uint32_t waitMs = ov5640AfRequestedWaitMs();
  uint8_t focusResult = waitOv5640AfFocusStatus(waitMs);

  deviceMonitorLogf("camera", "OV5640 single AF result: result=%u (%s), activity_seen=%u, focused=%u, current_state=%s, fw_status=0x%02x (%s), wait_ms=%lu",
                    (unsigned int)focusResult,
                    ov5640AfFocusResultName(focusResult).c_str(),
                    ov5640AfLastSingleActivitySeen ? 1U : 0U,
                    ov5640AfLastSingleFocusReached ? 1U : 0U,
                    ov5640AfLiveStateName(ov5640AfLastFwStatus).c_str(),
                    (unsigned int)ov5640AfLastFwStatus,
                    ov5640AfStatusName(ov5640AfLastFwStatus).c_str(),
                    (unsigned long)waitMs);
  return true;
}

bool applyOv5640AfModeValue(String rawMode, bool forceEnsureCamera) {
  String mode = compactConfigValue(rawMode);

  if (mode.length() == 0 || mode == "status" || mode == "state") {
    return true;
  }

  if (mode == "0" || mode == "false" || mode == "off" ||
      mode == "disable" || mode == "disabled" || mode == "no") {
    ov5640AfRuntimeEnabled = false;
    ov5640AfContinuousActive = false;
    deviceMonitorLog("camera", "OV5640 AF runtime disabled");
    return true;
  }

  if (mode == "single" || mode == "oneshot" || mode == "one" ||
      mode == "trigger" || mode == "snap") {
    runOv5640SingleAutofocus(forceEnsureCamera);
    return true;
  }

  if (mode == "init" || mode == "reinit" || mode == "restart" ||
      mode == "firmware") {
    ov5640AfRuntimeEnabled = true;

    if (cameraDriverInitialized || (forceEnsureCamera && ensureCameraReady())) {
      initOv5640Autofocus(true);
    }

    return true;
  }

  if (mode == "1" || mode == "true" || mode == "on" ||
      mode == "enable" || mode == "enabled" || mode == "yes" ||
      mode == "auto" || mode == "af" || mode == "continuous" ||
      mode == "continue" || mode == "cont") {
    ov5640AfRuntimeEnabled = true;

    if (cameraDriverInitialized || (forceEnsureCamera && ensureCameraReady())) {
      if (!ov5640AfFirmwareReady || !ov5640AfContinuousActive ||
          (VISIONCAM_OV5640_AF_AUTO_START == 0)) {
        initOv5640Autofocus(true);
      } else {
        initOv5640Autofocus(false);
      }
    }

    return true;
  }

  return false;
}

bool applyOv5640AfRequestArgs() {
  bool consumed = false;

  if (server.hasArg("ov5640_af")) {
    consumed = applyOv5640AfModeValue(server.arg("ov5640_af"), false) || consumed;
  }

  if (server.hasArg("autofocus")) {
    consumed = applyOv5640AfModeValue(server.arg("autofocus"), false) || consumed;
  }

  if (server.hasArg("af")) {
    consumed = applyOv5640AfModeValue(server.arg("af"), false) || consumed;
  }

  if (server.hasArg("af_mode")) {
    consumed = applyOv5640AfModeValue(server.arg("af_mode"), false) || consumed;
  }

  if (server.hasArg("focus_mode")) {
    consumed = applyOv5640AfModeValue(server.arg("focus_mode"), false) || consumed;
  }

  if (server.hasArg("af_init") && parseBoolLike(server.arg("af_init"), true)) {
    ov5640AfRuntimeEnabled = true;

    if (ensureCameraReady()) {
      initOv5640Autofocus(true);
    }

    consumed = true;
  }

  return consumed;
}

String ov5640AfJson() {
  /* VISIONCAM_OV5640_AF_LIVE_STATUS_JSON_POLL_V1 */
  pollOv5640AfLiveStatus(true);

  String json = "{";
  json.reserve(384);
  json += "\"compiled\":true";
  json += ",\"default_enabled\":";
  json += ((VISIONCAM_OV5640_AF_ENABLE != 0) ? "true" : "false");
  json += ",\"runtime_enabled\":";
  json += ov5640AfRuntimeEnabled ? "true" : "false";
  json += ",\"auto_start\":";
  json += ((VISIONCAM_OV5640_AF_AUTO_START != 0) ? "true" : "false");
  json += ",\"sensor_present\":";
  json += ov5640AfSensorPresent ? "true" : "false";
  json += ",\"firmware_ready\":";
  json += ov5640AfFirmwareReady ? "true" : "false";
  json += ",\"continuous\":";
  json += ov5640AfContinuousActive ? "true" : "false";


  /* VISIONCAM_OV5640_AF_LIVE_STATUS_JSON_FIELDS_V2 */
  json += ",\"current_focus_state\":\"";
  json += jsonEscape(ov5640AfLiveStateName(ov5640AfLastFwStatus));
  json += "\",\"current_is_focusing\":";
  json += (ov5640AfIsFocusingNow ? "true" : "false");
  json += ",\"current_focused\":";
  json += (ov5640AfFocusedNow ? "true" : "false");
  json += ",\"is_focusing\":";
  json += (ov5640AfIsFocusingNow ? "true" : "false");
  json += ",\"focused\":";
  json += (ov5640AfFocusedNow ? "true" : "false");
  json += ",\"focus_command_active\":";
  json += (ov5640AfFocusCommandActive ? "true" : "false");
  json += ",\"continuous_activity_seen\":";
  json += (ov5640AfFocusActivitySeen ? "true" : "false");
  json += ",\"last_single_activity_seen\":";
  json += (ov5640AfLastSingleActivitySeen ? "true" : "false");
  json += ",\"last_single_focus_reached\":";
  json += (ov5640AfLastSingleFocusReached ? "true" : "false");
  json += ",\"last_focus_result_valid\":";
  json += (ov5640AfLastFocusResult != 0 ? "true" : "false");
  json += ",\"last_focus_result_code\":";
  json += (unsigned int)ov5640AfLastFocusResult;
  json += ",\"last_focus_result\":\"";
  json += jsonEscape(ov5640AfFocusResultName(ov5640AfLastFocusResult));
  json += "\",\"last_focus_request_ms\":";
  json += (unsigned long)ov5640AfLastFocusRequestMs;
  json += ",\"last_focus_state_change_ms\":";
  json += (unsigned long)ov5640AfLastFocusStateChangeMs;
  json += ",\"last_focus_duration_ms\":";
  json += (unsigned long)ov5640AfLastFocusDurationMs;
  json += ",\"live_status_semantics\":\"current_* fields are instantaneous; last_single_* fields belong only to the last /focus?mode=single request\"";
  json += ",\"status_scope\":\"ov5640_fw_status_register_not_optical_verification\"";
  json += ",\"optical_verified\":false";
  json += ",\"fw_status\":";
  json += (unsigned int)ov5640AfLastFwStatus;
  json += ",\"fw_status_hex\":\"0x";
  if (ov5640AfLastFwStatus < 0x10) json += "0";
  json += String(ov5640AfLastFwStatus, HEX);
  json += "\",\"fw_status_name\":\"";
  json += jsonEscape(ov5640AfStatusName(ov5640AfLastFwStatus));
  json += "\",\"last_error\":";
  json += (unsigned int)ov5640AfLastError;
  json += ",\"last_error_name\":\"";
  json += jsonEscape(ov5640AfErrorName(ov5640AfLastError));
  json += "\",\"last_init_ms\":";
  json += (unsigned long)ov5640AfLastInitMs;
  json += ",\"last_command_ms\":";
  json += (unsigned long)ov5640AfLastCommandMs;
  json += "}";
  return json;
}

void handleFocus() {
  markActivity();

  if (server.hasArg("enable")) {
    applyOv5640AfModeValue(server.arg("enable"), true);
  }

  if (server.hasArg("ov5640_af")) {
    applyOv5640AfModeValue(server.arg("ov5640_af"), true);
  }

  if (server.hasArg("autofocus")) {
    applyOv5640AfModeValue(server.arg("autofocus"), true);
  }

  if (server.hasArg("af")) {
    applyOv5640AfModeValue(server.arg("af"), true);
  }

  if (server.hasArg("mode")) {
    applyOv5640AfModeValue(server.arg("mode"), true);
  }

  if (server.hasArg("af_mode")) {
    applyOv5640AfModeValue(server.arg("af_mode"), true);
  }

  if (server.hasArg("focus_mode")) {
    applyOv5640AfModeValue(server.arg("focus_mode"), true);
  }

  if (server.hasArg("init") && parseBoolLike(server.arg("init"), true)) {
    ov5640AfRuntimeEnabled = true;

    if (ensureCameraReady()) {
      initOv5640Autofocus(true);
    }
  }

  if (server.hasArg("single") && parseBoolLike(server.arg("single"), true)) {
    runOv5640SingleAutofocus(true);
  }

  sendJson(statusJson());
}


/* VISION_AUDIO_TOUCH_PAD_TRIGGER_FUNCTIONS_V2
 * Touch-pad trigger helpers. The existing gesture recognizer sees an active-low
 * virtual button: LOW = pressed/touched, HIGH = released.
 */
bool triggerButtonModeEnabled() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  return true;
#else
  return false;
#endif
}

bool triggerTouchModeEnabled() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  return true;
#else
  return false;
#endif
}

String triggerModeName() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON
  return "button";
#elif VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH
  return "touch";
#elif VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  return "both";
#else
  return "unknown";
#endif
}

String touchDirectionName() {
#if TOUCH_PAD_DIRECTION == 1
  return "lower";
#elif TOUCH_PAD_DIRECTION == 2
  return "higher";
#else
  return "auto";
#endif
}

uint32_t absDiffU32(uint32_t a, uint32_t b) {
  return a >= b ? (a - b) : (b - a);
}

const int8_t *buttonTriggerPins() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON
  return BUTTON_TRIGGER_PINS_BUTTON_ONLY;
#elif VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  return BUTTON_TRIGGER_PINS_BOTH;
#else
  return nullptr;
#endif
}

uint8_t buttonTriggerPinCount() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON
  return VISIONCAM_PIN_COUNT(BUTTON_TRIGGER_PINS_BUTTON_ONLY);
#elif VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  return VISIONCAM_PIN_COUNT(BUTTON_TRIGGER_PINS_BOTH);
#else
  return 0;
#endif
}

const int8_t *touchTriggerPins() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH
  return TOUCH_TRIGGER_PINS_TOUCH_ONLY;
#elif VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  return TOUCH_TRIGGER_PINS_BOTH;
#else
  return nullptr;
#endif
}

uint8_t touchTriggerPinCount() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH
  return VISIONCAM_PIN_COUNT(TOUCH_TRIGGER_PINS_TOUCH_ONLY);
#elif VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  return VISIONCAM_PIN_COUNT(TOUCH_TRIGGER_PINS_BOTH);
#else
  return 0;
#endif
}

uint8_t touchTriggerPinCapacityCount() {
  uint8_t count = touchTriggerPinCount();
  return count > TOUCH_PAD_MAX_SCAN_PINS ? TOUCH_PAD_MAX_SCAN_PINS : count;
}

int8_t buttonPinAt(uint8_t index) {
  const int8_t *pins = buttonTriggerPins();
  uint8_t count = buttonTriggerPinCount();

  if (pins == nullptr || index >= count) {
    return VISIONCAM_NO_PIN;
  }

  return pins[index];
}

int8_t touchPinAt(uint8_t index) {
  const int8_t *pins = touchTriggerPins();
  uint8_t count = touchTriggerPinCapacityCount();

  if (pins == nullptr || index >= count) {
    return VISIONCAM_NO_PIN;
  }

  return pins[index];
}

int8_t defaultButtonTriggerPin() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  int8_t pin = buttonPinAt(0);
  return pin >= 0 ? pin : BUTTON_PIN;
#else
  return VISIONCAM_NO_PIN;
#endif
}

int8_t defaultTouchTriggerPin() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  int8_t pin = touchPinAt(0);
  return pin >= 0 ? pin : TOUCH_PAD_PIN;
#else
  return VISIONCAM_NO_PIN;
#endif
}

bool triggerPinInList(int8_t pin, const int8_t *pins, uint8_t count) {
  if (pin < 0 || pins == nullptr) {
    return false;
  }

  for (uint8_t i = 0; i < count; i++) {
    if (pins[i] == pin) {
      return true;
    }
  }

  return false;
}

bool triggerPinPoolsConflict() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  const int8_t *buttons = buttonTriggerPins();
  uint8_t buttonCount = buttonTriggerPinCount();
  int8_t selectedTouchPin = defaultTouchTriggerPin();

  if (buttons == nullptr || selectedTouchPin < 0) {
    return false;
  }

  /*
   * The BOTH-mode touch scan intentionally includes extra fallback/diagnostic
   * touch GPIOs. Report a real conflict only when the configured primary
   * TOUCH_PAD_PIN/default touch pin is also in the button pool.
   */
  return triggerPinInList(selectedTouchPin, buttons, buttonCount);
#endif

  return false;
}

String pinListJson(const int8_t *pins, uint8_t count) {
  String json = "[";

  for (uint8_t i = 0; i < count; i++) {
    if (i > 0) {
      json += ",";
    }

    json += (int)pins[i];
  }

  json += "]";
  return json;
}

String pinListCsv(const int8_t *pins, uint8_t count) {
  String csv = "";

  for (uint8_t i = 0; i < count; i++) {
    if (i > 0) {
      csv += ",";
    }

    csv += String((int)pins[i]);
  }

  return csv;
}

String buttonPinsJson() {
  return pinListJson(buttonTriggerPins(), buttonTriggerPinCount());
}

String touchPinsJson() {
  return pinListJson(touchTriggerPins(), touchTriggerPinCount());
}

String buttonPinsCsv() {
  return pinListCsv(buttonTriggerPins(), buttonTriggerPinCount());
}

String touchPinsCsv() {
  return pinListCsv(touchTriggerPins(), touchTriggerPinCount());
}


/* VISION_AUDIO_BATTERY_STATUS_V1
 * Battery helper functions and JSON endpoint payload.
 */
struct BatteryActivitySummary {
  uint32_t stateMs[BATTERY_POWER_STATE_COUNT];
  uint32_t totalMs;
  uint32_t averageCurrentMa;
  uint32_t instantaneousCurrentMa;
  uint32_t windowSeconds;
  uint32_t sampleSeconds;
};

struct BatteryPowerBucket {
  uint32_t bucketNumber;
  uint32_t stateMs[BATTERY_POWER_STATE_COUNT];
};

struct BatteryVoltageTrendSample {
  uint32_t timeMs;
  uint16_t voltageMv;
  int16_t percent;
};

struct BatteryVoltageTrendEstimate {
  bool available;
  const char *status;
  int estimatedMinutesToEmpty;
  int percentEstimatedMinutesToEmpty;
  int dropMvPerHour;
  int percentDropPerHour;
  uint32_t spanMs;
  uint32_t oldestVoltageMv;
  uint32_t newestVoltageMv;
  int oldestPercent;
  int newestPercent;
  uint16_t sampleCount;
};

BatteryPowerBucket batteryPowerBuckets[BATTERY_ACTIVITY_BUCKET_COUNT];
BatteryPowerState batteryCurrentPowerState = BATTERY_POWER_IDLE_MODERATE;
uint32_t batteryPowerStateStartedMs = 0;
bool batteryPowerTrackerReady = false;

BatteryVoltageTrendSample batteryVoltageTrendSamples[BATTERY_VOLTAGE_TREND_MAX_SAMPLES];
uint16_t batteryVoltageTrendNext = 0;
uint16_t batteryVoltageTrendCount = 0;
uint32_t batteryVoltageTrendLastSampleMs = 0;

const char *batteryPowerStateKey(BatteryPowerState state) {
  switch (state) {
    case BATTERY_POWER_IDLE_OFF:
      return "idle_off";
    case BATTERY_POWER_IDLE_MODERATE:
      return "idle_moderate";
    case BATTERY_POWER_IDLE_DEEP_AWAKE:
      return "idle_deep_awake";
    case BATTERY_POWER_HTTP:
      return "http";
    case BATTERY_POWER_CAPTURE:
      return "capture";
    case BATTERY_POWER_WIFI_TRANSFER:
      return "wifi_transfer";
    case BATTERY_POWER_STATE_COUNT:
    default:
      return "unknown";
  }
}

bool batteryPowerStateIsIdle(BatteryPowerState state) {
  return state == BATTERY_POWER_IDLE_OFF ||
         state == BATTERY_POWER_IDLE_MODERATE ||
         state == BATTERY_POWER_IDLE_DEEP_AWAKE;
}

BatteryPowerState batteryIdlePowerStateForCurrentSleepMode() {
  switch (sleepMode) {
    case SLEEP_OFF:
      return BATTERY_POWER_IDLE_OFF;
    case SLEEP_DEEP_IDLE:
      return BATTERY_POWER_IDLE_DEEP_AWAKE;
    case SLEEP_MODERATE:
    default:
      return BATTERY_POWER_IDLE_MODERATE;
  }
}

uint32_t batteryFallbackSleepCurrentMa() {
  switch (sleepMode) {
    case SLEEP_OFF:
      return (uint32_t)(BATTERY_IDLE_CURRENT_MA);
    case SLEEP_DEEP_IDLE:
      return (uint32_t)(BATTERY_DEEP_IDLE_AWAKE_CURRENT_MA);
    case SLEEP_MODERATE:
    default:
      return (uint32_t)(BATTERY_MODERATE_IDLE_CURRENT_MA);
  }
}

uint32_t batteryCurrentForPowerState(BatteryPowerState state) {
  switch (state) {
    case BATTERY_POWER_IDLE_OFF:
      return (uint32_t)(BATTERY_IDLE_CURRENT_MA);
    case BATTERY_POWER_IDLE_MODERATE:
      return (uint32_t)(BATTERY_MODERATE_IDLE_CURRENT_MA);
    case BATTERY_POWER_IDLE_DEEP_AWAKE:
      return (uint32_t)(BATTERY_DEEP_IDLE_AWAKE_CURRENT_MA);
    case BATTERY_POWER_HTTP:
      return (uint32_t)(BATTERY_HTTP_CURRENT_MA);
    case BATTERY_POWER_CAPTURE:
      return (uint32_t)(BATTERY_CAPTURE_CURRENT_MA);
    case BATTERY_POWER_WIFI_TRANSFER:
      return (uint32_t)(BATTERY_WIFI_TRANSFER_CURRENT_MA);
    case BATTERY_POWER_STATE_COUNT:
    default:
      return (uint32_t)(BATTERY_ACTIVE_CURRENT_MA);
  }
}

void batteryClearPowerBucket(uint16_t slot, uint32_t bucketNumber) {
  if (slot >= BATTERY_ACTIVITY_BUCKET_COUNT) {
    return;
  }

  batteryPowerBuckets[slot].bucketNumber = bucketNumber;

  for (uint8_t state = 0; state < BATTERY_POWER_STATE_COUNT; state++) {
    batteryPowerBuckets[slot].stateMs[state] = 0;
  }
}

void batteryPowerTrackerBegin() {
  for (uint16_t i = 0; i < BATTERY_ACTIVITY_BUCKET_COUNT; i++) {
    batteryClearPowerBucket(i, 0xFFFFFFFFUL);
  }

  batteryCurrentPowerState = batteryIdlePowerStateForCurrentSleepMode();
  batteryPowerStateStartedMs = millis();
  batteryPowerTrackerReady = true;
}

void batteryAccountPowerStateInterval(BatteryPowerState state, uint32_t startMs, uint32_t durationMs) {
  if (durationMs == 0 || state < 0 || state >= BATTERY_POWER_STATE_COUNT) {
    return;
  }

  uint32_t bucketMs = (uint32_t)BATTERY_ACTIVITY_BUCKET_SECONDS * 1000UL;

  if (bucketMs == 0) {
    return;
  }

  while (durationMs > 0) {
    uint32_t bucketNumber = startMs / bucketMs;
    uint16_t slot = (uint16_t)(bucketNumber % BATTERY_ACTIVITY_BUCKET_COUNT);

    if (batteryPowerBuckets[slot].bucketNumber != bucketNumber) {
      batteryClearPowerBucket(slot, bucketNumber);
    }

    uint32_t offsetInBucket = startMs % bucketMs;
    uint32_t segmentMs = bucketMs - offsetInBucket;

    if (segmentMs > durationMs) {
      segmentMs = durationMs;
    }

    batteryPowerBuckets[slot].stateMs[(uint8_t)state] += segmentMs;
    startMs += segmentMs;
    durationMs -= segmentMs;
  }
}

void batteryUpdatePowerAccounting() {
  if (!batteryPowerTrackerReady) {
    batteryPowerTrackerBegin();
    return;
  }

  uint32_t now = millis();
  uint32_t elapsedMs = now - batteryPowerStateStartedMs;

  if (elapsedMs > 0) {
    batteryAccountPowerStateInterval(batteryCurrentPowerState, batteryPowerStateStartedMs, elapsedMs);
    batteryPowerStateStartedMs = now;
  }
}

BatteryPowerState batteryBeginPowerState(BatteryPowerState newState) {
  if (!batteryPowerTrackerReady) {
    batteryPowerTrackerBegin();
  }

  batteryUpdatePowerAccounting();

  BatteryPowerState previousState = batteryCurrentPowerState;
  batteryCurrentPowerState = newState;
  batteryPowerStateStartedMs = millis();

  return previousState;
}

void batteryEndPowerState(BatteryPowerState previousState) {
  if (previousState < 0 || previousState >= BATTERY_POWER_STATE_COUNT) {
    previousState = batteryIdlePowerStateForCurrentSleepMode();
  }

  batteryUpdatePowerAccounting();
  batteryCurrentPowerState = previousState;
  batteryPowerStateStartedMs = millis();
}

void batterySwitchToIdlePowerState() {
  if (!batteryPowerTrackerReady) {
    batteryPowerTrackerBegin();
    return;
  }

  if (batteryPowerStateIsIdle(batteryCurrentPowerState)) {
    batteryUpdatePowerAccounting();
    batteryCurrentPowerState = batteryIdlePowerStateForCurrentSleepMode();
    batteryPowerStateStartedMs = millis();
  }
}

BatteryActivitySummary batteryReadActivitySummary() {
  BatteryActivitySummary summary = {};
  summary.windowSeconds = (uint32_t)BATTERY_ACTIVITY_WINDOW_SECONDS;
  summary.instantaneousCurrentMa = batteryCurrentForPowerState(batteryCurrentPowerState);

  batteryUpdatePowerAccounting();

  uint32_t bucketMs = (uint32_t)BATTERY_ACTIVITY_BUCKET_SECONDS * 1000UL;

  if (bucketMs == 0) {
    summary.averageCurrentMa = summary.instantaneousCurrentMa;
    return summary;
  }

  uint32_t nowBucket = millis() / bucketMs;
  uint64_t weightedMaMs = 0;

  for (uint16_t slot = 0; slot < BATTERY_ACTIVITY_BUCKET_COUNT; slot++) {
    uint32_t bucketNumber = batteryPowerBuckets[slot].bucketNumber;

    if (nowBucket >= bucketNumber && (nowBucket - bucketNumber) < BATTERY_ACTIVITY_BUCKET_COUNT) {
      for (uint8_t state = 0; state < BATTERY_POWER_STATE_COUNT; state++) {
        uint32_t stateMs = batteryPowerBuckets[slot].stateMs[state];
        summary.stateMs[state] += stateMs;
        summary.totalMs += stateMs;
        weightedMaMs += (uint64_t)stateMs * (uint64_t)batteryCurrentForPowerState((BatteryPowerState)state);
      }
    }
  }

  summary.sampleSeconds = (summary.totalMs + 500UL) / 1000UL;

  if (summary.totalMs > 0) {
    summary.averageCurrentMa = (uint32_t)((weightedMaMs + (summary.totalMs / 2)) / summary.totalMs);
  } else {
    summary.averageCurrentMa = summary.instantaneousCurrentMa;
  }

  if (summary.averageCurrentMa == 0) {
    summary.averageCurrentMa = batteryFallbackSleepCurrentMa();
  }

  return summary;
}

void batteryResetVoltageTrend() {
  batteryVoltageTrendNext = 0;
  batteryVoltageTrendCount = 0;
  batteryVoltageTrendLastSampleMs = 0;

  for (uint16_t i = 0; i < BATTERY_VOLTAGE_TREND_MAX_SAMPLES; i++) {
    batteryVoltageTrendSamples[i].timeMs = 0;
    batteryVoltageTrendSamples[i].voltageMv = 0;
    batteryVoltageTrendSamples[i].percent = -1;
  }
}

void batteryAddVoltageTrendSample(uint32_t voltageMv, int percent, bool chargingKnown, bool charging) {
  if (chargingKnown && charging) {
    /*
     * A charging curve is not a discharge trend. Reset so the next unplugged
     * samples start a clean slope estimate.
     */
    batteryResetVoltageTrend();
    return;
  }

  if (voltageMv < BATTERY_PRESENT_MIN_MV) {
    return;
  }

  uint32_t now = millis();

  if (batteryVoltageTrendCount > 0 &&
      (now - batteryVoltageTrendLastSampleMs) < (uint32_t)BATTERY_VOLTAGE_TREND_SAMPLE_INTERVAL_MS) {
    return;
  }

  uint32_t storedMv = voltageMv;

  if (storedMv > 65535UL) {
    storedMv = 65535UL;
  }

  int storedPercent = percent;

  if (storedPercent < -1) {
    storedPercent = -1;
  } else if (storedPercent > 100) {
    storedPercent = 100;
  }

  batteryVoltageTrendSamples[batteryVoltageTrendNext].timeMs = now;
  batteryVoltageTrendSamples[batteryVoltageTrendNext].voltageMv = (uint16_t)storedMv;
  batteryVoltageTrendSamples[batteryVoltageTrendNext].percent = (int16_t)storedPercent;

  batteryVoltageTrendNext = (uint16_t)((batteryVoltageTrendNext + 1) % BATTERY_VOLTAGE_TREND_MAX_SAMPLES);

  if (batteryVoltageTrendCount < BATTERY_VOLTAGE_TREND_MAX_SAMPLES) {
    batteryVoltageTrendCount++;
  }

  batteryVoltageTrendLastSampleMs = now;
}

uint16_t batteryVoltageTrendOldestIndex() {
  if (batteryVoltageTrendCount == 0) {
    return 0;
  }

  if (batteryVoltageTrendCount < BATTERY_VOLTAGE_TREND_MAX_SAMPLES) {
    return 0;
  }

  return batteryVoltageTrendNext;
}

uint16_t batteryVoltageTrendNewestIndex() {
  if (batteryVoltageTrendCount == 0) {
    return 0;
  }

  if (batteryVoltageTrendNext == 0) {
    return (uint16_t)(BATTERY_VOLTAGE_TREND_MAX_SAMPLES - 1);
  }

  return (uint16_t)(batteryVoltageTrendNext - 1);
}

BatteryVoltageTrendEstimate batteryComputeVoltageTrend(bool chargingKnown, bool charging) {
  BatteryVoltageTrendEstimate estimate = {};
  estimate.available = false;
  estimate.status = "insufficient_data";
  estimate.estimatedMinutesToEmpty = -1;
  estimate.percentEstimatedMinutesToEmpty = -1;
  estimate.dropMvPerHour = -1;
  estimate.percentDropPerHour = -1;
  estimate.spanMs = 0;
  estimate.oldestVoltageMv = 0;
  estimate.newestVoltageMv = 0;
  estimate.oldestPercent = -1;
  estimate.newestPercent = -1;
  estimate.sampleCount = batteryVoltageTrendCount;

  if (chargingKnown && charging) {
    estimate.status = "charging";
    return estimate;
  }

  if (batteryVoltageTrendCount < 2) {
    return estimate;
  }

  const BatteryVoltageTrendSample &oldest = batteryVoltageTrendSamples[batteryVoltageTrendOldestIndex()];
  const BatteryVoltageTrendSample &newest = batteryVoltageTrendSamples[batteryVoltageTrendNewestIndex()];

  estimate.oldestVoltageMv = oldest.voltageMv;
  estimate.newestVoltageMv = newest.voltageMv;
  estimate.oldestPercent = oldest.percent;
  estimate.newestPercent = newest.percent;
  estimate.spanMs = newest.timeMs - oldest.timeMs;

  if (estimate.spanMs < (uint32_t)BATTERY_VOLTAGE_TREND_MIN_SPAN_MS) {
    estimate.status = "insufficient_span";
    return estimate;
  }

  int32_t dropMv = (int32_t)oldest.voltageMv - (int32_t)newest.voltageMv;

  if (dropMv < (int32_t)BATTERY_VOLTAGE_TREND_MIN_DROP_MV) {
    estimate.status = (dropMv <= 0) ? "flat_or_charging" : "too_flat";
    return estimate;
  }

  estimate.dropMvPerHour = (int)((uint64_t)dropMv * 3600000ULL / (uint64_t)estimate.spanMs);

  if (newest.voltageMv <= BATTERY_VOLTAGE_TREND_EMPTY_MV) {
    estimate.estimatedMinutesToEmpty = 0;
  } else {
    uint32_t mvRemaining = newest.voltageMv - (uint32_t)BATTERY_VOLTAGE_TREND_EMPTY_MV;
    uint64_t minutes =
        ((uint64_t)mvRemaining * (uint64_t)estimate.spanMs) / ((uint64_t)dropMv * 60000ULL);

    if (minutes > 1000000ULL) {
      minutes = 1000000ULL;
    }

    estimate.estimatedMinutesToEmpty = (int)minutes;
  }

  if (oldest.percent >= 0 && newest.percent >= 0) {
    int32_t percentDrop = (int32_t)oldest.percent - (int32_t)newest.percent;

    if (percentDrop > 0 && newest.percent > 0) {
      estimate.percentDropPerHour =
          (int)((uint64_t)percentDrop * 3600000ULL / (uint64_t)estimate.spanMs);
      estimate.percentEstimatedMinutesToEmpty =
          (int)(((uint64_t)newest.percent * (uint64_t)estimate.spanMs) /
                ((uint64_t)percentDrop * 60000ULL));
    }
  }

  estimate.available = true;
  estimate.status = "discharging";
  return estimate;
}

struct BatteryStatus {
  bool configured;
  bool available;
  bool pinConflict;
  bool chargingKnown;
  bool charging;
  const char *reason;
  const char *level;
  int pin;
  uint32_t adcMilliVolts;
  uint32_t voltageMilliVolts;
  int percent;
  int remainingMah;
  int estimatedMinutesToEmpty;
  int estimatedMinutesToFull;
  int estimatedMinutesToEmptyCombined;
  uint32_t dischargeCurrentMa;
  uint32_t fallbackCurrentMa;
  uint32_t capacityMah;
  const char *currentEstimateMethod;
  BatteryActivitySummary activitySummary;
  BatteryVoltageTrendEstimate voltageTrend;
};

bool batteryAdcConfigured() {
#if BATTERY_ADC_PIN >= 0
  return true;
#else
  return false;
#endif
}

int batteryAdcPinNumber() {
#if BATTERY_ADC_PIN >= 0
  return (int)BATTERY_ADC_PIN;
#else
  return (int)VISIONCAM_NO_PIN;
#endif
}

bool batteryAdcPinConflictsWithPrimaryTrigger() {
#if BATTERY_ADC_PIN >= 0
  int pin = batteryAdcPinNumber();

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  if (pin == (int)defaultButtonTriggerPin()) {
    return true;
  }
#endif

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  if (pin == (int)defaultTouchTriggerPin()) {
    return true;
  }
#endif

  return false;
#else
  return false;
#endif
}

bool pinReservedForBatteryAdc(int8_t pin) {
#if BATTERY_ADC_PIN >= 0
  /*
   * Hardcoded fallback trigger pools include some GPIOs that a user may prefer
   * for ADC. Reserve BATTERY_ADC_PIN unless it is the primary configured button
   * or touch pin; in that primary-conflict case the battery monitor is disabled
   * and the trigger keeps working.
   */
  return pin >= 0 &&
         (int)pin == batteryAdcPinNumber() &&
         !batteryAdcPinConflictsWithPrimaryTrigger();
#else
  (void)pin;
  return false;
#endif
}

void setupBatteryStatus() {
  batteryPowerTrackerBegin();
  batteryResetVoltageTrend();

#if BATTERY_ADC_PIN >= 0
  if (batteryAdcPinConflictsWithPrimaryTrigger()) {
    Serial.printf("Battery monitor disabled: GPIO%d conflicts with primary trigger pin. Move BATTERY_ADC_PIN or the trigger pin.\n",
                  batteryAdcPinNumber());
    return;
  }

  pinMode((uint8_t)BATTERY_ADC_PIN, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation((uint8_t)BATTERY_ADC_PIN, BATTERY_ADC_ATTENUATION);

#if BATTERY_CHARGE_STATUS_PIN >= 0
#if BATTERY_CHARGE_STATUS_ACTIVE_LOW
  pinMode((uint8_t)BATTERY_CHARGE_STATUS_PIN, INPUT_PULLUP);
#else
  pinMode((uint8_t)BATTERY_CHARGE_STATUS_PIN, INPUT);
#endif
#endif

  Serial.printf("Battery monitor enabled: ADC GPIO%d, divider x%.3f, capacity=%lu mAh, rolling window=%lus/%lus.\n",
                batteryAdcPinNumber(),
                (double)BATTERY_DIVIDER_MULTIPLIER_MILLIS / 1000.0,
                (unsigned long)BATTERY_CAPACITY_MAH,
                (unsigned long)BATTERY_ACTIVITY_WINDOW_SECONDS,
                (unsigned long)BATTERY_ACTIVITY_BUCKET_SECONDS);
#else
  Serial.println("Battery monitor disabled. Set -DBATTERY_ADC_PIN=<free ADC GPIO> after wiring BAT+ through a divider.");
#endif
}

uint32_t readBatteryAdcMilliVolts() {
#if BATTERY_ADC_PIN >= 0
  if (batteryAdcPinConflictsWithPrimaryTrigger()) {
    return 0;
  }

  uint32_t sum = 0;
  uint8_t used = 0;

  for (uint8_t i = 0; i < BATTERY_ADC_SAMPLES; i++) {
    sum += (uint32_t)analogReadMilliVolts((uint8_t)BATTERY_ADC_PIN);
    used++;
    delayMicroseconds(BATTERY_ADC_SAMPLE_DELAY_US);
  }

  if (used == 0) {
    return 0;
  }

  return (sum + (used / 2)) / used;
#else
  return 0;
#endif
}

uint32_t batteryVoltageMilliVoltsFromAdc(uint32_t adcMilliVolts) {
  uint32_t scaled =
      (adcMilliVolts * (uint32_t)BATTERY_DIVIDER_MULTIPLIER_MILLIS + 500UL) / 1000UL;
  int32_t calibrated = (int32_t)scaled + (int32_t)BATTERY_CALIBRATION_OFFSET_MV;

  if (calibrated < 0) {
    return 0;
  }

  return (uint32_t)calibrated;
}

int batteryPercentLinear(uint32_t voltageMilliVolts) {
  if (voltageMilliVolts <= BATTERY_EMPTY_MV) {
    return 0;
  }

  if (voltageMilliVolts >= BATTERY_FULL_MV) {
    return 100;
  }

  uint32_t span = (uint32_t)(BATTERY_FULL_MV - BATTERY_EMPTY_MV);
  uint32_t position = voltageMilliVolts - BATTERY_EMPTY_MV;

  if (span == 0) {
    return 0;
  }

  return (int)((position * 100UL + (span / 2)) / span);
}

int batteryPercentFromVoltage(uint32_t voltageMilliVolts) {
  if (voltageMilliVolts <= BATTERY_EMPTY_MV) {
    return 0;
  }

  if (voltageMilliVolts >= BATTERY_FULL_MV) {
    return 100;
  }

#if BATTERY_USE_LIPO_SOC_TABLE
  /*
   * Approximate open-circuit 1S Li-ion/LiPo voltage curve. ESP32 camera loads
   * and boost converters can sag the voltage, so this should be treated as an
   * estimate, not a coulomb-counter/fuel-gauge reading.
   */
  static const uint16_t mvTable[] = {
      3300, 3600, 3700, 3750, 3790, 3830, 3870, 3920, 3970, 4030, 4110, 4200};
  static const uint8_t pctTable[] = {
      0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
  static const uint8_t tableCount = sizeof(mvTable) / sizeof(mvTable[0]);

  if (voltageMilliVolts <= mvTable[0]) {
    return pctTable[0];
  }

  if (voltageMilliVolts >= mvTable[tableCount - 1]) {
    return pctTable[tableCount - 1];
  }

  for (uint8_t i = 1; i < tableCount; i++) {
    if (voltageMilliVolts <= mvTable[i]) {
      uint16_t lowMv = mvTable[i - 1];
      uint16_t highMv = mvTable[i];
      uint8_t lowPct = pctTable[i - 1];
      uint8_t highPct = pctTable[i];

      if (highMv == lowMv) {
        return lowPct;
      }

      uint32_t numerator =
          (voltageMilliVolts - lowMv) * (uint32_t)(highPct - lowPct);
      return (int)(lowPct + (numerator + ((highMv - lowMv) / 2)) / (highMv - lowMv));
    }
  }

  return 100;
#else
  return batteryPercentLinear(voltageMilliVolts);
#endif
}

const char *batteryLevelName(uint32_t voltageMilliVolts, int percent) {
  if (voltageMilliVolts <= BATTERY_CRITICAL_MV || percent <= 5) {
    return "critical";
  }

  if (voltageMilliVolts <= BATTERY_LOW_MV || percent <= 15) {
    return "low";
  }

  if (percent >= 95) {
    return "full";
  }

  return "ok";
}

uint32_t batteryDischargeCurrentMa() {
  BatteryActivitySummary summary = batteryReadActivitySummary();
  return summary.averageCurrentMa;
}

String batteryDurationText(int minutes) {
  if (minutes < 0) {
    return "";
  }

  if (minutes < 60) {
    return String(minutes) + "m";
  }

  if (minutes < 24 * 60) {
    int hours = minutes / 60;
    int mins = minutes % 60;
    return String(hours) + "h " + String(mins) + "m";
  }

  int days = minutes / (24 * 60);
  int hours = (minutes % (24 * 60)) / 60;
  return String(days) + "d " + String(hours) + "h";
}

bool batteryChargeStatusConfigured() {
#if BATTERY_CHARGE_STATUS_PIN >= 0
  return true;
#else
  return false;
#endif
}

bool readBatteryChargingStatus() {
#if BATTERY_CHARGE_STATUS_PIN >= 0
  int level = digitalRead((uint8_t)BATTERY_CHARGE_STATUS_PIN);
#if BATTERY_CHARGE_STATUS_ACTIVE_LOW
  return level == LOW;
#else
  return level == HIGH;
#endif
#else
  return false;
#endif
}

BatteryStatus readBatteryStatus() {
  BatteryStatus status = {};
  status.configured = batteryAdcConfigured();
  status.available = false;
  status.pinConflict = false;
  status.chargingKnown = batteryChargeStatusConfigured();
  status.charging = false;
  status.reason = "not_configured";
  status.level = "unknown";
  status.pin = batteryAdcPinNumber();
  status.adcMilliVolts = 0;
  status.voltageMilliVolts = 0;
  status.percent = -1;
  status.remainingMah = -1;
  status.estimatedMinutesToEmpty = -1;
  status.estimatedMinutesToFull = -1;
  status.estimatedMinutesToEmptyCombined = -1;
  status.activitySummary = batteryReadActivitySummary();
  status.dischargeCurrentMa = status.activitySummary.averageCurrentMa;
  status.fallbackCurrentMa = batteryFallbackSleepCurrentMa();
  status.capacityMah = (uint32_t)BATTERY_CAPACITY_MAH;
  status.currentEstimateMethod =
      (status.activitySummary.totalMs > 0) ? "rolling_state_profile" : "instant_state_profile";
  status.voltageTrend = batteryComputeVoltageTrend(false, false);

  if (!status.configured) {
    return status;
  }

  status.pinConflict = batteryAdcPinConflictsWithPrimaryTrigger();

  if (status.pinConflict) {
    status.reason = "pin_conflict";
    return status;
  }

  status.adcMilliVolts = readBatteryAdcMilliVolts();
  status.voltageMilliVolts = batteryVoltageMilliVoltsFromAdc(status.adcMilliVolts);

  if (status.chargingKnown) {
    status.charging = readBatteryChargingStatus();
  }

  if (status.voltageMilliVolts < BATTERY_PRESENT_MIN_MV) {
    status.reason = "not_present_or_unwired";
    status.percent = 0;
    status.level = "unknown";
    status.voltageTrend = batteryComputeVoltageTrend(status.chargingKnown, status.charging);
    return status;
  }

  status.available = true;
  status.reason = "ok";
  status.percent = clampIntValue(batteryPercentFromVoltage(status.voltageMilliVolts), 0, 100);
  status.level = batteryLevelName(status.voltageMilliVolts, status.percent);

  batteryAddVoltageTrendSample(status.voltageMilliVolts,
                               status.percent,
                               status.chargingKnown,
                               status.charging);
  status.voltageTrend = batteryComputeVoltageTrend(status.chargingKnown, status.charging);

  if (status.capacityMah > 0) {
    status.remainingMah =
        (int)((status.capacityMah * (uint32_t)status.percent + 50UL) / 100UL);

    if (status.dischargeCurrentMa > 0) {
      status.estimatedMinutesToEmpty =
          (int)(((uint32_t)status.remainingMah * 60UL) / status.dischargeCurrentMa);
    }

    if (status.voltageTrend.available && status.voltageTrend.estimatedMinutesToEmpty >= 0) {
      if (status.estimatedMinutesToEmpty >= 0) {
        status.estimatedMinutesToEmptyCombined =
            min(status.estimatedMinutesToEmpty, status.voltageTrend.estimatedMinutesToEmpty);
      } else {
        status.estimatedMinutesToEmptyCombined = status.voltageTrend.estimatedMinutesToEmpty;
      }
    } else {
      status.estimatedMinutesToEmptyCombined = status.estimatedMinutesToEmpty;
    }

    if (status.chargingKnown && status.charging && BATTERY_CHARGE_CURRENT_MA > 0) {
      uint32_t missingMah =
          (status.capacityMah * (uint32_t)(100 - status.percent) + 50UL) / 100UL;
      status.estimatedMinutesToFull =
          (int)((missingMah * 60UL) / (uint32_t)BATTERY_CHARGE_CURRENT_MA);
    }
  }

  return status;
}

void appendJsonIntOrNull(String &json, int value) {
  if (value >= 0) {
    json += value;
  } else {
    json += "null";
  }
}

void appendJsonUIntOrNull(String &json, uint32_t value) {
  if (value > 0) {
    json += (unsigned long)value;
  } else {
    json += "null";
  }
}

void appendBatteryDurationField(String &json, int minutes) {
  if (minutes >= 0) {
    json += "\"";
    json += batteryDurationText(minutes);
    json += "\"";
  } else {
    json += "null";
  }
}

void appendBatteryActivityJson(String &json, const BatteryActivitySummary &summary) {
  json += "{";
  json += "\"window_seconds\":";
  json += (unsigned long)summary.windowSeconds;
  json += ",";
  json += "\"sample_seconds\":";
  json += (unsigned long)summary.sampleSeconds;
  json += ",";
  json += "\"total_ms\":";
  json += (unsigned long)summary.totalMs;
  json += ",";
  json += "\"average_current_ma\":";
  json += (unsigned long)summary.averageCurrentMa;
  json += ",";
  json += "\"instantaneous_current_ma\":";
  json += (unsigned long)summary.instantaneousCurrentMa;
  json += ",";
  json += "\"current_state\":\"";
  json += batteryPowerStateKey(batteryCurrentPowerState);
  json += "\",";
  json += "\"states_ms\":{";

  for (uint8_t state = 0; state < BATTERY_POWER_STATE_COUNT; state++) {
    if (state > 0) {
      json += ",";
    }

    json += "\"";
    json += batteryPowerStateKey((BatteryPowerState)state);
    json += "\":";
    json += (unsigned long)summary.stateMs[state];
  }

  json += "},";
  json += "\"configured_currents_ma\":{";

  for (uint8_t state = 0; state < BATTERY_POWER_STATE_COUNT; state++) {
    if (state > 0) {
      json += ",";
    }

    json += "\"";
    json += batteryPowerStateKey((BatteryPowerState)state);
    json += "\":";
    json += (unsigned long)batteryCurrentForPowerState((BatteryPowerState)state);
  }

  json += "}";
  json += "}";
}

void appendBatteryVoltageTrendJson(String &json, const BatteryVoltageTrendEstimate &trend) {
  json += "{";
  json += "\"available\":";
  json += (trend.available ? "true" : "false");
  json += ",";
  json += "\"status\":\"";
  json += trend.status;
  json += "\",";
  json += "\"sample_count\":";
  json += (unsigned int)trend.sampleCount;
  json += ",";
  json += "\"sample_interval_ms\":";
  json += (unsigned long)BATTERY_VOLTAGE_TREND_SAMPLE_INTERVAL_MS;
  json += ",";
  json += "\"min_span_ms\":";
  json += (unsigned long)BATTERY_VOLTAGE_TREND_MIN_SPAN_MS;
  json += ",";
  json += "\"span_ms\":";
  json += (unsigned long)trend.spanMs;
  json += ",";
  json += "\"span_minutes\":";
  json += (unsigned long)((trend.spanMs + 30000UL) / 60000UL);
  json += ",";
  json += "\"oldest_mv\":";
  appendJsonUIntOrNull(json, trend.oldestVoltageMv);
  json += ",";
  json += "\"newest_mv\":";
  appendJsonUIntOrNull(json, trend.newestVoltageMv);
  json += ",";
  json += "\"oldest_percent\":";
  appendJsonIntOrNull(json, trend.oldestPercent);
  json += ",";
  json += "\"newest_percent\":";
  appendJsonIntOrNull(json, trend.newestPercent);
  json += ",";
  json += "\"drop_mv_per_hour\":";
  appendJsonIntOrNull(json, trend.dropMvPerHour);
  json += ",";
  json += "\"percent_drop_per_hour\":";
  appendJsonIntOrNull(json, trend.percentDropPerHour);
  json += ",";
  json += "\"empty_mv\":";
  json += (unsigned long)BATTERY_VOLTAGE_TREND_EMPTY_MV;
  json += ",";
  json += "\"estimated_minutes_to_empty\":";
  appendJsonIntOrNull(json, trend.estimatedMinutesToEmpty);
  json += ",";
  json += "\"estimated_time_to_empty\":";
  appendBatteryDurationField(json, trend.estimatedMinutesToEmpty);
  json += ",";
  json += "\"percent_estimated_minutes_to_empty\":";
  appendJsonIntOrNull(json, trend.percentEstimatedMinutesToEmpty);
  json += ",";
  json += "\"percent_estimated_time_to_empty\":";
  appendBatteryDurationField(json, trend.percentEstimatedMinutesToEmpty);
  json += ",";
  json += "\"note\":\"linear voltage slope; most useful after several unplugged minutes and less reliable on the flat LiPo plateau\"";
  json += "}";
}

String batteryStatusJson() {
  BatteryStatus status = readBatteryStatus();

  String json = "{";
  json += "\"configured\":";
  json += (status.configured ? "true" : "false");
  json += ",";
  json += "\"available\":";
  json += (status.available ? "true" : "false");
  json += ",";
  json += "\"reason\":\"";
  json += status.reason;
  json += "\",";
  json += "\"level\":\"";
  json += status.level;
  json += "\",";
  json += "\"pin\":";
  json += status.pin;
  json += ",";
  json += "\"pin_conflict\":";
  json += (status.pinConflict ? "true" : "false");
  json += ",";
  json += "\"adc_mv\":";
  appendJsonUIntOrNull(json, status.adcMilliVolts);
  json += ",";
  json += "\"voltage_mv\":";
  appendJsonUIntOrNull(json, status.voltageMilliVolts);
  json += ",";
  json += "\"voltage_v\":";

  if (status.voltageMilliVolts > 0) {
    json += String(((float)status.voltageMilliVolts) / 1000.0f, 3);
  } else {
    json += "null";
  }

  json += ",";
  json += "\"percent\":";
  appendJsonIntOrNull(json, status.percent);
  json += ",";
  json += "\"is_low\":";
  json += ((String(status.level) == "low" || String(status.level) == "critical") ? "true" : "false");
  json += ",";
  json += "\"is_critical\":";
  json += ((String(status.level) == "critical") ? "true" : "false");
  json += ",";
  json += "\"charging_known\":";
  json += (status.chargingKnown ? "true" : "false");
  json += ",";
  json += "\"charging\":";

  if (status.chargingKnown) {
    json += (status.charging ? "true" : "false");
  } else {
    json += "null";
  }

  json += ",";
  json += "\"capacity_mah\":";
  json += (unsigned long)status.capacityMah;
  json += ",";
  json += "\"remaining_mah\":";
  appendJsonIntOrNull(json, status.remainingMah);
  json += ",";
  json += "\"current_estimate_method\":\"";
  json += status.currentEstimateMethod;
  json += "\",";
  json += "\"discharge_current_ma\":";
  json += (unsigned long)status.dischargeCurrentMa;
  json += ",";
  json += "\"fallback_sleep_current_ma\":";
  json += (unsigned long)status.fallbackCurrentMa;
  json += ",";
  json += "\"activity\":";
  appendBatteryActivityJson(json, status.activitySummary);
  json += ",";
  json += "\"estimated_minutes_to_empty\":";
  appendJsonIntOrNull(json, status.estimatedMinutesToEmpty);
  json += ",";
  json += "\"estimated_time_to_empty\":";
  appendBatteryDurationField(json, status.estimatedMinutesToEmpty);
  json += ",";
  json += "\"estimated_minutes_to_empty_by_state\":";
  appendJsonIntOrNull(json, status.estimatedMinutesToEmpty);
  json += ",";
  json += "\"estimated_time_to_empty_by_state\":";
  appendBatteryDurationField(json, status.estimatedMinutesToEmpty);
  json += ",";
  json += "\"voltage_trend\":";
  appendBatteryVoltageTrendJson(json, status.voltageTrend);
  json += ",";
  json += "\"estimated_minutes_to_empty_combined\":";
  appendJsonIntOrNull(json, status.estimatedMinutesToEmptyCombined);
  json += ",";
  json += "\"estimated_time_to_empty_combined\":";
  appendBatteryDurationField(json, status.estimatedMinutesToEmptyCombined);
  json += ",";
  json += "\"charge_current_ma\":";
  json += (unsigned long)BATTERY_CHARGE_CURRENT_MA;
  json += ",";
  json += "\"estimated_minutes_to_full\":";
  appendJsonIntOrNull(json, status.estimatedMinutesToFull);
  json += ",";
  json += "\"estimated_time_to_full\":";
  appendBatteryDurationField(json, status.estimatedMinutesToFull);
  json += ",";
  json += "\"divider_multiplier\":";
  json += String(((float)BATTERY_DIVIDER_MULTIPLIER_MILLIS) / 1000.0f, 3);
  json += ",";
  json += "\"sleep_mode\":\"";
  json += sleepModeName();
  json += "\",";
  json += "\"note\":\"state-current runtime estimate plus voltage trend; still calibrate divider/current/capacity for accuracy\"";
  json += "}";
  return json;
}

void setupButtonTriggerPins() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  const int8_t *pins = buttonTriggerPins();
  uint8_t count = buttonTriggerPinCount();

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  const int8_t *touchPins = touchTriggerPins();
  uint8_t touchCount = touchTriggerPinCount();
#endif

  for (uint8_t i = 0; i < count; i++) {
    if (pins[i] < 0) {
      continue;
    }

    if (pinReservedForBatteryAdc(pins[i])) {
      continue;
    }

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
    /*
     * Only the configured primary BUTTON_PIN must be forced to INPUT_PULLUP.
     * Extra fallback button pins that are also valid touch pins are left for
     * setupTouchTriggerPins() so they do not kill capacitive readings.
     */
    if (pins[i] != BUTTON_PIN && triggerPinInList(pins[i], touchPins, touchCount)) {
      continue;
    }
#endif

    pinMode((uint8_t)pins[i], INPUT_PULLUP);
  }
#endif
}

void setupTouchTriggerPins() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  const int8_t *pins = touchTriggerPins();
  uint8_t count = touchTriggerPinCount();

  for (uint8_t i = 0; i < count; i++) {
    if (pins[i] < 0) {
      continue;
    }

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
    if (pins[i] == BUTTON_PIN) {
      /*
       * True shared-pin case: preserve the primary button pull-up. Separate
       * GPIOs are recommended if you need both interfaces at the same time.
       */
      continue;
    }
#endif

    pinMode((uint8_t)pins[i], INPUT);
  }
#endif
}


uint32_t readTouchPadOnceForPin(int8_t gpio) {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED
  if (gpio < 0) {
    return 0;
  }

  return (uint32_t)touchRead((uint8_t)gpio);
#else
  return 0;
#endif
#else
  (void)gpio;
  return 0;
#endif
}

uint32_t readTouchPadOnce() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  int8_t gpio = touchPadActiveGpio >= 0 ? touchPadActiveGpio : defaultTouchTriggerPin();
  return readTouchPadOnceForPin(gpio);
#else
  return 0;
#endif
}

void clearTouchPadSlot(uint8_t slot) {
  if (slot >= TOUCH_PAD_MAX_SCAN_PINS) {
    return;
  }

  touchPadRawByIndex[slot] = 0;
  touchPadBaselineByIndex[slot] = 0;
  touchPadLowerThresholdByIndex[slot] = 0;
  touchPadUpperThresholdByIndex[slot] = 0;
  touchPadActivationDeltaByIndex[slot] = 0;
  touchPadDeltaByIndex[slot] = 0;
  touchPadReadyByIndex[slot] = false;
  touchPadActiveByIndex[slot] = false;
  touchPadLastWentLowerByIndex[slot] = false;
}

void clearTouchPadAggregate() {
  touchPadRaw = 0;
  touchPadBaseline = 0;
  touchPadThreshold = 0;
  touchPadLowerThreshold = 0;
  touchPadUpperThreshold = 0;
  touchPadActivationDelta = 0;
  touchPadDelta = 0;
  touchPadReady = false;
  touchPadActive = false;
  touchPadLastWentLower = false;
  touchPadActiveSlot = VISIONCAM_NO_SLOT;
  touchPadActiveGpio = VISIONCAM_NO_PIN;
}

void syncTouchPadAggregateFromSlot(uint8_t slot) {
  if (slot >= touchTriggerPinCapacityCount()) {
    clearTouchPadAggregate();
    return;
  }

  touchPadRaw = touchPadRawByIndex[slot];
  touchPadBaseline = touchPadBaselineByIndex[slot];
  touchPadLowerThreshold = touchPadLowerThresholdByIndex[slot];
  touchPadUpperThreshold = touchPadUpperThresholdByIndex[slot];
  touchPadActivationDelta = touchPadActivationDeltaByIndex[slot];
  touchPadThreshold = touchPadLowerThreshold;
  touchPadDelta = touchPadDeltaByIndex[slot];
  touchPadReady = touchPadReadyCount > 0;
  touchPadActive = touchPadActiveByIndex[slot];
  touchPadLastWentLower = touchPadLastWentLowerByIndex[slot];
}

uint8_t representativeTouchSlot() {
  uint8_t count = touchTriggerPinCapacityCount();

  if (touchPadActiveSlot < count) {
    return touchPadActiveSlot;
  }

  for (uint8_t i = 0; i < count; i++) {
    if (touchPadReadyByIndex[i]) {
      return i;
    }
  }

  return count > 0 ? 0 : VISIONCAM_NO_SLOT;
}

uint8_t bestTouchSlotByDelta() {
  uint8_t count = touchTriggerPinCapacityCount();

  if (touchPadActiveSlot < count) {
    return touchPadActiveSlot;
  }

  uint8_t bestSlot = VISIONCAM_NO_SLOT;
  uint32_t bestDelta = 0;

  for (uint8_t i = 0; i < count; i++) {
    if (!touchPadReadyByIndex[i]) {
      continue;
    }

    if (bestSlot == VISIONCAM_NO_SLOT || touchPadDeltaByIndex[i] > bestDelta) {
      bestSlot = i;
      bestDelta = touchPadDeltaByIndex[i];
    }
  }

  if (bestSlot != VISIONCAM_NO_SLOT) {
    return bestSlot;
  }

  return representativeTouchSlot();
}

uint32_t readTouchPadRawAt(uint8_t slot) {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  if (slot >= touchTriggerPinCapacityCount()) {
    clearTouchPadAggregate();
    return 0;
  }

  int8_t gpio = touchPinAt(slot);
  const uint8_t samples = (TOUCH_PAD_READ_SAMPLES < 1) ? 1 : TOUCH_PAD_READ_SAMPLES;
  uint64_t total = 0;

  for (uint8_t i = 0; i < samples; i++) {
    total += (uint64_t)readTouchPadOnceForPin(gpio);

    if (TOUCH_PAD_READ_DELAY_US > 0) {
      delayMicroseconds(TOUCH_PAD_READ_DELAY_US);
    }
  }

  uint32_t raw = (uint32_t)(total / samples);
  touchPadRawByIndex[slot] = raw;
  touchPadDeltaByIndex[slot] = absDiffU32(raw, touchPadBaselineByIndex[slot]);
  touchPadLastWentLowerByIndex[slot] = raw < touchPadBaselineByIndex[slot];

  if (touchPadActiveSlot == slot || touchPadActiveSlot == VISIONCAM_NO_SLOT) {
    syncTouchPadAggregateFromSlot(slot);
  }

  return raw;
#else
  (void)slot;
  clearTouchPadAggregate();
  return 0;
#endif
}

uint32_t readTouchPadRaw() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  uint8_t slot = representativeTouchSlot();

  if (slot == VISIONCAM_NO_SLOT) {
    clearTouchPadAggregate();
    return 0;
  }

  return readTouchPadRawAt(slot);
#else
  clearTouchPadAggregate();
  return 0;
#endif
}


/* VISION_AUDIO_TOUCH_AUTOCAL_AWAKE_FAST_V1
 * Helpers for short, post-awake touch calibration. They do not change the saved
 * baseline or deep-sleep wake thresholds by themselves; they only prepare and
 * qualify the final per-boot calibration pass.
 */
uint32_t touchPadAwakeStableAllowedDelta(uint32_t reference) {
  uint64_t allowedFromPercent =
      ((uint64_t)reference * (uint64_t)TOUCH_PAD_AWAKE_STABLE_PERCENT_MILLIS) / 1000ULL;

  uint32_t allowed = allowedFromPercent > 0xFFFFFFFFULL
                         ? 0xFFFFFFFFUL
                         : (uint32_t)allowedFromPercent;

  if (allowed < (uint32_t)TOUCH_PAD_AWAKE_STABLE_ABS_DELTA) {
    allowed = (uint32_t)TOUCH_PAD_AWAKE_STABLE_ABS_DELTA;
  }

  return allowed < 1U ? 1U : allowed;
}

bool waitForTouchPadAwakeStable(bool verbose) {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED && TOUCH_PAD_AWAKE_STABLE_WAIT_ENABLE
  const uint32_t timeoutMs = (uint32_t)TOUCH_PAD_AWAKE_STABLE_TIMEOUT_MS;
  const uint32_t sampleMs = ((uint32_t)TOUCH_PAD_AWAKE_STABLE_SAMPLE_MS < 1U)
                                ? 1U
                                : (uint32_t)TOUCH_PAD_AWAKE_STABLE_SAMPLE_MS;
  const uint16_t requiredSamples = ((uint16_t)TOUCH_PAD_AWAKE_STABLE_REQUIRED_SAMPLES < 2U)
                                       ? 2U
                                       : (uint16_t)TOUCH_PAD_AWAKE_STABLE_REQUIRED_SAMPLES;

  if (timeoutMs == 0U) {
    return true;
  }

  uint8_t count = touchTriggerPinCapacityCount();

  if (count == 0) {
    return true;
  }

  uint32_t anchorRaw[TOUCH_PAD_MAX_SCAN_PINS] = {};
  uint32_t latestRaw[TOUCH_PAD_MAX_SCAN_PINS] = {};
  bool haveAnchor = false;
  uint16_t stableSamples = 0;
  uint32_t waitStartMs = millis();
  uint32_t lastMaxDelta = 0;
  uint32_t lastMaxAllowed = 0;

  if (verbose) {
    Serial.printf("Touch calibration: waiting for awake/stable raw readings before final baseline (timeout=%lu ms, need=%u samples, interval=%lu ms).\n",
                  (unsigned long)timeoutMs,
                  (unsigned int)requiredSamples,
                  (unsigned long)sampleMs);
  }

  while ((millis() - waitStartMs) < timeoutMs) {
    bool allNonZero = true;
    bool allStable = haveAnchor;
    uint32_t maxDelta = 0;
    uint32_t maxAllowed = 0;

    for (uint8_t slot = 0; slot < count; slot++) {
      int8_t gpio = touchPinAt(slot);
      uint32_t raw = gpio >= 0 ? readTouchPadOnceForPin(gpio) : 0;

      latestRaw[slot] = raw;

      if (raw == 0U) {
        allNonZero = false;
        allStable = false;
        continue;
      }

      if (haveAnchor) {
        uint32_t reference = raw > anchorRaw[slot] ? raw : anchorRaw[slot];
        uint32_t allowed = touchPadAwakeStableAllowedDelta(reference);
        uint32_t delta = absDiffU32(raw, anchorRaw[slot]);

        if (delta > maxDelta) {
          maxDelta = delta;
        }

        if (allowed > maxAllowed) {
          maxAllowed = allowed;
        }

        if (delta > allowed) {
          allStable = false;
        }
      }
    }

    lastMaxDelta = maxDelta;
    lastMaxAllowed = maxAllowed;

    if (!haveAnchor || !allNonZero || !allStable) {
      for (uint8_t slot = 0; slot < count; slot++) {
        anchorRaw[slot] = latestRaw[slot];
      }

      haveAnchor = allNonZero;
      stableSamples = allNonZero ? 1U : 0U;
    } else {
      stableSamples++;
    }

    if (haveAnchor && stableSamples >= requiredSamples) {
      if (verbose) {
        Serial.printf("Touch calibration: awake/stable gate passed after %lu ms (last_delta=%lu allowed=%lu).\n",
                      (unsigned long)(millis() - waitStartMs),
                      (unsigned long)lastMaxDelta,
                      (unsigned long)lastMaxAllowed);
      }

      return true;
    }

    delay(sampleMs);
  }

  if (verbose) {
    Serial.printf("Touch calibration: awake/stable gate timed out after %lu ms (last_delta=%lu allowed=%lu); calibrating anyway.\n",
                  (unsigned long)(millis() - waitStartMs),
                  (unsigned long)lastMaxDelta,
                  (unsigned long)lastMaxAllowed);
  }

  return false;
#else
  (void)verbose;
  return true;
#endif
#else
  (void)verbose;
  return true;
#endif
}

void prerollTouchPadCalibrationReadsForPin(int8_t gpio) {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED
  if (gpio < 0) {
    return;
  }

  for (uint16_t i = 0; i < (uint16_t)TOUCH_PAD_CALIBRATION_PREROLL_SAMPLES; i++) {
    (void)readTouchPadOnceForPin(gpio);

    if (TOUCH_PAD_CALIBRATION_PREROLL_DELAY_MS > 0) {
      delay(TOUCH_PAD_CALIBRATION_PREROLL_DELAY_MS);
    }
  }
#else
  (void)gpio;
#endif
#else
  (void)gpio;
#endif
}

/* VISION_AUDIO_TOUCH_AUTOCAL_PY_PATCH_V1
 * Average raw touchRead() values directly from a GPIO without changing the
 * stored baseline. This is used only to sanity-check a newly learned baseline.
 */
uint32_t readTouchPadRawAverageForPin(int8_t gpio, uint16_t samples, uint16_t delayMs) {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED
  if (gpio < 0) {
    return 0;
  }

  if (samples < 1) {
    samples = 1;
  }

  uint64_t total = 0;
  uint16_t goodSamples = 0;

  for (uint16_t i = 0; i < samples; i++) {
    uint32_t raw = readTouchPadOnceForPin(gpio);

    if (raw > 0) {
      total += (uint64_t)raw;
      goodSamples++;
    }

    if (delayMs > 0) {
      delay(delayMs);
    }
  }

  return goodSamples > 0 ? (uint32_t)(total / goodSamples) : 0;
#else
  (void)gpio;
  (void)samples;
  (void)delayMs;
  return 0;
#endif
#else
  (void)gpio;
  (void)samples;
  (void)delayMs;
  return 0;
#endif
}

uint32_t touchPadCalibrationVerifyAllowedDelta(uint8_t slot) {
  if (slot >= TOUCH_PAD_MAX_SCAN_PINS) {
    return TOUCH_PAD_CALIBRATION_VERIFY_MIN_DELTA;
  }

  uint64_t allowedFromActivation =
      (uint64_t)touchPadActivationDeltaByIndex[slot] *
      (uint64_t)TOUCH_PAD_CALIBRATION_VERIFY_MULTIPLIER;

  uint64_t allowedFromBaseline =
      ((uint64_t)touchPadBaselineByIndex[slot] *
       (uint64_t)TOUCH_PAD_CALIBRATION_VERIFY_BASELINE_PERCENT) / 100ULL;

  uint64_t allowed = allowedFromActivation;

  if (allowed < (uint64_t)TOUCH_PAD_CALIBRATION_VERIFY_MIN_DELTA) {
    allowed = (uint64_t)TOUCH_PAD_CALIBRATION_VERIFY_MIN_DELTA;
  }

  if (allowed < allowedFromBaseline) {
    allowed = allowedFromBaseline;
  }

  if (allowed > 0xFFFFFFFFULL) {
    return 0xFFFFFFFFUL;
  }

  return (uint32_t)allowed;
}


void recomputeTouchPadThresholdAt(uint8_t slot) {
  if (slot >= TOUCH_PAD_MAX_SCAN_PINS) {
    return;
  }

  uint32_t baseline = touchPadBaselineByIndex[slot];

  if (baseline == 0) {
    touchPadActivationDeltaByIndex[slot] = 0;
    touchPadLowerThresholdByIndex[slot] = 0;
    touchPadUpperThresholdByIndex[slot] = 0;
    touchPadReadyByIndex[slot] = false;
    return;
  }

  uint32_t delta = touchPadActivationDeltaOverride;

  if (delta == 0U) {
    uint32_t percentDelta = (uint32_t)(((uint64_t)baseline * (uint64_t)(100U - touchPadThresholdPercent)) / 100U);
    delta = percentDelta > touchPadMinDelta ? percentDelta : touchPadMinDelta;
  }

  if (delta < 1U) {
    delta = 1U;
  }

  touchPadActivationDeltaByIndex[slot] = delta;
  touchPadLowerThresholdByIndex[slot] = baseline > delta ? (baseline - delta) : 0U;

  if (baseline > (0xFFFFFFFFUL - delta)) {
    touchPadUpperThresholdByIndex[slot] = 0xFFFFFFFFUL;
  } else {
    touchPadUpperThresholdByIndex[slot] = baseline + delta;
  }

  touchPadReadyByIndex[slot] = touchPadActivationDeltaByIndex[slot] > 0;
}

void recomputeTouchPadThreshold() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  touchPadThresholdPercent = (uint16_t)clampIntValue((int)touchPadThresholdPercent, 1, 99);

  if (touchPadMinDelta > 60000UL) {
    touchPadMinDelta = 60000UL;
  }

  if (touchPadActivationDeltaOverride > 1000000UL) {
    touchPadActivationDeltaOverride = 1000000UL;
  }

  touchPadReadyCount = 0;
  uint8_t count = touchTriggerPinCapacityCount();

  for (uint8_t i = 0; i < TOUCH_PAD_MAX_SCAN_PINS; i++) {
    if (i < count) {
      recomputeTouchPadThresholdAt(i);

      if (touchPadReadyByIndex[i]) {
        touchPadReadyCount++;
      }
    } else {
      clearTouchPadSlot(i);
    }
  }

  uint8_t slot = representativeTouchSlot();

  if (slot != VISIONCAM_NO_SLOT) {
    syncTouchPadAggregateFromSlot(slot);
    touchPadReady = touchPadReadyCount > 0;
  } else {
    clearTouchPadAggregate();
  }
#else
  for (uint8_t i = 0; i < TOUCH_PAD_MAX_SCAN_PINS; i++) {
    clearTouchPadSlot(i);
  }

  clearTouchPadAggregate();
#endif
}


void makeTouchPrefKey(char *buffer, size_t bufferSize, const char *prefix, uint8_t slot) {
  snprintf(buffer, bufferSize, "%s%u", prefix, (unsigned int)slot);
}

bool saveTouchPadCalibration() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  if (!touchPadReady || touchPadReadyCount == 0) {
    touchPadCalibrationSaved = false;
    return false;
  }

  Preferences prefs;

  if (!prefs.begin("visionTouch", false)) {
    touchPadCalibrationSaved = false;
    return false;
  }

  uint8_t count = touchTriggerPinCapacityCount();
  prefs.putUInt("calv", 1U);
  prefs.putUInt("caln", (uint32_t)count);
  prefs.putUInt("calc", (uint32_t)touchPadReadyCount);

  for (uint8_t slot = 0; slot < TOUCH_PAD_MAX_SCAN_PINS; slot++) {
    char pinKey[8];
    char baseKey[8];
    makeTouchPrefKey(pinKey, sizeof(pinKey), "cp", slot);
    makeTouchPrefKey(baseKey, sizeof(baseKey), "cb", slot);

    if (slot < count && touchPadReadyByIndex[slot] && touchPadBaselineByIndex[slot] > 0) {
      prefs.putUInt(pinKey, (uint32_t)((uint8_t)touchPinAt(slot)));
      prefs.putUInt(baseKey, (uint32_t)touchPadBaselineByIndex[slot]);
    } else {
      prefs.putUInt(pinKey, 255U);
      prefs.putUInt(baseKey, 0U);
    }
  }

  prefs.end();

  touchPadCalibrationSaved = true;
  touchPadCalibrationLoaded = true;
  touchPadCalibrationSaveCount++;
  return true;
#else
  return false;
#endif
}

bool loadTouchPadCalibration() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  touchPadCalibrationLoaded = false;
  touchPadCalibrationSaved = false;
  touchPadReadyCount = 0;
  touchPadActiveSlot = VISIONCAM_NO_SLOT;
  touchPadActiveGpio = VISIONCAM_NO_PIN;

  for (uint8_t slot = 0; slot < TOUCH_PAD_MAX_SCAN_PINS; slot++) {
    clearTouchPadSlot(slot);
  }

  Preferences prefs;

  if (!prefs.begin("visionTouch", true)) {
    clearTouchPadAggregate();
    return false;
  }

  uint32_t version = prefs.getUInt("calv", 0U);

  if (version != 1U) {
    prefs.end();
    clearTouchPadAggregate();
    return false;
  }

  uint8_t count = touchTriggerPinCapacityCount();

  for (uint8_t slot = 0; slot < TOUCH_PAD_MAX_SCAN_PINS; slot++) {
    if (slot >= count) {
      clearTouchPadSlot(slot);
      continue;
    }

    char pinKey[8];
    char baseKey[8];
    makeTouchPrefKey(pinKey, sizeof(pinKey), "cp", slot);
    makeTouchPrefKey(baseKey, sizeof(baseKey), "cb", slot);

    uint32_t savedPin = prefs.getUInt(pinKey, 255U);
    uint32_t savedBaseline = prefs.getUInt(baseKey, 0U);
    int8_t gpio = touchPinAt(slot);

    if (gpio >= 0 && savedPin == (uint32_t)((uint8_t)gpio) && savedBaseline > 0U) {
      touchPadBaselineByIndex[slot] = savedBaseline;
      touchPadRawByIndex[slot] = savedBaseline;
      touchPadDeltaByIndex[slot] = 0;
      touchPadLastWentLowerByIndex[slot] = false;
      touchPadActiveByIndex[slot] = false;
      recomputeTouchPadThresholdAt(slot);

      if (touchPadReadyByIndex[slot]) {
        touchPadReadyCount++;
      }
    } else {
      clearTouchPadSlot(slot);
    }
  }

  prefs.end();

  touchPadReady = touchPadReadyCount > 0;

  if (!touchPadReady) {
    clearTouchPadAggregate();
    return false;
  }

  uint8_t slot = representativeTouchSlot();

  if (slot != VISIONCAM_NO_SLOT) {
    syncTouchPadAggregateFromSlot(slot);
  } else {
    clearTouchPadAggregate();
    return false;
  }

  touchPadCalibrationLoaded = true;
  touchPadCalibrationSaved = true;
  return true;
#else
  clearTouchPadAggregate();
  return false;
#endif
}


void loadTouchPadSettings() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  Preferences prefs;

  if (prefs.begin("visionTouch", true)) {
    touchPadThresholdPercent = (uint16_t)prefs.getUInt("pct", TOUCH_PAD_THRESHOLD_PERCENT);
    touchPadMinDelta = (uint32_t)prefs.getUInt("mind", TOUCH_PAD_MIN_DELTA);
    touchPadActivationDeltaOverride = (uint32_t)prefs.getUInt("actd", 0U);
    touchPowerSleepHoldMs = (uint32_t)prefs.getUInt("pslp", TOUCH_PAD_POWER_SLEEP_HOLD_MS);
    touchPowerWakeHoldMs = (uint32_t)prefs.getUInt("pwak", TOUCH_PAD_POWER_WAKE_HOLD_MS);
    touchPowerTimerWakeMs = (uint32_t)prefs.getUInt("ptmr", TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MS);
    prefs.end();
  }

  touchPadThresholdPercent = (uint16_t)clampIntValue((int)touchPadThresholdPercent, 1, 99);

  if (touchPadMinDelta > 60000UL) {
    touchPadMinDelta = TOUCH_PAD_MIN_DELTA;
  }

  if (touchPadActivationDeltaOverride > 1000000UL) {
    touchPadActivationDeltaOverride = 1000000UL;
  }

  if (touchPowerSleepHoldMs < 500UL) touchPowerSleepHoldMs = TOUCH_PAD_POWER_SLEEP_HOLD_MS;
  if (touchPowerSleepHoldMs > 60000UL) touchPowerSleepHoldMs = 60000UL;
  if (touchPowerWakeHoldMs > 60000UL) touchPowerWakeHoldMs = TOUCH_PAD_POWER_WAKE_HOLD_MS;
  if (touchPowerTimerWakeMs != 0UL && touchPowerTimerWakeMs < (uint32_t)TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MIN_MS) touchPowerTimerWakeMs = (uint32_t)TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MIN_MS;
  if (touchPowerTimerWakeMs > 60000UL) touchPowerTimerWakeMs = TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MS;

  /* VISION_AUDIO_FAST_POWER_ON_LATENCY_FIRMWARE_NVS_V1
   * Older builds may already have the previous slow defaults saved in NVS.
   * Treat only those exact legacy defaults as defaults and use the faster
   * compile-time values above. Other user-provided values remain untouched.
   */
#if TOUCH_PAD_POWER_WAKE_HOLD_MS < 3000
  if (touchPowerWakeHoldMs == 3000UL) {
    touchPowerWakeHoldMs = TOUCH_PAD_POWER_WAKE_HOLD_MS;
  }
#endif

#if TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MS < 2000
  if (touchPowerTimerWakeMs == 2000UL) {
    touchPowerTimerWakeMs = TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MS;
  }
#endif
#endif
}

void saveTouchPadSettings() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  Preferences prefs;

  if (prefs.begin("visionTouch", false)) {
    prefs.putUInt("pct", (uint32_t)touchPadThresholdPercent);
    prefs.putUInt("mind", (uint32_t)touchPadMinDelta);
    prefs.putUInt("actd", (uint32_t)touchPadActivationDeltaOverride);
    prefs.putUInt("pslp", (uint32_t)touchPowerSleepHoldMs);
    prefs.putUInt("pwak", (uint32_t)touchPowerWakeHoldMs);
    prefs.putUInt("ptmr", (uint32_t)touchPowerTimerWakeMs);
    prefs.end();
  }
#endif
}

void resetTouchPadSettings() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  Preferences prefs;

  if (prefs.begin("visionTouch", false)) {
    prefs.clear();
    prefs.end();
  }

  touchPadThresholdPercent = TOUCH_PAD_THRESHOLD_PERCENT;
  touchPadMinDelta = TOUCH_PAD_MIN_DELTA;
  touchPadActivationDeltaOverride = 0;
  touchPowerSleepHoldMs = TOUCH_PAD_POWER_SLEEP_HOLD_MS;
  touchPowerWakeHoldMs = TOUCH_PAD_POWER_WAKE_HOLD_MS;
  touchPowerTimerWakeMs = TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MS;
  touchPadCalibrationLoaded = false;
  touchPadCalibrationSaved = false;
  touchPadCalibrationSaveCount = 0;

  for (uint8_t slot = 0; slot < TOUCH_PAD_MAX_SCAN_PINS; slot++) {
    clearTouchPadSlot(slot);
  }

  clearTouchPadAggregate();
  recomputeTouchPadThreshold();
#endif
}

void calibrateTouchPad(bool verbose) {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  touchPadLastCalibrationAttemptMs = millis();
  touchPadCalibrationLoaded = false;
  touchPadCalibrationSaved = false;

#if VISIONCAM_TOUCH_SUPPORTED
  touchPadReadyCount = 0;
  touchPadActiveSlot = VISIONCAM_NO_SLOT;
  touchPadActiveGpio = VISIONCAM_NO_PIN;
  touchPadActive = false;

  uint8_t pinCount = touchTriggerPinCapacityCount();

  if (pinCount == 0) {
    for (uint8_t i = 0; i < TOUCH_PAD_MAX_SCAN_PINS; i++) {
      clearTouchPadSlot(i);
    }

    clearTouchPadAggregate();

    if (verbose) {
      Serial.println("Touch pad calibration skipped: no hardcoded touch pins are active for this trigger mode.");
    }

    return;
  }

  const uint16_t requestedSamples = (TOUCH_PAD_CALIBRATION_SAMPLES < 4) ? 4 : TOUCH_PAD_CALIBRATION_SAMPLES;
  const uint16_t samples = requestedSamples > TOUCH_PAD_CALIBRATION_MAX_SAMPLES
                               ? TOUCH_PAD_CALIBRATION_MAX_SAMPLES
                               : requestedSamples;

  if (verbose && samples != requestedSamples) {
    Serial.printf("Touch calibration sample count capped from %u to %u by TOUCH_PAD_CALIBRATION_MAX_SAMPLES.\n",
                  (unsigned int)requestedSamples,
                  (unsigned int)samples);
  }

  /*
   * Calibration assumes every candidate pad is untouched. If you touched a pad
   * during boot, release it and call /config?touch_calibrate=1.
   */
  for (uint8_t slot = 0; slot < TOUCH_PAD_MAX_SCAN_PINS; slot++) {
    if (slot >= pinCount) {
      clearTouchPadSlot(slot);
      continue;
    }

    int8_t gpio = touchPinAt(slot);
    prerollTouchPadCalibrationReadsForPin(gpio);

    uint32_t sampleValues[TOUCH_PAD_CALIBRATION_MAX_SAMPLES];
    uint16_t goodSamples = 0;

    for (uint16_t i = 0; i < samples; i++) {
      uint32_t raw = readTouchPadOnceForPin(gpio);

      /*
       * If touchRead() returns all zeros, the pin is wrong or touch is
       * unsupported in this Arduino core/board combination.
       */
      if (raw > 0 && goodSamples < TOUCH_PAD_CALIBRATION_MAX_SAMPLES) {
        sampleValues[goodSamples++] = raw;
      }

      if (TOUCH_PAD_CALIBRATION_DELAY_MS > 0) {
        delay(TOUCH_PAD_CALIBRATION_DELAY_MS);
      }
    }

    if (goodSamples == 0) {
      clearTouchPadSlot(slot);

      if (verbose) {
        Serial.printf("Touch pad calibration skipped GPIO%d: touchRead returned only zero values.\n", gpio);
      }

      continue;
    }

    std::sort(sampleValues, sampleValues + goodSamples);

    uint32_t minRaw = sampleValues[0];
    uint32_t maxRaw = sampleValues[goodSamples - 1];

    uint16_t trimPercent = TOUCH_PAD_CALIBRATION_TRIM_PERCENT;
    if (trimPercent > 40U) {
      trimPercent = 40U;
    }

    uint16_t trimEachSide = 0;

    if (goodSamples >= 10U && trimPercent > 0U) {
      trimEachSide = (uint16_t)(((uint32_t)goodSamples * (uint32_t)trimPercent) / 100U);

      if ((uint32_t)trimEachSide * 2U >= (uint32_t)goodSamples) {
        trimEachSide = 0;
      }
    }

    uint16_t firstKept = trimEachSide;
    uint16_t lastKeptExclusive = goodSamples - trimEachSide;
    uint64_t total = 0;

    for (uint16_t i = firstKept; i < lastKeptExclusive; i++) {
      total += (uint64_t)sampleValues[i];
    }

    uint16_t keptSamples = lastKeptExclusive - firstKept;
    uint32_t sampledBaseline = (uint32_t)(total / keptSamples);
    touchPadBaselineByIndex[slot] = sampledBaseline;
    touchPadRawByIndex[slot] = touchPadBaselineByIndex[slot];
    touchPadDeltaByIndex[slot] = 0;
    touchPadLastWentLowerByIndex[slot] = false;
    touchPadActiveByIndex[slot] = false;
    recomputeTouchPadThresholdAt(slot);

    uint16_t verifySamples = (TOUCH_PAD_CALIBRATION_VERIFY_SAMPLES < 1) ? 1 : TOUCH_PAD_CALIBRATION_VERIFY_SAMPLES;
    uint32_t verifyRaw = readTouchPadRawAverageForPin(gpio,
                                                       verifySamples,
                                                       TOUCH_PAD_CALIBRATION_VERIFY_DELAY_MS);
    uint32_t verifyDelta = verifyRaw > 0 ? absDiffU32(verifyRaw, touchPadBaselineByIndex[slot]) : 0xFFFFFFFFUL;
    uint32_t verifyAllowedDelta = touchPadCalibrationVerifyAllowedDelta(slot);

    if (verifyRaw == 0 || verifyDelta > verifyAllowedDelta) {
      uint32_t rejectedBaseline = touchPadBaselineByIndex[slot];
      clearTouchPadSlot(slot);

      if (verbose) {
        Serial.printf("Touch pad calibration rejected GPIO%d: baseline=%lu verify_raw=%lu verify_delta=%lu allowed=%lu min=%lu max=%lu good_samples=%u kept=%u. Keep the pad released and retry /config?touch_calibrate=1.\n",
                      gpio,
                      (unsigned long)rejectedBaseline,
                      (unsigned long)verifyRaw,
                      (unsigned long)verifyDelta,
                      (unsigned long)verifyAllowedDelta,
                      (unsigned long)minRaw,
                      (unsigned long)maxRaw,
                      (unsigned int)goodSamples,
                      (unsigned int)keptSamples);
      }

      continue;
    }

#if TOUCH_PAD_CALIBRATION_SNAP_TO_VERIFY
    if (verifyRaw > 0U && verifyDelta <= verifyAllowedDelta) {
      if (touchPadBaselineByIndex[slot] != verifyRaw && verbose) {
        Serial.printf("Touch calibration: snapped GPIO%d baseline from sampled_window=%lu to settled_verify_raw=%lu so idle raw starts at delta=0.\n",
                      gpio,
                      (unsigned long)sampledBaseline,
                      (unsigned long)verifyRaw);
      }

      touchPadBaselineByIndex[slot] = verifyRaw;
      recomputeTouchPadThresholdAt(slot);
      verifyDelta = 0;
    }
#endif

    touchPadRawByIndex[slot] = verifyRaw;
    touchPadDeltaByIndex[slot] = verifyRaw > 0U ? absDiffU32(verifyRaw, touchPadBaselineByIndex[slot]) : 0U;
    touchPadLastWentLowerByIndex[slot] = verifyRaw < touchPadBaselineByIndex[slot];

    if (touchPadReadyByIndex[slot]) {
      touchPadReadyCount++;
    }

    if (verbose) {
      Serial.printf("Touch pad GPIO%d calibrated: baseline=%lu min=%lu max=%lu good_samples=%u kept=%u trim_each=%u verify_raw=%lu verify_delta=%lu verify_allowed=%lu delta=%lu lower=%lu upper=%lu threshold_percent=%u min_delta=%lu activation_delta_override=%lu direction=%s\n",
                    gpio,
                    (unsigned long)touchPadBaselineByIndex[slot],
                    (unsigned long)minRaw,
                    (unsigned long)maxRaw,
                    (unsigned int)goodSamples,
                    (unsigned int)keptSamples,
                    (unsigned int)trimEachSide,
                    (unsigned long)verifyRaw,
                    (unsigned long)verifyDelta,
                    (unsigned long)verifyAllowedDelta,
                    (unsigned long)touchPadActivationDeltaByIndex[slot],
                    (unsigned long)touchPadLowerThresholdByIndex[slot],
                    (unsigned long)touchPadUpperThresholdByIndex[slot],
                    touchPadThresholdPercent,
                    (unsigned long)touchPadMinDelta,
                    (unsigned long)touchPadActivationDeltaOverride,
                    touchDirectionName().c_str());
    }
  }

  touchPadReady = touchPadReadyCount > 0;

  uint8_t slot = representativeTouchSlot();

  if (slot != VISIONCAM_NO_SLOT) {
    syncTouchPadAggregateFromSlot(slot);
  } else {
    clearTouchPadAggregate();
  }

  if (verbose) {
    String pins = touchPinsCsv();
    Serial.printf("Touch scan pool: GPIOs=[%s], ready=%u/%u.\n",
                  pins.c_str(),
                  touchPadReadyCount,
                  pinCount);

    if (!touchPadReady) {
      Serial.println("No hardcoded touch candidate produced a usable non-zero baseline.");
    }
  }
#else
  for (uint8_t i = 0; i < TOUCH_PAD_MAX_SCAN_PINS; i++) {
    clearTouchPadSlot(i);
  }

  clearTouchPadAggregate();

  if (verbose) {
    Serial.println("This ESP target reports no capacitive touch sensor support. Use VISIONCAM_TRIGGER_BUTTON mode.");
  }
#endif
#else
  (void)verbose;

  for (uint8_t i = 0; i < TOUCH_PAD_MAX_SCAN_PINS; i++) {
    clearTouchPadSlot(i);
  }

  clearTouchPadAggregate();
#endif
}





/* VISION_AUDIO_TOUCH_DEEP_SLEEP_TIMER_BACKUP_WAKE_V1
 * During touch/timer wake validation, never auto-calibrate from a held pad.
 * The existing boot auto-calibration still runs later, after release/startup.
 */
bool touchPadWakeValidationNeedsExistingCalibration() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED && TOUCH_PAD_POWER_SLEEP_ENABLE
  if (touchWakeHoldValidated || touchWakeHoldRejected) {
    return false;
  }

  if (bootedFromTouchWake) {
    return true;
  }

#if TOUCH_PAD_DEEP_SLEEP_TIMER_BACKUP_WAKE
  if (bootedFromTouchTimerWake) {
    return true;
  }
#endif
#endif
#endif

  return false;
}

bool touchPadSlotIsActive(uint8_t slot) {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  if (slot >= touchTriggerPinCapacityCount() || !touchPadReadyByIndex[slot]) {
    if (slot < TOUCH_PAD_MAX_SCAN_PINS) {
      touchPadActiveByIndex[slot] = false;
    }

    return false;
  }

  uint32_t raw = readTouchPadRawAt(slot);

  if (touchPadActivationDeltaByIndex[slot] == 0 || touchPadBaselineByIndex[slot] == 0) {
    touchPadActiveByIndex[slot] = false;
    return false;
  }

  bool lowerActive = raw <= touchPadLowerThresholdByIndex[slot];
  bool higherActive = raw >= touchPadUpperThresholdByIndex[slot];

#if TOUCH_PAD_DIRECTION == 1
  touchPadActiveByIndex[slot] = lowerActive;
#elif TOUCH_PAD_DIRECTION == 2
  touchPadActiveByIndex[slot] = higherActive;
#else
  touchPadActiveByIndex[slot] = lowerActive || higherActive;
#endif

  return touchPadActiveByIndex[slot];
#else
  (void)slot;
  return false;
#endif
}

bool touchPadSlotIsActiveConfirmed(uint8_t slot) {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  uint8_t requiredSamples = (uint8_t)TOUCH_PAD_ACTIVE_CONFIRM_SAMPLES;

  if (requiredSamples < 1U) {
    requiredSamples = 1U;
  }

  for (uint8_t i = 0; i < requiredSamples; i++) {
    if (!touchPadSlotIsActive(slot)) {
      return false;
    }

    if (i + 1U < requiredSamples && TOUCH_PAD_ACTIVE_CONFIRM_DELAY_MS > 0) {
      delay((uint32_t)TOUCH_PAD_ACTIVE_CONFIRM_DELAY_MS);
    }
  }

  return true;
#else
  (void)slot;
  return false;
#endif
}

bool touchPadIsActive() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  if (!touchPadReady) {
    if (touchPadWakeValidationNeedsExistingCalibration()) {
      touchPadActive = false;
      touchPadActiveSlot = VISIONCAM_NO_SLOT;
      touchPadActiveGpio = VISIONCAM_NO_PIN;
      return false;
    }

    uint32_t now = millis();

    if (touchPadLastCalibrationAttemptMs != 0 &&
        (now - touchPadLastCalibrationAttemptMs) < TOUCH_PAD_RECALIBRATE_RETRY_MS) {
      touchPadActive = false;
      touchPadActiveSlot = VISIONCAM_NO_SLOT;
      touchPadActiveGpio = VISIONCAM_NO_PIN;
      return false;
    }

    calibrateTouchPad(false);

    if (touchPadReady) {
      saveTouchPadCalibration();
    }
  }

  if (!touchPadReady) {
    touchPadActive = false;
    touchPadActiveSlot = VISIONCAM_NO_SLOT;
    touchPadActiveGpio = VISIONCAM_NO_PIN;
    return false;
  }

  uint8_t count = touchTriggerPinCapacityCount();

  for (uint8_t slot = 0; slot < count; slot++) {
    if (touchPadSlotIsActiveConfirmed(slot)) {
      touchPadActiveSlot = slot;
      touchPadActiveGpio = touchPinAt(slot);
      touchPadActive = true;
      syncTouchPadAggregateFromSlot(slot);
      return true;
    }
  }

  for (uint8_t slot = 0; slot < count; slot++) {
    touchPadActiveByIndex[slot] = false;
  }

  touchPadActive = false;
  touchPadActiveSlot = VISIONCAM_NO_SLOT;
  touchPadActiveGpio = VISIONCAM_NO_PIN;

  uint8_t slot = bestTouchSlotByDelta();

  if (slot != VISIONCAM_NO_SLOT) {
    syncTouchPadAggregateFromSlot(slot);
    touchPadActive = false;
  } else {
    clearTouchPadAggregate();
  }

  return false;
#else
  clearTouchPadAggregate();
  return false;
#endif
}

bool physicalButtonIsActive() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  const int8_t *pins = buttonTriggerPins();
  uint8_t count = buttonTriggerPinCount();

  physicalButtonActive = false;
  buttonActiveGpio = VISIONCAM_NO_PIN;

  if (pins == nullptr) {
    return false;
  }

  for (uint8_t i = 0; i < count; i++) {
    if (pinReservedForBatteryAdc(pins[i])) {
      continue;
    }

    if (pins[i] >= 0 && digitalRead((uint8_t)pins[i]) == LOW) {
      physicalButtonActive = true;
      buttonActiveGpio = pins[i];
      return true;
    }
  }

  return false;
#else
  physicalButtonActive = false;
  buttonActiveGpio = VISIONCAM_NO_PIN;
  return false;
#endif
}


bool triggerIsActive() {
  return physicalButtonIsActive() || touchPadIsActive();
}

int readTriggerVirtualLevel() {
  return triggerIsActive() ? LOW : HIGH;
}

/* VISION_AUDIO_TRIGGER_BOTH_SOURCE_DEBOUNCE_V1
 * Debounce physical button and touch pad separately. The gesture state machine
 * consumes the OR of the debounced sources.
 */
void updateDebouncedTriggerSource(bool reading,
                                  bool &rawState,
                                  bool &stableState,
                                  uint32_t &lastChangeMs,
                                  uint32_t now) {
  if (reading != rawState) {
    rawState = reading;
    lastChangeMs = now;
  }

  if ((now - lastChangeMs) > DEBOUNCE_MS && reading != stableState) {
    stableState = reading;
  }
}

int readDebouncedTriggerVirtualLevel() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON
  return stablePhysicalButtonState;
#elif VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH
  return stableTouchPadState;
#elif VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  return (stablePhysicalButtonState == LOW || stableTouchPadState == LOW) ? LOW : HIGH;
#else
  return HIGH;
#endif
}

/* VISION_AUDIO_USER_REPORTED_STABILITY_PATCH_V2:
 * Shared gesture reset/boot guard. It deliberately resets only the virtual
 * gesture recognizer; the already-debounced physical/touch source states remain
 * intact, so existing power-hold and wake-validation logic keeps working.
 */
void resetTriggerGestureRecognition(uint32_t now) {
  rawButtonState = HIGH;
  stableButtonState = HIGH;
  lastDebounceMs = now;
  pressStartMs = 0;
  longPressAlreadySent = false;
  tapCount = 0;
  lastReleaseMs = 0;
  touchLongPressPendingUntilRelease = false;
  buttonLongPressPendingUntilRelease = false;
}

bool triggerGestureBootGuardActive(uint32_t now) {
  if (triggerGestureQuietUntilMs == 0) {
    return false;
  }

  if ((int32_t)(triggerGestureQuietUntilMs - now) > 0) {
    return true;
  }

  triggerGestureQuietUntilMs = 0;
  return false;
}

void armTriggerGestureBootGuard(uint32_t now, const char *reason) {
  triggerGestureQuietUntilMs = now + (uint32_t)VISIONCAM_TRIGGER_BOOT_COMMAND_GUARD_MS;
  resetTriggerGestureRecognition(now);

  if (reason && reason[0]) {
    Serial.printf("Trigger gesture boot guard armed for %lu ms: %s\n",
                  (unsigned long)VISIONCAM_TRIGGER_BOOT_COMMAND_GUARD_MS,
                  reason);
  }
}

void setupTriggerInput() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  loadTouchPadSettings();
#endif

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  setupButtonTriggerPins();
#endif

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  setupTouchTriggerPins();

#if TOUCH_PAD_CALIBRATE_ON_BOOT
  /*
   * VISION_AUDIO_TOUCH_BOOT_STABLE_CALIBRATION_V1
   * Use the saved NVS calibration only as a temporary startup baseline. The
   * final boot/reboot baseline is refreshed after camera/WiFi/AP/server startup
   * settles; see refreshTouchPadCalibrationAfterBootSettle().
   */
  if (loadTouchPadCalibration()) {
    Serial.printf("Touch calibration loaded from NVS for startup: ready=%u/%u, touch_min_delta=%lu, threshold_percent=%u, activation_delta_override=%lu. Final boot calibration will run after startup settles.\n",
                  touchPadReadyCount,
                  touchTriggerPinCapacityCount(),
                  (unsigned long)touchPadMinDelta,
                  touchPadThresholdPercent,
                  (unsigned long)touchPadActivationDeltaOverride);
  } else if (bootedFromTouchWake || bootedFromTouchTimerWake) {
    /*
     * A deep-sleep touch/timer wake means the user may still be holding the electrode.
     * Do not learn a new baseline from a touched pad. Use the saved baseline if
     * present; if it is missing, wake validation will fail and return to sleep.
     */
    Serial.println("Touch calibration: woke from touch/timer backup but no saved NVS baseline; skipping early calibration while the pad may be held.");
  } else {
    Serial.println("Touch calibration: no saved NVS baseline; doing temporary early calibration. Final boot calibration will run after startup settles.");
    calibrateTouchPad(true);

    if (touchPadReady) {
      saveTouchPadCalibration();
      Serial.println("Temporary early touch calibration saved to NVS.");
    }
  }
#else
  if (loadTouchPadCalibration()) {
    Serial.printf("Touch calibration loaded from NVS: ready=%u/%u, touch_min_delta=%lu, threshold_percent=%u, activation_delta_override=%lu. Use /config?touch_calibrate=1 to refresh it.\n",
                  touchPadReadyCount,
                  touchTriggerPinCapacityCount(),
                  (unsigned long)touchPadMinDelta,
                  touchPadThresholdPercent,
                  (unsigned long)touchPadActivationDeltaOverride);
  } else {
    calibrateTouchPad(true);

    if (touchPadReady) {
      saveTouchPadCalibration();
      Serial.println("Touch calibration saved to NVS.");
    }
  }
#endif
#endif

  uint32_t triggerSetupNow = millis();

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  rawPhysicalButtonState = physicalButtonIsActive() ? LOW : HIGH;
#else
  rawPhysicalButtonState = HIGH;
#endif
  stablePhysicalButtonState = rawPhysicalButtonState;
  lastPhysicalButtonDebounceMs = triggerSetupNow;

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  rawTouchPadState = touchPadIsActive() ? LOW : HIGH;
#else
  rawTouchPadState = HIGH;
#endif
  stableTouchPadState = rawTouchPadState;
  lastTouchPadDebounceMs = triggerSetupNow;

  rawButtonState = readDebouncedTriggerVirtualLevel();
  stableButtonState = rawButtonState;
  lastDebounceMs = triggerSetupNow;
  pressStartMs = (stableButtonState == LOW) ? triggerSetupNow : 0;
  longPressAlreadySent = false;
  tapCount = 0;
  lastReleaseMs = 0;

  if (VISIONCAM_TRIGGER_BOOT_COMMAND_GUARD_MS > 0) {
    armTriggerGestureBootGuard(triggerSetupNow, "startup/wake settling");
  }

  if (readDebouncedTriggerVirtualLevel() == LOW) {
    /*
     * If the trigger is already held at boot/wake, treat that hold as wake/power
     * intent only. Do not let its eventual release become a tap command.
     */
    triggerGestureInhibitUntilRelease = true;
    resetTriggerGestureRecognition(triggerSetupNow);
    Serial.println("Trigger active during startup; command gestures inhibited until release.");
  }

  String buttonPins = buttonPinsCsv();
  String touchPins = touchPinsCsv();

  Serial.printf("Trigger mode: %s, button GPIOs=[%s], touch GPIOs=[%s], touch_threshold_percent=%u, touch_min_delta=%lu, activation_delta_override=%lu\n",
                triggerModeName().c_str(),
                buttonPins.c_str(),
                touchPins.c_str(),
                touchPadThresholdPercent,
                (unsigned long)touchPadMinDelta,
                (unsigned long)touchPadActivationDeltaOverride);

  if (triggerPinPoolsConflict()) {
    Serial.println("Warning: one or more BOTH-mode button/touch pin pools overlap. Shared-pin mode is allowed, but separate pins are more reliable.");
  }
}



/* VISION_AUDIO_TOUCH_PAD_POWER_SLEEP_WAKE_V1
 * Soft-power helpers for the capacitive tactile pad.
 */
void resetTouchPadDebounceFromCurrentState() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  uint32_t now = millis();
  rawTouchPadState = touchPadIsActive() ? LOW : HIGH;
  stableTouchPadState = rawTouchPadState;
  lastTouchPadDebounceMs = now;
#endif
}

bool prepareTouchBootCalibrationAfterWakeRelease() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if TOUCH_PAD_POWER_SLEEP_ENABLE
  if (!touchPadReady) {
    return true;
  }

  /*
   * VISION_AUDIO_TOUCH_AUTOCAL_PY_PATCH_V1
   *
   * Only block final boot recalibration on an already-active pad after a real
   * touch wake. On a normal boot, a stale/bad NVS baseline can make an untouched
   * pad look permanently active; waiting for "release" would then skip the very
   * recalibration that should fix it.
   */
  if (!bootedFromTouchWake && !bootedFromTouchTimerWake) {
    return true;
  }

  if (!touchPadIsActive()) {
    return true;
  }

  Serial.printf("Touch boot calibration: pad is active before final boot baseline after touch wake; waiting up to %lu ms for release so a touched value is not saved.\n",
                (unsigned long)TOUCH_PAD_BOOT_RECALIBRATION_RELEASE_TIMEOUT_MS);

  uint32_t waitStartMs = millis();

  while (touchPadIsActive()) {
    if ((millis() - waitStartMs) >= TOUCH_PAD_BOOT_RECALIBRATION_RELEASE_TIMEOUT_MS) {
      Serial.println("Touch boot calibration skipped because the pad stayed active after touch wake; keeping the previous calibration. Release the pad and call /config?touch_calibrate=1 if needed.");
      resetTouchPadDebounceFromCurrentState();
      return false;
    }

    delay((TOUCH_PAD_POWER_WAKE_SAMPLE_MS < 1) ? 1 : TOUCH_PAD_POWER_WAKE_SAMPLE_MS);
  }

  if (TOUCH_PAD_BOOT_RECALIBRATION_RELEASE_SETTLE_MS > 0) {
    Serial.printf("Touch boot calibration: pad released; settling %lu ms before recalibration.\n",
                  (unsigned long)TOUCH_PAD_BOOT_RECALIBRATION_RELEASE_SETTLE_MS);
    delay(TOUCH_PAD_BOOT_RECALIBRATION_RELEASE_SETTLE_MS);
  }

  resetTouchPadDebounceFromCurrentState();
#endif
#endif

  return true;
}


bool acceptTouchWakeHoldBeforeBoot(const char *why) {
  touchWakeHoldValidated = true;
  touchWakeHoldRejected = false;
  touchPowerHoldInhibitUntilRelease = true;
  triggerGestureInhibitUntilRelease = true;
  touchPowerHoldStartMs = 0;
  touchPowerHoldTriggered = false;
  touchLongPressPendingUntilRelease = false;
  resetTouchPadDebounceFromCurrentState();
  deviceMonitorLogf("wake", "touch wake accepted: %s raw=%lu baseline=%lu delta=%lu lower=%lu upper=%lu",
                    why ? why : "accepted",
                    (unsigned long)touchPadRaw,
                    (unsigned long)touchPadBaseline,
                    (unsigned long)touchPadDelta,
                    (unsigned long)touchPadLowerThreshold,
                    (unsigned long)touchPadUpperThreshold);
  Serial.println("Touch wake hold accepted; continuing boot. Release the touch pad before using it as a trigger.");
  return true;
}

bool validateTouchWakeHoldBeforeBoot() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED && TOUCH_PAD_DEEP_SLEEP_WAKE && TOUCH_PAD_POWER_SLEEP_ENABLE
  if (!bootedFromTouchWake) {
    return true;
  }

  deviceMonitorLogf("wake", "touch wake detected hold_ms=%lu ready=%u loaded=%u saved=%u baseline=%lu lower=%lu upper=%lu",
                    (unsigned long)touchPowerWakeHoldMs,
                    touchPadReady ? 1U : 0U,
                    touchPadCalibrationLoaded ? 1U : 0U,
                    touchPadCalibrationSaved ? 1U : 0U,
                    (unsigned long)touchPadBaseline,
                    (unsigned long)touchPadLowerThreshold,
                    (unsigned long)touchPadUpperThreshold);

  if (!touchPadReady) {
    touchWakeHoldRejected = true;
    deviceMonitorLog("wake", "rejected: no saved touch calibration available");
    Serial.println("Touch wake rejected: no saved touch calibration was available to verify the held pad.");
    return false;
  }

  if (touchPowerWakeHoldMs == 0) {
    return acceptTouchWakeHoldBeforeBoot("post-wake hold disabled");
  }

  uint32_t holdStartMs = millis();
  uint32_t inactiveSinceMs = 0;

  while ((millis() - holdStartMs) < touchPowerWakeHoldMs) {
    bool active = touchPadIsActive();
    uint32_t now = millis();

    if (active) {
      inactiveSinceMs = 0;
    } else {
      if (inactiveSinceMs == 0) inactiveSinceMs = now;
      if ((now - inactiveSinceMs) >= TOUCH_PAD_POWER_WAKE_RELEASE_GRACE_MS) {
        touchWakeHoldRejected = true;
        deviceMonitorLogf("wake", "rejected: released before hold complete raw=%lu baseline=%lu delta=%lu lower=%lu upper=%lu",
                          (unsigned long)touchPadRaw,
                          (unsigned long)touchPadBaseline,
                          (unsigned long)touchPadDelta,
                          (unsigned long)touchPadLowerThreshold,
                          (unsigned long)touchPadUpperThreshold);
        Serial.println("Touch wake rejected: pad was released before the wake hold completed. Returning to deep sleep.");
        return false;
      }
    }

    delay((TOUCH_PAD_POWER_WAKE_SAMPLE_MS < 1) ? 1 : TOUCH_PAD_POWER_WAKE_SAMPLE_MS);
  }

  return acceptTouchWakeHoldBeforeBoot("hold completed");
#endif
#endif

  return true;
}


/* VISION_AUDIO_TOUCH_DEEP_SLEEP_TIMER_BACKUP_WAKE_V1
 * Backup path for "touch did not wake from deep sleep":
 * the RTC timer wakes briefly, checks the saved released baseline, and either
 * returns immediately to deep sleep or accepts the held pad as a real wake.
 */
bool validateTouchTimerBackupWakeBeforeBoot() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED && TOUCH_PAD_POWER_SLEEP_ENABLE && TOUCH_PAD_DEEP_SLEEP_TIMER_BACKUP_WAKE
  if (!bootedFromTouchTimerWake) {
    return true;
  }

  touchPowerTimerWakeCount++;
  deviceMonitorLogf("wake", "timer backup wake detected count=%lu hold_ms=%lu ready=%u loaded=%u saved=%u baseline=%lu lower=%lu upper=%lu",
                    (unsigned long)touchPowerTimerWakeCount,
                    (unsigned long)touchPowerWakeHoldMs,
                    touchPadReady ? 1U : 0U,
                    touchPadCalibrationLoaded ? 1U : 0U,
                    touchPadCalibrationSaved ? 1U : 0U,
                    (unsigned long)touchPadBaseline,
                    (unsigned long)touchPadLowerThreshold,
                    (unsigned long)touchPadUpperThreshold);

  if (!touchPadReady) {
    touchWakeHoldRejected = true;
    deviceMonitorLog("wake", "timer backup rejected: no saved touch calibration");
    Serial.println("Touch timer wake rejected: no saved touch calibration was available. Returning to deep sleep.");
    return false;
  }

  if (touchPowerWakeHoldMs == 0) {
    if (touchPadIsActive()) {
      return acceptTouchWakeHoldBeforeBoot("timer backup touch active");
    }

    touchWakeHoldRejected = true;
    deviceMonitorLogf("wake", "timer backup rejected: pad inactive raw=%lu baseline=%lu delta=%lu lower=%lu upper=%lu",
                      (unsigned long)touchPadRaw,
                      (unsigned long)touchPadBaseline,
                      (unsigned long)touchPadDelta,
                      (unsigned long)touchPadLowerThreshold,
                      (unsigned long)touchPadUpperThreshold);
    Serial.println("Touch timer wake rejected: pad is not held. Returning to deep sleep.");
    return false;
  }

  uint32_t holdStartMs = millis();
  uint32_t inactiveSinceMs = 0;

  while ((millis() - holdStartMs) < touchPowerWakeHoldMs) {
    bool active = touchPadIsActive();
    uint32_t now = millis();

    if (active) {
      inactiveSinceMs = 0;
    } else {
      if (inactiveSinceMs == 0) inactiveSinceMs = now;
      if ((now - inactiveSinceMs) >= TOUCH_PAD_POWER_WAKE_RELEASE_GRACE_MS) {
        touchWakeHoldRejected = true;
        deviceMonitorLogf("wake", "timer backup rejected: pad inactive/released raw=%lu baseline=%lu delta=%lu lower=%lu upper=%lu",
                          (unsigned long)touchPadRaw,
                          (unsigned long)touchPadBaseline,
                          (unsigned long)touchPadDelta,
                          (unsigned long)touchPadLowerThreshold,
                          (unsigned long)touchPadUpperThreshold);
        Serial.println("Touch timer wake rejected: pad was not held through the wake confirmation. Returning to deep sleep.");
        return false;
      }
    }

    delay((TOUCH_PAD_POWER_WAKE_SAMPLE_MS < 1) ? 1 : TOUCH_PAD_POWER_WAKE_SAMPLE_MS);
  }

  return acceptTouchWakeHoldBeforeBoot("timer backup hold completed");
#endif
#endif

  return true;
}

void handleTouchPadPowerHold(uint32_t now) {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if TOUCH_PAD_POWER_SLEEP_ENABLE
  if (touchPowerHoldInhibitUntilRelease) {
    if (stableTouchPadState == HIGH) {
      touchPowerHoldInhibitUntilRelease = false;
      touchPowerHoldStartMs = 0;
      touchPowerHoldTriggered = false;
      Serial.println("Touch power hold re-armed after release.");
    }

    return;
  }

  if (stableTouchPadState == LOW) {
    if (touchPowerHoldStartMs == 0) {
      touchPowerHoldStartMs = now;
    }

    if (!touchPowerHoldTriggered &&
        (now - touchPowerHoldStartMs) >= touchPowerSleepHoldMs) {
      touchPowerHoldTriggered = true;
      touchPowerDeepSleepCount++;
      tapCount = 0;
      touchLongPressPendingUntilRelease = false;
      longPressAlreadySent = true;
      markActivity();
      Serial.printf("Touch pad held for %lu ms; entering deep sleep. From off, keep holding the pad for %lu ms after touch wake to boot.\n",
                    (unsigned long)touchPowerSleepHoldMs,
                    (unsigned long)touchPowerWakeHoldMs);
      requestDeepSleep("touch pad hold", VISIONCAM_POWER_EVENT_GRACE_MS);
    }
  } else {
    touchPowerHoldStartMs = 0;
    touchPowerHoldTriggered = false;
  }
#endif
#endif
}


void handleButtonPowerHold(uint32_t now) {
#if BUTTON_POWER_SLEEP_ENABLE
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  if (buttonPowerHoldInhibitUntilRelease) {
    if (stablePhysicalButtonState == HIGH) {
      buttonPowerHoldInhibitUntilRelease = false;
      buttonPowerHoldStartMs = 0;
      buttonPowerHoldTriggered = false;
      Serial.println("Button power hold re-armed after release.");
    }

    return;
  }

  if (stablePhysicalButtonState == LOW) {
    if (buttonPowerHoldStartMs == 0) {
      buttonPowerHoldStartMs = now;
    }

    if (!buttonPowerHoldTriggered &&
        (now - buttonPowerHoldStartMs) >= touchPowerSleepHoldMs) {
      buttonPowerHoldTriggered = true;
      buttonPowerHoldInhibitUntilRelease = true;
      buttonLongPressPendingUntilRelease = false;
      tapCount = 0;
      longPressAlreadySent = true;
      markPowerCountdownInput("button power hold");
      Serial.printf("Push button held for %lu ms; entering deep sleep.\n",
                    (unsigned long)touchPowerSleepHoldMs);
      requestDeepSleep("push button hold", VISIONCAM_POWER_EVENT_GRACE_MS);
    }
  } else {
    buttonPowerHoldStartMs = 0;
    buttonPowerHoldTriggered = false;
  }
#endif
#endif
}


/* VISION_AUDIO_TOUCH_BOOT_STABLE_CALIBRATION_V1
 * Final boot/reboot calibration is intentionally delayed until after
 * camera/WiFi/AP/server startup. On some ESP32 builds the raw untouched touch
 * value drops after the early setup() phase, so calibrating too early can save a
 * baseline that is a few hundred counts too high.
 */
bool touchPadBootAutoCalibrationIsPendingOrRunning() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if TOUCH_PAD_CALIBRATE_ON_BOOT
  return touchBootAutoCalibrationPending || touchBootAutoCalibrationRunning;
#endif
#endif

  return false;
}

bool touchPadBootAutoCalibrationSuppressTouchInput() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if TOUCH_PAD_CALIBRATE_ON_BOOT && TOUCH_PAD_BOOT_AUTOCALIBRATION_SUPPRESS_TOUCH_INPUT
  return touchPadBootAutoCalibrationIsPendingOrRunning();
#endif
#endif

  return false;
}

void runTouchPadBootAutoCalibrationNow() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if TOUCH_PAD_CALIBRATE_ON_BOOT
  touchBootAutoCalibrationRunning = true;

  if (!prepareTouchBootCalibrationAfterWakeRelease()) {
    touchBootAutoCalibrationRunning = false;
    touchBootAutoCalibrationCompleted = true;
    return;
  }

  const uint16_t requestedSamples = (TOUCH_PAD_CALIBRATION_SAMPLES < 4) ? 4 : TOUCH_PAD_CALIBRATION_SAMPLES;
  const uint16_t samples = requestedSamples > TOUCH_PAD_CALIBRATION_MAX_SAMPLES
                               ? TOUCH_PAD_CALIBRATION_MAX_SAMPLES
                               : requestedSamples;

  Serial.printf("Touch calibration: final per-boot baseline after full startup using %u samples spaced %u ms apart (~%lu ms sample window). Keep the touch pad released.\n",
                (unsigned int)samples,
                (unsigned int)TOUCH_PAD_CALIBRATION_DELAY_MS,
                (unsigned long)((unsigned long)samples * (unsigned long)TOUCH_PAD_CALIBRATION_DELAY_MS));

  waitForTouchPadAwakeStable(true);

  calibrateTouchPad(true);

  if (touchPadReady) {
    saveTouchPadCalibration();
    Serial.println("Touch calibration refreshed after full startup and saved to NVS.");
  } else if (loadTouchPadCalibration()) {
    Serial.printf("Touch final boot recalibration failed; restored previous NVS calibration: ready=%u/%u, touch_min_delta=%lu, threshold_percent=%u, activation_delta_override=%lu.\n",
                  touchPadReadyCount,
                  touchTriggerPinCapacityCount(),
                  (unsigned long)touchPadMinDelta,
                  touchPadThresholdPercent,
                  (unsigned long)touchPadActivationDeltaOverride);
  } else {
    Serial.println("Touch final boot recalibration failed and no previous NVS calibration was available.");
  }

  /*
   * Calibration may have changed active/inactive interpretation. Reset the
   * touch debounce state from the newly calibrated baseline and avoid carrying
   * any startup/stale power-hold timer into normal operation.
   */
  resetTouchPadDebounceFromCurrentState();
  touchPowerHoldStartMs = 0;
  touchPowerHoldTriggered = false;
  touchLongPressPendingUntilRelease = false;

  touchBootAutoCalibrationRunning = false;
  touchBootAutoCalibrationCompleted = true;
#endif
#endif
}

/* VISION_AUDIO_TOUCH_AUTOCAL_PY_PATCH_V1
 * This is called after camera/AP/server startup. It no longer blocks setup().
 * Instead it schedules one final calibration for the main loop, after the
 * configured settle delay. During the pending window, touch input is ignored
 * as a trigger/power-hold source so a stale baseline cannot cause sleep.
 */
void refreshTouchPadCalibrationAfterBootSettle() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if TOUCH_PAD_CALIBRATE_ON_BOOT
  touchBootAutoCalibrationPending = true;
  touchBootAutoCalibrationRunning = false;
  touchBootAutoCalibrationCompleted = false;
  touchBootAutoCalibrationDueMs = millis() + (uint32_t)TOUCH_PAD_BOOT_CALIBRATION_SETTLE_MS;

#if TOUCH_PAD_BOOT_AUTOCALIBRATION_SUPPRESS_TOUCH_INPUT
  rawTouchPadState = HIGH;
  stableTouchPadState = HIGH;
  lastTouchPadDebounceMs = millis();
  touchPowerHoldStartMs = 0;
  touchPowerHoldTriggered = false;
  touchLongPressPendingUntilRelease = false;
#endif

  Serial.printf("Touch calibration: scheduled automatic per-boot calibration %lu ms after full startup. Keep the touch pad released.\n",
                (unsigned long)TOUCH_PAD_BOOT_CALIBRATION_SETTLE_MS);
#endif
#endif
}

void handleTouchPadBootAutoCalibration() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if TOUCH_PAD_CALIBRATE_ON_BOOT
  if (!touchBootAutoCalibrationPending || touchBootAutoCalibrationRunning) {
    return;
  }

  uint32_t now = millis();

  if ((int32_t)(now - touchBootAutoCalibrationDueMs) < 0) {
    return;
  }

  touchBootAutoCalibrationPending = false;
  runTouchPadBootAutoCalibrationNow();
#endif
#endif
}


void applyTouchConfigArgsFromRequest() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  bool changedTouch = false;

  if (server.hasArg("touch_reset")) {
    if (parseBoolLike(server.arg("touch_reset"), true)) {
      resetTouchPadSettings();
      changedTouch = true;
    }
  }

  if (server.hasArg("touch_threshold_percent")) {
    touchPadThresholdPercent = (uint16_t)clampIntValue(server.arg("touch_threshold_percent").toInt(), 1, 99);
    changedTouch = true;
  }

  if (server.hasArg("touch_sensitivity")) {
    /*
     * Alias for the same setting. Higher number = more sensitive.
     */
    touchPadThresholdPercent = (uint16_t)clampIntValue(server.arg("touch_sensitivity").toInt(), 1, 99);
    changedTouch = true;
  }

  if (server.hasArg("touch_min_delta")) {
    long requested = server.arg("touch_min_delta").toInt();
    if (requested < 0) requested = 0;
    if (requested > 60000L) requested = 60000L;
    touchPadMinDelta = (uint32_t)requested;
    changedTouch = true;
  }

  if (server.hasArg("touch_activation_delta")) {
    long requested = server.arg("touch_activation_delta").toInt();
    if (requested < 0) requested = 0;
    if (requested > 1000000L) requested = 1000000L;
    touchPadActivationDeltaOverride = (uint32_t)requested;
    changedTouch = true;
  }

  if (server.hasArg("activation_delta")) {
    long requested = server.arg("activation_delta").toInt();
    if (requested < 0) requested = 0;
    if (requested > 1000000L) requested = 1000000L;
    touchPadActivationDeltaOverride = (uint32_t)requested;
    changedTouch = true;
  }

  /* VISION_AUDIO_TOUCH_DEEP_WAKE_MONITOR_V1 */
  if (server.hasArg("touch_sleep_hold_ms") || server.hasArg("touch_power_sleep_hold_ms")) {
    String value = server.hasArg("touch_sleep_hold_ms") ? server.arg("touch_sleep_hold_ms") : server.arg("touch_power_sleep_hold_ms");
    long requested = value.toInt();
    if (requested < 500L) requested = 500L;
    if (requested > 60000L) requested = 60000L;
    touchPowerSleepHoldMs = (uint32_t)requested;
    changedTouch = true;
    deviceMonitorLogf("config", "touch_sleep_hold_ms=%lu", (unsigned long)touchPowerSleepHoldMs);
  }

  if (server.hasArg("touch_wake_hold_ms") || server.hasArg("touch_power_wake_hold_ms")) {
    String value = server.hasArg("touch_wake_hold_ms") ? server.arg("touch_wake_hold_ms") : server.arg("touch_power_wake_hold_ms");
    long requested = value.toInt();
    if (requested < 0L) requested = 0L;
    if (requested > 60000L) requested = 60000L;
    touchPowerWakeHoldMs = (uint32_t)requested;
    changedTouch = true;
    deviceMonitorLogf("config", "touch_wake_hold_ms=%lu", (unsigned long)touchPowerWakeHoldMs);
  }

  if (server.hasArg("touch_timer_wake_ms") || server.hasArg("touch_power_timer_wake_ms")) {
    String value = server.hasArg("touch_timer_wake_ms") ? server.arg("touch_timer_wake_ms") : server.arg("touch_power_timer_wake_ms");
    long requested = value.toInt();
    if (requested < 0L) requested = 0L;
    if (requested > 0L && requested < (long)TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MIN_MS) requested = (long)TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MIN_MS;
    if (requested > 60000L) requested = 60000L;
    touchPowerTimerWakeMs = (uint32_t)requested;
    changedTouch = true;
    deviceMonitorLogf("config", "touch_timer_wake_ms=%lu", (unsigned long)touchPowerTimerWakeMs);
  }

  if (changedTouch) {
    recomputeTouchPadThreshold();
    saveTouchPadSettings();
  }

  if (server.hasArg("touch_calibrate")) {
    if (parseBoolLike(server.arg("touch_calibrate"), true)) {
      calibrateTouchPad(true);

      if (touchPadReady) {
        saveTouchPadCalibration();
      }
    }
  }
#endif
}


String touchPinStatesJson() {
  String json = "[";

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  uint8_t count = touchTriggerPinCapacityCount();

  for (uint8_t slot = 0; slot < count; slot++) {
    if (slot > 0) {
      json += ",";
    }

    json += "{";
    json += "\"slot\":";
    json += (uint32_t)slot;
    json += ",\"gpio\":";
    json += (int)touchPinAt(slot);
    json += ",\"raw\":";
    json += (unsigned long)touchPadRawByIndex[slot];
    json += ",\"baseline\":";
    json += (unsigned long)touchPadBaselineByIndex[slot];
    json += ",\"delta\":";
    json += (unsigned long)touchPadDeltaByIndex[slot];
    json += ",\"activation_delta\":";
    json += (unsigned long)touchPadActivationDeltaByIndex[slot];
    json += ",\"lower_threshold\":";
    json += (unsigned long)touchPadLowerThresholdByIndex[slot];
    json += ",\"upper_threshold\":";
    json += (unsigned long)touchPadUpperThresholdByIndex[slot];
    json += ",\"ready\":";
    json += touchPadReadyByIndex[slot] ? "true" : "false";
    json += ",\"active\":";
    json += touchPadActiveByIndex[slot] ? "true" : "false";
    json += ",\"went_lower\":";
    json += touchPadLastWentLowerByIndex[slot] ? "true" : "false";
    json += "}";
  }
#endif

  json += "]";
  return json;
}


String touchDebugJson() {
  String json = "{";
  json += "\"trigger_mode\":\"";
  json += triggerModeName();
  json += "\",";
  json += "\"touch_pad_pin\":";
  json += (int)defaultTouchTriggerPin();
  json += ",";
  json += "\"touch_pad_pins\":";
  json += touchPinsJson();
  json += ",";
  json += "\"touch_active_pin\":";
  json += (int)touchPadActiveGpio;
  json += ",";
  json += "\"touch_supported\":";
#if VISIONCAM_TOUCH_SUPPORTED
  json += "true";
#else
  json += "false";
#endif
  json += ",";
  json += "\"threshold_percent\":";
  json += touchPadThresholdPercent;
  json += ",";
  json += "\"touch_min_delta\":";
  json += (unsigned long)touchPadMinDelta;
  json += ",";
  json += "\"calibration_samples\":";
  json += (unsigned int)((TOUCH_PAD_CALIBRATION_SAMPLES < 4) ? 4 : TOUCH_PAD_CALIBRATION_SAMPLES);
  json += ",";
  json += "\"calibration_delay_ms\":";
  json += (unsigned int)TOUCH_PAD_CALIBRATION_DELAY_MS;
  json += ",";
  json += "\"boot_calibration_settle_ms\":";
  json += (unsigned long)TOUCH_PAD_BOOT_CALIBRATION_SETTLE_MS;
  json += ",";
  json += "\"awake_stable_timeout_ms\":";
  json += (unsigned long)TOUCH_PAD_AWAKE_STABLE_TIMEOUT_MS;
  json += ",";
  json += "\"calibration_preroll_samples\":";
  json += (unsigned int)TOUCH_PAD_CALIBRATION_PREROLL_SAMPLES;
  json += ",";
  json += "\"calibration_verify_samples\":";
  json += (unsigned int)TOUCH_PAD_CALIBRATION_VERIFY_SAMPLES;
  json += ",";
  json += "\"calibration_snap_to_verify\":";
#if TOUCH_PAD_CALIBRATION_SNAP_TO_VERIFY
  json += "true";
#else
  json += "false";
#endif
  json += ",";
  json += "\"power_sleep_hold_ms\":";
  json += (unsigned long)touchPowerSleepHoldMs;
  json += ",";
  json += "\"power_wake_hold_ms\":";
  json += (unsigned long)touchPowerWakeHoldMs;
  json += ",";
  json += "\"touch_timer_wake_ms\":";
  json += (unsigned long)touchPowerTimerWakeMs;
  json += ",";
  json += "\"touch_timer_wake_count\":";
  json += (unsigned long)touchPowerTimerWakeCount;
  json += ",";
  json += "\"booted_from_touch_timer_wake\":";
  json += bootedFromTouchTimerWake ? "true" : "false";
  json += ",";
  json += "\"touch_wake_validated\":";
  json += touchWakeHoldValidated ? "true" : "false";
  json += ",";
  json += "\"touch_wake_rejected\":";
  json += touchWakeHoldRejected ? "true" : "false";
  json += ",";
  json += "\"touch_power_sleep_count\":";
  json += (unsigned long)touchPowerDeepSleepCount;
  json += ",";
  json += "\"calibration_loaded\":";
  json += touchPadCalibrationLoaded ? "true" : "false";
  json += ",";
  json += "\"calibration_saved\":";
  json += touchPadCalibrationSaved ? "true" : "false";
  json += ",";
  json += "\"calibration_save_count\":";
  json += (unsigned long)touchPadCalibrationSaveCount;
  json += ",";
  json += "\"baseline\":";
  json += (unsigned long)touchPadBaseline;
  json += ",";
  json += "\"activation_delta\":";
  json += (unsigned long)touchPadActivationDelta;
  json += ",";
  json += "\"activation_delta_override\":";
  json += (unsigned long)touchPadActivationDeltaOverride;
  json += ",";
  json += "\"lower_threshold\":";
  json += (unsigned long)touchPadLowerThreshold;
  json += ",";
  json += "\"upper_threshold\":";
  json += (unsigned long)touchPadUpperThreshold;
  json += ",";
  json += "\"direction\":\"";
  json += touchDirectionName();
  json += "\",";
  json += "\"samples\":[";

  for (uint8_t i = 0; i < 16; i++) {
    bool active = touchPadIsActive();

    if (i > 0) {
      json += ",";
    }

    json += "{";
    json += "\"raw\":";
    json += (unsigned long)touchPadRaw;
    json += ",\"delta\":";
    json += (unsigned long)touchPadDelta;
    json += ",\"active\":";
    json += active ? "true" : "false";
    json += "}";

    delay(35);
  }

  json += "],";
  json += "\"pin_states\":";
  json += touchPinStatesJson();
  json += "}";
  return json;
}

void handleTouchDebug() {
  markActivity();

  if (server.hasArg("calibrate")) {
    if (parseBoolLike(server.arg("calibrate"), true)) {
      calibrateTouchPad(true);

      if (touchPadReady) {
        saveTouchPadCalibration();
      }
    }
  }

  sendJson(touchDebugJson());
}


String deviceMonitorJson() {
  deviceMonitorEnsure();

  uint32_t rawNow = 0;
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  rawNow = readTouchPadRaw();
#endif

  String json = "{";
  json.reserve(2048 + ((uint32_t)deviceMonitorCount * 220U));
  json += "\"ok\":true";
  json += ",\"boot_count\":";
  json += (unsigned long)deviceMonitorBootCount;
  json += ",\"wake_cause\":\"";
  json += wakeCauseName(bootWakeCause);
  json += "\",\"wake_cause_code\":";
  json += (unsigned int)bootWakeCause;
  json += ",\"sleep_wake_mask\":";
  json += (unsigned long)deviceMonitorLastSleepWakeMask;
  json += ",\"button_wake_enabled\":";
  json += (deviceMonitorLastSleepWakeMask & 0x01U) ? "true" : "false";
  json += ",\"touch_wake_enabled\":";
  json += (deviceMonitorLastSleepWakeMask & 0x02U) ? "true" : "false";
  json += ",\"timer_backup_wake_enabled\":";
  json += (deviceMonitorLastSleepWakeMask & 0x04U) ? "true" : "false";
  json += ",\"touch_wake_priority_over_button\":";
#if TOUCH_PAD_WAKE_PRIORITY_OVER_BUTTON
  json += "true";
#else
  json += "false";
#endif
  json += ",\"touch_wake_threshold_mode\":";
  json += (int)TOUCH_PAD_DEEP_SLEEP_WAKE_THRESHOLD_MODE;
  json += ",\"touch_power_sleep_hold_ms\":";
  json += (unsigned long)touchPowerSleepHoldMs;
  json += ",\"touch_power_wake_hold_ms\":";
  json += (unsigned long)touchPowerWakeHoldMs;
  json += ",\"touch_timer_wake_ms\":";
  json += (unsigned long)touchPowerTimerWakeMs;
  json += ",\"touch_timer_wake_count\":";
  json += (unsigned long)touchPowerTimerWakeCount;
  json += ",\"last_button_wake\":{\"pin\":";
  json += (int)deviceMonitorLastButtonPin;
  json += ",\"err\":";
  json += (int)deviceMonitorLastButtonErr;
  json += ",\"err_label\":\"";
  json += espErrLabel(deviceMonitorLastButtonErr);
  json += "\"}";
  json += ",\"last_touch_wake\":{\"pin\":";
  json += (int)deviceMonitorLastTouchPin;
  json += ",\"threshold\":";
  json += (int)deviceMonitorLastTouchThreshold;
  json += ",\"err\":";
  json += (int)deviceMonitorLastTouchErr;
  json += ",\"err_label\":\"";
  json += espErrLabel(deviceMonitorLastTouchErr);
  json += "\"}";
  json += ",\"current_touch\":{\"supported\":";
#if VISIONCAM_TOUCH_SUPPORTED
  json += "true";
#else
  json += "false";
#endif
  json += ",\"ready\":";
  json += touchPadReady ? "true" : "false";
  json += ",\"pin\":";
  json += (int)defaultTouchTriggerPin();
  json += ",\"raw\":";
  json += (unsigned long)rawNow;
  json += ",\"baseline\":";
  json += (unsigned long)touchPadBaseline;
  json += ",\"delta\":";
  json += (unsigned long)touchPadDelta;
  json += ",\"lower\":";
  json += (unsigned long)touchPadLowerThreshold;
  json += ",\"upper\":";
  json += (unsigned long)touchPadUpperThreshold;
  json += ",\"active\":";
  json += touchPadActive ? "true" : "false";
  json += ",\"went_lower\":";
  json += touchPadLastWentLower ? "true" : "false";
  json += "}";
  json += ",\"entry_count\":";
  json += (uint32_t)deviceMonitorCount;
  json += ",\"entries\":[";

  uint8_t count = deviceMonitorCount;
  uint8_t start = (uint8_t)((deviceMonitorHead + DEVICE_MONITOR_LOG_ENTRIES - count) % DEVICE_MONITOR_LOG_ENTRIES);
  for (uint8_t i = 0; i < count; i++) {
    uint8_t slot = (uint8_t)((start + i) % DEVICE_MONITOR_LOG_ENTRIES);
    DeviceMonitorEntry &entry = deviceMonitorEntries[slot];
    if (i > 0) json += ",";
    json += "{\"seq\":";
    json += (unsigned long)entry.seq;
    json += ",\"boot\":";
    json += (unsigned long)entry.boot;
    json += ",\"ms\":";
    json += (unsigned long)entry.ms;
    json += ",\"tag\":\"";
    json += jsonEscape(String(entry.tag));
    json += "\",\"message\":\"";
    json += jsonEscape(String(entry.msg));
    json += "\"}";
  }

  json += "]}";
  return json;
}

void handleDeviceLog() {
  markActivity();
  if (server.hasArg("clear") && parseBoolLike(server.arg("clear"), true)) {
    deviceMonitorClear();
    deviceMonitorLog("deviceLog", "log cleared by HTTP");
  }
  sendJson(deviceMonitorJson());
}

int softApMinStationRssi() {
  wifi_sta_list_t stationList;
  memset(&stationList, 0, sizeof(stationList));

  if (esp_wifi_ap_get_sta_list(&stationList) != ESP_OK || stationList.num == 0) {
    return 0;
  }

  int minRssi = 127;

  for (int i = 0; i < stationList.num; i++) {
    minRssi = std::min(minRssi, (int)stationList.sta[i].rssi);
  }

  return (minRssi == 127) ? 0 : minRssi;
}

uint32_t triggerHeldMsForStatus() {
  if (stableButtonState == LOW && pressStartMs != 0) {
    return millis() - pressStartMs;
  }

  return 0;
}

bool triggerWaitingForReleaseForStatus() {
  bool waiting = triggerGestureInhibitUntilRelease || touchLongPressPendingUntilRelease;
#if BUTTON_POWER_SLEEP_ENABLE
  waiting = waiting || buttonLongPressPendingUntilRelease;
#endif
  return waiting;
}

String statusJson() {
  bool buttonNowForStatus = physicalButtonIsActive();
  bool touchNowForStatus = touchPadIsActive();

  String json = "{";
  json += "\"device\":\"";
  json += BOARD_NAME;
  json += "\",";
  json += "\"sensor_hint\":\"";
  json += CAMERA_SENSOR_NAME;
  json += "\",";
  json += "\"sensor\":\"";
  json += jsonEscape(detectedSensorName);
  json += "\",";
  json += "\"sensor_pid\":";
  json += (uint32_t)detectedSensorPid;
  json += ",";
  json += "\"sensor_max_framesize\":\"";
  json += frameSizeName(detectedMaxFrameSize);
  json += "\",";
  json += "\"sensor_max_pixels\":";
  json += (unsigned long)detectedMaxPixels;
  json += ",";
  json += "\"camera_init_framesize\":\"";
  json += frameSizeName(cameraInitFrameSize);
  json += "\",";
  json += "\"ip\":\"";
  json += WiFi.softAPIP().toString();
  json += "\",";
  json += "\"ssid\":\"";
  json += AP_SSID;
  json += "\",";
  json += "\"sleep_mode\":\"";
  json += sleepModeName();
  json += "\",";
  json += "\"deep_idle_timeout_ms\":";
  json += (unsigned long)deepIdleTimeoutMs;
  json += ",";
  json += "\"power_countdown_ms\":";
  json += (unsigned long)powerCountdownMs;
  json += ",";
  json += "\"power_countdown_remaining_ms\":";
  json += (unsigned long)powerCountdownRemainingMs();
  json += ",";
  json += "\"power_countdown_last_input_ms\":";
  json += (unsigned long)powerCountdownLastInputMs;
  json += ",";
  json += "\"deep_sleep_pending\":";
  json += deepSleepRequestPending ? "true" : "false";
  json += ",";
  json += "\"wifi_tx_power_dbm\":";
  json += wifiTxPowerDbm;
  json += ",";
  json += "\"wifi_tx_power_quarter_dbm\":";
  json += wifiTxPowerAppliedQuarterDbm;
  json += ",";
  json += "\"wifi_power_save\":\"";
  json += wifiPowerSaveModeName();
  json += "\",";
  json += "\"camera_powered\":";
  json += cameraDriverInitialized ? "true" : "false";
  json += ",";
  /* VISIONCAM_OV5640_AF_COMPAT_STATUS_JSON_V1 */
  json += "\"ov5640_af\":";
  json += ov5640AfJson();
  json += ",";
  json += "\"touch_power_sleep_hold_ms\":";
  json += (unsigned long)touchPowerSleepHoldMs;
  json += ",";
  json += "\"touch_power_wake_hold_ms\":";
  json += (unsigned long)touchPowerWakeHoldMs;
  json += ",";
  json += "\"touch_timer_wake_ms\":";
  json += (unsigned long)touchPowerTimerWakeMs;
  json += ",";
  json += "\"touch_timer_wake_count\":";
  json += (unsigned long)touchPowerTimerWakeCount;
  json += ",";
  json += "\"booted_from_touch_wake\":";
  json += bootedFromTouchWake ? "true" : "false";
  json += ",";
  json += "\"booted_from_touch_timer_wake\":";
  json += bootedFromTouchTimerWake ? "true" : "false";
  json += ",";
  json += "\"touch_wake_validated\":";
  json += touchWakeHoldValidated ? "true" : "false";
  json += ",";
  json += "\"battery\":";
  json += batteryStatusJson();
  json += ",";
  json += "\"framesize\":\"";
  json += frameSizeName(currentFrameSize);
  json += "\",";
  json += "\"jpeg_quality\":";
  json += jpegQuality;
  json += ",";
  json += "\"camera_profile\":\"";
  json += cameraProfileName();
  json += "\",";
  json += "\"orientation\":\"";
  json += cameraOrientationName();
  json += "\",";
  json += "\"hmirror\":";
  json += cameraHmirror;
  json += ",";
  json += "\"vflip\":";
  json += cameraVflip;
  json += ",";
  json += "\"camera_profiles\":[\"tiny\",\"low\",\"medium\",\"high\",\"max\"],";
  json += "\"fresh_capture\":";
#if VISIONCAM_FRESH_CAPTURE_MODE
  json += "true";
#else
  json += "false";
#endif
  json += ",";
  json += "\"fb_count\":";
  json += (uint32_t)cameraFrameBufferCount;
  json += ",";
  json += "\"latest_capture_ms\":";
  json += (unsigned long)latestCaptureDurationMs;
  json += ",";
  json += "\"brightness\":";
  json += cameraBrightness;
  json += ",";
  json += "\"contrast\":";
  json += cameraContrast;
  json += ",";
  json += "\"saturation\":";
  json += cameraSaturation;
  json += ",";
  json += "\"sharpness\":";
  json += cameraSharpness;
  json += ",";
  json += "\"ae_level\":";
  json += cameraAeLevel;
  json += ",";

  json += "\"reliable_capture\":";
  json += cameraReliableCaptureEnabled != 0 ? "true" : "false";
  json += ",";
  json += "\"reliable_candidate_count\":";
  json += cameraReliableCaptureCandidateCount;
  json += ",";
  json += "\"reliable_candidate_delay_ms\":";
  json += cameraReliableCaptureCandidateDelayMs;
  json += ",";
  json += "\"reliable_last_candidate_count\":";
  json += (unsigned long)cameraReliableLastCandidateCount;
  json += ",";
  json += "\"reliable_last_best_index\":";
  json += (unsigned int)cameraReliableLastBestIndex;
  json += ",";
  json += "\"reliable_last_best_bytes\":";
  json += (unsigned long)cameraReliableLastBestBytes;
  json += ",";
  json += "\"reliable_last_worst_bytes\":";
  json += (unsigned long)cameraReliableLastWorstBytes;
  json += ",";
  json += "\"capture_light\":";
  json += cameraCaptureAssistLightEnabled != 0 ? "true" : "false";
  json += ",";
  json += "\"capture_light_pin\":";
  json += FLASH_LED_PIN;
  json += ",";
  json += "\"light_warmup_ms\":";
  json += cameraCaptureAssistLightWarmupMs;
  json += ",";
  json += "\"light_hold_after_ms\":";
  json += cameraCaptureAssistLightHoldAfterMs;
  json += ",";

  json += "\"adaptive_tone\":";
  json += cameraAdaptiveToneEnabled != 0 ? "true" : "false";
  json += ",";
  json += "\"adaptive_tone_calibrated\":";
  json += cameraAdaptiveToneCalibrated ? "true" : "false";
  json += ",";
  json += "\"adaptive_lock_after_auto\":";
  json += cameraAdaptiveToneLockAfterAuto != 0 ? "true" : "false";
  json += ",";
  json += "\"adaptive_recalibrate_each_capture\":";
  json += cameraAdaptiveToneRecalibrateEachCapture != 0 ? "true" : "false";
  json += ",";
  json += "\"adaptive_calibration_count\":";
  json += (unsigned long)cameraAdaptiveToneCalibrationCount;
  json += ",";
  json += "\"adaptive_calibrated_at_ms\":";
  json += (unsigned long)cameraAdaptiveToneCalibratedAtMs;
  json += ",";
  json += "\"adaptive_ae_level\":";
  json += cameraAdaptiveToneAeLevel;
  json += ",";
  json += "\"adaptive_gainceiling\":\"";
  json += adaptiveToneGainCeilingName(cameraAdaptiveToneGainCeiling);
  json += "\",";
  json += "\"adaptive_settle_frames\":";
  json += cameraAdaptiveToneSettleFrames;
  json += ",";
  json += "\"adaptive_settle_delay_ms\":";
  json += cameraAdaptiveToneSettleDelayMs;
  json += ",";
  json += "\"adaptive_lock_discard_frames\":";
  json += cameraAdaptiveToneLockDiscardFrames;
  json += ",";
  json += "\"adaptive_lock_discard_delay_ms\":";
  json += cameraAdaptiveToneLockDiscardDelayMs;
  json += ",";
  json += "\"max_quality_available\":";
  json += cameraCapabilitiesReady ? "true" : "false";
  json += ",";
  json += "\"top_quality_available\":";
  json += cameraCapabilitiesReady ? "true" : "false";
  json += ",";
  json += "\"latest_photo_id\":";
  json += latestPhotoId;
  json += ",";
  json += "\"latest_jpeg_len\":";
  json += (uint32_t)latestJpegLen;
  json += ",";
  json += "\"event_id\":";
  json += (uint32_t)(nextEventId - 1);
  json += ",";
  json += "\"trigger_mode\":\"";
  json += triggerModeName();
  json += "\",";
  json += "\"button_pin\":";
  json += defaultButtonTriggerPin();
  json += ",";
  json += "\"button_pins\":";
  json += buttonPinsJson();
  json += ",";
  json += "\"button_active\":";
  json += buttonNowForStatus ? "true" : "false";
  json += ",";
  json += "\"button_active_pin\":";
  json += (int)buttonActiveGpio;
  json += ",";
  json += "\"touch_pad_pin\":";
  json += (int)defaultTouchTriggerPin();
  json += ",";
  json += "\"touch_pad_pins\":";
  json += touchPinsJson();
  json += ",";
  json += "\"touch_active_pin\":";
  json += (int)touchPadActiveGpio;
  json += ",";
  /* VISION_AUDIO_HARDCODED_TRIGGER_PIN_POOLS_HEALTH_V1 */
  json += "\"trigger_pin_conflict\":";
  json += triggerPinPoolsConflict() ? "true" : "false";
  json += ",";
  json += "\"trigger_active\":";
  json += (buttonNowForStatus || touchNowForStatus) ? "true" : "false";
  json += ",";
  json += "\"button_stable_active\":";
  json += (stablePhysicalButtonState == LOW) ? "true" : "false";
  json += ",";
  json += "\"touch_stable_active\":";
  json += (stableTouchPadState == LOW) ? "true" : "false";
  json += ",";
  json += "\"trigger_stable_active\":";
  json += (stableButtonState == LOW) ? "true" : "false";
  json += ",";
  json += "\"touch_raw\":";
  json += touchNowForStatus ? touchPadRaw : readTouchPadRaw();
  json += ",";
  json += "\"touch_baseline\":";
  json += touchPadBaseline;
  json += ",";
  json += "\"touch_threshold\":";
  json += touchPadThreshold;
  json += ",";
  json += "\"touch_threshold_percent\":";
  json += touchPadThresholdPercent;
  json += ",";
  json += "\"touch_ready\":";
  json += touchPadReady ? "true" : "false";
  json += ",";
  json += "\"touch_active\":";
  json += touchNowForStatus ? "true" : "false";
  json += ",";
  json += "\"touch_supported\":";
#if VISIONCAM_TOUCH_SUPPORTED
  json += "true";
#else
  json += "false";
#endif
  json += ",";
  json += "\"touch_lower_threshold\":";
  json += (unsigned long)touchPadLowerThreshold;
  json += ",";
  json += "\"touch_upper_threshold\":";
  json += (unsigned long)touchPadUpperThreshold;
  json += ",";
  json += "\"touch_activation_delta\":";
  json += (unsigned long)touchPadActivationDelta;
  json += ",";
  json += "\"touch_activation_delta_override\":";
  json += (unsigned long)touchPadActivationDeltaOverride;
  json += ",";
  json += "\"touch_delta\":";
  json += (unsigned long)touchPadDelta;
  json += ",";
  json += "\"touch_min_delta\":";
  json += (unsigned long)touchPadMinDelta;
  json += ",";
  json += "\"touch_direction\":\"";
  json += touchDirectionName();
  json += "\",";
  json += "\"touch_calibration_loaded\":";
  json += touchPadCalibrationLoaded ? "true" : "false";
  json += ",";
  json += "\"touch_calibration_saved\":";
  json += touchPadCalibrationSaved ? "true" : "false";
  json += ",";
  json += "\"touch_calibration_save_count\":";
  json += (unsigned long)touchPadCalibrationSaveCount;
  json += ",";
  json += "\"touch_pin_states\":";
  json += touchPinStatesJson();
  json += ",";
  json += "\"free_heap\":";
  json += ESP.getFreeHeap();
  json += ",";
  json += "\"psram\":";
  json += psramFound() ? "true" : "false";
  json += ",";
  json += "\"clients\":";
  json += WiFi.softAPgetStationNum();
  json += ",";
  json += "\"ap_channel\":";
  json += WiFi.channel();
  json += ",";
  json += "\"ap_channel_configured\":";
  json += wifiApChannel;
  json += ",";
  json += "\"ap_channels\":[1,6,11],";
  json += "\"ap_bandwidth_mhz\":";
  json += actualWifiApBandwidthMhz();
  json += ",";
  json += "\"ap_bandwidth_config_mhz\":";
  json += wifiApBandwidthMhz;
  json += ",";
  json += "\"ap_bandwidth_mode\":\"";
  json += wifiApBandwidthModeName();
  json += "\",";
  json += "\"ap_force_20mhz\":";
  json += (wifiApBandwidthMhz == 20) ? "true" : "false";
  json += ",";
  json += "\"ap_reconfigure_pending\":";
  json += wifiApReconfigurePending ? "true" : "false";
  json += ",";
  json += "\"ap_station_rssi_min\":";
  json += softApMinStationRssi();
  json += ",";
  json += "\"trigger_held_ms\":";
  json += (unsigned long)triggerHeldMsForStatus();
  json += ",";
  json += "\"trigger_waiting_release\":";
  json += triggerWaitingForReleaseForStatus() ? "true" : "false";
  json += ",";
  json += "\"uptime_ms\":";
  json += millis();
  json += "}";
  return json;
}

void sendJson(const String &json) {
  sendCorsHeaders();
  BatteryPowerState previousPowerState = batteryBeginPowerState(BATTERY_POWER_HTTP);
  server.send(200, "application/json", json);
  batteryEndPowerState(previousPowerState);
}

void handleRoot() {
  markActivity();

  String html = "<html><body>";
  html += "<h2>VisionCam ESP32</h2>";
  html += "<p>Board: ";
  html += BOARD_NAME;
  html += "</p><p>Use the Android app at ";
  html += AP_SSID;
  html += " / http://192.168.4.1</p>";
  html += "<ul>";
  html += "<li><a href='/health'>/health</a></li>";
  html += "<li><a href='/battery'>/battery</a> (LiPo voltage/percent, state-current runtime, voltage trend)</li>";
  html += "<li><a href='/capture.jpg'>/capture.jpg</a></li>";
  html += "<li><a href='/latest.jpg'>/latest.jpg</a></li>";
  html += "<li>/event?after=0</li>";
  html += "<li>/config?sleep_mode=moderate|off|deep&amp;idle_ms=300000 (saved in NVS)</li>";
  html += "<li>/config?power_countdown_ms=300000 (0 disables; countdown starts at last button/touch press; saved in NVS)</li>";
  html += "<li>/config?wifi_tx_power_dbm=1&amp;wifi_power_save=auto|none|min|max</li>";
  html += "<li>/config?ap_channel=1|6|11&amp;ap_bandwidth_mhz=20|auto (saved; AP briefly restarts if changed)</li>";
  html += "<li>/config?camera_profile=tiny|low|medium|high|max (x still aliases to low)</li>";
  html += "<li>/config?orientation=normal|upside_down|hmirror|vflip (firmware-side inversion fix)</li>";
  html += "<li>/config?reliable_capture=1&amp;candidate_count=4&amp;candidate_delay_ms=70 (keep best JPEG among several candidates)</li>";
  html += "<li>/config?capture_light=1&amp;light_warmup_ms=250 (optional flash/assist LED on boards with FLASH_LED_PIN)</li>";
  html += "<li>/config?adaptive_tone=1&amp;adaptive_gainceiling=8x&amp;adaptive_ae_level=1 (auto-calibrate tone on first capture after boot)</li>";
  html += "<li>/config?adaptive_lock=0&amp;adaptive_recalibrate_each_capture=1 (saved in NVS by persist-adaptive patch)</li>";
  html += "<li>/capture.jpg?adaptive_recalibrate=1 (force tone recalibration for changed lighting)</li>";
  /* VISIONCAM_OV5640_AF_COMPAT_ROOT_LINK_V1 */
  html += "<li>/focus?mode=continuous|single|status and /config?ov5640_af=1|0 (OV5640 autofocus)</li>";
  /* VISIONCAM_OV5640_AF_LIVE_STATUS_ROOT_LINK_V1 */
  html += "<li>/focus?mode=single&amp;wait_ms=3000 reports is_focusing/focused/last_focus_result from OV5640 AF firmware status</li>";
  html += "<li><a href='/touch'>/touch</a> (touch-pad raw diagnostic)</li>";
  html += "<li><a href='/deviceLog'>/deviceLog</a> (persistent deep-sleep wake/device monitor log)</li>";
  html += "<li>/config?touch_threshold_percent=93&amp;touch_min_delta=8&amp;touch_activation_delta=0&amp;activation_delta=0&amp;touch_calibrate=1 (touch tuning; activation_delta alias accepted; stored in NVS and survives reboot)</li><li>/config?touch_timer_wake_ms=2000 (backup timer wake for deep-sleep touch power-on; 0 disables timer backup)</li>";
  html += "<li>/config?framesize=SVGA|UXGA|QXGA|QSXGA&amp;jpeg_quality=16 (lower JPEG quality number = better/larger)</li>";
  html += "<li>/capture.jpg?camera_profile=max</li>";
  html += "<li>Fresh still capture is enabled by default to avoid queued/stale frames.</li><li>/sleepNow</li>";
  html += "</ul>";
  html += "</body></html>";

  sendCorsHeaders();
  BatteryPowerState previousPowerState = batteryBeginPowerState(BATTERY_POWER_HTTP);
  server.send(200, "text/html", html);
  batteryEndPowerState(previousPowerState);
}

void handleHealth() {
  markActivity();
  sendJson(statusJson());
}

void handleBattery() {
  markActivity();
  sendJson(batteryStatusJson());
}

/* ESP_RECONNECT_EVENT_REPLAY_PATCH_V1:
 * /event includes boot_count + uptime_ms so the Android app can detect a new
 * ESP boot/session and replay queued boot/capture/send events without restart.
 */
void handleEvent() {
  markActivity();

  uint32_t afterId = 0;

  if (server.hasArg("after")) {
    afterId = (uint32_t)server.arg("after").toInt();
  }

  VisionEvent event;

  if (findEventAfter(afterId, event)) {
    String json = "{";
    json += "\"event_id\":";
    json += event.id;
    json += ",";
    json += "\"event_uptime_ms\":";
    json += event.ms;
    json += ",";
    json += "\"type\":\"";
    json += jsonEscape(event.type);
    json += "\",";
    json += "\"message\":\"";
    json += jsonEscape(event.message);
    json += "\",";
    json += "\"latest_photo_id\":";
    json += latestPhotoId;
    json += ",";
    json += "\"latest_jpeg_len\":";
    json += (uint32_t)latestJpegLen;
    json += ",";
    json += "\"boot_count\":";
    json += (unsigned long)deviceMonitorBootCount;
    json += ",";
    json += "\"uptime_ms\":";
    json += millis();
    json += "}";
    sendJson(json);
  } else {
    String json = "{";
    json += "\"event_id\":";
    json += (uint32_t)(nextEventId - 1);
    json += ",";
    json += "\"type\":\"none\",";
    json += "\"message\":\"\",";
    json += "\"latest_photo_id\":";
    json += latestPhotoId;
    json += ",";
    json += "\"latest_jpeg_len\":";
    json += (uint32_t)latestJpegLen;
    json += ",";
    json += "\"boot_count\":";
    json += (unsigned long)deviceMonitorBootCount;
    json += ",";
    json += "\"uptime_ms\":";
    json += millis();
    json += "}";
    sendJson(json);
  }
}

void sendLatestJpeg() {
  if (latestJpeg == nullptr || latestJpegLen == 0) {
    if (!captureToLatest()) {
      sendCorsHeaders();
      server.send(500, "text/plain", "capture failed");
      return;
    }
  }

  sendCorsHeaders();
  server.sendHeader("Content-Type", "image/jpeg");
  server.sendHeader("Content-Disposition", "inline; filename=visioncam.jpg");
  server.sendHeader("Connection", "close");
  server.setContentLength(latestJpegLen);
  server.send(200, "image/jpeg", "");

  WiFiClient client = server.client();
  client.setTimeout((uint32_t)VISIONCAM_HTTP_CLIENT_TIMEOUT_MS);
  client.setNoDelay(true);

  BatteryPowerState previousPowerState = batteryBeginPowerState(BATTERY_POWER_WIFI_TRANSFER);

  const size_t configuredChunk = (size_t)VISIONCAM_HTTP_SEND_CHUNK_SIZE;
  const size_t chunkSize = std::min((size_t)16384U, std::max((size_t)512U, configuredChunk));
  size_t sent = 0;
  uint8_t zeroWriteCount = 0;

  while (sent < latestJpegLen) {
    const size_t bytesLeft = latestJpegLen - sent;
    const size_t toWrite = std::min(chunkSize, bytesLeft);
    const size_t written = client.write(latestJpeg + sent, toWrite);

    if (written == 0) {
      zeroWriteCount++;

      if (!client.connected() || zeroWriteCount >= 25) {
        break;
      }

      delay(2);
      continue;
    }

    sent += written;
    zeroWriteCount = 0;
    delay(0);
  }

  batteryEndPowerState(previousPowerState);

  if (sent != latestJpegLen) {
    deviceMonitorLogf("wifi", "jpeg transfer interrupted: sent=%u len=%u",
                      (unsigned int)sent,
                      (unsigned int)latestJpegLen);
  }
}

void handleCaptureJpg() {
  markActivity();

  bool changedCamera = applyCameraConfigArgsFromRequest();
  applyTouchConfigArgsFromRequest();
  /* VISIONCAM_OV5640_AF_COMPAT_CAPTURE_ARGS_V1 */
  applyOv5640AfRequestArgs();

  if (changedCamera) {
    applyCameraRuntimeSettings();
    clearLatestJpeg();
  }

  if (!captureToLatest()) {
    sendCorsHeaders();
    server.send(500, "text/plain", "capture failed");
    return;
  }

  sendLatestJpeg();
}

void handleLatestJpg() {
  markActivity();
  sendLatestJpeg();
}

void applyCameraRuntimeSettings() {
  clampCameraTweakValues();
  enforceCameraMemoryLimits();

  sensor_t *sensor = esp_camera_sensor_get();

  if (sensor != nullptr) {
    if (sensor->set_framesize != nullptr) sensor->set_framesize(sensor, currentFrameSize);
    if (sensor->set_quality != nullptr) sensor->set_quality(sensor, jpegQuality);

    if (sensor->set_brightness != nullptr) sensor->set_brightness(sensor, cameraBrightness);
    if (sensor->set_contrast != nullptr) sensor->set_contrast(sensor, cameraContrast);
    if (sensor->set_saturation != nullptr) sensor->set_saturation(sensor, cameraSaturation);
    if (sensor->set_sharpness != nullptr) sensor->set_sharpness(sensor, cameraSharpness);
    if (sensor->set_ae_level != nullptr) sensor->set_ae_level(sensor, cameraAeLevel);
    if (sensor->set_whitebal != nullptr) sensor->set_whitebal(sensor, cameraWhitebal);
    if (sensor->set_awb_gain != nullptr) sensor->set_awb_gain(sensor, cameraAwbGain);
    if (sensor->set_exposure_ctrl != nullptr) sensor->set_exposure_ctrl(sensor, cameraExposureCtrl);
    if (sensor->set_aec2 != nullptr) sensor->set_aec2(sensor, cameraAec2);
    if (sensor->set_gain_ctrl != nullptr) sensor->set_gain_ctrl(sensor, cameraGainCtrl);
    if (sensor->set_gainceiling != nullptr) sensor->set_gainceiling(sensor, cameraGainCeiling);
    if (sensor->set_bpc != nullptr) sensor->set_bpc(sensor, cameraBpc);
    if (sensor->set_wpc != nullptr) sensor->set_wpc(sensor, cameraWpc);
    if (sensor->set_raw_gma != nullptr) sensor->set_raw_gma(sensor, cameraRawGma);
    if (sensor->set_lenc != nullptr) sensor->set_lenc(sensor, cameraLenc);
    if (sensor->set_hmirror != nullptr) sensor->set_hmirror(sensor, cameraHmirror);
    if (sensor->set_vflip != nullptr) sensor->set_vflip(sensor, cameraVflip);

    /* VISIONCAM_ADAPTIVE_TONE_PATCH_V1: preserve boot-calibrated lock after normal profile settings. */
    if (cameraAdaptiveToneEnabled != 0 && cameraAdaptiveToneCalibrated && cameraAdaptiveToneLockAfterAuto != 0) {
      applyAdaptiveToneLockedSensorSettings(sensor);
    }
  }
}

void applySleepMode() {
  if (sleepMode == SLEEP_OFF) {
    Serial.println("Sleep mode OFF: Wi-Fi power save follows configured Wi-Fi PS setting.");
  } else {
    /*
     * AP mode cannot enter full light sleep while remaining instantly reachable.
     * The Wi-Fi PS setting can be auto/min/max/none; auto follows sleep_mode.
     */
    Serial.println("Sleep mode MODERATE/DEEP-IDLE while awake: applying configured Wi-Fi power save.");
  }

  applyWiFiPowerSettings();
  batterySwitchToIdlePowerState();
}


void handleConfig() {
  markActivity();

  bool changedCamera = applyCameraConfigArgsFromRequest();
  applyTouchConfigArgsFromRequest();
  /* VISION_AUDIO_POWER_COUNTDOWN_CAMERA_WIFI_TTS_V1: phone-configured auto-off/Wi-Fi power. */
  /* VISIONCAM_OV5640_AF_COMPAT_CONFIG_ARGS_V1 */
  applyOv5640AfRequestArgs();
  applyPowerSaveConfigArgsFromRequest();
  applyWifiApConfigArgsFromRequest();

  bool sleepSettingsChanged = false;

  if (server.hasArg("sleep_mode") ||
      server.hasArg("deep_idle") ||
      server.hasArg("deep_sleep")) {
    String mode;

    if (server.hasArg("sleep_mode")) {
      mode = server.arg("sleep_mode");
      mode.toLowerCase();
      mode.trim();

      if (mode == "off") {
        sleepMode = SLEEP_OFF;
        sleepSettingsChanged = true;
      } else if (mode == "moderate") {
        sleepMode = SLEEP_MODERATE;
        sleepSettingsChanged = true;
      } else if (mode == "deep" || mode == "deep_idle" || mode == "deep-idle") {
        sleepMode = SLEEP_DEEP_IDLE;
        sleepSettingsChanged = true;
      }
    } else {
      bool deepEnabled = parseBoolLike(
        server.hasArg("deep_idle") ? server.arg("deep_idle") : server.arg("deep_sleep"),
        true);
      sleepMode = deepEnabled ? SLEEP_DEEP_IDLE : SLEEP_MODERATE;
      sleepSettingsChanged = true;
    }

    applySleepMode();
  }

  if (server.hasArg("idle_ms") ||
      server.hasArg("deep_idle_ms") ||
      server.hasArg("deep_sleep_ms")) {
    String value =
      server.hasArg("idle_ms") ? server.arg("idle_ms") :
      server.hasArg("deep_idle_ms") ? server.arg("deep_idle_ms") :
      server.arg("deep_sleep_ms");

    long requested = value.toInt();
    if (requested < (long)DEEP_IDLE_TIMEOUT_MIN_MS) {
      requested = (long)DEEP_IDLE_TIMEOUT_MIN_MS;
    }
    if (requested > (long)DEEP_IDLE_TIMEOUT_MAX_MS) {
      requested = (long)DEEP_IDLE_TIMEOUT_MAX_MS;
    }

    deepIdleTimeoutMs = (uint32_t)requested;
    sleepSettingsChanged = true;
    deviceMonitorLogf("config", "deep_idle_timeout_ms=%lu",
                      (unsigned long)deepIdleTimeoutMs);
  }

  if (sleepSettingsChanged) {
    savePowerSaveSettings();
  }

  if (changedCamera) {
    applyCameraRuntimeSettings();
    clearLatestJpeg();
  }

  sendJson(statusJson());
}

uint32_t touchDeepSleepWakeThresholdCandidate() {
  uint32_t lower = touchPadLowerThreshold > 0 ? touchPadLowerThreshold : touchPadThreshold;
  uint32_t upper = touchPadUpperThreshold;
#if TOUCH_PAD_DEEP_SLEEP_WAKE_THRESHOLD_MODE == 3
  return touchPadActivationDelta;
#elif TOUCH_PAD_DEEP_SLEEP_WAKE_THRESHOLD_MODE == 2
  return upper > 0 ? upper : lower;
#elif TOUCH_PAD_DEEP_SLEEP_WAKE_THRESHOLD_MODE == 1
  return lower;
#else
#if TOUCH_PAD_DIRECTION == 2
  return upper > 0 ? upper : lower;
#elif TOUCH_PAD_DIRECTION == 1
  return lower;
#else
  if (touchPadActive && !touchPadLastWentLower && upper > 0) return upper;
  return lower;
#endif
#endif
}

bool prepareTouchWakeupSource() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED && TOUCH_PAD_DEEP_SLEEP_WAKE
  if (!touchPadReady && !loadTouchPadCalibration()) {
    deviceMonitorLog("sleep", "touch wake not enabled: no saved calibration; call /config?touch_calibrate=1");
    Serial.println("Deep sleep touch wake not enabled: no saved touch calibration. Release the pad and call /config?touch_calibrate=1 before sleeping.");
    return false;
  }

  if (touchPadReady && !touchPadCalibrationSaved) {
    saveTouchPadCalibration();
  }

  bool activeBeforeSleep = touchPadIsActive();
  int8_t wakeTouchPin = defaultTouchTriggerPin();
  uint32_t wakeThreshold = touchDeepSleepWakeThresholdCandidate();
  deviceMonitorLastTouchPin = wakeTouchPin;
  deviceMonitorLastTouchThreshold = (int32_t)wakeThreshold;

  if (wakeTouchPin < 0 || wakeThreshold == 0) {
    deviceMonitorLogf("sleep", "touch wake not enabled: invalid pin/threshold pin=%d threshold=%lu ready=%u",
                      wakeTouchPin, (unsigned long)wakeThreshold, touchPadReady ? 1U : 0U);
    return false;
  }

  uint16_t wakeThreshold16 = (wakeThreshold > 65535UL) ? 65535U : (uint16_t)wakeThreshold;
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
  touchSleepWakeUpEnable((uint8_t)wakeTouchPin, wakeThreshold16);
  esp_err_t err = esp_sleep_enable_touchpad_wakeup();
  deviceMonitorLastTouchErr = (int32_t)err;

  if (err == ESP_OK) {
    deviceMonitorLastSleepWakeMask |= 0x02U;
    deviceMonitorLogf("sleep", "touch wake enabled GPIO%d threshold=%u mode=%d baseline=%lu lower=%lu upper=%lu raw=%lu delta=%lu active_now=%u went_lower=%u wake_hold_ms=%lu pool=[%s]",
                      wakeTouchPin,
                      (unsigned int)wakeThreshold16,
                      (int)TOUCH_PAD_DEEP_SLEEP_WAKE_THRESHOLD_MODE,
                      (unsigned long)touchPadBaseline,
                      (unsigned long)touchPadLowerThreshold,
                      (unsigned long)touchPadUpperThreshold,
                      (unsigned long)touchPadRaw,
                      (unsigned long)touchPadDelta,
                      activeBeforeSleep ? 1U : 0U,
                      touchPadLastWentLower ? 1U : 0U,
                      (unsigned long)touchPowerWakeHoldMs,
                      touchPinsCsv().c_str());
    return true;
  }

  deviceMonitorLogf("sleep", "touch wake enable FAILED err=%d/%s GPIO%d threshold=%u",
                    (int)err, espErrLabel((int32_t)err), wakeTouchPin, (unsigned int)wakeThreshold16);
  return false;
#else
  deviceMonitorLog("sleep", "touch wake disabled/unsupported in this build");
  Serial.println("Touch trigger is active while awake/moderate-sleep. Deep-sleep touch wake is disabled in this build.");
  return false;
#endif
#else
  return false;
#endif
}


/* VISION_AUDIO_TOUCH_DEEP_SLEEP_TIMER_BACKUP_WAKE_V1
 * RTC timer backup for touch deep-sleep wake. This intentionally does not
 * replace real touch wake; it only gives the firmware a chance to sample the
 * saved touch baseline if the chip/core failed to wake on touch.
 */
bool prepareTouchTimerBackupWakeupSource() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED && TOUCH_PAD_POWER_SLEEP_ENABLE && TOUCH_PAD_DEEP_SLEEP_TIMER_BACKUP_WAKE
  if (touchPowerTimerWakeMs == 0) {
    deviceMonitorLog("sleep", "touch timer backup wake disabled by touch_timer_wake_ms=0");
    return false;
  }

  if (!touchPadReady && !loadTouchPadCalibration()) {
    deviceMonitorLog("sleep", "touch timer backup wake not enabled: no saved calibration");
    return false;
  }

  uint32_t intervalMs = touchPowerTimerWakeMs;

  if (intervalMs < (uint32_t)TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MIN_MS) {
    intervalMs = (uint32_t)TOUCH_PAD_DEEP_SLEEP_TIMER_WAKE_MIN_MS;
  }

  if (intervalMs > 60000UL) {
    intervalMs = 60000UL;
  }

  esp_err_t err = esp_sleep_enable_timer_wakeup((uint64_t)intervalMs * 1000ULL);

  if (err == ESP_OK) {
    deviceMonitorLastSleepWakeMask |= 0x04U;
    deviceMonitorLogf("sleep", "touch timer backup wake enabled interval_ms=%lu baseline=%lu lower=%lu upper=%lu wake_hold_ms=%lu",
                      (unsigned long)intervalMs,
                      (unsigned long)touchPadBaseline,
                      (unsigned long)touchPadLowerThreshold,
                      (unsigned long)touchPadUpperThreshold,
                      (unsigned long)touchPowerWakeHoldMs);
    return true;
  }

  deviceMonitorLogf("sleep", "touch timer backup wake enable FAILED err=%d/%s interval_ms=%lu",
                    (int)err, espErrLabel((int32_t)err), (unsigned long)intervalMs);
  return false;
#endif
#endif

  return false;
}

bool prepareButtonWakeupSource() {
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  int8_t wakeButtonPin = defaultButtonTriggerPin();
  deviceMonitorLastButtonPin = wakeButtonPin;

  if (wakeButtonPin < 0) {
    deviceMonitorLog("sleep", "button EXT0 wake not enabled: no button pin");
    return false;
  }

  pinMode((uint8_t)wakeButtonPin, INPUT_PULLUP);
  rtc_gpio_pullup_en((gpio_num_t)wakeButtonPin);
  rtc_gpio_pulldown_dis((gpio_num_t)wakeButtonPin);

  esp_err_t err = esp_sleep_enable_ext0_wakeup((gpio_num_t)wakeButtonPin, 0);
  deviceMonitorLastButtonErr = (int32_t)err;

  if (err == ESP_OK) {
    deviceMonitorLastSleepWakeMask |= 0x01U;
    deviceMonitorLogf("sleep", "button EXT0 wake enabled GPIO%d runtime_pool=[%s]", wakeButtonPin, buttonPinsCsv().c_str());
    return true;
  }

  deviceMonitorLogf("sleep", "button EXT0 wake enable FAILED err=%d/%s GPIO%d; touch may have priority on this chip/core",
                    (int)err, espErrLabel((int32_t)err), wakeButtonPin);
  return false;
#else
  return false;
#endif
}

void prepareButtonWakeup() {
  deviceMonitorLastSleepWakeMask = 0;
  deviceMonitorLastButtonPin = -1;
  deviceMonitorLastTouchPin = -1;
  deviceMonitorLastTouchThreshold = 0;
  deviceMonitorLastButtonErr = 0;
  deviceMonitorLastTouchErr = 0;

  bool touchWakeEnabled = false;
  bool buttonWakeEnabled = false;
  bool touchTimerWakeEnabled = false;

#if TOUCH_PAD_WAKE_PRIORITY_OVER_BUTTON
  touchWakeEnabled = prepareTouchWakeupSource();
  buttonWakeEnabled = prepareButtonWakeupSource();
#else
  buttonWakeEnabled = prepareButtonWakeupSource();
  touchWakeEnabled = prepareTouchWakeupSource();
#endif

  touchTimerWakeEnabled = prepareTouchTimerBackupWakeupSource();

  if (!touchWakeEnabled && !buttonWakeEnabled && !touchTimerWakeEnabled) {
    deviceMonitorLog("sleep", "WARNING: no deep-sleep wake source enabled");
  }
}


/* VISION_AUDIO_TOUCH_DEEP_SLEEP_TIMER_BACKUP_WAKE_V1
 * Re-enter sleep quickly when a wake-confirmation check fails before camera,
 * Wi-Fi AP, or HTTP server startup. This keeps the timer-backup wake path from
 * wasting power on full startup when the pad is not being held.
 */
void reEnterDeepSleepAfterRejectedWake(const char *reason) {
  batteryUpdatePowerAccounting();
  deviceMonitorLogf("sleep", "re-entering deep sleep before camera/WiFi startup: %s", reason ? reason : "wake rejected");

  if (PWDN_GPIO_NUM >= 0) {
    pinMode(PWDN_GPIO_NUM, OUTPUT);
    digitalWrite(PWDN_GPIO_NUM, HIGH);
  }

  prepareButtonWakeup();
  Serial.flush();
  delay(10);
  esp_deep_sleep_start();
}

void enterDeepSleepNow() {
  batteryUpdatePowerAccounting();

  if (!sleepEventQueuedForCurrentPowerOff) {
    queueDevicePowerOffEvent("device turned off");
  }

  deviceMonitorLog("sleep", "entering deep sleep; configuring touch wake before button EXT0");

  if (FLASH_LED_PIN >= 0) {
    digitalWrite(FLASH_LED_PIN, LOW);
  }

  clearLatestJpeg();
  powerDownCameraHardware("deep sleep");

  prepareButtonWakeup();

  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(150);
  deviceMonitorLog("sleep", "Wi-Fi off; calling esp_deep_sleep_start");
  Serial.flush();
  delay(50);
  esp_deep_sleep_start();
}


void handleSleepNow() {
  sendJson("{\"ok\":true,\"sleep\":\"deep\"}");
  requestDeepSleep("HTTP sleepNow", 250UL);
}


void handleClear() {
  markActivity();
  clearLatestJpeg();
  enqueueEvent("clear", "cleared by HTTP");
  sendJson(statusJson());
}

void handleNotFound() {
  sendCorsHeaders();
  server.send(404, "text/plain", "not found");
}

bool initCameraDriver(framesize_t initFrameSize, int initJpegQuality, const char *stageLabel) {
  /* VISION_AUDIO_POWER_COUNTDOWN_CAMERA_WIFI_TTS_V1: wake camera hardware before driver init. */
  if (PWDN_GPIO_NUM >= 0) {
    pinMode(PWDN_GPIO_NUM, OUTPUT);
    digitalWrite(PWDN_GPIO_NUM, LOW);
    delay(20);
  }

  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;

  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;

  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
#else
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
#endif

  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = VISIONCAM_XCLK_FREQ_HZ;
  config.pixel_format = PIXFORMAT_JPEG;

  if (psramFound()) {
    config.frame_size = initFrameSize;
    config.jpeg_quality = clampIntValue(initJpegQuality, VISIONCAM_JPEG_QUALITY_MIN, VISIONCAM_JPEG_QUALITY_MAX);
#if VISIONCAM_FRESH_CAPTURE_MODE
    /*
     * Single-buffer still mode: every /capture.jpg call waits for a new frame.
     * This removes the visible "old frame" delay caused by continuous capture
     * queues while keeping PSRAM available for high resolutions.
     */
    config.fb_count = 1;
#else
    config.fb_count = 2;
#endif
    config.fb_location = CAMERA_FB_IN_PSRAM;
  } else {
    config.frame_size = highestFrameSizeAtOrBelow(VISIONCAM_NO_PSRAM_FRAMESIZE);
    config.jpeg_quality = VISIONCAM_NO_PSRAM_JPEG_QUALITY;
    config.fb_count = 1;
    config.fb_location = CAMERA_FB_IN_DRAM;
  }

  cameraFrameBufferCount = config.fb_count;

#if !VISIONCAM_FRESH_CAPTURE_MODE
#if defined(CAMERA_GRAB_LATEST)
  config.grab_mode = CAMERA_GRAB_LATEST;
#endif
#endif

  esp_err_t err = esp_camera_init(&config);

  if (err != ESP_OK) {
    Serial.printf("Camera init failed during %s at %s with error 0x%x\n",
                  stageLabel,
                  frameSizeName(config.frame_size).c_str(),
                  err);
    return false;
  }

  cameraInitFrameSize = config.frame_size;
  cameraFrameBufferCount = config.fb_count;
  cameraDriverInitialized = true;
  resetAdaptiveToneCalibration();

  Serial.printf("Camera driver initialized during %s: init_frame=%s, jpeg_quality=%d, fresh=%s, fb_count=%u\n",
                stageLabel,
                frameSizeName(cameraInitFrameSize).c_str(),
                config.jpeg_quality,
#if VISIONCAM_FRESH_CAPTURE_MODE
                "yes",
#else
                "no",
#endif
                (unsigned int)cameraFrameBufferCount);

  return true;
}

bool initCameraDriverAtOrBelow(framesize_t preferredFrameSize, int initJpegQuality, const char *stageLabel) {
  int startIndex = frameSizeIndex(preferredFrameSize);

  if (startIndex < 0) {
    startIndex = frameSizeIndex(VISIONCAM_SENSOR_PROBE_FRAMESIZE);
  }

  if (startIndex < 0) {
    startIndex = (int)FRAME_SIZE_TABLE_COUNT - 1;
  }

  for (int i = startIndex; i >= 0; i--) {
    framesize_t candidate = FRAME_SIZE_TABLE[i].size;

    if (!psramFound()) {
      uint32_t candidatePixels = frameSizePixels(candidate);
      uint32_t noPsramPixels = frameSizePixels(VISIONCAM_NO_PSRAM_FRAMESIZE);

      if (noPsramPixels > 0 && candidatePixels > noPsramPixels) {
        continue;
      }
    }

    if (initCameraDriver(candidate, initJpegQuality, stageLabel)) {
      return true;
    }

    esp_camera_deinit();
    delay(80);
  }

  return false;
}

bool initCamera() {
  /*
   * Pass 1: boot at a safe resolution so we can read the real sensor PID.
   * Pass 2: re-init with a frame buffer sized for the detected max usable still
   * resolution. The active profile can still be tiny/low/medium/high after that, but the
   * buffer is large enough to switch to max at runtime.
   */
  framesize_t probeFrameSize = VISIONCAM_SENSOR_PROBE_FRAMESIZE;
  int probeJpegQuality = VISIONCAM_SENSOR_PROBE_JPEG_QUALITY;

  if (!initCameraDriverAtOrBelow(probeFrameSize, probeJpegQuality, "sensor-probe")) {
    Serial.println("Camera probe init failed.");
    return false;
  }

  detectCameraSensorCapabilities();

  framesize_t preferredMaxFrameSize = detectedMaxFrameSize;
  int maxBufferJpegQuality = VISIONCAM_MAX_JPEG_QUALITY;

  esp_camera_deinit();
  delay(120);

  if (!initCameraDriverAtOrBelow(preferredMaxFrameSize, maxBufferJpegQuality, "max-buffer")) {
    Serial.println("Camera max-buffer init failed.");
    return false;
  }

  detectCameraSensorCapabilities();

  /*
   * If the max-buffer pass had to fall back to a smaller frame size, treat that
   * as the actual usable max for proportional profile calculations.
   */
  uint32_t initPixels = frameSizePixels(cameraInitFrameSize);

  if (initPixels > 0 && (detectedMaxPixels == 0 || initPixels < detectedMaxPixels)) {
    detectedMaxFrameSize = cameraInitFrameSize;
    detectedMaxPixels = initPixels;
  }

  if (!cameraConfigExplicitlySet) {
    setConfiguredDefaultCameraProfileValues();
  } else {
    /*
     * Preserve any profile chosen before the first lazy camera init, but now
     * that the real sensor max is known, recompute proportional profile size.
     * Custom frame/tuning values are left untouched.
     */
    CameraProfile requestedProfile = cameraProfile;
    if (requestedProfile == CAMERA_PROFILE_TINY) {
      setTinyCameraProfileValues();
    } else if (requestedProfile == CAMERA_PROFILE_LOW) {
      setLowCameraProfileValues();
    } else if (requestedProfile == CAMERA_PROFILE_MEDIUM) {
      setMediumCameraProfileValues();
    } else if (requestedProfile == CAMERA_PROFILE_HIGH) {
      setHighCameraProfileValues();
    } else if (requestedProfile == CAMERA_PROFILE_MAX) {
      setMaxCameraProfileValues();
    } else {
      clampCameraTweakValues();
      enforceCameraMemoryLimits();
    }
  }

  applyCameraRuntimeSettings();

  /* VISIONCAM_OV5640_AF_COMPAT_INITCALL_V1 */
  initOv5640Autofocus(false);

  Serial.printf("Camera initialized. Sensor=%s PID=0x%04x max=%s active=%s jpeg_quality=%d profile=%s orientation=%s hmirror=%d vflip=%d fresh=%s fb_count=%u\n",
                detectedSensorName.c_str(),
                (unsigned int)detectedSensorPid,
                frameSizeName(detectedMaxFrameSize).c_str(),
                frameSizeName(currentFrameSize).c_str(),
                jpegQuality,
                cameraProfileName().c_str(),
                cameraOrientationName().c_str(),
                cameraHmirror,
                cameraVflip,
#if VISIONCAM_FRESH_CAPTURE_MODE
                "yes",
#else
                "no",
#endif
                (unsigned int)cameraFrameBufferCount);

  return true;
}

uint8_t visionCamApChannel() {
  return (uint8_t)normalizeWifiApChannel(wifiApChannel, (int)VISIONCAM_AP_CHANNEL);
}

uint8_t visionCamApMaxClients() {
  return (uint8_t)clampIntValue((int)VISIONCAM_AP_MAX_CLIENTS, 1, 4);
}

void startAccessPoint() {
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(apIp, apGateway, apSubnet);

  const uint8_t apChannel = visionCamApChannel();
  const uint8_t apMaxClients = visionCamApMaxClients();

  bool ok = WiFi.softAP(AP_SSID, AP_PASS, apChannel, false, apMaxClients);

  applyWifiApBandwidthSetting();

  if (!ok) {
    Serial.println("Wi-Fi AP start failed.");
  }

  delay(VISIONCAM_AP_START_SETTLE_MS);

  /* VISION_AUDIO_POWER_COUNTDOWN_CAMERA_WIFI_TTS_V1: apply saved TX power/PS after AP start. */
  applyWiFiPowerSettings();

  Serial.print("AP SSID: ");
  Serial.println(AP_SSID);
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());
  Serial.printf("AP channel/max clients: %u/%u\n",
                (unsigned int)apChannel,
                (unsigned int)apMaxClients);
  Serial.printf("AP bandwidth mode/actual MHz: %s/%d\n",
                wifiApBandwidthModeName().c_str(),
                actualWifiApBandwidthMhz());
}

void startHttpServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/health", HTTP_GET, handleHealth);
  server.on("/battery", HTTP_GET, handleBattery);
  server.on("/touch", HTTP_GET, handleTouchDebug);
  server.on("/deviceLog", HTTP_GET, handleDeviceLog);
  server.on("/event", HTTP_GET, handleEvent);
  server.on("/capture.jpg", HTTP_GET, handleCaptureJpg);
  server.on("/latest.jpg", HTTP_GET, handleLatestJpg);
  server.on("/config", HTTP_GET, handleConfig);
  /* VISIONCAM_OV5640_AF_COMPAT_ROUTE_V1 */
  server.on("/focus", HTTP_GET, handleFocus);
  server.on("/sleepNow", HTTP_GET, handleSleepNow);
  server.on("/clear", HTTP_GET, handleClear);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("HTTP server started.");
}

void finalizeTapSequence() {
  if (tapCount == 0) {
    return;
  }

  uint8_t count = tapCount;
  tapCount = 0;

  markActivity();

  if (count == 1) {
    bool ok = captureToLatest();

    if (ok) {
      enqueueEvent("capture", "photo ready");
    } else {
      enqueueEvent("capture_error", "camera capture failed");
    }
  } else if (count == 2) {
    enqueueEvent("repeat", "double tap");
  } else if (count == 3) {
    clearLatestJpeg();
    enqueueEvent("clear", "triple tap");
  } else {
    enqueueEvent("cancel", "quad tap");
  }
}

void handleButton() {
  uint32_t now = millis();
  bool previousStablePhysicalButtonState = stablePhysicalButtonState;
  bool previousStableTouchPadState = stableTouchPadState;

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BUTTON || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  bool buttonReading = physicalButtonIsActive() ? LOW : HIGH;
  updateDebouncedTriggerSource(buttonReading,
                               rawPhysicalButtonState,
                               stablePhysicalButtonState,
                               lastPhysicalButtonDebounceMs,
                               now);
#else
  rawPhysicalButtonState = HIGH;
  stablePhysicalButtonState = HIGH;
#endif

#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
  if (touchPadBootAutoCalibrationSuppressTouchInput()) {
    /*
     * Boot auto-calibration is pending/running. Keep capacitive touch from
     * acting as a trigger or 5 s power-off hold until the per-boot baseline is
     * refreshed. Physical button handling above remains active.
     */
    rawTouchPadState = HIGH;
    stableTouchPadState = HIGH;
    lastTouchPadDebounceMs = now;
  } else {
    bool touchReading = touchPadIsActive() ? LOW : HIGH;
    updateDebouncedTriggerSource(touchReading,
                                 rawTouchPadState,
                                 stableTouchPadState,
                                 lastTouchPadDebounceMs,
                                 now);
  }
#else
  rawTouchPadState = HIGH;
  stableTouchPadState = HIGH;
#endif

  if (stablePhysicalButtonState == LOW && previousStablePhysicalButtonState != LOW) {
    markPowerCountdownInput("push button");
  }

  if (stableTouchPadState == LOW && previousStableTouchPadState != LOW) {
    markPowerCountdownInput("touch pad");
  }

  bool reading = readDebouncedTriggerVirtualLevel();
  rawButtonState = reading;

  handleTouchPadPowerHold(now);
  handleButtonPowerHold(now);

  if (deepSleepRequestPending) {
    return;
  }

  if (triggerGestureBootGuardActive(now)) {
    if (reading == LOW) {
      triggerGestureInhibitUntilRelease = true;
    }
    resetTriggerGestureRecognition(now);
    return;
  }

  if (triggerGestureInhibitUntilRelease) {
    if (reading == HIGH) {
      triggerGestureInhibitUntilRelease = false;
      Serial.println("Touch wake gesture inhibit cleared after trigger release.");
    } else {
      stableButtonState = HIGH;
      rawButtonState = HIGH;
      lastDebounceMs = now;
      pressStartMs = 0;
      longPressAlreadySent = false;
      touchLongPressPendingUntilRelease = false;
      buttonLongPressPendingUntilRelease = false;
      tapCount = 0;
      return;
    }
  }

  if (reading != stableButtonState) {
    stableButtonState = reading;
    lastDebounceMs = now;

    if (stableButtonState == LOW) {
      pressStartMs = now;
      longPressAlreadySent = false;
    } else {
      uint32_t pressDuration = now - pressStartMs;

      if (touchLongPressPendingUntilRelease || buttonLongPressPendingUntilRelease) {
        touchLongPressPendingUntilRelease = false;
        buttonLongPressPendingUntilRelease = false;
        markActivity();
        enqueueEvent("send", "long press");
      } else if (!longPressAlreadySent && pressDuration < LONG_PRESS_MS) {
        tapCount++;
        lastReleaseMs = now;
      }

      longPressAlreadySent = false;
    }
  }

  if (stableButtonState == LOW &&
      !longPressAlreadySent &&
      (now - pressStartMs) >= LONG_PRESS_MS) {
    longPressAlreadySent = true;
    tapCount = 0;

#if TOUCH_PAD_POWER_SLEEP_ENABLE
    bool touchOnlyLongPress = (stableTouchPadState == LOW && stablePhysicalButtonState != LOW);
#else
    bool touchOnlyLongPress = false;
#endif

    bool physicalOnlyLongPress = (stablePhysicalButtonState == LOW && stableTouchPadState != LOW);

    if (touchOnlyLongPress) {
      /*
       * Avoid sending the normal long-press command during a 5 s touch power-off
       * hold. Releasing before the power threshold still sends the long-press
       * event; continuing to hold enters deep sleep without the side effect.
       */
      touchLongPressPendingUntilRelease = true;
      Serial.printf("Touch long press pending; release to send, or keep holding until %lu ms for deep sleep.\n",
                    (unsigned long)touchPowerSleepHoldMs);
    } else if (physicalOnlyLongPress) {
      buttonLongPressPendingUntilRelease = true;
      Serial.printf("Button long press pending; release to send, or keep holding until %lu ms for deep sleep.\n",
                    (unsigned long)touchPowerSleepHoldMs);
    } else {
      markActivity();
      enqueueEvent("send", "long press");
    }
  }

  if (tapCount > 0 && (now - lastReleaseMs) > MULTI_TAP_WINDOW_MS) {
    finalizeTapSequence();
  }
}

void handleIdleDeepSleep() {
  if (sleepMode != SLEEP_DEEP_IDLE) {
    return;
  }

  if (deepSleepRequestPending) {
    return;
  }

  if (touchPadBootAutoCalibrationIsPendingOrRunning()) {
    return;
  }

  uint32_t now = millis();

  if ((now - lastActivityMs) > deepIdleTimeoutMs) {
    requestDeepSleep("deep idle timeout", VISIONCAM_POWER_EVENT_GRACE_MS);
  }
}


void setup() {
  Serial.begin(115200);
  bootWakeCause = esp_sleep_get_wakeup_cause();
  bool quickTimerBackupWakeDelay = false;
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED && TOUCH_PAD_DEEP_SLEEP_TIMER_BACKUP_WAKE
  quickTimerBackupWakeDelay = (bootWakeCause == ESP_SLEEP_WAKEUP_TIMER) && ((deviceMonitorLastSleepWakeMask & 0x04U) != 0U);
#endif
#endif
  delay(quickTimerBackupWakeDelay ? VISIONCAM_TIMER_BACKUP_BOOT_START_DELAY_MS : VISIONCAM_BOOT_START_DELAY_MS);

  Serial.println();
  Serial.println("VisionCam ESP32 starting...");
  Serial.print("Board: ");
  Serial.println(BOARD_NAME);

  /* Wake cause was already read before the optional timer-backup setup delay. */
  deviceMonitorBeginBoot(bootWakeCause);
#if VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_TOUCH || VISIONCAM_TRIGGER_MODE == VISIONCAM_TRIGGER_BOTH
#if VISIONCAM_TOUCH_SUPPORTED
  bootedFromTouchWake = (bootWakeCause == ESP_SLEEP_WAKEUP_TOUCHPAD);
#endif
#if VISIONCAM_TOUCH_SUPPORTED && TOUCH_PAD_DEEP_SLEEP_TIMER_BACKUP_WAKE
  bootedFromTouchTimerWake = (bootWakeCause == ESP_SLEEP_WAKEUP_TIMER) && ((deviceMonitorLastSleepWakeMask & 0x04U) != 0U);
#endif
#endif

  setupBatteryStatus();
  setupTriggerInput();
  loadPowerSaveSettings();
  loadPersistentAdaptiveToneSettings();
  powerDownCameraHardware("boot start");
  deviceMonitorLogf("touch", "after setup ready=%u loaded=%u saved=%u pin=%d raw=%lu baseline=%lu delta=%lu lower=%lu upper=%lu sleep_hold_ms=%lu wake_hold_ms=%lu",
                    touchPadReady ? 1U : 0U,
                    touchPadCalibrationLoaded ? 1U : 0U,
                    touchPadCalibrationSaved ? 1U : 0U,
                    defaultTouchTriggerPin(),
                    (unsigned long)touchPadRaw,
                    (unsigned long)touchPadBaseline,
                    (unsigned long)touchPadDelta,
                    (unsigned long)touchPadLowerThreshold,
                    (unsigned long)touchPadUpperThreshold,
                    (unsigned long)touchPowerSleepHoldMs,
                    (unsigned long)touchPowerWakeHoldMs);

  if (!validateTouchWakeHoldBeforeBoot()) {
    Serial.println("Touch wake hold validation failed; returning to deep sleep.");
    reEnterDeepSleepAfterRejectedWake("touch wake hold validation failed");
  }

  if (!validateTouchTimerBackupWakeBeforeBoot()) {
    Serial.println("Touch timer wake validation failed; returning to deep sleep.");
    reEnterDeepSleepAfterRejectedWake("timer backup wake validation failed");
  }

  if (FLASH_LED_PIN >= 0) {
    pinMode(FLASH_LED_PIN, OUTPUT);
    digitalWrite(FLASH_LED_PIN, LOW);
  }

  markActivity();
  powerCountdownLastInputMs = millis();

  bool cameraOk = true;  // Camera intentionally remains off until the first capture.

  startAccessPoint();
  applySleepMode();
  startHttpServer();
  refreshTouchPadCalibrationAfterBootSettle();
  deviceMonitorLogf("touch", "after final calibration ready=%u loaded=%u saved=%u raw=%lu baseline=%lu delta=%lu lower=%lu upper=%lu",
                    touchPadReady ? 1U : 0U,
                    touchPadCalibrationLoaded ? 1U : 0U,
                    touchPadCalibrationSaved ? 1U : 0U,
                    (unsigned long)touchPadRaw,
                    (unsigned long)touchPadBaseline,
                    (unsigned long)touchPadDelta,
                    (unsigned long)touchPadLowerThreshold,
                    (unsigned long)touchPadUpperThreshold);

  esp_sleep_wakeup_cause_t wakeCause = bootWakeCause;

  if (wakeCause == ESP_SLEEP_WAKEUP_EXT0) {
    enqueueEvent("boot", "woke from button");
#if VISIONCAM_TOUCH_SUPPORTED
  } else if (wakeCause == ESP_SLEEP_WAKEUP_TOUCHPAD) {
    enqueueEvent("boot", "woke from touch pad");
#endif
  } else if (wakeCause == ESP_SLEEP_WAKEUP_TIMER && bootedFromTouchTimerWake) {
    enqueueEvent("boot", "woke from touch timer backup");
  } else {
    enqueueEvent("boot", cameraOk ? "device turned on" : "camera init failed");
  }
}

void loop() {
  server.handleClient();
  handlePendingWifiApReconfigure();
  /* VISIONCAM_OV5640_AF_LIVE_STATUS_LOOP_POLL_V1 */
  pollOv5640AfLiveStatus(false);
  handlePendingDeepSleep();

  if (!deepSleepRequestPending) {
    handleTouchPadBootAutoCalibration();
    handleButton();
    handleIdleDeepSleep();
    handlePowerCountdownDeepSleep();
  }

  delay(2);
}
