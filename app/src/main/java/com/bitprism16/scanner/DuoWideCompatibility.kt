package com.bitprism16.scanner

import java.text.Normalizer
import java.util.Locale

/** Empirical title-level observations from the user's table, not a set of verified ROM hashes. */
class DuoWideCompatibility private constructor(val entries: List<Entry>) {
    enum class Recommendation(val label: String) {
        ENABLE("Включать"),
        DISABLE("Выключить"),
        UNNEEDED("Не нужен")
    }
    data class Entry(
        val system: String,
        val title: String,
        val result: String,
        val recommendation: Recommendation,
        val edges: String
    )

    private val byName = entries.groupBy { it.system to normalize(it.title) }

    /** Preserve release/translation tags and punctuation; never guess with substring or fuzzy matching.
     * Platform and entire filename stem must match. A duplicate/ambiguous row is not a match.
     */
    fun find(system: String, fileName: String): Entry? {
        if (DuoCartridge.system(fileName) != system) return null
        return byName[system to normalize(fileName.substringBeforeLast('.'))]?.singleOrNull()
    }

    companion object {
        const val ASSET = "db/duo_wide_compatibility.csv"
        val EMPTY = DuoWideCompatibility(emptyList())

        private fun normalize(s: String) =
            Normalizer.normalize(s, Normalizer.Form.NFC).trim().replace(Regex("\\s+"), " ").lowercase(Locale.ROOT)

        /** Manual preference wins. Positive observation requests real wide. Otherwise let the native
         * Auto mode honor intentional GBA ROM markers and stay original for unmarked images.
         */
        fun runtimeMode(preference: String, entry: Entry?): String = when {
            preference == "extended" || preference == "4_3" -> preference
            preference == "auto" && entry?.recommendation == Recommendation.ENABLE -> "extended"
            else -> "auto"
        }

        /** Use platform + staged actual SHA-256, never URI or filename, for a manual override. */
        fun preferenceKey(system: String, sha256: String): String? =
            if (system in DuoCartridge.systems && Regex("[a-f0-9]{64}").matches(sha256)) "$system/$sha256" else null

        fun fromCsv(source: String): DuoWideCompatibility {
            val rows = source.removePrefix("\uFEFF").lineSequence().filter { it.isNotBlank() }.toList()
            if (rows.firstOrNull() != "index,Система,Игра,Результат,Широкий экран,Что видно по краям") return EMPTY
            val entries = rows.drop(1).mapNotNull { line ->
                val f = parseLine(line) ?: return@mapNotNull null
                if (f.size != 6 || f[0].toIntOrNull() == null || f[1] !in DuoCartridge.systems || f[2].isBlank()) return@mapNotNull null
                val recommendation = Recommendation.entries.firstOrNull { it.label == f[4] } ?: return@mapNotNull null
                Entry(f[1], f[2], f[3], recommendation, f[5])
            }
            return DuoWideCompatibility(entries)
        }

        private fun parseLine(line: String): List<String>? {
            val fields = mutableListOf<String>()
            val value = StringBuilder()
            var quoted = false
            var ended = false
            var i = 0
            while (i < line.length) {
                val c = line[i++]
                when {
                    quoted && c == '"' -> {
                        if (i < line.length && line[i] == '"') { value.append('"'); i++ }
                        else { quoted = false; ended = true }
                    }
                    quoted -> value.append(c)
                    c == ',' -> { fields += value.toString(); value.clear(); ended = false }
                    c == '"' && value.isEmpty() && !ended -> quoted = true
                    ended || c == '"' -> return null
                    else -> value.append(c)
                }
            }
            if (quoted) return null
            fields += value.toString()
            return fields
        }
    }
}
