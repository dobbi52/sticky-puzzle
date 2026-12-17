// 켄켄 6x6: 묶음(케이지)마다 목표 수와 계산, 문제 생성(답이 하나뿐인 문제), 입력, 되돌리기, 저장
#pragma once
#include <Arduino.h>
#include "common.h"

namespace kenken {

constexpr int N = 6;
constexpr int CELLS = N * N;

// 계산: 0 한 칸짜리(숫자만), 1 더하기, 2 빼기, 3 곱하기, 4 나누기
enum Op : uint8_t { OpNone = 0, OpAdd, OpSub, OpMul, OpDiv };

struct Game {
  uint8_t level = 1;
  uint8_t cage[CELLS] = {};      // 칸마다 묶음 번호
  uint8_t op[CELLS] = {};        // 묶음 번호별 계산
  uint16_t target[CELLS] = {};   // 묶음 번호별 목표 수
  uint8_t cageCount = 0;
  uint8_t solution[CELLS] = {};
  uint8_t value[CELLS] = {};
  uint16_t notes[CELLS] = {};
  uint32_t elapsedSec = 0;
  bool solved = false;
  bool active = false;
};

extern Game game;
extern GameStats stats;

void newGame(uint8_t level);     // 1초 안쪽
bool setValue(int i, uint8_t v);
bool toggleNote(int i, uint8_t v);
bool clearCell(int i);
bool undo();
bool hasConflict(int i);         // 같은 줄·칸에 같은 숫자
bool cageWrong(int k);           // 묶음이 다 찼는데 계산이 안 맞음
bool isCageLabelCell(int i);     // 묶음 첫 칸(목표 수를 적는 칸)
void cageLabel(int k, char* out, size_t n);
bool anyMistake();
int countPlaced(uint8_t v);
bool checkSolved();

void save();
bool load();
void loadStats();
void recordSolve(uint8_t level, uint32_t sec);
}  // namespace kenken
