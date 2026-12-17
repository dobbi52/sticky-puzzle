// 화면 그리기 도우미: 글꼴, 글자, 버튼 모양, 갱신 방식
#pragma once
#include <Arduino.h>
#include <Seeed_GFX.h>

extern Seeed_GFX display;

namespace gfx {

constexpr int W = 480;
constexpr int H = 800;
constexpr uint16_t BLACK = TFT_BLACK;
constexpr uint16_t WHITE = TFT_WHITE;

enum Font : uint8_t { Small, Ui, Big, Clock, Cell, CellBold, Note, Label, Head };

bool begin();
void font(Font f);
// datum: TL_DATUM, TC_DATUM, MC_DATUM, ML_DATUM, MR_DATUM, TR_DATUM ...
void text(const char* s, int x, int y, uint8_t datum = TL_DATUM, uint16_t fg = BLACK);
int textWidth(const char* s);

void clear();
void box(int x, int y, int w, int h, bool filled, int radius = 6, int thick = 2);
void hline(int x, int y, int w, int thick = 1);
void dither(int x, int y, int w, int h);   // 회색 대신 바둑판 무늬
void battery(int x, int y, int percent, bool charging, uint16_t fg = BLACK);

// 갱신: 화면 전체를 바꿀 때와 일부만 바꿀 때
void showFull();                            // 깜빡이며 깨끗하게
void showScreen();                          // 화면 전환 (빠르게, 가끔 깨끗하게)
void showPart(int x, int y, int w, int h);  // 일부만, 정해진 횟수마다 전체 정리
}  // namespace gfx
