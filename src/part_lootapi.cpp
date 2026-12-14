// ================================================================ v0.7.7: Update loot from tarkov.dev (api.tarkov.dev GraphQL; manual only; never prices)
// The public tarkov.dev API is the primary loot source when you click "Update loot from tarkov.dev". The map-data pack
// (maps\<map>.layers.txt + .loottypes.txt) is the fallback and is never modified; Load from file / Import map data from zip stays as the second fallback.
// Kept per map in data\tarkovdev\<map>.layers.txt and <map>.loottypes.txt, in exactly the pack's basic format:
//   location (x z y; the floor follows from y like the pack), a simple name, the category (layer) and, for loose-loot spots, one type.
// No per-item lists, no spawn chances and no prices: the query asks for none, and an answer that contains a price field is discarded.
static const char* LA_QUERY = "{ maps(lang: en) { normalizedName name lootContainers { lootContainer { normalizedName name } position { x y z } } "
    "lootLoose { items { id } position { x y z } } } handbookCategories(lang: en) { id normalizedName parent { id } } "
    "items(lang: en) { id types handbookCategories { id } } keyItems: items(lang: en, type: keys) { id name } }";
static std::string LaBody() { return std::string("{\"query\":\"") + LA_QUERY + "\"}"; }
static const std::string* g_laFixture = nullptr;   // selftests: answer to use instead of the network
static std::vector<std::wstring> g_laWant;         // map keys installed when the download started
struct LaMap { std::wstring key; std::string layers, types; int cont = 0, loose = 0, valuable = 0, keys = 0; int perType[LT_COUNT] = {0}; };
struct LaResult { std::vector<LaMap> maps; std::vector<std::wstring> missing; std::string raw; };
static LaResult* g_laRes = nullptr;
static std::wstring LaToday() { SYSTEMTIME t; GetLocalTime(&t); wchar_t b[32]; swprintf(b, 32, L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); return b; }
static bool LaPriceKey(const std::string& k) {
    std::string l; for (char c : k) l += (char)tolower((unsigned char)c);
    return l.find("price") != std::string::npos || l == "sellfor" || l == "buyfor" || l == "fleamarket" || l == "fleamarketfee" || l.find("flea") == 0 || l == "traderprices" || l == "changelast48h" || l == "changelast48hpercent"; }
static bool LaHasPrice(const JV& v, std::string& which, int depth = 0) {
    if (depth > 40) return false;
    if (v.t == JV::OBJ) { for (auto& p : v.o) { if (LaPriceKey(p.first)) { which = p.first; return true; } if (LaHasPrice(p.second, which, depth + 1)) return true; } }
    else if (v.t == JV::ARR) { for (auto& e : v.a) if (LaHasPrice(e, which, depth + 1)) return true; }
    return false; }
static std::wstring LaErrText(const std::string& raw) {   // the first message of a GraphQL "errors" answer, or ""
    JParser jp; JV r; if (raw.empty() || !jp.parse(raw, r) || r.t != JV::OBJ) return L"";
    const JV* e = r.get("errors"); if (!e || e->t != JV::ARR || e->a.empty()) return L"";
    const JV& f = e->a[0]; if (f.t == JV::STR) return QW(f.s); if (f.t == JV::OBJ) { std::wstring m = JS(f, "message"); if (!m.empty()) return m; } return L"error without a message"; }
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
// Converts one tarkov.dev answer into the pack's basic format for the wanted map keys. err is set (and false returned) when nothing usable came back.
static bool LaConvert(const std::string& raw, const std::vector<std::wstring>& want, const std::wstring& date, LaResult& out, std::wstring& err) {
    out = LaResult(); JParser jp; JV root;
    if (raw.find_first_not_of(" \t\r\n") == std::string::npos) { err = L"tarkov.dev sent an empty answer"; return false; }
    if (!jp.parse(raw, root) || root.t != JV::OBJ) { err = L"tarkov.dev's answer could not be read (" + Utf8(jp.err.empty() ? std::string("not JSON") : jp.err) + L")"; return false; }
    std::string pk; if (LaHasPrice(root, pk)) { err = L"tarkov.dev's answer contained a price field (" + Utf8(pk) + L"), so it was discarded. Mini Map Quest never stores prices."; return false; }
    const JV* data = root.get("data"); const JV* maps = data && data->t == JV::OBJ ? LaArr(data, "maps") : nullptr;
    if (!maps) { std::wstring m = LaErrText(raw); err = m.empty() ? L"tarkov.dev's answer had no map list" : L"tarkov.dev reported: " + m; return false; }
    std::map<std::string, std::pair<std::string, std::string>> hc;   // id -> (normalizedName, parent id)
    if (const JV* h = LaArr(data, "handbookCategories")) for (auto& c : h->a) if (c.t == JV::OBJ) { std::string par; if (const JV* p = c.get("parent")) if (p->t == JV::OBJ) par = LaS(*p, "id"); hc[LaS(c, "id")] = {LaS(c, "normalizedName"), par}; }
    auto chain = [&](std::string id) { std::vector<std::string> v; while (!id.empty() && v.size() < 16) { auto it = hc.find(id); if (it == hc.end()) break; v.push_back(it->second.first); id = it->second.second; } return v; };
    std::map<std::string, int> ity;   // item id -> LT_*
    if (const JV* its = LaArr(data, "items")) for (auto& it : its->a) if (it.t == JV::OBJ) {
        std::vector<std::string> best; if (const JV* hs = LaArr(&it, "handbookCategories")) for (auto& c : hs->a) if (c.t == JV::OBJ) { auto ch = chain(LaS(c, "id")); if (ch.size() > best.size()) best = ch; }
        bool tk = false; if (const JV* ts = LaArr(&it, "types")) for (auto& t : ts->a) if (t.t == JV::STR && t.s == "keys") tk = true;
        int t = LT_OTHER;
        if (!best.empty()) { const std::string &leaf = best.front(), &rt = best.back();
            if (rt == "provisions") t = LT_PROV; else if (rt == "medication") t = LT_MED; else if (rt == "keys") t = LT_KEYS; else if (rt == "ammo") t = LT_AMMO;
            else if (rt == "weapon-parts-mods" || rt == "weapons") t = LT_WPARTS; else if (rt == "money" || leaf == "valuables") t = LT_VAL;
            else if (leaf == "electronics" || leaf == "energy-elements") t = LT_TECH; else if (rt == "barter-items") t = LT_BARTER; else if (rt == "info-items") t = LT_VAL;
            else if (tk) t = LT_KEYS; }
        else if (tk) t = LT_KEYS;
        ity[LaS(it, "id")] = t; }
    std::map<std::string, std::string> kname; if (const JV* ks = LaArr(data, "keyItems")) for (auto& k : ks->a) if (k.t == JV::OBJ) kname[LaS(k, "id")] = LaClean(LaS(k, "name"));
    static const int PRIO[LT_COUNT] = {LT_KEYS, LT_VAL, LT_MED, LT_TECH, LT_PROV, LT_AMMO, LT_WPARTS, LT_BARTER, LT_OTHER};
    auto dominant = [&](const std::vector<int>& ts) { int c[LT_COUNT] = {0}, top = 0; for (int t : ts) top = std::max(top, ++c[t]); for (int t : PRIO) if (c[t] == top && top > 0) return t; return (int)LT_OTHER; };
    std::string src = "source: tarkov.dev API (api.tarkov.dev GraphQL, " + QU8(date) + "); loose-loot spots originate from Single Player Tarkov (CC BY-NC-SA 4.0), see MAPDATA_LICENSE.txt. "
                      "Simplified to location, category, a simple name and a loose-loot type (no item lists, no chances, no prices).";
    for (const std::wstring& key : want) {
        const JV* m = nullptr; for (auto& e : maps->a) if (e.t == JV::OBJ && Utf8(LaS(e, "normalizedName")) == key) { m = &e; break; }
        if (!m) { out.missing.push_back(key); continue; }
        struct Row { std::string layer; double x, z, y; std::string label, card; int type; };
        std::vector<Row> rows; LaMap lm; lm.key = key;
        if (const JV* lcs = LaArr(m, "lootContainers")) for (auto& c : lcs->a) { if (c.t != JV::OBJ) continue; const JV* t = c.get("lootContainer"); double x, y, z;
            if (!t || t->t != JV::OBJ || !LaPos(c, x, y, z)) continue;
            std::string norm = LaS(*t, "normalizedName"), nm = LaClean(LaS(*t, "name")); if (nm.empty() || (nm.size() > 5 && nm.compare(nm.size() - 5, 5, " Name") == 0)) nm = LaTitle(norm); if (nm.empty()) nm = "Container";
            rows.push_back({LaLayerFor(norm), x, z, y, nm, nm + "\\n\\nLoot container (tarkov.dev API)", -1}); lm.cont++; }
        if (const JV* ll = LaArr(m, "lootLoose")) for (auto& l : ll->a) { if (l.t != JV::OBJ) continue; double x, y, z; if (!LaPos(l, x, y, z)) continue;
            std::vector<std::string> keyIds; std::vector<int> rest; bool val = false;
            if (const JV* its = LaArr(&l, "items")) for (auto& i : its->a) { std::string id = i.t == JV::OBJ ? LaS(i, "id") : (i.t == JV::STR ? i.s : std::string()); if (id.empty()) continue;
                auto f = ity.find(id); int t = f == ity.end() ? (kname.count(id) ? (int)LT_KEYS : (int)LT_OTHER) : f->second;
                if (t == LT_KEYS) { if (std::find(keyIds.begin(), keyIds.end(), id) == keyIds.end()) keyIds.push_back(id); } else { rest.push_back(t); if (t == LT_VAL) val = true; } }
            if (!keyIds.empty()) { std::string label = "Key spawn", card = "Key spawn\\n\\nKey spawn (tarkov.dev API)";
                if (keyIds.size() == 1) { auto k = kname.find(keyIds[0]); std::string nm = k != kname.end() && !k->second.empty() ? k->second : std::string("Key");
                    std::string sh = nm; if (sh.size() > 4) { std::string tail = sh.substr(sh.size() - 4); for (char& c : tail) c = (char)tolower((unsigned char)c); if (tail == " key") sh.resize(sh.size() - 4); }
                    label = sh; card = nm + "\\n\\nLoose key spawn (tarkov.dev API)"; }
                rows.push_back({"key", x, z, y, label, card, LT_KEYS}); lm.keys++; lm.perType[LT_KEYS]++; }
            if (!rest.empty()) { int t = dominant(rest);
                if (val) { rows.push_back({"valuable", x, z, y, "Valuable loot", "Valuable loot\\n\\nValuable spawn (tarkov.dev API)", t}); lm.valuable++; }
                else { rows.push_back({"loose", x, z, y, "Loose loot", "Loose loot\\n\\nLoose-loot spawn (tarkov.dev API)", t}); lm.loose++; }
                lm.perType[t]++; } }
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
        return L"tarkov.dev API" + (t.empty() ? std::wstring() : L", " + t); }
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
    std::string meta = "Mini Map Quest loot data from the tarkov.dev API (https://api.tarkov.dev/graphql)\r\nfetched: " + QU8(QNow()) + "\r\n"
        "kept: location, category, a simple name and one loose-loot type per spot. No item lists, no chances, no prices.\r\n"
        "loose-loot spots originate from Single Player Tarkov (CC BY-NC-SA 4.0); see MAPDATA_LICENSE.txt and THIRD_PARTY_NOTICES.md.\r\n";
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
static bool LaFetch(std::string& resp, std::wstring& err) {
    if (g_laFixture) { resp = *g_laFixture; return true; }
    std::string body = LaBody(); int http = 0; g_qhProgress = &g_dlGot;
    bool ok = QHttps(L"api.tarkov.dev", L"/graphql", L"POST", &body, resp, err, http); g_qhProgress = nullptr;
    if (!ok) { err = L"could not download from api.tarkov.dev: " + (err.empty() ? std::wstring(L"no answer") : err); return false; }
    if (http != 200) { std::wstring m = LaErrText(resp); err = L"api.tarkov.dev answered HTTP " + std::to_wstring(http) + (m.empty() ? std::wstring() : L" (" + m + L")"); return false; }
    return true; }
static bool LaWorker(std::wstring& err) {
    DlSay(L"Downloading loot data from api.tarkov.dev..."); if (g_laUiDelayMs > 0) { for (int i = 0; i < 10; i++) { g_dlGot = (LONGLONG)(i + 1) * 350000; Sleep(g_laUiDelayMs / 10); } }
    if (!g_laUiFixture.empty()) g_laFixture = &g_laUiFixture;
    std::string resp; bool fetched = LaFetch(resp, err); if (!g_laUiFixture.empty()) g_laFixture = nullptr; if (!fetched) return false;
    if (g_dlCancel) { err = L"Cancelled."; return false; }
    DlSay(L"Converting the loot data (locations and types only, no prices)..."); LaResult* r = new LaResult();
    if (!LaConvert(resp, g_laWant, LaToday(), *r, err)) { delete r; return false; }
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
    if (!g_laAutoYes && MessageBoxW(g_hwnd, (L"Download the current loot spots for your " + std::to_wstring(g_maps.size()) + L" maps from the public tarkov.dev API (api.tarkov.dev, a few MB)?\n\n"
        L"Kept: container and loose-loot locations, a simple name, the category, the floor and a loose-loot type. No item lists, no chances, no prices.\n"
        L"Nothing is uploaded (no account; tarkov.dev sees your IP address like any download). Your loot edits, pins and settings stay.\n\nNow using: " + LootApiSourceText(L"") +
        L".\nIf tarkov.dev does not answer, MMQ offers the map-data pack instead.").c_str(), L"Mini Map Quest - update loot from tarkov.dev", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) != IDYES) return;
    g_laWant.clear(); for (auto& m : g_maps) g_laWant.push_back(m.key);
    Log(L"loot data: update from tarkov.dev requested (%d maps)", (int)g_laWant.size());
    g_dlRoot = g_dir; bool ok = OssDownloadData(DLM_LOOTAPI, L""); std::wstring msg = g_dlMsg;
    if (!ok) { Log(L"loot data: tarkov.dev update failed: %ls", msg.c_str()); if (g_dlCancel) { Notice(L"Loot update cancelled; nothing was changed."); if (g_hwnd) Present(); return; } LaFallback(msg); return; }
    std::wstring err; LaResult* r = g_laRes; g_laRes = nullptr;
    if (!r || !LaApply(*r, err)) { Log(L"loot data: could not save the tarkov.dev loot: %ls", err.c_str()); LaFallback(L"The download worked, but saving it failed: " + err); delete r; return; }
    int c = 0, l = 0; for (auto& m : r->maps) { c += m.cont; l += m.loose + m.valuable + m.keys; }
    std::wstring sum = L"Loot updated from tarkov.dev: " + std::to_wstring(r->maps.size()) + L" maps, " + std::to_wstring(c) + L" containers, " + std::to_wstring(l) + L" loose-loot spots.";
    if (!r->missing.empty()) { sum += L"\nNot in tarkov.dev's answer (pack loot kept): "; for (size_t i = 0; i < r->missing.size(); i++) sum += (i ? L", " : L"") + r->missing[i]; }
    Log(L"loot data: %ls", sum.c_str()); delete r; g_tip.on = false; Present(); if (g_mini) PresentMini();
    MessageBoxW(g_hwnd, (sum + L"\n\nSaved in data\\tarkovdev (the map-data pack files are unchanged). Your loot edits were applied on top.\nTray > Use map-data pack loot again switches back.").c_str(), L"Mini Map Quest - loot data from tarkov.dev", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST); }

// ---- --lootapi-selftest <outdir> [fixture.json] [live]: converter, price guard, cache, reload and fallback, all offline with saved answers
static const char* LA_MINI = R"J({"data":{"maps":[
 {"normalizedName":"customs","name":"Customs","lootContainers":[
  {"lootContainer":{"normalizedName":"wooden-ammo-box","name":"Wooden ammo box"},"position":{"x":116.312,"y":1.444,"z":27.956}},
  {"lootContainer":{"normalizedName":"weapon-box","name":"5909d4c186f7746ad34e805a Name"},"position":{"x":-10,"y":0.5,"z":20}},
  {"lootContainer":{"normalizedName":"fancy-new-thing","name":"Fancy thing"},"position":{"x":1,"y":2,"z":3}},
  {"lootContainer":null,"position":{"x":5,"y":5,"z":5}}],
  "lootLoose":[
  {"items":[{"id":"k1"}],"position":{"x":10,"y":1,"z":10}},
  {"items":[{"id":"k1"},{"id":"k2"},{"id":"water"}],"position":{"x":20,"y":1,"z":20}},
  {"items":[{"id":"ring"},{"id":"water"},{"id":"water"}],"position":{"x":30,"y":7.5,"z":30}},
  {"items":[{"id":"gpu"}],"position":{"x":40,"y":1,"z":40}},
  {"items":[],"position":{"x":50,"y":1,"z":50}},
  {"items":[{"id":"mystery"}],"position":{"x":60,"y":1,"z":60}}]},
 {"normalizedName":"night-factory","name":"Night Factory","lootContainers":[],"lootLoose":[]}],
 "handbookCategories":[{"id":"hk","normalizedName":"keys","parent":null},{"id":"hm","normalizedName":"mechanical-keys","parent":{"id":"hk"}},
  {"id":"hp","normalizedName":"provisions","parent":null},{"id":"hd","normalizedName":"drinks","parent":{"id":"hp"}},
  {"id":"hb","normalizedName":"barter-items","parent":null},{"id":"hv","normalizedName":"valuables","parent":{"id":"hb"}},{"id":"he","normalizedName":"electronics","parent":{"id":"hb"}}],
 "items":[{"id":"k1","types":["keys"],"handbookCategories":[{"id":"hm"},{"id":"hk"}]},{"id":"k2","types":["keys"],"handbookCategories":[{"id":"hk"},{"id":"hm"}]},
  {"id":"water","types":["provisions"],"handbookCategories":[{"id":"hd"},{"id":"hp"}]},{"id":"ring","types":["barter"],"handbookCategories":[{"id":"hv"},{"id":"hb"}]},
  {"id":"gpu","types":["barter"],"handbookCategories":[{"id":"he"},{"id":"hb"}]},{"id":"mystery","types":[],"handbookCategories":[]}],
 "keyItems":[{"id":"k1","name":"Dorm room 314 marked key"},{"id":"k2","name":"Machinery key"}]}})J";
static int LootApiSelfTest(const std::wstring& outdir, const std::wstring& fixture, bool live) {
    CreateDirectoryW(outdir.c_str(), nullptr); FILE* f = _wfopen((outdir + L"\\lootapi_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); };
    auto I = [&](const std::wstring& s) { if (f) fwprintf(f, L"INFO  %ls\n", s.c_str()); };
    g_lootApiDirOverride = outdir + L"\\tarkovdev"; g_laAutoYes = true; std::wstring err;
    { std::string q = LaBody(), l; for (char c : q) l += (char)tolower((unsigned char)c);
      C(l.find("price") == std::string::npos && l.find("sellfor") == std::string::npos && l.find("buyfor") == std::string::npos && l.find("flea") == std::string::npos && l.find("chance") == std::string::npos, L"the GraphQL query asks for no price, flea or chance field");
      C(q.find("lootContainers") != std::string::npos && q.find("lootLoose") != std::string::npos && q.find("handbookCategories") != std::string::npos, L"the query asks for containers, loose loot and handbook categories");
      C(QHostOk(L"api.tarkov.dev") && !QHostOk(L"example.com"), L"only tarkov.dev hosts are contacted"); }
    std::string mini = LA_MINI; LaResult r;
    { bool ok = LaConvert(mini, {L"customs", L"factory"}, L"2026-12-14", r, err); C(ok, L"saved mini answer converts " + (ok ? std::wstring() : err)); }
    const LaMap* cu = nullptr; for (auto& m : r.maps) if (m.key == L"customs") cu = &m;
    C(cu && r.maps.size() == 1, L"only the wanted, installed maps are converted (night-factory ignored)");
    C(r.missing.size() == 1 && r.missing[0] == L"factory", L"a wanted map missing from the answer is reported (it keeps the pack loot)");
    if (cu) {
        C(cu->cont == 3 && cu->keys == 2 && cu->loose == 3 && cu->valuable == 1, L"counts: 3 containers (null skipped), 2 key, 3 loose, 1 valuable rows (empty spawn skipped): " + std::to_wstring(cu->cont) + L"/" + std::to_wstring(cu->keys) + L"/" + std::to_wstring(cu->loose) + L"/" + std::to_wstring(cu->valuable));
        C(cu->layers.find("ammo 116.31 27.96 1.44 Wooden ammo box\tWooden ammo box\\n\\nLoot container (tarkov.dev API)\n") != std::string::npos, L"container row: layer from the container type, x z y rounded, simple name");
        C(cu->layers.find("weaponbox -10.00 20.00 0.50 Weapon Box\t") != std::string::npos, L"an untranslated container name falls back to its normalized name");
        C(cu->layers.find("other 1.00 3.00 2.00 Fancy thing\t") != std::string::npos, L"an unknown container type goes to Other");
        C(cu->layers.find("key 10.00 10.00 1.00 Dorm room 314 marked\tDorm room 314 marked key\\n\\nLoose key spawn (tarkov.dev API)\n") != std::string::npos, L"single key spawn: the key's name (short label, full name on the card)");
        C(cu->layers.find("key 20.00 20.00 1.00 Key spawn\t") != std::string::npos && cu->layers.find("loose 20.00 20.00 1.00 Loose loot\t") != std::string::npos, L"mixed spawn: a Key spawn row plus a Loose loot row at the same spot");
        C(cu->layers.find("valuable 30.00 30.00 7.50 Valuable loot\t") != std::string::npos, L"a spawn that can hold a valuable is a Valuable loot row (no prices used)");
        C(cu->types.find("key 10.00 10.00 1.00 keys\n") != std::string::npos && cu->types.find("loose 20.00 20.00 1.00 provisions\n") != std::string::npos && cu->types.find("valuable 30.00 30.00 7.50 provisions\n") != std::string::npos
          && cu->types.find("loose 40.00 40.00 1.00 tech\n") != std::string::npos && cu->types.find("loose 60.00 60.00 1.00 other\n") != std::string::npos, L"loose-loot types: keys / dominant type (provisions, tech, other)");
        C(cu->layers.find("source: tarkov.dev") != std::string::npos && cu->layers.find("CC BY-NC-SA 4.0") != std::string::npos && cu->layers.find("no prices") != std::string::npos, L"header names tarkov.dev, the SPT licence and 'no prices'");
        std::string all = cu->layers + cu->types, low; for (char c : all) low += (char)tolower((unsigned char)c);
        C(low.find("rouble") == std::string::npos && low.find("\u20bd") == std::string::npos && low.find("flea") == std::string::npos && low.find("%") == std::string::npos && low.find("water") == std::string::npos && low.find("ring") == std::string::npos, L"output holds no prices, chances or item lists"); }
    { LaResult x; std::wstring e;
      bool ok = LaConvert(R"({"errors":[{"message":"GraphQL server unavailable. Try again later."}],"data":null})", {L"customs"}, L"d", x, e);
      C(!ok && e.find(L"GraphQL server unavailable") != std::wstring::npos, L"an outage answer fails with tarkov.dev's message: " + e);
      std::string pr = mini; pr.replace(pr.find("\"types\":[\"keys\"]"), 16, std::string("\"types\":[\"keys\"],\"avg24h") + "Pri" + "ce\":12345");   // built at run time so no price field name sits in the program
      ok = LaConvert(pr, {L"customs"}, L"d", x, e); C(!ok && e.find(L"price") != std::wstring::npos, L"an answer that contains a price field is discarded: " + e);
      ok = LaConvert("<html>busy</html>", {L"customs"}, L"d", x, e); C(!ok, L"a non-JSON answer fails: " + e);
      C(LaErrText(R"({"errors":["GraphQL server unavailable. Try again later."]})") == L"GraphQL server unavailable. Try again later.", L"string-form errors are read too (the 422 answer seen on 2026-12-14)"); }
    // cache + reload + fallback, on an installed map
    MapDef* m = nullptr; for (auto& mm : g_maps) if (mm.key == L"customs") m = &mm; if (!m && !g_maps.empty()) m = &g_maps[0];
    if (m && cu) {
        std::string packBefore, packAfter; ReadAll(g_dir + L"\\maps\\" + m->key + L".layers.txt", packBefore); size_t packN = m->pts.size();
        LaResult rr = r; rr.maps[0].key = m->key; rr.missing.clear();
        C(!LootApiHas(m->key) && LootLayersFile(g_dir + L"\\maps", m->key) == g_dir + L"\\maps\\" + m->key + L".layers.txt", L"without a tarkov.dev copy the pack file is read");
        { bool ok = LaApply(rr, err); C(ok, L"saving the converted loot works " + (ok ? std::wstring() : err)); }
        C(LootApiHas(m->key) && LootLayersFile(g_dir + L"\\maps", m->key) == LootApiDir() + L"\\" + m->key + L".layers.txt", L"after an update the tarkov.dev copy is read");
        C(m->pts.size() == 9, L"map reloaded with the 9 converted spots (was " + std::to_wstring(packN) + L"), now " + std::to_wstring(m->pts.size()));
        int tk = 0, fl = 0; for (auto& p : m->pts) { if (p.layer == L_KEY && p.type == LT_KEYS) tk++; if (p.fl >= 0) fl++; }
        C(tk == 2, L"type tags applied to the reloaded spots (2 keys)");
        std::string meta; C(ReadAll(LootApiDir() + L"\\source.txt", meta) && meta.find("api.tarkov.dev") != std::string::npos && meta.find("no prices") != std::string::npos, L"data\\tarkovdev\\source.txt says where the loot came from");
        C(LootApiSourceText(m->key).rfind(L"tarkov.dev API", 0) == 0, L"menu status reads: " + LootApiSourceText(m->key));
        g_laFixture = nullptr; std::string outage = R"({"errors":["GraphQL server unavailable. Try again later."]})"; g_laFixture = &outage; g_laWant = {m->key};
        std::string before; ReadAll(LootApiDir() + L"\\" + m->key + L".layers.txt", before);
        { bool ok = LaWorker(err); C(!ok && err.find(L"GraphQL server unavailable") != std::wstring::npos, L"a failed download reports a clear error: " + err); }
        std::string after; ReadAll(LootApiDir() + L"\\" + m->key + L".layers.txt", after); C(before == after && m->pts.size() == 9, L"a failed download changes nothing");
        g_laFixture = &mini; g_laWant = {L"customs"}; C(LaWorker(err) && g_laRes && g_laRes->maps.size() == 1, L"the worker converts a saved answer without the network"); delete g_laRes; g_laRes = nullptr; g_laFixture = nullptr;
        LootApiUsePack();
        C(!LootApiHas(m->key) && m->pts.size() == packN, L"Use map-data pack loot again: pack loot back (" + std::to_wstring(m->pts.size()) + L" spots)");
        C(GetFileAttributesW((LootApiDir() + L"\\previous\\" + m->key + L".layers.txt").c_str()) != INVALID_FILE_ATTRIBUTES, L"the replaced tarkov.dev copy is kept in data\\tarkovdev\\previous");
        ReadAll(g_dir + L"\\maps\\" + m->key + L".layers.txt", packAfter); C(packBefore == packAfter, L"the map-data pack file maps\\" + m->key + L".layers.txt is never modified");
    } else I(L"no installed map: cache/reload checks skipped");
    auto fullRun = [&](const std::string& raw, const wchar_t* label) {
        std::vector<std::wstring> want; for (auto& mm : g_maps) want.push_back(mm.key);
        LaResult fr; std::wstring e; bool ok = LaConvert(raw, want, LaToday(), fr, e); C(ok, std::wstring(label) + L": converts " + (ok ? L"" : e));
        if (!ok) return; C(fr.missing.empty(), std::wstring(label) + L": every installed map is in the answer" + (fr.missing.empty() ? L"" : L" (missing " + fr.missing[0] + L")"));
        FILE* cf = _wfopen((outdir + L"\\lootapi_counts_" + label + L".txt").c_str(), L"w, ccs=UTF-8");
        if (cf) fwprintf(cf, L"map\tAPI containers\tpack containers\tAPI loose\tAPI valuable\tAPI key\tpack loose\tpack valuable\tpack key\n");
        int tc = 0, tl = 0;
        for (auto& lm : fr.maps) { MapDef* pm = FindMap(lm.key); int pc = 0, pl = 0, pv = 0, pk = 0; std::string s;
            if (ReadAll(g_dir + L"\\maps\\" + lm.key + L".layers.txt", s)) for (size_t p = 0; p < s.size();) { size_t q = s.find('\n', p); if (q == std::string::npos) q = s.size(); std::string ln = s.substr(p, q - p); p = q + 1;
                if (ln.empty() || ln[0] == '#') continue; std::string ly = ln.substr(0, ln.find(' ')); if (ly == "loose") pl++; else if (ly == "valuable") pv++; else if (ly == "key") pk++; else pc++; }
            if (cf) fwprintf(cf, L"%ls\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n", lm.key.c_str(), lm.cont, pc, lm.loose, lm.valuable, lm.keys, pl, pv, pk);
            tc += lm.cont; tl += lm.loose + lm.valuable + lm.keys; (void)pm; }
        if (cf) fclose(cf);
        C(tc > 1000 && tl > 1000, std::wstring(label) + L": plausible totals (" + std::to_wstring(tc) + L" containers, " + std::to_wstring(tl) + L" loose-loot rows)");
        LaResult keep = fr; { bool ok2 = LaApply(keep, e); C(ok2, std::wstring(label) + L": saved for all maps " + (ok2 ? std::wstring() : e)); }
        int flMaps = 0, flPts = 0; bool flSame = true; for (auto& mm : g_maps) { if (mm.floors.empty() || mm.ownLoot) continue; flMaps++; for (auto& p : mm.pts) { if (p.fl >= 0) flPts++; if (mm.ptsY && p.fl != FloorAt(mm, p.x, p.y, p.z)) flSame = false; } }
        C(flMaps == 0 || (flPts > 0 && flSame), std::wstring(label) + L": floors follow from y like the pack (" + std::to_wstring(flPts) + L" spots on a floor in " + std::to_wstring(flMaps) + L" maps with floors)");
        bool same = true; for (auto& lm : fr.maps) { MapDef* pm = FindMap(lm.key); if (!pm) continue; size_t want2 = (size_t)(lm.cont + lm.loose + lm.valuable + lm.keys); if (!pm->ownLoot && pm->pts.size() != want2) { same = false; I(lm.key + L": " + std::to_wstring(pm->pts.size()) + L" spots after reload, expected " + std::to_wstring(want2)); } }
        C(same, std::wstring(label) + L": every map reloaded with exactly the converted spots");
        LootApiUsePack(); };
    if (!fixture.empty()) { std::string raw; if (ReadAll(fixture, raw)) { I(L"full saved answer: " + fixture + L" (" + std::to_wstring(raw.size()) + L" bytes)"); fullRun(raw, L"fixture"); } else C(false, L"could not read " + fixture); }
    if (live) { std::string resp; std::wstring e; bool ok = LaFetch(resp, e);
        if (ok) { std::string pk; JParser jp; JV rt; bool parsed = jp.parse(resp, rt); bool priced = parsed && LaHasPrice(rt, pk);
            if (!priced) { std::wstring sv; QWriteAtomic(outdir + L"\\api_response_live.json", resp, sv); }
            I(L"live: api.tarkov.dev answered (" + std::to_wstring(resp.size()) + L" bytes)"); fullRun(resp, L"live"); }
        else { I(L"live: " + e); C(!e.empty(), L"live: the failure has a clear message (the app then offers the map-data pack)"); } }
    g_lootApiDirOverride.clear(); g_laAutoYes = false;
    if (f) { fwprintf(f, L"\n%d checks, %d failed\n", checks, fails); fclose(f); }
    return fails; }
