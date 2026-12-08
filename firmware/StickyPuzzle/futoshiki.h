// 후토시키 6x6: 문제 생성(답이 하나뿐인 문제), 입력, 되돌리기, 저장
#pragma once
#include <Arduino.h>
#include "common.h"

namespace futoshiki {

constexpr int N = 6;
constexpr int CELLS = N * N;

// 부등호: 0 없음, 1 앞쪽(왼쪽·위쪽)이 작음, 2 앞쪽이 큼
struct Game {
  uint8_t level = 1;
  uint8_t given[CELLS] = {};
  uint8_t solution[CELLS] = {};
  uint8_t value[CELLS] = {};
  uint16_t notes[CELLS] = {};
  uint8_t hSign[N * (N - 1)] = {};  // (r, c)와 (r, c+1) 사이: 인덱스 r*(N-1)+c
  uint8_t vSign[(N - 1) * N] = {};  // (r, c)와 (r+1, c) 사이: 인덱스 r*N+c
  uint32_t elapsedSec = 0;
  bool solved = false;
  bool active = false;
};

extern Game game;
extern GameStats stats;

void newGame(uint8_t level);
bool isGiven(int i);
bool setValue(int i, uint8_t v);
bool toggleNote(int i, uint8_t v);
bool clearCell(int i);
bool undo();
bool hasConflict(int i);          // 같은 줄·칸에 같은 숫자
bool hViolated(int k);            // 가로 부등호 k를 어겼는지
bool vViolated(int k);
bool anyMistake();
int countPlaced(uint8_t v);
bool checkSolved();

void save();
bool load();
void loadStats();
void recordSolve(uint8_t level, uint32_t sec);
}  // namespace futoshiki
