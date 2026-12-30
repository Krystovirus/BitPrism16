package com.bitprism16.scanner

import android.content.Context
import android.net.Uri
import android.provider.DocumentsContract
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.util.Locale

data class ScannedRom(
    val uri: Uri?,
    val fileName: String,
    val identification: RomIdentification,
    val isBuiltInDemo: Boolean = false
)

// Fast SAF folder scanner using DocumentsContract.query (orders of magnitude faster than DocumentFile)
class RomFolderScanner(
    private val context: Context,
    private val identifier: RomIdentifier
) {
    private val supportedExts = setOf("smc", "sfc", "nes", "fds", "unf", "unif")

    suspend fun scanTree(treeUri: Uri): List<ScannedRom> = withContext(Dispatchers.IO) {
        val results = mutableListOf<ScannedRom>()
        val rootDocId = DocumentsContract.getTreeDocumentId(treeUri)
        val queue = ArrayDeque<String>()
        queue.add(rootDocId)

        val projection = arrayOf(
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE
        )

        while (queue.isNotEmpty()) {
            val parentId = queue.removeFirst()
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
                        if (ext in supportedExts) {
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
