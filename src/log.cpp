#include "log.h"
#include "paths.h"
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <mutex>

void Log(const char* fmt, ...) {
    static std::mutex mx;
    static bool first = true;
    std::lock_guard<std::mutex> lk(mx);
    static const std::wstring path = paths::Temp(L"dt_internal.log");
    // a new game start begins a new log once the old one passes 1 MB, so it never grows without end
    const wchar_t* mode = L"a";
    if (first) {
        first = false;
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) && (fa.nFileSizeHigh || fa.nFileSizeLow > (1u << 20))) mode = L"w";
    }
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), mode) || !f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a);
    fputc('\n', f);
    fclose(f);
}
