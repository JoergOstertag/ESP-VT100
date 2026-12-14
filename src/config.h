// Board- und Vorgabewerte des VT100-Terminals. Alle Pins sind per
// "-D NAME=wert" in platformio.ini ueberschreibbar.
#pragma once

#define FW_NAME "ESP-VT100"
// Bei jeder Aenderung zusammen mit CHANGES.txt hochzaehlen.
#define FW_VERSION "0.4.0"

#if defined(BOARD_ESP32S3_JC3248W535C)
#define BOARD_NAME "Sunton/Guition JC3248W535C (ESP32-S3, 3.5\" 320x480 QSPI, Touch AXS15231B)"

// Display (QSPI, AXS15231B) -- dieselbe Belegung wie in kangoo-display,
// dort am Geraet im Betrieb.
#ifndef QSPI_CS_PIN
#define QSPI_CS_PIN 45
#endif
#define QSPI_SCK_PIN 47
#define QSPI_D0_PIN 21
#define QSPI_D1_PIN 48
#define QSPI_D2_PIN 40
#define QSPI_D3_PIN 39
#ifndef LCD_BL_PIN
#define LCD_BL_PIN 1
#endif
// Touch-Controller im AXS15231B, I2C-Adresse 0x3B
#define TOUCH_SDA_PIN 4
#define TOUCH_SCL_PIN 8
#define BOOT_BUTTON_PIN 0

// Serielle Schnittstelle des Terminals: UART-Stecker des Boards
// (U0RXD/U0TXD). Die Konsole laeuft ueber natives USB, die beiden Pins sind
// damit frei. NICHT AM BOARD GEPRUEFT -- Belegung aus den Community-Angaben
// zum Board, siehe README "UART-Anschluss".
#ifndef VT_UART_RX_PIN
#define VT_UART_RX_PIN 44
#endif
#ifndef VT_UART_TX_PIN
#define VT_UART_TX_PIN 43
#endif

// Panel: nativ 320x480, per Canvas-Rotation auf 480x320 (Querformat)
#define LCD_WIDTH 480
#define LCD_HEIGHT 320
#else
#error "Kein Board gewaehlt (-D BOARD_ESP32S3_JC3248W535C in platformio.ini)"
#endif

// Terminal: 80 Spalten x 6 px = 480 px. Zeilen 24 (13 px hoch) bis 40 (8 px).
#define VT_SPALTEN 80
#define VT_ZEILEN_VORGABE 24
#define VT_BAUD_VORGABE 115200UL
// Erlaubte Baudraten (Konsole und Laden aus dem NVS). 0 darf nie an
// HardwareSerial::begin() gehen: das startet die automatische Erkennung.
#define VT_BAUD_MIN 300UL
#define VT_BAUD_MAX 2000000UL
// Empfangspuffer des UART: muss die Zeit eines Bildaufbaus (rund 20 ms fuer
// 300 KB ueber QSPI) bei der hoechsten Baudrate ueberbruecken.
#define VT_UART_PUFFER 16384

// Mindestabstand zwischen zwei Bilduebertragungen und Cursor-Blinktakt
#define VT_FLUSH_MS 25
#define VT_CURSOR_BLINK_MS 500
// Sichtbare Klingel (BEL): so lange wird der Rand hervorgehoben
#define VT_KLINGEL_MS 120

// Beleuchtung (LEDC, Kern 2.0.17: Kanal-API)
#define BL_PWM_KANAL 0
#define BL_PWM_HZ 5000
#define BL_PWM_BITS 8
#define BL_VORGABE_PROZENT 100

#define TOUCH_POLL_MS 30

// Netz (WLAN, Konfigurationsseite, Telnet)
// Name im Netz: http://esp-vt100.local/ (mDNS) und DHCP-Hostname
#define NETZ_HOSTNAME "esp-vt100"
// Zugangspunkt, wenn kein WLAN eingetragen ist oder die Verbindung nicht
// zustande kommt: SSID "ESP-VT100-xxxx" (xxxx aus der MAC-Adresse)
#define NETZ_AP_PRAEFIX "ESP-VT100-"
// So lange wird auf das eingetragene WLAN gewartet, bevor zusaetzlich der
// Zugangspunkt aufgeht (das WLAN wird weiter versucht)
#define NETZ_STA_WARTEN_MS 20000UL
#define NETZ_WEB_PORT 80
#define TELNET_PORT_VORGABE 23
// Verbindungsaufbau (laeuft in eigenem Task, blockiert die Anzeige nicht)
#define TELNET_TIMEOUT_MS 5000
// Automatisches Wiederverbinden: erst nach 5 s, dann doppelt so lange bis
// hoechstens 2 min
#define TELNET_WIEDER_MIN_MS 5000UL
#define TELNET_WIEDER_MAX_MS 120000UL
