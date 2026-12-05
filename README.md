# Pulse73EQ

1073 회로(EH10023, BA283, BA284, B182/B205/B211 도면)를 바탕으로 만든 개인용 프리앰프·EQ 플러그인입니다.
(Neve와 무관한 비공식 제작물이며, 지인끼리 쓰기 위한 것입니다.)

## 컨트롤
| 컨트롤 | 내용 |
|---|---|
| GAIN | -20 ~ +40 dB, 5 dB 단위. 올릴수록 증폭부가 포화됩니다 (풀스케일 사인 = +18 dBu 기준, 약 +24.5 dBu에서 클리핑) |
| HIGH PASS | Off / 50 / 80 / 160 / 300 Hz, 18 dB/oct |
| LOW FREQ / LOW | Off / 35 / 60 / 110 / 220 Hz 쉘빙, ±16 dB |
| MID FREQ / MID | Off / 360 / 700 / 1.6k / 3.2k / 4.8k / 7.2k Hz, ±18 dB |
| HIGH 12k | 12 kHz 쉘빙, ±16 dB |
| EQ IN | EQ 전체 인/아웃 |
| PHASE | 위상 반전 |
| IRON | 트랜스 철심 포화량 0–200 % (저역·고레벨에서 주로 작동) |
| OUTPUT | 출력 레벨 -30 ~ +12 dB |
| (Bypass) | DAW의 바이패스 버튼. 지연시간을 맞춘 원음으로 15 ms 크로스페이드 (타이밍 어긋남·클릭 없음) |

## 모델링 근거와 한계
- 증폭부(2차 고조파 위주, 클리핑 지점)는 ngspice로 BA283 회로를 시뮬레이션한 결과에 맞췄습니다.
- 트랜스 포화와 EQ 곡선 일부(스위치 도면·인덕터 값 누락)는 추정치입니다.
- 내부 4배 오버샘플링.

## 설치
- **Windows**: `Pulse73EQ.vst3` 폴더를 `C:\Program Files\Common Files\VST3\` 에 복사
- **macOS**: `.vst3` 는 `~/Library/Audio/Plug-Ins/VST3/`, `.component`(AU)는 `~/Library/Audio/Plug-Ins/Components/` 에 복사.
  서명되지 않은 빌드라 터미널에서 한 번 실행:
  `xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Pulse73EQ.vst3" ~/Library/Audio/Plug-Ins/Components/"Pulse73EQ.component"`
- **Linux**: `.vst3` 를 `~/.vst3/` 에 복사

## 빌드
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
GitHub에 올리면 `.github/workflows/build.yml`이 Windows/macOS 빌드를 자동으로 만들어 Actions 탭의 Artifacts로 내려받을 수 있습니다.

## 테스트
- `tests/measure.cpp` : DSP 코어 왜곡률·주파수 응답 측정 (`g++ -O2 -std=c++17 tests/measure.cpp -o measure && ./measure 1000 1`)
- `tests/proc_test.cpp` : 플러그인 단위 테스트 (`cmake -S . -B build -DS73_BUILD_TESTS=ON && cmake --build build && ./build/ProcTest`)
  - 44.1k / 48k / 88.2k / 96k / 192k × 스테레오, 모노, 모노→스테레오
  - 보고한 지연시간과 실제 지연 일치 (DAW 지연 보정용)
  - 블록 크기가 달라도 결과 동일 (실시간 재생 = 바운스)
  - 극단 설정에서 NaN/Inf 없음, 프로젝트 저장/불러오기 시 설정 유지
  - 정지 중에 노브를 바꾼 뒤 재생/렌더를 시작하면 바로 그 값에서 시작 (재생 중 변경은 20 ms에 걸쳐 부드럽게)
- `tests/audit.cpp` : 정밀 검사 (`./build/Audit`, 결과 `tests/audit-result-linux.txt`)
  - 출력 DC, NaN/Inf 입력 후 복구, 파라미터 변경 시 클릭, 큰 블록(4096)에서 EQ 오토메이션 지퍼 노이즈
  - DAW 바이패스 시 지연 유지, 에일리어싱, 무음/디노멀, 샘플레이트별 응답 일치
- `tests/studiopulse_host/` : StudioPulse(OBS 포크)의 VST3 호스트 코드로 불러와 측정
- `tests/reaper/` : REAPER에서 렌더해서 측정 (지연 보정, 오토메이션, 프로젝트 저장/다시 열기)

## DAW 호환
VST3를 지원하는 DAW(Reaper, Studio One, Cubase, Ableton Live, FL Studio, Bitwig 등)와 맥 AU(Logic)에서 사용할 수 있습니다.
Pro Tools(AAX)는 Avid 개발자 계약과 서명이 필요해서 지원하지 않습니다.
