# Lecteur RFID bobines K2 : version sans fil, écran couleur (ESP32-S3)

![Section CFS de la page web](docs/apercu_cfs.png)

**En bref :** lit et écrit les tags RFID des bobines Creality (K2 / CFS) et les tags NFC divers, tient le stock de tes bobines (poids restant, prix, emplacement, notes), lit le contenu du CFS de la K2 sur le réseau, page web + appli Android + notifications.

| Dossier | Contenu |
|---|---|
| `RFID_K2_Bobines/` | programme du boîtier (Arduino IDE) |
| `appli_android/` | appli Android « Bobines K2 » (`BobinesK2.apk` + sources) |
| `mises_a_jour/` | dernière version du programme du lecteur (`lecteur.bin`) et `version.json`, lus par le lecteur et l'appli pour se mettre à jour seuls |
| `boitier/` | boîtier et support mural (OpenSCAD + STL/3MF) |
| `Test_RFID/` | petit programme de test du lecteur RC522 |
| `docs/` | câblage, implantation, guide de montage, captures |
| `rfid_k2_bluetooth.html` | la page à ouvrir dans Chrome pour piloter le boîtier en Bluetooth |


Le lecteur fonctionne sur batterie. Il a un écran couleur 1,8" qui montre la vraie couleur de la bobine, une carte microSD, et des WAGO à l'intérieur pour rebrancher sans souder.

## ⚠️ À mesurer AVANT d'imprimer la coque
Ces cotes ne sont pas encore mesurées. Elles sont marquées (*) dans `Boitier_RFID_K2.scad`.

| Pièce | Ce qu'il faut mesurer | Valeur dans le fichier |
|---|---|---|
| Écran TFT 1,8" | épaisseur de la vitre + cadre blanc, au-dessus de la carte bleue | 2,8 mm (`tft_vitre`) |
| Interrupteur | épaisseur du corps | 4,2 mm (`int_prof`). Longueur et hauteur : tes mesures du micro (11,6 × 5,4) |

**Conseil :** imprime d'abord `RFID_K2_test_ecran.stl`, un petit morceau de façade avec la fenêtre et le cadre de l'écran (environ 15 minutes). Pose l'écran dedans, allume-le et vérifie que l'image est bien centrée dans la fenêtre. Si elle est décalée, dis-moi de combien de millimètres et dans quel sens.

Déjà mesuré, rien à faire :
- **Écran** : carte 56,2 × 35,0 mm. La vitre va de 12,8 à 51,5 mm depuis le bord côté nappe jaune, et la bande des broches fait 5,2 mm. Fenêtre recalée de 2 mm après le premier test.
- **Chargeur TP4056** (HW-373 USB-C) : 28 × 17,5 mm, le même que la télécommande CNC.
- **Batterie LiPo** : 43 × 25 × 11 mm.
- **Module microSD** : 19,2 mm avec le support qui dépasse × 17,7 mm, épaisseur 3,2 mm. C'est un petit modèle sans régulateur, parfait en 3,3 V.

Pour une autre valeur, change le chiffre en haut du fichier, puis F6 et F7 dans OpenSCAD. Tu peux aussi m'envoyer tes mesures.

## Matériel en plus de la première version
- Batterie LiPo 3,7 V 650 mAh, avec ses fils.
- Chargeur TP4056 USB-C avec protection (modèle à 6 pattes : B+ B− OUT+ OUT−).
- Interrupteur à glissière (le même que pour le micro).
- Diode SS14.
- 2 résistances de 100 kΩ.
- Écran TFT couleur 1,8" 128 × 160 (ST7735), 8 broches : GND VCC SCL SDA RES DC CS BL.
- Module microSD **3,3 V sans régulateur** et une carte microSD (FAT32, 32 Go maximum).
- WAGO : 4 × **221-415** (GND, 3V3, SCK, MOSI) et 1 × **221-413** (MISO).
- Fil souple 0,25 à 0,5 mm², fil rigide ou souple : les WAGO 221 acceptent les deux.
- 5 vis M3 fraisées × 10 mm et 8 aimants 10 × 3 mm (4 dans le boîtier, 4 dans le support).

## Arduino IDE
- Carte : **ESP32S3 Dev Module** (paquet esp32 d'Espressif v3.x).
  - USB CDC On Boot : **Enabled**
  - Flash Size : **4MB**
  - Partition Scheme : **Minimal SPIFFS (1.9MB APP with OTA)**. Indispensable, sinon le programme est trop gros.
  - **PSRAM : QSPI PSRAM**. Indispensable : sans elle, la mémoire manque (écran + Wi-Fi + Bluetooth + carte SD) et le boîtier redémarre en boucle.
  - Upload Speed : 115200 si le téléversement échoue.
- Bibliothèques à installer :
  - **MFRC522** (GithubCommunity) ;
  - **NimBLE-Arduino** (h2zero, **version 2.x**) ;
  - **Adafruit ST7735 and ST7789 Library**. Accepte « Adafruit GFX Library » quand l'IDE la propose ;
  - **U8g2_for_Adafruit_GFX** (olikraus), pour les accents à l'écran.
  - **PubSubClient** (Nick O'Leary), pour la domotique MQTT ;
  - **ArduinoJson** (Benoit Blanchon, version 7), pour lire le CFS de la K2.
  - La carte SD utilise la bibliothèque « SD » déjà fournie avec l'ESP32. U8g2 n'est plus utile.
- Garde `page_html.h`, `types_rfid.h` et `icone.h` dans le même dossier que le `.ino`.

## Câblage (voir `docs/cablage_RFID_K2.png` et `docs/implantation_RFID_K2.png`)
### Fils directs
| Module | Broche | ESP32-S3 SuperMini |
|---|---|---|
| RC522 | SDA (SS) | 10 |
| RC522 | RST | 9 |
| microSD | CS | 8 |
| Écran | CS / DC / RES | 5 / 6 / 3 |
| Écran | BL (rétroéclairage) | TX (43) |
| Joystick | VRx / VRy / SW | 1 / 2 / 4 |
| Milieu du pont diviseur | mesure de la batterie | 7 |

### Dans les WAGO
| WAGO | Entrées |
|---|---|
| **3V3** (221-415) | 3V3 de l'ESP · 3.3V du RC522 · VCC de l'écran · +5V du joystick (sur 3V3 !) · VCC du module SD |
| **GND** (221-415) | GND de l'ESP · GND du RC522 · GND de l'écran · GND du joystick · GND du module SD |
| **SCK** (221-415) | 12 de l'ESP · SCK du RC522 · SCK du SD · **SCL** de l'écran · 1 entrée libre |
| **MOSI** (221-415) | 11 de l'ESP · MOSI du RC522 · MOSI du SD · **SDA** de l'écran · 1 entrée libre |
| **MISO** (221-413) | 13 de l'ESP · MISO du RC522 · MISO du SD |

Sur l'écran, « SCL » et « SDA » sont les fils du bus SPI (horloge et données). Ce n'est pas de l'I2C. L'écran n'a pas de MISO.

Dénude chaque fil sur 11 mm. Lève le levier orange, enfonce le fil à fond, puis rabats le levier. Mets un seul fil par entrée.

### Alimentation (même montage que le micro)
- Batterie + et − sur **B+** et **B−** du TP4056.
- **OUT+** du TP4056, puis l'interrupteur, puis la diode **SS14** (la barre côté ESP), puis la broche **5V** de l'ESP.
- **OUT−** du TP4056 est soudé sur la broche **GND** de l'ESP, avec le fil qui va au WAGO GND. Le WAGO GND est ainsi assez grand pour tout le reste.
- **Pont diviseur** : une résistance de 100 kΩ entre OUT+ et le point milieu, une autre entre le point milieu et OUT−. Soude-les directement sur les pattes du TP4056. Un fil part du point milieu vers la **GPIO 7**.
- La diode empêche l'USB de l'ESP (programmation) d'envoyer du courant dans la batterie.
- Interrupteur sur ARRÊT : la batterie se recharge quand même par la prise **CHARGE**. La LED rouge du TP4056 indique la charge, la bleue la fin de charge. On ne les voit pas, le boîtier est fermé : suis plutôt le % à l'écran.

## Batterie, veille et autonomie
- En haut de l'écran : une petite pile (verte, orange ou rouge) et le pourcentage. « USB » s'affiche quand il n'y a pas de batterie (ESP branché seul).
- Sous 10 %, l'écran affiche « Batterie faible : recharge ! ». Sous 3,35 V, le lecteur s'endort tout seul pour protéger la batterie.
- **Veille automatique** après 5 minutes sans action. C'est réglable dans la page web (2, 5, 10 ou 30 min, ou jamais). Écran et rétroéclairage, Wi-Fi, Bluetooth et RC522 sont alors coupés. **Un appui sur le joystick le réveille** : il redémarre en quelques secondes.
- Il ne s'endort pas tant que la page web est ouverte, que le Bluetooth est connecté ou qu'une écriture attend un tag.
- Autonomie approximative avec 650 mAh :

| Utilisation | Autonomie |
|---|---|
| Allumé, Wi-Fi actif | environ 2 h 30 |
| Allumé, Bluetooth seul | 5 à 6 h |
| En veille | environ une semaine |

Le rétroéclairage de l'écran consomme environ 20 à 40 mA. Baisse la luminosité dans la page (Réglages) pour gagner en autonomie.

  En veille, ce sont surtout la LED rouge du RC522 et les potentiomètres du joystick qui consomment. Pour le garder des semaines, éteins-le avec l'interrupteur, ou dessoude la LED du RC522.

## Carte microSD
Dossier `/rfidk2` sur la carte :
- `bibliotheque.txt` : tes filaments, sauvegardés automatiquement à chaque changement. Une ligne par filament : `nom|code|couleur|poids|fournisseur`.
- `matieres.txt` : « Mes matières ».
- `historique.csv` : toutes les lectures et écritures, avec la date (heure prise sur internet quand le lecteur est connecté à la box). Il s'ouvre dans Excel.

Grâce à la carte, la bibliothèque passe de 40 à **100 filaments** et « Mes matières » de 20 à **50**. Sans carte, le lecteur garde ce qui tient dans sa mémoire, environ 40 filaments.

Dans la page web, rubrique **Batterie et carte SD** :
- Sauvegarder sur la carte ou Recharger depuis la carte. Ce dernier bouton sert par exemple après avoir modifié `bibliotheque.txt` sur le PC.
- Télécharger l'historique (Excel) ou la bibliothèque, et vider l'historique. Ces boutons ne marchent qu'en Wi-Fi.

## Premier démarrage
1. Sans Wi-Fi enregistré, le lecteur crée le réseau **RFID-K2** (mot de passe `rfidk2bobine`).
2. Connecte-toi à ce réseau et ouvre http://192.168.4.1. Dans Réglages, clique sur « Chercher les réseaux », choisis ta box (en 2,4 GHz), tape le mot de passe, puis « Enregistrer et redémarrer ».
3. Le lecteur redémarre. La page est ensuite sur **http://rfid-k2.local**. Pour voir l'adresse IP, la batterie et l'état de la carte SD, pousse le joystick à droite.

## Écran couleur
- Le filament choisi s'affiche en grand, avec une pastille de sa vraie couleur, son nom, sa matière, le nom de la couleur et le poids. Les filaments d'avant et d'après apparaissent en gris au-dessus et en dessous.
- Quand tu poses une bobine, sa couleur s'affiche en grand avec la matière et le poids.
- Après une écriture, un bandeau vert « OK ! » ou rouge « Erreur » apparaît.
- Page web, Réglages :
  - **Luminosité** ;
  - **Type d'écran** : à changer si les couleurs sont inversées (rouge ↔ bleu) ou s'il y a une bande de pixels parasites sur un bord. Essaie onglet noir, puis vert, puis rouge ;
  - **Retourner l'image**, si l'écran est à l'envers.

## Joystick
- Haut / bas : choisir un filament de la bibliothèque. La LED prend sa couleur.
- Appui : écrire ce filament. Tu poses le tag dans les 15 s.
- Appui long (1 s) : passer de la partie K2 à la partie TAGS, et inversement.
- Droite : infos (adresse, Bluetooth, batterie, carte SD, veille).
- Gauche : annuler ou revenir.
- En veille, un appui le réveille.
- Poser une bobine sans rien demander lance la lecture automatique.

Si les directions ne sont pas bonnes : page web, Réglages, Sens du joystick.

## Boîtier (dossier `boitier`)
Le nouveau boîtier mesure **88 × 160 × 36 mm** (coque de 32 mm + façade de 4 mm). Il garde la même forme arrondie, le logo en 2e couleur (avec un liseré autour de l'écran) et le joystick.
- **Coque** (`RFID_K2_coque.stl`) : à imprimer fond sur le plateau, sans support. Colle les 4 aimants dans le fond, **tous dans le même sens**.
- **Façade** : à imprimer face avant sur le plateau. Ouvre `RFID_K2_facade_bicolore.3mf` dans Creality Print et assigne la 2e couleur à « logo_2e_couleur ».
- Les **flancs** portent des repères gravés :
  - à gauche, « CHARGE » (USB-C du TP4056) et « O / I » (interrupteur) ;
  - à droite, « PROG » (USB-C de l'ESP32) et « SD » (fente de la carte, avec une encoche pour l'ongle).
- **Dans la coque**, de haut en bas (voir `docs/implantation_RFID_K2.png`) :
  - la batterie dans son berceau, derrière le RC522 ;
  - à gauche, le TP4056 (prise contre le flanc) et l'interrupteur dans son cadre (colle chaude) ;
  - à droite, l'ESP32 (prise contre le flanc) et le module SD (fente contre le flanc) ;
  - en bas, 2 rangées de WAGO à plat, leviers vers toi. Rangée du haut « 3V3 · GND · MISO », entrées vers le bas. Rangée du bas « SCK · MOSI », entrées vers le haut. Entre les deux, un **couloir de 13 mm** laisse la place d'enfoncer le fil dénudé bien droit.
  - Les petites cartes sont posées sur une cale entre deux guides. Un carré d'adhésif mousse les bloque.
- **RC522, écran et joystick** restent fixés sur la façade, comme avant. Laisse des fils assez longs, environ 8 cm, pour pouvoir poser la façade à côté de la coque ouverte.
- **Écran** : il se pose vitre contre la façade, dans son cadre, avec 4 appuis dans les coins de la carte. Vu de face, la nappe jaune est à **gauche** et les broches à **droite**. Enlève le film de protection (languette verte). Bloque-le avec un point de colle chaude sur le cadre. Soude les fils sur les broches, puis coupe les pattes à environ 3 mm.
- **Vue d'ensemble** : `piece = "implantation"` dans OpenSCAD montre la coque avec tous les composants. C'est utile pour vérifier tes mesures.

## Support mural
- Refait à la taille du nouveau boîtier (96 × 168 mm, 41 mm de profondeur).
- Les côtés s'arrêtent **sous la fente SD**. Les deux prises USB-C, l'interrupteur et la carte SD restent accessibles quand le lecteur est dans le support : tu peux le recharger sans le sortir.
- Impression : dos sur le plateau, sans support. Fixe-le avec 2 vis à tête fraisée Ø4. « HAUT » est gravé au dos.
- 4 aimants face à ceux du boîtier. Teste le sens avant de coller : ils doivent s'attirer.

## Stock des bobines (inventaire)
- **Chaque tag écrit** ajoute la bobine au stock, à l'état « en stock », avec la date. Si le tag avait déjà servi, la bobine est remise à jour.
- **Scanner une bobine** (tag Creality d'origine ou tag écrit par le lecteur) : si elle n'est pas encore dans le stock, **elle n'est pas ajoutée toute seule**. L'écran affiche « Pas en stock », et tu choisis :
  - **appui sur le joystick** → la bobine entre dans le stock (« Ajoutée au stock ! ») ;
  - **joystick à gauche** → elle n'est pas ajoutée ;
  - sur la page web ou Bluetooth, les boutons **« ➕ Ajouter au stock »** ou **« Non »** font la même chose.
  Elle reçoit un nom automatique : celui de ta bibliothèque si le filament et la couleur y sont, sinon « matière + couleur ». Pour faire l'inventaire, pose tes bobines une par une et valide celles que tu veux garder.
- **Changer l'état sur le lecteur** : pose la bobine. Pendant que sa fiche est affichée, pousse le joystick à **droite**. Elle passe de « en stock » à « en service », puis à « vide », puis revient à « en stock ».
- **Page web, rubrique « 📦 Stock des bobines »** :
  - les totaux (en stock, en service, vides) ;
  - un tableau par matière, couleur et poids ;
  - une alerte « à racheter » sous le nombre de bobines que tu choisis ;
  - la liste des bobines une par une : changer l'état ou retirer une bobine ;
  - « Exporter le stock (Excel) », uniquement en Wi-Fi.
- **Lien avec la bibliothèque** : quand une bobine entre dans le stock et que son filament (même matière, même couleur, même poids) n'est pas encore dans la bibliothèque, il y est ajouté automatiquement. Il apparaît alors sur l'écran de démarrage, avec son nombre de bobines en stock. Au démarrage, le lecteur fait aussi cet ajout pour les bobines déjà en stock.
- Le stock est enregistré dans la **mémoire interne du lecteur** (jusqu'à 300 bobines, même sans carte SD). Il est aussi copié sur la carte SD (`/rfidk2/stock.csv`) si elle est présente. « Recharger depuis la carte SD » remplace le stock interne par celui de la carte.

## Mes matières (marques absentes de la liste de la K2)
Dans la page, rubrique « Mes matières » : donne la marque, le nom, la matière de base connue de la K2 et les températures. Le tag reçoit le code de la matière de base.

## Deux parties : Imprimante K2 et Tags divers
- Dans la page, deux onglets « 🧵 Imprimante K2 » et « 🏷️ Tags divers ».
- Sur le lecteur, un appui long (1 s) sur le joystick passe d'une partie à l'autre.
- Tags divers : lire, écrire (texte, lien, réseaux sociaux, Wi-Fi, contact, appel, SMS, e-mail, lieu), copier et effacer.

### Quels tags acheter ?
| Tag | Capacité | Lu par |
|---|---|---|
| NTAG213 | 144 octets | tous les téléphones, iPhone compris |
| NTAG215 | 504 octets | tous les téléphones |
| NTAG216 | 888 octets (contact complet) | tous les téléphones |
| Carte / porte-clés MIFARE Classic 1K | 720 octets | certains Android seulement |

## Bluetooth
Ouvre `rfid_k2_bluetooth.html` dans **Chrome ou Edge** (PC ou Android, pas iPhone). Batterie, veille et sauvegarde SD marchent aussi en Bluetooth.

## Mise à jour
**Tout est automatique** : les nouvelles versions sont publiées dans le dossier `mises_a_jour/` de ce dépôt.
- **Le lecteur** regarde sur GitHub 30 s après son démarrage, puis toutes les 6 h. S'il trouve une version plus récente, il l'installe tout seul quand il ne fait rien (pas pendant l'écriture d'un tag, pas si la batterie est sous 20 %). L'écran affiche « Mise à jour… » avec le pourcentage, puis il redémarre. Le stock et les réglages sont gardés. Réglage : Réglages > « Mettre à jour le lecteur automatiquement ».
- **L'appli** vérifie à chaque ouverture (au plus une fois par heure) et en arrière-plan. Elle propose « Installer » et envoie une notification. La première fois, Android demande d'autoriser « Bobines K2 » à installer des applis.
- Un lecteur avec un ancien programme (avant le 7 déc. 2026, 20 h) ne sait pas se mettre à jour seul : l'appli lui envoie la nouvelle version automatiquement dès qu'elle le voit.

À la main, si besoin : Réglages > « Mettre à jour maintenant depuis GitHub », ou un fichier `.bin` exporté de l'IDE (Croquis > Exporter les binaires compilés, fichier `RFID_K2_Bobines.ino.bin`), ou l'IDE avec le port réseau « rfid-k2 » (mot de passe : n'importe quoi).

## Poids restant et vue grille

- Sur la page, le stock s'affiche en **grille** : une pastille par bobine, l'anneau vert montre ce qu'il reste.
- Touche une bobine : tu règles son **poids restant** avec −100 / −50 / −10 / +10 / +50 / +100, ou avec « Vide » / « Pleine ».
- « ⚖️ Je pèse la bobine » : poids sur la balance − poids d'une bobine vide (à peser une fois, il est retenu).
- À 0 g, la bobine passe en « Vide ». Réécrire un tag remet la bobine pleine.
- **Appli sur le téléphone** : ouvre http://rfid-k2.local, puis menu ⋮ → « Ajouter à l'écran d'accueil » (Android)
  ou bouton Partager → « Sur l'écran d'accueil » (iPhone). Une icône « Bobines » apparaît.


## Menu Carte SD

- **Sur le boîtier** : joystick à droite (écran Infos), puis encore à droite → menu « Carte microSD ».
  Haut / bas pour choisir, appui pour valider, gauche pour revenir :
  Relire la carte · Sauvegarder · Recharger depuis carte · Retour.
- **Sur la page web** (section « Batterie et carte SD ») : bouton « Relire la carte », liste des fichiers,
  ⬇️ télécharger, ✕ supprimer, ⬆️ envoyer un fichier.
- Carte formatée en **FAT32** (32 Go maxi conseillé). Les fichiers du boîtier sont dans le dossier /rfidk2.


## Prix et emplacement

- Dans la fiche d'une bobine : **prix d'achat** (€) et **emplacement** (CFS 1 à 4, porte-bobine externe, étagère, boîte sèche, ou ce que tu veux).
- Case « même prix pour les bobines identiques sans prix » : pratique pour un lot.
- En haut du stock : **valeur du stock** et valeur de ce qu'il reste (selon le poids restant).
- Filtre **Emplacement** pour ne voir que le CFS 2, l'étagère…
- Sur le boîtier, quand tu poses une bobine du stock : son emplacement et les grammes restants s'affichent.
- L'export Excel contient les colonnes Prix et Emplacement.


## Notes, copie, tri et import Excel

- Fiche d'une bobine : **Notes** (80 caractères), et **📑 Copier** pour ajouter un lot identique (bobines sans tag, UID « M… »).
- Bibliothèque : bouton **+📦** pour ajouter au stock une bobine sans tag.
- **Trier par** : matière, restant, prix, date, emplacement.
- **📥 Importer (Excel)** : reprends le fichier exporté, modifie-le dans Excel, enregistre en CSV (point-virgule), puis importe-le.
  Même UID = bobine mise à jour ; ligne sans UID = nouvelle bobine sans tag.

## Domotique et notifications

- **Bibliothèque à installer** (Arduino IDE → Gestionnaire de bibliothèques) : **PubSubClient** de Nick O'Leary.
- **Téléphone** : installe l'appli gratuite **ntfy**, abonne-toi à un sujet (un nom difficile à deviner),
  écris le même sujet sur la page → notification quand une bobine passe sous le seuil (100 g par défaut) ou est vide.
- **MQTT** (Home Assistant, Jeedom…) : rfidk2/etat (compteurs), rfidk2/evenement (ajout, suppression, poids, presque vide, vide),
  rfidk2/dispo. Home Assistant crée les capteurs tout seul.


## Appli Android « Bobines K2 »

- **Lecteur éteint ?** L'appli garde une copie du stock et de la bibliothèque sur le téléphone. On peut modifier
  l'état, le poids, le prix, l'emplacement, les notes, les quantités (+/−) et ajouter ou retirer des filaments ;
  les changements partent tout seuls vers le lecteur dès qu'il est rallumé (bandeau « 📴 Lecteur éteint … en attente »).
  Lire ou écrire un tag, le CFS, la carte SD restent impossibles sans le lecteur.
- La page est rangée dans l'appli ; quand le lecteur a une version plus récente, l'appli la récupère toute seule.

- Installe BobinesK2.apk sur le téléphone (autoriser « sources inconnues » la première fois).
- L'appli trouve le boîtier toute seule sur le Wi-Fi (sinon : taper son adresse IP, affichée sur l'écran Infos).
- Elle affiche la même page que http://rfid-k2.local (stock, écriture des tags, réglages…).
- Notifications « presque vide » / « vide » : l'appli interroge le boîtier toutes les 15 min et à chaque ouverture.
  Seulement sur le Wi-Fi de la maison et quand le boîtier est allumé (pas en veille). Pour être prévenu partout, garder ntfy.
- Exports Excel et fichiers de la carte SD : enregistrés dans « Téléchargements ».


## CFS de la K2

- **Bibliothèque à installer** : **ArduinoJson** (Benoit Blanchon, version 7).
- La K2 est trouvée toute seule sur le réseau (bouton « Chercher la K2 » au besoin ; adresse IP à taper seulement si la recherche échoue). Le boîtier lit le CFS toutes les 60 s (port 9999 de la K2, comme Creality Print).
- Chaque case : matière, couleur, pourcentage restant estimé par la K2 (≈ grammes pour une bobine de 1 kg).
- Option « mettre à jour le stock » : la bobine en service de la même couleur (ou rangée dans cette case) reçoit le reste indiqué.
- Sur le boîtier : joystick à droite (Infos), encore à droite → écran CFS ; appui = relire ; encore à droite → carte SD.
- Réglage Arduino IDE indispensable : Outils › PSRAM › QSPI PSRAM.

## Compiler l'appli Android soi-même
Le plus simple : installer `appli_android/BobinesK2.apk`. Pour la recompiler, ouvrir `appli_android/sources` dans Android Studio. La clé de signature (`app/cle_appli.jks`) n'est pas publiée : en créer une et l'indiquer dans `app/build.gradle`.

## Tags divers : types de contenu
Texte, lien, réseau social, Wi-Fi, contact, appel, SMS, e-mail, lieu, **plusieurs infos sur un même tag**, **événement d'agenda** (Google Agenda),
**fiche objet** (achat, garantie, n° de série, notes, notice), **urgence / ICE**, **itinéraire GPS**, **ouvrir une appli Android**, **raccourci iPhone**.
Longueur : la page indique en direct quels tags peuvent contenir le message (NTAG213 ≈ 130 caractères, NTAG215 ≈ 490, NTAG216 ≈ 870, carte MIFARE ≈ 700 ;
les accents comptent double). Pour plus long : écrire un lien vers une page qui contient tout le texte.
