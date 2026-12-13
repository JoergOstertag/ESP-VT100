// Weboberflaeche: Startseite, /info, /wifi (Einrichtung, auch im Captive
// Portal), /update (Firmware im Browser), /ringlog (Meldungen) und die
// gemeinsame JSON-API /api/v1. Bausteine aus ~/bin/claude/esp/global;
// Vorlage war MultiIO-UNO-Demo-Board (src/web.cpp).
#pragma once

void webBegin();
void webLoop();
