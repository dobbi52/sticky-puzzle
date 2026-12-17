#include "nonogram.h"
#include "nonogram_pics.h"
#include "sudoku.h"
#include <Preferences.h>

namespace nonogram {

Game game;
GameStats stats = {};
uint32_t picsDone = 0;

int picCount() { return sizeof(PICS) / sizeof(PICS[0]); }
const char* picName(int k) { return (k >= 0 && k < picCount()) ? PICS[k].name : ""; }
int nextPic() {
  for (int k = 0; k < picCount(); k++) if (!(picsDone & (1UL << k))) return k;
  return -1;
}
int picsDoneCount() {
  int n = 0;
  for (int k = 0; k < picCount(); k++) if (picsDone & (1UL << k)) n++;
  return n;
}
void levelText(char* out, size_t n) {
  if (game.level == PICTURE) snprintf(out, n, "그림 %d", game.pic + 1);
  else snprintf(out, n, "%s", sudoku::levelName(game.level));
}

// 한 줄(길이 N)의 단서. 0 아닌 칸이 아니라 값 1인 칸만 칠한 칸으로 셈
static int clueOf(const uint8_t* line, int step, uint8_t* out) {
  int n = 0, run = 0;
  for (int k = 0; k < N; k++) {
    if (line[k * step] == 1) run++;
    else if (run) { if (n < MAX_CLUES) out[n] = run; n++; run = 0; }
  }
  if (run) { if (n < MAX_CLUES) out[n] = run; n++; }
  return n;
}

// =====================================================================
// 줄 단위 풀이: known -1 모름, 0 빈칸, 1 칠함
// =====================================================================
struct LineSolver {
  const uint8_t* cl; int cn;
  const int8_t* known;
  bool canF[N], canE[N];
  uint8_t cur[N];
  bool any;

  void place(int ci, int pos) {
    if (ci == cn) {
      for (int i = pos; i < N; i++) if (known[i] == 1) return;
      for (int i = 0; i < N; i++) { if (i < pos && cur[i]) canF[i] = true; else canE[i] = true; }
      any = true;
      return;
    }
    int len = cl[ci], rest = 0;
    for (int k = ci + 1; k < cn; k++) rest += cl[k] + 1;
    for (int st = pos; st + len + rest <= N; st++) {
      if (st > pos && known[st - 1] == 1) break;
      bool ok = true;
      for (int i = st; i < st + len; i++) if (known[i] == 0) { ok = false; break; }
      if (ok && st + len < N && known[st + len] == 1) ok = false;
      if (ok) {
        for (int i = pos; i < st; i++) cur[i] = 0;
        for (int i = st; i < st + len; i++) cur[i] = 1;
        if (st + len < N) cur[st + len] = 0;
        place(ci + 1, min(N, st + len + 1));
      }
      if (known[st] == 1) break;
    }
  }

  // 결과를 out에 씀. 모순이면 false
  bool solve(const uint8_t* clues, int count, const int8_t* k, int8_t* out) {
    cl = clues; cn = count; known = k; any = false;
    memset(canF, 0, sizeof canF); memset(canE, 0, sizeof canE); memset(cur, 0, sizeof cur);
    place(0, 0);
    if (!any) return false;
    for (int i = 0; i < N; i++)
      out[i] = known[i] != -1 ? known[i] : (canF[i] && !canE[i]) ? 1 : (canE[i] && !canF[i]) ? 0 : -1;
    return true;
  }
};

static bool logicSolvable(const Game& g) {
  static LineSolver ls;
  int8_t grid[CELLS];
  memset(grid, -1, sizeof grid);
  int8_t line[N], out[N];
  bool changed = true;
  while (changed) {
    changed = false;
    for (int r = 0; r < N; r++) {
      for (int c = 0; c < N; c++) line[c] = grid[r * N + c];
      if (!ls.solve(g.rowClue[r], g.rowN[r], line, out)) return false;
      for (int c = 0; c < N; c++) if (out[c] != line[c]) { grid[r * N + c] = out[c]; changed = true; }
    }
    for (int c = 0; c < N; c++) {
      for (int r = 0; r < N; r++) line[r] = grid[r * N + c];
      if (!ls.solve(g.colClue[c], g.colN[c], line, out)) return false;
      for (int r = 0; r < N; r++) if (out[r] != line[r]) { grid[r * N + c] = out[r]; changed = true; }
    }
  }
  for (int i = 0; i < CELLS; i++) if (grid[i] == -1) return false;
  return true;
}

static void makeClues(Game& g) {
  for (int k = 0; k < N; k++) {
    g.rowN[k] = min(clueOf(g.sol + k * N, 1, g.rowClue[k]), MAX_CLUES);
    g.colN[k] = min(clueOf(g.sol + k, N, g.colClue[k]), MAX_CLUES);
  }
}

// =====================================================================
// 되돌리기
// =====================================================================
struct UndoEntry { uint8_t cell; uint8_t old; uint16_t group; };
static const int UNDO_MAX = 300;
static UndoEntry undoBuf[UNDO_MAX];
static int undoCount = 0;
static uint16_t groupId = 0;

static void record(int i) {
  if (undoCount == UNDO_MAX) { memmove(undoBuf, undoBuf + 1, sizeof(UndoEntry) * (UNDO_MAX - 1)); undoCount--; }
  undoBuf[undoCount++] = {(uint8_t)i, game.cells[i], groupId};
}

bool undo() {
  if (undoCount == 0) return false;
  uint16_t g = undoBuf[undoCount - 1].group;
  while (undoCount > 0 && undoBuf[undoCount - 1].group == g) {
    UndoEntry& e = undoBuf[--undoCount];
    game.cells[e.cell] = e.old;
  }
  game.solved = false;
  return true;
}

// =====================================================================
// 새 문제
// =====================================================================
static const uint8_t DENSITY[3] = {65, 56, 47};   // 칠한 칸 비율(%)

void newGame(uint8_t level, int pic) {
  randomSeed(esp_random());
  static Game g;
  g = Game();
  g.level = level;
  if (level == PICTURE) {
    if (pic < 0 || pic >= picCount()) pic = 0;
    g.pic = pic;
    for (int i = 0; i < CELLS; i++) g.sol[i] = PICS[pic].rows[i] == '#';
    makeClues(g);
  } else {
    uint8_t d = DENSITY[level > 2 ? 1 : level];
    for (int tries = 0; tries < 500; tries++) {
      for (int i = 0; i < CELLS; i++) g.sol[i] = (uint8_t)random(100) < d;
      makeClues(g);
      bool tooMany = false;
      for (int k = 0; k < N; k++) if (g.rowN[k] > MAX_CLUES || g.colN[k] > MAX_CLUES) tooMany = true;
      if (!tooMany && logicSolvable(g)) break;
    }
  }
  g.active = true;
  game = g;
  undoCount = 0;
  save();
}

bool tapCell(int i, uint8_t mode) {
  if (game.solved || i < 0 || i >= CELLS) return false;
  uint8_t old = game.cells[i];
  uint8_t nv = mode == 0 ? (old == 1 ? 0 : 1) : (old == 2 ? 0 : 2);
  groupId++;
  record(i);
  game.cells[i] = nv;
  return true;
}

bool restart() {
  if (game.solved) return false;
  groupId++;
  bool any = false;
  for (int i = 0; i < CELLS; i++)
    if (game.cells[i]) { record(i); game.cells[i] = 0; any = true; }
  return any;
}

static uint8_t lineState(const uint8_t* line, int step, const uint8_t* cl, int cn) {
  int filled = 0, need = 0;
  for (int k = 0; k < N; k++) if (line[k * step] == 1) filled++;
  for (int k = 0; k < cn; k++) need += cl[k];
  if (filled > need) return 2;
  uint8_t mine[N];
  int n = clueOf(line, step, mine);
  if (n != cn) return 0;
  for (int k = 0; k < n; k++) if (mine[k] != cl[k]) return 0;
  return 1;
}

uint8_t rowState(int r) { return lineState(game.cells + r * N, 1, game.rowClue[r], game.rowN[r]); }
uint8_t colState(int c) { return lineState(game.cells + c, N, game.colClue[c], game.colN[c]); }

bool checkSolved() {
  for (int k = 0; k < N; k++) if (rowState(k) != 1 || colState(k) != 1) return false;
  for (int i = 0; i < CELLS; i++) if (game.cells[i] == 2) game.cells[i] = 0;   // 다 풀면 X 표시는 지움
  game.solved = true;
  return true;
}

// =====================================================================
// 저장
// =====================================================================
static const uint32_t SAVE_MAGIC = 0x4E4E4731;  // "NNG1"
struct SaveBlob { uint32_t magic; Game g; };

void save() {
  Preferences p;
  if (!p.begin("sticky", false)) return;
  SaveBlob b{SAVE_MAGIC, game};
  p.putBytes("nono", &b, sizeof b);
  p.end();
}

bool load() {
  Preferences p;
  if (!p.begin("sticky", true)) return false;
  SaveBlob b;
  size_t n = p.getBytes("nono", &b, sizeof b);
  p.end();
  if (n != sizeof b || b.magic != SAVE_MAGIC) return false;
  game = b.g;
  undoCount = 0;
  return true;
}

void loadStats() {
  Preferences p;
  if (!p.begin("sticky", true)) return;
  GameStats st;
  if (p.getBytes("nonostats", &st, sizeof st) == sizeof st) stats = st;
  picsDone = p.getULong("nonopics", 0);
  p.end();
}

void recordSolve() {
  Preferences p;
  if (game.level == PICTURE) {
    picsDone |= 1UL << game.pic;
    if (p.begin("sticky", false)) { p.putULong("nonopics", picsDone); p.end(); }
    return;
  }
  uint8_t lv = game.level;
  if (lv > 2) return;
  stats.solved[lv]++;
  if (stats.bestSec[lv] == 0 || game.elapsedSec < stats.bestSec[lv]) stats.bestSec[lv] = game.elapsedSec;
  if (p.begin("sticky", false)) { p.putBytes("nonostats", &stats, sizeof stats); p.end(); }
}

}  // namespace nonogram
