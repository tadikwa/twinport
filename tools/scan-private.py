"""Scan files (or every file of folders and ZIPs) for personal strings, ASCII and UTF-16LE.

Usage: python -I tools/scan-private.py <path>... [--word extra]... [--allow file-suffix:word]...
Exit code 1 when a hit is found. Patterns are case-insensitive.
Words naming this PC or its owner live in _work/private-words.txt (one per line, not tracked by git).
"""
import os
import re
import sys
import zipfile

WORDS = ['\\Users\\', '/Users/', 'AppData\\Local', 'AppData\\Roaming', 'gmail', 'OneDrive']
LOCAL = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '_work', 'private-words.txt')


def patterns(words):
    out = []
    for w in words:
        lit = re.escape(w.encode('ascii'))
        wide = re.escape(w.encode('utf-16-le'))
        out.append((w, re.compile(lit, re.I), re.compile(wide, re.I)))
    return out


def scan_bytes(name, data, pats, allow):
    hits = 0
    for word, a, w in pats:
        n = len(a.findall(data)) + len(w.findall(data))
        if n and (name, word) not in allow:
            print(f'{name}: {word!r} x{n}')
            hits += 1
    return hits


def main(argv):
    words, paths, allow = list(WORDS), [], set()
    if os.path.isfile(LOCAL):
        with open(LOCAL, encoding='utf-8') as fh:
            words += [w.strip() for w in fh if w.strip()]
    else:
        print('warning: _work/private-words.txt missing, only generic words are checked')
    it = iter(argv)
    for arg in it:
        if arg == '--word':
            words.append(next(it))
        elif arg == '--allow':  # file-suffix:word, for reviewed expected hits
            suffix, word = next(it).rsplit(':', 1)
            allow.add((suffix, word))
        else:
            paths.append(arg)
    pats = patterns(words)
    hits = 0

    def allowed_scan(name, data):
        keys = {(s, w) for s, w in allow if name.replace('\\', '/').endswith(s)}
        return scan_bytes(name, data, pats, {(name, w) for _, w in keys})

    for p in paths:
        files = [p] if os.path.isfile(p) else [os.path.join(r, f) for r, _, fs in os.walk(p) for f in fs]
        for f in files:
            if f.lower().endswith('.zip'):
                with zipfile.ZipFile(f) as z:
                    for i in z.infolist():
                        hits += allowed_scan(f + '!' + i.filename, z.read(i)) + allowed_scan(f + '!name:' + i.filename, i.filename.encode())
            else:
                with open(f, 'rb') as fh:
                    hits += allowed_scan(f, fh.read())
    print(f'{hits} hit(s)')
    return 1 if hits else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
