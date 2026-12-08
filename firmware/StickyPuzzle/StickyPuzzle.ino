// =====================================================================
//  Sticky 퍼즐 — reTerminal Sticky용 시계 + 퍼즐 펌웨어 (시제품 0.1)
//  화면: 홈(시계) · 메뉴 · 날씨(자리만) · 퍼즐 목록 · 스도쿠 · 설정 · 터치 확인
// =====================================================================
#include "config.h"
#include "board.h"
#include "gfx.h"
#include "sudoku.h"
#include "icons.h"

using namespace gfx;

enum class Screen : uint8_t { Home, Menu, Weather, PuzzleList, SudokuHome, Sudoku, Settings, TouchTest };

static Screen screen = Screen::Home;
static int sel = -1;                 // 버튼으로 고른 목록 항목 (-1 = 없음)
static uint32_t lastInputMs = 0;
static int lastMinute = -1;

// 스도쿠 화면 상태
static int cursor = -1;              // 고른 칸
static bool memoMode = false;
static uint32_t sudokuEnterMs = 0;
static int movesSinceSave = 0;
static int pendingNewLevel = -1;     // 진행 중인 판이 있을 때 새 게임은 두 번 눌러야 시작

static void go(Screen s, bool clean = false);
static void startNewSudoku(int level);

// =====================================================================
// 시간
// =====================================================================
static bool nowTime(struct tm& t) { return board::rtcRead(t); }

static const char* WEEKDAYS[] = {"일요일", "월요일", "화요일", "수요일", "목요일", "금요일", "토요일"};

static uint32_t sudokuElapsedSec() {
  uint32_t s = sudoku::game.elapsedSec;
  if (screen == Screen::Sudoku && !sudoku::game.solved) s += (millis() - sudokuEnterMs) / 1000;
  return s;
}

static void pauseSudokuTimer() {
  if (screen == Screen::Sudoku && !sudoku::game.solved) {
    sudoku::game.elapsedSec += (millis() - sudokuEnterMs) / 1000;
    sudokuEnterMs = millis();
  }
}

// =====================================================================
// 위쪽 상태 줄 (시간 · 제목 · 배터리)
// =====================================================================
constexpr int STATUS_H = 46;

static void drawStatus(const char* title) {
  display.fillRect(0, 0, W, STATUS_H, WHITE);
  struct tm t;
  char buf[16];
  if (nowTime(t)) snprintf(buf, sizeof buf, "%02d:%02d", t.tm_hour, t.tm_min);
  else snprintf(buf, sizeof buf, "--:--");
  font(Small);
  text(buf, 16, STATUS_H / 2, ML_DATUM);
  text(title, W / 2, STATUS_H / 2, MC_DATUM);
  int pct = board::batteryPercent();
  battery(W - 48, STATUS_H / 2 - 8, pct, board::externalPower());
  if (pct >= 0) {
    snprintf(buf, sizeof buf, "%d%%", pct);
    text(buf, W - 56, STATUS_H / 2, MR_DATUM);
  }
  hline(0, STATUS_H - 2, W, 2);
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
  font(Ui);
  if (ok) {
    snprintf(buf, sizeof buf, "%d월 %d일 %s", t.tm_mon + 1, t.tm_mday, WEEKDAYS[t.tm_wday % 7]);
    text(buf, 20, 22);
  } else {
    text("시간을 맞춰 주세요", 20, 22);
  }
  int pct = board::batteryPercent();
  battery(W - 48, 30, pct, board::externalPower());
  if (pct >= 0) {
    font(Small);
    snprintf(buf, sizeof buf, "%d%%", pct);
    text(buf, W - 56, 38, MR_DATUM);
  }
  font(Clock);
  if (ok) snprintf(buf, sizeof buf, "%02d:%02d", t.tm_hour, t.tm_min);
  else snprintf(buf, sizeof buf, "--:--");
  text(buf, W / 2, 172, MC_DATUM);
  if (ok) {
    font(Ui);
    text(t.tm_hour < 12 ? "오전" : "오후", W / 2, 262, TC_DATUM);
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
  const auto& g = sudoku::game;
  bool canContinue = g.active && !g.solved;
  font(Ui);
  text(canContinue ? "이어 하기" : "새 퍼즐 시작", HOME_CONT_X + 24, HOME_CONT_Y + HOME_CONT_H / 2, ML_DATUM);
  if (canContinue) {
    char buf[48];
    snprintf(buf, sizeof buf, "스도쿠 · %s · %lu분", sudoku::levelName(g.level),
             (unsigned long)(g.elapsedSec / 60));
    font(Small);
    text(buf, HOME_CONT_X + HOME_CONT_W - 24, HOME_CONT_Y + HOME_CONT_H / 2, MR_DATUM);
  }

  font(Small);
  text("화면을 누르면 메뉴", W / 2, 752, TC_DATUM);
}

// =====================================================================
// 목록 화면 (메뉴 · 퍼즐 · 설정)
// =====================================================================
struct Item { const char* label; char sub[40]; bool enabled; const uint16_t* icon; };
static Item items[8];
static int itemCount = 0;
static int itemH = 92, itemGap = 14;
constexpr int LIST_X = 20, LIST_Y = 70, LIST_W = W - 40;

static void setItem(int i, const char* label, const char* sub, bool enabled = true,
                    const uint16_t* icon = nullptr) {
  items[i].label = label;
  items[i].icon = icon;
  snprintf(items[i].sub, sizeof items[i].sub, "%s", sub ? sub : "");
  items[i].enabled = enabled;
}

static void buildItems() {
  if (screen == Screen::Menu) {
    itemCount = 4; itemH = 92; itemGap = 14;
    setItem(0, "시계", "", true, ICON_CLOCK);
    setItem(1, "날씨", "", true, ICON_WEATHER);
    setItem(2, "퍼즐", "", true, ICON_PUZZLE);
    setItem(3, "설정", "", true, ICON_SETTINGS);
  } else if (screen == Screen::PuzzleList) {
    itemCount = 3; itemH = 92; itemGap = 14;
    const auto& g = sudoku::game;
    char sub[40] = "";
    if (g.active && !g.solved) snprintf(sub, sizeof sub, "%s 진행 중", sudoku::levelName(g.level));
    setItem(0, "스도쿠", sub, true, ICON_SUDOKU);
    setItem(1, "후토시키", "준비 중", false, ICON_FUTOSHIKI);
    setItem(2, "켄켄", "준비 중", false, ICON_KENKEN);
  } else if (screen == Screen::Settings) {
    itemCount = 4; itemH = 92; itemGap = 14;
    setItem(0, "시간 맞추기", WIFI_SSID[0] ? "Wi-Fi" : "Wi-Fi 설정 필요", WIFI_SSID[0] != 0);
    setItem(1, "화면 깨끗하게", "잔상 지우기");
    setItem(2, "터치 확인", "누른 곳 표시");
    setItem(3, "전원 끄기", "▲▼ 함께 3초도 됨");
  }
}

static int itemY(int i) { return LIST_Y + i * (itemH + itemGap); }

// 16x16 아이콘을 scale배로 그림
static void drawIcon(const uint16_t* ic, int x, int y, int scale, uint16_t color) {
  for (int r = 0; r < 16; r++)
    for (int c = 0; c < 16; c++)
      if (ic[r] & (0x8000 >> c)) display.fillRect(x + c * scale, y + r * scale, scale, scale, color);
}

static void drawItem(int i) {
  int y = itemY(i);
  display.fillRect(LIST_X, y, LIST_W, itemH, WHITE);
  bool focus = (i == sel);
  uint16_t fg = focus ? WHITE : BLACK;
  if (focus) box(LIST_X, y, LIST_W, itemH, true, 8);
  else box(LIST_X, y, LIST_W, itemH, false, 8, items[i].enabled ? 2 : 1);
  int tx = LIST_X + 24;
  if (items[i].icon) {
    drawIcon(items[i].icon, LIST_X + 20, y + (itemH - 48) / 2, 3, fg);
    tx = LIST_X + 86;
  }
  font(Ui);
  text(items[i].label, tx, y + itemH / 2, ML_DATUM, fg);
  if (items[i].sub[0]) {
    font(Small);
    text(items[i].sub, LIST_X + LIST_W - 24, y + itemH / 2, MR_DATUM, fg);
  }
}

static const char* screenTitle() {
  switch (screen) {
    case Screen::Menu: return "메뉴";
    case Screen::Weather: return "날씨";
    case Screen::PuzzleList: return "퍼즐";
    case Screen::SudokuHome:
    case Screen::Sudoku: return "스도쿠";
    case Screen::Settings: return "설정";
    case Screen::TouchTest: return "터치 확인";
    default: return "";
  }
}

static void drawSettingsInfo() {
  int y = itemY(itemCount) + 10;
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
  if (screen == Screen::Settings) drawSettingsInfo();
  font(Small);
  text("▲▼ 이동 · 가운데 선택 · 길게 뒤로", W / 2, 752, TC_DATUM);
}

static void drawWeather() {
  clear();
  drawStatus("날씨");
  font(Ui);
  text("날씨는 다음 단계에서 붙입니다", W / 2, 340, MC_DATUM);
  font(Small);
  text("Open-Meteo · 진주 · 시간대별과 주간 2쪽", W / 2, 392, MC_DATUM);
  text("길게 누르거나 위쪽 줄을 누르면 메뉴", W / 2, 752, TC_DATUM);
}

// =====================================================================
// 스도쿠 첫 화면 (이어 하기 · 새 게임 난이도 · 기록)
// =====================================================================
constexpr int SH_CONT_Y = 150, SH_CONT_H = 92;
constexpr int SH_NEW_Y = 304, SH_NEW_H = 92, SH_NEW_W = 138, SH_NEW_GAP = 13;

static bool canContinue() { return sudoku::game.active && !sudoku::game.solved; }

static void shRect(int i, int& x, int& y, int& w, int& h) {
  if (i == 0) { x = LIST_X; y = SH_CONT_Y; w = LIST_W; h = SH_CONT_H; return; }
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
    if (canContinue())
      snprintf(sub, sizeof sub, "%s · %lu분", sudoku::levelName(sudoku::game.level),
               (unsigned long)(sudoku::game.elapsedSec / 60));
    else snprintf(sub, sizeof sub, "진행 중인 판 없음");
    font(Small);
    text(sub, x + w - 24, y + h / 2, MR_DATUM, fg);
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

static void drawSudokuHome() {
  clear();
  drawStatus("스도쿠");
  drawIcon(ICON_SUDOKU, W / 2 - 32, 66, 4, BLACK);
  drawShItem(0);
  font(Small);
  text("새 게임", LIST_X + 4, SH_NEW_Y - 34);
  for (int i = 1; i <= 3; i++) drawShItem(i);

  int y = SH_NEW_Y + SH_NEW_H + 36;
  hline(LIST_X, y, LIST_W, 2);
  font(Ui);
  text("기록", LIST_X + 4, y + 18);
  font(Small);
  char buf[64];
  for (int lv = 0; lv < 3; lv++) {
    int ly = y + 72 + lv * 40;
    text(sudoku::levelName(lv), LIST_X + 4, ly, ML_DATUM);
    if (sudoku::stats.solved[lv])
      snprintf(buf, sizeof buf, "%u판 · 가장 빠름 %lu분", sudoku::stats.solved[lv],
               (unsigned long)((sudoku::stats.bestSec[lv] + 59) / 60));
    else snprintf(buf, sizeof buf, "아직 없음");
    text(buf, LIST_X + LIST_W - 4, ly, MR_DATUM);
  }
  text("▲▼ 이동 · 가운데 선택 · 길게 뒤로", W / 2, 752, TC_DATUM);
}

static void shActivate(int i) {
  if (i == 0) {
    if (!canContinue()) return;
    cursor = -1;
    go(Screen::Sudoku);
    return;
  }
  int lv = i - 1;
  if (canContinue() && pendingNewLevel != lv) {   // 진행 중인 판을 지우기 전에 한 번 더 확인
    pendingNewLevel = lv;
    for (int k = 1; k <= 3; k++) drawShItem(k);
    showPart(0, SH_NEW_Y, W, SH_NEW_H);
    return;
  }
  startNewSudoku(lv);
}

static void shMoveSel(int d) {
  int old = sel;
  sel = sel < 0 ? (d > 0 ? (canContinue() ? 0 : 1) : 3) : sel + d;
  if (sel > 3) sel = canContinue() ? 0 : 1;
  if (sel < 0 || (sel == 0 && !canContinue())) sel = 3;
  if (old >= 0) drawShItem(old);
  drawShItem(sel);
  showPart(0, SH_CONT_Y, W, SH_NEW_Y + SH_NEW_H - SH_CONT_Y);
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
  snprintf(buf, sizeof buf, "%lu분", (unsigned long)(sudokuElapsedSec() / 60));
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
  snprintf(buf, sizeof buf, "걸린 시간 %lu분", (unsigned long)(sudoku::game.elapsedSec / 60));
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
    case Screen::SudokuHome: drawSudokuHome(); break;
    case Screen::Sudoku: drawSudoku(); break;
    case Screen::TouchTest: drawTouchTest(); break;
  }
}

static void leaveSudoku() {
  if (screen != Screen::Sudoku) return;
  pauseSudokuTimer();
  sudoku::save();
  movesSinceSave = 0;
}

static void go(Screen s, bool clean) {
  leaveSudoku();
  screen = s;
  sel = -1;
  pendingNewLevel = -1;
  if (s == Screen::Sudoku) { sudokuEnterMs = millis(); memoMode = false; }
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
    case Screen::Sudoku: go(Screen::SudokuHome); break;
    case Screen::SudokuHome: go(Screen::PuzzleList); break;
    default: go(Screen::Menu); break;
  }
}

static void startNewSudoku(int level) {
  leaveSudoku();
  screen = Screen::SudokuHome;
  message("새 문제를 만드는 중…", "답이 하나뿐인 문제를 고르고 있어요");
  sudoku::newGame(level);
  cursor = -1;
  go(Screen::Sudoku);
}

static void doTimeSync() {
  message("시간 맞추는 중…", WIFI_SSID);
  bool ok = board::syncTimeWithWifi(WIFI_SSID, WIFI_PASSWORD);
  message(ok ? "시간을 맞췄습니다" : "시간을 맞추지 못했습니다",
          ok ? nullptr : "Wi-Fi 이름·비밀번호와 2.4GHz인지 확인해 주세요");
  delay(1500);
  go(Screen::Settings);
}

static void doPowerOff() {
  leaveSudoku();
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
    if (i == 0) go(Screen::SudokuHome);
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
  int a = min(old < 0 ? sel : old, sel), b = max(old < 0 ? sel : old, sel);
  int y0 = itemY(a);
  int y1 = itemY(b) + itemH;
  showPart(LIST_X, y0, LIST_W, y1 - y0);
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
    sudoku::game.elapsedSec += (millis() - sudokuEnterMs) / 1000;
    justSolved = true;
    sudoku::save();
    sudoku::recordSolve(sudoku::game.level, sudoku::game.elapsedSec);
  }
  if (sudoku::game.solved) drawSolvedBanner();
  if (justSolved) showFull();
  else showPart(0, STATUS_H, W, ACT_Y + ACT_H + 4 - STATUS_H);
  if (++movesSinceSave >= 10) { pauseSudokuTimer(); sudoku::save(); movesSinceSave = 0; }
}

static void sudokuAction(int k) {  // 0 지우기, 1 되돌리기, 2 메뉴
  if (k == 2) { go(Screen::SudokuHome); return; }
  bool changed = (k == 0) ? (cursor >= 0 && sudoku::clearCell(cursor)) : sudoku::undo();
  if (changed) refreshSudokuBody();
}

static void sudokuTap(int x, int y) {
  if (sudoku::game.solved) { go(Screen::SudokuHome); return; }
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
      const auto& g = sudoku::game;
      if (g.active && !g.solved) { cursor = -1; go(Screen::Sudoku); }
      else go(Screen::SudokuHome);
    } else {
      go(Screen::Menu);
    }
    return;
  }
  if (y < STATUS_H) { back(); return; }
  if (screen == Screen::Sudoku) { sudokuTap(x, y); return; }
  if (screen == Screen::SudokuHome) {
    for (int i = 0; i < 4; i++) {
      int bx, by, bw, bh;
      shRect(i, bx, by, bw, bh);
      if (x >= bx && x < bx + bw && y >= by && y < by + bh) { shActivate(i); return; }
    }
    return;
  }
  if (screen == Screen::Menu || screen == Screen::PuzzleList || screen == Screen::Settings) {
    for (int i = 0; i < itemCount; i++) {
      int iy = itemY(i);
      if (x >= LIST_X && x < LIST_X + LIST_W && y >= iy && y < iy + itemH) {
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
      else if (e.btn == Btn::Ok) go(Screen::SudokuHome);
      break;
    case Screen::SudokuHome:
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
  if (!gfx::begin()) {
    while (true) delay(1000);
  }
  sudoku::load();
  sudoku::loadStats();

  struct tm t;
  if (!nowTime(t) && WIFI_SSID[0]) {
    message("시간 맞추는 중…", WIFI_SSID);
    board::syncTimeWithWifi(WIFI_SSID, WIFI_PASSWORD);
  }
  screen = Screen::Home;
  drawHome();
  showFull();
  clockTick(true);
  lastInputMs = millis();
}

void loop() {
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
  if (screen != Screen::TouchTest && millis() - lastInputMs > (uint32_t)IDLE_SLEEP_SECONDS * 1000 &&
      !board::anyButtonDown()) {
    pauseSudokuTimer();
    if (screen == Screen::Sudoku && movesSinceSave > 0) { sudoku::save(); movesSinceSave = 0; }
    struct tm t;
    uint32_t secs = nowTime(t) ? (60 - t.tm_sec) + 1 : 60;
    bool byInput = board::lightSleepUntilWake(secs);
    sudokuEnterMs = millis();
    if (byInput) lastInputMs = millis();   // 버튼·터치로 깨면 바로 다시 잠들지 않음
    clockTick();
  }
  delay(15);
}
