#include "sudoku.h"
#include <Preferences.h>

namespace sudoku {

Game game;

const char* levelName(uint8_t level) {
  switch (level) {
    case Easy: return "쉬움";
    case Hard: return "어려움";
    default: return "보통";
  }
}

// =====================================================================
// 풀이기 (비트마스크 + 후보가 가장 적은 칸부터)
// =====================================================================
static inline int rowOf(int i) { return i / 9; }
static inline int colOf(int i) { return i % 9; }
static inline int boxOf(int i) { return (i / 27) * 3 + (i % 9) / 3; }

struct Solver {
  uint8_t g[81];
  uint16_t rowM[9], colM[9], boxM[9];
  int solutions;
  int limit;
  bool randomize;

  void init(const uint8_t* src) {
    memcpy(g, src, 81);
    memset(rowM, 0, sizeof rowM);
    memset(colM, 0, sizeof colM);
    memset(boxM, 0, sizeof boxM);
    for (int i = 0; i < 81; i++)
      if (g[i]) {
        uint16_t b = 1 << g[i];
        rowM[rowOf(i)] |= b;
        colM[colOf(i)] |= b;
        boxM[boxOf(i)] |= b;
      }
  }

  bool search() {
    int best = -1, bestCount = 10;
    uint16_t bestMask = 0;
    for (int i = 0; i < 81; i++) {
      if (g[i]) continue;
      uint16_t used = rowM[rowOf(i)] | colM[colOf(i)] | boxM[boxOf(i)];
      uint16_t cand = (~used) & 0x3FE;
      int c = __builtin_popcount(cand);
      if (c == 0) return false;
      if (c < bestCount) { best = i; bestCount = c; bestMask = cand; if (c == 1) break; }
    }
    if (best < 0) { solutions++; return solutions >= limit; }
    uint8_t order[9];
    int n = 0;
    for (int v = 1; v <= 9; v++) if (bestMask & (1 << v)) order[n++] = v;
    if (randomize)
      for (int k = n - 1; k > 0; k--) { int j = random(k + 1); uint8_t t = order[k]; order[k] = order[j]; order[j] = t; }
    int r = rowOf(best), c = colOf(best), b = boxOf(best);
    for (int k = 0; k < n; k++) {
      uint16_t bit = 1 << order[k];
      g[best] = order[k];
      rowM[r] |= bit; colM[c] |= bit; boxM[b] |= bit;
      if (search()) return true;
      rowM[r] &= ~bit; colM[c] &= ~bit; boxM[b] &= ~bit;
      g[best] = 0;
    }
    return false;
  }
};

static int countSolutions(const uint8_t* grid, int limit) {
  static Solver s;
  s.init(grid);
  s.solutions = 0;
  s.limit = limit;
  s.randomize = false;
  s.search();
  return s.solutions;
}

// =====================================================================
// 되돌리기 기록 (한 번 누른 동작 = 한 묶음)
// =====================================================================
struct UndoEntry { uint8_t cell; uint8_t oldValue; uint16_t oldNotes; uint16_t group; };
static const int UNDO_MAX = 300;
static UndoEntry undoBuf[UNDO_MAX];
static int undoCount = 0;
static uint16_t groupId = 0;

static void record(int i) {
  if (undoCount == UNDO_MAX) {  // 가장 오래된 기록을 버림
    memmove(undoBuf, undoBuf + 1, sizeof(UndoEntry) * (UNDO_MAX - 1));
    undoCount--;
  }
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
// 새 문제
// =====================================================================
void newGame(uint8_t level) {
  randomSeed(esp_random());
  // 1) 꽉 찬 판을 무작위로 만듦
  static Solver s;
  uint8_t empty[81] = {};
  s.init(empty);
  s.solutions = 0;
  s.limit = 1;
  s.randomize = true;
  s.search();
  uint8_t full[81];
  memcpy(full, s.g, 81);

  // 2) 답이 하나로 유지되는 동안 숫자를 지움
  const int targetClues = level == Easy ? 40 : (level == Hard ? 25 : 32);
  uint8_t puzzle[81];
  memcpy(puzzle, full, 81);
  uint8_t order[81];
  for (int i = 0; i < 81; i++) order[i] = i;
  for (int k = 80; k > 0; k--) { int j = random(k + 1); uint8_t t = order[k]; order[k] = order[j]; order[j] = t; }
  int clues = 81;
  for (int k = 0; k < 81 && clues > targetClues; k++) {
    int i = order[k];
    uint8_t keep = puzzle[i];
    puzzle[i] = 0;
    if (countSolutions(puzzle, 2) != 1) puzzle[i] = keep;
    else clues--;
  }

  game = Game();
  game.level = level;
  memcpy(game.given, puzzle, 81);
  memcpy(game.value, puzzle, 81);
  memcpy(game.solution, full, 81);
  game.active = true;
  undoCount = 0;
  save();
}

bool isGiven(int i) { return game.given[i] != 0; }

bool setValue(int i, uint8_t v) {
  if (isGiven(i) || game.solved) return false;
  groupId++;
  record(i);
  if (game.value[i] == v) {
    game.value[i] = 0;
    return true;
  }
  game.value[i] = v;
  game.notes[i] = 0;
  // 같은 줄·칸·상자의 메모에서 이 숫자를 지움
  uint16_t bit = 1 << v;
  for (int j = 0; j < 81; j++) {
    if (j == i || !(game.notes[j] & bit)) continue;
    if (rowOf(j) == rowOf(i) || colOf(j) == colOf(i) || boxOf(j) == boxOf(i)) {
      record(j);
      game.notes[j] &= ~bit;
    }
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
  if (isGiven(i) || game.solved) return false;
  if (!game.value[i] && !game.notes[i]) return false;
  groupId++;
  record(i);
  game.value[i] = 0;
  game.notes[i] = 0;
  return true;
}

bool hasConflict(int i) {
  uint8_t v = game.value[i];
  if (!v) return false;
  for (int j = 0; j < 81; j++) {
    if (j == i || game.value[j] != v) continue;
    if (rowOf(j) == rowOf(i) || colOf(j) == colOf(i) || boxOf(j) == boxOf(i)) return true;
  }
  return false;
}

int countPlaced(uint8_t v) {
  int n = 0;
  for (int i = 0; i < 81; i++) if (game.value[i] == v) n++;
  return n;
}

bool checkSolved() {
  for (int i = 0; i < 81; i++) if (game.value[i] != game.solution[i]) return false;
  game.solved = true;
  return true;
}

// =====================================================================
// 저장 (전원이 꺼져도 남음)
// =====================================================================
static const uint32_t SAVE_MAGIC = 0x53444B31;  // "SDK1"
struct SaveBlob { uint32_t magic; Game g; };

void save() {
  Preferences p;
  if (!p.begin("sticky", false)) return;
  SaveBlob b{SAVE_MAGIC, game};
  p.putBytes("sudoku", &b, sizeof b);
  p.end();
}

bool load() {
  Preferences p;
  if (!p.begin("sticky", true)) return false;
  SaveBlob b;
  size_t n = p.getBytes("sudoku", &b, sizeof b);
  p.end();
  if (n != sizeof b || b.magic != SAVE_MAGIC) return false;
  game = b.g;
  undoCount = 0;
  return true;
}

GameStats stats = {};

void loadStats() {
  Preferences p;
  if (!p.begin("sticky", true)) return;
  GameStats st;
  if (p.getBytes("stats", &st, sizeof st) == sizeof st) stats = st;
  p.end();
}

void recordSolve(uint8_t level, uint32_t sec) {
  if (level > 2) return;
  stats.solved[level]++;
  if (stats.bestSec[level] == 0 || sec < stats.bestSec[level]) stats.bestSec[level] = sec;
  Preferences p;
  if (!p.begin("sticky", false)) return;
  p.putBytes("stats", &stats, sizeof stats);
  p.end();
}

}  // namespace sudoku
