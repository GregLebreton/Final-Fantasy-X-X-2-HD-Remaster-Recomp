package com.ffxandroid.ggd;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.net.Uri;
import android.os.IBinder;
import android.os.PowerManager;

/** Copies the game files or builds a game (OnDevice) with a notification, so that it goes on with
 *  the screen off or another app in front. The start screen reads how far it is from the fields. */
public class BuildService extends Service {
    static final String FOLDER = "folder", GAME = "game", PLAY = "play";   /* PLAY: a folder to play from */
    private static final int ID = 1;

    static volatile boolean running;
    static volatile String title = "", text = "", problem = "";
    static volatile int thousandths;

    static void start(Context c, String key, String value) {
        if (running) return;
        running = true;
        OnDevice.stop = false;
        title = "";
        text = "Starting";
        problem = "";
        thousandths = 0;
        c.startForegroundService(new Intent(c, BuildService.class).putExtra(key, value));
    }

    private Notification note() {
        PendingIntent open = PendingIntent.getActivity(this, 0, new Intent(this, StartActivity.class), PendingIntent.FLAG_IMMUTABLE);
        return new Notification.Builder(this, "build").setSmallIcon(android.R.drawable.stat_sys_download).setContentTitle(title)
                .setContentText(text).setProgress(1000, thousandths, false).setOngoing(true).setOnlyAlertOnce(true).setContentIntent(open).build();
    }

    @Override
    public int onStartCommand(Intent in, int flags, int id) {
        NotificationManager nm = getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel("build", "Building the game", NotificationManager.IMPORTANCE_LOW));
        boolean play = in != null && in.getStringExtra(PLAY) != null;
        String from = in == null ? null : in.getStringExtra(play ? PLAY : FOLDER);
        Uri folder = from == null ? null : Uri.parse(from);
        Games.Game g = in == null || in.getStringExtra(GAME) == null ? null : Games.byExe(in.getStringExtra(GAME));
        title = g != null ? "Building " + g.title : play ? "Copying the small files" : "Copying your game files";
        startForeground(ID, note(), ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
        if (folder == null && g == null) { running = false; stopSelf(); return START_NOT_STICKY; }
        new Thread(() -> {
            PowerManager.WakeLock awake = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "ffx:build");
            awake.acquire(6 * 3600 * 1000L);
            long[] shown = { 0 };
            OnDevice.Progress p = (t, n) -> {
                text = t;
                thousandths = n;
                long now = android.os.SystemClock.elapsedRealtime();
                if (now - shown[0] > 2000) { shown[0] = now; nm.notify(ID, note()); }
            };
            try {
                if (g != null) OnDevice.build(this, g, p); else OnDevice.copy(this, folder, play, p);
            } catch (OnDevice.Problem e) {
                problem = e.getMessage();
            } catch (Exception e) {
                android.util.Log.w("ffx", "copy or build failed", e);
                problem = OnDevice.stop ? "Stopped." : e.getMessage() == null ? e.toString() : e.getMessage();
            } finally {
                awake.release();
                running = false;
                stopForeground(STOP_FOREGROUND_REMOVE);
                stopSelf();
            }
        }, "build").start();
        return START_NOT_STICKY;
    }

    /** Android ends this kind of service after some hours: stop cleanly; the next build goes on. */
    @Override
    public void onTimeout(int id, int type) { OnDevice.stop(); }

    @Override
    public IBinder onBind(Intent i) { return null; }
}
