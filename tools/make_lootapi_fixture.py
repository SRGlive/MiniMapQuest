#!/usr/bin/env python3
# make_lootapi_fixture.py <srcdir> <outdir>
# Builds the saved-answer folder used by "MiniMapQuest.exe --lootapi-selftest <out> <outdir>" (no network needed).
# <srcdir> holds what json.tarkov.dev serves, saved as maps.json, maps_en.json, items.json, items_en.json
#   (curl -o maps.json https://json.tarkov.dev/regular/maps  ... /maps_en  /items  /items_en).
# maps.json, maps_en.json and items_en.json are copied unchanged. items.json (17 MB, carries market prices) is cut down to id, types and handbook category ids,
# the handbook category tree, and a decoy price value on every item, so the selftest can prove that prices are dropped and never reach data\tarkovdev.
import json, sys, shutil, os
src, out = sys.argv[1], sys.argv[2]; os.makedirs(out, exist_ok=True)
for f in ('maps.json', 'maps_en.json', 'items_en.json'): shutil.copyfile(os.path.join(src, f), os.path.join(out, f))
I = json.load(open(os.path.join(src, 'items.json')))['data']
items = {}
for k, it in I['items'].items():
    items[k] = {'id': it['id'], 'types': it.get('types') or [], 'handbookCategories': it.get('handbookCategories') or [], 'avg24hPrice': 987654, 'basePrice': 111222}   # decoy values
hc = {k: {'id': c['id'], 'normalizedName': c['normalizedName'], 'parent': c.get('parent')} for k, c in I['handbookCategories'].items()}
s = json.dumps({'data': {'items': items, 'handbookCategories': hc, 'fleaMarket': {'sellOfferFeeRate': 0.03}}}, separators=(',', ':'), ensure_ascii=False)
open(os.path.join(out, 'items.json'), 'w', encoding='utf-8').write(s)
print(out, len(items), 'items,', len(hc), 'handbook categories,', len(s), 'bytes (decoy prices only)')
