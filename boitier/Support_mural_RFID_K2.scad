// ============================================================
//  SUPPORT MURAL – LECTEUR RFID BOBINES K2 – OpenSCAD
// ============================================================
//  Berceau vissé au mur : le lecteur s'y glisse par le haut.
//   - côtés + bas qui épousent la forme du boîtier, petite lèvre devant
//     (la face avant reste libre : écran, joystick, zone de lecture)
//   - haut ouvert : on attrape le lecteur avec les doigts
//   - côtés arrêtés sous la fente microSD (bouts arrondis) + congé intérieur
//     -> USB-C de charge, interrupteur, carte SD et USB-C restent accessibles
//   - 4 aimants 10 x 3 face aux aimants du boîtier (attention au sens !)
//   - 2 vis à tête fraisée Ø4 pour le mur (cachées derrière le lecteur)
//  Impression : dos sur le plateau, sans support (lèvre chanfreinée à 45°).
// ============================================================

/* [Boîtier du lecteur (ne pas changer)] */
L      = 88;
Ht     = 160;
rayon  = 18;
prof   = 36;        // coque 32 + façade 4
aim_pos = [[-26, 49], [26, 49], [-26, -46], [26, -46]];
// Sur les flancs du boîtier, entre y = -13 et y = +30 : USB-C de charge,
// interrupteur, fente microSD et USB-C de programmation -> côtés du support
// arrêtés en dessous, tout reste accessible quand le lecteur est posé.

/* [Support] */
dos      = 3;       // épaisseur du dos
paroi    = 3.6;     // parois épaisses (9 lignes de 0,4)
jeu      = 0.4;     // jeu autour du boîtier
levre    = 2.5;     // lèvre devant (recouvre le bord arrondi de la façade)
ep_levre = 2;
haut_cotes = -20;   // les côtés s'arrêtent sous la fente microSD (au-dessus : tout est libre)
arrondi_bout = 6;   // bout des côtés arrondi
conge    = 2;            // congé intérieur au pied des parois
aim_d = 10.3; aim_p = 2.6;
vis_mur = [[0, 25], [0, -62]];
vis_d = 4.5; vis_tete = 8.5;

$fa = 4; $fs = 0.5;
eps = 0.01;

module contour(d = 0) { offset(r = rayon + d) square([L - 2*rayon, Ht - 2*rayon], center = true); }

// zone gardée pour les côtés : sous y = haut_cotes, bout arrondi
H_tot = dos + prof + jeu + ep_levre;
module zone_cotes() {
    // profil dans le plan (y, z), extrudé sur toute la largeur
    multmatrix([[0, 0, 1, -100], [1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 0, 1]])
        linear_extrude(200) offset(r = arrondi_bout) offset(delta = -arrondi_bout)
            polygon([[-200, -20], [haut_cotes, -20], [haut_cotes, H_tot], [-200, H_tot]]);
}

module support() {
    difference() {
        union() {
            // dos (toute la surface du boîtier)
            linear_extrude(dos) contour(jeu + paroi);
            // côtés + bas
            intersection() {
                linear_extrude(H_tot) difference() { contour(jeu + paroi); contour(jeu); }
                zone_cotes();
            }
            // lèvre devant, chanfreinée dessous (imprimable sans support)
            intersection() {
                translate([0, 0, dos + prof + jeu]) difference() {
                    linear_extrude(ep_levre) contour(jeu + paroi);
                    hull() {
                        translate([0, 0, -eps]) linear_extrude(eps) contour(jeu);
                        translate([0, 0, levre]) linear_extrude(eps) contour(jeu - levre);
                    }
                    translate([0, 0, -1]) linear_extrude(ep_levre + 2) contour(jeu - levre);
                }
                zone_cotes();
            }
            // congé intérieur au pied des parois (passe sous l'arrondi du dos du boîtier)
            intersection() {
                difference() {
                    linear_extrude(dos + conge) contour(jeu + paroi);
                    hull() {
                        translate([0, 0, dos]) linear_extrude(eps) contour(jeu - conge);
                        translate([0, 0, dos + conge]) linear_extrude(eps) contour(jeu);
                    }
                    translate([0, 0, dos + conge - eps]) linear_extrude(10) contour(jeu);
                    linear_extrude(dos + eps) contour(jeu - conge - 1);
                }
                zone_cotes();
            }
        }
        // aimants (face avant du dos, côté boîtier)
        for (a = aim_pos) translate([a[0], a[1], dos - aim_p]) cylinder(d = aim_d, h = aim_p + eps);
        // vis murales fraisées
        for (v = vis_mur) translate([v[0], v[1], -eps]) {
            cylinder(d = vis_d, h = dos + 1);
            translate([0, 0, dos - (vis_tete - vis_d)/2]) cylinder(d1 = vis_d, d2 = vis_tete, h = (vis_tete - vis_d)/2 + 2*eps);
        }
        // repère du haut (gravé au dos)
        translate([0, 66, -eps]) mirror([1, 0, 0]) linear_extrude(0.6) text("HAUT", size = 6, halign = "center", valign = "center");
    }
}

support();
