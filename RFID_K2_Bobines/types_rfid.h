// Types utilisés dans les en-têtes de fonctions.
// Ils doivent être connus avant les prototypes que l'IDE Arduino ajoute en haut du programme.
#pragma once
#include <Arduino.h>
enum JobKind { JOB_K2, JOB_NREAD, JOB_NWRITE, JOB_NERASE };
enum Screen { SCR_MAIN, SCR_ARMED, SCR_RESULT, SCR_TAG, SCR_INFO, SCR_TAGX, SCR_SD, SCR_CFS };
struct Bob { String uid, f, c, l, v, n, d, p, e, o; uint8_t st = 0; int g = -1; };   // g = grammes restants (-1 = pleine), p = prix (€), e = emplacement, o = notes
struct Fil { String n, f, c, l, v; };          // filament de la bibliothèque
struct CfsCase { String nom, couleur, type, fil; int pct = -1, metres = -1; bool sel = false, present = false; };   // une case du CFS de la K2
