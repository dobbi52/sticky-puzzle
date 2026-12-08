// 게임 공통: 난이도별 기록
#pragma once
#include <stdint.h>

struct GameStats { uint16_t solved[3]; uint32_t bestSec[3]; };
