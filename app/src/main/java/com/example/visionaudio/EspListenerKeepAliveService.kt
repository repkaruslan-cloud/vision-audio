package com.example.visionaudio

import android.Manifest
import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.wifi.WifiManager
import android.net.wifi.WifiNetworkSpecifier
import android.net.wifi.WifiNetworkSuggestion
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.PowerManager
import androidx.core.app.NotificationCompat

/**
 * Keeps Vision Audio usable after the phone screen is locked.
 *
 * This foreground service owns the locked-screen keep-awake pieces:
 *   - a foreground-service notification so Android treats the app as active;
 *   - a PARTIAL_WAKE_LOCK so CPU work can continue after the display turns off;
 *   - a Wi-Fi lock so the local ESP camera connection is not put to sleep;
 *   - an active WifiNetworkSpecifier request for the ESP camera AP while the
 *     ESP button listener is enabled.
 *
 * The last item is important for ESP deep sleep. When the ESP turns off, its AP
 * disappears and Android is allowed to drop the Wi-Fi network. The service keeps
 * re-arming the app-owned Wi-Fi request while the screen is locked, so the phone
 * does not wait for the user to press the power/unlock button before searching
 * for the AP again.
 *
 * The Activity still owns the actual ESP polling, image preparation, AI request,
 * and TTS flow. The service can be held for two independent reasons:
 *   1. the ESP button listener is enabled;
 *   2. an AI image request is actively processing.
 *
 * Stopping one reason does not stop the other. This prevents an AI request from
 * accidentally shutting down the ESP listener keep-alive notification, and vice
 * versa.
 */
class EspListenerKeepAliveService : Service() {

    companion object {
        private const val CHANNEL_ID = "esp_listener_keep_alive"
        private const val NOTIFICATION_ID = 42

        private const val DEFAULT_ESP_WIFI_SSID = "VisionCam-AP"
        private const val DEFAULT_ESP_WIFI_PASSWORD = "vision1234"

        /*
         * Explicitly time out each app-owned Wi-Fi search and immediately retry
         * from this foreground service. Some phones stop trying after their own
         * Wi-Fi search threshold while the display is off; relying on an Activity
         * Handler retry can then wait until the power/unlock button wakes the UI.
         */
        private const val ESP_WIFI_REQUEST_TIMEOUT_MS = 12_000
        private const val ESP_WIFI_RETRY_MS = 1_000L
        private const val ESP_WIFI_ON_LOST_REARM_MS = 250L
        private const val ESP_WIFI_WATCHDOG_MS = 3_000L
        private const val ESP_WIFI_STALE_REQUEST_REFRESH_MS = 6_000L

        /*
         * VISION_AUDIO_WIFI_LATENCY_RESILIENCE_PATCH_V1: tighter reconnect retry cadence.
         * The values above reduce the long "AP is back but Android waits" case
         * without changing the foreground-service ownership model.
         */

        /*
         * VISION_AUDIO_WIFI_RF_OFF_TOUCH_RESILIENCE_V2: tighter reconnect retry cadence.
         * The values above reduce the long "AP is back but Android waits" case.
         */

        /*
         * VISION_AUDIO_FAST_POWER_ON_LATENCY_SERVICE_V1:
         * Re-arm the app-owned VisionCam-AP request quickly after the ESP AP
         * disappears for deep sleep. This reduces perceived power-on time for
         * both touch-pad wake and physical-button wake without changing the
         * existing foreground-service ownership model.
         */

        /*
         * Keep the old action names for the ESP listener path so previously built
         * code paths still map to "listener start/stop". The AI processing path
         * uses separate actions below.
         */
        private const val ACTION_START_LISTENER =
            "com.example.visionaudio.ESP_LISTENER_KEEP_ALIVE_START"
        private const val ACTION_STOP_LISTENER =
            "com.example.visionaudio.ESP_LISTENER_KEEP_ALIVE_STOP"
        private const val ACTION_START_AI_PROCESSING =
            "com.example.visionaudio.AI_PROCESSING_KEEP_ALIVE_START"
        private const val ACTION_STOP_AI_PROCESSING =
            "com.example.visionaudio.AI_PROCESSING_KEEP_ALIVE_STOP"
        private const val ACTION_REFRESH_LISTENER_WIFI =
            "com.example.visionaudio.ESP_LISTENER_WIFI_REFRESH"

        fun start(context: Context) {
            startListener(context)
        }

        fun stop(context: Context) {
            stopListener(context)
        }

        fun startListener(context: Context) {
            sendAction(context, ACTION_START_LISTENER, preferForegroundStart = true)
        }

        fun stopListener(context: Context) {
            sendAction(context, ACTION_STOP_LISTENER, preferForegroundStart = false)
        }

        fun refreshListenerWifi(context: Context) {
            sendAction(context, ACTION_REFRESH_LISTENER_WIFI, preferForegroundStart = false)
        }

        fun startAiProcessing(context: Context) {
            sendAction(context, ACTION_START_AI_PROCESSING, preferForegroundStart = true)
        }

        fun stopAiProcessing(context: Context) {
            sendAction(context, ACTION_STOP_AI_PROCESSING, preferForegroundStart = false)
        }

        private fun sendAction(
            context: Context,
            action: String,
            preferForegroundStart: Boolean
        ) {
            val intent = Intent(context, EspListenerKeepAliveService::class.java).apply {
                this.action = action
            }

            if (preferForegroundStart && Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                try {
                    context.startForegroundService(intent)
                    return
                } catch (foregroundStartException: Exception) {
                    /*
                     * If the service is already running as a foreground service
                     * (for example, the ESP listener is active and the screen is
                     * locked), a normal startService command may still be accepted
                     * even when Android blocks starting a brand-new foreground
                     * service from the background.
                     */
                    try {
                        context.startService(intent)
                        return
                    } catch (_: Exception) {
                        throw foregroundStartException
                    }
                }
            }

            try {
                context.startService(intent)
            } catch (e: Exception) {
                /*
                 * For start actions, report the failure to the Activity.
                 *
                 * For stop/refresh actions, do not call stopService() as a fallback
                 * here: the same foreground service may still be needed for the
                 * other reason, e.g. ESP listener active while the AI request
                 * finishes. In normal use, the running foreground service accepts
                 * this startService command and updates its own state.
                 */
                if (preferForegroundStart) {
                    throw e
                }
            }
        }
    }

    private var listenerKeepAliveActive = false
    private var aiProcessingKeepAliveActive = false
    private var cpuWakeLock: PowerManager.WakeLock? = null
    private var wifiLock: WifiManager.WifiLock? = null

    private val mainHandler = Handler(Looper.getMainLooper())

    @Volatile
    private var espWifiNetwork: Network? = null

    private var espWifiCallback: ConnectivityManager.NetworkCallback? = null
    private var espWifiRequestStartedAtMs = 0L
    private var espWifiRetryRunnable: Runnable? = null
    private var espWifiWatchdogRunnable: Runnable? = null
    private var staleEspWifiSuggestionsPruned = false

    private val connectivityManager: ConnectivityManager
        get() = getSystemService(ConnectivityManager::class.java)

    private val appWifiManager: WifiManager
        get() = applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager

    override fun onCreate() {
        super.onCreate()
        createNotificationChannel()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_START_LISTENER -> listenerKeepAliveActive = true
            ACTION_STOP_LISTENER -> listenerKeepAliveActive = false
            ACTION_START_AI_PROCESSING -> aiProcessingKeepAliveActive = true
            ACTION_STOP_AI_PROCESSING -> aiProcessingKeepAliveActive = false
            ACTION_REFRESH_LISTENER_WIFI -> Unit

            /*
             * A null intent should not invent a keep-alive reason. The service is
             * intentionally not sticky because a restarted service would no longer
             * have the Activity's in-memory polling/request state.
             */
            null -> Unit

            else -> listenerKeepAliveActive = true
        }

        return if (shouldRemainActive()) {
            if (!tryStartForegroundKeepAlive(startId)) {
                return START_NOT_STICKY
            }
            acquireKeepAliveLocks()

            if (listenerKeepAliveActive) {
                /*
                 * Keep reconnect owned by the foreground service, not only by the
                 * Activity. This is what keeps searches/retries moving after the
                 * display is off and the ESP AP vanishes during deep sleep.
                 */
                suggestEspWifiNetworkOnce()
                requestEspWifiNetworkIfNeeded()
                scheduleEspWifiWatchdog()
            } else {
                releaseEspWifiNetworkRequest()
            }

            START_NOT_STICKY
        } else {
            releaseEspWifiNetworkRequest()
            releaseKeepAliveLocks()
            stopForegroundCompat()
            stopSelf(startId)
            START_NOT_STICKY
        }
    }

    override fun onDestroy() {
        releaseEspWifiNetworkRequest()
        releaseKeepAliveLocks()
        super.onDestroy()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    private fun shouldRemainActive(): Boolean {
        return listenerKeepAliveActive || aiProcessingKeepAliveActive
    }

    /*
     * USER_REPORTED_STABILITY_V3_SERVICE:
     * Android 12+ can accept a service command but still reject Service.startForeground()
     * when the app is backgrounded. Catch that denial inside the service so it
     * stops cleanly instead of crashing the process.
     */
    private fun tryStartForegroundKeepAlive(startId: Int): Boolean {
        return try {
            startForeground(NOTIFICATION_ID, buildNotification())
            true
        } catch (e: Exception) {
            e.printStackTrace()
            listenerKeepAliveActive = false
            aiProcessingKeepAliveActive = false
            releaseEspWifiNetworkRequest()
            releaseKeepAliveLocks()
            stopForegroundCompat()
            stopSelf(startId)
            false
        }
    }

    private fun acquireKeepAliveLocks() {
        val powerManager = getSystemService(PowerManager::class.java)
        val existingCpuWakeLock = cpuWakeLock

        if (existingCpuWakeLock?.isHeld != true) {
            cpuWakeLock =
                powerManager.newWakeLock(
                    PowerManager.PARTIAL_WAKE_LOCK,
                    "$packageName:VisionAudioKeepAliveCpu"
                ).apply {
                    setReferenceCounted(false)
                    acquire()
                }
        }

        val existingWifiLock = wifiLock

        if (existingWifiLock?.isHeld != true) {
            val wifiMode =
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                    WifiManager.WIFI_MODE_FULL_LOW_LATENCY
                } else {
                    @Suppress("DEPRECATION")
                    WifiManager.WIFI_MODE_FULL_HIGH_PERF
                }

            wifiLock =
                appWifiManager.createWifiLock(
                    wifiMode,
                    "$packageName:VisionAudioKeepAliveWifi"
                ).apply {
                    setReferenceCounted(false)
                    acquire()
                }
        }
    }

    private fun releaseKeepAliveLocks() {
        val currentWifiLock = wifiLock
        wifiLock = null

        try {
            if (currentWifiLock?.isHeld == true) {
                currentWifiLock.release()
            }
        } catch (_: Exception) {
        }

        val currentCpuWakeLock = cpuWakeLock
        cpuWakeLock = null

        try {
            if (currentCpuWakeLock?.isHeld == true) {
                currentCpuWakeLock.release()
            }
        } catch (_: Exception) {
        }
    }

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

    @SuppressLint("MissingPermission")
    private fun suggestEspWifiNetworkOnce() {
        /*
         * VISION_AUDIO_USER_REPORTED_STABILITY_PATCH_V2:
         * The foreground service owns the temporary NetworkSpecifier request.
         * Do not also keep persistent suggestions for the same SSID; remove stale
         * variants left by older builds so Android does not list several
         * "VisionCam-AP through Vision Audio Prototype" rows.
         */
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return
        }

        if (!hasEspWifiPermission()) {
            return
        }

        if (staleEspWifiSuggestionsPruned) {
            return
        }

        removeStaleEspWifiSuggestions(appWifiManager)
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

    @SuppressLint("MissingPermission")
    private fun requestEspWifiNetworkIfNeeded() {
        if (!listenerKeepAliveActive) {
            return
        }

        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return
        }

        if (espWifiCallback != null) {
            return
        }

        if (!hasEspWifiPermission()) {
            scheduleEspWifiRetry(ESP_WIFI_RETRY_MS, forceRearm = false)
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
                    espWifiRequestStartedAtMs = System.currentTimeMillis()
                    clearEspWifiRetry()
                }

                override fun onLost(network: Network) {
                    if (espWifiNetwork == network) {
                        espWifiNetwork = null
                    }

                    /*
                     * Do not wait for the Activity/UI to wake. A forced re-arm
                     * gives Android a fresh app-owned request after the ESP AP
                     * disappears for deep sleep.
                     */
                    if (listenerKeepAliveActive && espWifiCallback === this) {
                        scheduleEspWifiRetry(
                            delayMs = ESP_WIFI_ON_LOST_REARM_MS,
                            forceRearm = true
                        )
                    }
                }

                override fun onUnavailable() {
                    espWifiNetwork = null

                    try {
                        connectivityManager.unregisterNetworkCallback(this)
                    } catch (_: Exception) {
                    }

                    if (espWifiCallback === this) {
                        espWifiCallback = null
                        espWifiRequestStartedAtMs = 0L
                    }

                    if (listenerKeepAliveActive) {
                        scheduleEspWifiRetry(ESP_WIFI_RETRY_MS, forceRearm = false)
                    }
                }
            }

        espWifiCallback = callback
        espWifiRequestStartedAtMs = System.currentTimeMillis()

        try {
            connectivityManager.requestNetwork(
                request,
                callback,
                ESP_WIFI_REQUEST_TIMEOUT_MS
            )
        } catch (_: Exception) {
            if (espWifiCallback === callback) {
                espWifiCallback = null
                espWifiNetwork = null
                espWifiRequestStartedAtMs = 0L
            }

            if (listenerKeepAliveActive) {
                scheduleEspWifiRetry(ESP_WIFI_RETRY_MS, forceRearm = false)
            }
        }
    }

    private fun scheduleEspWifiRetry(delayMs: Long, forceRearm: Boolean) {
        if (!listenerKeepAliveActive) {
            return
        }

        espWifiRetryRunnable?.let { runnable ->
            mainHandler.removeCallbacks(runnable)
        }

        val runnable =
            Runnable {
                espWifiRetryRunnable = null

                if (!listenerKeepAliveActive) {
                    return@Runnable
                }

                if (forceRearm) {
                    unregisterEspWifiCallbackOnly()
                }

                requestEspWifiNetworkIfNeeded()
                scheduleEspWifiWatchdog()
            }

        espWifiRetryRunnable = runnable
        mainHandler.postDelayed(runnable, delayMs)
    }

    private fun clearEspWifiRetry() {
        val runnable = espWifiRetryRunnable ?: return
        espWifiRetryRunnable = null
        mainHandler.removeCallbacks(runnable)
    }

    private fun scheduleEspWifiWatchdog() {
        if (!listenerKeepAliveActive) {
            return
        }

        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return
        }

        if (espWifiWatchdogRunnable != null) {
            return
        }

        val runnable =
            Runnable {
                espWifiWatchdogRunnable = null

                if (!listenerKeepAliveActive) {
                    return@Runnable
                }

                val network = espWifiNetwork
                if (network != null && !networkStillLooksLikeWifi(network)) {
                    espWifiNetwork = null
                }

                if (!hasEspWifiPermission()) {
                    scheduleEspWifiRetry(ESP_WIFI_RETRY_MS, forceRearm = false)
                } else if (espWifiNetwork == null) {
                    val callback = espWifiCallback
                    val requestAgeMs =
                        if (espWifiRequestStartedAtMs > 0L) {
                            System.currentTimeMillis() - espWifiRequestStartedAtMs
                        } else {
                            Long.MAX_VALUE
                        }

                    when {
                        callback == null -> {
                            requestEspWifiNetworkIfNeeded()
                        }

                        requestAgeMs >= ESP_WIFI_STALE_REQUEST_REFRESH_MS -> {
                            /*
                             * OEM Wi-Fi stacks sometimes keep a stale request
                             * object after the AP has gone away but stop scanning
                             * until the screen wakes. Refresh it from the service.
                             */
                            unregisterEspWifiCallbackOnly()
                            requestEspWifiNetworkIfNeeded()
                        }
                    }
                }

                scheduleEspWifiWatchdog()
            }

        espWifiWatchdogRunnable = runnable
        mainHandler.postDelayed(runnable, ESP_WIFI_WATCHDOG_MS)
    }

    private fun clearEspWifiWatchdog() {
        val runnable = espWifiWatchdogRunnable ?: return
        espWifiWatchdogRunnable = null
        mainHandler.removeCallbacks(runnable)
    }

    private fun networkStillLooksLikeWifi(network: Network): Boolean {
        val caps = connectivityManager.getNetworkCapabilities(network) ?: return false
        return caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)
    }

    private fun releaseEspWifiNetworkRequest() {
        clearEspWifiRetry()
        clearEspWifiWatchdog()
        unregisterEspWifiCallbackOnly()
    }

    private fun unregisterEspWifiCallbackOnly() {
        val callback = espWifiCallback

        espWifiCallback = null
        espWifiNetwork = null
        espWifiRequestStartedAtMs = 0L

        if (callback != null) {
            try {
                connectivityManager.unregisterNetworkCallback(callback)
            } catch (_: Exception) {
            }
        }
    }

    private fun buildNotification(): Notification {
        val contentText =
            when {
                listenerKeepAliveActive && aiProcessingKeepAliveActive ->
                    "Processing an AI image request and keeping ESP Wi-Fi reconnect armed while the screen is locked."

                aiProcessingKeepAliveActive ->
                    "Processing an AI image request while the screen is locked."

                listenerKeepAliveActive ->
                    "Listening for the ESP camera button and keeping ESP Wi-Fi reconnect armed while the screen is locked."

                else ->
                    "Keeping Vision Audio awake while the screen is locked."
            }

        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setSmallIcon(R.mipmap.ic_launcher)
            .setContentTitle("Vision Audio keep-alive")
            .setContentText(contentText)
            .setStyle(NotificationCompat.BigTextStyle().bigText(contentText))
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setCategory(NotificationCompat.CATEGORY_SERVICE)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .build()
    }

    private fun createNotificationChannel() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) {
            return
        }

        val channel =
            NotificationChannel(
                CHANNEL_ID,
                "Vision Audio keep-alive",
                NotificationManager.IMPORTANCE_LOW
            ).apply {
                description =
                    "Keeps CPU awake and keeps ESP Wi-Fi reconnect armed while the ESP listener or AI image request is active."
                setShowBadge(false)
            }

        val notificationManager = getSystemService(NotificationManager::class.java)
        notificationManager.createNotificationChannel(channel)
    }

    private fun stopForegroundCompat() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N) {
            stopForeground(Service.STOP_FOREGROUND_REMOVE)
        } else {
            @Suppress("DEPRECATION")
            stopForeground(true)
        }
    }
}
