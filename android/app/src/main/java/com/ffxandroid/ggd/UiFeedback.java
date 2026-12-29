package com.ffxandroid.ggd;

import android.content.Context;
import android.content.SharedPreferences;
import android.media.AudioManager;
import android.media.ToneGenerator;
import android.os.VibrationEffect;
import android.os.Vibrator;

/** Short vibrations and menu beeps for the start screen and the options menu.
 *  Nothing from the game: just small feedback when the player presses something.
 *  The beeps are generated on the spot, so no audio file is needed.
 *  Vibration requires the VIBRATE permission, already in AndroidManifest.xml. */
final class UiFeedback {
    private final Vibrator vib;
    private final ToneGenerator tone;
    private final SharedPreferences prefs;

    UiFeedback(Context c) {
        prefs = c.getSharedPreferences(StartActivity.PREFS, Context.MODE_PRIVATE);
        vib = (Vibrator) c.getSystemService(Context.VIBRATOR_SERVICE);
        tone = new ToneGenerator(AudioManager.STREAM_MUSIC, 80);
    }

    void release() { tone.release(); }

    private boolean on() { return prefs.getBoolean(StartActivity.UI_FEEDBACK, true); }

    /** A short tick when the player moves the cursor or changes a value. */
    void tick() {
        if (!on()) return;
        if (vib != null && vib.hasVibrator()) vib.vibrate(VibrationEffect.createOneShot(20, VibrationEffect.DEFAULT_AMPLITUDE));
        tone.startTone(ToneGenerator.TONE_CDMA_PIP, 60);
    }

    /** A confirmation when the player picks something or validates. */
    void pick() {
        if (!on()) return;
        if (vib != null && vib.hasVibrator()) vib.vibrate(VibrationEffect.createOneShot(35, VibrationEffect.DEFAULT_AMPLITUDE));
        tone.startTone(ToneGenerator.TONE_CDMA_ABBR_INTERCEPT, 80);
    }

    /** A denial when something cannot be done. */
    void deny() {
        if (!on()) return;
        if (vib != null && vib.hasVibrator()) vib.vibrate(VibrationEffect.createOneShot(50, VibrationEffect.DEFAULT_AMPLITUDE));
        tone.startTone(ToneGenerator.TONE_DTMF_0, 60);
    }

    /** A longer vibration when a game starts. */
    void start() {
        if (!on()) return;
        if (vib != null && vib.hasVibrator()) vib.vibrate(VibrationEffect.createOneShot(80, VibrationEffect.DEFAULT_AMPLITUDE));
        tone.startTone(ToneGenerator.TONE_DTMF_1, 90);
    }
}
