package com.ffxandroid.ggd;

import android.content.Context;
import android.content.SharedPreferences;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;

import com.google.zxing.BarcodeFormat;
import com.google.zxing.common.BitMatrix;
import com.google.zxing.qrcode.QRCodeWriter;

import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.Map;
import java.util.List;
import java.util.Set;
import java.util.TreeMap;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.TimeUnit;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

import in.dragonbra.javasteam.base.ClientMsgProtobuf;
import in.dragonbra.javasteam.base.IPacketMsg;
import in.dragonbra.javasteam.enums.EMsg;
import in.dragonbra.javasteam.enums.EResult;
import in.dragonbra.javasteam.protobufs.steamclient.SteammessagesClientserverUserstats.CMsgClientStoreUserStats2;
import in.dragonbra.javasteam.protobufs.steamclient.SteammessagesClientserverUserstats.CMsgClientStoreUserStatsResponse;
import in.dragonbra.javasteam.steam.authentication.AuthPollResult;
import in.dragonbra.javasteam.steam.authentication.AuthSessionDetails;
import in.dragonbra.javasteam.steam.authentication.QrAuthSession;
import in.dragonbra.javasteam.steam.authentication.SteamAuthentication;
import in.dragonbra.javasteam.steam.handlers.ClientMsgHandler;
import in.dragonbra.javasteam.steam.handlers.steamuser.LogOnDetails;
import in.dragonbra.javasteam.steam.handlers.steamuser.SteamUser;
import in.dragonbra.javasteam.steam.handlers.steamuser.callback.LoggedOnCallback;
import in.dragonbra.javasteam.steam.handlers.steamuserstats.Stats;
import in.dragonbra.javasteam.steam.handlers.steamuserstats.SteamUserStats;
import in.dragonbra.javasteam.steam.handlers.steamuserstats.callback.UserStatsCallback;
import in.dragonbra.javasteam.steam.steamclient.SteamClient;
import in.dragonbra.javasteam.steam.steamclient.callbackmgr.CallbackManager;
import in.dragonbra.javasteam.steam.steamclient.callbacks.ConnectedCallback;
import in.dragonbra.javasteam.steam.steamclient.callbacks.DisconnectedCallback;
import in.dragonbra.javasteam.types.KeyValue;
import in.dragonbra.javasteam.types.SteamID;

/** The player's own Steam account: signing in with the code their phone's Steam app scans, and
 *  giving it the achievements the games say they earned here.
 *
 *  Nothing is sent until the player turns sending on, after seeing what the first time would unlock.
 *  An achievement is only ever added: what the account has is read first and kept. The password is
 *  never seen here; what is kept is Steam's sign-in token, encrypted with a key of this device. */
final class SteamLink {
    private static final int APP = 359870;   /* FINAL FANTASY X/X-2 HD Remaster: both games' list */
    private static final String PREFS = "steam", ACCOUNT = "account", TOKEN = "token", SEND = "send2", KEY = "steam-token";

    /** What Steam and this device have. */
    static final class Look {
        final Set<String> onSteam = new HashSet<>();
        final List<String> missing = new ArrayList<>();   /* earned here, not there yet, and can be given */
    }

    static final class Problem extends Exception { Problem(String s) { super(s); } }

    interface Code { void show(boolean[][] squares); }

    private static SharedPreferences prefs(Context c) { return c.getSharedPreferences(PREFS, Context.MODE_PRIVATE); }
    static String account(Context c) { return prefs(c).getString(TOKEN, "").isEmpty() ? "" : prefs(c).getString(ACCOUNT, ""); }
    static boolean sending(Context c) { return !account(c).isEmpty() && prefs(c).getBoolean(SEND, false); }
    static void sending(Context c, boolean on) { prefs(c).edit().putBoolean(SEND, on).apply(); }
    static void signOut(Context c) { prefs(c).edit().clear().apply(); }

    // ---------------------------------------------------------------- the token

    private static SecretKey key() throws Exception {
        KeyStore ks = KeyStore.getInstance("AndroidKeyStore");
        ks.load(null);
        if (ks.getKey(KEY, null) instanceof SecretKey) return (SecretKey) ks.getKey(KEY, null);
        KeyGenerator g = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
        g.init(new KeyGenParameterSpec.Builder(KEY, KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build());
        return g.generateKey();
    }

    private static void keep(Context c, String account, String token) throws Exception {
        Cipher x = Cipher.getInstance("AES/GCM/NoPadding");
        x.init(Cipher.ENCRYPT_MODE, key());
        String t = Base64.encodeToString(x.getIV(), Base64.NO_WRAP) + ":" + Base64.encodeToString(x.doFinal(token.getBytes(StandardCharsets.UTF_8)), Base64.NO_WRAP);
        prefs(c).edit().putString(ACCOUNT, account).putString(TOKEN, t).putBoolean(SEND, false).apply();
    }

    private static String token(Context c) throws Problem {
        try {
            String[] p = prefs(c).getString(TOKEN, "").split(":");
            Cipher x = Cipher.getInstance("AES/GCM/NoPadding");
            x.init(Cipher.DECRYPT_MODE, key(), new GCMParameterSpec(128, Base64.decode(p[0], Base64.NO_WRAP)));
            return new String(x.doFinal(Base64.decode(p[1], Base64.NO_WRAP)), StandardCharsets.UTF_8);
        } catch (Exception e) { throw new Problem("Sign in to Steam again"); }
    }

    // ---------------------------------------------------------------- the connection

    /** Steam's answer to a store, which the library has no handler for. */
    private static final class Stored extends ClientMsgHandler {
        final CompletableFuture<CMsgClientStoreUserStatsResponse.Builder> answer = new CompletableFuture<>();
        @Override public void handleMsg(IPacketMsg m) {
            if (m.getMsgType() != EMsg.ClientStoreUserStatsResponse) return;
            ClientMsgProtobuf<CMsgClientStoreUserStatsResponse.Builder> r = new ClientMsgProtobuf<>(CMsgClientStoreUserStatsResponse.class, m);
            answer.complete(r.getBody());
        }
    }

    private static final class Line implements AutoCloseable {
        final SteamClient client;
        final Stored stored = new Stored();
        final CompletableFuture<Boolean> up = new CompletableFuture<>(), down = new CompletableFuture<>();
        final CompletableFuture<LoggedOnCallback> on = new CompletableFuture<>();
        volatile boolean open = true;

        Line() throws Problem {
            /* Android's own "BC" provider lacks what the library asks it for */
            java.security.Security.removeProvider("BC");
            java.security.Security.addProvider(new org.bouncycastle.jce.provider.BouncyCastleProvider());
            client = new SteamClient();
            client.addHandler(stored);
            CallbackManager m = new CallbackManager(client);
            m.subscribe(ConnectedCallback.class, x -> up.complete(true));
            m.subscribe(LoggedOnCallback.class, on::complete);
            m.subscribe(DisconnectedCallback.class, x -> {
                Exception gone = new java.io.IOException("Steam closed the connection");
                down.complete(true); up.completeExceptionally(gone); on.completeExceptionally(gone); stored.answer.completeExceptionally(gone);
            });
            Thread t = new Thread(() -> { while (open) try { m.runWaitCallbacks(300L); } catch (RuntimeException e) { android.util.Log.w("ffx", "steam: " + e); } }, "steam");
            t.setDaemon(true);
            t.start();
            client.connect();
            try { up.get(25, TimeUnit.SECONDS); }
            catch (Exception e) { close(); throw new Problem("Could not reach Steam. Is the Wi-Fi on?"); }
        }

        void logOn(Context c) throws Problem {
            LogOnDetails d = new LogOnDetails();
            d.setUsername(prefs(c).getString(ACCOUNT, ""));
            d.setAccessToken(token(c));
            d.setShouldRememberPassword(true);
            d.setLoginID(0x0FF10002);   /* its own, so a Steam client at home stays signed in */
            client.getHandler(SteamUser.class).logOn(d);
            EResult r;
            try { r = on.get(30, TimeUnit.SECONDS).getResult(); } catch (Exception e) { throw new Problem("Steam did not answer. Try again later"); }
            if (r == EResult.OK) return;
            if (r == EResult.InvalidPassword || r == EResult.AccessDenied || r == EResult.Expired || r == EResult.Revoked) {
                signOut(c);
                throw new Problem("Steam wants you to sign in again");
            }
            throw new Problem("Steam said no: " + r);
        }

        @Override public void close() {
            try { if (on.isDone() && !on.isCompletedExceptionally()) client.getHandler(SteamUser.class).logOff(); client.disconnect(); } catch (RuntimeException e) { /* gone already */ }
            try { down.get(3, TimeUnit.SECONDS); } catch (Exception e) { /* no matter */ }
            open = false;
        }
    }

    // ---------------------------------------------------------------- signing in

    /** Shows codes until one is scanned and approved, or stop says so (then false). Steam lets go of
     *  a line that has not signed in after a minute: a new line and code take its place. */
    static boolean signIn(Context c, Code code, java.util.function.BooleanSupplier stop) throws Problem {
        for (int go = 0; go < 15 && !stop.getAsBoolean(); go++) {
            try (Line l = new Line()) {
                AuthSessionDetails d = new AuthSessionDetails();
                d.deviceFriendlyName = android.os.Build.MODEL + " (FFX/X-2)";
                d.persistentSession = true;
                QrAuthSession s = new SteamAuthentication(l.client).beginAuthSessionViaQR(d).get(20, TimeUnit.SECONDS);
                s.setChallengeUrlChanged(x -> code.show(squares(x.getChallengeUrl())));
                code.show(squares(s.getChallengeUrl()));
                CompletableFuture<AuthPollResult> done = s.pollingWaitForResult();
                while (!stop.getAsBoolean() && !l.down.isDone()) {
                    try {
                        AuthPollResult r = done.get(500, TimeUnit.MILLISECONDS);
                        keep(c, r.getAccountName(), r.getRefreshToken());
                        return true;
                    } catch (java.util.concurrent.TimeoutException e) { /* not yet */ }
                }
                done.cancel(true);
            } catch (Problem e) { throw e; }
            catch (Exception e) { android.util.Log.w("ffx", "steam sign-in: " + e.getClass().getSimpleName()); }
        }
        if (stop.getAsBoolean()) return false;
        throw new Problem("The code was not scanned. Try again");
    }

    private static boolean[][] squares(String url) {
        try {
            BitMatrix m = new QRCodeWriter().encode(url, BarcodeFormat.QR_CODE, 0, 0);
            boolean[][] r = new boolean[m.getHeight()][m.getWidth()];
            for (int y = 0; y < r.length; y++) for (int x = 0; x < r[y].length; x++) r[y][x] = m.get(x, y);
            return r;
        } catch (com.google.zxing.WriterException e) { return new boolean[0][0]; }
    }

    // ---------------------------------------------------------------- achievements

    /** Where Steam keeps each achievement: name -> { stat, bit, permission }. The bit is the entry's own key;
     *  an entry without a proper one, or a place used twice, stops everything. */
    static Map<String, int[]> places(KeyValue schema) throws Problem {
        Map<String, int[]> out = new TreeMap<>();
        Set<Integer> used = new HashSet<>();
        for (KeyValue stat : schema.get("stats").getChildren())
            for (KeyValue b : stat.get("bits").getChildren()) {
                String name = b.get("name").getValue();
                if (name == null || Achievements.byName(name) == null) continue;
                int id, bit;
                try { id = Integer.parseInt(stat.getName()); bit = Integer.parseInt(b.getName()); }
                catch (NumberFormatException e) { throw new Problem("Steam's list could not be read"); }
                if (bit < 0 || bit > 31 || !used.add(id * 32 + bit) || out.put(name, new int[] { id, bit, b.get("permission").asInteger(0) }) != null)
                    throw new Problem("Steam's list could not be read");
            }
        return out;
    }

    /** What the account has and what it could be given; with give, gives it (only if sending is on). */
    static synchronized Look sync(Context c, boolean give) throws Problem {
        Set<String> here = new HashSet<>();
        for (Games.Game g : Games.ALL) here.addAll(Achievements.earned(c, g).keySet());
        try (Line l = new Line()) {
            l.logOn(c);
            SteamID me = l.client.getSteamID();
            UserStatsCallback u;
            try { u = l.client.getHandler(SteamUserStats.class).getUserStats(APP, me).toFuture().get(30, TimeUnit.SECONDS); }
            catch (Exception e) { throw new Problem("Steam did not answer. Try again later"); }
            if (u.getResult() != EResult.OK) throw new Problem("Steam has no FFX/X-2 for this account (" + u.getResult() + ")");
            TreeMap<Integer, Integer> now = new TreeMap<>(), to = new TreeMap<>();
            for (Stats s : u.getStats()) now.put(s.getStatId(), s.getStatValue());
            Look r = new Look();
            Map<String, int[]> places = places(u.getSchemaKeyValues());
            int known = places.size();
            for (Map.Entry<String, int[]> e : places.entrySet()) {
                int id = e.getValue()[0], bit = 1 << e.getValue()[1], value = now.getOrDefault(id, 0);
                if ((value & bit) != 0) { r.onSteam.add(e.getKey()); continue; }
                if (!here.contains(e.getKey()) || e.getValue()[2] != 0) continue;   /* others only Steam's servers can give */
                r.missing.add(e.getKey());
                to.put(id, to.getOrDefault(id, value) | bit);
            }
            if (known != Achievements.count()) throw new Problem("Steam's list could not be read");
            android.util.Log.i("ffx", "steam: " + known + " known, " + r.onSteam.size() + " there, " + r.missing.size() + " to give");
            if (!give || !sending(c) || to.isEmpty()) return r;
            ClientMsgProtobuf<CMsgClientStoreUserStats2.Builder> m = new ClientMsgProtobuf<>(CMsgClientStoreUserStats2.class, EMsg.ClientStoreUserStats2);
            m.getBody().setGameId(APP).setSettorSteamId(me.convertToUInt64()).setSetteeSteamId(me.convertToUInt64())
                    .setCrcStats(u.getCrcStats()).setExplicitReset(false);
            to.forEach((id, v) -> m.getBody().addStats(CMsgClientStoreUserStats2.Stats.newBuilder().setStatId(id).setStatValue(v)));
            l.client.send(m);
            CMsgClientStoreUserStatsResponse.Builder a;
            try { a = l.stored.answer.get(30, TimeUnit.SECONDS); } catch (Exception e) { throw new Problem("Steam did not say if it took them. They will be tried again"); }
            android.util.Log.i("ffx", "steam: store " + EResult.from(a.getEresult()) + ", refused " + a.getStatsFailedValidationCount());
            if (EResult.from(a.getEresult()) != EResult.OK || a.getStatsFailedValidationCount() > 0) throw new Problem("Steam did not take them (" + EResult.from(a.getEresult()) + ")");
            /* "OK" only says Steam took the numbers: read them back */
            UserStatsCallback v;
            try { v = l.client.getHandler(SteamUserStats.class).getUserStats(APP, me).toFuture().get(30, TimeUnit.SECONDS); }
            catch (Exception e) { throw new Problem("Steam took them, but could not be asked again"); }
            Map<Integer, Integer> after = new TreeMap<>();
            for (Stats x : v.getStats()) after.put(x.getStatId(), x.getStatValue());
            boolean same = v.getResult() == EResult.OK;
            for (Map.Entry<Integer, Integer> e : to.entrySet()) same &= e.getValue().equals(after.get(e.getKey()));
            android.util.Log.i("ffx", "steam: read back " + (same ? "the same" : "DIFFERENT") + " " + r.missing);
            if (!same) { sending(c, false); throw new Problem("Steam shows something else than was sent. Sending is now off"); }
            r.onSteam.addAll(r.missing);
            return r;
        }
    }

    private static volatile boolean busy, again;

    /** Gives what is new, out of the way, if sending is on; what cannot go now goes the next time. */
    static void later(Context any) {
        final Context c = any.getApplicationContext();
        if (!sending(c)) return;
        again = true;
        if (busy) return;
        busy = true;
        Thread t = new Thread(() -> {
            try { while (again) { again = false; sync(c, true); } }
            catch (Problem e) { android.util.Log.w("ffx", "steam: " + e.getMessage()); }
            catch (Throwable e) { android.util.Log.w("ffx", "steam: " + e.getClass().getSimpleName()); }
            finally { busy = false; }
        }, "steam-give");
        t.setPriority(Thread.MIN_PRIORITY);
        t.setDaemon(true);
        t.start();
    }

    private SteamLink() {}
}
