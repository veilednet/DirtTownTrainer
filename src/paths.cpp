#include "paths.h"
#include <windows.h>

namespace paths {
    static std::wstring Env(const wchar_t* name) {
        wchar_t b[1024];
        DWORD n = GetEnvironmentVariableW(name, b, 1024);
        return n && n < 1024 ? std::wstring(b, n) : std::wstring();
    }

    std::wstring Data(const wchar_t* file) {
        std::wstring base = Env(L"LOCALAPPDATA");
        if (base.empty()) base = Env(L"APPDATA");
        if (base.empty()) base = Temp(L"");
        std::wstring dir = base + (base.empty() || base.back() == L'\\' ? L"" : L"\\") + L"DirtTownTrainer";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\" + file;
    }

    std::wstring Temp(const wchar_t* file) {
        wchar_t b[MAX_PATH + 1];
        DWORD n = GetTempPathW(MAX_PATH + 1, b);
        return (n && n <= MAX_PATH ? std::wstring(b, n) : std::wstring(L".\\")) + file;
    }

    static std::wstring DirOf(HMODULE m) {
        std::wstring p(32768, L'\0');
        DWORD n = GetModuleFileNameW(m, p.data(), DWORD(p.size()));
        p.resize(n);
        size_t cut = p.find_last_of(L"\\/");
        return cut == std::wstring::npos ? std::wstring(L".\\") : p.substr(0, cut + 1);
    }
    std::wstring GameDir() { return DirOf(nullptr); }
    std::wstring ModuleDir() {
        HMODULE m = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&ModuleDir), &m);
        return DirOf(m);
    }

    std::string Utf8(const std::wstring& w) {
        if (w.empty()) return {};
        int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
        std::string s(n > 0 ? n : 0, '\0');
        if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
        return s;
    }

    FILE* Read(const std::wstring& path) { FILE* f = nullptr; return _wfopen_s(&f, path.c_str(), L"r") ? nullptr : f; }
    FILE* Write(const std::wstring& path) { FILE* f = nullptr; return _wfopen_s(&f, (path + L".tmp").c_str(), L"w") ? nullptr : f; }
    bool Commit(FILE* f, const std::wstring& path) {
        if (!f) return false;
        bool ok = !ferror(f);
        ok = fclose(f) == 0 && ok;
        std::wstring tmp = path + L".tmp";
        if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
        if (!ok) DeleteFileW(tmp.c_str());
        return ok;
    }
}
