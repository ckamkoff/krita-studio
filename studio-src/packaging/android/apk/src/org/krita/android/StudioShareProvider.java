/*
 * SPDX-FileCopyrightText: 2026 Krita Studio
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

package org.krita.android;

import android.app.Activity;
import android.content.ClipData;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.util.Log;

import org.qtproject.qt5.android.QtNative;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;

/**
 * Hands a picture to another app through Android's share sheet. Called from
 * plugins/extensions/studioexchange.
 *
 * Only files directly inside the app's "share" cache folder can be read, only
 * by apps the user picked in the share sheet, and never written.
 */
public final class StudioShareProvider extends ContentProvider {
    private static final String TAG = "krita.StudioShare";

    /** Shows the share sheet for a PNG in the share folder. */
    public static void share(String path) {
        final Activity activity = QtNative.activity();
        if (activity == null) {
            return;
        }
        activity.runOnUiThread(() -> {
            try {
                final Uri uri = new Uri.Builder().scheme("content")
                        .authority(activity.getPackageName() + ".studioshare")
                        .appendPath(new File(path).getName()).build();
                final Intent send = new Intent(Intent.ACTION_SEND);
                send.setType("image/png");
                send.putExtra(Intent.EXTRA_STREAM, uri);
                // The chooser passes the permission on from here
                send.setClipData(ClipData.newRawUri(null, uri));
                send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                activity.startActivity(Intent.createChooser(send, null));
            } catch (Exception e) {
                Log.e(TAG, "Cannot open the share sheet", e);
            }
        });
    }

    private File fileFor(Uri uri) throws FileNotFoundException {
        final Context context = getContext();
        final String name = uri.getLastPathSegment();
        if (context == null || name == null) {
            throw new FileNotFoundException();
        }
        try {
            // Also resolves ".." and links
            final File folder = new File(context.getCacheDir(), "share").getCanonicalFile();
            final File file = new File(folder, name).getCanonicalFile();
            if (folder.equals(file.getParentFile()) && file.isFile()) {
                return file;
            }
        } catch (IOException e) {
            Log.w(TAG, "Cannot resolve a shared file", e);
        }
        throw new FileNotFoundException();
    }

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!"r".equals(mode)) {
            throw new FileNotFoundException("Read only");
        }
        return ParcelFileDescriptor.open(fileFor(uri), ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public String getType(Uri uri) {
        return "image/png";
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] args, String order) {
        final String[] columns = projection != null ? projection
                : new String[] {OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
        final MatrixCursor cursor = new MatrixCursor(columns, 1);
        try {
            final File file = fileFor(uri);
            final Object[] row = new Object[columns.length];
            for (int i = 0; i < columns.length; i++) {
                if (OpenableColumns.DISPLAY_NAME.equals(columns[i])) {
                    row[i] = file.getName();
                } else if (OpenableColumns.SIZE.equals(columns[i])) {
                    row[i] = file.length();
                }
            }
            cursor.addRow(row);
        } catch (FileNotFoundException e) {
            Log.w(TAG, "Asked about a file that isn't shared");
        }
        return cursor;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        throw new UnsupportedOperationException();
    }

    @Override
    public int delete(Uri uri, String selection, String[] args) {
        throw new UnsupportedOperationException();
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] args) {
        throw new UnsupportedOperationException();
    }
}
