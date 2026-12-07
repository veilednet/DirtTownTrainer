"""Builds src/lang_data.cpp from lang/en.json and lang/<code>.json (run by build.bat).

lang/<code>.json: {"name": "Français", "text": {"English text": "texte", ...}}. A translation whose printf placeholders
(%d, %s, %.1f...) differ from the English, in kind or order, is left out (the English is shown), as the game does.
"""
import glob, json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SPEC = re.compile(r'%[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:ll|l|z|h)?[a-zA-Z]')
# the game's codes, in the order of its Settings > Language list; the fonts it uses for letters Roboto lacks
CODES = ['bg', 'cs', 'de', 'el', 'es', 'es-419', 'fr', 'hu', 'id', 'it', 'ja', 'ko', 'ms', 'nl', 'pl', 'pt', 'pt-br',
         'ro', 'ru', 'tr', 'uk', 'vi', 'zh-cn', 'zh-tw']
FONTS = {'ja': 'fonts/notosansjp-regular.otf', 'ko': 'fonts/notosanskr-regular.otf',
         'zh-cn': 'fonts/notosanssc-regular.otf', 'zh-tw': 'fonts/notosanstc-regular.otf'}


def specs(s):
    return SPEC.findall(s.replace('%%', ''))


def c_str(s):
    out = '"'
    for b in s.encode('utf8'):
        c = chr(b)
        if c == '"': out += '\\"'
        elif c == '\\': out += '\\\\'
        elif c == '\n': out += '\\n'
        elif 32 <= b < 127: out += c
        else: out += '\\%03o' % b          # octal: always three digits, so the next character is never eaten
    return out + '"'


def main():
    en = [e['en'] for e in json.load(open(os.path.join(ROOT, 'lang', 'en.json'), encoding='utf8'))]
    lines = ['// Built by tools/gen_lang.py from lang/*.json: do not edit.', '#include "lang_data.h"', '',
             'namespace lang_data {', 'const char* const kEn[] = {']
    lines += ['    %s,' % c_str(t) for t in en]
    lines += ['};', 'const int kEnCount = %d;' % len(en), '']
    tables = []
    for code in CODES:
        p = os.path.join(ROOT, 'lang', code + '.json')
        if not os.path.exists(p): continue
        d = json.load(open(p, encoding='utf8'))
        tr, have, bad = d.get('text', {}), 0, []
        ident = 't_' + code.replace('-', '_')
        lines.append('static const char* const %s[] = {' % ident)
        for t in en:
            to = tr.get(t)
            if to and specs(to) != specs(t): bad.append(t); to = None
            if to: have += 1
            lines.append('    %s,' % (c_str(to) if to else 'nullptr'))
        lines.append('};')
        tables.append('    { "%s", %s, %s, %s },' % (code, c_str(d.get('name', code)),
                                                    c_str(FONTS[code]) if code in FONTS else 'nullptr', ident))
        print('  %-6s %4d/%d%s' % (code, have, len(en), ('  (%d left out: placeholders changed)' % len(bad)) if bad else ''))
        for t in bad[:5]: print('         left out: %r' % t)
    lines.append('const Table kTables[] = {')
    lines += tables or ['    { "en", "English", nullptr, nullptr },']
    lines += ['};', 'const int kTableCount = %d;' % len(tables), '}', '']
    open(os.path.join(ROOT, 'src', 'lang_data.cpp'), 'w', encoding='utf8', newline='\n').write('\n'.join(lines))
    print('src/lang_data.cpp: %d texts, %d languages' % (len(en), len(tables)))


if __name__ == '__main__':
    main()
