// ================================================================ v0.7.7: Update loot from tarkov.dev (json.tarkov.dev; manual only; never prices)
// tarkov.dev retired its GraphQL API (api.tarkov.dev answers "GraphQL server unavailable" since 2026-07; tarkov-dev issue #1312, wontfix). Its public JSON API,
// https://json.tarkov.dev/<mode>/..., replaces it. When you click "Update loot from tarkov.dev", MMQ downloads (HTTPS GET, host limited to tarkov.dev, no redirects, size cap):
//   /<mode>/maps      map loot: containers (type + position) and loose-loot spawns (item ids + position)
//   /<mode>/maps_en   English names of the containers
//   /<mode>/items     item types and handbook categories  -- this file also carries market prices; MMQ reads ONLY id, types and category ids, one entry at a time,
//                     and drops everything else the moment the entry has been read, so no price is ever kept, stored or shown
//   /<mode>/items_en  English item names (used only for the names of loose key spawns)
// <mode> = regular unless [lootdata] mode in the ini says pve or pvp-season (the loot is the same in all three). The map-data pack (maps\<map>.layers.txt + .loottypes.txt)
// is the fallback and is never modified; Load from file / Import map data from zip stays as the second fallback.
// Kept per map in data\tarkovdev\<map>.layers.txt and <map>.loottypes.txt, in exactly the pack's basic format:
//   location (x z y; the floor follows from y like the pack), a simple name, the category (layer) and, for loose-loot spots, one type.
// No per-item lists, no spawn chances and no prices.
static std::string LaModeOf(const std::wstring& m) { return m == L"pve" ? "pve" : m == L"pvp-season" ? "pvp-season" : "regular"; }
static std::string LaMode() { std::wstring m = IniGet(g_ini, L"lootdata", L"mode", L"regular"); for (auto& c : m) c = (wchar_t)towlower(c); return LaModeOf(m); }
struct LaRaw { std::string maps, mapsEn, items, itemsEn; };
static const LaRaw* g_laFixture = nullptr;   // selftests: answers to use instead of the network
static std::vector<std::wstring> g_laWant;         // map keys installed when the download started
struct LaMap { std::wstring key; std::string layers, types; int cont = 0, loose = 0, valuable = 0, keys = 0; int perType[LT_COUNT] = {0}; };
struct LaResult { std::vector<LaMap> maps; std::vector<std::wstring> missing; std::string mode; };
static LaResult* g_laRes = nullptr;
static std::wstring LaToday() { SYSTEMTIME t; GetLocalTime(&t); wchar_t b[32]; swprintf(b, 32, L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); return b; }
static bool LaPriceKey(const std::string& k) {
    std::string l; for (char c : k) l += (char)tolower((unsigned char)c);
    return l.find("price") != std::string::npos || l == "sellfor" || l == "buyfor" || l == "sellertrader" || l == "selltotrader" || l == "buyfromtrader" || l.find("flea") == 0 || l == "traderprices" || l == "changelast48h" || l == "changelast48hpercent"; }
static bool LaHasPrice(const JV& v, std::string& which, int depth = 0) {
    if (depth > 40) return false;
    if (v.t == JV::OBJ) { for (auto& p : v.o) { if (LaPriceKey(p.first)) { which = p.first; return true; } if (LaHasPrice(p.second, which, depth + 1)) return true; } }
    else if (v.t == JV::ARR) { for (auto& e : v.a) if (LaHasPrice(e, which, depth + 1)) return true; }
    return false; }
static const char* LaLayerFor(const std::string& n) {
    static const char* M[][2] = {{"jacket", "jacket"}, {"safe", "safe"}, {"buried-barrel-cache", "cache"}, {"ground-cache", "cache"}, {"shturmans-stash", "cache"},
        {"weapon-box", "weaponbox"}, {"toolbox", "toolbox"}, {"medbag", "meds"}, {"medcase", "meds"}, {"medical-supply-crate", "meds"}, {"wooden-ammo-box", "ammo"},
        {"grenade-box", "grenade"}, {"wooden-crate", "crate"}, {"technical-supply-crate", "crate"}, {"ration-supply-crate", "provisions"}, {"duffle-bag", "duffle"},
        {"dead-scav", "deadscav"}, {"pc-block", "pc"}, {"drawer", "filing"}, {"pmc-body", "other"}, {"civilian-body", "other"}, {"cash-register", "money"}};
    for (auto& m : M) if (n == m[0]) return m[1]; return "other"; }
static std::string LaTitle(const std::string& norm) { std::string o; bool up = true; for (char c : norm) { if (c == '-' || c == '_') { o += ' '; up = true; } else { o += up ? (char)toupper((unsigned char)c) : c; up = false; } } return o; }
static std::string LaClean(std::string s) { for (char& c : s) if (c == '\t' || c == '\r' || c == '\n') c = ' '; while (!s.empty() && s.back() == ' ') s.pop_back(); return s; }
static const JV* LaArr(const JV* o, const char* k) { const JV* v = o ? o->get(k) : nullptr; return v && v->t == JV::ARR ? v : nullptr; }
static std::string LaS(const JV& o, const char* k) { const JV* v = o.get(k); return v && v->t == JV::STR ? v->s : std::string(); }
static bool LaPos(const JV& o, double& x, double& y, double& z) { const JV* p = o.get("position"); if (!p || p->t != JV::OBJ) return false;
    const JV *a = p->get("x"), *b = p->get("y"), *c = p->get("z"); if (!a || !b || !c || a->t != JV::NUM || b->t != JV::NUM || c->t != JV::NUM) return false; x = a->n; y = b->n; z = c->n; return true; }

// Reads one JSON object answer into a flat string dictionary ({"data":{"<id> Name":"..."}} or {"<id> Name":"..."}).
static bool LaDict(const std::string& raw, std::map<std::string, std::string>& d, std::wstring& err, const wchar_t* what) {
    d.clear(); if (raw.empty()) return true; JParser jp; JV r;
    if (!jp.parse(raw, r) || r.t != JV::OBJ) { err = std::wstring(L"tarkov.dev's ") + what + L" answer could not be read (" + Utf8(jp.err.empty() ? std::string("not JSON") : jp.err) + L")"; return false; }
    const JV* n = r.get("data"); if (!n || n->t != JV::OBJ) n = &r; for (auto& p : n->o) if (p.second.t == JV::STR) d[p.first] = p.second.s; return true; }
struct LaItem { bool keyType = false; std::vector<std::string> cats; };
// Streams the (large, price-carrying) items answer: for every entry only id, types and handbook category ids are copied out, plus the handbook category tree;
// every other field of every entry is dropped as soon as the entry has been parsed. Nothing price-related is ever kept.
static bool LaScanItems(const std::string& raw, std::map<std::string, LaItem>& items, std::map<std::string, std::pair<std::string, std::string>>& hc, std::wstring& err) {
    JParser jp; jp.p = raw.data(); jp.e = jp.p + raw.size(); jp.err.clear();
    auto members = [&](auto&& f) -> bool {
        jp.ws(); if (jp.p >= jp.e || *jp.p != '{') return false; jp.p++; jp.ws(); if (jp.p < jp.e && *jp.p == '}') { jp.p++; return true; }
        for (;;) { jp.ws(); std::string k; if (!jp.str(k)) return false; jp.ws(); if (jp.p >= jp.e || *jp.p != ':') return false; jp.p++;
            if (!f(k)) return false; jp.ws(); if (jp.p < jp.e && *jp.p == ',') { jp.p++; continue; } if (jp.p < jp.e && *jp.p == '}') { jp.p++; return true; } return false; } };
    auto idOf = [](const JV& v) { return v.t == JV::STR ? v.s : (v.t == JV::OBJ ? LaS(v, "id") : std::string()); };
    bool ok = members([&](const std::string& k) -> bool {
        if (k != "data") { JV skip; return jp.val(skip, 0); }
        return members([&](const std::string& k2) -> bool {
            if (k2 == "items") return members([&](const std::string& id) -> bool { JV it; if (!jp.val(it, 2)) return false;
                if (it.t == JV::OBJ) { LaItem li; if (const JV* ts = LaArr(&it, "types")) for (auto& t : ts->a) if (t.t == JV::STR && t.s == "keys") li.keyType = true;
                    if (const JV* hs = LaArr(&it, "handbookCategories")) for (auto& c : hs->a) { std::string cid = idOf(c); if (!cid.empty()) li.cats.push_back(cid); }
                    items[id] = li; }
                return true; });
            if (k2 == "handbookCategories") return members([&](const std::string& id) -> bool { JV c; if (!jp.val(c, 2)) return false;
                if (c.t == JV::OBJ) { std::string par; if (const JV* p = c.get("parent")) par = idOf(*p); hc[id] = {LaS(c, "normalizedName"), par}; }
                return true; });
            JV skip; return jp.val(skip, 1); }); });
    if (!ok) { err = L"tarkov.dev's items answer could not be read (" + Utf8(jp.err.empty() ? std::string("unexpected layout") : jp.err) + L")"; return false; }
    if (items.empty()) { err = L"tarkov.dev's items answer had no items"; return false; }
    return true; }
// Converts the tarkov.dev answers into the pack's basic format for the wanted map keys. err is set (and false returned) when nothing usable came back.
static bool LaConvert(const LaRaw& raw, const std::vector<std::wstring>& want, const std::wstring& date, const std::string& mode, LaResult& out, std::wstring& err) {
    out = LaResult(); out.mode = mode; JParser jp; JV root;
    if (raw.maps.find_first_not_of(" \t\r\n") == std::string::npos) { err = L"tarkov.dev sent an empty map answer"; return false; }
    if (!jp.parse(raw.maps, root) || root.t != JV::OBJ) { err = L"tarkov.dev's map answer could not be read (" + Utf8(jp.err.empty() ? std::string("not JSON") : jp.err) + L")"; return false; }
    std::string pk; if (LaHasPrice(root, pk)) { err = L"tarkov.dev's map answer contained a price field (" + Utf8(pk) + L"), so it was discarded. Mini Map Quest never stores prices."; return false; }
    const JV* data = root.get("data"); std::vector<const JV*> mlist;
    if (data && data->t == JV::OBJ) if (const JV* mm = data->get("maps")) { if (mm->t == JV::OBJ) for (auto& p : mm->o) mlist.push_back(&p.second); else if (mm->t == JV::ARR) for (auto& e : mm->a) mlist.push_back(&e); }
    if (mlist.empty()) { err = L"tarkov.dev's map answer had no map list"; return false; }
    std::map<std::string, std::pair<std::string, std::string>> ctype;   // container type id -> (normalizedName, name key)
    if (const JV* lc = data->get("lootContainers")) if (lc->t == JV::OBJ) for (auto& p : lc->o) if (p.second.t == JV::OBJ) ctype[p.first] = {LaS(p.second, "normalizedName"), LaS(p.second, "name")};
    std::map<std::string, std::string> mapsEn, itemsEn; if (!LaDict(raw.mapsEn, mapsEn, err, L"map names") || !LaDict(raw.itemsEn, itemsEn, err, L"item names")) return false;
    std::map<std::string, LaItem> items; std::map<std::string, std::pair<std::string, std::string>> hc; if (!LaScanItems(raw.items, items, hc, err)) return false;
    auto chain = [&](std::string id) { std::vector<std::string> v; while (!id.empty() && v.size() < 16) { auto it = hc.find(id); if (it == hc.end()) break; v.push_back(it->second.first); id = it->second.second; } return v; };
    std::map<std::string, int> ity;   // item id -> LT_*
    for (auto& kv : items) {
        std::vector<std::string> best; for (auto& c : kv.second.cats) { auto ch = chain(c); if (ch.size() > best.size()) best = ch; }
        int t = LT_OTHER;
        if (!best.empty()) { const std::string &leaf = best.front(), &rt = best.back();
            if (rt == "provisions") t = LT_PROV; else if (rt == "medication") t = LT_MED; else if (rt == "keys") t = LT_KEYS; else if (rt == "ammo") t = LT_AMMO;
            else if (rt == "weapon-parts-mods" || rt == "weapons") t = LT_WPARTS; else if (rt == "money" || leaf == "valuables") t = LT_VAL;
            else if (leaf == "electronics" || leaf == "energy-elements") t = LT_TECH; else if (rt == "barter-items") t = LT_BARTER; else if (rt == "info-items") t = LT_VAL;
            else if (kv.second.keyType) t = LT_KEYS; }
        else if (kv.second.keyType) t = LT_KEYS;
        ity[kv.first] = t; }
    static const int PRIO[LT_COUNT] = {LT_KEYS, LT_VAL, LT_MED, LT_TECH, LT_PROV, LT_AMMO, LT_WPARTS, LT_BARTER, LT_OTHER};
    auto dominant = [&](const std::vector<int>& ts) { int c[LT_COUNT] = {0}, top = 0; for (int t : ts) top = std::max(top, ++c[t]); for (int t : PRIO) if (c[t] == top && top > 0) return t; return (int)LT_OTHER; };
    std::string src = "source: tarkov.dev JSON API (json.tarkov.dev/" + mode + "/maps, " + QU8(date) + "); loose-loot spots originate from Single Player Tarkov (CC BY-NC-SA 4.0), see MAPDATA_LICENSE.txt. "
                      "Simplified to location, category, a simple name and a loose-loot type (no item lists, no chances, no prices).";
    for (const std::wstring& key : want) {
        const JV* m = nullptr; for (const JV* e : mlist) if (e->t == JV::OBJ && Utf8(LaS(*e, "normalizedName")) == key) { m = e; break; }
        if (!m) { out.missing.push_back(key); continue; }
        struct Row { std::string layer; double x, z, y; std::string label, card; int type; };
        std::vector<Row> rows; LaMap lm; lm.key = key;
        if (const JV* lcs = LaArr(m, "lootContainers")) for (auto& c : lcs->a) { if (c.t != JV::OBJ) continue; const JV* t = c.get("lootContainer"); double x, y, z;
            if (!t || !LaPos(c, x, y, z)) continue; auto ct = ctype.find(t->t == JV::STR ? t->s : (t->t == JV::OBJ ? LaS(*t, "id") : std::string())); if (ct == ctype.end()) continue;
            const std::string& norm = ct->second.first; std::string nm; { auto e = mapsEn.find(ct->second.second); if (e != mapsEn.end()) nm = LaClean(e->second); }
            if (nm.empty() || (nm.size() > 5 && nm.compare(nm.size() - 5, 5, " Name") == 0)) nm = LaTitle(norm); if (nm.empty()) nm = "Container";
            rows.push_back({LaLayerFor(norm), x, z, y, nm, nm + "\\n\\nLoot container (tarkov.dev JSON)", -1}); lm.cont++; }
        if (const JV* ll = LaArr(m, "lootLoose")) for (auto& l : ll->a) { if (l.t != JV::OBJ) continue; double x, y, z; if (!LaPos(l, x, y, z)) continue;
            std::vector<std::string> keyIds; std::vector<int> rest; bool val = false;
            if (const JV* its = LaArr(&l, "items")) for (auto& i : its->a) { std::string id = i.t == JV::OBJ ? LaS(i, "id") : (i.t == JV::STR ? i.s : std::string()); if (id.empty()) continue;
                auto f = ity.find(id); int t = f == ity.end() ? (int)LT_OTHER : f->second;
                if (t == LT_KEYS) { if (std::find(keyIds.begin(), keyIds.end(), id) == keyIds.end()) keyIds.push_back(id); } else { rest.push_back(t); if (t == LT_VAL) val = true; } }
            if (!keyIds.empty()) { std::string label = "Key spawn", card = "Key spawn\\n\\nKey spawn (tarkov.dev JSON)";
                if (keyIds.size() == 1) { auto k = itemsEn.find(keyIds[0] + " Name"); std::string nm = k != itemsEn.end() && !LaClean(k->second).empty() ? LaClean(k->second) : std::string("Key");
                    std::string sh = nm; if (sh.size() > 4) { std::string tail = sh.substr(sh.size() - 4); for (char& c : tail) c = (char)tolower((unsigned char)c); if (tail == " key") sh.resize(sh.size() - 4); }
                    label = sh; card = nm + "\\n\\nLoose key spawn (tarkov.dev JSON)"; }
                rows.push_back({"key", x, z, y, label, card, LT_KEYS}); lm.keys++; lm.perType[LT_KEYS]++; }
            if (!rest.empty()) { int t = dominant(rest);
                if (val) { rows.push_back({"valuable", x, z, y, "Valuable loot", "Valuable loot\\n\\nValuable spawn (tarkov.dev JSON)", t}); lm.valuable++; }
                else { rows.push_back({"loose", x, z, y, "Loose loot", "Loose loot\\n\\nLoose-loot spawn (tarkov.dev JSON)", t}); lm.loose++; }
                lm.perType[t]++; } }
        if (rows.empty()) { out.missing.push_back(key); continue; }   // nothing for this map in the answer: it keeps the pack's loot
        std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { if (a.layer != b.layer) return a.layer < b.layer; if (a.x != b.x) return a.x < b.x; if (a.z != b.z) return a.z < b.z; return a.y < b.y; });
        lm.layers = "# layer x z y label[<TAB>info card text, \\n = new line]   " + src + "\n";
        lm.types = "# loose-loot type tags: layer x z y type   types: provisions tech valuables medical weaponparts ammo keys barter other   " + src + " Only the type is stored.\n";
        char b[64];
        for (auto& r : rows) { snprintf(b, sizeof b, " %.2f %.2f %.2f ", r.x, r.z, r.y); lm.layers += r.layer + b + r.label + "\t" + r.card + "\n";
            if (r.type >= 0) { snprintf(b, sizeof b, " %.2f %.2f %.2f ", r.x, r.z, r.y); lm.types += r.layer + b + QU8(LTNAME[r.type]) + "\n"; } }
        out.maps.push_back(lm); }
    if (out.maps.empty()) { err = L"tarkov.dev's answer had none of your installed maps"; return false; }
    return true; }

// ---- cache folder (data\tarkovdev); the previous copy of each replaced file is kept in data\tarkovdev\previous
static bool LootApiAnyCache() { WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((LootApiDir() + L"\\*.layers.txt").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return false; FindClose(h); return true; }
static std::wstring LootApiSourceText(const std::wstring& key) {
    if (!key.empty() ? LootApiHas(key) : LootApiAnyCache()) { std::wstring t = IniGet(g_ini, L"lootdata", L"fetched", L""); if (t.size() >= 16) { t = t.substr(0, 16); for (auto& c : t) if (c == L'T') c = L' '; }
        return L"tarkov.dev JSON" + (t.empty() ? std::wstring() : L", " + t); }
    return L"map-data pack"; }
static void LaBackupCache() {
    std::wstring d = LootApiDir(), pv = d + L"\\previous"; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((d + L"\\*.txt").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return;
    QMkDirs(pv); do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) CopyFileW((d + L"\\" + fd.cFileName).c_str(), (pv + L"\\" + fd.cFileName).c_str(), FALSE); } while (FindNextFileW(h, &fd)); FindClose(h); }
// Reload one map's loot from the current source (tarkov.dev cache or pack), then own loot, type tags and your loot edits, like at start-up.
static void LootReloadStock(MapDef& m) {
    m.ownLoot = false; m.pts.clear(); m.basePts.clear(); std::string s;
    if (ReadAll(LootLayersFile(g_dir + L"\\maps", m.key), s)) {
        for (size_t p = 0; p < s.size();) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
            std::string ln = s.substr(p, e - p); p = e + 1; if (ln.empty() || ln[0] == '#') continue;
            char ly[32]; double x, z, y; int n = 0;
            if (sscanf(ln.c_str(), "%31s %lf %lf %lf %n", ly, &x, &z, &y, &n) >= 4) {
                std::wstring lw = Utf8(ly); int li = -1; for (int i = 0; i < L_COUNT; i++) if (lw == LNAME[i]) li = i;
                if (li < 0) continue; std::string t = n > 0 ? ln.substr(n) : ""; while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
                std::string card; size_t tab = t.find('\t'); if (tab != std::string::npos) { card = t.substr(tab + 1); t = t.substr(0, tab); while (!t.empty() && t.back() == ' ') t.pop_back(); }
                for (size_t q = 0; (q = card.find("\\n", q)) != std::string::npos;) card.replace(q, 2, "\n");
                m.pts.push_back({li, x, z, y, Utf8(t), Utf8(card)}); } } }
    bool y = false; for (auto& p : m.pts) if (fabs(p.y) > 0.01) { y = true; break; } if (y) m.ptsY = true;
    if (m.ptsY) for (auto& p : m.pts) p.fl = FloorAt(m, p.x, p.y, p.z);
    ApplyOwnLoot(m); ApplyLootTypes(m); ApplyLootEdits(m); }
static bool LaApply(const LaResult& r, std::wstring& err) {
    std::wstring d = LootApiDir(); if (!QMkDirs(d)) { err = L"could not create " + d; return false; }
    LaBackupCache();
    for (auto& m : r.maps) { if (!QWriteAtomic(d + L"\\" + m.key + L".layers.txt", m.layers, err) || !QWriteAtomic(d + L"\\" + m.key + L".loottypes.txt", m.types, err)) return false; }
    for (auto& k : r.missing) { DeleteFileW((d + L"\\" + k + L".layers.txt").c_str()); DeleteFileW((d + L"\\" + k + L".loottypes.txt").c_str()); }   // not in the answer: that map keeps the pack's loot
    std::string meta = "Mini Map Quest loot data from tarkov.dev's JSON API (https://json.tarkov.dev/" + r.mode + "/maps, maps_en, items, items_en)\r\nfetched: " + QU8(QNow()) + "\r\n"
        "kept: location, category, a simple name and one loose-loot type per spot. No item lists, no chances, no prices.\r\n"
        "loose-loot spots originate from Single Player Tarkov (CC BY-NC-SA 4.0); see MAPDATA_LICENSE.txt and THIRD_PARTY_NOTICES.md.\r\n";
    meta += "price data in tarkov.dev's item file is discarded as it is read; none is kept or stored.\r\n";
    for (auto& m : r.maps) { char b[200]; snprintf(b, sizeof b, "%s: %d containers, %d loose loot, %d valuable, %d key\r\n", QU8(m.key).c_str(), m.cont, m.loose, m.valuable, m.keys); meta += b; }
    for (auto& k : r.missing) meta += QU8(k) + ": not in the answer, map-data pack loot kept\r\n";
    if (!QWriteAtomic(d + L"\\source.txt", meta, err)) return false;
    IniSet(L"lootdata", L"source", L"tarkov.dev"); IniSet(L"lootdata", L"fetched", QNow());
    for (auto& m : g_maps) LootReloadStock(m);
    return true; }
static void LaClearCache() {   // back to the map-data pack: the tarkov.dev files move to data\tarkovdev\previous
    LaBackupCache(); std::wstring d = LootApiDir(); WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((d + L"\\*.txt").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) { do { std::wstring n = fd.cFileName; if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (n.size() > 11 && (n.rfind(L".layers.txt") == n.size() - 11 || (n.size() > 14 && n.rfind(L".loottypes.txt") == n.size() - 14)))) DeleteFileW((d + L"\\" + n).c_str()); } while (FindNextFileW(h, &fd)); FindClose(h); }
    IniSet(L"lootdata", L"source", L"pack"); }
static void LootApiUsePack() {
    if (!LootApiAnyCache()) { Notice(L"Loot already comes from the map-data pack."); if (g_hwnd) Present(); return; }
    LaClearCache(); for (auto& m : g_maps) LootReloadStock(m); g_tip.on = false; Log(L"loot data: back to the map-data pack (tarkov.dev copy kept in data\\tarkovdev\\previous)");
    Notice(L"Loot now comes from the map-data pack again"); if (g_hwnd) Present(); if (g_mini) PresentMini(); }
// ---- download (worker thread, inside the map-data progress window)
static bool LaGet(const std::wstring& path, std::string& out, LONGLONG& base, std::wstring& err) {
    int http = 0; std::wstring e; g_qhProgress = &g_dlGot; g_qhBase = base; g_qhMax = 64u * 1024u * 1024u; g_qhGzip = true;
    bool ok = QHttps(L"json.tarkov.dev", path, L"GET", nullptr, out, e, http); g_qhProgress = nullptr; g_qhBase = 0; g_qhMax = 32u * 1024u * 1024u; g_qhGzip = false;
    if (!ok) { err = L"could not download json.tarkov.dev" + path + L": " + (e.empty() ? std::wstring(L"no answer") : e); return false; }
    if (http != 200) { err = L"json.tarkov.dev" + path + L" answered HTTP " + std::to_wstring(http); return false; }
    base += (LONGLONG)out.size(); return true; }
static bool LaFetch(LaRaw& raw, const std::string& mode, std::wstring& err) {
    if (g_laFixture) { raw = *g_laFixture; return true; }
    std::wstring b = L"/" + Utf8(mode); LONGLONG base = 0; g_dlGot = 0; g_dlTotal = 0;
    DlSay(L"Downloading loot data from json.tarkov.dev (1 of 4: map loot)..."); if (!LaGet(b + L"/maps", raw.maps, base, err)) return false; if (g_dlCancel) { err = L"Cancelled."; return false; }
    DlSay(L"Downloading loot data from json.tarkov.dev (2 of 4: container names)..."); if (!LaGet(b + L"/maps_en", raw.mapsEn, base, err)) return false; if (g_dlCancel) { err = L"Cancelled."; return false; }
    DlSay(L"Downloading loot data from json.tarkov.dev (3 of 4: item categories)..."); if (!LaGet(b + L"/items", raw.items, base, err)) return false; if (g_dlCancel) { err = L"Cancelled."; return false; }
    DlSay(L"Downloading loot data from json.tarkov.dev (4 of 4: key names)..."); if (!LaGet(b + L"/items_en", raw.itemsEn, base, err)) return false;
    return true; }
// v0.9.2: UNTAR spawns from the same maps answer (part_untar.cpp)
struct UntarLive { std::map<std::wstring, std::string> files; std::map<std::wstring, int> points; bool sawSpawns = false; };
static bool UntarFromMapsJson(const std::string& raw, const std::wstring& date, const std::string& mode, UntarLive& out);
static bool UntarSaveLive(const UntarLive& u, std::wstring& err);
static UntarLive* g_untarPending = nullptr;
static bool LaWorker(std::wstring& err) {
    DlSay(L"Downloading loot data from json.tarkov.dev..."); if (g_laUiDelayMs > 0) { for (int i = 0; i < 10; i++) { g_dlGot = (LONGLONG)(i + 1) * 350000; Sleep(g_laUiDelayMs / 10); } }
    LaRaw raw; LaRaw ui; if (!g_laUiFixture.empty()) { std::wstring d = Utf8(g_laUiFixture); ReadAll(d + L"\\maps.json", ui.maps); ReadAll(d + L"\\maps_en.json", ui.mapsEn); ReadAll(d + L"\\items.json", ui.items); ReadAll(d + L"\\items_en.json", ui.itemsEn); g_laFixture = &ui; }
    std::string mode = LaMode(); bool fetched = LaFetch(raw, mode, err); if (!g_laUiFixture.empty()) g_laFixture = nullptr; if (!fetched) return false;
    if (g_dlCancel) { err = L"Cancelled."; return false; }
    DlSay(L"Converting the loot data (locations and types only; prices are dropped)..."); LaResult* r = new LaResult();
    bool ok = LaConvert(raw, g_laWant, LaToday(), mode, *r, err);
    { UntarLive* u = new UntarLive(); if (ok && UntarFromMapsJson(raw.maps, LaToday(), mode, *u)) { delete g_untarPending; g_untarPending = u; } else delete u; }   // v0.9.2 UNTAR spawns (season02untar*)
    raw = LaRaw(); if (!ok) { delete r; return false; }
    delete g_laRes; g_laRes = r; return true; }
static void LaFallback(const std::wstring& err) {
    std::wstring cur = LootApiAnyCache() ? L"the tarkov.dev loot it downloaded before" : L"the loot from the map-data pack";
    int r = MessageBoxW(g_hwnd, (L"Could not update loot from tarkov.dev.\n\n" + err + L"\n\nNothing was changed: Mini Map Quest keeps using " + cur + L".\n\n"
        L"Use the map-data pack instead?\n    Yes = download the map-data pack (about 320 MB, from the project data page; MMQ restarts)\n    No = load a map-data pack from a file (Load from file\u2026)\n    Cancel = keep the current loot data").c_str(),
        L"Mini Map Quest - loot data from tarkov.dev", MB_YESNOCANCEL | MB_ICONWARNING | MB_DEFBUTTON3 | MB_SETFOREGROUND | MB_TOPMOST);
    if (r == IDYES || r == IDNO) { g_ossBeforeRestart = LaClearCache; if (r == IDYES) OssMenuDownload(); else OssMenuImport(); g_ossBeforeRestart = nullptr; } }
static void LootApiStart() {
    if (QuestRefreshBusy()) { Notice(L"Wait until the quest update from tarkov.dev has finished."); if (g_hwnd) Present(); return; }
    if (g_maps.empty()) { MessageBoxW(g_hwnd, L"Install the map data first (tray > Import map data from zip\u2026); the tarkov.dev loot update only replaces the loot spots of installed maps.", L"Mini Map Quest - loot data from tarkov.dev", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST); return; }
    if (!g_laAutoYes && MessageBoxW(g_hwnd, (L"Download the current loot spots for your " + std::to_wstring(g_maps.size()) + L" maps from tarkov.dev's public JSON API (json.tarkov.dev; about 4 MB, 28 MB unpacked)?\n\n"
        L"Kept: container and loose-loot locations, a simple name, the category, the floor and a loose-loot type. No item lists, no chances, no prices: the item file tarkov.dev serves also lists market prices, "
        L"MMQ reads only the categories and key names from it and discards the rest as it reads it.\n"
        L"Nothing is uploaded (no account; tarkov.dev sees your IP address like any download). Your loot edits, pins and settings stay.\n\nNow using: " + LootApiSourceText(L"") +
        L".\nIf tarkov.dev does not answer, MMQ offers the map-data pack instead.").c_str(), L"Mini Map Quest - update loot from tarkov.dev", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) != IDYES) return;
    g_laWant.clear(); for (auto& m : g_maps) g_laWant.push_back(m.key);
    Log(L"loot data: update from tarkov.dev requested (%d maps, %hs)", (int)g_laWant.size(), LaMode().c_str());
    g_dlRoot = g_dir; bool ok = OssDownloadData(DLM_LOOTAPI, L""); std::wstring msg = g_dlMsg;
    if (!ok) { Log(L"loot data: tarkov.dev update failed: %ls", msg.c_str()); if (g_dlCancel) { Notice(L"Loot update cancelled; nothing was changed."); if (g_hwnd) Present(); return; } LaFallback(msg); return; }
    std::wstring err; LaResult* r = g_laRes; g_laRes = nullptr;
    if (!r || !LaApply(*r, err)) { Log(L"loot data: could not save the tarkov.dev loot: %ls", err.c_str()); LaFallback(L"The download worked, but saving it failed: " + err); delete r; return; }
    if (g_untarPending) { std::wstring ue; if (!UntarSaveLive(*g_untarPending, ue)) Log(L"untar: could not save UNTAR spawns: %ls", ue.c_str()); delete g_untarPending; g_untarPending = nullptr; }   // v0.9.2
    int c = 0, l = 0; for (auto& m : r->maps) { c += m.cont; l += m.loose + m.valuable + m.keys; }
    std::wstring sum = L"Loot updated from tarkov.dev: " + std::to_wstring(r->maps.size()) + L" maps, " + std::to_wstring(c) + L" containers, " + std::to_wstring(l) + L" loose-loot spots.";
    if (!r->missing.empty()) { sum += L"\nNot in tarkov.dev's answer (pack loot kept): "; for (size_t i = 0; i < r->missing.size(); i++) sum += (i ? L", " : L"") + r->missing[i]; }
    Log(L"loot data: %ls", sum.c_str()); delete r; g_tip.on = false; Present(); if (g_mini) PresentMini();
    MessageBoxW(g_hwnd, (sum + L"\n\nSaved in data\\tarkovdev (the map-data pack files are unchanged). Your loot edits were applied on top.\nTray > Use map-data pack loot again switches back.").c_str(), L"Mini Map Quest - loot data from tarkov.dev", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST); }

// ---- --mapdata-download-selftest <outdir>: the map-data pack download from the public release into an empty folder (headless: download, SHA-256 check, unpack, install)
static int MapDataDownloadSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); FILE* f = _wfopen((outdir + L"\\mapdata_download_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); fflush(f ? f : stdout); };
    auto I = [&](const std::wstring& s) { if (f) fwprintf(f, L"INFO  %ls\n", s.c_str()); };
    std::wstring url = std::wstring(L"https://") + MMQ_OSS_DATA_HOST + MMQ_OSS_DATA_PATH; I(L"url: " + url);
    g_dlRoot = outdir + L"\\install"; QMkDirs(g_dlRoot); g_dlDone = g_dlCancel = g_dlOk = 0; g_dlGot = g_dlTotal = 0;
    std::string sh, want; std::wstring e2; if (OssHttpGet(url + L".sha256", nullptr, &sh, e2) && OssParseSha(sh, want)) I(L"published sha256: " + Utf8(want)); else I(L"could not read the .sha256: " + e2);
    DWORD t0 = GetTickCount(); std::wstring err; bool ok = OssDoDownload(err); DWORD ms = GetTickCount() - t0;
    C(ok, L"download, SHA-256 check, unpack and install of the map-data pack worked" + (ok ? std::wstring() : L": " + err)); I(L"took " + std::to_wstring(ms / 1000) + L" s");
    long long bytes = 0; int files = 0, inis = 0, layers = 0, types = 0, pois = 0, tiles = 0;
    std::vector<std::wstring> stack = {g_dlRoot + L"\\maps"}; while (!stack.empty()) { std::wstring d = stack.back(); stack.pop_back(); WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) continue;
        do { std::wstring n = fd.cFileName; if (n == L"." || n == L"..") continue; if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { stack.push_back(d + L"\\" + n); continue; }
            files++; bytes += ((long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; auto ends = [&](const wchar_t* s) { size_t l = wcslen(s); return n.size() >= l && n.compare(n.size() - l, l, s) == 0; };
            if (ends(L".ini")) inis++; else if (ends(L".layers.txt")) layers++; else if (ends(L".loottypes.txt")) types++; else if (ends(L".poi.txt")) pois++; else if (ends(L".png")) tiles++; } while (FindNextFileW(h, &fd)); FindClose(h); }
    I(L"installed maps\\: " + std::to_wstring(files) + L" files, " + std::to_wstring(bytes >> 20) + L" MB; " + std::to_wstring(inis) + L" maps (.ini), " + std::to_wstring(layers) + L" layers, " + std::to_wstring(types) + L" loottypes, " + std::to_wstring(pois) + L" poi, " + std::to_wstring(tiles) + L" tiles");
    C(inis >= 12 && layers >= 12 && pois >= 12, L"all 12 maps installed with loot and poi files");
    C(GetFileAttributesW((g_dlRoot + L"\\MAPDATA_LICENSE.txt").c_str()) != INVALID_FILE_ATTRIBUTES, L"MAPDATA_LICENSE.txt installed");
    C(GetFileAttributesW((g_dlRoot + L"\\data\\quests").c_str()) != INVALID_FILE_ATTRIBUTES, L"stock quest lists installed (data\\quests)");
    C(GetFileAttributesW((g_dlRoot + L"\\mapdata_download.zip").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW((g_dlRoot + L"\\_mapdata_tmp").c_str()) == INVALID_FILE_ATTRIBUTES, L"temporary download files cleaned up");
    if (f) { fwprintf(f, L"\n%d checks, %d failed\n", checks, fails); fclose(f); } return fails; }

// ---- --lootapi-selftest <outdir> [saved-answer-folder] [live|real]: converter, price handling, cache, reload and fallback, offline with saved answers.
// A saved-answer folder holds maps.json, maps_en.json, items.json, items_en.json as json.tarkov.dev serves them. "live" downloads from tarkov.dev as well (into <outdir>\tarkovdev);
// "real" does the same into this folder's own data\tarkovdev (exactly what the menu does) and keeps the files there.
static const char* LA_MINI_MAPS = R"J({"data":{"maps":{"m1":{"id":"m1","normalizedName":"customs","lootContainers":[
  {"lootContainer":"c1","position":{"x":116.312,"y":1.444,"z":27.956}},{"lootContainer":"c2","position":{"x":-10,"y":0.5,"z":20}},{"lootContainer":"c3","position":{"x":1,"y":2,"z":3}},{"lootContainer":"zz","position":{"x":5,"y":5,"z":5}}],
  "lootLoose":[{"items":["k1"],"position":{"x":10,"y":1,"z":10}},{"items":["k1","k2","water"],"position":{"x":20,"y":1,"z":20}},{"items":["ring","water","water"],"position":{"x":30,"y":7.5,"z":30}},
  {"items":["gpu"],"position":{"x":40,"y":1,"z":40}},{"items":[],"position":{"x":50,"y":1,"z":50}},{"items":["mystery"],"position":{"x":60,"y":1,"z":60}}]},
  "m2":{"id":"m2","normalizedName":"night-factory","lootContainers":[],"lootLoose":[]}},
 "lootContainers":{"c1":{"id":"c1","name":"c1 Name","normalizedName":"wooden-ammo-box"},"c2":{"id":"c2","name":"c2 Name","normalizedName":"weapon-box"},"c3":{"id":"c3","name":"c3 Name","normalizedName":"fancy-new-thing"}}}})J";
static const char* LA_MINI_MAPSEN = R"J({"data":{"c1 Name":"Wooden ammo box","c3 Name":"Fancy thing"}})J";
// the items answer carries market prices in the real data; decoy price values are included here to prove they are dropped
static const char* LA_MINI_ITEMS = R"J({"data":{"items":{
 "k1":{"id":"k1","name":"k1 Name","types":["keys"],"handbookCategories":["hm","hk"],"avg24hPrice":987654,"basePrice":111222,"sellToTrader":[{"vendor":"x","priceRUB":555555}],"buyFromTrader":[{"priceRUB":444444}]},
 "k2":{"id":"k2","types":["keys"],"handbookCategories":["hk","hm"],"lastLowPrice":333333},
 "water":{"id":"water","types":["provisions"],"handbookCategories":["hd","hp"],"avg24hPrice":222333},
 "ring":{"id":"ring","types":["barter"],"handbookCategories":["hv","hb"],"avg24hPrice":876543},
 "gpu":{"id":"gpu","types":["barter"],"handbookCategories":["he","hb"],"high24hPrice":765432},
 "mystery":{"id":"mystery","types":[],"handbookCategories":[]}},
 "itemCategories":{"x":{"id":"x"}},"fleaMarket":{"sellOfferFeeRate":0.03,"enabled":true},
 "handbookCategories":{"hk":{"id":"hk","normalizedName":"keys","parent":null},"hm":{"id":"hm","normalizedName":"mechanical-keys","parent":"hk"},"hp":{"id":"hp","normalizedName":"provisions","parent":null},
  "hd":{"id":"hd","normalizedName":"drinks","parent":"hp"},"hb":{"id":"hb","normalizedName":"barter-items","parent":null},"hv":{"id":"hv","normalizedName":"valuables","parent":"hb"},"he":{"id":"he","normalizedName":"electronics","parent":"hb"}}}})J";
static const char* LA_MINI_ITEMSEN = R"J({"data":{"k1 Name":"Dorm room 314 marked key","k2 Name":"Machinery key","water Name":"Water"}})J";
static int LootApiSelfTest(const std::wstring& outdir, const std::wstring& fixture, bool live, bool real) {
    CreateDirectoryW(outdir.c_str(), nullptr); FILE* f = _wfopen((outdir + L"\\lootapi_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); };
    auto I = [&](const std::wstring& s) { if (f) fwprintf(f, L"INFO  %ls\n", s.c_str()); };
    if (!real) g_lootApiDirOverride = outdir + L"\\tarkovdev"; g_laAutoYes = true; std::wstring err; const std::string mode = "regular";
    C(QHostOk(L"json.tarkov.dev") && QHostOk(L"api.tarkov.dev") && !QHostOk(L"example.com") && !QHostOk(L"tarkov.dev.evil.com"), L"only tarkov.dev hosts are contacted (host allow-list)");
    C(LaModeOf(L"regular") == "regular" && LaModeOf(L"pve") == "pve" && LaModeOf(L"pvp-season") == "pvp-season" && LaModeOf(L"../x") == "regular" && LaModeOf(L"") == "regular", L"the game mode is one of regular / pve / pvp-season, anything else is regular");
    LaRaw mini{LA_MINI_MAPS, LA_MINI_MAPSEN, LA_MINI_ITEMS, LA_MINI_ITEMSEN}; LaResult r;
    { bool ok = LaConvert(mini, {L"customs", L"factory"}, L"2026-12-15", mode, r, err); C(ok, L"saved mini answer converts " + (ok ? std::wstring() : err)); }
    const LaMap* cu = nullptr; for (auto& m : r.maps) if (m.key == L"customs") cu = &m;
    C(cu && r.maps.size() == 1, L"only the wanted, installed maps are converted (night-factory ignored)");
    C(r.missing.size() == 1 && r.missing[0] == L"factory", L"a wanted map missing from the answer is reported (it keeps the pack loot)");
    if (cu) {
        C(cu->cont == 3 && cu->keys == 2 && cu->loose == 3 && cu->valuable == 1, L"counts: 3 containers (unknown type id skipped), 2 key, 3 loose, 1 valuable rows (empty spawn skipped): " + std::to_wstring(cu->cont) + L"/" + std::to_wstring(cu->keys) + L"/" + std::to_wstring(cu->loose) + L"/" + std::to_wstring(cu->valuable));
        C(cu->layers.find("ammo 116.31 27.96 1.44 Wooden ammo box\tWooden ammo box\\n\\nLoot container (tarkov.dev JSON)\n") != std::string::npos, L"container row: layer from the container type, x z y rounded, English name");
        C(cu->layers.find("weaponbox -10.00 20.00 0.50 Weapon Box\t") != std::string::npos, L"an untranslated container name falls back to its normalized name");
        C(cu->layers.find("other 1.00 3.00 2.00 Fancy thing\t") != std::string::npos, L"an unknown container type goes to Other");
        C(cu->layers.find("key 10.00 10.00 1.00 Dorm room 314 marked\tDorm room 314 marked key\\n\\nLoose key spawn (tarkov.dev JSON)\n") != std::string::npos, L"single key spawn: the key's name (short label, full name on the card)");
        C(cu->layers.find("key 20.00 20.00 1.00 Key spawn\t") != std::string::npos && cu->layers.find("loose 20.00 20.00 1.00 Loose loot\t") != std::string::npos, L"mixed spawn: a Key spawn row plus a Loose loot row at the same spot");
        C(cu->layers.find("valuable 30.00 30.00 7.50 Valuable loot\t") != std::string::npos, L"a spawn that can hold a valuable is a Valuable loot row (no prices used)");
        C(cu->types.find("key 10.00 10.00 1.00 keys\n") != std::string::npos && cu->types.find("loose 20.00 20.00 1.00 provisions\n") != std::string::npos && cu->types.find("valuable 30.00 30.00 7.50 provisions\n") != std::string::npos
          && cu->types.find("loose 40.00 40.00 1.00 tech\n") != std::string::npos && cu->types.find("loose 60.00 60.00 1.00 other\n") != std::string::npos, L"loose-loot types: keys / dominant type (provisions, tech, other)");
        C(cu->layers.find("source: tarkov.dev JSON API") != std::string::npos && cu->layers.find("json.tarkov.dev/regular/maps") != std::string::npos && cu->layers.find("CC BY-NC-SA 4.0") != std::string::npos && cu->layers.find("no prices") != std::string::npos, L"header names tarkov.dev's JSON API, the SPT licence and 'no prices'");
        std::string all = cu->layers + cu->types, low; for (char c : all) low += (char)tolower((unsigned char)c);
        const char* bad[] = {"987654", "111222", "555555", "444444", "333333", "222333", "876543", "765432", "rouble", "flea", "pricerub", "avg24h", "%", "water", "ring"};
        bool clean = true; std::string hit; for (const char* b : bad) if (low.find(b) != std::string::npos) { clean = false; hit = b; }
        C(clean, L"although the items answer carried price values, no price, flea value, percentage or item list is in the output" + (clean ? std::wstring() : L" (found " + Utf8(hit) + L")")); }
    { LaResult x; std::wstring e; LaRaw b = mini; bool ok;
      b.maps = R"({"errors":["boom"]})"; ok = LaConvert(b, {L"customs"}, L"d", mode, x, e); C(!ok && e.find(L"no map list") != std::wstring::npos, L"an answer without a map list fails clearly: " + e);
      b = mini; b.maps = "<html>busy</html>"; ok = LaConvert(b, {L"customs"}, L"d", mode, x, e); C(!ok && e.find(L"could not be read") != std::wstring::npos, L"a non-JSON map answer fails: " + e);
      b = mini; b.items = "{\"data\":{\"items\":{}}}"; ok = LaConvert(b, {L"customs"}, L"d", mode, x, e); C(!ok && e.find(L"no items") != std::wstring::npos, L"an empty items answer fails: " + e);
      b = mini; b.items = "{\"data\":{\"items\":{\"a\":{\"id\":"; ok = LaConvert(b, {L"customs"}, L"d", mode, x, e); C(!ok && e.find(L"items answer") != std::wstring::npos, L"a cut-off items answer fails: " + e);
      b = mini; b.maps = b.maps.substr(0, b.maps.find("\"lootContainers\":{\"c1\"")) + "\"lootContainers\":{\"c1\":{\"id\":\"c1\",\"name\":\"c1 Name\",\"normalizedName\":\"wooden-ammo-box\",\"avg24hPrice\":5}}}}"; ok = LaConvert(b, {L"customs"}, L"d", mode, x, e);
      C(!ok && e.find(L"price") != std::wstring::npos, L"a price field in the map answer discards it: " + e); }
    MapDef* m = nullptr; for (auto& mm : g_maps) if (mm.key == L"customs") m = &mm; if (!m && !g_maps.empty()) m = &g_maps[0];
    if (m && cu && !real) {
        std::string packBefore, packAfter; ReadAll(g_dir + L"\\maps\\" + m->key + L".layers.txt", packBefore); size_t packN = m->pts.size();
        LaResult rr = r; rr.maps[0].key = m->key; rr.missing.clear();
        C(!LootApiHas(m->key) && LootLayersFile(g_dir + L"\\maps", m->key) == g_dir + L"\\maps\\" + m->key + L".layers.txt", L"without a tarkov.dev copy the pack file is read");
        { bool ok = LaApply(rr, err); C(ok, L"saving the converted loot works " + (ok ? std::wstring() : err)); }
        C(LootApiHas(m->key) && LootLayersFile(g_dir + L"\\maps", m->key) == LootApiDir() + L"\\" + m->key + L".layers.txt", L"after an update the tarkov.dev copy is read");
        C(m->pts.size() == 9, L"map reloaded with the 9 converted spots (was " + std::to_wstring(packN) + L"), now " + std::to_wstring(m->pts.size()));
        int tk = 0; for (auto& p : m->pts) if (p.layer == L_KEY && p.type == LT_KEYS) tk++; C(tk == 2, L"type tags applied to the reloaded spots (2 keys)");
        std::string meta; C(ReadAll(LootApiDir() + L"\\source.txt", meta) && meta.find("https://json.tarkov.dev/regular/maps") != std::string::npos && meta.find("api.tarkov.dev") == std::string::npos && meta.find("no prices") != std::string::npos, L"data\\tarkovdev\\source.txt names json.tarkov.dev and says no prices");
        C(LootApiSourceText(m->key).rfind(L"tarkov.dev JSON", 0) == 0, L"menu status reads: " + LootApiSourceText(m->key));
        std::string cur1; ReadAll(LootApiDir() + L"\\" + m->key + L".layers.txt", cur1); { bool ok = LaApply(rr, err); C(ok, L"a second update works " + (ok ? std::wstring() : err)); }
        std::string prev; C(ReadAll(LootApiDir() + L"\\previous\\" + m->key + L".layers.txt", prev) && prev == cur1, L"the replaced copy is kept in data\\tarkovdev\\previous");
        LaRaw bad = mini; bad.maps = "<html>busy</html>"; g_laFixture = &bad; g_laWant = {m->key};
        std::string before; ReadAll(LootApiDir() + L"\\" + m->key + L".layers.txt", before);
        { bool ok = LaWorker(err); C(!ok && !err.empty(), L"a failed download reports a clear error: " + err); }
        std::string after; ReadAll(LootApiDir() + L"\\" + m->key + L".layers.txt", after); C(before == after && m->pts.size() == 9, L"a failed download changes nothing");
        g_laFixture = &mini; g_laWant = {L"customs"}; C(LaWorker(err) && g_laRes && g_laRes->maps.size() == 1, L"the worker converts saved answers without the network"); delete g_laRes; g_laRes = nullptr; g_laFixture = nullptr;
        LootApiUsePack();
        C(!LootApiHas(m->key) && m->pts.size() == packN, L"Use map-data pack loot again: pack loot back (" + std::to_wstring(m->pts.size()) + L" spots)");
        ReadAll(g_dir + L"\\maps\\" + m->key + L".layers.txt", packAfter); C(packBefore == packAfter, L"the map-data pack file maps\\" + m->key + L".layers.txt is never modified");
    } else if (!real) I(L"no installed map: cache/reload checks skipped");
    auto fullRun = [&](const LaRaw& raw, const wchar_t* label, bool keep) {
        std::vector<std::wstring> want; for (auto& mm : g_maps) want.push_back(mm.key);
        LaResult fr; std::wstring e; DWORD t0 = GetTickCount(); bool ok = LaConvert(raw, want, LaToday(), mode, fr, e); I(std::wstring(label) + L": parsed and converted in " + std::to_wstring(GetTickCount() - t0) + L" ms");
        C(ok, std::wstring(label) + L": converts " + (ok ? L"" : e)); if (!ok) return;
        C(fr.missing.empty(), std::wstring(label) + L": every installed map is in the answer" + (fr.missing.empty() ? L"" : L" (missing " + fr.missing[0] + L")"));
        FILE* cf = _wfopen((outdir + L"\\lootapi_counts_" + label + L".txt").c_str(), L"w, ccs=UTF-8");
        if (cf) fwprintf(cf, L"map\tAPI containers\tpack containers\tAPI loose\tAPI valuable\tAPI key\tpack loose\tpack valuable\tpack key\n");
        int tc = 0, tl = 0, pcT = 0, plT = 0; std::string packTotals;
        for (auto& lm : fr.maps) { int pc = 0, pl = 0, pv = 0, pk = 0; std::string s;
            if (ReadAll(g_dir + L"\\maps\\" + lm.key + L".layers.txt", s)) for (size_t p = 0; p < s.size();) { size_t q = s.find('\n', p); if (q == std::string::npos) q = s.size(); std::string ln = s.substr(p, q - p); p = q + 1;
                if (ln.empty() || ln[0] == '#') continue; std::string ly = ln.substr(0, ln.find(' ')); if (ly == "loose") pl++; else if (ly == "valuable") pv++; else if (ly == "key") pk++; else pc++; }
            if (cf) fwprintf(cf, L"%ls\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n", lm.key.c_str(), lm.cont, pc, lm.loose, lm.valuable, lm.keys, pl, pv, pk);
            tc += lm.cont; tl += lm.loose + lm.valuable + lm.keys; pcT += pc; plT += pl + pv + pk; }
        if (cf) { fwprintf(cf, L"TOTAL\t%d\t%d\t%d (loose+valuable+key rows)\t\t\t%d\n", tc, pcT, tl, plT); fclose(cf); }
        I(std::wstring(label) + L": " + std::to_wstring(tc) + L" containers (pack " + std::to_wstring(pcT) + L"), " + std::to_wstring(tl) + L" loose-loot rows (pack " + std::to_wstring(plT) + L")");
        C(tc > 1000 && tl > 1000, std::wstring(label) + L": plausible totals (" + std::to_wstring(tc) + L" containers, " + std::to_wstring(tl) + L" loose-loot rows)");
        LaResult keepR = fr; { bool ok2 = LaApply(keepR, e); C(ok2, std::wstring(label) + L": saved for all maps " + (ok2 ? std::wstring() : e)); }
        { bool ok3 = LaApply(keepR, e); C(ok3 && GetFileAttributesW((LootApiDir() + L"\\previous\\" + fr.maps[0].key + L".layers.txt").c_str()) != INVALID_FILE_ATTRIBUTES, std::wstring(label) + L": a second update moved the replaced copy to data\\tarkovdev\\previous"); }
        I(std::wstring(label) + L": files in " + LootApiDir());
        int flMaps = 0, flPts = 0; bool flSame = true; for (auto& mm : g_maps) { if (mm.floors.empty() || mm.ownLoot) continue; flMaps++; for (auto& p : mm.pts) { if (p.fl >= 0) flPts++; if (mm.ptsY && p.fl != FloorAt(mm, p.x, p.y, p.z)) flSame = false; } }
        C(flMaps == 0 || (flPts > 0 && flSame), std::wstring(label) + L": floors follow from y like the pack (" + std::to_wstring(flPts) + L" spots on a floor in " + std::to_wstring(flMaps) + L" maps with floors)");
        bool same = true; for (auto& lm : fr.maps) { MapDef* pm = FindMap(lm.key); if (!pm) continue; size_t want2 = (size_t)(lm.cont + lm.loose + lm.valuable + lm.keys); if (!pm->ownLoot && pm->pts.size() != want2) { same = false; I(lm.key + L": " + std::to_wstring(pm->pts.size()) + L" spots after reload, expected " + std::to_wstring(want2)); } }
        C(same, std::wstring(label) + L": every map reloaded with exactly the converted spots");
        { bool noPrice = true; std::string hit; std::wstring d = LootApiDir(); WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((d + L"\\*.txt").c_str(), &fd);
          if (h != INVALID_HANDLE_VALUE) { do { std::string s; ReadAll(d + L"\\" + fd.cFileName, s); std::string low; for (char c : s) low += (char)tolower((unsigned char)c);
              for (const char* b : {"avg24h", "lastlowprice", "baseprice", "flea", "rouble", "pricerub", "sellfor", "buyfor"}) if (low.find(b) != std::string::npos) { noPrice = false; hit = b; } } while (FindNextFileW(h, &fd)); FindClose(h); }
          C(noPrice, std::wstring(label) + L": no price field name anywhere in data\\tarkovdev" + (noPrice ? std::wstring() : L" (" + Utf8(hit) + L")")); }
        if (!keep) LootApiUsePack(); };
    if (!fixture.empty()) { LaRaw raw; bool okr = ReadAll(fixture + L"\\maps.json", raw.maps) && ReadAll(fixture + L"\\maps_en.json", raw.mapsEn) && ReadAll(fixture + L"\\items.json", raw.items) && ReadAll(fixture + L"\\items_en.json", raw.itemsEn);
        if (okr) { I(L"saved answers: " + fixture + L" (maps " + std::to_wstring(raw.maps.size()) + L", items " + std::to_wstring(raw.items.size()) + L" bytes)"); fullRun(raw, L"saved", false); } else C(false, L"could not read the saved answers in " + fixture); }
    if (live) { LaRaw raw; std::wstring e; g_dlGot = 0; DWORD t0 = GetTickCount(); bool ok = LaFetch(raw, mode, e); LONGLONG got = g_dlGot;
        if (ok) { I(L"live: json.tarkov.dev answered: maps " + std::to_wstring(raw.maps.size()) + L" + names " + std::to_wstring(raw.mapsEn.size()) + L" + items " + std::to_wstring(raw.items.size()) + L" + item names " + std::to_wstring(raw.itemsEn.size()) + L" bytes (" + std::to_wstring(got >> 20) + L" MB after unpacking) in " + std::to_wstring(GetTickCount() - t0) + L" ms");
            fullRun(raw, L"live", real); }
        else { I(L"live: " + e); C(false, L"live: download failed: " + e); } }
    g_lootApiDirOverride.clear(); g_laAutoYes = false;
    if (f) { fwprintf(f, L"\n%d checks, %d failed\n", checks, fails); fclose(f); }
    return fails; }
