// Where the trainer reads and writes, in wide (Unicode) paths, so a Windows user name or game folder with
// letters outside the system's code page (José, Łukasz, 太郎 ...) works the same as any other.
#pragma once
#include <cstdio>
#include <string>

namespace paths {
    std::wstring Data(const wchar_t* file);           // %LOCALAPPDATA%\DirtTownTrainer\<file> (the folder is made)
    std::wstring Temp(const wchar_t* file);           // %TEMP%\<file>
    std::wstring GameDir();                           // the folder of dirttown.exe, with a trailing backslash
    std::wstring ModuleDir();                         // the folder of this DLL, with a trailing backslash
    std::string Utf8(const std::wstring& w);
    FILE* Read(const std::wstring& path);             // fopen(path, "r"), or null
    // writing that never leaves half a file: Write opens <path>.tmp, Commit closes it and moves it over <path>
    FILE* Write(const std::wstring& path);
    bool Commit(FILE* f, const std::wstring& path);
}
