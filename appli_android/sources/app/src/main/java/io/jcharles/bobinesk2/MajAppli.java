package io.jcharles.bobinesk2;

// Mise à jour automatique de l'appli : elle lit mises_a_jour/version.json sur GitHub.
// Si une version plus récente existe : notification (une fois par version) et, appli ouverte,
// une fenêtre « Installer ». L'APK est téléchargé puis Android demande de confirmer l'installation.

import android.app.Activity;
import android.app.AlertDialog;
import android.app.DownloadManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;
import android.widget.Toast;

import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;

public class MajAppli {
    static final String BASE = "https://raw.githubusercontent.com/jcab41-sys/RFID_K2_Bobines/main/mises_a_jour/";

    static int versionInstallee(Context c) {
        try { return c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionCode; } catch (Exception e) { return 0; }
    }

    /** Renvoie la partie « appli » de version.json si elle est plus récente que l'appli installée, sinon null. */
    static JSONObject plusRecente(Context c) {
        try {
            HttpURLConnection h = (HttpURLConnection) new URL(BASE + "version.json?t=" + System.currentTimeMillis()).openConnection();
            h.setConnectTimeout(6000); h.setReadTimeout(8000); h.setUseCaches(false);
            if (h.getResponseCode() != 200) return null;
            StringBuilder sb = new StringBuilder();
            BufferedReader r = new BufferedReader(new InputStreamReader(h.getInputStream(), "UTF-8"));
            for (String l; (l = r.readLine()) != null; ) sb.append(l);
            r.close(); h.disconnect();
            JSONObject a = new JSONObject(sb.toString()).getJSONObject("appli");
            return a.optInt("code") > versionInstallee(c) ? a : null;
        } catch (Exception e) { return null; }
    }

    /** En arrière-plan (tâche périodique) : notification une seule fois par nouvelle version. */
    static void verifierEtNotifier(Context c) {
        SharedPreferences sp = c.getSharedPreferences(MainActivity.PREFS, Context.MODE_PRIVATE);
        if (System.currentTimeMillis() - sp.getLong("majVue", 0) < 3L * 3600 * 1000) return;
        sp.edit().putLong("majVue", System.currentTimeMillis()).apply();
        JSONObject a = plusRecente(c);
        if (a == null || sp.getInt("majNotifiee", 0) == a.optInt("code")) return;
        sp.edit().putInt("majNotifiee", a.optInt("code")).apply();
        AlerteJob.canal(c);
        AlerteJob.notifier(c, 4242, "Nouvelle version de l'appli : " + a.optString("nom"),
                "Ouvre Bobines K2 pour l'installer. " + a.optString("notes"));
    }

    /** Appli ouverte : vérifie (au plus une fois par heure) et propose l'installation. */
    static void verifierAuDemarrage(Activity act) {
        SharedPreferences sp = act.getSharedPreferences(MainActivity.PREFS, Context.MODE_PRIVATE);
        if (System.currentTimeMillis() - sp.getLong("majOuv", 0) < 3600 * 1000) return;
        sp.edit().putLong("majOuv", System.currentTimeMillis()).apply();
        new Thread(() -> {
            JSONObject a = plusRecente(act);
            if (a == null) return;
            act.runOnUiThread(() -> {
                if (act.isFinishing()) return;
                new AlertDialog.Builder(act)
                        .setTitle("Nouvelle version de l'appli : " + a.optString("nom"))
                        .setMessage(a.optString("notes", "Améliorations et corrections.") + "\n\nTes bobines et réglages sont gardés.")
                        .setPositiveButton("Installer", (d, w) -> installer(act, a))
                        .setNegativeButton("Plus tard", null)
                        .show();
            });
        }).start();
    }

    static void installer(Activity act, JSONObject a) {
        if (Build.VERSION.SDK_INT >= 26 && !act.getPackageManager().canRequestPackageInstalls()) {
            Toast.makeText(act, "Autorise « Bobines K2 » à installer des applis, puis reviens : la mise à jour te sera proposée à nouveau.", Toast.LENGTH_LONG).show();
            act.getSharedPreferences(MainActivity.PREFS, Context.MODE_PRIVATE).edit().putLong("majOuv", 0).apply();
            act.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + act.getPackageName())));
            return;
        }
        DownloadManager dm = (DownloadManager) act.getSystemService(Context.DOWNLOAD_SERVICE);
        DownloadManager.Request r = new DownloadManager.Request(Uri.parse(a.optString("apk").startsWith("http") ? a.optString("apk") : BASE + a.optString("apk", "BobinesK2.apk")))
                .setTitle("Bobines K2 " + a.optString("nom"))
                .setMimeType("application/vnd.android.package-archive")
                .setDestinationInExternalFilesDir(act, Environment.DIRECTORY_DOWNLOADS, "BobinesK2_" + a.optInt("code") + ".apk")
                .setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE);
        long id = dm.enqueue(r);
        Toast.makeText(act, "Téléchargement de la mise à jour…", Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            for (int i = 0; i < 600; i++) {                     // au plus 5 minutes
                try { Thread.sleep(500); } catch (InterruptedException e) { return; }
                try (Cursor cu = dm.query(new DownloadManager.Query().setFilterById(id))) {
                    if (cu == null || !cu.moveToFirst()) return;
                    int st = cu.getInt(cu.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS));
                    if (st == DownloadManager.STATUS_FAILED) {
                        act.runOnUiThread(() -> Toast.makeText(act, "Échec du téléchargement de la mise à jour", Toast.LENGTH_LONG).show());
                        return;
                    }
                    if (st == DownloadManager.STATUS_SUCCESSFUL) {
                        Uri u = dm.getUriForDownloadedFile(id);
                        Intent in = new Intent(Intent.ACTION_VIEW).setDataAndType(u, "application/vnd.android.package-archive")
                                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
                        act.runOnUiThread(() -> {
                            try { act.startActivity(in); }
                            catch (Exception e) { Toast.makeText(act, "Ouvre le fichier téléchargé pour installer la mise à jour", Toast.LENGTH_LONG).show(); }
                        });
                        return;
                    }
                }
            }
        }).start();
    }
}
