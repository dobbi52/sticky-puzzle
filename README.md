# Sticky 퍼즐

Seeed Studio reTerminal Sticky(3.97인치 흑백 전자잉크)에 넣을 시계 + 스도쿠·후토시키·켄켄·노노그램 펌웨어와, 휴대폰에서 미리 만져 보는 웹 미리보기입니다.

- 미리보기: https://dobbi52.github.io/sticky-puzzle/
- 기기에 설치(PC 크롬·엣지): https://dobbi52.github.io/sticky-puzzle/install/
- 펌웨어: `firmware/StickyPuzzle/` (Arduino, 올리는 방법은 그 폴더의 README.md)
- 글꼴: 갈무리(Galmuri, Lee Minseo, SIL Open Font License 1.1)

## 폴더

- `index.html` 웹 미리보기 (글꼴이 들어 있는 완성본)
- `tools/preview.src.html` 미리보기 원본. `build_web.py`로 필요한 글자만 뽑은 글꼴을 넣어 `index.html`을 만듭니다.
- `tools/make_vlw.py` 펌웨어용 글꼴(VLW) 만들기
- `firmware/StickyPuzzle/` 기기용 펌웨어
- `install/` 웹 설치 페이지 (ESP Web Tools)와 빌드된 펌웨어. `tools/build_install.sh`로 다시 만듭니다.

미리보기는 로그인 없이 그 기기의 브라우저에만 진행 상황을 저장합니다.
