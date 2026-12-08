#include "board.h"
#include "config.h"
#include <Wire.h>
#include <WiFi.h>
#include <esp_sleep.h>
#include <driver/gpio.h>

namespace board {

static TwoWire& sensorBus = Wire;    // RTC, 배터리
static TwoWire& touchBus = Wire1;    // 터치

// =====================================================================
// 공통 I2C 도우미
// =====================================================================
static bool i2cRead8(TwoWire& bus, uint8_t addr, uint8_t reg, uint8_t* buf, size_t n) {
  bus.beginTransmission(addr);
  bus.write(reg);
  if (bus.endTransmission(false) != 0) return false;
  if (bus.requestFrom((int)addr, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = bus.read();
  return true;
}

static bool i2cWrite8(TwoWire& bus, uint8_t addr, uint8_t reg, const uint8_t* buf, size_t n) {
  bus.beginTransmission(addr);
  bus.write(reg);
  for (size_t i = 0; i < n; i++) bus.write(buf[i]);
  return bus.endTransmission() == 0;
}

// =====================================================================
// 터치 GT911 (16비트 레지스터 주소)
// =====================================================================
static uint8_t gtAddr = 0;
static bool gtWasDown = false;

static bool gtRead(uint16_t reg, uint8_t* buf, size_t n) {
  touchBus.beginTransmission(gtAddr);
  touchBus.write(reg >> 8);
  touchBus.write(reg & 0xFF);
  if (touchBus.endTransmission(false) != 0) return false;
  if (touchBus.requestFrom((int)gtAddr, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = touchBus.read();
  return true;
}

static bool gtWrite(uint16_t reg, uint8_t v) {
  touchBus.beginTransmission(gtAddr);
  touchBus.write(reg >> 8);
  touchBus.write(reg & 0xFF);
  touchBus.write(v);
  return touchBus.endTransmission() == 0;
}

static bool gtProbe(uint8_t addr) {
  touchBus.beginTransmission(addr);
  return touchBus.endTransmission() == 0;
}

static void touchBegin() {
  pinMode(PIN_TOUCH_EN, OUTPUT);
  digitalWrite(PIN_TOUCH_EN, HIGH);
  delay(10);
  // 리셋할 때 INT를 LOW로 두면 주소가 0x5D로 정해집니다.
  pinMode(PIN_TOUCH_INT, OUTPUT);
  digitalWrite(PIN_TOUCH_INT, LOW);
  pinMode(PIN_TOUCH_RST, OUTPUT);
  digitalWrite(PIN_TOUCH_RST, LOW);
  delay(12);
  digitalWrite(PIN_TOUCH_RST, HIGH);
  delay(8);
  pinMode(PIN_TOUCH_INT, INPUT);
  delay(60);
  touchBus.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, 400000);
  if (gtProbe(0x5D)) gtAddr = 0x5D;
  else if (gtProbe(0x14)) gtAddr = 0x14;
  if (gtAddr) gtWrite(0x814E, 0);
}

bool touchReady() { return gtAddr != 0; }

static uint16_t lastRx = 0, lastRy = 0;
static bool lastDown = false;

// 터치 상태를 읽음. 누르고 있으면 true, 좌표는 마지막으로 읽은 값
bool touchRaw(uint16_t& rx, uint16_t& ry) {
  if (gtAddr) {
    uint8_t status = 0;
    if (gtRead(0x814E, &status, 1) && (status & 0x80)) {  // 새 데이터가 있을 때만 갱신
      uint8_t count = status & 0x0F;
      bool down = false;
      if (count > 0 && count <= 5) {
        uint8_t p[4];
        // 0x814F는 점 번호, 0x8150부터 x(2바이트), y(2바이트)
        if (gtRead(0x8150, p, 4)) {
          lastRx = p[0] | (p[1] << 8);
          lastRy = p[2] | (p[3] << 8);
          down = true;
        }
      }
      lastDown = down;
      gtWrite(0x814E, 0);
    }
  }
  rx = lastRx;
  ry = lastRy;
  return lastDown;
}

// 원시 좌표 → 화면 좌표 (Seeed 예제 demo_touch.cpp의 세로 변환을 따름)
static void mapTouch(uint16_t rx, uint16_t ry, int16_t& x, int16_t& y) {
  const int W = 480, H = 800;
  int tx = min<int>(rx, 800);
  int ty = min<int>(ry, 480);
  int lx = (tx * (W - 1) + 400) / 800;
  int ly = ((480 - ty) * (H - 1) + 240) / 480;
#if DISPLAY_ROTATION == 3
  lx = W - 1 - lx;
  ly = H - 1 - ly;
#endif
#if TOUCH_SWAP_XY
  int sx = ly * (W - 1) / (H - 1);
  int sy = lx * (H - 1) / (W - 1);
  lx = sx; ly = sy;
#endif
#if TOUCH_FLIP_X
  lx = W - 1 - lx;
#endif
#if TOUCH_FLIP_Y
  ly = H - 1 - ly;
#endif
  x = constrain(lx, 0, W - 1);
  y = constrain(ly, 0, H - 1);
}

bool pollTap(int16_t& x, int16_t& y) {
  uint16_t rx, ry;
  bool down = touchRaw(rx, ry);
  bool tap = down && !gtWasDown;
  gtWasDown = down;
  if (tap) mapTouch(rx, ry, x, y);
  return tap;
}

// =====================================================================
// 버튼
// =====================================================================
struct BtnState {
  int pin;
  bool stable = false;      // 눌림 여부(디바운스 후)
  bool raw = false;
  uint32_t rawSince = 0;
  uint32_t downAt = 0;
  bool longSent = false;
  bool suppressed = false;  // 두 버튼 동시 누름에 쓰였으면 짧게/길게 이벤트 없음
};
static BtnState btns[3] = {{PIN_BTN_OK}, {PIN_BTN_UP}, {PIN_BTN_DOWN}};
static const Btn btnIds[3] = {Btn::Ok, Btn::Up, Btn::Down};
static ButtonEvent queue[8];
static uint8_t qHead = 0, qTail = 0;
static uint32_t comboSince = 0;
static bool comboSent = false;

static void push(Btn b, BtnEvent e) {
  uint8_t next = (qTail + 1) % 8;
  if (next == qHead) return;
  queue[qTail] = {b, e};
  qTail = next;
}

bool anyButtonDown() {
  return digitalRead(PIN_BTN_OK) == LOW || digitalRead(PIN_BTN_UP) == LOW ||
         digitalRead(PIN_BTN_DOWN) == LOW;
}

ButtonEvent pollButtons() {
  uint32_t now = millis();
  for (int i = 0; i < 3; i++) {
    BtnState& s = btns[i];
    bool r = digitalRead(s.pin) == LOW;
    if (r != s.raw) { s.raw = r; s.rawSince = now; }
    if (r != s.stable && now - s.rawSince > 25) {
      s.stable = r;
      if (r) { s.downAt = now; s.longSent = false; s.suppressed = false; }
      else if (!s.longSent && !s.suppressed) push(btnIds[i], BtnEvent::Short);
    }
    if (s.stable && !s.longSent && !s.suppressed && now - s.downAt > 700 && i == 0) {
      s.longSent = true;               // 길게 누르기는 가운데 버튼만 사용
      push(btnIds[i], BtnEvent::Long);
    }
  }
  // 위·아래 버튼을 함께 3초 누르면 전원 끄기
  if (btns[1].stable && btns[2].stable) {
    btns[1].suppressed = btns[2].suppressed = true;
    if (!comboSince) comboSince = now;
    if (!comboSent && now - comboSince > 3000) { comboSent = true; push(Btn::None, BtnEvent::PowerOff); }
  } else {
    comboSince = 0;
    comboSent = false;
  }
  if (qHead == qTail) return {Btn::None, BtnEvent::None};
  ButtonEvent e = queue[qHead];
  qHead = (qHead + 1) % 8;
  return e;
}

// =====================================================================
// 시계 PCF8563 (주소 0x51, 한국 시간으로 저장)
// =====================================================================
static uint8_t bcd2bin(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static uint8_t bin2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

bool rtcRead(struct tm& t) {
  uint8_t r[7];
  if (!i2cRead8(sensorBus, 0x51, 0x02, r, 7)) return false;
  if (r[0] & 0x80) return false;  // 전원이 끊겼던 적이 있어 시간이 믿을 수 없음
  t = {};
  t.tm_sec = bcd2bin(r[0] & 0x7F);
  t.tm_min = bcd2bin(r[1] & 0x7F);
  t.tm_hour = bcd2bin(r[2] & 0x3F);
  t.tm_mday = bcd2bin(r[3] & 0x3F);
  t.tm_wday = r[4] & 0x07;
  t.tm_mon = bcd2bin(r[5] & 0x1F) - 1;
  t.tm_year = bcd2bin(r[6]) + 100;
  if (t.tm_year < 124) return false;  // 2024년 이전이면 맞춰지지 않은 것으로 봄
  return true;
}

bool rtcWrite(const struct tm& t) {
  uint8_t r[7] = {bin2bcd(t.tm_sec), bin2bcd(t.tm_min), bin2bcd(t.tm_hour), bin2bcd(t.tm_mday),
                  (uint8_t)t.tm_wday, bin2bcd(t.tm_mon + 1), bin2bcd(t.tm_year % 100)};
  return i2cWrite8(sensorBus, 0x51, 0x02, r, 7);
}

bool syncTimeWithWifi(const char* ssid, const char* pass) {
  if (!ssid || !ssid[0]) return false;
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(200);
  bool ok = false;
  if (WiFi.status() == WL_CONNECTED) {
    configTzTime("KST-9", "pool.ntp.org", "time.google.com");
    struct tm t;
    if (getLocalTime(&t, 10000)) ok = rtcWrite(t);
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  return ok;
}

// =====================================================================
// 배터리 BQ27220 (주소 0x55)
// =====================================================================
static int readWord(uint8_t reg) {
  uint8_t b[2];
  if (!i2cRead8(sensorBus, 0x55, reg, b, 2)) return -1;
  return b[0] | (b[1] << 8);
}

int batteryPercent() {
  int v = readWord(0x2C);
  return (v < 0 || v > 100) ? -1 : v;
}

int batteryMillivolts() { return readWord(0x08); }

bool externalPower() { return digitalRead(PIN_EXTERNAL_POWER) == HIGH; }

// =====================================================================
// 전원
// =====================================================================
void begin() {
  // 배터리로 켰을 때 전원이 꺼지지 않도록 가장 먼저 붙잡아 둡니다.
  pinMode(PIN_POWER_HOLD, OUTPUT);
  digitalWrite(PIN_POWER_HOLD, HIGH);
  pinMode(PIN_POWER_LOCK, OUTPUT);
  digitalWrite(PIN_POWER_LOCK, HIGH);
  pinMode(PIN_EXTERNAL_POWER, INPUT);

  // 쓰지 않는 부품은 꺼 둡니다.
  pinMode(PIN_MIC_EN, OUTPUT);
  digitalWrite(PIN_MIC_EN, LOW);
  pinMode(PIN_SD_EN, OUTPUT);
  digitalWrite(PIN_SD_EN, LOW);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);

  pinMode(PIN_BTN_OK, INPUT_PULLUP);
  pinMode(PIN_BTN_UP, INPUT_PULLUP);
  pinMode(PIN_BTN_DOWN, INPUT_PULLUP);

  sensorBus.begin(PIN_SENSOR_SDA, PIN_SENSOR_SCL, 400000);
  touchBegin();
}

void powerOff() {
  while (anyButtonDown()) delay(20);
  delay(60);
  digitalWrite(PIN_POWER_HOLD, LOW);
  digitalWrite(PIN_POWER_LOCK, LOW);
  delayMicroseconds(10);
  digitalWrite(PIN_POWER_LOCK, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_POWER_LOCK, LOW);
  delay(300);
  // USB가 꽂혀 있으면 꺼지지 않으므로 다시 시작합니다.
  digitalWrite(PIN_POWER_HOLD, HIGH);
  digitalWrite(PIN_POWER_LOCK, HIGH);
  ESP.restart();
}

bool lightSleepUntilWake(uint32_t maxSeconds) {
  const gpio_num_t pins[3] = {(gpio_num_t)PIN_BTN_OK, (gpio_num_t)PIN_BTN_UP, (gpio_num_t)PIN_BTN_DOWN};
  for (auto p : pins) gpio_wakeup_enable(p, GPIO_INTR_LOW_LEVEL);
  // 터치 INT가 평소에 HIGH일 때만 터치로 깨우기를 켭니다.
  bool touchWake = gtAddr && digitalRead(PIN_TOUCH_INT) == HIGH;
  if (touchWake) gpio_wakeup_enable((gpio_num_t)PIN_TOUCH_INT, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  esp_sleep_enable_timer_wakeup((uint64_t)maxSeconds * 1000000ULL);
  Serial.flush();
  esp_light_sleep_start();
  bool byInput = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO;
  for (auto p : pins) gpio_wakeup_disable(p);
  if (touchWake) gpio_wakeup_disable((gpio_num_t)PIN_TOUCH_INT);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  gtWasDown = false;
  lastDown = false;
  return byInput;
}

}  // namespace board
