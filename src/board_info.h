// Pinbelegung als EINE Tabelle fuer Startmeldung, Konsole (info), die
// Info-Seite auf dem Display, /info und /api/v1/state (Format emb_pins.h).
#pragma once

#include <emb_pins.h>

#include "config.h"

static const EmbPin BOARD_PINS[] = {
    {"Terminal UART RX", VT_UART_RX_PIN, nullptr},
    {"Terminal UART TX", VT_UART_TX_PIN, nullptr},
    {"Display QSPI CS", QSPI_CS_PIN, nullptr},
    {"Display QSPI SCK", QSPI_SCK_PIN, nullptr},
    {"Display QSPI D0", QSPI_D0_PIN, nullptr},
    {"Display QSPI D1", QSPI_D1_PIN, nullptr},
    {"Display QSPI D2", QSPI_D2_PIN, nullptr},
    {"Display QSPI D3", QSPI_D3_PIN, nullptr},
    {"Beleuchtung PWM", LCD_BL_PIN, nullptr},
    {"Touch I2C SDA", TOUCH_SDA_PIN, nullptr},
    {"Touch I2C SCL", TOUCH_SCL_PIN, nullptr},
    {"BOOT-Taster", BOOT_BUTTON_PIN, nullptr},
};
static const int BOARD_PIN_ANZAHL = sizeof(BOARD_PINS) / sizeof(BOARD_PINS[0]);
static const EmbBoard BOARD = {BOARD_NAME, nullptr, BOARD_PINS, (size_t)BOARD_PIN_ANZAHL};
