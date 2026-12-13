// Inhalt der Info-Ausgabe (Konsole "info" und Info-Seite auf dem Display)
// aus EINER Quelle.
#pragma once

#include "vt100.h"

extern vt::Terminal g_term;

// Ruft aus() je Zeile auf. kurz = Fassung fuer das Display (ohne
// Chipdetails, die dort keinen Platz haben).
typedef void (*InfoAusgabe)(const char *zeile, void *ctx);
void infoZeilen(InfoAusgabe aus, void *ctx, bool kurz);

// "angesteckt (nur Strom)", "am Rechner (Konsole offen)", "getrennt ..."
const char *infoUsbZustand();
