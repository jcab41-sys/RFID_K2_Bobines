package io.jcharles.bobinesk2;

// Vérifie de temps en temps les bobines presque vides ou vides et envoie une notification.
// Chaque alerte n'est envoyée qu'une fois ; si la bobine remonte (pesée, tag réécrit), l'alerte est réarmée.

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.job.JobParameters;
import android.app.job.JobService;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Build;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.HashSet;
import java.util.Set;

public class AlerteJob extends JobService {
    static final String CANAL = "alertes";

    static void canal(Context c) {
        if (Build.VERSION.SDK_INT < 26) return;
        NotificationChannel ch = new NotificationChannel(CANAL, "Bobines presque vides", NotificationManager.IMPORTANCE_DEFAULT);
        ch.setDescription("Prévient quand une bobine passe sous le seuil ou est vide");
        ((NotificationManager) c.getSystemService(NOTIFICATION_SERVICE)).createNotificationChannel(ch);
    }

    @Override
    public boolean onStartJob(JobParameters p) {
        new Thread(() -> { verifier(this); MajAppli.verifierEtNotifier(this); jobFinished(p, false); }).start();
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters p) { return true; }

    static void verifierEnFond(Context c) {
        Context app = c.getApplicationContext();
        new Thread(() -> verifier(app)).start();
    }

    static synchronized void verifier(Context c) {
        try {
            URL u = new URL("http://" + MainActivity.adresse(c) + "/api/alertes");
            HttpURLConnection h = (HttpURLConnection) u.openConnection();
            h.setConnectTimeout(4000); h.setReadTimeout(4000);
            if (h.getResponseCode() != 200) return;
            StringBuilder sb = new StringBuilder();
            BufferedReader r = new BufferedReader(new InputStreamReader(h.getInputStream(), "UTF-8"));
            for (String l; (l = r.readLine()) != null; ) sb.append(l);
            r.close(); h.disconnect();

            JSONArray a = new JSONObject(sb.toString()).getJSONArray("a");
            SharedPreferences sp = c.getSharedPreferences(MainActivity.PREFS, Context.MODE_PRIVATE);
            Set<String> deja = new HashSet<>(sp.getStringSet("vues", new HashSet<>()));
            Set<String> maintenant = new HashSet<>();
            canal(c);
            for (int i = 0; i < a.length(); i++) {
                JSONObject o = a.getJSONObject(i);
                boolean vide = o.optInt("v") == 1;
                String cle = o.getString("u") + (vide ? ":vide" : ":bas");
                maintenant.add(cle);
                if (deja.contains(cle)) continue;
                String nom = o.optString("n"), lieu = o.optString("e");
                String titre = vide ? "Bobine vide" : "Bobine presque vide";
                String texte = nom + (vide ? "" : " · " + o.optInt("g") + " g restants") + (lieu.length() > 0 ? " · " + lieu : "");
                notifier(c, cle.hashCode(), titre, texte);
            }
            sp.edit().putStringSet("vues", maintenant).apply();
        } catch (Exception ignore) {
            // boîtier éteint, en veille ou hors du Wi-Fi : on réessaiera plus tard
        }
    }

    static void notifier(Context c, int id, String titre, String texte) {
        Intent ouvrir = new Intent(c, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TOP);
        PendingIntent pi = PendingIntent.getActivity(c, 0, ouvrir, PendingIntent.FLAG_IMMUTABLE);
        Notification.Builder b = Build.VERSION.SDK_INT >= 26 ? new Notification.Builder(c, CANAL) : new Notification.Builder(c);
        b.setSmallIcon(R.drawable.ic_notif).setContentTitle(titre).setContentText(texte)
         .setStyle(new Notification.BigTextStyle().bigText(texte)).setContentIntent(pi).setAutoCancel(true);
        try { ((NotificationManager) c.getSystemService(NOTIFICATION_SERVICE)).notify(id, b.build()); } catch (Exception ignore) { }
    }
}
