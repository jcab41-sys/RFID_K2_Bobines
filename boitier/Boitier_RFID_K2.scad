// ============================================================
//  LECTEUR RFID BOBINES K2 – BOÎTIER SANS FIL – OpenSCAD
//  ESP32-S3 SuperMini + RC522 + écran couleur TFT 1,8" + joystick KY-023
//  + batterie LiPo 650 mAh + chargeur TP4056 USB-C + interrupteur
//  + lecteur microSD + barrettes WAGO 221
// ============================================================
//  Le boîtier se colle sur la K2 (ou dans le support mural) par 4 aimants
//  10 x 3 mm logés dans le fond. Façade, de haut en bas :
//   - zone de lecture RFID (façade amincie à 1,6 mm) + logo bobine/ondes
//   - écran couleur TFT 1,8" 128x160 (ST7735), à l'horizontale
//   - joystick
//  Dans la coque, de haut en bas :
//   - berceau de la batterie (derrière le RC522)
//   - flanc gauche : USB-C de CHARGE (TP4056) + interrupteur
//   - flanc droit  : USB-C de l'ESP32 (programmation) + fente microSD
//   - en bas : 2 rangées de WAGO 221 posés à plat, leviers vers le haut,
//     entrées des fils FACE À FACE, séparées par un couloir de 13 mm :
//     la place pour enfoncer le fil dénudé bien droit.
//     Façade enlevée, on ouvre les leviers et on rebranche sans souder.
//       rangée 1 (entrées vers le bas)  : 3V3 (221-415) | GND (221-415) | MISO (221-413)
//       rangée 2 (entrées vers le haut) : SCK (221-415) | MOSI (221-415)
//  2e couleur : logo bobine + ondes, liseré de l'écran, anneau du joystick.
//
//  Pièces à exporter (changer "piece", F6 puis F7 pour le STL) :
//   "coque", "facade" (déjà retournée), "logo" (2e couleur CFS),
//   "tout" (vue d'ensemble), "implantation" (coque + composants fantômes)
//
//  Cotes reprises de tes projets validés :
//   - RC522 : TES mesures (60,0 x 39,6), connecteur à droite vu de face
//   - écran TFT 1,8" : TES mesures (carte 56,2 x 35, vitre de 12,8 à 51,5 mm du bord côté nappe)
//   - joystick : télécommande CNC (passage Ø28, pions Ø7 à 21 x 27)
//   - interrupteur : TES mesures du micro (corps 11,6 x 5,4, course 3)
//   - chargeur TP4056 USB-C (HW-373) : 28 x 17,5, comme la télécommande CNC
//   - WAGO 221-413 / 221-415 : cotes officielles WAGO
//  Valeurs marquées (*) : PAS mesurées, à vérifier au pied à coulisse
//  avant d'imprimer (épaisseur de la vitre de l'écran : imprime d'abord piece = "test_ecran").
//   - batterie LiPo : TES mesures 43 x 25 x 11 ; module microSD : TES mesures 19,2 x 17,7 x 3,2
// ============================================================

piece = "tout"; // [tout, coque, facade, logo, implantation, test_ecran]

/* [Boîtier] */
H          = 32;     // profondeur de la coque (sans la façade)
L          = 88;     // largeur
Ht         = 160;    // hauteur
rayon      = 18;     // grands arrondis des angles
arrondi_dos = 4;     // arrondi du bord arrière (contre l'imprimante)
paroi      = 2.4;
fond       = 4.0;    // fond épais : les aimants y sont noyés
jeu        = 0.25;

/* [Façade – comme la télécommande CNC] */
epaisseur_couvercle = 4;
arrondi_couvercle   = 3;
h_levre             = 1.75;
ep_levre            = 1.6;

/* [RC522] */
rc_pcb    = [60, 39.6];     // mesurée
rc_rainure = [4, 0.8];
rc_c      = [0, 47];
rc_reste  = 1.6;
rc_jeu    = 0.3;

/* [Écran TFT 1,8" 128x160 – vu de face : nappe jaune à GAUCHE, broches à DROITE] */
tft_pcb    = [56.2, 35.0];     // TES mesures : carte bleue 56,2 x 35,0
tft_aa     = [35.04, 28.03];   // zone affichée d'un 1,8" ST7735 (fiche technique)
// Tes mesures, depuis le bord GAUCHE (côté nappe) : vitre de 12,8 à 51,5 mm,
// bande des broches 5,2 mm à droite. Zone affichée = collée au bord droit de la vitre (~1 mm de cadre)
tft_aa_c   = [30.8, 17.5];     // centre de la zone affichée depuis le bord GAUCHE et le bord du HAUT (recalé de 2 mm après ton test)
tft_fen_marge = 1.0;           // fenêtre un peu plus grande que la zone affichée (rattrape ±1 mm)
tft_fen_ch = 1.2;              // chanfrein extérieur de la fenêtre
tft_vitre  = 2.8;              // (*) épaisseur vitre + cadre blanc au-dessus de la carte
tft_jeu    = 0.3;
tft_cadre  = 1.2;
tft_appui  = 3;                // appuis dans les 4 coins (hors vitre, autour des trous)
tft_c      = [0, -3];          // centre de la FENÊTRE sur la façade

/* [Joystick KY-023 – télécommande CNC] */
joy_entraxe           = [21, 27];
joy_decal_axe         = [1, 1];
joy_pcb               = [26, 34];
d_joystick            = 28;
chanfrein_joystick    = 2.5;
hauteur_pion_joystick = 9;
d_pion_joystick       = 7;
d_vis_joystick        = 2.8;
conge_pion            = 2.5;
joy_axe               = [0, -53];
profondeur_plat = max([for (sx = [-1, 1], sy = [-1, 1])
    d_joystick/2 + d_pion_joystick/2 - norm([sx * joy_entraxe[0]/2 - joy_decal_axe[0], sy * joy_entraxe[1]/2 - joy_decal_axe[1]])]);

/* [Cales communes] */
cale = 1.5;                 // cale sous les cartes (laisse passer les soudures)

/* [ESP32-S3 SuperMini – flanc droit] */
esp_dim  = [22.52, 18];     // USB-C vers la droite
esp_y    = 19;
usb_fente = [12.5, 7];      // passage d'une fiche USB-C surmoulée

/* [Chargeur TP4056 USB-C – flanc gauche] */
tp_dim   = [28, 17.5];      // HW-373 USB-C : longueur x largeur (même module que la télécommande CNC)
tp_y     = 18.75;
tp_usb_z = 3.2;             // (*) axe de la prise au-dessus de la carte

/* [Interrupteur – flanc gauche (mesures du micro)] */
int_corps  = [11.6, 5.4];   // longueur (le long du flanc) x hauteur
int_prof   = 4.2;           // (*) épaisseur du corps (vers l'intérieur)
int_fente  = [6.6, 3.4];    // fente du levier : course 3 + levier 3 + jeu
int_y      = 0;

/* [Module microSD – flanc droit] */
sd_dim   = [19.2, 17.7];    // TES mesures : 19,2 avec le support qui dépasse x 17,7 ; épaisseur 3,2
sd_y     = -5;
sd_fente = [14, 3.4];       // fente pour la carte microSD (11 mm de large)
sd_fente_z = 1.6 + 0.9;     // axe de la fente au-dessus du circuit (module 3,2 mm au total)

/* [Batterie LiPo 650 mAh] */
bat_max  = [43.5, 25.5, 11.5]; // TES mesures : 43 x 25 x 11 mm (+ un peu de marge)
bat_c    = [0, 48];         // derrière le RC522
bat_mur  = 5;               // hauteur des butées

/* [WAGO 221 (cotes officielles)] */
w415 = [30.0, 18.6, 8.4];   // largeur x profondeur x hauteur
w413 = [18.8, 18.6, 8.4];
w_jeu = 0.3;
w_sep = 1.2;                // cloisons
w_mur = 4;                  // hauteur des cloisons
rang1_dos = -19.8;          // haut de la cloison arrière de la rangée 1
couloir   = 13;             // espace libre entre les deux rangées (pour enfoncer les fils)

/* [Aimants 10 x 3] */
aim_d   = 10.3;
aim_p   = 3.0;
aim_pos = [[-26, 49], [26, 49], [-26, -46], [26, -46]];

/* [Vis M3 fraisées] */
colonnes       = [[0, 72], [-37.6, 34], [37.6, 34], [-36.5, -58], [36.5, -58]];
d_pilier       = 8;
d_pretrou_m3   = 2.8;
vis_trou_couv  = 3.4;
vis_tete       = 6.5;

/* [Vue implantation] */
fantomes_facade = true;     // montrer aussi RC522 / OLED / joystick

/* [Logo] */
texte_prof = 0.6;

$fa = 6; $fs = 0.5;
eps = 0.01;

// ============================================================
module contour() { offset(r = rayon) square([L - 2*rayon, Ht - 2*rayon], center = true); }
module contour_retrait(d) { offset(r = -d) contour(); }

function pions(axe) = let (c = axe - joy_decal_axe)
    [for (sx = [-1, 1], sy = [-1, 1]) [c[0] + sx * joy_entraxe[0]/2, c[1] + sy * joy_entraxe[1]/2]];
// centre de la carte (vue de face) : la fenêtre tombe sur la zone affichée
tft_pcb_c = [tft_c[0] + tft_pcb[0]/2 - tft_aa_c[0], tft_c[1] - tft_pcb[1]/2 + tft_aa_c[1]];
tft_fen = [tft_aa[0] + 2*tft_fen_marge, tft_aa[1] + 2*tft_fen_marge];
module cadre_tft() {
    i = [tft_pcb[0] + 2*tft_jeu, tft_pcb[1] + 2*tft_jeu];
    h = tft_vitre + 1.6 + 1.2;
    translate([tft_pcb_c[0], tft_pcb_c[1], -h]) {
        difference() {
            linear_extrude(h + eps) square([i[0] + 2*tft_cadre, i[1] + 2*tft_cadre], center = true);
            translate([0, 0, -1]) linear_extrude(h + 2) square(i, center = true);
            // sortie des fils côté broches (à droite)
            translate([i[0]/2, 0, -1]) linear_extrude(h - tft_vitre + 1) square([6, 26], center = true);
        }
        // appuis dans les coins : la carte appuie dessus, la vitre touche presque la façade
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * (i[0]/2 - tft_appui/2), sy * (i[1]/2 - tft_appui/2), h - tft_vitre])
                linear_extrude(tft_vitre + eps) square(tft_appui, center = true);
    }
}

// ============================================================
//  POSITIONS CALCULÉES
// ============================================================
xi = L/2 - paroi;                               // face intérieure des flancs
esp_x0 = xi - 0.3;                              // bord USB de l'ESP contre le flanc droit
usb_z  = fond + cale + 1.6 + 1.6;               // axe USB-C de l'ESP
tp_x0  = -xi + 0.3;                             // bord USB du TP4056 contre le flanc gauche
tp_z   = fond + cale + 1.6 + tp_usb_z/2;        // axe USB-C du TP4056
sd_x0  = xi - 0.3;                              // bord « carte » du module SD contre le flanc droit
sd_z   = fond + cale + sd_fente_z;
int_z  = fond + int_corps[1]/2 + 0.2;

// liste des WAGO : [x gauche, y des entrées, taille, sens (+1 entrées vers le haut, -1 vers le bas)]
function rangee(y, tailles, x0, sens) =
    [for (i = [0 : len(tailles) - 1])
        [x0 + sum_l(tailles, i) + i * (w_sep), y, tailles[i], sens]];
function sum_l(t, n) = n == 0 ? 0 : t[n-1][0] + 2*w_jeu + sum_l(t, n - 1);
r1_t = [w415, w415, w413];
r2_t = [w415, w415];
function largeur(t) = sum_l(t, len(t)) + (len(t) - 1) * w_sep;
rang1_y = rang1_dos - w_sep - (w415[1] + w_jeu);     // entrées de la rangée 1 (vers le bas)
rang2_y = rang1_y - couloir;                           // entrées de la rangée 2 (vers le haut)
wagos = concat(rangee(rang1_y, r1_t, -largeur(r1_t)/2, -1),
               rangee(rang2_y, r2_t, -largeur(r2_t)/2,  1));
noms_wago = ["3V3", "GND", "MISO", "SCK", "MOSI"];

// ============================================================
//  COQUE (fond = face collée contre l'imprimante)
// ============================================================
module volume_arrondi(h) {
    n = 6;
    for (i = [0 : n - 1]) {
        z0 = i * arrondi_dos / n; z1 = (i + 1) * arrondi_dos / n; zm = (z0 + z1) / 2;
        retrait = arrondi_dos - sqrt(pow(arrondi_dos, 2) - pow(arrondi_dos - zm, 2));
        translate([0, 0, z0]) linear_extrude(z1 - z0 + eps) contour_retrait(retrait);
    }
    translate([0, 0, arrondi_dos]) linear_extrude(h - arrondi_dos) contour();
}

// cale + guides latéraux pour une petite carte posée à plat
// (bord = côté prise, contre le flanc ; dir = +1 flanc droit, -1 flanc gauche)
module berceau_carte(bord_x, cy, dim, dir) {
    cx = bord_x - dir * dim[0]/2;
    translate([cx, cy, fond - eps]) {
        translate([0, 0, cale/2]) cube([dim[0] - 4, dim[1] - 4, cale + eps], center = true);
        for (s = [-1, 1]) translate([-dir * 2, s * (dim[1]/2 + 0.3 + 0.6), 2.5])
            cube([dim[0] - 6, 1.2, 5], center = true);
    }
}

// passage oblong dans un flanc (y, z) – dir = +1 droit, -1 gauche
module fente_flanc(dir, y, z, f) {
    translate([dir * (L/2 - paroi/2), y, z]) rotate([90, 0, 90])
        linear_extrude(paroi * 4, center = true)
            hull() for (s = [-1, 1]) translate([s * (f[0] - f[1])/2, 0]) circle(d = f[1]);
}

module berceau_batterie() {
    b = [bat_max[0] + 0.6, bat_max[1] + 0.6];
    translate([bat_c[0], bat_c[1], fond - eps]) {
        for (s = [-1, 1]) translate([0, s * (b[1]/2 + 0.6), bat_mur/2])
            difference() {
                cube([40, 1.2, bat_mur], center = true);
                translate([0, 0, bat_mur/2]) cube([10, 2, 3], center = true);  // passage des fils
            }
        for (s = [-1, 1]) translate([s * (b[0]/2 + 0.6), 0, bat_mur/2]) cube([1.2, 10, bat_mur], center = true);
    }
}

module porte_wago() {
    for (w = wagos) {
        x0 = w[0]; ye = w[1]; t = w[2]; s = w[3];
        lx = t[0] + 2*w_jeu; ly = t[1] + w_jeu;
        // repère local : y = 0 aux entrées, le corps du WAGO vers -y
        translate([0, ye, fond - eps]) mirror([0, s < 0 ? 1 : 0, 0]) {
            translate([x0 - w_sep, -ly - w_sep, 0]) cube([lx + 2*w_sep, w_sep, w_mur]);             // dos
            for (xx = [x0 - w_sep, x0 + lx]) translate([xx, -ly - w_sep, 0]) cube([w_sep, ly * 0.7 + w_sep, w_mur]);  // joues
        }
    }
}

// butées du RC522 (derrière la carte, sur ses bords gauche/droit)
rc_butees = [for (sx = [-1, 1], dy = [-13.75, 13.75]) [sx * 28, rc_c[1] + dy]];

module coque() {
    difference() {
        union() {
            difference() {
                volume_arrondi(H);
                translate([0, 0, fond]) linear_extrude(H) contour_retrait(paroi);
            }
            intersection() {
                for (c = colonnes) translate([c[0], c[1], 0]) cylinder(d = d_pilier, h = H);
                linear_extrude(H) contour_retrait(0.5);
            }
            berceau_carte(esp_x0, esp_y, esp_dim, 1);
            berceau_carte(tp_x0, tp_y, tp_dim, -1);
            berceau_carte(sd_x0, sd_y, sd_dim, 1);
            berceau_batterie();
            porte_wago();
            // cadre de l'interrupteur (collé à la colle chaude)
            translate([-xi, int_y, fond - eps]) for (s = [-1, 1])
                translate([0, s * (int_corps[0]/2 + 0.2 + 0.6) - 0.6, 0]) cube([int_prof + 1, 1.2, int_corps[1] + 1.5]);
            for (b = rc_butees) translate([b[0], b[1], 0])
                cylinder(d = 4, h = H + epaisseur_couvercle - rc_reste - 1.6 - 0.4);
        }
        for (c = colonnes) translate([c[0], c[1], fond + 1]) cylinder(d = d_pretrou_m3, h = H);
        for (a = aim_pos) translate([a[0], a[1], -eps]) cylinder(d = aim_d, h = aim_p + eps);
        fente_flanc( 1, esp_y, usb_z, usb_fente);               // USB-C ESP32 (programmation)
        fente_flanc(-1, tp_y,  tp_z,  usb_fente);               // USB-C TP4056 (charge)
        fente_flanc( 1, sd_y,  sd_z,  sd_fente);                // carte microSD
        fente_flanc(-1, int_y, int_z, int_fente);               // levier de l'interrupteur
        // encoche pour l'ongle sous la fente SD
        translate([L/2 + 2.6, sd_y, sd_z]) scale([1, 1.6, 1]) sphere(r = 4);
        // repères gravés sur les flancs
        repere( 1, esp_y, usb_z + 7, "PROG");
        repere(-1, tp_y,  tp_z + 7,  "CHARGE");
        repere(-1, int_y, int_z + 6, "O / I");
        repere( 1, sd_y,  sd_z + 6,  "SD");
    }
}
module repere(dir, y, z, t) {
    translate([dir * (L/2 - 0.5 + eps), y, z]) rotate([90, 0, dir * 90])
        linear_extrude(1) text(t, size = 3.2, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
}

// ============================================================
//  FAÇADE (z = 0 sous la plaque, dessus à z = 4)
// ============================================================
module plaque() {
    e = epaisseur_couvercle; R = arrondi_couvercle;
    linear_extrude(e - R + eps) contour();
    for (a = [0 : 15 : 75])
        translate([0, 0, e - R + R * sin(a)])
            linear_extrude(R * (sin(a + 15) - sin(a)) + eps)
                contour_retrait(R - R * cos(a + 15));
    translate([0, 0, -h_levre])
        difference() {
            linear_extrude(h_levre + eps) contour_retrait(paroi + jeu);
            translate([0, 0, -1]) linear_extrude(h_levre + 2) contour_retrait(paroi + jeu + ep_levre);
            for (c = colonnes) translate([c[0], c[1], -1]) cylinder(d = d_pilier + 1.2, h = h_levre + 2);
        }
}

module fenetre_2d(d) { offset(r = 1.5 + d) offset(delta = -1.5) square(tft_fen, center = true); }

module logo_2d() {
    translate([rc_c[0] - 10, rc_c[1]]) {
        difference() {
            circle(r = 13);
            circle(r = 2.8);
            for (a = [90, 210, 330]) rotate(a) translate([7.6, 0]) circle(r = 3.2);
            difference() { circle(r = 11.4); circle(r = 10.4); }
        }
    }
    translate([rc_c[0] + 5.5, rc_c[1]])
        for (r = [5.5, 10.5, 15.5]) intersection() {
            difference() { circle(r = r + 1.8); circle(r = r); }
            polygon([[0, 0], [30, -22], [30, 22]]);
        }
    translate([tft_c[0], tft_c[1]]) difference() { fenetre_2d(tft_fen_ch + 2.6); fenetre_2d(tft_fen_ch + 1.4); }
    translate(joy_axe) difference() { circle(r = d_joystick/2 + chanfrein_joystick + 2.6); circle(r = d_joystick/2 + chanfrein_joystick + 1.2); }
}
module logo_volume() { translate([0, 0, epaisseur_couvercle - texte_prof]) linear_extrude(texte_prof + 1) logo_2d(); }

module pions_joystick() {
    for (p = pions(joy_axe))
        translate([p[0], p[1], -h_levre - hauteur_pion_joystick])
            cylinder(h = hauteur_pion_joystick + h_levre + 0.1, d = d_pion_joystick);
}
module passage_joystick() {
    e = epaisseur_couvercle;
    translate([joy_axe[0], joy_axe[1], 0]) {
        translate([0, 0, -h_levre - hauteur_pion_joystick - 2])
            cylinder(h = e + h_levre + hauteur_pion_joystick + 4, d = d_joystick);
        translate([0, 0, e - chanfrein_joystick])
            cylinder(h = chanfrein_joystick + 0.1, d1 = d_joystick, d2 = d_joystick + 2 * chanfrein_joystick);
        translate([0, 0, -h_levre - 0.1])
            cylinder(h = chanfrein_joystick + 0.1, d1 = d_joystick + 2 * chanfrein_joystick, d2 = d_joystick);
    }
}

module facade_brute() {
    e = epaisseur_couvercle;
    difference() {
        union() {
            difference() {
                union() { plaque(); cadre_tft(); }
                passage_joystick();
            }
            difference() {
                union() {
                    pions_joystick();
                    for (p = pions(joy_axe)) translate([p[0], p[1], 0]) {
                        translate([0, 0, -conge_pion])
                            cylinder(h = conge_pion + eps, d1 = d_pion_joystick, d2 = d_pion_joystick + 2 * conge_pion);
                        cylinder(h = chanfrein_joystick - h_levre + 0.05, d = d_pion_joystick + 2 * conge_pion);
                    }
                }
                translate([joy_axe[0], joy_axe[1], -h_levre - hauteur_pion_joystick - 2])
                    cylinder(h = epaisseur_couvercle + h_levre + hauteur_pion_joystick + 4, d = d_joystick);
                for (p = pions(joy_axe))
                    translate([p[0], p[1], -h_levre - hauteur_pion_joystick - 1])
                        rotate([0, 0, atan2(joy_axe[1] - p[1], joy_axe[0] - p[0])])
                            translate([d_pion_joystick/2 - profondeur_plat, -10, 0])
                                cube([20, 20, h_levre + hauteur_pion_joystick + 1 + chanfrein_joystick]);
            }
        }
        for (p = pions(joy_axe))
            translate([p[0], p[1], -h_levre - hauteur_pion_joystick - 1])
                cylinder(h = hauteur_pion_joystick + 1, d = d_vis_joystick);
        translate([rc_c[0], rc_c[1], -1])
            linear_extrude(1 + e - rc_reste) square([rc_pcb[0] + 2*rc_jeu, rc_pcb[1] + 2*rc_jeu], center = true);
        translate([rc_c[0] + rc_pcb[0]/2 + rc_jeu - rc_rainure[0]/2, rc_c[1], e - rc_reste - eps])
            linear_extrude(rc_rainure[1] + eps) square([rc_rainure[0], rc_pcb[1] + 2*rc_jeu], center = true);
        translate([tft_c[0], tft_c[1], 0]) {
            translate([0, 0, -1]) linear_extrude(e + 2) fenetre_2d(0);
            hull() {
                translate([0, 0, e - tft_fen_ch]) linear_extrude(eps) fenetre_2d(0);
                translate([0, 0, e + eps]) linear_extrude(0.5) fenetre_2d(tft_fen_ch);
            }
        }
        for (c = colonnes) translate([c[0], c[1], 0]) {
            translate([0, 0, -h_levre - 1]) cylinder(d = vis_trou_couv, h = e + h_levre + 2);
            translate([0, 0, e - (vis_tete - vis_trou_couv)/2])
                cylinder(d1 = vis_trou_couv, d2 = vis_tete, h = (vis_tete - vis_trou_couv)/2 + eps);
        }
    }
}

module facade() { difference()   { facade_brute(); logo_volume(); } }
module logo()   { intersection() { facade_brute(); logo_volume(); } }
module a_plat() { translate([0, 0, epaisseur_couvercle]) rotate([0, 180, 0]) children(); }

// ============================================================
//  COMPOSANTS FANTÔMES (contrôle d'encombrement, ne s'impriment pas)
// ============================================================
module composants() {
    // batterie au maximum du berceau
    color("royalblue") translate([bat_c[0], bat_c[1], fond + bat_max[2]/2]) cube(bat_max, center = true);
    // ESP32
    color("black") translate([esp_x0 - esp_dim[0]/2, esp_y, fond + cale + 0.8]) cube([esp_dim[0], esp_dim[1], 1.6], center = true);
    color("silver") translate([esp_x0 - 3.5, esp_y, usb_z]) cube([7.5, 9, 3.2], center = true);
    // TP4056
    color("navy") translate([tp_x0 + tp_dim[0]/2, tp_y, fond + cale + 0.8]) cube([tp_dim[0], tp_dim[1], 1.6], center = true);
    color("silver") translate([tp_x0 + 3.5, tp_y, tp_z]) cube([7.5, 9, 3.2], center = true);
    // module SD
    color("darkgreen") translate([sd_x0 - sd_dim[0]/2, sd_y, fond + cale + 0.8]) cube([sd_dim[0], sd_dim[1], 1.6], center = true);
    color("silver") translate([sd_x0 - 7.5, sd_y, fond + cale + 1.6 + 0.8]) cube([15, 14, 1.6], center = true);
    // interrupteur
    color("dimgray") translate([-xi + int_prof/2, int_y, int_z]) cube([int_prof, int_corps[0], int_corps[1]], center = true);
    // WAGO
    for (i = [0 : len(wagos) - 1]) let (w = wagos[i], t = w[2])
        translate([0, w[1], fond]) mirror([0, w[3] < 0 ? 1 : 0, 0]) translate([w[0] + w_jeu, -t[1], 0]) {
            color([0.85, 0.85, 0.85]) cube(t);
            color("orange") translate([1, 2, t[2]]) cube([t[0] - 2, t[1] - 6, 1]);
        }
    // RC522, OLED, joystick (accrochés à la façade)
    if (fantomes_facade) translate([0, 0, H]) {
        color("steelblue") translate([rc_c[0], rc_c[1], epaisseur_couvercle - rc_reste - 0.8]) cube([rc_pcb[0], rc_pcb[1], 1.6], center = true);
        color("steelblue") translate([rc_c[0], rc_c[1], epaisseur_couvercle - rc_reste - 1.6 - 2]) cube([20, 20, 4], center = true);
        color("midnightblue") translate([tft_pcb_c[0], tft_pcb_c[1], -tft_vitre - 0.8]) cube([tft_pcb[0], tft_pcb[1], 1.6], center = true);
        // barrette de broches (à gauche, vers l'arrière) : couper les pattes à ~3 mm après soudure
        color("dimgray") translate([tft_pcb_c[0] + tft_pcb[0]/2 - 2.6, tft_pcb_c[1], -tft_vitre - 1.6 - 4]) cube([2.6, 21, 8], center = true);
        color("darkred") translate([joy_axe[0] - joy_decal_axe[0], joy_axe[1] - joy_decal_axe[1], -h_levre - hauteur_pion_joystick - 0.8 - 2])
            cube([joy_pcb[0], joy_pcb[1], 1.6 + 4], center = true);
    }
}

// ---------------- contrôles ----------------
echo(str("Dessous de la carte du joystick à Z = ", H - h_levre - hauteur_pion_joystick - 1.6,
         " ; haut des WAGO à Z = ", fond + w415[2],
         " ; rangée 1 largeur = ", largeur(r1_t), " / intérieur = ", L - 2*paroi,
         " ; entrées rangée 1 y = ", rang1_y, " ; rangée 2 y = ", rang2_y,
         " ; carte écran centre = ", tft_pcb_c));

// ============================================================
if (piece == "coque")             coque();
else if (piece == "facade")       a_plat() facade();
else if (piece == "logo")         a_plat() logo();
else if (piece == "aucun")        { }
// petit morceau de façade autour de l'écran, à imprimer en 15 min pour vérifier la fenêtre
else if (piece == "test_ecran")   a_plat() intersection() {
    facade();
    translate([tft_pcb_c[0], tft_pcb_c[1], -20]) linear_extrude(40) square([tft_pcb[0] + 10, tft_pcb[1] + 10], center = true);
}
else if (piece == "implantation") { color([0.35, 0.37, 0.4]) coque(); composants(); }
else {
    color("dimgray") coque();
    translate([0, 0, H + 0.5]) { color("orange") facade(); color("black") logo(); }
}
