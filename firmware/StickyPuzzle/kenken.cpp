#include "kenken.h"
#include <Preferences.h>

namespace kenken {

Game game;
GameStats stats = {};

static inline int rowOf(int i) { return i / N; }
static inline int colOf(int i) { return i % N; }

static void shuffle(uint8_t* a, int n) {
  for (int k = n - 1; k > 0; k--) { int j = random(k + 1); uint8_t t = a[k]; a[k] = a[j]; a[j] = t; }
}

static int neighbours(int i, uint8_t* out) {
  int n = 0, r = rowOf(i), c = colOf(i);
  if (r > 0) out[n++] = i - N;
  if (r < N - 1) out[n++] = i + N;
  if (c > 0) out[n++] = i - 1;
  if (c < N - 1) out[n++] = i + 1;
  return n;
}

// 문제(묶음 구성)만 담는 구조
struct Puzzle {
  uint8_t cage[CELLS];
  uint8_t op[CELLS];
  uint16_t target[CELLS];
  uint8_t count;
  uint8_t cells[CELLS][4];   // 묶음별 칸 (최대 4칸)
  uint8_t size[CELLS];
  void index() {
    memset(size, 0, sizeof size);
    for (int i = 0; i < CELLS; i++) { uint8_t k = cage[i]; cells[k][size[k]++] = i; }
  }
};

// =====================================================================
// 풀이기: 줄·칸 중복 금지 + 묶음 계산
// =====================================================================
struct Solver {
  uint8_t g[CELLS];
  uint16_t rowM[N], colM[N];
  const Puzzle* p;
  int solutions, limit;
  bool randomize;

  bool fits(int i, int v) const {
    int k = p->cage[i];
    int t = p->target[k];
    int s = v, prod = v, filled = 0, other = 0;
    for (int n = 0; n < p->size[k]; n++) {
      int j = p->cells[k][n];
      if (j == i || !g[j]) continue;
      s += g[j]; prod *= g[j]; filled++; other = g[j];
    }
    int rem = p->size[k] - 1 - filled;
    switch (p->op[k]) {
      case OpNone: return v == t;
      case OpAdd: return rem == 0 ? s == t : (s + rem <= t && s + rem * N >= t);
      case OpMul: return rem == 0 ? prod == t : (t % prod == 0);
      case OpSub: return rem == 0 ? abs(other - v) == t : (v + t <= N || v - t >= 1);
      case OpDiv: return rem == 0 ? (other * t == v || v * t == other) : (v * t <= N || v % t == 0);
    }
    return false;
  }

  void init(const Puzzle* pz) {
    p = pz;
    memset(g, 0, sizeof g);
    memset(rowM, 0, sizeof rowM);
    memset(colM, 0, sizeof colM);
  }

  bool search() {
    int best = -1, bestCount = N + 1;
    uint16_t bestMask = 0;
    for (int i = 0; i < CELLS; i++) {
      if (g[i]) continue;
      uint16_t used = rowM[rowOf(i)] | colM[colOf(i)], cand = 0;
      int count = 0;
      for (int v = 1; v <= N; v++)
        if (!(used & (1 << v)) && fits(i, v)) { cand |= 1 << v; count++; }
      if (count == 0) return false;
      if (count < bestCount) { best = i; bestCount = count; bestMask = cand; if (count == 1) break; }
    }
    if (best < 0) { solutions++; return solutions >= limit; }
    uint8_t order[N];
    int n = 0;
    for (int v = 1; v <= N; v++) if (bestMask & (1 << v)) order[n++] = v;
    if (randomize) shuffle(order, n);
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

// 무작위로 꽉 찬 6x6 라틴 방진
static void randomFull(uint8_t* full) {
  uint8_t g[CELLS] = {};
  uint16_t rowM[N] = {}, colM[N] = {};
  struct F {
    uint8_t* g; uint16_t* rowM; uint16_t* colM;
    bool fill(int i) {
      if (i == CELLS) return true;
      uint8_t order[N] = {1, 2, 3, 4, 5, 6};
      shuffle(order, N);
      int r = i / N, c = i % N;
      for (int k = 0; k < N; k++) {
        uint16_t bit = 1 << order[k];
        if ((rowM[r] | colM[c]) & bit) continue;
        g[i] = order[k]; rowM[r] |= bit; colM[c] |= bit;
        if (fill(i + 1)) return true;
        rowM[r] &= ~bit; colM[c] &= ~bit; g[i] = 0;
      }
      return false;
    }
  } f{g, rowM, colM};
  f.fill(0);
  memcpy(full, g, CELLS);
}

// 난이도: 묶음 최대 크기, 나눗셈·곱셈 사용, 한 칸짜리 묶음 수
struct LevelRule { uint8_t maxSize; bool mulDiv; uint8_t singleMin, singleMax; };
static const LevelRule RULES[3] = {{2, false, 3, 5}, {3, true, 1, 2}, {4, true, 0, 0}};

static void makeCages(const uint8_t* full, uint8_t level, Puzzle& pz) {
  const LevelRule& L = RULES[level > 2 ? 1 : level];
  int8_t cage[CELLS];
  memset(cage, -1, sizeof cage);
  int want = L.singleMin + random(L.singleMax - L.singleMin + 1);
  uint8_t order[CELLS];
  for (int i = 0; i < CELLS; i++) order[i] = i;
  shuffle(order, CELLS);
  int n = 0, singles = 0;
  for (int o = 0; o < CELLS; o++) {
    int st = order[o];
    if (cage[st] >= 0) continue;
    int size = 2 + random(L.maxSize - 1);
    if (singles < want) { size = 1; singles++; }
    uint8_t cells[4] = {(uint8_t)st};
    int cnt = 1;
    cage[st] = n;
    while (cnt < size) {
      uint8_t frontier[16]; int fn = 0;
      for (int a = 0; a < cnt; a++) {
        uint8_t nb[4]; int m = neighbours(cells[a], nb);
        for (int b = 0; b < m; b++) {
          if (cage[nb[b]] >= 0) continue;
          bool dup = false;
          for (int q = 0; q < fn; q++) if (frontier[q] == nb[b]) dup = true;
          if (!dup) frontier[fn++] = nb[b];
        }
      }
      if (fn == 0) break;
      int y = frontier[random(fn)];
      cage[y] = n;
      cells[cnt++] = y;
    }
    n++;
  }
  // 원하지 않은 한 칸짜리는 옆 묶음에 붙임
  auto sizeOf = [&](int k) { int s = 0; for (int i = 0; i < CELLS; i++) if (cage[i] == k) s++; return s; };
  int seen = 0;
  for (int i = 0; i < CELLS; i++) {
    if (sizeOf(cage[i]) != 1 || ++seen <= want) continue;
    uint8_t nb[4], ok[4]; int m = neighbours(i, nb), okn = 0;
    for (int b = 0; b < m; b++) if (sizeOf(cage[nb[b]]) < L.maxSize) ok[okn++] = nb[b];
    if (okn) cage[i] = cage[ok[random(okn)]];
  }
  // 번호를 0부터 차례로
  int8_t map[CELLS];
  memset(map, -1, sizeof map);
  int m = 0;
  for (int i = 0; i < CELLS; i++) {
    if (map[cage[i]] < 0) map[cage[i]] = m++;
    pz.cage[i] = map[cage[i]];
  }
  pz.count = m;
  pz.index();
  // 계산과 목표 수
  for (int k = 0; k < m; k++) {
    int sz = pz.size[k];
    int vals[4], a = 0, b = 99, sum = 0, prod = 1;
    for (int q = 0; q < sz; q++) {
      vals[q] = full[pz.cells[k][q]];
      a = max(a, vals[q]); b = min(b, vals[q]);
      sum += vals[q]; prod *= vals[q];
    }
    if (sz == 1) { pz.op[k] = OpNone; pz.target[k] = vals[0]; continue; }
    uint8_t cand[8]; int cn = 0;
    cand[cn++] = OpAdd;
    if (L.mulDiv) cand[cn++] = OpMul;
    if (sz == 2) {
      cand[cn++] = OpSub; cand[cn++] = OpSub;
      if (L.mulDiv && a % b == 0) { cand[cn++] = OpDiv; cand[cn++] = OpDiv; cand[cn++] = OpDiv; }
    }
    uint8_t op = cand[random(cn)];
    pz.op[k] = op;
    pz.target[k] = op == OpAdd ? sum : op == OpMul ? prod : op == OpSub ? a - b : a / b;
  }
}

static int countSolutions(const Puzzle& pz, int limit) {
  static Solver s;
  s.init(&pz);
  s.solutions = 0; s.limit = limit; s.randomize = false;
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
// 새 문제: 꽉 찬 판 → 묶음 나누기 → 답이 하나뿐일 때까지 다시
// =====================================================================
void newGame(uint8_t level) {
  randomSeed(esp_random());
  static Puzzle pz;
  uint8_t full[CELLS];
  for (int tries = 0; tries < 300; tries++) {
    randomFull(full);
    makeCages(full, level, pz);
    if (countSolutions(pz, 2) == 1) break;
  }
  game = Game();
  game.level = level;
  memcpy(game.cage, pz.cage, CELLS);
  memcpy(game.op, pz.op, sizeof pz.op);
  memcpy(game.target, pz.target, sizeof pz.target);
  game.cageCount = pz.count;
  memcpy(game.solution, full, CELLS);
  game.active = true;
  undoCount = 0;
  save();
}

bool setValue(int i, uint8_t v) {
  if (game.solved) return false;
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
  if (game.value[i] || game.solved) return false;
  groupId++;
  record(i);
  game.notes[i] ^= (1 << v);
  return true;
}

bool clearCell(int i) {
  if (game.solved || (!game.value[i] && !game.notes[i])) return false;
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

bool cageWrong(int k) {
  int a = 0, b = 99, sum = 0, prod = 1, n = 0;
  for (int i = 0; i < CELLS; i++) {
    if (game.cage[i] != k) continue;
    int v = game.value[i];
    if (!v) return false;
    a = max(a, v); b = min(b, v); sum += v; prod *= v; n++;
  }
  if (n == 0) return false;
  int t = game.target[k];
  switch (game.op[k]) {
    case OpNone: return a != t;
    case OpAdd: return sum != t;
    case OpMul: return prod != t;
    case OpSub: return a - b != t;
    case OpDiv: return a != b * t;
  }
  return false;
}

bool isCageLabelCell(int i) {
  for (int j = 0; j < i; j++) if (game.cage[j] == game.cage[i]) return false;
  return true;
}

void cageLabel(int k, char* out, size_t n) {
  static const char* OPS[] = {"", "+", "-", "×", "÷"};
  snprintf(out, n, "%u%s", game.target[k], OPS[game.op[k] % 5]);
}

bool anyMistake() {
  for (int i = 0; i < CELLS; i++) if (hasConflict(i)) return true;
  for (int k = 0; k < game.cageCount; k++) if (cageWrong(k)) return true;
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
static const uint32_t SAVE_MAGIC = 0x4B4B4E31;  // "KKN1"
struct SaveBlob { uint32_t magic; Game g; };

void save() {
  Preferences p;
  if (!p.begin("sticky", false)) return;
  SaveBlob b{SAVE_MAGIC, game};
  p.putBytes("kenken", &b, sizeof b);
  p.end();
}

bool load() {
  Preferences p;
  if (!p.begin("sticky", true)) return false;
  SaveBlob b;
  size_t n = p.getBytes("kenken", &b, sizeof b);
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
  if (p.getBytes("kenstats", &st, sizeof st) == sizeof st) stats = st;
  p.end();
}

void recordSolve(uint8_t level, uint32_t sec) {
  if (level > 2) return;
  stats.solved[level]++;
  if (stats.bestSec[level] == 0 || sec < stats.bestSec[level]) stats.bestSec[level] = sec;
  Preferences p;
  if (!p.begin("sticky", false)) return;
  p.putBytes("kenstats", &stats, sizeof stats);
  p.end();
}

}  // namespace kenken
