// Built by tools/gen_lang.py from lang/*.json: do not edit lang_data.cpp by hand.
#pragma once

namespace lang_data {
    struct Table {
        const char* code;                // the game's code, lower case ("pt-br")
        const char* name;                // as the game lists it ("Português (Brasil)")
        const char* font;                // the game's font in data.pack for its letters, or null (Roboto has them)
        const char* const* to;           // kEnCount entries, null where there is no translation
    };
    extern const char* const kEn[];
    extern const int kEnCount;
    extern const Table kTables[];
    extern const int kTableCount;
}
