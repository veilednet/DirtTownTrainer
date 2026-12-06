// Small hooking helpers shared by dllmain and features (defined in dllmain.cpp).
#pragma once
void* PatchPtr(void** slot, void* fn);                 // swaps a pointer slot, returns the old value
void** FindIat(const char* dll, const char* name);     // the game exe's import slot for dll!name, or nullptr
