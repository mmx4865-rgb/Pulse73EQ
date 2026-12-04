# REAPER 렌더 테스트

REAPER(리눅스 7.86)에 Pulse73EQ를 걸고 ReaScript로 35가지 경우를 렌더한 뒤 결과 WAV를 분석합니다.
값은 StudioPulse 호스트 테스트 결과(`../studiopulse_host/result-48k-linux.txt`)와 비교합니다.

| 항목 | 내용 |
|---|---|
| A | 지연 보정(PDC) 후 정렬, EQ를 끈 상태의 평탄도 (44.1 / 48 / 96 kHz) |
| B | 레벨 스윕 40 / 100 / 1000 Hz × -18 ~ +6 dBFS |
| C | GAIN -20 ~ +40 dB |
| D | EQ 곡선 (HPF 80, LOW 60 +6, MID 3.2k +6, HIGH +6) |
| E | 오토메이션으로 GAIN 0 → +20 dB (클릭 검사) |
| F | 프로젝트 저장 → 다시 열기 → 렌더 결과 동일 |

## 실행
```
python3 gen.py /work/dir              # 테스트 WAV + run.lua 생성
xvfb-run reaper -nosplash -new -ignoreerrors /work/dir/run.lua
python3 analyze.py /work/dir ../studiopulse_host/result-48k-linux.txt
```
`~/.vst3/Pulse73EQ.vst3` 에 플러그인이 있어야 합니다. `result-reaper786-linux.txt` 는 2026-12-04 결과입니다.
