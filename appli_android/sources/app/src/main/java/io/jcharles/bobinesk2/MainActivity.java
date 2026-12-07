package io.jcharles.bobinesk2;

// Appli « Bobines K2 » : la page du lecteur RFID K2 est rangée DANS l'appli.
// Lecteur allumé : la page lui parle sur le Wi-Fi de la maison (il est trouvé tout seul, mDNS).
// Lecteur éteint : on peut quand même modifier le stock et la bibliothèque ; les changements
// partent vers le lecteur dès qu'il répond (file d'attente gérée par la page).
// Notifications « bobine presque vide » : voir AlerteJob.

import android.Manifest;
import android.app.Activity;
import android.app.DownloadManager;
import android.app.job.JobInfo;
import android.app.job.JobScheduler;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.net.Uri;
import android.net.nsd.NsdManager;
import android.net.nsd.NsdServiceInfo;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.webkit.JavascriptInterface;
import android.webkit.URLUtil;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import java.io.ByteArrayInputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.HashMap;
import java.util.Map;
import android.widget.Toast;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.io.FileInputStream;

public class MainActivity extends Activity {
    static final String PREFS = "bobines";
    static final int JOB_ID = 42;
    private static final int CHOIX_FICHIER = 7;
    private static final String ORIGINE = "http://bobines.app/";   // adresse « maison » de la page (garde les données du téléphone)

    private WebView web;
    private NsdManager nsd;
    private NsdManager.DiscoveryListener ecoute;
    private ValueCallback<Uri[]> retourFichier;
    private final Handler ui = new Handler(Looper.getMainLooper());

    static String adresse(Context c) {
        return c.getSharedPreferences(PREFS, MODE_PRIVATE).getString("ip", "192.168.1.83");
    }

    // ---- ce que la page peut demander à l'appli ----
    class Pont {
        @JavascriptInterface public void setIp(String ip) {
            ip = ip.replace("http://", "").replace("/", "").trim();
            if (ip.isEmpty()) return;
            getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString("ip", ip).apply();
            final String js = "window.BOITIER='http://" + ip + "';";
            ui.post(() -> web.evaluateJavascript(js, null));
        }
        // mise à jour du programme du lecteur : l'appli envoie elle-même le fichier .bin (marche avec toutes les versions du lecteur)
        @JavascriptInterface public void envoyerProg(String b64, String nom) {
            new Thread(() -> {
                boolean ok = false;
                try {
                    byte[] bin = android.util.Base64.decode(b64, android.util.Base64.DEFAULT);
                    String lim = "----BobinesK2" + System.currentTimeMillis();
                    byte[] tete = ("--" + lim + "\r\nContent-Disposition: form-data; name=\"f\"; filename=\"" + nom.replace("\"", "") + "\"\r\nContent-Type: application/octet-stream\r\n\r\n").getBytes(StandardCharsets.UTF_8);
                    byte[] pied = ("\r\n--" + lim + "--\r\n").getBytes(StandardCharsets.UTF_8);
                    HttpURLConnection c = (HttpURLConnection) new URL("http://" + adresse(MainActivity.this) + "/update").openConnection();
                    c.setDoOutput(true); c.setRequestMethod("POST"); c.setConnectTimeout(5000); c.setReadTimeout(60000);
                    c.setRequestProperty("Content-Type", "multipart/form-data; boundary=" + lim);
                    c.setFixedLengthStreamingMode(tete.length + bin.length + pied.length);
                    java.io.OutputStream o = c.getOutputStream();
                    o.write(tete);
                    int dernier = -1;
                    for (int i = 0; i < bin.length; i += 4096) {
                        o.write(bin, i, Math.min(4096, bin.length - i));
                        int pc = (int) ((long) Math.min(bin.length, i + 4096) * 100 / bin.length);
                        if (pc != dernier) { dernier = pc; final int q = pc; ui.post(() -> web.evaluateJavascript("majProgres(" + q + ")", null)); }
                    }
                    o.write(pied); o.flush();
                    int code = c.getResponseCode();
                    InputStream in = c.getInputStream(); byte[] b = new byte[512]; int n = in.read(b); in.close();
                    ok = code == 200 && (n <= 0 || !new String(b, 0, n, StandardCharsets.UTF_8).contains("chec"));
                } catch (Exception e) { ok = false; }
                final boolean r = ok;
                ui.post(() -> web.evaluateJavascript("majFin(" + r + ")", null));
            }).start();
        }
        // nouvelle version de la page envoyée par le lecteur : gardée pour le prochain lancement
        @JavascriptInterface public void majPage(String html) {
            if (html == null || !html.contains("BobinesK2App") || html.length() < 10000) return;
            try (FileOutputStream f = new FileOutputStream(new File(getFilesDir(), "page.html"))) {
                f.write(html.getBytes(StandardCharsets.UTF_8));
                ui.post(() -> Toast.makeText(MainActivity.this, "Page mise à jour : elle sera utilisée au prochain lancement", Toast.LENGTH_SHORT).show());
            } catch (Exception ignore) { }
        }
    }

    private String lirePage() {
        try {
            File f = new File(getFilesDir(), "page.html");
            InputStream in = f.exists() ? new FileInputStream(f) : getAssets().open("page.html");
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] b = new byte[8192];
            for (int n; (n = in.read(b)) > 0; ) o.write(b, 0, n);
            in.close();
            return o.toString("UTF-8");
        } catch (Exception e) {
            return "<html><body style='background:#1d1f24;color:#eee'>Page introuvable dans l'appli.</body></html>";
        }
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().setStatusBarColor(Color.parseColor("#1d1f24"));

        web = new WebView(this);
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);           // copie du stock, file d'attente, réglages de la page
        s.setUserAgentString(s.getUserAgentString() + " BobinesK2App");
        web.setBackgroundColor(Color.parseColor("#1d1f24"));
        web.addJavascriptInterface(new Pont(), "AppBobines");
        web.setWebViewClient(new WebViewClient() {
            // Les demandes de la page vers le lecteur passent par l'appli : ça marche quelle que soit
            // la version du programme du lecteur (pas besoin qu'il autorise la page « bobines.app »).
            @Override public WebResourceResponse shouldInterceptRequest(WebView v, WebResourceRequest r) {
                String u = r.getUrl().toString();
                if (!"GET".equals(r.getMethod()) || u.startsWith(ORIGINE) || !u.startsWith("http://" + adresse(MainActivity.this) + "/api/")) return null;
                Map<String, String> h = new HashMap<>();
                h.put("Access-Control-Allow-Origin", "*");
                h.put("Cache-Control", "no-store");
                try {
                    HttpURLConnection c = (HttpURLConnection) new URL(u).openConnection();
                    c.setConnectTimeout(2500); c.setReadTimeout(u.contains("/api/rxtest") ? 60000 : 8000);
                    int code = c.getResponseCode();
                    InputStream in = code >= 400 ? c.getErrorStream() : c.getInputStream();
                    ByteArrayOutputStream o = new ByteArrayOutputStream();
                    if (in != null) { byte[] b = new byte[4096]; for (int n; (n = in.read(b)) > 0; ) o.write(b, 0, n); in.close(); }
                    String type = c.getContentType() == null ? "application/json" : c.getContentType().split(";")[0];
                    return new WebResourceResponse(type, "UTF-8", code, code < 400 ? "OK" : "Erreur", h, new ByteArrayInputStream(o.toByteArray()));
                } catch (Exception e) {
                    // lecteur éteint ou hors de portée : la page passe en mode hors ligne
                    return new WebResourceResponse("application/json", "UTF-8", 503, "Injoignable", h, new ByteArrayInputStream("{}".getBytes()));
                }
            }
        });
        web.setWebChromeClient(new WebChromeClient() {
            // boutons « Importer (Excel) » et « Envoyer un fichier » de la page
            @Override public boolean onShowFileChooser(WebView v, ValueCallback<Uri[]> cb, FileChooserParams p) {
                if (retourFichier != null) retourFichier.onReceiveValue(null);
                retourFichier = cb;
                Intent i = new Intent(Intent.ACTION_GET_CONTENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                try { startActivityForResult(Intent.createChooser(i, "Choisir un fichier"), CHOIX_FICHIER); }
                catch (Exception ex) { retourFichier = null; return false; }
                return true;
            }
        });
        // export Excel, historique, fichiers de la carte SD : enregistrés dans « Téléchargements »
        web.setDownloadListener((url, agent, disposition, type, taille) -> {
            try {
                String nom = URLUtil.guessFileName(url, disposition, type);
                DownloadManager.Request r = new DownloadManager.Request(Uri.parse(url));
                r.setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED);
                r.setDestinationInExternalPublicDir(Environment.DIRECTORY_DOWNLOADS, nom);
                ((DownloadManager) getSystemService(DOWNLOAD_SERVICE)).enqueue(r);
                Toast.makeText(this, "Téléchargement : " + nom, Toast.LENGTH_SHORT).show();
            } catch (Exception ex) { Toast.makeText(this, "Téléchargement impossible (lecteur éteint ?)", Toast.LENGTH_SHORT).show(); }
        });
        setContentView(web);

        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, 1);
        AlerteJob.canal(this);
        programmerAlertes(this);

        String html = lirePage().replaceFirst("<script>", "<script>window.BOITIER='http://" + adresse(this) + "';");
        web.loadDataWithBaseURL(ORIGINE, html, "text/html", "UTF-8", null);
        chercher();
    }

    static void programmerAlertes(Context c) {   // vérification toutes les 15 min (le minimum d'Android)
        JobScheduler js = (JobScheduler) c.getSystemService(JOB_SCHEDULER_SERVICE);
        if (js.getPendingJob(JOB_ID) != null) return;
        JobInfo j = new JobInfo.Builder(JOB_ID, new ComponentName(c, AlerteJob.class))
                .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY)
                .setPeriodic(15 * 60 * 1000L)
                .setPersisted(true)
                .build();
        js.schedule(j);
    }

    // recherche du boîtier « rfid-k2 » sur le réseau (mDNS) : la page reçoit la nouvelle adresse sans recharger
    private void chercher() {
        try {
            arreterRecherche();
            nsd = (NsdManager) getSystemService(NSD_SERVICE);
            ecoute = new NsdManager.DiscoveryListener() {
                @Override public void onStartDiscoveryFailed(String t, int e) { }
                @Override public void onStopDiscoveryFailed(String t, int e) { }
                @Override public void onDiscoveryStarted(String t) { }
                @Override public void onDiscoveryStopped(String t) { }
                @Override public void onServiceLost(NsdServiceInfo i) { }
                @Override public void onServiceFound(NsdServiceInfo i) {
                    if (!i.getServiceName().toLowerCase().contains("rfid-k2")) return;
                    nsd.resolveService(i, new NsdManager.ResolveListener() {
                        @Override public void onResolveFailed(NsdServiceInfo s, int e) { }
                        @Override public void onServiceResolved(NsdServiceInfo s) {
                            String ip = s.getHost().getHostAddress();
                            getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString("ip", ip).apply();
                            ui.post(() -> web.evaluateJavascript("window.BOITIER='http://" + ip + "';", null));
                            ui.post(MainActivity.this::arreterRecherche);
                        }
                    });
                }
            };
            nsd.discoverServices("_http._tcp.", NsdManager.PROTOCOL_DNS_SD, ecoute);
            ui.postDelayed(this::arreterRecherche, 20000);
        } catch (Exception ignore) { }
    }

    private void arreterRecherche() {
        try { if (nsd != null && ecoute != null) nsd.stopServiceDiscovery(ecoute); } catch (Exception ignore) { }
        ecoute = null;
    }

    @Override
    protected void onResume() {
        super.onResume();
        chercher();
        AlerteJob.verifierEnFond(this);          // les alertes en attente s'affichent tout de suite
        MajAppli.verifierAuDemarrage(this);      // nouvelle version de l'appli sur GitHub ?
    }

    @Override
    protected void onDestroy() { arreterRecherche(); super.onDestroy(); }

    @Override
    public void onBackPressed() {
        if (web.canGoBack()) web.goBack(); else super.onBackPressed();
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        if (req == CHOIX_FICHIER && retourFichier != null) {
            Uri[] r = null;
            if (res == RESULT_OK && data != null && data.getData() != null) r = new Uri[]{data.getData()};
            retourFichier.onReceiveValue(r);
            retourFichier = null;
        }
        super.onActivityResult(req, res, data);
    }
}
