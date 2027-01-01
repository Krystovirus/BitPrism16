package com.bitprism16.scanner

import android.content.Context
import org.json.JSONObject
import java.security.MessageDigest
import java.util.Locale

enum class MatchTier { EXACT_HASH, HEADER_OR_SIGNATURE, FUZZY_NAME, UNMATCHED }

data class NesSignature(
    val mapper: Int,
    val prgBytes: Int,
    val chrBytes: Int,
    val chrRam: Boolean
)

data class GameDbEntry(
    val id: String,
    val title: String,
    val system: String,
    val preferredRuntime: String,
    val fallbackCore: String,
    val companionProfile: String?,
    val exactSha1: Set<String>,
    val snesInternalNames: List<String>,
    val nesSignatures: List<NesSignature>,
    val aliases: List<String>
)

data class RomIdentification(
    val fileName: String,
    val system: String,
    val headerlessSha1: String,
    val prgSha1: String?,
    val snesInternalName: String?,
    val nesMapper: Int?,
    val nesPrgBytes: Int?,
    val nesChrBytes: Int?,
    val matchTier: MatchTier,
    val matchedGame: GameDbEntry?,
    val isModOrTranslation: Boolean
)

/**
 * Fixed 3-Tier ROM Identifier (FIX #2):
 * - Tier 1: No-Intro headerless SHA-1 (strips 512B SNES copier header or 16B iNES + 512B trainer).
 * - Tier 2:
 *   - SNES: LoROM (0x7FC0) / HiROM (0xFFC0) / ExHiROM (0x40FFC0) checksum+complement == 0xFFFF validation.
 *   - NES: Supports BOTH CHR-ROM font hacks (PRG SHA-1) AND CHR-RAM (chrBytes == 0) + PRG-patched
 *     Russian translations (e.g. ZELDA64RUS Zelda 1 & Zelda II) via mapper+PRG/CHR signature + alias verification!
 * - Tier 3: Cleaned fuzzy title matching.
 * Sets isModOrTranslation = true whenever Tier 2/3 matches so Russian translations are NEVER
 * silently overwritten by an English-only native port.
 */
class RomIdentifier(private val entries: List<GameDbEntry>) {

    fun identify(fileName: String, rawBytes: ByteArray): RomIdentification {
        val ext = fileName.substringAfterLast('.', "").lowercase(Locale.ROOT)
        DuoCartridge.system(fileName)?.let { system ->
            return handheld(fileName, system, sha1Hex(rawBytes, 0, rawBytes.size))
        }
        val hasInesMagic = rawBytes.size >= 16 &&
            rawBytes[0] == 0x4E.toByte() && rawBytes[1] == 0x45.toByte() &&
            rawBytes[2] == 0x53.toByte() && rawBytes[3] == 0x1A.toByte()
        val hasFdsMagic = (rawBytes.size >= 16 &&
            rawBytes[0] == 0x46.toByte() && rawBytes[1] == 0x44.toByte() &&
            rawBytes[2] == 0x53.toByte() && rawBytes[3] == 0x1A.toByte()) ||
            (rawBytes.size >= 15 && String(rawBytes, 1, 14, Charsets.US_ASCII) == "*NINTENDO-HVC*")
        val hasUnifMagic = rawBytes.size >= 4 &&
            rawBytes[0] == 0x55.toByte() && rawBytes[1] == 0x4E.toByte() &&
            rawBytes[2] == 0x49.toByte() && rawBytes[3] == 0x46.toByte()
        val isNes = (ext in setOf("nes", "fds", "unf", "unif")) || hasInesMagic || hasFdsMagic || hasUnifMagic

        return if (isNes) identifyNes(fileName, rawBytes, hasFdsMagic || ext == "fds") else identifySnes(fileName, rawBytes)
    }

    private fun identifySnes(fileName: String, raw: ByteArray): RomIdentification {
        val offset = if (raw.size > 512 && (raw.size % 1024) == 512) 512 else 0
        val payloadLen = raw.size - offset
        val sha1 = sha1Hex(raw, offset, payloadLen)

        // Tier 1: Exact No-Intro SHA-1
        val exact = entries.firstOrNull { it.system == "SNES" && sha1 in it.exactSha1 }
        if (exact != null) {
            return RomIdentification(fileName, "SNES", sha1, null, null, null, null, null,
                MatchTier.EXACT_HASH, exact, false)
        }

        // Tier 2: SNES LoROM / HiROM / ExHiROM internal 21-byte header
        val internalName = extractSnesInternalName(raw, offset, payloadLen)
        if (!internalName.isNullOrBlank()) {
            val normTitle = internalName.trim().uppercase(Locale.ROOT)
            val byHeader = entries.firstOrNull { e ->
                e.system == "SNES" && e.snesInternalNames.any { it.uppercase(Locale.ROOT) == normTitle }
            }
            if (byHeader != null) {
                return RomIdentification(fileName, "SNES", sha1, null, internalName.trim(), null, null, null,
                    MatchTier.HEADER_OR_SIGNATURE, byHeader, true)
            }
        }

        // Tier 3: Fuzzy filename fallback
        val fuzzy = matchFuzzy(fileName, "SNES")
        return RomIdentification(
            fileName, "SNES", sha1, null, internalName?.trim(), null, null, null,
            if (fuzzy != null) MatchTier.FUZZY_NAME else MatchTier.UNMATCHED,
            fuzzy,
            fuzzy != null
        )
    }

    private fun identifyNes(fileName: String, raw: ByteArray, isFds: Boolean): RomIdentification {
        val hasInes = raw.size >= 16 &&
            raw[0] == 0x4E.toByte() && raw[1] == 0x45.toByte() &&
            raw[2] == 0x53.toByte() && raw[3] == 0x1A.toByte()

        val hasTrainer = hasInes && ((raw[6].toInt() and 0x04) != 0)
        val hasFdsHeader = isFds && raw.size >= 16 &&
            raw[0] == 0x46.toByte() && raw[1] == 0x44.toByte() &&
            raw[2] == 0x53.toByte() && raw[3] == 0x1A.toByte()
        val headerSize = when {
            hasInes -> 16 + (if (hasTrainer) 512 else 0)
            hasFdsHeader -> 16
            else -> 0
        }
        val payloadLen = (raw.size - headerSize).coerceAtLeast(0)
        val sha1 = sha1Hex(raw, headerSize, payloadLen)

        val isNes2 = hasInes && ((raw[7].toInt() and 0x0C) == 0x08)
        val prgBanks = if (hasInes) {
            val low = raw[4].toInt() and 0xFF
            val hi = if (isNes2) ((raw[9].toInt() and 0x0F) shl 8) else 0
            low or hi
        } else 0
        val chrBanks = if (hasInes) {
            val low = raw[5].toInt() and 0xFF
            val hi = if (isNes2) ((raw[9].toInt() and 0xF0) shl 4) else 0
            low or hi
        } else 0
        val prgBytes = prgBanks * 16384
        val chrBytes = chrBanks * 8192
        val mapper = when {
            hasInes -> {
                val low8 = ((raw[6].toInt() and 0xF0) ushr 4) or (raw[7].toInt() and 0xF0)
                if (isNes2) low8 or ((raw[8].toInt() and 0x0F) shl 8) else low8
            }
            isFds -> -1 // Famicom Disk System marker
            else -> null
        }
        val prgSha1 = if (hasInes && prgBytes > 0 && headerSize + prgBytes <= raw.size) {
            sha1Hex(raw, headerSize, prgBytes)
        } else null

        // Tier 1: Exact headerless SHA-1
        val exact = entries.firstOrNull { it.system == "NES" && sha1 in it.exactSha1 }
        if (exact != null) {
            return RomIdentification(fileName, "NES", sha1, prgSha1, null, mapper, prgBytes, chrBytes,
                MatchTier.EXACT_HASH, exact, false)
        }

        // Tier 2: Mapper + PRG/CHR-RAM signature combined with cleaned title hint (catches PRG-patched Russian CHR-RAM ROMs!)
        val cleaned = cleanFileName(fileName)
        if (mapper != null) {
            val sigMatches = entries.filter { e ->
                e.system == "NES" && e.nesSignatures.any { s ->
                    s.mapper == mapper &&
                    (s.prgBytes == prgBytes || (s.chrRam && chrBytes == 0 && prgBytes >= s.prgBytes)) &&
                    (s.chrBytes == chrBytes || (s.chrRam && chrBytes == 0))
                }
            }
            val refined = sigMatches.firstOrNull { e -> e.aliases.any { cleaned.contains(it) } }
            if (refined != null) {
                return RomIdentification(fileName, "NES", sha1, prgSha1, null, mapper, prgBytes, chrBytes,
                    MatchTier.HEADER_OR_SIGNATURE, refined, true)
            }
        }

        // Tier 3: Fuzzy filename fallback
        val fuzzy = matchFuzzy(fileName, "NES")
        return RomIdentification(
            fileName, "NES", sha1, prgSha1, null, mapper, prgBytes, chrBytes,
            if (fuzzy != null) MatchTier.FUZZY_NAME else MatchTier.UNMATCHED,
            fuzzy,
            fuzzy != null
        )
    }

    private fun extractSnesInternalName(raw: ByteArray, baseOffset: Int, len: Int): String? {
        val candidates = intArrayOf(0x7FC0, 0xFFC0, 0x40FFC0)
        var bestTitle: String? = null
        var bestScore = -1
        for (hdrOff in candidates) {
            val abs = baseOffset + hdrOff
            if (hdrOff + 0x20 > len || abs + 0x20 > raw.size) continue
            val comp = (raw[abs + 0x1C].toInt() and 0xFF) or ((raw[abs + 0x1D].toInt() and 0xFF) shl 8)
            val csum = (raw[abs + 0x1E].toInt() and 0xFF) or ((raw[abs + 0x1F].toInt() and 0xFF) shl 8)
            var score = 0
            if (((comp + csum) and 0xFFFF) == 0xFFFF) score += 10
            val sb = StringBuilder(21)
            var printable = 0
            for (i in 0 until 21) {
                val b = raw[abs + i].toInt() and 0xFF
                if (b in 0x20..0x7E) {
                    sb.append(b.toChar())
                    printable++
                }
            }
            if (printable >= 16) score += 4
            if (score > bestScore && printable >= 8) {
                bestScore = score
                bestTitle = sb.toString()
            }
        }
        return bestTitle
    }

    private fun matchFuzzy(fileName: String, system: String): GameDbEntry? {
        val cleaned = cleanFileName(fileName)
        return entries.firstOrNull { e ->
            e.system == system && e.aliases.any { cleaned.contains(it) }
        }
    }

    companion object {
        // For library browsing no cartridge bytes/profile are needed; content is validated at launch.
        fun handheld(name: String, system: String, sha1: String = "") = RomIdentification(
            name, system, sha1, null, null, null, null, null, MatchTier.UNMATCHED, null, false
        )

        fun cleanFileName(name: String): String {
            return name
                .substringBeforeLast('.')
                .replace(Regex("\\[[^\\]]*]"), " ")
                .replace(Regex("\\([^)]*\\)"), " ")
                .replace(Regex("[^\\p{L}\\p{N}]+"), " ")
                .trim()
                .lowercase(Locale.ROOT)
        }

        fun sha1Hex(data: ByteArray, offset: Int, length: Int): String {
            val md = MessageDigest.getInstance("SHA-1")
            md.update(data, offset, length)
            return md.digest().joinToString("") { "%02x".format(it) }
        }

        fun fromAssets(context: Context, assetPath: String = "db/bitprism16_index.json"): RomIdentifier {
            val text = context.assets.open(assetPath).bufferedReader().use { it.readText() }
            return fromJson(text)
        }

        fun fromJson(jsonText: String): RomIdentifier {
            val root = JSONObject(jsonText)
            val arr = root.getJSONArray("games")
            val list = mutableListOf<GameDbEntry>()
            for (i in 0 until arr.length()) {
                val o = arr.getJSONObject(i)
                val exactSet = buildSet {
                    val a = o.optJSONArray("exact_sha1")
                    if (a != null) for (k in 0 until a.length()) add(a.getString(k).lowercase(Locale.ROOT))
                }
                val snesNames = buildList {
                    val a = o.optJSONArray("snes_internal_names")
                    if (a != null) for (k in 0 until a.length()) add(a.getString(k))
                }
                val nesSigs = buildList {
                    val a = o.optJSONArray("nes_signatures")
                    if (a != null) {
                        for (k in 0 until a.length()) {
                            val s = a.getJSONObject(k)
                            add(
                                NesSignature(
                                    mapper = s.getInt("mapper"),
                                    prgBytes = s.getInt("prg_bytes"),
                                    chrBytes = s.getInt("chr_bytes"),
                                    chrRam = s.optBoolean("chr_ram", false)
                                )
                            )
                        }
                    }
                }
                val aliases = buildList {
                    val a = o.optJSONArray("aliases")
                    if (a != null) for (k in 0 until a.length()) add(a.getString(k).lowercase(Locale.ROOT))
                }
                list += GameDbEntry(
                    id = o.getString("id"),
                    title = o.getString("title"),
                    system = o.getString("system"),
                    preferredRuntime = o.optString("preferred_runtime", "bsnes-hd"),
                    fallbackCore = o.optString("fallback_core", "bsnes-hd"),
                    companionProfile = o.optString("companion_profile", "").takeIf { it.isNotBlank() },
                    exactSha1 = exactSet,
                    snesInternalNames = snesNames,
                    nesSignatures = nesSigs,
                    aliases = aliases
                )
            }
            return RomIdentifier(list)
        }
    }
}
