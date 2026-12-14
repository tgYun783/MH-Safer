# 2048 변조 시연 영상 (S7-01)

scanmem(메모리 치트 도구)으로 2048의 `score`를 값 검색해 바꾸면 libmtd alert가 뜨는 장면을 녹화한다. 발표 10p(06 데모)에 넣는다.

## 실행
```bash
examples/2048/demo.sh      # 호스트에서. Docker가 켜져 있어야 한다
```
처음 한 번은 시연 이미지(`demo.Dockerfile`: 개발 이미지 + scanmem·tmux)를 만들고 2048을 빌드한다(FetchContent라 네트워크 필요). 화면이 셋으로 나뉜다.

| 창 | 내용 |
|---|---|
| 왼쪽 | 2048 (libmtd 적용, `mtd.patch` 13줄). stderr는 알림 창으로 |
| 가운데 | scanmem, 게임 pid에 연결됨 |
| 오른쪽 | libmtd alert (`alert_view.py`가 JSONL을 크게 표시) |

창 이동은 마우스 클릭(또는 `Ctrl-b` + 방향키). 끝낼 때는 2048에서 `q` → `y`, scanmem에서 `exit`, 그다음 `Ctrl-b` `&` → `y`.

## 자동 녹화 (사용한 영상)
```bash
examples/2048/record.sh    # → examples/2048/video/demo.mp4 (+ demo.cast 원본, summary.json)
```
`demo.sh` 화면에 가상 터미널로 붙어 출력을 asciicast로 기록하고, 키 입력(이동·scanmem 명령)은 `record_demo.py`가 tmux로 대신 친다. 게임·scanmem·libmtd는 실제로 돌고 입력만 자동이다. `agg`(GIF) → `ffmpeg`(MP4)로 바꾼다(`record.Dockerfile`). 창 안 글자는 ASCII만 쓴다(한글은 tmux와 agg의 글자 폭 계산이 달라 테두리가 어긋남).

## 단계별 자막 (발표에 쓴 판)
```bash
docker run --rm -v "$PWD":/work -w /work mh-safer-record \
  python3 examples/2048/caption.py examples/2048/video/demo.mp4 examples/2048/video/captions.json examples/2048/video/demo-captioned.mp4
```
`video/demo.mp4`(자막 없는 원본, 백업)에 아래 띠(130px)를 덧붙이고 `captions.json` 구간대로 자막 6개를 ASS(libass)로 그린다 → `video/demo-captioned.mp4`(2544×1278). 구간 시각은 `demo.cast` 이벤트 시각과 화면 변화 측정(검색 8.0초, 알림 18.3초, 점수 표시 21.3초)으로 맞췄다. 다시 녹화하면 시각이 바뀌므로 `captions.json`도 고친다. ffmpeg `drawtext`는 Noto CJK에서 한글이 잘려 쓰지 않는다.

## 손으로 녹화할 때 (약 1분)
1. 터미널을 전체 화면으로 하고 macOS 화면 기록(`Cmd+Shift+5`)을 시작한다
2. **왼쪽**에서 방향키로 몇 수 둔다 → 오른쪽 알림 창은 비어 있다(정상 플레이에서는 오탐 없음)
3. **가운데**에서 현재 점수를 입력하고 Enter
4. 왼쪽에서 몇 수 더 둬서 점수를 바꾸고 → 가운데에 새 점수 입력. match가 **2개**가 될 때까지 반복
5. 가운데 `list` → `stack` 줄 번호 N을 확인 → `set N=999999`
6. 왼쪽 점수가 999999로 바뀌고 **오른쪽에 ALERT**가 뜬다 (`score`, behavior, `allowed_in_tags`)
7. 2~3초 두고 녹화 종료

## 주의: heap 쪽 match는 libmtd 섀도 복사본이다
값 검색은 match 2개(stack·heap)에서 멈춘다. stack이 실제 `score`(main 지역 변수), heap이 libmtd 섀도다. libmtd 없는 원본 2048에서는 stack 1개로 좁혀진다(2026-12-14 확인).

`set 999999`처럼 번호 없이 쓰면 **둘 다** 바뀌어 섀도와 실제 값이 같아지므로 **alert가 뜨지 않는다**(2026-12-14 확인: 점수 999999, alert 0). 시연에서는 반드시 stack 번호만 지정한다. 섀도를 같이 고치는 공격은 "탐지기 자체 무력화"로 범위 밖(`docs/plan.md`)이지만, 값 검색 도구의 기본 사용만으로 일어난다는 점은 한계로 보고한다.

## 확인 기록
| 날짜 | 환경 | 결과 |
|---|---|---|
| 2026-12-14 | `record.sh` 자동 녹화 → `video/demo.mp4`(24초, 2544×1148) | 값 검색 2번(4 → 97개, 44 → 2개) → `set 1=999999`(stack) → alert 1건 `{"name":"score","kind":"behavior","rule":"allowed_in_tags","expected":"0x2c","actual":"0xf423f"}`(`video/summary.json`) |
| 2026-12-14 | Docker Desktop macOS(arm64), scanmem 0.17 | 값 검색 4번 → match 2개(stack·heap). `set <stack>=999999` → alert 1건 `{"name":"score","kind":"behavior","rule":"allowed_in_tags","expected":"0xc8","actual":"0xf423f"}`. 번호 없는 `set 999999` → alert 0 |
