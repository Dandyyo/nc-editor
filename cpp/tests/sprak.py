#!/usr/bin/env python3
"""Oversettelsen til engelsk: alle tekster i koden og i data.json skal stå i data/en.json, med samme plassholdere.

  tests/sprak.py            kontroller. Kode 0 når alt er med
  tests/sprak.py --mangler  skriv det som mangler, som JSON som kan fylles ut og legges inn i data/en.json
"""
import glob, json, os, re, sys

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
LIT = r'"(?:[^"\\\n]|\\.)*"'
TOK = re.compile(r'//[^\n]*|/\*.*?\*/|R"\(.*?\)"|\'(?:[^\'\\\n]|\\.)+\'|' + LIT, re.S)
ESC = {'n': b'\n', 't': b'\t', 'r': b'\r', '0': b'\0', '"': b'"', '\\': b'\\', '?': b'?', "'": b"'"}
# Tekst på norsk som med vilje ikke oversettes: nøkler, ord i kommentarer som gjenkjennes, og utskrift bare for testene
URORT = {'frem', 'fram', 'på', 'Språk / Language', 'Norsk', 'feil', 'stikkstål', 'tråd', '\\bBOR\\b'}
URORT_FIL = {'src/ui/machinedir.cpp', 'src/ui/tools.cpp', 'src/ui/cutsim.cpp', 'src/ui/lang.cpp'}  # ordlister for verktøy og oppslag


def c_tekst(l):
    b = re.sub(rb'\\x([0-9a-fA-F]{2})|\\(.)', lambda m: bytes([int(m[1], 16)]) if m[1] else ESC[m[2].decode()], l[1:-1].encode())
    return b.decode()


def i_koden():
    """({tekst: sted}, [norsk tekst som ikke går gjennom tr])"""
    keys, los = {}, []
    for f in sorted(glob.glob('src/*/*')):
        if 'i18n' in f: continue
        s = open(f, encoding='utf-8').read()
        L = [m for m in TOK.finditer(s) if m[0][0] == '"']
        for i, m in enumerate(L):
            pre = s[max(0, m.start() - 80):m.start()]
            sted = f'{f}:{s.count(chr(10), 0, m.start()) + 1}'
            if re.search(r'\b(tr|trc|trList|N_)\($', pre):
                keys.setdefault(c_tekst(m[0]), sted)
            else:
                t = c_tekst(m[0]) if not re.search(r'\\[^nt0"\\x]', m[0]) else ''
                linje = s[s.rfind('\n', 0, m.start()) + 1:m.start()]
                if f in URORT_FIL or t in URORT or 'fprintf' in linje or 'cmd == ' in linje or re.search(r'\btrc\("[^"]*", $', pre): continue
                if '/' in t and ' ' not in t: continue
                if re.search('[æøåÆØÅ][a-zæøå]|[a-zæøå][æøå]', t) or re.search(r'\b(og|er|ikke|av|til|fra|med|uten|linje|verktøy|mangler)\b', t): los.append((sted, t))
        for t in re.findall(r'i18n::comments\((' + LIT + r')\)', s):
            for k in re.findall(r'\([^)]*\)', c_tekst(t)): keys.setdefault(k, f)
    return keys, los


def i_data():
    d, r = json.load(open('data/data.json', encoding='utf-8')), {}
    def add(t, sted):
        if re.search('[a-zæøåA-ZÆØÅ]{2}', t): r.setdefault(t, sted)
    for g in d['ref']:
        add(g['t'], 'oppslag')
        for e in g['e']:
            add(e[1], 'oppslag ' + e[0]); add(e[2], 'oppslag ' + e[0])
            if re.search('[a-zæøå]{3}', e[0]): add(e[0], 'oppslag')
            for k in re.findall(r'\([^)]*[A-ZÆØÅ]{3}[^)]*\)', e[3]): add(k, 'oppslag ' + e[0])
    for k, v in d['adr'].items(): add(v, 'adresse ' + k)
    for c in d['cycles']:
        for k in ('grp', 'name', 'desc'): add(c[k], 'syklus ' + c['g'])
        for ln in c['lines']:
            for f in ln:
                add(f['name'], 'syklus ' + c['g']); add(f['help'], 'syklus ' + c['g'])
                for s in f['o'].get('s', []): add(s[1], 'syklus ' + c['g'])
    for s in d['samples']:
        add(s['name'], 'eksempel')
        for k in re.findall(r'\([^)]*\)', s['text']): add(k, 'eksempel')
    for f in sorted(glob.glob('data/maskiner/*.json')):
        m = json.load(open(f, encoding='utf-8'))
        for x in m.get('snippets', []):
            for k in re.findall(r'\([^)"]*[A-ZÆØÅ]{3}[^)"]*\)', x['code'] if isinstance(x['code'], str) else '\n'.join(x['code'])): add(k, 'snutt i ' + f)
    return r


def wiki():
    """Hver side i docs/wiki har en på det andre språket, og alle lenker og bilder finnes."""
    d, feil, par = '../docs/wiki/', [], {}
    for f in sorted(x for x in os.listdir(d) if x.endswith('.md')):
        s = open(d + f, encoding='utf-8').read()
        for l in re.findall(r'\]\(([^):\s]+)\)', s):
            if not os.path.exists(d + l.split('#')[0]): feil.append(f'wiki {f}: finner ikke {l}')
        if f[0] == '_':
            feil += [f'wiki {f}: mangler {x}' for x in os.listdir(d) if x.endswith('.md') and x[0] != '_' and f'({x})' not in s and x not in s]
            continue
        m = re.search(r'^\*\*(Norsk|English)\*\* · \[(Norsk|English)\]\((.*?)\)$', s, re.M)
        if not m or m[1] == m[2]: feil.append(f'wiki {f}: mangler lenke til det andre språket'); continue
        par[f] = (m[1], m[3], len(re.findall('^#', s, re.M)), s.count('!['), len(re.findall(r'^\|', s, re.M)))
        if (m[1] == 'English') != ('bilder/en/' in s) and '![' in s: feil.append(f'wiki {f}: bilder på feil språk')
    for f, (l, a, *form) in par.items():
        if a in par and (par[a][1] != f or par[a][0] == l): feil.append(f'wiki {f} og {a} viser ikke til hverandre')
        elif a in par and l == 'English' and par[a][2:] != tuple(form): feil.append(f'wiki {f} og {a} har ulikt antall overskrifter, bilder eller tabellrader')
    return feil


def main():
    keys, los = i_koden()
    alle = {**i_data(), **keys}
    en = json.load(open('data/en.json', encoding='utf-8'))
    mangler = {k: v for k, v in alle.items() if k not in en}
    if '--mangler' in sys.argv: print(json.dumps({k: '' for k in mangler}, ensure_ascii=False, indent=0)); return 0
    feil = [f'mangler oversettelse ({v}): {k!r}' for k, v in mangler.items()]
    feil += [f'går ikke gjennom tr ({s}): {t!r}' for s, t in los]
    feil += [f'brukes ikke lenger: {k!r}' for k in en if k not in alle]
    # %d.%m.%Y er en dato: rekkefølgen følger språket
    fmt = lambda t: (sorted if re.search('%[mH]', t) else list)(re.findall(r'%[-+0-9.]*(?:ll)?[a-zA-Z%](?![a-zA-Z]{2})' if '%.0f' not in t else r'%[-+0-9.]*[a-zA-Z%]', t))
    for k, e in en.items():
        if k not in alle: continue
        kode = k in keys
        if kode and fmt(k) != fmt(e): feil.append(f'ulike plassholdere: {k!r} / {e!r}')
        if '|' not in k and (k[:1] == ' ') != (e[:1] == ' ') or (k[-1:] == ' ') != (e[-1:] == ' '): feil.append(f'mellomrom i endene: {k!r} / {e!r}')
        if '###' in k and k.split('###')[1] != e.split('###')[-1]: feil.append(f'id etter ###: {k!r}')
        if k.count('\0') != e.count('\0'): feil.append(f'antall valg: {k!r}')
        if re.search('[æåÆÅ]|ø[a-z]|[a-z]ø', e) or not e: feil.append(f'norsk eller tom tekst: {k!r} / {e!r}')
        if k[0] == '(' and k.upper() == k and k in i_data() and (e[0] != '(' or e[-1] != ')' or not e.isascii()): feil.append(f'NC-kommentar: {e!r}')
    feil += wiki()
    for x in feil[:int(os.environ.get('MAKS', 60))]: print('AVVIK', x)
    print(f'{len(alle)} tekster, {len(feil)} feil')
    return 1 if feil else 0


sys.exit(main())
