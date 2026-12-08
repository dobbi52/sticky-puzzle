#include "futoshiki.h"
#include <Preferences.h>

namespace futoshiki {

Game game;
GameStats stats = {};

static inline int rowOf(int i) { return i / N; }
static inline int colOf(int i) { return i % N; }

// =====================================================================
// 풀이기: 줄·칸 중복 금지 + 부등호
// =====================================================================
struct Solver {
  uint8_t g[CELLS];
  const uint8_t* h;
  const uint8_t* v;
  uint16_t rowM[N], colM[N];
  int solutions, limit;
  bool randomize;

  bool fits(int i, int val) const {
    int r = rowOf(i), c = colOf(i);
    // 이웃 칸이 정해져 있으면 부등호를 확인
    if (c > 0 && h[r * (N - 1) + c - 1] && g[i - 1]) {
      int s = h[r * (N - 1) + c - 1];
      if (s == 1 && !(g[i - 1] < val)) return false;
      if (s == 2 && !(g[i - 1] > val)) return false;
    }
    if (c < N - 1 && h[r * (N - 1) + c] && g[i + 1]) {
      int s = h[r * (N - 1) + c];
      if (s == 1 && !(val < g[i + 1])) return false;
      if (s == 2 && !(val > g[i + 1])) return false;
    }
    if (r > 0 && v[(r - 1) * N + c] && g[i - N]) {
      int s = v[(r - 1) * N + c];
      if (s == 1 && !(g[i - N] < val)) return false;
      if (s == 2 && !(g[i - N] > val)) return false;
    }
    if (r < N - 1 && v[r * N + c] && g[i + N]) {
      int s = v[r * N + c];
      if (s == 1 && !(val < g[i + N])) return false;
      if (s == 2 && !(val > g[i + N])) return false;
    }
    return true;
  }

  void init(const uint8_t* src, const uint8_t* hs, const uint8_t* vs) {
    memcpy(g, src, CELLS);
    h = hs; v = vs;
    memset(rowM, 0, sizeof rowM);
    memset(colM, 0, sizeof colM);
    for (int i = 0; i < CELLS; i++)
      if (g[i]) { rowM[rowOf(i)] |= 1 << g[i]; colM[colOf(i)] |= 1 << g[i]; }
  }

  bool search() {
    int best = -1, bestCount = N + 1;
    uint16_t bestMask = 0;
    for (int i = 0; i < CELLS; i++) {
      if (g[i]) continue;
      uint16_t cand = 0;
      int count = 0;
      uint16_t used = rowM[rowOf(i)] | colM[colOf(i)];
      for (int val = 1; val <= N; val++)
        if (!(used & (1 << val)) && fits(i, val)) { cand |= 1 << val; count++; }
      if (count == 0) return false;
      if (count < bestCount) { best = i; bestCount = count; bestMask = cand; if (count == 1) break; }
    }
    if (best < 0) { solutions++; return solutions >= limit; }
    uint8_t order[N];
    int n = 0;
    for (int val = 1; val <= N; val++) if (bestMask & (1 << val)) order[n++] = val;
    if (randomize)
      for (int k = n - 1; k > 0; k--) { int j = random(k + 1); uint8_t t = order[k]; order[k] = order[j]; order[j] = t; }
    int r = rowOf(best), c = colOf(best);
    for (int k = 0; k < n; k++) {
      uint16_t bit = 1 << order[k];
      g[best] = order[k];
      rowM[r] |= bit; colM[c] |= bit;
      if (search()) return true;
      rowM[r] &= ~bit; colM[c] &= ~bit;
      g[best] = 0;
    }
    return false;
  }
};

static int countSolutions(const uint8_t* grid, const uint8_t* hs, const uint8_t* vs, int limit) {
  static Solver s;
  s.init(grid, hs, vs);
  s.solutions = 0;
  s.limit = limit;
  s.randomize = false;
  s.search();
  return s.solutions;
}

// =====================================================================
// 되돌리기
// =====================================================================
struct UndoEntry { uint8_t cell; uint8_t oldValue; uint16_t oldNotes; uint16_t group; };
static const int UNDO_MAX = 200;
static UndoEntry undoBuf[UNDO_MAX];
static int undoCount = 0;
static uint16_t groupId = 0;

static void record(int i) {
  if (undoCount == UNDO_MAX) { memmove(undoBuf, undoBuf + 1, sizeof(UndoEntry) * (UNDO_MAX - 1)); undoCount--; }
  undoBuf[undoCount++] = {(uint8_t)i, game.value[i], game.notes[i], groupId};
}

bool undo() {
  if (undoCount == 0) return false;
  uint16_t g = undoBuf[undoCount - 1].group;
  while (undoCount > 0 && undoBuf[undoCount - 1].group == g) {
    UndoEntry& e = undoBuf[--undoCount];
    game.value[e.cell] = e.oldValue;
    game.notes[e.cell] = e.oldNotes;
  }
  game.solved = false;
  return true;
}

// =====================================================================
// 새 문제: 꽉 찬 판 → 모든 부등호와 숫자를 단서로 둔 뒤, 답이 하나로 남는 동안 지움
// =====================================================================
void newGame(uint8_t level) {
  randomSeed(esp_random());
  static Solver s;
  uint8_t empty[CELLS] = {};
  uint8_t noH[N * (N - 1)] = {}, noV[(N - 1) * N] = {};
  s.init(empty, noH, noV);
  s.solutions = 0; s.limit = 1; s.randomize = true;
  s.search();
  uint8_t full[CELLS];
  memcpy(full, s.g, CELLS);

  uint8_t hs[N * (N - 1)], vs[(N - 1) * N];
  for (int r = 0; r < N; r++)
    for (int c = 0; c < N - 1; c++) hs[r * (N - 1) + c] = full[r * N + c] < full[r * N + c + 1] ? 1 : 2;
  for (int r = 0; r < N - 1; r++)
    for (int c = 0; c < N; c++) vs[r * N + c] = full[r * N + c] < full[(r + 1) * N + c] ? 1 : 2;
  uint8_t puzzle[CELLS];
  memcpy(puzzle, full, CELLS);

  // 난이도: 남길 숫자 수와 부등호 수
  const int keepGiven = level == 0 ? 4 : (level == 1 ? 2 : 0);
  const int keepSigns = level == 0 ? 32 : (level == 1 ? 24 : 0);

  // 1) 숫자 지우기
  uint8_t order[CELLS];
  for (int i = 0; i < CELLS; i++) order[i] = i;
  for (int k = CELLS - 1; k > 0; k--) { int j = random(k + 1); uint8_t t = order[k]; order[k] = order[j]; order[j] = t; }
  int givens = CELLS;
  for (int k = 0; k < CELLS && givens > keepGiven; k++) {
    int i = order[k];
    uint8_t keep = puzzle[i];
    puzzle[i] = 0;
    if (countSolutions(puzzle, hs, vs, 2) != 1) puzzle[i] = keep; else givens--;
  }
  // 2) 부등호 지우기
  const int H = N * (N - 1), V = (N - 1) * N;
  uint8_t sorder[H + V];
  for (int i = 0; i < H + V; i++) sorder[i] = i;
  for (int k = H + V - 1; k > 0; k--) { int j = random(k + 1); uint8_t t = sorder[k]; sorder[k] = sorder[j]; sorder[j] = t; }
  int signs = H + V;
  for (int k = 0; k < H + V && signs > keepSigns; k++) {
    int idx = sorder[k];
    uint8_t* slot = idx < H ? &hs[idx] : &vs[idx - H];
    uint8_t keep = *slot;
    *slot = 0;
    if (countSolutions(puzzle, hs, vs, 2) != 1) *slot = keep; else signs--;
  }

  game = Game();
  game.level = level;
  memcpy(game.given, puzzle, CELLS);
  memcpy(game.value, puzzle, CELLS);
  memcpy(game.solution, full, CELLS);
  memcpy(game.hSign, hs, sizeof hs);
  memcpy(game.vSign, vs, sizeof vs);
  game.active = true;
  undoCount = 0;
  save();
}

bool isGiven(int i) { return game.given[i] != 0; }

bool setValue(int i, uint8_t v) {
  if (isGiven(i) || game.solved) return false;
  groupId++;
  record(i);
  if (game.value[i] == v) { game.value[i] = 0; return true; }
  game.value[i] = v;
  game.notes[i] = 0;
  uint16_t bit = 1 << v;
  for (int j = 0; j < CELLS; j++) {
    if (j == i || !(game.notes[j] & bit)) continue;
    if (rowOf(j) == rowOf(i) || colOf(j) == colOf(i)) { record(j); game.notes[j] &= ~bit; }
  }
  return true;
}

bool toggleNote(int i, uint8_t v) {
  if (isGiven(i) || game.value[i] || game.solved) return false;
  groupId++;
  record(i);
  game.notes[i] ^= (1 << v);
  return true;
}

bool clearCell(int i) {
  if (isGiven(i) || game.solved || (!game.value[i] && !game.notes[i])) return false;
  groupId++;
  record(i);
  game.value[i] = 0;
  game.notes[i] = 0;
  return true;
}

bool hasConflict(int i) {
  uint8_t v = game.value[i];
  if (!v) return false;
  for (int j = 0; j < CELLS; j++)
    if (j != i && game.value[j] == v && (rowOf(j) == rowOf(i) || colOf(j) == colOf(i))) return true;
  return false;
}

bool hViolated(int k) {
  int s = game.hSign[k];
  if (!s) return false;
  int r = k / (N - 1), c = k % (N - 1);
  uint8_t a = game.value[r * N + c], b = game.value[r * N + c + 1];
  if (!a || !b) return false;
  return s == 1 ? !(a < b) : !(a > b);
}

bool vViolated(int k) {
  int s = game.vSign[k];
  if (!s) return false;
  uint8_t a = game.value[k], b = game.value[k + N];
  if (!a || !b) return false;
  return s == 1 ? !(a < b) : !(a > b);
}

bool anyMistake() {
  for (int i = 0; i < CELLS; i++) if (hasConflict(i)) return true;
  for (int k = 0; k < N * (N - 1); k++) if (hViolated(k) || vViolated(k)) return true;
  return false;
}

int countPlaced(uint8_t v) {
  int n = 0;
  for (int i = 0; i < CELLS; i++) if (game.value[i] == v) n++;
  return n;
}

bool checkSolved() {
  for (int i = 0; i < CELLS; i++) if (game.value[i] != game.solution[i]) return false;
  game.solved = true;
  return true;
}

// =====================================================================
// 저장
// =====================================================================
static const uint32_t SAVE_MAGIC = 0x46544B31;  // "FTK1"
struct SaveBlob { uint32_t magic; Game g; };

void save() {
  Preferences p;
  if (!p.begin("sticky", false)) return;
  SaveBlob b{SAVE_MAGIC, game};
  p.putBytes("futo", &b, sizeof b);
  p.end();
}

bool load() {
  Preferences p;
  if (!p.begin("sticky", true)) return false;
  SaveBlob b;
  size_t n = p.getBytes("futo", &b, sizeof b);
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
  if (p.getBytes("futostats", &st, sizeof st) == sizeof st) stats = st;
  p.end();
}

void recordSolve(uint8_t level, uint32_t sec) {
  if (level > 2) return;
  stats.solved[level]++;
  if (stats.bestSec[level] == 0 || sec < stats.bestSec[level]) stats.bestSec[level] = sec;
  Preferences p;
  if (!p.begin("sticky", false)) return;
  p.putBytes("futostats", &stats, sizeof stats);
  p.end();
}

}  // namespace futoshiki
