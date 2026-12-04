#pragma once
// Test stub: replaces libobs logging for the StudioPulse VST3 host.
#include <cstdio>
#include <cstdarg>
enum { LOG_ERROR = 100, LOG_WARNING = 200, LOG_INFO = 300, LOG_DEBUG = 400 };
inline void blog(int, const char *fmt, ...) { va_list a; va_start(a, fmt); std::printf("    [log] "); std::vprintf(fmt, a); std::printf("\n"); va_end(a); }
