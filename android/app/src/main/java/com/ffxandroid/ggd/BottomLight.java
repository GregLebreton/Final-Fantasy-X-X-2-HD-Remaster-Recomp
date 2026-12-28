package com.ffxandroid.ggd;

import android.content.Context;
import android.content.SharedPreferences;
import android.view.Window;
import android.view.WindowManager;

/** The bottom screen's own brightness, asked for by the window shown there (the start screen's or
 *  the companion panel's), and in a game its dimming while nobody uses it. The Thor's setting is
 *  not touched: it is back when the window goes. */
final class BottomLight {
    static final String KEY = "bottom_light", IDLE = "bottom_idle";   /* percent, 0 as the Thor is set; seconds, 0 never */
    static final int[] LEVELS = { 0, 100, 75, 50, 25, 10 }, IDLES = { 0, 30, 60, 180 };

    static int chosen(Context c) { return c.getSharedPreferences(StartActivity.PREFS, Context.MODE_PRIVATE).getInt(KEY, 0); }

    static void apply(Window w, int percent) { apply(w, percent <= 0 ? WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE : percent / 100f); }

    private static void apply(Window w, float to) {
        WindowManager.LayoutParams a = w.getAttributes();
        a.screenBrightness = to;
        w.setAttributes(a);
    }

    private final Window w;
    private final int light, idle;
    private final float low;
    private long used, asked;
    private int asks;
    private boolean dim;

    BottomLight(Window w, Context c, long now) {
        this.w = w;
        SharedPreferences p = c.getSharedPreferences(StartActivity.PREFS, Context.MODE_PRIVATE);
        light = p.getInt(KEY, 0);
        idle = p.getInt(IDLE, 0) * 1000;
        int thor = 100;   /* never brighter than the Thor is set to */
        try { thor = android.provider.Settings.System.getInt(c.getContentResolver(), "dual_screen_brightness_level", 100); }
        catch (RuntimeException e) { /* another device */ }
        low = Math.max(0.01f, Math.min(0.05f, (light > 0 ? light : thor) / 200f));
        used = asked = now;
    }

    /** The game came up or came back. Android drops what is asked for while a game's window opens,
     *  and a request like the last one is not passed on: ask a few times, each a hair different. */
    void again(long now) { asks = 0; used = asked = now; }

    /** Someone or something needs the screen. True when it was dark until now. */
    boolean use(long now) {
        used = now;
        if (!dim) return false;
        dim = false;
        ask(now);
        return true;
    }

    /** With every drawing of the panel; busy: a fight, or news to show. */
    void tick(long now, boolean busy) {
        if (busy) use(now);
        else if (idle > 0 && !dim && now - used > idle) { dim = true; ask(now); }
        if (asks < 3 && now - asked > 1500L << asks) { asks++; if (light > 0 || dim) ask(now); }
    }

    private void ask(long now) {
        asked = now;
        float to = dim ? low : light / 100f;
        float ask = to <= 0 ? WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE : (asks & 1) != 0 ? to - 0.004f : to;
        android.util.Log.i("ffx", "bottom screen brightness: " + ask);
        /* not from inside a drawing (tick): the window manager would not hear of it */
        new android.os.Handler(android.os.Looper.getMainLooper()).post(() -> apply(w, ask));
    }
}
