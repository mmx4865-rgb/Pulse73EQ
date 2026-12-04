# StudioPulse 호스트 테스트

StudioPulse(OBS 포크 `mmx4865-rgb/obs-studio`, 브랜치 `vox-31.1.2`)의 VST3 호스트 코드
`plugins/obs-vst3/vst3-host.cpp`를 **수정 없이** 컴파일해서 Pulse73EQ를 불러오고,
OBS 필터와 같은 방식(1024샘플 블록, 제자리 처리, 편집기와 같은 `performEdit` 경로)으로 측정합니다.

OBS 의존 부분은 `stub/`의 로그(`blog`)와 시간(`os_gettime_ns`) 함수만 대체했습니다.

## 실행 (Linux)
```
# VST3 SDK: StudioPulse가 고정한 커밋 (deps/vst3sdk 서브모듈)
#   base fcf9da0b, pluginterfaces 4f547e8e, public.sdk 586dc5e6
cmake -S . -B build -DSDK=/path/to/vst3sdk -DHOST=/path/to/obs-studio/plugins/obs-vst3
cmake --build build
VST3_PATH=/folder/with/Pulse73EQ.vst3 ./build/sp_test /folder/with/Pulse73EQ.vst3
```
`result-48k-linux.txt`는 2026-12-04 실행 결과입니다.
