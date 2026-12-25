/*
 * SPDX-FileCopyrightText: 2026 Krita Studio
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.InputEvent;
import android.view.MotionEvent;

import java.lang.reflect.Method;

/**
 * A pen for tests that behaves like an S Pen: it hovers before it touches and
 * reports 240 positions a second. "adb shell input stylus" does not hover.
 *
 * app_process -cp pen.dex / Pen hoverMs x1 y1 x2 y2 drawMs
 */
public final class Pen {
    private static final int STEP_MS = 4;

    private static Object sManager;
    private static Method sInject;

    public static void main(String[] args) throws Exception {
        int hoverMs = Integer.parseInt(args[0]);
        float x1 = Float.parseFloat(args[1]);
        float y1 = Float.parseFloat(args[2]);
        float x2 = Float.parseFloat(args[3]);
        float y2 = Float.parseFloat(args[4]);
        int drawMs = Integer.parseInt(args[5]);

        Class<?> manager = Class.forName("android.hardware.input.InputManagerGlobal"); // Android 14+
        sManager = manager.getMethod("getInstance").invoke(null);
        sInject = manager.getMethod("injectInputEvent", InputEvent.class, int.class);

        long start = SystemClock.uptimeMillis();
        if (hoverMs > 0) {
            send(MotionEvent.ACTION_HOVER_ENTER, start, x1 - 80, y1 - 80, 0);
            for (int t = STEP_MS; t < hoverMs; t += STEP_MS) {
                float rest = 80f * (hoverMs - t) / hoverMs;
                send(MotionEvent.ACTION_HOVER_MOVE, start, x1 - rest, y1 - rest, 0);
            }
            send(MotionEvent.ACTION_HOVER_EXIT, start, x1, y1, 0);
        }

        long down = SystemClock.uptimeMillis();
        send(MotionEvent.ACTION_DOWN, down, x1, y1, 0.3f);
        for (int t = STEP_MS; t < drawMs; t += STEP_MS) {
            float f = (float) t / drawMs;
            send(MotionEvent.ACTION_MOVE, down, x1 + (x2 - x1) * f, y1 + (y2 - y1) * f, 0.7f);
        }
        send(MotionEvent.ACTION_UP, down, x2, y2, 0);
    }

    private static void send(int action, long downTime, float x, float y, float pressure) throws Exception {
        MotionEvent.PointerProperties pointer = new MotionEvent.PointerProperties();
        pointer.id = 0;
        pointer.toolType = MotionEvent.TOOL_TYPE_STYLUS;
        MotionEvent.PointerCoords coords = new MotionEvent.PointerCoords();
        coords.x = x;
        coords.y = y;
        coords.pressure = pressure;
        coords.size = 1;
        MotionEvent event = MotionEvent.obtain(downTime, SystemClock.uptimeMillis(), action, 1,
                new MotionEvent.PointerProperties[] {pointer}, new MotionEvent.PointerCoords[] {coords},
                0, 0, 1, 1, 0, 0, InputDevice.SOURCE_TOUCHSCREEN | InputDevice.SOURCE_STYLUS, 0);
        sInject.invoke(sManager, event, 0 /* don't wait */);
        event.recycle();
        Thread.sleep(STEP_MS);
    }
}
