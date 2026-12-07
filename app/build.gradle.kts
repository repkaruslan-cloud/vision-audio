import java.util.Properties

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

val localProperties = Properties()
val localPropertiesFile = rootProject.file("local.properties")

if (localPropertiesFile.exists()) {
    localPropertiesFile.inputStream().use { input ->
        localProperties.load(input)
    }
}

fun String.asBuildConfigString(): String {
    return "\"" + this
        .replace("\\", "\\\\")
        .replace("\"", "\\\"") + "\""
}

fun configString(
    propertyName: String,
    envName: String,
    defaultValue: String = ""
): String {
    return localProperties.getProperty(propertyName)
        ?: System.getenv(envName)
        ?: defaultValue
}

fun configStringAny(
    propertyNames: List<String>,
    envNames: List<String>,
    defaultValue: String = ""
): String {
    for (propertyName in propertyNames) {
        val value = localProperties.getProperty(propertyName)
        if (value != null) {
            return value
        }
    }

    for (envName in envNames) {
        val value = System.getenv(envName)
        if (value != null) {
            return value
        }
    }

    return defaultValue
}

fun configIntLiteralAny(
    propertyNames: List<String>,
    envNames: List<String>,
    defaultValue: Int
): String {
    val rawValue = configStringAny(propertyNames, envNames, defaultValue.toString()).trim()
    return rawValue.toIntOrNull()?.toString() ?: defaultValue.toString()
}

fun configBooleanLiteralAny(
    propertyNames: List<String>,
    envNames: List<String>,
    defaultValue: Boolean
): String {
    val rawValue = configStringAny(propertyNames, envNames, defaultValue.toString())
        .trim()
        .lowercase()

    return when (rawValue) {
        "true", "1", "yes", "y", "on" -> "true"
        "false", "0", "no", "n", "off" -> "false"
        else -> defaultValue.toString()
    }
}

fun configIntLiteral(
    propertyName: String,
    envName: String,
    defaultValue: Int
): String {
    val rawValue = configString(propertyName, envName, defaultValue.toString()).trim()
    return rawValue.toIntOrNull()?.toString() ?: defaultValue.toString()
}

fun configBooleanLiteral(
    propertyName: String,
    envName: String,
    defaultValue: Boolean
): String {
    val rawValue = configString(propertyName, envName, defaultValue.toString())
        .trim()
        .lowercase()

    return when (rawValue) {
        "true", "1", "yes", "y", "on" -> "true"
        "false", "0", "no", "n", "off" -> "false"
        else -> defaultValue.toString()
    }
}

android {
    namespace = "com.example.visionaudio"
    compileSdk = 35

    defaultConfig {
        applicationId = "com.example.visionaudio"
        minSdk = 26
        targetSdk = 35
        versionCode = 1
        versionName = "1.0"

        /*
         * GEMINI_STUDIO_PROVIDER_PATCH_V1
         *
         * General AI provider/model settings.
         *
         * The old openai.* local.properties names are still accepted as legacy
         * defaults, but the app now treats model/temperature/tokens/context/etc.
         * as provider-neutral AI settings. Runtime edits in the app override these
         * build-time defaults on the phone.
         */
        val aiProvider = configString("ai.provider", "AI_PROVIDER", "openai")
        val aiProviderLower = aiProvider.trim().lowercase()
        val isClaudeProvider =
            aiProviderLower.contains("claude") || aiProviderLower.contains("anthropic")
        val aiDefaultModel =
            when {
                aiProviderLower.contains("gemini") -> "gemini-2.5-flash"
                isClaudeProvider -> "claude-3-5-sonnet-20241022"
                else -> "gpt-5.2"
            }

        val openAiApiKey = configString("openai.api.key", "OPENAI_API_KEY", "")
        val geminiApiKey = configStringAny(
            listOf(
                "gemini.api.key",
                "geministudio.api.key",
                "gemini.studio.api.key",
                "google.ai.api.key",
                "google.api.key",
                "googleai.api.key"
            ),
            listOf(
                "GEMINI_API_KEY",
                "GEMINISTUDIO_API_KEY",
                "GEMINI_STUDIO_API_KEY",
                "GOOGLE_AI_API_KEY",
                "GOOGLE_API_KEY",
                "GOOGLEAI_API_KEY"
            ),
            ""
        )

        val anthropicApiKey = configStringAny(
            listOf(
                "anthropic.api.key",
                "claude.api.key"
            ),
            listOf(
                "ANTHROPIC_API_KEY",
                "CLAUDE_API_KEY"
            ),
            ""
        )

        val claudeModel =
            if (isClaudeProvider) {
                configStringAny(
                    listOf("ai.model", "claude.model", "anthropic.model"),
                    listOf("AI_MODEL", "CLAUDE_MODEL", "ANTHROPIC_MODEL"),
                    "claude-3-5-sonnet-20241022"
                )
            } else {
                configStringAny(
                    listOf("claude.model", "anthropic.model"),
                    listOf("CLAUDE_MODEL", "ANTHROPIC_MODEL"),
                    "claude-3-5-sonnet-20241022"
                )
            }

        val aiModel =
            when {
                aiProviderLower.contains("gemini") -> {
                    configStringAny(
                        listOf("ai.model", "gemini.model", "geministudio.model", "gemini.studio.model", "openai.model", "claude.model", "anthropic.model"),
                        listOf("AI_MODEL", "GEMINI_MODEL", "GEMINISTUDIO_MODEL", "GEMINI_STUDIO_MODEL", "OPENAI_MODEL", "CLAUDE_MODEL", "ANTHROPIC_MODEL"),
                        aiDefaultModel
                    )
                }

                isClaudeProvider -> {
                    configStringAny(
                        listOf("ai.model", "claude.model", "anthropic.model", "openai.model", "gemini.model", "geministudio.model", "gemini.studio.model"),
                        listOf("AI_MODEL", "CLAUDE_MODEL", "ANTHROPIC_MODEL", "OPENAI_MODEL", "GEMINI_MODEL", "GEMINISTUDIO_MODEL", "GEMINI_STUDIO_MODEL"),
                        aiDefaultModel
                    )
                }

                else -> {
                    configStringAny(
                        listOf("ai.model", "openai.model", "gemini.model", "geministudio.model", "gemini.studio.model", "claude.model", "anthropic.model"),
                        listOf("AI_MODEL", "OPENAI_MODEL", "GEMINI_MODEL", "GEMINISTUDIO_MODEL", "GEMINI_STUDIO_MODEL", "CLAUDE_MODEL", "ANTHROPIC_MODEL"),
                        aiDefaultModel
                    )
                }
            }

        val aiTemperature = configStringAny(
            listOf("ai.temperature", "openai.temperature", "gemini.temperature", "claude.temperature", "anthropic.temperature"),
            listOf("AI_TEMPERATURE", "OPENAI_TEMPERATURE", "GEMINI_TEMPERATURE", "CLAUDE_TEMPERATURE", "ANTHROPIC_TEMPERATURE"),
            "0.2"
        )

        val aiMaxOutputTokens = configIntLiteralAny(
            listOf("ai.max.output.tokens", "openai.max.output.tokens", "openai.maxOutputTokens", "gemini.max.output.tokens", "claude.max.output.tokens", "anthropic.max.output.tokens", "claude.maxOutputTokens", "anthropic.maxOutputTokens"),
            listOf("AI_MAX_OUTPUT_TOKENS", "OPENAI_MAX_OUTPUT_TOKENS", "GEMINI_MAX_OUTPUT_TOKENS", "CLAUDE_MAX_OUTPUT_TOKENS", "ANTHROPIC_MAX_OUTPUT_TOKENS"),
            0
        )

        val aiMaxOutputTokensRetry = configIntLiteralAny(
            listOf("ai.max.output.tokens.retry", "openai.max.output.tokens.retry", "openai.maxOutputTokensRetry", "gemini.max.output.tokens.retry", "claude.max.output.tokens.retry", "anthropic.max.output.tokens.retry", "claude.maxOutputTokensRetry", "anthropic.maxOutputTokensRetry"),
            listOf("AI_MAX_OUTPUT_TOKENS_RETRY", "OPENAI_MAX_OUTPUT_TOKENS_RETRY", "GEMINI_MAX_OUTPUT_TOKENS_RETRY", "CLAUDE_MAX_OUTPUT_TOKENS_RETRY", "ANTHROPIC_MAX_OUTPUT_TOKENS_RETRY"),
            0
        )

        val aiContextMaxMessages = configIntLiteralAny(
            listOf("ai.context.max.messages", "openai.context.max.messages", "openai.contextMaxMessages", "gemini.context.max.messages", "claude.context.max.messages", "anthropic.context.max.messages"),
            listOf("AI_CONTEXT_MAX_MESSAGES", "OPENAI_CONTEXT_MAX_MESSAGES", "GEMINI_CONTEXT_MAX_MESSAGES", "CLAUDE_CONTEXT_MAX_MESSAGES", "ANTHROPIC_CONTEXT_MAX_MESSAGES"),
            6
        )

        val aiContextMaxChars = configIntLiteralAny(
            listOf("ai.context.max.chars", "openai.context.max.chars", "openai.contextMaxChars", "gemini.context.max.chars", "claude.context.max.chars", "anthropic.context.max.chars"),
            listOf("AI_CONTEXT_MAX_CHARS", "OPENAI_CONTEXT_MAX_CHARS", "GEMINI_CONTEXT_MAX_CHARS", "CLAUDE_CONTEXT_MAX_CHARS", "ANTHROPIC_CONTEXT_MAX_CHARS"),
            0
        )

        val aiAnswerMaxChars = configIntLiteralAny(
            listOf("ai.answer.max.chars", "openai.answer.max.chars", "openai.answerMaxChars", "gemini.answer.max.chars", "claude.answer.max.chars", "anthropic.answer.max.chars"),
            listOf("AI_ANSWER_MAX_CHARS", "OPENAI_ANSWER_MAX_CHARS", "GEMINI_ANSWER_MAX_CHARS", "CLAUDE_ANSWER_MAX_CHARS", "ANTHROPIC_ANSWER_MAX_CHARS"),
            0
        )

        val aiImageDetail = configStringAny(
            listOf("ai.image.detail", "openai.image.detail", "openai.imageDetail"),
            listOf("AI_IMAGE_DETAIL", "OPENAI_IMAGE_DETAIL"),
            "high"
        )

        val aiReasoningEffort = configStringAny(
            listOf("ai.reasoning.effort", "openai.reasoning.effort", "openai.reasoningEffort", "claude.reasoning.effort", "anthropic.reasoning.effort"),
            listOf("AI_REASONING_EFFORT", "OPENAI_REASONING_EFFORT", "CLAUDE_REASONING_EFFORT", "ANTHROPIC_REASONING_EFFORT"),
            "high"
        )

        val aiTextVerbosity = configStringAny(
            listOf("ai.text.verbosity", "openai.text.verbosity", "openai.textVerbosity", "claude.text.verbosity", "anthropic.text.verbosity"),
            listOf("AI_TEXT_VERBOSITY", "OPENAI_TEXT_VERBOSITY", "CLAUDE_TEXT_VERBOSITY", "ANTHROPIC_TEXT_VERBOSITY"),
            "high"
        )

        val aiPreviousResponseEnabled = configBooleanLiteralAny(
            listOf("ai.previous.response.enabled", "openai.previous.response.enabled", "openai.previousResponseEnabled"),
            listOf("AI_PREVIOUS_RESPONSE_ENABLED", "OPENAI_PREVIOUS_RESPONSE_ENABLED"),
            true
        )

        val aiRequestRetryCount = configIntLiteralAny(
            listOf("ai.request.retry.count", "openai.request.retry.count", "openai.requestRetryCount", "gemini.request.retry.count", "claude.request.retry.count", "anthropic.request.retry.count"),
            listOf("AI_REQUEST_RETRY_COUNT", "OPENAI_REQUEST_RETRY_COUNT", "GEMINI_REQUEST_RETRY_COUNT", "CLAUDE_REQUEST_RETRY_COUNT", "ANTHROPIC_REQUEST_RETRY_COUNT"),
            6
        )

        val aiIgnoreUnsupportedSettings = configBooleanLiteralAny(
            listOf("ai.ignore.unsupported.settings", "openai.ignore.unsupported.settings", "openai.ignoreUnsupportedSettings", "claude.ignore.unsupported.settings", "anthropic.ignore.unsupported.settings"),
            listOf("AI_IGNORE_UNSUPPORTED_SETTINGS", "OPENAI_IGNORE_UNSUPPORTED_SETTINGS", "CLAUDE_IGNORE_UNSUPPORTED_SETTINGS", "ANTHROPIC_IGNORE_UNSUPPORTED_SETTINGS"),
            true
        )

        buildConfigField("String", "AI_PROVIDER", aiProvider.asBuildConfigString())
        buildConfigField("String", "AI_MODEL", aiModel.asBuildConfigString())
        buildConfigField("String", "OPENAI_API_KEY", openAiApiKey.asBuildConfigString())
        buildConfigField("String", "GEMINI_API_KEY", geminiApiKey.asBuildConfigString())
        buildConfigField("String", "ANTHROPIC_API_KEY", anthropicApiKey.asBuildConfigString())
        buildConfigField("String", "CLAUDE_API_KEY", anthropicApiKey.asBuildConfigString())
        buildConfigField("String", "CLAUDE_MODEL", claudeModel.asBuildConfigString())
        buildConfigField("String", "ANTHROPIC_MODEL", claudeModel.asBuildConfigString())

        buildConfigField("String", "AI_TEMPERATURE", aiTemperature.asBuildConfigString())
        buildConfigField("int", "AI_MAX_OUTPUT_TOKENS", aiMaxOutputTokens)
        buildConfigField("int", "AI_MAX_OUTPUT_TOKENS_RETRY", aiMaxOutputTokensRetry)
        buildConfigField("int", "AI_CONTEXT_MAX_MESSAGES", aiContextMaxMessages)
        buildConfigField("int", "AI_CONTEXT_MAX_CHARS", aiContextMaxChars)
        buildConfigField("int", "AI_ANSWER_MAX_CHARS", aiAnswerMaxChars)
        buildConfigField("String", "AI_IMAGE_DETAIL", aiImageDetail.asBuildConfigString())
        buildConfigField("String", "AI_REASONING_EFFORT", aiReasoningEffort.asBuildConfigString())
        buildConfigField("String", "AI_TEXT_VERBOSITY", aiTextVerbosity.asBuildConfigString())
        buildConfigField("boolean", "AI_PREVIOUS_RESPONSE_ENABLED", aiPreviousResponseEnabled)
        buildConfigField("int", "AI_REQUEST_RETRY_COUNT", aiRequestRetryCount)
        buildConfigField("boolean", "AI_IGNORE_UNSUPPORTED_SETTINGS", aiIgnoreUnsupportedSettings)

        /*
         * Legacy BuildConfig aliases. MainActivity now uses AI_* for general
         * provider-neutral settings, but keeping OPENAI_* avoids breaking any
         * local experimental code that still references the old names.
         */
        buildConfigField("String", "OPENAI_MODEL", aiModel.asBuildConfigString())
        buildConfigField("String", "OPENAI_TEMPERATURE", aiTemperature.asBuildConfigString())
        buildConfigField("int", "OPENAI_MAX_OUTPUT_TOKENS", aiMaxOutputTokens)
        buildConfigField("int", "OPENAI_MAX_OUTPUT_TOKENS_RETRY", aiMaxOutputTokensRetry)
        buildConfigField("int", "OPENAI_CONTEXT_MAX_MESSAGES", aiContextMaxMessages)
        buildConfigField("int", "OPENAI_CONTEXT_MAX_CHARS", aiContextMaxChars)
        buildConfigField("int", "OPENAI_ANSWER_MAX_CHARS", aiAnswerMaxChars)
        buildConfigField("String", "OPENAI_IMAGE_DETAIL", aiImageDetail.asBuildConfigString())
        buildConfigField("String", "OPENAI_REASONING_EFFORT", aiReasoningEffort.asBuildConfigString())
        buildConfigField("String", "OPENAI_TEXT_VERBOSITY", aiTextVerbosity.asBuildConfigString())
        buildConfigField("boolean", "OPENAI_PREVIOUS_RESPONSE_ENABLED", aiPreviousResponseEnabled)
        buildConfigField("int", "OPENAI_REQUEST_RETRY_COUNT", aiRequestRetryCount)
        buildConfigField("boolean", "OPENAI_IGNORE_UNSUPPORTED_SETTINGS", aiIgnoreUnsupportedSettings)


        /*
         * GEMINI_STUDIO_MOBILE_FIX_PATCH_V2
         * Gemini Studio mobile-data fix:
         * - accepts gemini.studio.* aliases
         * - MainActivity sends x-goog-api-key and lower-camel inlineData/mimeType
         * - provider/model UI auto-switch prevents gpt-* model on Gemini endpoint
         */

        /*
         * Android image handling.
         *
         * The firmware owns captured frame size and JPEG quality. The Android app
         * sends the captured JPEG bytes to the selected AI provider unchanged; this value only limits
         * bitmap decoding for the on-screen preview to avoid using too much memory.
         */
        buildConfigField(
            "int",
            "IMAGE_DISPLAY_MAX_DIMENSION",
            configIntLiteral("image.display.max.dimension", "IMAGE_DISPLAY_MAX_DIMENSION", 1600)
        )

    
        /*
         * GeminiStudio/general AI BuildConfig compatibility aliases.
         * Added by patch_gemini_model_alias_fix.py.
         *
         * These aliases keep settings provider-general first: ai.* values win.
         * Provider-specific names such as openai.* and gemini.* are accepted as
         * legacy/provider-specific fallbacks. Unsupported provider settings are
         * still ignored by MainActivity at request-building time.
         */
        run {
            fun aiCompatPropertyAny(
                propertyNames: List<String>,
                envNames: List<String>,
                defaultValue: String = ""
            ): String {
                for (propertyName in propertyNames) {
                    val value = localProperties.getProperty(propertyName)
                    if (value != null) {
                        return value
                    }
                }

                for (envName in envNames) {
                    val value = System.getenv(envName)
                    if (value != null) {
                        return value
                    }
                }

                return defaultValue
            }

            fun aiCompatIntLiteralAny(
                propertyNames: List<String>,
                envNames: List<String>,
                defaultValue: Int
            ): String {
                val rawValue = aiCompatPropertyAny(propertyNames, envNames, defaultValue.toString()).trim()
                return rawValue.toIntOrNull()?.toString() ?: defaultValue.toString()
            }

            fun aiCompatBooleanLiteralAny(
                propertyNames: List<String>,
                envNames: List<String>,
                defaultValue: Boolean
            ): String {
                val rawValue = aiCompatPropertyAny(propertyNames, envNames, defaultValue.toString())
                    .trim()
                    .lowercase()

                return when (rawValue) {
                    "true", "1", "yes", "y", "on" -> "true"
                    "false", "0", "no", "n", "off" -> "false"
                    else -> defaultValue.toString()
                }
            }

            fun aiCompatBuildConfigString(value: String): String {
                return "\"" + value
                    .replace("\\", "\\\\")
                    .replace("\"", "\\\"") + "\""
            }

            val aiCompatProvider = aiCompatPropertyAny(
                listOf("ai.provider"),
                listOf("AI_PROVIDER"),
                "openai"
            )

            val aiCompatProviderLower = aiCompatProvider.trim().lowercase()
            val aiCompatDefaultModel =
                if (aiCompatProviderLower.contains("gemini")) {
                    "gemini-2.5-flash"
                } else {
                    "gpt-5.2"
                }

            val aiCompatModelPropertyNames =
                if (aiCompatProviderLower.contains("gemini")) {
                    listOf("ai.model", "gemini.model", "geministudio.model", "gemini.studio.model", "openai.model")
                } else {
                    listOf("ai.model", "openai.model", "gemini.model", "geministudio.model", "gemini.studio.model")
                }

            val aiCompatModelEnvNames =
                if (aiCompatProviderLower.contains("gemini")) {
                    listOf("AI_MODEL", "GEMINI_MODEL", "GEMINISTUDIO_MODEL", "GEMINI_STUDIO_MODEL", "OPENAI_MODEL")
                } else {
                    listOf("AI_MODEL", "OPENAI_MODEL", "GEMINI_MODEL", "GEMINISTUDIO_MODEL", "GEMINI_STUDIO_MODEL")
                }

            val aiCompatModel = aiCompatPropertyAny(
                aiCompatModelPropertyNames,
                aiCompatModelEnvNames,
                aiCompatDefaultModel
            )

            val aiCompatOpenAiModel = aiCompatPropertyAny(
                listOf("ai.model", "openai.model"),
                listOf("AI_MODEL", "OPENAI_MODEL"),
                "gpt-5.2"
            )

            val aiCompatGeminiModel =
                if (aiCompatProviderLower.contains("gemini")) {
                    aiCompatPropertyAny(
                        listOf("ai.model", "gemini.model", "geministudio.model", "gemini.studio.model"),
                        listOf("AI_MODEL", "GEMINI_MODEL", "GEMINISTUDIO_MODEL", "GEMINI_STUDIO_MODEL"),
                        "gemini-2.5-flash"
                    )
                } else {
                    aiCompatPropertyAny(
                        listOf("gemini.model", "geministudio.model", "gemini.studio.model"),
                        listOf("GEMINI_MODEL", "GEMINISTUDIO_MODEL", "GEMINI_STUDIO_MODEL"),
                        "gemini-2.5-flash"
                    )
                }

            val aiCompatOpenAiApiKey = aiCompatPropertyAny(
                listOf("openai.api.key"),
                listOf("OPENAI_API_KEY"),
                ""
            )

            val aiCompatGeminiApiKey = aiCompatPropertyAny(
                listOf(
                    "gemini.api.key",
                    "geministudio.api.key",
                    "gemini.studio.api.key",
                    "google.ai.api.key",
                    "googleai.api.key"
                ),
                listOf(
                    "GEMINI_API_KEY",
                    "GEMINISTUDIO_API_KEY",
                    "GEMINI_STUDIO_API_KEY",
                    "GOOGLE_AI_API_KEY",
                    "GOOGLEAI_API_KEY"
                ),
                ""
            )

            val aiCompatTemperature = aiCompatPropertyAny(
                listOf("ai.temperature", "openai.temperature", "gemini.temperature", "geministudio.temperature", "gemini.studio.temperature"),
                listOf("AI_TEMPERATURE", "OPENAI_TEMPERATURE", "GEMINI_TEMPERATURE", "GEMINISTUDIO_TEMPERATURE", "GEMINI_STUDIO_TEMPERATURE"),
                "0.2"
            )

            val aiCompatMaxOutputTokens = aiCompatIntLiteralAny(
                listOf("ai.max.output.tokens", "openai.max.output.tokens", "openai.maxOutputTokens", "gemini.max.output.tokens", "gemini.maxOutputTokens"),
                listOf("AI_MAX_OUTPUT_TOKENS", "OPENAI_MAX_OUTPUT_TOKENS", "GEMINI_MAX_OUTPUT_TOKENS"),
                0
            )

            val aiCompatMaxOutputTokensRetry = aiCompatIntLiteralAny(
                listOf("ai.max.output.tokens.retry", "openai.max.output.tokens.retry", "openai.maxOutputTokensRetry", "gemini.max.output.tokens.retry", "gemini.maxOutputTokensRetry"),
                listOf("AI_MAX_OUTPUT_TOKENS_RETRY", "OPENAI_MAX_OUTPUT_TOKENS_RETRY", "GEMINI_MAX_OUTPUT_TOKENS_RETRY"),
                0
            )

            val aiCompatContextMaxMessages = aiCompatIntLiteralAny(
                listOf("ai.context.max.messages", "openai.context.max.messages", "openai.contextMaxMessages", "gemini.context.max.messages"),
                listOf("AI_CONTEXT_MAX_MESSAGES", "OPENAI_CONTEXT_MAX_MESSAGES", "GEMINI_CONTEXT_MAX_MESSAGES"),
                6
            )

            val aiCompatContextMaxChars = aiCompatIntLiteralAny(
                listOf("ai.context.max.chars", "openai.context.max.chars", "openai.contextMaxChars", "gemini.context.max.chars"),
                listOf("AI_CONTEXT_MAX_CHARS", "OPENAI_CONTEXT_MAX_CHARS", "GEMINI_CONTEXT_MAX_CHARS"),
                0
            )

            val aiCompatAnswerMaxChars = aiCompatIntLiteralAny(
                listOf("ai.answer.max.chars", "openai.answer.max.chars", "openai.answerMaxChars", "gemini.answer.max.chars"),
                listOf("AI_ANSWER_MAX_CHARS", "OPENAI_ANSWER_MAX_CHARS", "GEMINI_ANSWER_MAX_CHARS"),
                0
            )

            val aiCompatImageDetail = aiCompatPropertyAny(
                listOf("ai.image.detail", "openai.image.detail", "openai.imageDetail"),
                listOf("AI_IMAGE_DETAIL", "OPENAI_IMAGE_DETAIL"),
                "high"
            )

            val aiCompatReasoningEffort = aiCompatPropertyAny(
                listOf("ai.reasoning.effort", "openai.reasoning.effort", "openai.reasoningEffort"),
                listOf("AI_REASONING_EFFORT", "OPENAI_REASONING_EFFORT"),
                "high"
            )

            val aiCompatTextVerbosity = aiCompatPropertyAny(
                listOf("ai.text.verbosity", "openai.text.verbosity", "openai.textVerbosity"),
                listOf("AI_TEXT_VERBOSITY", "OPENAI_TEXT_VERBOSITY"),
                "high"
            )

            val aiCompatPreviousResponseEnabled = aiCompatBooleanLiteralAny(
                listOf("ai.previous.response.enabled", "openai.previous.response.enabled", "openai.previousResponseEnabled"),
                listOf("AI_PREVIOUS_RESPONSE_ENABLED", "OPENAI_PREVIOUS_RESPONSE_ENABLED"),
                true
            )

            val aiCompatRequestRetryCount = aiCompatIntLiteralAny(
                listOf("ai.request.retry.count", "openai.request.retry.count", "openai.requestRetryCount", "gemini.request.retry.count"),
                listOf("AI_REQUEST_RETRY_COUNT", "OPENAI_REQUEST_RETRY_COUNT", "GEMINI_REQUEST_RETRY_COUNT"),
                6
            )

            val aiCompatIgnoreUnsupportedSettings = aiCompatBooleanLiteralAny(
                listOf("ai.ignore.unsupported.settings", "openai.ignore.unsupported.settings", "openai.ignoreUnsupportedSettings"),
                listOf("AI_IGNORE_UNSUPPORTED_SETTINGS", "OPENAI_IGNORE_UNSUPPORTED_SETTINGS"),
                true
            )
            buildConfigField("String", "GEMINI_MODEL", aiCompatBuildConfigString(aiCompatGeminiModel))
            buildConfigField("String", "GEMINISTUDIO_MODEL", aiCompatBuildConfigString(aiCompatGeminiModel))
            buildConfigField("String", "GEMINI_STUDIO_MODEL", aiCompatBuildConfigString(aiCompatGeminiModel))
            buildConfigField("String", "GEMINISTUDIO_API_KEY", aiCompatBuildConfigString(aiCompatGeminiApiKey))
            buildConfigField("String", "GEMINI_STUDIO_API_KEY", aiCompatBuildConfigString(aiCompatGeminiApiKey))
            buildConfigField("String", "GOOGLE_AI_API_KEY", aiCompatBuildConfigString(aiCompatGeminiApiKey))
            buildConfigField("String", "GEMINI_TEMPERATURE", aiCompatBuildConfigString(aiCompatTemperature))
            buildConfigField("int", "GEMINI_MAX_OUTPUT_TOKENS", aiCompatMaxOutputTokens)
            buildConfigField("int", "GEMINI_MAX_OUTPUT_TOKENS_RETRY", aiCompatMaxOutputTokensRetry)
            buildConfigField("int", "GEMINI_CONTEXT_MAX_MESSAGES", aiCompatContextMaxMessages)
            buildConfigField("int", "GEMINI_CONTEXT_MAX_CHARS", aiCompatContextMaxChars)
            buildConfigField("int", "GEMINI_ANSWER_MAX_CHARS", aiCompatAnswerMaxChars)
            buildConfigField("String", "GEMINI_IMAGE_DETAIL", aiCompatBuildConfigString(aiCompatImageDetail))
            buildConfigField("String", "GEMINI_REASONING_EFFORT", aiCompatBuildConfigString(aiCompatReasoningEffort))
            buildConfigField("String", "GEMINI_TEXT_VERBOSITY", aiCompatBuildConfigString(aiCompatTextVerbosity))
            buildConfigField("boolean", "GEMINI_PREVIOUS_RESPONSE_ENABLED", aiCompatPreviousResponseEnabled)
            buildConfigField("int", "GEMINI_REQUEST_RETRY_COUNT", aiCompatRequestRetryCount)
            buildConfigField("boolean", "GEMINI_IGNORE_UNSUPPORTED_SETTINGS", aiCompatIgnoreUnsupportedSettings)
            buildConfigField("String", "GEMINISTUDIO_TEMPERATURE", aiCompatBuildConfigString(aiCompatTemperature))
            buildConfigField("int", "GEMINISTUDIO_MAX_OUTPUT_TOKENS", aiCompatMaxOutputTokens)
            buildConfigField("int", "GEMINISTUDIO_MAX_OUTPUT_TOKENS_RETRY", aiCompatMaxOutputTokensRetry)
            buildConfigField("int", "GEMINISTUDIO_CONTEXT_MAX_MESSAGES", aiCompatContextMaxMessages)
            buildConfigField("int", "GEMINISTUDIO_CONTEXT_MAX_CHARS", aiCompatContextMaxChars)
            buildConfigField("int", "GEMINISTUDIO_ANSWER_MAX_CHARS", aiCompatAnswerMaxChars)
            buildConfigField("String", "GEMINISTUDIO_IMAGE_DETAIL", aiCompatBuildConfigString(aiCompatImageDetail))
            buildConfigField("String", "GEMINISTUDIO_REASONING_EFFORT", aiCompatBuildConfigString(aiCompatReasoningEffort))
            buildConfigField("String", "GEMINISTUDIO_TEXT_VERBOSITY", aiCompatBuildConfigString(aiCompatTextVerbosity))
            buildConfigField("boolean", "GEMINISTUDIO_PREVIOUS_RESPONSE_ENABLED", aiCompatPreviousResponseEnabled)
            buildConfigField("int", "GEMINISTUDIO_REQUEST_RETRY_COUNT", aiCompatRequestRetryCount)
            buildConfigField("boolean", "GEMINISTUDIO_IGNORE_UNSUPPORTED_SETTINGS", aiCompatIgnoreUnsupportedSettings)
            buildConfigField("String", "GEMINI_STUDIO_TEMPERATURE", aiCompatBuildConfigString(aiCompatTemperature))
            buildConfigField("int", "GEMINI_STUDIO_MAX_OUTPUT_TOKENS", aiCompatMaxOutputTokens)
            buildConfigField("int", "GEMINI_STUDIO_MAX_OUTPUT_TOKENS_RETRY", aiCompatMaxOutputTokensRetry)
            buildConfigField("int", "GEMINI_STUDIO_CONTEXT_MAX_MESSAGES", aiCompatContextMaxMessages)
            buildConfigField("int", "GEMINI_STUDIO_CONTEXT_MAX_CHARS", aiCompatContextMaxChars)
            buildConfigField("int", "GEMINI_STUDIO_ANSWER_MAX_CHARS", aiCompatAnswerMaxChars)
            buildConfigField("String", "GEMINI_STUDIO_IMAGE_DETAIL", aiCompatBuildConfigString(aiCompatImageDetail))
            buildConfigField("String", "GEMINI_STUDIO_REASONING_EFFORT", aiCompatBuildConfigString(aiCompatReasoningEffort))
            buildConfigField("String", "GEMINI_STUDIO_TEXT_VERBOSITY", aiCompatBuildConfigString(aiCompatTextVerbosity))
            buildConfigField("boolean", "GEMINI_STUDIO_PREVIOUS_RESPONSE_ENABLED", aiCompatPreviousResponseEnabled)
            buildConfigField("int", "GEMINI_STUDIO_REQUEST_RETRY_COUNT", aiCompatRequestRetryCount)
            buildConfigField("boolean", "GEMINI_STUDIO_IGNORE_UNSUPPORTED_SETTINGS", aiCompatIgnoreUnsupportedSettings)
        }
}

    buildFeatures {
        buildConfig = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }
}

dependencies {
    implementation("androidx.core:core-ktx:1.13.1")
    implementation("androidx.activity:activity-ktx:1.9.3")
    implementation("androidx.exifinterface:exifinterface:1.3.7")

    implementation("com.squareup.okhttp3:okhttp:4.12.0")
}