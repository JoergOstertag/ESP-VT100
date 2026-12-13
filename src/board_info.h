// Pinbelegung als EINE Tabelle fuer Startmeldung, Konsole (info) und die
// Info-Seite auf dem Display.
#pragma once

#include <stdint.h>

#include "config.h"

struct PinInfo {
  const char *funktion;
  int8_t gpio;
};

static const PinInfo BOARD_PINS[] = {
    {"Terminal UART RX", VT_UART_RX_PIN},
    {"Terminal UART TX", VT_UART_TX_PIN},
    {"Display QSPI CS", QSPI_CS_PIN},
    {"Display QSPI SCK", QSPI_SCK_PIN},
    {"Display QSPI D0", QSPI_D0_PIN},
    {"Display QSPI D1", QSPI_D1_PIN},
    {"Display QSPI D2", QSPI_D2_PIN},
    {"Display QSPI D3", QSPI_D3_PIN},
    {"Beleuchtung PWM", LCD_BL_PIN},
    {"Touch I2C SDA", TOUCH_SDA_PIN},
    {"Touch I2C SCL", TOUCH_SCL_PIN},
    {"BOOT-Taster", BOOT_BUTTON_PIN},
};
static const int BOARD_PIN_ANZAHL = sizeof(BOARD_PINS) / sizeof(BOARD_PINS[0]);
