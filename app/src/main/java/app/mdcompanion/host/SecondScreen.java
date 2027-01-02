// SPDX-License-Identifier: GPL-3.0-only
package app.mdcompanion.host;

import android.app.Activity;
import android.app.Presentation;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.drawable.ColorDrawable;
import android.hardware.display.DisplayManager;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.Display;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.FrameLayout;
import java.util.HashSet;
import java.util.Set;

/** The window on the second screen, while there is one. Main thread only. */
final class SecondScreen implements DisplayManager.DisplayListener {
    private final Activity activity;
    private final DisplayManager displays;
    /** Screens on which Android refused to show a window. */
    private final Set<Integer> refused = new HashSet<>();
    private Presentation shown;
    private boolean started;

    SecondScreen(Activity activity) {
        this.activity = activity;
        displays = activity.getSystemService(DisplayManager.class);
    }

    void start() {
        started = true;
        displays.registerDisplayListener(this, null);
        update();
    }

    void stop() {
        started = false;
        displays.unregisterDisplayListener(this);
        update();
    }

    /** The screens, in the form that Native.second and Native.larger take. */
    static float[] list(DisplayManager displays, Set<Integer> refused) {
        Display[] all = displays.getDisplays();
        float[] out = new float[all.length * 7];
        int at = 0;
        for (Display d : all) {
            float[] one = row(d, !refused.contains(d.getDisplayId()));
            System.arraycopy(one, 0, out, at, one.length);
            at += one.length;
        }
        return out;
    }

    @SuppressWarnings("deprecation")
    static float[] row(Display d, boolean allowed) {
        DisplayMetrics m = new DisplayMetrics();
        d.getRealMetrics(m);
        boolean fit = allowed && d.isValid() && (d.getFlags() & Display.FLAG_PRIVATE) == 0;
        return new float[] {d.getDisplayId(), m.widthPixels, m.heightPixels, m.xdpi, m.ydpi, m.densityDpi,
            !fit ? 0 : d.getState() == Display.STATE_ON ? 2 : 1};
    }

    /** Shows, moves or closes the window, to match the setting and the screens as they are now. */
    void update() {
        int wanted = -1;
        if (started && MainActivity.secondWanted) {
            Display own = activity.getDisplay();
            wanted = Native.second(list(displays, refused), own == null ? Display.DEFAULT_DISPLAY : own.getDisplayId());
        }
        if (shown != null && shown.isShowing() && shown.getDisplay().getDisplayId() == wanted) {
            Panel.refresh(shown.getWindow(), shown.getDisplay(), MainActivity.sixty);
            return;
        }
        Presentation old = shown;
        shown = null;
        if (old != null) old.dismiss();
        Display display = wanted < 0 ? null : displays.getDisplay(wanted);
        if (display != null) open(display);
    }

    private void open(Display display) {
        try {
            Presentation p = new Presentation(activity, display);
            Window window = p.getWindow();
            // The game's window keeps the focus, and with it keys and controllers. Touches still arrive here.
            int flags = WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL;
            window.setFlags(flags, flags);
            // The device's default theme would leave a border.
            window.setBackgroundDrawable(new ColorDrawable(Color.BLACK));
            window.setDecorFitsSystemWindows(false);
            window.setNavigationBarContrastEnforced(false);
            FrameLayout box = new FrameLayout(p.getContext());
            box.addView(new Panel(p.getContext(), Panel.SECOND));
            // Keeps clear of a system bar if Android goes on showing one.
            box.setOnApplyWindowInsetsListener((view, insets) -> {
                Insets bars = insets.getInsets(WindowInsets.Type.systemBars());
                view.setPadding(bars.left, bars.top, bars.right, bars.bottom);
                return WindowInsets.CONSUMED;
            });
            p.setContentView(box);
            window.setLayout(WindowManager.LayoutParams.MATCH_PARENT, WindowManager.LayoutParams.MATCH_PARENT);
            Panel.refresh(window, display, MainActivity.sixty);
            p.setOnDismissListener(d -> {
                if (shown != d) return;
                // Android closes the window itself when the screen changes. It is shown again if the screen is still there.
                shown = null;
                activity.getWindow().getDecorView().post(this::update);
            });
            p.show();
            Panel.hideBars(window);
            shown = p;
        } catch (RuntimeException e) {
            refused.add(display.getDisplayId());
            Log.e("mdc", "not on the second screen: " + e.getClass().getSimpleName());
        }
    }

    @Override
    public void onDisplayAdded(int id) {
        update();
    }

    @Override
    public void onDisplayRemoved(int id) {
        refused.remove(id);
        update();
    }

    @Override
    public void onDisplayChanged(int id) {
        update();
    }
}
