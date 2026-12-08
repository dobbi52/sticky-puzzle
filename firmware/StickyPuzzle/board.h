// 기기 하드웨어: 전원, 버튼, 터치(GT911), 시계(PCF8563), 배터리(BQ27220)
#pragma once
#include <Arduino.h>
#include <time.h>

namespace board {

// 핀 번호 (Seeed OSHW-reTerminal-Sticky pin_config.h 기준)
constexpr int PIN_BTN_OK = 4;     // AI 버튼 (가운데)
constexpr int PIN_BTN_UP = 5;
constexpr int PIN_BTN_DOWN = 6;
constexpr int PIN_POWER_HOLD = 45;
constexpr int PIN_POWER_LOCK = 46;
constexpr int PIN_EXTERNAL_POWER = 9;
constexpr int PIN_SENSOR_SDA = 1;
constexpr int PIN_SENSOR_SCL = 0;
constexpr int PIN_TOUCH_SDA = 3;
constexpr int PIN_TOUCH_SCL = 2;
constexpr int PIN_TOUCH_EN = 42;
constexpr int PIN_TOUCH_INT = 21;
constexpr int PIN_TOUCH_RST = 41;
constexpr int PIN_BUZZER = 48;
constexpr int PIN_MIC_EN = 38;
constexpr int PIN_SD_EN = 10;

void begin();

// ---- 버튼 ----
enum class Btn : uint8_t { None, Ok, Up, Down };
enum class BtnEvent : uint8_t { None, Short, Long, PowerOff };
struct ButtonEvent { Btn btn; BtnEvent ev; };
ButtonEvent pollButtons();     // 이벤트 하나를 돌려줌 (없으면 None)
bool anyButtonDown();

// ---- 터치 ----
bool touchReady();
// 새로 누른 순간에만 true, 좌표는 화면 논리 좌표(세로 480x800)
bool pollTap(int16_t& x, int16_t& y);
// 누르고 있는 동안의 좌표 (터치 확인 화면용)
bool touchRaw(uint16_t& rx, uint16_t& ry);

// ---- 시계 ----
bool rtcRead(struct tm& t);         // false면 시간이 아직 맞춰지지 않음
bool rtcWrite(const struct tm& t);
bool syncTimeWithWifi(const char* ssid, const char* pass);  // NTP로 맞춘 뒤 RTC에 저장

// ---- 배터리 ----
int batteryPercent();                // -1이면 읽기 실패
int batteryMillivolts();
bool externalPower();

// ---- 전원 ----
void powerOff();                     // 배터리로 쓸 때 전원을 끔
bool lightSleepUntilWake(uint32_t maxSeconds);  // 버튼·터치·타이머로 깨어남, 버튼·터치면 true
}  // namespace board
