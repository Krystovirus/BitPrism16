package com.bitprism16.driver

import android.content.Context
import android.net.Uri
import org.json.JSONObject
import java.io.File
import java.util.zip.ZipInputStream

data class InstalledGpuDriver(
    val id: String,
    val name: String,
    val libraryName: String,
    val dirPath: String
)

class GpuDriverManager(private val context: Context) {
    private val driversRoot = File(context.filesDir, "gpu_drivers").apply { mkdirs() }
    private val prefs = context.getSharedPreferences("bitprism_driver", Context.MODE_PRIVATE)

    fun listInstalled(): List<InstalledGpuDriver> {
        return driversRoot.listFiles()?.mapNotNull { dir ->
            val metaFile = File(dir, "meta.json")
            if (!dir.isDirectory || !metaFile.exists()) return@mapNotNull null
            runCatching {
                val json = JSONObject(metaFile.readText())
                val lib = json.optString("libraryName", "")
                if (lib.isBlank() || !File(dir, lib).exists()) return@runCatching null
                InstalledGpuDriver(
                    id = dir.name,
                    name = json.optString("name", dir.name),
                    libraryName = lib,
                    dirPath = dir.absolutePath
                )
            }.getOrNull()
        } ?: emptyList()
    }

    fun getSelectedDriver(): InstalledGpuDriver? {
        val id = prefs.getString("selected_driver_id", null) ?: return null
        return listInstalled().firstOrNull { it.id == id }
    }

    fun selectDriver(driverId: String?) {
        prefs.edit().putString("selected_driver_id", driverId).apply()
    }

    fun importTurnipZip(uri: Uri): Result<InstalledGpuDriver> = runCatching {
        val id = "turnip_${System.currentTimeMillis()}"
        val destDir = File(driversRoot, id).apply { mkdirs() }
        val canonicalDest = destDir.canonicalPath

        context.contentResolver.openInputStream(uri)?.use { stream ->
            ZipInputStream(stream).use { zis ->
                var entry = zis.nextEntry
                while (entry != null) {
                    if (!entry.isDirectory) {
                        val outFile = File(destDir, File(entry.name).name)
                        require(outFile.canonicalPath.startsWith(canonicalDest)) { "Blocked zip traversal" }
                        outFile.outputStream().use { zis.copyTo(it) }
                    }
                    entry = zis.nextEntry
                }
            }
        } ?: error("Cannot read selected Turnip .zip")

        val metaFile = File(destDir, "meta.json")
        require(metaFile.exists()) { "meta.json not found in AdrenoTools .zip" }
        val json = JSONObject(metaFile.readText())
        val libName = json.getString("libraryName")
        require(File(destDir, libName).exists()) { "Driver binary $libName missing from archive" }

        val driver = InstalledGpuDriver(
            id = id,
            name = json.optString("name", id),
            libraryName = libName,
            dirPath = destDir.absolutePath
        )
        selectDriver(driver.id)
        driver
    }
}
