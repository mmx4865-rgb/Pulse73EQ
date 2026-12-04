#pragma once
#include <chrono>
#include <cstdint>
inline uint64_t os_gettime_ns() { return (uint64_t) std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
