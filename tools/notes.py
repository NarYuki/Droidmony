#!/usr/bin/env python3
"""notes.py FILE ...: has what is written about a release (docs/notes/VERSION.md) the form that the app can show? The form: docs/releasing.md. "-" reads from the input."""
import os, re, sys
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); faults = []
# the app reads the texts with these names, so they are taken from there
CODE = open('shared/src/commonMain/kotlin/Release.kt', encoding='utf-8').read()
KINDS = [re.findall(r'"([^"]+)"', x) for x in re.findall(r'^ +[A-Z]+\(listOf\((.*?)\)\),$', CODE, re.M)]
LANGUAGES = re.findall(r'"\w\w" to "([^"]+)"', CODE)
if len(KINDS) != 5 or any(len(k) != len(LANGUAGES) for k in KINDS): sys.exit('notes.py: Release.kt does not say the headings as expected')

def look(file, text):
    def wrong(n, what): faults.append(f'{file}:{n}: {what}')
    parts, now, kind = [], None, None # language, line, summary, [(kind, line, entries)]
    for n, l in enumerate(text.split('\n'), 1):
        if l != l.rstrip(): wrong(n, 'ends with a space')
        l = l.rstrip()
        if not l: continue
        if l.startswith('## '): now = (l[3:], n, [], []); parts.append(now); kind = None
        elif now is None: wrong(n, f'begins with "## {LANGUAGES[0]}"')
        elif l.startswith('### '):
            at = LANGUAGES.index(now[0]) if now[0] in LANGUAGES else 0; k = next((i for i, x in enumerate(KINDS) if x[at] == l[4:]), None)
            if k is None: wrong(n, f'"{l[4:]}" is no heading of this language; there are: ' + ', '.join(x[at] for x in KINDS))
            elif now[3] and k <= now[3][-1][0]: wrong(n, f'"{l[4:]}" stands at the wrong place, or twice')
            kind = (k, n, []); now[3].append(kind) if k is not None else None
        elif kind is None: now[2].append(l); wrong(n, 'the summary is one line') if len(now[2]) > 1 else None
        elif l.startswith('- '): kind[2].append(l)
        else: wrong(n, 'below a heading there are only entries that begin with "- ", each on one line')
        if re.search(r'<[a-z/!]|!\[', l): wrong(n, 'no HTML and no pictures: the app shows only text')
    if [p[0] for p in parts] != LANGUAGES: wrong(1, 'the languages are, in this order: ' + ', '.join(LANGUAGES)); return
    for name, n, summary, kinds in parts:
        if not summary: wrong(n, 'the summary is missing: one line that says what the release is about')
        elif len(summary[0]) > 240: wrong(n, f'the summary is too long for a notification ({len(summary[0])} characters, 240 at most)')
        if not kinds: wrong(n, 'nothing is said to be new, fixed or changed')
        for k, at, entries in kinds:
            if not entries: wrong(at, 'has no entries; leave the heading out')
        if [(k, len(e)) for k, _, e in kinds] != [(k, len(e)) for k, _, e in parts[0][3]]: wrong(n, f'{name} has other headings or another number of entries than {LANGUAGES[0]}')

for f in sys.argv[1:] or ['-']: look('notes' if f == '-' else f, sys.stdin.read() if f == '-' else open(f, encoding='utf-8').read())
print('\n'.join(faults) if faults else 'the notes have the right form'); sys.exit(bool(faults))
