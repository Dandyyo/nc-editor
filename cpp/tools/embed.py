#!/usr/bin/env python3
# Bygger inn skrifter og data som C-tabeller i gen/embedded.cpp
import os
os.chdir(os.path.join(os.path.dirname(__file__), '..'))
items = [('font_ui', 'fonts/Barlow-Medium.ttf'), ('font_ui_bold', 'fonts/Barlow-SemiBold.ttf'), ('font_mono', 'fonts/JetBrainsMono-Regular.ttf'), ('font_mono_bold', 'fonts/JetBrainsMono-Bold.ttf'), ('font_icons', 'fonts/lucide.ttf'), ('data_json', 'data/data.json'), ('en_json', 'data/en.json')]
os.makedirs('gen', exist_ok=True)
with open('gen/embedded.h', 'w') as h:
    h.write('#pragma once\n')
    for n, p in items: h.write(f'extern const unsigned char {n}[];\nextern const unsigned int {n}_len;\n')
with open('gen/embedded.cpp', 'w') as c:
    c.write('#include "embedded.h"\n')
    for n, p in items:
        b = open(p, 'rb').read()
        if n.endswith('_json'): b += b'\0'
        c.write(f'alignas(16) const unsigned char {n}[] = {{' + ','.join(str(x) for x in b) + f'}};\nconst unsigned int {n}_len = {len(b)};\n')

# Standardmaskinene: én fil hver i data/maskiner. De hører til motoren, så nccli og testene har dem også
M = sorted(f for f in os.listdir('data/maskiner') if f.endswith('.json'))
with open('gen/maskiner.h', 'w') as h:
    h.write('#pragma once\nstruct Maskinfil { const char* navn; const unsigned char* data; unsigned int len; };\nextern const Maskinfil maskinfiler[];\nextern const int maskinfiler_n;\n')
with open('gen/maskiner.cpp', 'w') as c:
    c.write('#include "maskiner.h"\n')
    for i, f in enumerate(M): c.write(f'static const unsigned char m{i}[] = {{' + ','.join(map(str, open('data/maskiner/' + f, 'rb').read())) + '};\n')
    c.write('const Maskinfil maskinfiler[] = {\n' + ''.join(f'    {{"{f}", m{i}, sizeof m{i}}},\n' for i, f in enumerate(M)) + f'}};\nconst int maskinfiler_n = {len(M)};\n')
