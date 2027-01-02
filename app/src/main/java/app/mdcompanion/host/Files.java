// SPDX-License-Identifier: GPL-3.0-only
// BitPrism16, 2027-01-02: preserve folder grants still used by the main library.
package app.mdcompanion.host;

import com.bitprism16.LibraryGrants;

import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import java.io.ByteArrayOutputStream;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

/** The folders and files the player picked, through the Storage Access Framework, which needs no storage permission. */
final class Files {
    private static final String[] COLUMNS = {
        Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE,
        Document.COLUMN_LAST_MODIFIED,
    };

    private static Context app;
    private static ContentResolver resolver;

    private Files() {}

    static void use(Context context) {
        app = context.getApplicationContext();
        resolver = app.getContentResolver();
    }

    static byte[] bytes(String text) {
        return text.getBytes(StandardCharsets.UTF_8);
    }

    static String text(byte[] bytes) {
        return new String(bytes, StandardCharsets.UTF_8);
    }

    /** Keeps the access to a folder across restarts. */
    static void keep(Uri folder, boolean write) {
        resolver.takePersistableUriPermission(folder,
            Intent.FLAG_GRANT_READ_URI_PERMISSION | (write ? Intent.FLAG_GRANT_WRITE_URI_PERMISSION : 0));
        LibraryGrants.rememberFolder(app, folder.toString(), "md");
    }

    static void forget(String folder) {
        LibraryGrants.releaseRead(app, folder, "md");
        try {
            resolver.releasePersistableUriPermission(Uri.parse(folder), Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        } catch (SecurityException e) {
            // No write grant, or already revoked.
        }
    }

    /** A picked folder's tree URI as a document URI. Any other URI is returned as it is. */
    private static Uri document(byte[] place) {
        Uri uri = Uri.parse(text(place));
        boolean picked = uri.getPathSegments().size() == 2 && DocumentsContract.isTreeUri(uri);
        return picked ? DocumentsContract.buildDocumentUriUsingTree(uri, DocumentsContract.getTreeDocumentId(uri)) : uri;
    }

    /** For each entry: place, name, 1 for a folder, size, time of the last change, each followed by a zero byte. */
    private static byte[] rows(Uri asked, Uri tree) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        try (Cursor c = resolver.query(asked, COLUMNS, null, null, null)) {
            if (c == null) throw new FileNotFoundException();
            while (c.moveToNext()) {
                if (c.isNull(0) || c.isNull(1)) continue;
                String[] row = {
                    DocumentsContract.buildDocumentUriUsingTree(tree, c.getString(0)).toString(), c.getString(1),
                    Document.MIME_TYPE_DIR.equals(c.getString(2)) ? "1" : "", c.isNull(3) ? "" : c.getString(3),
                    c.isNull(4) ? "" : c.getString(4),
                };
                for (String part : row) {
                    out.write(bytes(part.replace("\0", "")));
                    out.write(0);
                }
            }
        }
        return out.toByteArray();
    }

    static byte[] list(byte[] folder) throws IOException {
        Uri uri = document(folder);
        return rows(DocumentsContract.buildChildDocumentsUriUsingTree(uri, DocumentsContract.getDocumentId(uri)), uri);
    }

    static int open(byte[] file, boolean write) throws IOException {
        return open(document(file), write);
    }

    static int open(Uri file, boolean write) throws IOException {
        ParcelFileDescriptor opened = resolver.openFileDescriptor(file, write ? "wt" : "r");
        return opened == null ? -1 : opened.detachFd();
    }

    static byte[] make(byte[] folder, byte[] name, boolean isFolder) throws IOException {
        // The generic type keeps the name as given: with a known type the extension may be changed.
        String type = isFolder ? Document.MIME_TYPE_DIR : "application/octet-stream";
        Uri made = DocumentsContract.createDocument(resolver, document(folder), type, text(name));
        if (made == null) throw new FileNotFoundException();
        return rows(made, made);
    }

    static byte[] rename(byte[] place, byte[] name) throws IOException {
        Uri uri = document(place);
        Uri renamed = DocumentsContract.renameDocument(resolver, uri, text(name));
        Uri now = renamed == null ? uri : renamed;
        return rows(now, now);
    }

    static boolean remove(byte[] place) throws IOException {
        return DocumentsContract.deleteDocument(resolver, document(place));
    }
}
