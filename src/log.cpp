#include "log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

void Log(const char* fmt, ...) {
    char path[MAX_PATH]{};
    const DWORD len = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return;
    }

    char* slash = strrchr(path, '\\');
    if (!slash) {
        return;
    }
    slash[1] = '\0';
    strcat_s(path, MAX_PATH, "GTASABodyMorph.log");

    FILE* f = nullptr;
    if (fopen_s(&f, path, "a") != 0 || !f) {
        return;
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::fprintf(f, "[%02u:%02u:%02u] ", st.wHour, st.wMinute, st.wSecond);

    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(f, fmt, ap);
    va_end(ap);

    std::fputc('\n', f);
    std::fclose(f);
}
