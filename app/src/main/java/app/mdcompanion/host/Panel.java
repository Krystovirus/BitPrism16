// SPDX-License-Identifier: GPL-3.0-only
package app.mdcompanion.host;

import android.annotation.SuppressLint;
import android.content.Context;
import android.view.Display;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

/** The surface of one screen, and the touches on it. */
@SuppressLint("ViewConstructor")
final class Panel extends SurfaceView implements SurfaceHolder.Callback {
    static final int MAIN = 0;
    static final int SECOND = 1;

    /** The panel whose surface each screen has. After quitting, Android can close the old windows once new ones are open. */
    private static final Panel[] current = new Panel[2];

    private final int screen;

    Panel(Context context, int screen) {
        super(context);
        this.screen = screen;
        getHolder().addCallback(this);
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {}

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        current[screen] = this;
        Display display = getDisplay();
        Native.surface(screen, holder.getSurface(), width, height, display == null ? null : SecondScreen.row(display, true));
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        if (current[screen] != this) return;
        current[screen] = null;
        Native.surface(screen, null, 0, 0, null);
    }

    @SuppressLint("ClickableViewAccessibility")
    @Override
    public boolean onTouchEvent(MotionEvent event) {
        int what = event.getActionMasked();
        boolean all = what == MotionEvent.ACTION_MOVE || what == MotionEvent.ACTION_CANCEL;
        if (what == MotionEvent.ACTION_POINTER_DOWN) what = MotionEvent.ACTION_DOWN;
        if (what == MotionEvent.ACTION_POINTER_UP) what = MotionEvent.ACTION_UP;
        if (what > MotionEvent.ACTION_CANCEL) return false;
        for (int i = all ? 0 : event.getActionIndex(); i < event.getPointerCount(); i++) {
            Native.touch(screen, event.getPointerId(i), what, event.getX(i), event.getY(i));
            if (!all) break;
        }
        return true;
    }

    static void hideBars(Window window) {
        WindowInsetsController bars = window.getInsetsController();
        if (bars == null) return;
        bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        bars.hide(WindowInsets.Type.systemBars());
    }

    /**
     * Requests the display mode of the current size nearest to 60 Hz, or no particular mode. This is for one window only:
     * the system's settings do not change.
     */
    static void refresh(Window window, Display display, boolean sixty) {
        int best = 0;
        if (sixty && display != null) {
            Display.Mode now = display.getMode();
            float bestGap = 2;
            for (Display.Mode mode : display.getSupportedModes()) {
                float gap = Math.abs(mode.getRefreshRate() - 60);
                if (gap < bestGap && mode.getPhysicalWidth() == now.getPhysicalWidth() && mode.getPhysicalHeight() == now.getPhysicalHeight()) {
                    bestGap = gap;
                    best = mode.getModeId();
                }
            }
        }
        WindowManager.LayoutParams wanted = window.getAttributes();
        if (wanted.preferredDisplayModeId == best) return;
        wanted.preferredDisplayModeId = best;
        window.setAttributes(wanted);
    }
}
