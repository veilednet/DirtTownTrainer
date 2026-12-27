"""Collects the menu's English text from src/ into lang/en.json (the list every lang/<code>.json translates).

Every string literal with a word in it counts, except log lines, settings keys and file names. A "label##id"
gives "label" (T() translates the part before ##). Run it after changing text in the menu, then translate what is new:
    python tools/lang_strings.py            writes lang/en.json, and prints what each language is missing
"""
import glob, json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BS = chr(92)
LIT = re.compile('(?<![A-Za-z0-9_])"((?:[^"' + BS + BS + ']|' + BS + BS + '.)*)"')
SPEC = re.compile(r'%[-+ #0]*\d*(?:\.\d+)?(?:ll|l|z|h)?[a-zA-Z]')
SKIP_FILES = {'lang.cpp', 'lang_data.cpp', 'pack.cpp', 'build.cpp', 'log.cpp', 'paths.cpp', 'settings.cpp'}
SKIP_LINE = re.compile(r'\bLog\(|settings::|GetProcAddress|GetModuleHandle|FindIat|#include|#pragma|Fn\(|static_assert|'
                       r'IM_ASSERT|ImGui::Begin\("|PushID\("|BeginChild\("|BeginTable\("|InvisibleButton\("')


def unescape(s):
    return s.encode('latin1', 'backslashreplace').decode('unicode_escape').encode('latin1').decode('utf8')


# ids that are not shown: hotkey slugs, settings keys, the US letter rows, a log word
SKIP_TEXT = {'menu', 'alloff', 'hotkeys', 'teleport', 'jump', 'back', 'flyup', 'flydown', 'flyfast', 'unflip', 'boost',
             'tomachine', 'speedup', 'speeddown', 'speednorm', 'key.%s', 'menu.page.%d', 'delivered_', '.toml',
             'QWERTYUIOP', 'ASDFGHJKL', 'ZXCVBNM', 'NO', 'dirtbike', 'walker', 'Dirt Town', 'c0b48cb517ec', '778e4f870e24', 'b9b1e6c63227', 'd92831bb5c11', 'Ag'}


SHOW = {'up'}                                    # short words that are shown, not ids


def wanted(text):
    if text in SKIP_TEXT: return None
    if text in SHOW: return text
    vis = text.split('##')[0]
    if not vis.strip(): return None
    words = SPEC.sub('', vis)
    if not re.search(r'[A-Za-z]{2,}', words): return None
    if re.fullmatch(r'[a-z0-9_]+([._][a-z0-9_]+)+', vis): return None          # settings keys, slugs
    if re.fullmatch(r'[\w%.\-]+\.(mesh|toml|ini|txt|dll|exe|ttf|otf|json|log)', vis): return None
    if re.fullmatch(r'[a-z]+[0-9]*', vis) and len(vis) <= 3: return None       # tiny ids
    return vis


def literals(src):
    """Each string the C++ compiler sees, as (line, raw text, pieces): "a" "b" side by side (also over several lines,
    with only spaces or comments between) are one string, as the compiler joins them. Comments, char literals and
    L"wide" strings are skipped."""
    out, i, n, line = [], 0, len(src), 1
    cur = None                                   # [line, [pieces]] being joined
    def flush():
        nonlocal cur
        if cur: out.append((cur[0], ''.join(cur[1]), cur[1]))
        cur = None
    while i < n:
        c = src[i]
        if c == '\n': line += 1; i += 1; continue
        if c in ' \t\r': i += 1; continue
        if src.startswith('//', i):
            j = src.find('\n', i); i = n if j < 0 else j; continue
        if src.startswith('/*', i):
            j = src.find('*/', i + 2); j = n if j < 0 else j + 2
            line += src.count('\n', i, j); i = j; continue
        if c == "'":                             # a char literal ('"' among them)
            j = i + 1
            while j < n and src[j] != "'": j += 2 if src[j] == BS else 1
            flush(); i = j + 1; continue
        if c == '"':
            wide = i > 0 and src[i - 1] in 'LuU8' and (i < 2 or not (src[i - 2].isalnum() or src[i - 2] == '_'))
            j = i + 1
            while j < n and src[j] != '"': j += 2 if src[j] == BS else 1
            raw = src[i + 1:j]
            if wide: flush()
            elif cur: cur[1].append(raw)
            else: cur = [line, [raw]]
            line += src.count('\n', i, j); i = j + 1; continue
        flush(); i += 1
    flush()
    return out


def collect():
    """[(text, where, parts)]: parts are the pieces when the source writes the text as several joined literals"""
    found, seen = [], set()
    files = sorted(glob.glob(os.path.join(ROOT, 'src', '*.cpp')) + glob.glob(os.path.join(ROOT, 'src', 'features', '*.cpp')))
    for p in files:
        if os.path.basename(p) in SKIP_FILES: continue
        src = open(p, encoding='utf8').read()
        lines = src.split('\n')
        for ln, raw, pieces in literals(src):
            if SKIP_LINE.search(lines[ln - 1]): continue
            try: text = unescape(raw)
            except Exception: continue
            v = wanted(text)
            if not v or v in seen: continue
            seen.add(v)
            parts = None
            if len(pieces) > 1:
                try: parts = [unescape(x) for x in pieces]
                except Exception: parts = None
            found.append((v, '%s:%d' % (os.path.relpath(p, ROOT), ln), parts))
    return found


def join_parts(code, parts, tr):
    """the translation of a text written as several pieces, from the pieces' own translations (None if one is missing)"""
    got = [tr.get(x) or (x if not wanted(x) else None) for x in parts]     # a piece with no words ("2") stays
    if not all(got): return None
    s = got[0]
    for en_prev, piece in zip(parts, got[1:]):
        gap = en_prev[-1:].isspace()
        if gap and not s[-1:].isspace() and not piece[:1].isspace() and code not in ('ja', 'zh-cn', 'zh-tw'): s += ' '
        s += piece
    return s


def specs(s):
    return SPEC.findall(s.replace('%%', ''))


if __name__ == '__main__':
    found = collect()
    texts = [t for t, _, _ in found]
    os.makedirs(os.path.join(ROOT, 'lang'), exist_ok=True)
    with open(os.path.join(ROOT, 'lang', 'en.json'), 'w', encoding='utf8') as f:
        json.dump([{'en': t, 'at': w} for t, w, _ in found], f, ensure_ascii=False, indent=1)
    print('%d texts in lang/en.json' % len(texts))
    for p in sorted(glob.glob(os.path.join(ROOT, 'lang', '*.json'))):
        code = os.path.basename(p)[:-5]
        if code == 'en': continue
        d = json.load(open(p, encoding='utf8')); tr = d['text']
        joined = 0
        for t, _, parts in found:                # texts once collected piece by piece: join their translations
            if parts and not tr.get(t):
                j = join_parts(code, parts, tr)
                if j: tr[t] = j; joined += 1
        if joined:
            with open(p, 'w', encoding='utf8') as f: json.dump(d, f, ensure_ascii=False, indent=1)
            print('  %-7s %d texts joined from their pieces' % (code, joined))
        missing = [t for t in texts if not tr.get(t)]
        bad = [t for t in texts if tr.get(t) and specs(tr[t]) != specs(t)]
        print('  %-7s %4d missing, %d with changed placeholders' % (code, len(missing), len(bad)))
