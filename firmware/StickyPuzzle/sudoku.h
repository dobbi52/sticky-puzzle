// 스도쿠: 문제 생성(답이 하나뿐인 문제), 입력, 되돌리기, 저장
#pragma once
#include <Arduino.h>

namespace sudoku {

enum Level : uint8_t { Easy = 0, Normal = 1, Hard = 2 };
const char* levelName(uint8_t level);

struct Game {
  uint8_t level = Normal;
  uint8_t given[81] = {};     // 처음 주어진 숫자 (0 = 빈칸)
  uint8_t solution[81] = {};
  uint8_t value[81] = {};     // 현재 판 (주어진 숫자 포함)
  uint16_t notes[81] = {};    // 메모: 비트 1~9
  uint32_t elapsedSec = 0;
  bool solved = false;
  bool active = false;        // 진행 중인 판이 있는지
};

extern Game game;

void newGame(uint8_t level);          // 몇 초 걸릴 수 있음
bool isGiven(int i);
bool setValue(int i, uint8_t v);      // 같은 숫자를 다시 누르면 지움
bool toggleNote(int i, uint8_t v);
bool clearCell(int i);
bool undo();
bool hasConflict(int i);              // 같은 줄/칸/상자에 같은 숫자가 있으면 true
int countPlaced(uint8_t v);           // 판에 놓인 숫자 v의 개수
bool checkSolved();

void save();
bool load();

// 난이도별 기록
struct Stats { uint16_t solved[3]; uint32_t bestSec[3]; };
extern Stats stats;
void loadStats();
void recordSolve(uint8_t level, uint32_t sec);
}  // namespace sudoku
