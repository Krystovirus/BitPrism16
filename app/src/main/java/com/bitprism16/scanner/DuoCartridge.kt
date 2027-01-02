package com.bitprism16.scanner

import java.io.File
import java.io.InputStream
import java.security.MessageDigest
import java.util.Locale

/** File suffix selects a system, not a game profile. gba-duo itself validates and identifies the content. */
object DuoCartridge {
    const val plugin = "libgbaduo_plugin.so"
    val sega = listOf("MD", "SMS", "GG")
    val systems = listOf("GB", "GBC", "GBA") + sega
    fun system(name: String): String? =
        when(val ext=name.substringAfterLast('.', "").uppercase(Locale.ROOT)) {
            "GEN", "BIN" -> "MD"
            else -> ext.takeIf { it in systems }
        }

    fun launchPlugin(system: String, gameId: String?, demo: Boolean, forceEmulator: Boolean): String = when {
        demo -> "libtest_prism_plugin.so"
        system in sega -> "libsega_plugin.so"
        system in systems -> plugin
        !forceEmulator && gameId in setOf("snes_zelda_alttp", "nes_zelda_1", "nes_zelda_2") -> "libtriforge_plugin.so"
        system == "SNES" -> "libbsnes_hd_plugin.so"
        else -> "libfceumm_prism_plugin.so"
    }

    // One cartridge per archive. Never use an entry path as a local destination.
    fun <T> withRom(input: InputStream, archive: Boolean, cache: File, block:(String?, InputStream)->T):T {
        if(!archive) return block(null,input)
        val tmp=File.createTempFile("bp-",".zip",cache)
        try {
            tmp.outputStream().use { out -> copyBounded(input,out,68) }
            return java.util.zip.ZipFile(tmp).use { zip ->
                require(zip.size()<=256)
                val entry=zip.entries().asSequence().filter {
                    !it.isDirectory && !it.name.startsWith("__MACOSX/") &&
                        (system(it.name)!=null || it.name.substringAfterLast('.').lowercase(Locale.ROOT) in
                            listOf("nes","fds","unf","unif","smc","sfc"))
                }.single()
                require(entry.size in 1L..64L*1024*1024)
                val name=entry.name.substringAfterLast('/')
                zip.getInputStream(entry).use { block(name,it) }
            }
        } finally { tmp.delete() }
    }

    private fun copyBounded(input: InputStream,out:java.io.OutputStream,limit:Int) {
        val b=ByteArray(65536)
        var total=0L
        while(true){
            val n=input.read(b)
            if(n<0) return
            total+=n
            require(total<=limit*1024L*1024L)
            out.write(b,0,n)
        }
    }
    fun readBounded(input:InputStream)=java.io.ByteArrayOutputStream().apply { copyBounded(input,this,64) }.toByteArray()

    data class Staged(val file: File, val saveDir: File)

    /** Copy one SAF stream, off the UI thread, without trusting a provider's filename or stale hash.
     * Each launch owns its temp file; an interrupted write is never offered to mGBA.
     */
    fun stage(input: InputStream, system: String, cache: File, files: File): Staged {
        require(system in systems)
        val suffix = system.lowercase(Locale.ROOT)
        val dir = File(cache, if(system in sega) "sega" else "gbaduo").apply { check(isDirectory || mkdirs()) }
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
                    require(total <= (if(system in sega) 16L else 64L)*1024*1024) { "Cartridge too large" }
                    digest.update(buf, 0, n)
                    out.write(buf, 0, n)
                }
            }
            require(total > 0) { "Cartridge is empty" }
            val key = digest.digest().joinToString("") { "%02x".format(it) }
            val saves = File(files, "saves/"+(if(system in sega) "sega" else "gbaduo")+"/$suffix/$key")
            check(saves.isDirectory || saves.mkdirs()) { "Cannot create save folder" }
            return Staged(rom, saves)
        } catch (e: Throwable) {
            rom.delete()
            throw e
        }
    }
}
