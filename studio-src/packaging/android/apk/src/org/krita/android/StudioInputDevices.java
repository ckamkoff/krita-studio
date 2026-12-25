/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Krita Studio: what is connected to the tablet, for the automatic switch
 * between the touch and the desktop layout. Called from StudioInputMode.cpp.
 */
// This package, not our own: Krita's ProGuard rules keep org.krita.android only,
// and a class reached only from C++ would otherwise be stripped.
package org.krita.android;

import android.app.Activity;
import android.content.Context;
import android.content.res.Configuration;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.util.Log;
import android.view.InputDevice;

public final class StudioInputDevices {
    private static final String TAG = "krita.StudioInput";

    // Keep in sync with StudioInputMode::Hardware
    private static final int KEYBOARD = 1;
    private static final int MOUSE = 2;
    private static final int DESKTOP_MODE = 4;
    private static final int EXTERNAL_DISPLAY = 8;

    private StudioInputDevices() {}

    public static int query(Activity activity) {
        int flags = 0;
        try {
            Configuration config = activity.getResources().getConfiguration();

            // Folding the Book Cover keyboard away reports it as hidden.
            if (config.keyboard == Configuration.KEYBOARD_QWERTY
                    && config.hardKeyboardHidden == Configuration.HARDKEYBOARDHIDDEN_NO) {
                flags |= KEYBOARD;
            }
            if ((config.uiMode & Configuration.UI_MODE_TYPE_MASK) == Configuration.UI_MODE_TYPE_DESK
                    || isSamsungDex(config)) {
                flags |= DESKTOP_MODE;
            }
            if (hasMouse()) {
                flags |= MOUSE;
            }
            DisplayManager displays = (DisplayManager) activity.getSystemService(Context.DISPLAY_SERVICE);
            if (displays != null
                    && displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION).length > 0) {
                flags |= EXTERNAL_DISPLAY;
            }
        } catch (Exception e) {
            Log.e(TAG, "Could not read the connected devices", e);
        }
        return flags;
    }

    private static boolean hasMouse() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device == null || device.isVirtual()) {
                continue;
            }
            // The S Pen digitiser is built in and some firmware also calls it
            // a mouse; only something plugged in or paired counts.
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q && !device.isExternal()) {
                continue;
            }
            boolean mouse = device.supportsSource(InputDevice.SOURCE_MOUSE)
                    || device.supportsSource(InputDevice.SOURCE_TOUCHPAD);
            if (mouse && !device.supportsSource(InputDevice.SOURCE_STYLUS)) {
                return true;
            }
        }
        return false;
    }

    // Samsung's documented DeX check: two extra fields on Configuration.
    private static boolean isSamsungDex(Configuration config) {
        try {
            Class<?> c = config.getClass();
            return c.getField("SEM_DESKTOP_MODE_ENABLED").getInt(c)
                    == c.getField("semDesktopModeEnabled").getInt(config);
        } catch (NoSuchFieldException | IllegalAccessException | IllegalArgumentException e) {
            return false;
        }
    }
}
