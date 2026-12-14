#!/usr/bin/env python3
# Run in a folder holding json.tarkov.dev/regular/{maps,maps_en,items,items_en} saved as j_maps.json, j_maps_en.json, j_items.json, j_items_en.json.
# The output keeps only the fields part_lootapi.cpp asks api.tarkov.dev for (no prices); use it with --lootapi-selftest <outdir> <fixture.json>.
# Builds a GraphQL-shaped tarkov.dev answer (only the fields MMQ asks for, NO prices) from json.tarkov.dev dumps,
# for offline selftests while api.tarkov.dev/graphql answers 422. Usage: make_fixture.py out.json [mapkeys,...]
import json, sys
M = json.load(open('j_maps.json'))['data']; ME = json.load(open('j_maps_en.json'))['data']
I = json.load(open('j_items.json'))['data']; IE = json.load(open('j_items_en.json'))['data']
want = sys.argv[2].split(',') if len(sys.argv) > 2 else None
LC = M['lootContainers']
def P(p): return {'x': p['x'], 'y': p['y'], 'z': p['z']}
maps = []
for m in M['maps'].values():
    if want and m['normalizedName'] not in want: continue
    lcs = []
    for c in m.get('lootContainers') or []:
        t = LC.get(c['lootContainer'])
        lcs.append({'lootContainer': {'normalizedName': t['normalizedName'], 'name': ME.get(t['name'], IE.get(t['name'], t['normalizedName']))} if t else None, 'position': P(c['position'])})
    ll = [{'items': [{'id': i} for i in l.get('items') or []], 'position': P(l['position'])} for l in m.get('lootLoose') or []]
    maps.append({'normalizedName': m['normalizedName'], 'name': ME.get(m['name'], m['normalizedName']), 'lootContainers': lcs, 'lootLoose': ll})
used = None
if want:
    used = set(i['id'] for m in maps for l in m['lootLoose'] for i in l['items'])
hc = [{'id': c['id'], 'normalizedName': c['normalizedName'], 'parent': {'id': c['parent']} if c.get('parent') else None} for c in I['handbookCategories'].values()]
items = []; keys = []
for it in I['items'].values():
    if used is not None and it['id'] not in used: continue
    items.append({'id': it['id'], 'types': it.get('types') or [], 'handbookCategories': [{'id': h} for h in it.get('handbookCategories') or []]})
    if 'keys' in (it.get('types') or []): keys.append({'id': it['id'], 'name': IE.get(it['id'] + ' Name', it['normalizedName'])})
out = {'data': {'maps': maps, 'handbookCategories': hc, 'items': items, 'keyItems': keys}}
s = json.dumps(out, separators=(',', ':'), ensure_ascii=False)
for bad in ('rice', 'sellFor', 'buyFor', 'fleaMarket'):
    assert bad not in s.replace('Price-', ''), bad
open(sys.argv[1], 'w', encoding='utf-8').write(s)
print(sys.argv[1], len(s), 'bytes', len(maps), 'maps', len(items), 'items', len(keys), 'keys')
