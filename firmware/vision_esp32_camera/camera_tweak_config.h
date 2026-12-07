#pragma once

/*
 * VisionCam ESP32 camera image-quality tweak file
 * ------------------------------------------------
 * These values control the JPEG that the ESP32 firmware captures and serves at
 * /capture.jpg and /latest.jpg.
 *
 * The Android app uploads these captured JPEG bytes unchanged. If you want a
 * different API image size/quality, change it here in firmware (or through the
 * runtime /config endpoint), not in the Android app.
 *
 * Important esp32-camera rule:
 *   JPEG quality is inverted:
 *     lower number  = better image / larger JPEG / slower transfer
 *     higher number = smaller JPEG / lower image quality
 *
 * Auto sensor profiles
 * --------------------
 * The firmware now boots at a safe probe resolution, reads the actual sensor PID
 * from the esp32-camera driver, and scales the configured quality tier against
 * that sensor's detected/usable maximum frame size:
 *
 *   OV2640 -> usually UXGA  1600x1200
 *   OV3660 -> usually QXGA  2048x1536
 *   OV5640 -> usually QSXGA 2560x1920
 *
 * Example: VISIONCAM_PROFILE_MEDIUM does not mean one fixed hardcoded frame
 * size. It means "about VISIONCAM_MEDIUM_PROFILE_MAX_PIXEL_PERCENT percent of
 * whatever this sensor's max still resolution is".
 *
 * Runtime examples:
 *
 *   http://192.168.4.1/config?camera_profile=tiny
 *   http://192.168.4.1/config?camera_profile=low
 *   http://192.168.4.1/config?camera_profile=medium
 *   http://192.168.4.1/config?camera_profile=high
 *   http://192.168.4.1/config?camera_profile=max
 *
 * Named proportional profiles:
 *
 *   tiny   -> smallest/thumbnail transfer tier
 *   low    -> low-latency/smaller image tier
 *   medium -> recommended default tier
 *   high   -> higher-detail tier without forcing the sensor max
 *   max    -> max usable still resolution for the detected sensor
 *
 * Backward-compatible aliases still work:
 *
 *   top_quality / top / best      -> max
 *   balanced / default / normal   -> medium
 *   fast / small / quick / x      -> low
 *   smallest / thumbnail / micro  -> tiny
 *
 * Note: "x" was an accidental placeholder/variable name in an earlier patch.
 * It remains accepted only so older URLs keep working; new docs and status
 * responses use "low" instead.

 */

/* VISIONCAM_NAMED_PROFILE_PATCH_V1
 * Firmware profile IDs.
 * Use these with VISIONCAM_DEFAULT_CAMERA_PROFILE below.
 *
 * Numeric values intentionally keep old public IDs compatible:
 *   old X/LOW = 0, MEDIUM = 1, MAX = 2.
 */
#define VISIONCAM_PROFILE_LOW     0   // Low-latency smaller JPEGs; replaces the former typo "x".
#define VISIONCAM_PROFILE_MEDIUM  1   // Recommended default.
#define VISIONCAM_PROFILE_MAX     2   // Max usable still resolution for detected sensor.
#define VISIONCAM_PROFILE_HIGH    3   // Higher detail without forcing sensor max.
#define VISIONCAM_PROFILE_TINY    4   // Smallest/thumbnail transfer tier.

/*
 * Backward-compatible ID for older snippets that used VISIONCAM_PROFILE_X.
 * Do not use this in new config; use VISIONCAM_PROFILE_LOW.
 */
#ifndef VISIONCAM_PROFILE_X
#define VISIONCAM_PROFILE_X VISIONCAM_PROFILE_LOW
#endif

/*
 * Default boot profile. Change to VISIONCAM_PROFILE_MAX if you want the ESP to
 * boot directly into max still-capture quality for OV2640/OV3660/OV5640.
 */
#ifndef VISIONCAM_DEFAULT_CAMERA_PROFILE
#define VISIONCAM_DEFAULT_CAMERA_PROFILE VISIONCAM_PROFILE_MAX
#endif

/*
 * Backward-compatibility with the older config knob. If you already had this
 * set to 1, the firmware will boot in the new "max" profile.
 */
#ifndef VISIONCAM_DEFAULT_CAMERA_PROFILE_TOP_QUALITY
#define VISIONCAM_DEFAULT_CAMERA_PROFILE_TOP_QUALITY 0
#endif

/*
 * Sensor probe/unknown fallback.
 * The first camera init uses a conservative frame size so the firmware can read
 * the sensor PID. It then re-initializes with a max-sized frame buffer for that
 * actual sensor, so runtime profile changes can move up to max without returning
 * stale frames or running into an undersized buffer.
 */
#ifndef VISIONCAM_SENSOR_PROBE_FRAMESIZE
#define VISIONCAM_SENSOR_PROBE_FRAMESIZE FRAMESIZE_SVGA
#endif

#ifndef VISIONCAM_SENSOR_PROBE_JPEG_QUALITY
#define VISIONCAM_SENSOR_PROBE_JPEG_QUALITY 16
#endif

#ifndef VISIONCAM_UNKNOWN_SENSOR_MAX_FRAMESIZE
#define VISIONCAM_UNKNOWN_SENSOR_MAX_FRAMESIZE FRAMESIZE_UXGA
#endif

/*
 * Proportional profile sizes.
 * The firmware chooses the largest known frame size whose pixel count is <= this
 * percentage of the detected sensor max. These are sensor-relative tiers:
 * TINY < LOW < MEDIUM < HIGH < MAX.
 */
#ifndef VISIONCAM_TINY_PROFILE_MAX_PIXEL_PERCENT
#define VISIONCAM_TINY_PROFILE_MAX_PIXEL_PERCENT 12
#endif

#ifndef VISIONCAM_LOW_PROFILE_MAX_PIXEL_PERCENT
#define VISIONCAM_LOW_PROFILE_MAX_PIXEL_PERCENT 25
#endif

/*
 * Backward-compatible typo alias. "x" is no longer a real profile name.
 */
#ifndef VISIONCAM_X_PROFILE_MAX_PIXEL_PERCENT
#define VISIONCAM_X_PROFILE_MAX_PIXEL_PERCENT VISIONCAM_LOW_PROFILE_MAX_PIXEL_PERCENT
#endif

#ifndef VISIONCAM_MEDIUM_PROFILE_MAX_PIXEL_PERCENT
#define VISIONCAM_MEDIUM_PROFILE_MAX_PIXEL_PERCENT 45
#endif

#ifndef VISIONCAM_HIGH_PROFILE_MAX_PIXEL_PERCENT
#define VISIONCAM_HIGH_PROFILE_MAX_PIXEL_PERCENT 70
#endif

#ifndef VISIONCAM_MAX_PROFILE_MAX_PIXEL_PERCENT
#define VISIONCAM_MAX_PROFILE_MAX_PIXEL_PERCENT 100
#endif

/*
 * JPEG quality per tier.
 * Reminder: esp32-camera JPEG quality is inverted:
 *   lower number = better/larger/slower, higher number = smaller/faster.
 */
#ifndef VISIONCAM_TINY_JPEG_QUALITY
#define VISIONCAM_TINY_JPEG_QUALITY 22
#endif

#ifndef VISIONCAM_LOW_JPEG_QUALITY
#define VISIONCAM_LOW_JPEG_QUALITY 18
#endif

/*
 * Backward-compatible typo alias. New code should use VISIONCAM_LOW_JPEG_QUALITY.
 */
#ifndef VISIONCAM_X_JPEG_QUALITY
#define VISIONCAM_X_JPEG_QUALITY VISIONCAM_LOW_JPEG_QUALITY
#endif

#ifndef VISIONCAM_MEDIUM_JPEG_QUALITY
#define VISIONCAM_MEDIUM_JPEG_QUALITY 14
#endif

#ifndef VISIONCAM_HIGH_JPEG_QUALITY
#define VISIONCAM_HIGH_JPEG_QUALITY 11
#endif

#ifndef VISIONCAM_MAX_JPEG_QUALITY
#define VISIONCAM_MAX_JPEG_QUALITY 8
#endif

/*
 * Backward-compatible names used by older documentation/snippets.
 */
#ifndef VISIONCAM_DEFAULT_FRAMESIZE
#define VISIONCAM_DEFAULT_FRAMESIZE VISIONCAM_SENSOR_PROBE_FRAMESIZE
#endif

#ifndef VISIONCAM_DEFAULT_JPEG_QUALITY
#define VISIONCAM_DEFAULT_JPEG_QUALITY VISIONCAM_MEDIUM_JPEG_QUALITY
#endif

#ifndef VISIONCAM_TOP_QUALITY_FRAMESIZE
#define VISIONCAM_TOP_QUALITY_FRAMESIZE VISIONCAM_UNKNOWN_SENSOR_MAX_FRAMESIZE
#endif

#ifndef VISIONCAM_TOP_QUALITY_JPEG_QUALITY
#define VISIONCAM_TOP_QUALITY_JPEG_QUALITY VISIONCAM_MAX_JPEG_QUALITY
#endif

/*
 * Runtime clamp for /config?jpeg_quality=...
 */
#ifndef VISIONCAM_JPEG_QUALITY_MIN
#define VISIONCAM_JPEG_QUALITY_MIN 8
#endif

#ifndef VISIONCAM_JPEG_QUALITY_MAX
#define VISIONCAM_JPEG_QUALITY_MAX 30
#endif

/*
 * Safe fallback when PSRAM is missing. High resolutions at low JPEG quality can
 * fail without PSRAM.
 */
#ifndef VISIONCAM_NO_PSRAM_FRAMESIZE
#define VISIONCAM_NO_PSRAM_FRAMESIZE FRAMESIZE_VGA
#endif

#ifndef VISIONCAM_NO_PSRAM_JPEG_QUALITY
#define VISIONCAM_NO_PSRAM_JPEG_QUALITY 18
#endif

/*
 * Fresh still-capture mode.
 *
 * ESP32 camera examples often use two frame buffers with continuous capture for
 * higher throughput. For a still-photo endpoint that can return a frame already
 * sitting in the driver queue, which looks like the camera is "behind" reality.
 *
 * Keep this at 1 for /capture.jpg and button captures: the driver uses one
 * frame buffer and waits for a new sensor frame for each request. Set to 0 only
 * if you intentionally want the older continuous/buffered behavior for maximum
 * throughput.
 */
#ifndef VISIONCAM_FRESH_CAPTURE_MODE
#define VISIONCAM_FRESH_CAPTURE_MODE 1
#endif

/*
 * FRESH_CAPTURE_TTS_AS_IS_PATCH_V1
 * Number of frames to discard immediately before saving a still capture.
 *
 * This addresses the "latent image" symptom where esp_camera returns a queued
 * frame from just before the user pressed the button or requested /capture.jpg.
 * Increase to 3 if your board is still one frame behind; set to 0 to disable.
 */
#ifndef VISIONCAM_STALE_FRAME_DISCARD_COUNT
#define VISIONCAM_STALE_FRAME_DISCARD_COUNT 1
#endif

#ifndef VISIONCAM_STALE_FRAME_DISCARD_DELAY_MS
#define VISIONCAM_STALE_FRAME_DISCARD_DELAY_MS 25
#endif

/*
 * VISION_AUDIO_USER_STABILITY_PATCH_V1:
 * Keep the camera driver warm after a capture by default. This removes repeated
 * probe/max-buffer init work from back-to-back high-quality photos. Deep sleep,
 * init failure, and explicit power-down paths still call powerDownCameraHardware().
 * Set to 1 to restore old lowest-idle-power behavior.
 */
#ifndef VISIONCAM_POWER_DOWN_AFTER_CAPTURE
#define VISIONCAM_POWER_DOWN_AFTER_CAPTURE 0
#endif

/*
 * VISIONCAM_ADAPTIVE_TONE_PATCH_V1
 * Auto-calibrated tone at boot/first capture.
 *
 * Fixed manual exposure works only for one lighting condition. Adaptive tone
 * instead lets the OV sensor settle with AEC/AGC/AWB under the current light and
 * then optionally locks those settled registers for repeatable captures.
 *
 * Defaults are chosen for document photos in indoor light:
 *   - enabled by default
 *   - settle on first capture after boot/camera init
 *   - lock after settle for stable tone
 *   - allow more gain than the stock 2X profiles for dim rooms
 *
 * Runtime examples:
 *   /config?adaptive_tone=1
 *   /capture.jpg?adaptive_recalibrate=1
 *   /config?adaptive_recalibrate_each_capture=1
 *   /config?adaptive_gainceiling=8x&adaptive_ae_level=1
 */
#ifndef VISIONCAM_ADAPTIVE_TONE_DEFAULT
#define VISIONCAM_ADAPTIVE_TONE_DEFAULT 1
#endif

#ifndef VISIONCAM_ADAPTIVE_TONE_LOCK_AFTER_AUTO
#define VISIONCAM_ADAPTIVE_TONE_LOCK_AFTER_AUTO 1
#endif

#ifndef VISIONCAM_ADAPTIVE_TONE_RECALIBRATE_EACH_CAPTURE
#define VISIONCAM_ADAPTIVE_TONE_RECALIBRATE_EACH_CAPTURE 0
#endif

#ifndef VISIONCAM_ADAPTIVE_TONE_SETTLE_FRAME_COUNT
#define VISIONCAM_ADAPTIVE_TONE_SETTLE_FRAME_COUNT 12
#endif

#ifndef VISIONCAM_ADAPTIVE_TONE_SETTLE_FRAME_DELAY_MS
#define VISIONCAM_ADAPTIVE_TONE_SETTLE_FRAME_DELAY_MS 80
#endif

#ifndef VISIONCAM_ADAPTIVE_TONE_LOCK_DISCARD_FRAME_COUNT
#define VISIONCAM_ADAPTIVE_TONE_LOCK_DISCARD_FRAME_COUNT 2
#endif

#ifndef VISIONCAM_ADAPTIVE_TONE_LOCK_DISCARD_DELAY_MS
#define VISIONCAM_ADAPTIVE_TONE_LOCK_DISCARD_DELAY_MS 50
#endif

#ifndef VISIONCAM_ADAPTIVE_TONE_AE_LEVEL
#define VISIONCAM_ADAPTIVE_TONE_AE_LEVEL 1
#endif

#ifndef VISIONCAM_ADAPTIVE_TONE_GAINCEILING
#define VISIONCAM_ADAPTIVE_TONE_GAINCEILING GAINCEILING_8X
#endif

/*
 * VISIONCAM_RELIABLE_CAPTURE_PATCH_V1
 * Guard against occasional dark/blurry frames.
 *
 * Reliable capture mode captures multiple fresh JPEG candidates and keeps the
 * largest JPEG. For document photos this is a practical proxy for selecting the
 * brighter/sharper frame when LED/mains flicker or momentary AEC/AGC settling
 * produces one bad frame.
 *
 * Runtime:
 *   /config?reliable_capture=1&candidate_count=4&candidate_delay_ms=70
 *   /config?capture_light=1&light_warmup_ms=250
 */
#ifndef VISIONCAM_RELIABLE_CAPTURE_DEFAULT
#define VISIONCAM_RELIABLE_CAPTURE_DEFAULT 1
#endif

#ifndef VISIONCAM_RELIABLE_CAPTURE_CANDIDATE_COUNT
#define VISIONCAM_RELIABLE_CAPTURE_CANDIDATE_COUNT 3
#endif

#ifndef VISIONCAM_RELIABLE_CAPTURE_CANDIDATE_DELAY_MS
#define VISIONCAM_RELIABLE_CAPTURE_CANDIDATE_DELAY_MS 70
#endif

#ifndef VISIONCAM_CAPTURE_ASSIST_LIGHT_DEFAULT
#define VISIONCAM_CAPTURE_ASSIST_LIGHT_DEFAULT 0
#endif

#ifndef VISIONCAM_CAPTURE_ASSIST_LIGHT_WARMUP_MS
#define VISIONCAM_CAPTURE_ASSIST_LIGHT_WARMUP_MS 220
#endif

#ifndef VISIONCAM_CAPTURE_ASSIST_LIGHT_HOLD_AFTER_MS
#define VISIONCAM_CAPTURE_ASSIST_LIGHT_HOLD_AFTER_MS 20
#endif



#ifndef VISIONCAM_XCLK_FREQ_HZ
#define VISIONCAM_XCLK_FREQ_HZ 20000000
#endif

/*
 * Camera mount/orientation correction
 * -----------------------------------
 * The ESP firmware now owns the upside-down/inverted camera fix. It uses the
 * sensor's hmirror/vflip controls before JPEG encoding, so Android can upload
 * the ESP JPEG without decoding/re-encoding it.
 *
 * Values for VISIONCAM_DEFAULT_ORIENTATION:
 *   VISIONCAM_ORIENTATION_NORMAL       -> no mirror/flip
 *   VISIONCAM_ORIENTATION_UPSIDE_DOWN  -> hmirror + vflip (180° correction)
 *   VISIONCAM_ORIENTATION_HMIRROR      -> horizontal mirror only
 *   VISIONCAM_ORIENTATION_VFLIP        -> vertical flip only
 *
 * For the currently mounted prototype the camera module is upside down, so the
 * default is UPSIDE_DOWN. If your physical module is already upright, change
 * VISIONCAM_DEFAULT_ORIENTATION to VISIONCAM_ORIENTATION_NORMAL.
 */
#define VISIONCAM_ORIENTATION_NORMAL       0
#define VISIONCAM_ORIENTATION_UPSIDE_DOWN  1
#define VISIONCAM_ORIENTATION_HMIRROR      2
#define VISIONCAM_ORIENTATION_VFLIP        3

#ifndef VISIONCAM_DEFAULT_ORIENTATION
#define VISIONCAM_DEFAULT_ORIENTATION VISIONCAM_ORIENTATION_UPSIDE_DOWN
#endif

#ifndef VISIONCAM_DEFAULT_HMIRROR
#if VISIONCAM_DEFAULT_ORIENTATION == VISIONCAM_ORIENTATION_UPSIDE_DOWN
#define VISIONCAM_DEFAULT_HMIRROR 1
#elif VISIONCAM_DEFAULT_ORIENTATION == VISIONCAM_ORIENTATION_HMIRROR
#define VISIONCAM_DEFAULT_HMIRROR 1
#else
#define VISIONCAM_DEFAULT_HMIRROR 0
#endif
#endif

#ifndef VISIONCAM_DEFAULT_VFLIP
#if VISIONCAM_DEFAULT_ORIENTATION == VISIONCAM_ORIENTATION_UPSIDE_DOWN
#define VISIONCAM_DEFAULT_VFLIP 1
#elif VISIONCAM_DEFAULT_ORIENTATION == VISIONCAM_ORIENTATION_VFLIP
#define VISIONCAM_DEFAULT_VFLIP 1
#else
#define VISIONCAM_DEFAULT_VFLIP 0
#endif
#endif

/*
 * Sensor tuning ranges used by the esp32-camera sensor API:
 *   brightness, contrast, saturation, sharpness, ae_level: usually -2..2
 *   whitebal/awb_gain/exposure_ctrl/aec2/gain_ctrl/bpc/wpc/raw_gma/lenc: 0/1
 *
 * Keep most values neutral by default. The max-quality profile increases
 * sharpness slightly for small-text/OCR use but avoids aggressive color changes.
 */

#ifndef VISIONCAM_TINY_BRIGHTNESS
#define VISIONCAM_TINY_BRIGHTNESS 0
#endif
#ifndef VISIONCAM_TINY_CONTRAST
#define VISIONCAM_TINY_CONTRAST 0
#endif
#ifndef VISIONCAM_TINY_SATURATION
#define VISIONCAM_TINY_SATURATION 0
#endif
#ifndef VISIONCAM_TINY_SHARPNESS
#define VISIONCAM_TINY_SHARPNESS 0
#endif
#ifndef VISIONCAM_TINY_AE_LEVEL
#define VISIONCAM_TINY_AE_LEVEL 0
#endif
#ifndef VISIONCAM_TINY_WHITEBAL
#define VISIONCAM_TINY_WHITEBAL 1
#endif
#ifndef VISIONCAM_TINY_AWB_GAIN
#define VISIONCAM_TINY_AWB_GAIN 1
#endif
#ifndef VISIONCAM_TINY_EXPOSURE_CTRL
#define VISIONCAM_TINY_EXPOSURE_CTRL 1
#endif
#ifndef VISIONCAM_TINY_AEC2
#define VISIONCAM_TINY_AEC2 1
#endif
#ifndef VISIONCAM_TINY_GAIN_CTRL
#define VISIONCAM_TINY_GAIN_CTRL 1
#endif
#ifndef VISIONCAM_TINY_BPC
#define VISIONCAM_TINY_BPC 1
#endif
#ifndef VISIONCAM_TINY_WPC
#define VISIONCAM_TINY_WPC 1
#endif
#ifndef VISIONCAM_TINY_RAW_GMA
#define VISIONCAM_TINY_RAW_GMA 1
#endif
#ifndef VISIONCAM_TINY_LENC
#define VISIONCAM_TINY_LENC 1
#endif
#ifndef VISIONCAM_TINY_HMIRROR
#define VISIONCAM_TINY_HMIRROR VISIONCAM_DEFAULT_HMIRROR
#endif
#ifndef VISIONCAM_TINY_VFLIP
#define VISIONCAM_TINY_VFLIP VISIONCAM_DEFAULT_VFLIP
#endif
#ifndef VISIONCAM_TINY_GAINCEILING
#define VISIONCAM_TINY_GAINCEILING GAINCEILING_2X
#endif

#ifndef VISIONCAM_LOW_BRIGHTNESS
#define VISIONCAM_LOW_BRIGHTNESS VISIONCAM_TINY_BRIGHTNESS
#endif
#ifndef VISIONCAM_LOW_CONTRAST
#define VISIONCAM_LOW_CONTRAST VISIONCAM_TINY_CONTRAST
#endif
#ifndef VISIONCAM_LOW_SATURATION
#define VISIONCAM_LOW_SATURATION VISIONCAM_TINY_SATURATION
#endif
#ifndef VISIONCAM_LOW_SHARPNESS
#define VISIONCAM_LOW_SHARPNESS 0
#endif
#ifndef VISIONCAM_LOW_AE_LEVEL
#define VISIONCAM_LOW_AE_LEVEL VISIONCAM_TINY_AE_LEVEL
#endif
#ifndef VISIONCAM_LOW_WHITEBAL
#define VISIONCAM_LOW_WHITEBAL VISIONCAM_TINY_WHITEBAL
#endif
#ifndef VISIONCAM_LOW_AWB_GAIN
#define VISIONCAM_LOW_AWB_GAIN VISIONCAM_TINY_AWB_GAIN
#endif
#ifndef VISIONCAM_LOW_EXPOSURE_CTRL
#define VISIONCAM_LOW_EXPOSURE_CTRL VISIONCAM_TINY_EXPOSURE_CTRL
#endif
#ifndef VISIONCAM_LOW_AEC2
#define VISIONCAM_LOW_AEC2 VISIONCAM_TINY_AEC2
#endif
#ifndef VISIONCAM_LOW_GAIN_CTRL
#define VISIONCAM_LOW_GAIN_CTRL VISIONCAM_TINY_GAIN_CTRL
#endif
#ifndef VISIONCAM_LOW_BPC
#define VISIONCAM_LOW_BPC VISIONCAM_TINY_BPC
#endif
#ifndef VISIONCAM_LOW_WPC
#define VISIONCAM_LOW_WPC VISIONCAM_TINY_WPC
#endif
#ifndef VISIONCAM_LOW_RAW_GMA
#define VISIONCAM_LOW_RAW_GMA VISIONCAM_TINY_RAW_GMA
#endif
#ifndef VISIONCAM_LOW_LENC
#define VISIONCAM_LOW_LENC VISIONCAM_TINY_LENC
#endif
#ifndef VISIONCAM_LOW_HMIRROR
#define VISIONCAM_LOW_HMIRROR VISIONCAM_TINY_HMIRROR
#endif
#ifndef VISIONCAM_LOW_VFLIP
#define VISIONCAM_LOW_VFLIP VISIONCAM_TINY_VFLIP
#endif
#ifndef VISIONCAM_LOW_GAINCEILING
#define VISIONCAM_LOW_GAINCEILING VISIONCAM_TINY_GAINCEILING
#endif

/*
 * Backward-compatible typo aliases. New code should use VISIONCAM_LOW_*.
 */
#ifndef VISIONCAM_X_BRIGHTNESS
#define VISIONCAM_X_BRIGHTNESS VISIONCAM_LOW_BRIGHTNESS
#endif
#ifndef VISIONCAM_X_CONTRAST
#define VISIONCAM_X_CONTRAST VISIONCAM_LOW_CONTRAST
#endif
#ifndef VISIONCAM_X_SATURATION
#define VISIONCAM_X_SATURATION VISIONCAM_LOW_SATURATION
#endif
#ifndef VISIONCAM_X_SHARPNESS
#define VISIONCAM_X_SHARPNESS VISIONCAM_LOW_SHARPNESS
#endif
#ifndef VISIONCAM_X_AE_LEVEL
#define VISIONCAM_X_AE_LEVEL VISIONCAM_LOW_AE_LEVEL
#endif
#ifndef VISIONCAM_X_WHITEBAL
#define VISIONCAM_X_WHITEBAL VISIONCAM_LOW_WHITEBAL
#endif
#ifndef VISIONCAM_X_AWB_GAIN
#define VISIONCAM_X_AWB_GAIN VISIONCAM_LOW_AWB_GAIN
#endif
#ifndef VISIONCAM_X_EXPOSURE_CTRL
#define VISIONCAM_X_EXPOSURE_CTRL VISIONCAM_LOW_EXPOSURE_CTRL
#endif
#ifndef VISIONCAM_X_AEC2
#define VISIONCAM_X_AEC2 VISIONCAM_LOW_AEC2
#endif
#ifndef VISIONCAM_X_GAIN_CTRL
#define VISIONCAM_X_GAIN_CTRL VISIONCAM_LOW_GAIN_CTRL
#endif
#ifndef VISIONCAM_X_BPC
#define VISIONCAM_X_BPC VISIONCAM_LOW_BPC
#endif
#ifndef VISIONCAM_X_WPC
#define VISIONCAM_X_WPC VISIONCAM_LOW_WPC
#endif
#ifndef VISIONCAM_X_RAW_GMA
#define VISIONCAM_X_RAW_GMA VISIONCAM_LOW_RAW_GMA
#endif
#ifndef VISIONCAM_X_LENC
#define VISIONCAM_X_LENC VISIONCAM_LOW_LENC
#endif
#ifndef VISIONCAM_X_HMIRROR
#define VISIONCAM_X_HMIRROR VISIONCAM_LOW_HMIRROR
#endif
#ifndef VISIONCAM_X_VFLIP
#define VISIONCAM_X_VFLIP VISIONCAM_LOW_VFLIP
#endif
#ifndef VISIONCAM_X_GAINCEILING
#define VISIONCAM_X_GAINCEILING VISIONCAM_LOW_GAINCEILING
#endif

#ifndef VISIONCAM_MEDIUM_BRIGHTNESS
#define VISIONCAM_MEDIUM_BRIGHTNESS 0
#endif
#ifndef VISIONCAM_MEDIUM_CONTRAST
#define VISIONCAM_MEDIUM_CONTRAST 0
#endif
#ifndef VISIONCAM_MEDIUM_SATURATION
#define VISIONCAM_MEDIUM_SATURATION 0
#endif
#ifndef VISIONCAM_MEDIUM_SHARPNESS
#define VISIONCAM_MEDIUM_SHARPNESS 0
#endif
#ifndef VISIONCAM_MEDIUM_AE_LEVEL
#define VISIONCAM_MEDIUM_AE_LEVEL 0
#endif
#ifndef VISIONCAM_MEDIUM_WHITEBAL
#define VISIONCAM_MEDIUM_WHITEBAL 1
#endif
#ifndef VISIONCAM_MEDIUM_AWB_GAIN
#define VISIONCAM_MEDIUM_AWB_GAIN 1
#endif
#ifndef VISIONCAM_MEDIUM_EXPOSURE_CTRL
#define VISIONCAM_MEDIUM_EXPOSURE_CTRL 1
#endif
#ifndef VISIONCAM_MEDIUM_AEC2
#define VISIONCAM_MEDIUM_AEC2 1
#endif
#ifndef VISIONCAM_MEDIUM_GAIN_CTRL
#define VISIONCAM_MEDIUM_GAIN_CTRL 1
#endif
#ifndef VISIONCAM_MEDIUM_BPC
#define VISIONCAM_MEDIUM_BPC 1
#endif
#ifndef VISIONCAM_MEDIUM_WPC
#define VISIONCAM_MEDIUM_WPC 1
#endif
#ifndef VISIONCAM_MEDIUM_RAW_GMA
#define VISIONCAM_MEDIUM_RAW_GMA 1
#endif
#ifndef VISIONCAM_MEDIUM_LENC
#define VISIONCAM_MEDIUM_LENC 1
#endif
#ifndef VISIONCAM_MEDIUM_HMIRROR
#define VISIONCAM_MEDIUM_HMIRROR VISIONCAM_LOW_HMIRROR
#endif
#ifndef VISIONCAM_MEDIUM_VFLIP
#define VISIONCAM_MEDIUM_VFLIP VISIONCAM_LOW_VFLIP
#endif
#ifndef VISIONCAM_MEDIUM_GAINCEILING
#define VISIONCAM_MEDIUM_GAINCEILING GAINCEILING_2X
#endif

#ifndef VISIONCAM_HIGH_BRIGHTNESS
#define VISIONCAM_HIGH_BRIGHTNESS 0
#endif
#ifndef VISIONCAM_HIGH_CONTRAST
#define VISIONCAM_HIGH_CONTRAST 0
#endif
#ifndef VISIONCAM_HIGH_SATURATION
#define VISIONCAM_HIGH_SATURATION 0
#endif
#ifndef VISIONCAM_HIGH_SHARPNESS
#define VISIONCAM_HIGH_SHARPNESS 1
#endif
#ifndef VISIONCAM_HIGH_AE_LEVEL
#define VISIONCAM_HIGH_AE_LEVEL 0
#endif
#ifndef VISIONCAM_HIGH_WHITEBAL
#define VISIONCAM_HIGH_WHITEBAL 1
#endif
#ifndef VISIONCAM_HIGH_AWB_GAIN
#define VISIONCAM_HIGH_AWB_GAIN 1
#endif
#ifndef VISIONCAM_HIGH_EXPOSURE_CTRL
#define VISIONCAM_HIGH_EXPOSURE_CTRL 1
#endif
#ifndef VISIONCAM_HIGH_AEC2
#define VISIONCAM_HIGH_AEC2 1
#endif
#ifndef VISIONCAM_HIGH_GAIN_CTRL
#define VISIONCAM_HIGH_GAIN_CTRL 1
#endif
#ifndef VISIONCAM_HIGH_BPC
#define VISIONCAM_HIGH_BPC 1
#endif
#ifndef VISIONCAM_HIGH_WPC
#define VISIONCAM_HIGH_WPC 1
#endif
#ifndef VISIONCAM_HIGH_RAW_GMA
#define VISIONCAM_HIGH_RAW_GMA 1
#endif
#ifndef VISIONCAM_HIGH_LENC
#define VISIONCAM_HIGH_LENC 1
#endif
#ifndef VISIONCAM_HIGH_HMIRROR
#define VISIONCAM_HIGH_HMIRROR VISIONCAM_MEDIUM_HMIRROR
#endif
#ifndef VISIONCAM_HIGH_VFLIP
#define VISIONCAM_HIGH_VFLIP VISIONCAM_MEDIUM_VFLIP
#endif
#ifndef VISIONCAM_HIGH_GAINCEILING
#define VISIONCAM_HIGH_GAINCEILING GAINCEILING_2X
#endif

#ifndef VISIONCAM_MAX_BRIGHTNESS
#define VISIONCAM_MAX_BRIGHTNESS 0
#endif
#ifndef VISIONCAM_MAX_CONTRAST
#define VISIONCAM_MAX_CONTRAST 0
#endif
#ifndef VISIONCAM_MAX_SATURATION
#define VISIONCAM_MAX_SATURATION 0
#endif
#ifndef VISIONCAM_MAX_SHARPNESS
#define VISIONCAM_MAX_SHARPNESS 1
#endif
#ifndef VISIONCAM_MAX_AE_LEVEL
#define VISIONCAM_MAX_AE_LEVEL 0
#endif
#ifndef VISIONCAM_MAX_WHITEBAL
#define VISIONCAM_MAX_WHITEBAL 1
#endif
#ifndef VISIONCAM_MAX_AWB_GAIN
#define VISIONCAM_MAX_AWB_GAIN 1
#endif
#ifndef VISIONCAM_MAX_EXPOSURE_CTRL
#define VISIONCAM_MAX_EXPOSURE_CTRL 1
#endif
#ifndef VISIONCAM_MAX_AEC2
#define VISIONCAM_MAX_AEC2 1
#endif
#ifndef VISIONCAM_MAX_GAIN_CTRL
#define VISIONCAM_MAX_GAIN_CTRL 1
#endif
#ifndef VISIONCAM_MAX_BPC
#define VISIONCAM_MAX_BPC 1
#endif
#ifndef VISIONCAM_MAX_WPC
#define VISIONCAM_MAX_WPC 1
#endif
#ifndef VISIONCAM_MAX_RAW_GMA
#define VISIONCAM_MAX_RAW_GMA 1
#endif
#ifndef VISIONCAM_MAX_LENC
#define VISIONCAM_MAX_LENC 1
#endif
#ifndef VISIONCAM_MAX_HMIRROR
#define VISIONCAM_MAX_HMIRROR VISIONCAM_MEDIUM_HMIRROR
#endif
#ifndef VISIONCAM_MAX_VFLIP
#define VISIONCAM_MAX_VFLIP VISIONCAM_MEDIUM_VFLIP
#endif
#ifndef VISIONCAM_MAX_GAINCEILING
#define VISIONCAM_MAX_GAINCEILING GAINCEILING_2X
#endif

/*
 * Backward-compatible tuning names.
 */
#ifndef VISIONCAM_DEFAULT_BRIGHTNESS
#define VISIONCAM_DEFAULT_BRIGHTNESS VISIONCAM_MEDIUM_BRIGHTNESS
#endif
#ifndef VISIONCAM_DEFAULT_CONTRAST
#define VISIONCAM_DEFAULT_CONTRAST VISIONCAM_MEDIUM_CONTRAST
#endif
#ifndef VISIONCAM_DEFAULT_SATURATION
#define VISIONCAM_DEFAULT_SATURATION VISIONCAM_MEDIUM_SATURATION
#endif
#ifndef VISIONCAM_DEFAULT_SHARPNESS
#define VISIONCAM_DEFAULT_SHARPNESS VISIONCAM_MEDIUM_SHARPNESS
#endif
#ifndef VISIONCAM_DEFAULT_AE_LEVEL
#define VISIONCAM_DEFAULT_AE_LEVEL VISIONCAM_MEDIUM_AE_LEVEL
#endif
#ifndef VISIONCAM_DEFAULT_WHITEBAL
#define VISIONCAM_DEFAULT_WHITEBAL VISIONCAM_MEDIUM_WHITEBAL
#endif
#ifndef VISIONCAM_DEFAULT_AWB_GAIN
#define VISIONCAM_DEFAULT_AWB_GAIN VISIONCAM_MEDIUM_AWB_GAIN
#endif
#ifndef VISIONCAM_DEFAULT_EXPOSURE_CTRL
#define VISIONCAM_DEFAULT_EXPOSURE_CTRL VISIONCAM_MEDIUM_EXPOSURE_CTRL
#endif
#ifndef VISIONCAM_DEFAULT_AEC2
#define VISIONCAM_DEFAULT_AEC2 VISIONCAM_MEDIUM_AEC2
#endif
#ifndef VISIONCAM_DEFAULT_GAIN_CTRL
#define VISIONCAM_DEFAULT_GAIN_CTRL VISIONCAM_MEDIUM_GAIN_CTRL
#endif
#ifndef VISIONCAM_DEFAULT_BPC
#define VISIONCAM_DEFAULT_BPC VISIONCAM_MEDIUM_BPC
#endif
#ifndef VISIONCAM_DEFAULT_WPC
#define VISIONCAM_DEFAULT_WPC VISIONCAM_MEDIUM_WPC
#endif
#ifndef VISIONCAM_DEFAULT_RAW_GMA
#define VISIONCAM_DEFAULT_RAW_GMA VISIONCAM_MEDIUM_RAW_GMA
#endif
#ifndef VISIONCAM_DEFAULT_LENC
#define VISIONCAM_DEFAULT_LENC VISIONCAM_MEDIUM_LENC
#endif
#ifndef VISIONCAM_DEFAULT_HMIRROR
#define VISIONCAM_DEFAULT_HMIRROR VISIONCAM_MEDIUM_HMIRROR
#endif
#ifndef VISIONCAM_DEFAULT_VFLIP
#define VISIONCAM_DEFAULT_VFLIP VISIONCAM_MEDIUM_VFLIP
#endif
#ifndef VISIONCAM_DEFAULT_GAINCEILING
#define VISIONCAM_DEFAULT_GAINCEILING VISIONCAM_MEDIUM_GAINCEILING
#endif

#ifndef VISIONCAM_TOP_QUALITY_BRIGHTNESS
#define VISIONCAM_TOP_QUALITY_BRIGHTNESS VISIONCAM_MAX_BRIGHTNESS
#endif
#ifndef VISIONCAM_TOP_QUALITY_CONTRAST
#define VISIONCAM_TOP_QUALITY_CONTRAST VISIONCAM_MAX_CONTRAST
#endif
#ifndef VISIONCAM_TOP_QUALITY_SATURATION
#define VISIONCAM_TOP_QUALITY_SATURATION VISIONCAM_MAX_SATURATION
#endif
#ifndef VISIONCAM_TOP_QUALITY_SHARPNESS
#define VISIONCAM_TOP_QUALITY_SHARPNESS VISIONCAM_MAX_SHARPNESS
#endif
#ifndef VISIONCAM_TOP_QUALITY_AE_LEVEL
#define VISIONCAM_TOP_QUALITY_AE_LEVEL VISIONCAM_MAX_AE_LEVEL
#endif
#ifndef VISIONCAM_TOP_QUALITY_WHITEBAL
#define VISIONCAM_TOP_QUALITY_WHITEBAL VISIONCAM_MAX_WHITEBAL
#endif
#ifndef VISIONCAM_TOP_QUALITY_AWB_GAIN
#define VISIONCAM_TOP_QUALITY_AWB_GAIN VISIONCAM_MAX_AWB_GAIN
#endif
#ifndef VISIONCAM_TOP_QUALITY_EXPOSURE_CTRL
#define VISIONCAM_TOP_QUALITY_EXPOSURE_CTRL VISIONCAM_MAX_EXPOSURE_CTRL
#endif
#ifndef VISIONCAM_TOP_QUALITY_AEC2
#define VISIONCAM_TOP_QUALITY_AEC2 VISIONCAM_MAX_AEC2
#endif
#ifndef VISIONCAM_TOP_QUALITY_GAIN_CTRL
#define VISIONCAM_TOP_QUALITY_GAIN_CTRL VISIONCAM_MAX_GAIN_CTRL
#endif
#ifndef VISIONCAM_TOP_QUALITY_BPC
#define VISIONCAM_TOP_QUALITY_BPC VISIONCAM_MAX_BPC
#endif
#ifndef VISIONCAM_TOP_QUALITY_WPC
#define VISIONCAM_TOP_QUALITY_WPC VISIONCAM_MAX_WPC
#endif
#ifndef VISIONCAM_TOP_QUALITY_RAW_GMA
#define VISIONCAM_TOP_QUALITY_RAW_GMA VISIONCAM_MAX_RAW_GMA
#endif
#ifndef VISIONCAM_TOP_QUALITY_LENC
#define VISIONCAM_TOP_QUALITY_LENC VISIONCAM_MAX_LENC
#endif
#ifndef VISIONCAM_TOP_QUALITY_HMIRROR
#define VISIONCAM_TOP_QUALITY_HMIRROR VISIONCAM_MAX_HMIRROR
#endif
#ifndef VISIONCAM_TOP_QUALITY_VFLIP
#define VISIONCAM_TOP_QUALITY_VFLIP VISIONCAM_MAX_VFLIP
#endif
#ifndef VISIONCAM_TOP_QUALITY_GAINCEILING
#define VISIONCAM_TOP_QUALITY_GAINCEILING VISIONCAM_MAX_GAINCEILING
#endif

/* VISIONCAM_OV5640_AF_COMPAT_CONFIG_V1
 * OV5640 autofocus defaults.
 *
 * These can be overridden from PlatformIO build_flags or before including this
 * header. The patch keeps the existing lazy-camera behavior: when enabled, AF is
 * initialized only after the camera driver is actually started for capture or
 * explicit /focus use.
 */
#ifndef VISIONCAM_OV5640_AF_ENABLE
#define VISIONCAM_OV5640_AF_ENABLE 1
#endif

#ifndef VISIONCAM_OV5640_AF_AUTO_START
#define VISIONCAM_OV5640_AF_AUTO_START 1
#endif

#ifndef VISIONCAM_OV5640_AF_RETRY_MS
#define VISIONCAM_OV5640_AF_RETRY_MS 10000UL
#endif


/* VISIONCAM_OV5640_AF_LIVE_STATUS_CONFIG_V1
 * Live OV5640 AF status polling. This reports what the OV5640 AF firmware
 * register says right now; it cannot prove optical sharpness without image
 * analysis or lens-position feedback.
 */
#ifndef VISIONCAM_OV5640_AF_LIVE_POLL_MS
#define VISIONCAM_OV5640_AF_LIVE_POLL_MS 120UL
#endif

#ifndef VISIONCAM_OV5640_AF_SINGLE_WAIT_MS
#define VISIONCAM_OV5640_AF_SINGLE_WAIT_MS 2200UL
#endif

#ifndef VISIONCAM_OV5640_AF_STATUS_SAMPLE_MS
#define VISIONCAM_OV5640_AF_STATUS_SAMPLE_MS 40UL
#endif

#ifndef VISIONCAM_OV5640_AF_MIN_ACTIVITY_MS
#define VISIONCAM_OV5640_AF_MIN_ACTIVITY_MS 120UL
#endif


/* VISIONCAM_OV5640_AF_LIVE_STATUS_CONFIG_V2
 * V2 makes "current" versus "last single command" semantics explicit and fixes
 * stale/ambiguous last_single_* flags from V1.
 */
#ifndef VISIONCAM_OV5640_AF_LIVE_POLL_MS
#define VISIONCAM_OV5640_AF_LIVE_POLL_MS 120UL
#endif

#ifndef VISIONCAM_OV5640_AF_SINGLE_WAIT_MS
#define VISIONCAM_OV5640_AF_SINGLE_WAIT_MS 2200UL
#endif

#ifndef VISIONCAM_OV5640_AF_STATUS_SAMPLE_MS
#define VISIONCAM_OV5640_AF_STATUS_SAMPLE_MS 40UL
#endif

#ifndef VISIONCAM_OV5640_AF_MIN_ACTIVITY_MS
#define VISIONCAM_OV5640_AF_MIN_ACTIVITY_MS 120UL
#endif

