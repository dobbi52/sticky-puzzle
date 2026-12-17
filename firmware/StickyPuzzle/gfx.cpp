#include "gfx.h"
#include "config.h"
#include "src/fonts/font_small.h"
#include "src/fonts/font_ui.h"
#include "src/fonts/font_big.h"
#include "src/fonts/font_clock.h"
#include "src/fonts/font_cell.h"
#include "src/fonts/font_cell_bold.h"
#include "src/fonts/font_note.h"
#include "src/fonts/font_label.h"
#include "src/fonts/font_head.h"

Seeed_GFX display(Seeed_Product::reTerminal_Sticky);

namespace gfx {

static int currentFont = -1;
static int partialCount = 0;

bool begin() {
  if (!display.begin()) {
    Serial.println(display.lastResult().message);
    return false;
  }
  display.setRotation(DISPLAY_ROTATION);
  display.setTextDatum(TL_DATUM);
  return true;
}

void font(Font f) {
  if (currentFont == f) return;
  static const uint8_t* const data[] = {font_small, font_ui, font_big, font_clock,
                                        font_cell, font_cell_bold, font_note, font_label, font_head};
  display.unloadFont();
  display.loadFont(data[f]);
  currentFont = f;
}

void text(const char* s, int x, int y, uint8_t datum, uint16_t fg) {
  display.setTextDatum(datum);
  display.setTextColor(fg, fg == BLACK ? WHITE : BLACK, false);
  display.drawString(s, x, y);
}

int textWidth(const char* s) { return display.textWidth(s); }

void clear() { display.fillScreen(WHITE); }

void box(int x, int y, int w, int h, bool filled, int radius, int thick) {
  if (filled) {
    display.fillRoundRect(x, y, w, h, radius, BLACK);
    return;
  }
  for (int t = 0; t < thick; t++)
    display.drawRoundRect(x + t, y + t, w - 2 * t, h - 2 * t, radius > t ? radius - t : 0, BLACK);
}

void hline(int x, int y, int w, int thick) { display.fillRect(x, y, w, thick, BLACK); }

void dither(int x, int y, int w, int h) {
  for (int j = 0; j < h; j++)
    for (int i = (j & 1); i < w; i += 2) display.drawPixel(x + i, y + j, BLACK);
}

void battery(int x, int y, int percent, bool charging, uint16_t fg) {
  // 몸통 30x16, 꼭지 3x8
  uint16_t bg = fg == BLACK ? WHITE : BLACK;
  display.drawRect(x, y, 30, 16, fg);
  display.drawRect(x + 1, y + 1, 28, 14, fg);
  display.fillRect(x + 30, y + 4, 3, 8, fg);
  if (percent > 0) display.fillRect(x + 3, y + 3, max(1, 24 * min(percent, 100) / 100), 10, fg);
  if (charging) {  // 번개 대신 작은 줄
    display.fillRect(x + 12, y + 6, 6, 4, bg);
  }
}

void showFull() {
  display.refresh();
  partialCount = 0;
}

void showScreen() {
  if (partialCount >= PARTIALS_BEFORE_FULL) { showFull(); return; }
  // 빠른 전체 갱신이 되면 쓰고, 안 되면 부분 갱신으로 화면 전체를 바꿉니다.
  GfxResult r = display.refreshFast();
  if (!r.ok()) r = display.refreshPartial(0, 0, W, H);
  if (!r.ok()) { showFull(); return; }
  partialCount++;
}

void showPart(int x, int y, int w, int h) {
  if (partialCount >= PARTIALS_BEFORE_FULL) { showFull(); return; }
  if (!display.refreshPartial(x, y, w, h).ok()) { showFull(); return; }
  partialCount++;
}

}  // namespace gfx
