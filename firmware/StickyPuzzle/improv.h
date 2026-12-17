// 웹 설치 페이지(ESP Web Tools)에서 USB로 Wi-Fi를 넣을 수 있게 하는 Improv Serial 처리
// https://www.improv-wifi.com/serial/
#pragma once
#include <Arduino.h>

namespace improv {

// 저장된 Wi-Fi (없으면 config.h 값)
const char* ssid();
const char* password();
bool hasWifi();
void loadWifi();

// loop()에서 자주 부름. Wi-Fi가 새로 저장되면 true
bool poll();

}  // namespace improv
