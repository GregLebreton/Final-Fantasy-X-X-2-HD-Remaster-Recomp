package com.ffxandroid.ggd;

import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Locale;
import java.util.Set;

/**
 * The public app's own updates, from its releases on GitHub. It asks for the list of releases (a plain
 * request: no name, account, save or game data goes with it), and with the player's yes downloads the
 * newer APK, checks it and hands it to Android, which asks the player again before it installs.
 *
 * An APK is only handed on when it comes from the project's own release page, has the size and SHA-256
 * GitHub states, is this same app signed with the same key, and is newer.
 */
final class Updater {
    static final boolean ON = BuildConfig.ON_DEVICE && !BuildConfig.FOLDER_TEST;
    static final String AUTO = "update_check";   /* look when the app opens; on unless switched off */

    enum State { IDLE, LOOKING, NEWEST, FOUND, LOADING, INSTALLING }

    static volatile State state = State.IDLE;
    /** What went wrong last, for the player; empty when nothing did. */
    static volatile String problem = "";
    static volatile String version = "", page = "";
    static volatile long size, got;
    private static volatile String url = "", sha = "";
    private static volatile boolean stop;
    private static boolean looked;
    private static Runnable changed;
    private static final Handler main = new Handler(Looper.getMainLooper());

    private Updater() {}

    /** Who is told, on the main thread, when the state changes; null for nobody. */
    static void listen(Runnable r) { changed = r; }

    private static void set(State s, String why) {
        problem = why;
        state = s;
        main.post(() -> { if (changed != null) changed.run(); });
    }

    private static boolean busy() { return state == State.LOOKING || state == State.LOADING || state == State.INSTALLING; }

    /** Look for a newer release: once each time the app is started, or when asked by hand. Without a
     *  network the one at the start says nothing. */
    static synchronized void look(Context c, boolean byHand) {
        if (!BuildConfig.ON_DEVICE || busy() || !byHand && looked) return;
        looked = true;
        final State before = state;
        set(State.LOOKING, "");
        new Thread(() -> {
            try {
                find(new JSONArray(read(BuildConfig.UPDATE_FEED)));
            } catch (Exception e) {
                Log.i("ffx", "update: not looked, " + e);
                set(before == State.FOUND ? State.FOUND : State.IDLE, byHand ? "Could not reach GitHub. Check your connection and try again." : "");
            }
        }, "update-look").start();
    }

    private static HttpURLConnection open(String from) throws IOException {
        HttpURLConnection h = (HttpURLConnection) new URL(from).openConnection();
        h.setConnectTimeout(10000);
        h.setReadTimeout(20000);
        h.setRequestProperty("User-Agent", "ffx-recomp");
        if (h.getResponseCode() != 200) {
            int code = h.getResponseCode();
            h.disconnect();
            throw new IOException("answer " + code);
        }
        return h;
    }

    private static String read(String from) throws IOException {
        HttpURLConnection h = open(from);
        try (InputStream in = h.getInputStream()) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] b = new byte[16384];
            for (int n; (n = in.read(b)) > 0; ) {
                out.write(b, 0, n);
                if (out.size() > 4 << 20) throw new IOException("answer too long");
            }
            return out.toString("UTF-8");
        } finally { h.disconnect(); }
    }

    /** The newest release that is newer than this app and has an APK of the project's. */
    private static void find(JSONArray releases) {
        String best = BuildConfig.VERSION_NAME;
        boolean found = false;
        for (int i = 0; i < releases.length(); i++) {
            JSONObject r = releases.optJSONObject(i);
            if (r == null || r.optBoolean("draft")) continue;
            String tag = r.optString("tag_name");
            String v = tag.startsWith("v") ? tag.substring(1) : tag;
            if (!newer(v, best)) continue;
            JSONArray files = r.optJSONArray("assets");
            for (int k = 0; files != null && k < files.length(); k++) {
                JSONObject f = files.optJSONObject(k);
                if (f == null) continue;
                String at = f.optString("browser_download_url"), d = f.optString("digest").toLowerCase(Locale.ROOT);
                if (!at.startsWith(BuildConfig.UPDATE_FILES) || !at.endsWith("-android-arm64.apk") || !d.matches("sha256:[0-9a-f]{64}")) continue;
                long n = f.optLong("size");
                if (n <= 0 || n > 1L << 30) continue;
                best = version = v;
                url = at;
                sha = d.substring(7);
                size = n;
                page = r.optString("html_url");
                found = true;
                break;
            }
        }
        Log.i("ffx", "update: " + (found ? version + " is out" : "nothing newer than " + BuildConfig.VERSION_NAME));
        set(found ? State.FOUND : State.NEWEST, "");
    }

    /** a is a later version than b, number by number ("0.1.10" after "0.1.9"); false if a is no plain version. */
    static boolean newer(String a, String b) {
        if (!a.matches("\\d{1,6}(\\.\\d{1,6}){0,3}") || !b.matches("\\d{1,6}(\\.\\d{1,6}){0,3}")) return false;
        String[] x = a.split("\\."), y = b.split("\\.");
        for (int i = 0; i < Math.max(x.length, y.length); i++) {
            int p = i < x.length ? Integer.parseInt(x[i]) : 0, q = i < y.length ? Integer.parseInt(y[i]) : 0;
            if (p != q) return p > q;
        }
        return false;
    }

    private static File file(Context c) { return new File(c.getCacheDir(), "update.apk"); }

    static void cancel() { stop = true; }

    /** Download what look() found, check it, and ask Android to install it. */
    static synchronized void load(Context context) {
        if (state != State.FOUND) return;
        final Context c = context.getApplicationContext();
        stop = false;
        got = 0;
        set(State.LOADING, "");
        new Thread(() -> {
            File apk = file(c);
            try {
                if (c.getCacheDir().getUsableSpace() < 3 * size + (200L << 20)) throw new Told("There is not enough free space for the update.");
                download(apk);
                check(c, apk);
                set(State.INSTALLING, "");
                install(c, apk);
            } catch (Told e) {
                Log.w("ffx", "update: " + e.getMessage());
                set(State.FOUND, e.getMessage());
            } catch (Exception e) {
                Log.w("ffx", "update failed", e);
                set(State.FOUND, stop ? "" : "The download did not finish. Check your connection and try again.");
            } finally {
                apk.delete();   /* Android has its own copy by now */
            }
        }, "update-load").start();
    }

    /** A failure in words for the player. */
    private static final class Told extends Exception { Told(String s) { super(s); } }

    private static void download(File to) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        HttpURLConnection h = open(url);
        try (InputStream in = h.getInputStream(); OutputStream out = new FileOutputStream(to)) {
            byte[] b = new byte[1 << 16];
            for (int n; (n = in.read(b)) > 0; ) {
                if (stop) throw new IOException("stopped");
                if (got + n > size) throw new Told("The download is not the file GitHub lists, so it was thrown away.");
                out.write(b, 0, n);
                md.update(b, 0, n);
                got += n;
            }
        } finally { h.disconnect(); }
        if (got != size) throw new IOException("got " + got + " of " + size);
        StringBuilder s = new StringBuilder();
        for (byte x : md.digest()) s.append(String.format(Locale.ROOT, "%02x", x));
        if (!s.toString().equals(sha)) throw new Told("The download is not the file GitHub lists, so it was thrown away.");
    }

    private static Set<Signature> signers(PackageInfo p) {
        Signature[] s = p == null || p.signingInfo == null ? null : p.signingInfo.getApkContentsSigners();
        return s == null ? new HashSet<>() : new HashSet<>(Arrays.asList(s));
    }

    private static void check(Context c, File apk) throws Exception {
        PackageManager pm = c.getPackageManager();
        PackageInfo now = pm.getPackageInfo(c.getPackageName(), PackageManager.GET_SIGNING_CERTIFICATES),
                next = pm.getPackageArchiveInfo(apk.getPath(), PackageManager.GET_SIGNING_CERTIFICATES);
        if (next == null || !c.getPackageName().equals(next.packageName) || signers(next).isEmpty() || !signers(next).equals(signers(now)))
            throw new Told("The download is not signed by the maker of this app, so it was thrown away.");
        if (next.getLongVersionCode() <= now.getLongVersionCode()) throw new Told("The download is not newer than this app.");
    }

    private static void install(Context c, File apk) throws Exception {
        PackageInstaller pi = c.getPackageManager().getPackageInstaller();
        PackageInstaller.SessionParams p = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        p.setAppPackageName(c.getPackageName());
        p.setSize(apk.length());
        int id = pi.createSession(p);
        try (PackageInstaller.Session s = pi.openSession(id)) {
            try (InputStream in = new FileInputStream(apk); OutputStream out = s.openWrite("update", 0, apk.length())) {
                byte[] b = new byte[1 << 16];
                for (int n; (n = in.read(b)) > 0; ) out.write(b, 0, n);
                s.fsync(out);
            }
            int flags = PendingIntent.FLAG_UPDATE_CURRENT | (android.os.Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0);
            s.commit(PendingIntent.getBroadcast(c, id, new Intent(c, Answer.class), flags).getIntentSender());
        } catch (Exception e) {
            try { pi.abandonSession(id); } catch (Exception gone) { /* already closed */ }
            throw e;
        }
    }

    /** What Android says about the installation: first that the player has to agree, then how it ended
     *  (not when it worked: the app is closed and replaced). */
    public static final class Answer extends BroadcastReceiver {
        @Override public void onReceive(Context c, Intent i) {
            int s = i.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
            if (s == PackageInstaller.STATUS_PENDING_USER_ACTION) {
                Intent ask = i.getParcelableExtra(Intent.EXTRA_INTENT);
                if (ask != null) c.startActivity(ask.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
                return;
            }
            if (s == PackageInstaller.STATUS_SUCCESS) return;
            Log.w("ffx", "update: not installed, " + s + " " + i.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE));
            set(version.isEmpty() ? State.IDLE : State.FOUND, s == PackageInstaller.STATUS_FAILURE_ABORTED ? "The update was not installed."
                    : s == PackageInstaller.STATUS_FAILURE_STORAGE ? "There is not enough free space for the update."
                    : "Android could not install the update.");
        }
    }
}
