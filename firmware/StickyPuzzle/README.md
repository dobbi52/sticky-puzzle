# Sticky 퍼즐 (시제품 0.1)

reTerminal Sticky에서 시계 + 퍼즐을 쓰는 펌웨어입니다.
이번 시제품에 들어 있는 것: 홈(시계), 메뉴, 퍼즐 목록, 스도쿠, 후토시키, 켄켄, 노노그램, 설정, 터치 확인.
날씨는 자리만 있고 다음 단계에서 붙입니다.

## 0. 가장 쉬운 방법: 웹에서 설치

PC의 크롬이나 엣지로 아래 주소를 열고 `설치하기`를 누르면 됩니다. Arduino IDE가 필요 없고, 설치가 끝나면 같은 창에서 Wi-Fi를 넣습니다.
https://dobbi52.github.io/sticky-puzzle/install/

새 버전을 올릴 때는 `tools/build_install.sh`로 `install/firmware`의 파일을 다시 만들고,
`config.h`의 `FIRMWARE_VERSION_WEB`과 `install/manifest.json`의 `version`을 같이 올립니다.

아래 1~3은 Arduino IDE로 직접 올리는 방법입니다.

## 1. 공장 펌웨어 백업 (처음 한 번)

공장 펌웨어에는 기기마다 다른 정보가 들어 있어서 먼저 통째로 백업해 둡니다.

1. 파이썬이 있으면 터미널(명령 프롬프트)에서 `pip install esptool`
2. Sticky를 USB-C 데이터 케이블로 연결
3. `esptool read-flash 0 0x2000000 sticky-backup.bin` (32MB, 몇 분 걸림)
4. 되돌릴 때는 `esptool write-flash 0 sticky-backup.bin`

백업이 번거로우면 공식 펌웨어 페이지에서 Seeedash 펌웨어를 다시 올릴 수도 있습니다.
https://www.seeedstudio.com/sticky/playground/official-firmware/

## 2. Arduino IDE 준비

1. Arduino IDE 설치: https://www.arduino.cc/en/software
2. 파일 > 기본 설정 > 추가 보드 관리자 URL에 아래 주소 추가
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
3. 도구 > 보드 > 보드 매니저에서 `esp32` (Espressif Systems) 설치 (3.x 버전)
4. Seeed_GFX2 라이브러리 받기: https://github.com/Seeed-Studio/Seeed_GFX2
   Code > Download ZIP → 스케치 > 라이브러리 포함하기 > .ZIP 라이브러리 추가

공식 안내: https://www.seeedstudio.com/sticky/docs/en/device-guide/arduino-basics/

## 3. 올리기

1. 이 폴더(StickyPuzzle)를 통째로 두고 `StickyPuzzle.ino`를 엽니다.
2. `config.h`에서 Wi-Fi 이름과 비밀번호를 채웁니다. (2.4GHz만 됩니다. 비워 두어도 동작은 합니다.)
3. 도구 > 보드: `XIAO_ESP32S3`, 나머지는 기본값
4. 도구 > 포트: `USB-Enhanced-SERIAL CH343` 로 보이는 포트
5. 업로드 버튼

## 4. 처음 켜고 확인할 것

- 화면이 거꾸로 보이면 `config.h`의 `DISPLAY_ROTATION`을 `1` → `3`으로 바꾸고 다시 올립니다.
- 설정 > 터치 확인에서 네 모서리 네모를 눌러 봅니다. 점이 엉뚱한 곳에 찍히면
  `TOUCH_SWAP_XY`, `TOUCH_FLIP_X`, `TOUCH_FLIP_Y`를 하나씩 1로 바꿔 봅니다.
  화면 아래에 원시 좌표가 나오니 그 숫자를 알려 주시면 맞춰 드립니다.
- 시간이 `--:--`이면 설정 > 시간 맞추기 (Wi-Fi 필요)

## 5. 조작

| 화면 | 터치 | 위 버튼 | 아래 버튼 | 가운데 버튼 |
|---|---|---|---|---|
| 홈 | 이어 하기 / 아무 곳 = 메뉴 | - | - | 메뉴 |
| 목록 | 항목 누르기, 위쪽 검은 띠(뒤로) = 뒤로 | 위로 | 아래로 | 선택 (길게 = 뒤로) |
| 스도쿠·후토시키·켄켄 | 칸 고르고 숫자 누르기 | 되돌리기 | 지우기 | 게임 첫 화면 |
| 노노그램 | 칸 누르기 (칠하기 / X 표시) | 되돌리기 | 칠하기 ↔ X 표시 | 게임 첫 화면 |

- 스도쿠: 같은 숫자를 다시 누르면 지워집니다. `메모`를 켜면 후보 숫자를 적습니다.
  숫자를 넣으면 같은 줄·칸·상자의 메모에서 그 숫자가 자동으로 지워집니다.
- 겹치는 숫자는 칸 안쪽에 굵은 테두리, 다 쓴 숫자는 숫자판에 줄이 그어집니다.
- 켄켄: 6×6. 굵은 선으로 묶인 칸의 숫자를 왼쪽 위의 계산(+ - × ÷)으로 셈하면 목표 수가 됩니다.
  묶음을 다 채웠는데 계산이 안 맞으면 목표 수가 검게 뒤집힙니다.
  난이도: 쉬움(두 칸 묶음, + -), 보통(세 칸까지, + - × ÷), 어려움(네 칸까지, 한 칸 묶음 거의 없음).
- 노노그램: 10×10. 그림 문제 20개(차례로 풀기)와 무작위 문제(쉬움·보통·어려움 = 칠할 칸이 많을수록 쉬움).
  모든 문제는 줄 단위 논리만으로 풀립니다. 단서와 맞은 줄은 단서가 옅어지고, 칠한 칸이 너무 많으면 단서가 검게 뒤집힙니다.
- 위·아래 버튼을 함께 3초 누르면 전원이 꺼집니다. (USB가 꽂혀 있으면 다시 켜집니다.)
- 45초 동안 조작이 없으면 잠들고, 1분마다 깨어나 시계만 바꿉니다. 버튼을 누르면 깹니다.
- 진행 중인 판은 저장되어 전원을 껐다 켜도 이어 할 수 있습니다.

## 6. 아직 확인이 필요한 점

- 실제 기기에서 시험하지 못했습니다. 컴파일과 PC 화면 미리보기까지만 확인했습니다.
- 터치 좌표 방향, 잠든 상태에서 터치로 깨우기, 부분 갱신 품질은 기기에서 확인이 필요합니다.
- 배터리 절전은 가벼운 잠(light sleep) 방식이라 오래 두면 배터리가 빨리 닳을 수 있습니다.
  다음 단계에서 깊은 잠으로 바꿀 예정입니다.

## 파일

- `StickyPuzzle.ino` 화면과 조작
- `sudoku.*` 문제 생성(답이 하나뿐인 문제), 입력, 되돌리기, 저장
- `futoshiki.*` 후토시키 6×6 (같은 구조)
- `kenken.*` 켄켄 6×6 (같은 구조, 묶음 나누기와 계산)
- `nonogram.*`, `nonogram_pics.h` 노노그램 10×10 (줄 단위 풀이기, 그림 20개)
- `improv.*` 웹 설치 페이지에서 USB로 Wi-Fi를 넣는 부분 (Improv Serial). USB가 꽂혀 있으면 잠들지 않습니다.
- `board.*` 전원, 버튼, 터치(GT911), 시계(PCF8563), 배터리(BQ27220)
- `gfx.*` 글꼴과 화면 갱신
- `src/fonts/` 갈무리(Galmuri, Lee Minseo, SIL Open Font License, 라이선스는 Galmuri-OFL.txt)에서 필요한 글자만 뽑은 글꼴
