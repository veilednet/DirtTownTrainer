// Remembered settings: %LOCALAPPDATA%\DirtTownTrainer\settings.ini, key = value.
#pragma once
namespace settings {
    float F(const char* key, float def);
    float F(const char* key, float def, float lo, float hi);   // def when missing, not a number or outside lo..hi
    double D(const char* key, double def);
    void SetD(const char* key, double v);   // kept to full precision
    bool B(const char* key, bool def);
    void Set(const char* key, float v);
    void Set(const char* key, bool v);
    void Flush();                         // writes the file if anything changed
}
