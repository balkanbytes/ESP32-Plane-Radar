#include "hardware/display.h"

#include "hardware/display_font.h"

LGFX tft;

void displayInit() {
  tft.init();
  tft.setRotation(0);
#if defined(BOARD_CROWPANEL21)
  tft.setBrightness(config::kBacklightDuty);
#else
  tft.setBrightness(255);
#endif
  tft.setTextWrap(false);
  displayFontInit();
}

void displayPresent() {
#if defined(BOARD_CROWPANEL21)
  tft.present();
#endif
}
