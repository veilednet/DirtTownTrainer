// Reads one file out of the game's data.pack (its fonts, for the languages Roboto has no letters for).
// The format is the mod loader's (modloader/src/kit.cpp): a XOR-keyed index, each file stored or raw-DEFLATEd.
#pragma once
#include <string>

namespace pack {
    // name as in the pack ("fonts/notosansjp-regular.otf", lower case); false when the pack or the file cannot be read
    bool Read(const char* name, std::string& out);
}
