package com.example.visionaudio

import java.util.Locale

/*
 * Context-aware TTS math normalizer v3.
 *
 * This file is intentionally Android-free so MainActivity can use it as a
 * small, testable text preprocessor before calling Android TextToSpeech.
 *
 * It changes only spoken text. It does not change the visible AI answer,
 * OpenAI prompts, saved conversation context, or API JSON.
 */
object ContextAwareTtsNormalizer {
    fun prepare(rawText: String): String {
        if (rawText.isBlank()) {
            return rawText
        }

        var textForSpeech = rawText
            .replace('\u00A0', ' ')
            .replace('\u2044', '/')
            .replace('\u2215', '/')
            .replace('\u2212', '-')

        /*
         * Protect normal prose contexts before the math pass:
         *   6/24/2026 stays a date, m/s stays "meters per second",
         *   and URLs/paths stay unchanged.
         */
        textForSpeech = expandUnicodeFractionsForTts(textForSpeech)
        textForSpeech = expandDatesForTts(textForSpeech)
        textForSpeech = expandCommonPerUnitsForTts(textForSpeech)

        /*
         * Math-aware layer. This handles LaTeX/math returned by the model:
         *   \(h(-1)\)
         *   \(f(m)=2000-150m\)
         *   \(f(x)=\frac{1}{2}x+3\)
         *   \(-2 \le x \le 8\)
         */
        textForSpeech = expandLatexAndMathForTts(textForSpeech)

        /*
         * Keep the older useful normalizations for non-LaTeX plain text.
         */
        textForSpeech = expandNumericSlashesForTts(textForSpeech)
        textForSpeech = expandSimpleMathSymbolsForTts(textForSpeech)

        return cleanGeneralTtsWhitespace(textForSpeech)
    }

    private fun expandLatexAndMathForTts(text: String): String {
        var updated = replaceDelimitedMathForTts(text)
        updated = expandStandaloneMathLinesForTts(updated)
        updated = expandRemainingLatexCommandsForTts(updated)

        return cleanGeneralTtsWhitespace(updated)
    }

    private fun replaceDelimitedMathForTts(text: String): String {
        var updated = text

        /*
         * \\+ means one or more literal backslash characters.
         * This matches both \(x\) and \\(x\\), because model/JSON escaping
         * sometimes leaves one backslash and sometimes leaves two.
         */
        val delimitedMathRegexes = listOf(
            Regex("""\\+\((.*?)\\+\)""", RegexOption.DOT_MATCHES_ALL),
            Regex("""\\+\[(.*?)\\+\]""", RegexOption.DOT_MATCHES_ALL),
            Regex("""\$\$(.*?)\$\$""", RegexOption.DOT_MATCHES_ALL)
        )

        delimitedMathRegexes.forEach { regex ->
            updated = regex.replace(updated) { match ->
                " ${mathExpressionToSpeechForTts(match.groupValues[1])} "
            }
        }

        /*
         * Single-dollar math is ambiguous with money. Only convert if the
         * contents look like math. "$5" stays money, "$x+3$" becomes math.
         */
        val inlineDollarMathRegex = Regex("""(?<!\\)\$([^$\n]{1,260})(?<!\\)\$""")

        updated = inlineDollarMathRegex.replace(updated) { match ->
            val inner = match.groupValues[1].trim()

            if (isLikelyMathExpressionForTts(inner)) {
                " ${mathExpressionToSpeechForTts(inner)} "
            } else {
                match.value
            }
        }

        return updated
    }

    private fun expandStandaloneMathLinesForTts(text: String): String {
        return text.lines().joinToString("\n") { line ->
            val trimmedLine = line.trim()

            if (trimmedLine.isNotEmpty() && isLikelyStandaloneMathForTts(trimmedLine)) {
                val leadingWhitespace = line.takeWhile { it.isWhitespace() }
                val trailingWhitespace = line.takeLastWhile { it.isWhitespace() }

                leadingWhitespace +
                        mathExpressionToSpeechForTts(trimmedLine) +
                        trailingWhitespace
            } else {
                line
            }
        }
    }

    private fun expandRemainingLatexCommandsForTts(text: String): String {
        if (!containsLatexMathSyntaxForTts(text)) {
            return text
        }

        /*
         * Fallback for answers like:
         *   f(x)=\frac{1}{2}x+3
         * even if the AI did not wrap them in \( ... \).
         */
        return text.lines().joinToString("\n") { line ->
            if (containsLatexMathSyntaxForTts(line) && !hasTooManyPlainWordsForTts(line)) {
                mathExpressionToSpeechForTts(line)
            } else {
                val withExpandedLatexFractions = expandLatexFractionsAndRootsForTts(line)
                replaceLatexCommandsOnlyForTts(withExpandedLatexFractions)
            }
        }
    }

    private fun isLikelyStandaloneMathForTts(candidate: String): Boolean {
        val expression = unwrapMathDelimitersForTts(candidate)
            .trim()
            .trimEnd('.', ',', ';', ':')

        if (expression.isBlank() || expression.length > 280) {
            return false
        }

        if (containsLatexMathSyntaxForTts(expression)) {
            return true
        }

        if (Regex("""^[A-Za-z]\s*\([^\)\n]{1,120}\)\s*$""").matches(expression)) {
            return true
        }

        if (Regex("""^[A-Za-z]\s*\([^\)\n]{1,120}\)\s*=""").containsMatchIn(expression)) {
            return true
        }

        val hasComparisonOperator =
            Regex("""(?:<=|>=|=|<|>|≤|≥|≠|≈)""").containsMatchIn(expression)
        val hasOperator = Regex("""[=<>≤≥≠≈+\-*/^]""").containsMatchIn(expression)
        val looksOnlyFormulaLike =
            Regex("""^[\sA-Za-z0-9().,\-+*/^_=<>≤≥≠≈{}\[\]\\]+$""").matches(expression)
        val hasDigit = Regex("""\d""").containsMatchIn(expression)
        val hasSingleLetterVariable = Regex("""(?<![A-Za-z])[A-Za-z](?![A-Za-z])""")
            .containsMatchIn(expression)
        val hasKnownMathFunction = Regex(
            """\b(?:sin|cos|tan|sec|csc|cot|log|ln|sqrt|min|max|lim|mod)\b""",
            RegexOption.IGNORE_CASE
        ).containsMatchIn(expression)

        /*
         * Avoid treating status/prose like "data=found" as algebra.  Require a
         * digit, a single-letter variable, or a known math function.
         */
        val hasMathOperand = hasDigit || hasSingleLetterVariable || hasKnownMathFunction

        if (hasComparisonOperator &&
            hasMathOperand &&
            !hasTooManyPlainWordsForTts(expression)
        ) {
            return true
        }

        return looksOnlyFormulaLike &&
                hasOperator &&
                hasMathOperand &&
                !hasTooManyPlainWordsForTts(expression)
    }

    private fun isLikelyMathExpressionForTts(candidate: String): Boolean {
        val expression = unwrapMathDelimitersForTts(candidate).trim()

        if (expression.isBlank()) {
            return false
        }

        if (containsLatexMathSyntaxForTts(expression)) {
            return true
        }

        if (Regex("""[≤≥≠≈√∑∫]""").containsMatchIn(expression)) {
            return true
        }

        val hasOperator = Regex("""(?:<=|>=|=|<|>|[+\-*/^])""").containsMatchIn(expression)
        val hasDigit = Regex("""\d""").containsMatchIn(expression)
        val hasSingleLetterVariable = Regex("""(?<![A-Za-z])[A-Za-z](?![A-Za-z])""")
            .containsMatchIn(expression)
        val hasKnownMathFunction = Regex(
            """\b(?:sin|cos|tan|sec|csc|cot|log|ln|sqrt|min|max|lim|mod)\b""",
            RegexOption.IGNORE_CASE
        ).containsMatchIn(expression)

        if (hasOperator &&
            (hasDigit || hasSingleLetterVariable || hasKnownMathFunction) &&
            !hasTooManyPlainWordsForTts(expression)
        ) {
            return true
        }

        return Regex("""^[A-Za-z]\s*\([^\)\n]{1,120}\)\s*$""").matches(expression)
    }

    private fun hasTooManyPlainWordsForTts(text: String): Boolean {
        val mathWords = setOf(
            "sin", "cos", "tan", "sec", "csc", "cot",
            "log", "ln", "sqrt", "frac", "dfrac", "tfrac", "over",
            "min", "max", "lim", "mod", "where", "for", "and", "or"
        )

        var plainWordCount = 0

        Regex("""\b[A-Za-z]{2,}\b""").findAll(text).forEach { match ->
            val word = match.value.lowercase(Locale.US)

            if (!mathWords.contains(word)) {
                plainWordCount += 1
            }

            if (plainWordCount >= 4) {
                return true
            }
        }

        return false
    }

    private fun containsLatexMathSyntaxForTts(text: String): Boolean {
        if (Regex("""\\+[\(\)\[\]]""").containsMatchIn(text)) {
            return true
        }

        return Regex(
            """\\+(?:frac|dfrac|tfrac|sqrt|le|leq|lt|ge|geq|gt|ne|neq|approx|sim|times|cdot|div|pm|mp|infty|left|right|alpha|beta|gamma|delta|theta|lambda|mu|pi|rho|sigma|omega|Delta|Sigma|Omega|sum|int|lim|sin|cos|tan|log|ln|to|rightarrow|leftarrow)\b"""
        ).containsMatchIn(text)
    }

    private fun unwrapMathDelimitersForTts(candidate: String): String {
        var expression = candidate.trim()
        var changed: Boolean

        do {
            changed = false

            val inlineParentheses =
                Regex("""^\\+\((.*?)\\+\)$""", RegexOption.DOT_MATCHES_ALL).matchEntire(expression)

            if (inlineParentheses != null) {
                expression = inlineParentheses.groupValues[1].trim()
                changed = true
                continue
            }

            val displayBrackets =
                Regex("""^\\+\[(.*?)\\+\]$""", RegexOption.DOT_MATCHES_ALL).matchEntire(expression)

            if (displayBrackets != null) {
                expression = displayBrackets.groupValues[1].trim()
                changed = true
                continue
            }

            when {
                expression.startsWith("$$") && expression.endsWith("$$") && expression.length >= 4 -> {
                    expression = expression.substring(2, expression.length - 2).trim()
                    changed = true
                }

                expression.startsWith("$") && expression.endsWith("$") && expression.length >= 2 -> {
                    expression = expression.substring(1, expression.length - 1).trim()
                    changed = true
                }
            }
        } while (changed)

        return expression
    }

    private fun mathExpressionToSpeechForTts(expression: String): String {
        var updated = unwrapMathDelimitersForTts(expression)
            .replace('\u00A0', ' ')
            .replace('\u2044', '/')
            .replace('\u2215', '/')
            .replace('\u2212', '-')

        updated = expandLatexFractionsAndRootsForTts(updated)
        updated = replaceLatexCommandsOnlyForTts(updated)
        updated = expandPowersForTts(updated)
        updated = expandSubscriptsForTts(updated)
        updated = expandMathFunctionCallsForTts(updated)
        updated = expandImplicitMathSpacingForTts(updated)
        updated = replaceUnicodeMathSymbolsForTts(updated)
        updated = expandMathOperatorsForTts(updated)
        updated = replaceRemainingMathGroupingForTts(updated)

        return cleanMathSpeechWhitespaceForTts(updated)
    }

    private fun expandLatexFractionsAndRootsForTts(text: String): String {
        var updated = text

        val fractionRegex = Regex("""\\+(?:dfrac|tfrac|frac)\s*\{([^{}]+)\}\s*\{([^{}]+)\}""")
        var fractionChanged: Boolean

        do {
            fractionChanged = false
            updated = fractionRegex.replace(updated) { match ->
                fractionChanged = true

                val numerator = mathExpressionToSpeechForTts(match.groupValues[1])
                val denominator = mathExpressionToSpeechForTts(match.groupValues[2])

                " $numerator over $denominator "
            }
        } while (fractionChanged)

        val sqrtRegex = Regex("""\\+sqrt\s*\{([^{}]+)\}""")
        var sqrtChanged: Boolean

        do {
            sqrtChanged = false
            updated = sqrtRegex.replace(updated) { match ->
                sqrtChanged = true

                val radicand = mathExpressionToSpeechForTts(match.groupValues[1])
                " square root of $radicand "
            }
        } while (sqrtChanged)

        return updated
    }

    private fun replaceLatexCommandsOnlyForTts(text: String): String {
        var updated = text

        updated = Regex("""\\+(?:left|right)\b\s*""").replace(updated, "")

        val commandReplacements = listOf(
            Regex("""\\+(?:le|leq)\b""") to " less than or equal to ",
            Regex("""\\+lt\b""") to " less than ",
            Regex("""\\+(?:ge|geq)\b""") to " greater than or equal to ",
            Regex("""\\+gt\b""") to " greater than ",
            Regex("""\\+(?:ne|neq)\b""") to " not equal to ",
            Regex("""\\+approx\b""") to " approximately ",
            Regex("""\\+sim\b""") to " approximately ",
            Regex("""\\+times\b""") to " times ",
            Regex("""\\+cdot\b""") to " times ",
            Regex("""\\+div\b""") to " divided by ",
            Regex("""\\+pm\b""") to " plus or minus ",
            Regex("""\\+mp\b""") to " minus or plus ",
            Regex("""\\+infty\b""") to " infinity ",
            Regex("""\\+rightarrow\b""") to " approaches ",
            Regex("""\\+to\b""") to " approaches ",
            Regex("""\\+leftarrow\b""") to " from ",
            Regex("""\\+notin\b""") to " not in ",
            Regex("""\\+in\b""") to " in ",
            Regex("""\\+cup\b""") to " union ",
            Regex("""\\+cap\b""") to " intersection ",
            Regex("""\\+alpha\b""") to " alpha ",
            Regex("""\\+beta\b""") to " beta ",
            Regex("""\\+gamma\b""") to " gamma ",
            Regex("""\\+delta\b""") to " delta ",
            Regex("""\\+theta\b""") to " theta ",
            Regex("""\\+lambda\b""") to " lambda ",
            Regex("""\\+mu\b""") to " mu ",
            Regex("""\\+pi\b""") to " pi ",
            Regex("""\\+rho\b""") to " rho ",
            Regex("""\\+sigma\b""") to " sigma ",
            Regex("""\\+omega\b""") to " omega ",
            Regex("""\\+Delta\b""") to " capital delta ",
            Regex("""\\+Sigma\b""") to " capital sigma ",
            Regex("""\\+Omega\b""") to " capital omega ",
            Regex("""\\+%""") to " percent "
        )

        commandReplacements.forEach { (regex, spoken) ->
            updated = regex.replace(updated, spoken)
        }

        /*
         * Remove escaping from common punctuation, and degrade unknown LaTeX
         * words gracefully instead of letting Android say "backslash".
         */
        updated = Regex("""\\+([{}()\[\],.;:])""").replace(updated) { match ->
            match.groupValues[1]
        }
        updated = Regex("""\\+([A-Za-z]+)""").replace(updated) { match ->
            " ${match.groupValues[1]} "
        }

        return updated
    }

    private fun expandPowersForTts(text: String): String {
        var updated = text

        updated = Regex("""\^\s*\{([^{}]+)\}""").replace(updated) { match ->
            powerPhraseForTts(match.groupValues[1])
        }

        updated = Regex("""\^\s*([A-Za-z0-9+\-]+)""").replace(updated) { match ->
            powerPhraseForTts(match.groupValues[1])
        }

        return updated
    }

    private fun powerPhraseForTts(power: String): String {
        val cleanPower = mathExpressionToSpeechForTts(power.trim())

        return when (cleanPower) {
            "2" -> " squared "
            "3" -> " cubed "
            else -> " to the power of $cleanPower "
        }
    }

    private fun expandSubscriptsForTts(text: String): String {
        var updated = text

        updated = Regex("""_\s*\{([^{}]+)\}""").replace(updated) { match ->
            subscriptPhraseForTts(match.groupValues[1])
        }

        updated = Regex("""_\s*([A-Za-z0-9+\-]+)""").replace(updated) { match ->
            subscriptPhraseForTts(match.groupValues[1])
        }

        return updated
    }

    private fun subscriptPhraseForTts(subscript: String): String {
        val cleanSubscript = mathExpressionToSpeechForTts(subscript.trim())
        return " sub $cleanSubscript "
    }

    private fun expandMathFunctionCallsForTts(text: String): String {
        var updated = text

        val namedFunctionRegex =
            Regex("""\b(sin|cos|tan|sec|csc|cot|log|ln)\s*\(\s*([^()\n]{1,120})\s*\)""")

        updated = namedFunctionRegex.replace(updated) { match ->
            val functionName = spokenMathFunctionNameForTts(match.groupValues[1])
            val argument = mathExpressionToSpeechForTts(match.groupValues[2])

            "$functionName of $argument"
        }

        val singleLetterFunctionRegex =
            Regex("""\b([A-Za-z])\s*\(\s*([^()\n]{1,120})\s*\)""")

        updated = singleLetterFunctionRegex.replace(updated) { match ->
            val functionName = match.groupValues[1]
            val argument = mathExpressionToSpeechForTts(match.groupValues[2])

            "$functionName of $argument"
        }

        return updated
    }

    private fun spokenMathFunctionNameForTts(functionName: String): String {
        return when (functionName.lowercase(Locale.US)) {
            "sin" -> "sine"
            "cos" -> "cosine"
            "tan" -> "tangent"
            "sec" -> "secant"
            "csc" -> "cosecant"
            "cot" -> "cotangent"
            "ln" -> "natural log"
            else -> functionName
        }
    }

    private fun expandImplicitMathSpacingForTts(text: String): String {
        var updated = text

        /*
         * "150m" or "2x" in a formula should become "150 m" / "2 x";
         * otherwise Android may read it as one word or a unit abbreviation.
         */
        updated = Regex("""(?<=\d)(?=[A-Za-z])""").replace(updated, " ")
        updated = Regex("""(?<=[A-Za-z])(?=\d)""").replace(updated, " ")

        return updated
    }

    private fun replaceUnicodeMathSymbolsForTts(text: String): String {
        var updated = text

        val symbolReplacements = listOf(
            "≤" to " less than or equal to ",
            "≥" to " greater than or equal to ",
            "≠" to " not equal to ",
            "≈" to " approximately ",
            "≃" to " approximately ",
            "∼" to " approximately ",
            "×" to " times ",
            "·" to " times ",
            "÷" to " divided by ",
            "±" to " plus or minus ",
            "∞" to " infinity ",
            "→" to " approaches ",
            "←" to " from ",
            "∈" to " in ",
            "∉" to " not in ",
            "∪" to " union ",
            "∩" to " intersection ",
            "√" to " square root "
        )

        symbolReplacements.forEach { (symbol, spoken) ->
            updated = updated.replace(symbol, spoken)
        }

        return updated
    }

    private fun expandMathOperatorsForTts(text: String): String {
        var updated = text

        updated = updated.replace("<=", " less than or equal to ")
        updated = updated.replace(">=", " greater than or equal to ")
        updated = updated.replace("!=", " not equal to ")
        updated = updated.replace("==", " equals ")
        updated = updated.replace("=", " equals ")
        updated = updated.replace("<", " less than ")
        updated = updated.replace(">", " greater than ")
        updated = updated.replace("+", " plus ")
        updated = updated.replace(
            Regex("""(^|[\s({\[=<>≤≥,])-+\s*(?=\d|[A-Za-z])""")
        ) { match ->
            "${match.groupValues[1]}negative "
        }
        updated = updated.replace("-", " minus ")
        updated = updated.replace("*", " times ")
        updated = updated.replace("/", " over ")

        return updated
    }

    private fun replaceRemainingMathGroupingForTts(text: String): String {
        var updated = text

        val groupingReplacements = listOf(
            "(" to " open parenthesis ",
            ")" to " close parenthesis ",
            "[" to " open bracket ",
            "]" to " close bracket ",
            "{" to " open brace ",
            "}" to " close brace "
        )

        groupingReplacements.forEach { (symbol, spoken) ->
            updated = updated.replace(symbol, spoken)
        }

        return updated
    }

    private fun cleanMathSpeechWhitespaceForTts(text: String): String {
        return text
            .replace(Regex("""[ \t\r\n]{2,}"""), " ")
            .replace(Regex("""\s+([,.;:])""")) { match -> match.groupValues[1] }
            .trim()
    }

    private fun cleanGeneralTtsWhitespace(text: String): String {
        return text
            .replace(Regex("""[ \t]{2,}"""), " ")
            .replace(Regex("""[ \t]+\n"""), "\n")
            .replace(Regex("""\n{3,}"""), "\n\n")
            .trim()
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
}
