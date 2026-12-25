/*
 * SPDX-FileCopyrightText: 2026 Krita Studio
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

package org.krita.android;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;
import android.util.Log;
import android.view.Display;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;

import androidx.input.motionprediction.MotionEventPredictor;

import org.qtproject.qt5.android.QtNative;

/** Android side of Krita Studio's additions. Called from libs/global/KisStudio*.cpp. */
public final class StudioBridge {
    private static final String TAG = "krita.StudioBridge";

    // Written from the Qt thread, read on the Android UI thread.
    private static volatile boolean sUnbufferedPen = false;
    private static volatile boolean sPredict = false;

    // Android UI thread only.
    private static MotionEventPredictor sPredictor = null;

    private StudioBridge() {}

    /** Distance from the newest pen position to the predicted one, in screen pixels. */
    private static native void penPredicted(float dx, float dy);

    // --- Storage ------------------------------------------------------------

    public static boolean hasAllFilesAccess() {
        return Build.VERSION.SDK_INT >= Build.VERSION_CODES.R && Environment.isExternalStorageManager();
    }

    public static String primaryStorage() {
        return Environment.getExternalStorageDirectory().getAbsolutePath();
    }

    public static void requestAllFilesAccess() {
        final Activity activity = QtNative.activity();
        if (activity == null || Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            return;
        }
        activity.runOnUiThread(() -> {
            try {
                activity.startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.fromParts("package", activity.getPackageName(), null)));
            } catch (Exception e) {
                Log.w(TAG, "No all-files page for this app, opening the list", e);
                try {
                    activity.startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                } catch (Exception e2) {
                    Log.e(TAG, "Cannot open all-files settings", e2);
                }
            }
        });
    }

    // --- Display and pen ----------------------------------------------------

    public static void configure(boolean highRefresh, boolean unbufferedPen, boolean predict) {
        sUnbufferedPen = unbufferedPen;
        sPredict = predict;
        final Activity activity = QtNative.activity();
        if (activity != null) {
            activity.runOnUiThread(() -> setHighRefresh(activity, highRefresh));
        }
    }

    private static void setHighRefresh(Activity activity, boolean highRefresh) {
        try {
            int modeId = 0; // 0 = let Android choose
            Display display = activity.getWindowManager().getDefaultDisplay();
            if (highRefresh) {
                Display.Mode current = display.getMode();
                Display.Mode best = current;
                for (Display.Mode mode : display.getSupportedModes()) {
                    if (mode.getPhysicalWidth() == current.getPhysicalWidth()
                            && mode.getPhysicalHeight() == current.getPhysicalHeight()
                            && mode.getRefreshRate() > best.getRefreshRate()) {
                        best = mode;
                    }
                }
                modeId = best.getModeId();
                Log.i(TAG, "Display: asking for " + best.getRefreshRate() + " Hz");
            }
            WindowManager.LayoutParams params = activity.getWindow().getAttributes();
            if (params.preferredDisplayModeId != modeId) {
                params.preferredDisplayModeId = modeId;
                activity.getWindow().setAttributes(params);
            }
        } catch (Exception e) {
            Log.e(TAG, "Cannot set the display mode", e);
        }
    }

    /**
     * Sees every touch and hover event before Qt does. Only observes: the event
     * is passed on unchanged, so painted strokes do not depend on this.
     */
    static void observeMotion(Activity activity, MotionEvent event) {
        if (!sUnbufferedPen && !sPredict) {
            return;
        }
        int tool = event.getToolType(0);
        if (tool != MotionEvent.TOOL_TYPE_STYLUS && tool != MotionEvent.TOOL_TYPE_ERASER) {
            return;
        }

        int action = event.getActionMasked();
        if (sUnbufferedPen && action == MotionEvent.ACTION_DOWN) {
            // Lasts until the pen is lifted; fingers stay buffered.
            activity.getWindow().getDecorView().requestUnbufferedDispatch(event);
        }
        if (sPredict) {
            predict(activity.getWindow().getDecorView(), event, action);
        }
    }

    private static void predict(View view, MotionEvent event, int action) {
        float dx = 0;
        float dy = 0;
        try {
            if (sPredictor == null) {
                sPredictor = MotionEventPredictor.newInstance(view);
            }
            sPredictor.record(event);
            if (action == MotionEvent.ACTION_MOVE) {
                MotionEvent predicted = sPredictor.predict();
                if (predicted != null) {
                    dx = predicted.getX() - event.getX();
                    dy = predicted.getY() - event.getY();
                    predicted.recycle();
                }
            }
            penPredicted(dx, dy);
        } catch (Exception | UnsatisfiedLinkError e) {
            Log.e(TAG, "Pen prediction failed, switching it off", e);
            sPredict = false;
        }
    }
}
