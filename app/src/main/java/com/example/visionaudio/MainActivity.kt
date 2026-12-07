package com.example.visionaudio

import android.Manifest
import android.annotation.SuppressLint
import android.content.Context
import android.content.SharedPreferences
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Color
import android.graphics.Matrix
import android.media.AudioAttributes
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.wifi.WifiManager
import android.net.wifi.WifiNetworkSpecifier
import android.net.wifi.WifiNetworkSuggestion
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import android.speech.tts.TextToSpeech
import android.text.Editable
import android.text.InputType
import android.text.TextWatcher
import android.util.Base64
import android.view.OrientationEventListener
import android.view.Gravity
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.content.FileProvider
import androidx.exifinterface.media.ExifInterface
import okhttp3.Call
import okhttp3.ConnectionPool
import okhttp3.Dns
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import okhttp3.MediaType.Companion.toMediaType
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.Locale
import java.util.ArrayDeque
import java.util.concurrent.CancellationException
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import kotlin.math.max

@SuppressLint("SetTextI18n")
/* VISION_AUDIO_POWER_COUNTDOWN_CAMERA_WIFI_TTS_V1 */
class MainActivity : ComponentActivity(), TextToSpeech.OnInitListener {

    companion object {
        /*
         * Short prompt = faster responses and less TTS delay.
         * Keep the answer concise because it is meant to be heard in earbuds.
         */
        private const val DEFAULT_PROMPT =
            "Describe the scene for a blind or busy user. Mention key objects, readable text, people, obstacles, hazards, and the most useful next action. Be concise."

        /*
         * The ESP/firmware owns capture size, JPEG quality, and camera orientation.
         * Android keeps ESP JPEG bytes unchanged by default. The app-side correction
         * field remains only as a manual fallback for old firmware builds.
         */

        private const val DEFAULT_ESP_BASE_URL = "http://192.168.4.1"
        private const val DEFAULT_ESP_WIFI_SSID = "VisionCam-AP"
        private const val DEFAULT_ESP_WIFI_PASSWORD = "vision1234"
        private const val ESP_WIFI_REQUEST_RETRY_MS = 1_500L
        private const val NO_CAPTURED_IMAGES_MESSAGE =
            "No captured images in context. Take a photo first."


        private const val AI_SETTINGS_PREFS_NAME = "ai_request_settings"
        private const val APP_SETTINGS_PREFS_NAME = "vision_audio_app_settings"
        private const val GEMINI_STUDIO_PROVIDER_PATCH = "GEMINI_STUDIO_PROVIDER_PATCH_V1"
        private const val GEMINI_STUDIO_MOBILE_FIX_PATCH = "GEMINI_STUDIO_MOBILE_FIX_PATCH_V2"

        private const val PREF_REQUEST_PROMPT = "request_prompt"
        private const val PREF_ESP_BASE_URL = "esp_base_url"
        private const val PREF_ESP_IMAGE_CORRECTION = "esp_image_correction"
        private const val PREF_ESP_IMAGE_CORRECTION_MIGRATED_TO_FIRMWARE =
            "esp_image_correction_migrated_to_firmware_passthrough_v5"
        private const val LEGACY_DEFAULT_ESP_IMAGE_CORRECTION = "rotate180"
        private const val DEFAULT_ESP_IMAGE_CORRECTION = "none"
        private const val PREF_TOUCH_ACTIVATION_DELTA = "touch_activation_delta"
        private const val PREF_TOUCH_THRESHOLD_PERCENT = "touch_threshold_percent"
        private const val PREF_TOUCH_MIN_DELTA = "touch_min_delta"
        private const val DEFAULT_TOUCH_ACTIVATION_DELTA = "0"
        /* USER_REPORTED_STABILITY_V3_MAIN:
         * Safer new/reset touch defaults. Higher threshold percent is more
         * sensitive; the previous 97% / min_delta=2 could accept noise on
         * some electrodes. Saved user settings are still respected.
         */
        private const val DEFAULT_TOUCH_THRESHOLD_PERCENT = "93"
        private const val DEFAULT_TOUCH_MIN_DELTA = "8"
        private const val PREF_TTS_SPEECH_RATE = "tts_speech_rate"
        private const val DEFAULT_TTS_SPEECH_RATE = "1.0"
        private const val DEFAULT_TTS_SPEECH_RATE_VALUE = 1.0f
        private const val MIN_TTS_SPEECH_RATE = 0.1f
        private const val MAX_TTS_SPEECH_RATE = 3.0f
        private const val PREF_POWER_COUNTDOWN_SECONDS = "power_countdown_seconds"
        private const val PREF_WIFI_TX_POWER_DBM = "wifi_tx_power_dbm"
        private const val PREF_WIFI_POWER_SAVE_MODE = "wifi_power_save_mode"
        private const val DEFAULT_POWER_COUNTDOWN_SECONDS = "0"
        private const val DEFAULT_WIFI_TX_POWER_DBM = "20"
        private const val DEFAULT_WIFI_POWER_SAVE_MODE = "auto"
        /* VISION_AUDIO_AP_TUNING_PATCH_V1 */
        private const val PREF_WIFI_AP_CHANNEL = "wifi_ap_channel"
        private const val PREF_WIFI_AP_BANDWIDTH_MHZ = "wifi_ap_bandwidth_mhz"
        private const val DEFAULT_WIFI_AP_CHANNEL = "6"
        private const val DEFAULT_WIFI_AP_BANDWIDTH_MHZ = "20"
        private const val MAX_POWER_COUNTDOWN_SECONDS = 86_400
        private const val MAX_TOUCH_ACTIVATION_DELTA = 1_000_000
        private const val MAX_TOUCH_MIN_DELTA = 60_000
        private const val ESP_JPEG_CORRECTION_QUALITY = 95
        private const val ESP_CAPTURE_FILE_PREFIX = "esp_capture"
        private const val DEFAULT_ESP_AUTO_MOUNT_CORRECTION = "rotate180"
        /*
         * ESP_DETERMINISTIC_ORIENTATION_PATCH_V1
         *
         * Do NOT send 0/90/180/270 ESP duplicates to the AI. A vision model can
         * misread rotated symbols/digits, for example confusing an inverted "2"
         * with a "5". The ESP JPEG must be corrected before preview/upload.
         *
         * "auto" is deterministic:
         *   1. apply the default fixed ESP mount correction, rotate180;
         *   2. apply the phone tilt rounded to 0/90/180/270 degrees;
         *   3. save/send one corrected JPEG.
         *
         * If the ESP camera is tilted independently from the phone, an ESP-side
         * IMU/orientation sensor is required for true cellphone-like behavior.
         */
        private const val AI_WAKE_LOCK_TIMEOUT_MS = 600_000L

        private const val PROVIDER_OPENAI = "openai"
        private const val PROVIDER_GEMINI_STUDIO = "gemini"
        private const val PROVIDER_CLAUDE = "claude"
        private const val DEFAULT_CLAUDE_MODEL = "claude-3-5-sonnet-20241022"
        /*
         * UNLIMITED_AS_NEEDED_TOKENS_PATCH_V1:
         * Public AI APIs still enforce model/provider hard output limits, so
         * "unlimited" cannot be literal. In this app, max-output-tokens = 0 means
         * "do not impose a small app-side cap." OpenAI/Gemini omit the explicit
         * cap on the first request. Claude requires max_tokens, so it starts with
         * a large budget. If the provider returns no visible answer because output
         * tokens ran out, the request loop retries with a larger budget while the
         * UI/build setting remains 0.
         */
        private const val DEFAULT_CLAUDE_MAX_TOKENS = 8_192
        private const val DEFAULT_AS_NEEDED_MAX_OUTPUT_TOKENS = 8_192
        private const val MAX_AS_NEEDED_MAX_OUTPUT_TOKENS = 65_536
        private const val PREF_AI_PROVIDER = "ai_provider"
        private const val PREF_AI_MODEL = "ai_model"
        private const val PREF_AI_TEMPERATURE = "ai_temperature"
        private const val PREF_AI_MAX_OUTPUT_TOKENS = "ai_max_output_tokens"
        private const val PREF_AI_MAX_OUTPUT_TOKENS_RETRY = "ai_max_output_tokens_retry"
        private const val PREF_AI_CONTEXT_MAX_MESSAGES = "ai_context_max_messages"
        private const val PREF_AI_CONTEXT_MAX_CHARS = "ai_context_max_chars"
        private const val PREF_AI_ANSWER_MAX_CHARS = "ai_answer_max_chars"
        private const val PREF_AI_IMAGE_DETAIL = "ai_image_detail"
        private const val PREF_AI_REASONING_EFFORT = "ai_reasoning_effort"
        private const val PREF_AI_TEXT_VERBOSITY = "ai_text_verbosity"
        private const val PREF_AI_PREVIOUS_RESPONSE_ENABLED = "ai_previous_response_enabled"
        private const val PREF_AI_REQUEST_RETRY_COUNT = "ai_request_retry_count"
        private const val PREF_AI_IGNORE_UNSUPPORTED_SETTINGS = "ai_ignore_unsupported_settings"

        private const val ESP_POLL_INTERVAL_MS = 250L
        private const val ESP_SLOW_POLL_INTERVAL_MS = 750L
        private const val ESP_BATTERY_POLL_INTERVAL_MS = 10_000L

        /*
         * ESP_RECONNECT_EVENT_REPLAY_PATCH_V1:
         * Recover from ESP deep sleep/reboot without restarting the Android app.
         */
        private const val ESP_REPLAY_POLL_DELAY_MS = 25L

        /*
         * ESP_POWER_ANNOUNCER_PATCH_V1:
         * Track ESP reachability as explicit power state and announce on/off.
         */
        private const val ESP_POWER_OFF_CONFIRM_MS = 8_000L
        private const val ESP_POWER_TTS_MIN_GAP_MS = 1_200L
        private const val ESP_POWER_OFF_MIN_HTTP_FAILURES = 3
        private const val ESP_REBOOT_UPTIME_BACKWARD_TOLERANCE_MS = 3_000L
        /* USER_REPORTED_STABILITY_V4:
         * After a fresh ESP boot or an explicit sleep request, the firmware
         * may still expose command events created by the same wake/sleep
         * gesture. Ignore those short-lived leftovers instead of treating
         * them as new photo/send requests.
         */
        private const val ESP_BOOT_COMMAND_IGNORE_MS = 6_000L
        private const val ESP_SHUTDOWN_COMMAND_IGNORE_MS = 12_000L
        private const val ESP_DEFERRED_EVENT_QUEUE_LIMIT = 20

        /*
         * VISION_AUDIO_WIFI_LATENCY_RESILIENCE_PATCH_V1: Android ESP HTTP resilience constants.
         *
         * Keep /event and /health fast, but allow /capture.jpg and /latest.jpg to
         * finish when the firmware is set to max image size / low JPEG-quality
         * number. Also avoid reusing sockets that were opened before the ESP AP
         * slept or Android moved between Wi-Fi requests.
         */
        private const val ESP_JPEG_CONNECT_TIMEOUT_MS = 4_000L
        private const val ESP_JPEG_WRITE_TIMEOUT_MS = 15_000L
        private const val ESP_JPEG_READ_TIMEOUT_MS = 45_000L
        private const val ESP_JPEG_CALL_TIMEOUT_MS = 75_000L
        private const val ESP_JSON_CONNECT_TIMEOUT_MS = 2_500L
        private const val ESP_JSON_WRITE_TIMEOUT_MS = 5_000L
        private const val ESP_JSON_READ_TIMEOUT_MS = 8_000L
        private const val ESP_JSON_CALL_TIMEOUT_MS = 12_000L
        private const val ESP_JPEG_FETCH_RETRY_COUNT = 3
        private const val ESP_JPEG_FETCH_RETRY_BASE_DELAY_MS = 350L
    }

    private data class AiResponse(
        val answer: String,
        val responseId: String,
        val ignoredApiSettings: List<String> = emptyList()
    )

    private data class OpenAiErrorDetail(
        val message: String,
        val param: String,
        val code: String
    )

    private data class AiSettings(
        val provider: String,
        val model: String,
        val temperature: String,
        val maxOutputTokens: Int,
        val maxOutputTokensRetry: Int,
        val contextMaxMessages: Int,
        val contextMaxChars: Int,
        val answerMaxChars: Int,
        val imageDetail: String,
        val reasoningEffort: String,
        val textVerbosity: String,
        val previousResponseEnabled: Boolean,
        val requestRetryCount: Int,
        val ignoreUnsupportedSettings: Boolean
    )

    private data class ImageRequestSnapshot(
        val contextFiles: List<File>,
        val pendingFiles: List<File>
    )

    private data class EspEvent(
        val id: Long,
        val type: String,
        val message: String,
        val bootCount: Long?,
        val uptimeMs: Long?,
        val eventUptimeMs: Long?
    )

    private enum class EspPowerState {
        UNKNOWN,
        ON,
        OFF
    }

    private data class EspBatteryStatus(
        val configured: Boolean,
        val available: Boolean,
        val reason: String,
        val level: String,
        val voltageMv: Int?,
        val percent: Int?,
        val chargingKnown: Boolean,
        val charging: Boolean?,
        val capacityMah: Int?,
        val remainingMah: Int?,
        val currentEstimateMethod: String,
        val dischargeCurrentMa: Int?,
        val fallbackSleepCurrentMa: Int?,
        val activitySampleSeconds: Long?,
        val activityWindowSeconds: Long?,
        val voltageTrendStatus: String,
        val voltageTrendMinutesToEmpty: Long?,
        val voltageTrendTimeToEmpty: String,
        val voltageTrendDropMvPerHour: Int?,
        val voltageTrendSpanMinutes: Long?,
        val estimatedMinutesToEmptyCombined: Long?,
        val estimatedTimeToEmptyCombined: String,
        val estimatedMinutesToEmpty: Long?,
        val estimatedTimeToEmpty: String,
        val estimatedMinutesToFull: Long?,
        val estimatedTimeToFull: String,
        val updatedAtMs: Long = System.currentTimeMillis()
    )

    private lateinit var promptEditText: EditText
    private lateinit var espUrlEditText: EditText
    private lateinit var espImageCorrectionEditText: EditText
    private lateinit var phoneCaptureButton: Button
    private lateinit var espListenerButton: Button
    private lateinit var espSnapshotButton: Button
    private lateinit var sendPendingButton: Button
    private lateinit var batteryStatusButton: Button
    private lateinit var clearContextButton: Button
    private lateinit var repeatButton: Button
    private lateinit var stopButton: Button
    private lateinit var sleepOffButton: Button
    private lateinit var sleepModerateButton: Button
    private lateinit var sleepDeepButton: Button
    private lateinit var sleepNowButton: Button
    private lateinit var powerCountdownSecondsEditText: EditText
    private lateinit var wifiTxPowerDbmEditText: EditText
    private lateinit var wifiPowerSaveModeEditText: EditText
    /* VISION_AUDIO_AP_TUNING_PATCH_V1 */
    private lateinit var wifiApChannelEditText: EditText
    private lateinit var wifiApBandwidthMhzEditText: EditText
    private lateinit var powerApplyButton: Button
    private lateinit var powerReadButton: Button
    private lateinit var powerStatusText: TextView
    private lateinit var touchActivationDeltaEditText: EditText
    private lateinit var touchThresholdPercentEditText: EditText
    private lateinit var touchMinDeltaEditText: EditText
    private lateinit var touchApplyButton: Button
    private lateinit var touchReadButton: Button
    private lateinit var touchCalibrateButton: Button
    private lateinit var touchResetButton: Button
    private lateinit var touchStatusText: TextView
    private lateinit var ttsSpeechRateEditText: EditText
    private lateinit var imageView: ImageView
    private lateinit var statusText: TextView
    private lateinit var pendingText: TextView
    private lateinit var batteryText: TextView
    private lateinit var networkText: TextView
    private lateinit var resultText: TextView

    private lateinit var appPreferences: SharedPreferences
    private lateinit var aiSettingsPreferences: SharedPreferences
    private lateinit var aiSettingsSummaryText: TextView
    private lateinit var providerEditText: EditText
    private lateinit var modelEditText: EditText
    private lateinit var temperatureEditText: EditText
    private lateinit var maxOutputTokensEditText: EditText
    private lateinit var maxOutputTokensRetryEditText: EditText
    private lateinit var contextMaxMessagesEditText: EditText
    private lateinit var contextMaxCharsEditText: EditText
    private lateinit var answerMaxCharsEditText: EditText
    private lateinit var imageDetailEditText: EditText
    private lateinit var reasoningEffortEditText: EditText
    private lateinit var textVerbosityEditText: EditText
    private lateinit var previousResponseEnabledEditText: EditText
    private lateinit var requestRetryCountEditText: EditText
    private lateinit var ignoreUnsupportedSettingsEditText: EditText
    private lateinit var resetAiSettingsButton: Button
    private var suppressAiSettingsPersistence = false
    private var lastProviderForModelAutoSwitch = ""

    private lateinit var tts: TextToSpeech
    private var ttsReady = false

    private var currentPhotoFile: File? = null
    private var lastAnswer: String = ""
    private var lastOpenAiResponseId: String = ""
    private var contextGeneration = 0

    private var busy = false
    @Volatile
    private var activityDestroyed = false

    private val photoLock = Any()
    private val pendingImageFiles = mutableListOf<File>()
    private val contextImageFiles = mutableListOf<File>()
    private val conversationTranscript = mutableListOf<String>()

    private var executor: ExecutorService = Executors.newSingleThreadExecutor()
    private var espPollExecutor: ExecutorService = Executors.newSingleThreadExecutor()
    private val backgroundExecutorLock = Any()
    private val mainHandler = Handler(Looper.getMainLooper())

    private lateinit var connectivityManager: ConnectivityManager
    private lateinit var powerManager: PowerManager
    private lateinit var wifiManager: WifiManager

    private val aiRequestCancelCounter = AtomicInteger(0)
    @Volatile
    private var activeAiCall: Call? = null
    @Volatile
    private var activeAiRequestInFlight = false
    private var processingWakeLock: PowerManager.WakeLock? = null
    @Volatile
    private var cellularNetwork: Network? = null

    private var cellularCallback: ConnectivityManager.NetworkCallback? = null

    @Volatile
    private var espWifiNetwork: Network? = null

    private var espWifiCallback: ConnectivityManager.NetworkCallback? = null
    private var scheduledEspPollRunnable: Runnable? = null
    private var staleEspWifiSuggestionsPruned = false

    private var espPollingEnabled = false
    private var espPollInFlight = false
    private var lastEspEventId = 0L
    private var lastEspError: String = ""
    @Volatile
    private var espConsecutivePollFailures = 0
    @Volatile
    private var espPowerState = EspPowerState.UNKNOWN
    @Volatile
    private var lastEspReachableMs = 0L
    private var espOfflineConfirmRunnable: Runnable? = null
    private var lastEspPowerOnAnnouncementMs = 0L
    private var lastEspPowerOffAnnouncementMs = 0L
    private var lastEspPowerOnEventKey = ""
    private var lastEspPowerOffEventKey = ""
    private var espUnreachableAnnouncementSpoken = false
    private var espBootCommandIgnoreUntilMs = 0L
    private var espBootCommandIgnoreUntilUptimeMs = 0L
    private var espShutdownCommandIgnoreUntilMs = 0L
    private var lastEspIgnoredCommandStatusMs = 0L
    private var lastEspBootCount: Long? = null
    private var lastEspUptimeMs: Long? = null
    private val deferredEspEvents = ArrayDeque<EspEvent>()
    private var drainingDeferredEspEvent = false
    @Volatile
    private var espBatteryRefreshInFlight = false
    @Volatile
    private var lastEspBatteryStatus: EspBatteryStatus? = null
    @Volatile
    private var lastEspBatteryError: String = ""
    @Volatile
    private var lastEspBatteryRefreshMs = 0L
    @Volatile
    private var espBaseUrlCached: String = DEFAULT_ESP_BASE_URL
    @Volatile
    private var espAutoRotationDegrees = 0
    private var espOrientationEventListener: OrientationEventListener? = null

    /*
     * VISION_AUDIO_WIFI_LATENCY_RESILIENCE_PATCH_V1: true while Android is
     * downloading a JPEG from the ESP. The ESP WebServer is single-threaded; if
     * /event polling hammers it during a max-quality JPEG transfer, the poll can
     * timeout and incorrectly look like a Wi-Fi/camera failure.
     */
    @Volatile
    private var espJpegTransferInFlight = false

    /*
     * VISION_AUDIO_WIFI_LATENCY_RESILIENCE_PATCH_V1: no idle ESP socket reuse.
     *
     * The ESP AP can disappear during deep sleep and Android can satisfy a new
     * NetworkSpecifier request with a different Network object. Keeping old HTTP
     * sockets in OkHttp's pool is a common source of long stale-route latency.
     */
    private val espHttpConnectionPool =
        ConnectionPool(0, 1, TimeUnit.SECONDS)

    private val openAiBaseClient = OkHttpClient.Builder()
        /*
         * Screen-off requests can be delayed by radio/network handoff on some
         * phones. Use longer AI HTTP limits and let the foreground keep-alive
         * service + Cancel button control the request instead of failing quickly
         * just because the display was locked.
         */
        .connectTimeout(30, TimeUnit.SECONDS)
        .writeTimeout(90, TimeUnit.SECONDS)
        .readTimeout(1000, TimeUnit.SECONDS)
        .callTimeout(1000, TimeUnit.SECONDS)
        .build()

    private val espBaseClient = OkHttpClient.Builder()
        .connectionPool(espHttpConnectionPool)
        .retryOnConnectionFailure(true)
        .connectTimeout(ESP_JSON_CONNECT_TIMEOUT_MS, TimeUnit.MILLISECONDS)
        .writeTimeout(ESP_JSON_WRITE_TIMEOUT_MS, TimeUnit.MILLISECONDS)
        .readTimeout(ESP_JPEG_READ_TIMEOUT_MS, TimeUnit.MILLISECONDS)
        .callTimeout(ESP_JPEG_CALL_TIMEOUT_MS, TimeUnit.MILLISECONDS)
        .build()

    /*
     * VISION_AUDIO_FAST_POWER_ON_LATENCY_MAIN_V1:
     * Keep the existing ESP client for captures/configuration, but use a fast
     * client for tiny /event and /health probes. When the ESP is still off or
     * Android has a stale route, failed polls stop blocking for several seconds,
     * so a freshly-woken device is detected sooner.
     */
    private val espFastPollBaseClient = OkHttpClient.Builder()
        .connectionPool(espHttpConnectionPool)
        .retryOnConnectionFailure(true)
        .connectTimeout(700, TimeUnit.MILLISECONDS)
        .writeTimeout(700, TimeUnit.MILLISECONDS)
        .readTimeout(1_000, TimeUnit.MILLISECONDS)
        .callTimeout(1_200, TimeUnit.MILLISECONDS)
        .build()

    private val notificationPermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) {
            /*
             * The foreground keep-alive service can still be started from the
             * user-visible app flow. If the user denies notification permission,
             * Android may hide the notification, but the service start attempt is
             * still made and any failure is reported in the status text.
             */
        }

    private val wifiPermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
            if (hasEspWifiPermission()) {
                suggestEspWifiNetworkOnce()

                /*
                 * The foreground keep-alive service owns locked-screen ESP Wi-Fi
                 * reconnect. Nudge it after the runtime permission is granted;
                 * do not wait for the user to press the power/unlock button.
                 */
                if (espPollingEnabled) {
                    requestEspWifiNetwork()
                    EspListenerKeepAliveService.refreshListenerWifi(this)
                }

                updateNetworkSummary()
            } else {
                setStatus(
                    "Wi-Fi permission denied. Android can only reconnect to the ESP AP " +
                            "by its normal saved-network behavior, which is often delayed while locked."
                )
            }
        }

    private val takePictureLauncher =
        registerForActivityResult(ActivityResultContracts.TakePicture()) { success ->
            if (success) {
                val photoFile = currentPhotoFile

                if (photoFile == null || !photoFile.exists() || photoFile.length() == 0L) {
                    val message = "The camera did not save an image."
                    setStatus(message)
                    speak(message)
                    return@registerForActivityResult
                }

                addPendingPhoto(photoFile)
                setPreviewFromFile(photoFile)
                setStatus("Phone photo added. Sending to AI...")
                updateCounts()

                requestAiForImageContext()
            } else {
                setStatus("Picture cancelled.")
            }
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        connectivityManager =
            getSystemService(ConnectivityManager::class.java)
        powerManager =
            getSystemService(PowerManager::class.java)
        wifiManager =
            applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager

        appPreferences =
            getSharedPreferences(APP_SETTINGS_PREFS_NAME, Context.MODE_PRIVATE)
        aiSettingsPreferences =
            getSharedPreferences(AI_SETTINGS_PREFS_NAME, Context.MODE_PRIVATE)

        migrateEspImageCorrectionDefaultToFirmware()
        startEspAutoOrientationTracking()

        buildUi()

        tts = TextToSpeech(this, this)

        requestCellularForAiApis()

        val startupProvider =
            try {
                currentAiSettingsFromUi().provider
            } catch (_: Exception) {
                defaultAiProvider()
            }

        if (!hasAiApiKeyForProvider(startupProvider)) {
            setStatus(missingApiKeyMessage(startupProvider))
        } else {
            setStatus(
                "Ready. Connect earbuds, turn on mobile data, connect Wi-Fi to VisionCam-AP, then start ESP listener."
            )
        }

        updateCounts()
        updateNetworkSummary()
    }

    private fun buildUi() {
        val scrollView = ScrollView(this)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(16), dp(16), dp(16))
        }

        scrollView.addView(
            root,
            FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            )
        )

        root.addView(
            TextView(this).apply {
                text = "Vision Audio Prototype — Phase 3/4"
                textSize = 23f
                setTextColor(Color.BLACK)
            },
            matchWrapParams()
        )

        root.addView(
            TextView(this).apply {
                text =
                    "Wireless ESP32 camera + tactile button → Android app over local Wi‑Fi. " +
                            "OpenAI/Gemini/Claude API requests are routed through mobile data. " +
                            "Answers use local Android TTS, so audio should play in the paired Bluetooth earbuds."
                textSize = 14.5f
                setTextColor(Color.DKGRAY)
            },
            matchWrapParams()
        )

        root.addView(label("ESP32 camera URL:"))

        espUrlEditText = EditText(this).apply {
            setText(readSavedAppSetting(PREF_ESP_BASE_URL, DEFAULT_ESP_BASE_URL))
            setSingleLine(true)
            textSize = 15f
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
            addTextChangedListener(
                object : TextWatcher {
                    override fun beforeTextChanged(
                        s: CharSequence?,
                        start: Int,
                        count: Int,
                        after: Int
                    ) {
                    }

                    override fun onTextChanged(
                        s: CharSequence?,
                        start: Int,
                        before: Int,
                        count: Int
                    ) {
                    }

                    override fun afterTextChanged(s: Editable?) {
                        espBaseUrlCached =
                            s?.toString()?.trim()?.ifBlank { DEFAULT_ESP_BASE_URL }
                                ?: DEFAULT_ESP_BASE_URL

                        saveAppSetting(PREF_ESP_BASE_URL, espBaseUrlCached)
                    }
                }
            )
        }
        root.addView(espUrlEditText, matchWrapParams())
        espBaseUrlCached =
            espUrlEditText.text?.toString()?.trim()?.ifBlank { DEFAULT_ESP_BASE_URL }
                ?: DEFAULT_ESP_BASE_URL

        root.addView(label("AI prompt:"))

        promptEditText = EditText(this).apply {
            setText(readSavedAppSetting(PREF_REQUEST_PROMPT, DEFAULT_PROMPT))
            minLines = 3
            maxLines = 7
            gravity = Gravity.TOP
            textSize = 15f
            inputType =
                InputType.TYPE_CLASS_TEXT or
                        InputType.TYPE_TEXT_FLAG_MULTI_LINE or
                        InputType.TYPE_TEXT_FLAG_CAP_SENTENCES
            addTextChangedListener(
                object : TextWatcher {
                    override fun beforeTextChanged(
                        s: CharSequence?,
                        start: Int,
                        count: Int,
                        after: Int
                    ) {
                    }

                    override fun onTextChanged(
                        s: CharSequence?,
                        start: Int,
                        before: Int,
                        count: Int
                    ) {
                    }

                    override fun afterTextChanged(s: Editable?) {
                        saveAppSetting(PREF_REQUEST_PROMPT, s?.toString().orEmpty())
                    }
                }
            )
        }
        root.addView(promptEditText, matchWrapParams())

        root.addView(label("ESP image orientation/correction (none recommended for highest quality):"))
        espImageCorrectionEditText = EditText(this).apply {
            setText(readSavedAppSetting(PREF_ESP_IMAGE_CORRECTION, DEFAULT_ESP_IMAGE_CORRECTION))
            setSingleLine(true)
            textSize = 15f
            hint = "none/passthrough recommended; firmware handles mount. Manual fallbacks: auto, rotate180, rotate90, rotate270"
            inputType = InputType.TYPE_CLASS_TEXT
            addTextChangedListener(
                object : TextWatcher {
                    override fun beforeTextChanged(
                        s: CharSequence?,
                        start: Int,
                        count: Int,
                        after: Int
                    ) {
                    }

                    override fun onTextChanged(
                        s: CharSequence?,
                        start: Int,
                        before: Int,
                        count: Int
                    ) {
                    }

                    override fun afterTextChanged(s: Editable?) {
                        saveAppSetting(PREF_ESP_IMAGE_CORRECTION, s?.toString().orEmpty())
                        updateAiSettingsSummary()
                    }
                }
            )
        }
        root.addView(espImageCorrectionEditText, matchWrapParams())

        root.addView(
            TextView(this).apply {
                text =
                    "Use none/passthrough for highest quality: Android will save/upload the ESP JPEG bytes without re-encoding. " +
                            "Use auto/rotate only as a manual fallback for old firmware or a different physical mount."
                textSize = 14.5f
                setTextColor(Color.DKGRAY)
            },
            matchWrapParams()
        )

        root.addView(label("ESP tactile/touch trigger settings:"))

        root.addView(
            TextView(this).apply {
                text =
                    "activation_delta is the ESP raw touch movement needed before a tap/press event is generated. " +
                            "When the ESP sends that event, the phone can take a picture, send the AI request, reread an answer, clear context, etc. " +
                            "Use 0 for automatic thresholding from percent/min-delta; use a positive value to force a fixed raw activation_delta. " +
                            "Apply/Calibrate saves the value inside the ESP so it survives ESP reboot/deep sleep."
                textSize = 14.5f
                setTextColor(Color.DKGRAY)
            },
            matchWrapParams()
        )

        root.addView(label("Touch activation_delta (0 = auto; >0 = fixed raw delta):"))
        touchActivationDeltaEditText = appSettingEditText(
            preferenceKey = PREF_TOUCH_ACTIVATION_DELTA,
            defaultValue = DEFAULT_TOUCH_ACTIVATION_DELTA,
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        ).apply {
            hint = "0 auto, or fixed raw delta e.g. 20, 35, 50"
        }
        root.addView(touchActivationDeltaEditText, matchWrapParams())

        root.addView(label("Touch sensitivity percent (1-99; higher = more sensitive when activation_delta is 0):"))
        touchThresholdPercentEditText = appSettingEditText(
            preferenceKey = PREF_TOUCH_THRESHOLD_PERCENT,
            defaultValue = DEFAULT_TOUCH_THRESHOLD_PERCENT,
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        ).apply {
            hint = "97"
        }
        root.addView(touchThresholdPercentEditText, matchWrapParams())

        root.addView(label("Touch min delta floor (0-60000; used only when activation_delta is 0):"))
        touchMinDeltaEditText = appSettingEditText(
            preferenceKey = PREF_TOUCH_MIN_DELTA,
            defaultValue = DEFAULT_TOUCH_MIN_DELTA,
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        ).apply {
            hint = "2"
        }
        root.addView(touchMinDeltaEditText, matchWrapParams())

        val touchApplyReadRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }

        touchApplyButton = Button(this).apply {
            text = "Apply Touch Settings"
        }

        touchReadButton = Button(this).apply {
            text = "Read Touch Status"
        }

        touchApplyReadRow.addView(
            touchApplyButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                rightMargin = dp(6)
            }
        )

        touchApplyReadRow.addView(
            touchReadButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = dp(6)
            }
        )

        root.addView(touchApplyReadRow, matchWrapParams())

        val touchCalibrateResetRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }

        touchCalibrateButton = Button(this).apply {
            text = "Apply + Calibrate"
        }

        touchResetButton = Button(this).apply {
            text = "Reset Touch"
        }

        touchCalibrateResetRow.addView(
            touchCalibrateButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                rightMargin = dp(6)
            }
        )

        touchCalibrateResetRow.addView(
            touchResetButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = dp(6)
            }
        )

        root.addView(touchCalibrateResetRow, matchWrapParams())

        touchStatusText = TextView(this).apply {
            text = "Touch trigger: not read yet."
            textSize = 14.5f
            setTextColor(Color.DKGRAY)
        }
        root.addView(touchStatusText, matchWrapParams())



        root.addView(label("AI request settings:"))

        root.addView(
            TextView(this).apply {
                text =
                    "These values are saved on this phone. The local.properties / BuildConfig " +
                            "values are used as first-run defaults; the values shown here are " +
                            "what new AI requests actually use."
                textSize = 14.5f
                setTextColor(Color.DKGRAY)
            },
            matchWrapParams()
        )

        root.addView(label("Provider (openai/gemini/claude):"))
        providerEditText = aiSettingEditText(
            preferenceKey = PREF_AI_PROVIDER,
            defaultValue = defaultAiProvider()
        ).apply {
            hint = "openai, gemini, or claude"
        }
        root.addView(providerEditText, matchWrapParams())

        root.addView(label("Model:"))
        modelEditText = aiSettingEditText(
            preferenceKey = PREF_AI_MODEL,
            defaultValue = defaultModelForProviderOrOpenAi(
                readSavedAiSetting(PREF_AI_PROVIDER, defaultAiProvider())
            )
        ).apply {
            hint = "e.g. gpt-5.2, gemini-2.5-flash, or claude-3-5-sonnet-20241022"
        }
        root.addView(modelEditText, matchWrapParams())

        installProviderModelAutoSwitch()

        root.addView(label("Temperature (blank/omit/default/none = do not send):"))
        temperatureEditText = aiSettingEditText(
            preferenceKey = PREF_AI_TEMPERATURE,
            defaultValue = BuildConfig.OPENAI_TEMPERATURE.trim()
        ).apply {
            hint = "e.g. 0.2, or blank to omit"
        }
        root.addView(temperatureEditText, matchWrapParams())

        root.addView(label("Max output tokens (0 = unlimited/as needed; Claude uses a large required budget and auto-retries):"))
        maxOutputTokensEditText = aiSettingEditText(
            preferenceKey = PREF_AI_MAX_OUTPUT_TOKENS,
            defaultValue = BuildConfig.OPENAI_MAX_OUTPUT_TOKENS.toString(),
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        )
        root.addView(maxOutputTokensEditText, matchWrapParams())

        root.addView(label("Retry max output tokens if response is incomplete (0 = auto/as needed when max tokens are exhausted):"))
        maxOutputTokensRetryEditText = aiSettingEditText(
            preferenceKey = PREF_AI_MAX_OUTPUT_TOKENS_RETRY,
            defaultValue = BuildConfig.OPENAI_MAX_OUTPUT_TOKENS_RETRY.toString(),
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        )
        root.addView(maxOutputTokensRetryEditText, matchWrapParams())

        root.addView(label("Answer max characters (0 = unlimited/as needed; do not truncate):"))
        answerMaxCharsEditText = aiSettingEditText(
            preferenceKey = PREF_AI_ANSWER_MAX_CHARS,
            defaultValue = BuildConfig.OPENAI_ANSWER_MAX_CHARS.toString(),
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        )
        root.addView(answerMaxCharsEditText, matchWrapParams())

        root.addView(label("Local context max messages (0 = none):"))
        contextMaxMessagesEditText = aiSettingEditText(
            preferenceKey = PREF_AI_CONTEXT_MAX_MESSAGES,
            defaultValue = BuildConfig.OPENAI_CONTEXT_MAX_MESSAGES.toString(),
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        )
        root.addView(contextMaxMessagesEditText, matchWrapParams())

        root.addView(label("Local context max characters (0 = unlimited/as needed; no cap):"))
        contextMaxCharsEditText = aiSettingEditText(
            preferenceKey = PREF_AI_CONTEXT_MAX_CHARS,
            defaultValue = BuildConfig.OPENAI_CONTEXT_MAX_CHARS.toString(),
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        )
        root.addView(contextMaxCharsEditText, matchWrapParams())

        root.addView(label("Image detail (low/high/auto; blank/default = high fallback):"))
        imageDetailEditText = aiSettingEditText(
            preferenceKey = PREF_AI_IMAGE_DETAIL,
            defaultValue = BuildConfig.OPENAI_IMAGE_DETAIL.trim()
        ).apply {
            hint = "high"
        }
        root.addView(imageDetailEditText, matchWrapParams())

        root.addView(label("Reasoning effort (blank/omit/default/none = do not send):"))
        reasoningEffortEditText = aiSettingEditText(
            preferenceKey = PREF_AI_REASONING_EFFORT,
            defaultValue = BuildConfig.OPENAI_REASONING_EFFORT.trim()
        ).apply {
            hint = "minimal, low, medium, high, or blank"
        }
        root.addView(reasoningEffortEditText, matchWrapParams())

        root.addView(label("Text verbosity (blank/omit/default/none = do not send):"))
        textVerbosityEditText = aiSettingEditText(
            preferenceKey = PREF_AI_TEXT_VERBOSITY,
            defaultValue = BuildConfig.OPENAI_TEXT_VERBOSITY.trim()
        ).apply {
            hint = "low, medium, high, or blank"
        }
        root.addView(textVerbosityEditText, matchWrapParams())

        root.addView(label("Use previous_response_id context (true/false):"))
        previousResponseEnabledEditText = aiSettingEditText(
            preferenceKey = PREF_AI_PREVIOUS_RESPONSE_ENABLED,
            defaultValue = BuildConfig.OPENAI_PREVIOUS_RESPONSE_ENABLED.toString()
        )
        root.addView(previousResponseEnabledEditText, matchWrapParams())

        root.addView(label("Unsupported-setting retry attempts:"))
        requestRetryCountEditText = aiSettingEditText(
            preferenceKey = PREF_AI_REQUEST_RETRY_COUNT,
            defaultValue = BuildConfig.OPENAI_REQUEST_RETRY_COUNT.toString(),
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        )
        root.addView(requestRetryCountEditText, matchWrapParams())

        root.addView(label("Ignore unsupported optional settings and retry (true/false):"))
        ignoreUnsupportedSettingsEditText = aiSettingEditText(
            preferenceKey = PREF_AI_IGNORE_UNSUPPORTED_SETTINGS,
            defaultValue = BuildConfig.OPENAI_IGNORE_UNSUPPORTED_SETTINGS.toString()
        )
        root.addView(ignoreUnsupportedSettingsEditText, matchWrapParams())

        resetAiSettingsButton = Button(this).apply {
            text = "Reset AI Settings to Config Defaults"
        }
        root.addView(resetAiSettingsButton, matchWrapParams())

        aiSettingsSummaryText = TextView(this).apply {
            text = ""
            textSize = 14.5f
            setTextColor(Color.DKGRAY)
        }
        root.addView(aiSettingsSummaryText, matchWrapParams())

        espListenerButton = Button(this).apply {
            text = "Start ESP Button Listener"
            textSize = 17f
        }
        root.addView(espListenerButton, matchWrapParams())

        val espRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }

        espSnapshotButton = Button(this).apply {
            text = "ESP Snapshot"
        }

        sendPendingButton = Button(this).apply {
            text = "Send Images"
        }

        espRow.addView(
            espSnapshotButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                rightMargin = dp(6)
            }
        )

        espRow.addView(
            sendPendingButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = dp(6)
            }
        )

        root.addView(espRow, matchWrapParams())

        val contextRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }

        clearContextButton = Button(this).apply {
            text = "Clear Context"
        }

        repeatButton = Button(this).apply {
            text = "Reread Answer"
            isEnabled = false
        }

        contextRow.addView(
            clearContextButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                rightMargin = dp(6)
            }
        )

        contextRow.addView(
            repeatButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = dp(6)
            }
        )

        root.addView(contextRow, matchWrapParams())

        root.addView(label("TTS answer speed:"))

        root.addView(
            TextView(this).apply {
                text =
                    "Choose the speed used only for spoken AI answers and rereads. " +
                            "App status messages stay at normal speed."
                textSize = 14.5f
                setTextColor(Color.DKGRAY)
            },
            matchWrapParams()
        )

        ttsSpeechRateEditText = appSettingEditText(
            preferenceKey = PREF_TTS_SPEECH_RATE,
            defaultValue = DEFAULT_TTS_SPEECH_RATE,
            inputTypeValue = InputType.TYPE_CLASS_NUMBER or InputType.TYPE_NUMBER_FLAG_DECIMAL
        ).apply {
            hint = "0.5, 0.75, 1.0, 1.25, 1.5, or 2.0"
        }
        root.addView(ttsSpeechRateEditText, matchWrapParams())

        val ttsSpeedPresetRow1 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }
        addTtsSpeedButton(ttsSpeedPresetRow1, "0.5x", 0.5f, rightMarginDp = 4)
        addTtsSpeedButton(ttsSpeedPresetRow1, "0.75x", 0.75f, leftMarginDp = 4, rightMarginDp = 4)
        addTtsSpeedButton(ttsSpeedPresetRow1, "1.0x", 1.0f, leftMarginDp = 4)
        root.addView(ttsSpeedPresetRow1, matchWrapParams())

        val ttsSpeedPresetRow2 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }
        addTtsSpeedButton(ttsSpeedPresetRow2, "1.25x", 1.25f, rightMarginDp = 4)
        addTtsSpeedButton(ttsSpeedPresetRow2, "1.5x", 1.5f, leftMarginDp = 4, rightMarginDp = 4)
        addTtsSpeedButton(ttsSpeedPresetRow2, "2.0x", 2.0f, leftMarginDp = 4)
        root.addView(ttsSpeedPresetRow2, matchWrapParams())

        val sleepRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }

        sleepOffButton = Button(this).apply {
            text = "Sleep Off"
        }

        sleepModerateButton = Button(this).apply {
            text = "Moderate"
        }

        sleepDeepButton = Button(this).apply {
            text = "Deep Idle"
        }

        sleepRow.addView(
            sleepOffButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                rightMargin = dp(4)
            }
        )

        sleepRow.addView(
            sleepModerateButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = dp(4)
                rightMargin = dp(4)
            }
        )

        sleepRow.addView(
            sleepDeepButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = dp(4)
            }
        )

        root.addView(sleepRow, matchWrapParams())

        root.addView(label("ESP power saving / auto-off countdown:"))

        root.addView(
            TextView(this).apply {
                text =
                    "The power countdown is saved in the ESP32. It starts from the last physical push-button or tactile-pad press. " +
                            "When it reaches zero, the ESP32 enters deep sleep. Set 0 seconds to disable. " +
                            "Wi-Fi TX power is requested in dBm. AP channel accepts only 1, 6, or 11. " +
                            "Bandwidth 20 forces HT20 for lower interference; auto uses the ESP driver default."
                textSize = 14.5f
                setTextColor(Color.DKGRAY)
            },
            matchWrapParams()
        )

        root.addView(label("Power countdown seconds (0 = disabled; min nonzero is 10 s):"))
        powerCountdownSecondsEditText = appSettingEditText(
            preferenceKey = PREF_POWER_COUNTDOWN_SECONDS,
            defaultValue = DEFAULT_POWER_COUNTDOWN_SECONDS,
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        ).apply {
            hint = "0, 60, 300, 900..."
        }
        root.addView(powerCountdownSecondsEditText, matchWrapParams())

        root.addView(label("Wi-Fi TX power dBm (1-20; e.g. 11 default, 1 low power):"))
        wifiTxPowerDbmEditText = appSettingEditText(
            preferenceKey = PREF_WIFI_TX_POWER_DBM,
            defaultValue = DEFAULT_WIFI_TX_POWER_DBM,
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        ).apply {
            hint = "1..20"
        }
        root.addView(wifiTxPowerDbmEditText, matchWrapParams())

        root.addView(label("Wi-Fi power save mode (auto/none/min/max):"))
        wifiPowerSaveModeEditText = appSettingEditText(
            preferenceKey = PREF_WIFI_POWER_SAVE_MODE,
            defaultValue = DEFAULT_WIFI_POWER_SAVE_MODE
        ).apply {
            setSingleLine(true)
            hint = "auto, none, min, or max"
        }
        root.addView(wifiPowerSaveModeEditText, matchWrapParams())

        /* VISION_AUDIO_AP_TUNING_PATCH_V1 */
        root.addView(label("ESP AP channel (1, 6, or 11; changing it briefly restarts the AP):"))
        wifiApChannelEditText = appSettingEditText(
            preferenceKey = PREF_WIFI_AP_CHANNEL,
            defaultValue = DEFAULT_WIFI_AP_CHANNEL,
            inputTypeValue = InputType.TYPE_CLASS_NUMBER
        ).apply {
            hint = "1, 6, or 11"
        }
        root.addView(wifiApChannelEditText, matchWrapParams())

        root.addView(label("ESP AP bandwidth mode (20 = force 20 MHz/HT20; auto = driver default):"))
        wifiApBandwidthMhzEditText = appSettingEditText(
            preferenceKey = PREF_WIFI_AP_BANDWIDTH_MHZ,
            defaultValue = DEFAULT_WIFI_AP_BANDWIDTH_MHZ
        ).apply {
            setSingleLine(true)
            hint = "20 or auto"
        }
        root.addView(wifiApBandwidthMhzEditText, matchWrapParams())

        val powerRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }

        powerApplyButton = Button(this).apply {
            text = "Apply Power/Wi-Fi"
        }

        powerReadButton = Button(this).apply {
            text = "Read Power/Wi-Fi"
        }

        powerRow.addView(
            powerApplyButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                rightMargin = dp(6)
            }
        )

        powerRow.addView(
            powerReadButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = dp(6)
            }
        )

        root.addView(powerRow, matchWrapParams())

        powerStatusText = TextView(this).apply {
            text = "Power save: not read yet."
            textSize = 14.5f
            setTextColor(Color.DKGRAY)
        }
        root.addView(powerStatusText, matchWrapParams())

        val utilityRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }

        phoneCaptureButton = Button(this).apply {
            text = "Phone Camera Test"
        }

        sleepNowButton = Button(this).apply {
            text = "Deep Sleep Now"
        }

        utilityRow.addView(
            phoneCaptureButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                rightMargin = dp(6)
            }
        )

        utilityRow.addView(
            sleepNowButton,
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = dp(6)
            }
        )

        root.addView(utilityRow, matchWrapParams())

        batteryStatusButton = Button(this).apply {
            text = "ESP Battery Status"
        }
        root.addView(batteryStatusButton, matchWrapParams())

        stopButton = Button(this).apply {
            text = "Stop Speech"
        }
        root.addView(stopButton, matchWrapParams())

        imageView = ImageView(this).apply {
            setBackgroundColor(Color.rgb(235, 235, 235))
            scaleType = ImageView.ScaleType.CENTER_INSIDE
            adjustViewBounds = true
            contentDescription = "Captured image preview"
        }

        root.addView(
            imageView,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                dp(280)
            ).apply {
                bottomMargin = dp(12)
            }
        )

        statusText = TextView(this).apply {
            text = "Starting..."
            textSize = 15f
            setTextColor(Color.DKGRAY)
        }
        root.addView(statusText, matchWrapParams())

        pendingText = TextView(this).apply {
            text = ""
            textSize = 14.5f
            setTextColor(Color.DKGRAY)
        }
        root.addView(pendingText, matchWrapParams())

        batteryText = TextView(this).apply {
            text = "ESP battery: not read yet."
            textSize = 14.5f
            setTextColor(Color.DKGRAY)
        }
        root.addView(batteryText, matchWrapParams())

        networkText = TextView(this).apply {
            text = ""
            textSize = 14.5f
            setTextColor(Color.DKGRAY)
        }
        root.addView(networkText, matchWrapParams())

        root.addView(label("AI answer:"))

        resultText = TextView(this).apply {
            text = "No answer yet."
            textSize = 18f
            setTextColor(Color.BLACK)
            setTextIsSelectable(true)
        }
        root.addView(resultText, matchWrapParams())

        setContentView(scrollView)

        phoneCaptureButton.setOnClickListener {
            startPhoneCaptureAndAsk()
        }

        espListenerButton.setOnClickListener {
            toggleEspPolling()
        }

        espSnapshotButton.setOnClickListener {
            captureSingleEspPhotoFromUi()
        }

        sendPendingButton.setOnClickListener {
            requestAiForImageContext()
        }

        clearContextButton.setOnClickListener {
            clearContextFromUi()
        }

        repeatButton.setOnClickListener {
            repeatLastAnswer()
        }

        stopButton.setOnClickListener {
            if (::tts.isInitialized) {
                tts.stop()
            }
        }

        sleepOffButton.setOnClickListener {
            setEspSleepMode("off")
        }

        sleepModerateButton.setOnClickListener {
            setEspSleepMode("moderate")
        }

        sleepDeepButton.setOnClickListener {
            setEspSleepMode("deep")
        }

        sleepNowButton.setOnClickListener {
            sendEspSleepNow()
        }

        powerApplyButton.setOnClickListener {
            applyPowerSettingsFromUi()
        }

        powerReadButton.setOnClickListener {
            readPowerSettingsFromEsp()
        }

        batteryStatusButton.setOnClickListener {
            refreshEspBatteryStatus(speakResult = true)
        }

        touchApplyButton.setOnClickListener {
            applyTouchSettingsFromUi(calibrate = false)
        }

        touchReadButton.setOnClickListener {
            readTouchSettingsFromEsp()
        }

        touchCalibrateButton.setOnClickListener {
            applyTouchSettingsFromUi(calibrate = true)
        }

        touchResetButton.setOnClickListener {
            resetTouchSettingsFromUi()
        }

        resetAiSettingsButton.setOnClickListener {
            resetAiSettingsToConfigDefaults()
        }

        updateAiSettingsSummary()
    }

    private fun startPhoneCaptureAndAsk() {
        if (busy) return

        val providerForKeyCheck =
            try {
                currentAiSettingsFromUi().provider
            } catch (_: Exception) {
                defaultAiProvider()
            }

        if (!hasAiApiKeyForProvider(providerForKeyCheck)) {
            val message = missingApiKeyMessage(providerForKeyCheck)
            setStatus(message)
            Toast.makeText(this, message, Toast.LENGTH_LONG).show()
            speak("API key is missing.")
            return
        }

        try {
            val photoFile = createImageFile("phone_capture")
            currentPhotoFile = photoFile

            val photoUri = FileProvider.getUriForFile(
                this,
                "${packageName}.fileprovider",
                photoFile
            )

            setStatus("Opening phone camera...")
            takePictureLauncher.launch(photoUri)
        } catch (e: Exception) {
            val message = "Could not open camera: ${e.message}"
            setStatus(message)
            Toast.makeText(this, message, Toast.LENGTH_LONG).show()
            speak("Could not open camera.")
        }
    }

    private fun toggleEspPolling() {
        espPollingEnabled = !espPollingEnabled

        if (espPollingEnabled) {
            lastEspError = ""
            ensureNotificationPermissionForKeepAlive()
            startEspListenerKeepAliveService()
            suggestEspWifiNetworkOnce()
            requestEspWifiNetwork()
            EspListenerKeepAliveService.refreshListenerWifi(this)
            espListenerButton.text = "Stop ESP Button Listener"
            setStatus(
                "Listening for ESP32 button events. Keep-alive service is actively " +
                        "re-arming ESP Wi-Fi reconnect for locked-screen use."
            )
            speak("ESP listener started.")
            primeEspEventCursorThenScheduleInitialPoll()
        } else {
            stopEspPollingRuntimeWork()
            releaseEspWifiNetworkRequest()
            stopEspListenerKeepAliveService()
            espListenerButton.text = "Start ESP Button Listener"
            setStatus("ESP32 listener stopped. Queued ESP events cleared.")
            speak("ESP listener stopped.")
        }

        updateCounts()
    }

    /*
     * VISION_AUDIO_USER_REPORTED_STABILITY_PATCH_V2:
     * Stopping the listener must also stop delayed/in-flight UI work and clear
     * deferred ESP actions. Otherwise a poll that started just before the user
     * pressed "Stop ESP Button Listener" can still execute a capture/send/clear
     * callback after the listener is visibly off.
     */
    private fun stopEspPollingRuntimeWork() {
        scheduledEspPollRunnable?.let { runnable ->
            mainHandler.removeCallbacks(runnable)
        }
        scheduledEspPollRunnable = null

        cancelEspPowerOffConfirmation()

        deferredEspEvents.clear()
        drainingDeferredEspEvent = false

        espConsecutivePollFailures = 0
        lastEspError = ""
        /*
         * VISION_AUDIO_OFF_STATE_EXECUTOR_GUARD_PATCH_V1:
         * Listener-off is not an ESP connection loss. Clear transient
         * runtime state so delayed callbacks cannot preserve stale ON
         * status after the user has visibly stopped the listener.
         */
        espPollInFlight = false
        espBatteryRefreshInFlight = false
        espPowerState = EspPowerState.UNKNOWN
        lastEspReachableMs = 0L
        espUnreachableAnnouncementSpoken = false
    }

    private fun ensureNotificationPermissionForKeepAlive() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
            return
        }

        if (checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) ==
            PackageManager.PERMISSION_GRANTED
        ) {
            return
        }

        try {
            notificationPermissionLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
        } catch (_: Exception) {
            /*
             * Permission prompting is best-effort. The important part is that the
             * keep-alive service starts from a direct user action when the listener
             * is enabled.
             */
        }
    }

    // [DeepSleepWiFiPatch:start]
    private fun hasEspWifiPermission(): Boolean {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return true
        }

        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            checkSelfPermission(Manifest.permission.NEARBY_WIFI_DEVICES) ==
                    PackageManager.PERMISSION_GRANTED
        } else {
            checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) ==
                    PackageManager.PERMISSION_GRANTED
        }
    }

    private fun ensureEspWifiPermission(): Boolean {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return true
        }

        val neededPermissions = mutableListOf<String>()

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            if (checkSelfPermission(Manifest.permission.NEARBY_WIFI_DEVICES) !=
                PackageManager.PERMISSION_GRANTED
            ) {
                neededPermissions.add(Manifest.permission.NEARBY_WIFI_DEVICES)
            }
        } else {
            if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) !=
                PackageManager.PERMISSION_GRANTED
            ) {
                neededPermissions.add(Manifest.permission.ACCESS_FINE_LOCATION)
            }
        }

        if (neededPermissions.isEmpty()) {
            return true
        }

        try {
            wifiPermissionLauncher.launch(neededPermissions.toTypedArray())
        } catch (_: Exception) {
        }

        return false
    }

    @SuppressLint("MissingPermission")
    private fun suggestEspWifiNetworkOnce() {
        /*
         * VISION_AUDIO_USER_REPORTED_STABILITY_PATCH_V2:
         * Never add a persistent WifiNetworkSuggestion for VisionCam-AP. The
         * foreground service owns the temporary app NetworkSpecifier request.
         *
         * Remove stale suggestion variants left by older builds. Some Android/OEM
         * Wi-Fi panels show each stale suggestion as another "VisionCam-AP through
         * Vision Audio Prototype" row while the current app request is connected.
         */
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return
        }

        if (!ensureEspWifiPermission()) {
            return
        }

        if (staleEspWifiSuggestionsPruned) {
            return
        }

        removeStaleEspWifiSuggestions(wifiManager)
        staleEspWifiSuggestionsPruned = true
    }

    @SuppressLint("MissingPermission")
    private fun removeStaleEspWifiSuggestions(manager: WifiManager) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return
        }

        val staleSuggestions = mutableListOf<WifiNetworkSuggestion>()

        fun remember(builder: WifiNetworkSuggestion.Builder) {
            try {
                staleSuggestions.add(builder.build())
            } catch (_: Exception) {
            }
        }

        fun rememberWpa2(appInteractionRequired: Boolean? = null) {
            val builder =
                WifiNetworkSuggestion.Builder()
                    .setSsid(DEFAULT_ESP_WIFI_SSID)
                    .setWpa2Passphrase(DEFAULT_ESP_WIFI_PASSWORD)

            appInteractionRequired?.let { required ->
                try {
                    builder.setIsAppInteractionRequired(required)
                } catch (_: Exception) {
                }
            }

            remember(builder)
        }

        rememberWpa2()
        rememberWpa2(appInteractionRequired = true)
        rememberWpa2(appInteractionRequired = false)

        try {
            remember(WifiNetworkSuggestion.Builder().setSsid(DEFAULT_ESP_WIFI_SSID))
        } catch (_: Exception) {
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            try {
                remember(
                    WifiNetworkSuggestion.Builder()
                        .setSsid(DEFAULT_ESP_WIFI_SSID)
                        .setWpa3Passphrase(DEFAULT_ESP_WIFI_PASSWORD)
                )
            } catch (_: Exception) {
            }
        }

        if (staleSuggestions.isEmpty()) {
            return
        }

        /*
         * USER_REPORTED_STABILITY_V4:
         * Remove stale suggestions in one call only. Removing each candidate one
         * by one makes Android/OEM logs print "suggestion not found" repeatedly.
         */
        try {
            manager.removeNetworkSuggestions(staleSuggestions)
        } catch (_: Exception) {
        }
    }


    private fun activityEspWifiNetworkRequestEnabled(): Boolean {
        /*
         * VISION_AUDIO_USER_STABILITY_PATCH_V1:
         * The foreground service is the single owner of the app-owned
         * WifiNetworkSpecifier request. Keeping a second Activity-owned request
         * active makes some Android/Samsung Wi-Fi panels show duplicate
         * VisionCam-AP entries.
         *
         * Return true only if you intentionally want to debug the old Activity
         * callback path.
         */
        return false
    }

    @SuppressLint("MissingPermission")
    private fun requestEspWifiNetwork() {
        if (!activityEspWifiNetworkRequestEnabled()) {
            return
        }

        /*
         * Critical app-level deep-sleep fix:
         *
         * The ESP AP is gone while the ESP is in deep sleep, so the phone cannot
         * stay connected. Instead, keep an active app-owned Wi-Fi NetworkRequest
         * for VisionCam-AP while the listener is enabled. When the ESP wakes and
         * the AP reappears, Android has a live request to satisfy instead of only
         * relying on slow saved-network auto-reconnect while the screen is off.
         *
         * ESP_POWER_ANNOUNCER_PATCH_V1:
         * The Activity request also gives the UI a local onLost/onAvailable signal.
         * Polling still remains the source of truth for "on" because HTTP success
         * proves that the ESP server is awake, but Wi-Fi loss is a fast hint for
         * the "off" announcement debounce.
         */
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return
        }

        if (espWifiCallback != null) {
            return
        }

        if (!ensureEspWifiPermission()) {
            return
        }

        val specifier =
            WifiNetworkSpecifier.Builder()
                .setSsid(DEFAULT_ESP_WIFI_SSID)
                .setWpa2Passphrase(DEFAULT_ESP_WIFI_PASSWORD)
                .build()

        val request =
            NetworkRequest.Builder()
                .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                .setNetworkSpecifier(specifier)
                .build()

        val callback =
            object : ConnectivityManager.NetworkCallback() {
                override fun onAvailable(network: Network) {
                    espWifiNetwork = network

                    runOnUiThread {
                        cancelEspPowerOffConfirmation()
                        updateNetworkSummary()
                        if (espPollingEnabled) {
                            scheduleEspPoll(10L)
                        }
                    }
                }

                override fun onLost(network: Network) {
                    if (espWifiNetwork == network) {
                        espWifiNetwork = null
                    }

                    runOnUiThread {
                        scheduleEspPowerOffConfirmation("ESP Wi-Fi disappeared")
                        updateNetworkSummary()
                    }

                    /*
                     * Keep the request callback registered. If the AP disappeared
                     * because the ESP deep-slept, Android can satisfy this same
                     * request again when the AP comes back.
                     */
                }

                override fun onUnavailable() {
                    espWifiNetwork = null

                    try {
                        connectivityManager.unregisterNetworkCallback(this)
                    } catch (_: Exception) {
                    }

                    if (espWifiCallback === this) {
                        espWifiCallback = null
                    }

                    runOnUiThread {
                        scheduleEspPowerOffConfirmation("ESP Wi-Fi unavailable")
                        setStatus(
                            "Waiting for $DEFAULT_ESP_WIFI_SSID. " +
                                    "Wake the ESP once and approve Android's Wi-Fi prompt before locking."
                        )
                        updateNetworkSummary()

                        mainHandler.postDelayed(
                            {
                                if (espPollingEnabled) {
                                    requestEspWifiNetwork()
                                }
                            },
                            ESP_WIFI_REQUEST_RETRY_MS
                        )
                    }
                }
            }

        espWifiCallback = callback

        try {
            connectivityManager.requestNetwork(request, callback)
        } catch (e: Exception) {
            espWifiCallback = null

            setStatus(
                "Could not request $DEFAULT_ESP_WIFI_SSID: " +
                        (e.message ?: e.javaClass.simpleName)
            )
        }
    }

    private fun releaseEspWifiNetworkRequest() {
        val callback = espWifiCallback

        espWifiCallback = null
        espWifiNetwork = null

        if (callback != null) {
            try {
                connectivityManager.unregisterNetworkCallback(callback)
            } catch (_: Exception) {
            }
        }

        if (::networkText.isInitialized) {
            updateNetworkSummary()
        }
    }
    // [DeepSleepWiFiPatch:end]

    private fun startEspListenerKeepAliveService() {
        try {
            EspListenerKeepAliveService.startListener(this)
        } catch (e: Exception) {
            setStatus(
                "ESP listener started, but Android keep-alive could not start: " +
                        (e.message ?: e.javaClass.simpleName)
            )
        }
    }

    private fun stopEspListenerKeepAliveService() {
        try {
            EspListenerKeepAliveService.stopListener(this)
        } catch (_: Exception) {
        }
    }

    private fun startAiProcessingKeepAliveService() {
        try {
            EspListenerKeepAliveService.startAiProcessing(this)
        } catch (e: Exception) {
            setStatus(
                "AI request started, but Android keep-alive could not start: " +
                        (e.message ?: e.javaClass.simpleName)
            )
        }
    }

    private fun stopAiProcessingKeepAliveService() {
        try {
            EspListenerKeepAliveService.stopAiProcessing(this)
        } catch (_: Exception) {
        }
    }


    /*
     * USER_REPORTED_STABILITY_V3_MAIN:
     * Some deferred ESP events can outlive the Activity instance that originally
     * queued them. Submitting work to an ExecutorService after onDestroy()
     * terminated it throws RejectedExecutionException on the main thread. Keep the
     * existing single-thread executors, but submit through a small lifecycle guard
     * and recreate only if an executor was unexpectedly stopped while the Activity
     * is still alive.
     */
    private fun executeManagedTask(
        taskName: String,
        useEspPollExecutor: Boolean,
        block: () -> Unit
    ): Boolean {
        if (activityDestroyed) {
            return false
        }

        val selectedExecutor: ExecutorService =
            synchronized(backgroundExecutorLock) {
                if (activityDestroyed) {
                    null
                } else if (useEspPollExecutor) {
                    if (espPollExecutor.isShutdown || espPollExecutor.isTerminated) {
                        espPollExecutor = Executors.newSingleThreadExecutor()
                    }
                    espPollExecutor
                } else {
                    if (executor.isShutdown || executor.isTerminated) {
                        executor = Executors.newSingleThreadExecutor()
                    }
                    executor
                }
            } ?: return false

        fun guardedBlock() {
            if (!activityDestroyed) {
                block()
            }
        }

        return try {
            selectedExecutor.execute {
                guardedBlock()
            }
            true
        } catch (e: RejectedExecutionException) {
            if (activityDestroyed) {
                false
            } else {
                e.printStackTrace()

                val retryExecutor: ExecutorService =
                    synchronized(backgroundExecutorLock) {
                        if (useEspPollExecutor) {
                            if (espPollExecutor === selectedExecutor ||
                                espPollExecutor.isShutdown ||
                                espPollExecutor.isTerminated
                            ) {
                                espPollExecutor = Executors.newSingleThreadExecutor()
                            }
                            espPollExecutor
                        } else {
                            if (executor === selectedExecutor ||
                                executor.isShutdown ||
                                executor.isTerminated
                            ) {
                                executor = Executors.newSingleThreadExecutor()
                            }
                            executor
                        }
                    }

                try {
                    retryExecutor.execute {
                        guardedBlock()
                    }
                    true
                } catch (second: RejectedExecutionException) {
                    if (!activityDestroyed) {
                        second.printStackTrace()
                        mainHandler.post {
                            if (!activityDestroyed && ::statusText.isInitialized) {
                                setStatus("$taskName could not start because the background worker stopped.")
                            }
                        }
                    }
                    false
                }
            }
        }
    }

    private fun executeBackgroundTask(taskName: String, block: () -> Unit): Boolean {
        return executeManagedTask(
            taskName = taskName,
            useEspPollExecutor = false,
            block = block
        )
    }

    private fun executeEspPollTask(taskName: String, block: () -> Unit): Boolean {
        return executeManagedTask(
            taskName = taskName,
            useEspPollExecutor = true,
            block = block
        )
    }


    /*
     * VISION_AUDIO_STABILITY_NETWORK_EVENT_PATCH_V1:
     * When the listener is started while the ESP is already awake, the firmware
     * event ring may still contain old capture/send/clear events. Polling
     * /event?after=0 would replay those old commands as if the user had just
     * touched the pad/button. Prime the cursor from /health first, without
     * speaking a power-on message, then only process new events.
     */
    private fun primeEspEventCursorThenScheduleInitialPoll() {
        executeEspPollTask("ESP poll") {
            try {
                val json = fetchEspJson("/health")
                val primedEventId = json.optLong("event_id", 0L).coerceAtLeast(0L)
                val primedUptimeMs = json.optNullableLongCompat("uptime_ms")

                lastEspError = ""

                runOnUiThread {
                    if (!espPollingEnabled) {
                        return@runOnUiThread
                    }

                    lastEspEventId = primedEventId
                    primedUptimeMs?.let { uptimeMs ->
                        if (uptimeMs >= 0L) {
                            lastEspUptimeMs = uptimeMs
                        }
                    }

                    cancelEspPowerOffConfirmation()
                    espPowerState = EspPowerState.ON
                    lastEspReachableMs = System.currentTimeMillis()

                    setStatus(
                        "ESP listener armed. Ignoring stale queued events through #$primedEventId; " +
                                "waiting for new button/touch events."
                    )
                    updateCounts()
                    scheduleEspPoll(ESP_POLL_INTERVAL_MS)
                }
            } catch (e: Exception) {
                lastEspError = e.message ?: e.javaClass.simpleName

                runOnUiThread {
                    if (!espPollingEnabled) {
                        return@runOnUiThread
                    }

                    scheduleEspPowerOffConfirmation(
                        "ESP connection lost during listener start: " +
                                lastEspError.ifBlank { "no response" }
                    )
                    updateCounts()
                    scheduleEspPoll(ESP_SLOW_POLL_INTERVAL_MS)
                }
            }
        }
    }

    private fun scheduleEspPoll(delayMs: Long) {
        scheduledEspPollRunnable?.let { runnable ->
            mainHandler.removeCallbacks(runnable)
        }

        scheduledEspPollRunnable = null

        if (activityDestroyed || !espPollingEnabled) {
            return
        }

        val runnable =
            Runnable {
                scheduledEspPollRunnable = null
                pollEspOnce()
            }

        scheduledEspPollRunnable = runnable
        mainHandler.postDelayed(runnable, delayMs)
    }



    private fun pollEspOnce() {
        if (activityDestroyed) {
            return
        }

        if (!espPollingEnabled || espPollInFlight) {
            scheduleEspPoll(ESP_POLL_INTERVAL_MS)
            return
        }

        if (espJpegTransferInFlight) {
            scheduleEspPoll(ESP_SLOW_POLL_INTERVAL_MS)
            return
        }

        espPollInFlight = true

        executeEspPollTask("ESP poll") {
            var nextDelay = ESP_POLL_INTERVAL_MS
            var uiNeedsCountRefresh = false

            try {
                val previousEventId = lastEspEventId
                val wasConfirmedOffBeforePoll = espPowerState == EspPowerState.OFF
                val wasUnknownBeforePoll = espPowerState == EspPowerState.UNKNOWN
                val json = fetchEspJson("/event?after=$previousEventId")
                espConsecutivePollFailures = 0
                val event = parseEspEvent(json)
                val freshBootDetected =
                    espEventIndicatesFreshBoot(
                        event = event,
                        previousEventId = previousEventId,
                        wasConfirmedOffBeforePoll = wasConfirmedOffBeforePoll
                    )

                lastEspError = ""
                rememberEspEventSession(event)

                runOnUiThread {
                    if (!espPollingEnabled) {
                        return@runOnUiThread
                    }

                    noteEspReachableFromPoll(
                        event = event,
                        wasConfirmedOffBeforePoll = wasConfirmedOffBeforePoll,
                        freshBootDetected = freshBootDetected
                    )
                }

                if (freshBootDetected) {
                    /*
                     * USER_REPORTED_STABILITY_V4_BOOT_REPLAY_GUARD:
                     * A fresh ESP boot/session can leave startup/wake command events
                     * in the firmware ring, especially the same button/touch action
                     * used to wake the device. Do not rewind to after=0 and replay
                     * that ring. Consume the current event, announce the boot when
                     * appropriate, and ignore command-type leftovers for a short
                     * boot guard window.
                     */
                    lastEspEventId = event.id.coerceAtLeast(0L)
                    markEspBootCommandGuard(event)
                    nextDelay = ESP_REPLAY_POLL_DELAY_MS

                    runOnUiThread {
                        if (!espPollingEnabled) {
                            return@runOnUiThread
                        }

                        val explicitBootEvent = event.type.equals("boot", ignoreCase = true)
                        val shouldForcePowerOn =
                            explicitBootEvent || wasConfirmedOffBeforePoll || wasUnknownBeforePoll

                        announceEspPowerOn(
                            statusMessage =
                                if (shouldForcePowerOn) {
                                    "ESP device turned on. Ignoring stale startup events briefly."
                                } else {
                                    "ESP reconnected. Ignoring stale startup events briefly."
                                },
                            event = event,
                            forceForBootEvent = shouldForcePowerOn
                        )
                    }
                } else {
                    val nowMs = System.currentTimeMillis()
                    if (nowMs - lastEspBatteryRefreshMs >= ESP_BATTERY_POLL_INTERVAL_MS) {
                        uiNeedsCountRefresh = refreshEspBatteryStatusOnCurrentThread()
                    }

                    if (event.id > lastEspEventId) {
                        lastEspEventId = event.id

                        if (event.type != "none") {
                            runOnUiThread {
                                if (!espPollingEnabled) {
                                    return@runOnUiThread
                                }

                                handleEspButtonEvent(event)
                            }
                            uiNeedsCountRefresh = false
                        }
                    }
                }
            } catch (e: Exception) {
                lastEspError = e.message ?: e.javaClass.simpleName
                espConsecutivePollFailures =
                    (espConsecutivePollFailures + 1).coerceAtMost(1_000_000)
                nextDelay = ESP_SLOW_POLL_INTERVAL_MS

                runOnUiThread {
                    if (!espPollingEnabled) {
                        return@runOnUiThread
                    }

                    if (espConsecutivePollFailures >= ESP_POWER_OFF_MIN_HTTP_FAILURES) {
                        scheduleEspPowerOffConfirmation(
                            "ESP connection lost after $espConsecutivePollFailures polls: ${lastEspError.ifBlank { "no response" }}"
                        )
                    }
                    updateCounts()
                }
            } finally {
                espPollInFlight = false

                if (uiNeedsCountRefresh) {
                    runOnUiThread {
                        updateCounts()
                    }
                }

                mainHandler.post {
                    if (!activityDestroyed && espPollingEnabled) {
                        scheduleEspPoll(nextDelay)
                    }
                }
            }
        }
    }





    private fun espEventIndicatesFreshBoot(
        event: EspEvent,
        previousEventId: Long,
        wasConfirmedOffBeforePoll: Boolean
    ): Boolean {
        val previousBootCount = lastEspBootCount
        val currentBootCount = event.bootCount

        if (currentBootCount != null &&
            currentBootCount > 0L &&
            previousBootCount != null &&
            previousBootCount > 0L &&
            currentBootCount != previousBootCount
        ) {
            return true
        }

        val previousUptimeMs = lastEspUptimeMs
        val currentUptimeMs = event.uptimeMs

        if (currentUptimeMs != null &&
            currentUptimeMs >= 0L &&
            previousUptimeMs != null &&
            previousUptimeMs >= 0L &&
            currentUptimeMs + ESP_REBOOT_UPTIME_BACKWARD_TOLERANCE_MS < previousUptimeMs
        ) {
            return true
        }

        if (event.id > 0L &&
            previousEventId > 0L &&
            event.id < previousEventId
        ) {
            return true
        }

        /*
         * Compatibility path for firmware that does not yet provide boot_count.
         * If the app already confirmed that the ESP/AP went away and the first
         * reachable /event response is not newer than the app's old cursor, the
         * safest recovery is to replay the ESP's current ring from after=0.
         */
        /*
         * VISION_AUDIO_OFF_STATE_EXECUTOR_GUARD_PATCH_V1:
         * After an explicit sleep/off event, the ESP can still answer one or two
         * /event polls during its deep-sleep grace period. That response is often
         * type "none" with the same event id. Treating "<=" as a fresh boot flips
         * OFF back to ON, and the next failed polls become a false "connection
         * lost". A true event-id rollback is already handled above; boot_count and
         * uptime also remain authoritative wake signals.
         */
        return wasConfirmedOffBeforePoll &&
                previousEventId > 0L &&
                event.id < previousEventId
    }

    private fun rememberEspEventSession(event: EspEvent) {
        event.bootCount?.let { bootCount ->
            if (bootCount > 0L) {
                lastEspBootCount = bootCount
            }
        }

        event.uptimeMs?.let { uptimeMs ->
            if (uptimeMs >= 0L) {
                lastEspUptimeMs = uptimeMs
            }
        }
    }

    private fun noteEspReachableFromPoll(
        event: EspEvent,
        wasConfirmedOffBeforePoll: Boolean,
        freshBootDetected: Boolean
    ) {
        espConsecutivePollFailures = 0
        val nowMs = System.currentTimeMillis()
        val explicitBootEvent = event.type.equals("boot", ignoreCase = true)

        /*
         * VISION_AUDIO_OFF_STATE_EXECUTOR_GUARD_PATCH_V1:
         * After an explicit sleep/off event, firmware may still answer /event
         * briefly before Wi-Fi and the HTTP server disappear. A plain HTTP success
         * does not mean the device is ON again. Keep OFF sticky until the poll
         * proves a new boot/session (boot event, boot_count change, uptime reset,
         * or true event-id rollback).
         */
        val keepExplicitOffUntilBoot =
            wasConfirmedOffBeforePoll &&
                    !freshBootDetected &&
                    !explicitBootEvent

        if (keepExplicitOffUntilBoot) {
            cancelEspPowerOffConfirmation()
            espPowerState = EspPowerState.OFF
            lastEspReachableMs = nowMs
            updateCounts()
            return
        }

        cancelEspPowerOffConfirmation()
        lastEspReachableMs = nowMs
        espUnreachableAnnouncementSpoken = false

        /*
         * Speak "on" for explicit/fresh ESP boot events after OFF/UNKNOWN, but
         * never for an ordinary Wi-Fi/HTTP reconnect.
         */
        val shouldAnnounceOn =
            explicitBootEvent &&
                    (wasConfirmedOffBeforePoll ||
                            espPowerState == EspPowerState.OFF ||
                            (freshBootDetected && espPowerState == EspPowerState.UNKNOWN))

        if (shouldAnnounceOn) {
            announceEspPowerOn(
                statusMessage = "ESP device turned on.",
                event = event,
                forceForBootEvent = true
            )
        } else {
            espPowerState = EspPowerState.ON
            updateCounts()
        }
    }


    /*
     * VISION_AUDIO_STABILITY_NETWORK_EVENT_PATCH_V1:
     * Android Wi-Fi callbacks are reconnect hints only. A NetworkSpecifier
     * request can be reported lost/unavailable while Android is merely changing
     * app-owned Wi-Fi requests. Do not speak "off" from that alone; HTTP poll
     * failures below remain the source of truth for ESP power-off/disconnect.
     */
    private fun isWifiOnlyEspPowerHint(reason: String): Boolean {
        val clean = reason.lowercase(Locale.US)
        return clean.contains("wi-fi disappeared") ||
                clean.contains("wi-fi unavailable") ||
                clean.contains("wifi disappeared") ||
                clean.contains("wifi unavailable")
    }

    private fun scheduleEspPowerOffConfirmation(reason: String) {
        if (isWifiOnlyEspPowerHint(reason)) {
            return
        }

        if (!espPollingEnabled) {
            return
        }

        if (espPowerState == EspPowerState.OFF) {
            return
        }

        if (espConsecutivePollFailures < ESP_POWER_OFF_MIN_HTTP_FAILURES) {
            return
        }

        /*
         * VISION_AUDIO_WIFI_RF_OFF_TOUCH_RESILIENCE_V2:
         * Do not require a previous successful /event before scheduling an
         * unreachable announcement. If the user starts the listener while the ESP
         * is already off, lastEspReachableMs is 0 but the user still deserves a
         * clear spoken state after the normal failure debounce.
         */
        cancelEspPowerOffConfirmation()

        val nowMs = System.currentTimeMillis()
        val earliestOffMs =
            if (lastEspReachableMs > 0L) {
                lastEspReachableMs + ESP_POWER_OFF_CONFIRM_MS
            } else {
                nowMs
            }
        val delayMs = (earliestOffMs - nowMs).coerceAtLeast(0L)

        val runnable =
            Runnable {
                espOfflineConfirmRunnable = null
                confirmEspPowerOffIfStillUnreachable(reason)
            }

        espOfflineConfirmRunnable = runnable
        mainHandler.postDelayed(runnable, delayMs)
    }

    private fun cancelEspPowerOffConfirmation() {
        val runnable = espOfflineConfirmRunnable ?: return
        espOfflineConfirmRunnable = null
        mainHandler.removeCallbacks(runnable)
    }

    private fun confirmEspPowerOffIfStillUnreachable(reason: String) {
        if (!espPollingEnabled) {
            return
        }

        if (espPowerState == EspPowerState.OFF) {
            return
        }

        val lastReachable = lastEspReachableMs
        val elapsedMs =
            if (lastReachable > 0L) {
                System.currentTimeMillis() - lastReachable
            } else {
                Long.MAX_VALUE
            }

        if (lastReachable > 0L && elapsedMs < ESP_POWER_OFF_CONFIRM_MS) {
            return
        }

        /*
         * VISION_AUDIO_WIFI_RF_OFF_TOUCH_RESILIENCE_V2:
         * lastReachable <= 0 means the ESP was never confirmed reachable in this
         * listener session. That is still a valid "appears off/out of range"
         * condition after enough failed polls.
         */
        val cleanReason = reason.ifBlank { "ESP no response" }
        markEspConnectionUnreachable(
            "ESP connection lost or unreachable. $cleanReason"
        )
    }

    /*
     * VISION_AUDIO_USER_REPORTED_STABILITY_PATCH_V2:
     * HTTP/Wi-Fi loss is not the same thing as the ESP being intentionally
     * powered down. Mark it as unknown/unreachable without speaking "turned off";
     * the next plain reconnect will not speak "turned on" either. The explicit
     * firmware sleep/boot events below still use the existing power announcer.
     */
    private fun markEspConnectionUnreachable(statusMessage: String) {
        val nowMs = System.currentTimeMillis()

        /*
         * VISION_AUDIO_WIFI_RF_OFF_TOUCH_RESILIENCE_V2:
         * A pure HTTP/Wi-Fi loss still cannot prove intentional power-off,
         * especially when a hand or enclosure can detune the antenna. However,
         * silence is worse for the user. Speak one conservative state per outage
         * and reset that one-shot as soon as any ESP HTTP poll succeeds again.
         */
        val shouldSpeakUnreachable =
            !espUnreachableAnnouncementSpoken &&
                    nowMs - lastEspPowerOffAnnouncementMs >= ESP_POWER_TTS_MIN_GAP_MS

        espPowerState = EspPowerState.UNKNOWN

        if (statusMessage.isNotBlank()) {
            setStatus(statusMessage)
        }

        if (shouldSpeakUnreachable) {
            speak("Device appears off or out of range.")
            lastEspPowerOffAnnouncementMs = nowMs
            lastEspPowerOffEventKey = ""
            espUnreachableAnnouncementSpoken = true
        }

        updateCounts()
    }

    private fun announceEspPowerOn(
        statusMessage: String,
        event: EspEvent? = null,
        forceForBootEvent: Boolean = false
    ) {
        val nowMs = System.currentTimeMillis()
        espConsecutivePollFailures = 0
        val wasOff = espPowerState == EspPowerState.OFF
        val key = espPowerEventKey("on", event)
        val duplicateExplicitBoot =
            key.isNotBlank() &&
                    key == lastEspPowerOnEventKey &&
                    !wasOff

        cancelEspPowerOffConfirmation()
        espPowerState = EspPowerState.ON
        lastEspReachableMs = nowMs
        espUnreachableAnnouncementSpoken = false

        if (statusMessage.isNotBlank()) {
            setStatus(statusMessage)
        }

        if ((wasOff || forceForBootEvent) &&
            !duplicateExplicitBoot &&
            nowMs - lastEspPowerOnAnnouncementMs >= ESP_POWER_TTS_MIN_GAP_MS
        ) {
            speak("Device turned on.")
            lastEspPowerOnAnnouncementMs = nowMs
            if (key.isNotBlank()) {
                lastEspPowerOnEventKey = key
            }
        } else if (key.isNotBlank() && wasOff) {
            lastEspPowerOnEventKey = key
        }

        updateCounts()
    }

    private fun announceEspPowerOff(
        statusMessage: String,
        event: EspEvent? = null,
        forceForSleepEvent: Boolean = false
    ) {
        val nowMs = System.currentTimeMillis()
        val wasOn = espPowerState == EspPowerState.ON
        val key = espPowerEventKey("off", event)
        val duplicateExplicitSleep =
            key.isNotBlank() &&
                    key == lastEspPowerOffEventKey &&
                    !wasOn

        espPowerState = EspPowerState.OFF

        if (forceForSleepEvent || event?.type?.equals("sleep", ignoreCase = true) == true) {
            markEspShutdownCommandGuard()
        }

        if (statusMessage.isNotBlank()) {
            setStatus(statusMessage)
        }

        if ((wasOn || forceForSleepEvent) &&
            !duplicateExplicitSleep &&
            nowMs - lastEspPowerOffAnnouncementMs >= ESP_POWER_TTS_MIN_GAP_MS
        ) {
            speak("Device turned off.")
            lastEspPowerOffAnnouncementMs = nowMs
            if (key.isNotBlank()) {
                lastEspPowerOffEventKey = key
            }
        } else if (key.isNotBlank() && wasOn) {
            lastEspPowerOffEventKey = key
        }

        updateCounts()
    }

    private fun espPowerEventKey(kind: String, event: EspEvent?): String {
        if (event == null) {
            return ""
        }

        val bootPart = event.bootCount?.toString() ?: "no_boot_count"
        return "$kind:$bootPart:${event.id}:${event.type}:${event.message}"
    }




    private fun parseEspEvent(json: JSONObject): EspEvent {
        return EspEvent(
            id = json.optLong("event_id", lastEspEventId),
            type = json.optString("type", "none"),
            message = json.optString("message", ""),
            bootCount = json.optNullableLongCompat("boot_count"),
            uptimeMs = json.optNullableLongCompat("uptime_ms"),
            eventUptimeMs = json.optNullableLongCompat("event_uptime_ms")
        )
    }

    private fun JSONObject.optNullableIntCompat(name: String): Int? {
        return if (has(name) && !isNull(name)) {
            optInt(name)
        } else {
            null
        }
    }

    private fun JSONObject.optNullableLongCompat(name: String): Long? {
        return if (has(name) && !isNull(name)) {
            optLong(name)
        } else {
            null
        }
    }

    private fun JSONObject.optNullableBooleanCompat(name: String): Boolean? {
        return if (has(name) && !isNull(name)) {
            optBoolean(name)
        } else {
            null
        }
    }

    private fun JSONObject.optNullableStringCompat(name: String): String {
        return if (has(name) && !isNull(name)) {
            optString(name, "")
        } else {
            ""
        }
    }

    private fun parseEspBatteryStatus(json: JSONObject): EspBatteryStatus {
        val activityJson = json.optJSONObject("activity")
        val voltageTrendJson = json.optJSONObject("voltage_trend")

        return EspBatteryStatus(
            configured = json.optBoolean("configured", false),
            available = json.optBoolean("available", false),
            reason = json.optString("reason", "unknown"),
            level = json.optString("level", "unknown"),
            voltageMv = json.optNullableIntCompat("voltage_mv"),
            percent = json.optNullableIntCompat("percent"),
            chargingKnown = json.optBoolean("charging_known", false),
            charging = json.optNullableBooleanCompat("charging"),
            capacityMah = json.optNullableIntCompat("capacity_mah"),
            remainingMah = json.optNullableIntCompat("remaining_mah"),
            currentEstimateMethod = json.optNullableStringCompat("current_estimate_method").ifBlank { "configured_sleep_mode" },
            dischargeCurrentMa = json.optNullableIntCompat("discharge_current_ma"),
            fallbackSleepCurrentMa = json.optNullableIntCompat("fallback_sleep_current_ma"),
            activitySampleSeconds = activityJson?.optNullableLongCompat("sample_seconds"),
            activityWindowSeconds = activityJson?.optNullableLongCompat("window_seconds"),
            voltageTrendStatus = voltageTrendJson?.optNullableStringCompat("status").orEmpty().ifBlank { "unavailable" },
            voltageTrendMinutesToEmpty = voltageTrendJson?.optNullableLongCompat("estimated_minutes_to_empty"),
            voltageTrendTimeToEmpty = voltageTrendJson?.optNullableStringCompat("estimated_time_to_empty").orEmpty(),
            voltageTrendDropMvPerHour = voltageTrendJson?.optNullableIntCompat("drop_mv_per_hour"),
            voltageTrendSpanMinutes = voltageTrendJson?.optNullableLongCompat("span_minutes"),
            estimatedMinutesToEmptyCombined = json.optNullableLongCompat("estimated_minutes_to_empty_combined"),
            estimatedTimeToEmptyCombined = json.optNullableStringCompat("estimated_time_to_empty_combined"),
            estimatedMinutesToEmpty = json.optNullableLongCompat("estimated_minutes_to_empty"),
            estimatedTimeToEmpty = json.optNullableStringCompat("estimated_time_to_empty"),
            estimatedMinutesToFull = json.optNullableLongCompat("estimated_minutes_to_full"),
            estimatedTimeToFull = json.optNullableStringCompat("estimated_time_to_full")
        )
    }

    private fun refreshEspBatteryStatusOnCurrentThread(): Boolean {
        lastEspBatteryRefreshMs = System.currentTimeMillis()

        return try {
            val batteryJson = fetchEspJson("/battery")
            lastEspBatteryStatus = parseEspBatteryStatus(batteryJson)
            lastEspBatteryError = ""
            true
        } catch (e: Exception) {
            lastEspBatteryError = e.message ?: e.javaClass.simpleName
            true
        }
    }

    private fun refreshEspBatteryStatus(speakResult: Boolean) {
        if (espBatteryRefreshInFlight) {
            return
        }

        espBatteryRefreshInFlight = true
        setStatus("Reading ESP battery status...")

        executeEspPollTask("ESP poll") {
            try {
                val json = fetchEspJson("/battery")
                val status = parseEspBatteryStatus(json)

                lastEspBatteryStatus = status
                lastEspBatteryError = ""
                lastEspBatteryRefreshMs = System.currentTimeMillis()

                runOnUiThread {
                    updateCounts()
                    setStatus(formatEspBatteryStatusForStatusLine(status))

                    if (speakResult) {
                        speakEspBatteryStatus(status)
                    }
                }
            } catch (e: Exception) {
                val message = e.message ?: e.javaClass.simpleName
                lastEspBatteryError = message
                lastEspBatteryRefreshMs = System.currentTimeMillis()

                runOnUiThread {
                    updateCounts()
                    setStatus("ESP battery status failed: $message")

                    if (speakResult) {
                        speak("Battery status unavailable.")
                    }
                }
            } finally {
                espBatteryRefreshInFlight = false
            }
        }
    }



    private fun espActionTypeForEvent(eventType: String, eventMessage: String): String {
        /*
         * TAP_COMMAND_FLIP_V1:
         * The intended gesture map is:
         *   2 taps = reread the last answer
         *   3 taps = clear pending photos + AI context
         *
         * Prefer the tap-count wording from the ESP event message when present.
         * This keeps the behavior correct even if the phone is paired with older
         * firmware that labels double tap as "clear" and triple tap as "repeat".
         */
        return when {
            eventMessage.contains("double tap") -> "repeat"
            eventMessage.contains("triple tap") -> "clear"
            else -> eventType
        }
    }

    private fun shouldDeferEspAction(actionType: String): Boolean {
        return actionType == "capture" || actionType == "send"
    }

    private fun deferEspEvent(event: EspEvent, actionType: String) {
        while (deferredEspEvents.size >= ESP_DEFERRED_EVENT_QUEUE_LIMIT) {
            deferredEspEvents.removeFirst()
        }

        deferredEspEvents.addLast(event)

        setStatus(
            "Busy. Queued ESP ${espActionDescription(actionType)} event " +
                    "(${deferredEspEvents.size} waiting)."
        )
        updateCounts()
    }

    private fun drainDeferredEspEvents() {
        if (activityDestroyed || !espPollingEnabled) {
            deferredEspEvents.clear()
            updateCounts()
            return
        }

        if (busy || drainingDeferredEspEvent || deferredEspEvents.isEmpty()) {
            return
        }

        val event = deferredEspEvents.removeFirst()
        drainingDeferredEspEvent = true

        try {
            handleEspButtonEvent(event)
        } finally {
            drainingDeferredEspEvent = false
        }

        if (!busy && espPollingEnabled && deferredEspEvents.isNotEmpty()) {
            mainHandler.post {
                drainDeferredEspEvents()
            }
        } else {
            if (!espPollingEnabled) {
                deferredEspEvents.clear()
            }
            updateCounts()
        }
    }

    private fun espActionDescription(actionType: String): String {
        return when (actionType) {
            "capture" -> "photo"
            "send" -> "send/request"
            "repeat", "reread", "read_answer" -> "reread"
            "clear" -> "clear"
            "cancel" -> "cancel"
            "sleep", "power_sleep" -> "power"
            else -> actionType.ifBlank { "button" }
        }
    }


    private fun espActionIsCommand(actionType: String): Boolean {
        return when (actionType) {
            "capture",
            "send",
            "clear",
            "repeat",
            "reread",
            "read_answer",
            "cancel",
            "capture_error" -> true

            else -> false
        }
    }

    private fun markEspBootCommandGuard(event: EspEvent) {
        val nowMs = System.currentTimeMillis()
        espBootCommandIgnoreUntilMs =
            maxOf(espBootCommandIgnoreUntilMs, nowMs + ESP_BOOT_COMMAND_IGNORE_MS)

        val eventUptimeMs = event.eventUptimeMs ?: event.uptimeMs
        if (eventUptimeMs != null && eventUptimeMs >= 0L) {
            espBootCommandIgnoreUntilUptimeMs =
                maxOf(
                    espBootCommandIgnoreUntilUptimeMs,
                    eventUptimeMs + ESP_BOOT_COMMAND_IGNORE_MS
                )
        }

        if (deferredEspEvents.isNotEmpty()) {
            deferredEspEvents.clear()
        }
    }

    private fun markEspShutdownCommandGuard() {
        val nowMs = System.currentTimeMillis()
        espShutdownCommandIgnoreUntilMs =
            maxOf(espShutdownCommandIgnoreUntilMs, nowMs + ESP_SHUTDOWN_COMMAND_IGNORE_MS)

        if (deferredEspEvents.isNotEmpty()) {
            deferredEspEvents.clear()
        }

        drainingDeferredEspEvent = false
    }

    private fun espShutdownCommandGuardActive(): Boolean {
        return System.currentTimeMillis() < espShutdownCommandIgnoreUntilMs
    }

    private fun shouldIgnoreEspCommandDuringPowerTransition(
        event: EspEvent,
        actionType: String
    ): Boolean {
        if (!espActionIsCommand(actionType)) {
            return false
        }

        val nowMs = System.currentTimeMillis()

        if (espShutdownCommandIgnoreUntilMs > nowMs) {
            return true
        }

        if (espBootCommandIgnoreUntilMs > nowMs) {
            return true
        }

        val eventUptimeMs = event.eventUptimeMs
        return eventUptimeMs != null &&
                eventUptimeMs >= 0L &&
                espBootCommandIgnoreUntilUptimeMs > 0L &&
                eventUptimeMs <= espBootCommandIgnoreUntilUptimeMs
    }

    private fun ignoreEspCommandDuringPowerTransition(
        event: EspEvent,
        actionType: String
    ): Boolean {
        if (!shouldIgnoreEspCommandDuringPowerTransition(event, actionType)) {
            return false
        }

        val nowMs = System.currentTimeMillis()
        if (nowMs - lastEspIgnoredCommandStatusMs >= 1_500L) {
            lastEspIgnoredCommandStatusMs = nowMs
            setStatus(
                "Ignored stale ESP ${espActionDescription(actionType)} event during power transition."
            )
        }

        updateCounts()
        return true
    }



    private fun handleEspButtonEvent(event: EspEvent) {
        if (!espPollingEnabled) {
            deferredEspEvents.clear()
            updateCounts()
            return
        }

        updateCounts()

        val eventType = event.type.lowercase(Locale.US)
        val eventMessage = event.message.lowercase(Locale.US)
        val actionType = espActionTypeForEvent(eventType, eventMessage)

        if (actionType == "boot") {
            markEspBootCommandGuard(event)
        }

        if (ignoreEspCommandDuringPowerTransition(event, actionType)) {
            return
        }

        if (busy && shouldDeferEspAction(actionType)) {
            deferEspEvent(event, actionType)
            return
        }

        when (actionType) {
            "boot" -> {
                /*
                 * VISION_AUDIO_STABILITY_NETWORK_EVENT_PATCH_V1:
                 * A boot event can be stale/replayed from the firmware ring when
                 * the listener starts. Real off->on/fresh-boot announcements are
                 * already handled by noteEspReachableFromPoll()/freshBootDetected.
                 */
                announceEspPowerOn(
                    statusMessage = "ESP device boot event: ${event.message}".trim(),
                    event = event,
                    forceForBootEvent = false
                )
            }

            "capture" -> {
                setStatus("ESP button: one tap → fetching captured photo.")
                captureSingleEspPhotoFromEvent()
            }

            "send" -> {
                setStatus("ESP button: long press → sending captured image context.")
                speak("Sending request.")
                requestAiForImageContext()
            }

            "clear" -> {
                setStatus(
                    if (eventMessage.contains("triple tap")) {
                        "ESP button: triple tap → clearing context."
                    } else {
                        "ESP event: clearing context."
                    }
                )
                clearContextFromUi()
            }

            "repeat", "reread", "read_answer" -> {
                setStatus(
                    if (eventMessage.contains("double tap")) {
                        "ESP button: double tap → rereading last answer."
                    } else {
                        "ESP event: rereading last answer."
                    }
                )
                repeatLastAnswer()
            }

            "cancel" -> {
                cancelActiveAiRequest("ESP button: four taps")
            }

            "sleep", "power_sleep" -> {
                announceEspPowerOff(
                    statusMessage = "ESP device turned off: ${event.message}".trim(),
                    event = event,
                    forceForSleepEvent = true
                )
            }

            else -> {
                setStatus("ESP event: ${event.type} ${event.message}".trim())
            }
        }
    }

    private fun cancelActiveAiRequest(source: String) {
        if (!activeAiRequestInFlight) {
            setStatus("$source → no active AI request to cancel.")
            speak("No active AI request.")
            return
        }

        aiRequestCancelCounter.incrementAndGet()
        activeAiCall?.cancel()

        if (::tts.isInitialized) {
            tts.stop()
        }

        resultText.text = "Cancelling..."
        setStatus("$source → cancelling active AI request...")
        speak("Cancelling request.")
    }

    private fun captureSingleEspPhotoFromUi() {
        if (busy) return
        setStatus("Fetching ESP32 snapshot...")
        speak("Taking photo.")
        captureEspPhoto(addToPending = true, latest = false)
    }

    private fun captureSingleEspPhotoFromEvent() {
        if (busy) {
            setStatus("Busy. The ESP photo event will be ignored.")
            speak("Busy.")
            return
        }

        /*
         * VISION_AUDIO_USER_STABILITY_PATCH_V1:
         * A physical/touch one-tap event is queued only after the ESP firmware
         * has already captured /latest.jpg. Fetch that JPEG instead of calling
         * /capture.jpg again. This removes the accidental double-capture path,
         * keeps the exact high-quality ESP JPEG, and makes button photos much
         * faster.
         */
        captureEspPhoto(addToPending = true, latest = true)
    }

    private fun captureEspPhoto(addToPending: Boolean, latest: Boolean) {
        val espImageCorrectionAtStart = currentEspImageCorrectionFromUi()
        val espAutoRotationDegreesAtStart = espAutoRotationDegrees

        setBusy(true)

        executeBackgroundTask("background task") {
            try {
                val endpoint =
                    if (latest) {
                        "/latest.jpg?ts=${System.currentTimeMillis()}"
                    } else {
                        "/capture.jpg?ts=${System.currentTimeMillis()}"
                    }

                val jpegBytes = fetchEspJpeg(endpoint)
                val photoFile = saveEspJpegBytesToCache(
                    bytes = jpegBytes,
                    prefix = ESP_CAPTURE_FILE_PREFIX,
                    correction = espImageCorrectionAtStart,
                    autoRotationDegrees = espAutoRotationDegreesAtStart
                )

                val displayBitmap = decodeBitmapWithCorrectOrientation(
                    photoFile,
                    configuredDisplayImageMaxDimension()
                )

                if (espShutdownCommandGuardActive()) {
                    runOnUiThread {
                        setBusy(false)
                        setStatus("Ignored ESP photo result because the device is entering sleep.")
                        updateCounts()
                    }
                    return@executeBackgroundTask
                }

                if (addToPending) {
                    addPendingPhoto(photoFile)
                }

                runOnUiThread {
                    imageView.setImageBitmap(displayBitmap)
                    setStatus("Photo captured. Press/hold the camera button, or tap Send Images, to ask AI.")
                    setBusy(false)
                    updateCounts()
                    speak("Photo ${pendingPhotoCount()} ready.")
                }
            } catch (e: Exception) {
                e.printStackTrace()

                runOnUiThread {
                    setBusy(false)
                    setStatus("ESP snapshot failed: ${e.message ?: e.javaClass.simpleName}")
                    updateCounts()
                    speak(spokenEspCaptureFailureMessage(e.message ?: e.javaClass.simpleName))
                }
            }
        }
    }

    private fun defaultAiSettings(): AiSettings {
        val provider = defaultAiProvider()

        return AiSettings(
            provider = provider,
            model = defaultModelForProviderOrOpenAi(provider),
            temperature = BuildConfig.OPENAI_TEMPERATURE.trim(),
            maxOutputTokens = BuildConfig.OPENAI_MAX_OUTPUT_TOKENS,
            maxOutputTokensRetry = BuildConfig.OPENAI_MAX_OUTPUT_TOKENS_RETRY,
            contextMaxMessages = BuildConfig.OPENAI_CONTEXT_MAX_MESSAGES,
            contextMaxChars = BuildConfig.OPENAI_CONTEXT_MAX_CHARS,
            answerMaxChars = BuildConfig.OPENAI_ANSWER_MAX_CHARS,
            imageDetail = BuildConfig.OPENAI_IMAGE_DETAIL.trim(),
            reasoningEffort = BuildConfig.OPENAI_REASONING_EFFORT.trim(),
            textVerbosity = BuildConfig.OPENAI_TEXT_VERBOSITY.trim(),
            previousResponseEnabled = BuildConfig.OPENAI_PREVIOUS_RESPONSE_ENABLED,
            requestRetryCount = BuildConfig.OPENAI_REQUEST_RETRY_COUNT,
            ignoreUnsupportedSettings = BuildConfig.OPENAI_IGNORE_UNSUPPORTED_SETTINGS
        )
    }

    private fun defaultAiProvider(): String {
        return try {
            normalizedAiProvider(BuildConfig.AI_PROVIDER)
        } catch (_: Exception) {
            PROVIDER_OPENAI
        }
    }

    private fun defaultModelForProviderOrOpenAi(provider: String): String {
        return try {
            defaultModelForProvider(provider)
        } catch (_: Exception) {
            BuildConfig.OPENAI_MODEL.trim()
        }
    }

    private fun defaultModelForProvider(provider: String): String {
        return when (normalizedAiProvider(provider)) {
            PROVIDER_GEMINI_STUDIO -> providerSafeDefaultModel(
                configuredModel = BuildConfig.GEMINI_MODEL.trim(),
                provider = PROVIDER_GEMINI_STUDIO,
                fallback = "gemini-2.5-flash"
            )

            PROVIDER_CLAUDE -> providerSafeDefaultModel(
                configuredModel = BuildConfig.CLAUDE_MODEL.trim()
                    .ifBlank { BuildConfig.ANTHROPIC_MODEL.trim() },
                provider = PROVIDER_CLAUDE,
                fallback = DEFAULT_CLAUDE_MODEL
            )

            else -> providerSafeDefaultModel(
                configuredModel = BuildConfig.OPENAI_MODEL.trim(),
                provider = PROVIDER_OPENAI,
                fallback = "gpt-5.2"
            )
        }
    }

    private fun providerSafeDefaultModel(
        configuredModel: String,
        provider: String,
        fallback: String
    ): String {
        val model = configuredModel.trim()

        if (model.isBlank() || modelLooksIncompatibleWithProvider(model, provider)) {
            return fallback
        }

        return model
    }

    private fun modelLooksIncompatibleWithProvider(
        model: String,
        provider: String
    ): Boolean {
        val normalizedProvider = normalizedAiProvider(provider)
        val lowerModel = model.trim()
            .lowercase(Locale.US)
            .removePrefix("models/")

        if (lowerModel.isBlank()) {
            return false
        }

        return when (normalizedProvider) {
            PROVIDER_GEMINI_STUDIO ->
                lowerModel.startsWith("gpt-") ||
                        lowerModel == "gpt" ||
                        lowerModel.startsWith("o1") ||
                        lowerModel.startsWith("o3") ||
                        lowerModel.startsWith("o4") ||
                        lowerModel.startsWith("chatgpt") ||
                        lowerModel.startsWith("claude") ||
                        lowerModel.contains("openai") ||
                        lowerModel.contains("anthropic")

            PROVIDER_CLAUDE ->
                lowerModel.startsWith("gpt-") ||
                        lowerModel == "gpt" ||
                        lowerModel.startsWith("o1") ||
                        lowerModel.startsWith("o3") ||
                        lowerModel.startsWith("o4") ||
                        lowerModel.startsWith("chatgpt") ||
                        lowerModel.startsWith("gemini") ||
                        lowerModel.startsWith("learnlm") ||
                        lowerModel.contains("openai") ||
                        lowerModel.contains("google")

            else ->
                lowerModel.startsWith("gemini") ||
                        lowerModel.startsWith("learnlm") ||
                        lowerModel.startsWith("claude") ||
                        lowerModel.contains("anthropic")
        }
    }

    private fun modelLocalPropertiesName(provider: String): String {
        return when (normalizedAiProvider(provider)) {
            PROVIDER_GEMINI_STUDIO -> "gemini.model"
            PROVIDER_CLAUDE -> "claude.model"
            else -> "openai.model"
        }
    }

    private fun normalizedAiProvider(rawValue: String): String {
        val value = rawValue.trim().lowercase(Locale.US)

        return when (value) {
            "",
            PROVIDER_OPENAI,
            "open_ai",
            "open-ai",
            "responses" -> PROVIDER_OPENAI

            PROVIDER_GEMINI_STUDIO,
            "gemini_studio",
            "gemini-studio",
            "geministudio",
            "google",
            "google_ai",
            "google-ai",
            "google_ai_studio",
            "google-ai-studio",
            "ai_studio",
            "aistudio" -> PROVIDER_GEMINI_STUDIO

            PROVIDER_CLAUDE,
            "claude_ai",
            "claude-ai",
            "anthropic",
            "anthropic_ai",
            "anthropic-ai",
            "anthropic_claude",
            "anthropic-claude" -> PROVIDER_CLAUDE

            else -> throw Exception("Unsupported AI provider '$rawValue'. Use openai, gemini, or claude.")
        }
    }

    private fun aiProviderDisplayName(provider: String): String {
        return when (normalizedAiProvider(provider)) {
            PROVIDER_GEMINI_STUDIO -> "Gemini Studio"
            PROVIDER_CLAUDE -> "Claude"
            else -> "OpenAI"
        }
    }

    private fun apiKeyLocalPropertiesName(provider: String): String {
        return when (normalizedAiProvider(provider)) {
            PROVIDER_GEMINI_STUDIO -> "gemini.api.key"
            PROVIDER_CLAUDE -> "anthropic.api.key"
            else -> "openai.api.key"
        }
    }

    private fun geminiStudioApiKey(): String {
        return BuildConfig.GEMINI_API_KEY.trim()
            .ifBlank { BuildConfig.GEMINI_STUDIO_API_KEY.trim() }
            .ifBlank { BuildConfig.GEMINISTUDIO_API_KEY.trim() }
            .ifBlank { BuildConfig.GOOGLE_AI_API_KEY.trim() }
    }

    private fun claudeApiKey(): String {
        return BuildConfig.ANTHROPIC_API_KEY.trim()
            .ifBlank { BuildConfig.CLAUDE_API_KEY.trim() }
    }

    private fun apiKeyForProvider(provider: String): String {
        return when (normalizedAiProvider(provider)) {
            PROVIDER_GEMINI_STUDIO -> geminiStudioApiKey()
            PROVIDER_CLAUDE -> claudeApiKey()
            else -> BuildConfig.OPENAI_API_KEY.trim()
        }
    }

    private fun hasAiApiKeyForProvider(provider: String): Boolean {
        return apiKeyForProvider(provider).isNotBlank()
    }

    private fun missingApiKeyMessage(provider: String): String {
        val providerName = aiProviderDisplayName(provider)
        val propertyName = apiKeyLocalPropertiesName(provider)

        return when (normalizedAiProvider(provider)) {
            PROVIDER_GEMINI_STUDIO ->
                "$providerName API key is missing. Add gemini.api.key=YOUR_KEY " +
                        "(or gemini.studio.api.key=YOUR_KEY) to local.properties, then rebuild the app."

            PROVIDER_CLAUDE ->
                "$providerName API key is missing. Add anthropic.api.key=YOUR_KEY " +
                        "(or claude.api.key=YOUR_KEY) to local.properties, then rebuild the app."

            else ->
                "$providerName API key is missing. Add $propertyName=YOUR_KEY to local.properties, then rebuild the app."
        }
    }

    private fun aiSettingEditText(
        preferenceKey: String,
        defaultValue: String,
        inputTypeValue: Int = InputType.TYPE_CLASS_TEXT
    ): EditText {
        return EditText(this).apply {
            setText(readSavedAiSetting(preferenceKey, defaultValue))
            setSingleLine(true)
            textSize = 14.5f
            inputType = inputTypeValue
            addTextChangedListener(
                object : TextWatcher {
                    override fun beforeTextChanged(
                        s: CharSequence?,
                        start: Int,
                        count: Int,
                        after: Int
                    ) {
                    }

                    override fun onTextChanged(
                        s: CharSequence?,
                        start: Int,
                        before: Int,
                        count: Int
                    ) {
                    }

                    override fun afterTextChanged(s: Editable?) {
                        if (suppressAiSettingsPersistence) {
                            return
                        }

                        aiSettingsPreferences.edit()
                            .putString(preferenceKey, s?.toString().orEmpty())
                            .apply()

                        updateAiSettingsSummary()
                    }
                }
            )
        }
    }

    private fun appSettingEditText(
        preferenceKey: String,
        defaultValue: String,
        inputTypeValue: Int = InputType.TYPE_CLASS_TEXT
    ): EditText {
        return EditText(this).apply {
            setText(readSavedAppSetting(preferenceKey, defaultValue))
            setSingleLine(true)
            textSize = 14.5f
            inputType = inputTypeValue
            addTextChangedListener(
                object : TextWatcher {
                    override fun beforeTextChanged(
                        s: CharSequence?,
                        start: Int,
                        count: Int,
                        after: Int
                    ) {
                    }

                    override fun onTextChanged(
                        s: CharSequence?,
                        start: Int,
                        before: Int,
                        count: Int
                    ) {
                    }

                    override fun afterTextChanged(s: Editable?) {
                        saveAppSetting(preferenceKey, s?.toString().orEmpty())
                    }
                }
            )
        }
    }

    private fun installProviderModelAutoSwitch() {
        if (!::providerEditText.isInitialized || !::modelEditText.isInitialized) {
            return
        }

        lastProviderForModelAutoSwitch =
            try {
                normalizedAiProvider(textOf(providerEditText).ifBlank { defaultAiProvider() })
            } catch (_: Exception) {
                defaultAiProvider()
            }

        providerEditText.addTextChangedListener(
            object : TextWatcher {
                override fun beforeTextChanged(
                    s: CharSequence?,
                    start: Int,
                    count: Int,
                    after: Int
                ) {
                }

                override fun onTextChanged(
                    s: CharSequence?,
                    start: Int,
                    before: Int,
                    count: Int
                ) {
                }

                override fun afterTextChanged(s: Editable?) {
                    if (suppressAiSettingsPersistence) {
                        return
                    }

                    val newProvider =
                        try {
                            normalizedAiProvider(
                                s?.toString()?.trim().orEmpty()
                                    .ifBlank { defaultAiProvider() }
                            )
                        } catch (_: Exception) {
                            return
                        }

                    val oldProvider =
                        lastProviderForModelAutoSwitch.ifBlank { newProvider }

                    if (newProvider == oldProvider) {
                        return
                    }

                    lastProviderForModelAutoSwitch = newProvider

                    val currentModel = textOf(modelEditText)
                    val oldDefault = defaultModelForProviderOrOpenAi(oldProvider)
                    val shouldReplaceModel =
                        currentModel.isBlank() ||
                                currentModel.equals(oldDefault, ignoreCase = true) ||
                                modelLooksIncompatibleWithProvider(currentModel, newProvider)

                    if (shouldReplaceModel) {
                        val newDefault = defaultModelForProviderOrOpenAi(newProvider)

                        if (newDefault.isNotBlank() && currentModel != newDefault) {
                            modelEditText.setText(newDefault)
                            modelEditText.setSelection(modelEditText.text?.length ?: 0)
                        }
                    }

                    updateAiSettingsSummary()
                }
            }
        )
    }

    private fun readSavedAiSetting(
        preferenceKey: String,
        defaultValue: String
    ): String {
        return if (::aiSettingsPreferences.isInitialized) {
            aiSettingsPreferences.getString(preferenceKey, null) ?: defaultValue
        } else {
            defaultValue
        }
    }

private fun migrateEspImageCorrectionDefaultToFirmware() {
        if (!::appPreferences.isInitialized) {
            return
        }

        if (appPreferences.getBoolean(PREF_ESP_IMAGE_CORRECTION_MIGRATED_TO_FIRMWARE, false)) {
            return
        }

        val savedValue = appPreferences.getString(PREF_ESP_IMAGE_CORRECTION, null)
        val savedNormalized =
            savedValue?.let { normalizedEspImageCorrection(it) }.orEmpty()

        val shouldMoveToFirmwarePassthrough =
            savedValue == null ||
                    savedNormalized == "none" ||
                    savedNormalized == "auto" ||
                    savedNormalized == "auto_ccw" ||
                    savedNormalized == "phone" ||
                    savedNormalized == "phone_ccw" ||
                    savedNormalized ==
                    normalizedEspImageCorrection(LEGACY_DEFAULT_ESP_IMAGE_CORRECTION)

        appPreferences.edit().apply {
            if (shouldMoveToFirmwarePassthrough) {
                putString(PREF_ESP_IMAGE_CORRECTION, DEFAULT_ESP_IMAGE_CORRECTION)
            }

            putBoolean(PREF_ESP_IMAGE_CORRECTION_MIGRATED_TO_FIRMWARE, true)
        }.apply()
    }

    private fun readSavedAppSetting(
        preferenceKey: String,
        defaultValue: String
    ): String {
        return if (::appPreferences.isInitialized) {
            appPreferences.getString(preferenceKey, null) ?: defaultValue
        } else {
            defaultValue
        }
    }

    private fun saveAppSetting(
        preferenceKey: String,
        value: String
    ) {
        if (!::appPreferences.isInitialized) {
            return
        }

        appPreferences.edit()
            .putString(preferenceKey, value)
            .apply()
    }

    private fun persistAppSettingsNow() {
        if (!::appPreferences.isInitialized ||
            !::promptEditText.isInitialized ||
            !::espUrlEditText.isInitialized
        ) {
            return
        }

        appPreferences.edit()
            .putString(PREF_REQUEST_PROMPT, promptEditText.text?.toString().orEmpty())
            .putString(
                PREF_ESP_BASE_URL,
                espUrlEditText.text?.toString()?.trim()?.ifBlank { DEFAULT_ESP_BASE_URL }
                    ?: DEFAULT_ESP_BASE_URL
            )
            .putString(
                PREF_ESP_IMAGE_CORRECTION,
                if (::espImageCorrectionEditText.isInitialized) {
                    espImageCorrectionEditText.text?.toString().orEmpty()
                } else {
                    DEFAULT_ESP_IMAGE_CORRECTION
                }
            )
            .putString(
                PREF_TOUCH_ACTIVATION_DELTA,
                if (::touchActivationDeltaEditText.isInitialized) {
                    touchActivationDeltaEditText.text?.toString().orEmpty()
                } else {
                    readSavedAppSetting(PREF_TOUCH_ACTIVATION_DELTA, DEFAULT_TOUCH_ACTIVATION_DELTA)
                }
            )
            .putString(
                PREF_TOUCH_THRESHOLD_PERCENT,
                if (::touchThresholdPercentEditText.isInitialized) {
                    touchThresholdPercentEditText.text?.toString().orEmpty()
                } else {
                    readSavedAppSetting(PREF_TOUCH_THRESHOLD_PERCENT, DEFAULT_TOUCH_THRESHOLD_PERCENT)
                }
            )
            .putString(
                PREF_TOUCH_MIN_DELTA,
                if (::touchMinDeltaEditText.isInitialized) {
                    touchMinDeltaEditText.text?.toString().orEmpty()
                } else {
                    readSavedAppSetting(PREF_TOUCH_MIN_DELTA, DEFAULT_TOUCH_MIN_DELTA)
                }
            )
            .putString(
                PREF_POWER_COUNTDOWN_SECONDS,
                if (::powerCountdownSecondsEditText.isInitialized) {
                    powerCountdownSecondsEditText.text?.toString().orEmpty()
                } else {
                    readSavedAppSetting(PREF_POWER_COUNTDOWN_SECONDS, DEFAULT_POWER_COUNTDOWN_SECONDS)
                }
            )
            .putString(
                PREF_WIFI_TX_POWER_DBM,
                if (::wifiTxPowerDbmEditText.isInitialized) {
                    wifiTxPowerDbmEditText.text?.toString().orEmpty()
                } else {
                    readSavedAppSetting(PREF_WIFI_TX_POWER_DBM, DEFAULT_WIFI_TX_POWER_DBM)
                }
            )
            .putString(
                PREF_WIFI_POWER_SAVE_MODE,
                if (::wifiPowerSaveModeEditText.isInitialized) {
                    wifiPowerSaveModeEditText.text?.toString().orEmpty()
                } else {
                    readSavedAppSetting(PREF_WIFI_POWER_SAVE_MODE, DEFAULT_WIFI_POWER_SAVE_MODE)
                }
            )
            .putString(
                PREF_WIFI_AP_CHANNEL,
                if (::wifiApChannelEditText.isInitialized) {
                    wifiApChannelEditText.text?.toString().orEmpty()
                } else {
                    readSavedAppSetting(PREF_WIFI_AP_CHANNEL, DEFAULT_WIFI_AP_CHANNEL)
                }
            )
            .putString(
                PREF_WIFI_AP_BANDWIDTH_MHZ,
                if (::wifiApBandwidthMhzEditText.isInitialized) {
                    wifiApBandwidthMhzEditText.text?.toString().orEmpty()
                } else {
                    readSavedAppSetting(PREF_WIFI_AP_BANDWIDTH_MHZ, DEFAULT_WIFI_AP_BANDWIDTH_MHZ)
                }
            )
            .putString(
                PREF_TTS_SPEECH_RATE,
                if (::ttsSpeechRateEditText.isInitialized) {
                    ttsSpeechRateEditText.text?.toString().orEmpty()
                } else {
                    readSavedAppSetting(PREF_TTS_SPEECH_RATE, DEFAULT_TTS_SPEECH_RATE)
                }
            )
            .commit()
    }

    private fun currentAiSettingsFromUi(): AiSettings {
        val defaults = defaultAiSettings()
        val provider = normalizedAiProvider(textOf(providerEditText).ifBlank { defaults.provider })
        val model = textOf(modelEditText).ifBlank {
            defaultModelForProviderOrOpenAi(provider).ifBlank { defaults.model }
        }

        if (model.isBlank()) {
            throw Exception(
                "Model is blank. Set ${modelLocalPropertiesName(provider)} in local.properties or type a model in the app."
            )
        }

        return AiSettings(
            provider = provider,
            model = model,
            temperature = textOf(temperatureEditText),
            maxOutputTokens = parseNonNegativeIntAiSetting(
                label = "max output tokens",
                rawValue = textOf(maxOutputTokensEditText),
                defaultValue = defaults.maxOutputTokens
            ),
            maxOutputTokensRetry = parseNonNegativeIntAiSetting(
                label = "retry max output tokens",
                rawValue = textOf(maxOutputTokensRetryEditText),
                defaultValue = defaults.maxOutputTokensRetry
            ),
            contextMaxMessages = parseNonNegativeIntAiSetting(
                label = "context max messages",
                rawValue = textOf(contextMaxMessagesEditText),
                defaultValue = defaults.contextMaxMessages
            ),
            contextMaxChars = parseNonNegativeIntAiSetting(
                label = "context max characters",
                rawValue = textOf(contextMaxCharsEditText),
                defaultValue = defaults.contextMaxChars
            ),
            answerMaxChars = parseNonNegativeIntAiSetting(
                label = "answer max characters",
                rawValue = textOf(answerMaxCharsEditText),
                defaultValue = defaults.answerMaxChars
            ),
            imageDetail = textOf(imageDetailEditText),
            reasoningEffort = textOf(reasoningEffortEditText),
            textVerbosity = textOf(textVerbosityEditText),
            previousResponseEnabled = parseBooleanAiSetting(
                label = "previous_response_id enabled",
                rawValue = textOf(previousResponseEnabledEditText),
                defaultValue = defaults.previousResponseEnabled
            ),
            requestRetryCount = parseNonNegativeIntAiSetting(
                label = "request retry count",
                rawValue = textOf(requestRetryCountEditText),
                defaultValue = defaults.requestRetryCount
            ),
            ignoreUnsupportedSettings = parseBooleanAiSetting(
                label = "ignore unsupported settings",
                rawValue = textOf(ignoreUnsupportedSettingsEditText),
                defaultValue = defaults.ignoreUnsupportedSettings
            )
        )
    }

    private fun textOf(editText: EditText): String {
        return editText.text?.toString()?.trim().orEmpty()
    }

    private fun parseNonNegativeIntAiSetting(
        label: String,
        rawValue: String,
        defaultValue: Int
    ): Int {
        val value = rawValue.trim()

        if (value.isBlank() || value.equals("default", ignoreCase = true)) {
            return defaultValue
        }

        if (value.equals("omit", ignoreCase = true) ||
            value.equals("none", ignoreCase = true)
        ) {
            return 0
        }

        val parsed = value.toIntOrNull()
            ?: throw Exception("Invalid $label '$value'. Use a whole number.")

        if (parsed < 0) {
            throw Exception("Invalid $label '$value'. Use 0 or a positive whole number.")
        }

        return parsed
    }

    private fun parseBooleanAiSetting(
        label: String,
        rawValue: String,
        defaultValue: Boolean
    ): Boolean {
        val value = rawValue.trim().lowercase(Locale.US)

        if (value.isBlank() || value == "default") {
            return defaultValue
        }

        return when (value) {
            "true", "1", "yes", "y", "on" -> true
            "false", "0", "no", "n", "off" -> false
            else -> throw Exception("Invalid $label '$rawValue'. Use true or false.")
        }
    }

    private fun resetAiSettingsToConfigDefaults() {
        val defaults = defaultAiSettings()

        suppressAiSettingsPersistence = true

        try {
            aiSettingsPreferences.edit().clear().apply()

            providerEditText.setText(defaults.provider)
            modelEditText.setText(defaults.model)
            temperatureEditText.setText(defaults.temperature)
            maxOutputTokensEditText.setText(defaults.maxOutputTokens.toString())
            maxOutputTokensRetryEditText.setText(defaults.maxOutputTokensRetry.toString())
            contextMaxMessagesEditText.setText(defaults.contextMaxMessages.toString())
            contextMaxCharsEditText.setText(defaults.contextMaxChars.toString())
            answerMaxCharsEditText.setText(defaults.answerMaxChars.toString())
            imageDetailEditText.setText(defaults.imageDetail)
            reasoningEffortEditText.setText(defaults.reasoningEffort)
            textVerbosityEditText.setText(defaults.textVerbosity)
            previousResponseEnabledEditText.setText(defaults.previousResponseEnabled.toString())
            requestRetryCountEditText.setText(defaults.requestRetryCount.toString())
            ignoreUnsupportedSettingsEditText.setText(defaults.ignoreUnsupportedSettings.toString())
        } finally {
            suppressAiSettingsPersistence = false
        }

        updateAiSettingsSummary()
        setStatus("AI settings reset to configuration defaults.")
        Toast.makeText(this, "AI settings reset to config defaults.", Toast.LENGTH_SHORT).show()
    }

    private fun updateAiSettingsSummary() {
        if (!::aiSettingsSummaryText.isInitialized) {
            return
        }

        try {
            val settings = currentAiSettingsFromUi()

            aiSettingsSummaryText.text =
                "AI requests will use: provider=${aiProviderDisplayName(settings.provider)}; " +
                        "model=${settings.model}; " +
                        "temp=${formatOptionalAiString(settings.temperature)}; " +
                        "max_tokens=${formatAiMaxTokensSummary(settings)}; " +
                        "retry_tokens=${formatAiRetryTokensSummary(settings)}; " +
                        "answer_chars=${formatZeroAs(settings.answerMaxChars, "uncapped")}; " +
                        "effort=${formatOptionalAiString(settings.reasoningEffort)}; " +
                        "verbosity=${formatOptionalAiString(settings.textVerbosity)}; " +
                        "image_detail=${configuredOptionalString(settings.imageDetail).ifBlank { "high" }}; " +
                        "esp_orientation_mode=${currentEspImageCorrectionFromUi()}; " +
                        "api_image=single_corrected_ESP_JPEG_no_AI_orientation_variants; " +
                        "preview_px=${configuredDisplayImageMaxDimension()}; " +
                        "previous_response_id=${if (settings.provider == PROVIDER_OPENAI) settings.previousResponseEnabled.toString() else "n/a (${aiProviderDisplayName(settings.provider)} uses local context)"}."
        } catch (e: Exception) {
            aiSettingsSummaryText.text =
                "AI settings need attention: ${e.message ?: e.javaClass.simpleName}"
        }
    }

    private fun formatOptionalAiString(rawValue: String): String {
        return configuredOptionalString(rawValue).ifBlank { "omitted" }
    }

    private fun formatZeroAs(value: Int, zeroLabel: String): String {
        return if (value <= 0) {
            zeroLabel
        } else {
            value.toString()
        }
    }

    private fun formatAiMaxTokensSummary(settings: AiSettings): String {
        return if (settings.maxOutputTokens > 0) {
            settings.maxOutputTokens.toString()
        } else if (settings.provider == PROVIDER_CLAUDE) {
            "$DEFAULT_CLAUDE_MAX_TOKENS initial; auto/as-needed"
        } else {
            "omitted; provider/as-needed"
        }
    }

    private fun formatAiRetryTokensSummary(settings: AiSettings): String {
        return if (settings.maxOutputTokensRetry > 0) {
            settings.maxOutputTokensRetry.toString()
        } else if (settings.maxOutputTokens <= 0) {
            "auto/as-needed"
        } else {
            "off"
        }
    }

    private fun configuredDisplayImageMaxDimension(): Int {
        return BuildConfig.IMAGE_DISPLAY_MAX_DIMENSION.coerceAtLeast(1)
    }

    private fun currentEspImageCorrectionFromUi(): String {
        val rawValue =
            if (::espImageCorrectionEditText.isInitialized) {
                espImageCorrectionEditText.text?.toString().orEmpty()
            } else {
                readSavedAppSetting(PREF_ESP_IMAGE_CORRECTION, DEFAULT_ESP_IMAGE_CORRECTION)
            }

        return normalizedEspImageCorrection(rawValue)
    }

    private fun normalizedEspImageCorrection(rawValue: String): String {
        val compact = rawValue
            .trim()
            .lowercase(Locale.US)
            .replace(" ", "")
            .replace("_", "")
            .replace("-", "")

        return when (compact) {
            "",
            "default",
            "auto",
            "phoneauto",
            "autorotate",
            "autorotation",
            "cellphone",
            "cellphoneauto",
            "smartphone",
            "smartphoneauto" -> "auto"

            "autoccw",
            "autoreverse",
            "autocounterclockwise",
            "phoneautoccw",
            "cellphoneautoccw" -> "auto_ccw"

            "phone",
            "phoneonly",
            "automountoff",
            "autonomount",
            "nomountauto",
            "autonofixedmount",
            "nofixedmountauto" -> "phone"

            "phoneccw",
            "phoneonlyccw",
            "nomountautoccw",
            "autonomountccw" -> "phone_ccw"

            "rotate180",
            "rot180",
            "180",
            "upsidedown",
            "inverted",
            "flipboth",
            "hmirrorvflip",
            "vfliphmirror" -> "rotate180"

            "none",
            "off",
            "original",
            "passthrough",
            "nochange",
            "raw" -> "none"

            "rotate90",
            "rot90",
            "90" -> "rotate90"

            "rotate270",
            "rot270",
            "270",
            "rotate90ccw" -> "rotate270"

            "hmirror",
            "mirrorhorizontal",
            "horizontalmirror",
            "fliphorizontal",
            "horizontalflip" -> "hmirror"

            "vflip",
            "mirrorvertical",
            "verticalmirror",
            "flipvertical",
            "verticalflip" -> "vflip"

            else -> DEFAULT_ESP_IMAGE_CORRECTION
        }
    }

    private fun isEspAutoImageCorrection(correction: String): Boolean {
        return when (normalizedEspImageCorrection(correction)) {
            "auto",
            "auto_ccw",
            "phone",
            "phone_ccw" -> true

            else -> false
        }
    }

    private fun espAutoRotationDegreesForMode(
        correction: String,
        phoneRotationDegrees: Int
    ): Int {
        val degrees = ((phoneRotationDegrees % 360) + 360) % 360

        return when (normalizedEspImageCorrection(correction)) {
            "auto_ccw",
            "phone_ccw" -> (360 - degrees) % 360

            else -> degrees
        }
    }

    private fun autoModeUsesDefaultMountCorrection(correction: String): Boolean {
        return when (normalizedEspImageCorrection(correction)) {
            "auto",
            "auto_ccw" -> true

            else -> false
        }
    }

    private fun imageFileToBase64ForApi(photoFile: File): String {
        /*
         * Return this cached JPEG as-is. ESP auto/manual correction is applied
         * when the capture is saved into cache, before preview/upload. The AI gets
         * one already-corrected image; it is not asked to choose between rotated
         * duplicates.
         */
        if (!photoFile.exists() || photoFile.length() <= 0L) {
            throw Exception("Captured image is missing or empty: ${photoFile.name}")
        }

        return Base64.encodeToString(
            photoFile.readBytes(),
            Base64.NO_WRAP
        )
    }

    private fun currentImageRequestSnapshot(): ImageRequestSnapshot {
        return synchronized(photoLock) {
            pendingImageFiles.removeAll { !it.exists() || it.length() <= 0L }
            contextImageFiles.removeAll { !it.exists() || it.length() <= 0L }

            ImageRequestSnapshot(
                contextFiles = contextImageFiles.toList(),
                pendingFiles = pendingImageFiles.toList()
            )
        }
    }

    private fun filesForImageRequest(snapshot: ImageRequestSnapshot): List<File> {
        /*
         * Always send the full captured visual context:
         *   1. photos that were already accepted into context by earlier requests
         *   2. newly captured pending photos
         *
         * Do not silently take a new ESP photo here and do not drop older context
         * images. Clear Context is the explicit boundary for forgetting images.
         */
        return (snapshot.contextFiles + snapshot.pendingFiles)
            .distinctBy { it.absolutePath }
    }

    private fun imageRequestCompositionText(
        snapshot: ImageRequestSnapshot,
        requestImageCount: Int
    ): String {
        val contextCount = snapshot.contextFiles.size
        val pendingCount = snapshot.pendingFiles.size

        return when {
            contextCount > 0 && pendingCount > 0 ->
                "$requestImageCount captured image(s): $contextCount context + $pendingCount new"

            contextCount > 0 ->
                "$requestImageCount context image(s)"

            else ->
                "$requestImageCount new pending image(s)"
        }
    }

    private fun promoteSentPendingPhotosToContext(sentFiles: List<File>) {
        val sentPaths = sentFiles.mapTo(mutableSetOf()) { it.absolutePath }

        synchronized(photoLock) {
            val contextPaths = contextImageFiles.mapTo(mutableSetOf()) { it.absolutePath }

            pendingImageFiles
                .filter { sentPaths.contains(it.absolutePath) }
                .forEach { pendingFile ->
                    if (contextPaths.add(pendingFile.absolutePath)) {
                        contextImageFiles.add(pendingFile)
                    }
                }

            pendingImageFiles.removeAll { sentPaths.contains(it.absolutePath) }
        }
    }

    private fun requestAiForImageContext() {
        if (busy) return

        val aiSettingsAtStart =
            try {
                currentAiSettingsFromUi()
            } catch (e: Exception) {
                val message = "Invalid AI setting: ${e.message ?: e.javaClass.simpleName}"
                setStatus(message)
                Toast.makeText(this, message, Toast.LENGTH_LONG).show()
                speak("Invalid AI setting.")
                return
            }

        if (!hasAiApiKeyForProvider(aiSettingsAtStart.provider)) {
            val message = missingApiKeyMessage(aiSettingsAtStart.provider)
            setStatus(message)
            Toast.makeText(this, message, Toast.LENGTH_LONG).show()
            speak("API key is missing.")
            return
        }

        val startGeneration = contextGeneration
        val requestCancelGeneration = aiRequestCancelCounter.get()

        /*
         * FRESH_CAPTURE_TTS_AS_IS_PATCH_V1: preserve the typed AI prompt exactly.
         * Do not trim leading/trailing spaces or newlines before sending.
         */
        val promptAtStart = promptEditText.text?.toString().orEmpty()
            .ifBlank { DEFAULT_PROMPT }

        activeAiRequestInFlight = true
        setBusy(true)
        ensureNotificationPermissionForKeepAlive()
        startAiProcessingKeepAliveService()
        acquireProcessingWakeLock()
        setStatus("Preparing image context request...")
        resultText.text = "Processing..."
        speak("Processing.")

        executeBackgroundTask("background task") {
            try {
                val snapshot = currentImageRequestSnapshot()
                val filesToSend = filesForImageRequest(snapshot)

                if (filesToSend.isEmpty()) {
                    throw Exception(NO_CAPTURED_IMAGES_MESSAGE)
                }

                throwIfAiRequestCancelled(requestCancelGeneration)

                val prompt = promptAtStart

                val base64Images = filesToSend.map { photoFile ->
                    throwIfAiRequestCancelled(requestCancelGeneration)
                    imageFileToBase64ForApi(photoFile)
                }

                throwIfAiRequestCancelled(requestCancelGeneration)

                runOnUiThread {
                    setStatus(
                        "Sending ${imageRequestCompositionText(snapshot, filesToSend.size)} " +
                                "to ${aiProviderDisplayName(aiSettingsAtStart.provider)} ${aiSettingsAtStart.model} over mobile data..."
                    )
                    updateCounts()
                }

                val previousResponseIdAtStart = lastOpenAiResponseId
                val response = sendImagesToAi(
                    prompt = prompt,
                    base64Images = base64Images,
                    previousResponseId = previousResponseIdAtStart,
                    aiSettings = aiSettingsAtStart,
                    cancelGeneration = requestCancelGeneration
                )

                throwIfAiRequestCancelled(requestCancelGeneration)

                runOnUiThread {
                    if (startGeneration != contextGeneration) {
                        setBusy(false)
                        setStatus("Old AI result ignored because context was cleared.")
                        updateCounts()
                        finishAiRequestUi()
                        return@runOnUiThread
                    }

                    lastAnswer = response.answer
                    if (response.responseId.isNotBlank()) {
                        lastOpenAiResponseId = response.responseId
                    }

                    /*
                     * Keep successfully sent images as visual context. Do not
                     * delete/rewrite them here; subsequent requests without new
                     * captures reuse these exact files until Clear Context.
                     */
                    promoteSentPendingPhotosToContext(filesToSend)

                    conversationTranscript.add("User: $prompt")
                    conversationTranscript.add("Assistant: ${response.answer}")
                    trimTranscript()

                    resultText.text = response.answer

                    val ignoredSettingsMessage =
                        if (response.ignoredApiSettings.isNotEmpty()) {
                            " Ignored unsupported AI setting(s): ${response.ignoredApiSettings.joinToString(", ")}."
                        } else {
                            ""
                        }

                    setStatus("Done with ${aiProviderDisplayName(aiSettingsAtStart.provider)} ${aiSettingsAtStart.model}.$ignoredSettingsMessage Audio should play through the current Bluetooth output.")
                    setBusy(false)
                    updateCounts()
                    speakAiAnswer(response.answer)
                    finishAiRequestUi()
                }
            } catch (e: Exception) {
                val wasCancelled =
                    isAiRequestCancelled(requestCancelGeneration) || e is CancellationException

                if (!wasCancelled) {
                    e.printStackTrace()
                }

                runOnUiThread {
                    if (wasCancelled) {
                        resultText.text = "Request cancelled."
                        setStatus("AI request cancelled. Pending photos were kept so you can send again.")
                        setBusy(false)
                        updateCounts()
                        speak("Request cancelled.")
                        finishAiRequestUi()
                        return@runOnUiThread
                    }

                    val errorMessage = e.message ?: e.javaClass.simpleName
                    val noImages = errorMessage == NO_CAPTURED_IMAGES_MESSAGE

                    resultText.text = "Error: $errorMessage"
                    setStatus(
                        if (noImages) {
                            NO_CAPTURED_IMAGES_MESSAGE
                        } else {
                            "Failed: $errorMessage"
                        }
                    )
                    setBusy(false)
                    updateCounts()
                    speak(
                        if (noImages) {
                            "No photos in context. Take a photo first."
                        } else {
                            spokenAiErrorMessage(errorMessage)
                        }
                    )
                    finishAiRequestUi()
                }
            }
        }
    }

    private fun spokenEspCaptureFailureMessage(errorMessage: String): String {
        val lower = errorMessage.lowercase(Locale.US)

        return when {
            lower.contains("failed to connect") ||
                    lower.contains("connectexception") ||
                    lower.contains("econnaborted") ||
                    lower.contains("connection refused") ||
                    lower.contains("no route") ||
                    lower.contains("unreachable") ||
                    lower.contains("timed out") ||
                    lower.contains("timeout") ->
                "The ESP camera did not finish the snapshot in time. Keep the phone near the camera Wi-Fi and try again; max-quality images can take longer."

            lower.contains("esp http 404") ||
                    lower.contains("esp http 410") ->
                "No ESP photo is ready yet. Tap once to capture a photo first."

            lower.contains("esp http 500") ||
                    lower.contains("capture failed") ->
                "The ESP camera reported a capture failure."

            else ->
                "The ESP snapshot failed."
        }
    }

    private fun spokenAiErrorMessage(errorMessage: String): String {
        val lower = errorMessage.lowercase(Locale.US)

        return when {
            lower.contains("mobile data network") ||
                    lower.contains("cellular") ||
                    lower.contains("network is not available") ->
                "Mobile data is not available for the AI request. Keep mobile data on while connected to the camera Wi-Fi."

            lower.contains("timed out") ||
                    lower.contains("timeout") ->
                "The AI request timed out. Check mobile signal and try again."

            lower.contains("failed to connect") ||
                    lower.contains("unable to resolve host") ||
                    lower.contains("dns") ->
                "The phone could not reach the AI service. Check mobile data."

            lower.contains("401") ||
                    lower.contains("403") ||
                    lower.contains("api key") ->
                "The AI API key or permission was rejected."

            else ->
                "Sorry, there was an error processing the image."
        }
    }

    private fun throwIfAiRequestCancelled(cancelGeneration: Int) {
        if (isAiRequestCancelled(cancelGeneration)) {
            throw CancellationException("AI request cancelled.")
        }
    }

    private fun isAiRequestCancelled(cancelGeneration: Int): Boolean {
        return aiRequestCancelCounter.get() != cancelGeneration
    }

    private fun executeAiHttpRequest(
        request: Request,
        cancelGeneration: Int
    ): okhttp3.Response {
        throwIfAiRequestCancelled(cancelGeneration)

        val call = aiClientForMobileData().newCall(request)
        activeAiCall = call

        if (isAiRequestCancelled(cancelGeneration)) {
            call.cancel()
        }

        return try {
            call.execute()
        } finally {
            if (activeAiCall === call) {
                activeAiCall = null
            }
        }
    }

    private fun acquireProcessingWakeLock() {
        if (!::powerManager.isInitialized) {
            return
        }

        val existingWakeLock = processingWakeLock

        if (existingWakeLock?.isHeld == true) {
            return
        }

        processingWakeLock =
            powerManager.newWakeLock(
                PowerManager.PARTIAL_WAKE_LOCK,
                "$packageName:AiProcessingWakeLock"
            ).apply {
                setReferenceCounted(false)
                acquire(AI_WAKE_LOCK_TIMEOUT_MS)
            }
    }

    private fun releaseProcessingWakeLock() {
        val wakeLock = processingWakeLock
        processingWakeLock = null

        try {
            if (wakeLock?.isHeld == true) {
                wakeLock.release()
            }
        } catch (_: Exception) {
        }
    }

    private fun finishAiRequestUi() {
        activeAiRequestInFlight = false
        activeAiCall = null
        releaseProcessingWakeLock()
        stopAiProcessingKeepAliveService()
    }

    private fun sendImagesToAi(
        prompt: String,
        base64Images: List<String>,
        previousResponseId: String,
        aiSettings: AiSettings,
        cancelGeneration: Int
    ): AiResponse {
        return when (aiSettings.provider) {
            PROVIDER_GEMINI_STUDIO -> sendImagesToGeminiStudio(
                prompt = prompt,
                base64Images = base64Images,
                aiSettings = aiSettings,
                cancelGeneration = cancelGeneration
            )

            PROVIDER_CLAUDE -> sendImagesToClaude(
                prompt = prompt,
                base64Images = base64Images,
                aiSettings = aiSettings,
                cancelGeneration = cancelGeneration
            )

            else -> sendImagesToOpenAi(
                prompt = prompt,
                base64Images = base64Images,
                previousResponseId = previousResponseId,
                aiSettings = aiSettings,
                cancelGeneration = cancelGeneration
            )
        }
    }

    private fun sendImagesToOpenAi(
        prompt: String,
        base64Images: List<String>,
        previousResponseId: String,
        aiSettings: AiSettings,
        cancelGeneration: Int
    ): AiResponse {
        val apiKey = BuildConfig.OPENAI_API_KEY.trim()

        if (apiKey.isBlank()) {
            throw Exception("OpenAI API key is missing.")
        }

        if (base64Images.isEmpty()) {
            throw Exception("No images were prepared for the AI request.")
        }

        val model = aiSettings.model.trim()

        if (model.isBlank()) {
            throw Exception("OpenAI model is missing. Type a model in the app or set openai.model in local.properties.")
        }

        val effectivePreviousResponseId =
            if (aiSettings.previousResponseEnabled) {
                previousResponseId
            } else {
                ""
            }

        val promptWithContext =
            buildPromptWithConfiguredContext(
                prompt = prompt,
                previousResponseId = effectivePreviousResponseId,
                aiSettings = aiSettings
            )

        val ignoredApiSettings = linkedSetOf<String>()
        var lastApiError = ""
        var maxOutputTokens = aiSettings.maxOutputTokens
        val attemptCount =
            if (aiSettings.requestRetryCount < 1) {
                1
            } else {
                aiSettings.requestRetryCount
            }

        repeat(attemptCount) {
            throwIfAiRequestCancelled(cancelGeneration)

            val requestJson = buildOpenAiRequestJson(
                model = model,
                promptWithContext = promptWithContext,
                base64Images = base64Images,
                previousResponseId = effectivePreviousResponseId,
                ignoredApiSettings = ignoredApiSettings,
                maxOutputTokens = maxOutputTokens,
                aiSettings = aiSettings
            )

            val requestBody = requestJson.toString()
                .toRequestBody("application/json".toMediaType())

            val request = Request.Builder()
                .url("https://api.openai.com/v1/responses")
                .addHeader("Authorization", "Bearer $apiKey")
                .addHeader("Content-Type", "application/json")
                .post(requestBody)
                .build()

            executeAiHttpRequest(request, cancelGeneration).use { response ->
                val responseBody = response.body?.string().orEmpty()

                if (response.isSuccessful) {
                    val responseJson = JSONObject(responseBody)
                    val visibleText = extractOutputText(responseJson)

                    if (visibleText.isNotBlank()) {
                        return AiResponse(
                            answer = applyAnswerMaxChars(visibleText, aiSettings),
                            responseId = responseJson.optString("id", ""),
                            ignoredApiSettings = ignoredApiSettings.toList()
                        )
                    }

                    lastApiError = buildNoTextOpenAiError(responseJson)

                    val retryTokens =
                        nextAsNeededMaxOutputTokens(
                            currentMaxTokens = maxOutputTokens,
                            aiSettings = aiSettings,
                            apiSettingName = "max_output_tokens",
                            ignoredApiSettings = ignoredApiSettings
                        )

                    if (isProbablyOutputTokenLimit(responseJson) &&
                        retryTokens > maxOutputTokens &&
                        !ignoredApiSettings.contains("max_output_tokens")
                    ) {
                        maxOutputTokens = retryTokens

                        runOnUiThread {
                            setStatus(
                                "AI returned no visible text because of max_output_tokens. " +
                                        "Retrying with as-needed max_output_tokens=$retryTokens..."
                            )
                        }

                        return@use
                    }

                    throw Exception(lastApiError)
                }

                val apiError = parseOpenAiErrorDetail(responseBody)
                val apiMessage = apiError.message.ifBlank { responseBody.take(800) }

                lastApiError = "OpenAI API error ${response.code}: $apiMessage"

                val unsupportedParameter =
                    findUnsupportedOptionalApiSetting(
                        apiError = apiError,
                        requestJson = requestJson
                    )

                if (aiSettings.ignoreUnsupportedSettings &&
                    unsupportedParameter.isNotBlank() &&
                    ignoredApiSettings.add(unsupportedParameter)
                ) {
                    runOnUiThread {
                        setStatus("Model rejected API setting '$unsupportedParameter'. Retrying without it...")
                    }

                    return@use
                }

                throw Exception(lastApiError)
            }
        }

        throw Exception(
            if (ignoredApiSettings.isNotEmpty()) {
                "$lastApiError. Retried without unsupported setting(s): ${ignoredApiSettings.joinToString(", ")}."
            } else {
                lastApiError.ifBlank { "OpenAI API request failed." }
            }
        )
    }


    private fun sendImagesToClaude(
        prompt: String,
        base64Images: List<String>,
        aiSettings: AiSettings,
        cancelGeneration: Int
    ): AiResponse {
        val apiKey = claudeApiKey()

        if (apiKey.isBlank()) {
            throw Exception("Claude API key is missing.")
        }

        if (base64Images.isEmpty()) {
            throw Exception("No images were prepared for the AI request.")
        }

        val model = aiSettings.model.trim()

        if (model.isBlank()) {
            throw Exception("Claude model is missing. Type a model in the app or set claude.model in local.properties.")
        }

        /*
         * Anthropic's Messages API does not support OpenAI previous_response_id.
         * Keep the same app behavior by using the local transcript/context block.
         */
        val promptWithContext =
            buildPromptWithConfiguredContext(
                prompt = prompt,
                previousResponseId = "",
                aiSettings = aiSettings
            )

        val ignoredApiSettings = linkedSetOf<String>()
        var lastApiError = ""
        var maxTokens = configuredClaudeMaxTokens(aiSettings.maxOutputTokens)
        val attemptCount =
            if (aiSettings.requestRetryCount < 1) {
                1
            } else {
                aiSettings.requestRetryCount
            }

        repeat(attemptCount) {
            throwIfAiRequestCancelled(cancelGeneration)

            val requestJson = buildClaudeRequestJson(
                model = model,
                promptWithContext = promptWithContext,
                base64Images = base64Images,
                ignoredApiSettings = ignoredApiSettings,
                maxTokens = maxTokens,
                aiSettings = aiSettings
            )

            val requestBody = requestJson.toString()
                .toRequestBody("application/json".toMediaType())

            val request = Request.Builder()
                .url("https://api.anthropic.com/v1/messages")
                .addHeader("Content-Type", "application/json")
                .addHeader("x-api-key", apiKey)
                .addHeader("anthropic-version", "2023-06-01")
                .post(requestBody)
                .build()

            executeAiHttpRequest(request, cancelGeneration).use { response ->
                val responseBody = response.body?.string().orEmpty()

                if (response.isSuccessful) {
                    val responseJson = JSONObject(responseBody)
                    val visibleText = extractClaudeOutputText(responseJson)

                    if (visibleText.isNotBlank()) {
                        return AiResponse(
                            answer = applyAnswerMaxChars(visibleText, aiSettings),
                            responseId = "",
                            ignoredApiSettings = ignoredApiSettings.toList()
                        )
                    }

                    lastApiError = buildNoTextClaudeError(responseJson)

                    val retryTokens =
                        nextAsNeededMaxOutputTokens(
                            currentMaxTokens = maxTokens,
                            aiSettings = aiSettings,
                            apiSettingName = "max_tokens",
                            ignoredApiSettings = ignoredApiSettings
                        )

                    if (isProbablyClaudeOutputTokenLimit(responseJson) &&
                        retryTokens > maxTokens
                    ) {
                        maxTokens = retryTokens

                        runOnUiThread {
                            setStatus(
                                "Claude returned no visible text because of max_tokens. " +
                                        "Retrying with as-needed max_tokens=$retryTokens..."
                            )
                        }

                        return@use
                    }

                    throw Exception(lastApiError)
                }

                val apiError = parseClaudeErrorDetail(responseBody)
                val apiMessage = apiError.message.ifBlank { responseBody.take(800) }

                lastApiError = "Claude API error ${response.code}: $apiMessage"

                val unsupportedParameter =
                    findUnsupportedClaudeOptionalApiSetting(
                        apiError = apiError,
                        requestJson = requestJson
                    )

                if (aiSettings.ignoreUnsupportedSettings &&
                    unsupportedParameter.isNotBlank() &&
                    ignoredApiSettings.add(unsupportedParameter)
                ) {
                    runOnUiThread {
                        setStatus("Claude rejected API setting '$unsupportedParameter'. Retrying without it...")
                    }

                    return@use
                }

                throw Exception(lastApiError)
            }
        }

        throw Exception(
            if (ignoredApiSettings.isNotEmpty()) {
                "$lastApiError. Retried without unsupported Claude setting(s): ${ignoredApiSettings.joinToString(", ")}."
            } else {
                lastApiError.ifBlank { "Claude API request failed." }
            }
        )
    }

    private fun configuredClaudeMaxTokens(maxOutputTokens: Int): Int {
        return if (maxOutputTokens > 0) {
            maxOutputTokens
        } else {
            DEFAULT_CLAUDE_MAX_TOKENS
        }
    }

    private fun nextAsNeededMaxOutputTokens(
        currentMaxTokens: Int,
        aiSettings: AiSettings,
        apiSettingName: String,
        ignoredApiSettings: Set<String>
    ): Int {
        if (ignoredApiSettings.contains(apiSettingName)) {
            return currentMaxTokens
        }

        val explicitRetryTokens = aiSettings.maxOutputTokensRetry

        if (explicitRetryTokens > currentMaxTokens) {
            return explicitRetryTokens
        }

        /*
         * Preserve explicit user caps. Auto-escalation only happens for the default
         * "as needed" state: first max-output-token setting is 0 and retry setting
         * is also 0. Positive values remain manual hard budgets.
         */
        if (aiSettings.maxOutputTokens > 0 || explicitRetryTokens > 0) {
            return currentMaxTokens
        }

        if (currentMaxTokens <= 0) {
            return DEFAULT_AS_NEEDED_MAX_OUTPUT_TOKENS
        }

        if (currentMaxTokens >= MAX_AS_NEEDED_MAX_OUTPUT_TOKENS) {
            return currentMaxTokens
        }

        return (currentMaxTokens.toLong() * 2L)
            .coerceAtMost(MAX_AS_NEEDED_MAX_OUTPUT_TOKENS.toLong())
            .toInt()
    }

    private fun buildClaudeRequestJson(
        model: String,
        promptWithContext: String,
        base64Images: List<String>,
        ignoredApiSettings: Set<String>,
        maxTokens: Int,
        aiSettings: AiSettings
    ): JSONObject {
        val contentArray = JSONArray()
            .put(
                JSONObject()
                    .put("type", "text")
                    .put("text", withClaudeTextStyleInstruction(promptWithContext, aiSettings))
            )

        base64Images.forEach { base64Image ->
            contentArray.put(
                JSONObject()
                    .put("type", "image")
                    .put(
                        "source",
                        JSONObject()
                            .put("type", "base64")
                            .put("media_type", "image/jpeg")
                            .put("data", base64Image)
                    )
            )
        }

        val requestJson = JSONObject()
            .put("model", model)
            /*
             * Anthropic requires max_tokens on Messages API requests. Preserve the
             * app's cross-provider "0 = no explicit cap" behavior by using a safe
             * Claude default when the UI/build setting is 0.
             */
            .put("max_tokens", maxTokens)
            .put(
                "messages",
                JSONArray().put(
                    JSONObject()
                        .put("role", "user")
                        .put("content", contentArray)
                )
            )

        putOptionalDoubleApiSetting(
            requestJson = requestJson,
            key = "temperature",
            rawValue = aiSettings.temperature,
            propertyName = "AI temperature",
            ignoredApiSettings = ignoredApiSettings
        )

        return requestJson
    }

    private fun withClaudeTextStyleInstruction(
        prompt: String,
        aiSettings: AiSettings
    ): String {
        val styleInstructions = mutableListOf<String>()

        val textVerbosity = configuredOptionalString(aiSettings.textVerbosity)

        if (textVerbosity.isNotBlank()) {
            styleInstructions.add(
                when (textVerbosity.lowercase(Locale.US)) {
                    "low" -> "Use low verbosity: keep the answer very brief and direct."
                    "medium" -> "Use medium verbosity: include the most useful details without being long."
                    "high" -> "Use high verbosity: include important details, but stay practical for spoken audio."
                    else -> "Use '$textVerbosity' verbosity."
                }
            )
        }

        val reasoningEffort = configuredOptionalString(aiSettings.reasoningEffort)

        if (reasoningEffort.isNotBlank()) {
            styleInstructions.add(
                when (reasoningEffort.lowercase(Locale.US)) {
                    "minimal" -> "Use a quick practical visual pass."
                    "low" -> "Use light analysis focused on obvious visual facts."
                    "medium" -> "Analyze the image carefully before answering."
                    "high" -> "Analyze the image thoroughly before answering."
                    else -> "Use '$reasoningEffort' reasoning effort."
                }
            )
        }

        if (styleInstructions.isEmpty()) {
            return prompt
        }

        return "$prompt\n\nClaude response style: ${styleInstructions.joinToString(" ")} Do not spend the whole response budget on hidden thinking; produce visible final answer text. Do not include hidden chain-of-thought; answer only with the useful final response."
    }

    private fun parseClaudeErrorDetail(responseBody: String): OpenAiErrorDetail {
        return try {
            val json = JSONObject(responseBody)
            val errorObject = json.optJSONObject("error")

            if (errorObject == null) {
                OpenAiErrorDetail(
                    message = responseBody.take(800),
                    param = "",
                    code = json.optString("type", "")
                )
            } else {
                OpenAiErrorDetail(
                    message = errorObject.optString("message", ""),
                    param = "",
                    code = errorObject.optString(
                        "type",
                        json.optString("type", "")
                    )
                )
            }
        } catch (_: Exception) {
            OpenAiErrorDetail(
                message = responseBody.take(800),
                param = "",
                code = ""
            )
        }
    }

    private fun findUnsupportedClaudeOptionalApiSetting(
        apiError: OpenAiErrorDetail,
        requestJson: JSONObject
    ): String {
        val message = "${apiError.code} ${apiError.message}"
            .lowercase(Locale.US)

        if (message.contains("temperature") && requestJson.has("temperature")) {
            return "temperature"
        }

        return ""
    }

    private fun extractClaudeOutputText(responseJson: JSONObject): String {
        val content = responseJson.optJSONArray("content") ?: return ""
        val parts = mutableListOf<String>()

        for (index in 0 until content.length()) {
            val item = content.optJSONObject(index) ?: continue
            val text = item.optString("text", "")

            if (text.isNotBlank()) {
                parts.add(text)
            }
        }

        return parts
            .map { it.trim() }
            .filter { it.isNotBlank() }
            .distinct()
            .joinToString("\n")
            .trim()
    }

    private fun isProbablyClaudeOutputTokenLimit(responseJson: JSONObject): Boolean {
        val stopReason = responseJson.optString("stop_reason", "")

        return stopReason.equals("max_tokens", ignoreCase = true) ||
                stopReason.contains("token", ignoreCase = true)
    }

    private fun buildNoTextClaudeError(responseJson: JSONObject): String {
        val stopReason = responseJson.optString("stop_reason", "")
        val contentTypes = summarizeClaudeContentTypes(responseJson)
        val responsePreview = responseJson.toString().take(900)

        return buildString {
            append("Claude returned HTTP 200 but no visible answer text was found.")

            if (stopReason.isNotBlank()) {
                append(" stop_reason=")
                append(stopReason)
                append(".")
            }

            if (contentTypes.isNotBlank()) {
                append(" content=")
                append(contentTypes)
                append(".")
            }

            append(" Check the AI settings shown in the app or their local.properties defaults: ")
            append("max output tokens, retry max output tokens, reasoning effort, text verbosity, and answer max chars. ")
            append("Response preview: ")
            append(responsePreview)
        }
    }

    private fun summarizeClaudeContentTypes(responseJson: JSONObject): String {
        val content = responseJson.optJSONArray("content") ?: return ""
        val types = mutableListOf<String>()

        for (index in 0 until content.length()) {
            val item = content.optJSONObject(index) ?: continue
            val type = item.optString("type", "unknown")

            if (type.isNotBlank()) {
                types.add(type)
            }
        }

        return types.distinct().joinToString(",")
    }


    private fun sendImagesToGeminiStudio(
        prompt: String,
        base64Images: List<String>,
        aiSettings: AiSettings,
        cancelGeneration: Int
    ): AiResponse {
        val apiKey = geminiStudioApiKey()

        if (apiKey.isBlank()) {
            throw Exception("Gemini Studio API key is missing.")
        }

        if (base64Images.isEmpty()) {
            throw Exception("No images were prepared for the AI request.")
        }

        val model = aiSettings.model.trim()

        if (model.isBlank()) {
            throw Exception("Gemini Studio model is missing. Type a model in the app or set gemini.model in local.properties.")
        }

        /*
         * Gemini Studio does not support OpenAI previous_response_id. Keep the
         * same local transcript/context logic by forcing previousResponseId blank.
         */
        val promptWithContext =
            buildPromptWithConfiguredContext(
                prompt = prompt,
                previousResponseId = "",
                aiSettings = aiSettings
            )

        val ignoredApiSettings = linkedSetOf<String>()
        var lastApiError = ""
        var maxOutputTokens = aiSettings.maxOutputTokens
        val attemptCount =
            if (aiSettings.requestRetryCount < 1) {
                1
            } else {
                aiSettings.requestRetryCount
            }

        repeat(attemptCount) {
            throwIfAiRequestCancelled(cancelGeneration)

            val requestJson = buildGeminiStudioRequestJson(
                promptWithContext = promptWithContext,
                base64Images = base64Images,
                ignoredApiSettings = ignoredApiSettings,
                maxOutputTokens = maxOutputTokens,
                aiSettings = aiSettings
            )

            val requestBody = requestJson.toString()
                .toRequestBody("application/json".toMediaType())

            val request = Request.Builder()
                .url(geminiStudioGenerateContentUrl(model))
                .addHeader("Content-Type", "application/json")
                .addHeader("x-goog-api-key", apiKey)
                .post(requestBody)
                .build()

            executeAiHttpRequest(request, cancelGeneration).use { response ->
                val responseBody = response.body?.string().orEmpty()

                if (response.isSuccessful) {
                    val responseJson = JSONObject(responseBody)
                    val visibleText = extractGeminiOutputText(responseJson)

                    if (visibleText.isNotBlank()) {
                        return AiResponse(
                            answer = applyAnswerMaxChars(visibleText, aiSettings),
                            responseId = "",
                            ignoredApiSettings = ignoredApiSettings.toList()
                        )
                    }

                    lastApiError = buildNoTextGeminiStudioError(responseJson)

                    val retryTokens =
                        nextAsNeededMaxOutputTokens(
                            currentMaxTokens = maxOutputTokens,
                            aiSettings = aiSettings,
                            apiSettingName = "maxOutputTokens",
                            ignoredApiSettings = ignoredApiSettings
                        )

                    if (isProbablyGeminiOutputTokenLimit(responseJson) &&
                        retryTokens > maxOutputTokens &&
                        !ignoredApiSettings.contains("maxOutputTokens")
                    ) {
                        maxOutputTokens = retryTokens

                        runOnUiThread {
                            setStatus(
                                "Gemini returned no visible text because of maxOutputTokens. " +
                                        "Retrying with as-needed maxOutputTokens=$retryTokens..."
                            )
                        }

                        return@use
                    }

                    throw Exception(lastApiError)
                }

                val apiError = parseGeminiStudioErrorDetail(responseBody)
                val apiMessage = apiError.message.ifBlank { responseBody.take(800) }

                lastApiError = "Gemini Studio API error ${response.code}: $apiMessage"

                val unsupportedParameter =
                    findUnsupportedGeminiStudioOptionalApiSetting(
                        apiError = apiError,
                        requestJson = requestJson
                    )

                if (aiSettings.ignoreUnsupportedSettings &&
                    unsupportedParameter.isNotBlank() &&
                    ignoredApiSettings.add(unsupportedParameter)
                ) {
                    runOnUiThread {
                        setStatus("Gemini rejected API setting '$unsupportedParameter'. Retrying without it...")
                    }

                    return@use
                }

                throw Exception(lastApiError)
            }
        }

        throw Exception(
            if (ignoredApiSettings.isNotEmpty()) {
                "$lastApiError. Retried without unsupported Gemini setting(s): ${ignoredApiSettings.joinToString(", ")}."
            } else {
                lastApiError.ifBlank { "Gemini Studio API request failed." }
            }
        )
    }

    private fun geminiStudioGenerateContentUrl(model: String): String {
        val modelPath = model.trim()
            .removePrefix("models/")
            .trim('/')

        return "https://generativelanguage.googleapis.com/v1beta/models/" +
                "$modelPath:generateContent"
    }

    private fun buildGeminiStudioRequestJson(
        promptWithContext: String,
        base64Images: List<String>,
        ignoredApiSettings: Set<String>,
        maxOutputTokens: Int,
        aiSettings: AiSettings
    ): JSONObject {
        val contentParts = JSONArray()
            .put(
                JSONObject().put(
                    "text",
                    withGeminiTextVerbosityInstruction(promptWithContext, aiSettings)
                )
            )

        base64Images.forEach { base64Image ->
            contentParts.put(
                JSONObject().put(
                    "inlineData",
                    JSONObject()
                        .put("mimeType", "image/jpeg")
                        .put("data", base64Image)
                )
            )
        }

        val requestJson = JSONObject()
            .put(
                "contents",
                JSONArray().put(
                    JSONObject()
                        .put("role", "user")
                        .put("parts", contentParts)
                )
            )

        val generationConfig = JSONObject()

        if (!ignoredApiSettings.contains("responseMimeType")) {
            generationConfig.put("responseMimeType", "text/plain")
        }

        if (maxOutputTokens > 0 &&
            !ignoredApiSettings.contains("maxOutputTokens")
        ) {
            generationConfig.put("maxOutputTokens", maxOutputTokens)
        }

        putOptionalDoubleApiSetting(
            requestJson = generationConfig,
            key = "temperature",
            rawValue = aiSettings.temperature,
            propertyName = "AI temperature",
            ignoredApiSettings = ignoredApiSettings
        )

        val thinkingBudget = configuredGeminiThinkingBudget(aiSettings.reasoningEffort)

        if (thinkingBudget != null &&
            !ignoredApiSettings.contains("thinkingConfig")
        ) {
            generationConfig.put(
                "thinkingConfig",
                JSONObject().put("thinkingBudget", thinkingBudget)
            )
        }

        if (generationConfig.length() > 0) {
            requestJson.put("generationConfig", generationConfig)
        }

        return requestJson
    }

    private fun withGeminiTextVerbosityInstruction(
        prompt: String,
        aiSettings: AiSettings
    ): String {
        val textVerbosity = configuredOptionalString(aiSettings.textVerbosity)

        if (textVerbosity.isBlank()) {
            return prompt
        }

        val verbosityInstruction =
            when (textVerbosity.lowercase(Locale.US)) {
                "low" -> "Use low verbosity: keep the answer very brief and direct."
                "medium" -> "Use medium verbosity: include the most useful details without being long."
                "high" -> "Use high verbosity: include important details, but stay practical for spoken audio."
                else -> "Use '$textVerbosity' verbosity."
            }

        return "$prompt\n\nGemini response style: $verbosityInstruction"
    }

    private fun configuredGeminiThinkingBudget(rawValue: String): Int? {
        val effort = configuredOptionalString(rawValue)

        if (effort.isBlank()) {
            return null
        }

        return when (effort.lowercase(Locale.US)) {
            "minimal" -> 0
            "low" -> 1024
            "medium" -> 4096
            "high" -> 8192
            else -> effort.toIntOrNull()
                ?: throw Exception(
                    "Invalid Gemini reasoning effort '$effort'. Use minimal, low, medium, high, an integer thinking budget, or blank/omit/default."
                )
        }
    }

    private fun parseGeminiStudioErrorDetail(responseBody: String): OpenAiErrorDetail {
        return try {
            val json = JSONObject(responseBody)
            val errorObject = json.optJSONObject("error")

            if (errorObject == null) {
                OpenAiErrorDetail(
                    message = responseBody.take(800),
                    param = "",
                    code = ""
                )
            } else {
                OpenAiErrorDetail(
                    message = errorObject.optString("message", ""),
                    param = extractGeminiStudioErrorField(errorObject),
                    code = errorObject.optString(
                        "status",
                        errorObject.optString("code", "")
                    )
                )
            }
        } catch (_: Exception) {
            OpenAiErrorDetail(
                message = responseBody.take(800),
                param = "",
                code = ""
            )
        }
    }

    private fun extractGeminiStudioErrorField(errorObject: JSONObject): String {
        val details = errorObject.optJSONArray("details") ?: return ""

        for (detailIndex in 0 until details.length()) {
            val detail = details.optJSONObject(detailIndex) ?: continue
            val fieldViolations = detail.optJSONArray("fieldViolations") ?: continue

            for (violationIndex in 0 until fieldViolations.length()) {
                val violation = fieldViolations.optJSONObject(violationIndex) ?: continue
                val field = violation.optString("field", "")

                if (field.isNotBlank()) {
                    return field
                }
            }
        }

        return ""
    }

    private fun findUnsupportedGeminiStudioOptionalApiSetting(
        apiError: OpenAiErrorDetail,
        requestJson: JSONObject
    ): String {
        val message = "${apiError.code} ${apiError.param} ${apiError.message}"
            .lowercase(Locale.US)

        if ((message.contains("thinkingconfig") ||
                    message.contains("thinkingbudget") ||
                    message.contains("thinking budget") ||
                    message.contains("thinking")) &&
            geminiGenerationConfigHas(requestJson, "thinkingConfig")
        ) {
            return "thinkingConfig"
        }

        if (message.contains("temperature") &&
            geminiGenerationConfigHas(requestJson, "temperature")
        ) {
            return "temperature"
        }

        if ((message.contains("maxoutputtokens") ||
                    message.contains("max_output_tokens") ||
                    message.contains("max tokens") ||
                    message.contains("token")) &&
            geminiGenerationConfigHas(requestJson, "maxOutputTokens")
        ) {
            return "maxOutputTokens"
        }

        if ((message.contains("responsemimetype") ||
                    message.contains("response mime") ||
                    message.contains("mime")) &&
            geminiGenerationConfigHas(requestJson, "responseMimeType")
        ) {
            return "responseMimeType"
        }

        return ""
    }

    private fun geminiGenerationConfigHas(
        requestJson: JSONObject,
        key: String
    ): Boolean {
        return requestJson.optJSONObject("generationConfig")?.has(key) == true
    }

    private fun extractGeminiOutputText(responseJson: JSONObject): String {
        val candidates = responseJson.optJSONArray("candidates") ?: return ""
        val parts = mutableListOf<String>()

        for (candidateIndex in 0 until candidates.length()) {
            val candidate = candidates.optJSONObject(candidateIndex) ?: continue
            val content = candidate.optJSONObject("content") ?: continue
            val contentParts = content.optJSONArray("parts") ?: continue

            for (partIndex in 0 until contentParts.length()) {
                val part = contentParts.optJSONObject(partIndex) ?: continue
                val text = part.optString("text", "")

                if (text.isNotBlank()) {
                    parts.add(text)
                }
            }
        }

        return parts
            .map { it.trim() }
            .filter { it.isNotBlank() }
            .distinct()
            .joinToString("\n")
            .trim()
    }

    private fun isProbablyGeminiOutputTokenLimit(responseJson: JSONObject): Boolean {
        val candidates = responseJson.optJSONArray("candidates") ?: return false

        for (candidateIndex in 0 until candidates.length()) {
            val candidate = candidates.optJSONObject(candidateIndex) ?: continue
            val finishReason = candidate.optString("finishReason", "")

            if (finishReason.equals("MAX_TOKENS", ignoreCase = true) ||
                finishReason.contains("TOKEN", ignoreCase = true)
            ) {
                return true
            }
        }

        return false
    }

    private fun buildNoTextGeminiStudioError(responseJson: JSONObject): String {
        val finishReasons = summarizeGeminiFinishReasons(responseJson)
        val responsePreview = responseJson.toString().take(900)

        return buildString {
            append("Gemini Studio returned HTTP 200 but no visible answer text was found.")

            if (finishReasons.isNotBlank()) {
                append(" finishReason=")
                append(finishReasons)
                append(".")
            }

            append(" Check the AI settings shown in the app or their local.properties defaults: ")
            append("max output tokens, retry max output tokens, reasoning effort, text verbosity, and answer max chars. ")
            append("Response preview: ")
            append(responsePreview)
        }
    }

    private fun summarizeGeminiFinishReasons(responseJson: JSONObject): String {
        val candidates = responseJson.optJSONArray("candidates") ?: return ""
        val reasons = mutableListOf<String>()

        for (candidateIndex in 0 until candidates.length()) {
            val candidate = candidates.optJSONObject(candidateIndex) ?: continue
            val reason = candidate.optString("finishReason", "")

            if (reason.isNotBlank()) {
                reasons.add(reason)
            }
        }

        return reasons.distinct().joinToString(",")
    }

    private fun buildPromptWithConfiguredContext(
        prompt: String,
        previousResponseId: String,
        aiSettings: AiSettings
    ): String {
        if (previousResponseId.isNotBlank()) {
            return withAnswerLimitInstruction(prompt, aiSettings)
        }

        val localContext =
            synchronized(conversationTranscript) {
                val maxMessages = aiSettings.contextMaxMessages

                val selectedMessages =
                    if (maxMessages <= 0) {
                        emptyList()
                    } else {
                        conversationTranscript.takeLast(maxMessages)
                    }

                applyContextMaxChars(
                    context = selectedMessages.joinToString("\n"),
                    aiSettings = aiSettings
                )
            }

        val promptWithContext =
            if (localContext.isNotBlank()) {
                "Conversation context:\n$localContext\n\nNew request:\n$prompt"
            } else {
                prompt
            }

        return withAnswerLimitInstruction(promptWithContext, aiSettings)
    }

    private fun withAnswerLimitInstruction(
        prompt: String,
        aiSettings: AiSettings
    ): String {
        val maxAnswerChars = aiSettings.answerMaxChars

        if (maxAnswerChars <= 0) {
            return prompt
        }

        return "$prompt\n\nAnswer with visible plain text in at most $maxAnswerChars characters."
    }

    private fun applyContextMaxChars(
        context: String,
        aiSettings: AiSettings
    ): String {
        val maxChars = aiSettings.contextMaxChars

        if (maxChars <= 0 || context.length <= maxChars) {
            return context
        }

        return context.takeLast(maxChars)
    }

    private fun applyAnswerMaxChars(
        answer: String,
        aiSettings: AiSettings
    ): String {
        val maxChars = aiSettings.answerMaxChars
        val trimmedAnswer = answer.trim()

        if (maxChars <= 0 || trimmedAnswer.length <= maxChars) {
            return trimmedAnswer
        }

        return trimmedAnswer
            .take(maxChars)
            .trimEnd() + "..."
    }

    private fun buildOpenAiRequestJson(
        model: String,
        promptWithContext: String,
        base64Images: List<String>,
        previousResponseId: String,
        ignoredApiSettings: Set<String>,
        maxOutputTokens: Int,
        aiSettings: AiSettings
    ): JSONObject {
        val contentArray = JSONArray()

        val textObject = JSONObject()
            .put("type", "input_text")
            .put("text", promptWithContext)

        contentArray.put(textObject)

        val imageDetail = configuredOptionalString(aiSettings.imageDetail)
            .ifBlank { "high" }

        base64Images.forEach { base64Image ->
            val imageObject = JSONObject()
                .put("type", "input_image")
                .put("image_url", "data:image/jpeg;base64,$base64Image")
                .put("detail", imageDetail)

            contentArray.put(imageObject)
        }

        val userMessage = JSONObject()
            .put("role", "user")
            .put("content", contentArray)

        val inputArray = JSONArray()
            .put(userMessage)

        val requestJson = JSONObject()
            .put("model", model)
            .put("input", inputArray)

        if (maxOutputTokens > 0) {
            putOptionalApiSetting(
                requestJson = requestJson,
                key = "max_output_tokens",
                value = maxOutputTokens,
                ignoredApiSettings = ignoredApiSettings
            )
        }

        putOptionalDoubleApiSetting(
            requestJson = requestJson,
            key = "temperature",
            rawValue = aiSettings.temperature,
            propertyName = "AI temperature",
            ignoredApiSettings = ignoredApiSettings
        )

        val reasoningEffort = configuredOptionalString(aiSettings.reasoningEffort)

        if (reasoningEffort.isNotBlank() &&
            !ignoredApiSettings.contains("reasoning")
        ) {
            requestJson.put(
                "reasoning",
                JSONObject().put("effort", reasoningEffort)
            )
        }

        val textVerbosity = configuredOptionalString(aiSettings.textVerbosity)

        if (textVerbosity.isNotBlank() &&
            !ignoredApiSettings.contains("text")
        ) {
            requestJson.put(
                "text",
                JSONObject()
                    .put("format", JSONObject().put("type", "text"))
                    .put("verbosity", textVerbosity)
            )
        }

        if (previousResponseId.isNotBlank()) {
            requestJson.put("previous_response_id", previousResponseId)
        }

        return requestJson
    }

    private fun putOptionalApiSetting(
        requestJson: JSONObject,
        key: String,
        value: Any,
        ignoredApiSettings: Set<String>
    ) {
        if (!ignoredApiSettings.contains(key)) {
            requestJson.put(key, value)
        }
    }

    private fun putOptionalDoubleApiSetting(
        requestJson: JSONObject,
        key: String,
        rawValue: String,
        propertyName: String,
        ignoredApiSettings: Set<String>
    ) {
        if (ignoredApiSettings.contains(key)) {
            return
        }

        val configuredValue = configuredOptionalString(rawValue)

        if (configuredValue.isBlank()) {
            return
        }

        val parsedValue = configuredValue.toDoubleOrNull()
            ?: throw Exception(
                "Invalid $propertyName value '$configuredValue'. Use a number or blank/omit/default."
            )

        requestJson.put(key, parsedValue)
    }

    private fun configuredOptionalString(rawValue: String): String {
        val value = rawValue.trim()

        return if (value.isBlank() ||
            value.equals("omit", ignoreCase = true) ||
            value.equals("default", ignoreCase = true) ||
            value.equals("none", ignoreCase = true)
        ) {
            ""
        } else {
            value
        }
    }

    private fun parseOpenAiErrorDetail(responseBody: String): OpenAiErrorDetail {
        return try {
            val json = JSONObject(responseBody)
            val errorObject = json.optJSONObject("error")

            if (errorObject == null) {
                OpenAiErrorDetail(
                    message = responseBody.take(800),
                    param = "",
                    code = ""
                )
            } else {
                OpenAiErrorDetail(
                    message = errorObject.optString("message", ""),
                    param = errorObject.optString("param", ""),
                    code = errorObject.optString("code", "")
                )
            }
        } catch (_: Exception) {
            OpenAiErrorDetail(
                message = responseBody.take(800),
                param = "",
                code = ""
            )
        }
    }

    private fun findUnsupportedOptionalApiSetting(
        apiError: OpenAiErrorDetail,
        requestJson: JSONObject
    ): String {
        val directParam = apiError.param.trim()
        val directRootParam = directParam.substringBefore(".")

        if (isRemovableRequestParameter(directRootParam, requestJson)) {
            return directRootParam
        }

        val message = "${apiError.code} ${apiError.message}".lowercase(Locale.US)

        if ((message.contains("verbosity") || message.contains("text.")) &&
            requestJson.has("text")
        ) {
            return "text"
        }

        if ((message.contains("reasoning") || message.contains("effort")) &&
            requestJson.has("reasoning")
        ) {
            return "reasoning"
        }

        val knownOptionalSettings = listOf(
            "temperature",
            "top_p",
            "presence_penalty",
            "frequency_penalty",
            "max_output_tokens",
            "max_tokens",
            "text",
            "reasoning"
        )

        return knownOptionalSettings.firstOrNull { setting ->
            message.contains(setting.lowercase(Locale.US)) &&
                    isRemovableRequestParameter(setting, requestJson)
        }.orEmpty()
    }

    private fun isRemovableRequestParameter(
        parameter: String,
        requestJson: JSONObject
    ): Boolean {
        if (parameter.isBlank()) {
            return false
        }

        if (parameter == "model" || parameter == "input") {
            return false
        }

        return requestJson.has(parameter)
    }

    private fun extractOutputText(responseJson: JSONObject): String {
        val direct = responseJson.optString("output_text", "")

        if (direct.isNotBlank()) {
            return direct.trim()
        }

        val parts = mutableListOf<String>()

        collectVisibleText(responseJson.optJSONArray("output"), parts)
        collectVisibleText(responseJson.optJSONArray("choices"), parts)

        return parts
            .map { it.trim() }
            .filter { it.isNotBlank() }
            .distinct()
            .joinToString("\n")
            .trim()
    }

    private fun collectVisibleText(
        value: Any?,
        parts: MutableList<String>
    ) {
        when (value) {
            is JSONArray -> {
                for (index in 0 until value.length()) {
                    collectVisibleText(value.opt(index), parts)
                }
            }

            is JSONObject -> {
                val type = value.optString("type", "")

                if (type == "output_text" ||
                    type == "text" ||
                    type == "summary_text"
                ) {
                    val text = value.optString("text", "")
                        .ifBlank { value.optString("value", "") }

                    if (text.isNotBlank()) {
                        parts.add(text)
                    }
                }

                val refusal = value.optString("refusal", "")
                if (refusal.isNotBlank()) {
                    parts.add(refusal)
                }

                val content = value.opt("content")
                if (content is String && content.isNotBlank()) {
                    parts.add(content)
                } else {
                    collectVisibleText(content, parts)
                }

                collectVisibleText(value.opt("message"), parts)
                collectVisibleText(value.opt("summary"), parts)

                val textValue = value.opt("text")
                if (textValue is String && textValue.isNotBlank()) {
                    parts.add(textValue)
                } else {
                    collectVisibleText(textValue, parts)
                }
            }

            is String -> {
                if (value.isNotBlank()) {
                    parts.add(value)
                }
            }
        }
    }

    private fun isProbablyOutputTokenLimit(responseJson: JSONObject): Boolean {
        val status = responseJson.optString("status", "")
        val incompleteDetails = responseJson.optJSONObject("incomplete_details")
        val reason = incompleteDetails?.optString("reason", "").orEmpty()

        return status == "incomplete" ||
                reason.contains("max_output", ignoreCase = true) ||
                reason.contains("token", ignoreCase = true)
    }

    private fun buildNoTextOpenAiError(responseJson: JSONObject): String {
        val status = responseJson.optString("status", "")
        val incompleteDetails = responseJson.optJSONObject("incomplete_details")
            ?.toString()
            .orEmpty()
        val outputTypes = summarizeOpenAiOutputTypes(responseJson)
        val responsePreview = responseJson.toString().take(900)

        return buildString {
            append("OpenAI returned HTTP 200 but no visible answer text was found.")

            if (status.isNotBlank()) {
                append(" status=")
                append(status)
                append(".")
            }

            if (incompleteDetails.isNotBlank()) {
                append(" incomplete_details=")
                append(incompleteDetails)
                append(".")
            }

            if (outputTypes.isNotBlank()) {
                append(" output=")
                append(outputTypes)
                append(".")
            }

            append(" Check the AI settings shown in the app or their local.properties defaults: ")
            append("max output tokens, retry max output tokens, reasoning effort, text verbosity, and answer max chars. ")
            append("Response preview: ")
            append(responsePreview)
        }
    }

    private fun summarizeOpenAiOutputTypes(responseJson: JSONObject): String {
        val outputArray = responseJson.optJSONArray("output") ?: return ""

        val summaries = mutableListOf<String>()

        for (index in 0 until outputArray.length()) {
            val outputItem = outputArray.optJSONObject(index) ?: continue
            val outputType = outputItem.optString("type", "unknown")
            val contentArray = outputItem.optJSONArray("content")
            val contentTypes = mutableListOf<String>()

            if (contentArray != null) {
                for (contentIndex in 0 until contentArray.length()) {
                    val contentItem = contentArray.optJSONObject(contentIndex)
                    contentTypes.add(contentItem?.optString("type", "unknown") ?: "unknown")
                }
            }

            if (contentTypes.isEmpty()) {
                summaries.add(outputType)
            } else {
                summaries.add("$outputType(${contentTypes.joinToString(",")})")
            }
        }

        return summaries.joinToString("; ")
    }

    private fun requestCellularForAiApis() {
        val request = NetworkRequest.Builder()
            .addTransportType(NetworkCapabilities.TRANSPORT_CELLULAR)
            .addCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
            .build()

        val callback =
            object : ConnectivityManager.NetworkCallback() {
                override fun onAvailable(network: Network) {
                    cellularNetwork = network
                    runOnUiThread {
                        updateNetworkSummary()
                    }
                }

                override fun onLost(network: Network) {
                    if (cellularNetwork == network) {
                        cellularNetwork = null
                    }

                    runOnUiThread {
                        updateNetworkSummary()
                    }
                }

                override fun onUnavailable() {
                    cellularNetwork = null
                    runOnUiThread {
                        updateNetworkSummary()
                    }
                }
            }

        cellularCallback = callback

        try {
            connectivityManager.requestNetwork(request, callback)
        } catch (_: Exception) {
            /*
             * Some devices/operators restrict explicit cellular requests.
             * We still try to choose a cellular Network from allNetworks
             * when the actual OpenAI/Gemini/Claude API call is made.
             */
            cellularNetwork = null
        }
    }

    private fun aiClientForMobileData(): OkHttpClient {
        val network = cellularNetwork ?: findNetwork(
            transport = NetworkCapabilities.TRANSPORT_CELLULAR,
            requireInternet = true
        )

        if (network != null) {
            return openAiBaseClient.newBuilder()
                .socketFactory(network.socketFactory)
                .dns(networkDns(network))
                .build()
        }

        val activeNetwork = connectivityManager.activeNetwork
        val activeCaps = activeNetwork?.let {
            connectivityManager.getNetworkCapabilities(it)
        }

        val activeHasInternet =
            activeCaps?.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET) == true

        val activeIsWifi =
            activeCaps?.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) == true

        /*
         * If the active network is cellular or another real Internet network, default
         * routing is acceptable. If it is the ESP AP Wi-Fi, fail early so the AI API key
         * and request are never sent to the camera AP.
         */
        if (activeHasInternet && !activeIsWifi) {
            return openAiBaseClient
        }

        throw Exception(
            "Mobile data network is not available for the AI API. " +
                    "Turn mobile data on and keep the ESP32 Wi‑Fi connected only for local camera traffic."
        )
    }

    private fun espClientForLocalWifi(fast: Boolean = false): OkHttpClient {
        val baseClient = if (fast) espFastPollBaseClient else espBaseClient
        val requestedEspNetwork = espWifiNetwork

        if (requestedEspNetwork != null &&
            networkMatches(
                network = requestedEspNetwork,
                transport = NetworkCapabilities.TRANSPORT_WIFI,
                requireInternet = false
            )
        ) {
            return baseClient.newBuilder()
                .socketFactory(requestedEspNetwork.socketFactory)
                .dns(networkDns(requestedEspNetwork))
                .build()
        }

        val wifiNetwork = findEspWifiLikeNetwork()

        if (wifiNetwork != null) {
            return baseClient.newBuilder()
                .socketFactory(wifiNetwork.socketFactory)
                .dns(networkDns(wifiNetwork))
                .build()
        }

        /*
         * Fallback is useful when Android chooses Wi-Fi as the active network.
         * If Android chooses cellular as active, this fallback may fail for 192.168.4.1,
         * so the explicit Wi-Fi Network path above is preferred.
         */
        return baseClient
    }

    private fun networkDns(network: Network): Dns {
        return object : Dns {
            override fun lookup(hostname: String) =
                try {
                    network.getAllByName(hostname).toList()
                } catch (_: Exception) {
                    Dns.SYSTEM.lookup(hostname)
                }
        }
    }

    // [DeepSleepWiFiPatch:network-helpers]
    private fun networkMatches(
        network: Network,
        transport: Int,
        requireInternet: Boolean
    ): Boolean {
        val caps = connectivityManager.getNetworkCapabilities(network) ?: return false

        return caps.hasTransport(transport) &&
                (!requireInternet ||
                        caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET))
    }

    private fun findEspWifiLikeNetwork(): Network? {
        /*
         * VisionCam-AP is a local no-internet AP. Prefer a Wi-Fi network without
         * INTERNET capability so we do not accidentally use a home/router Wi-Fi
         * if Android exposes multiple Wi-Fi networks.
         */
        val localWifi =
            connectivityManager.allNetworks.firstOrNull { network ->
                val caps = connectivityManager.getNetworkCapabilities(network)
                caps != null &&
                        caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) &&
                        !caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
            }

        if (localWifi != null) {
            return localWifi
        }

        return findNetwork(
            transport = NetworkCapabilities.TRANSPORT_WIFI,
            requireInternet = false
        )
    }

    private fun findNetwork(
        transport: Int,
        requireInternet: Boolean
    ): Network? {
        return connectivityManager.allNetworks.firstOrNull { network ->
            val caps = connectivityManager.getNetworkCapabilities(network)
            caps != null &&
                    caps.hasTransport(transport) &&
                    (!requireInternet || caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET))
        }
    }

    private fun fetchEspJpeg(path: String): ByteArray {
        var lastError: Exception? = null
        val attempts = ESP_JPEG_FETCH_RETRY_COUNT.coerceAtLeast(1)

        for (attempt in 1..attempts) {
            try {
                espJpegTransferInFlight = true
                return fetchEspJpegOnce(path)
            } catch (e: Exception) {
                lastError = e

                if (attempt >= attempts || activityDestroyed) {
                    break
                }

                refreshEspWifiAfterLocalHttpFailure()

                try {
                    Thread.sleep(ESP_JPEG_FETCH_RETRY_BASE_DELAY_MS * attempt)
                } catch (_: InterruptedException) {
                    Thread.currentThread().interrupt()
                    break
                }
            } finally {
                espJpegTransferInFlight = false
            }
        }

        throw lastError ?: Exception("ESP JPEG fetch failed")
    }

    private fun fetchEspJpegOnce(path: String): ByteArray {
        val request = Request.Builder()
            .url(makeEspUrl(path))
            .header("Connection", "close")
            .header("Cache-Control", "no-cache")
            .get()
            .build()

        espClientForLocalWifi().newCall(request).execute().use { response ->
            val bytes = response.body?.bytes()

            if (!response.isSuccessful || bytes == null || bytes.isEmpty()) {
                throw Exception("ESP HTTP ${response.code}")
            }

            return bytes
        }
    }

    private fun refreshEspWifiAfterLocalHttpFailure() {
        if (!espPollingEnabled) {
            return
        }

        try {
            EspListenerKeepAliveService.refreshListenerWifi(this)
        } catch (_: Exception) {
        }
    }

    private fun fetchEspJson(path: String): JSONObject {
        val fastLocalPoll = isFastEspJsonPath(path)

        val request = Request.Builder()
            .url(makeEspUrl(path))
            .header("Connection", "close")
            .header("Cache-Control", "no-cache")
            .get()
            .build()

        espClientForLocalWifi(fast = fastLocalPoll).newCall(request).execute().use { response ->
            val responseBody = response.body?.string().orEmpty()

            if (!response.isSuccessful) {
                throw Exception("ESP HTTP ${response.code}: ${responseBody.take(120)}")
            }

            return JSONObject(responseBody)
        }
    }

    private fun isFastEspJsonPath(path: String): Boolean {
        val normalizedPath =
            if (path.startsWith("/")) {
                path
            } else {
                "/$path"
            }

        return normalizedPath.startsWith("/event") ||
                normalizedPath.startsWith("/health")
    }

    private fun makeEspUrl(path: String): String {
        val base = espBaseUrlCached

        val normalizedBase = base.trimEnd('/')
        val normalizedPath =
            if (path.startsWith("/")) {
                path
            } else {
                "/$path"
            }

        return normalizedBase + normalizedPath
    }

    private fun setEspSleepMode(mode: String) {
        if (busy) return

        setStatus("Setting ESP sleep mode to $mode...")

        executeBackgroundTask("background task") {
            try {
                val json = fetchEspJson("/config?sleep_mode=$mode")
                json.optJSONObject("battery")?.let { batteryJson ->
                    lastEspBatteryStatus = parseEspBatteryStatus(batteryJson)
                    lastEspBatteryError = ""
                    lastEspBatteryRefreshMs = System.currentTimeMillis()
                }

                runOnUiThread {
                    setStatus("ESP sleep mode: ${json.optString("sleep_mode", mode)}")
                    updateCounts()
                    speak("Sleep mode $mode.")
                }
            } catch (e: Exception) {
                runOnUiThread {
                    setStatus("Could not set ESP sleep mode: ${e.message ?: e.javaClass.simpleName}")
                    speak("Sleep setting failed.")
                }
            }
        }
    }


    private fun currentPowerSettingsFromUi(): Triple<Int, Int, String> {
        val countdownSeconds = parseTouchIntegerSetting(
            editText = powerCountdownSecondsEditText,
            label = "power countdown seconds",
            defaultValue = DEFAULT_POWER_COUNTDOWN_SECONDS.toInt(),
            minValue = 0,
            maxValue = MAX_POWER_COUNTDOWN_SECONDS
        )

        val txPowerDbm = parseTouchIntegerSetting(
            editText = wifiTxPowerDbmEditText,
            label = "Wi-Fi TX power dBm",
            defaultValue = DEFAULT_WIFI_TX_POWER_DBM.toInt(),
            minValue = 1,
            maxValue = 20
        )

        val powerSaveMode = textOf(wifiPowerSaveModeEditText)
            .lowercase(Locale.US)
            .trim()
            .ifBlank { DEFAULT_WIFI_POWER_SAVE_MODE }

        if (powerSaveMode !in setOf("auto", "none", "min", "max")) {
            throw Exception("Invalid Wi-Fi power save '$powerSaveMode'. Use auto, none, min, or max.")
        }

        return Triple(countdownSeconds, txPowerDbm, powerSaveMode)
    }

    /* VISION_AUDIO_AP_TUNING_PATCH_V1 */
    private fun currentWifiApChannelFromUi(): Int {
        val channel = parseTouchIntegerSetting(
            editText = wifiApChannelEditText,
            label = "ESP AP channel",
            defaultValue = DEFAULT_WIFI_AP_CHANNEL.toInt(),
            minValue = 1,
            maxValue = 11
        )

        if (channel !in setOf(1, 6, 11)) {
            throw Exception("Invalid ESP AP channel '$channel'. Use 1, 6, or 11.")
        }

        return channel
    }

    private fun currentWifiApBandwidthModeFromUi(): String {
        val rawMode = textOf(wifiApBandwidthMhzEditText)
            .lowercase(Locale.US)
            .trim()
            .ifBlank { DEFAULT_WIFI_AP_BANDWIDTH_MHZ }

        val compactMode = rawMode
            .replace(" ", "")
            .replace("_", "")
            .replace("-", "")

        return when (compactMode) {
            "20", "20mhz", "ht20", "force20", "force20mhz",
            "forced20", "forced20mhz", "1", "true", "yes", "on",
            "enable", "enabled" -> "20"

            "0", "auto", "default", "driver", "off", "false", "no",
            "none", "disable", "disabled" -> "auto"

            else -> throw Exception("Invalid ESP AP bandwidth '$rawMode'. Use 20 or auto.")
        }
    }

    private fun savePowerSettingsToPhone(
        countdownSeconds: Int,
        txPowerDbm: Int,
        powerSaveMode: String,
        apChannel: Int,
        apBandwidthMode: String
    ) {
        saveAppSetting(PREF_POWER_COUNTDOWN_SECONDS, countdownSeconds.toString())
        saveAppSetting(PREF_WIFI_TX_POWER_DBM, txPowerDbm.toString())
        saveAppSetting(PREF_WIFI_POWER_SAVE_MODE, powerSaveMode)
        saveAppSetting(PREF_WIFI_AP_CHANNEL, apChannel.toString())
        saveAppSetting(PREF_WIFI_AP_BANDWIDTH_MHZ, apBandwidthMode)
    }

    private fun applyPowerSettingsFromUi() {
        if (busy) return

        val countdownSeconds: Int
        val txPowerDbm: Int
        val powerSaveMode: String
        val apChannel: Int
        val apBandwidthMode: String

        try {
            val settings = currentPowerSettingsFromUi()
            countdownSeconds = settings.first
            txPowerDbm = settings.second
            powerSaveMode = settings.third
            apChannel = currentWifiApChannelFromUi()
            apBandwidthMode = currentWifiApBandwidthModeFromUi()
        } catch (e: Exception) {
            val message = e.message ?: e.javaClass.simpleName
            setStatus("Invalid power/Wi-Fi setting: $message")
            Toast.makeText(this, message, Toast.LENGTH_LONG).show()
            speak("Invalid Wi-Fi setting.")
            return
        }

        savePowerSettingsToPhone(
            countdownSeconds = countdownSeconds,
            txPowerDbm = txPowerDbm,
            powerSaveMode = powerSaveMode,
            apChannel = apChannel,
            apBandwidthMode = apBandwidthMode
        )

        val countdownMs = countdownSeconds.toLong() * 1000L
        val path =
            "/config?power_countdown_ms=$countdownMs" +
                    "&wifi_tx_power_dbm=$txPowerDbm" +
                    "&wifi_power_save=$powerSaveMode" +
                    "&ap_channel=$apChannel" +
                    "&ap_bandwidth_mhz=$apBandwidthMode"

        setBusy(true)
        setStatus("Applying ESP power/Wi-Fi settings...")

        executeBackgroundTask("background task") {
            try {
                val json = fetchEspJson(path)

                runOnUiThread {
                    updatePowerUiFromEspJson(json)
                    val apRestartPending = json.optBoolean("ap_reconfigure_pending", false)
                    setStatus(
                        if (apRestartPending) {
                            "ESP power/Wi-Fi settings saved. The ESP AP will briefly restart; Android may reconnect automatically."
                        } else {
                            "ESP power/Wi-Fi settings saved. Countdown baseline reset to now."
                        }
                    )
                    setBusy(false)
                    updateCounts()
                    speak(if (apRestartPending) "Wi-Fi settings saved. Reconnecting." else "Power and Wi-Fi settings saved.")
                }
            } catch (e: Exception) {
                runOnUiThread {
                    setStatus("Could not apply ESP power/Wi-Fi settings: ${e.message ?: e.javaClass.simpleName}")
                    setBusy(false)
                    updateCounts()
                    speak("Power or Wi-Fi setting failed.")
                }
            }
        }
    }

    private fun readPowerSettingsFromEsp() {
        if (busy) return

        setBusy(true)
        setStatus("Reading ESP power/Wi-Fi status...")

        executeBackgroundTask("background task") {
            try {
                val json = fetchEspJson("/health")

                runOnUiThread {
                    updatePowerUiFromEspJson(json)
                    setStatus("ESP power/Wi-Fi status read.")
                    setBusy(false)
                    updateCounts()
                }
            } catch (e: Exception) {
                runOnUiThread {
                    setStatus("Could not read ESP power/Wi-Fi status: ${e.message ?: e.javaClass.simpleName}")
                    setBusy(false)
                    updateCounts()
                    speak("Power or Wi-Fi status failed.")
                }
            }
        }
    }

    private fun updatePowerUiFromEspJson(json: JSONObject) {
        if (::powerCountdownSecondsEditText.isInitialized) {
            val countdownMs = json.optNullableLongCompat("power_countdown_ms")
            if (countdownMs != null && countdownMs >= 0L) {
                powerCountdownSecondsEditText.setText((countdownMs / 1000L).toString())
            }
        }

        if (::wifiTxPowerDbmEditText.isInitialized) {
            val txDbm = json.optNullableIntCompat("wifi_tx_power_dbm")
            if (txDbm != null && txDbm in 1..20) {
                wifiTxPowerDbmEditText.setText(txDbm.toString())
            }
        }

        if (::wifiPowerSaveModeEditText.isInitialized) {
            val psMode = json.optString("wifi_power_save", "")
                .lowercase(Locale.US)
                .trim()
            if (psMode in setOf("auto", "none", "min", "max")) {
                wifiPowerSaveModeEditText.setText(psMode)
            }
        }

        /* VISION_AUDIO_AP_TUNING_PATCH_V1 */
        if (::wifiApChannelEditText.isInitialized) {
            val configuredChannel =
                json.optNullableIntCompat("ap_channel_configured")
                    ?: json.optNullableIntCompat("ap_channel")
            if (configuredChannel != null && configuredChannel in setOf(1, 6, 11)) {
                wifiApChannelEditText.setText(configuredChannel.toString())
            }
        }

        if (::wifiApBandwidthMhzEditText.isInitialized) {
            val configuredBandwidth = json.optNullableIntCompat("ap_bandwidth_config_mhz")
            val bandwidthMode = json.optString("ap_bandwidth_mode", "")
                .lowercase(Locale.US)
                .trim()

            when {
                configuredBandwidth == 20 -> wifiApBandwidthMhzEditText.setText("20")
                configuredBandwidth == 0 -> wifiApBandwidthMhzEditText.setText("auto")
                bandwidthMode == "ht20" -> wifiApBandwidthMhzEditText.setText("20")
                bandwidthMode == "auto" -> wifiApBandwidthMhzEditText.setText("auto")
            }
        }

        if (::powerStatusText.isInitialized) {
            powerStatusText.text = formatPowerStatusSummary(json)
        }
    }

    private fun formatPowerStatusSummary(json: JSONObject): String {
        val countdownMs = json.optNullableLongCompat("power_countdown_ms")
        val remainingMs = json.optNullableLongCompat("power_countdown_remaining_ms")
        val txDbm = json.optNullableIntCompat("wifi_tx_power_dbm")
        val txQuarterDbm = json.optNullableIntCompat("wifi_tx_power_quarter_dbm")
        val psMode = json.optString("wifi_power_save", "auto")
        val cameraPowered = json.optBoolean("camera_powered", false)
        val sleepPending = json.optBoolean("deep_sleep_pending", false)
        /* VISION_AUDIO_AP_TUNING_PATCH_V1 */
        val apChannelConfigured =
            json.optNullableIntCompat("ap_channel_configured") ?: json.optNullableIntCompat("ap_channel")
        val apChannelActual = json.optNullableIntCompat("ap_channel")
        val apBandwidthActual = json.optNullableIntCompat("ap_bandwidth_mhz")
        val apBandwidthConfig = json.optNullableIntCompat("ap_bandwidth_config_mhz")
        val apBandwidthMode = json.optString("ap_bandwidth_mode", "")
        val apReconfigurePending = json.optBoolean("ap_reconfigure_pending", false)

        return buildString {
            append("Power save: countdown=")
            if (countdownMs == null || countdownMs == 0L) {
                append("disabled")
            } else {
                append(countdownMs / 1000L)
                append(" s")
                if (remainingMs != null) {
                    append(", remaining=")
                    append(remainingMs / 1000L)
                    append(" s")
                }
            }

            append(", Wi-Fi TX request=")
            append(txDbm?.toString() ?: "?")
            append(" dBm")

            if (txQuarterDbm != null) {
                append(" (applied ")
                append(txQuarterDbm / 4.0)
                append(" dBm)")
            }

            append(", Wi-Fi PS=")
            append(psMode)

            append(", AP ch=")
            append(apChannelConfigured?.toString() ?: "?")
            if (apChannelActual != null && apChannelConfigured != null && apChannelActual != apChannelConfigured) {
                append(" (actual ")
                append(apChannelActual)
                append(")")
            }

            append(", AP bandwidth=")
            if (apBandwidthConfig == 20 || apBandwidthMode == "ht20") {
                append("20 MHz forced")
            } else if (apBandwidthConfig == 0 || apBandwidthMode == "auto") {
                append("auto")
            } else {
                append("?")
            }
            if (apBandwidthActual != null) {
                append(" (actual ")
                append(apBandwidthActual)
                append(" MHz)")
            }
            if (apReconfigurePending) {
                append(", AP restart pending")
            }
            append(", camera=")
            append(if (cameraPowered) "on" else "off")
            append(", sleep pending=")
            append(sleepPending)
            append(".")
        }
    }

    private fun parseTouchIntegerSetting(
        editText: EditText,
        label: String,
        defaultValue: Int,
        minValue: Int,
        maxValue: Int
    ): Int {
        val rawValue = textOf(editText)
        val value =
            if (rawValue.isBlank()) {
                defaultValue
            } else {
                rawValue.toIntOrNull()
                    ?: throw Exception("Invalid $label '$rawValue'. Use a whole number.")
            }

        if (value < minValue || value > maxValue) {
            throw Exception("Invalid $label '$rawValue'. Use $minValue-$maxValue.")
        }

        return value
    }

    private fun currentTouchSettingsFromUi(): Triple<Int, Int, Int> {
        val activationDelta = parseTouchIntegerSetting(
            editText = touchActivationDeltaEditText,
            label = "touch activation_delta",
            defaultValue = DEFAULT_TOUCH_ACTIVATION_DELTA.toInt(),
            minValue = 0,
            maxValue = MAX_TOUCH_ACTIVATION_DELTA
        )

        val thresholdPercent = parseTouchIntegerSetting(
            editText = touchThresholdPercentEditText,
            label = "touch sensitivity percent",
            defaultValue = DEFAULT_TOUCH_THRESHOLD_PERCENT.toInt(),
            minValue = 1,
            maxValue = 99
        )

        val minDelta = parseTouchIntegerSetting(
            editText = touchMinDeltaEditText,
            label = "touch min delta",
            defaultValue = DEFAULT_TOUCH_MIN_DELTA.toInt(),
            minValue = 0,
            maxValue = MAX_TOUCH_MIN_DELTA
        )

        return Triple(activationDelta, thresholdPercent, minDelta)
    }

    private fun saveTouchSettingsToPhone(
        activationDelta: Int,
        thresholdPercent: Int,
        minDelta: Int
    ) {
        saveAppSetting(PREF_TOUCH_ACTIVATION_DELTA, activationDelta.toString())
        saveAppSetting(PREF_TOUCH_THRESHOLD_PERCENT, thresholdPercent.toString())
        saveAppSetting(PREF_TOUCH_MIN_DELTA, minDelta.toString())
    }

    private fun applyTouchSettingsFromUi(calibrate: Boolean) {
        if (busy) return

        val activationDelta: Int
        val thresholdPercent: Int
        val minDelta: Int

        try {
            val settings = currentTouchSettingsFromUi()
            activationDelta = settings.first
            thresholdPercent = settings.second
            minDelta = settings.third
        } catch (e: Exception) {
            val message = e.message ?: e.javaClass.simpleName
            setStatus("Invalid touch setting: $message")
            Toast.makeText(this, message, Toast.LENGTH_LONG).show()
            speak("Invalid touch setting.")
            return
        }

        saveTouchSettingsToPhone(
            activationDelta = activationDelta,
            thresholdPercent = thresholdPercent,
            minDelta = minDelta
        )

        val path =
            "/config?touch_threshold_percent=$thresholdPercent" +
                    "&touch_min_delta=$minDelta" +
                    "&touch_activation_delta=$activationDelta" +
                    "&activation_delta=$activationDelta" +
                    if (calibrate) {
                        "&touch_calibrate=1"
                    } else {
                        ""
                    }

        setBusy(true)
        setStatus(
            if (calibrate) {
                "Applying ESP touch settings and recalibrating. Release the touch pad..."
            } else {
                "Applying ESP touch settings..."
            }
        )

        executeBackgroundTask("background task") {
            try {
                val json = fetchEspJson(path)

                runOnUiThread {
                    updateTouchUiFromEspJson(json)
                    setStatus(
                        if (calibrate) {
                            "ESP touch settings saved and calibration refreshed. They will survive ESP reboot."
                        } else {
                            "ESP touch settings saved. They will survive ESP reboot."
                        }
                    )
                    setBusy(false)
                    updateCounts()
                    speak(
                        if (calibrate) {
                            "Touch settings saved and calibrated."
                        } else {
                            "Touch settings saved."
                        }
                    )
                }
            } catch (e: Exception) {
                runOnUiThread {
                    setStatus("Could not apply ESP touch settings: ${e.message ?: e.javaClass.simpleName}")
                    setBusy(false)
                    updateCounts()
                    speak("Touch setting failed.")
                }
            }
        }
    }

    private fun readTouchSettingsFromEsp() {
        if (busy) return

        setBusy(true)
        setStatus("Reading ESP touch status...")

        executeBackgroundTask("background task") {
            try {
                val json = fetchEspJson("/health")

                runOnUiThread {
                    updateTouchUiFromEspJson(json)
                    setStatus("ESP touch status read.")
                    setBusy(false)
                    updateCounts()
                }
            } catch (e: Exception) {
                runOnUiThread {
                    setStatus("Could not read ESP touch status: ${e.message ?: e.javaClass.simpleName}")
                    setBusy(false)
                    updateCounts()
                    speak("Touch status failed.")
                }
            }
        }
    }

    private fun resetTouchSettingsFromUi() {
        if (busy) return

        setBusy(true)
        setStatus("Resetting ESP touch settings and recalibrating. Release the touch pad...")

        executeBackgroundTask("background task") {
            try {
                val json = fetchEspJson("/config?touch_reset=1&touch_calibrate=1")

                runOnUiThread {
                    updateTouchUiFromEspJson(json)
                    setStatus("ESP touch settings reset to defaults and saved in ESP NVS.")
                    setBusy(false)
                    updateCounts()
                    speak("Touch settings reset.")
                }
            } catch (e: Exception) {
                runOnUiThread {
                    setStatus("Could not reset ESP touch settings: ${e.message ?: e.javaClass.simpleName}")
                    setBusy(false)
                    updateCounts()
                    speak("Touch reset failed.")
                }
            }
        }
    }

    private fun updateTouchUiFromEspJson(json: JSONObject) {
        if (::touchThresholdPercentEditText.isInitialized) {
            val thresholdPercent = json.optInt("touch_threshold_percent", -1)

            if (thresholdPercent in 1..99) {
                touchThresholdPercentEditText.setText(thresholdPercent.toString())
            }
        }

        if (::touchMinDeltaEditText.isInitialized) {
            val minDelta = json.optNullableLongCompat("touch_min_delta")

            if (minDelta != null && minDelta >= 0L) {
                touchMinDeltaEditText.setText(minDelta.toString())
            }
        }

        if (::touchActivationDeltaEditText.isInitialized) {
            val activationDeltaOverride =
                when {
                    json.has("touch_activation_delta_override") ->
                        json.optLong("touch_activation_delta_override", 0L)

                    json.has("activation_delta_override") ->
                        json.optLong("activation_delta_override", 0L)

                    /*
                     * Compatibility fallback for firmware builds that expose the configured
                     * value as activation_delta but do not yet send a dedicated override field.
                     * New firmware sends *_override, so automatic mode still displays as 0.
                     */
                    json.has("touch_activation_delta_config") ->
                        json.optLong("touch_activation_delta_config", 0L)

                    json.has("activation_delta_config") ->
                        json.optLong("activation_delta_config", 0L)

                    json.has("touch_activation_delta") &&
                            !json.has("touch_threshold_percent") &&
                            !json.has("touch_min_delta") ->
                        json.optLong("touch_activation_delta", 0L)

                    json.has("activation_delta") &&
                            !json.has("threshold_percent") &&
                            !json.has("min_delta") ->
                        json.optLong("activation_delta", 0L)

                    else -> 0L
                }

            touchActivationDeltaEditText.setText(activationDeltaOverride.coerceAtLeast(0L).toString())
        }

        if (::touchStatusText.isInitialized) {
            touchStatusText.text = formatTouchStatusSummary(json)
        }
    }

    private fun formatTouchStatusSummary(json: JSONObject): String {
        val supported = json.optBoolean("touch_supported", false)
        val ready = json.optBoolean("touch_ready", json.optBoolean("ready", false))
        val active = json.optBoolean("touch_active", json.optBoolean("active", false))
        val raw = json.optNullableLongCompat("touch_raw") ?: json.optNullableLongCompat("raw")
        val baseline =
            json.optNullableLongCompat("touch_baseline") ?: json.optNullableLongCompat("baseline")
        val delta = json.optNullableLongCompat("touch_delta") ?: json.optNullableLongCompat("delta")
        val activationDelta =
            json.optNullableLongCompat("touch_activation_delta")
                ?: json.optNullableLongCompat("activation_delta")
        val activationDeltaOverride =
            json.optNullableLongCompat("touch_activation_delta_override")
                ?: json.optNullableLongCompat("activation_delta_override")
                ?: 0L
        val lowerThreshold =
            json.optNullableLongCompat("touch_lower_threshold")
                ?: json.optNullableLongCompat("lower_threshold")
        val upperThreshold =
            json.optNullableLongCompat("touch_upper_threshold")
                ?: json.optNullableLongCompat("upper_threshold")
        val thresholdPercent = json.optInt("touch_threshold_percent", json.optInt("threshold_percent", -1))
        val minDelta =
            json.optNullableLongCompat("touch_min_delta") ?: json.optNullableLongCompat("min_delta")
        val mode =
            if (activationDeltaOverride > 0L) {
                "fixed activation_delta=$activationDeltaOverride"
            } else {
                "auto from percent/min_delta"
            }

        return buildString {
            append("Touch trigger: supported=")
            append(supported)
            append(", ready=")
            append(ready)
            append(", active=")
            append(active)
            append(", mode=")
            append(mode)

            if (raw != null) {
                append(", raw=")
                append(raw)
            }

            if (baseline != null) {
                append(", baseline=")
                append(baseline)
            }

            if (delta != null) {
                append(", delta=")
                append(delta)
            }

            if (activationDelta != null) {
                append(", activation_delta=")
                append(activationDelta)
            }

            if (lowerThreshold != null || upperThreshold != null) {
                append(", thresholds=")
                append(lowerThreshold?.toString() ?: "?")
                append("..")
                append(upperThreshold?.toString() ?: "?")
            }

            if (thresholdPercent > 0) {
                append(", percent=")
                append(thresholdPercent)
            }

            if (minDelta != null) {
                append(", min_delta=")
                append(minDelta)
            }

            append(".")
        }
    }

    private fun sendEspSleepNow() {
        if (busy) return

        markEspShutdownCommandGuard()
        setStatus("Requesting ESP deep sleep now...")

        executeBackgroundTask("background task") {
            try {
                fetchEspJson("/sleepNow")
                runOnUiThread {
                    announceEspPowerOff(
                        statusMessage = "ESP is entering deep sleep. Press the camera button or hold the tactile pad to wake it, then wait for the Wi‑Fi AP to return.",
                        event = null,
                        forceForSleepEvent = true
                    )
                }
            } catch (e: Exception) {
                runOnUiThread {
                    setStatus("Sleep-now command failed: ${e.message ?: e.javaClass.simpleName}")
                    speak("Sleep command failed.")
                }
            }
        }
    }

    private fun createImageFile(prefix: String): File {
        val imagesDir = File(cacheDir, "images")

        if (!imagesDir.exists()) {
            val created = imagesDir.mkdirs()
            if (!created) {
                throw Exception("Could not create image cache folder.")
            }
        }

        return File.createTempFile(
            "${prefix}_${System.currentTimeMillis()}_",
            ".jpg",
            imagesDir
        )
    }

    private fun saveJpegBytesToCache(bytes: ByteArray, prefix: String): File {
        val file = createImageFile(prefix)
        file.writeBytes(bytes)
        return file
    }

    private fun saveEspJpegBytesToCache(
        bytes: ByteArray,
        prefix: String,
        correction: String,
        autoRotationDegrees: Int = espAutoRotationDegrees
    ): File {
        val normalizedCorrection = normalizedEspImageCorrection(correction)

        if (normalizedCorrection == "none") {
            return saveJpegBytesToCache(bytes, prefix)
        }

        val decodeOptions = BitmapFactory.Options().apply {
            inPreferredConfig = Bitmap.Config.ARGB_8888
        }

        val sourceBitmap =
            BitmapFactory.decodeByteArray(bytes, 0, bytes.size, decodeOptions)
                ?: return saveJpegBytesToCache(bytes, prefix)

        val correctedBitmap = applyEspImageCorrection(
            bitmap = sourceBitmap,
            correction = normalizedCorrection,
            autoRotationDegrees = autoRotationDegrees
        )

        if (correctedBitmap === sourceBitmap) {
            sourceBitmap.recycle()
            return saveJpegBytesToCache(bytes, prefix)
        }

        val file = createImageFile(prefix)

        file.outputStream().use { output ->
            val encoded = correctedBitmap.compress(
                Bitmap.CompressFormat.JPEG,
                ESP_JPEG_CORRECTION_QUALITY,
                output
            )

            if (!encoded) {
                throw Exception("Could not encode corrected ESP image.")
            }
        }

        correctedBitmap.recycle()
        sourceBitmap.recycle()

        return file
    }

    private fun applyEspImageCorrection(
        bitmap: Bitmap,
        correction: String,
        autoRotationDegrees: Int = espAutoRotationDegrees
    ): Bitmap {
        val normalizedCorrection = normalizedEspImageCorrection(correction)
        val matrix = Matrix()
        var hasTransform = false

        if (isEspAutoImageCorrection(normalizedCorrection)) {
            if (autoModeUsesDefaultMountCorrection(normalizedCorrection)) {
                hasTransform =
                    appendManualEspImageCorrection(
                        matrix,
                        DEFAULT_ESP_AUTO_MOUNT_CORRECTION
                    ) || hasTransform
            }

            val phoneRotation =
                espAutoRotationDegreesForMode(
                    normalizedCorrection,
                    autoRotationDegrees
                )

            if (phoneRotation != 0) {
                matrix.postRotate(phoneRotation.toFloat())
                hasTransform = true
            }
        } else {
            hasTransform =
                appendManualEspImageCorrection(
                    matrix,
                    normalizedCorrection
                ) || hasTransform
        }

        if (!hasTransform) {
            return bitmap
        }

        return Bitmap.createBitmap(
            bitmap,
            0,
            0,
            bitmap.width,
            bitmap.height,
            matrix,
            true
        )
    }

    private fun appendManualEspImageCorrection(
        matrix: Matrix,
        correction: String
    ): Boolean {
        when (normalizedEspImageCorrection(correction)) {
            "rotate180" -> {
                matrix.postRotate(180f)
            }

            "rotate90" -> {
                matrix.postRotate(90f)
            }

            "rotate270" -> {
                matrix.postRotate(270f)
            }

            "hmirror" -> {
                matrix.preScale(-1f, 1f)
            }

            "vflip" -> {
                matrix.preScale(1f, -1f)
            }

            else -> {
                return false
            }
        }

        return true
    }

    private fun addPendingPhoto(file: File) {
        synchronized(photoLock) {
            pendingImageFiles.add(file)
        }
    }

    private fun pendingPhotoCount(): Int {
        return synchronized(photoLock) {
            pendingImageFiles.size
        }
    }

    private fun contextPhotoCount(): Int {
        return synchronized(photoLock) {
            contextImageFiles.size
        }
    }

    private fun clearContextFromUi() {
        contextGeneration += 1
        lastOpenAiResponseId = ""
        lastAnswer = ""
        conversationTranscript.clear()
        deferredEspEvents.clear()

        val filesToDelete =
            synchronized(photoLock) {
                val copy = (pendingImageFiles + contextImageFiles)
                    .distinctBy { it.absolutePath }

                pendingImageFiles.clear()
                contextImageFiles.clear()

                copy
            }

        filesToDelete.forEach { safeDelete(it) }

        if (::tts.isInitialized) {
            tts.stop()
        }

        resultText.text = "Context cleared."
        setStatus("Captured context images, pending images, and conversation context were cleared.")
        updateCounts()
        speak("Context cleared.")
    }

    private fun repeatLastAnswer() {
        if (lastAnswer.isNotBlank()) {
            speakAiAnswer(lastAnswer)
        } else {
            speak("No previous answer.")
            setStatus("No previous answer to reread.")
        }
    }

    private fun trimTranscript() {
        while (conversationTranscript.size > 8) {
            conversationTranscript.removeAt(0)
        }
    }

    private fun safeDelete(file: File) {
        try {
            if (file.exists()) {
                file.delete()
            }
        } catch (_: Exception) {
        }
    }

    private fun setPreviewFromFile(photoFile: File) {
        try {
            val displayBitmap = decodeBitmapWithCorrectOrientation(
                photoFile,
                configuredDisplayImageMaxDimension()
            )

            imageView.setImageBitmap(displayBitmap)
        } catch (_: Exception) {
        }
    }

    private fun decodeBitmapWithCorrectOrientation(
        file: File,
        maxDimension: Int
    ): Bitmap {
        val boundsOptions = BitmapFactory.Options().apply {
            inJustDecodeBounds = true
        }

        BitmapFactory.decodeFile(file.absolutePath, boundsOptions)

        if (boundsOptions.outWidth <= 0 || boundsOptions.outHeight <= 0) {
            throw Exception("Could not read image.")
        }

        var sampleSize = 1

        while (
            boundsOptions.outWidth / sampleSize > maxDimension ||
            boundsOptions.outHeight / sampleSize > maxDimension
        ) {
            sampleSize *= 2
        }

        val decodeOptions = BitmapFactory.Options().apply {
            inSampleSize = sampleSize
            inPreferredConfig = Bitmap.Config.ARGB_8888
        }

        val decodedBitmap = BitmapFactory.decodeFile(
            file.absolutePath,
            decodeOptions
        ) ?: throw Exception("Could not decode image.")

        val resizedBitmap = resizeBitmapMax(decodedBitmap, maxDimension)

        return rotateBitmapIfRequired(resizedBitmap, file.absolutePath)
    }

    private fun rotateBitmapIfRequired(bitmap: Bitmap, imagePath: String): Bitmap {
        val orientation =
            try {
                val exif = ExifInterface(imagePath)

                exif.getAttributeInt(
                    ExifInterface.TAG_ORIENTATION,
                    ExifInterface.ORIENTATION_NORMAL
                )
            } catch (_: Exception) {
                ExifInterface.ORIENTATION_NORMAL
            }

        val matrix = Matrix()

        when (orientation) {
            ExifInterface.ORIENTATION_ROTATE_90 -> {
                matrix.postRotate(90f)
            }

            ExifInterface.ORIENTATION_ROTATE_180 -> {
                matrix.postRotate(180f)
            }

            ExifInterface.ORIENTATION_ROTATE_270 -> {
                matrix.postRotate(270f)
            }

            ExifInterface.ORIENTATION_FLIP_HORIZONTAL -> {
                matrix.preScale(-1f, 1f)
            }

            ExifInterface.ORIENTATION_FLIP_VERTICAL -> {
                matrix.preScale(1f, -1f)
            }

            else -> {
                return bitmap
            }
        }

        return Bitmap.createBitmap(
            bitmap,
            0,
            0,
            bitmap.width,
            bitmap.height,
            matrix,
            true
        )
    }

    private fun resizeBitmapMax(bitmap: Bitmap, maxDimension: Int): Bitmap {
        val largestSide = max(bitmap.width, bitmap.height)

        if (largestSide <= maxDimension) {
            return bitmap
        }

        val scale = maxDimension.toFloat() / largestSide.toFloat()

        val newWidth = (bitmap.width * scale).toInt().coerceAtLeast(1)
        val newHeight = (bitmap.height * scale).toInt().coerceAtLeast(1)

        return Bitmap.createScaledBitmap(
            bitmap,
            newWidth,
            newHeight,
            true
        )
    }

    private fun configuredTtsSpeechRate(): Float {
        val rawValue =
            if (::ttsSpeechRateEditText.isInitialized) {
                ttsSpeechRateEditText.text?.toString().orEmpty()
            } else {
                readSavedAppSetting(PREF_TTS_SPEECH_RATE, DEFAULT_TTS_SPEECH_RATE)
            }

        return parseTtsSpeechRateOrDefault(rawValue)
    }

    private fun parseTtsSpeechRateOrDefault(rawValue: String): Float {
        val compact =
            rawValue.trim()
                .lowercase(Locale.US)
                .removeSuffix("x")
                .trim()
                .let { value ->
                    if (value.startsWith(".")) {
                        "0$value"
                    } else {
                        value
                    }
                }

        val parsed = compact.toFloatOrNull()

        if (parsed == null || parsed <= 0f) {
            return DEFAULT_TTS_SPEECH_RATE_VALUE
        }

        return parsed.coerceIn(MIN_TTS_SPEECH_RATE, MAX_TTS_SPEECH_RATE)
    }

    private fun normalTtsSpeechRate(): Float {
        return DEFAULT_TTS_SPEECH_RATE_VALUE
    }

    private fun applyTtsSpeechRate(rate: Float): Float {
        val safeRate = rate.coerceIn(MIN_TTS_SPEECH_RATE, MAX_TTS_SPEECH_RATE)

        if (::tts.isInitialized) {
            tts.setSpeechRate(safeRate)
        }

        return safeRate
    }

    private fun applyNormalTtsSpeechRate(): Float {
        return applyTtsSpeechRate(normalTtsSpeechRate())
    }

    private fun setTtsSpeechRatePreset(rate: Float) {
        val safeRate = rate.coerceIn(MIN_TTS_SPEECH_RATE, MAX_TTS_SPEECH_RATE)
        val displayValue = formatTtsSpeechRate(safeRate)

        if (::ttsSpeechRateEditText.isInitialized) {
            ttsSpeechRateEditText.setText(displayValue)
            ttsSpeechRateEditText.setSelection(ttsSpeechRateEditText.text?.length ?: 0)
        }

        saveAppSetting(PREF_TTS_SPEECH_RATE, displayValue)

        setStatus("AI answer speech speed set to ${displayValue}x.")
        speak("AI answer speech speed ${displayValue} times.")
    }

    private fun formatTtsSpeechRate(rate: Float): String {
        val formatted = String.format(Locale.US, "%.2f", rate)
            .trimEnd('0')
            .trimEnd('.')

        return if (formatted.startsWith(".")) {
            "0$formatted"
        } else {
            formatted
        }
    }

    override fun onInit(status: Int) {
        if (status == TextToSpeech.SUCCESS) {
            tts.setAudioAttributes(
                AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_ASSISTANCE_ACCESSIBILITY)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH)
                    .build()
            )

            val languageResult = tts.setLanguage(Locale.US)

            ttsReady =
                languageResult != TextToSpeech.LANG_MISSING_DATA &&
                        languageResult != TextToSpeech.LANG_NOT_SUPPORTED

            applyNormalTtsSpeechRate()
            tts.setPitch(1.0f)

            if (!ttsReady) {
                runOnUiThread {
                    setStatus("TTS language is not supported on this phone.")
                }
            }
        } else {
            ttsReady = false
            runOnUiThread {
                setStatus("Text-to-Speech failed to initialize.")
            }
        }
    }


    /*
     * TTS-only text normalization.
     *
     * This deliberately runs only inside speak(), after an AI answer/status has
     * already been produced. It does not change prompts, AI request JSON,
     * saved conversation context, lastAnswer, or the visible resultText.
     *
     * Goal: read compact visual notation in the way a human would say it.
     * Example: "2/2" becomes "2 over 2" for TTS, so Android speaks it as
     * "two over two" instead of "two slash two".
     */
    private fun prepareTextForTts(rawText: String): String {
        /*
         * FRESH_CAPTURE_TTS_AS_IS_PATCH_V1:
         * TTS must read the requested text as-is. Do not normalize, rewrite,
         * spell out, expand math, alter dates, or remove punctuation here.
         */
        return rawText
    }

    private fun expandUnicodeFractionsForTts(text: String): String {
        var updated = text

        val fractions = listOf(
            "¼" to " one quarter ",
            "½" to " one half ",
            "¾" to " three quarters ",
            "⅐" to " one seventh ",
            "⅑" to " one ninth ",
            "⅒" to " one tenth ",
            "⅓" to " one third ",
            "⅔" to " two thirds ",
            "⅕" to " one fifth ",
            "⅖" to " two fifths ",
            "⅗" to " three fifths ",
            "⅘" to " four fifths ",
            "⅙" to " one sixth ",
            "⅚" to " five sixths ",
            "⅛" to " one eighth ",
            "⅜" to " three eighths ",
            "⅝" to " five eighths ",
            "⅞" to " seven eighths "
        )

        fractions.forEach { (symbol, spoken) ->
            updated = updated.replace(symbol, spoken)
        }

        return updated
    }

    private fun expandDatesForTts(text: String): String {
        val usDateRegex =
            Regex("""\b(0?[1-9]|1[0-2])/(0?[1-9]|[12]\d|3[01])/((?:19|20)\d{2}|\d{2})\b""")

        return usDateRegex.replace(text) { match ->
            if (isInsideUrlLikeToken(text, match.range)) {
                match.value
            } else {
                val month = monthNameForTts(match.groupValues[1].toIntOrNull() ?: 0)
                val day = match.groupValues[2].trimStart('0').ifBlank { "0" }
                val year = match.groupValues[3]

                if (month.isBlank()) {
                    match.value
                } else {
                    "$month $day, $year"
                }
            }
        }
    }

    private fun expandCommonPerUnitsForTts(text: String): String {
        var updated = text

        val units = listOf(
            "km/h" to "kilometers per hour",
            "mi/h" to "miles per hour",
            "m/s" to "meters per second",
            "ft/s" to "feet per second",
            "mg/dL" to "milligrams per deciliter",
            "g/dL" to "grams per deciliter",
            "g/L" to "grams per liter",
            "mL/min" to "milliliters per minute",
            "ml/min" to "milliliters per minute",
            "L/min" to "liters per minute"
        )

        units.forEach { (unit, spoken) ->
            val unitRegex = Regex(
                "(?i)(?<![A-Za-z])${Regex.escape(unit)}(?![A-Za-z])"
            )
            updated = unitRegex.replace(updated, spoken)
        }

        return updated
    }

    private fun expandNumericSlashesForTts(text: String): String {
        val numericSlashRegex =
            Regex("""(?<![\p{L}\p{N}_])(-?\d+(?:\.\d+)?)\s*/\s*(-?\d+(?:\.\d+)?)(?![\p{L}\p{N}_])""")

        return numericSlashRegex.replace(text) { match ->
            if (shouldLeaveNumericSlashAlone(text, match.range)) {
                match.value
            } else {
                val phrase = numericSlashPhraseForTts(text, match)
                "${match.groupValues[1]} $phrase ${match.groupValues[2]}"
            }
        }
    }

    private fun shouldLeaveNumericSlashAlone(text: String, range: IntRange): Boolean {
        if (isInsideUrlLikeToken(text, range)) {
            return true
        }

        if (previousNonWhitespaceChar(text, range.first) == '/' ||
            nextNonWhitespaceChar(text, range.last + 1) == '/'
        ) {
            return true
        }

        return false
    }

    private fun numericSlashPhraseForTts(text: String, match: MatchResult): String {
        val before = text
            .substring((match.range.first - 48).coerceAtLeast(0), match.range.first)
            .lowercase(Locale.US)

        if (Regex("""\b(page|pages|slide|slides|step|steps|part|parts|item|items|image|images|photo|photos|question|questions)\s*:?\s*$""")
                .containsMatchIn(before)
        ) {
            return "of"
        }

        if (Regex("""\b(score|rating|rated|grade|quiz|test|points?|stars?)\s*:?\s*$""")
                .containsMatchIn(before)
        ) {
            return "out of"
        }

        return if (match.value.any { it.isWhitespace() }) {
            "divided by"
        } else {
            "over"
        }
    }

    private fun expandSimpleMathSymbolsForTts(text: String): String {
        var updated = text

        updated = updated.replace(
            Regex("""(?<=\d)\s*>=\s*(?=-?\d)"""),
            " greater than or equal to "
        )
        updated = updated.replace(
            Regex("""(?<=\d)\s*<=\s*(?=-?\d)"""),
            " less than or equal to "
        )
        updated = updated.replace(
            Regex("""(?<=\d)\s*=\s*(?=-?\d)"""),
            " equals "
        )
        updated = updated.replace(
            Regex("""(?<=\d)\s*>\s*(?=-?\d)"""),
            " greater than "
        )
        updated = updated.replace(
            Regex("""(?<=\d)\s*<\s*(?=-?\d)"""),
            " less than "
        )
        updated = updated.replace(
            Regex("""(?<=\d)\s*\+\s*(?=-?\d)"""),
            " plus "
        )
        updated = updated.replace(
            Regex("""(?<=\d)\s*[×*]\s*(?=-?\d)"""),
            " times "
        )
        updated = updated.replace(
            Regex("""(?<=\d)\s*÷\s*(?=-?\d)"""),
            " divided by "
        )

        return updated
    }

    private fun monthNameForTts(month: Int): String {
        return when (month) {
            1 -> "January"
            2 -> "February"
            3 -> "March"
            4 -> "April"
            5 -> "May"
            6 -> "June"
            7 -> "July"
            8 -> "August"
            9 -> "September"
            10 -> "October"
            11 -> "November"
            12 -> "December"
            else -> ""
        }
    }

    private fun isInsideUrlLikeToken(text: String, range: IntRange): Boolean {
        val tokenStart = tokenStartForTts(text, range.first)
        val tokenEnd = tokenEndForTts(text, range.last + 1)
        val token = text.substring(tokenStart, tokenEnd)
        val lower = token.lowercase(Locale.US)

        return lower.contains("://") ||
                lower.startsWith("www.") ||
                lower.contains("@") ||
                lower.startsWith("file:/") ||
                Regex("""^[a-z]:[/\\]""").containsMatchIn(lower) ||
                Regex("""\.[a-z]{2,}(/|$)""").containsMatchIn(lower)
    }

    private fun tokenStartForTts(text: String, startIndex: Int): Int {
        var index = startIndex.coerceIn(0, text.length)

        while (index > 0 && !text[index - 1].isWhitespace()) {
            index -= 1
        }

        return index
    }

    private fun tokenEndForTts(text: String, startIndex: Int): Int {
        var index = startIndex.coerceIn(0, text.length)

        while (index < text.length && !text[index].isWhitespace()) {
            index += 1
        }

        return index
    }

    private fun previousNonWhitespaceChar(text: String, startIndex: Int): Char? {
        var index = startIndex - 1

        while (index >= 0 && index < text.length) {
            val candidate = text[index]

            if (!candidate.isWhitespace()) {
                return candidate
            }

            index -= 1
        }

        return null
    }

    private fun nextNonWhitespaceChar(text: String, startIndex: Int): Char? {
        var index = startIndex.coerceAtLeast(0)

        while (index < text.length) {
            val candidate = text[index]

            if (!candidate.isWhitespace()) {
                return candidate
            }

            index += 1
        }

        return null
    }

    private fun speak(text: String) {
        speakWithRate(text, normalTtsSpeechRate())
    }

    private fun speakAiAnswer(text: String) {
        speakWithRate(text, configuredTtsSpeechRate())
    }

    private fun speakWithRate(text: String, rate: Float) {
        if (activityDestroyed || !::tts.isInitialized || !ttsReady) {
            return
        }

        val safeText = text.take(3800)

        /*
         * Apply the rate per utterance. Regular app/status messages always use
         * normal speed; only speakAiAnswer() uses the configured answer speed.
         */
        applyTtsSpeechRate(rate)

        tts.speak(
            safeText,
            TextToSpeech.QUEUE_FLUSH,
            null,
            "vision_audio_${System.currentTimeMillis()}"
        )
    }

    private fun setBusy(value: Boolean) {
        busy = value

        if (activityDestroyed) {
            return
        }

        phoneCaptureButton.isEnabled = !value
        espSnapshotButton.isEnabled = !value
        sendPendingButton.isEnabled = !value
        sleepOffButton.isEnabled = !value
        sleepModerateButton.isEnabled = !value
        sleepDeepButton.isEnabled = !value
        sleepNowButton.isEnabled = !value

        if (::powerApplyButton.isInitialized) {
            powerApplyButton.isEnabled = !value
            powerReadButton.isEnabled = !value
        }

        if (::touchApplyButton.isInitialized) {
            touchApplyButton.isEnabled = !value
            touchReadButton.isEnabled = !value
            touchCalibrateButton.isEnabled = !value
            touchResetButton.isEnabled = !value
        }

        /*
         * Clear and stop remain enabled because they are safety controls.
         */
        clearContextButton.isEnabled = true
        stopButton.isEnabled = true
        espListenerButton.isEnabled = true

        repeatButton.isEnabled = !value && lastAnswer.isNotBlank()

        sendPendingButton.text =
            if (value) {
                "Processing..."
            } else {
                "Send Images"
            }

        if (!value && espPollingEnabled && deferredEspEvents.isNotEmpty()) {
            mainHandler.post {
                drainDeferredEspEvents()
            }
        } else if (!espPollingEnabled && deferredEspEvents.isNotEmpty()) {
            deferredEspEvents.clear()
            updateCounts()
        }
    }

    private fun formatVoltageMv(voltageMv: Int?): String {
        return if (voltageMv != null && voltageMv > 0) {
            String.format(Locale.US, "%.2f V", voltageMv / 1000.0)
        } else {
            "voltage unknown"
        }
    }

    private fun humanBatteryReason(reason: String): String {
        return when (reason.lowercase(Locale.US)) {
            "not_configured" -> "firmware ADC pin not configured"
            "pin_conflict" -> "battery ADC pin conflicts with the button/touch pin"
            "not_present_or_unwired" -> "battery not connected or ADC divider not wired"
            "ok" -> "ok"
            else -> reason.ifBlank { "unknown" }
        }
    }

    private fun formatMinutesToHuman(minutes: Long?): String {
        if (minutes == null || minutes < 0L) {
            return ""
        }

        if (minutes < 60L) {
            return "${minutes}m"
        }

        if (minutes < 24L * 60L) {
            val hours = minutes / 60L
            val mins = minutes % 60L
            return "${hours}h ${mins}m"
        }

        val days = minutes / (24L * 60L)
        val hours = (minutes % (24L * 60L)) / 60L
        return "${days}d ${hours}h"
    }

    private fun formatEspBatterySummary(): String {
        val error = lastEspBatteryError
        val status = lastEspBatteryStatus

        if (status == null) {
            return if (error.isNotBlank()) {
                "ESP battery: unavailable ($error)"
            } else {
                "ESP battery: not read yet. Tap ESP Battery Status or start the listener."
            }
        }

        val refreshErrorPart =
            if (error.isNotBlank()) {
                " | last refresh failed: $error"
            } else {
                ""
            }

        if (!status.configured) {
            return "ESP battery: monitor not configured in firmware. Set BATTERY_ADC_PIN after wiring BAT+ through an ADC divider.$refreshErrorPart"
        }

        if (!status.available) {
            val voltagePart =
                if (status.voltageMv != null && status.voltageMv > 0) {
                    " | ${formatVoltageMv(status.voltageMv)}"
                } else {
                    ""
                }

            return "ESP battery: unavailable (${humanBatteryReason(status.reason)})$voltagePart$refreshErrorPart"
        }

        val percentPart =
            status.percent?.let { "$it%" } ?: "percent unknown"
        val voltagePart = formatVoltageMv(status.voltageMv)
        val chargingPart =
            when {
                status.chargingKnown && status.charging == true -> "charging"
                status.chargingKnown -> "discharging"
                else -> "charge state unknown"
            }

        val stateTimeToEmpty =
            status.estimatedTimeToEmpty.ifBlank {
                formatMinutesToHuman(status.estimatedMinutesToEmpty)
            }
        val combinedTimeToEmpty =
            status.estimatedTimeToEmptyCombined.ifBlank {
                formatMinutesToHuman(status.estimatedMinutesToEmptyCombined)
            }

        val voltageTrendTime =
            status.voltageTrendTimeToEmpty.ifBlank {
                formatMinutesToHuman(status.voltageTrendMinutesToEmpty)
            }

        val timePart =
            if (status.chargingKnown && status.charging == true) {
                val timeToFull =
                    status.estimatedTimeToFull.ifBlank {
                        formatMinutesToHuman(status.estimatedMinutesToFull)
                    }

                if (timeToFull.isNotBlank()) {
                    "to full ≈ $timeToFull"
                } else if (combinedTimeToEmpty.isNotBlank()) {
                    "runtime if unplugged ≈ $combinedTimeToEmpty"
                } else {
                    "runtime unknown"
                }
            } else if (combinedTimeToEmpty.isNotBlank()) {
                "to empty ≈ $combinedTimeToEmpty"
            } else if (stateTimeToEmpty.isNotBlank()) {
                "state-model to empty ≈ $stateTimeToEmpty"
            } else {
                "runtime unknown"
            }

        val trendPart =
            if (voltageTrendTime.isNotBlank() && status.voltageTrendStatus == "discharging") {
                val dropPart =
                    status.voltageTrendDropMvPerHour?.let { ", ${it}mV/h" } ?: ""
                "voltage trend ≈ $voltageTrendTime$dropPart"
            } else {
                "voltage trend: ${status.voltageTrendStatus}"
            }

        val currentMethod =
            status.currentEstimateMethod.replace('_', ' ')
        val samplePart =
            if (status.activitySampleSeconds != null && status.activityWindowSeconds != null) {
                ", ${status.activitySampleSeconds}s/${status.activityWindowSeconds}s"
            } else {
                ""
            }
        val currentPart =
            status.dischargeCurrentMa?.let { "avg current ${it}mA ($currentMethod$samplePart)" }
                ?: "current estimate unknown"

        return "ESP battery: $percentPart | $voltagePart | ${status.level} | $chargingPart | $timePart | $currentPart | $trendPart$refreshErrorPart"
    }

    private fun formatEspBatteryStatusForStatusLine(status: EspBatteryStatus): String {
        if (!status.configured) {
            return "ESP battery monitor is not configured in firmware."
        }

        if (!status.available) {
            return "ESP battery unavailable: ${humanBatteryReason(status.reason)}."
        }

        val percentPart = status.percent?.let { "$it%" } ?: "unknown percent"
        val voltagePart = formatVoltageMv(status.voltageMv)
        val timeToEmpty =
            status.estimatedTimeToEmptyCombined.ifBlank {
                formatMinutesToHuman(status.estimatedMinutesToEmptyCombined)
            }.ifBlank {
                status.estimatedTimeToEmpty.ifBlank {
                    formatMinutesToHuman(status.estimatedMinutesToEmpty)
                }
            }

        val trendTime =
            status.voltageTrendTimeToEmpty.ifBlank {
                formatMinutesToHuman(status.voltageTrendMinutesToEmpty)
            }

        val timePart =
            if (timeToEmpty.isNotBlank()) {
                " Estimated time to empty: $timeToEmpty."
            } else {
                ""
            }

        val trendPart =
            if (trendTime.isNotBlank() && status.voltageTrendStatus == "discharging") {
                " Voltage trend: $trendTime."
            } else {
                " Voltage trend: ${status.voltageTrendStatus}."
            }

        return "ESP battery $percentPart, $voltagePart, ${status.level}.$timePart$trendPart"
    }

    private fun speakEspBatteryStatus(status: EspBatteryStatus) {
        if (!status.configured) {
            speak("Battery monitor is not configured.")
            return
        }

        if (!status.available) {
            speak("Battery status unavailable.")
            return
        }

        val percent = status.percent
        val timeToEmpty =
            status.estimatedTimeToEmptyCombined.ifBlank {
                formatMinutesToHuman(status.estimatedMinutesToEmptyCombined)
            }.ifBlank {
                status.estimatedTimeToEmpty.ifBlank {
                    formatMinutesToHuman(status.estimatedMinutesToEmpty)
                }
            }

        val trendTime =
            status.voltageTrendTimeToEmpty.ifBlank {
                formatMinutesToHuman(status.voltageTrendMinutesToEmpty)
            }

        val phrase =
            if (percent != null) {
                "Camera battery $percent percent."
            } else {
                "Camera battery percent unknown."
            }

        val trendPhrase =
            if (trendTime.isNotBlank() && status.voltageTrendStatus == "discharging") {
                " Voltage trend estimate $trendTime."
            } else {
                ""
            }

        if (timeToEmpty.isNotBlank()) {
            speak("$phrase Estimated time to empty $timeToEmpty.$trendPhrase")
        } else {
            speak("$phrase$trendPhrase")
        }
    }

    private fun setStatus(message: String) {
        if (activityDestroyed) {
            return
        }

        statusText.text = message
    }



    private fun updateCounts() {
        val pendingCount = pendingPhotoCount()
        val contextCount = contextPhotoCount()
        val queuedEspCount = deferredEspEvents.size
        val espPowerPart =
            if (!espPollingEnabled) {
                "not listening"
            } else {
                when (espPowerState) {
                    EspPowerState.ON -> "on"
                    EspPowerState.OFF -> "off"
                    EspPowerState.UNKNOWN -> "unknown"
                }
            }
        val espBootPart =
            lastEspBootCount?.let { bootCount ->
                " | ESP boot: $bootCount"
            }.orEmpty()
        val queuedEspPart =
            if (queuedEspCount > 0) {
                " | Queued ESP events: $queuedEspCount"
            } else {
                ""
            }

        val aiContextPart =
            if (lastOpenAiResponseId.isNotBlank() || conversationTranscript.isNotEmpty()) {
                "kept"
            } else {
                "new"
            }

        pendingText.text =
            "Pending photos: $pendingCount | Context photos: $contextCount | " +
                    "Images used next request: ${pendingCount + contextCount} | " +
                    "AI context: $aiContextPart | " +
                    "Last ESP event: $lastEspEventId | ESP power: $espPowerPart" +
                    "$espBootPart$queuedEspPart" +
                    if (lastEspError.isNotBlank()) {
                        " | ESP: $lastEspError"
                    } else {
                        ""
                    }

        batteryText.text = formatEspBatterySummary()

        repeatButton.isEnabled = !busy && lastAnswer.isNotBlank()
        updateNetworkSummary()
    }

    private fun updateNetworkSummary() {
        val requestedEsp = espWifiNetwork
        val wifi = requestedEsp ?: findEspWifiLikeNetwork()

        val cellular = cellularNetwork ?: findNetwork(
            transport = NetworkCapabilities.TRANSPORT_CELLULAR,
            requireInternet = true
        )

        val espRequestState =
            when {
                Build.VERSION.SDK_INT < Build.VERSION_CODES.Q -> "legacy"
                requestedEsp != null -> "connected"
                espWifiCallback != null -> "activity armed"
                espPollingEnabled -> "service armed"
                else -> "not armed"
            }

        networkText.text =
            "Network routing: ESP local Wi-Fi=${if (wifi != null) "found" else "not found"} " +
                    "($espRequestState); AI API mobile data=${if (cellular != null) "found" else "not found"}. " +
                    "Do not bind the whole phone to ESP Wi-Fi for Internet."
    }

    private fun label(textValue: String): TextView {
        return TextView(this).apply {
            text = textValue
            textSize = 16f
            setTextColor(Color.BLACK)
        }
    }

    private fun matchWrapParams(): LinearLayout.LayoutParams {
        return LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT
        ).apply {
            bottomMargin = dp(10)
        }
    }

    private fun addTtsSpeedButton(
        row: LinearLayout,
        label: String,
        rate: Float,
        leftMarginDp: Int = 0,
        rightMarginDp: Int = 0
    ) {
        row.addView(
            Button(this).apply {
                text = label
                setOnClickListener {
                    setTtsSpeechRatePreset(rate)
                }
            },
            LinearLayout.LayoutParams(
                0,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                1f
            ).apply {
                leftMargin = dp(leftMarginDp)
                rightMargin = dp(rightMarginDp)
            }
        )
    }

    private fun dp(value: Int): Int {
        return (value * resources.displayMetrics.density + 0.5f).toInt()
    }

    private fun startEspAutoOrientationTracking() {
        if (espOrientationEventListener != null) {
            return
        }

        val listener =
            object : OrientationEventListener(this) {
                override fun onOrientationChanged(orientation: Int) {
                    if (orientation == OrientationEventListener.ORIENTATION_UNKNOWN) {
                        return
                    }

                    espAutoRotationDegrees = nearestRightAngleDegrees(orientation)
                }
            }

        if (listener.canDetectOrientation()) {
            listener.enable()
            espOrientationEventListener = listener
        }
    }

    private fun nearestRightAngleDegrees(degrees: Int): Int {
        val normalized = ((degrees % 360) + 360) % 360

        return when {
            normalized >= 315 || normalized < 45 -> 0
            normalized < 135 -> 90
            normalized < 225 -> 180
            else -> 270
        }
    }

    override fun onPause() {
        persistAppSettingsNow()
        super.onPause()
    }

    override fun onDestroy() {
        activityDestroyed = true
        persistAppSettingsNow()
        espPollingEnabled = false
        releaseEspWifiNetworkRequest()
        stopEspListenerKeepAliveService()
        stopAiProcessingKeepAliveService()
        scheduledEspPollRunnable?.let { runnable ->
            mainHandler.removeCallbacks(runnable)
        }
        scheduledEspPollRunnable = null

        mainHandler.removeCallbacksAndMessages(null)
        aiRequestCancelCounter.incrementAndGet()
        activeAiCall?.cancel()
        activeAiRequestInFlight = false
        releaseProcessingWakeLock()
        executor.shutdownNow()
        espPollExecutor.shutdownNow()
        espOrientationEventListener?.disable()
        espOrientationEventListener = null

        try {
            cellularCallback?.let {
                connectivityManager.unregisterNetworkCallback(it)
            }
        } catch (_: Exception) {
        }

        if (::tts.isInitialized) {
            tts.stop()
            tts.shutdown()
        }

        super.onDestroy()
    }
}
