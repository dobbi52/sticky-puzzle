#include "improv.h"
#include <WiFi.h>
#include <Preferences.h>
#include "config.h"
#include "board.h"

namespace improv {

// 패킷 종류
enum : uint8_t { TYPE_CURRENT_STATE = 1, TYPE_ERROR_STATE = 2, TYPE_RPC = 3, TYPE_RPC_RESULT = 4 };
// 상태
enum : uint8_t { STATE_READY = 2, STATE_PROVISIONING = 3, STATE_PROVISIONED = 4 };
// 오류
enum : uint8_t { ERR_NONE = 0, ERR_INVALID_RPC = 1, ERR_UNKNOWN_RPC = 2, ERR_UNABLE_TO_CONNECT = 3 };
// 명령
enum : uint8_t { CMD_WIFI_SETTINGS = 1, CMD_CURRENT_STATE = 2, CMD_DEVICE_INFO = 3, CMD_WIFI_NETWORKS = 4 };

static char savedSsid[33] = "";
static char savedPass[65] = "";

void loadWifi() {
  Preferences p;
  if (p.begin("sticky", true)) {
    p.getString("wssid", savedSsid, sizeof savedSsid);
    p.getString("wpass", savedPass, sizeof savedPass);
    p.end();
  }
}

const char* ssid() { return savedSsid[0] ? savedSsid : WIFI_SSID; }
const char* password() { return savedSsid[0] ? savedPass : WIFI_PASSWORD; }
bool hasWifi() { return ssid()[0] != 0; }

static void saveWifi(const char* s, const char* pw) {
  strlcpy(savedSsid, s, sizeof savedSsid);
  strlcpy(savedPass, pw, sizeof savedPass);
  Preferences p;
  if (p.begin("sticky", false)) {
    p.putString("wssid", savedSsid);
    p.putString("wpass", savedPass);
    p.end();
  }
}

// ---------------------------------------------------------------------
// 보내기
// ---------------------------------------------------------------------
static void sendPacket(uint8_t type, const uint8_t* data, uint8_t len) {
  uint8_t head[9] = {'I', 'M', 'P', 'R', 'O', 'V', 1, type, len};
  uint8_t sum = 0;
  for (uint8_t b : head) sum += b;
  for (int i = 0; i < len; i++) sum += data[i];
  Serial.write(head, 9);
  if (len) Serial.write(data, len);
  Serial.write(sum);
  Serial.write('\n');
  Serial.flush();
}

static void sendState(uint8_t st) { sendPacket(TYPE_CURRENT_STATE, &st, 1); }
static void sendError(uint8_t err) { sendPacket(TYPE_ERROR_STATE, &err, 1); }

// RPC 결과: [명령, 전체 길이, (길이, 글자)...]
static void sendResult(uint8_t cmd, const char* const* strs, int n) {
  uint8_t buf[250];
  int pos = 2;
  for (int i = 0; i < n; i++) {
    int l = strlen(strs[i]);
    if (pos + 1 + l > (int)sizeof buf) break;
    buf[pos++] = l;
    memcpy(buf + pos, strs[i], l);
    pos += l;
  }
  buf[0] = cmd;
  buf[1] = pos - 2;
  sendPacket(TYPE_RPC_RESULT, buf, pos);
}

static uint8_t currentState() { return hasWifi() ? STATE_PROVISIONED : STATE_READY; }

// ---------------------------------------------------------------------
// 명령 처리
// ---------------------------------------------------------------------
static bool handleRpc(const uint8_t* d, int len) {
  if (len < 2) { sendError(ERR_INVALID_RPC); return false; }
  uint8_t cmd = d[0], dlen = d[1];
  const uint8_t* p = d + 2;
  if (2 + dlen > len) { sendError(ERR_INVALID_RPC); return false; }

  switch (cmd) {
    case CMD_CURRENT_STATE: {
      uint8_t st = currentState();
      sendState(st);
      if (st == STATE_PROVISIONED) sendResult(CMD_CURRENT_STATE, nullptr, 0);
      return false;
    }
    case CMD_DEVICE_INFO: {
      const char* info[4] = {"Sticky 퍼즐", FIRMWARE_VERSION_WEB, "ESP32-S3", "reTerminal Sticky"};
      sendResult(CMD_DEVICE_INFO, info, 4);
      return false;
    }
    case CMD_WIFI_NETWORKS: {
      WiFi.mode(WIFI_STA);
      int n = WiFi.scanNetworks();
      for (int i = 0; i < n && i < 20; i++) {
        char rssi[8];
        snprintf(rssi, sizeof rssi, "%d", (int)WiFi.RSSI(i));
        String name = WiFi.SSID(i);
        if (name.length() == 0) continue;
        const char* row[3] = {name.c_str(), rssi, WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "NO" : "YES"};
        sendResult(CMD_WIFI_NETWORKS, row, 3);
      }
      sendResult(CMD_WIFI_NETWORKS, nullptr, 0);   // 목록 끝
      WiFi.scanDelete();
      WiFi.mode(WIFI_OFF);
      return false;
    }
    case CMD_WIFI_SETTINGS: {
      if (dlen < 2) { sendError(ERR_INVALID_RPC); return false; }
      uint8_t sl = p[0];
      if (1 + sl + 1 > dlen) { sendError(ERR_INVALID_RPC); return false; }
      uint8_t pl = p[1 + sl];
      if (1 + sl + 1 + pl > dlen || sl > 32 || pl > 64) { sendError(ERR_INVALID_RPC); return false; }
      char s[33], pw[65];
      memcpy(s, p + 1, sl); s[sl] = 0;
      memcpy(pw, p + 2 + sl, pl); pw[pl] = 0;
      sendState(STATE_PROVISIONING);
      // 연결되는지 확인하면서 시계도 맞춤
      WiFi.mode(WIFI_STA);
      WiFi.begin(s, pw);
      uint32_t start = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(200);
      bool ok = WiFi.status() == WL_CONNECTED;
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      if (!ok) {
        sendError(ERR_UNABLE_TO_CONNECT);
        sendState(currentState());
        return false;
      }
      saveWifi(s, pw);
      sendState(STATE_PROVISIONED);
      sendResult(CMD_WIFI_SETTINGS, nullptr, 0);
      board::syncTimeWithWifi(s, pw);
      return true;
    }
    default:
      sendError(ERR_UNKNOWN_RPC);
      return false;
  }
}

// ---------------------------------------------------------------------
// 받기: "IMPROV" 1 type len data... checksum
// ---------------------------------------------------------------------
static uint8_t rx[256];
static int rxLen = 0;

bool poll() {
  bool changed = false;
  while (Serial.available()) {
    uint8_t b = Serial.read();
    if (rxLen < 6) {
      static const char* H = "IMPROV";
      if (b == (uint8_t)H[rxLen]) rx[rxLen++] = b;
      else rxLen = (b == 'I') ? (rx[0] = b, 1) : 0;
      continue;
    }
    rx[rxLen++] = b;
    if (rxLen < 9) continue;
    int need = 9 + rx[8] + 1;
    if (rx[6] != 1 || need > (int)sizeof rx) { rxLen = 0; continue; }
    if (rxLen < need) continue;
    uint8_t sum = 0;
    for (int i = 0; i < need - 1; i++) sum += rx[i];
    if (sum == rx[need - 1] && rx[7] == TYPE_RPC) {
      if (handleRpc(rx + 9, rx[8])) changed = true;
    }
    rxLen = 0;
  }
  return changed;
}

}  // namespace improv
