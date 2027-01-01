package com.bitprism16.scanner

import java.io.File
import java.io.InputStream
import java.security.MessageDigest
import java.util.Locale

/** File suffix selects a system, not a game profile. gba-duo itself validates and identifies the content. */
object DuoCartridge {
    const val plugin = "libgbaduo_plugin.so"
    val systems = listOf("GB", "GBC", "GBA")
    fun system(name: String): String? =
        name.substringAfterLast('.', "").uppercase(Locale.ROOT).takeIf { it in systems }

    fun launchPlugin(system: String, gameId: String?, demo: Boolean, forceEmulator: Boolean): String = when {
        demo -> "libtest_prism_plugin.so"
        system in systems -> plugin
        !forceEmulator && gameId in setOf("snes_zelda_alttp", "nes_zelda_1", "nes_zelda_2") -> "libtriforge_plugin.so"
        system == "SNES" -> "libbsnes_hd_plugin.so"
        else -> "libfceumm_prism_plugin.so"
    }

    data class Staged(val file: File, val saveDir: File)

    /** Copy one SAF stream, off the UI thread, without trusting a provider's filename or stale hash.
     * Each launch owns its temp file; an interrupted write is never offered to mGBA.
     */
    fun stage(input: InputStream, system: String, cache: File, files: File): Staged {
        require(system in systems)
        val suffix = system.lowercase(Locale.ROOT)
        val dir = File(cache, "gbaduo").apply { check(isDirectory || mkdirs()) }
        val rom = File.createTempFile("cart-", ".$suffix", dir)
        try {
            val digest = MessageDigest.getInstance("SHA-256")
            val buf = ByteArray(64 * 1024)
            var total = 0L
            rom.outputStream().use { out ->
                while (true) {
                    val n = input.read(buf)
                    if (n < 0) break
                    total += n
                    require(total <= 64L * 1024 * 1024) { "Cartridge exceeds 64 MiB" }
                    digest.update(buf, 0, n)
                    out.write(buf, 0, n)
                }
            }
            require(total > 0) { "Cartridge is empty" }
            val key = digest.digest().joinToString("") { "%02x".format(it) }
            val saves = File(files, "saves/gbaduo/$suffix/$key")
            check(saves.isDirectory || saves.mkdirs()) { "Cannot create save folder" }
            return Staged(rom, saves)
        } catch (e: Throwable) {
            rom.delete()
            throw e
        }
    }
}
