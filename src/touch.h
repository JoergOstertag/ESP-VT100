// Touch (AXS15231B ueber I2C) und BOOT-Taster: beide liefern nur
// "angetippt". Die Terminal-Eingabe kommt nicht vom Touch.
#pragma once

void touchInit();
// true, wenn seit dem letzten Aufruf angetippt bzw. die BOOT-Taste gedrueckt wurde
bool touchAngetippt();
