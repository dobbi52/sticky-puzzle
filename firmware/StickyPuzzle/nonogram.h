// 노노그램 10x10: 그림 문제 20개 + 무작위 문제(줄 단위 논리만으로 풀리는 것만), 입력, 되돌리기, 저장
#pragma once
#include <Arduino.h>
#include "common.h"

namespace nonogram {

constexpr int N = 10;
constexpr int CELLS = N * N;
constexpr int MAX_CLUES = 5;
constexpr uint8_t PICTURE = 3;     // level 값이 3이면 그림 문제

struct Game {
  uint8_t level = 1;               // 0~2 무작위 난이도, 3 그림 문제
  int8_t pic = -1;
  uint8_t sol[CELLS] = {};
  uint8_t cells[CELLS] = {};       // 0 빈칸, 1 칠함, 2 X 표시
  uint8_t rowClue[N][MAX_CLUES] = {};
  uint8_t rowN[N] = {};
  uint8_t colClue[N][MAX_CLUES] = {};
  uint8_t colN[N] = {};
  uint32_t elapsedSec = 0;
  bool solved = false;
  bool active = false;
};

extern Game game;
extern GameStats stats;
extern uint32_t picsDone;          // 다 푼 그림 (비트)

int picCount();
const char* picName(int k);
int nextPic();                     // 아직 안 푼 첫 그림, 다 풀었으면 -1
int picsDoneCount();
void levelText(char* out, size_t n);   // "보통" 또는 "그림 7"

void newGame(uint8_t level, int pic = 0);
bool tapCell(int i, uint8_t mode);     // mode 0 칠하기, 1 X 표시
bool undo();
bool restart();
// 줄 상태: 0 보통, 1 단서와 맞음, 2 칠한 칸이 너무 많음
uint8_t rowState(int r);
uint8_t colState(int c);
bool checkSolved();

void save();
bool load();
void loadStats();
void recordSolve();
}  // namespace nonogram
