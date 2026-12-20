package com.lucinhu.nj2me;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;

/**
 * Serves the ZIPs made by the in-game export row to the app the player picks
 * in the share sheet.
 *
 * <p>Only files directly inside the app's cache {@code save-export} directory
 * are reachable, and only for reading.  The provider is not exported; access
 * to one file is granted for the duration of the share intent.  A custom
 * provider is used instead of AndroidX FileProvider because this app has no
 * dependencies beyond the platform.
 */
public final class SaveShareProvider extends ContentProvider {
    public static final String AUTHORITY = "com.lucinhu.nj2me.saveshare";
    private static final String EXPORT_DIR = "save-export";

    /** The directory the export builds into; cache is the right place: the recipient gets the bytes. */
    static File exportDir(Context context) {
        File dir = new File(context.getCacheDir(), EXPORT_DIR);
        if (!dir.isDirectory()) {
            dir.mkdirs();
        }
        return dir;
    }

    /** A content URI for one exported ZIP. */
    static Uri uriFor(File file) {
        return new Uri.Builder()
                .scheme("content")
                .authority(AUTHORITY)
                .appendPath(file.getName())
                .build();
    }

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection,
                        String[] selectionArgs, String sortOrder) {
        File file = resolve(uri);
        String[] columns;
        if (projection == null) {
            columns = new String[]{
                    OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE
            };
        } else {
            java.util.ArrayList<String> known = new java.util.ArrayList<String>();
            for (String column : projection) {
                if (OpenableColumns.DISPLAY_NAME.equals(column)
                        || OpenableColumns.SIZE.equals(column)) {
                    known.add(column);
                }
            }
            columns = known.toArray(new String[known.size()]);
        }
        MatrixCursor cursor = new MatrixCursor(columns);
        if (file != null && file.isFile()) {
            Object[] row = new Object[columns.length];
            for (int i = 0; i < columns.length; i++) {
                if (OpenableColumns.DISPLAY_NAME.equals(columns[i])) {
                    row[i] = file.getName();
                } else if (OpenableColumns.SIZE.equals(columns[i])) {
                    row[i] = Long.valueOf(file.length());
                }
            }
            cursor.addRow(row);
        }
        return cursor;
    }

    @Override
    public String getType(Uri uri) {
        return "application/zip";
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        return null;
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        return 0;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection,
                      String[] selectionArgs) {
        return 0;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode)
            throws FileNotFoundException {
        if (!"r".equals(mode)) {
            throw new FileNotFoundException("read-only");
        }
        File file = resolve(uri);
        if (file == null || !file.isFile()) {
            throw new FileNotFoundException("no such export");
        }
        return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY);
    }

    /**
     * Maps a content URI back to a file in the export directory.  The canonical
     * path check rejects any name that would escape the directory.
     */
    private File resolve(Uri uri) {
        if (uri == null || !"content".equals(uri.getScheme())
                || !AUTHORITY.equals(uri.getAuthority())) {
            return null;
        }
        String name = uri.getLastPathSegment();
        if (name == null || name.length() == 0
                || ".".equals(name) || "..".equals(name)
                || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0) {
            return null;
        }
        Context context = getContext();
        if (context == null) {
            return null;
        }
        File dir = exportDir(context);
        File file = new File(dir, name);
        try {
            File canonicalDir = dir.getCanonicalFile();
            File canonicalFile = file.getCanonicalFile();
            if (!canonicalDir.equals(canonicalFile.getParentFile())) {
                return null;
            }
            return canonicalFile;
        } catch (IOException e) {
            return null;
        }
    }
}
