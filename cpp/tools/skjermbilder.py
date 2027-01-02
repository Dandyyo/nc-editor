#!/usr/bin/env python3
"""Lager skjermbildene i README og wikien på nytt, på norsk eller engelsk.
  python3 tools/skjermbilder.py en [navn …]     engelsk til docs/bilder/en og docs/wiki/bilder/en
  python3 tools/skjermbilder.py nb innst        norsk, bare docs/wiki/bilder/innst.png
Trenger build/chiphappens, xvfb og Pillow. Se på bildene før de legges inn."""
import json, os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from PIL import Image

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
LANG, BARE = sys.argv[1], sys.argv[2:]
EN = LANG == 'en'
T = tempfile.mkdtemp()
D = {'b': '../docs/bilder' + ('/en' if EN else ''), 'w': '../docs/wiki/bilder' + ('/en' if EN else '')}
for d in D.values(): os.makedirs(d, exist_ok=True)
ord_ = json.load(open('data/en.json', encoding='utf-8'))
ny = {'PROVE MAAL': 'MEASURING TEST', 'PROVE': 'TEST', 'FRES': 'MILLING'}


def nc(tekst):
    if not EN: return tekst
    return re.sub(r'\([^)]*\)', lambda m: ord_.get(m[0]) or '(' + ny.get(m[0][1:-1], m[0][1:-1].replace('PINNEFRES', 'END MILL').replace('BOR ', 'DRILL ')) + ')', tekst)


F = {}
for s in json.load(open('data/data.json', encoding='utf-8'))['samples']:
    F[s['name'].split('.')[0]] = p = f"{T}/{ord_.get(s['name'], s['name']) if EN else s['name']}"
    open(p, 'w').write(nc(s['text']))
for n, en in (('maal', 'measure'), ('kontroller', 'checks')):
    F[n] = p = f'{T}/{en if EN else n}.nc'
    open(p, 'w').write(nc(open(f'tests/gui/{n}.nc').read()))
F['dypt'] = f"{T}/{'example-too-deep' if EN else 'eksempel-for-dypt'}.eia"
t = open(F['eksempel-integrex']).read()
i = t.index('G53.1'); open(F['dypt'], 'w').write(t[:i] + t[i:].replace('G1 Z-1. F500', 'G1 Z-2. F500', 1))
F['makro'] = f"{T}/{'macro' if EN else 'makro'}.nc"
open(F['makro'], 'w').write(f"""%
O2000 ({'MACRO TEST' if EN else 'MAKROTEST'})
G21 G90 G95 G18 G54
T01.01 M6 (CNMG 120408)
M202
G10.9 X1
G97 S500 M203
#101=5
#100=0
WHILE [#100 LT #101]DO1
G65 P9001 A[#100*10] B2. C12.
#100=#100+1
END1
M30

O9001 ({'SUBPROGRAM' if EN else 'UNDERPROGRAM'})
G0 X[#3] Z[#1]
G1 Z[#1-#2] F0.2
G2 X[#3+10.] Z[#1-7.] R5.
G0 X50.
M99
%
""")
F['to'] = f"{T}/{'two-turrets' if EN else 'to-revolvere'}.eia"
open(F['to'], 'w').write("""%
O4000
G21 G90 G95 G18 G54
G109 L1
T001.01 M6
G97 S1200 M203
G0 X80. Z5.
G1 Z-60. F0.15
G0 X100. Z50.
M950
G0 X60. Z5.
G1 Z-50. F0.12
G0 X100. Z50.
M951
G109 L2
T002.01 M6
G0 X40. Z5.
G1 Z-20. F0.1
G0 X100. Z50.
M950
G0 X30. Z5.
G1 Z-70. F0.1
G0 X100. Z50.
M951
M30
%
""")

integ = f"open {F['eksempel-integrex']}\nro\nguess\nmatsim 1\nro\n"
maal = f"open {F['maal']}\nro\nstock 100 60 0\nmatsim 1\nro\n"
SKRIPT = {  # navn: (mappe, skript). @ er filen
    'hovedvindu': ('b', integ + 'view 3D\nhold 1\npos 86\nzoom 0.8\nro\nshot @'),
    'fire-visninger': ('b', integ + 'scol 1\nro\ncropshot 834 135 666 735 @'),
    'avvik': ('b', integ + f"stl {T}/a.stl\nro\nopen {F['dypt']}\nro\nguess\nmatsim 1\nro\nview 3D\nmodel {T}/a.stl\nro\nfit\nro\nscol 2\ndevwait\nro\nshot @"),
    'feilsoker': ('b', f"open {F['makro']}\nro\nview 3D\ndbg\nwatch #100\nwatch #100*10\nwatch #3\n" + 'pos 24\nwait 6\nshot @'),
    'sammenlign': ('b', f"pick {os.path.basename(F['eksempel-integrex'])}\nro\nribbon cmp\ncmp 1\npane 1\npick {os.path.basename(F['eksempel-integrex-rev-b'])}\npane 0\nro\nshot @"),
    'plottband': ('w', integ + 'view 3D\nribbon plot\npos 50\nzoom 1.4\nro\nshot @'),
    'emne': ('w', integ + 'dlg stock\nwait 6\nwinshot @'),
    'etterverktoy': ('w', integ + 'view 3D\nscol 1\nro\ncropshot 834 135 666 735 @'),
    'verktoy': ('w', integ + 'toolwin\nro\nwinshot @'),
    'segmentbakker': ('w', maal + 'view 3D\nchuck 1 10 4 -28\njaw 1 top 8\nro\nchuckwin 1\nzoom 0.5\npos 12\nro\nshot @'),
    'kjoks': ('w', maal + 'view 3D\nchuck 1 10 0\nro\nchuckwin 1\nzoom 0.5\npos 12\nro\nshot @'),
    'maaling': ('w', maal + 'view 4\nmeas 1\nclick YZ 40.1 0.1\nro\nclick YZ 45.1 -30.1\nro\nshot @'),
    'kontroll': ('w', f"open {F['kontroller']}\nro\nstock 100 40 0\nmatsim 1\nlim - - - - -100 - -30 120 0 180\ntab prob\nmark 5\nmark 20\nro\nshot @"),
    'grenser': ('w', integ + 'lim - - - - -100 - -30 120 0 180\nro\ndlg lim\nwait 6\nwinshot @'),
    'belastning': ('w', maal + 'load 2 1.2\nro\nwinshot @'),
    'makro': ('w', integ + 'tab var\nwait 6\ncropshot 0 135 316 740 @'),
    'oppslag': ('w', integ + 'tab ref\nrefopen Integrex\nwait 6\ncropshot 0 135 316 590 @'),
    'kalkulator': ('w', f"open {F['kontroller']}\nro\ngoto 9\nro\ncalcfetch\nwait 8\nwinshot @"),
    'ark': ('w', integ + 'dlg sheet\nwait 6\nwinshot @'),
    'tid': ('w', integ + 'dlg time\nwait 6\nwinshot @'),
    'tidslinje': ('w', f"open {F['to']}\nro\ndlg timeline\nwait 6\nwinshot @"),
    'assistent': ('w', integ + 'goto 23\nro\ndlg assist\nwait 6\nwinshot @'),
    'syklus': ('w', integ + 'goto 20\nro\ndlg cycle\nwait 6\nwinshot @'),
    'snutter': ('w', integ + 'dlg snip\nwait 6\nwinshot @'),
    'xform': ('w', integ + 'sel 13 17\ndlg xform\nwait 6\nwinshot @'),
    'sok': ('w', f"open {F['eksempel-ntx']}\nro\n" + integ + 'searchall M6\nwait 8\nwinshot @'),
    'mapper': ('w', f"mkdir\ndest Integrex_1 /mnt/mazak1\ndlg dests\nwait 8\nwinshot @".replace('mkdir\n', '')),
    'maskiner': ('w', integ + 'dlg mach\nwait 6\nmach new fl\nmach navn ' + ('My lathe' if EN else 'Dreiebenken min') + '\nwait 6\nwinshot @'),
    'maskinspindler': ('w', integ + 'dlg mach\nwait 6\nmach new dn-puma\nmach navn ' + ('My Puma' if EN else 'Pumaen min') + '\nmach tab 1\nwait 6\nwinshot @'),
    'innst': ('w', integ + 'dlg settings\nwait 8\nwinshot @'),
}


def lag(n):
    m, s = SKRIPT[n]
    d = f'{T}/{n}'; os.makedirs(d)
    open(f'{d}/s.txt', 'w').write(f'lang {LANG}\n' + s.replace('@', f'{D[m]}/{n}.png') + '\nquit\n')
    os.makedirs(f'{d}/cfg/chiphappens'); json.dump({'lang': LANG, 'tail': ord_['M21=frem, M22=tilbake'] if EN else 'M21=frem, M22=tilbake'}, open(f'{d}/cfg/chiphappens/settings.json', 'w'))
    r = subprocess.run(['xvfb-run', '-a', '-s', '-screen 0 1600x1000x24 +extension GLX', 'build/chiphappens', '--test', f'{d}/s.txt'], capture_output=True, text=True, timeout=300, env={**os.environ, 'XDG_CONFIG_HOME': f'{d}/cfg'})
    return n, r.returncode, [x for x in r.stderr.splitlines() if 'AVVIK' in x or 'feilet' in x]


with ThreadPoolExecutor(3) as P:
    for x in P.map(lag, BARE or SKRIPT): print(*x)
for n in BARE or SKRIPT:  # programmet skriver PNG uten komprimering
    f = f'{D[SKRIPT[n][0]]}/{n}.png'
    Image.open(f).convert('RGB').save(f, optimize=True)
shutil.rmtree(T)
