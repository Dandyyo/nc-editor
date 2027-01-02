#!/usr/bin/env python3
"""Bygger det testene trenger, og kjører dem samtidig.

  tests/kjor.sh                 gruppen «rask»: motor, eksempler, håndregnede funksjoner, STEP og minnefeil
  tests/kjor.sh alt             alt, også privat, fuzz og gui
  tests/kjor.sh gui             én gruppe
  tests/kjor.sh kjoks maskiner  bare testene som har dette i navnet
  tests/kjor.sh --feilet        bare de som feilet sist
  tests/kjor.sh --liste         vis alle testene

N=36 gir flere tilfeller i fuzz. JOBB=2 begrenser antall samtidige tester. Logger ligger i build/test-ut.

Ny test uten vindu: legg navn.cpp i tests/verktoy og en linje i «enkle» under. Programmet skal gi kode 0 når alt er
riktig og skrive en kort oppsummering på siste linje. Ny test av vinduet: legg navn.txt i tests/gui.
"""
import itertools, json, os, re, shutil, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor, as_completed

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
UT = os.environ.setdefault('UT', os.path.abspath('build/test-ut'))
EKS, PRIV = 'tests/eksempler', '../testdata/privat'
EIA = f'{PRIV}/integrex-test.eia'
CAD = next((f'{PRIV}/{n}' for n in ('Test.STEP', 'Test.stl') if os.path.exists(f'{PRIV}/{n}')), None)
N = os.environ.get('N', '12')
CPU = os.cpu_count() or 2
SKJERM = itertools.count(100, 5)  # hvert vindu leter fra sitt eget nummer. Ellers kan to tester få samme skjerm av «xvfb-run -a»
GUI_OK = all(shutil.which(x) for x in ('xvfb-run', 'xauth'))
WINE = next((x for x in ('/usr/lib/wine/wine64', shutil.which('wine64') or '', shutil.which('wine') or '') if x and os.path.exists(x)), None)
WIN_OK = GUI_OK and WINE and shutil.which('x86_64-w64-mingw32-g++-posix')


class Hopp(Exception):
    pass


def kjor(cmd, logg, tid=900, **env):
    """Kjør et program, legg utskriften i logg, og gi (kode, utskrift)."""
    fil = f'{UT}/{logg}.log'
    with open(fil, 'w') as f:
        try:
            r = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, timeout=tid, env={**os.environ, **{k: str(v) for k, v in env.items()}})
            kode = r.returncode
        except subprocess.TimeoutExpired:
            kode = -999
    return kode, open(fil, errors='replace').read()


def siste(t):
    L = [x for x in t.strip().splitlines() if x.strip()]
    return L[-1].strip() if L else ''


def t(navn, san=False):
    return f'{"build-san" if san else "build"}/tester/t_{navn}'


# ---------- Testene. Hver funksjon gir (bestått, tekst) ----------
def enkel(navn, *arg, san=False, tid=900, **env):
    def f():
        k, u = kjor([t(navn, san), *arg], navn + ('-san' if san else '') + ''.join(f'-{v}' for v in env.values()), tid, **env)
        return k == 0, siste(u) if k == 0 else f'kode {k}\n{u[-3000:]}'
    return f


def motor():
    k, u = kjor([sys.executable, 'tools/compare.py', 'tests/tilfeller', 'build/nccli'], 'motor')
    return k == 0, u.strip()


def sprak():
    k, u = kjor([sys.executable, 'tests/sprak.py'], 'sprak')
    return k == 0, siste(u) if k == 0 else u


def motor_privat():
    if not os.path.exists(EIA): raise Hopp('mangler privat program')
    k, u = kjor(['node', 'tools/mkcases.js', lagmappe('priv')], 'mkcases')
    if k: return False, f'tilfellene ble ikke laget, kode {k}\n{u[-3000:]}'
    k, u = kjor([sys.executable, 'tools/compare.py', f'{UT}/priv', 'build/nccli'], 'motor-privat')
    return k == 0, u.strip()


def grense():
    k = subprocess.run(['bash', '-c', 'ulimit -c 0; exec build/nccli --grensetest'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
    return k != 0, 'stopper ved feil indeks' if k else 'grensesjekkene virker ikke'


def eksempel(fil, mask, vol):
    def f():
        k, u = kjor([t('simuler'), f'{EKS}/{fil}', mask], 'simuler-' + mask, UT=lagmappe('simuler-' + mask))
        v = re.search(r'^volum .* -> (\d+) cm3', u, re.M); h = re.search(r' treff (\d+),', u)
        v, h = v and int(v[1]), h and int(h[1])
        return v == vol and h == 0, f'{v} cm3 (fasit {vol}), {h} ilgangstreff'
    return f


def avspilling():
    k, u = kjor([t('avspilling'), f'{EKS}/eksempel-integrex.eia', 'maz', '0'], 'avspilling')
    return k == 0 and not re.search(r'ulik fullt nett: [1-9]', u), 'blokknett likt fullt nett'


def kompensering():
    if not os.path.exists(EIA): raise Hopp('mangler privat program')
    k, u = kjor([t('kompensering'), EIA, 'maz'], 'kompensering')
    d = [float(x.split()[-1]) for x in u.splitlines() if re.search(r'[\d.]+$', x)]
    return k == 0 and bool(d) and max(d) <= 0.001, f'G41/G42 bare sideveis ({len(d)} verktøy)'


def cad(fit):
    def f():
        if not os.path.exists(EIA) or not CAD: raise Hopp('mangler integrex-test.eia eller Test.STEP')
        k, u = kjor([t('cad'), EIA, CAD, '51', '65'], 'cad' + ('-tilpasset' if fit else ''), **({'FIT': 1} if fit else {}))
        p = re.search(r'innen 0\.1: ([\d.]+)', u); v = re.search(r'volum ([\d.]+)', u)
        p, v = (float(p[1]) if p else 0), (float(v[1]) if v else 0)
        return p >= 87 and abs(v - 399.2) < 0.5 and 'treff 0' in u, f'{p} % innenfor 0,1 mm (minst 87), {v} cm3 (fasit 399,2)'
    return f


def tid_privat():
    if not os.path.exists(EIA): raise Hopp('mangler privat program')
    k, u = kjor(['build/nccli', '--file', EIA], 'tid-privat')
    m = re.search(r'^total\s+(\S+)', u, re.M)
    return bool(m) and m[1] == '1:18:41', f'{m and m[1]} (fasit 1:18:41)'


def fuzz(fil):
    def f():
        k, u = kjor([t('fuzz', True), fil, 'x'], 'fuzz-' + os.path.basename(fil), 600)
        return k == 0, 'ok' if k == 0 else f'kode {k}\n{u[-3000:]}'
    return f


def lagmappe(n):
    d = f'{UT}/{n}'; shutil.rmtree(d, ignore_errors=True); os.makedirs(d); return d


def gui(skript, win=False):
    """Skript i vinduet: Linux med ASan, eller det ferdige Windows-programmet i Wine."""
    n = os.path.basename(skript)[:-4]
    logg = ("win-" if win else "gui-") + n

    def f():
        s = open(skript).read()
        if not GUI_OK: raise Hopp('mangler xvfb')
        if '@INTEGREX@' in s and not os.path.exists(EIA): raise Hopp('mangler privat program')
        if win and not WIN_OK: raise Hopp('mangler MinGW eller Wine')
        d = lagmappe(logg)
        for a, b in {'@INTEGREX@': EIA, '@EKS@': EKS, '@UT@': d, '@STEP@': 'tests/step', '@FUZZ@': f'{UT}/inn'}.items(): s = s.replace(a, b)
        # «=== ny start» deler skriptet i flere kjøringer av programmet med samme innstillinger
        for i, del_ in enumerate(s.split('=== ny start\n')):
            open(f'{d}/{i}.txt', 'w').write(del_)
            x = ['xvfb-run', '-a', '-n', str(next(SKJERM)), '-s', '-screen 0 1600x1000x24 +extension GLX']
            if win:  # rent miljø: Wine stopper ved start med enkelte variabler satt
                x = ['env', '-i', 'PATH=/usr/bin:/bin', f'HOME={d}', f'WINEPREFIX={d}/wine', 'USER=test', 'LANG=C.UTF-8', 'WINEDEBUG=-all', 'WINEDLLOVERRIDES=mscoree,mshtml='] + x + [WINE, 'build-win/chiphappens.exe']
            else: x += ['build-san/chiphappens']
            k, u = kjor(x + ['--test', f'{d}/{i}.txt'], f'{logg}-{i}', 1200, XDG_CONFIG_HOME=f'{d}/cfg', ASAN_OPTIONS='detect_leaks=0',
                        PATH=os.path.abspath('tests/gui/falsk') + ':' + os.environ['PATH'])  # eget filvalgvindu som svarer selv
            # wineserver sender SIGKILL når en prosess ikke er helt borte et halvt sekund etter at den har avsluttet seg selv. På en
            # travel maskin rekker ikke Linux å rydde så fort. Programmet skriver «test: slutt» aller sist, så et krasj, en prosess
            # som henger eller en som drepes før det, feiler fortsatt
            if win and k == 137 and re.search(r'^test: slutt\s*$', u, re.M): k = 0
            feil = re.findall(r'^.*(?:ERROR: Addr|runtime error|^AVVIK|terminate called|finner ikke|Assertion).*$', u, re.M)
            if k or feil: return False, f'kode {k}, se {UT}/{logg}-{i}.log\n' + '\n'.join(feil[:12] or [u[-1500:]])
        return True, ''
    return f


enkle = {  # navn: hva den viser. Regnet for hånd, uten filer
    'nytt': (), 'skjaredata': (), 'maal': (), 'kjoks': (), 'skjaervinkel': (), 'holdere': (), 'g40': (), 'styring': (), 'belastning': (), 'stikk': (),
    'fortegn': (), 'innstillinger': (), 'maskiner': (), 'maskinfiler': (f'{UT}/maskinfiler',), 'okuma': (), 'fresemaskin': (), 'engelsk': (), 'omforming': (), 'tolking': (), 'historikk': (f'{UT}/historikk',),
    'emneform': (), 'straaler': (), 'verktoytekst': (), 'textops': (), 'syklus': (),
}


def alle():
    T = [('motor', 'motor', motor), ('motor', 'motor-privat', motor_privat), ('motor', 'grensesjekker', grense)]
    for fil, m, v in (('eksempel-integrex.eia', 'maz', 208), ('eksempel-ntx.nc', 'ntx', 92), ('eksempel-quickturn.nc', 'qt', 195), ('eksempel-aksel.nc', 'fl', 61), ('eksempel-okuma.min', 'okuma-lb', 79), ('eksempel-fres.nc', 'fanuc-mill', 143)):
        T.append(('emne', 'eksempel-' + m, eksempel(fil, m, v)))
    T.append(('emne', 'avspilling', avspilling))
    T += [('regn', n, enkel(n, *a)) for n, a in enkle.items()]
    T += [('regn', 'maskiner-engelsk', enkel('maskiner', 'en')), ('regn', 'sprak', sprak)]
    T += [('step', 'step', enkel('step', 'tests/step/fasit.txt')), ('step', 'step-tomme', enkel('step', 'tests/step/fasit.txt', TOM=5)),
          ('regn', 'minnefeil', enkel('minnefeil', f'{EKS}/eksempel-quickturn.nc', 'qt', 'tests/step/kule-hull.step'))]
    T += [('privat', 'kompensering', kompensering), ('privat', 'cad', cad(False)), ('privat', 'cad-tilpasset', cad(True)), ('privat', 'tid', tid_privat)]
    T += [('fuzz', 'kommentarer', enkel('kommentar_fuzz', san=True)), ('fuzz', 'step-odelagt', enkel('step', 'tests/step/fasit.txt', san=True, FUZZ=N)),
          ('fuzz', 'step-tomme-alle', enkel('step', 'tests/step/fasit.txt', TOM=1)), ('fuzz', 'step-tomme-san', enkel('step', 'tests/step/fasit.txt', san=True, TOM=4))]
    T += [('fuzz', f'fuzz-{i:02d}', fuzz(f'{UT}/inn/f{i:02d}.nc')) for i in range(int(N))]
    T += [('gui', 'gui-' + f[:-4], gui('tests/gui/' + f)) for f in sorted(os.listdir('tests/gui')) if f.endswith('.txt')]
    T += [('windows', 'win-' + n, gui(f'tests/gui/{n}.txt', True)) for n in ('okt', 'verktoyvindu', 'cad-avvik', 'maaling', 'engelsk')]
    return T


RASK = ('motor', 'emne', 'regn', 'step')


def bygg(mappe, mal, *flagg):
    t0 = time.time()
    r = subprocess.run(['cmake', '-S', '.', '-B', mappe, '-G', 'Ninja', '-DNC_TESTER=ON', *flagg], capture_output=True, text=True)
    if r.returncode == 0: r = subprocess.run(['ninja', '-C', mappe, *mal], capture_output=True, text=True)
    if r.returncode:
        print('\n'.join(x for x in (r.stdout + r.stderr).splitlines() if not x.startswith('['))[-6000:]); print('FEIL: ' + mappe + ' ble ikke bygget'); sys.exit(1)
    adv = [x for x in r.stdout.splitlines() if 'warning:' in x and 'third_party' not in x]
    print(f'bygget {mappe} ({time.time() - t0:.0f} s)' + (f', {len(adv)} advarsler:\n' + '\n'.join(adv[:20]) if adv else ''), flush=True)


def main():
    arg = sys.argv[1:] or ['rask']
    T = alle()
    minne = f'{UT}/resultat.json'
    try: gammel = json.load(open(minne))
    except (OSError, ValueError): gammel = {}
    if '--liste' in arg:
        for g, n, _ in T: print(f'{g:8}{n}')
        return
    grupper = {g for g, _, _ in T}
    def med(g, n):
        for a in arg:
            if a == 'alt' or (a == 'rask' and g in RASK) or a == g or (a == '--feilet' and gammel.get(n, {}).get('ok') is False): return True
            if a not in grupper and a not in ('alt', 'rask') and not a.startswith('-') and a in n: return True
        return False
    V = [x for x in T if med(x[0], x[1])]
    if not V: print('ingen tester passer med', ' '.join(arg)); sys.exit(2)
    os.makedirs(UT, exist_ok=True)
    g = {x[0] for x in V}
    if g & {'motor', 'emne', 'regn', 'step', 'privat'}: bygg('build', [], '-DCMAKE_BUILD_TYPE=Release')
    if g & {'fuzz', 'gui'}:
        bygg('build-san', [], '-DCMAKE_BUILD_TYPE=None', '-DNC_SAN=ON')
        shutil.rmtree(f'{UT}/inn', ignore_errors=True)
        subprocess.run([sys.executable, 'tests/lag_fuzz.py', EKS, f'{UT}/inn', str(max(12, int(N)))], check=True)
    if 'windows' in g and WIN_OK:
        r = subprocess.run(['./build-windows.sh'], capture_output=True, text=True)
        if r.returncode: print((r.stdout + r.stderr)[-4000:]); print('FEIL: Windows-versjonen ble ikke bygget'); sys.exit(1)
    V.sort(key=lambda x: -gammel.get(x[1], {}).get('s', 30))  # de lengste først
    feil, hopp, t0 = [], 0, time.time()

    def en(x):
        s = time.time()
        try: ok, txt = x[2]()
        except Hopp as e: ok, txt = None, str(e)
        except Exception as e: ok, txt = False, f'{type(e).__name__}: {e}'
        return x, ok, txt, time.time() - s
    with ThreadPoolExecutor(int(os.environ.get('JOBB', CPU))) as P:
        for f in as_completed([P.submit(en, x) for x in V]):
            (gr, n, _), ok, txt, s = f.result()
            print(f'  {"ok   " if ok else "hopp " if ok is None else "FEIL "} {gr}/{n}  {txt}  ({s:.0f} s)', flush=True)
            if ok is None: hopp += 1; continue
            gammel[n] = {'ok': bool(ok), 's': round(s, 1)}
            if not ok: feil.append(n)
    json.dump(gammel, open(minne, 'w'), indent=1)
    print(f'{len(V) - len(feil) - hopp} bestått, {len(feil)} feilet, {hopp} hoppet over på {time.time() - t0:.0f} s. Logger: {UT}')
    print('FEIL: ' + ', '.join(feil) if feil else 'ALT OK')
    sys.exit(1 if feil else 0)


main()
