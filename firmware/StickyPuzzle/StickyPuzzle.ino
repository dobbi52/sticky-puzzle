// =====================================================================
//  Sticky 퍼즐 — reTerminal Sticky용 시계 + 퍼즐 펌웨어 (시제품 0.1)
//  화면: 홈(시계) · 메뉴 · 날씨(자리만) · 퍼즐 목록 · 스도쿠 · 후토시키 · 켄켄 · 노노그램 · 설정 · 터치 확인
// =====================================================================
#include "config.h"
#include "board.h"
#include "gfx.h"
#include "sudoku.h"
#include "futoshiki.h"
#include "kenken.h"
#include "nonogram.h"
#include "improv.h"
#include <Preferences.h>
#include "icons.h"

using namespace gfx;

enum class Screen : uint8_t { Home, Menu, Weather, PuzzleList, GameHome, Sudoku, Futoshiki, Kenken, Nonogram, Settings, TouchTest };

static Screen screen = Screen::Home;
static int sel = -1;                 // 버튼으로 고른 목록 항목 (-1 = 없음)
static uint32_t lastInputMs = 0;
static int lastMinute = -1;

// 퍼즐 화면 상태
static int curGame = 0;              // 0 스도쿠, 1 후토시키, 2 켄켄, 3 노노그램
static int cursor = -1;              // 고른 칸
static bool memoMode = false;
static uint32_t playEnterMs = 0;
static int movesSinceSave = 0;
static int pendingNewLevel = -1;     // 진행 중인 판이 있을 때 새 게임은 두 번 눌러야 시작

static void go(Screen s, bool clean = false);
static void startNewGame(int level);

// =====================================================================
// 시간
// =====================================================================
static bool nowTime(struct tm& t) { return board::rtcRead(t); }

static const char* WEEKDAYS[] = {"일요일", "월요일", "화요일", "수요일", "목요일", "금요일", "토요일"};

// ---- 게임별로 다른 값 (curGame 기준) ----
static bool gIsActive(int g) {
  if (g == 0) return sudoku::game.active && !sudoku::game.solved;
  if (g == 1) return futoshiki::game.active && !futoshiki::game.solved;
  if (g == 2) return kenken::game.active && !kenken::game.solved;
  return nonogram::game.active && !nonogram::game.solved;
}
static bool gActive() { return gIsActive(curGame); }
static bool gSolved() {
  switch (curGame) {
    case 0: return sudoku::game.solved;
    case 1: return futoshiki::game.solved;
    case 2: return kenken::game.solved;
    default: return nonogram::game.solved;
  }
}
static uint8_t gLevelOf(int g) {
  switch (g) {
    case 0: return sudoku::game.level;
    case 1: return futoshiki::game.level;
    case 2: return kenken::game.level;
    default: return nonogram::game.level;
  }
}
static uint8_t gLevel() { return gLevelOf(curGame); }
// 난이도 이름 (노노그램 그림 문제는 "그림 7")
static void gLevelTextOf(int g, char* out, size_t n) {
  if (g == 3) nonogram::levelText(out, n);
  else snprintf(out, n, "%s", sudoku::levelName(gLevelOf(g)));
}
static uint32_t& gElapsed() {
  switch (curGame) {
    case 0: return sudoku::game.elapsedSec;
    case 1: return futoshiki::game.elapsedSec;
    case 2: return kenken::game.elapsedSec;
    default: return nonogram::game.elapsedSec;
  }
}
static GameStats& gStats() {
  switch (curGame) {
    case 0: return sudoku::stats;
    case 1: return futoshiki::stats;
    case 2: return kenken::stats;
    default: return nonogram::stats;
  }
}
static void gSave() {
  switch (curGame) {
    case 0: sudoku::save(); break;
    case 1: futoshiki::save(); break;
    case 2: kenken::save(); break;
    default: nonogram::save(); break;
  }
}
static void gNew(int lv) {
  switch (curGame) {
    case 0: sudoku::newGame(lv); break;
    case 1: futoshiki::newGame(lv); break;
    case 2: kenken::newGame(lv); break;
    default: {
      int pic = nonogram::nextPic();
      if (pic < 0) pic = random(nonogram::picCount());   // 다 풀었으면 아무 그림이나
      nonogram::newGame(lv, pic);
      break;
    }
  }
}
static void gRecordSolve() {
  switch (curGame) {
    case 0: sudoku::recordSolve(gLevel(), gElapsed()); break;
    case 1: futoshiki::recordSolve(gLevel(), gElapsed()); break;
    case 2: kenken::recordSolve(gLevel(), gElapsed()); break;
    default: nonogram::recordSolve(); break;
  }
}
static const char* gTitle() {
  static const char* t[4] = {"스도쿠", "후토시키", "켄켄", "노노그램"};
  return t[curGame & 3];
}
static const uint32_t* gIcon() {
  static const uint32_t* ic[4] = {ICON_SUDOKU, ICON_FUTOSHIKI, ICON_KENKEN, ICON_NONOGRAM};
  return ic[curGame & 3];
}
static Screen gPlay() {
  static const Screen sc[4] = {Screen::Sudoku, Screen::Futoshiki, Screen::Kenken, Screen::Nonogram};
  return sc[curGame & 3];
}
static bool isPlayScreen(Screen s) {
  return s == Screen::Sudoku || s == Screen::Futoshiki || s == Screen::Kenken || s == Screen::Nonogram;
}
static bool isPlay() { return isPlayScreen(screen); }

static void saveLastGame() {
  Preferences p;
  if (p.begin("sticky", false)) { p.putUChar("last", curGame); p.end(); }
}
static void loadLastGame() {
  Preferences p;
  if (p.begin("sticky", true)) { curGame = min<int>(p.getUChar("last", 0), 3); p.end(); }
}

static uint32_t playElapsedSec() {
  uint32_t s = gElapsed();
  if (isPlay() && !gSolved()) s += (millis() - playEnterMs) / 1000;
  return s;
}

static void pauseTimer() {
  if (isPlay() && !gSolved()) {
    gElapsed() += (millis() - playEnterMs) / 1000;
    playEnterMs = millis();
  }
}

// =====================================================================
// 위쪽 상태 줄 (시간 · 제목 · 배터리)
// =====================================================================
constexpr int STATUS_H = 52;

// 위쪽 검은 띠: [뒤로] 제목 ······ 시각 배터리 (띠를 누르면 뒤로)
static void drawStatus(const char* title) {
  display.fillRect(0, 0, W, STATUS_H, BLACK);
  const int my = STATUS_H / 2;
  display.drawRoundRect(11, 11, 70, STATUS_H - 22, 15, WHITE);
  display.drawRoundRect(12, 12, 68, STATUS_H - 24, 14, WHITE);
  font(Small);
  text("뒤로", 46, my, MC_DATUM, WHITE);
  font(Head);
  text(title, 96, my, ML_DATUM, WHITE);
  battery(W - 46, my - 8, board::batteryPercent(), board::externalPower(), WHITE);
  struct tm t;
  char buf[16];
  if (nowTime(t)) snprintf(buf, sizeof buf, "%02d:%02d", t.tm_hour, t.tm_min);
  else snprintf(buf, sizeof buf, "--:--");
  font(Small);
  text(buf, W - 56, my, MR_DATUM, WHITE);
}

// 아래 안내 줄
constexpr int FOOT_Y = 748;
static void drawFooter(const char* hint) {
  display.fillRect(0, FOOT_Y, W, H - FOOT_Y, WHITE);
  hline(0, FOOT_Y, W, 2);
  font(Small);
  text(hint, W / 2, (FOOT_Y + H) / 2 + 1, MC_DATUM);
}

// =====================================================================
// 홈
// =====================================================================
constexpr int HOME_CONT_X = 20, HOME_CONT_Y = 495, HOME_CONT_W = 440, HOME_CONT_H = 90;

static void drawHomeTop() {
  display.fillRect(0, 0, W, 298, WHITE);
  struct tm t;
  bool ok = nowTime(t);
  char buf[40];
  display.fillRect(0, 0, W, STATUS_H, BLACK);
  font(Head);
  if (ok) snprintf(buf, sizeof buf, "%d월 %d일 %s", t.tm_mon + 1, t.tm_mday, WEEKDAYS[t.tm_wday % 7]);
  else snprintf(buf, sizeof buf, "시간을 맞춰 주세요");
  text(buf, 18, STATUS_H / 2, ML_DATUM, WHITE);
  int pct = board::batteryPercent();
  battery(W - 46, STATUS_H / 2 - 8, pct, board::externalPower(), WHITE);
  if (pct >= 0) {
    font(Small);
    snprintf(buf, sizeof buf, "%d%%", pct);
    text(buf, W - 56, STATUS_H / 2, MR_DATUM, WHITE);
  }
  font(Clock);
  if (ok) snprintf(buf, sizeof buf, "%02d:%02d", t.tm_hour, t.tm_min);
  else snprintf(buf, sizeof buf, "--:--");
  text(buf, W / 2, 178, MC_DATUM);
  if (ok) {
    font(Ui);
    text(t.tm_hour < 12 ? "오전" : "오후", W / 2, 266, TC_DATUM);
  }
}

static void drawHome() {
  clear();
  drawHomeTop();
  hline(20, 300, W - 40, 2);

  font(Ui);
  text("날씨", 24, 330);
  font(Small);
  text("날씨는 다음 단계에서 연결합니다.", 24, 380);
  text("(진주 · 시간대별 · 주간)", 24, 414);
  hline(20, 470, W - 40, 2);

  box(HOME_CONT_X, HOME_CONT_Y, HOME_CONT_W, HOME_CONT_H, false, 8, 2);
  bool canContinue = gActive();
  font(Ui);
  text(canContinue ? "이어 하기" : "새 퍼즐 시작", HOME_CONT_X + 24, HOME_CONT_Y + HOME_CONT_H / 2, ML_DATUM);
  if (canContinue) {
    char buf[48];
    char lv[16];
    gLevelTextOf(curGame, lv, sizeof lv);
    snprintf(buf, sizeof buf, "%s · %s · %lu분", gTitle(), lv, (unsigned long)(gElapsed() / 60));
    font(Small);
    text(buf, HOME_CONT_X + HOME_CONT_W - 24, HOME_CONT_Y + HOME_CONT_H / 2, MR_DATUM);
  }

  drawFooter("화면을 누르면 메뉴");
}

// =====================================================================
// 목록 화면 (메뉴 · 퍼즐 · 설정)
// =====================================================================
struct Item { const char* label; char sub[40]; bool enabled; const uint32_t* icon; };
static Item items[8];
static int itemCount = 0;
constexpr int LIST_X = 20, LIST_W = W - 40;   // 게임 첫 화면 상자 자리
// 목록: 테두리 안에 얇은 줄로 나눈 줄 (한 화면 8줄)
constexpr int ROWS_X = 12, ROWS_Y = STATUS_H + 14, ROWS_W = W - 24, itemH = 80;

static void setItem(int i, const char* label, const char* sub, bool enabled = true,
                    const uint32_t* icon = nullptr) {
  items[i].label = label;
  items[i].icon = icon;
  snprintf(items[i].sub, sizeof items[i].sub, "%s", sub ? sub : "");
  items[i].enabled = enabled;
}

static void buildItems() {
  if (screen == Screen::Menu) {
    itemCount = 4;
    setItem(0, "시계", "", true, ICON_CLOCK);
    setItem(1, "날씨", "", true, ICON_WEATHER);
    setItem(2, "퍼즐", "", true, ICON_PUZZLE);
    setItem(3, "설정", "", true, ICON_SETTINGS);
  } else if (screen == Screen::PuzzleList) {
    itemCount = 4;
    static const char* names[4] = {"스도쿠", "후토시키", "켄켄", "노노그램"};
    static const uint32_t* icons[4] = {ICON_SUDOKU, ICON_FUTOSHIKI, ICON_KENKEN, ICON_NONOGRAM};
    for (int g = 0; g < 4; g++) {
      char sub[40] = "", lv[16];
      gLevelTextOf(g, lv, sizeof lv);
      if (gIsActive(g)) snprintf(sub, sizeof sub, "%s 진행 중", lv);
      setItem(g, names[g], sub, true, icons[g]);
    }
  } else if (screen == Screen::Settings) {
    itemCount = 4;
    setItem(0, "시간 맞추기", improv::hasWifi() ? improv::ssid() : "Wi-Fi 설정 필요", improv::hasWifi());
    setItem(1, "화면 깨끗하게", "잔상 지우기");
    setItem(2, "터치 확인", "누른 곳 표시");
    setItem(3, "전원 끄기", "▲▼ 함께 3초도 됨");
  }
}

static int itemY(int i) { return ROWS_Y + i * itemH; }

// 32x32 아이콘을 scale배로 그림
static void drawIcon(const uint32_t* ic, int x, int y, int scale, uint16_t color) {
  for (int r = 0; r < 32; r++)
    for (int c = 0; c < 32; c++)
      if (ic[r] & (0x80000000UL >> c)) display.fillRect(x + c * scale, y + r * scale, scale, scale, color);
}

static void drawItem(int i) {
  int y = itemY(i);
  bool focus = (i == sel);
  uint16_t fg = focus ? WHITE : BLACK;
  display.fillRect(ROWS_X, y, ROWS_W, itemH, focus ? BLACK : WHITE);
  font(Head);
  text(items[i].label, ROWS_X + 20, y + itemH / 2, ML_DATUM, fg);
  if (!items[i].enabled && !focus)   // 쓸 수 없는 항목은 글자를 성기게
    for (int px = ROWS_X + 20; px < ROWS_X + 20 + textWidth(items[i].label); px += 2)
      display.drawPixel(px, y + itemH / 2, WHITE);
  int rx = ROWS_X + ROWS_W - 16;
  if (items[i].icon) {
    drawIcon(items[i].icon, rx - 32, y + (itemH - 32) / 2, 1, fg);
    rx -= 48;
  }
  if (items[i].sub[0]) {
    font(Small);
    text(items[i].sub, rx, y + itemH / 2, MR_DATUM, fg);
  }
}

// 목록 테두리와 줄 사이 선
static void drawRowsFrame() {
  int h = itemCount * itemH;
  display.fillRect(ROWS_X, ROWS_Y - 3, ROWS_W, 3, BLACK);
  display.fillRect(ROWS_X, ROWS_Y + h, ROWS_W, 3, BLACK);
  display.fillRect(ROWS_X - 3, ROWS_Y - 3, 3, h + 6, BLACK);
  display.fillRect(ROWS_X + ROWS_W, ROWS_Y - 3, 3, h + 6, BLACK);
  for (int i = 1; i < itemCount; i++) display.fillRect(ROWS_X, ROWS_Y + i * itemH - 1, ROWS_W, 2, BLACK);
}

static const char* screenTitle() {
  switch (screen) {
    case Screen::Menu: return "메뉴";
    case Screen::Weather: return "날씨";
    case Screen::PuzzleList: return "퍼즐";
    case Screen::GameHome:
    case Screen::Sudoku:
    case Screen::Futoshiki:
    case Screen::Kenken:
    case Screen::Nonogram: return gTitle();
    case Screen::Settings: return "설정";
    case Screen::TouchTest: return "터치 확인";
    default: return "";
  }
}

static void drawSettingsInfo() {
  int y = itemY(itemCount) + 24;
  display.fillRect(0, y, W, 700 - y, WHITE);
  char buf[64];
  font(Small);
  int pct = board::batteryPercent();
  int mv = board::batteryMillivolts();
  if (pct >= 0) snprintf(buf, sizeof buf, "배터리 %d%% · %d.%02dV%s", pct, mv / 1000, (mv % 1000) / 10,
                         board::externalPower() ? " · USB 연결" : "");
  else snprintf(buf, sizeof buf, "배터리 정보를 읽지 못함");
  text(buf, 24, y);
  text(board::touchReady() ? "터치 연결됨" : "터치를 찾지 못함", 24, y + 36);
  snprintf(buf, sizeof buf, "펌웨어 %s", FIRMWARE_VERSION);
  text(buf, 24, y + 72);
}

static void drawList() {
  clear();
  drawStatus(screenTitle());
  buildItems();
  for (int i = 0; i < itemCount; i++) drawItem(i);
  drawRowsFrame();
  if (screen == Screen::Settings) drawSettingsInfo();
  drawFooter("▲▼ 이동 · ● 고르기");
}

static void drawWeather() {
  clear();
  drawStatus("날씨");
  font(Ui);
  text("날씨는 다음 단계에서 붙입니다", W / 2, 340, MC_DATUM);
  font(Small);
  text("Open-Meteo · 진주 · 시간대별과 주간 2쪽", W / 2, 392, MC_DATUM);
  drawFooter("뒤로를 누르면 메뉴");
}

// =====================================================================
// 게임 첫 화면 (이어 하기 · 새 게임 난이도 · 기록) — 스도쿠·후토시키 공통
// =====================================================================
constexpr int SH_CONT_Y = 150, SH_CONT_H = 92;
constexpr int SH_NEW_Y = 304, SH_NEW_H = 92, SH_NEW_W = 138, SH_NEW_GAP = 13;

constexpr int SH_PIC_Y = SH_NEW_Y + SH_NEW_H + 14, SH_PIC_H = 84;   // 노노그램만: 그림 문제 줄

static bool canContinue() { return gActive(); }
static int shMax() { return curGame == 3 ? 4 : 3; }

static void shRect(int i, int& x, int& y, int& w, int& h) {
  if (i == 0) { x = LIST_X; y = SH_CONT_Y; w = LIST_W; h = SH_CONT_H; return; }
  if (i == 4) { x = LIST_X; y = SH_PIC_Y; w = LIST_W; h = SH_PIC_H; return; }
  x = LIST_X + (i - 1) * (SH_NEW_W + SH_NEW_GAP);
  y = SH_NEW_Y; w = SH_NEW_W; h = SH_NEW_H;
}

static void drawShItem(int i) {
  int x, y, w, h;
  shRect(i, x, y, w, h);
  display.fillRect(x, y, w, h, WHITE);
  bool focus = (i == sel);
  uint16_t fg = focus ? WHITE : BLACK;
  bool enabled = (i != 0) || canContinue();
  if (focus) box(x, y, w, h, true, 8); else box(x, y, w, h, false, 8, enabled ? 2 : 1);
  if (i == 0) {
    font(Ui);
    text("이어 하기", x + 24, y + h / 2, ML_DATUM, fg);
    char sub[40];
    char lv[16];
    gLevelTextOf(curGame, lv, sizeof lv);
    if (canContinue())
      snprintf(sub, sizeof sub, "%s · %lu분", lv, (unsigned long)(gElapsed() / 60));
    else snprintf(sub, sizeof sub, "진행 중인 판 없음");
    font(Small);
    text(sub, x + w - 24, y + h / 2, MR_DATUM, fg);
  } else if (i == 4) {
    if (pendingNewLevel == nonogram::PICTURE) {
      font(Ui);
      text("한 번 더 누르면 시작", x + w / 2, y + h / 2, MC_DATUM, fg);
    } else {
      font(Ui);
      text("그림 문제", x + 24, y + h / 2, ML_DATUM, fg);
      char sub[40];
      int nx = nonogram::nextPic(), total = nonogram::picCount();
      if (nx < 0) snprintf(sub, sizeof sub, "%d개 모두 완성", total);
      else snprintf(sub, sizeof sub, "%d번 · %d/%d 완성", nx + 1, nonogram::picsDoneCount(), total);
      font(Small);
      text(sub, x + w - 24, y + h / 2, MR_DATUM, fg);
    }
  } else {
    int lv = i - 1;
    font(Ui);
    if (pendingNewLevel == lv) {
      font(Small);
      text("한 번 더", x + w / 2, y + h / 2 - 14, MC_DATUM, fg);
      text("누르면 시작", x + w / 2, y + h / 2 + 14, MC_DATUM, fg);
    } else {
      text(sudoku::levelName(lv), x + w / 2, y + h / 2, MC_DATUM, fg);
    }
  }
}

static void drawGameHome() {
  clear();
  drawStatus(gTitle());
  drawIcon(gIcon(), W / 2 - 32, 68, 2, BLACK);
  drawShItem(0);
  font(Small);
  text("새 게임", LIST_X + 4, SH_NEW_Y - 34);
  for (int i = 1; i <= shMax(); i++) drawShItem(i);

  int y = (curGame == 3 ? SH_PIC_Y + SH_PIC_H : SH_NEW_Y + SH_NEW_H) + 36;
  hline(LIST_X, y, LIST_W, 2);
  font(Ui);
  text("기록", LIST_X + 4, y + 18);
  font(Small);
  char buf[64];
  for (int lv = 0; lv < 3; lv++) {
    int ly = y + 72 + lv * 40;
    text(sudoku::levelName(lv), LIST_X + 4, ly, ML_DATUM);
    if (gStats().solved[lv])
      snprintf(buf, sizeof buf, "%u판 · 가장 빠름 %lu분", gStats().solved[lv],
               (unsigned long)((gStats().bestSec[lv] + 59) / 60));
    else snprintf(buf, sizeof buf, "아직 없음");
    text(buf, LIST_X + LIST_W - 4, ly, MR_DATUM);
  }
  drawFooter("▲▼ 이동 · ● 고르기");
}

static void shActivate(int i) {
  if (i == 0) {
    if (!canContinue()) return;
    cursor = -1;
    go(gPlay());
    return;
  }
  int lv = i - 1;
  if (canContinue() && pendingNewLevel != lv) {   // 진행 중인 판을 지우기 전에 한 번 더 확인
    pendingNewLevel = lv;
    for (int k = 1; k <= shMax(); k++) drawShItem(k);
    showPart(0, SH_NEW_Y, W, (shMax() == 4 ? SH_PIC_Y + SH_PIC_H : SH_NEW_Y + SH_NEW_H) - SH_NEW_Y);
    return;
  }
  startNewGame(lv);
}

static void shMoveSel(int d) {
  int old = sel;
  int mx = shMax();
  sel = sel < 0 ? (d > 0 ? (canContinue() ? 0 : 1) : mx) : sel + d;
  if (sel > mx) sel = canContinue() ? 0 : 1;
  if (sel < 0 || (sel == 0 && !canContinue())) sel = mx;
  if (old >= 0) drawShItem(old);
  drawShItem(sel);
  showPart(0, SH_CONT_Y, W, (mx == 4 ? SH_PIC_Y + SH_PIC_H : SH_NEW_Y + SH_NEW_H) - SH_CONT_Y);
}

// =====================================================================
// 스도쿠 화면
// =====================================================================
constexpr int CS = 50;                       // 칸 크기
constexpr int BX = (W - 9 * CS) / 2, BY = 90; // 판 위치 (15, 90)
constexpr int PAD_X = 14, PAD_Y = 554, PAD_W = 84, PAD_H = 70, PAD_GAP = 8;
constexpr int ACT_Y = PAD_Y + 2 * (PAD_H + PAD_GAP), ACT_W = 145, ACT_H = 70;

static void drawSudokuInfo() {
  display.fillRect(0, STATUS_H, W, BY - STATUS_H - 2, WHITE);
  char buf[32];
  font(Small);
  char left[32];
  snprintf(left, sizeof left, "%s%s", sudoku::levelName(sudoku::game.level), memoMode ? " · 메모 켬" : "");
  text(left, 18, (STATUS_H + BY) / 2, ML_DATUM);
  bool conflict = false;
  for (int i = 0; i < 81 && !conflict; i++) conflict = sudoku::hasConflict(i);
  if (conflict) text("겹치는 숫자 있음", W / 2 + 30, (STATUS_H + BY) / 2, MC_DATUM);
  snprintf(buf, sizeof buf, "%lu분", (unsigned long)(playElapsedSec() / 60));
  text(buf, W - 18, (STATUS_H + BY) / 2, MR_DATUM);
}

static void drawCell(int i) {
  const auto& g = sudoku::game;
  int r = i / 9, c = i % 9;
  int x = BX + c * CS, y = BY + r * CS;
  display.fillRect(x + 1, y + 1, CS - 1, CS - 1, WHITE);
  bool selected = (i == cursor);
  uint16_t fg = BLACK;
  if (selected) {
    display.fillRect(x + 3, y + 3, CS - 5, CS - 5, BLACK);
    fg = WHITE;
  }
  uint8_t v = g.value[i];
  char s[2] = {0, 0};
  // 고른 칸과 같은 숫자는 옅은 점무늬 바탕
  if (v && !selected && cursor >= 0 && g.value[cursor] == v)
    for (int py = y + 3; py < y + CS - 2; py += 2)
      for (int px = x + 3 + ((py - y) / 2) % 2 * 2; px < x + CS - 2; px += 4) display.drawPixel(px, py, BLACK);
  if (v) {
    s[0] = '0' + v;
    font(sudoku::isGiven(i) ? CellBold : Cell);
    text(s, x + CS / 2 + 1, y + CS / 2 + 1, MC_DATUM, fg);
    // 같은 줄·칸·상자에서 겹치는 숫자는 칸 안쪽에 굵은 테두리 (주어진 숫자도 함께)
    if (sudoku::hasConflict(i))
      for (int t = 0; t < 3; t++) display.drawRect(x + 5 + t, y + 5 + t, CS - 9 - 2 * t, CS - 9 - 2 * t, fg);
  } else if (g.notes[i]) {
    font(Note);
    for (int n = 1; n <= 9; n++) {
      if (!(g.notes[i] & (1 << n))) continue;
      s[0] = '0' + n;
      text(s, x + 9 + ((n - 1) % 3) * 16, y + 9 + ((n - 1) / 3) * 16, MC_DATUM, fg);
    }
  }
}

static void drawGridLines() {
  for (int k = 0; k <= 9; k++) {
    int t = (k % 3 == 0) ? 3 : 1;
    int off = (k % 3 == 0) ? 1 : 0;
    display.fillRect(BX + k * CS - off, BY - 1, t, 9 * CS + 3, BLACK);
    display.fillRect(BX - 1, BY + k * CS - off, 9 * CS + 3, t, BLACK);
  }
}

static void drawBoard() {
  display.fillRect(BX - 2, BY - 2, 9 * CS + 5, 9 * CS + 5, WHITE);
  for (int i = 0; i < 81; i++) drawCell(i);
  drawGridLines();
}

static void padRect(int k, int& x, int& y) {  // k = 0..9 (숫자 1~9, 메모)
  x = PAD_X + (k % 5) * (PAD_W + PAD_GAP);
  y = PAD_Y + (k / 5) * (PAD_H + PAD_GAP);
}

static void drawPad() {
  display.fillRect(0, PAD_Y - 4, W, ACT_Y + ACT_H + 4 - (PAD_Y - 4), WHITE);
  char s[2] = {0, 0};
  for (int k = 0; k < 10; k++) {
    int x, y;
    padRect(k, x, y);
    if (k < 9) {
      box(x, y, PAD_W, PAD_H, false, 8, 2);
      s[0] = '1' + k;
      font(CellBold);
      text(s, x + PAD_W / 2, y + PAD_H / 2, MC_DATUM);
      if (sudoku::countPlaced(k + 1) >= 9) display.fillRect(x + 14, y + PAD_H / 2, PAD_W - 28, 3, BLACK);
    } else {
      box(x, y, PAD_W, PAD_H, memoMode, 8, 2);
      font(Small);
      text("메모", x + PAD_W / 2, y + PAD_H / 2, MC_DATUM, memoMode ? WHITE : BLACK);
    }
  }
  const char* acts[3] = {"지우기", "되돌리기", "나가기"};
  font(Ui);
  for (int k = 0; k < 3; k++) {
    int x = PAD_X + k * (ACT_W + PAD_GAP);
    box(x, ACT_Y, ACT_W, ACT_H, false, 8, 2);
    text(acts[k], x + ACT_W / 2, ACT_Y + ACT_H / 2, MC_DATUM);
  }
}

static void drawSolvedBanner() {
  int x = 50, y = 250, w = 380, h = 200;
  display.fillRect(x, y, w, h, WHITE);
  box(x, y, w, h, false, 12, 4);
  font(Big);
  text("완성!", W / 2, y + 56, MC_DATUM);
  char buf[40];
  snprintf(buf, sizeof buf, "걸린 시간 %lu분", (unsigned long)(gElapsed() / 60));
  font(Ui);
  text(buf, W / 2, y + 112, MC_DATUM);
  font(Small);
  text("화면을 누르면 돌아갑니다", W / 2, y + 160, MC_DATUM);
}

static void drawSudoku() {
  clear();
  drawStatus("스도쿠");
  drawSudokuInfo();
  drawBoard();
  drawPad();
  if (sudoku::game.solved) drawSolvedBanner();
}

// =====================================================================
// 후토시키 화면 (6x6, 칸 사이에 부등호)
// =====================================================================
constexpr int FN = futoshiki::N;
constexpr int FC = 50, FG = 26;                              // 칸 크기, 칸 사이 간격
constexpr int FB_W = FN * FC + (FN - 1) * FG;                // 430
constexpr int FBX = (W - FB_W) / 2, FBY = 90;
constexpr int FPAD_Y = 540, FPAD_W = 107, FPAD_H = 70;
constexpr int FACT_Y = FPAD_Y + 2 * (FPAD_H + PAD_GAP);

static int fCellX(int c) { return FBX + c * (FC + FG); }
static int fCellY(int r) { return FBY + r * (FC + FG); }

static void drawFutoInfo() {
  display.fillRect(0, STATUS_H, W, FBY - STATUS_H - 2, WHITE);
  font(Small);
  char left[32], buf[16];
  snprintf(left, sizeof left, "%s%s", sudoku::levelName(futoshiki::game.level), memoMode ? " · 메모 켬" : "");
  text(left, 18, (STATUS_H + FBY) / 2, ML_DATUM);
  if (futoshiki::anyMistake()) text("틀린 곳 있음", W / 2 + 30, (STATUS_H + FBY) / 2, MC_DATUM);
  snprintf(buf, sizeof buf, "%lu분", (unsigned long)(playElapsedSec() / 60));
  text(buf, W - 18, (STATUS_H + FBY) / 2, MR_DATUM);
}

static void drawFutoCell(int i) {
  const auto& g = futoshiki::game;
  int x = fCellX(i % FN), y = fCellY(i / FN);
  display.fillRect(x, y, FC, FC, WHITE);
  bool selected = (i == cursor);
  uint16_t fg = selected ? WHITE : BLACK;
  if (selected) display.fillRect(x, y, FC, FC, BLACK);
  else display.drawRect(x, y, FC, FC, BLACK), display.drawRect(x + 1, y + 1, FC - 2, FC - 2, BLACK);
  uint8_t v = g.value[i];
  char s[2] = {0, 0};
  if (v && !selected && cursor >= 0 && g.value[cursor] == v)   // 같은 숫자: 옅은 점무늬
    for (int py = y + 4; py < y + FC - 3; py += 2)
      for (int px = x + 4 + ((py - y) / 2) % 2 * 2; px < x + FC - 3; px += 4) display.drawPixel(px, py, BLACK);
  if (v) {
    s[0] = '0' + v;
    font(futoshiki::isGiven(i) ? CellBold : Cell);
    text(s, x + FC / 2 + 1, y + FC / 2 + 1, MC_DATUM, fg);
    if (futoshiki::hasConflict(i))
      for (int t = 0; t < 3; t++) display.drawRect(x + 4 + t, y + 4 + t, FC - 8 - 2 * t, FC - 8 - 2 * t, fg);
  } else if (g.notes[i]) {
    font(Note);
    for (int n = 1; n <= FN; n++) {
      if (!(g.notes[i] & (1 << n))) continue;
      s[0] = '0' + n;
      text(s, x + 10 + ((n - 1) % 3) * 15, y + 15 + ((n - 1) / 3) * 20, MC_DATUM, fg);
    }
  }
}

// 굵은 꺾쇠: dir 0 '<', 1 '>', 2 위가 작음(∧), 3 위가 큼(∨)
static void drawChevron(int cx, int cy, int dir, uint16_t c) {
  // 획을 굵게 하려고 가로·세로로 조금씩 옮겨 여러 번 그림
  for (int t = -1; t <= 1; t++)
    for (int u = -1; u <= 1; u++) {
      int x = cx + t, y = cy + u;
      if (dir == 0) { display.drawLine(x + 7, y - 11, x - 6, y, c); display.drawLine(x - 6, y, x + 7, y + 11, c); }
      if (dir == 1) { display.drawLine(x - 7, y - 11, x + 6, y, c); display.drawLine(x + 6, y, x - 7, y + 11, c); }
      if (dir == 2) { display.drawLine(x - 11, y + 7, x, y - 6, c); display.drawLine(x, y - 6, x + 11, y + 7, c); }
      if (dir == 3) { display.drawLine(x - 11, y - 7, x, y + 6, c); display.drawLine(x, y + 6, x + 11, y - 7, c); }
    }
}

static void drawFutoSigns() {
  const auto& g = futoshiki::game;
  for (int r = 0; r < FN; r++)
    for (int c = 0; c < FN - 1; c++) {
      int k = r * (FN - 1) + c;
      if (!g.hSign[k]) continue;
      int cx = fCellX(c) + FC + FG / 2, cy = fCellY(r) + FC / 2;
      bool bad = futoshiki::hViolated(k);
      if (bad) display.fillRect(cx - 13, cy - 17, 26, 34, BLACK);
      drawChevron(cx, cy, g.hSign[k] == 1 ? 0 : 1, bad ? WHITE : BLACK);
    }
  for (int r = 0; r < FN - 1; r++)
    for (int c = 0; c < FN; c++) {
      int k = r * FN + c;
      if (!g.vSign[k]) continue;
      int cx = fCellX(c) + FC / 2, cy = fCellY(r) + FC + FG / 2;
      bool bad = futoshiki::vViolated(k);
      if (bad) display.fillRect(cx - 17, cy - 13, 34, 26, BLACK);
      drawChevron(cx, cy, g.vSign[k] == 1 ? 2 : 3, bad ? WHITE : BLACK);
    }
}

static void drawFutoBoard() {
  display.fillRect(FBX - 2, FBY - 2, FB_W + 4, FB_W + 4, WHITE);
  for (int i = 0; i < futoshiki::CELLS; i++) drawFutoCell(i);
  drawFutoSigns();
}

static void fPadRect(int k, int& x, int& y, int& w) {  // k 0..5 숫자, 6 메모
  x = PAD_X + (k % 4) * (FPAD_W + PAD_GAP);
  y = FPAD_Y + (k / 4) * (FPAD_H + PAD_GAP);
  w = (k == 6) ? FPAD_W * 2 + PAD_GAP : FPAD_W;
}

static void drawFutoPad(int (*count)(uint8_t) = futoshiki::countPlaced) {  // 1~6 숫자판 (켄켄도 같이 씀)
  display.fillRect(0, FPAD_Y - 4, W, FACT_Y + ACT_H + 4 - (FPAD_Y - 4), WHITE);
  char s[2] = {0, 0};
  for (int k = 0; k < 7; k++) {
    int x, y, w;
    fPadRect(k, x, y, w);
    if (k < 6) {
      box(x, y, w, FPAD_H, false, 8, 2);
      s[0] = '1' + k;
      font(CellBold);
      text(s, x + w / 2, y + FPAD_H / 2, MC_DATUM);
      if (count(k + 1) >= FN) display.fillRect(x + 20, y + FPAD_H / 2, w - 40, 3, BLACK);
    } else {
      box(x, y, w, FPAD_H, memoMode, 8, 2);
      font(Ui);
      text("메모", x + w / 2, y + FPAD_H / 2, MC_DATUM, memoMode ? WHITE : BLACK);
    }
  }
  const char* acts[3] = {"지우기", "되돌리기", "나가기"};
  font(Ui);
  for (int k = 0; k < 3; k++) {
    int x = PAD_X + k * (ACT_W + PAD_GAP);
    box(x, FACT_Y, ACT_W, ACT_H, false, 8, 2);
    text(acts[k], x + ACT_W / 2, FACT_Y + ACT_H / 2, MC_DATUM);
  }
}

static void drawFuto() {
  clear();
  drawStatus("후토시키");
  drawFutoInfo();
  drawFutoBoard();
  drawFutoPad();
  if (futoshiki::game.solved) drawSolvedBanner();
}

// =====================================================================
// 켄켄 화면 (6x6, 칸 72px, 묶음 경계는 굵은 선, 묶음 첫 칸에 목표 수와 계산)
// =====================================================================
constexpr int KN = kenken::N;
constexpr int KC = 72;
constexpr int KB_W = KN * KC;                                // 432
constexpr int KBX = (W - KB_W) / 2, KBY = 90;                // 숫자판·아래 버튼은 후토시키와 같은 자리

static int kCellX(int c) { return KBX + c * KC; }
static int kCellY(int r) { return KBY + r * KC; }

static void drawKenInfo() {
  display.fillRect(0, STATUS_H, W, KBY - STATUS_H - 2, WHITE);
  font(Small);
  char left[32], buf[16];
  snprintf(left, sizeof left, "%s%s", sudoku::levelName(kenken::game.level), memoMode ? " · 메모 켬" : "");
  text(left, 18, (STATUS_H + KBY) / 2, ML_DATUM);
  if (kenken::anyMistake()) text("틀린 곳 있음", W / 2 + 30, (STATUS_H + KBY) / 2, MC_DATUM);
  snprintf(buf, sizeof buf, "%lu분", (unsigned long)(playElapsedSec() / 60));
  text(buf, W - 18, (STATUS_H + KBY) / 2, MR_DATUM);
}

static void drawKenCell(int i) {
  const auto& g = kenken::game;
  int x = kCellX(i % KN), y = kCellY(i / KN);
  display.fillRect(x + 2, y + 2, KC - 3, KC - 3, WHITE);
  bool selected = (i == cursor);
  uint16_t fg = selected ? WHITE : BLACK;
  if (selected) display.fillRect(x + 4, y + 4, KC - 7, KC - 7, BLACK);
  uint8_t v = g.value[i];
  // 고른 칸과 같은 숫자는 옅은 점무늬 바탕 (목표 수 아래쪽만)
  if (v && !selected && cursor >= 0 && g.value[cursor] == v)
    for (int py = y + 30; py < y + KC - 4; py += 2)
      for (int px = x + 5 + ((py - y) / 2) % 2 * 2; px < x + KC - 4; px += 4) display.drawPixel(px, py, BLACK);
  // 목표 수: 묶음 계산이 틀리면 뒤집어서 표시
  if (kenken::isCageLabelCell(i)) {
    int k = g.cage[i];
    char lab[12];
    kenken::cageLabel(k, lab, sizeof lab);
    font(Label);
    if (kenken::cageWrong(k)) {
      display.fillRect(x + 4, y + 4, textWidth(lab) + 6, 24, fg);
      text(lab, x + 7, y + 5, TL_DATUM, selected ? BLACK : WHITE);
    } else {
      text(lab, x + 7, y + 5, TL_DATUM, fg);
    }
  }
  char s[2] = {0, 0};
  if (v) {
    s[0] = '0' + v;
    font(Cell);
    text(s, x + KC / 2 + 1, y + 46, MC_DATUM, fg);
    if (kenken::hasConflict(i))
      for (int t = 0; t < 3; t++) display.drawRect(x + KC / 2 - 22 + t, y + 26 + t, 44 - 2 * t, 40 - 2 * t, fg);
  } else if (g.notes[i]) {
    font(Note);
    for (int n = 1; n <= KN; n++) {
      if (!(g.notes[i] & (1 << n))) continue;
      s[0] = '0' + n;
      text(s, x + 16 + ((n - 1) % 3) * 20, y + 40 + ((n - 1) / 3) * 18, MC_DATUM, fg);
    }
  }
}

static void drawKenBoard() {
  const auto& g = kenken::game;
  display.fillRect(KBX - 3, KBY - 3, KB_W + 6, KB_W + 6, WHITE);
  for (int i = 0; i < kenken::CELLS; i++) drawKenCell(i);
  for (int k = 1; k < KN; k++) {                     // 가는 칸 선
    display.fillRect(KBX + k * KC, KBY, 1, KB_W, BLACK);
    display.fillRect(KBX, KBY + k * KC, KB_W, 1, BLACK);
  }
  for (int r = 0; r < KN; r++)                       // 묶음 경계 (굵게)
    for (int c = 0; c < KN; c++) {
      int i = r * KN + c;
      if (c < KN - 1 && g.cage[i] != g.cage[i + 1]) display.fillRect(kCellX(c + 1) - 2, kCellY(r) - 2, 4, KC + 4, BLACK);
      if (r < KN - 1 && g.cage[i] != g.cage[i + KN]) display.fillRect(kCellX(c) - 2, kCellY(r + 1) - 2, KC + 4, 4, BLACK);
    }
  display.fillRect(KBX - 3, KBY - 3, KB_W + 6, 4, BLACK);  // 바깥 테두리
  display.fillRect(KBX - 3, KBY + KB_W - 1, KB_W + 6, 4, BLACK);
  display.fillRect(KBX - 3, KBY - 3, 4, KB_W + 6, BLACK);
  display.fillRect(KBX + KB_W - 1, KBY - 3, 4, KB_W + 6, BLACK);
}

static void drawKen() {
  clear();
  drawStatus("켄켄");
  drawKenInfo();
  drawKenBoard();
  drawFutoPad(kenken::countPlaced);
  if (kenken::game.solved) drawSolvedBanner();
}

// =====================================================================
// 노노그램 화면 (10x10, 왼쪽에 줄 단서, 위에 칸 단서)
// =====================================================================
constexpr int NN = nonogram::N;
constexpr int NC = 33, N_LW = 130, N_TH = 126;
constexpr int NBX0 = (W - (N_LW + NN * NC)) / 2, NBY0 = 88;
constexpr int NGX = NBX0 + N_LW, NGY = NBY0 + N_TH;           // 칸 판 왼쪽 위
constexpr int NMODE_Y = NGY + NN * NC + 16, NMODE_W = 222, NMODE_H = 70;
constexpr int NACT_Y = NMODE_Y + NMODE_H + 8;
static uint8_t nMode = 0;          // 0 칠하기, 1 X 표시
static bool nRestartPending = false;

static void drawNonoInfo() {
  display.fillRect(0, STATUS_H, W, NBY0 - STATUS_H, WHITE);
  font(Small);
  char lv[16], buf[16];
  nonogram::levelText(lv, sizeof lv);
  text(lv, 18, (STATUS_H + NBY0) / 2, ML_DATUM);
  snprintf(buf, sizeof buf, "%lu분", (unsigned long)(playElapsedSec() / 60));
  text(buf, W - 18, (STATUS_H + NBY0) / 2, MR_DATUM);
}

// 단서를 옅게 (바둑판 모양으로 흰 점을 찍음)
static void fadeRect(int x, int y, int w, int h) {
  for (int py = y; py < y + h; py++)
    for (int px = x + (py & 1); px < x + w; px += 2) display.drawPixel(px, py, WHITE);
}

static void drawNonoClues() {
  const auto& g = nonogram::game;
  display.fillRect(NBX0, NBY0, W - 2 * NBX0, N_TH - 2, WHITE);
  display.fillRect(NBX0, NGY, N_LW - 4, NN * NC, WHITE);
  font(Label);
  char s[4];
  for (int r = 0; r < NN; r++) {
    uint8_t st = nonogram::rowState(r);
    int y = NGY + r * NC, cy = y + NC / 2;
    uint16_t fg = st == 2 ? WHITE : BLACK;
    if (st == 2) display.fillRect(NBX0 + 2, y + 2, N_LW - 8, NC - 3, BLACK);
    int n = g.rowN[r];
    if (n == 0) text("0", NGX - 10, cy + 1, MR_DATUM, fg);
    for (int k = 0; k < n; k++) {
      snprintf(s, sizeof s, "%u", g.rowClue[r][n - 1 - k]);
      text(s, NGX - 10 - k * 24, cy + 1, MR_DATUM, fg);
    }
    if (st == 1) fadeRect(NBX0, y + 1, N_LW - 6, NC - 1);
  }
  for (int c = 0; c < NN; c++) {
    uint8_t st = nonogram::colState(c);
    int x = NGX + c * NC, cx = x + NC / 2;
    uint16_t fg = st == 2 ? WHITE : BLACK;
    if (st == 2) display.fillRect(x + 2, NBY0 + 2, NC - 3, N_TH - 8, BLACK);
    int n = g.colN[c];
    if (n == 0) text("0", cx + 1, NGY - 16, MC_DATUM, fg);
    for (int k = 0; k < n; k++) {
      snprintf(s, sizeof s, "%u", g.colClue[c][n - 1 - k]);
      text(s, cx + 1, NGY - 16 - k * 24, MC_DATUM, fg);
    }
    if (st == 1) fadeRect(x + 1, NBY0, NC - 1, N_TH - 6);
  }
}

static void drawNonoCell(int i) {
  int x = NGX + (i % NN) * NC, y = NGY + (i / NN) * NC;
  uint8_t v = nonogram::game.cells[i];
  display.fillRect(x + 1, y + 1, NC - 1, NC - 1, WHITE);
  if (v == 1) display.fillRect(x + 3, y + 3, NC - 5, NC - 5, BLACK);
  else if (v == 2)
    for (int t = 0; t < 2; t++) {
      display.drawLine(x + 11 + t, y + 11, x + NC - 10 + t, y + NC - 10, BLACK);
      display.drawLine(x + NC - 10 + t, y + 11, x + 11 + t, y + NC - 10, BLACK);
    }
}

static void drawNonoBoard() {
  for (int i = 0; i < nonogram::CELLS; i++) drawNonoCell(i);
  for (int k = 0; k <= NN; k++) {
    int t = (k % 5 == 0) ? 3 : 1, off = (k % 5 == 0) ? 1 : 0;
    display.fillRect(NGX + k * NC - off, NGY - 1, t, NN * NC + 3, BLACK);
    display.fillRect(NGX - 1, NGY + k * NC - off, NN * NC + 3, t, BLACK);
  }
  drawNonoClues();
  for (int k = 5; k < NN; k += 5) {   // 단서 쪽 안내선 (5줄마다)
    display.fillRect(NBX0, NGY + k * NC - 1, N_LW - 4, 1, BLACK);
    display.fillRect(NGX + k * NC - 1, NBY0, 1, N_TH - 4, BLACK);
  }
}

static void drawNonoPad() {
  display.fillRect(0, NMODE_Y - 4, W, NACT_Y + ACT_H + 4 - (NMODE_Y - 4), WHITE);
  for (int k = 0; k < 2; k++) {
    int x = PAD_X + k * (NMODE_W + PAD_GAP);
    bool on = nMode == k;
    uint16_t fg = on ? WHITE : BLACK;
    box(x, NMODE_Y, NMODE_W, NMODE_H, on, 8, 2);
    int ix = x + 52, iy = NMODE_Y + NMODE_H / 2;
    if (k == 0) display.fillRect(ix - 11, iy - 11, 22, 22, fg);
    else
      for (int t = -1; t <= 1; t++) {
        display.drawLine(ix - 9 + t, iy - 9, ix + 9 + t, iy + 9, fg);
        display.drawLine(ix + 9 + t, iy - 9, ix - 9 + t, iy + 9, fg);
      }
    font(Ui);
    text(k == 0 ? "칠하기" : "X 표시", x + 132, iy, MC_DATUM, fg);
  }
  const char* acts[3] = {"되돌리기", nRestartPending ? "한 번 더" : "처음부터", "나가기"};
  font(Ui);
  for (int k = 0; k < 3; k++) {
    int x = PAD_X + k * (ACT_W + PAD_GAP);
    box(x, NACT_Y, ACT_W, ACT_H, false, 8, 2);
    text(acts[k], x + ACT_W / 2, NACT_Y + ACT_H / 2, MC_DATUM);
  }
}

// 다 풀면 그림이 보이도록 아래 버튼 자리에 완성 표시
static void drawNonoSolved() {
  int y0 = NMODE_Y - 4, h = NACT_Y + ACT_H + 4 - y0;
  display.fillRect(0, y0, W, h, WHITE);
  box(PAD_X, y0 + 4, W - 2 * PAD_X, h - 8, false, 12, 4);
  font(Big);
  text("완성!", W / 2, y0 + 44, MC_DATUM);
  char buf[48];
  const auto& g = nonogram::game;
  if (g.level == nonogram::PICTURE)
    snprintf(buf, sizeof buf, "%s · %lu분", nonogram::picName(g.pic), (unsigned long)(g.elapsedSec / 60));
  else snprintf(buf, sizeof buf, "걸린 시간 %lu분", (unsigned long)(g.elapsedSec / 60));
  font(Ui);
  text(buf, W / 2, y0 + 96, MC_DATUM);
  font(Small);
  text("화면을 누르면 돌아갑니다", W / 2, y0 + 136, MC_DATUM);
}

static void drawNono() {
  clear();
  drawStatus("노노그램");
  drawNonoInfo();
  drawNonoBoard();
  if (nonogram::game.solved) drawNonoSolved();
  else drawNonoPad();
}

// =====================================================================
// 터치 확인 화면
// =====================================================================
static void drawTouchTest() {
  clear();
  drawStatus("터치 확인");
  font(Small);
  text("네 모서리의 네모와 아무 곳이나 눌러 보세요", W / 2, 70, TC_DATUM);
  text("가운데 버튼을 누르면 나갑니다", W / 2, 104, TC_DATUM);
  const int m = 40, s = 40;
  box(m, 150, s, s, false, 0, 2);
  box(W - m - s, 150, s, s, false, 0, 2);
  box(m, H - 110 - s, s, s, false, 0, 2);
  box(W - m - s, H - 110 - s, s, s, false, 0, 2);
}

static void touchTestMark(int x, int y, uint16_t rx, uint16_t ry) {
  display.drawLine(x - 18, y, x + 18, y, BLACK);
  display.drawLine(x, y - 18, x, y + 18, BLACK);
  display.drawCircle(x, y, 10, BLACK);
  char buf[64];
  display.fillRect(0, H - 60, W, 60, WHITE);
  font(Small);
  snprintf(buf, sizeof buf, "화면 x %d, y %d  (원시 %u, %u)", x, y, rx, ry);
  text(buf, W / 2, H - 30, MC_DATUM);
  showPart(max(0, x - 24), max(0, y - 24), 48, 48);
  showPart(0, H - 60, W, 60);
}

// =====================================================================
// 화면 전환
// =====================================================================
static void drawCurrent() {
  switch (screen) {
    case Screen::Home: drawHome(); break;
    case Screen::Menu:
    case Screen::PuzzleList:
    case Screen::Settings: drawList(); break;
    case Screen::Weather: drawWeather(); break;
    case Screen::GameHome: drawGameHome(); break;
    case Screen::Sudoku: drawSudoku(); break;
    case Screen::Futoshiki: drawFuto(); break;
    case Screen::Kenken: drawKen(); break;
    case Screen::Nonogram: drawNono(); break;
    case Screen::TouchTest: drawTouchTest(); break;
  }
}

static void leavePlay() {
  if (!isPlay()) return;
  pauseTimer();
  gSave();
  movesSinceSave = 0;
}

static void go(Screen s, bool clean) {
  leavePlay();
  screen = s;
  sel = -1;
  pendingNewLevel = -1;
  if (isPlayScreen(s)) { playEnterMs = millis(); memoMode = false; nMode = 0; nRestartPending = false; saveLastGame(); }
  drawCurrent();
  if (clean) showFull(); else showScreen();
}

static void message(const char* line1, const char* line2 = nullptr) {
  clear();
  drawStatus(screenTitle());
  font(Ui);
  text(line1, W / 2, 360, MC_DATUM);
  if (line2) {
    font(Small);
    text(line2, W / 2, 410, MC_DATUM);
  }
  showScreen();
}

static void back() {
  switch (screen) {
    case Screen::Home: break;
    case Screen::Menu: go(Screen::Home); break;
    case Screen::TouchTest: go(Screen::Settings); break;
    case Screen::Sudoku:
    case Screen::Futoshiki:
    case Screen::Kenken:
    case Screen::Nonogram: go(Screen::GameHome); break;
    case Screen::GameHome: go(Screen::PuzzleList); break;
    default: go(Screen::Menu); break;
  }
}

static void startNewGame(int level) {
  leavePlay();
  screen = Screen::GameHome;
  message("새 문제를 만드는 중…", "답이 하나뿐인 문제를 고르고 있어요");
  gNew(level);
  cursor = -1;
  go(gPlay());
}

static void doTimeSync() {
  message("시간 맞추는 중…", improv::ssid());
  bool ok = board::syncTimeWithWifi(improv::ssid(), improv::password());
  message(ok ? "시간을 맞췄습니다" : "시간을 맞추지 못했습니다",
          ok ? nullptr : "Wi-Fi 이름·비밀번호와 2.4GHz인지 확인해 주세요");
  delay(1500);
  go(Screen::Settings);
}

static void doPowerOff() {
  leavePlay();
  clear();
  font(Big);
  text("전원 꺼짐", W / 2, 340, MC_DATUM);
  font(Small);
  text("가운데 버튼을 길게 누르면 켜집니다", W / 2, 400, MC_DATUM);
  showFull();
  board::powerOff();
}

// 목록 항목 실행
static void activate(int i) {
  if (i < 0 || i >= itemCount || !items[i].enabled) return;
  if (screen == Screen::Menu) {
    if (i == 0) go(Screen::Home);
    else if (i == 1) go(Screen::Weather);
    else if (i == 2) go(Screen::PuzzleList);
    else go(Screen::Settings);
  } else if (screen == Screen::PuzzleList) {
    if (i <= 3) { curGame = i; go(Screen::GameHome); }
  } else if (screen == Screen::Settings) {
    if (i == 0) doTimeSync();
    else if (i == 1) { drawCurrent(); showFull(); }
    else if (i == 2) go(Screen::TouchTest);
    else doPowerOff();
  }
}

// 버튼으로 목록 이동
static void moveSel(int d) {
  int old = sel;
  if (sel < 0) sel = (d > 0) ? 0 : itemCount - 1;
  else sel = (sel + d + itemCount) % itemCount;
  if (old >= 0) drawItem(old);
  drawItem(sel);
  drawRowsFrame();
  int a = min(old < 0 ? sel : old, sel), b = max(old < 0 ? sel : old, sel);
  int y0 = itemY(a);
  int y1 = itemY(b) + itemH;
  showPart(ROWS_X - 3, y0 - 3, ROWS_W + 6, y1 - y0 + 6);
}

// =====================================================================
// 스도쿠 입력
// =====================================================================
static void refreshSudokuBody() {
  drawSudokuInfo();
  drawBoard();
  drawPad();
  bool justSolved = false;
  if (!sudoku::game.solved && sudoku::checkSolved()) {
    sudoku::game.elapsedSec += (millis() - playEnterMs) / 1000;
    justSolved = true;
    sudoku::save();
    gRecordSolve();
  }
  if (sudoku::game.solved) drawSolvedBanner();
  if (justSolved) showFull();
  else showPart(0, STATUS_H, W, ACT_Y + ACT_H + 4 - STATUS_H);
  if (++movesSinceSave >= 10) { pauseTimer(); sudoku::save(); movesSinceSave = 0; }
}

static void sudokuAction(int k) {  // 0 지우기, 1 되돌리기, 2 메뉴
  if (k == 2) { go(Screen::GameHome); return; }
  bool changed = (k == 0) ? (cursor >= 0 && sudoku::clearCell(cursor)) : sudoku::undo();
  if (changed) refreshSudokuBody();
}

static void sudokuTap(int x, int y) {
  if (sudoku::game.solved) { go(Screen::GameHome); return; }
  // 판
  if (x >= BX && x < BX + 9 * CS && y >= BY && y < BY + 9 * CS) {
    cursor = ((y - BY) / CS) * 9 + (x - BX) / CS;
    drawBoard();
    showPart(BX - 2, BY - 2, 9 * CS + 5, 9 * CS + 5);
    return;
  }
  // 숫자판
  for (int k = 0; k < 10; k++) {
    int px, py;
    padRect(k, px, py);
    if (x >= px && x < px + PAD_W && y >= py && y < py + PAD_H) {
      if (k == 9) {
        memoMode = !memoMode;
        drawSudokuInfo();
        drawPad();
        showPart(0, STATUS_H, W, BY - STATUS_H);
        showPart(0, PAD_Y - 4, W, ACT_Y + ACT_H + 4 - (PAD_Y - 4));
        return;
      }
      if (cursor < 0) return;
      bool changed = memoMode ? sudoku::toggleNote(cursor, k + 1) : sudoku::setValue(cursor, k + 1);
      if (changed) refreshSudokuBody();
      return;
    }
  }
  // 아래 줄 버튼
  if (y >= ACT_Y && y < ACT_Y + ACT_H) {
    for (int k = 0; k < 3; k++) {
      int bx = PAD_X + k * (ACT_W + PAD_GAP);
      if (x >= bx && x < bx + ACT_W) { sudokuAction(k); return; }
    }
  }
}

// =====================================================================
// 후토시키 입력
// =====================================================================
static void refreshFutoBody() {
  drawFutoInfo();
  drawFutoBoard();
  drawFutoPad();
  bool justSolved = false;
  if (!futoshiki::game.solved && futoshiki::checkSolved()) {
    futoshiki::game.elapsedSec += (millis() - playEnterMs) / 1000;
    justSolved = true;
    futoshiki::save();
    gRecordSolve();
  }
  if (futoshiki::game.solved) drawSolvedBanner();
  if (justSolved) showFull();
  else showPart(0, STATUS_H, W, FACT_Y + ACT_H + 4 - STATUS_H);
  if (++movesSinceSave >= 10) { pauseTimer(); futoshiki::save(); movesSinceSave = 0; }
}

static void futoAction(int k) {  // 0 지우기, 1 되돌리기, 2 나가기
  if (k == 2) { go(Screen::GameHome); return; }
  bool changed = (k == 0) ? (cursor >= 0 && futoshiki::clearCell(cursor)) : futoshiki::undo();
  if (changed) refreshFutoBody();
}

static void futoTap(int x, int y) {
  if (futoshiki::game.solved) { go(Screen::GameHome); return; }
  // 판: 칸 사이 간격을 눌러도 가까운 칸으로
  if (x >= FBX - FG / 2 && x < FBX + FB_W + FG / 2 && y >= FBY - FG / 2 && y < FBY + FB_W + FG / 2) {
    int c = constrain((x - FBX + FG / 2) / (FC + FG), 0, FN - 1);
    int r = constrain((y - FBY + FG / 2) / (FC + FG), 0, FN - 1);
    cursor = r * FN + c;
    drawFutoBoard();
    showPart(FBX - 2, FBY - 2, FB_W + 4, FB_W + 4);
    return;
  }
  for (int k = 0; k < 7; k++) {
    int px, py, pw;
    fPadRect(k, px, py, pw);
    if (x >= px && x < px + pw && y >= py && y < py + FPAD_H) {
      if (k == 6) {
        memoMode = !memoMode;
        drawFutoInfo();
        drawFutoPad();
        showPart(0, STATUS_H, W, FBY - STATUS_H);
        showPart(0, FPAD_Y - 4, W, FACT_Y + ACT_H + 4 - (FPAD_Y - 4));
        return;
      }
      if (cursor < 0) return;
      bool changed = memoMode ? futoshiki::toggleNote(cursor, k + 1) : futoshiki::setValue(cursor, k + 1);
      if (changed) refreshFutoBody();
      return;
    }
  }
  if (y >= FACT_Y && y < FACT_Y + ACT_H)
    for (int k = 0; k < 3; k++) {
      int bx = PAD_X + k * (ACT_W + PAD_GAP);
      if (x >= bx && x < bx + ACT_W) { futoAction(k); return; }
    }
}

// =====================================================================
// 켄켄 입력
// =====================================================================
static void refreshKenBody() {
  drawKenInfo();
  drawKenBoard();
  drawFutoPad(kenken::countPlaced);
  bool justSolved = false;
  if (!kenken::game.solved && kenken::checkSolved()) {
    kenken::game.elapsedSec += (millis() - playEnterMs) / 1000;
    justSolved = true;
    kenken::save();
    gRecordSolve();
  }
  if (kenken::game.solved) drawSolvedBanner();
  if (justSolved) showFull();
  else showPart(0, STATUS_H, W, FACT_Y + ACT_H + 4 - STATUS_H);
  if (++movesSinceSave >= 10) { pauseTimer(); kenken::save(); movesSinceSave = 0; }
}

static void kenAction(int k) {  // 0 지우기, 1 되돌리기, 2 나가기
  if (k == 2) { go(Screen::GameHome); return; }
  bool changed = (k == 0) ? (cursor >= 0 && kenken::clearCell(cursor)) : kenken::undo();
  if (changed) refreshKenBody();
}

static void kenTap(int x, int y) {
  if (kenken::game.solved) { go(Screen::GameHome); return; }
  if (x >= KBX && x < KBX + KB_W && y >= KBY && y < KBY + KB_W) {
    cursor = ((y - KBY) / KC) * KN + (x - KBX) / KC;
    drawKenBoard();
    showPart(KBX - 3, KBY - 3, KB_W + 6, KB_W + 6);
    return;
  }
  for (int k = 0; k < 7; k++) {
    int px, py, pw;
    fPadRect(k, px, py, pw);
    if (x >= px && x < px + pw && y >= py && y < py + FPAD_H) {
      if (k == 6) {
        memoMode = !memoMode;
        drawKenInfo();
        drawFutoPad(kenken::countPlaced);
        showPart(0, STATUS_H, W, KBY - STATUS_H);
        showPart(0, FPAD_Y - 4, W, FACT_Y + ACT_H + 4 - (FPAD_Y - 4));
        return;
      }
      if (cursor < 0) return;
      bool changed = memoMode ? kenken::toggleNote(cursor, k + 1) : kenken::setValue(cursor, k + 1);
      if (changed) refreshKenBody();
      return;
    }
  }
  if (y >= FACT_Y && y < FACT_Y + ACT_H)
    for (int k = 0; k < 3; k++) {
      int bx = PAD_X + k * (ACT_W + PAD_GAP);
      if (x >= bx && x < bx + ACT_W) { kenAction(k); return; }
    }
}

// =====================================================================
// 노노그램 입력
// =====================================================================
static void refreshNonoBody() {
  drawNonoInfo();
  drawNonoBoard();
  drawNonoPad();
  bool justSolved = false;
  if (!nonogram::game.solved && nonogram::checkSolved()) {
    nonogram::game.elapsedSec += (millis() - playEnterMs) / 1000;
    justSolved = true;
    nonogram::save();
    gRecordSolve();
    drawNonoBoard();   // X 표시를 지운 그림
  }
  if (nonogram::game.solved) drawNonoSolved();
  if (justSolved) showFull();
  else showPart(0, STATUS_H, W, NACT_Y + ACT_H + 4 - STATUS_H);
  if (++movesSinceSave >= 10) { pauseTimer(); nonogram::save(); movesSinceSave = 0; }
}

static void nonoAction(int k) {  // 0 되돌리기, 1 처음부터(두 번), 2 나가기, 3 칠하기 ↔ X 표시
  if (k == 2) { go(Screen::GameHome); return; }
  if (k == 3) {
    nMode = 1 - nMode;
    nRestartPending = false;
    drawNonoPad();
    showPart(0, NMODE_Y - 4, W, NACT_Y + ACT_H + 8 - NMODE_Y);
    return;
  }
  if (k == 1 && !nRestartPending) {
    nRestartPending = true;
    drawNonoPad();
    showPart(0, NMODE_Y - 4, W, NACT_Y + ACT_H + 8 - NMODE_Y);
    return;
  }
  nRestartPending = false;
  bool changed = (k == 0) ? nonogram::undo() : nonogram::restart();
  if (changed) refreshNonoBody();
  else { drawNonoPad(); showPart(0, NMODE_Y - 4, W, NACT_Y + ACT_H + 8 - NMODE_Y); }
}

static void nonoTap(int x, int y) {
  if (nonogram::game.solved) { go(Screen::GameHome); return; }
  if (x >= NGX && x < NGX + NN * NC && y >= NGY && y < NGY + NN * NC) {
    nRestartPending = false;
    if (nonogram::tapCell(((y - NGY) / NC) * NN + (x - NGX) / NC, nMode)) refreshNonoBody();
    return;
  }
  if (y >= NMODE_Y && y < NMODE_Y + NMODE_H)
    for (int k = 0; k < 2; k++) {
      int bx = PAD_X + k * (NMODE_W + PAD_GAP);
      if (x >= bx && x < bx + NMODE_W) { if (nMode != k) nonoAction(3); return; }
    }
  if (y >= NACT_Y && y < NACT_Y + ACT_H)
    for (int k = 0; k < 3; k++) {
      int bx = PAD_X + k * (ACT_W + PAD_GAP);
      if (x >= bx && x < bx + ACT_W) { nonoAction(k); return; }
    }
}

// =====================================================================
// 입력 처리
// =====================================================================
static void onTap(int x, int y) {
  if (screen == Screen::TouchTest) {
    uint16_t rx, ry;
    board::touchRaw(rx, ry);
    touchTestMark(x, y, rx, ry);
    return;
  }
  if (screen == Screen::Home) {
    if (x >= HOME_CONT_X && x < HOME_CONT_X + HOME_CONT_W && y >= HOME_CONT_Y && y < HOME_CONT_Y + HOME_CONT_H) {
      if (gActive()) { cursor = -1; go(gPlay()); }
      else go(Screen::PuzzleList);
    } else {
      go(Screen::Menu);
    }
    return;
  }
  if (y < STATUS_H) { back(); return; }
  if (screen == Screen::Sudoku) { sudokuTap(x, y); return; }
  if (screen == Screen::Futoshiki) { futoTap(x, y); return; }
  if (screen == Screen::Kenken) { kenTap(x, y); return; }
  if (screen == Screen::Nonogram) { nonoTap(x, y); return; }
  if (screen == Screen::GameHome) {
    for (int i = 0; i <= shMax(); i++) {
      int bx, by, bw, bh;
      shRect(i, bx, by, bw, bh);
      if (x >= bx && x < bx + bw && y >= by && y < by + bh) { shActivate(i); return; }
    }
    return;
  }
  if (screen == Screen::Menu || screen == Screen::PuzzleList || screen == Screen::Settings) {
    for (int i = 0; i < itemCount; i++) {
      int iy = itemY(i);
      if (x >= ROWS_X && x < ROWS_X + ROWS_W && y >= iy && y < iy + itemH) {
        activate(i);
        return;
      }
    }
  }
}

static void onButton(const board::ButtonEvent& e) {
  using board::Btn;
  using board::BtnEvent;
  if (e.ev == BtnEvent::PowerOff) { doPowerOff(); return; }
  if (e.ev == BtnEvent::Long) { back(); return; }
  if (e.ev != BtnEvent::Short) return;

  switch (screen) {
    case Screen::Home:
      if (e.btn == Btn::Ok) go(Screen::Menu);
      break;
    case Screen::Menu:
    case Screen::PuzzleList:
    case Screen::Settings:
      if (e.btn == Btn::Up) moveSel(-1);
      else if (e.btn == Btn::Down) moveSel(1);
      else if (e.btn == Btn::Ok) activate(sel);
      break;
    case Screen::Sudoku:
      if (e.btn == Btn::Up) sudokuAction(1);          // 되돌리기
      else if (e.btn == Btn::Down) sudokuAction(0);   // 지우기
      else if (e.btn == Btn::Ok) go(Screen::GameHome);
      break;
    case Screen::Futoshiki:
      if (e.btn == Btn::Up) futoAction(1);
      else if (e.btn == Btn::Down) futoAction(0);
      else if (e.btn == Btn::Ok) go(Screen::GameHome);
      break;
    case Screen::Kenken:
      if (e.btn == Btn::Up) kenAction(1);
      else if (e.btn == Btn::Down) kenAction(0);
      else if (e.btn == Btn::Ok) go(Screen::GameHome);
      break;
    case Screen::Nonogram:
      if (e.btn == Btn::Up) nonoAction(0);            // 되돌리기
      else if (e.btn == Btn::Down) nonoAction(3);     // 칠하기 ↔ X 표시
      else if (e.btn == Btn::Ok) go(Screen::GameHome);
      break;
    case Screen::GameHome:
      if (e.btn == Btn::Up) shMoveSel(-1);
      else if (e.btn == Btn::Down) shMoveSel(1);
      else if (e.btn == Btn::Ok) shActivate(sel);
      break;
    case Screen::TouchTest:
      if (e.btn == Btn::Ok) go(Screen::Settings);
      break;
    case Screen::Weather:
      if (e.btn == Btn::Ok) go(Screen::Menu);
      break;
  }
}

// 1분마다 시계 갱신
static void clockTick(bool force = false) {
  struct tm t;
  int minute = nowTime(t) ? t.tm_hour * 60 + t.tm_min : -2;
  if (!force && minute == lastMinute) return;
  lastMinute = minute;
  if (screen == Screen::Home) {
    drawHomeTop();
    showPart(0, 0, W, 298);
  } else if (screen != Screen::TouchTest) {
    drawStatus(screenTitle());
    if (screen == Screen::Sudoku) {
      drawSudokuInfo();
      showPart(0, 0, W, BY - 2);
    } else if (screen == Screen::Futoshiki) {
      drawFutoInfo();
      showPart(0, 0, W, FBY - 2);
    } else if (screen == Screen::Kenken) {
      drawKenInfo();
      showPart(0, 0, W, KBY - 2);
    } else if (screen == Screen::Nonogram) {
      drawNonoInfo();
      showPart(0, 0, W, NBY0);
    } else {
      showPart(0, 0, W, STATUS_H);
    }
  }
}

// =====================================================================
void setup() {
  board::begin();
  Serial.begin(115200);
  delay(200);
  Serial.println("[sticky-puzzle] start");
  improv::loadWifi();
  if (!gfx::begin()) {
    while (true) delay(1000);
  }
  sudoku::load();
  sudoku::loadStats();
  futoshiki::load();
  futoshiki::loadStats();
  kenken::load();
  kenken::loadStats();
  nonogram::load();
  nonogram::loadStats();
  loadLastGame();

  struct tm t;
  if (!nowTime(t) && improv::hasWifi()) {
    message("시간 맞추는 중…", improv::ssid());
    board::syncTimeWithWifi(improv::ssid(), improv::password());
  }
  screen = Screen::Home;
  drawHome();
  showFull();
  clockTick(true);
  lastInputMs = millis();
}

void loop() {
  // 웹 설치 페이지에서 USB로 Wi-Fi를 넣으면 저장하고 시계를 맞춘 뒤 화면을 새로 그림
  if (improv::poll()) {
    lastInputMs = millis();
    drawCurrent();
    showFull();
  }
  int16_t x, y;
  if (board::pollTap(x, y)) {
    lastInputMs = millis();
    onTap(x, y);
  }
  board::ButtonEvent e = board::pollButtons();
  if (e.ev != board::BtnEvent::None) {
    lastInputMs = millis();
    onButton(e);
  }

  static uint32_t lastClockCheck = 0;
  if (millis() - lastClockCheck > 1000) {
    lastClockCheck = millis();
    clockTick();
  }

  // 한동안 조작이 없으면 잠들기 (다음 분이 되면 깨어나 시계를 바꿈)
  // USB가 꽂혀 있으면 잠들지 않음 (웹 설치 페이지와 이야기할 수 있게)
  if (screen != Screen::TouchTest && !board::externalPower() &&
      millis() - lastInputMs > (uint32_t)IDLE_SLEEP_SECONDS * 1000 && !board::anyButtonDown()) {
    pauseTimer();
    if (isPlay() && movesSinceSave > 0) { gSave(); movesSinceSave = 0; }
    struct tm t;
    uint32_t secs = nowTime(t) ? (60 - t.tm_sec) + 1 : 60;
    bool byInput = board::lightSleepUntilWake(secs);
    playEnterMs = millis();
    if (byInput) lastInputMs = millis();   // 버튼·터치로 깨면 바로 다시 잠들지 않음
    clockTick();
  }
  delay(15);
}
