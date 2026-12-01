package io.jcharles.bobinesk2;

// Appli « Bobines K2 » : affiche la page du lecteur RFID K2 et prévient quand une bobine est presque vide.
// Le boîtier est trouvé tout seul sur le Wi-Fi de la maison (mDNS), sinon on tape son adresse IP.

import android.Manifest;
import android.app.Activity;
import android.app.DownloadManager;
import android.app.job.JobInfo;
import android.app.job.JobScheduler;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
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
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.webkit.URLUtil;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

public class MainActivity extends Activity {
    static final String PREFS = "bobines";
    static final int JOB_ID = 42;
    private static final int CHOIX_FICHIER = 7;

    private WebView web;
    private LinearLayout ecranConnexion;
    private TextView etat;
    private EditText champIp;
    private NsdManager nsd;
    private NsdManager.DiscoveryListener ecoute;
    private ValueCallback<Uri[]> retourFichier;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private boolean pageOk = false;

    static String adresse(Context c) {
        return c.getSharedPreferences(PREFS, MODE_PRIVATE).getString("ip", "192.168.1.83");
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().setStatusBarColor(Color.parseColor("#1d1f24"));
        FrameLayout racine = new FrameLayout(this);
        racine.setBackgroundColor(Color.parseColor("#1d1f24"));

        // ---- la page du boîtier ----
        web = new WebView(this);
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);           // la page retient la vue, le tri…
        s.setCacheMode(WebSettings.LOAD_NO_CACHE);
        web.setBackgroundColor(Color.parseColor("#1d1f24"));
        web.setWebViewClient(new WebViewClient() {
            @Override public void onPageFinished(WebView v, String url) {
                if (!url.startsWith("about:")) { pageOk = true; ecranConnexion.setVisibility(View.GONE); }
            }
            @Override public void onReceivedError(WebView v, WebResourceRequest r, WebResourceError e) {
                if (r.isForMainFrame()) { pageOk = false; montrerConnexion("Boîtier introuvable à l'adresse " + adresse(MainActivity.this) + ".\nIl est peut-être en veille : appuie sur son joystick."); }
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
            } catch (Exception ex) { Toast.makeText(this, "Téléchargement impossible", Toast.LENGTH_SHORT).show(); }
        });
        racine.addView(web, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // ---- écran « connexion au boîtier » ----
        ecranConnexion = new LinearLayout(this);
        ecranConnexion.setOrientation(LinearLayout.VERTICAL);
        ecranConnexion.setGravity(Gravity.CENTER_HORIZONTAL);
        ecranConnexion.setBackgroundColor(Color.parseColor("#1d1f24"));
        int m = dp(24);
        ecranConnexion.setPadding(m, dp(60), m, m);
        TextView titre = texte("Bobines K2", 26, "#ffb067");
        ecranConnexion.addView(titre);
        etat = texte("Recherche du boîtier sur le Wi-Fi…", 16, "#eeeeee");
        etat.setPadding(0, dp(18), 0, dp(18));
        ecranConnexion.addView(etat);
        ecranConnexion.addView(texte("Adresse du boîtier (affichée sur son écran Infos)", 14, "#aaaabb"));
        champIp = new EditText(this);
        champIp.setText(adresse(this));
        champIp.setTextColor(Color.WHITE);
        champIp.setSingleLine(true);
        ecranConnexion.addView(champIp);
        Button ok = bouton("Se connecter");
        ok.setOnClickListener(v -> {
            String ip = champIp.getText().toString().trim().replace("http://", "").replace("/", "");
            if (ip.length() > 0) { getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString("ip", ip).apply(); charger(); }
        });
        ecranConnexion.addView(ok);
        Button cherche = bouton("Chercher le boîtier");
        cherche.setOnClickListener(v -> chercher());
        ecranConnexion.addView(cherche);
        ecranConnexion.addView(texte("\nLe téléphone doit être sur le Wi-Fi de la maison, et le boîtier allumé (pas en veille).", 14, "#80838c"));
        racine.addView(ecranConnexion, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        setContentView(racine);

        // notifications (Android 13 et plus : il faut demander)
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, 1);
        AlerteJob.canal(this);
        programmerAlertes(this);

        charger();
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

    private void charger() {
        etat.setText("Connexion à " + adresse(this) + "…");
        web.loadUrl("http://" + adresse(this) + "/");
    }

    private void montrerConnexion(String m) {
        etat.setText(m);
        champIp.setText(adresse(this));
        ecranConnexion.setVisibility(View.VISIBLE);
    }

    // recherche du boîtier « rfid-k2 » sur le réseau (mDNS)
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
                            boolean change = !ip.equals(adresse(MainActivity.this));
                            getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString("ip", ip).apply();
                            ui.post(() -> {
                                Toast.makeText(MainActivity.this, "Boîtier trouvé : " + ip, Toast.LENGTH_SHORT).show();
                                if (change || !pageOk) charger();
                            });
                            ui.post(MainActivity.this::arreterRecherche);
                        }
                    });
                }
            };
            nsd.discoverServices("_http._tcp.", NsdManager.PROTOCOL_DNS_SD, ecoute);
            ui.postDelayed(this::arreterRecherche, 15000);
        } catch (Exception ignore) { }
    }

    private void arreterRecherche() {
        try { if (nsd != null && ecoute != null) nsd.stopServiceDiscovery(ecoute); } catch (Exception ignore) { }
        ecoute = null;
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (!pageOk && web != null) charger();
        AlerteJob.verifierEnFond(this);          // les alertes en attente s'affichent tout de suite
    }

    @Override
    protected void onDestroy() { arreterRecherche(); super.onDestroy(); }

    @Override
    public void onBackPressed() {
        if (ecranConnexion.getVisibility() != View.VISIBLE && web.canGoBack()) web.goBack();
        else super.onBackPressed();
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

    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    private TextView texte(String t, int sp, String couleur) {
        TextView v = new TextView(this);
        v.setText(t); v.setTextSize(sp); v.setTextColor(Color.parseColor(couleur));
        v.setGravity(Gravity.CENTER_HORIZONTAL);
        return v;
    }

    private Button bouton(String t) {
        Button b = new Button(this);
        b.setText(t);
        b.setAllCaps(false);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(10);
        b.setLayoutParams(lp);
        return b;
    }
}
