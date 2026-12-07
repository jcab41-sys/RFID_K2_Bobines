/*
  RFID_K2_Bobines — Lecteur / graveur de tags RFID pour bobines (Creality K2 / CFS)
  ================================================================================
  Carte    : ESP32-S3 SuperMini (LED RGB intégrée sur GPIO 48)
  Lecteur  : RC522 (SPI, 3,3 V UNIQUEMENT)
  Écran    : TFT couleur 1,8" 128x160 ST7735 (SPI, à l'horizontale)
  Commande : joystick analogique (X, Y, bouton)
  Tags     : MIFARE Classic 1K (S50) pour la K2 ; NTAG / MIFARE pour les "tags divers"
  Sans fil : batterie LiPo 650 mAh + chargeur TP4056 USB-C + interrupteur
  Mémoire  : lecteur microSD (sauvegarde bibliothèque / matières, historique, inventaire)
  Stock    : chaque bobine taguée est ajoutée à l'inventaire (en stock / en service / vide)

  Trois façons de l'utiliser :
   1. Sans rien : joystick haut/bas = choisir un filament de ta bibliothèque,
      appui = écrire, droite = infos (adresse IP), gauche = annuler/retour.
      Poser une bobine sans rien demander = lecture automatique du tag.
   2. Wi-Fi : http://rfid-k2.local  (ou l'adresse IP affichée sur l'écran).
      Sans box : réseau "RFID-K2" (mot de passe rfidk2bobine), http://192.168.4.1
      Le Wi-Fi de la box se règle depuis la page (pas besoin de modifier le code).
   3. Bluetooth : page "rfid_k2_bluetooth.html" ouverte dans Chrome ou Edge,
      ou une appli (protocole texte type "UART Nordic", voir plus bas).

  Mise à jour : page web > Réglages > fichier .bin, ou directement depuis
  l'IDE Arduino (port réseau "rfid-k2").

  ---------------- Câblage ----------------
   RC522  SDA(SS)->10  SCK->12  MOSI->11  MISO->13  RST->9  3.3V->3V3  GND->GND
   Écran  CS->5  DC->6  RES->3  BL->43 (TX)  SCL->12  SDA->11 (bus SPI partagé)  VCC->3V3  GND->GND
   Joystick  VRx->1  VRy->2  SW->4  +5V->3V3 (!)  GND->GND
   microSD   CS->8  SCK->12  MOSI->11  MISO->13 (partagés avec le RC522)  VCC->3V3  GND->GND
   Batterie  B+ -> pont 100k/100k -> 7 (mesure)   B+ -> TP4056 -> interrupteur -> diode SS14 -> 5V
   3V3, GND, SCK, MOSI, MISO passent par des WAGO 221 (voir le dessin de câblage)

  ---------------- Veille ----------------
   Sans action pendant N minutes (réglable, 5 par défaut, 0 = jamais) le lecteur
   s'endort : écran, Wi-Fi, Bluetooth et RC522 coupés. Appui sur le joystick = réveil.
   Il ne s'endort pas tant qu'une page web est ouverte ou que le Bluetooth est connecté.

  ---------------- Arduino IDE ----------------
   Carte : "ESP32S3 Dev Module" (paquet esp32 d'Espressif v3.x)
     USB CDC On Boot : Enabled
     Flash Size      : 4MB
     Partition Scheme: "Minimal SPIFFS (1.9MB APP with OTA)"
   Bibliothèques : "MFRC522" (GithubCommunity), "NimBLE-Arduino" (h2zero, version 2.x),
                   "Adafruit ST7735 and ST7789 Library" (+ "Adafruit GFX Library"),
                   "U8g2_for_Adafruit_GFX" (olikraus) pour les accents à l'écran

  ---------------- Protocole Bluetooth ----------------
   Service UART Nordic 6E400001-..., on écrit sur 6E400002, on reçoit sur 6E400003.
   Messages terminés par \n, champs séparés par |
   Commandes : W|code|RRGGBB|longueur|fourn.  (écrire)
               K (mes matières)  KA|marque|nom|code|buse|plateau  KD|n    A|nom|code|RRGGBB|long|fourn (ajouter)
               D|n (supprimer)  S|n (sélection écran)  L (bibliothèque)  Q (état)
               M|ecb ou M|cbc   X (annuler)   V|minutes (veille, 0 = jamais)
               E|luminosité|type 0-2|retourné 0/1 (écran)   SDQ (état carte SD)
               IQ (inventaire)  IS|uid|état 0 stock 1 service 2 vide  ID|uid (retirer)  SDS (sauvegarder sur la carte)  SDL (recharger depuis la carte)
   Tags divers : TM|tags/k2  TR (lire)  TE (effacer)  TW|n°|total|hexa (écrire un message NDEF)
   Réponses  : TAG|uid|vierge|fourn|code|couleur|long|mode   RES|ok|message
               TI|type|uid|capacité|résumé  NX|n°|total|hexa (message NDEF lu)  APP|tags/k2
               LIB|n|nom|code|couleur|long|fourn  ...  LIBEND|sélection|nombre   ST|mode
               BAT|millivolts|pourcent(-1 = sur USB)|veille|luminosité|type|retourné
               STK|uid|code|couleur|poids|fourn|état|date|nom ... STKEND|version   STV|version (stock modifié)   SD|1 ou 0|Mo total|Mo utilisés|lignes historique
*/

#define VERSION_PROG "7 déc. 2026 · 20h"
#define VERSION_NUM 2026120720UL           // numéro comparé à celui publié sur GitHub (mise à jour automatique)   // affichée sur la page web, l'écran Infos et le moniteur série
#include "types_rfid.h"
#include "icone.h"          // icône de l'appli (écran d'accueil du téléphone)
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <Preferences.h>
#include <SPI.h>
#include <MFRC522.h>
#include <FS.h>
#include <SD.h>
#include <LittleFS.h>   // mémoire interne de l'appareil (stock des bobines)
#include <time.h>
#include <new>
#include "driver/rtc_io.h"
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <U8g2_for_Adafruit_GFX.h>
#include "driver/gpio.h"
#include <NimBLEDevice.h>
#include <PubSubClient.h>      // MQTT (Home Assistant…) : bibliothèque « PubSubClient » de Nick O'Leary
#include <HTTPClient.h>        // notifications téléphone (ntfy)
#include <HTTPUpdate.h>        // mise à jour automatique depuis GitHub
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>       // lecture du CFS : bibliothèque « ArduinoJson » de Benoit Blanchon (version 7)
#include "page_html.h"

// ---------------- Broches ----------------
#define PIN_SCK   12
#define PIN_MISO  13
#define PIN_MOSI  11
#define PIN_SS    10
#define PIN_RST    9
#define PIN_TFT_CS  5     // écran TFT (bus SPI partagé)
#define PIN_TFT_DC  6
#define PIN_TFT_RST 3
#define PIN_TFT_BL 43     // rétroéclairage (broche TX), réglable en luminosité
#define PIN_JOY_X  1
#define PIN_JOY_Y  2
#define PIN_JOY_SW 4
#define PIN_RGB   48
#define PIN_SD_CS  8      // lecteur microSD (bus SPI partagé avec le RC522)
#define PIN_BAT    7      // mesure batterie : milieu du pont 100k / 100k

// Sens du joystick : réglable depuis la page web (Réglages), enregistré dans la carte.
// Par défaut : axes échangés (joystick monté tourné d'un quart de tour).
bool joySwap = true, joyInvX = false, joyInvY = false;

const char* HOSTNAME = "rfid-k2";
const char* AP_SSID  = "RFID-K2";
const char* AP_PASS  = "rfidk2bobine";

// ---------------- Objets ----------------
MFRC522 rfid(PIN_SS, PIN_RST);
Adafruit_ST7735 tft(&SPI, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);
#define ECR_L 160
#define ECR_H 128
GFXcanvas16 cv(ECR_L, ECR_H);          // image de l'écran en mémoire (40 ko)
U8G2_FOR_ADAFRUIT_GFX u8f;             // polices avec accents
uint8_t ecranLum = 200;                // luminosité 10..255
uint8_t ecranType = 0;                 // 0 = onglet noir, 1 = vert, 2 = rouge (selon le modèle d'écran)
bool ecranRetourne = false;            // écran monté à l'envers -> retourner l'image
constexpr uint16_t c565(uint32_t v) { return ((v >> 8) & 0xF800) | ((v >> 5) & 0x07E0) | ((v >> 3) & 0x001F); }
uint16_t hex565(const String& h) { return c565(strtol(h.c_str(), nullptr, 16)); }
const uint16_t C_FOND = c565(0x101216), C_BANDEAU = c565(0x2A2D34), C_BLANC = 0xFFFF, C_GRIS = c565(0x80838C),
               C_GRIS_C = c565(0xC8CAD0), C_ORANGE = c565(0xFFB067), C_CYAN = c565(0x4FC3F7),
               C_VERT = c565(0x2ECC71), C_ROUGE = c565(0xE74C3C);
void lumiere(uint8_t v) { ledcWrite(PIN_TFT_BL, v >= 250 ? 256 : v); }   // 100 % = sans hachage (moins de parasites pour le RFID)
// petite couche pour garder des noms simples dans le reste du programme
struct Ecran {
  void clearBuffer() { cv.fillScreen(C_FOND); u8f.setForegroundColor(C_BLANC); }
  void sendBuffer() { tft.drawRGBBitmap(0, 0, cv.getBuffer(), ECR_L, ECR_H); }
  void setFont(const uint8_t* f) { u8f.setFont(f); }
  void setColor(uint16_t c) { u8f.setForegroundColor(c); }
  void drawUTF8(int x, int y, const char* s) { u8f.drawUTF8(x, y, s); }
  int getUTF8Width(const char* s) { return u8f.getUTF8Width(s); }
} oled;
void ecranBegin() {
  gpio_hold_dis((gpio_num_t)PIN_TFT_BL);           // après une veille
  ledcAttach(PIN_TFT_BL, 5000, 8); lumiere(0);
  tft.initR(ecranType == 1 ? INITR_GREENTAB : ecranType == 2 ? INITR_REDTAB : INITR_BLACKTAB);
  tft.setSPISpeed(27000000);
  tft.setRotation(ecranRetourne ? 3 : 1);
  u8f.begin(cv); u8f.setFontMode(1); u8f.setFontDirection(0);
  oled.clearBuffer(); oled.sendBuffer();
  lumiere(ecranLum);
}
void ecranEteindre() {                              // avant la veille : écran et rétroéclairage coupés
  tft.enableSleep(true);
  ledcDetach(PIN_TFT_BL); pinMode(PIN_TFT_BL, OUTPUT); digitalWrite(PIN_TFT_BL, LOW);
  gpio_hold_en((gpio_num_t)PIN_TFT_BL); gpio_deep_sleep_hold_en();
}
WebServer server(80);
Preferences prefs;

NimBLECharacteristic* bleTx = nullptr;
volatile bool bleConnected = false;
QueueHandle_t bleQueue = nullptr;
bool bleActif = true;                 // réglage : Bluetooth marche / arrêt (libère beaucoup de mémoire)
struct BleMsg { char t[240]; };

// ---------------- Clés Creality ----------------
const uint8_t U_KEY[16] = {'q','3','b','u','^','t','1','n','q','f','Z','(','p','f','$','1'};
const uint8_t D_KEY[16] = {'H','@','C','F','k','R','n','z','@','K','A','t','B','J','p','2'};
bool modeECB = true;

// ---------------- Bibliothèque ----------------
#define LIB_MAX 100        // 100 filaments (40 environ sans carte SD)
Fil lib[LIB_MAX];
int libCount = 0;
int sel = 0;

// ---------------- État ----------------
struct Job { bool active = false; JobKind kind = JOB_K2; String data, label, col; uint32_t deadline = 0; } job;
bool modeTags = false;                 // false = partie imprimante K2, true = partie "Tags divers"
struct Res { uint32_t id = 0; bool ok = false; String msg; } res;
struct Tag { uint32_t id = 0; String uid, v, f, c, l, m; bool blank = false; } tag;

Screen screen = SCR_MAIN;
uint32_t screenUntil = 0;
bool redraw = true;
bool apMode = false;

// ======================================================================
//  Outils
// ======================================================================
// Matières du menu CFS de la K2 : code Creality (5 caractères) -> nom
struct Mat { const char* code; const char* nom; };
const Mat MATS[] = {
  {"01001", "Hyper PLA"},
  {"01002", "Hyper L-W PLA"},
  {"01004", "Hyper Stardust"},
  {"01601", "Soleyin Ultra PLA"},
  {"02001", "Hyper PLA-CF"},
  {"03001", "Hyper ABS"},
  {"04001", "CR-PLA"},
  {"05001", "CR-Silk"},
  {"06001", "CR-PETG"},
  {"06002", "Hyper PETG"},
  {"06003", "Hyper PETG-CF"},
  {"07001", "CR-ABS"},
  {"07002", "Hyper PC"},
  {"08001", "Ender-PLA"},
  {"09001", "EN-PLA+"},
  {"09002", "ENDER FAST PLA"},
  {"10001", "HP-TPU"},
  {"11001", "CR-Nylon"},
  {"12002", "Hyper PPA-CF"},
  {"12003", "Hyper PAHT-CF"},
  {"12004", "Hyper PA612-CF"},
  {"12005", "Hyper PA6-CF"},
  {"13001", "CR-PLA Carbon"},
  {"14001", "CR-PLA Matte"},
  {"15001", "CR-PLA Fluo"},
  {"16001", "CR-TPU"},
  {"17001", "CR-Wood"},
  {"18001", "HP Ultra PLA"},
  {"19001", "HP-ASA"},
  {"29001", "Hyper Marble"},
  {"00001", "Generic PLA"},
  {"00002", "Generic PLA-Silk"},
  {"00003", "Generic PETG"},
  {"00004", "Generic ABS"},
  {"00005", "Generic TPU"},
  {"00006", "Generic PLA-CF"},
  {"00007", "Generic ASA"},
  {"00008", "Generic PA"},
  {"00009", "Generic PA-CF"},
  {"00010", "Generic BVOH"},
  {"00011", "Generic PVA"},
  {"00012", "Generic HIPS"},
  {"00013", "Generic PET-CF"},
  {"00014", "Generic PETG-CF"},
  {"00015", "Generic PA6-CF"},
  {"00016", "Generic PAHT-CF"},
  {"00017", "Generic PPS"},
  {"00018", "Generic PPS-CF"},
  {"00019", "Generic PP"},
  {"00020", "Generic PET"},
  {"00021", "Generic PC"},
  {"00022", "Generic PA612-CF"},
  {"00023", "Generic Support for PA"},
  {"00024", "Generic Support for PLA"},
  {"00025", "Generic PA12-CF"},
  {"00026", "Generic TPU 64D"},
  {"00027", "Generic PETG-GF"},
  {"00031", "Generic PP-CF"},
  {"00032", "Generic PCTG"},
  {"00033", "Generic ASA-CF"},
  {"00034", "Generic PA6-GF"},
  {"E1001", "eSUN PLA+"},
  {"00035", "eSUN PLA-LW"},
  {"P1001", "Panchroma PLA Satin"},
  {"P1002", "PolySonic PLA Pro"},
  {"P1003", "Panchroma PLA Matte"},
};
// Le tag contient 6 caractères : "1" + code (ex. 101001 = Hyper PLA)
String matName(const String& f) {
  String c = f.length() == 6 ? f.substring(1) : f;
  for (const Mat& m : MATS) if (c == m.code) return m.nom;
  return f;
}
// Nom de couleur le plus proche du code RRGGBB
struct Coul { const char* nom; uint32_t rgb; };
const Coul COULEURS[] = {
  {"Noir", 0x000000},
  {"Blanc", 0xFFFFFF},
  {"Gris", 0x808080},
  {"Gris clair", 0xC0C0C0},
  {"Gris foncé", 0x404040},
  {"Argent", 0xA8A9AD},
  {"Rouge", 0xE00000},
  {"Rouge foncé", 0x8B0000},
  {"Bordeaux", 0x6D071A},
  {"Rose", 0xFF69B4},
  {"Rose clair", 0xFFB6C1},
  {"Saumon", 0xFA8072},
  {"Orange", 0xFF7F00},
  {"Jaune", 0xFFE600},
  {"Or", 0xD4AF37},
  {"Beige", 0xE8D5B0},
  {"Beige", 0xF5F5DC},
  {"Vert", 0x3CB371},
  {"Ivoire", 0xFFFFF0},
  {"Marron", 0x7B3F00},
  {"Bois", 0xA0784B},
  {"Vert", 0x00A000},
  {"Vert clair", 0x90EE90},
  {"Vert foncé", 0x006400},
  {"Vert pomme", 0x8DB600},
  {"Kaki", 0x6B6B2E},
  {"Turquoise", 0x30D5C8},
  {"Cyan", 0x00FFFF},
  {"Bleu", 0x0050FF},
  {"Bleu clair", 0x87CEEB},
  {"Bleu marine", 0x000080},
  {"Bleu ciel", 0x4FA3E0},
  {"Violet", 0x7F00FF},
  {"Mauve", 0xC8A2C8},
  {"Magenta", 0xFF00FF},
  {"Lavande", 0xB57EDC},
  {"Peau", 0xF1C27D},
};
String nomCouleur(const String& hex) {
  long v = strtol(hex.c_str(), nullptr, 16);
  int r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
  // Couleurs peu saturées : noir / gris / blanc selon la clarté
  int mx = max(r, max(g, b)), mn = min(r, min(g, b));
  float sat = mx ? (float)(mx - mn) / mx : 0, val = mx / 255.0;
  if (val < 0.13) return "Noir";
  if (sat < 0.15) return val < 0.35 ? "Gris foncé" : val < 0.65 ? "Gris" : val < 0.88 ? "Gris clair" : "Blanc";
  long best = -1; const char* nom = "?";
  for (const Coul& c : COULEURS) {
    if (strncmp(c.nom, "Gris", 4) == 0 || !strcmp(c.nom, "Noir") || !strcmp(c.nom, "Blanc") || !strcmp(c.nom, "Argent")) continue;
    int cr = (c.rgb >> 16) & 255, cg = (c.rgb >> 8) & 255, cb = c.rgb & 255;
    long rm = (r + cr) / 2, dr = r - cr, dg = g - cg, db = b - cb;   // distance "redmean" (proche de l'œil)
    long d = (((512 + rm) * dr * dr) >> 8) + 4 * dg * dg + (((767 - rm) * db * db) >> 8);
    if (best < 0 || d < best) { best = d; nom = c.nom; }
  }
  return nom;
}
String weightName(const String& l) {
  if (l == "0330") return "1 kg";
  if (l == "0247") return "750 g";
  if (l == "0198") return "600 g";
  if (l == "0165") return "500 g";
  if (l == "0082") return "250 g";
  return l;
}
String clean(String s, int n, char pad = '0') {
  String o;
  for (char c : s) if (isalnum((unsigned char)c)) o += (char)toupper(c);
  while ((int)o.length() < n) o = String(pad) + o;
  return o.substring(0, n);
}
String cleanName(String s) {
  s.replace("|", " "); s.replace("\n", " "); s.replace("\r", " "); s.trim();
  if (s.length() > 24) s = s.substring(0, 24);
  return s;
}
// mise à jour automatique (voir majTask)
bool majAuto = true;
uint32_t majProchaine = 30000;
uint32_t majDispo = 0;            // numéro de la version trouvée sur GitHub (0 = rien de plus récent)
String majDispoNom, majEtat = "pas encore vérifié";
bool majForcer = false;
bool scanEnCours = false; String scanListe;   // résultat de la dernière recherche Wi-Fi (JSON)
String jsonEsc(const String& s);
void scanLire(int n) {                 // range les réseaux trouvés (sans doublons ni réseaux cachés)
  String l; int nb = 0;
  for (int i = 0; i < n && nb < 30; i++) {
    String id = WiFi.SSID(i); if (!id.length()) continue;
    String q = "\"" + jsonEsc(id) + "\"";
    if (l.indexOf(q) >= 0) continue;
    if (nb++) l += ","; l += q;
  }
  WiFi.scanDelete(); scanListe = l;
}
String jsonEsc(const String& s) {
  String o;
  for (unsigned int i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
    else if (c == '\n') o += "\\n";
    else if (c >= 32) o += (char)c;
  }
  return o;
}
void rgb(uint8_t r, uint8_t g, uint8_t b) { rgbLedWrite(PIN_RGB, r / 4, g / 4, b / 4); }
void rgbHex(const String& c) {
  long v = strtol(c.c_str(), nullptr, 16);
  rgb((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
}
void showScreen(Screen s, uint32_t ms = 0) { screen = s; screenUntil = ms ? millis() + ms : 0; redraw = true; }

// ======================================================================
//  Activité (pour la mise en veille)
// ======================================================================
uint32_t derniereActivite = 0;
uint16_t veilleMin = 5;                 // 0 = jamais
void touch() { derniereActivite = millis(); }
int batMv = 0;                          // tension batterie (mV)
int batPct = -1;                        // -1 = pas de batterie lue (alimenté par l'USB de l'ESP32)

// ======================================================================
//  Carte microSD
//   /rfidk2/bibliotheque.txt  /rfidk2/matieres.txt  /rfidk2/historique.csv
// ======================================================================
bool sdOk = false;
const char* F_LIB  = "/rfidk2/bibliotheque.txt";
const char* F_MATS = "/rfidk2/matieres.txt";
const char* F_HIST = "/rfidk2/historique.csv";

void sdBegin() {
  sdOk = SD.begin(PIN_SD_CS, SPI, 4000000, "/sd", 2);   // 2 fichiers ouverts maxi : économise la mémoire
  if (!sdOk) { Serial.println("Carte SD : absente ou illisible"); return; }
  if (!SD.exists("/rfidk2")) SD.mkdir("/rfidk2");
  if (!SD.exists(F_HIST)) { File f = SD.open(F_HIST, FILE_WRITE); if (f) { f.print("date;action;uid;matiere;couleur;poids;detail\n"); f.close(); } }
  Serial.printf("Carte SD : %llu Mo\n", SD.cardSize() / (1024ULL * 1024ULL));
}
bool sdEcrire(const char* chemin, const String& contenu) {
  if (!sdOk) return false;
  File f = SD.open(chemin, FILE_WRITE);
  if (!f) { sdOk = false; return false; }          // carte retirée
  f.print(contenu); f.close(); return true;
}
String sdLire(const char* chemin) {
  if (!sdOk || !SD.exists(chemin)) return "";
  File f = SD.open(chemin, FILE_READ); if (!f) return "";
  String s = f.readString(); f.close(); return s;
}
// ---- Menu « Carte SD » de l'écran ----
const char* SD_MENU[] = {"Relire la carte", "Sauvegarder", "Recharger depuis carte", "Retour"};
int sdMenuSel = 0;
String sdFichiers;                                   // aperçu des fichiers (pour l'écran)
void sdListeEcran() {
  sdFichiers = "";
  if (!sdOk) return;
  File d = SD.open("/rfidk2"); if (!d) return;
  int n = 0;
  for (File f = d.openNextFile(); f && n < 4; f = d.openNextFile(), n++) {
    String nom = f.name(); int sl = nom.lastIndexOf('/'); if (sl >= 0) nom = nom.substring(sl + 1);
    uint32_t t = f.size();
    sdFichiers += nom + (f.isDirectory() ? "/" : "  " + (t < 1024 ? String(t) + " o" : String(t / 1024) + " ko")) + "\n";
  }
}
void sdRelire() {                                    // carte insérée après le démarrage
  SD.end(); sdBegin(); sdListeEcran();
  if (sdOk) Serial.println("Carte SD relue : OK"); else Serial.println("Carte SD relue : absente");
}
int sdLignesHist() {
  if (!sdOk) return 0;
  File f = SD.open(F_HIST, FILE_READ); if (!f) return 0;
  int n = 0; while (f.available()) if (f.read() == '\n') n++;
  f.close(); return n > 0 ? n - 1 : 0;
}
// date et heure (si le Wi-Fi de la box a donné l'heure), sinon temps depuis le démarrage
String horodatage() {
  time_t t = time(nullptr);
  if (t > 1700000000) { struct tm tm; localtime_r(&t, &tm); char b[24]; strftime(b, sizeof(b), "%Y-%m-%d %H:%M:%S", &tm); return b; }
  return "démarrage+" + String(millis() / 1000) + "s";
}
void histLog(const String& action, const String& uid, const String& f, const String& c, const String& l, const String& detail) {
  if (!sdOk) return;
  File fh = SD.open(F_HIST, FILE_APPEND);
  if (!fh) { sdOk = false; return; }
  String d = detail; d.replace(";", ",");
  fh.print(horodatage() + ";" + action + ";" + uid + ";" + f + ";" + c + ";" + l + ";" + d + "\n");
  fh.close();
}
// La mémoire interne (NVS) accepte ~4000 caractères par entrée : on coupe proprement
String limiter(const String& s, int max = 3800) {
  if ((int)s.length() <= max) return s;
  int cut = s.lastIndexOf('\n', max); return cut > 0 ? s.substring(0, cut + 1) : "";
}

// ======================================================================
//  Bibliothèque (mémoire interne + carte SD)
// ======================================================================
uint32_t libVer = 1;             // change à chaque modification de la bibliothèque (la page web se met à jour)
void libSave() {
  libVer++; redraw = true;
  String s;
  for (int i = 0; i < libCount; i++)
    s += lib[i].n + "|" + lib[i].f + "|" + lib[i].c + "|" + lib[i].l + "|" + lib[i].v + "\n";
  prefs.putString("lib", limiter(s));
  prefs.putInt("sel", sel);
  sdEcrire(F_LIB, s);
}
void libAdd(const String& n, const String& f, const String& c, const String& l, const String& v) {
  if (libCount >= LIB_MAX) return;
  lib[libCount++] = { cleanName(n), clean(f, 6), clean(c, 6), clean(l, 4), clean(v, 4) };
}
void libLoad() {
  String s = sdLire(F_LIB);                 // la carte SD (complète) d'abord
  if (!s.length()) s = prefs.getString("lib", "");
  libCount = 0;
  int start = 0;
  while (start < (int)s.length() && libCount < LIB_MAX) {
    int end = s.indexOf('\n', start); if (end < 0) end = s.length();
    String line = s.substring(start, end); start = end + 1;
    String p[5]; int k = 0, a = 0;
    for (int i = 0; i <= (int)line.length() && k < 5; i++)
      if (i == (int)line.length() || line[i] == '|') { p[k++] = line.substring(a, i); a = i + 1; }
    if (k == 5) lib[libCount++] = { p[0], p[1], p[2], p[3], p[4] };
  }
  if (libCount == 0) {   // quelques exemples au premier démarrage
    libAdd("PLA blanc", "101001", "FFFFFF", "0330", "0276");
    libAdd("PLA noir",  "101001", "000000", "0330", "0276");
    libAdd("PLA rouge", "101001", "FF0000", "0330", "0276");
    libAdd("PETG noir", "100003", "000000", "0330", "0276");
    libSave();
  }
  // Ancien exemple "PETG noir" enregistré avec un mauvais code (101002 = Hyper L-W PLA)
  bool fix = false;
  for (int i = 0; i < libCount; i++)
    if (lib[i].f == "101002" && lib[i].n.startsWith("PETG")) { lib[i].f = "100003"; fix = true; }
  if (fix) libSave();
  sel = constrain(prefs.getInt("sel", 0), 0, libCount - 1);
}

// ======================================================================
//  Mes matières (marques absentes de la liste de la K2)
//  Le tag reçoit le code de la matière de BASE (connu de la K2) ;
//  marque, nom et températures restent dans le lecteur.
// ======================================================================
struct UMat { String b, n, c, tb, tp; };
#define UMAT_MAX 50
UMat umat[UMAT_MAX];
int umatCount = 0;

String digits(String s, int n) { String o; for (char c : s) if (isdigit((unsigned char)c)) o += c; return o.substring(0, n); }
void umatSave() {
  String s;
  for (int i = 0; i < umatCount; i++) s += umat[i].b + "|" + umat[i].n + "|" + umat[i].c + "|" + umat[i].tb + "|" + umat[i].tp + "\n";
  prefs.putString("mats", limiter(s));
  sdEcrire(F_MATS, s);
}
void umatAdd(const String& b, const String& n, const String& c, const String& tb, const String& tp) {
  if (umatCount >= UMAT_MAX) return;
  umat[umatCount++] = { cleanName(b), cleanName(n), clean(c, 6), digits(tb, 3), digits(tp, 3) };
}
void umatLoad() {
  String s = sdLire(F_MATS);
  if (!s.length()) s = prefs.getString("mats", "");
  umatCount = 0; int start = 0;
  while (start < (int)s.length() && umatCount < UMAT_MAX) {
    int end = s.indexOf('\n', start); if (end < 0) end = s.length();
    String line = s.substring(start, end); start = end + 1;
    String p[5]; int k = 0, a = 0;
    for (int i = 0; i <= (int)line.length() && k < 5; i++)
      if (i == (int)line.length() || line[i] == '|') { p[k++] = line.substring(a, i); a = i + 1; }
    if (k == 5) umat[umatCount++] = { p[0], p[1], p[2], p[3], p[4] };
  }
}

// ======================================================================
//  Inventaire des bobines (stock) : une ligne par bobine taguée (UID du tag)
//   mémoire interne de l'appareil : /stock.csv (LittleFS, 300 bobines)
//   + copie sur la carte SD : /rfidk2/stock.csv
//   états : 0 = en stock (rangée), 1 = en service (sur l'imprimante), 2 = vide
// ======================================================================
// Le tableau du stock est réservé au démarrage : 300 bobines si la puce a de la PSRAM, sinon 150
// (la mémoire interne de l'ESP32-S3 est juste avec l'écran, le Wi-Fi, le Bluetooth et la carte SD).
int stkMax = 150;
Bob* stk = nullptr;
#define STK_MAX stkMax
void stockReserver() {
  stkMax = psramFound() ? 300 : 150;
  void* m = psramFound() ? ps_malloc(sizeof(Bob) * stkMax) : malloc(sizeof(Bob) * stkMax);
  if (!m) { stkMax = 60; m = malloc(sizeof(Bob) * stkMax); }
  stk = (Bob*)m;
  for (int i = 0; i < stkMax; i++) new (&stk[i]) Bob();
}
int stkCount = 0;
uint32_t stkVer = 1;
const char* F_STOCK = "/rfidk2/stock.csv";
const char* ETATS[] = {"En stock", "En service", "Vide"};
bool memOk = false;              // mémoire interne (LittleFS) disponible
String stkAjout;                 // UID de la dernière bobine ajoutée au stock (après validation)
String stkPropose;               // UID d'une bobine scannée, pas encore en stock : attend ta validation
const char* F_STOCK_MEM = "/stock.csv";
void bleSend(const String& s);
String dateCourte() {
  time_t t = time(nullptr);
  if (t > 1700000000) { struct tm tm; localtime_r(&t, &tm); char b[12]; strftime(b, sizeof(b), "%Y-%m-%d", &tm); return b; }
  return "";
}
void stockSave() {
  String s;
  for (int i = 0; i < stkCount; i++) { Bob& b = stk[i]; s += b.uid + "|" + b.f + "|" + b.c + "|" + b.l + "|" + b.v + "|" + String(b.st) + "|" + b.d + "|" + b.n + "|" + String(b.g) + "|" + b.p + "|" + b.e + "|" + b.o + "\n"; }
  if (memOk) { File f = LittleFS.open(F_STOCK_MEM, "w"); if (f) { f.print(s); f.close(); } }
  else prefs.putString("stock", limiter(s));      // secours si la mémoire interne n'est pas montée
  sdEcrire(F_STOCK, s);
  stkVer++; redraw = true;
  bleSend("STV|" + String(stkVer));
}
void stockParse(const String& s);
void stockLoad() {                                   // au démarrage : mémoire interne d'abord
  String s;
  if (memOk) { File f = LittleFS.open(F_STOCK_MEM, "r"); if (f) { s = f.readString(); f.close(); } }
  if (!s.length()) s = sdLire(F_STOCK);              // première fois : reprise de la carte SD
  if (!s.length()) s = prefs.getString("stock", ""); // ou de l'ancienne sauvegarde
  stockParse(s);
}
void stockLoadSD() {                                 // « recharger depuis la carte SD »
  String s = sdLire(F_STOCK);
  if (s.length()) { stockParse(s); stockSave(); }    // la copie de la carte remplace la mémoire interne
}
void stockParse(const String& s) {
  stkCount = 0; int a = 0;
  while (a < (int)s.length() && stkCount < STK_MAX) {
    int e = s.indexOf('\n', a); if (e < 0) e = s.length();
    String l = s.substring(a, e); a = e + 1;
    String p[12]; int k = 0, q = 0;
    for (int i = 0; i <= (int)l.length() && k < 12; i++)
      if (i == (int)l.length() || l[i] == '|') { p[k++] = l.substring(q, i); q = i + 1; }
    if (k >= 6 && p[0].length()) {
      Bob& b = stk[stkCount++];
      b.uid = p[0]; b.f = p[1]; b.c = p[2]; b.l = p[3]; b.v = p[4]; b.st = constrain(p[5].toInt(), 0, 2);
      b.d = k > 6 ? p[6] : ""; b.n = k > 7 ? p[7] : "";
      b.g = k > 8 && p[8].length() ? p[8].toInt() : -1;
      b.p = k > 9 ? p[9] : ""; b.e = k > 10 ? p[10] : ""; b.o = k > 11 ? p[11] : "";
    }
  }
}
int stockFind(const String& uid) { for (int i = 0; i < stkCount; i++) if (stk[i].uid == uid) return i; return -1; }
void bleSendLib();
String nomAuto(const String& f, const String& c, const String& l);
// une bobine du stock dont le filament n'est pas dans la bibliothèque y est ajoutée (visible sur l'écran de démarrage)
bool libDepuisStock(const Bob& b) {
  if (b.st == 2 || !b.f.length()) return false;      // bobine vide : pas besoin
  for (int k = 0; k < libCount; k++) if (lib[k].f == b.f && lib[k].c.equalsIgnoreCase(b.c) && lib[k].l == b.l) return false;
  if (libCount >= LIB_MAX) return false;
  libAdd(b.n.length() ? b.n : nomAuto(b.f, b.c, b.l), b.f, b.c, b.l, b.v);
  return true;
}
String nomAuto(const String& f, const String& c, const String& l) {   // nom lisible pour une bobine scannée
  for (int k = 0; k < libCount; k++) if (lib[k].f == f && lib[k].c.equalsIgnoreCase(c)) return lib[k].n;
  return matName(f) + " " + nomCouleur(c);
}
// écriture d'un tag : la bobine est (re)mise « en stock » ; simple lecture : ajoutée si elle est inconnue
void evenement(const char* type, const Bob& b);     // domotique (plus bas)
extern int domoSeuil;
int grNominal(const String& l) { String w = weightName(l); return w.indexOf("kg") > 0 ? w.toInt() * 1000 : w.toInt() > 0 ? w.toInt() : 1000; }
int grReste(const Bob& b) { return b.g >= 0 ? b.g : grNominal(b.l); }
void stockMaj(const String& uid, const String& f, const String& c, const String& l, const String& v, const String& n, bool ecriture) {
  int i = stockFind(uid); bool nouvelle = false;
  if (i < 0) {
    if (stkCount >= STK_MAX) {                       // plus de place : on oublie la plus ancienne bobine vide
      int vieux = -1; for (int k = 0; k < stkCount; k++) if (stk[k].st == 2) { vieux = k; break; }
      if (vieux < 0) return;
      for (int k = vieux; k < stkCount - 1; k++) stk[k] = stk[k + 1];
      stkCount--;
    }
    i = stkCount++; stk[i] = Bob(); stk[i].uid = uid; stk[i].d = dateCourte(); nouvelle = true;
    if (!ecriture) stkAjout = uid;                   // nouvelle bobine validée après un scan
  } else if (!ecriture && stk[i].f == f && stk[i].c == c && stk[i].l == l) return;   // déjà connue : rien ne change
  Bob& b = stk[i]; b.f = f; b.c = c; b.l = l; b.v = v; if (n.length()) b.n = n;
  if (!b.n.length()) b.n = nomAuto(f, c, l);
  if (ecriture) { b.st = 0; b.d = dateCourte(); b.g = -1; }   // tag réécrit = bobine neuve, pleine
  if (libDepuisStock(b)) { libSave(); bleSendLib(); }
  stockSave();
  evenement(nouvelle ? "ajoutee" : "reecrite", b);
}
void stockEtat(const String& uid, int st) {
  int i = stockFind(uid); if (i < 0) return;
  int avant = stk[i].st; stk[i].st = constrain(st, 0, 2); stockSave();
  if (stk[i].st != avant) evenement(stk[i].st == 2 ? "vide" : stk[i].st == 1 ? "en_service" : "en_stock", stk[i]);
}
// poids restant (grammes) ; 0 g = bobine vide
void stockPoids(const String& uid, int g) {
  int i = stockFind(uid); if (i < 0) return;
  int avant = grReste(stk[i]);
  stk[i].g = constrain(g, -1, 5000);
  if (stk[i].g == 0) stk[i].st = 2;
  else if (stk[i].st == 2 && stk[i].g > 0) stk[i].st = 0;
  stockSave();
  int apres = grReste(stk[i]);
  if (apres == 0 && avant > 0) evenement("vide", stk[i]);
  else if (apres <= domoSeuil && avant > domoSeuil) evenement("presque_vide", stk[i]);
  else evenement("poids", stk[i]);
}
// prix d'achat (€) et emplacement (CFS 1, étagère…)
String prixPropre(String x) {
  x.replace(",", "."); String o; bool pt = false;
  for (char c : x) { if (isdigit((unsigned char)c)) o += c; else if (c == '.' && !pt) { o += c; pt = true; } }
  return o.substring(0, 8);
}
String notePropre(String x) { x.replace("|", "/"); x.replace("\n", " "); x.replace("\r", " "); x.replace(";", ","); x.trim(); return x.substring(0, 80); }
void stockInfo(const String& uid, const String& prix, const String& lieu, const String& note) {
  int i = stockFind(uid); if (i < 0) return;
  stk[i].p = prixPropre(prix);
  String e = cleanName(lieu); stk[i].e = e.substring(0, 20);
  stk[i].o = notePropre(note);
  stockSave();
}
void stockSuppr(const String& uid) {
  int i = stockFind(uid); if (i < 0) return;
  Bob b = stk[i];
  for (int k = i; k < stkCount - 1; k++) stk[k] = stk[k + 1];
  stkCount--; stockSave();
  evenement("supprimee", b);
}
// bobine sans tag : identifiant « M » + 7 chiffres hexa
// modification déjà reçue (l'appli renvoie sa file d'attente) : la 1re bobine existe déjà
bool dejaFait(String ids) {
  if (!ids.length()) return false;
  int v = ids.indexOf(','); String id = v < 0 ? ids : ids.substring(0, v); id.trim(); id.toUpperCase();
  return stockFind(id) >= 0;
}
// identifiants imposés par l'appli (bobines créées hors ligne sur le téléphone) : « M1234ABC,M5678DEF »
String idsImposes;
String uidManuel() {
  while (idsImposes.length()) {
    int v = idsImposes.indexOf(','); String id = v < 0 ? idsImposes : idsImposes.substring(0, v);
    idsImposes = v < 0 ? "" : idsImposes.substring(v + 1);
    id.trim(); id.toUpperCase();
    bool bon = id.length() == 8 && id[0] == 'M';
    for (int i = 1; i < 8 && bon; i++) bon = isxdigit((unsigned char)id[i]);
    if (bon && stockFind(id) < 0) return id;
  }
  char b[9];
  do snprintf(b, sizeof(b), "M%07lX", (unsigned long)(esp_random() & 0xFFFFFFF)); while (stockFind(b) >= 0);
  return b;
}
// copie d'une bobine (lot identique, ou bobine sans tag) : n exemplaires neufs et pleins
int stockCopie(const String& uid, int n) {
  int i = stockFind(uid); if (i < 0) return 0;
  Bob m = stk[i]; int fait = 0;
  for (int k = 0; k < constrain(n, 1, 20) && stkCount < STK_MAX; k++, fait++) {
    Bob& b = stk[stkCount++]; b = m; b.uid = uidManuel(); b.st = 0; b.g = -1; b.d = dateCourte();
  }
  if (fait) { stockSave(); evenement("ajoutee", stk[stkCount - 1]); }
  return fait;
}
// nouvelle bobine (sans tag) à partir d'un filament de la bibliothèque
int stockNouveau(int li, int n) {
  if (li < 0 || li >= libCount) return 0;
  Fil& e = lib[li]; int fait = 0;
  for (int k = 0; k < constrain(n, 1, 20) && stkCount < STK_MAX; k++, fait++) {
    Bob& b = stk[stkCount++]; b = Bob(); b.uid = uidManuel(); b.f = e.f; b.c = e.c; b.l = e.l; b.v = e.v; b.n = e.n; b.d = dateCourte();
  }
  if (fait) { stockSave(); evenement("ajoutee", stk[stkCount - 1]); }
  return fait;
}
// import (depuis la page : fichier Excel converti) : une ligne = uid|f|c|l|v|état|date|nom|g|prix|lieu|notes
// même UID : la bobine est mise à jour ; UID vide : nouvelle bobine sans tag
int stockImport(const String& d) {
  int a = 0, n = 0;
  while (a < (int)d.length()) {
    int e = d.indexOf('\n', a); if (e < 0) e = d.length();
    String l = d.substring(a, e); a = e + 1;
    String p[12]; int k = 0, q = 0;
    for (int i = 0; i <= (int)l.length() && k < 12; i++)
      if (i == (int)l.length() || l[i] == '|') { p[k++] = l.substring(q, i); q = i + 1; }
    if (k < 6 || p[1].length() != 6) continue;
    String uid; for (char c : p[0]) if (isalnum((unsigned char)c)) uid += (char)toupper(c);
    uid = uid.substring(0, 20); if (!uid.length()) uid = uidManuel();
    int i = stockFind(uid);
    if (i < 0) { if (stkCount >= STK_MAX) break; i = stkCount++; stk[i] = Bob(); stk[i].uid = uid; }
    Bob& b = stk[i];
    b.f = clean(p[1], 6); b.c = clean(p[2], 6); b.l = clean(p[3], 4); b.v = clean(p[4], 4);
    b.st = constrain(p[5].toInt(), 0, 2); b.d = k > 6 ? cleanName(p[6]) : ""; b.n = k > 7 ? cleanName(p[7]) : "";
    b.g = k > 8 && p[8].length() ? constrain((int)p[8].toInt(), 0, 5000) : -1;
    b.p = k > 9 ? prixPropre(p[9]) : ""; b.e = k > 10 ? cleanName(p[10]).substring(0, 20) : ""; b.o = k > 11 ? notePropre(p[11]) : "";
    if (!b.n.length()) b.n = nomAuto(b.f, b.c, b.l);
    n++;
  }
  if (n) { bool aj = false; for (int i = 0; i < stkCount; i++) aj |= libDepuisStock(stk[i]); if (aj) libSave(); stockSave(); }
  return n;
}
int stockPareilles(const Bob& r) {                   // bobines identiques encore en stock
  int n = 0;
  for (int i = 0; i < stkCount; i++) if (stk[i].st == 0 && stk[i].f == r.f && stk[i].c == r.c && stk[i].l == r.l) n++;
  return n;
}
// nombre de bobines en stock (et en service) pour un filament de la bibliothèque
int stockDuFil(const Fil& e, int etat) {
  int n = 0;
  for (int i = 0; i < stkCount; i++)
    if (stk[i].st == etat && stk[i].f == e.f && stk[i].c.equalsIgnoreCase(e.c) && stk[i].l == e.l) n++;
  return n;
}
String stockCsv() {                                  // pour Excel (séparateur ;)
  // les codes sont écrits ="..." pour qu'Excel les garde tels quels (zéros devant, pas de 6.3E+41)
  String s = "\xEF\xBB\xBF" "UID;Nom;Matière;Code matière;Couleur;Code couleur;Poids;Code poids;Restant (g);Prix (€);Emplacement;Fournisseur;État;Date;Notes\n";
  auto txt = [](const String& x) { return "=\"" + x + "\""; };
  for (int i = 0; i < stkCount; i++) {
    Bob& b = stk[i];
    String px = b.p; px.replace(".", ",");            // virgule pour Excel en français
    s += txt(b.uid) + ";" + b.n + ";" + matName(b.f) + ";" + txt(b.f) + ";" + nomCouleur(b.c) + ";#" + b.c + ";" + weightName(b.l) + ";" + txt(b.l) + ";" +
         (b.g < 0 ? String("plein") : String(b.g)) + ";" + px + ";" + b.e + ";" + txt(b.v) + ";" + ETATS[b.st] + ";" + b.d + ";" + b.o + "\n";
  }
  return s;
}

// ======================================================================
//  Bluetooth
// ======================================================================
void bleSend(const String& s) {
  if (!bleConnected || !bleTx) return;
  String m = s + "\n";
  bleTx->setValue((const uint8_t*)m.c_str(), m.length());
  bleTx->notify();
  delay(8);
}
void bleSendLib() {
  for (int i = 0; i < libCount; i++)
    bleSend("LIB|" + String(i) + "|" + lib[i].n + "|" + lib[i].f + "|" + lib[i].c + "|" + lib[i].l + "|" + lib[i].v);
  bleSend("LIBEND|" + String(sel) + "|" + String(libCount));
}

void bleSendMats() {
  for (int i = 0; i < umatCount; i++)
    bleSend("MAT|" + String(i) + "|" + umat[i].b + "|" + umat[i].n + "|" + umat[i].c + "|" + umat[i].tb + "|" + umat[i].tp);
  bleSend("MATEND|" + String(umatCount));
}

class SrvCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override { bleConnected = true; redraw = true; }
  void onDisconnect(NimBLEServer* s, NimBLEConnInfo& info, int reason) override {
    bleConnected = false; redraw = true;
    NimBLEDevice::startAdvertising();
  }
};
class RxCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    std::string v = c->getValue();
    BleMsg m; size_t n = v.size() < sizeof(m.t) - 1 ? v.size() : sizeof(m.t) - 1;
    memcpy(m.t, v.data(), n); m.t[n] = 0;
    xQueueSend(bleQueue, &m, 0);   // traité dans loop(), pas ici
  }
};

void bleBegin() {
  bleQueue = xQueueCreate(6, sizeof(BleMsg));
  NimBLEDevice::init("RFID-K2");
  NimBLEDevice::setMTU(247);
  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(new SrvCB());
  NimBLEService* svc = srv->createService("6E400001-B5A3-F393-E0A9-E50E24DCCA9E");
  NimBLECharacteristic* rx = svc->createCharacteristic("6E400002-B5A3-F393-E0A9-E50E24DCCA9E",
                                NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new RxCB());
  bleTx = svc->createCharacteristic("6E400003-B5A3-F393-E0A9-E50E24DCCA9E", NIMBLE_PROPERTY::NOTIFY);
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setName("RFID-K2");
  adv->addServiceUUID(svc->getUUID());
  adv->start();
}

// ======================================================================
//  Résultats (écran + LED + Wi-Fi + Bluetooth)
// ======================================================================
void report(bool ok, const String& m) {
  res.id++; res.ok = ok; res.msg = m;
  bleSend(String("RES|") + (ok ? "1|" : "0|") + m);
  Serial.println((ok ? "OK : " : "ERREUR : ") + m);
  if (!ok || modeTags) histLog(ok ? "tag divers" : "erreur", "", "", "", "", m);   // les écritures K2 sont notées à part
  touch();
  if (ok) rgb(0, 255, 0); else rgb(255, 0, 0);
  showScreen(SCR_RESULT, ok ? 3000 : 20000);       // une erreur reste 20 s (joystick : revenir)
}
void publishTag() {
  tag.id++; touch();
  histLog(tag.blank ? "lecture K2 (vierge)" : "lecture K2", tag.uid, tag.f, tag.c, tag.l, tag.blank ? "" : matName(tag.f));
  bleSend("TAG|" + tag.uid + "|" + (tag.blank ? "1" : "0") + "|" + tag.v + "|" + tag.f + "|" + tag.c + "|" + tag.l + "|" + tag.m);
  stkAjout = "";
  // bobine inconnue : elle n'entre PAS toute seule dans le stock, on attend ta validation
  stkPropose = (!tag.blank && stockFind(tag.uid) < 0) ? tag.uid : "";
  if (stkPropose.length()) bleSend("STP|" + tag.uid);
  if (tag.blank) rgb(255, 255, 255); else rgbHex(tag.c);
  showScreen(SCR_TAG, stkPropose.length() ? 20000 : 6000);
}
// validation : appui sur le joystick, bouton de la page web ou commande Bluetooth
bool stockValider(const String& uid) {
  if (!stkPropose.length() || uid != stkPropose || uid != tag.uid || tag.blank) return false;
  stkPropose = "";
  stockMaj(tag.uid, tag.f, tag.c, tag.l, tag.v, "", false);
  bleSend("STA|" + tag.uid);
  tag.id++;                                          // la page web se met à jour
  rgb(0, 255, 0); touch();
  showScreen(SCR_TAG, 6000);
  return true;
}
void stockIgnorer() { if (stkPropose.length()) { stkPropose = ""; tag.id++; bleSend("STI|" + tag.uid); } }

// ======================================================================
//  AES + RC522
// ======================================================================
// AES-128 intégré (plus besoin de mbedtls, absent du cœur ESP32 4.x)
static const uint8_t AES_SB[256] = {
0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16};
static uint8_t AES_ISB[256];
static uint8_t xt(uint8_t x) { return (x << 1) ^ ((x & 0x80) ? 0x1b : 0); }
static uint8_t gmul(uint8_t a, uint8_t b) { uint8_t r = 0; while (b) { if (b & 1) r ^= a; a = xt(a); b >>= 1; } return r; }
static void aesExpand(const uint8_t* key, uint8_t* rk) {   // 176 octets
  if (!AES_ISB[0x63] && !AES_ISB[0x7c]) for (int i = 0; i < 256; i++) AES_ISB[AES_SB[i]] = i;
  memcpy(rk, key, 16); uint8_t rc = 1;
  for (int i = 16; i < 176; i += 4) {
    uint8_t t[4] = {rk[i-4], rk[i-3], rk[i-2], rk[i-1]};
    if (i % 16 == 0) { uint8_t u = t[0]; t[0] = AES_SB[t[1]] ^ rc; t[1] = AES_SB[t[2]]; t[2] = AES_SB[t[3]]; t[3] = AES_SB[u]; rc = xt(rc); }
    for (int j = 0; j < 4; j++) rk[i+j] = rk[i-16+j] ^ t[j];
  }
}
static void aesBloc(bool enc, const uint8_t* rk, const uint8_t* in, uint8_t* out) {
  uint8_t s[16], t[16]; memcpy(s, in, 16);
  if (enc) {
    for (int i = 0; i < 16; i++) s[i] ^= rk[i];
    for (int r = 1; r <= 10; r++) {
      for (int i = 0; i < 16; i++) t[i] = AES_SB[s[(i + 4 * (i % 4)) % 16]];   // SubBytes + ShiftRows
      if (r < 10) for (int c = 0; c < 4; c++) {
        uint8_t* a = t + 4 * c; uint8_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];
        a[0] = xt(a0) ^ xt(a1) ^ a1 ^ a2 ^ a3; a[1] = a0 ^ xt(a1) ^ xt(a2) ^ a2 ^ a3;
        a[2] = a0 ^ a1 ^ xt(a2) ^ xt(a3) ^ a3; a[3] = xt(a0) ^ a0 ^ a1 ^ a2 ^ xt(a3);
      }
      for (int i = 0; i < 16; i++) s[i] = t[i] ^ rk[16 * r + i];
    }
  } else {
    for (int i = 0; i < 16; i++) s[i] ^= rk[160 + i];
    for (int r = 9; r >= 0; r--) {
      for (int i = 0; i < 16; i++) t[(i + 4 * (i % 4)) % 16] = AES_ISB[s[i]];  // InvShiftRows + InvSubBytes
      for (int i = 0; i < 16; i++) s[i] = t[i] ^ rk[16 * r + i];
      if (r > 0) for (int c = 0; c < 4; c++) {
        uint8_t* a = s + 4 * c; uint8_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];
        a[0] = gmul(a0,14) ^ gmul(a1,11) ^ gmul(a2,13) ^ gmul(a3,9);
        a[1] = gmul(a0,9) ^ gmul(a1,14) ^ gmul(a2,11) ^ gmul(a3,13);
        a[2] = gmul(a0,13) ^ gmul(a1,9) ^ gmul(a2,14) ^ gmul(a3,11);
        a[3] = gmul(a0,11) ^ gmul(a1,13) ^ gmul(a2,9) ^ gmul(a3,14);
      }
    }
  }
  memcpy(out, s, 16);
}
void aesRun(bool enc, const uint8_t* key, const uint8_t* in, uint8_t* out, size_t len, bool ecb) {
  uint8_t rk[176]; aesExpand(key, rk);
  uint8_t iv[16] = {0}, b[16];
  for (size_t i = 0; i < len; i += 16) {
    if (ecb) { aesBloc(enc, rk, in + i, out + i); continue; }
    if (enc) { for (int j = 0; j < 16; j++) b[j] = in[i + j] ^ iv[j]; aesBloc(true, rk, b, out + i); memcpy(iv, out + i, 16); }
    else { uint8_t c[16]; memcpy(c, in + i, 16); aesBloc(false, rk, c, b); for (int j = 0; j < 16; j++) out[i + j] = b[j] ^ iv[j]; memcpy(iv, c, 16); }
  }
}
void deriveKey(MFRC522::MIFARE_Key& key) {
  uint8_t b[16], o[16];
  for (int i = 0; i < 16; i++) b[i] = rfid.uid.uidByte[i % rfid.uid.size];
  aesRun(true, U_KEY, b, o, 16, true);
  memcpy(key.keyByte, o, 6);
}
String uidStr() {
  String s;
  for (byte i = 0; i < rfid.uid.size; i++) { if (rfid.uid.uidByte[i] < 0x10) s += "0"; s += String(rfid.uid.uidByte[i], HEX); }
  s.toUpperCase(); return s;
}
// Cherche un tag. wake=true réveille aussi un tag resté posé (déjà lu).
byte gainNormal = MFRC522::RxGain_23dB;   // gain de réception du RC522 (réglable sur la page)
bool authSecteur(uint8_t sect, bool ecriture);
bool findCard(bool wake);
void touch();
bool silence = false;                      // true pendant le test de réception (pas de journal à chaque essai)
const byte GAINS[] = {MFRC522::RxGain_18dB, MFRC522::RxGain_23dB, MFRC522::RxGain_33dB, MFRC522::RxGain_38dB, MFRC522::RxGain_43dB, MFRC522::RxGain_48dB};
const int GAINS_DB[] = {18, 23, 33, 38, 43, 48};
// Test de réception : pour chaque gain, 15 essais « réveiller le tag + le sélectionner » (sans clé)
String testReception() {
  String j = "{\"g\":[";
  String uid, type;
  silence = true;
  for (int gi = 0; gi < 6; gi++) {
    rfid.PCD_SetAntennaGain(GAINS[gi]);
    int ok = 0, vu = 0; uint32_t total = 0;
    // test purement radio (sans clé) : réveil du tag (WUPA), puis sélection complète (anticollision + SELECT)
    rfid.PCD_StopCrypto1(); rfid.PCD_AntennaOff(); delay(20); rfid.PCD_AntennaOn(); delay(20);
    for (int n = 0; n < 15; n++) {
      uint32_t t0 = millis();
      byte atqa[2]; byte taille = sizeof(atqa);
      bool repond = false;
      for (int r = 0; r < 2 && !repond; r++) repond = rfid.PICC_WakeupA(atqa, &taille) == MFRC522::STATUS_OK;
      if (repond) {
        vu++;
        if (rfid.PICC_Select(&rfid.uid) == MFRC522::STATUS_OK) {
          ok++; total += millis() - t0;
          uid = uidStr(); type = rfid.PICC_GetTypeName(rfid.PICC_GetType(rfid.uid.sak));
        }
        rfid.PICC_HaltA();                          // le tag se rendort : l'essai suivant doit le réveiller à nouveau
      }
      delay(10);
      touch();
    }
    j += String(gi ? "," : "") + "{\"db\":" + String(GAINS_DB[gi]) + ",\"vu\":" + String(vu) + ",\"ok\":" + String(ok) + ",\"ms\":" + String(ok ? total / ok : 0) + "}";
    Serial.printf("Test réception %d dB : tag vu %d/15, lu %d/15\n", GAINS_DB[gi], vu, ok);
  }
  silence = false;
  rfid.PCD_SetAntennaGain(gainNormal);
  int gn = 23; for (int i = 0; i < 6; i++) if (GAINS[i] == gainNormal) gn = GAINS_DB[i];
  return j + "],\"uid\":\"" + uid + "\",\"type\":\"" + jsonEsc(type) + "\",\"normal\":" + String(gn) + "}";
}
bool findCard(bool wake) {
  if (!wake) return rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial();
  // Tag peut-être déjà posé (déjà lu, donc en pause) : on coupe le champ radio un instant,
  // le tag redémarre et répond comme s'il venait d'être posé.
  rfid.PCD_StopCrypto1();
  rfid.PCD_AntennaOff(); delay(8);
  rfid.PCD_AntennaOn();  delay(8);
  return rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial();
}
void reselect() {                     // remet le tag à zéro (coupure du champ radio) puis le resélectionne
  rfid.PCD_StopCrypto1();
  for (int i = 0; i < 3; i++) {
    rfid.PCD_AntennaOff(); delay(8);
    rfid.PCD_AntennaOn();  delay(8);     // le tag redémarre comme s'il venait d'être posé
    if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) return;
  }
}
// Clé qui a ouvert le secteur 1 (servira pour l'écriture)
byte s1Cmd = 0x60; uint8_t s1Key[6]; String s1Uid;
String authErr;                                     // réponse du lecteur au dernier essai de clé (diagnostic)   // retenue pour ce tag : on la réessaie en premier
// 1 = clé Creality, 2 = clé usine (vierge), 3 = autre clé connue (tag déjà utilisé en « Tags divers »), 0 = échec
int authSector1(MFRC522::MIFARE_Key& derived) {
  deriveKey(derived);
  const byte A = MFRC522::PICC_CMD_MF_AUTH_KEY_A, B = MFRC522::PICC_CMD_MF_AUTH_KEY_B;
  static const uint8_t FF[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  static const uint8_t ND[6] = {0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7};
  static const uint8_t MA[6] = {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5};
  static const uint8_t ZE[6] = {0, 0, 0, 0, 0, 0};
  static int s1Code = 0;
  struct Essai { byte cmd; const uint8_t* key; int code; } essais[] = {
    {s1Cmd, s1Key, s1Code},                         // la clé qui a marché à la lecture de ce même tag
    {A, derived.keyByte, 1}, {B, derived.keyByte, 1}, {A, FF, 2}, {B, FF, 3}, {A, ND, 3}, {A, MA, 3}, {B, MA, 3}, {A, ZE, 3} };
  bool memeTag = s1Uid.length() && s1Uid == uidStr() && s1Code;
  bool dejaEssaye = false;
  for (unsigned i = memeTag ? 0 : 1; i < sizeof(essais) / sizeof(essais[0]); i++) {
    if (dejaEssaye) reselect();
    dejaEssaye = true;
    MFRC522::MIFARE_Key kk; memcpy(kk.keyByte, essais[i].key, 6);
    MFRC522::StatusCode st = rfid.PCD_Authenticate(essais[i].cmd, 7, &kk, &rfid.uid);
    authErr = String(rfid.GetStatusCodeName(st));
    Serial.printf("Essai clé %u : %s\n", i, authErr.c_str());
    if (st == MFRC522::STATUS_OK) {
      int code = essais[i].code;
      s1Cmd = essais[i].cmd; if (essais[i].key != s1Key) memcpy(s1Key, essais[i].key, 6); s1Code = code; s1Uid = uidStr();
      Serial.printf("Secteur 1 ouvert (essai %u)\n", i);
      return code;
    }
  }
  Serial.println("Secteur 1 : aucune clé connue");
  s1Uid = "";
  return 0;
}
void endCard() { rfid.PICC_HaltA(); rfid.PCD_StopCrypto1(); }

bool looksValid(const uint8_t* p) { for (int i = 0; i < 34; i++) if (!isalnum(p[i])) return false; return true; }

void readCard() {
  tag.uid = uidStr(); tag.blank = false; tag.v = tag.f = tag.c = tag.l = tag.m = "";
  if (rfid.PICC_GetType(rfid.uid.sak) != MFRC522::PICC_TYPE_MIFARE_1K) {
    endCard(); report(false, "Tag non compatible K2 : il faut un MIFARE Classic 1K"); return; }
  MFRC522::MIFARE_Key k;
  int a = authSector1(k);
  if (a == 0) { endCard(); report(false, "Clé refusée (" + authErr + ")"); return; }
  if (a >= 2) { endCard(); tag.blank = true; publishTag(); return; }   // vierge ou réutilisable
  uint8_t enc[48], b[18]; byte sz;
  for (int i = 0; i < 3; i++) {
    sz = sizeof(b);
    if (rfid.MIFARE_Read(4 + i, b, &sz) != MFRC522::STATUS_OK) { endCard(); report(false, "Lecture interrompue"); return; }
    memcpy(enc + i * 16, b, 16);
  }
  endCard();
  uint8_t p[49]; p[48] = 0;
  aesRun(false, D_KEY, enc, p, 48, true); tag.m = "ecb";
  if (!looksValid(p)) { aesRun(false, D_KEY, enc, p, 48, false); tag.m = "cbc"; }
  if (!looksValid(p)) { report(false, "Tag au contenu inconnu"); return; }
  String s = String((char*)p);
  tag.v = s.substring(5, 9); tag.f = s.substring(11, 17); tag.c = s.substring(18, 24); tag.l = s.substring(24, 28);
  Serial.println("Lu : " + s + " (" + tag.m + ")");
  publishTag();
}

// Ouvre le secteur 1 avec une clé donnée (A ou B) après avoir réveillé le tag
bool authSect1(byte cmd, const uint8_t* key6) {
  MFRC522::MIFARE_Key kk; memcpy(kk.keyByte, key6, 6);
  reselect();
  return rfid.PCD_Authenticate(cmd, 7, &kk, &rfid.uid) == MFRC522::STATUS_OK;
}
// Écrit les 3 blocs de données ; renvoie "" si tout va bien, sinon le code d'erreur du lecteur
String ecrireBlocs(const uint8_t* enc) {
  for (int i = 0; i < 3; i++) {
    MFRC522::StatusCode st = rfid.MIFARE_Write(4 + i, (byte*)enc + i * 16, 16);
    if (st != MFRC522::STATUS_OK) return String(rfid.GetStatusCodeName(st));
  }
  return "";
}

void writeCard() {
  reselect();                                       // tag remis à zéro : même état qu'à la lecture
  String uid = uidStr();
  if (rfid.PICC_GetType(rfid.uid.sak) != MFRC522::PICC_TYPE_MIFARE_1K) { endCard(); report(false, "Tag non compatible K2 : il faut un MIFARE Classic 1K"); return; }
  MFRC522::MIFARE_Key k;
  int a = authSector1(k);
  if (a == 0) { endCard(); report(false, "Clé refusée (" + authErr + ")"); return; }
  uint8_t plain[48], enc[48];
  memcpy(plain, job.data.c_str(), 48);
  aesRun(true, D_KEY, plain, enc, 48, modeECB);

  // 1er essai avec la clé qui a ouvert le tag, puis les autres clés possibles
  const byte A = MFRC522::PICC_CMD_MF_AUTH_KEY_A, B = MFRC522::PICC_CMD_MF_AUTH_KEY_B;
  const uint8_t FF6[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  uint8_t cle0[6]; memcpy(cle0, s1Key, 6); byte cmd0 = s1Cmd;
  struct Essai { byte cmd; const uint8_t* key; } essais[] = { {cmd0, cle0}, {B, k.keyByte}, {B, FF6}, {A, FF6} };
  String err; bool ok = false;
  // L'écriture demande plus d'énergie au tag que la lecture : on essaie plusieurs réglages du lecteur.
  const byte gains[] = {gainNormal, MFRC522::RxGain_23dB, MFRC522::RxGain_18dB, MFRC522::RxGain_33dB};
  const char* gNom[] = {"normal", "23 dB", "18 dB", "33 dB"};
  for (int g = 0; g < 4 && !ok; g++) {
    rfid.PCD_SetAntennaGain(gains[g]);
    for (int i = 0; i < 4 && !ok; i++)
      for (int r = 0; r < 2 && !ok; r++) {            // 2 tentatives par clé (liaison radio parfois faible)
        if (!(g == 0 && i == 0 && r == 0) && !authSect1(essais[i].cmd, essais[i].key)) { if (!err.length()) err = "clé refusée"; continue; }
        err = ecrireBlocs(enc);
        ok = !err.length();
        Serial.printf("Écriture (gain %s, clé %d) : %s\n", gNom[g], i, ok ? "OK" : err.c_str());
      }
  }
  rfid.PCD_SetAntennaGain(gainNormal);   // retour au réglage normal
  if (!ok) {
    endCard();
    Serial.println("Écriture impossible : " + err);
    report(false, "Écriture refusée (" + err + ") : tag bien centré ?");
    return;
  }
  String alerte;
  if (a >= 2) {                                     // on lui donne la clé Creality, comme un tag d'origine
    uint8_t t[16]; memcpy(t, k.keyByte, 6);
    t[6] = 0xFF; t[7] = 0x07; t[8] = 0x80; t[9] = 0x69;
    memcpy(t + 10, k.keyByte, 6);
    bool cle = rfid.MIFARE_Write(7, t, 16) == MFRC522::STATUS_OK;
    if (!cle && authSect1(A, FF6)) cle = rfid.MIFARE_Write(7, t, 16) == MFRC522::STATUS_OK;
    if (!cle && authSect1(B, FF6)) cle = rfid.MIFARE_Write(7, t, 16) == MFRC522::STATUS_OK;
    if (!cle) { Serial.println("Clé Creality non posée"); alerte = " (clé K2 non posée : la K2 risque de ne pas le lire)"; }
  }
  endCard();
  histLog("écriture K2", uid, job.data.substring(11, 17), job.data.substring(18, 24), job.data.substring(24, 28), job.label);
  stockMaj(uid, job.data.substring(11, 17), job.data.substring(18, 24), job.data.substring(24, 28), job.data.substring(5, 9), job.label, true);
  report(true, "Tag écrit : " + job.label + alerte);
  rgbHex(job.col);
}

// Prépare une écriture (depuis le joystick, le Wi-Fi ou le Bluetooth)
void startJob(String f, String c, String l, String v, const String& label) {
  f = clean(f, 6); c = clean(c, 6); l = clean(l, 4); v = clean(v, 4);
  char serial[7]; snprintf(serial, sizeof(serial), "%06lu", (unsigned long)(esp_random() % 1000000));
  job.data = "AB124" + v + "A2" + f + "0" + c + l + String(serial) + "00000000000000";
  if (job.data.length() != 48) { report(false, "Données invalides"); return; }
  job.label = label.length() ? label : matName(f) + " #" + c;
  job.col = c;
  job.kind = JOB_K2;
  job.active = true;
  job.deadline = millis() + 15000;
  bleSend("RES|2|Pose le tag sur le lecteur");
  showScreen(SCR_ARMED);
}

// ======================================================================
//  TAGS DIVERS : lecture / écriture NFC standard (NDEF)
//  - NTAG213/215/216 et MIFARE Ultralight (stickers, cartes NFC)
//  - MIFARE Classic 1K (cartes et porte-clés du kit) au format NFC Forum
//  La page web prépare le message NDEF (texte, lien, Wi-Fi, contact...),
//  le lecteur se contente de l'écrire / le lire.
// ======================================================================
#define NMAX 760
uint8_t nbuf[NMAX];                    // message NDEF à écrire / lu
int nlen = 0;
struct TagX { uint32_t id = 0; String type, uid, info, hex; int cap = 0; } tagx;

const uint8_t K_FF[6]   = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
const uint8_t K_NDEF[6] = {0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7};
const uint8_t K_MAD[6]  = {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5};

String hexOf(const uint8_t* d, int n) {
  const char* H = "0123456789ABCDEF"; String o; o.reserve(n * 2);
  for (int i = 0; i < n; i++) { o += H[d[i] >> 4]; o += H[d[i] & 15]; }
  return o;
}
int fromHex(const String& h, uint8_t* out, int max) {
  int n = 0;
  for (int i = 0; i + 1 < (int)h.length() && n < max; i += 2) {
    char b[3] = { h[i], h[i + 1], 0 };
    out[n++] = (uint8_t)strtol(b, nullptr, 16);
  }
  return n;
}

// ---------- NTAG / Ultralight ----------
bool ulRead16(uint8_t page, uint8_t* out) {
  uint8_t b[18]; byte sz = sizeof(b);
  if (rfid.MIFARE_Read(page, b, &sz) != MFRC522::STATUS_OK) return false;
  memcpy(out, b, 16); return true;
}
int ulCapacite() {                        // octets disponibles pour les données (page CC)
  uint8_t b[16];
  if (!ulRead16(3, b) || b[0] != 0xE1) return 0;
  return b[2] * 8;
}
// cherche le bloc NDEF (TLV 0x03) dans une zone mémoire
bool trouverNdef(const uint8_t* m, int n, uint8_t* msg, int& len) {
  int i = 0;
  while (i < n) {
    uint8_t t = m[i];
    if (t == 0x00) { i++; continue; }
    if (t == 0xFE) return false;
    if (i + 1 >= n) return false;
    int l = m[i + 1], h = 2;
    if (l == 0xFF) { if (i + 3 >= n) return false; l = (m[i + 2] << 8) | m[i + 3]; h = 4; }
    if (t == 0x03) {
      if (l > NMAX || i + h + l > n) return false;
      memcpy(msg, m + i + h, l); len = l; return true;
    }
    i += h + l;
  }
  return false;
}
int construireTLV(const uint8_t* msg, int len, uint8_t* out) {   // 03 longueur message FE
  int k = 0; out[k++] = 0x03;
  if (len < 255) out[k++] = len; else { out[k++] = 0xFF; out[k++] = len >> 8; out[k++] = len & 255; }
  memcpy(out + k, msg, len); k += len; out[k++] = 0xFE;
  return k;
}
bool ulLireNdef(int& cap) {
  cap = ulCapacite();
  int n = cap ? cap : 144; if (n > 880) n = 880;
  static uint8_t zone[896];
  int lu = 0;
  for (int pg = 4; lu < n; pg += 4) { if (!ulRead16(pg, zone + lu)) break; lu += 16; }
  nlen = 0;
  return trouverNdef(zone, lu, nbuf, nlen);
}
String ulEcrire(const uint8_t* msg, int len) {    // "" = OK, sinon message d'erreur
  int cap = ulCapacite();
  if (cap == 0) {                                  // tag jamais formaté : zone CC minimale (NTAG213)
    uint8_t cc[4] = {0xE1, 0x10, 0x12, 0x00};
    if (rfid.MIFARE_Ultralight_Write(3, cc, 4) != MFRC522::STATUS_OK) return "Tag protégé ou illisible";
    cap = 144;
  }
  static uint8_t t[NMAX + 8];
  int k = construireTLV(msg, len, t);
  if (k > cap) return "Trop long pour ce tag (" + String(k) + " / " + String(cap) + " octets)";
  while (k % 4) t[k++] = 0;
  for (int i = 0; i < k; i += 4)
    if (rfid.MIFARE_Ultralight_Write(4 + i / 4, t + i, 4) != MFRC522::STATUS_OK) return "Échec d'écriture (page " + String(4 + i / 4) + ")";
  return "";
}

// ---------- MIFARE Classic 1K ----------
// Authentifie un secteur en essayant les clés courantes. Retourne false si aucune ne marche.
// clé qui a marché pour chaque secteur du dernier tag (on la réessaie en premier : moins d'échecs radio)
String cacheUid; int8_t cacheEssai[16];
// saut : nombre de clés qui ouvrent le secteur à ignorer (une clé peut ouvrir en lecture seule :
// l'écriture répond alors NAK, et on réessaie avec la clé suivante)
int dernierEssai = -1;
bool authSecteurN(uint8_t sect, bool ecriture, int saut);
bool authSecteur(uint8_t sect, bool ecriture) { return authSecteurN(sect, ecriture, 0); }
bool authSecteurN(uint8_t sect, bool ecriture, int saut) {
  uint8_t tr = sect * 4 + 3;
  MFRC522::MIFARE_Key k, kd;
  deriveKey(kd);                                   // clé des tags de bobines K2
  if (cacheUid != uidStr()) { cacheUid = uidStr(); memset(cacheEssai, -1, sizeof(cacheEssai)); }
  struct Essai { byte cmd; const uint8_t* key; };
  const Essai lecture[]  = { {MFRC522::PICC_CMD_MF_AUTH_KEY_A, K_FF}, {MFRC522::PICC_CMD_MF_AUTH_KEY_A, K_NDEF},
                             {MFRC522::PICC_CMD_MF_AUTH_KEY_A, K_MAD}, {MFRC522::PICC_CMD_MF_AUTH_KEY_A, nullptr},
                             {MFRC522::PICC_CMD_MF_AUTH_KEY_B, K_FF} };
  // écriture : clé B d'abord (sur un tag NFC formaté, la clé A ne permet que de lire)
  const Essai ecrit[]    = { {MFRC522::PICC_CMD_MF_AUTH_KEY_B, K_FF}, {MFRC522::PICC_CMD_MF_AUTH_KEY_A, K_FF},
                             {MFRC522::PICC_CMD_MF_AUTH_KEY_A, nullptr}, {MFRC522::PICC_CMD_MF_AUTH_KEY_B, nullptr},
                             {MFRC522::PICC_CMD_MF_AUTH_KEY_A, K_MAD}, {MFRC522::PICC_CMD_MF_AUTH_KEY_A, K_NDEF} };
  const Essai* l = ecriture ? ecrit : lecture; int n = ecriture ? 6 : 5;
  // ordre des essais : la clé déjà trouvée pour ce secteur, puis (secteur 1) la clé K2, puis les autres
  int ordre[8], m = 0;
  if (ecriture && cacheEssai[sect] >= 0) ordre[m++] = cacheEssai[sect];
  if (ecriture && sect == 1 && cacheEssai[sect] != 2) ordre[m++] = 2;
  for (int i = 0; i < n; i++) { bool deja = false; for (int j = 0; j < m; j++) deja |= ordre[j] == i; if (!deja) ordre[m++] = i; }
  for (int t = 0; t < m; t++) {
    int i = ordre[t];
    if (l[i].key) memcpy(k.keyByte, l[i].key, 6); else k = kd;
    for (int r = 0; r < 2; r++) {                   // 2 tentatives par clé (liaison radio parfois faible)
      MFRC522::StatusCode st = rfid.PCD_Authenticate(l[i].cmd, tr, &k, &rfid.uid);
      if (st == MFRC522::STATUS_OK) {
        if (saut > 0) { saut--; reselect(); break; }  // clé déjà essayée sans droit d'écriture : suivante
        dernierEssai = i; return true;
      }
      if (!silence) Serial.printf("Secteur %u, clé %d : %s\n", sect, i, (const char*)rfid.GetStatusCodeName(st));
      reselect();
      if (st != MFRC522::STATUS_TIMEOUT) break;     // clé refusée nettement : inutile d'insister
    }
  }
  return false;
}
uint8_t crcMad(const uint8_t* d, int n) {          // CRC-8 du MAD (polynôme 0x1D, départ 0xC7)
  uint8_t c = 0xC7;
  for (int i = 0; i < n; i++) { c ^= d[i]; for (int b = 0; b < 8; b++) c = (c & 0x80) ? (c << 1) ^ 0x1D : c << 1; }
  return c;
}
bool mcLireNdef(int& cap, bool& bobineK2) {
  cap = 15 * 48; bobineK2 = false;
  static uint8_t zone[15 * 48];
  int lu = 0; nlen = 0;
  for (uint8_t s = 1; s < 16; s++) {
    if (!authSecteur(s, false)) break;
    bool ok = true;
    for (uint8_t b = 0; b < 3; b++) {
      uint8_t buf[18]; byte sz = sizeof(buf);
      if (rfid.MIFARE_Read(s * 4 + b, buf, &sz) != MFRC522::STATUS_OK) { ok = false; break; }
      memcpy(zone + lu, buf, 16); lu += 16;
    }
    if (!ok) break;
    if (s == 1) {                                   // tag de bobine K2 ? (données chiffrées Creality)
      uint8_t p[48]; aesRun(false, D_KEY, zone, p, 48, true);
      if (looksValid(p)) { bobineK2 = true; return false; }
      aesRun(false, D_KEY, zone, p, 48, false);
      if (looksValid(p)) { bobineK2 = true; return false; }
    }
    if (trouverNdef(zone, lu, nbuf, nlen)) return true;
  }
  return trouverNdef(zone, lu, nbuf, nlen);
}
// écrit nb blocs d'un secteur ; si une clé n'a que le droit de lecture (NAK), on essaie les autres
bool ecrireSecteur(uint8_t s, const uint8_t* blocs, uint8_t premier, uint8_t nb, String& err) {
  for (int saut = 0; saut < 6; saut++) {
    if (saut) reselect();
    if (!authSecteurN(s, true, saut)) { err = saut ? "Secteur " + String(s) + " protégé en écriture (clé inconnue)" : "Carte protégée (secteur " + String(s) + ")"; return false; }
    bool ok = true;
    for (uint8_t b = 0; b < nb && ok; b++) {
      MFRC522::StatusCode st = rfid.MIFARE_Write(s * 4 + premier + b, (byte*)(blocs + b * 16), 16);
      if (st != MFRC522::STATUS_OK) { ok = false; Serial.printf("Secteur %u bloc %u (clé %d) : %s\n", s, premier + b, dernierEssai, (const char*)rfid.GetStatusCodeName(st)); }
    }
    if (ok) { cacheEssai[s] = dernierEssai; return true; }
  }
  err = "Secteur " + String(s) + " protégé en écriture"; return false;
}
String mcEcrireTrailer(uint8_t sect, const uint8_t* keyA, const uint8_t ac[4]) {
  uint8_t t[16]; memcpy(t, keyA, 6); memcpy(t + 6, ac, 4); memcpy(t + 10, K_FF, 6);
  if (rfid.MIFARE_Write(sect * 4 + 3, t, 16) != MFRC522::STATUS_OK) return "Échec clé secteur " + String(sect);
  return "";
}
String mcEcrire(const uint8_t* msg, int len) {
  static uint8_t t[15 * 48];
  memset(t, 0, sizeof(t));
  int k = construireTLV(msg, len, t);
  if (k > (int)sizeof(t)) return "Trop long pour une carte MIFARE (" + String(k) + " / 720 octets)";
  reselect();                                       // départ propre (le tag a peut-être été lu juste avant)
  // Secteur 0 : table MAD (tous les secteurs = NDEF)
  uint8_t m1[16], m2[16];
  m1[1] = 0x01; for (int i = 2; i < 16; i += 2) { m1[i] = 0x03; m1[i + 1] = 0xE1; }
  for (int i = 0; i < 16; i += 2) { m2[i] = 0x03; m2[i + 1] = 0xE1; }
  uint8_t madData[31]; memcpy(madData, m1 + 1, 15); memcpy(madData + 15, m2, 16);
  m1[0] = crcMad(madData, 31);
  uint8_t mad[32]; memcpy(mad, m1, 16); memcpy(mad + 16, m2, 16);
  String err; if (!ecrireSecteur(0, mad, 1, 2, err)) return err;
  const uint8_t acMad[4] = {0x78, 0x77, 0x88, 0xC1}, acNdef[4] = {0x7F, 0x07, 0x88, 0x40};
  String e = mcEcrireTrailer(0, K_MAD, acMad); if (e.length()) return e;
  // Secteurs 1 à 15 : données NDEF
  for (uint8_t s = 1; s < 16; s++) {
    if (!ecrireSecteur(s, t + (s - 1) * 48, 0, 3, err)) return err;
    e = mcEcrireTrailer(s, K_NDEF, acNdef); if (e.length()) return e;
  }
  return "";
}
String mcEffacer() {
  const uint8_t acUsine[4] = {0xFF, 0x07, 0x80, 0x69};
  uint8_t zero[48] = {0}; int echecs = 0; String liste;
  reselect();                                       // tag remis à zéro : départ propre
  for (uint8_t s = 0; s < 16; s++) {
    bool fait = false;
    for (int essai = 0; essai < 3 && !fait; essai++) {   // 3 tentatives par secteur (liaison radio parfois faible)
      if (essai) { reselect(); rfid.PCD_SetAntennaGain(essai == 1 ? MFRC522::RxGain_18dB : MFRC522::RxGain_33dB); }
      String err;
      // on ne touche au bloc des clés que si les données ont bien été écrites (une écriture coupée peut bloquer le secteur)
      if (!ecrireSecteur(s, zero, s == 0 ? 1 : 0, s == 0 ? 2 : 3, err)) { Serial.println("Effacement : " + err); continue; }
      String e = mcEcrireTrailer(s, K_FF, acUsine);
      if (e.length()) { Serial.println("Effacement : " + e); continue; }
      fait = true;
    }
    rfid.PCD_SetAntennaGain(gainNormal);
    if (!fait) { echecs++; liste += (liste.length() ? "," : "") + String(s); }
  }
  Serial.printf("Effacement terminé : %d secteur(s) en échec\n", echecs);
  return echecs ? "Secteur(s) non effacé(s) : " + liste : "";
}

// ---------- résumé lisible du 1er enregistrement (pour l'écran) ----------
String resumeNdef(const uint8_t* m, int n) {
  if (n < 3) return "Vide";
  uint8_t f = m[0], tnf = f & 7; bool sr = f & 0x10, il = f & 0x08;
  int tl = m[1], i = 2; long pl;
  if (sr) pl = m[i++]; else { pl = ((long)m[i] << 24) | ((long)m[i + 1] << 16) | (m[i + 2] << 8) | m[i + 3]; i += 4; }
  int idl = il ? m[i++] : 0;
  String type; for (int j = 0; j < tl && i + j < n; j++) type += (char)m[i + j];
  i += tl + idl;
  if (i + pl > n) return "Données";
  const uint8_t* p = m + i;
  if (tnf == 1 && type == "U") {
    const char* pre[] = {"", "http://www.", "https://www.", "http://", "https://", "tel:", "mailto:"};
    String u = p[0] < 7 ? pre[p[0]] : ""; for (int j = 1; j < pl; j++) u += (char)p[j];
    u.replace("https://www.", ""); u.replace("https://", ""); u.replace("http://www.", ""); u.replace("http://", "");
    return u;
  }
  if (tnf == 1 && type == "T") {
    int ll = p[0] & 0x3F; String t; for (int j = 1 + ll; j < pl; j++) t += (char)p[j];
    return t;
  }
  if (tnf == 2 && type == "application/vnd.wfa.wsc") {
    for (int j = 0; j + 4 <= pl; ) {                // cherche le champ SSID (0x1045)
      int id = (p[j] << 8) | p[j + 1], l = (p[j + 2] << 8) | p[j + 3];
      if (id == 0x1045) { String ss; for (int q = 0; q < l && j + 4 + q < pl; q++) ss += (char)p[j + 4 + q]; return "Wi-Fi : " + ss; }
      j += (id == 0x100E) ? 4 : 4 + l;              // 0x100E = conteneur : on entre dedans
    }
    return "Wi-Fi";
  }
  if (tnf == 2 && type == "text/vcard") {
    String v; for (int j = 0; j < pl; j++) v += (char)p[j];
    int a = v.indexOf("FN:"); if (a >= 0) { int b = v.indexOf('\n', a); return "Contact : " + v.substring(a + 3, b < 0 ? v.length() : b); }
    return "Contact";
  }
  return "Données (" + String(n) + " octets)";
}

String typeTag() {
  MFRC522::PICC_Type t = rfid.PICC_GetType(rfid.uid.sak);
  if (t == MFRC522::PICC_TYPE_MIFARE_1K) return "MIFARE Classic 1K";
  if (t == MFRC522::PICC_TYPE_MIFARE_4K) return "MIFARE Classic 4K";
  if (t == MFRC522::PICC_TYPE_MIFARE_MINI) return "MIFARE Mini";
  if (t == MFRC522::PICC_TYPE_MIFARE_UL) return "NTAG / Ultralight";
  if (t == MFRC522::PICC_TYPE_ISO_14443_4) return "Carte à puce (ISO 14443-4)";
  return "Autre (SAK " + String(rfid.uid.sak, HEX) + ")";
}

void publierTagX() {
  tagx.id++; touch();
  histLog("lecture tag divers", tagx.uid, "", "", "", tagx.type + " " + tagx.info);
  bleSend("TI|" + tagx.type + "|" + tagx.uid + "|" + String(tagx.cap) + "|" + tagx.info);
  int n = (tagx.hex.length() + 159) / 160;
  for (int i = 0; i < n; i++) bleSend("NX|" + String(i) + "|" + String(n) + "|" + tagx.hex.substring(i * 160, min((int)tagx.hex.length(), (i + 1) * 160)));
  showScreen(SCR_TAGX, 6000);
}

// Lecture générique de n'importe quel tag
void lireTagDivers() {
  tagx.uid = uidStr(); tagx.type = typeTag(); tagx.hex = ""; tagx.cap = 0;
  MFRC522::PICC_Type t = rfid.PICC_GetType(rfid.uid.sak);
  if (t == MFRC522::PICC_TYPE_MIFARE_UL) {
    int cap; bool ok = ulLireNdef(cap); tagx.cap = cap;
    tagx.info = ok ? resumeNdef(nbuf, nlen) : (cap ? "Vide (formaté NFC)" : "Vide / non formaté");
    if (ok) tagx.hex = hexOf(nbuf, nlen);
  } else if (t == MFRC522::PICC_TYPE_MIFARE_1K) {
    int cap; bool k2; bool ok = mcLireNdef(cap, k2); tagx.cap = cap;
    tagx.info = k2 ? "Tag de bobine K2 : « Effacer » le remet à neuf" : ok ? resumeNdef(nbuf, nlen) : "Vide ou contenu non NFC";
    if (ok) tagx.hex = hexOf(nbuf, nlen);
  } else {
    tagx.info = "Type non géré en écriture (UID seulement)";
  }
  endCard();
  rgb(0, 120, 255);
  Serial.println("Tag divers : " + tagx.type + " UID " + tagx.uid + " -> " + tagx.info);
  publierTagX();
}

void ecrireTagDivers() {
  MFRC522::PICC_Type t = rfid.PICC_GetType(rfid.uid.sak);
  String e;
  if (t == MFRC522::PICC_TYPE_MIFARE_UL) e = ulEcrire(nbuf, nlen);
  else if (t == MFRC522::PICC_TYPE_MIFARE_1K) e = mcEcrire(nbuf, nlen);
  else e = "Ce type de tag ne peut pas être écrit";
  endCard();
  if (e.length()) report(false, e); else report(true, "Tag écrit : " + resumeNdef(nbuf, nlen));
}

void effacerTagDivers() {
  MFRC522::PICC_Type t = rfid.PICC_GetType(rfid.uid.sak);
  String e;
  if (t == MFRC522::PICC_TYPE_MIFARE_UL) {
    if (ulCapacite() == 0) e = "";
    else { uint8_t vide[4] = {0x03, 0x00, 0xFE, 0x00};
           if (rfid.MIFARE_Ultralight_Write(4, vide, 4) != MFRC522::STATUS_OK) e = "Tag protégé en écriture"; }
  } else if (t == MFRC522::PICC_TYPE_MIFARE_1K) e = mcEffacer();
  else e = "Ce type de tag ne peut pas être effacé";
  endCard();
  if (e.length()) report(false, e); else report(true, "Tag effacé (remis à neuf)");
}

// Démarre une action "Tags divers" : le tag doit être posé dans les 15 s
void startJobTags(JobKind k, const String& hex) {
  if (k == JOB_NWRITE) {
    nlen = fromHex(hex, nbuf, NMAX);
    if (nlen < 3) { report(false, "Rien à écrire"); return; }
  }
  job.kind = k; job.active = true; job.deadline = millis() + 15000;
  job.label = k == JOB_NREAD ? "Lecture" : k == JOB_NWRITE ? "Écriture" : "Effacement";
  bleSend("RES|2|Pose le tag sur le lecteur");
  showScreen(SCR_ARMED);
}
void setModeTags(bool t) {
  modeTags = t; prefs.putBool("mtags", t);
  bleSend(String("APP|") + (t ? "tags" : "k2"));
  showScreen(SCR_MAIN); rgb(0, 0, 0);
}

void rfidTask() {
  static uint32_t t = 0;
  if (millis() - t < 120) return;
  t = millis();
  if (job.active) {
    if (millis() > job.deadline) { job.active = false; report(false, "Aucun tag posé (15 s)"); return; }
    if (findCard(true)) {
      job.active = false;
      if (job.kind == JOB_K2) writeCard();
      else if (job.kind == JOB_NREAD) lireTagDivers();
      else if (job.kind == JOB_NWRITE) ecrireTagDivers();
      else effacerTagDivers();
    }
  } else if (findCard(false)) {
    touch();
    if (modeTags) lireTagDivers(); else readCard();   // lecture automatique selon la partie choisie
  }
}

// ======================================================================
//  Domotique : MQTT (Home Assistant, Jeedom…) et notifications téléphone (ntfy)
//   rfidk2/etat       : compteurs du stock (gardé par le serveur)
//   rfidk2/evenement  : ajout, suppression, poids, presque vide, vide…
//   rfidk2/dispo      : online / offline
//   Home Assistant crée tout seul les capteurs (découverte MQTT).
// ======================================================================
WiFiClient mqNet;
PubSubClient mq(mqNet);
String domoHote, domoUser, domoPass, domoNtfy, ntfyFile;
int domoPort = 1883, domoSeuil = 100;               // alerte « presque vide » sous 100 g
uint32_t domoVerPub = 0;
void domoCharger() {
  domoHote = prefs.getString("mqh", ""); domoPort = prefs.getInt("mqp", 1883);
  domoUser = prefs.getString("mqu", ""); domoPass = prefs.getString("mqw", "");
  domoNtfy = prefs.getString("nty", ""); domoSeuil = prefs.getInt("pvs", 100);
}
void domoSauver() {
  prefs.putString("mqh", domoHote); prefs.putInt("mqp", domoPort); prefs.putString("mqu", domoUser);
  prefs.putString("mqw", domoPass); prefs.putString("nty", domoNtfy); prefs.putInt("pvs", domoSeuil);
  mq.disconnect(); domoVerPub = 0;
}
String jsonBob(const char* type, const Bob& b) {
  return String("{\"type\":\"") + type + "\",\"uid\":\"" + b.uid + "\",\"nom\":\"" + jsonEsc(b.n) + "\",\"matiere\":\"" + jsonEsc(matName(b.f)) +
         "\",\"couleur\":\"#" + b.c + "\",\"restant\":" + String(grReste(b)) + ",\"emplacement\":\"" + jsonEsc(b.e) + "\",\"etat\":\"" + ETATS[b.st] + "\"}";
}
void evenement(const char* type, const Bob& b) {
  if (mq.connected()) mq.publish("rfidk2/evenement", jsonBob(type, b).c_str());
  String t = String(type);
  if (domoNtfy.length() && (t == "presque_vide" || t == "vide")) {
    String nom = b.n.length() ? b.n : matName(b.f) + " " + nomCouleur(b.c);
    ntfyFile = t == "vide" ? "Bobine vide : " + nom + (b.e.length() ? " (" + b.e + ")" : "")
                           : "Bobine presque vide : " + nom + " · " + String(grReste(b)) + " g restants";
  }
}
void domoEtat() {
  int n[3] = {0, 0, 0}, pv = 0; float val = 0; String alerte;
  for (int i = 0; i < stkCount; i++) {
    Bob& b = stk[i]; n[b.st]++;
    if (b.st != 2) { val += b.p.toFloat() * grReste(b) / grNominal(b.l);
      if (grReste(b) <= domoSeuil) { pv++; if (alerte.length() < 150) alerte += (alerte.length() ? ", " : "") + (b.n.length() ? b.n : matName(b.f)); } }
  }
  String j = "{\"stock\":" + String(n[0]) + ",\"service\":" + String(n[1]) + ",\"vides\":" + String(n[2]) + ",\"presque_vides\":" + String(pv) +
             ",\"valeur\":" + String(val, 2) + ",\"alerte\":\"" + jsonEsc(alerte) + "\"}";
  mq.publish("rfidk2/etat", j.c_str(), true);
}
void domoDecouverte() {                              // capteurs créés automatiquement dans Home Assistant
  const char* id[] = {"stock", "service", "presque_vides", "valeur"};
  const char* nom[] = {"Bobines en stock", "Bobines en service", "Bobines presque vides", "Valeur du stock"};
  const char* unite[] = {"bobines", "bobines", "bobines", "€"};
  for (int i = 0; i < 4; i++) {
    String j = String("{\"name\":\"") + nom[i] + "\",\"uniq_id\":\"rfidk2_" + id[i] + "\",\"stat_t\":\"rfidk2/etat\",\"val_tpl\":\"{{ value_json." + id[i] +
               " }}\",\"unit_of_meas\":\"" + unite[i] + "\",\"avty_t\":\"rfidk2/dispo\",\"dev\":{\"ids\":[\"rfidk2\"],\"name\":\"Lecteur RFID K2\",\"mf\":\"JCharles\"}}";
    mq.publish(("homeassistant/sensor/rfidk2_" + String(id[i]) + "/config").c_str(), j.c_str(), true);
  }
}
void ntfyEnvoyer(const String& m) {                  // notification sur le téléphone (appli « ntfy »)
  WiFiClientSecure cli; cli.setInsecure();
  HTTPClient http;
  String url = domoNtfy.startsWith("http") ? domoNtfy : "https://ntfy.sh/" + domoNtfy;
  if (!http.begin(cli, url)) return;
  http.addHeader("Title", "Bobines K2"); http.addHeader("Tags", "spool");
  int r = http.POST(m); http.end();
  Serial.printf("Notification ntfy : %d\n", r);
}
void domoTask() {
  if (apMode || WiFi.status() != WL_CONNECTED) return;
  if (ntfyFile.length()) { String m = ntfyFile; ntfyFile = ""; if (domoNtfy.length()) ntfyEnvoyer(m); }
  if (!domoHote.length()) return;
  static uint32_t essai = 0;
  if (!mq.connected()) {
    if (essai && millis() - essai < 15000) return;    // nouvel essai toutes les 15 s
    essai = millis();
    mq.setServer(domoHote.c_str(), domoPort); mq.setBufferSize(768);
    bool ok = domoUser.length() ? mq.connect("rfidk2", domoUser.c_str(), domoPass.c_str(), "rfidk2/dispo", 0, true, "offline")
                                : mq.connect("rfidk2", "rfidk2/dispo", 0, true, "offline");
    Serial.println(ok ? "MQTT : connecté" : "MQTT : connexion impossible (" + String(mq.state()) + ")");
    if (!ok) return;
    mq.publish("rfidk2/dispo", "online", true); domoDecouverte(); domoVerPub = 0;
  }
  mq.loop();
  if (domoVerPub != stkVer) { domoVerPub = stkVer; domoEtat(); }
}

// ======================================================================
//  CFS de la K2 : lecture du contenu des 4 cases (et du porte-bobine externe)
//  La K2 répond sur son port 9999 (WebSocket) : {"method":"get","params":{"boxsInfo":1}}
//  Chaque case donne : matière, nom, couleur, pourcentage restant (estimé par la K2).
//  La lecture se fait dans une tâche à part (elle peut prendre 1 à 3 s) toutes les 60 s.
// ======================================================================
#define CFS_MAX 17                         // 4 CFS x 4 cases + porte-bobine externe
CfsCase cfsCases[CFS_MAX];
int cfsNb = 0; float cfsTemp[5], cfsHum[5]; int cfsBoites = 0;
String k2Ip; bool cfsSync = true;
uint32_t cfsLu = 0;                        // millis() de la dernière lecture réussie
String cfsErreur = "pas encore lu";
volatile bool cfsDemande = true;           // lecture demandée (au démarrage, bouton « Lire »)
String cfsBrut, cfsDernierBrut; volatile bool cfsBrutPret = false;   // réponse reçue par la tâche, traitée dans loop()
SemaphoreHandle_t cfsVerrou;

// --- petit client WebSocket (juste ce qu'il faut pour une question / une réponse) ---
bool wsLireOctets(WiFiClient& c, uint8_t* b, size_t n, uint32_t fin) {
  size_t k = 0;
  while (k < n) { if (millis() > fin || !c.connected()) return false; int a = c.available(); if (a <= 0) { delay(2); continue; } k += c.read(b + k, min((size_t)a, n - k)); }
  return true;
}
String cfsInterroger(const String& ip, String& err) {
  WiFiClient c; c.setTimeout(3);
  if (!c.connect(ip.c_str(), 9999, 2500)) { err = "K2 injoignable (" + ip + ")"; return ""; }
  c.print("GET / HTTP/1.1\r\nHost: " + ip + ":9999\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
          "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
  uint32_t fin = millis() + 4000;
  String ligne; bool ok101 = false;
  while (millis() < fin) {                          // en-têtes de la réponse
    if (!c.available()) { delay(2); continue; }
    char ch = c.read();
    if (ch == '\n') { if (ligne.startsWith("HTTP/1.1 101")) ok101 = true; if (ligne.length() <= 1) break; ligne = ""; }
    else ligne += ch;
  }
  if (!ok101) { err = "la K2 refuse la connexion"; c.stop(); return ""; }
  const char* q = "{\"method\":\"get\",\"params\":{\"boxsInfo\":1}}";
  size_t n = strlen(q); uint8_t h[8] = {0x81, (uint8_t)(0x80 | n), 0x12, 0x34, 0x56, 0x78};   // trame texte masquée
  c.write(h, 6);
  for (size_t i = 0; i < n; i++) c.write((uint8_t)(q[i] ^ h[2 + (i & 3)]));
  String rep;
  fin = millis() + 5000;
  while (millis() < fin) {                          // la K2 envoie aussi d'autres messages : on garde celui du CFS
    uint8_t e[2]; if (!wsLireOctets(c, e, 2, fin)) break;
    uint64_t len = e[1] & 0x7F;
    if (len == 126) { uint8_t x[2]; if (!wsLireOctets(c, x, 2, fin)) break; len = (x[0] << 8) | x[1]; }
    else if (len == 127) { uint8_t x[8]; if (!wsLireOctets(c, x, 8, fin)) break; len = 0; for (int i = 0; i < 8; i++) len = (len << 8) | x[i]; }
    if (len > 60000) { err = "réponse trop grosse"; break; }
    char* buf = (char*)(psramFound() ? ps_malloc(len + 1) : malloc(len + 1));
    if (!buf) { err = "mémoire"; break; }
    bool lu = wsLireOctets(c, (uint8_t*)buf, len, fin); buf[len] = 0;
    if (lu && (e[0] & 0x0F) == 1 && strstr(buf, "\"boxsInfo\"")) { rep = buf; free(buf); break; }
    free(buf);
    if (!lu) break;
  }
  c.stop();
  if (!rep.length() && !err.length()) err = "pas de réponse du CFS";
  return rep;
}
// Recherche automatique : on essaie chaque adresse du réseau (x.x.x.1 à 254) sur le port 9999,
// puis on vérifie que c'est bien une K2 avec un CFS (elle doit répondre à la question boxsInfo).
volatile bool cfsChercher = false;         // recherche demandée (adresse vide, K2 perdue, bouton)
String k2IpTrouvee;                        // trouvée par la tâche, enregistrée par loop()
uint8_t k2Der = 0;                         // dernier chiffre de l'adresse de la K2 (x.x.x.N)
String cfsRechercher() {
  IPAddress moi = WiFi.localIP();
  int depart = k2Der;                              // dernière adresse connue : essayée en premier
  for (int n = 0; n < 254; n++) {
    int i = ((depart ? depart - 1 : 0) + n) % 254 + 1;
    if (i == moi[3]) continue;
    if (n % 16 == 0) { cfsErreur = "recherche de la K2 sur le réseau… (" + String(n * 100 / 254) + " %)"; }
    IPAddress ip(moi[0], moi[1], moi[2], i);
    WiFiClient c;
    if (!c.connect(ip, 9999, 120)) continue;        // port fermé ou personne : on passe vite
    c.stop();
    String err, r = cfsInterroger(ip.toString(), err);
    if (r.length()) {
      Serial.println("K2 trouvée : " + ip.toString());
      xSemaphoreTake(cfsVerrou, portMAX_DELAY); cfsBrut = r; cfsBrutPret = true; xSemaphoreGive(cfsVerrou);
      return ip.toString();
    }
  }
  return "";
}
void cfsTache(void*) {
  uint32_t dernier = 0; int echecs = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(500));
    if (apMode || WiFi.status() != WL_CONNECTED) continue;
    if (!k2Ip.length() || cfsChercher) {             // adresse inconnue : on cherche la K2 toute seule
      if (!cfsChercher && millis() - dernier < 300000 && dernier) continue;   // pas plus d'une recherche toutes les 5 min
      cfsChercher = false; dernier = millis();
      String ip = cfsRechercher();
      if (ip.length()) { k2IpTrouvee = ip; k2Ip = ip; echecs = 0; cfsErreur = ""; }
      else cfsErreur = "K2 introuvable sur le réseau (allumée ? même Wi-Fi ?)";
      continue;
    }
    if (!cfsDemande && millis() - dernier < 60000) continue;
    cfsDemande = false; dernier = millis();
    String err, r = cfsInterroger(k2Ip, err);
    xSemaphoreTake(cfsVerrou, portMAX_DELAY);
    if (r.length()) { cfsBrut = r; cfsBrutPret = true; echecs = 0; } else cfsErreur = err;
    xSemaphoreGive(cfsVerrou);
    if (!r.length() && ++echecs >= 3) { cfsChercher = true; echecs = 0; }   // la K2 a peut-être changé d'adresse
  }
}
String cfsCouleur(String c) {                       // "#0ffffff" (chiffre de remplissage + RRGGBB) -> "FFFFFF"
  int v = c.indexOf(','); if (v > 0) c = c.substring(0, v);
  c.replace("#", ""); c.toUpperCase();
  return c.length() >= 6 ? c.substring(c.length() - 6) : c;
}
// le CFS met à jour le stock : bobine « en service » de même couleur, ou déjà rangée dans cette case
void cfsVersStock() {
  bool change = false;
  for (int i = 0; i < cfsNb; i++) {
    CfsCase& s = cfsCases[i];
    if (!s.present || s.pct < 0 || s.couleur.length() != 6) continue;
    int choix = -1, n = 0;
    for (int k = 0; k < stkCount; k++) if (stk[k].st != 2 && stk[k].e == s.nom && stk[k].c.equalsIgnoreCase(s.couleur)) { choix = k; n = 1; break; }
    if (choix < 0) for (int k = 0; k < stkCount; k++) if (stk[k].st == 1 && stk[k].c.equalsIgnoreCase(s.couleur)) { choix = k; n++; }
    if (n != 1) continue;                            // aucune ou plusieurs possibles : on ne devine pas
    Bob& b = stk[choix];
    int g = s.pct * grNominal(b.l) / 100;
    if (abs(grReste(b) - g) >= 5 || b.e != s.nom || b.st != 1) {
      int avant = grReste(b);
      b.g = g; b.e = s.nom; b.st = g == 0 ? 2 : 1; change = true;
      if (g == 0 && avant > 0) evenement("vide", b);
      else if (g <= domoSeuil && avant > domoSeuil) evenement("presque_vide", b);
    }
  }
  if (change) stockSave();
}
void cfsTraiter() {                                 // appelé dans loop() quand une réponse est arrivée
  String r;
  xSemaphoreTake(cfsVerrou, portMAX_DELAY); r = cfsBrut; cfsBrut = ""; cfsBrutPret = false; xSemaphoreGive(cfsVerrou);
  cfsDernierBrut = r;                               // gardé pour le diagnostic (/api/cfsbrut)
  JsonDocument d;
  if (deserializeJson(d, r.c_str())) { cfsErreur = "réponse illisible"; return; }
  JsonArray boites = d["boxsInfo"]["materialBoxs"].as<JsonArray>();
  cfsNb = 0; cfsBoites = 0;
  for (JsonObject b : boites) {
    int type = b["type"] | 0, id = b["id"] | 0, etatBoite = b["state"] | 1;
    if (type == 0 && cfsBoites < 5) { cfsTemp[cfsBoites] = b["temp"] | 0.0f; cfsHum[cfsBoites] = b["humidity"] | 0.0f; cfsBoites++; }
    for (JsonObject m : b["materials"].as<JsonArray>()) {
      if (cfsNb >= CFS_MAX) break;
      CfsCase& s = cfsCases[cfsNb++];
      int slot = m["id"] | 0;
      s.nom = type == 1 ? String("Externe") : "CFS " + String(id) + String((char)('A' + slot));
      s.type = (const char*)(m["type"] | ""); s.fil = (const char*)(m["name"] | "");
      s.couleur = cfsCouleur((const char*)(m["color"] | ""));
      // Réponse réelle de la K2 (01/12) : case du CFS avec bobine = state 2 (lue par RFID) ou 1 (réglée à la main),
      // case vide = state 0. Porte-bobine externe : la boîte a state 0 quand il n'y a pas de filament,
      // même si une matière reste enregistrée.
      int etat = m["state"] | 0;
      s.present = s.type.length() && s.type != "-" && etat >= 1 && !(type == 1 && etatBoite == 0);
      s.pct = s.present ? (int)(m["percent"] | -1) : -1;
      float mm = m["remaining_length"] | -1.0f;          // longueur restante en mm (bobines lues par RFID)
      s.metres = s.present && mm >= 0 ? (int)(mm / 1000.0f + 0.5f) : -1;
      s.sel = (int)(m["selected"] | 0) == 1;
    }
  }
  cfsLu = millis(); cfsErreur = "";
  Serial.printf("CFS : %d case(s) lue(s)\n", cfsNb);
  if (cfsSync) cfsVersStock();
  redraw = true;
}
String cfsJson() {
  String j = "{\"ip\":\"" + k2Ip + "\",\"sync\":" + String(cfsSync ? 1 : 0) + ",\"age\":" + String(cfsLu ? (millis() - cfsLu) / 1000 : -1) +
             ",\"err\":\"" + jsonEsc(cfsErreur) + "\",\"boites\":[";
  for (int i = 0; i < cfsBoites; i++) j += String(i ? "," : "") + "{\"t\":" + String(cfsTemp[i], 1) + ",\"h\":" + String(cfsHum[i], 0) + "}";
  j += "],\"cases\":[";
  for (int i = 0; i < cfsNb; i++) {
    CfsCase& s = cfsCases[i];
    j += String(i ? "," : "") + "{\"n\":\"" + s.nom + "\",\"c\":\"" + s.couleur + "\",\"t\":\"" + jsonEsc(s.type) + "\",\"f\":\"" + jsonEsc(s.fil) +
         "\",\"p\":" + String(s.pct) + ",\"m\":" + String(s.metres) + ",\"s\":" + String(s.sel ? 1 : 0) + ",\"ok\":" + String(s.present ? 1 : 0) + "}";
  }
  return j + "]}";
}
void cfsDemarrer() {
  k2Ip = prefs.getString("k2ip", ""); cfsSync = prefs.getBool("cfssync", true); k2Der = prefs.getUChar("k2der", 0);
  cfsVerrou = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(cfsTache, "cfs", 8192, nullptr, 1, nullptr, 0);
}

// ======================================================================
//  Batterie (pont 100k / 100k sur GPIO 7)
// ======================================================================
int pctLipo(int mv) {                    // courbe de décharge typique d'une LiPo 1S
  const int T[][2] = {{4180, 100}, {4100, 92}, {4000, 80}, {3900, 66}, {3800, 52}, {3750, 42},
                      {3700, 32}, {3650, 22}, {3600, 14}, {3500, 6}, {3300, 0}};
  if (mv >= T[0][0]) return 100;
  for (int i = 1; i < 11; i++)
    if (mv >= T[i][0]) return T[i][1] + (long)(mv - T[i][0]) * (T[i - 1][1] - T[i][1]) / (T[i - 1][0] - T[i][0]);
  return 0;
}
void bleSendBat() { bleSend("BAT|" + String(batMv) + "|" + String(batPct) + "|" + String(veilleMin) + "|" + String(ecranLum) + "|" + String(ecranType) + "|" + String(ecranRetourne ? 1 : 0)); }
void bleSendSd() {
  uint32_t tot = sdOk ? SD.totalBytes() / (1024UL * 1024UL) : 0, use = sdOk ? SD.usedBytes() / (1024UL * 1024UL) : 0;
  bleSend("SD|" + String(sdOk ? 1 : 0) + "|" + String(tot) + "|" + String(use) + "|" + String(sdLignesHist()));
}
// Relit bibliothèque + matières sur la carte SD (après l'avoir remplie depuis le PC par exemple)
void sdRecharger() {
  if (!sdOk) sdBegin();
  if (!sdOk) { report(false, "Pas de carte SD"); return; }
  if (!SD.exists(F_LIB) && !SD.exists(F_MATS)) { report(false, "Aucune sauvegarde sur la carte"); return; }
  libLoad(); umatLoad(); stockLoadSD();
  prefs.putString("lib", ""); libSave(); umatSave();          // recopie dans la mémoire interne
  bleSendLib(); bleSendMats(); redraw = true;
  report(true, String(libCount) + " filaments rechargés depuis la carte SD");
}

void dormir(const char* raison);
void centre(const char* s, int y);
void batterieTask() {
  static uint32_t t = 0, basDepuis = 0;
  if (t && millis() - t < 2000) return;
  t = millis();
  uint32_t somme = 0;
  for (int i = 0; i < 16; i++) somme += analogReadMilliVolts(PIN_BAT);
  int mv = somme / 16 * 2;                                   // pont diviseur par 2
  batMv = (batMv && abs(mv - batMv) < 300) ? (batMv * 3 + mv) / 4 : mv;
  int p = batMv < 2500 ? -1 : pctLipo(batMv);                // < 2,5 V : pas de batterie (USB seul)
  if (p != batPct) { batPct = p; redraw = true; }
  // batterie vide : on s'endort pour la protéger (la recharger par la prise CHARGE)
  if (batPct >= 0 && batMv < 3350) { if (!basDepuis) basDepuis = millis(); if (millis() - basDepuis > 30000) dormir("Batterie vide"); }
  else basDepuis = 0;
}

// ======================================================================
//  Veille profonde (réveil : appui sur le joystick, GPIO 4)
// ======================================================================
void dormir(const char* raison) {
  Serial.printf("Veille : %s\n", raison);
  oled.clearBuffer();
  oled.setFont(u8g2_font_helvB14_tf); oled.setColor(C_ORANGE); centre(raison, 50);
  oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_BLANC); centre("Appuie sur le joystick", 78); centre("pour réveiller le lecteur", 93);
  oled.sendBuffer();
  rgb(0, 0, 0);
  delay(2000);
  ecranEteindre();
  rfid.PCD_SoftPowerDown();
  if (sdOk) SD.end();
  NimBLEDevice::deinit(true);
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  while (digitalRead(PIN_JOY_SW) == LOW) delay(10);          // attendre qu'on lâche le bouton
  delay(50);
  rtc_gpio_pullup_en(GPIO_NUM_4); rtc_gpio_pulldown_dis(GPIO_NUM_4);
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_4, 0);
  esp_deep_sleep_start();
}
void veilleTask() {
  if (job.active || bleConnected) touch();                    // jamais pendant une écriture ou en Bluetooth
  if ((bool)Serial) touch();                        // branché sur un PC (USB) : pas de veille
  if (veilleMin && millis() - derniereActivite > veilleMin * 60000UL) dormir("Veille");
}

// ======================================================================
//  Commandes (Bluetooth)
// ======================================================================
void handleCommand(String s) {
  s.trim(); touch();
  String p[8]; int k = 0, a = 0;
  for (int i = 0; i <= (int)s.length() && k < 8; i++)
    if (i == (int)s.length() || s[i] == '|') { p[k++] = s.substring(a, i); a = i + 1; }
  if (k == 0) return;
  char c = p[0].length() ? p[0][0] : ' ';
  // Tags divers : TM|tags ou TM|k2 (partie), TR (lire), TE (effacer), TW|n°|total|hexa (écrire, en morceaux), TQ (état)
  static String twBuf;
  if (p[0] == "TM" && k >= 2) { setModeTags(p[1] == "tags"); return; }
  // Veille et carte SD
  if (p[0] == "V" && k >= 2) { veilleMin = constrain(p[1].toInt(), 0, 240); prefs.putUShort("veille", veilleMin); bleSendBat(); return; }
  if (p[0] == "E" && k >= 4) {                       // E|luminosité|type|retourné
    ecranLum = constrain(p[1].toInt(), 10, 255); prefs.putUChar("elum", ecranLum); lumiere(ecranLum);
    uint8_t t = constrain(p[2].toInt(), 0, 2); bool r = p[3] == "1";
    if (t != ecranType || r != ecranRetourne) { ecranType = t; ecranRetourne = r; prefs.putUChar("etype", t); prefs.putBool("eret", r); ecranBegin(); redraw = true; }
    bleSendBat(); return;
  }
  // Inventaire : IQ (liste), IS|uid|état, ID|uid (supprimer)
  if (p[0] == "IQ") {
    for (int i = 0; i < stkCount; i++) { Bob& b = stk[i]; bleSend("STK|" + b.uid + "|" + b.f + "|" + b.c + "|" + b.l + "|" + b.v + "|" + String(b.st) + "|" + String(b.g) + "|" + b.p + "|" + b.e + "|" + b.o + "|" + b.d + "|" + b.n); }
    bleSend("STKEND|" + String(stkVer)); return;
  }
  if (p[0] == "IS" && k >= 3) { stockEtat(p[1], p[2].toInt()); return; }
  if (p[0] == "ID" && k >= 2) { stockSuppr(p[1]); return; }
  if (p[0] == "IP" && k >= 3) { stockPoids(p[1], p[2].toInt()); return; }
  if (p[0] == "IE" && k >= 3) { stockInfo(p[1], p[2], k > 3 ? p[3] : "", k > 4 ? p[4] : ""); return; }
  if (p[0] == "IC" && k >= 3) { stockCopie(p[1], p[2].toInt()); return; }
  if (p[0] == "IL" && k >= 3) { stockNouveau(p[1].toInt(), p[2].toInt()); return; }
  if (p[0] == "IA" && k >= 2) { if (!stockValider(p[1])) bleSend("RES|0|Bobine plus disponible : repose-la sur le lecteur"); return; }
  if (p[0] == "IN") { stockIgnorer(); return; }
  if (p[0] == "SDQ") { bleSendSd(); return; }
  if (p[0] == "SDS") { bool ok = sdOk; libSave(); umatSave(); report(ok && sdOk, ok && sdOk ? "Sauvegardé sur la carte SD" : "Pas de carte SD"); bleSendSd(); return; }
  if (p[0] == "SDL") { sdRecharger(); return; }
  if (p[0] == "SDI") { sdRelire(); bleSendSd(); report(sdOk, sdOk ? "Carte SD lue" : "Carte SD absente ou illisible"); return; }
  if (p[0] == "TQ") { bleSend(String("APP|") + (modeTags ? "tags" : "k2")); return; }
  if (p[0] == "TR") { startJobTags(JOB_NREAD, ""); return; }
  if (p[0] == "TE") { startJobTags(JOB_NERASE, ""); return; }
  if (p[0] == "TW" && k >= 4) {
    if (p[1].toInt() == 0) twBuf = "";
    twBuf += p[3];
    if (p[1].toInt() == p[2].toInt() - 1) { startJobTags(JOB_NWRITE, twBuf); twBuf = ""; }
    return;
  }
  // Mes matières : K (liste), KA|marque|nom|code|buse|plateau (ajout), KD|n (suppression)
  if (p[0] == "K") { bleSendMats(); return; }
  if (p[0] == "KA" && k >= 6) { umatAdd(p[1], p[2], p[3], p[4], p[5]); umatSave(); bleSendMats(); return; }
  if (p[0] == "KD" && k >= 2) {
    int i = p[1].toInt();
    if (i >= 0 && i < umatCount) { for (int j = i; j < umatCount - 1; j++) umat[j] = umat[j + 1]; umatCount--; umatSave(); }
    bleSendMats(); return;
  }
  if (c == 'W' && k >= 5) startJob(p[1], p[2], p[3], p[4], "");
  else if (c == 'A' && k >= 6) { libAdd(p[1], p[2], p[3], p[4], p[5]); libSave(); bleSendLib(); }
  else if (c == 'D' && k >= 2) {
    int i = p[1].toInt();
    if (i >= 0 && i < libCount) { for (int j = i; j < libCount - 1; j++) lib[j] = lib[j + 1]; libCount--; sel = constrain(sel, 0, max(0, libCount - 1)); libSave(); }
    bleSendLib(); redraw = true;
  }
  else if (c == 'S' && k >= 2) { sel = constrain(p[1].toInt(), 0, max(0, libCount - 1)); libSave(); bleSendLib(); showScreen(SCR_MAIN); }
  else if (c == 'L') bleSendLib();
  else if (c == 'Q') { bleSend(String("ST|") + (modeECB ? "ecb" : "cbc")); bleSendBat(); bleSendSd(); }
  else if (c == 'M' && k >= 2) { modeECB = p[1] != "cbc"; prefs.putBool("ecb", modeECB); }
  else if (c == 'X') { job.active = false; report(false, "Annulé"); }
}

// ======================================================================
//  Joystick
// ======================================================================
// Position de repos mesurée au démarrage + détection d'un fil débranché
int joyCx = 2048, joyCy = 2048;
bool joyOkX = true, joyOkY = true;
const int JOY_SEUIL = 1100;          // écart à partir duquel on considère le joystick poussé

void joyCalibrer() {
  long sx = 0, sy = 0; int minX = 4095, maxX = 0, minY = 4095, maxY = 0;
  for (int i = 0; i < 40; i++) {
    int x = analogRead(PIN_JOY_X), y = analogRead(PIN_JOY_Y);
    sx += x; sy += y;
    minX = min(minX, x); maxX = max(maxX, x); minY = min(minY, y); maxY = max(maxY, y);
    delay(5);
  }
  joyCx = sx / 40; joyCy = sy / 40;
  // Un potentiomètre au repos donne une valeur stable, vers le milieu.
  // Une entrée non branchée "flotte" : valeurs instables ou collées à 0 / 4095.
  joyOkX = (maxX - minX < 400) && joyCx > 500 && joyCx < 3600;
  joyOkY = (maxY - minY < 400) && joyCy > 500 && joyCy < 3600;
  Serial.printf("Joystick au repos : X=%d (%s, écart %d)  Y=%d (%s, écart %d)\n",
                joyCx, joyOkX ? "OK" : "IGNORÉ", maxX - minX, joyCy, joyOkY ? "OK" : "IGNORÉ", maxY - minY);
}

#define JOY_DEBUG 0
void joystickTask() {
  static uint32_t last = 0, lastLog = 0; static bool swPrev = false;
  static int dirPrev = 0; static uint8_t stable = 0;
  int x = analogRead(PIN_JOY_X), y = analogRead(PIN_JOY_Y);
  bool sw = digitalRead(PIN_JOY_SW) == LOW;
  if (JOY_DEBUG && millis() - lastLog > 500) {   // valeurs du joystick (mettre JOY_DEBUG à 1 pour les voir)
    lastLog = millis();
    Serial.printf("Joystick X=%d Y=%d SW=%d\n", x, y, sw);
  }
  int dx = x - joyCx, dy = y - joyCy;
  bool okX = joyOkX, okY = joyOkY;
  if (joySwap) { int t = dx; dx = dy; dy = t; bool b = okX; okX = okY; okY = b; }
  if (joyInvX) dx = -dx;
  if (joyInvY) dy = -dy;
  int dir = 0;                         // 1 haut, 2 bas, 3 gauche, 4 droite
  if (okY && dy < -JOY_SEUIL) dir = 1; else if (okY && dy > JOY_SEUIL) dir = 2;
  else if (okX && dx < -JOY_SEUIL) dir = 3; else if (okX && dx > JOY_SEUIL) dir = 4;

  // la même direction doit être lue 3 fois de suite (évite les parasites)
  if (dir == dirPrev) { if (stable < 3) stable++; } else { stable = 0; dirPrev = dir; }
  if (stable < 3) dir = 0;

  if (dir && millis() - last > 250) {
    last = millis(); touch();
    if (job.active && dir == 3) { job.active = false; report(false, "Annulé"); return; }
    if (screen == SCR_SD) {                           // menu Carte SD : haut/bas = choisir, gauche = retour
      if (dir == 1) sdMenuSel = (sdMenuSel + 3) % 4;
      if (dir == 2) sdMenuSel = (sdMenuSel + 1) % 4;
      if (dir == 3) { showScreen(SCR_MAIN); return; }
      showScreen(SCR_SD, 30000); return;
    }
    if (screen == SCR_CFS) {                          // écran CFS : droite = carte SD, gauche = retour
      if (dir == 4) { sdMenuSel = 0; sdListeEcran(); showScreen(SCR_SD, 30000); }
      else if (dir == 3) showScreen(SCR_MAIN);
      else showScreen(SCR_CFS, 30000);
      return;
    }
    if (dir == 4 && screen == SCR_INFO) { cfsDemande = true; showScreen(SCR_CFS, 30000); return; }   // 2e poussée à droite : CFS de la K2
    if (modeTags && dir <= 2) return;
    if (dir == 1 && libCount) sel = (sel - 1 + libCount) % libCount;
    if (dir == 2 && libCount) sel = (sel + 1) % libCount;
    if (dir == 4 && screen == SCR_TAG && !tag.blank && stockFind(tag.uid) >= 0) {   // bobine affichée : changer son état
      int i = stockFind(tag.uid); stockEtat(tag.uid, (stk[i].st + 1) % 3); showScreen(SCR_TAG, 6000); return;
    }
    if (dir == 4) { showScreen(SCR_INFO, 8000); return; }
    if (dir == 3) { if (screen == SCR_TAG) stockIgnorer(); showScreen(SCR_MAIN); rgb(0, 0, 0); return; }
    if (dir <= 2) { prefs.putInt("sel", sel); showScreen(SCR_MAIN); rgbHex(lib[sel].c); }
  }
  // Bouton : appui court = écrire le filament (partie K2) ; appui long (1 s) = changer de partie
  static uint32_t swDebut = 0; static bool swLong = false;
  if (sw && !swPrev) { swDebut = millis(); swLong = false; touch(); }
  if (sw && !swLong && millis() - swDebut > 1000) { swLong = true; if (!job.active) setModeTags(!modeTags); }
  if (!sw && swPrev && !swLong && millis() - swDebut > 30 && screen == SCR_CFS && !job.active) {   // écran CFS : appui = relire
    swPrev = sw; cfsDemande = true; showScreen(SCR_CFS, 30000); return;
  }
  if (!sw && swPrev && !swLong && millis() - swDebut > 30 && screen == SCR_SD && !job.active) {   // menu Carte SD : appui = valider
    swPrev = sw;
    if (sdMenuSel == 0) { sdRelire(); showScreen(SCR_SD, 30000); }
    else if (sdMenuSel == 1) handleCommand("SDS");
    else if (sdMenuSel == 2) handleCommand("SDL");
    else showScreen(SCR_MAIN);
    return;
  }
  if (!sw && swPrev && !swLong && millis() - swDebut > 30) {
    if (!job.active && screen == SCR_TAG && stkPropose.length() && stockValider(stkPropose)) { swPrev = sw; return; }   // bobine scannée : entrée en stock
    if (!job.active && !modeTags && libCount) { Fil& e = lib[sel]; startJob(e.f, e.c, e.l, e.v, e.n); }
    else if (!job.active && modeTags) startJobTags(JOB_NREAD, "");
  }
  swPrev = sw;
}

// ======================================================================
//  Écran couleur TFT 1,8" (ST7735, 160 x 128 à l'horizontale)
//  On dessine dans une image en mémoire puis on l'envoie d'un coup : pas de scintillement.
// ======================================================================
void centre(const char* s, int y) { oled.drawUTF8((ECR_L - oled.getUTF8Width(s)) / 2, y, s); }
// coupe un texte (UTF-8) pour qu'il tienne dans la largeur donnée
String fit(String t, int w = ECR_L) {
  while (t.length() && oled.getUTF8Width(t.c_str()) > w) {
    do t.remove(t.length() - 1); while (t.length() && ((uint8_t)t[t.length() - 1] & 0xC0) == 0x80);
    if (t.length() && (uint8_t)t[t.length() - 1] >= 0xC0) t.remove(t.length() - 1);
  }
  return t;
}
// texte sur plusieurs lignes (coupé aux espaces), centré
void paragraphe(const String& m, int y, int pas, int maxLignes) {
  String reste = m;
  for (int n = 0; n < maxLignes && reste.length(); n++) {
    String l = fit(reste, ECR_L - 6);
    if (l.length() < reste.length()) { int cut = l.lastIndexOf(' '); if (cut > 0) l = l.substring(0, cut); }
    centre(l.c_str(), y + n * pas);
    reste = reste.substring(l.length()); reste.trim();
  }
}
// pastille de la couleur du filament (bord clair pour voir le noir)
void pastille(int x, int y, int w, int h, const String& hex) {
  cv.fillRoundRect(x, y, w, h, 8, hex565(hex));
  cv.drawRoundRect(x, y, w, h, 8, C_GRIS);
}
void bandeau() {
  cv.fillRect(0, 0, ECR_L, 16, C_BANDEAU);
  oled.setFont(u8g2_font_7x13B_tf); oled.setColor(modeTags ? C_CYAN : C_ORANGE);
  oled.drawUTF8(3, 12, modeTags ? "TAGS" : "K2");
  oled.setFont(u8g2_font_6x10_tf);
  int bx = 40;
  if (batPct < 0) { oled.setColor(C_GRIS_C); oled.drawUTF8(bx, 12, "USB"); }
  else {
    uint16_t c = batPct < 10 ? C_ROUGE : batPct < 30 ? C_ORANGE : C_VERT;
    cv.drawRect(bx, 4, 18, 9, C_GRIS_C); cv.fillRect(bx + 18, 6, 2, 5, C_GRIS_C);
    cv.fillRect(bx + 2, 6, (batPct * 14 + 50) / 100, 5, c);
    oled.setColor(C_BLANC); oled.drawUTF8(bx + 24, 12, (String(batPct) + "%").c_str());
  }
  String st = String(WiFi.status() == WL_CONNECTED ? "WiFi" : (apMode ? "AP" : "--")) + (bleConnected ? " BT" : "");
  oled.setColor(C_GRIS_C); oled.drawUTF8(ECR_L - 3 - oled.getUTF8Width(st.c_str()), 12, st.c_str());
  if (sdOk) { oled.setColor(C_VERT); oled.drawUTF8(ECR_L - 3 - oled.getUTF8Width(st.c_str()) - 18, 12, "SD"); }
  oled.setColor(C_BLANC);
}
void piedDePage(const char* aide) {
  oled.setFont(u8g2_font_5x8_tf);
  if (batPct >= 0 && batPct < 10) { oled.setColor(C_ROUGE); centre("Batterie faible : recharge !", 125); }
  else if (!joyOkX || !joyOkY) { oled.setColor(C_ROUGE); centre("Joystick : vérifie les fils !", 125); }
  else { oled.setColor(C_GRIS); centre(aide, 125); }
  oled.setColor(C_BLANC);
}

void drawScreen() {
  if (screenUntil && millis() > screenUntil) { showScreen(job.active ? SCR_ARMED : SCR_MAIN); rgb(0, 0, 0); }
  static uint32_t lastArmed = 0;
  if (screen == SCR_ARMED && millis() - lastArmed > 250) { lastArmed = millis(); redraw = true; }
  if (!redraw) return;
  redraw = false;

  oled.clearBuffer();
  bandeau();

  if (screen == SCR_MAIN && modeTags) {
    oled.setFont(u8g2_font_helvB14_tf); oled.setColor(C_CYAN); centre("Tags divers", 50);
    oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_BLANC); centre("Pose une carte, un badge", 74);
    centre("ou un sticker NFC", 88);
    piedDePage("Appui : lire · Long : partie K2");
  }
  else if (screen == SCR_MAIN) {
    if (!libCount) { oled.setFont(u8g2_font_6x12_tf); centre("Bibliothèque vide", 64); centre("ajoute des filaments", 80); centre("depuis la page web", 94); }
    else {
      Fil& e = lib[sel];
      // filament précédent (grisé)
      oled.setFont(u8g2_font_6x10_tf); oled.setColor(C_GRIS);
      if (libCount > 1) {
        Fil& p = lib[(sel - 1 + libCount) % libCount];
        cv.fillRoundRect(6, 20, 10, 10, 3, hex565(p.c));
        oled.drawUTF8(22, 29, fit(p.n, 130).c_str());
      }
      // filament choisi : grande pastille + infos
      cv.fillRoundRect(2, 34, ECR_L - 4, 58, 6, C_BANDEAU);
      pastille(8, 40, 46, 46, e.c);
      { // pastille du stock : nombre de bobines rangées de ce filament (vert), 0 = rouge
        int nS = stockDuFil(e, 0), nU = stockDuFil(e, 1);
        String t = String(nS);
        uint16_t col = nS > 0 ? C_VERT : nU > 0 ? C_ORANGE : C_ROUGE;
        cv.fillCircle(50, 82, 9, C_FOND); cv.fillCircle(50, 82, 8, col);
        oled.setFont(u8g2_font_6x10_tf); oled.setColor(C_BLANC);
        oled.drawUTF8(50 - oled.getUTF8Width(t.c_str()) / 2 + 1, 86, t.c_str());
      }
      oled.setFont(u8g2_font_helvB12_tf); oled.setColor(C_BLANC);
      oled.drawUTF8(60, 51, fit(e.n, ECR_L - 64).c_str());
      oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_ORANGE);
      oled.drawUTF8(60, 65, fit(matName(e.f), ECR_L - 64).c_str());
      oled.setColor(C_GRIS_C);
      oled.drawUTF8(60, 78, fit(nomCouleur(e.c) + " · " + weightName(e.l), ECR_L - 64).c_str());
      { int nS = stockDuFil(e, 0), nU = stockDuFil(e, 1);
        oled.setFont(u8g2_font_5x8_tf); oled.setColor(nS ? C_VERT : C_ROUGE);
        String t = "Stock " + String(nS) + (nU ? " · service " + String(nU) : "");
        oled.drawUTF8(60, 89, fit(t, ECR_L - 64).c_str()); }
      // filament suivant (grisé)
      oled.setFont(u8g2_font_6x10_tf); oled.setColor(C_GRIS);
      if (libCount > 1) {
        Fil& n = lib[(sel + 1) % libCount];
        cv.fillRoundRect(6, 97, 10, 10, 3, hex565(n.c));
        oled.drawUTF8(22, 106, fit(n.n, 100).c_str());
      }
      String pos = String(sel + 1) + "/" + String(libCount);
      oled.drawUTF8(ECR_L - 4 - oled.getUTF8Width(pos.c_str()), 106, pos.c_str());
    }
    piedDePage("H/B : choisir · Appui : écrire");
  }
  else if (screen == SCR_TAGX) {
    oled.setFont(u8g2_font_7x13B_tf); oled.setColor(C_CYAN); centre(fit(tagx.type).c_str(), 34);
    oled.setFont(u8g2_font_6x10_tf); oled.setColor(C_GRIS_C); centre(("UID " + tagx.uid).c_str(), 50);
    if (tagx.cap) centre((String(tagx.cap) + " octets").c_str(), 62);
    oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_BLANC);
    paragraphe(tagx.info, 82, 14, 3);
  }
  else if (screen == SCR_ARMED) {
    oled.setFont(u8g2_font_helvB14_tf); oled.setColor(C_BLANC); centre("Pose le tag", 40);
    oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_ORANGE); centre(fit(job.label).c_str(), 58);
    if (job.kind == JOB_K2) {
      bool on = (millis() / 400) % 2;
      cv.fillCircle(ECR_L / 2, 82, 14, hex565(job.col)); cv.drawCircle(ECR_L / 2, 82, on ? 18 : 16, C_CYAN);
    }
    int restant = job.deadline > millis() ? job.deadline - millis() : 0;
    cv.drawRect(10, 104, ECR_L - 20, 8, C_GRIS);
    cv.fillRect(12, 106, (long)(ECR_L - 24) * restant / 15000, 4, C_CYAN);
    oled.setFont(u8g2_font_5x8_tf); oled.setColor(C_GRIS); centre("gauche : annuler", 125);
    rgb(0, 0, ((millis() / 250) % 2) ? 255 : 0);
  }
  else if (screen == SCR_RESULT) {
    cv.fillRoundRect(6, 22, ECR_L - 12, 34, 8, res.ok ? C_VERT : C_ROUGE);
    oled.setFont(u8g2_font_helvB14_tf); oled.setColor(C_BLANC); centre(res.ok ? "OK !" : "Erreur", 45);
    oled.setFont(u8g2_font_6x12_tf);
    paragraphe(res.msg, 76, 15, 3);
  }
  else if (screen == SCR_TAG) {
    if (tag.blank) {
      oled.setFont(u8g2_font_helvB14_tf); centre("Tag vierge", 56);
      oled.setFont(u8g2_font_6x10_tf); oled.setColor(C_GRIS_C); centre(("UID " + tag.uid).c_str(), 78);
      oled.setColor(C_GRIS); centre("prêt à être écrit", 94);
    } else {
      pastille(6, 22, 54, 54, tag.c);
      oled.setFont(u8g2_font_helvB12_tf); oled.setColor(C_BLANC);
      String m = matName(tag.f), l2;
      String l1 = fit(m, ECR_L - 68);
      if (l1.length() < m.length()) { int cut = l1.lastIndexOf(' '); if (cut > 0) l1 = l1.substring(0, cut); l2 = fit(m.substring(l1.length() + 1), ECR_L - 68); }
      oled.drawUTF8(66, 38, l1.c_str());
      if (l2.length()) oled.drawUTF8(66, 54, l2.c_str());
      oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_ORANGE);
      oled.drawUTF8(66, l2.length() ? 70 : 56, fit(nomCouleur(tag.c), ECR_L - 68).c_str());
      oled.setColor(C_GRIS_C); oled.drawUTF8(66, l2.length() ? 84 : 72, weightName(tag.l).c_str());
      oled.setFont(u8g2_font_6x10_tf); oled.setColor(C_GRIS);
      int i = stockFind(tag.uid);
      if (i >= 0) {                                  // bobine du stock : où elle est rangée et ce qu'il reste
        Bob& r = stk[i];
        int g = r.g >= 0 ? r.g : weightName(r.l).toInt() * (weightName(r.l).indexOf("kg") > 0 ? 1000 : 1);
        oled.setColor(C_CYAN);
        oled.drawUTF8(6, 94, fit((r.e.length() ? r.e + " · " : String("")) + String(g) + " g restants", ECR_L - 10).c_str());
      } else oled.drawUTF8(6, 94, ("#" + tag.c + "  UID " + tag.uid).c_str());
      if (i >= 0) {
        Bob& b = stk[i];
        uint16_t col = b.st == 0 ? C_VERT : b.st == 1 ? C_CYAN : C_GRIS;
        cv.fillCircle(10, 107, 4, col);
        oled.setFont(u8g2_font_6x12_tf); oled.setColor(col);
        if (stkAjout == tag.uid) oled.drawUTF8(19, 112, fit("Ajoutée au stock !", ECR_L - 22).c_str());
        else oled.drawUTF8(19, 112, fit(String(ETATS[b.st]) + " · " + String(stockPareilles(b)) + " pareille(s)", ECR_L - 22).c_str());
        oled.setFont(u8g2_font_5x8_tf); oled.setColor(C_GRIS); centre("Droite : changer l'état", 125);
      } else if (stkPropose == tag.uid) {           // pas encore en stock : on attend la validation
        cv.fillCircle(10, 107, 4, C_ORANGE);
        oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_ORANGE);
        oled.drawUTF8(19, 112, "Pas en stock");
        oled.setFont(u8g2_font_5x8_tf); oled.setColor(C_BLANC); centre("Appui : ajouter · Gauche : non", 125);
      }
    }
  }
  else if (screen == SCR_INFO) {
    oled.setFont(u8g2_font_6x12_tf);
    int y = 28, pas = 13;
    auto ligne = [&](const String& t, uint16_t c) { oled.setColor(c); oled.drawUTF8(4, y, fit(t, ECR_L - 8).c_str()); y += pas; };
    if (apMode) { ligne("Réseau : RFID-K2", C_BLANC); ligne("Mdp : rfidk2bobine", C_BLANC); ligne("http://192.168.4.1", C_CYAN); }
    else { ligne("http://rfid-k2.local", C_CYAN); ligne("IP " + WiFi.localIP().toString(), C_BLANC); }
    ligne(bleConnected ? "Bluetooth : connecté" : "Bluetooth : RFID-K2", C_BLANC);
    char b[40];
    if (batPct >= 0) snprintf(b, sizeof(b), "Batterie %d %%  (%d.%02d V)", batPct, batMv / 1000, (batMv % 1000) / 10); else snprintf(b, sizeof(b), "Alimenté par l'USB");
    ligne(b, batPct >= 0 && batPct < 10 ? C_ROUGE : C_VERT);
    ligne(sdOk ? "Carte SD : OK" : "Carte SD : absente", sdOk ? C_VERT : C_GRIS);
    { int n0 = 0, n1 = 0; for (int i = 0; i < stkCount; i++) { if (stk[i].st == 0) n0++; if (stk[i].st == 1) n1++; }
      ligne("Stock : " + String(n0) + " · en service : " + String(n1), C_ORANGE); }
    if (veilleMin) snprintf(b, sizeof(b), "Veille après %u min", veilleMin); else snprintf(b, sizeof(b), "Veille : jamais");
    ligne(b, C_GRIS);
    oled.setFont(u8g2_font_5x8_tf); oled.setColor(C_GRIS_C); centre("Version " VERSION_PROG " · Droite : CFS", 126);
  }
  else if (screen == SCR_CFS) {
    oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_ORANGE); oled.drawUTF8(4, 28, "CFS de la K2");
    if (!k2Ip.length()) {
      oled.setFont(u8g2_font_5x8_tf); oled.setColor(C_GRIS_C);
      oled.drawUTF8(4, 50, fit(cfsErreur.length() ? cfsErreur : String("Recherche de la K2..."), ECR_L - 8).c_str());
    } else if (!cfsNb) {
      oled.setFont(u8g2_font_5x8_tf); oled.setColor(C_GRIS_C);
      oled.drawUTF8(4, 50, fit(cfsErreur.length() ? cfsErreur : String("lecture..."), ECR_L - 8).c_str());
    } else {
      // les cases du 1er CFS + le porte-bobine externe (5 lignes)
      int y = 34, lignes = 0;
      for (int i = 0; i < cfsNb && lignes < 5; i++) {
        CfsCase& c = cfsCases[i];
        if (c.nom != "Externe" && !c.nom.startsWith("CFS 1")) continue;
        lignes++;
        if (c.sel) cv.fillRect(0, y - 1, ECR_L, 17, C_BANDEAU);
        if (c.present) pastille(3, y, 14, 14, c.couleur); else cv.drawCircle(10, y + 7, 6, C_GRIS);
        oled.setFont(u8g2_font_6x10_tf); oled.setColor(C_BLANC);
        oled.drawUTF8(21, y + 10, c.nom == "Externe" ? "Ext" : c.nom.substring(4).c_str());
        oled.setColor(c.present ? C_GRIS_C : C_GRIS);
        oled.drawUTF8(42, y + 10, fit(c.present ? c.type : String("vide"), 48).c_str());
        if (c.present && c.pct >= 0) {
          cv.drawRect(92, y + 3, 30, 8, C_GRIS); cv.fillRect(93, y + 4, c.pct * 28 / 100, 6, c.pct <= 10 ? C_ROUGE : C_VERT);
          oled.setColor(C_BLANC); oled.drawUTF8(126, y + 10, (String(c.pct) + "%").c_str());
        }
        y += 17;
      }
      oled.setFont(u8g2_font_5x8_tf); oled.setColor(C_GRIS);
      if (cfsBoites) oled.drawUTF8(4, 125, (String(cfsTemp[0], 0) + "°C " + String(cfsHum[0], 0) + "% · Appui : relire").c_str());
    }
  }
  else if (screen == SCR_SD) {
    oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_ORANGE); oled.drawUTF8(4, 28, "Carte microSD");
    char b[40];
    if (sdOk) {
      snprintf(b, sizeof(b), "%lu Mo libres / %lu Mo", (unsigned long)((SD.totalBytes() - SD.usedBytes()) / 1048576ULL), (unsigned long)(SD.totalBytes() / 1048576ULL));
      oled.setColor(C_VERT); oled.drawUTF8(4, 41, b);
      oled.setFont(u8g2_font_5x8_tf); oled.setColor(C_GRIS_C);
      int y = 52, a = 0;
      while (a < (int)sdFichiers.length() && y < 85) { int e = sdFichiers.indexOf('\n', a); if (e < 0) e = sdFichiers.length();
        oled.drawUTF8(6, y, fit(sdFichiers.substring(a, e), ECR_L - 10).c_str()); y += 9; a = e + 1; }
      if (!sdFichiers.length()) oled.drawUTF8(6, 52, "(dossier /rfidk2 vide)");
    } else {
      oled.setColor(C_ROUGE); oled.drawUTF8(4, 41, "Absente ou illisible");
      oled.setFont(u8g2_font_5x8_tf); oled.setColor(C_GRIS_C);
      oled.drawUTF8(6, 54, "FAT32, 32 Go maxi conseillé");
      oled.drawUTF8(6, 64, "Insère-la puis « Relire »");
    }
    oled.setFont(u8g2_font_6x10_tf);
    for (int i = 0; i < 4; i++) {
      int y = 96 + i * 10;
      if (i == sdMenuSel) { cv.fillRect(2, y - 9, ECR_L - 4, 11, C_ORANGE); oled.setColor(0); } else oled.setColor(C_BLANC);
      oled.drawUTF8(8, y, SD_MENU[i]);
    }
  }
  oled.sendBuffer();
}

// ======================================================================
//  Serveur web
// ======================================================================
void sendJson(const String& j) { touch(); server.send(200, "application/json", j); }

void apiState() {
  String j = "{\"ver\":\"" VERSION_PROG "\",\"num\":" + String(VERSION_NUM) + ",\"majauto\":" + String(majAuto ? 1 : 0) + ",\"ble\":" + String(bleConnected ? "true" : "false") +
             ",\"mode\":\"" + String(modeECB ? "ecb" : "cbc") + "\"" +
             ",\"job\":" + String(job.active ? "true" : "false") +
             ",\"app\":\"" + String(modeTags ? "tags" : "k2") + "\"" +
             ",\"tagx\":{\"id\":" + String(tagx.id) + ",\"type\":\"" + jsonEsc(tagx.type) + "\",\"uid\":\"" + tagx.uid +
             "\",\"cap\":" + String(tagx.cap) + ",\"info\":\"" + jsonEsc(tagx.info) + "\",\"hex\":\"" + tagx.hex + "\"}" +
             ",\"bat\":{\"mv\":" + String(batMv) + ",\"p\":" + String(batPct) + "},\"veille\":" + String(veilleMin) + ",\"stk\":" + String(stkVer) + ",\"lv\":" + String(libVer) +
             ",\"bleon\":" + String(prefs.getBool("bleon", true) ? 1 : 0) + ",\"mem\":" + String(ESP.getFreeHeap()) + ",\"psram\":" + String(psramFound() ? 1 : 0) +
             ",\"ecran\":{\"l\":" + String(ecranLum) + ",\"t\":" + String(ecranType) + ",\"r\":" + String(ecranRetourne ? 1 : 0) + "}" +
             ",\"sd\":{\"ok\":" + String(sdOk ? "true" : "false") + ",\"tot\":" + String(sdOk ? (uint32_t)(SD.totalBytes() / 1048576ULL) : 0) +
             ",\"use\":" + String(sdOk ? (uint32_t)(SD.usedBytes() / 1048576ULL) : 0) + "}" +
             ",\"joy\":{\"s\":" + String(joySwap ? 1 : 0) + ",\"x\":" + String(joyInvX ? 1 : 0) + ",\"y\":" + String(joyInvY ? 1 : 0) + "}" +
             ",\"wifi\":{\"ap\":" + String(apMode ? "true" : "false") + ",\"ssid\":\"" + jsonEsc(prefs.getString("ssid", "")) +
             "\",\"ip\":\"" + (apMode ? String("192.168.4.1") : WiFi.localIP().toString()) + "\"}" +
             ",\"res\":{\"id\":" + String(res.id) + ",\"ok\":" + String(res.ok ? "true" : "false") + ",\"msg\":\"" + jsonEsc(res.msg) + "\"}" +
             ",\"tag\":{\"id\":" + String(tag.id) + ",\"uid\":\"" + tag.uid + "\",\"blank\":" + String(tag.blank ? "true" : "false") +
             ",\"v\":\"" + tag.v + "\",\"f\":\"" + tag.f + "\",\"c\":\"" + tag.c + "\",\"l\":\"" + tag.l + "\",\"m\":\"" + tag.m + "\",\"s\":" + String(stkAjout.length() && stkAjout == tag.uid ? 2 : stkPropose.length() && stkPropose == tag.uid ? 1 : 0) + "}}";
  sendJson(j);
}
void apiLib() {
  String j = "{\"sel\":" + String(sel) + ",\"lib\":[";
  for (int i = 0; i < libCount; i++) {
    if (i) j += ",";
    j += "{\"n\":\"" + jsonEsc(lib[i].n) + "\",\"f\":\"" + lib[i].f + "\",\"c\":\"" + lib[i].c + "\",\"l\":\"" + lib[i].l + "\",\"v\":\"" + lib[i].v + "\"}";
  }
  sendJson(j + "]}");
}

void webBegin() {
  server.on("/", []() {
    server.sendHeader("Cache-Control", "no-store");   // toujours la dernière version de la page
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/html; charset=utf-8", (const char*)PAGE_GZ, sizeof(PAGE_GZ));
  });
  server.on("/api/state", apiState);
  server.on("/api/maj", []() {                        // mise à jour automatique : état, réglage, vérifier maintenant
    if (server.hasArg("auto")) { majAuto = server.arg("auto") == "1"; prefs.putBool("majauto", majAuto); }
    if (server.hasArg("go")) { majForcer = true; majProchaine = 0; }
    server.send(200, "application/json", "{\"auto\":" + String(majAuto ? 1 : 0) + ",\"num\":" + String(VERSION_NUM) +
      ",\"dispo\":" + String(majDispo) + ",\"dispoNom\":\"" + jsonEsc(majDispoNom) + "\",\"etat\":\"" + jsonEsc(majEtat) + "\"}");
  });
  server.on("/api/lib", apiLib);
  server.on("/api/write", []() { startJob(server.arg("f"), server.arg("c"), server.arg("l"), server.arg("v"), ""); sendJson("{\"ok\":true}"); });
  server.on("/api/add", []() { libAdd(server.arg("n"), server.arg("f"), server.arg("c"), server.arg("l"), server.arg("v")); libSave(); redraw = true; sendJson("{\"ok\":true}"); });
  server.on("/api/del", []() { handleCommand("D|" + server.arg("i")); sendJson("{\"ok\":true}"); });
  server.on("/api/sel", []() { handleCommand("S|" + server.arg("i")); sendJson("{\"ok\":true}"); });
  server.on("/api/appmode", []() { setModeTags(server.arg("m") == "tags"); sendJson("{\"ok\":true}"); });
  server.on("/api/nread", []() { startJobTags(JOB_NREAD, ""); sendJson("{\"ok\":true}"); });
  server.on("/api/nerase", []() { startJobTags(JOB_NERASE, ""); sendJson("{\"ok\":true}"); });
  server.on("/api/nwrite", HTTP_POST, []() { startJobTags(JOB_NWRITE, server.arg("h")); sendJson("{\"ok\":true}"); });
  server.on("/api/mats", []() {
    String j = "{\"mats\":[";
    for (int i = 0; i < umatCount; i++) {
      if (i) j += ",";
      j += "{\"b\":\"" + jsonEsc(umat[i].b) + "\",\"n\":\"" + jsonEsc(umat[i].n) + "\",\"c\":\"" + umat[i].c +
           "\",\"tb\":\"" + umat[i].tb + "\",\"tp\":\"" + umat[i].tp + "\"}";
    }
    sendJson(j + "]}");
  });
  server.on("/api/matadd", []() {
    umatAdd(server.arg("b"), server.arg("n"), server.arg("c"), server.arg("tb"), server.arg("tp")); umatSave(); sendJson("{\"ok\":true}");
  });
  server.on("/api/matdel", []() { handleCommand("KD|" + server.arg("i")); sendJson("{\"ok\":true}"); });
  server.on("/api/joy", []() {
    joySwap = server.arg("s") == "1"; joyInvX = server.arg("x") == "1"; joyInvY = server.arg("y") == "1";
    prefs.putBool("jswap", joySwap); prefs.putBool("jix", joyInvX); prefs.putBool("jiy", joyInvY);
    sendJson("{\"ok\":true}");
  });
  server.on("/api/scan", []() {         // liste des réseaux Wi-Fi visibles (2,4 GHz)
    // Recherche en arrière-plan : la page ne reste pas bloquée et le téléphone ne perd pas la connexion
    if (server.hasArg("go") && !scanEnCours) { WiFi.scanDelete(); if (WiFi.scanNetworks(true, false, false, 250) == WIFI_SCAN_RUNNING) scanEnCours = true; }
    sendJson("{\"busy\":" + String(scanEnCours ? 1 : 0) + ",\"nets\":[" + scanListe + "]}");
  });
  server.on("/api/ecran", []() { handleCommand("E|" + server.arg("l") + "|" + server.arg("t") + "|" + server.arg("r")); sendJson("{\"ok\":true}"); });
  server.on("/api/stock", []() {
    String j = "{\"v\":" + String(stkVer) + ",\"b\":[";
    for (int i = 0; i < stkCount; i++) {
      Bob& b = stk[i]; if (i) j += ",";
      j += "{\"u\":\"" + b.uid + "\",\"f\":\"" + b.f + "\",\"c\":\"" + b.c + "\",\"l\":\"" + b.l + "\",\"v\":\"" + b.v +
           "\",\"s\":" + String(b.st) + ",\"g\":" + String(b.g) + ",\"p\":\"" + b.p + "\",\"e\":\"" + jsonEsc(b.e) + "\",\"o\":\"" + jsonEsc(b.o) + "\",\"d\":\"" + b.d + "\",\"n\":\"" + jsonEsc(b.n) + "\"}";
    }
    sendJson(j + "]}");
  });
  server.on("/api/stockadd", []() { sendJson(stockValider(server.arg("u")) ? "{\"ok\":true}" : "{\"ok\":false}"); });
  server.on("/api/stockno", []() { stockIgnorer(); sendJson("{\"ok\":true}"); });
  server.on("/api/stockset", []() { stockEtat(server.arg("u"), server.arg("s").toInt()); sendJson("{\"ok\":true}"); });
  server.on("/api/stockdel", []() { stockSuppr(server.arg("u")); sendJson("{\"ok\":true}"); });
  server.on("/api/cfs", []() { sendJson(cfsJson()); });
  server.on("/api/cfsset", []() {
    k2Ip = server.arg("ip"); k2Ip.trim(); cfsSync = server.arg("sync") == "1";
    prefs.putString("k2ip", k2Ip); prefs.putBool("cfssync", cfsSync);
    cfsErreur = k2Ip.length() ? "lecture en cours…" : "recherche de la K2 sur le réseau…"; cfsDemande = true; cfsChercher = !k2Ip.length();
    sendJson("{\"ok\":true}");
  });
  server.on("/api/cfsbrut", []() { server.send(200, "application/json", cfsDernierBrut.length() ? cfsDernierBrut : String("{}")); });
  server.on("/api/cfsnow", []() { cfsDemande = true; sendJson("{\"ok\":true}"); });
  server.on("/api/cfsfind", []() { cfsChercher = true; cfsErreur = "recherche de la K2 sur le réseau…"; sendJson("{\"ok\":true}"); });
  server.on("/api/rxtest", []() { sendJson(testReception()); });
  server.on("/api/rxgain", []() {             // gain de réception choisi (dB)
    int db = server.arg("db").toInt();
    for (int i = 0; i < 6; i++) if (GAINS_DB[i] == db) { gainNormal = GAINS[i]; prefs.putUChar("rxgain", gainNormal); rfid.PCD_SetAntennaGain(gainNormal); }
    sendJson("{\"ok\":true}");
  });
  server.on("/api/ble", []() {               // Bluetooth marche / arrêt (pris en compte au redémarrage)
    prefs.putBool("bleon", server.arg("on") == "1"); sendJson("{\"ok\":true}");
    delay(300); ESP.restart();
  });
  server.on("/api/stockinfo", []() { stockInfo(server.arg("u"), server.arg("p"), server.arg("e"), server.arg("o")); sendJson("{\"ok\":true}"); });
  server.on("/api/stockcopy", []() {
    if (dejaFait(server.arg("ids"))) { sendJson("{\"n\":0}"); return; }
    idsImposes = server.arg("ids"); int n = stockCopie(server.arg("u"), server.arg("n").toInt()); idsImposes = "";
    sendJson("{\"n\":" + String(n) + "}");
  });
  server.on("/api/stocknew", []() {
    if (dejaFait(server.arg("ids"))) { sendJson("{\"n\":0}"); return; }
    idsImposes = server.arg("ids"); int n = stockNouveau(server.arg("i").toInt(), server.arg("n").toInt()); idsImposes = "";
    sendJson("{\"n\":" + String(n) + "}");
  });
  server.on("/api/stockimport", HTTP_POST, []() { sendJson("{\"n\":" + String(stockImport(server.arg("d"))) + "}"); });
  // ---- Domotique ----
  server.on("/api/domo", []() {
    sendJson("{\"h\":\"" + jsonEsc(domoHote) + "\",\"p\":" + String(domoPort) + ",\"u\":\"" + jsonEsc(domoUser) + "\",\"w\":" + String(domoPass.length() ? 1 : 0) +
             ",\"t\":\"" + jsonEsc(domoNtfy) + "\",\"s\":" + String(domoSeuil) + ",\"ok\":" + String(mq.connected() ? 1 : 0) + "}");
  });
  server.on("/api/domoset", []() {
    domoHote = server.arg("h"); domoHote.trim(); domoPort = server.arg("p").toInt() > 0 ? server.arg("p").toInt() : 1883;
    domoUser = server.arg("u"); if (server.hasArg("w")) domoPass = server.arg("w");
    domoNtfy = server.arg("t"); domoNtfy.trim(); domoSeuil = constrain((int)server.arg("s").toInt(), 0, 1000);
    domoSauver(); sendJson("{\"ok\":true}");
  });
  // alertes pour l'appli Android : bobines presque vides ou vides
  server.on("/api/alertes", []() {
    String j = "{\"seuil\":" + String(domoSeuil) + ",\"a\":[";
    bool prem = true;
    for (int i = 0; i < stkCount; i++) {
      Bob& b = stk[i]; int g = grReste(b);
      if (b.st != 2 && g > domoSeuil) continue;
      if (!prem) j += ","; prem = false;
      j += "{\"u\":\"" + b.uid + "\",\"n\":\"" + jsonEsc(b.n.length() ? b.n : matName(b.f)) + "\",\"g\":" + String(b.st == 2 ? 0 : g) +
           ",\"e\":\"" + jsonEsc(b.e) + "\",\"v\":" + String(b.st == 2 ? 1 : 0) + "}";
    }
    server.send(200, "application/json", j + "]}");        // pas de touch() : l'appli ne doit pas empêcher la veille
  });
  server.on("/api/domotest", []() {
    ntfyFile = "Test : le lecteur RFID K2 peut t'envoyer des notifications.";
    if (mq.connected()) mq.publish("rfidk2/evenement", "{\"type\":\"test\"}");
    sendJson(String("{\"mqtt\":") + (mq.connected() ? 1 : 0) + ",\"ntfy\":" + (domoNtfy.length() ? 1 : 0) + "}");
  });
  server.on("/api/stockpoids", []() { stockPoids(server.arg("u"), server.arg("g").toInt()); sendJson("{\"ok\":true}"); });
  server.on("/manifest.json", []() {          // pour installer la page comme une appli
    server.send(200, "application/manifest+json",
      "{\"name\":\"Bobines K2\",\"short_name\":\"Bobines\",\"start_url\":\"/\",\"display\":\"standalone\","
      "\"background_color\":\"#1d1f24\",\"theme_color\":\"#1d1f24\",\"icons\":[{\"src\":\"/icon.png\",\"sizes\":\"192x192\",\"type\":\"image/png\"}]}");
  });
  server.on("/icon.png", []() { server.sendHeader("Cache-Control", "max-age=604800"); server.send_P(200, "image/png", (const char*)ICONE_PNG, sizeof(ICONE_PNG)); });
  server.on("/stock.csv", []() {
    touch();
    server.sendHeader("Content-Disposition", "attachment; filename=stock_bobines.csv");
    server.send(200, "text/csv; charset=utf-8", stockCsv());
  });
  server.on("/api/veille", []() { handleCommand("V|" + server.arg("m")); sendJson("{\"ok\":true}"); });
  server.on("/api/sdsave", []() { handleCommand("SDS"); sendJson("{\"ok\":true}"); });
  server.on("/api/sdload", []() { handleCommand("SDL"); sendJson("{\"ok\":true}"); });
  server.on("/api/histclear", []() {
    if (sdOk) { SD.remove(F_HIST); sdBegin(); }
    sendJson(String("{\"ok\":") + (sdOk ? "true" : "false") + "}");
  });
  server.on("/historique.csv", []() {
    touch();
    if (!sdOk || !SD.exists(F_HIST)) { server.send(404, "text/plain; charset=utf-8", "Pas de carte SD ou pas d'historique"); return; }
    File f = SD.open(F_HIST, FILE_READ);
    server.sendHeader("Content-Disposition", "attachment; filename=historique_rfid_k2.csv");
    server.streamFile(f, "text/csv; charset=utf-8"); f.close();
  });
  server.on("/bibliotheque.txt", []() {     // sauvegarde téléchargeable (même format que la carte SD)
    touch(); String s;
    for (int i = 0; i < libCount; i++) s += lib[i].n + "|" + lib[i].f + "|" + lib[i].c + "|" + lib[i].l + "|" + lib[i].v + "\n";
    server.sendHeader("Content-Disposition", "attachment; filename=bibliotheque_rfid_k2.txt");
    server.send(200, "text/plain; charset=utf-8", s);
  });
  server.on("/api/mode", []() { handleCommand("M|" + server.arg("m")); sendJson("{\"ok\":true}"); });
  server.on("/api/cancel", []() { handleCommand("X"); sendJson("{\"ok\":true}"); });
  server.on("/wifi", HTTP_POST, []() {
    prefs.putString("ssid", server.arg("s")); prefs.putString("pass", server.arg("p"));
    server.send(200, "text/html; charset=utf-8", "<meta charset=utf-8><body style='font-family:Arial'><h2>Enregistré. Redémarrage…</h2>Ouvre ensuite http://rfid-k2.local</body>");
    delay(800); ESP.restart();
  });
  // ---- Explorateur de la carte SD ----
  server.on("/api/sdinit", []() { sdRelire(); bleSendSd(); sendJson(String("{\"ok\":") + (sdOk ? "true" : "false") + "}"); });
  server.on("/api/sdls", []() {
    String d = server.hasArg("d") ? server.arg("d") : "/"; if (!d.startsWith("/")) d = "/" + d;
    String j = "{\"ok\":" + String(sdOk ? "true" : "false") + ",\"d\":\"" + jsonEsc(d) + "\",\"f\":[";
    if (sdOk) {
      File r = SD.open(d); int n = 0;
      if (r && r.isDirectory())
        for (File f = r.openNextFile(); f && n < 200; f = r.openNextFile(), n++) {
          String nom = f.name(); int sl = nom.lastIndexOf('/'); if (sl >= 0) nom = nom.substring(sl + 1);
          if (n) j += ",";
          j += "{\"n\":\"" + jsonEsc(nom) + "\",\"r\":" + String(f.isDirectory() ? 1 : 0) + ",\"t\":" + String((uint32_t)f.size()) + "}";
        }
    }
    sendJson(j + "]}");
  });
  server.on("/sd", []() {                     // téléchargement d'un fichier de la carte
    String f = server.arg("f");
    if (!sdOk || !SD.exists(f)) { server.send(404, "text/plain", "Fichier introuvable"); return; }
    File h = SD.open(f, FILE_READ); if (!h || h.isDirectory()) { server.send(404, "text/plain", "Fichier introuvable"); return; }
    String nom = f.substring(f.lastIndexOf('/') + 1);
    server.sendHeader("Content-Disposition", "attachment; filename=\"" + nom + "\"");
    touch(); server.streamFile(h, "application/octet-stream"); h.close();
  });
  server.on("/api/sdrm", []() {
    String f = server.arg("f"); bool ok = false;
    if (sdOk && f.length() > 1 && SD.exists(f)) { File h = SD.open(f); bool dir = h && h.isDirectory(); if (h) h.close(); ok = dir ? SD.rmdir(f) : SD.remove(f); }
    sendJson(String("{\"ok\":") + (ok ? "true" : "false") + "}");
  });
  static File sdUp;
  server.on("/sdup", HTTP_POST, []() { sendJson("{\"ok\":" + String(sdOk ? "true" : "false") + "}"); }, []() {
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_START) {
      String d = server.hasArg("d") ? server.arg("d") : "/"; if (!d.endsWith("/")) d += "/";
      if (sdOk) sdUp = SD.open(d + up.filename, FILE_WRITE);
    } else if (up.status == UPLOAD_FILE_WRITE) { if (sdUp) sdUp.write(up.buf, up.currentSize); touch(); }
    else if (up.status == UPLOAD_FILE_END) { if (sdUp) sdUp.close(); }
  });
  server.on("/update", HTTP_POST, []() {
    bool ok = !Update.hasError();
    server.send(200, "text/html; charset=utf-8", ok ? "<meta charset=utf-8><h2>Mise à jour réussie, redémarrage…</h2>" : "<meta charset=utf-8><h2>Échec de la mise à jour</h2>");
    delay(800); if (ok) ESP.restart();
  }, []() {
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_START) { touch(); oled.clearBuffer(); oled.setFont(u8g2_font_helvB14_tf); centre("Mise à jour...", 70); oled.sendBuffer(); Update.begin(UPDATE_SIZE_UNKNOWN); }
    else if (up.status == UPLOAD_FILE_WRITE) { touch(); Update.write(up.buf, up.currentSize); }
    else if (up.status == UPLOAD_FILE_END) Update.end(true);
  });
  server.enableCORS(true);                    // l'appli Android (page intégrée) peut parler au boîtier
  server.begin();
}

// ======================================================================
// ---- Sécurité au démarrage : si le boîtier plante 2 fois de suite pendant le démarrage avec la carte SD,
//      il redémarre sans la carte (au lieu de redémarrer sans fin) et dit à quelle étape il plantait.
RTC_NOINIT_ATTR uint32_t bootEtape, bootPlantages;
bool sdIgnoree = false;
void etape(uint32_t n, const char* nom) { bootEtape = n; Serial.printf("[démarrage %u] %s  (mémoire libre %u o)\n", n, nom, (unsigned)ESP.getFreeHeap()); Serial.flush(); }
void setup() {
  Serial.begin(115200);
  delay(300);
  esp_reset_reason_t raison = esp_reset_reason();
  bool plantage = raison == ESP_RST_PANIC || raison == ESP_RST_INT_WDT || raison == ESP_RST_TASK_WDT || raison == ESP_RST_WDT;
  if (plantage && bootEtape >= 1 && bootEtape <= 20) bootPlantages++; else bootPlantages = 0;
  if (plantage) Serial.printf("!! Redémarrage après un plantage (raison %d) à l'étape %u\n", (int)raison, bootEtape);
  bool bleCoupe = bootPlantages == 2 || bootPlantages == 3;   // 1er remède : sans Bluetooth (libère ~65 ko)
  sdIgnoree = bootPlantages >= 4;                               // 2e remède : sans carte SD
  if (bleCoupe) Serial.println("!! Plantages répétés : Bluetooth coupé pour ce démarrage");
  if (sdIgnoree) Serial.println("!! Plantages répétés : Bluetooth et carte SD ignorés pour ce démarrage");
  Serial.printf("PSRAM : %s\n", psramFound() ? "oui" : "non (Outils > PSRAM pour l'activer si la puce en a)");
  pinMode(PIN_JOY_SW, INPUT_PULLUP);
  // réveillé par le joystick : attendre qu'on lâche le bouton (sinon l'appui lancerait une écriture)
  while (digitalRead(PIN_JOY_SW) == LOW && millis() < 5000) delay(10);
  analogReadResolution(12);
  delay(50);
  joyCalibrer();     // ne pas toucher le joystick pendant le démarrage
  rgb(0, 0, 0);

  prefs.begin("rfidk2", false);
  modeECB = prefs.getBool("ecb", true);
  modeTags = prefs.getBool("mtags", false);
  joySwap = prefs.getBool("jswap", true); joyInvX = prefs.getBool("jix", false); joyInvY = prefs.getBool("jiy", false);
  veilleMin = prefs.getUShort("veille", 5);
  majAuto = prefs.getBool("majauto", true);

  ecranLum = prefs.getUChar("elum", 200); ecranType = prefs.getUChar("etype", 0); ecranRetourne = prefs.getBool("eret", false);

  // Bus SPI partagé (RC522, carte SD, écran) : les trois CS au repos (haut) avant tout échange
  pinMode(PIN_SS, OUTPUT); digitalWrite(PIN_SS, HIGH);
  pinMode(PIN_SD_CS, OUTPUT); digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_TFT_CS, OUTPUT); digitalWrite(PIN_TFT_CS, HIGH);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_SS);
  ecranBegin();
  oled.clearBuffer();
  oled.setFont(u8g2_font_helvB14_tf); oled.setColor(C_ORANGE); centre("RFID K2", 56);
  oled.setFont(u8g2_font_6x12_tf); oled.setColor(C_GRIS_C); centre("Connexion Wi-Fi...", 80); oled.sendBuffer();
  rfid.PCD_Init();
  gainNormal = prefs.getUChar("rxgain", MFRC522::RxGain_23dB);   // 23 dB par défaut : seul réglage fiable au test du 01/12
  rfid.PCD_SetAntennaGain(gainNormal);
  Serial.println("Programme RFID K2 du " VERSION_PROG);
  Serial.printf("RC522 version : 0x%02X\n", rfid.PCD_ReadRegister(MFRC522::VersionReg));
  // Bluetooth EN PREMIER : il a besoin d'un gros bloc de mémoire d'un seul tenant.
  // Démarré après la carte SD et le Wi-Fi, il manquait de mémoire et plantait (test du 01/12).
  bleActif = prefs.getBool("bleon", true) && !bleCoupe && !sdIgnoree;
  etape(1, bleActif ? "Bluetooth" : "Bluetooth arrêté (réglage ou mémoire)");
  if (bleActif) bleBegin();
  stockReserver();
  etape(2, "carte SD");
  if (!sdIgnoree) sdBegin();
  etape(3, "bibliothèque");
  libLoad();                                   // carte SD si présente, sinon mémoire interne
  etape(4, "matières");
  umatLoad();
  etape(5, "mémoire interne");
  memOk = LittleFS.begin(true, "/littlefs", 3); // mémoire interne (formatée au premier démarrage)
  if (!memOk) Serial.println("Mémoire interne indisponible");
  etape(6, "stock");
  stockLoad();
  domoCharger();
  if (memOk && stkCount && !LittleFS.exists(F_STOCK_MEM)) stockSave();
  etape(7, "stock -> bibliothèque");
  { bool ajout = false; for (int i = 0; i < stkCount; i++) ajout |= libDepuisStock(stk[i]);   // stock déjà présent -> bibliothèque
    if (ajout) libSave(); }   // reprise de l'ancienne sauvegarde
  etape(8, "copie sur la carte SD");
  if (sdOk) { libSave(); umatSave(); if (stkCount && !SD.exists(F_STOCK)) stockSave(); }         // première fois : copie sur la carte
  etape(9, "batterie");
  batterieTask();
  etape(10, "Wi-Fi");

  String ssid = prefs.getString("ssid", ""), pass = prefs.getString("pass", "");
  WiFi.setHostname(HOSTNAME);
  if (ssid.length()) {
    WiFi.mode(WIFI_STA); WiFi.begin(ssid.c_str(), pass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(250);
  }
  if (WiFi.status() != WL_CONNECTED) {
    // Box absente ou non réglée : le lecteur crée son propre réseau (et peut quand même chercher les réseaux)
    WiFi.disconnect();
    WiFi.mode(WIFI_STA); delay(100);
    scanLire(WiFi.scanNetworks());       // liste des réseaux prête avant de créer le réseau RFID-K2
    WiFi.mode(WIFI_AP_STA); WiFi.softAP(AP_SSID, AP_PASS); apMode = true;
  }
  if (!apMode) configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org");   // heure pour l'historique
  if (apMode) Serial.println("Réseau RFID-K2 : http://192.168.4.1");
  else Serial.println("http://rfid-k2.local  " + WiFi.localIP().toString());
  MDNS.begin(HOSTNAME);
  MDNS.addService("http", "tcp", 80);         // l'appli Android trouve le boîtier toute seule
  WiFi.setTxPower(WIFI_POWER_8_5dBm);          // émission Wi-Fi réduite : moins de pics de courant qui gênent le lecteur RFID

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.onStart([]() { touch(); oled.clearBuffer(); oled.setFont(u8g2_font_helvB14_tf); centre("Mise à jour...", 70); oled.sendBuffer(); });
  ArduinoOTA.onProgress([](unsigned int, unsigned int) { touch(); });
  ArduinoOTA.begin();
  cfsDemarrer();
  etape(11, "serveur web");
  webBegin();
  etape(12, "prêt");                           // un plantage dans les 30 s qui suivent compte encore
  if (sdIgnoree) report(false, "Carte SD et Bluetooth ignorés : le boîtier plantait au démarrage");
  else if (bleCoupe) report(false, "Bluetooth coupé : mémoire insuffisante (voir Réglages)");
  showScreen(SCR_INFO, 5000);
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) Serial.println("Réveil par le joystick");
  touch();
}

// ======================================================================
// ---- Mise à jour automatique : le lecteur regarde sur GitHub s'il existe une version plus récente
//      (30 s après le démarrage, puis toutes les 6 h) et l'installe tout seul quand il ne fait rien.
// ======================================================================
#define MAJ_JSON "https://raw.githubusercontent.com/jcab41-sys/RFID_K2_Bobines/main/mises_a_jour/version.json"

static void majEcran(const char* l1, const char* l2) {
  oled.clearBuffer(); oled.setFont(u8g2_font_helvB14_tf); centre(l1, 60);
  oled.setFont(u8g2_font_helvR10_tf); centre(l2, 90); oled.sendBuffer();
}

bool majVerifier() {                                   // lit version.json ; true si une version plus récente existe
  WiFiClientSecure cl; cl.setInsecure(); cl.setTimeout(8);
  HTTPClient h; h.setTimeout(8000); h.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!h.begin(cl, String(MAJ_JSON) + "?t=" + String(millis()))) { majEtat = "GitHub injoignable"; return false; }
  int code = h.GET();
  if (code != 200) { h.end(); majEtat = "GitHub injoignable (" + String(code) + ")"; return false; }
  JsonDocument d; DeserializationError e = deserializeJson(d, h.getString()); h.end();
  if (e) { majEtat = "fichier de version illisible"; return false; }
  uint32_t num = d["lecteur"]["num"] | 0UL;
  majDispoNom = (const char*)(d["lecteur"]["version"] | "");
  if (num > VERSION_NUM) { majDispo = num; majEtat = "nouvelle version : " + majDispoNom; return true; }
  majDispo = 0; majEtat = "à jour"; return false;
}

void majInstaller() {
  if (!majDispo) return;
  WiFiClientSecure cl; cl.setInsecure(); cl.setTimeout(20);
  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(false);
  static int dernier; dernier = -1;
  httpUpdate.onProgress([](int fait, int total) {
    touch(); if (total <= 0) return;
    int p = (int)((int64_t)fait * 100 / total);
    if (p != dernier && p % 5 == 0) { dernier = p; char b[24]; snprintf(b, sizeof b, "%d %%", p); majEcran("Mise à jour...", b); }
  });
  majEcran("Mise à jour...", "téléchargement");
  Serial.println("Mise à jour automatique vers " + majDispoNom);
  t_httpUpdate_return r = httpUpdate.update(cl, "https://raw.githubusercontent.com/jcab41-sys/RFID_K2_Bobines/main/mises_a_jour/lecteur.bin");
  if (r == HTTP_UPDATE_OK) { majEcran("Mise à jour finie", "redémarrage"); prefs.putUInt("majrate", 0); delay(1500); ESP.restart(); }
  majEtat = "échec : " + httpUpdate.getLastErrorString();
  Serial.println("Mise à jour : " + majEtat);
  prefs.putUInt("majrate", majDispo);                  // on ne réessaie cette version qu'au prochain contrôle
  majEcran("Mise à jour ratée", "on réessaiera");
  delay(2000);
}

void majTask() {
  if (WiFi.status() != WL_CONNECTED || millis() < majProchaine) return;
  if (!majAuto && !majForcer) return;
  if (job.active || bleConnected || scanEnCours) { majProchaine = millis() + 60000; return; }   // occupé : on attend 1 min
  bool force = majForcer; majForcer = false;
  majProchaine = millis() + 6UL * 3600UL * 1000UL;
  if (!majVerifier()) return;
  if (!force && batPct >= 0 && batPct < 20) { majEtat += " (batterie trop faible, attente)"; majProchaine = millis() + 1800000UL; return; }
  if (!force && prefs.getUInt("majrate", 0) == majDispo && millis() < 120000) return;   // déjà raté juste avant
  majInstaller();
}

void loop() {
  if (bootEtape && millis() > 30000) { bootEtape = 0; bootPlantages = 0; }   // démarrage réussi
  if (cfsBrutPret) cfsTraiter();
  if (k2IpTrouvee.length()) {                       // K2 trouvée par la recherche : on retient son adresse
    prefs.putString("k2ip", k2IpTrouvee);
    IPAddress a; if (a.fromString(k2IpTrouvee)) { k2Der = a[3]; prefs.putUChar("k2der", k2Der); }
    k2IpTrouvee = "";
  }
  server.handleClient();
  if (scanEnCours) { int n = WiFi.scanComplete(); if (n >= 0) { scanLire(n); scanEnCours = false; } else if (n == WIFI_SCAN_FAILED) scanEnCours = false; }
  ArduinoOTA.handle();
  BleMsg m;
  while (bleQueue && xQueueReceive(bleQueue, &m, 0) == pdTRUE) handleCommand(String(m.t));
  joystickTask();
  rfidTask();
  batterieTask();
  veilleTask();
  domoTask();
  majTask();
  drawScreen();
  delay(2);
}
