// WLAN, Hotspot mit Captive Portal, WPS, mDNS, Reverse-DNS und OTA.
//
// Zugangsdaten stehen NIE im Quelltext oder im Firmware-Abbild: sie liegen
// im NVS und kommen ueber den Konsolenbefehl "wifi", die Einrichtungsseite
// /wifi (auch im Captive Portal des eigenen Hotspots) oder WPS am Router.
// Dazu eine Liste weiterer Accesspoints. Aufbau im Hintergrund, Portal,
// WPS, OTA, Reverse-DNS und Zugangsregel kommen aus der gemeinsamen
// Bibliothek (~/bin/claude/esp/global, emb_*); Vorlage war
// MultiIO-UNO-Demo-Board (src/net.cpp).
#pragma once

#include <Arduino.h>

class EmbWifiKnown;

#ifndef GERAETE_NAME
#define GERAETE_NAME "esp-terminal"  // mDNS-Name und Hotspot-Praefix
#endif

void netBegin();  // gespeicherte Daten laden, Aufbau im Hintergrund starten
void netLoop();   // Aufbau, Captive-Portal-DNS, OTA

bool netIstVerbunden();
bool netIstHotspot();
bool netIstEingerichtet();  // Hauptnetz oder weitere Accesspoints gespeichert
String netSsid();           // verbundenes Netz bzw. Hotspot-Name
String netIp();             // "" = keine
String netHostname();       // <name>.local
int netRssi();              // dBm, 0 = keine Station
int netKanal();
String netDnsStatus();         // PTR-Name oder warum es keinen gibt
String netGespeicherteSsid();  // "" = nichts im NVS
String netLetzterFehler();     // warum der Aufbau scheiterte, "" = nie
bool netOtaMitPasswort();
bool netOtaLaeuft();
const char *netWebPasswort();  // "" = beim Build keines gefunden
const char *netApiPasswort();  // JSON-API, gemeinsames Passwort aller Projekte
bool netHotspotMitPasswort();
// Passwort des Netzes, das gerade gilt (Hotspot oder verbundenes) fuer den
// QR-Code auf dem Display; "" = offen oder unbekannt.
String netQrPasswort();

const char *netPasswortProblem(const String &pw);  // nullptr = WPA-tauglich
bool netZugangSpeichern(const String &ssid, const String &passwort, const char **grund = nullptr);
void netVergessen();
EmbWifiKnown &netBekannte();
void netBekannteGeaendert();  // nach hinzufuegen/loeschen (Verbindung bleibt)
bool netWpsStarten(String &fehler);
const char *netWpsStatus();
void netHotspotStarten();
