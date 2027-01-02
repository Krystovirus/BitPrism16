package com.bitprism16.scanner

import android.content.Context
import android.net.Uri
import android.provider.DocumentsContract
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.util.Locale

data class ScannedRom(
    val uri: Uri?,
    val fileName: String,
    val identification: RomIdentification,
    val isBuiltInDemo: Boolean = false,
    val archived: Boolean = false,
    val duoWide: DuoWideCompatibility.Entry? = null
)

// Fast SAF folder scanner using DocumentsContract.query (orders of magnitude faster than DocumentFile)
class RomFolderScanner(
    private val context: Context,
    private val identifier: RomIdentifier
) {
    private val wideCompatibility by lazy {
        runCatching { context.assets.open(DuoWideCompatibility.ASSET).bufferedReader().use {
            DuoWideCompatibility.fromCsv(it.readText())
        } }.getOrDefault(DuoWideCompatibility.EMPTY)
    }

    suspend fun scanTree(treeUri: Uri, scope: String = "ALL"): List<ScannedRom> = withContext(Dispatchers.IO) {
        val results = mutableListOf<ScannedRom>()
        val rootDocId = DocumentsContract.getTreeDocumentId(treeUri)
        val queue = ArrayDeque<String>()
        queue.add(rootDocId)

        val projection = arrayOf(
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE
        )

        val visited = mutableSetOf<String>()
        while (queue.isNotEmpty()) {
            kotlinx.coroutines.currentCoroutineContext().ensureActive()
            val parentId = queue.removeFirst()
            if (!visited.add(parentId)) continue
            val childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, parentId)
            context.contentResolver.query(childrenUri, projection, null, null, null)?.use { cursor ->
                while (cursor.moveToNext()) {
                    val docId = cursor.getString(0)
                    val name = cursor.getString(1) ?: continue
                    val mime = cursor.getString(2) ?: ""

                    if (mime == DocumentsContract.Document.MIME_TYPE_DIR) {
                        queue.add(docId)
                    } else {
                        val ext = name.substringAfterLast('.', "").lowercase(Locale.ROOT)
                        if(ext=="zip") {
                            val uri=DocumentsContract.buildDocumentUriUsingTree(treeUri,docId)
                            val result=runCatching {
                                context.contentResolver.openInputStream(uri)?.use { stream ->
                                    DuoCartridge.withRom(stream,true,context.cacheDir) { entry, data ->
                                        val fn=requireNotNull(entry)
                                        val system=DuoCartridge.system(fn)
                                        val id=if(system==null) identifier.identify(fn,DuoCartridge.readBounded(data))
                                            else RomIdentifier.handheld(fn,system)
                                        ScannedRom(uri,fn,id,archived=true,duoWide=wideCompatibility.find(id.system,fn))
                                    }
                                }
                            }.getOrNull()
                            if(result!=null && (scope=="ALL" || scope==result.identification.system)) results+=result
                            continue
                        }
                        if(ext=="bin" && scope!="MD") {
                            val uri=DocumentsContract.buildDocumentUriUsingTree(treeUri,docId)
                            val signature=runCatching {
                                context.contentResolver.openInputStream(uri)?.use {
                                    val header=ByteArray(260)
                                    java.io.DataInputStream(it).readFully(header)
                                    String(header,256,4,Charsets.US_ASCII)
                                }
                            }.getOrNull()
                            if(signature!="SEGA") continue
                        }
                        val handheld = DuoCartridge.system(name)
                        val platform = handheld ?: when (ext) {
                            "smc", "sfc" -> "SNES"
                            "nes", "fds", "unf", "unif" -> "NES"
                            else -> continue
                        }
                        if (scope != "ALL" && platform != scope) continue
                        if (handheld != null) {
                            val docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId)
                            results += ScannedRom(
                                docUri, name, RomIdentifier.handheld(name, handheld),
                                duoWide = wideCompatibility.find(handheld, name)
                            )
                        } else {
                            val docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId)
                            val bytes = runCatching {
                                context.contentResolver.openInputStream(docUri)?.use { it.readBytes() }
                            }.getOrNull() ?: continue
                            results += ScannedRom(
                                uri = docUri,
                                fileName = name,
                                identification = identifier.identify(name, bytes)
                            )
                        }
                    }
                }
            }
        }
        results.sortedBy { it.identification.matchedGame?.title ?: it.fileName }
    }
}
