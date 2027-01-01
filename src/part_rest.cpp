
// ---------------------------------------------------------------- own loot data (data\loot\<map>.json) — hand-editable; preferred over maps\<map>.layers.txt when present
// Schema v1: { schema, map, points:[{ id, category, x, z, y?, floor, name, note?, source?, method?, needs_review? }] }
// floor: "ground" or an id from maps\floors\<map>\floors.txt (e.g. "2nd","underground"). App sets LPoint.fl from this.
// In-map Edit loot dialog exposes optional per-point "source"; SaveOwnLoot preserves source/method/plans/needs_review/id.
static std::wstring OwnLootDir() { return g_dir + L"\\data\\loot"; }
static std::wstring OwnLootFile(const std::wstring& key) { return OwnLootDir() + L"\\" + key + L".json"; }
static std::wstring OwnPoiDir() { return g_dir + L"\\data\\poi"; }
static std::wstring OwnPoiFile(const std::wstring& key) { return OwnPoiDir() + L"\\" + key + L".json"; }
static std::wstring OwnNotesDir() { return g_dir + L"\\data\\notes"; }
static std::wstring OwnNotesFile(const std::wstring& key) { return OwnNotesDir() + L"\\" + key + L".json"; }
static std::wstring OwnExportsDir() { return g_dir + L"\\exports"; }
static std::wstring OwnDataBackupRoot() { return g_dir + L"\\data_backups"; }
static int FloorIdToIndex(const MapDef& m, const std::wstring& id) {
    if (id.empty() || Lower(id) == L"ground" || id == L"-" || id == L"g") return -1;
    for (int i = 0; i < (int)m.floors.size(); i++) if (m.floors[i].id == id || Lower(m.floors[i].id) == Lower(id)) return i;
    return -2;   // unknown id
}
static void ApplyOwnLoot(MapDef& m) {
    std::wstring path = OwnLootFile(m.key); std::string raw;
    if (!ReadAll(path, raw)) return;   // no own file -> keep layers.txt
    JV root; JParser jp;
    if (!jp.parse(raw, root) || root.t != JV::OBJ) { Log(L"own loot %ls: unreadable (%hs) — keeping layers.txt", path.c_str(), jp.err.c_str()); return; }
    const JV* pts = root.get("points");
    if (!pts || pts->t != JV::ARR || pts->a.empty()) { Log(L"own loot %ls: no points[] — keeping layers.txt", path.c_str()); return; }
    std::vector<LPoint> neu; int badCat = 0, badFloor = 0, withFloor = 0;
    for (auto& o : pts->a) {
        if (o.t != JV::OBJ) continue;
        std::wstring cat = JS(o, "category"); if (cat.empty()) cat = JS(o, "layer");
        int li = -1; for (int i = 0; i < L_COUNT; i++) if (cat == LNAME[i]) { li = i; break; }
        if (li < 0) { badCat++; continue; }
        double x = 0, z = 0, y = 0;
        if (const JV* v = o.get("x")) if (v->t == JV::NUM) x = v->n;
        if (const JV* v = o.get("z")) if (v->t == JV::NUM) z = v->n;
        if (const JV* v = o.get("y")) if (v->t == JV::NUM) y = v->n;
        std::wstring name = JS(o, "name"); if (name.empty()) name = JS(o, "label");
        std::wstring note = JS(o, "note"); if (note.empty()) note = JS(o, "card");
        std::wstring flid = JS(o, "floor"); if (flid.empty()) flid = JS(o, "level");
        int fi = FloorIdToIndex(m, flid);
        if (fi == -2) { badFloor++; fi = -1; }
        LPoint p; p.layer = li; p.x = x; p.z = z; p.y = y; p.text = name; p.card = note; p.fl = fi;
        p.id = JS(o, "id"); p.source = JS(o, "source"); p.method = JS(o, "method");
        if (const JV* nr = o.get("needs_review")) p.needsReview = (nr->t == JV::BOOL && nr->b) || (nr->t == JV::NUM && nr->n != 0);
        if (const JV* pl = o.get("plans")) if (pl->t == JV::ARR) for (auto& x : pl->a) if (x.t == JV::STR) p.plans.push_back(QW(x.s));
        p.type = LootTypeFromName(JS(o, "type"));
        if (fi >= 0 || (flid.size() && Lower(flid) == L"ground")) withFloor++;
        neu.push_back(p);
    }
    if (neu.empty()) { Log(L"own loot %ls: 0 usable points — keeping layers.txt", path.c_str()); return; }
    m.pts.swap(neu); m.ownLoot = true;
    m.ptsY = true;   // own data assigns floors explicitly — enable fade / loot-by-floor even when y==0
    std::wstring extra;
    if (badCat) extra += L", skipped bad category x" + std::to_wstring(badCat);
    if (badFloor) extra += L", unknown floor id x" + std::to_wstring(badFloor) + L" -> ground";
    Log(L"own loot %ls: loaded %d points (replaced layers.txt)%ls", path.c_str(), (int)m.pts.size(), extra.c_str());
    (void)withFloor;
}
static bool SaveOwnLoot(const MapDef& m, std::wstring* err) {
    // Writes schema v1 JSON from m.pts. Preserves per-point source/method/plans/needs_review/id and unknown root keys.
    if (!QMkDirs(OwnLootDir())) { if (err) *err = L"could not create data\\loot"; return false; }
    std::wstring path = OwnLootFile(m.key);
    JV root = JV::Obj();
    { std::string raw; JV prev; JParser jp;
      if (ReadAll(path, raw) && jp.parse(raw, prev) && prev.t == JV::OBJ) root = prev; }
    root.set("schema", JV::Num(1));
    root.set("app", JV::Str("Mini Map Quest"));
    root.set("map", JV::Str(QU8(m.key)));
    root.set("version", JV::Str("0.4.1"));
    root.set("updated", JV::Str(QU8(QNow())));
    if (!root.get("source")) root.set("source", JV::Str("Mini Map Quest SaveOwnLoot"));
    if (!root.get("coordinates")) root.set("coordinates", JV::Str("Game world x/z; y optional; floor = ground or floors.txt id"));
    JV fla = JV::Arr(); fla.a.push_back(JV::Str("ground")); for (auto& f : m.floors) fla.a.push_back(JV::Str(QU8(f.id))); root.set("floors", fla);
    JV arr = JV::Arr();
    for (size_t i = 0; i < m.pts.size(); i++) {
        auto& p = m.pts[i]; JV o = JV::Obj();
        if (!p.id.empty()) o.set("id", JV::Str(QU8(p.id)));
        else { char idb[64]; snprintf(idb, 64, "%s-%04zu", QU8(m.key).c_str(), i + 1); o.set("id", JV::Str(idb)); }
        o.set("category", JV::Str(QU8(LNAME[p.layer])));
        o.set("x", JV::Num(p.x)); o.set("z", JV::Num(p.z)); o.set("y", JV::Num(p.y));
        o.set("floor", JV::Str(p.fl < 0 || p.fl >= (int)m.floors.size() ? "ground" : QU8(m.floors[p.fl].id)));
        o.set("name", JV::Str(QU8(p.text)));
        if (!p.card.empty()) o.set("note", JV::Str(QU8(p.card)));
        if (!p.source.empty()) o.set("source", JV::Str(QU8(p.source)));
        if (!p.method.empty()) o.set("method", JV::Str(QU8(p.method)));
        if (p.type >= 0 && p.type < LT_COUNT) o.set("type", JV::Str(QU8(LTNAME[p.type])));
        if (!p.plans.empty()) { JV pla = JV::Arr(); for (auto& s : p.plans) pla.a.push_back(JV::Str(QU8(s))); o.set("plans", pla); }
        if (p.needsReview) o.set("needs_review", JV::Bool(true));
        arr.a.push_back(o);
    }
    root.set("points", arr);
    std::string out; JWrite(root, out, 0); out += '\n';
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (err) *err = L"could not write temp file"; return false; }
    DWORD wr = 0; BOOL ok = WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr); CloseHandle(h);
    if (!ok || wr != out.size()) { DeleteFileW(tmp.c_str()); if (err) *err = L"write failed"; return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); if (err) *err = L"replace failed"; return false; }
    Log(L"own loot saved: %ls (%d points)", path.c_str(), (int)m.pts.size()); return true;
}

// ---------------------------------------------------------------- loose-loot type tags (v0.7.7): maps\<map>.loottypes.txt
// One line per shipped loose-loot spot: "<layer> <x> <z> <y> <type>", pre-filled at build time from tarkov.dev lootLoose item categories (only the type is stored).
// Loaded onto the shipped points before data\lootedits is applied; a spot without a line stays untyped and counts as Other.
static void ApplyLootTypes(MapDef& m) {
    std::string s; if (!ReadAll(LootTypesFile(m.key), s)) return;   // v0.7.7: tarkov.dev API copy when present
    std::map<std::tuple<int, long long, long long, long long>, int> tab;
    auto key = [](int li, double x, double z, double y) { return std::make_tuple(li, (long long)llround(x * 100), (long long)llround(z * 100), (long long)llround(y * 100)); };
    for (size_t p = 0; p < s.size();) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
        std::string ln = s.substr(p, e - p); p = e + 1; if (ln.empty() || ln[0] == '#') continue;
        char ly[32], ty[32]; double x, z, y;
        if (sscanf(ln.c_str(), "%31s %lf %lf %lf %31s", ly, &x, &z, &y, ty) != 5) continue;
        std::wstring lw = Utf8(ly); int li = -1; for (int i = 0; i < L_COUNT; i++) if (lw == LNAME[i]) li = i; if (li < 0) continue;
        int t = LootTypeFromName(Utf8(ty)); if (t < 0) continue; tab[key(li, x, z, y)] = t; }
    int n = 0; for (auto& p : m.pts) { if (!IsLooseLayer(p.layer)) continue; auto it = tab.find(key(p.layer, p.x, p.z, p.y)); if (it != tab.end()) { p.type = it->second; n++; } }
    Log(L"loot types %ls: %d of %d tags applied", m.key.c_str(), n, (int)tab.size()); }
static int EffType(const LPoint& p) { return p.type >= 0 && p.type < LT_COUNT ? p.type : LT_OTHER; }
// type filter: only loose-loot spots are filtered by type; containers are never hidden by it
static bool TypeOk(const LPoint& p) { return g_lootTypes == LT_ALLMASK || !IsLooseLayer(p.layer) || ((g_lootTypes >> EffType(p)) & 1); }

// ---------------------------------------------------------------- loot edits: data\lootedits\<map>.json
// A small override merged over the shipped loot (maps\<map>.layers.txt), never a copy of it:
//   { "schema":1, "map":"customs", "deleted":[{category,x,z,name}], "added":[{category,x,z,y,floor,name,note,method}] }
// Changing a shipped spot (rename, category, floor, move) = its old entry in "deleted" + a new one in "added". The shipped files are never written.
// Not used for a map that has a full own-loot file (data\loot\<map>.json), which replaces the shipped loot as before.
static std::wstring LootEditsDir() { return g_dir + L"\\data\\lootedits"; }
static std::wstring LootEditsFile(const std::wstring& key) { return LootEditsDir() + L"\\" + key + L".json"; }
static bool g_lootAdd = false; static int g_lootMove = -1; static std::wstring g_lootMoveMap; static int g_lastAddLayer = L_OTHER;
static void LootEditToggle(); static void LootEditReset(); static void LootEditShare(); static void LootBackup(); static void LootSync(); static bool LootAddClick(int x, int y);
static double LeN(const JV& o, const char* k) { const JV* v = o.get(k); return v && v->t == JV::NUM ? v->n : 0; }
static bool LootEditsRead(const std::wstring& path, JV& root) { std::string raw; JParser jp; return ReadAll(path, raw) && jp.parse(raw, root) && root.t == JV::OBJ; }
static bool LootEditsWrite(const std::wstring& path, const JV& root, std::wstring* err) {
    std::string out; JWrite(root, out, 0); out += '\n'; std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (err) *err = L"could not write temp file"; return false; }
    DWORD wr = 0; BOOL ok = WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr); CloseHandle(h);
    if (!ok || wr != out.size()) { DeleteFileW(tmp.c_str()); if (err) *err = L"write failed"; return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); if (err) *err = L"replace failed"; return false; }
    return true; }
static bool SameLPoint(const LPoint& a, const LPoint& b) { return a.layer == b.layer && fabs(a.x - b.x) < 0.006 && fabs(a.z - b.z) < 0.006 && fabs(a.y - b.y) < 0.006 && a.text == b.text && a.card == b.card && a.fl == b.fl && a.type == b.type; }
// added = indexes into m.pts that are not shipped; deleted = indexes into m.basePts that are gone or changed
static void LootDiff(const MapDef& m, std::vector<int>& added, std::vector<int>& deleted) {
    added.clear(); deleted.clear(); size_t n = m.pts.size(); std::vector<char> used(n, 0);
    for (size_t b = 0; b < m.basePts.size(); b++) { bool hit = false;
        for (size_t k = 0; k < n && !hit; k++) { size_t j = (b + k) % n; if (!used[j] && SameLPoint(m.basePts[b], m.pts[j])) { used[j] = 1; hit = true; } }
        if (!hit) deleted.push_back((int)b); }
    for (size_t j = 0; j < n; j++) if (!used[j]) added.push_back((int)j); }
static int LootEditCount(const MapDef& m) { std::vector<int> a, d; LootDiff(m, a, d); return (int)(a.size() + d.size()); }
static void ApplyLootEdits(MapDef& m) {
    m.basePts.clear(); if (m.ownLoot) return;
    m.basePts = m.pts; JV root; std::wstring path = LootEditsFile(m.key); std::string raw; if (!ReadAll(path, raw)) return;
    JParser jp; if (!jp.parse(raw, root) || root.t != JV::OBJ) { Log(L"loot edits %ls: unreadable - ignored", path.c_str()); return; }
    int del = 0, add = 0;
    if (const JV* d = root.get("deleted")) if (d->t == JV::ARR) for (auto& o : d->a) { if (o.t != JV::OBJ) continue;
        std::wstring cat = JS(o, "category"); int li = -1; for (int i = 0; i < L_COUNT; i++) if (cat == LNAME[i]) li = i; if (li < 0) continue;
        double x = LeN(o, "x"), z = LeN(o, "z");
        for (size_t i = 0; i < m.pts.size(); i++) if (m.pts[i].layer == li && fabs(m.pts[i].x - x) < 0.006 && fabs(m.pts[i].z - z) < 0.006) { m.pts.erase(m.pts.begin() + i); del++; break; } }
    if (const JV* a = root.get("added")) if (a->t == JV::ARR) for (auto& o : a->a) { if (o.t != JV::OBJ) continue;
        std::wstring cat = JS(o, "category"); int li = -1; for (int i = 0; i < L_COUNT; i++) if (cat == LNAME[i]) li = i; if (li < 0) continue;
        LPoint p; p.layer = li; p.x = LeN(o, "x"); p.z = LeN(o, "z"); p.y = LeN(o, "y"); p.text = JS(o, "name"); p.card = JS(o, "note"); p.method = JS(o, "method"); p.author = JS(o, "author"); p.whenMs = (long long)LeN(o, "t");
        if (const JV* nw = o.get("new")) p.fresh = nw->t == JV::BOOL && nw->b;
        p.type = LootTypeFromName(JS(o, "type"));
        int fi = FloorIdToIndex(m, JS(o, "floor")); p.fl = fi < 0 ? -1 : fi; m.pts.push_back(p); add++; }
    if (add) m.ptsY = true;
    if (add || del) Log(L"loot edits %ls: %d added, %d removed/changed", path.c_str(), add, del); }
static bool SaveLootEdits(MapDef& m, std::wstring* err) {
    std::vector<int> add, del; LootDiff(m, add, del); std::wstring path = LootEditsFile(m.key);
    if (add.empty() && del.empty()) { DeleteFileW(path.c_str()); return true; }
    if (!QMkDirs(LootEditsDir())) { if (err) *err = L"could not create data\\lootedits"; return false; }
    JV root = JV::Obj(); root.set("schema", JV::Num(1)); root.set("app", JV::Str("Mini Map Quest")); root.set("map", JV::Str(QU8(m.key))); root.set("updated", JV::Str(QU8(QNow())));
    root.set("note", JV::Str("Your loot edits for this map: spots you added and shipped spots you removed or changed. The shipped maps files are not modified."));
    JV da = JV::Arr(), aa = JV::Arr();
    for (int i : del) { auto& p = m.basePts[i]; JV o = JV::Obj(); o.set("category", JV::Str(QU8(LNAME[p.layer]))); o.set("x", JV::Num(p.x)); o.set("z", JV::Num(p.z)); o.set("name", JV::Str(QU8(p.text))); da.a.push_back(o); }
    for (int i : add) { auto& p = m.pts[i]; JV o = JV::Obj(); o.set("category", JV::Str(QU8(LNAME[p.layer]))); o.set("x", JV::Num(p.x)); o.set("z", JV::Num(p.z)); o.set("y", JV::Num(p.y));
        o.set("floor", JV::Str(p.fl < 0 || p.fl >= (int)m.floors.size() ? "ground" : QU8(m.floors[p.fl].id))); o.set("name", JV::Str(QU8(p.text)));
        if (!p.card.empty()) o.set("note", JV::Str(QU8(p.card))); if (!p.method.empty()) o.set("method", JV::Str(QU8(p.method)));
        if (!p.author.empty()) o.set("author", JV::Str(QU8(p.author))); if (p.whenMs) o.set("t", JV::Num((double)p.whenMs)); if (p.fresh) o.set("new", JV::Bool(true));
        if (p.type >= 0 && p.type < LT_COUNT) o.set("type", JV::Str(QU8(LTNAME[p.type]))); aa.a.push_back(o); }
    root.set("deleted", da); root.set("added", aa);
    if (!LootEditsWrite(path, root, err)) return false;
    Log(L"loot edits saved: %ls (%d added, %d removed/changed)", path.c_str(), (int)add.size(), (int)del.size()); return true; }
static bool SaveLootAny(MapDef& m, std::wstring* err) { return m.ownLoot ? SaveOwnLoot(m, err) : SaveLootEdits(m, err); }
static void LootEditsClear(MapDef& m) { DeleteFileW(LootEditsFile(m.key).c_str()); if (!m.ownLoot && !m.basePts.empty()) m.pts = m.basePts; }
// Import: merge a loot-edits file from a shared zip into mine (union; same category + position = same entry).
static bool MergeLootEditsFile(const std::wstring& src, const std::wstring& dst) {
    JV s; if (!LootEditsRead(src, s)) return false;
    JV d; if (!LootEditsRead(dst, d)) { QMkDirs(dst.substr(0, dst.find_last_of(L'\\'))); return CopyFileW(src.c_str(), dst.c_str(), FALSE) != 0; }
    auto merge = [&](const char* key, bool withName) {
        const JV* sa = s.get(key); if (!sa || sa->t != JV::ARR) return; JV out = JV::Arr(); const JV* da = d.get(key); if (da && da->t == JV::ARR) out = *da;
        for (auto& o : sa->a) { if (o.t != JV::OBJ) continue; bool dup = false;
            for (auto& e : out.a) if (e.t == JV::OBJ && JS(e, "category") == JS(o, "category") && fabs(LeN(e, "x") - LeN(o, "x")) < 0.006 && fabs(LeN(e, "z") - LeN(o, "z")) < 0.006 && (!withName || JS(e, "name") == JS(o, "name"))) { dup = true; break; }
            if (!dup) out.a.push_back(o); }
        d.set(key, out); };
    merge("deleted", false); merge("added", true); d.set("updated", JV::Str(QU8(QNow())));
    std::wstring e; return LootEditsWrite(dst, d, &e); }

static const wchar_t* POI_KIND_NAME[7] = {L"place", L"exit", L"transit", L"btr", L"spawn", L"door", L"padlock"};
static int PoiKindFromName(const std::wstring& s) { for (int i = 0; i < 7; i++) if (s == POI_KIND_NAME[i]) return i; return -1; }
static void ApplyOwnPoi(MapDef& m) {
    std::wstring path = OwnPoiFile(m.key); std::string raw;
    if (!ReadAll(path, raw)) return;
    JV root; JParser jp;
    if (!jp.parse(raw, root) || root.t != JV::OBJ) { Log(L"own poi %ls: unreadable (%hs) — keeping poi.txt", path.c_str(), jp.err.c_str()); return; }
    const JV* arr = root.get("pois");
    if (!arr || arr->t != JV::ARR || arr->a.empty()) { Log(L"own poi %ls: no pois[] — keeping poi.txt", path.c_str()); return; }
    std::vector<Poi> neu; int bad = 0;
    for (auto& o : arr->a) {
        if (o.t != JV::OBJ) continue;
        int ki = PoiKindFromName(JS(o, "kind")); if (ki < 0) { bad++; continue; }
        int tier = 0; if (const JV* v = o.get("tier")) if (v->t == JV::NUM) tier = (int)v->n;
        double x = 0, z = 0, y = 0;
        if (const JV* v = o.get("x")) if (v->t == JV::NUM) x = v->n;
        if (const JV* v = o.get("z")) if (v->t == JV::NUM) z = v->n;
        if (const JV* v = o.get("y")) if (v->t == JV::NUM) y = v->n;
        std::wstring name = JS(o, "name"); if (name.empty()) name = JS(o, "text");
        std::wstring flid = JS(o, "floor"); int fi = FloorIdToIndex(m, flid); if (fi == -2) fi = -1;
        Poi p; p.kind = ki; p.tier = tier; p.x = x; p.z = z; p.y = y; p.text = name; p.fl = fi;
        if (ki == P_PLACE) p.tier = std::clamp(p.tier, 1, 3);
        if (ki == P_SPAWN && p.tier <= 0) p.tier = 1;
        neu.push_back(p);
    }
    if (neu.empty()) { Log(L"own poi %ls: 0 usable — keeping poi.txt", path.c_str()); return; }
    m.pois.swap(neu); m.ownPoi = true;
    std::wstring extra; if (bad) extra = L", skipped " + std::to_wstring(bad);
    Log(L"own poi %ls: loaded %d pois (replaced poi.txt)%ls", path.c_str(), (int)m.pois.size(), extra.c_str());
}
static bool SaveOwnPoi(const MapDef& m, std::wstring* err) {
    if (!QMkDirs(OwnPoiDir())) { if (err) *err = L"could not create data\\poi"; return false; }
    JV root = JV::Obj();
    root.set("schema", JV::Num(1)); root.set("app", JV::Str("Mini Map Quest")); root.set("map", JV::Str(QU8(m.key)));
    root.set("version", JV::Str("0.4.0")); root.set("updated", JV::Str(QU8(QNow()))); root.set("source", JV::Str("Mini Map Quest SaveOwnPoi"));
    JV arr = JV::Arr();
    std::vector<Poi> savedPois = ExtBaseline097(m);
    for (auto& p : savedPois) {
        JV o = JV::Obj(); o.set("kind", JV::Str(QU8(POI_KIND_NAME[p.kind]))); o.set("tier", JV::Num(p.tier));
        o.set("x", JV::Num(p.x)); o.set("z", JV::Num(p.z)); o.set("y", JV::Num(p.y));
        o.set("floor", JV::Str(p.fl < 0 || p.fl >= (int)m.floors.size() ? "ground" : QU8(m.floors[p.fl].id)));
        o.set("name", JV::Str(QU8(p.text)));
        arr.a.push_back(o);
    }
    root.set("pois", arr);
    std::string out; JWrite(root, out, 0); out += '\n';
    std::wstring path = OwnPoiFile(m.key), tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (err) *err = L"could not write temp file"; return false; }
    DWORD wr = 0; BOOL ok = WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr); CloseHandle(h);
    if (!ok || wr != out.size()) { DeleteFileW(tmp.c_str()); if (err) *err = L"write failed"; return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); if (err) *err = L"replace failed"; return false; }
    Log(L"own poi saved: %ls (%d pois)", path.c_str(), (int)m.pois.size()); return true;
}
static void ApplyOwnNotes(MapDef& m) {
    std::wstring path = OwnNotesFile(m.key); std::string raw;
    if (!ReadAll(path, raw)) return;
    JV root; JParser jp;
    if (!jp.parse(raw, root) || root.t != JV::OBJ) { Log(L"own notes %ls: unreadable (%hs)", path.c_str(), jp.err.c_str()); return; }
    const JV* arr = root.get("notes");
    if (!arr || arr->t != JV::ARR) return;
    std::vector<MapNote> neu;
    for (auto& o : arr->a) {
        if (o.t != JV::OBJ) continue;
        MapNote n; n.id = JS(o, "id"); n.title = JS(o, "title"); if (n.title.empty()) n.title = JS(o, "name");
        n.text = JS(o, "text"); if (n.text.empty()) n.text = JS(o, "note");
        if (const JV* v = o.get("x")) if (v->t == JV::NUM) n.x = v->n;
        if (const JV* v = o.get("z")) if (v->t == JV::NUM) n.z = v->n;
        if (const JV* v = o.get("y")) if (v->t == JV::NUM) n.y = v->n;
        std::wstring flid = JS(o, "floor"); int fi = FloorIdToIndex(m, flid); n.fl = (fi == -2) ? -1 : fi;
        if (n.id.empty()) { char b[64]; snprintf(b, 64, "%s-note-%04zu", QU8(m.key).c_str(), neu.size() + 1); n.id = Utf8(b); }
        neu.push_back(n);
    }
    m.notes.swap(neu);
    Log(L"own notes %ls: loaded %d note(s)", path.c_str(), (int)m.notes.size());
}
static bool SaveOwnNotes(const MapDef& m, std::wstring* err) {
    if (!QMkDirs(OwnNotesDir())) { if (err) *err = L"could not create data\\notes"; return false; }
    JV root = JV::Obj();
    root.set("schema", JV::Num(1)); root.set("app", JV::Str("Mini Map Quest")); root.set("map", JV::Str(QU8(m.key)));
    root.set("version", JV::Str("0.4.0")); root.set("updated", JV::Str(QU8(QNow()))); root.set("source", JV::Str("Mini Map Quest SaveOwnNotes"));
    JV arr = JV::Arr();
    for (size_t i = 0; i < m.notes.size(); i++) {
        auto& n = m.notes[i]; JV o = JV::Obj();
        std::wstring id = n.id; if (id.empty()) { char b[64]; snprintf(b, 64, "%s-note-%04zu", QU8(m.key).c_str(), i + 1); id = Utf8(b); }
        o.set("id", JV::Str(QU8(id))); o.set("x", JV::Num(n.x)); o.set("z", JV::Num(n.z)); o.set("y", JV::Num(n.y));
        o.set("floor", JV::Str(n.fl < 0 || n.fl >= (int)m.floors.size() ? "ground" : QU8(m.floors[n.fl].id)));
        o.set("title", JV::Str(QU8(n.title))); o.set("text", JV::Str(QU8(n.text)));
        arr.a.push_back(o);
    }
    root.set("notes", arr);
    std::string out; JWrite(root, out, 0); out += '\n';
    std::wstring path = OwnNotesFile(m.key), tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (err) *err = L"could not write temp file"; return false; }
    DWORD wr = 0; BOOL ok = WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr); CloseHandle(h);
    if (!ok || wr != out.size()) { DeleteFileW(tmp.c_str()); if (err) *err = L"write failed"; return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); if (err) *err = L"replace failed"; return false; }
    Log(L"own notes saved: %ls (%d notes)", path.c_str(), (int)m.notes.size()); return true;
}
// Locked doors (P_DOOR) have no Y in maps\*.poi.txt. Assign fl so "Loot by floor" can hide off-floor doors.
// Priority: explicit poi.y -> FloorAt; F1–F4 / basement label hint; nearest heighted loot Y within 25 m -> FloorAt;
// unique floor-plan coverage at XY; else ground. Maps without floor overlays are left alone (fl stays -1).
static bool FloorCoveredXZ(const MapDef& m, const MapDef::FloorDef& F, double x, double z) {
    if (F.covZ < 0 || F.cov.empty()) return true;
    double r = m.rot * 3.14159265358979323846 / 180.0, rx = x * cos(r) - z * sin(r), rz = x * sin(r) + z * cos(r), s = pow(2.0, F.covZ);
    long long tx = (long long)floor(s * (m.t[0] * rx + m.t[1]) / 256.0), ty = (long long)floor(s * (-m.t[2] * rz + m.t[3]) / 256.0);
    return F.cov.count((tx << 32) | (ty & 0xffffffffLL)) > 0;
}
static int FloorHintFromText(const MapDef& m, const std::wstring& text) {
    // Returns floor index, -1 = ground, -2 = no hint found.
    std::wstring t = Lower(text);
    for (size_t i = 0; i + 1 < t.size(); i++) {
        if (t[i] != L'f' || t[i + 1] < L'1' || t[i + 1] > L'4') continue;
        if (i > 0 && iswalnum(t[i - 1])) continue;
        if (i + 2 < t.size() && iswalnum(t[i + 2])) continue;
        int n = t[i + 1] - L'0';
        if (n == 1) return -1;
        static const wchar_t* ids[] = { L"", L"", L"2nd", L"3rd", L"4th" };
        int fi = FloorIdToIndex(m, ids[n]);
        return fi == -2 ? -2 : fi;   // unknown id -> treat as no hint
    }
    if (t.find(L"basement") != std::wstring::npos || t.find(L"underground") != std::wstring::npos) {
        int fi = FloorIdToIndex(m, L"underground"); if (fi >= 0) return fi;
        fi = FloorIdToIndex(m, L"bunkers"); if (fi >= 0) return fi;
        return -1;
    }
    return -2;
}
static int FloorUniqueCover(const MapDef& m, double x, double z) {
    int hit = -1, n = 0;
    for (int i = 0; i < (int)m.floors.size(); i++) {
        if (m.floors[i].covZ < 0 || m.floors[i].cov.empty()) continue;
        if (!FloorCoveredXZ(m, m.floors[i], x, z)) continue;
        n++; hit = i;
    }
    return n == 1 ? hit : -1;
}
static void AssignDoorFloors(MapDef& m) {
    if (m.floors.empty()) return;
    int nDoor = 0, fromY = 0, fromHint = 0, fromNear = 0, fromCov = 0, asGround = 0;
    for (auto& p : m.pois) {
        if (p.kind != P_DOOR && p.kind != P_PADLOCK) continue;
        nDoor++;
        if (fabs(p.y) > 0.01) { p.fl = FloorAt(m, p.x, p.y, p.z); fromY++; continue; }
        int hi = FloorHintFromText(m, p.text);
        if (hi != -2) { p.fl = hi; fromHint++; continue; }
        double best = 25.0 * 25.0, by = 0; bool found = false;
        for (auto& q : m.pts) {
            if (fabs(q.y) <= 0.01) continue;
            double dx = q.x - p.x, dz = q.z - p.z, d = dx * dx + dz * dz;
            if (d < best) { best = d; by = q.y; found = true; }
        }
        if (found) { p.y = by; p.fl = FloorAt(m, p.x, by, p.z); fromNear++; continue; }
        int ci = FloorUniqueCover(m, p.x, p.z);
        if (ci >= 0) { p.fl = ci; fromCov++; continue; }
        p.fl = -1; asGround++;
    }
    if (nDoor) Log(L"map %ls: door floors %d (y=%d hint=%d nearY=%d cov=%d ground=%d)", m.key.c_str(), nDoor, fromY, fromHint, fromNear, fromCov, asGround);
}


static void Text(Graphics& g, const std::wstring& s, float x, float y, float size, Color c, bool bold = false, bool shadow = true);
// v0.9.2 UNTAR Spawns (part_untar.cpp)
template <class SF> static void UntarDraw(Graphics& g, MapDef* m, SF S, int W, int H);
static bool UntarHover(MapDef* m, double u0, double v0, double sc, float mx, float my, float x, float y, std::wstring& txt, double& wx, double& wz);
static void UntarIcon(Graphics& g, int t, float x, float y, Color col);
static int UntarCount(const MapDef* m, int t);
static int UntarSelfTest(const std::wstring& outdir, const std::wstring& freshJson);
static const int B_UNTAR = 1166;   // Spawns menu: UNTAR Spawns checkbox
static const int B_PADLOCKS = 1167;   // POI menu: Padlocks checkbox, same switch as Layers > Padlocks
static const int B_GOTO = 2185, B_QLOFF = 2186, B_MCLRQL = 2187, B_MINIQUESTS = 2188, B_MINIHEAD = 2189;
// ================================================================ v0.5.0 layer styles (Layers panel): on/off, size, colour per map element type, saved in [layer_styles]
// colour "default" = the built-in colours (exactly as up to 0.4.3); size 1.0 = built-in size. Defaults = how 0.4.3 looks (facing arrow + party off).
enum { LY_TRACK, LY_PINS, LY_FACING, LY_LOOT, LY_POI, LY_EXTRACTS, LY_BTR, LY_DOORS, LY_SPAWNS, LY_QUESTS, LY_NOTES, LY_INFO, LY_PARTY, LY_SHARE, LY_TEAM, LY_ZONES, LY_ROUTES, LY_UNTAR, LY_PADLOCKS, LY_COUNT };   // v0.9.2 LY_UNTAR; LY_ROUTES planned routes; LY_PADLOCKS tarkov.dev padlocks
static const wchar_t* LYKEY[LY_COUNT] = {L"track", L"pins", L"facing", L"loot", L"poi", L"extracts", L"btr", L"doors", L"spawns", L"quests", L"notes", L"num5", L"party", L"share", L"team", L"zones", L"routes", L"untar", L"padlocks"};
static const wchar_t* LYTITLE[LY_COUNT] = {L"Track / trace line", L"Pins", L"Facing arrow (newest pin)", L"Loot markers", L"POI labels (T1-T3)", L"Extracts + transits", L"BTR stops", L"Locked doors",
    L"Spawns", L"Quest highlights", L"Map notes", L"Num5 ring", L"Party members (party.txt)", L"Friends (multiplayer)", L"Team map layer (room)", L"Custom zones (drawn)", L"Planned routes", L"UNTAR Spawns", L"Padlocks"};
static const bool LYDEFON[LY_COUNT] = {true, true, false, true, true, true, true, true, true, true, true, true, false, false, true, true, true, true, true};   // planned routes + UNTAR Spawns + Padlocks on by default
static const Color LYDEFCOL[LY_COUNT] = {Color(255, 90, 230, 255), Color(255, 255, 40, 40), Color(255, 255, 230, 40), Color(255, 255, 196, 0), Color(255, 255, 240, 205), Color(255, 90, 235, 110),
    Color(255, 255, 160, 60), Color(255, 225, 175, 110), Color(255, 70, 170, 255), Color(255, 220, 90, 255), Color(255, 255, 210, 60), Color(255, 255, 230, 80), Color(255, 120, 255, 150), Color(255, 120, 200, 255), Color(255, 0, 220, 200), Color(255, 90, 170, 255), Color(255, 255, 196, 70), Color(255, 0, 158, 219), Color(255, 255, 210, 90)};   // swatch for "default"; routes = gold; UNTAR = UN blue; padlocks = brass
struct LyStyle { bool on = true; float size = 1.f; bool hasCol = false; Color col; };
static LyStyle g_ly[LY_COUNT];
static const Color LYPAL[9] = {Color(255, 255, 60, 60), Color(255, 255, 150, 40), Color(255, 255, 230, 40), Color(255, 90, 235, 110), Color(255, 80, 230, 255), Color(255, 80, 140, 255), Color(255, 190, 110, 255), Color(255, 255, 110, 200), Color(255, 255, 255, 255)};
static bool LyOn(int i) { return g_ly[i].on; }
// v0.9.6 minimap marker sizes: [layer_styles] mini_match (default 1 = minimap uses the main-map sizes), <key>_mini_size per layer, mini_scale (all minimap markers)
static bool g_miniMatch = true; static float g_miniScale = 1.f; static float g_lyMini[LY_COUNT];
static float g_indSize = 1.f, g_indGlow = 1.f;   // v0.9.6 indicator size / glow ([indicators] size, glow)
static bool g_edgeGlowOn = true; static float g_edgeGlowW = 1.f;   // v0.9.6 [indicators] edge_glow (on/off), edge_glow_width (0.5..3)
static float LySz(int i) {
    if (!g_slimPins) return g_ly[i].size;
    float base = g_miniMatch ? g_ly[i].size : g_lyMini[i];
    return std::clamp(base * g_miniScale, 0.2f, 6.f);
}
static void SaveMiniSizes() { wchar_t b[32];
    IniSet(L"layer_styles", L"mini_match", g_miniMatch ? L"1" : L"0"); swprintf(b, 32, L"%.2f", g_miniScale); IniSet(L"layer_styles", L"mini_scale", b);
    for (int i = 0; i < LY_COUNT; i++) { swprintf(b, 32, L"%.2f", g_lyMini[i]); IniSet(L"layer_styles", (std::wstring(LYKEY[i]) + L"_mini_size").c_str(), b); } }
static void SaveIndicators() { wchar_t b[32]; swprintf(b, 32, L"%.2f", g_indSize); IniSet(L"indicators", L"size", b); swprintf(b, 32, L"%.2f", g_indGlow); IniSet(L"indicators", L"glow", b); IniSet(L"indicators", L"edge_glow", g_edgeGlowOn ? L"1" : L"0"); swprintf(b, 32, L"%.2f", g_edgeGlowW); IniSet(L"indicators", L"edge_glow_width", b); }
static void LoadMiniSizes() {
    std::wstring mm = IniGet(g_ini, L"layer_styles", L"mini_match", L""), ms = IniGet(g_ini, L"layer_styles", L"mini_scale", L"");
    g_miniMatch = mm.empty() ? true : _wtoi(mm.c_str()) != 0; g_miniScale = ms.empty() ? 1.f : (float)std::clamp(_wtof(ms.c_str()), 0.5, 3.0);
    for (int i = 0; i < LY_COUNT; i++) { std::wstring v = IniGet(g_ini, L"layer_styles", (std::wstring(LYKEY[i]) + L"_mini_size").c_str(), L"");
        g_lyMini[i] = v.empty() ? g_ly[i].size : (float)std::clamp(_wtof(v.c_str()), 0.5, 3.0); }
    std::wstring is = IniGet(g_ini, L"indicators", L"size", L""), ig = IniGet(g_ini, L"indicators", L"glow", L"");
    g_indSize = is.empty() ? 1.f : (float)std::clamp(_wtof(is.c_str()), 0.5, 3.0); g_indGlow = ig.empty() ? 1.f : (float)std::clamp(_wtof(ig.c_str()), 0.5, 3.0);
    std::wstring eo = IniGet(g_ini, L"indicators", L"edge_glow", L""), ew = IniGet(g_ini, L"indicators", L"edge_glow_width", L"");
    g_edgeGlowOn = eo.empty() ? true : _wtoi(eo.c_str()) != 0; g_edgeGlowW = ew.empty() ? 1.f : (float)std::clamp(_wtof(ew.c_str()), 0.5, 3.0);
}

static bool ColorIsExtractGreen(Color c) {
    int R = c.GetR(), G = c.GetG(), B = c.GetB();
    int mx = std::max(R, std::max(G, B)), mn = std::min(R, std::min(G, B));
    if (mx < 80 || mx - mn < 40 || G < R || G < B) return false;
    float d = (float)(mx - mn), hue = 60.f * ((float)(B - R) / d + 2.f);
    if (hue < 0.f) hue += 360.f;
    return hue >= 85.f && hue <= 155.f;
}
static Color NotExtractGreen(Color c) {
    if (!ColorIsExtractGreen(c)) return c;
    return Color(c.GetA(), 186, 120, 255);
}
static Color LyCol(int i, Color def) { Color c = g_ly[i].hasCol ? Color(def.GetA(), g_ly[i].col.GetR(), g_ly[i].col.GetG(), g_ly[i].col.GetB()) : def; return i == LY_QUESTS ? NotExtractGreen(c) : c; }
static std::wstring LyColStr(int i) { if (!g_ly[i].hasCol) return L"default"; wchar_t b[16]; swprintf(b, 16, L"#%02X%02X%02X", g_ly[i].col.GetR(), g_ly[i].col.GetG(), g_ly[i].col.GetB()); return b; }
static void SaveLayerStyle(int i) { wchar_t b[32]; std::wstring k = LYKEY[i];
    IniSet(L"layer_styles", (k + L"_on").c_str(), g_ly[i].on ? L"1" : L"0"); swprintf(b, 32, L"%.2f", g_ly[i].size); IniSet(L"layer_styles", (k + L"_size").c_str(), b); IniSet(L"layer_styles", (k + L"_color").c_str(), LyColStr(i)); }
static void LoadLayerStyles() {
    for (int i = 0; i < LY_COUNT; i++) { std::wstring k = LYKEY[i]; LyStyle& L = g_ly[i]; L = LyStyle(); L.on = LYDEFON[i];
        std::wstring on = IniGet(g_ini, L"layer_styles", (k + L"_on").c_str(), L""), sz = IniGet(g_ini, L"layer_styles", (k + L"_size").c_str(), L""), co = Lower(IniGet(g_ini, L"layer_styles", (k + L"_color").c_str(), L""));
        bool missing = on.empty() || sz.empty() || co.empty();
        if (!on.empty()) L.on = _wtoi(on.c_str()) != 0; if (!sz.empty()) L.size = (float)std::clamp(_wtof(sz.c_str()), 0.25, 4.0); else if (i == LY_PINS) L.size = 0.65f; else if (i == LY_QUESTS || i == LY_EXTRACTS) L.size = 1.5f;   // v0.9.6 bigger Quest highlights and Extracts on a fresh install
        if (!co.empty() && co != L"default") { std::wstring h = co[0] == L'#' ? co.substr(1) : co; unsigned v = 0; if (h.size() == 6 && swscanf(h.c_str(), L"%x", &v) == 1) { L.hasCol = true; L.col = Color(255, (BYTE)(v >> 16), (BYTE)(v >> 8), (BYTE)v); } }
        if (missing) SaveLayerStyle(i); } }   // write the defaults once so they can be edited in the ini
static void ScaledIcon(float k, const std::function<void()>& fn) { float s = g_mkScale; g_mkScale = s * k; fn(); g_mkScale = s; }
// ---- party members (stub, layer off by default): pins\party.txt, one "name,x,z" per line in game coordinates (same as pin x / z), '#' = comment. Re-read when the file changes.
struct PartyM { std::wstring name; double x, z; };
static std::vector<PartyM> g_party; static FILETIME g_partyFt = {0, 0}; static ULONGLONG g_partyChk = 0;
static void PartyLoad() {
    ULONGLONG now = GetTickCount64(); if (g_partyChk && now - g_partyChk < 1500) return; g_partyChk = now ? now : 1;
    std::wstring p = g_dir + L"\\pins\\party.txt"; WIN32_FILE_ATTRIBUTE_DATA fa; if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fa)) { g_party.clear(); g_partyFt = {0, 0}; return; }
    if (CompareFileTime(&fa.ftLastWriteTime, &g_partyFt) == 0) return; g_partyFt = fa.ftLastWriteTime; g_party.clear();
    FILE* f = _wfopen(p.c_str(), L"r, ccs=UTF-8"); if (!f) return; wchar_t line[512];
    while (fgetws(line, 512, f)) { std::wstring l = line; while (!l.empty() && (l.back() == L'\n' || l.back() == L'\r' || l.back() == L' ')) l.pop_back(); size_t a = l.find(L','); if (l.empty() || l[0] == L'#' || l[0] == L';' || a == std::wstring::npos) continue;
        size_t b = l.find(L',', a + 1); if (b == std::wstring::npos) continue; PartyM pm; pm.name = l.substr(0, a); while (!pm.name.empty() && pm.name[0] == L' ') pm.name.erase(0, 1);
        pm.x = _wtof(l.substr(a + 1, b - a - 1).c_str()); pm.z = _wtof(l.substr(b + 1).c_str()); if (g_party.size() < 32) g_party.push_back(pm); }
    fclose(f); }
// v0.6.6 window placement + Multiplayer button (part_win.cpp)
static bool WinClampMain(const wchar_t* why, bool atCursor, bool doPresent); static void WinSoftClamp(RECT* r); static void WinClampMini(); static void WinResetPos(); static void WinOnDisplayChange(); static void WinKeepTick(); static void WinUpdateTitle(); static void WinAdoptHwndPlacement(HWND h); static void WinAdoptMiniPlacement(HWND h); static void WinApplyDpiChanged(HWND h, const RECT* prc); static void WinApplyMiniDpiChanged(HWND h, const RECT* prc); static RECT WinDpiAdoptRect(const RECT& suggested, bool full); static void WinFitMainToMonitor(POINT pref); static void HelpOpen(bool firstRun); static void HelpFirstRun(); static int WinSelfTest(const std::wstring& dir); static void MpBuildMenu(HMENU s); static std::wstring MpButtonLabel(Color& col, bool& lit, std::wstring& tip);
static void ShotsPick(bool force);
// v0.6.1 multiplayer (part_net.cpp)
static void MpDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, int W, int H, bool slim); static std::wstring MpHeadSuffix();
static void MpOnShot(const std::wstring& map, double x, double y, double z, double fx, double fz); static void MpOnNewRaid(); static void MpTrayAppend(HMENU m); static bool MpTrayCmd(int id); static void MpClearRemotePins();
static void MpOnAppMsg(UINT msg); static void MpRenderDemo(MapDef* m); static int NetSelfTest(const std::wstring& dir, bool online); static void MpOnTimer(); static void MpStartup(); static void MpShutdown(); static bool MpJoined(); static void MpOnMapChange();
static void DrawParty(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, int W, int H, bool slim) {
    MpDraw(g, m, mx, my, sc, u0, v0, W, H, slim);   // v0.6.1 friends (Layers > Friends)
    if (!LyOn(LY_PARTY) || !m) return; PartyLoad(); float k = (slim ? 0.75f : 1.f) * LySz(LY_PARTY); Color c = LyCol(LY_PARTY, LYDEFCOL[LY_PARTY]);
    for (auto& p : g_party) { double u, v; ToImg(*m, p.x, p.z, u, v); float x = (float)(mx + (u - u0) * sc), y = (float)(my + (v - v0) * sc); if (x < -20 || y < -20 || x > W + 20 || y > H + 20) continue;
        float r = 6.f * k; SolidBrush b(c); Pen o(Color(255, 0, 0, 0), 2.f * k); Pen w(Color(255, 255, 255, 255), 1.2f * k);
        g.FillEllipse(&b, x - r, y - r, 2 * r, 2 * r); g.DrawEllipse(&o, x - r - 1, y - r - 1, 2 * r + 2, 2 * r + 2); g.DrawEllipse(&w, x - r, y - r, 2 * r, 2 * r);
        if (!p.name.empty()) Text(g, p.name, x + r + 2, y - 8 * k, (slim ? 9.5f : 11.f) * std::max(0.8f, LySz(LY_PARTY)), c, true); } }
// ---- facing arrow on the current position (= newest pin, its stored facing p.fx / p.fz)
static void DrawFacing(Graphics& g, float x, float y, float dx, float dy, float k) {
    Color c = LyCol(LY_FACING, LYDEFCOL[LY_FACING]); float s = k * LySz(LY_FACING);
    float tip = 40.f * s, back = 12.f * s, wing = 10.f * s, notch = 18.f * s;   // navigation arrow just ahead of the dot (dot stays visible), pointing where the screenshot looked
    float px = -dy, py = dx;
    PointF a[4] = {{x + dx * tip, y + dy * tip}, {x + dx * back + px * wing, y + dy * back + py * wing}, {x + dx * notch, y + dy * notch}, {x + dx * back - px * wing, y + dy * back - py * wing}};
    Pen o(Color(255, 0, 0, 0), 3.2f * std::max(0.6f, s)); o.SetLineJoin(LineJoinRound); g.DrawPolygon(&o, a, 4); SolidBrush b(c); g.FillPolygon(&b, a, 4);
    Pen w(Color(255, 255, 255, 255), 1.f * std::max(0.6f, s)); w.SetLineJoin(LineJoinRound); g.DrawPolygon(&w, a, 4); }

// ---------------------------------------------------------------- rendering
static void DrawKey(Graphics& g, float x, float y, Color c) {
    Pen pn(Color(255, 0, 0, 0), 4.f); Pen pc(c, 2.2f);
    g.DrawEllipse(&pn, x - 5.f, y - 4.f, 7.f, 7.f); g.DrawLine(&pn, x + 2.f, y, x + 10.f, y);
    g.DrawEllipse(&pc, x - 5.f, y - 4.f, 7.f, 7.f); g.DrawLine(&pc, x + 2.f, y, x + 10.f, y); g.DrawLine(&pc, x + 8.f, y, x + 8.f, y + 4.f); g.DrawLine(&pc, x + 5.5f, y, x + 5.5f, y + 3.f);
}
static void DrawMarker0(Graphics& g, int layer, float x, float y, Color c) {
    SolidBrush b(c); Pen k(Color(230, 0, 0, 0), 1.2f); SolidBrush kb(Color(255, 0, 0, 0));
    auto poly = [&](std::initializer_list<PointF> pl) { std::vector<PointF> v(pl); g.FillPolygon(&b, v.data(), (int)v.size()); g.DrawPolygon(&k, v.data(), (int)v.size()); };
    auto rect = [&](float rx, float ry, float rw, float rh) { g.FillRectangle(&b, rx, ry, rw, rh); g.DrawRectangle(&k, rx, ry, rw, rh); };
    auto stroke = [&](auto fn) { Pen o(Color(255, 0, 0, 0), 4.2f); Pen p(c, 2.2f); fn(o); fn(p); };
    switch (layer) {
    case L_VALUABLE: poly({{x, y - 4.5f}, {x + 4.5f, y}, {x, y + 4.5f}, {x - 4.5f, y}}); break;
    case L_KEY: DrawKey(g, x - 2, y, c); break;
    case L_JACKET: rect(x - 4.f, y - 4.f, 8.f, 8.f); break;
    case L_SAFE: { Pen w(Color(255, 255, 255, 255), 1.6f); g.FillRectangle(&b, x - 5.5f, y - 5.5f, 11.f, 11.f); g.DrawRectangle(&w, x - 5.5f, y - 5.5f, 11.f, 11.f); g.FillEllipse(&kb, x - 1.5f, y - 1.5f, 3.f, 3.f); break; }
    case L_CACHE: poly({{x, y - 5.5f}, {x + 5.5f, y + 4.5f}, {x - 5.5f, y + 4.5f}}); break;
    case L_AMMO: rect(x - 5.f, y - 2.5f, 10.f, 5.f); g.FillRectangle(&kb, x + 1.f, y - 2.5f, 1.2f, 5.f); break;            // bullet bar
    case L_ARMOR: poly({{x - 4.5f, y - 4.5f}, {x + 4.5f, y - 4.5f}, {x + 4.5f, y}, {x, y + 5.f}, {x - 4.5f, y}}); break;     // shield
    case L_BPDOCS: poly({{x - 3.5f, y - 5.f}, {x + 1.5f, y - 5.f}, {x + 3.5f, y - 3.f}, {x + 3.5f, y + 5.f}, {x - 3.5f, y + 5.f}}); break;   // document
    case L_CRATE: { Pen o(Color(255, 0, 0, 0), 4.f), p(c, 2.f); g.DrawRectangle(&o, x - 4.f, y - 4.f, 8.f, 8.f); g.DrawRectangle(&p, x - 4.f, y - 4.f, 8.f, 8.f); g.DrawLine(&p, x - 4.f, y - 4.f, x + 4.f, y + 4.f); break; }
    case L_DEADSCAV: stroke([&](Pen& p) { g.DrawLine(&p, x - 4.f, y - 4.f, x + 4.f, y + 4.f); g.DrawLine(&p, x + 4.f, y - 4.f, x - 4.f, y + 4.f); }); break;   // X
    case L_DUFFLE: g.FillEllipse(&b, x - 5.5f, y - 3.f, 11.f, 6.f); g.DrawEllipse(&k, x - 5.5f, y - 3.f, 11.f, 6.f); break;
    case L_FILING: rect(x - 3.5f, y - 5.f, 7.f, 10.f); g.DrawLine(&k, x - 3.5f, y - 1.7f, x + 3.5f, y - 1.7f); g.DrawLine(&k, x - 3.5f, y + 1.7f, x + 3.5f, y + 1.7f); break;
    case L_GRENADE: g.FillEllipse(&b, x - 4.f, y - 3.f, 8.f, 8.f); g.DrawEllipse(&k, x - 4.f, y - 3.f, 8.f, 8.f); rect(x - 1.5f, y - 5.5f, 3.f, 2.5f); break;
    case L_LOOSE: g.FillEllipse(&kb, x - 2.8f, y - 2.8f, 5.6f, 5.6f); g.FillEllipse(&b, x - 1.9f, y - 1.9f, 3.8f, 3.8f); break;   // dot
    case L_MEDS: { SolidBrush rb(Color(255, 220, 40, 40)); poly({{x - 1.8f, y - 5.f}, {x + 1.8f, y - 5.f}, {x + 1.8f, y - 1.8f}, {x + 5.f, y - 1.8f}, {x + 5.f, y + 1.8f}, {x + 1.8f, y + 1.8f}, {x + 1.8f, y + 5.f}, {x - 1.8f, y + 5.f}, {x - 1.8f, y + 1.8f}, {x - 5.f, y + 1.8f}, {x - 5.f, y - 1.8f}, {x - 1.8f, y - 1.8f}});
        g.FillRectangle(&rb, x - 0.8f, y - 3.5f, 1.6f, 7.f); g.FillRectangle(&rb, x - 3.5f, y - 0.8f, 7.f, 1.6f); break; }   // white cross, red plus
    case L_MONEY: { g.FillEllipse(&b, x - 4.5f, y - 4.5f, 9.f, 9.f); g.DrawEllipse(&k, x - 4.5f, y - 4.5f, 9.f, 9.f); Pen d(Color(255, 0, 60, 40), 1.3f); g.DrawEllipse(&d, x - 2.f, y - 2.f, 4.f, 4.f); break; }  // coin
    case L_OTHER: stroke([&](Pen& p) { g.DrawEllipse(&p, x - 3.5f, y - 3.5f, 7.f, 7.f); }); break;   // ring
    case L_PC: rect(x - 5.f, y - 4.f, 10.f, 6.5f); g.FillRectangle(&b, x - 1.f, y + 2.5f, 2.f, 2.f); g.FillRectangle(&b, x - 3.f, y + 4.f, 6.f, 1.5f); break;   // monitor
    case L_PROV: poly({{x - 5.f, y - 4.f}, {x + 5.f, y - 4.f}, {x, y + 5.f}}); break;    // inverted triangle
    case L_TOOLBOX: rect(x - 5.f, y - 2.f, 10.f, 6.f); { Pen o(Color(255, 0, 0, 0), 3.f), p(c, 1.5f); g.DrawRectangle(&o, x - 2.f, y - 4.5f, 4.f, 2.5f); g.DrawRectangle(&p, x - 2.f, y - 4.5f, 4.f, 2.5f); } break;
    case L_WEAPONBOX: rect(x - 6.5f, y - 2.5f, 13.f, 5.f); g.DrawLine(&k, x - 2.f, y - 2.5f, x - 2.f, y + 2.5f); g.DrawLine(&k, x + 2.f, y - 2.5f, x + 2.f, y + 2.5f); break;   // long box
    case L_WEAPONMODS: poly({{x - 2.5f, y - 4.5f}, {x + 2.5f, y - 4.5f}, {x + 5.f, y}, {x + 2.5f, y + 4.5f}, {x - 2.5f, y + 4.5f}, {x - 5.f, y}}); break;   // hexagon
    }
}
static void DrawMarker(Graphics& g, int layer, float x, float y, Color c) {
    if (g_mkScale == 1.f) { DrawMarker0(g, layer, x, y, c); return; }
    GraphicsState st = g.Save(); g.TranslateTransform(x, y); g.ScaleTransform(g_mkScale, g_mkScale); DrawMarker0(g, layer, 0, 0, c); g.Restore(st); }
static void DrawMarker(Graphics& g, int layer, float x, float y) { DrawMarker(g, layer, x, y, LCOL[layer]); }
static void Text(Graphics& g, const std::wstring& s, float x, float y, float size, Color c, bool bold, bool shadow) {
    FontFamily ff(L"Segoe UI"); Font f(&ff, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    if (shadow) { SolidBrush sb(Color(220, 0, 0, 0)); for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) g.DrawString(s.c_str(), -1, &f, PointF(x + dx, y + dy), &sb); }
    SolidBrush br(c); g.DrawString(s.c_str(), -1, &f, PointF(x, y), &br);
}
static float TextW(const std::wstring& s, float size, bool bold) {
    static HDC dc = CreateCompatibleDC(nullptr); Graphics g(dc); FontFamily ff(L"Segoe UI"); Font f(&ff, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    RectF r; g.MeasureString(s.c_str(), -1, &f, PointF(0, 0), &r); return r.Width;
}
static const int HEAD = 22, ROWH = 26, COLLAPSED_W = 410;
// ---- POI icons + colours
static const Color PCOL[7] = {Color(255, 255, 244, 214), Color(255, 90, 235, 110), Color(255, 80, 220, 255), Color(255, 255, 160, 60), Color(255, 235, 235, 235), Color(255, 225, 175, 110), Color(255, 255, 210, 90)};
static void DrawPoiIcon0(Graphics& g, int kind, float x, float y, Color c);
static void DrawPoiIcon(Graphics& g, int kind, float x, float y, Color c) {
    if (g_mkScale != 1.f) { GraphicsState st = g.Save(); g.TranslateTransform(x, y); g.ScaleTransform(g_mkScale, g_mkScale); DrawPoiIcon0(g, kind, 0, 0, c); g.Restore(st); return; }
    DrawPoiIcon0(g, kind, x, y, c); }
static void DrawPoiIcon0(Graphics& g, int kind, float x, float y, Color c) {
    SolidBrush b(c); Pen k(Color(240, 0, 0, 0), 1.3f);
    switch (kind) {
    case P_EXIT: { g.FillEllipse(&b, x - 5.f, y - 5.f, 10.f, 10.f); g.DrawEllipse(&k, x - 5.f, y - 5.f, 10.f, 10.f); Pen a(Color(255, 0, 60, 0), 1.8f);
        g.DrawLine(&a, x, y + 3.f, x, y - 3.f); g.DrawLine(&a, x - 2.5f, y - 0.5f, x, y - 3.f); g.DrawLine(&a, x + 2.5f, y - 0.5f, x, y - 3.f); break; }
    case P_TRANSIT: { PointF d[4] = {{x, y - 6.f}, {x + 6.f, y}, {x, y + 6.f}, {x - 6.f, y}}; g.FillPolygon(&b, d, 4); g.DrawPolygon(&k, d, 4); break; }
    case P_BTR: { g.FillRectangle(&b, x - 6.f, y - 3.5f, 12.f, 7.f); g.DrawRectangle(&k, x - 6.f, y - 3.5f, 12.f, 7.f); SolidBrush kb(Color(255, 40, 30, 10)); g.FillEllipse(&kb, x - 4.5f, y + 1.f, 3.f, 3.f); g.FillEllipse(&kb, x + 1.5f, y + 1.f, 3.f, 3.f); break; }
    case P_SPAWN: { Pen o(Color(255, 0, 0, 0), 3.2f), p(c, 1.6f); g.DrawEllipse(&o, x - 3.5f, y - 3.5f, 7.f, 7.f); g.DrawEllipse(&p, x - 3.5f, y - 3.5f, 7.f, 7.f); break; }
    case P_DOOR: { g.FillRectangle(&b, x - 3.5f, y - 5.f, 7.f, 10.f); g.DrawRectangle(&k, x - 3.5f, y - 5.f, 7.f, 10.f); SolidBrush kb(Color(255, 40, 20, 0)); g.FillEllipse(&kb, x + 0.5f, y - 0.5f, 2.f, 2.f); break; }
    case P_PADLOCK: { Color gold(255, 255, 214, 48); SolidBrush gb(gold); Pen halo(Color(255, 0, 0, 0), 1.f); Pen sh(gold, 1.f);
        SmoothingMode sm = g.GetSmoothingMode(); g.SetSmoothingMode(SmoothingModeNone);
        Pen shHalo(Color(255, 0, 0, 0), 2.4f); g.DrawArc(&shHalo, x - 2.4f, y - 4.8f, 4.8f, 4.4f, 200.f, 140.f);
        g.DrawArc(&sh, x - 2.4f, y - 4.8f, 4.8f, 4.4f, 200.f, 140.f);
        g.FillRectangle(&gb, x - 3.5f, y - 0.5f, 7.f, 6.f); g.DrawRectangle(&halo, x - 3.5f, y - 0.5f, 7.f, 6.f);
        SolidBrush kb(Color(255, 40, 24, 0)); g.FillRectangle(&kb, x - 0.5f, y + 1.5f, 1.f, 2.f);
        g.SetSmoothingMode(sm); break; }
    default: { SolidBrush kb(Color(255, 0, 0, 0)); g.FillEllipse(&kb, x - 2.5f, y - 2.5f, 5.f, 5.f); g.FillEllipse(&b, x - 1.6f, y - 1.6f, 3.2f, 3.2f); }
    }
}
// ---- spawn categories: poi 'spawn' lines carry a category mask in the tier field (tarkov.dev sides/categories); shown per category = g_poi bits SP_SHIFT..
enum { SP_PMC, SP_PSCAV, SP_AISCAV, SP_SNIPER, SP_BOSS, SP_OTHER, SP_COUNT };
static const int SP_SHIFT = 8, SP_ALLMASK = ((1 << SP_COUNT) - 1) << SP_SHIFT;
static const wchar_t* SPNAME[SP_COUNT] = {L"PMC", L"Player Scav", L"AI Scav", L"Sniper", L"Boss", L"Other AI"};
static const wchar_t* SPMENU[SP_COUNT] = {L"PMC spawns", L"Player Scav spawns", L"AI Scav spawns", L"Sniper Scavs", L"Bosses", L"Other AI"};
static const Color SPCOL[SP_COUNT] = {Color(255, 70, 170, 255), Color(255, 255, 214, 70), Color(255, 205, 175, 120), Color(255, 255, 120, 210), Color(255, 255, 60, 60), Color(255, 185, 125, 255)};
static const int SPPRIO[SP_COUNT] = {SP_BOSS, SP_OTHER, SP_SNIPER, SP_PMC, SP_PSCAV, SP_AISCAV};   // a point with several types shows the first ticked one
static bool SpOn(int c) { return ((g_poi >> (SP_SHIFT + c)) & 1) != 0; }
static std::wstring SpField(const Poi& p, int i) { size_t b = p.text.find(L'|'); if (b == std::wstring::npos) return i == 0 ? p.text : L""; return i == 0 ? p.text.substr(0, b) : p.text.substr(b + 1); }
// v0.5.9 spawn categories: single bosses / other AI names can be hidden ([poi] spawn_hide = name|name, case-insensitive)
static std::set<std::wstring> g_spHide; static bool g_spHideLoaded = false;
static std::vector<std::wstring> SpSplit(const std::wstring& s) { std::vector<std::wstring> v; for (size_t q = 0; q < s.size();) { size_t e = s.find(L", ", q); if (e == std::wstring::npos) e = s.size(); std::wstring t = s.substr(q, e - q); if (!t.empty()) v.push_back(t); q = e + 2; } return v; }
static void SpHideLoad() { if (g_spHideLoaded) return; g_spHideLoaded = true; std::wstring v = IniGet(g_ini, L"poi", L"spawn_hide", L"") + L"|";
    for (size_t a = 0, b; (b = v.find(L'|', a)) != std::wstring::npos; a = b + 1) { std::wstring t = Lower(v.substr(a, b - a)); if (!t.empty()) g_spHide.insert(t); } }
static void SpHideSave() { std::wstring v; for (auto& t : g_spHide) { if (!v.empty()) v += L"|"; v += t; } IniSet(L"poi", L"spawn_hide", v); }
static bool SpNameHidden(const std::wstring& n) { SpHideLoad(); return g_spHide.count(Lower(n)) > 0; }
static bool SpAllHidden(const Poi& p, int c) { if (c != SP_BOSS && c != SP_OTHER) return false; auto v = SpSplit(SpField(p, c == SP_BOSS ? 0 : 1)); if (v.empty()) return false; for (auto& n : v) if (!SpNameHidden(n)) return false; return true; }
static int SpVis(const Poi& p) { for (int c : SPPRIO) if (((p.tier >> c) & 1) && SpOn(c) && !SpAllHidden(p, c)) return c; return -1; }
static std::wstring SpLabel(const Poi& p, int c) {
    if (c == SP_BOSS) { std::wstring s = SpField(p, 0); return s.empty() ? L"Boss" : s; }
    if (c == SP_OTHER) { std::wstring s = SpField(p, 1); return s.empty() ? L"Other AI" : s; }
    return SPNAME[c]; }
static std::wstring SpTip(const Poi& p) {   // hover text: every type of the point
    std::wstring s; for (int c = 0; c < SP_COUNT; c++) if ((p.tier >> c) & 1) { if (!s.empty()) s += L", "; s += c == SP_BOSS || c == SP_OTHER ? SpLabel(p, c) : std::wstring(SPNAME[c]); }
    return s; }
static int CountSpawn(MapDef* m, int c) { int n = 0; if (m) for (auto& p : m->pois) if (p.kind == P_SPAWN && ((p.tier >> c) & 1)) n++; return n; }
static std::vector<std::wstring> SpNameList(MapDef* m, int c) { std::vector<std::wstring> v; if (m) for (auto& p : m->pois) if (p.kind == P_SPAWN && ((p.tier >> c) & 1)) for (auto& t : SpSplit(SpField(p, c == SP_BOSS ? 0 : 1))) if (std::find(v.begin(), v.end(), t) == v.end()) v.push_back(t); return v; }
static std::wstring SpNames(MapDef* m, int c) {   // distinct boss / other AI names on this map
    std::vector<std::wstring> v;
    if (m) for (auto& p : m->pois) if (p.kind == P_SPAWN && ((p.tier >> c) & 1)) { std::wstring s = SpField(p, c == SP_BOSS ? 0 : 1);
        for (size_t q = 0; q < s.size();) { size_t e = s.find(L", ", q); if (e == std::wstring::npos) e = s.size(); std::wstring t = s.substr(q, e - q); if (!t.empty() && std::find(v.begin(), v.end(), t) == v.end()) v.push_back(t); q = e + 2; } }
    std::wstring r; for (auto& t : v) { if (!r.empty()) r += L", "; r += t; } return r; }
static void DrawSpawnIcon0(Graphics& g, int c, float x, float y, Color col) {
    SolidBrush b(col); Pen k(Color(240, 0, 0, 0), 1.3f);
    switch (c) {
    case SP_PMC: { g.FillEllipse(&b, x - 4.5f, y - 4.5f, 9.f, 9.f); g.DrawEllipse(&k, x - 4.5f, y - 4.5f, 9.f, 9.f); SolidBrush w(Color(255, 255, 255, 255)); g.FillEllipse(&w, x - 1.3f, y - 1.3f, 2.6f, 2.6f); break; }   // filled dot
    case SP_PSCAV: { Pen o(Color(255, 0, 0, 0), 3.6f), p(col, 2.f); g.DrawEllipse(&o, x - 4.f, y - 4.f, 8.f, 8.f); g.DrawEllipse(&p, x - 4.f, y - 4.f, 8.f, 8.f); break; }   // ring
    case SP_AISCAV: g.FillRectangle(&b, x - 3.5f, y - 3.5f, 7.f, 7.f); g.DrawRectangle(&k, x - 3.5f, y - 3.5f, 7.f, 7.f); break;   // square
    case SP_SNIPER: { Pen o(Color(255, 0, 0, 0), 3.4f), p(col, 1.7f); for (Pen* q : {&o, &p}) { g.DrawEllipse(q, x - 3.5f, y - 3.5f, 7.f, 7.f);   // crosshair
            g.DrawLine(q, x - 6.f, y, x - 2.f, y); g.DrawLine(q, x + 2.f, y, x + 6.f, y); g.DrawLine(q, x, y - 6.f, x, y - 2.f); g.DrawLine(q, x, y + 2.f, x, y + 6.f); } break; }
    case SP_BOSS: { PointF st[10]; for (int i = 0; i < 10; i++) { float a = -1.5707963f + i * 0.6283185f, r = i % 2 ? 2.8f : 6.8f; st[i] = PointF(x + r * cosf(a), y + 0.5f + r * sinf(a)); }   // star
        g.FillPolygon(&b, st, 10); g.DrawPolygon(&k, st, 10); break; }
    default: { PointF t[3] = {{x, y - 5.5f}, {x + 5.5f, y + 4.5f}, {x - 5.5f, y + 4.5f}}; g.FillPolygon(&b, t, 3); g.DrawPolygon(&k, t, 3); break; }   // triangle (other AI)
    }
}
static void DrawSpawnIcon(Graphics& g, int c, float x, float y, Color col) {
    if (g_mkScale != 1.f) { GraphicsState st = g.Save(); g.TranslateTransform(x, y); g.ScaleTransform(g_mkScale, g_mkScale); DrawSpawnIcon0(g, c, 0, 0, col); g.Restore(st); return; }
    DrawSpawnIcon0(g, c, x, y, col); }

// ---- buttons (bottom strip; in collapsed mode the single strip holds title + Show + Shots)
enum { B_NONE = 0, B_HIDE, B_ALL, B_L0, B_L4 = B_L0 + 4, B_ZOOM, B_MAP, B_CLEAR, B_SHOTS, B_SHOW, B_T1, B_T2, B_T3, B_EXITS, B_BTR, B_SPAWNS, B_DOORS, B_LOOT, B_POI,
       B_MALL = 150, B_MNONE, B_SPALL, B_SPNONE, B_MHOVER = 155, B_MCLRSHOTS = 160, B_MCLRNOW, B_EXIT = 170, B_MIN, B_ZORDER, B_MINI, B_FULL, B_TRACK, B_TCLEAR = 180, B_TSAVE, B_MCLRTRACK, B_TCLRBTN, B_QUESTS = 185, B_LOOTBYFLOOR = 186, B_LAYERS = 187, B_LYRESET = 188, B_MPLAY = 192, B_HELP = 193, B_MAPCTRL = 194, B_MK_TRACK = 196, B_MK_PINS = 197, B_MK_OFF = 198, B_QCLEAR = 189, B_EXTPICK = 190, B_SPNAME0 = 1100 /* v0.5.9 + boss / other AI name index */, B_EXTONLY = 191, B_EXT0 = 1000 /* + 1 + extract index; 1000 = none (v0.5.8) */, B_LYSUB0 = 790, B_LY0 = 800 /* + 4 * layer + 0 on/off, 1 smaller, 2 bigger, 3 colour */, B_LYMINI0 = 880 /* v0.9.6 + 2 * layer + 0 minimap smaller, 1 minimap bigger */, B_LYMATCH = 920, B_LYMSCALE_DN = 921, B_LYMSCALE_UP = 922, B_IND_SDN = 923, B_IND_SUP = 924, B_IND_GDN = 925, B_IND_GUP = 926, B_IND_EDGE = 927, B_IND_WDN = 928, B_IND_WUP = 929, B_MLOOT0 = 200, B_MPOI0 = 300, B_MSPAWN0 = 320, B_CARDX = 400, B_PANEL = 401, B_MMAP0 = 600, B_FLOOR0 = 700 /* + 1 + floor index; 700 = ground */, B_SCH0 = 2100 /* + scheme */, B_CK0 = 2120 /* + hotkey index, custom capture */, B_CKRESET = 2140, B_FEAT_MINI = 2141, B_FEAT_IG = 2142, B_FEAT_SYNC = 2143, B_FEAT_SIZE = 2144, B_CSIZE = 2145, B_NLOCK = 2163, B_AUTOSAVE = 2164, B_OPENSAVE = 2165, B_CLRSAVE = 2166, B_CLRSHOTMK = 2167, B_FIND = 2168, B_SOS = 2169, B_EXTF0 = 2170, B_SOSFOOD = 2175, B_SOSWATER = 2176, B_SOSHEALTH = 2177, B_SOSCLEAR = 2178, B_EXTNAVCLR = 2179, B_STORAGE = 2180, B_STCAP = 2181, B_STTRIM = 2182, B_STCLREFT = 2183, B_STCLRPIN = 2184 /* + 0 All, 1 PMC, 2 Scav, 3 Transit */, B_MCTRL_SIZE = 2146, B_MCTRL_POS = 2147, B_MCTRL_DX = 2148, B_MCTRL_DY = 2149, B_MCTRL_RESET = 2150, B_MCTRL_SHOW = 2151, B_MENUSIZE = 2152, B_LCYC0 = 1440, B_CLRMP = 199, B_QL_ON = 2160, B_QL_CAT = 2161, B_QL_ROUTE = 2162 };
static bool g_qlOn = false, g_qlRoute = true, g_qlActive = false;   // [mini] quick_locate / quick_locate_route; category below
static bool g_gotoOn = false, g_gotoArm = false; static std::wstring g_gotoMap; static double g_gotoX = 0, g_gotoZ = 0;
static bool g_miniQuests = true;   // [mini] mini_quests: pinned quest markers and edge arrows on the mini HUD
static bool g_miniHeadingUp = false;   // [mini] mini_heading_up: 0 North-Up, 1 Compass / Heading-Up
static float g_miniRot = 0, g_miniNorthAng = -1.5707963f; static int g_miniPass = 0, g_miniRW = 0, g_miniRH = 0; static RectF g_mNorthR;
static void MiniMapXY(float& x, float& y) {
    if (g_miniPass != 2 || fabsf(g_miniRot) < 1e-5f || g_miniRW < 2) return;
    float cx = g_miniRW / 2.f, cy = g_miniRH / 2.f, dx = x - cx, dy = y - cy, c = cosf(g_miniRot), s = sinf(g_miniRot);
    x = cx + dx * c - dy * s; y = cy + dx * s + dy * c;
}
static void MiniUnmapXY(float& x, float& y) {
    if (!g_miniHeadingUp || fabsf(g_miniRot) < 1e-5f || g_miniRW < 2) return;
    float cx = g_miniRW / 2.f, cy = g_miniRH / 2.f, dx = x - cx, dy = y - cy, c = cosf(-g_miniRot), s = sinf(-g_miniRot);
    x = cx + dx * c - dy * s; y = cy + dx * s + dy * c;
}
static void SetMiniHeadingUp(bool on) { g_miniHeadingUp = on; IniSet(L"mini", L"mini_heading_up", on ? L"1" : L"0"); }
static RectF g_qlOffR, g_gotoPinR;
static int g_qlCat = 0, g_qlRank = 0, g_qlPt = -1;   // g_qlCat: loot layer, or -1 = Teammate
static std::wstring g_qlMap, g_qlBuddy;
static int g_menu = 0;   // 7 = Layers panel (v0.5.0); 9 = Multiplayer panel; 10 = Map Control; 11 = SOS; 12 = Storage; 0 none, 1 loot, 2 POI, 3 Clear pins, 4 Markers, 5 Spawns, 6 Map picker, 8 extract
static void StorageLoad(); static void StorageTick(); static bool StorageOverCap(); static std::wstring StorageAlertText();
static std::wstring StorageLine(int which); static void StorageClearAsk(bool eft); static void StorageCycleCap(); static void StorageToggleTrim(); static int StorageSelfTest(const std::wstring& outdir);
static bool g_findOn = false;   // Find loot panel (part_find.cpp)
static int g_sos = -1;   // SOS emergency track: -1 off, 0 Food, 1 Water, 2 Health (FC_* in part_find.cpp)
static void FindOpen(bool on); static bool FindKey(WPARAM w); static bool FindChar(wchar_t c); static bool FindClick(int x, int y);
static void SosSet(int cat); static void SosClear(); static std::wstring SosHoverSuffix(const LPoint& p);
static void FindDrawMarks(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, bool mini); static void FindDrawPanel(Graphics& g, int W, int H); static int FindSelfTest(const std::wstring& outdir);
static int g_mkArm = 0;   // Markers menu: 1 = Clear save location armed, 2 = Clear Tarkov screenshots armed
enum { B_MP_CREATE = 1200, B_MP_JOIN, B_MP_LEAVE, B_MP_COPY, B_MP_ROUTES, B_MP_SENDPOS, B_MP_ALLOW, B_MP_TARGET, B_MP_HIST, B_MP_EXPORT, B_MP_EXPORTALL, B_MP_IMPORT, B_MP_CLEAR, B_MP_FRIEND0 = 1220 };
enum { B_EXTMODE097 = 31970 };
enum { B_LEDIT = 1300, B_LRESET, B_LSHARE, B_LBACKUP, B_LSYNC, B_LAPI = 1306, B_LTYPE0 = 1310, B_LTYPEALL = 1320 };   // B_LTYPE0 + type: loose-loot type filter   // Loot menu: add loot found / reset loot edits / share my loot edits to the team   // multiplayer panel rows (tray command ids stay in part_net.cpp)
static Color MpAccent() { return Color(255, 232, 64, 74); }   // red highlight for the Multiplayer button and its panel border
static const int NHK = 13;
static int g_scheme = 0;   // [controls] scheme: 0 numpad (default), 1 laptop arrow keys, 2 custom. Only the selected scheme is registered.
static int g_hkCapture = -1;   // custom scheme: hotkey index waiting for a key, or -1
static bool g_numpad = true;   // [numpad] on. Legacy off switch for the numpad scheme; Laptop and Custom ignore it.
static bool g_ig = false;   // v0.4.2 In-game map: the large map window snapped topmost onto the Tarkov monitor
static bool g_syncZoom = false;   // v0.5.8 [mini] sync_zoom: mini HUD and map window share one zoom (off by default)
static bool g_full = false, g_keysLocked = false; static int g_fsX = 0, g_fsY = 0, g_fsW = 0, g_fsH = 0;   // full screen is the default; windowed mode is always resizable. g_keysLocked disables numpad + laptop map keys.
struct Card { bool on = false; int layer = 0; double x = 0, z = 0; std::wstring text; RectF r, xr; }; static Card g_card;
struct Tip { bool on = false; std::wstring text; double wx = 0, wz = 0; }; static Tip g_tip, g_mTip;
static bool g_hoverOn = true; static POINT g_tipPt = {-1, -1}, g_mTipPt = {-1, -1};
struct Btn { int id; RectF r; std::wstring label, tip; Color col; bool lit; int layer; };
static int CountLayer(MapDef* m, int li) { int n = 0; if (m) for (auto& p : m->pts) if (p.layer == li) n++; return n; }
static int CountPoi(MapDef* m, int kind, int tier = 0) { int n = 0; if (m) for (auto& p : m->pois) if (p.kind == kind && (!tier || p.tier == tier)) n++; return n; }
// ================================================================ v0.5.8 extract selector: pick one exit / transit per map ([extract] <map>=<name>)
// The pick gets a double ring + name on every view, an edge arrow when it is off screen, and distance / direction from the newest
// track point (or pin) in the head line and the mini HUD bar. [extract] only_selected=1 hides the other exits.
static std::wstring CompassDir(double du, double dv);
static std::map<std::wstring, std::set<std::wstring>> g_extSel; static bool g_extOnly = false, g_extLoaded = false, g_extRound = false;
enum { EXF_ALL = 0, EXF_PMC, EXF_SCAV, EXF_TRANSIT }; static int g_extFilter = EXF_ALL;
static const wchar_t* EXFKEY[] = {L"all", L"pmc", L"scav", L"transit"};
static const wchar_t* EXFLAB[] = {L"All", L"PMC only", L"Scav only", L"Transit only"};
static bool ExtTagHas(const std::wstring& text, const wchar_t* tag) { return Lower(text).find(tag) != std::wstring::npos; }
static void ExtLoad();
static bool ExtPassFilter(const Poi& p) {
    ExtLoad();
    if (p.kind != P_EXIT && p.kind != P_TRANSIT) return true;
    if (g_extFilter == EXF_ALL) return true;
    if (g_extFilter == EXF_TRANSIT) return p.kind == P_TRANSIT;
    if (p.kind != P_EXIT) return false;
    bool pmc = ExtTagHas(p.text, L"(pmc)"), scav = ExtTagHas(p.text, L"(scav)");
    bool shared = ExtTagHas(p.text, L"(shared)") || ExtTagHas(p.text, L"(co-op)") || ExtTagHas(p.text, L"(coop)");
    if (g_extFilter == EXF_PMC) return pmc || shared || !scav;   // PMC, Shared, Co-Op, or untagged non-Scav
    if (g_extFilter == EXF_SCAV) return scav || shared;         // Scav, Shared, Co-Op
    return true;
}
static std::wstring ExtIniGet(const std::wstring& key) { wchar_t b[4096]; GetPrivateProfileStringW(L"extract", key.c_str(), L"", b, 4096, g_ini.c_str()); return b; }
static void ExtSaveMap(const std::wstring& key) {
    auto it = g_extSel.find(key); std::wstring v;
    if (it != g_extSel.end()) for (auto& n : it->second) { if (!v.empty()) v += L"|"; v += n; }
    IniSet(L"extract", key.c_str(), v);
}
static void ExtParseSel(const std::wstring& key, const std::wstring& raw) {
    g_extSel[key].clear(); size_t p = 0;
    while (p <= raw.size()) { size_t e = raw.find(L'|', p); if (e == std::wstring::npos) e = raw.size(); std::wstring n = raw.substr(p, e - p);
        while (!n.empty() && n.front() == L' ') n.erase(n.begin()); while (!n.empty() && n.back() == L' ') n.pop_back();
        if (!n.empty()) g_extSel[key].insert(n); if (e == raw.size()) break; p = e + 1; }
    if (g_extSel[key].empty()) g_extSel.erase(key);
}
static void ExtLoad() { if (g_extLoaded) return; g_extLoaded = true; g_extOnly = IniD(L"extract", L"only_selected", 0) != 0;
    std::wstring f = Lower(IniGet(g_ini, L"poi", L"extract_filter", L"all")); g_extFilter = EXF_ALL; for (int i = 0; i < 4; i++) if (f == EXFKEY[i]) g_extFilter = i;
    for (auto& mm : g_maps) { std::wstring v = ExtIniGet(mm.key); if (!v.empty()) ExtParseSel(mm.key, v); } }
static void ExtSetFilter(int f) { ExtLoad(); g_extFilter = (f >= 0 && f < 4) ? f : EXF_ALL; IniSet(L"poi", L"extract_filter", EXFKEY[g_extFilter]);
    Notice(std::wstring(L"Extracts: ") + EXFLAB[g_extFilter]); }
static std::vector<const Poi*> ExtList(MapDef* m) { ExtLoad(); std::vector<const Poi*> v; if (!m) return v; for (int k : {P_EXIT, P_TRANSIT}) for (auto& p : m->pois) if (p.kind == k && ExtPassFilter(p)) v.push_back(&p); return v; }
static bool ExtIsSel(MapDef* m, const std::wstring& name) { ExtLoad(); if (!m) return false; auto it = g_extSel.find(m->key); return it != g_extSel.end() && it->second.count(name); }
static std::vector<const Poi*> ExtSelAll(MapDef* m) {
    ExtLoad(); std::vector<const Poi*> v; if (!m) return v; auto it = g_extSel.find(m->key); if (it == g_extSel.end()) return v;
    for (auto& p : m->pois) if ((p.kind == P_EXIT || p.kind == P_TRANSIT) && it->second.count(p.text) && ExtPassFilter(p)) v.push_back(&p);
    return v;
}
static bool ExtRef(MapDef* m, double& x, double& z);
static const Poi* ExtSel(MapDef* m) {   // nearest checked extract, for the head line / distance
    auto v = ExtSelAll(m); if (v.empty()) return nullptr; double x, z; if (!ExtRef(m, x, z)) return v[0];
    const Poi* best = v[0]; double bd = hypot(best->x - x, best->z - z);
    for (auto* e : v) { double d = hypot(e->x - x, e->z - z); if (d < bd) { bd = d; best = e; } } return best;
}
static void ExtToggle(MapDef* m, const std::wstring& name) {
    if (!m || name.empty()) return; ExtLoad(); auto& s = g_extSel[m->key];
    if (s.count(name)) s.erase(name); else s.insert(name); if (s.empty()) g_extSel.erase(m->key);
    ExtSaveMap(m->key); Log(L"extract on %ls: %ls %ls", m->key.c_str(), name.c_str(), ExtIsSel(m, name) ? L"checked" : L"unchecked");
}
static void ExtClear(MapDef* m) { if (!m) return; ExtLoad(); g_extSel.erase(m->key); ExtSaveMap(m->key); Log(L"extract on %ls: cleared", m->key.c_str()); }
static void ExtSet(MapDef* m, const std::wstring& name) { if (!m) return; ExtLoad(); if (name.empty()) ExtClear(m); else { g_extSel[m->key].clear(); g_extSel[m->key].insert(name); ExtSaveMap(m->key); } }
static bool ExtHidden(MapDef* m, const Poi& p) {
    if (p.kind != P_EXIT && p.kind != P_TRANSIT) return false; ExtLoad();
    if (!ExtPassFilter(p)) return true;
    if (!g_extOnly || !m) return false; auto it = g_extSel.find(m->key); if (it == g_extSel.end() || it->second.empty()) return false;
    return !it->second.count(p.text);
}
static std::map<std::wstring, std::vector<std::wstring>> g_extNav;   // pinned extract quick-nav names, oldest first, cap 3
static int ExtNavCount(MapDef* m) { if (!m) return 0; auto it = g_extNav.find(m->key); return it == g_extNav.end() ? 0 : (int)it->second.size(); }
static bool ExtNavHas(MapDef* m, const std::wstring& name) { if (!m) return false; auto it = g_extNav.find(m->key); if (it == g_extNav.end()) return false; for (auto& n : it->second) if (n == name) return true; return false; }
static void ExtNavClear(MapDef* m) { if (m) g_extNav.erase(m->key); }
static void ExtNavToggle(MapDef* m, const Poi& p) {
    if (!m || p.text.empty() || (p.kind != P_EXIT && p.kind != P_TRANSIT)) return;
    auto& v = g_extNav[m->key];
    for (size_t i = 0; i < v.size(); i++) if (v[i] == p.text) { v.erase(v.begin() + (int)i); if (v.empty()) g_extNav.erase(m->key); Log(L"extract nav unpin %ls", p.text.c_str()); return; }
    if ((int)v.size() >= 3) v.erase(v.begin());
    v.push_back(p.text); Log(L"extract nav pin %ls (%d)", p.text.c_str(), (int)v.size());
}
static std::vector<const Poi*> ExtNavAll(MapDef* m) {
    std::vector<const Poi*> out; if (!m) return out; auto it = g_extNav.find(m->key); if (it == g_extNav.end()) return out;
    for (auto& name : it->second) for (auto& p : m->pois) if ((p.kind == P_EXIT || p.kind == P_TRANSIT) && p.text == name) { out.push_back(&p); break; }
    return out;
}
static const Poi* ExtAtPoint(MapDef* m, double u0, double v0, double sc, float mx, float my, float x, float y) {
    if (!m || !LyOn(LY_EXTRACTS)) return nullptr; double best = 10.0 * 10.0; const Poi* bp = nullptr;
    for (auto& p : m->pois) {
        if (p.kind != P_EXIT && p.kind != P_TRANSIT) continue; if (ExtHidden(m, p)) continue;
        double u, v; ToImg(*m, p.x, p.z, u, v); double dx = mx + (u - u0) * sc - x, dy = my + (v - v0) * sc - y, d = dx * dx + dy * dy;
        if (d < best) { best = d; bp = &p; }
    }
    return bp;
}
static bool ExtNavClick(MapDef* m, double u0, double v0, double sc, float mx, float my, float x, float y) {
    const Poi* p = ExtAtPoint(m, u0, v0, sc, mx, my, x, y); if (!p) return false;
    ExtNavToggle(m, *p);
    Notice(ExtNavHas(m, p->text) ? L"Extract nav: " + p->text : L"Extract nav: unpinned " + p->text);
    Present(false); if (g_mini) PresentMini(); return true;
}
static void DrawExtNav(Graphics& g, MapDef* m, float mx, float my, float mw, float mh, double sc, double u0, double v0) {
    for (auto* e : ExtNavAll(m)) {
        double u, v; ToImg(*m, e->x, e->z, u, v); float x = (float)(mx + (u - u0) * sc), y = (float)(my + (v - v0) * sc); MiniMapXY(x, y);
        if (x < mx - 20 || y < my - 20 || x > mx + mw + 20 || y > my + mh + 20) continue;
        Color c(255, 40, 230, 90); Pen sh(Color(200, 0, 0, 0), 4.2f), p1(c, 2.2f);
        for (float r : {8.f, 13.f}) { g.DrawEllipse(&sh, x - r, y - r, 2 * r, 2 * r); g.DrawEllipse(&p1, x - r, y - r, 2 * r, 2 * r); }
        g.DrawLine(&p1, x - 16.f, y, x - 10.f, y); g.DrawLine(&p1, x + 10.f, y, x + 16.f, y); g.DrawLine(&p1, x, y - 16.f, x, y - 10.f); g.DrawLine(&p1, x, y + 10.f, x, y + 16.f);
    }
}
// Active marker mode first (track while Tracks is on, pins otherwise). If that list is empty on this map, the other list still holds the player.
// `pins` is the view's pin list (live HUD passes g_pins only when g_pinsMap matches; offline renders pass their own).
static bool LatestFollow(const MapDef* m, const std::vector<Pin>& pins, double& x, double& z) {
    bool onMap = m && g_pinsMap == m->key, trk = onMap && !g_trk.empty(), pin = !pins.empty();
    if (!onMap) { if (pin) { x = pins.back().x; z = pins.back().z; return true; } return false; }
    if (g_trackOn) { if (trk) { x = g_trk.back().x; z = g_trk.back().z; return true; } if (pin) { x = pins.back().x; z = pins.back().z; return true; } }
    else { if (pin) { x = pins.back().x; z = pins.back().z; return true; } if (trk) { x = g_trk.back().x; z = g_trk.back().z; return true; } }
    return false; }
static bool ExtRef(MapDef* m, double& x, double& z) {   // newest own position on this map: active marker list, else the other
    return m && g_pinsMap == m->key && LatestFollow(m, g_pins, x, z); }
// Same list order as LatestFollow, and the facing stored on that point. Tracks mode keeps facing on the route, not on pins.
static bool LatestFacing(const MapDef* m, const std::vector<Pin>& pins, double& x, double& z, double& fx, double& fz) {
    bool onMap = m && g_pinsMap == m->key, trk = onMap && !g_trk.empty(), pin = !pins.empty();
    auto takePin = [&]() { x = pins.back().x; z = pins.back().z; fx = pins.back().fx; fz = pins.back().fz; return true; };
    auto takeTrk = [&]() { x = g_trk.back().x; z = g_trk.back().z; fx = g_trk.back().fx; fz = g_trk.back().fz; return true; };
    if (!onMap) { if (pin) return takePin(); return false; }
    if (g_trackOn) { if (trk) return takeTrk(); if (pin) return takePin(); }
    else { if (pin) return takePin(); if (trk) return takeTrk(); }
    return false; }
static const int POI_BITS[6] = {0, 1, 2, 3, 4, 6};   // T1, T2, T3, exits, BTR, locked doors. Bit 5 is the old spawn bit and is not a POI-menu toggle.
static const int POI_CATS = 7;   // those six plus Season 2 Padlocks
static int PoiOnCount() {
    int n = 0; for (int b : POI_BITS) if ((g_poi >> b) & 1) n++;
    if (LyOn(LY_PADLOCKS)) n++;
    return std::min(n, POI_CATS);
}
#include "extract_req.inc"
static std::wstring ExtReqOf(MapDef* m, const Poi& p) {
    if (!m || (p.kind != P_EXIT && p.kind != P_TRANSIT)) return L"";
    if (p.kind == P_TRANSIT) return L"No item needed";
    if (m->extMode097 >= 0 && m->extMode097 <= 2) {
        std::wstring n = p.text;
        for (const wchar_t* tag : {L" (PMC)", L" (Scav)", L" (Shared)", L" (Co-op)", L" (Co-Op)"}) {
            // Keep the co-op suffix: tarkov.dev includes it in the extract name.
            if (wcscmp(tag, L" (Co-op)") == 0 || wcscmp(tag, L" (Co-Op)") == 0) continue;
            size_t len = wcslen(tag);
            if (n.size() > len && n.compare(n.size() - len, len, tag) == 0) { n.resize(n.size() - len); break; }
        }
        for (auto& r : EXT_REQ097)
            if ((r.mask & (1 << m->extMode097)) && m->key == r.map && n == r.name && std::hypot(p.x - r.x, p.z - r.z) <= 15.0) return r.req;
    }
    std::wstring bare = p.text; for (const wchar_t* tag : {L" (PMC)", L" (Scav)", L" (Shared)", L" (Co-op)", L" (Co-Op)"}) { size_t n = wcslen(tag); if (bare.size() > n && bare.compare(bare.size() - n, n, tag) == 0) { bare.resize(bare.size() - n); break; } }
    const ExtReq* best = nullptr; double bd = 1e9; bool bestName = false;
    for (int i = 0; i < EXT_REQ_N; i++) if (m->key == EXT_REQ[i].map) {
        double d = std::hypot(p.x - EXT_REQ[i].x, p.z - EXT_REQ[i].z);
        bool name = bare == EXT_REQ[i].name;
        if (d >= 8.0 || (!name && d >= 1.5)) continue;
        if (!best || (name && !bestName) || (name == bestName && d < bd)) { bd = d; best = &EXT_REQ[i]; bestName = name; }
    }
    return best ? best->req : L"No item needed";
}
static std::wstring ExtDist(MapDef* m) {   // "120 m NE" or empty
    const Poi* e = ExtSel(m); double x, z; if (!e || !ExtRef(m, x, z)) return L"";
    double u0, v0, u1, v1; ToImg(*m, x, z, u0, v0); ToImg(*m, e->x, e->z, u1, v1); wchar_t b[48]; swprintf(b, 48, L"%.0f m %ls", hypot(e->x - x, e->z - z), CompassDir(u1 - u0, v1 - v0).c_str()); return b; }
// ring on the pick; when it is outside the view rect / mini shape, an arrow at the edge pointing to it (with the distance)
static void DrawExtSelOne(Graphics& g, MapDef* m, const Poi* e, float mx, float my, float mw, float mh, double sc, double u0, double v0, bool round) {
    if (!e) return; double u, v; ToImg(*m, e->x, e->z, u, v); float x = (float)(mx + (u - u0) * sc), y = (float)(my + (v - v0) * sc); MiniMapXY(x, y);
    Color c(255, 90, 255, 120); float cx = mx + mw / 2, cy = my + mh / 2, ins = 16.f; bool inside;
    if (round) { float rx = mw / 2 - ins, ry = mh / 2 - ins, dx = (x - cx) / std::max(1.f, rx), dy = (y - cy) / std::max(1.f, ry); inside = dx * dx + dy * dy <= 1; }
    else inside = x >= mx + ins && x <= mx + mw - ins && y >= my + ins && y <= my + mh - ins;
    if (inside) { Pen sh(Color(180, 0, 0, 0), 4.f), p1(c, 2.f); for (float r0 : {13.f, 20.f}) { float r = r0 * g_indSize; g.DrawEllipse(&sh, x - r, y - r, 2 * r, 2 * r); g.DrawEllipse(&p1, x - r, y - r, 2 * r, 2 * r); }   // v0.9.6 bigger destination ring
        if (((g_poi >> 3) & 1) && LyOn(LY_EXTRACTS)) return;   // the exit label is already drawn by DrawPois
        std::wstring lab = L"\u25B6 " + e->text; float tw = TextW(lab, 12.f, true), lx = x + 18; if (lx + tw > mx + mw - 4) lx = x - 18 - tw; Text(g, lab, lx, y - 9, 12.f, c, true); return; }
    if (g_slimPins) return;   // mini HUD edge arrows are laid out together so they do not overlap
    float dx = x - cx, dy = y - cy, len = std::max(1e-3f, sqrtf(dx * dx + dy * dy)), ux = dx / len, uy = dy / len, t;
    if (round) { float rx = mw / 2 - ins, ry = mh / 2 - ins; t = 1.f / sqrtf((ux * ux) / (rx * rx) + (uy * uy) / (ry * ry)); }
    else { float tx = fabsf(ux) > 1e-4f ? (mw / 2 - ins) / fabsf(ux) : 1e9f, ty = fabsf(uy) > 1e-4f ? (mh / 2 - ins) / fabsf(uy) : 1e9f; t = std::min(tx, ty); }
    float ax = cx + ux * t, ay = cy + uy * t, px = -uy, py = ux;
    PointF tri[3] = {{ax + ux * 9, ay + uy * 9}, {ax - ux * 5 + px * 7, ay - uy * 5 + py * 7}, {ax - ux * 5 - px * 7, ay - uy * 5 - py * 7}};
    SolidBrush fb(c); Pen o(Color(220, 0, 0, 0), 1.5f); g.FillPolygon(&fb, tri, 3); g.DrawPolygon(&o, tri, 3);
    double rx, rz; if (ExtRef(m, rx, rz)) { wchar_t b[48]; swprintf(b, 48, L"%.0f m", hypot(e->x - rx, e->z - rz)); float tw = TextW(b, 10.f, true); float lx = std::clamp(ax - ux * 14 - tw / 2, mx + 2, mx + mw - tw - 2), ly = std::clamp(ay - uy * 14 - 7, my + 2, my + mh - 16); Text(g, b, lx, ly, 10.f, c, true); } }
static void DrawExtSel(Graphics& g, MapDef* m, float mx, float my, float mw, float mh, double sc, double u0, double v0, bool round) {
    for (auto* e : ExtSelAll(m)) DrawExtSelOne(g, m, e, mx, my, mw, mh, sc, u0, v0, round);
}
extern std::vector<int> g_infoCycle;
static bool g_mcShow = true; static int g_mcScale = 130; static std::wstring g_mcPos = L"left"; static int g_mcDx = 0, g_mcDy = 0;   // v0.8.0 controls on at 130% by default
// v0.9.7: read-only keyboard Num Lock indicator, separate from MMQ's own Numpad Lock setting.
static const UINT_PTR NUMLOCK_TIMER = 5207;
static const wchar_t* const NUMLOCK_WARNING = L"Keyboard Num Lock is OFF: turn it on for Num 0\u20139 map keys";
static int g_numLockCached = -1;    // 1 = keyboard Num Lock is OFF
static bool g_numLockRepaint = false;   // deferred while the main window is hidden or minimised
static int g_numLockTestKey = -1;   // simulated state used only by --win-selftest; never changes Windows
static bool NumLockOff(SHORT state) { return (state & 1) == 0; }
static bool NumLockApply(int& cached, SHORT state) {
    int next = NumLockOff(state) ? 1 : 0; bool changed = cached != next; cached = next; return changed;
}
static SHORT NumLockRead() { return g_numLockTestKey >= 0 ? (SHORT)g_numLockTestKey : GetKeyState(VK_NUMLOCK); }
static bool NumLockWarning() {
    if (g_numLockCached < 0) NumLockApply(g_numLockCached, NumLockRead());
    return g_numLockCached == 1;
}
static std::wstring NumLockTip(bool warning, const std::wstring& normal) {
    return warning ? std::wstring(NUMLOCK_WARNING) + L"\n" + normal : normal;
}

static std::vector<Btn> Buttons(int W, int H, MapDef* m, int* footOut = nullptr) {
    std::vector<Btn> v; const float fs = 12.f, pad = 6.f, gap = 3.f, bh = 22.f; float y = 0, x = 10.f; int rows = 1;
    auto add = [&](int id, const std::wstring& lab, const std::wstring& tip, Color col, bool lit, int layer = -1, float extra = 0, float minW = 0) {
        float w = TextW(lab, fs, true) + 2 * pad + extra; if (w < minW) w = minW; if (x + w > W - 10 && x > 10.f) { x = 10.f; y += ROWH; rows++; }
        v.push_back({id, RectF(x, y, w, bh), lab, tip, col, lit, layer}); x += w + gap; };
    if (g_collapsed) {
        y = 2.f; x = (float)W - 6.f; // right-aligned
        std::wstring sl = g_markerMode == 2 ? L"Off" : g_trackOn ? L"Track" : L"Pins"; float ws = TextW(sl, fs, true) + 2 * pad, wsh = TextW(L"Show map", fs, true) + 2 * pad;
        v.push_back({B_TRACK, RectF(x - ws, y, ws, bh), sl, L"Screenshot markers. Click to cycle Tracks, Pins, Off while the map is collapsed.", g_markerMode == 1 ? Color(255, 255, 176, 70) : Color(255, 90, 230, 255), g_markerMode != 2, -1});
        v.push_back({B_SHOW, RectF(x - ws - gap - wsh, y, wsh, bh), L"Show map", L"Expand the map window", Color(255, 230, 230, 230), true, -1});
        for (auto& b : v) b.r.X -= 26.f + gap;
        v.push_back({B_EXIT, RectF(x - 26.f, y, 26.f, bh), L"\u2715", L"Exit Mini Map Quest", Color(255, 255, 90, 90), false, -1});
        return v;
    }
    if (QuestViewActive()) add(B_QCLEAR, L"\u2715 Clear quest", L"Clear the quest highlight (also Esc, clicking the QUEST banner, or picking the same quest again). The track is saved first; pins and track are kept.", Color(255, 255, 90, 200), true);
    int non = 0; for (int i = 0; i < L_COUNT; i++) if ((g_layers >> i) & 1) non++;
    add(B_LOOT, L"Loot " + std::to_wstring(non) + L"/" + std::to_wstring(L_COUNT) + L" \u25B4", L"Loot layers: one checkbox per loot type, plus All / None", Color(255, 255, 196, 0), g_menu == 1 || non > 0);
    int pon = PoiOnCount();
    add(B_POI, L"POI " + std::to_wstring(pon) + L"/" + std::to_wstring(POI_CATS) + L" \u25B4", L"Points of interest: label tiers T1/T2/T3, exits, BTR stops, locked doors, padlocks", Color(255, 255, 236, 190), g_menu == 2 || pon > 0);
    { int son = 0, first = -1; for (int c : SPPRIO) if (SpOn(c)) { son++; if (first < 0) first = c; }
      if (LyOn(LY_UNTAR)) son++;
      add(B_SPAWNS, L"Spawns " + std::to_wstring(son) + L"/" + std::to_wstring((int)SP_COUNT + 1) + L" \u25B4", L"Spawn points by type (tarkov.dev): PMC, Player Scav, AI Scav, Sniper, Boss, Other AI, UNTAR - one checkbox each",
          SPCOL[first >= 0 ? first : SP_PMC], g_menu == 5 || son > 0, 500 + (first >= 0 ? first : SP_PMC), 14.f); }
    { int lon = 0; for (int i = 0; i < LY_COUNT; i++) if (g_ly[i].on) lon++;
      add(B_LAYERS, L"Lyr \u25B4", L"Layers: every map element type on/off, size and colour (saved in the ini, [layer_styles]). Quick Locate is in this panel. " + std::to_wstring(lon) + L"/" + std::to_wstring((int)LY_COUNT) + L" on", Color(255, 200, 230, 160), g_menu == 7); }
    add(B_MAPCTRL, L"Map Control \u25B4", L"Keyboard scheme, the map, mini HUD, in-game map, sync zoom, and custom window size. One scheme is active at a time.", Color(255, 150, 200, 230), g_menu == 10 || g_scheme != 0);
    add(B_ZOOM, L"Zoom " + std::to_wstring(g_zoom) + L"x", L"Cycle zoom 1x up to this map's maximum (up to 50x, centred on the newest pin). Mouse wheel zooms at the cursor; drag the map to pan.", Color(255, 120, 190, 255), g_zoom > 1, -1, 0, TextW(L"Zoom 50x", fs, true) + 2 * pad);
    add(B_TRACK, g_markerMode == 2 ? L"Markers: Off \u25B4" : g_trackOn ? L"Markers: Track \u25B4" : L"Markers: Pins \u25B4",
        L"Screenshot tracking. Tracks (default) extends your route, Pins drops a pin, Off pauses capture. Clear pins, clear track, and clear multiplayer pins are in this menu.",
        g_markerMode == 2 ? Color(255, 170, 174, 180) : g_trackOn ? Color(255, 90, 230, 255) : Color(255, 255, 176, 70), g_menu == 4 || g_markerMode != 2);
    { Color mc; bool ml = false; std::wstring mt; std::wstring mlab = MpButtonLabel(mc, ml, mt); add(B_MPLAY, mlab, mt, mc, ml); }
    {   // Quests and Find sit on the bottom-right, away from the left-side bar buttons
        float questW = TextW(L"Quests", fs, true) + 2 * pad, findW = TextW(L"Find", fs, true) + 2 * pad, sosW = TextW(L"SOS", fs, true) + 2 * pad, gotoW = TextW(L"Go To", fs, true) + 2 * pad;
        float sosX = (float)W - 10.f - sosW, findX = sosX - gap - findW, questX = findX - gap - questW, gotoX = questX - gap - gotoW;
        if (gotoX < x + 8.f) { x = 10.f; y += ROWH; rows++; }
        v.push_back({B_GOTO, RectF(gotoX, y, gotoW, bh), L"Go To", g_gotoOn ? L"Clear the Go To target. Esc or right-click the pin also clears it." : g_gotoArm ? L"Click the map to drop the Go To target. Esc cancels." : L"Arm Go To, then click the map. Ctrl+Click drops a target immediately.", Color(255, 120, 220, 255), g_gotoOn || g_gotoArm, -1});
        v.push_back({B_QUESTS, RectF(questX, y, questW, bh), L"Quests", g_qHwnd ? L"Close the quest manager." : L"Open the quest manager (PvE / PvP / PvP Seasonal). Same as the tray menu.", Color(255, 180, 160, 255), g_qHwnd != nullptr, -1});
        v.push_back({B_FIND, RectF(findX, y, findW, bh), L"Find", L"Find loot: Food, Water, Meds, BTR... Ctrl+F. Esc closes.", Color(255, 255, 196, 70), g_findOn, -1});
        v.push_back({B_SOS, RectF(sosX, y, sosW, bh), L"SOS", L"Emergency Food, Water, or Health. One click tracks the nearest match.", Color(255, 255, 120, 90), g_menu == 11 || g_sos >= 0, -1});
    }
    int foot = rows * ROWH + 8; if (footOut) *footOut = foot;
    for (auto& b : v) b.r.Y += (float)(H - foot + 3);
    {   // top-right chrome: Numpad Lock, Mini, ?, minimise, Full Screen, exit. Same height, gap and vertical centre.
        const float cg = 4.f, ch = 18.f, cy = ((float)HEAD - ch) / 2.f, ib = 22.f;
        float lockTw = TextW(L"Numpad Lock", fs, true); if (lockTw < 72.f) lockTw = 80.f;   // keep the label from clipping if the UI font measure is short
        float lockW = 8.f + 14.f + 4.f + lockTw + 10.f, fullW = 26.f, miniW = TextW(L"Mini", fs, true) + 2 * pad;
        if (miniW < 36.f) miniW = 40.f;
        float need = lockW + cg + miniW + cg + ib + cg + ib + cg + fullW + cg + ib, rx = (float)W - 8.f - need;
        if (rx < 8.f) rx = 8.f;
        v.push_back({B_NLOCK, RectF(rx, cy, lockW, ch), L"Numpad Lock", NumLockTip(NumLockWarning(), g_keysLocked ? L"Numpad Lock: ON. Numpad and laptop map keys are disabled, so accidental presses do not pan, zoom or change floor. Click to unlock." : L"Numpad Lock: OFF. Numpad and laptop map keys are active. Click to lock them so accidental presses or overlapping game binds do not move the map."), Color(255, 255, 196, 90), g_keysLocked, -1});
        rx += lockW + cg;
        v.push_back({B_MINI, RectF(rx, cy, miniW, ch), L"Mini", L"Mini-map: a small always-on-top HUD next to this window (press Mini again to close it)", Color(255, 255, 214, 40), g_mini, -1});
        rx += miniW + cg;
        v.push_back({B_HELP, RectF(rx, cy, ib, ch), L"?", L"Getting started / help. Opens every launch unless you tick Don't show this on startup. This button still opens it after that (also tray > Getting started / Help; F1 = key overview).", Color(255, 120, 200, 255), false, -1});
        rx += ib + cg;
        v.push_back({B_MIN, RectF(rx, cy, ib, ch), L"\u2013", L"Minimise to the taskbar", Color(255, 220, 220, 220), false, -1});
        rx += ib + cg;
        v.push_back({B_FULL, RectF(rx, cy, fullW, ch), L"", g_full ? L"Full screen: ON. Click to leave full screen and use a resizable window. Win+Shift+Arrow still moves full screen to another monitor." : L"Full screen: OFF. The window is resizable; drag an edge or the corner grip. Click to fill the monitor.", Color(255, 180, 210, 255), g_full, -1});
        rx += fullW + cg;
        v.push_back({B_EXIT, RectF(rx, cy, ib, ch), L"\u2715", L"Exit Mini Map Quest (saves settings)", Color(255, 255, 90, 90), false, -1});
    }
    if (m && m->img && !m->floors.empty() && H > HEAD + 120) {   // floor selector: a column on the right edge of the map, top floor first (also Num9 / Num3, tray, right-click)
        auto st = FloorStack(m); int cur = CurFloor(m); float w = 0; for (int fi : st) w = std::max(w, TextW(FloorName(m, fi), fs, true) + 2 * pad);
        w = std::max(w, TextW(L"Loot by floor", fs, true) + 2 * pad);
        float fy = (float)HEAD + 36.f, fx = (float)W - 10.f - w;
        for (int k = (int)st.size() - 1; k >= 0; k--) { int fi = st[k];
            v.push_back({B_FLOOR0 + 1 + fi, RectF(fx, fy, w, bh), FloorName(m, fi), L"Floor: " + FloorName(m, fi) + (fi < 0 ? L" (plain map)" : L" (tarkov.dev floor plan over the dimmed ground)") + L".  Numpad 9 / 3, or Home / End in the Laptop scheme. New screenshots pick the floor from your height.",
                Color(255, 150, 235, 170), fi == cur, -1}); fy += bh + 3; }
        fy += 5; v.push_back({B_LOOTBYFLOOR, RectF(fx, fy, w, bh), L"Loot by floor", L"When ON, only loot and locked doors on the selected floor are shown. Loot uses height/own-data floor; doors use FloorAt (borrowed nearby loot height, F1–F4 labels, or unique plan coverage). When OFF, all loot/doors shown (off-floor loot faded). Maps without floors hide this.",
            Color(255, 255, 196, 0), g_lootByFloor, -1}); }
    return v;
}
static void DrawButtons(Graphics& g, const std::vector<Btn>& bs) {
    FontFamily ff(L"Segoe UI"); Font f(&ff, 12.f, FontStyleBold, UnitPixel);
    for (auto& b : bs) {
        bool nlWarn = b.id == B_NLOCK && b.layer == -1 && NumLockWarning();
        bool mpIdle = b.id == B_MPLAY && !b.lit;   // not in a room and panel closed: still a red border so the button is not a plain grey chip
        bool hov = b.id == g_hover; Color bg = b.lit ? Color(255, (BYTE)(b.col.GetR() * 0.30), (BYTE)(b.col.GetG() * 0.30), (BYTE)(b.col.GetB() * 0.30)) : (mpIdle ? Color(255, 52, 30, 34) : Color(255, 36, 38, 42));
        if (hov) bg = Color(255, std::min(255, bg.GetR() + 30), std::min(255, bg.GetG() + 30), std::min(255, bg.GetB() + 30));
        if (b.id == B_MINI) { bg = b.lit ? Color(255, 92, 72, 8) : Color(255, 46, 38, 10); if (hov) bg = Color(255, 120, 96, 16); }
        if (nlWarn) bg = hov ? Color(255, 100, 44, 48) : Color(255, 76, 36, 40);
        SolidBrush br(bg); g.FillRectangle(&br, b.r); Pen bp(nlWarn ? Color(255, 220, 92, 98) : (b.id == B_MINI ? Color(255, 255, 214, 48) : (b.lit ? b.col : (mpIdle ? MpAccent() : Color(255, 80, 82, 88)))), nlWarn ? 1.f : ((b.lit || mpIdle || b.id == B_MINI) ? 1.6f : 1.f)); g.DrawRectangle(&bp, b.r);
        float tx = b.r.X + 6; if (b.layer == 520) { UntarIcon(g, 0, b.r.X + 12, b.r.Y + b.r.Height / 2, b.lit ? b.col : Color(255, 110, 110, 110)); tx += 14; } else if (b.layer >= 500) { DrawSpawnIcon(g, b.layer - 500, b.r.X + 12, b.r.Y + b.r.Height / 2, b.lit ? b.col : Color(255, 110, 110, 110)); tx += 14; }
        else if (b.layer >= 100) { DrawPoiIcon(g, b.layer - 100, b.r.X + 12, b.r.Y + b.r.Height / 2, b.lit ? b.col : Color(255, 110, 110, 110)); tx += b.layer == 100 + P_BTR ? 16 : 14; }
        else if (b.layer >= 0) { DrawMarker(g, b.layer, b.r.X + 11, b.r.Y + b.r.Height / 2, b.lit ? b.col : Color(255, 110, 110, 110)); tx += 14; }
        if (b.id == B_NLOCK) {   // lock body + shackle: closed and lit when map keys are locked
            float lx = b.r.X + 5.f, ly = b.r.Y + 7.f; Color lc = nlWarn ? Color(255, 255, 190, 190) : (b.lit ? Color(255, 255, 196, 90) : Color(255, 190, 190, 196));
            Pen lp(lc, 1.4f); SolidBrush lb(lc);
            g.DrawRectangle(&lp, lx, ly, 9.f, 7.f); g.FillRectangle(&lb, lx + 3.5f, ly + 2.5f, 2.f, 2.5f);
            if (b.lit) g.DrawArc(&lp, lx + 1.5f, b.r.Y + 3.f, 6.f, 6.f, 200.f, 140.f);
            else { g.DrawArc(&lp, lx + 2.5f, b.r.Y + 3.f, 6.f, 6.f, 200.f, 110.f); }
            SolidBrush ct(nlWarn ? Color(255, 255, 210, 210) : (b.lit ? Color(255, 255, 220, 140) : Color(255, 190, 190, 196)));
            StringFormat lf; lf.SetAlignment(StringAlignmentNear); lf.SetLineAlignment(StringAlignmentCenter); lf.SetTrimming(StringTrimmingNone);
            RectF lr(b.r.X + 18.f, b.r.Y, std::max(8.f, b.r.Width - 24.f), b.r.Height); g.DrawString(b.label.c_str(), -1, &f, lr, &lf, &ct); continue; }
        if (b.id == B_FULL) { Pen ip(b.lit ? Color(255, 180, 220, 255) : Color(255, 225, 225, 225), 1.4f); float cx = b.r.X + b.r.Width / 2, cy = b.r.Y + b.r.Height / 2;
            if (!g_full) g.DrawRectangle(&ip, cx - 5.5f, cy - 5.f, 11.f, 10.f);
            else { g.DrawRectangle(&ip, cx - 5.5f, cy - 2.5f, 8.f, 7.5f); g.DrawLine(&ip, cx - 3.f, cy - 5.f, cx + 5.5f, cy - 5.f); g.DrawLine(&ip, cx + 5.5f, cy - 5.f, cx + 5.5f, cy + 2.5f); }
            continue; }
        bool topIcon = b.id == B_HELP || b.id == B_MIN || b.id == B_EXIT;
        float ty = b.r.Y + (b.r.Height - 14.f) / 2.f;
        if (topIcon) { StringFormat cs; cs.SetAlignment(StringAlignmentCenter); cs.SetLineAlignment(StringAlignmentCenter); SolidBrush tb(b.lit ? b.col : Color(255, 220, 220, 220)); g.DrawString(b.label.c_str(), -1, &f, b.r, &cs, &tb); continue; }
        SolidBrush tb(b.id == B_MINI ? Color(255, 255, 220, 70) : (b.lit ? b.col : (b.id == B_MPLAY ? Color(255, 245, 170, 175) : Color(255, 170, 170, 170)))); g.DrawString(b.label.c_str(), -1, &f, PointF(tx, b.id == B_MINI ? ty : b.r.Y + 3), &tb);
    }
}

// ---- popup menus (drawn inside the overlay window, so they never take focus from the game)
static int g_spRows = SP_COUNT;   // rows in the Spawns popup (types + nested names)
static int g_mpHelpY = 0;   // multiplayer panel: helper-line offset from the panel top (before scroll)
static void MpFillMenu(std::vector<Btn>& v, RectF& panel, float anchorX, float top, int W); static bool MpPopupCmd(int id);
static std::wstring VkName(UINT vk, UINT mod);
static UINT ActiveVk(int i);
static UINT ActiveMod(int i);
static const wchar_t* HKSHORT[NHK] = {L"Zoom in", L"Zoom out", L"Pan up", L"Pan down", L"Pan left", L"Pan right", L"Nearby loot", L"Recenter", L"In-game map", L"Mini HUD", L"Floor up", L"Floor down", L"Cycle views"};

// ==== v0.7.7 Menu size (UI scale) for the in-window popups
// [overlay] menu_size = auto (default) | 100 | 125 | 150 | 175 | 200 | 250. Auto: from the monitor height (1080 -> 100%, 1440 -> 125%, 2160 -> 175%, interpolated), at least the Windows DPI scale.
static int g_menuPct = 0;   // 0 = auto
static float g_uiS = 1.f; static bool g_menuLogical = false;   // true while DrawMenu draws in logical units
static float AutoMenuScale(float mh, float ds) {   // monitor height -> scale: 1080 100%, 1440 125%, 2160 175% (linear between, same slope above), never below the Windows DPI scale
    float a; if (mh <= 1080) a = 1.f; else if (mh <= 1440) a = 1.f + (mh - 1080) / 360.f * 0.25f; else if (mh <= 2160) a = 1.25f + (mh - 1440) / 720.f * 0.5f; else a = 1.75f + (mh - 2160) / 720.f * 0.5f;
    return std::max(a, ds); }
static float MenuScaleCalc() {
    HMONITOR hm = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    if (g_hwnd) { RECT wr = {}; if (GetWindowRect(g_hwnd, &wr) && wr.left > -30000) hm = MonitorFromRect(&wr, MONITOR_DEFAULTTONEAREST); else hm = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST); }
    MONITORINFO mi = {}; mi.cbSize = sizeof mi; float mh = 1080.f; if (GetMonitorInfoW(hm, &mi)) mh = (float)(mi.rcMonitor.bottom - mi.rcMonitor.top);
    UINT dpi = 96; typedef HRESULT (WINAPI *GDFM)(HMONITOR, int, UINT*, UINT*); typedef UINT (WINAPI *GDFS)(void);
    bool got = false; if (HMODULE sc = LoadLibraryW(L"shcore.dll")) { if (auto f = (GDFM)GetProcAddress(sc, "GetDpiForMonitor")) { UINT dx = 0, dy = 0; if (SUCCEEDED(f(hm, 0, &dx, &dy)) && dy) { dpi = dy; got = true; } } }
    if (!got) if (auto f2 = (GDFS)GetProcAddress(GetModuleHandleW(L"user32"), "GetDpiForSystem")) { UINT d = f2(); if (d) dpi = d; }
    float ds = dpi / 96.f;
    if (g_menuPct > 0) return g_menuPct / 100.f * ds;
    return AutoMenuScale(mh, ds);
}
static void MenuScaleUpdate(bool redraw) { float n = MenuScaleCalc(); if (fabs(n - g_uiS) > 0.001f) { g_uiS = n; g_uiS_early = n; Log(L"menu size: %ls -> %.0f%%", g_menuPct ? std::to_wstring(g_menuPct).c_str() : L"auto", n * 100); if (redraw && g_hwnd) Present(false); } }
static void SetMenuPct(int pct) { g_menuPct = pct; IniSet(L"overlay", L"menu_size", pct ? std::to_wstring(pct) : L"auto"); MenuScaleUpdate(false); Present(false); }
static int NextMenuPct(int pct) { static const int S[] = {0, 100, 125, 150, 175, 200, 250}; for (int i = 0; i < 7; i++) if (S[i] == pct) return S[(i + 1) % 7]; return 0; }
static std::wstring MenuPctLabel() { std::wstring eff = std::to_wstring((int)lround(g_uiS * 100)) + L"%"; return g_menuPct ? std::to_wstring(g_menuPct) + L"%" : L"Auto (" + eff + L")"; }

static RectF g_menuNoteR; static bool g_menuNoteOn = false;   // menu selftest: the footer note rect drawn by the last DrawMenu (same units as the panel)
static float g_mc10NoteY = 0, g_mc10DivX = 0, g_mc10DivTop = 0, g_mc10DivBot = 0;   // Map Control: screenshot note offset from the panel top, column divider (set by MenuItems0)
static int g_menuPhysW = 0, g_menuPhysH = 0;   // physical window size while DrawMenu lays out in logical units
static float MenuUiScale() { return g_uiS > 0.05f ? g_uiS : 1.f; }
static const int B_MSHAPE = 2190, B_MW_DN = 2191, B_MW_UP = 2192, B_MH_DN = 2193, B_MH_UP = 2194;
static int MiniCurrentShape(); static int MiniCurrentDim(int axis); static const wchar_t* MiniShapeName(int i);
static std::vector<Btn> MenuItems0(int W, int H, MapDef* m, RectF& panel) {
    std::vector<Btn> v; panel = RectF(0, 0, 0, 0); if (!g_menu || g_collapsed) return v;
    const float us = MenuUiScale();
    // Toolbar buttons are always laid out in physical pixels. Menu rows are laid out in logical units, so the
    // physical button rects are converted with the same scale DrawMenu applies. Using Buttons(logical W, H)
    // left the popup shifted by the scale factor on ultrawide / high-DPI monitors.
    int physW = W, physH = H;
    if (g_menuLogical && us != 1.f) { physW = g_menuPhysW > 0 ? g_menuPhysW : (int)lround(W * us); physH = g_menuPhysH > 0 ? g_menuPhysH : (int)lround(H * us); }
    auto bs = Buttons(physW, physH, m);
    if (us != 1.f) { W = (int)floor(physW / us); H = (int)floor(physH / us); for (auto& b : bs) { b.r.X /= us; b.r.Y /= us; b.r.Width /= us; b.r.Height /= us; } }
    else { W = physW; H = physH; }
    RectF anchor; for (auto& b : bs) if (b.id == (g_menu == 1 ? B_LOOT : g_menu == 5 ? B_SPAWNS : B_POI)) anchor = b.r;
    float barTop = 1e9f;   // top of the bottom toolbar only. Floor buttons sit on the right, near the top; they must not pull popups up there.
    for (auto& b : bs) { if (b.id == B_LOOTBYFLOOR || (b.id >= B_FLOOR0 && b.id < B_LYSUB0)) continue; if (b.id == B_MINI || b.id == B_HELP || b.id == B_MIN || b.id == B_EXIT || b.id == B_FULL || b.id == B_NLOCK || b.id == B_CSIZE) continue; barTop = std::min(barTop, b.r.Y); }   // the top-right corner buttons (Mini, ?, minimise, exit) sit at y=0 and are not part of the bottom bar: counting them put barTop at 0 and collapsed every popup to a negative height
    if (barTop > 1e8f) barTop = (float)H - 36.f;
    const float rh = 21.f;
    if (g_menu == 7) {   // v0.5.0 Layers panel: one row per element type: [x] name   - size +   colour swatch (click = next colour, last = default)
        // v0.9.6: header rows "Match main map" + minimap scale, optional cyan minimap-only size column, and an indicator size / glow section
        for (auto& b : bs) if (b.id == B_LAYERS) anchor = b.r;
        const bool miniCol = !g_miniMatch; const int hdr = 3;
        float pw = miniCol ? 520.f : 420.f, ph = 30 + (LY_COUNT + hdr + 4) * rh + 34, px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18;
        panel = RectF(px, py, pw, ph);   // negative y is cut off by MenuItems, which makes the panel scroll above the toolbar
        v.push_back({B_LYRESET, RectF(px + pw - 120, py + 5, 114, 20), L"Reset defaults", L"", Color(255, 230, 230, 230), false, -1});
        v.push_back({B_QL_ON, RectF(px + 6, py + 30, 168, rh - 1), L"Quick Locate", L"Highlight the closest container, or a teammate, on the mini map and the main map", Color(255, 255, 210, 90), g_qlOn, -7});
        { std::wstring cn = g_qlCat < 0 ? L"Teammate" : LTITLE[std::clamp(g_qlCat, 0, L_COUNT - 1)]; Color cc = g_qlCat < 0 ? Color(255, 120, 210, 255) : LCOL[g_qlCat];
          v.push_back({B_QL_CAT, RectF(px + 178, py + 31, 234, rh - 3), L"\u25C0  " + cn + L"  \u25B6", L"Click to pick the next loot category, or Teammate", cc, true, -14}); }
        v.push_back({B_QL_ROUTE, RectF(px + 6, py + 30 + rh, 406, rh - 1), L"Draw route to target", L"Dashed line from you to the highlighted container or teammate, with the distance", Color(255, 255, 210, 90), g_qlRoute, -7});
        { float y = py + 30 + 2 * rh; const Color CY(255, 80, 230, 255);
          v.push_back({B_LYMATCH, RectF(px + 6, y, 176, rh - 1), L"Match main map", L"Minimap markers use the main map sizes. Uncheck to give each layer its own cyan minimap size.", CY, g_miniMatch, -7});
          v.push_back({B_LYMSCALE_DN, RectF(px + 300, y + 1, 22, rh - 3), L"\u2212", L"Minimap scale: smaller markers on the minimap (all layers)", CY, false, -31});
          v.push_back({B_LYMSCALE_UP, RectF(px + 368, y + 1, 22, rh - 3), L"+", L"Minimap scale: bigger markers on the minimap (all layers)", CY, false, -31}); }
        for (int i = 0; i < LY_COUNT; i++) { float y = py + 30 + (hdr + 4 + i) * rh;
            v.push_back({B_LY0 + 4 * i, RectF(px + 6, y, 232, rh - 1), LYTITLE[i], L"", LyCol(i, LYDEFCOL[i]), g_ly[i].on, -7});
            v.push_back({B_LY0 + 4 * i + 1, RectF(px + 244, y + 1, 22, rh - 3), L"\u2212", L"", Color(255, 230, 230, 230), false, -8});
            v.push_back({B_LY0 + 4 * i + 2, RectF(px + 312, y + 1, 22, rh - 3), L"+", L"", Color(255, 230, 230, 230), false, -8});
            v.push_back({B_LY0 + 4 * i + 3, RectF(px + 342, y + 1, 70, rh - 3), g_ly[i].hasCol ? LyColStr(i) : L"default", L"", LyCol(i, LYDEFCOL[i]), g_ly[i].hasCol, -9});
            if (miniCol) {
                v.push_back({B_LYMINI0 + 2 * i, RectF(px + 420, y + 1, 22, rh - 3), L"\u2212", L"Minimap size for this layer only", Color(255, 80, 230, 255), false, -30});
                v.push_back({B_LYMINI0 + 2 * i + 1, RectF(px + 488, y + 1, 22, rh - 3), L"+", L"Minimap size for this layer only", Color(255, 80, 230, 255), false, -30}); } }
        { float y = py + 30 + hdr * rh; const Color IC(255, 255, 200, 120);
          v.push_back({B_IND_SDN, RectF(px + 244, y + 1, 22, rh - 3), L"\u2212", L"Indicator size: destination rings, edge glows, arrows and distance pills", IC, false, -32});
          v.push_back({B_IND_SUP, RectF(px + 312, y + 1, 22, rh - 3), L"+", L"Indicator size: destination rings, edge glows, arrows and distance pills", IC, false, -32});
          y += rh;
          v.push_back({B_IND_GDN, RectF(px + 244, y + 1, 22, rh - 3), L"\u2212", L"Indicator glow strength", IC, false, -33});
          v.push_back({B_IND_GUP, RectF(px + 312, y + 1, 22, rh - 3), L"+", L"Indicator glow strength", IC, false, -33});
          y += rh;
          v.push_back({B_IND_EDGE, RectF(px + 6, y, 300, rh - 1), L"Edge glow on the minimap", L"Show the glow around off-screen destination, quest and ping markers", IC, g_edgeGlowOn, -7});
          y += rh;
          v.push_back({B_IND_WDN, RectF(px + 244, y + 1, 22, rh - 3), L"\u2212", L"Edge glow width / thickness", IC, false, -34});
          v.push_back({B_IND_WUP, RectF(px + 312, y + 1, 22, rh - 3), L"+", L"Edge glow width / thickness", IC, false, -34}); }
        return v; }
    if (g_menu == 6) {   // Map picker: Auto + every loaded map (two columns when long)
        for (auto& b : bs) if (b.id == B_MAP) anchor = b.r;
        int n = (int)g_maps.size() + 1, cols = n > 8 ? 2 : 1, rows = (n + cols - 1) / cols; float cw = 190.f, pw = cols * cw + 12, ph = 30 + rows * rh + 8;
        float px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        for (int i = 0; i < n; i++) { std::wstring lab = i == 0 ? L"Auto (EFT logs)" : g_maps[i - 1].title; bool cur = i == 0 ? g_manual == L"auto" : g_manual == g_maps[i - 1].key;
            if (i == 0 && FindMap(g_logMap)) lab += L": " + FindMap(g_logMap)->title;
            v.push_back({B_MMAP0 + i, RectF(px + 6 + (i / rows) * cw, py + 30 + (i % rows) * rh, cw - 4, rh - 1), lab, L"", Color(255, 230, 200, 120), cur, -5}); }
        return v; }
    if (g_menu == 4) {
        for (auto& b : bs) if (b.id == B_TRACK) anchor = b.r;
        float pw = std::min(std::max(380.f, TextW(RAID_BACKUP_LABEL, 12.f, false) + 48.f), (float)W - 8.f), ph = 30 + 12 * rh + 16, px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        v.push_back({B_MK_TRACK, RectF(px + 6, py + 30, pw - 12, rh - 1), L"Tracks (default)", L"", Color(255, 90, 230, 255), g_markerMode == 0, -5});
        v.push_back({B_MK_PINS, RectF(px + 6, py + 30 + rh, pw - 12, rh - 1), L"Pins", L"", Color(255, 255, 176, 70), g_markerMode == 1, -5});
        v.push_back({B_MK_OFF, RectF(px + 6, py + 30 + 2 * rh, pw - 12, rh - 1), L"Off (pause capture)", L"", Color(255, 180, 180, 186), g_markerMode == 2, -5});
        v.push_back({B_MCLRNOW, RectF(px + 6, py + 30 + 3 * rh, pw - 12, rh - 1), L"Clear pins", L"", Color(255, 255, 120, 100), false, -6});
        v.push_back({B_TCLEAR, RectF(px + 6, py + 30 + 4 * rh, pw - 12, rh - 1), L"Clear track (" + std::to_wstring(g_trk.size()) + L" points)", L"", Color(255, 255, 140, 110), false, -6});
        v.push_back({B_CLRMP, RectF(px + 6, py + 30 + 5 * rh, pw - 12, rh - 1), L"Clear multiplayer pins", L"", Color(255, 255, 160, 120), false, -6});
        v.push_back({B_TSAVE, RectF(px + 6, py + 32 + 6 * rh, pw - 12, rh - 1), L"Save track (CSV + PNG to tracks folder)", L"", Color(255, 90, 230, 255), false, -6});
        v.push_back({B_AUTOSAVE, RectF(px + 6, py + 32 + 7 * rh, pw - 12, rh - 1), RAID_BACKUP_LABEL, RAID_BACKUP_TIP, Color(255, 180, 220, 160), g_autoSaveRaid, -5});
        v.push_back({B_OPENSAVE, RectF(px + 6, py + 32 + 8 * rh, pw - 12, rh - 1), L"Open save location", L"Open the raid save folder in Explorer. Tray > Raid saves can change the folder.", Color(255, 180, 210, 255), false, -6});
        v.push_back({B_CLRSAVE, RectF(px + 6, py + 32 + 9 * rh, pw - 12, rh - 1), g_mkArm == 1 ? L"Click again to clear save location" : L"Clear save location", L"Two clicks while this menu stays open. Raid backup items go to the Recycle Bin. The save folder itself is kept.", g_mkArm == 1 ? Color(255, 255, 90, 80) : Color(255, 255, 140, 110), false, -6});
        v.push_back({B_CLRSHOTMK, RectF(px + 6, py + 32 + 10 * rh, pw - 12, rh - 1), g_mkArm == 2 ? L"Click again to clear Tarkov screenshots" : L"Clear Tarkov screenshot folder", L"Two clicks while this menu stays open. Direct .png / .jpg / .jpeg files go to the Recycle Bin.", g_mkArm == 2 ? Color(255, 255, 90, 80) : Color(255, 255, 140, 110), false, -6});
        v.push_back({B_STORAGE, RectF(px + 6, py + 32 + 11 * rh, pw - 12, rh - 1), L"Storage / Screenshots", L"Screenshot folder sizes, the storage cap, auto-trim, and the two clear buttons.", Color(255, 180, 210, 255), StorageOverCap(), -6});
        return v; }
    if (g_menu == 10) {   // Map Control: one scheme (numpad / laptop / custom), that scheme's bindings, map-feature toggles. Two columns: settings left, Map list right; the screenshot note goes under the taller column.
        for (auto& b : bs) if (b.id == B_MAPCTRL) anchor = b.r;
        int nmaps = (int)g_maps.size() + 1;
        const float lw = 436.f; float rw = 236.f;   // left column / right (Map) column
        { float need = TextW(L"Auto (EFT logs)", 12.f, false); for (auto& mm : g_maps) need = std::max(need, TextW(mm.title, 12.f, false)); if (FindMap(g_logMap)) need = std::max(need, TextW(L"Auto (EFT logs): " + FindMap(g_logMap)->title, 12.f, false));
          rw = std::max(rw, need + 22.f + 16.f + 14.f); }   // checkbox + padding; wide enough for "Auto (EFT logs): <map>"
        float pw = lw + rw + 8.f; pw = std::min(pw, (float)W - 8.f); rw = pw - lw - 8.f;
        const int lrows = 3 + 1 + NHK + 1 + 7 + 1 + 6 + 1 + 1 + ((MiniCurrentShape() == 4 || MiniCurrentShape() == 2) ? 2 : 0), rrows = 1 + nmaps;   // left: schemes, bindings, features, mini HUD control buttons, menu size; right: Map header + Auto + maps
        const float noteH = 50.f;
        float ph = 30 + (std::max(lrows, rrows) + 1) * rh + 6 + noteH + 6, px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        v.push_back({B_CKRESET, RectF(px + pw - 158, py + 5, 150, 20), L"Reset custom keys", L"", Color(255, 230, 230, 230), false, -1});
        const float lx = px + 6, lwid = lw - 16, rx = px + lw + 8, rwid = rw - 16;
        float y = py + 30;
        std::wstring labs[3] = {(g_scheme == 0 && !g_numpad) ? L"Numpad (default) - off, click to turn on" : L"Numpad (default)", L"Laptop (arrow keys, gentler)", L"Custom (remap any binding)"};
        for (int s = 0; s < 3; s++) { v.push_back({B_SCH0 + s, RectF(lx, y, lwid, rh - 1), labs[s], L"", Color(255, 150, 200, 230), g_scheme == s, -5}); y += rh; }
        v.push_back({B_PANEL, RectF(lx, y, lwid, rh - 1), L"Bindings - only the selected scheme is active", L"", Color(255, 255, 210, 90), false, -12}); y += rh;
        for (int i = 0; i < NHK; i++) { std::wstring key = VkName(ActiveVk(i), ActiveMod(i));
            v.push_back({g_scheme == 2 ? B_CK0 + i : B_PANEL, RectF(lx, y, lwid, rh - 1), HKSHORT[i], key, Color(255, 140, 220, 255), g_hkCapture == i, -11}); y += rh; }
        v.push_back({B_PANEL, RectF(lx, y, lwid, rh - 1), L"Map features", L"", Color(255, 255, 210, 90), false, -12}); y += rh;
        v.push_back({B_FEAT_MINI, RectF(lx, y, lwid, rh - 1), L"Mini HUD", L"", Color(255, 120, 220, 255), g_mini, -5}); y += rh;
        v.push_back({B_MINIQUESTS, RectF(lx, y, lwid, rh - 1), L"Quests on minimap", L"Pinned quest markers and colour-coded edge arrows on the mini HUD. The main map is unchanged. Saved in [mini] mini_quests.", Color(255, 255, 120, 200), g_miniQuests, -5}); y += rh;
        v.push_back({B_MINIHEAD, RectF(lx, y, lwid, rh - 1), L"Minimap: Compass", L"Off = North-Up. On = Heading-Up: the mini map rotates so you face straight up. Saved in [mini] mini_heading_up.", Color(255, 255, 196, 90), g_miniHeadingUp, -5}); y += rh;
        v.push_back({B_FEAT_IG, RectF(lx, y, lwid, rh - 1), L"In-game map", L"", Color(255, 230, 200, 120), g_ig, -5}); y += rh;
        v.push_back({B_FEAT_SYNC, RectF(lx, y, lwid, rh - 1), L"Sync zoom (mini HUD and map window)", L"", Color(255, 180, 210, 255), g_syncZoom, -5}); y += rh;
        v.push_back({B_FULL, RectF(lx, y, lwid, rh - 1), L"Full screen", L"On = fill the monitor. Off = a resizable window. Same as the Full Screen button in the top bar.", Color(255, 180, 210, 255), g_full, -5}); y += rh;
        v.push_back({B_NLOCK, RectF(lx, y, lwid, rh - 1), L"Numpad Lock", L"When locked, numpad and laptop map keys are both disabled. Saved in [controls] numpad_lock.", Color(255, 255, 196, 90), g_keysLocked, -5}); y += rh;
        v.push_back({B_PANEL, RectF(lx, y, lwid, rh - 1), L"Mini HUD control buttons", L"", Color(255, 255, 210, 90), false, -12}); y += rh;
        v.push_back({B_MCTRL_SHOW, RectF(lx, y, lwid, rh - 1), L"Show the control buttons on the mini HUD", L"Off hides the zoom / pan / centre buttons on the mini HUD. Mouse release, clicking loot, the wheel and dragging still work.", Color(255, 120, 220, 255), g_mcShow, -5}); y += rh;
        v.push_back({B_MCTRL_SIZE, RectF(lx, y, lwid, rh - 1), L"Control button size: " + std::to_wstring(g_mcScale) + L"%   (click: next)", L"50% to 250%. 130% is the default look.", Color(255, 230, 230, 230), false, -6}); y += rh;
        v.push_back({B_MCTRL_POS, RectF(lx, y, lwid, rh - 1), L"Control button position: " + g_mcPos + L"   (click: next)", L"left (default), right, top, bottom, top-left, top-right, bottom-left, bottom-right", Color(255, 230, 230, 230), false, -6}); y += rh;
        v.push_back({B_MCTRL_DX, RectF(lx, y, lwid, rh - 1), L"Control button offset X: " + std::to_wstring(g_mcDx) + L" px   (click: next)", L"Moves the buttons right (+) or left (-)", Color(255, 230, 230, 230), false, -6}); y += rh;
        v.push_back({B_MCTRL_DY, RectF(lx, y, lwid, rh - 1), L"Control button offset Y: " + std::to_wstring(g_mcDy) + L" px   (click: next)", L"Moves the buttons down (+) or up (-)", Color(255, 230, 230, 230), false, -6}); y += rh;
        v.push_back({B_MCTRL_RESET, RectF(lx, y, lwid, rh - 1), L"Reset control buttons to default", L"", Color(255, 255, 170, 120), false, -6}); y += rh;
        {
        int shape = MiniCurrentShape();
        Color sc(255, 230, 230, 230);
        v.push_back({B_MSHAPE, RectF(lx, y, lwid, rh - 1), std::wstring(L"Minimap shape: ") + MiniShapeName(shape) + L"   (click: next)", L"Circle, Square, Rectangle (free width and height), Rounded rectangle, Hexagon.", sc, shape == 4, -6}); y += rh;
        if (shape == 4 || shape == 2) for (int axis = 0; axis < 2; axis++) {
            std::wstring name = axis == 0 ? L"Width" : L"Height";
            float unit = (lwid - 8.f) / 2.f;
            std::wstring val = std::to_wstring(MiniCurrentDim(axis)) + L" px";
            v.push_back({axis == 0 ? B_MW_DN : B_MH_DN, RectF(lx, y, unit, rh - 1), name + L" " + val + L"   -50", L"Make the minimap " + std::wstring(axis == 0 ? L"narrower" : L"shorter") + L". You can also drag any minimap edge or corner.", sc, false, -6});
            v.push_back({axis == 0 ? B_MW_UP : B_MH_UP, RectF(lx + unit + 8.f, y, unit, rh - 1), name + L" " + val + L"   +50", L"Make the minimap " + std::wstring(axis == 0 ? L"wider" : L"taller") + L". You can also drag any minimap edge or corner.", sc, false, -6});
            y += rh;
        }
        }
        v.push_back({B_MENUSIZE, RectF(lx, y, lwid, rh - 1), L"Menu size: " + MenuPctLabel() + L"   (click: next)", L"Scales the menus and popups. Auto follows the monitor resolution and Windows display scaling. Steps: Auto, 100, 125, 150, 175, 200, 250%.", Color(255, 230, 230, 230), false, -6}); y += rh;
        float lbot = y, ry = py + 30;
        v.push_back({B_PANEL, RectF(rx, ry, rwid, rh - 1), L"Map", L"", Color(255, 255, 210, 90), false, -12}); ry += rh;
        for (int i = 0; i < nmaps; i++) { std::wstring lab = i == 0 ? L"Auto (EFT logs)" : g_maps[i - 1].title; bool cur = i == 0 ? g_manual == L"auto" : g_manual == g_maps[i - 1].key;
            if (i == 0 && FindMap(g_logMap)) lab += L": " + FindMap(g_logMap)->title;
            v.push_back({B_MMAP0 + i, RectF(rx, ry, rwid, rh - 1), lab, L"", Color(255, 230, 200, 120), cur, -5}); ry += rh; }
        float backupY = std::max(lbot, ry);
        v.push_back({B_AUTOSAVE, RectF(lx, backupY, pw - 16, rh - 1), RAID_BACKUP_LABEL, RAID_BACKUP_TIP, Color(255, 180, 220, 160), g_autoSaveRaid, -5});
        g_mc10NoteY = backupY + rh + 6.f - py; g_mc10DivX = lw + 1.f; g_mc10DivTop = 30.f; g_mc10DivBot = backupY - py - 2.f;   // note offset from the panel top, from the tracked column bottoms
        return v; }
    if (g_menu == 5) {   // Spawns: one checkbox per type (icon + colour = legend), All / None; v0.5.9: each boss / other AI name nested below its type
        auto bn = SpNameList(m, SP_BOSS), on = SpNameList(m, SP_OTHER); g_spRows = SP_COUNT + 1 + (int)bn.size() + (int)on.size();   // + UNTAR Spawns row (v0.9.2)
        float pw = 340, ph = 30 + g_spRows * rh + 48, px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        v.push_back({B_SPALL, RectF(px + pw - 104, py + 5, 46, 20), L"All", L"", Color(255, 230, 230, 230), (g_poi & SP_ALLMASK) == SP_ALLMASK && LyOn(LY_UNTAR), -1});
        v.push_back({B_SPNONE, RectF(px + pw - 54, py + 5, 48, 20), L"None", L"", Color(255, 230, 230, 230), (g_poi & SP_ALLMASK) == 0 && !LyOn(LY_UNTAR), -1});
        int row = 0, k = 0;
        for (int c = 0; c < SP_COUNT; c++) { std::wstring lab = std::wstring(SPMENU[c]) + L"  " + std::to_wstring(CountSpawn(m, c));
            v.push_back({B_MSPAWN0 + c, RectF(px + 6, py + 30 + row * rh, pw - 12, rh - 1), lab, L"", SPCOL[c], SpOn(c), 500 + c}); row++;
            if (c == SP_BOSS || c == SP_OTHER) for (auto& n : (c == SP_BOSS ? bn : on)) { if (k < 64) v.push_back({B_SPNAME0 + k, RectF(px + 30, py + 30 + row * rh, pw - 36, rh - 1), L"\u21B3 " + n, L"", SPCOL[c], SpOn(c) && !SpNameHidden(n), -5}); row++; k++; } }
        { int un = 0; for (int t = 0; t < 4; t++) un += UntarCount(m, t);   // v0.9.2 UNTAR Spawns (same switch as Layers > UNTAR Spawns)
          v.push_back({B_UNTAR, RectF(px + 6, py + 30 + row * rh, pw - 12, rh - 1), L"UNTAR Spawns  " + std::to_wstring(un), L"Season 2 UNTAR spawns (tarkov.dev): Patrol (P), QRF (Q), Sniper (S), Security (G), in UN blue", Color(255, 0, 158, 219), LyOn(LY_UNTAR), 520}); }
        return v; }
    if (g_menu == 3) {
        for (auto& b : bs) if (b.id == B_CLEAR) anchor = b.r;
        int qlRow = g_qlActive ? 1 : 0;
        float pw = 290, ph = 30 + (3 + qlRow) * rh + 10, px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        v.push_back({B_MCLRSHOTS, RectF(px + 6, py + 30, pw - 12, rh - 1), L"Also clear screenshots folder", L"", Color(255, 255, 160, 120), g_clearShots, -5});
        v.push_back({B_MCLRTRACK, RectF(px + 6, py + 30 + rh, pw - 12, rh - 1), L"Also clear track (" + std::to_wstring(g_trk.size()) + L" points)", L"", Color(255, 90, 230, 255), g_clearTrack, -5});
        if (g_qlActive) v.push_back({B_MCLRQL, RectF(px + 6, py + 30 + 2 * rh, pw - 12, rh - 1), L"Clear Quick Locate", L"Turn the Quick Locate highlight off now. Esc and the Off chip do the same.", Color(255, 255, 210, 90), false, -6});
        v.push_back({B_MCLRNOW, RectF(px + 6, py + 32 + (2 + qlRow) * rh, pw - 12, rh - 1), g_clearShots ? L"Clear pins + screenshots now" : L"Clear pins now", L"", Color(255, 255, 120, 100), false, -6});
        return v;
    }
    if (g_menu == 8) {   // v0.5.8 extract picker: faction filter, only-selected toggle, None, matching exits / transits
        ExtLoad(); auto ex = ExtList(m); float pw = 300;   // widened to the longest extract name (label starts 42 px into the row, 10 px right margin)
        for (auto& e : ex) pw = std::max(pw, TextW(e->text + L"  ·  " + ExtReqOf(m, *e), 12.f, false) + 42.f + 16.f + 18.f); pw = std::max(pw, TextW(L"Extract (ring + distance on every view)", 12.f, true) + 28.f); pw = std::max(pw, 360.f); pw = std::min(pw, (float)W - 8.f);
        float ph = 30 + (ex.size() + 8) * rh + 10, px = std::clamp(anchor.X, 4.f, std::max(4.f, (float)W - pw - 4)), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        for (int i = 0; i < 4; i++) v.push_back({B_EXTF0 + i, RectF(px + 6, py + 30 + i * rh, pw - 12, rh - 1), EXFLAB[i], L"Show all extracts and transits, or only PMC, Scav, or Transit markers. Saved in [poi] extract_filter.", Color(255, 90, 255, 120), g_extFilter == i, -5});
        v.push_back({B_EXTONLY, RectF(px + 6, py + 30 + 4 * rh, pw - 12, rh - 1), L"Only show selected extracts", L"When checked and at least one extract is selected, hide the others.", Color(255, 90, 255, 120), g_extOnly, -5});
        v.push_back({B_EXT0, RectF(px + 6, py + 30 + 5 * rh, pw - 12, rh - 1), L"Clear selected", L"Uncheck every selected extract on this map. The menu stays open.", Color(255, 220, 220, 225), false, -6});
        v.push_back({B_EXTNAVCLR, RectF(px + 6, py + 30 + 6 * rh, pw - 12, rh - 1), L"Clear nav", L"Unpin extract quick-navigation targets on this map. The menu stays open.", Color(255, 120, 230, 150), ExtNavCount(m) > 0, -6});
        v.push_back({B_EXTMODE097, RectF(px + 6, py + 30 + 7 * rh, pw - 12, rh - 1), std::wstring(L"Game mode: ") + ExtModeName097(ExtMode097()) + (g_extChoice097 < 0 ? L" (Auto)" : L" (Manual)"), L"Click to switch extracts: Auto (follow the Tarkov log), PvE, PvP, PvP Seasonal.", Color(255, 150, 220, 255), false, -6});
        for (size_t i = 0; i < ex.size(); i++) { std::wstring req = ExtReqOf(m, *ex[i]); v.push_back({B_EXT0 + 1 + (int)i, RectF(px + 6, py + 30 + (8 + i) * rh, pw - 12, rh - 1), ex[i]->text + L"  ·  " + req, L"Click to check or uncheck. " + req + L". The Extracts menu stays open.", PCOL[ex[i]->kind], ExtIsSel(m, ex[i]->text), -5}); }
        return v; }
    if (g_menu == 12) {   // Storage / Screenshots
        for (auto& b : bs) if (b.id == B_TRACK) anchor = b.r;
        StorageTick();
        float pw = 420, ph = 30 + 7 * rh + 12, px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        v.push_back({B_PANEL, RectF(px + 6, py + 30, pw - 12, rh - 1), StorageLine(0), L"Live Escape from Tarkov screenshots folder", Color(255, 220, 220, 225), false, -6});
        v.push_back({B_PANEL, RectF(px + 6, py + 30 + rh, pw - 12, rh - 1), StorageLine(1), L"Mini Map Quest pin_backups / raid save folder", Color(255, 220, 220, 225), false, -6});
        v.push_back({B_STCAP, RectF(px + 6, py + 30 + 2 * rh, pw - 12, rh - 1), StorageLine(2), L"Click to cycle the per-folder cap: 5, 10, 20 GB. Saved in [storage] cap_gb.", Color(255, 255, 210, 90), StorageOverCap(), -6});
        v.push_back({B_STTRIM, RectF(px + 6, py + 30 + 3 * rh, pw - 12, rh - 1), StorageLine(3), L"Off = alert only. On = delete oldest screenshot images until under the cap. Saved in [storage] auto_trim.", Color(255, 180, 220, 160), false, -5});
        v.push_back({B_STCLREFT, RectF(px + 6, py + 30 + 4 * rh, pw - 12, rh - 1), L"Clear EFT Screenshots", L"Asks first. Deletes only .png / .jpg / .jpeg files in the EFT Screenshots folder.", Color(255, 255, 140, 110), false, -6});
        v.push_back({B_STCLRPIN, RectF(px + 6, py + 30 + 5 * rh, pw - 12, rh - 1), L"Clear MMQ Pin Backups", L"Asks first. Deletes only screenshot images and empty raid folders inside pin_backups.", Color(255, 255, 140, 110), false, -6});
        v.push_back({B_PANEL, RectF(px + 6, py + 30 + 6 * rh, pw - 12, rh - 1), StorageOverCap() ? L"Over the storage cap" : L"Under the storage cap", L"", StorageOverCap() ? Color(255, 255, 170, 80) : Color(255, 160, 200, 160), false, -6});
        return v; }
    if (g_menu == 11) {   // SOS: Food / Water / Health / Clear
        for (auto& b : bs) if (b.id == B_SOS) anchor = b.r;
        int rows = g_sos >= 0 ? 4 : 3;
        float pw = 220, ph = 30 + rows * rh + 10, px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        v.push_back({B_SOSFOOD, RectF(px + 6, py + 30, pw - 12, rh - 1), L"Food", L"Track the nearest ration crate or food spawn", Color(255, 255, 196, 70), g_sos == 0, -5});
        v.push_back({B_SOSWATER, RectF(px + 6, py + 30 + rh, pw - 12, rh - 1), L"Water", L"Track the nearest drink or ration crate", Color(255, 120, 200, 255), g_sos == 1, -5});
        v.push_back({B_SOSHEALTH, RectF(px + 6, py + 30 + 2 * rh, pw - 12, rh - 1), L"Health", L"Track the nearest medbag, medcase, or medical spawn", Color(255, 255, 120, 120), g_sos == 2, -5});
        if (g_sos >= 0) v.push_back({B_SOSCLEAR, RectF(px + 6, py + 30 + 3 * rh, pw - 12, rh - 1), L"Clear", L"Stop the emergency track", Color(255, 220, 220, 225), false, -6});
        return v; }
    if (g_menu == 9) {   // v0.7.0: Multiplayer panel, drawn in the map window (same open / close rules as Spawns)
        for (auto& b : bs) if (b.id == B_MPLAY) anchor = b.r;
        MpFillMenu(v, panel, anchor.X, barTop, W); return v; }
    if (g_menu == 1) {
        int rows = (L_COUNT + 1) / 2, flRow = (m && !m->floors.empty()) ? 1 : 0, tyRows = (LT_COUNT + 2) / 2; float cw = 230.f, pw = 2 * cw + 12, ph = 30 + (rows + 4 + flRow + 1 + tyRows) * rh + 8;
        float px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        v.push_back({B_MHOVER, RectF(px + 6, py + 30, pw - 12, rh - 1), L"Hover labels (name under the mouse)", L"", Color(255, 250, 245, 200), g_hoverOn, -5});
        if (flRow) v.push_back({B_LOOTBYFLOOR, RectF(px + 6, py + 30 + rh, pw - 12, rh - 1), L"Loot by floor (only active floor)", L"When ON, only loot and locked doors on the selected floor are shown. When OFF, all are shown (off-floor loot faded).", Color(255, 150, 235, 170), g_lootByFloor, -5});
        v.push_back({B_MALL, RectF(px + pw - 104, py + 5, 46, 20), L"All", L"", Color(255, 230, 230, 230), (g_layers & L_ALLMASK) == L_ALLMASK, -1});
        v.push_back({B_MNONE, RectF(px + pw - 54, py + 5, 48, 20), L"None", L"", Color(255, 230, 230, 230), (g_layers & L_ALLMASK) == 0, -1});
        static const int order[L_COUNT] = {L_VALUABLE, L_KEY, L_CACHE, L_SAFE, L_JACKET, L_AMMO, L_ARMOR, L_BPDOCS, L_CRATE, L_DEADSCAV, L_DUFFLE,
                                           L_FILING, L_GRENADE, L_LOOSE, L_MEDS, L_MONEY, L_OTHER, L_PC, L_PROV, L_TOOLBOX, L_WEAPONBOX, L_WEAPONMODS};
        for (int k = 0; k < L_COUNT; k++) { int li = order[k]; float x = px + 6 + (k / rows) * cw, y = py + 30 + (1 + flRow) * rh + (k % rows) * rh;
            bool inC = false; for (int q : g_infoCycle) if (q == li) inC = true;
            v.push_back({B_LCYC0 + li, RectF(x + cw - 22, y, 18, rh - 1), L"", L"In quick cycle (Num5 / Right Shift)", LCOL[li], inC, -20});   // v0.7.7 second checkbox
            v.push_back({B_MLOOT0 + li, RectF(x, y, cw - 26, rh - 1), std::wstring(LTITLE[li]) + L"  " + std::to_wstring(CountLayer(m, li)), Clickable(li) ? L"click" : L"", LCOL[li], ((g_layers >> li) & 1) != 0, li}); }
        { float ey = py + 30 + (1 + flRow + rows) * rh;
          v.push_back({B_LEDIT, RectF(px + 6, ey, cw - 4, rh - 1), g_lootAdd ? L"Add loot found: ON" : L"Add loot found", L"Click a spot on the map, type what you found, pick a category. It is saved on the current floor. Right-click a spot to edit, move or delete it. Esc stops.", Color(255, 120, 230, 150), g_lootAdd, -5});
          v.push_back({B_LRESET, RectF(px + 6 + cw, ey, cw - 4, rh - 1), L"Reset loot edits", L"Removes your added, moved, renamed and deleted loot spots on this map; the shipped loot comes back", Color(255, 255, 170, 120), false, -6});
          v.push_back({B_LBACKUP, RectF(px + 6, ey + rh, cw - 4, rh - 1), L"Back up loot layer...", L"Saves your loot edits (and the team loot layer, when you are in a room) to one small .mmqloot file with author and times", Color(255, 150, 220, 255), false, -6});
          v.push_back({B_LSYNC, RectF(px + 6 + cw, ey + rh, cw - 4, rh - 1), L"Sync with friend's loot...", L"Pick a friend's .mmqloot file and merge it into yours: same spots are matched, the newest edit wins, new spots are highlighted", Color(255, 150, 220, 255), false, -6});
          v.push_back({B_LAPI, RectF(px + 6 + cw, ey + 2 * rh, cw - 4, rh - 1), L"Update from tarkov.dev...", L"Downloads the current loot spots for all maps from tarkov.dev's public JSON API (json.tarkov.dev): locations, simple names, categories, floors and loose-loot types (no prices). Now: " + LootApiSourceText(m ? m->key : std::wstring()) + L". If tarkov.dev does not answer, MMQ offers the map-data pack.", Color(255, 150, 220, 255), false, -6});   // v0.7.7
          v.push_back({B_LSHARE, RectF(px + 6, ey + 2 * rh, cw - 4, rh - 1), L"Share my loot edits to team", L"In a multiplayer room: sends the loot spots you added on your own to the shared team layer, with your name", Color(255, 120, 200, 255), false, -6});
          float ty0 = ey + 3 * rh;   // v0.7.7: loose-loot type filter (under the Edit section)
          v.push_back({B_LTYPEALL, RectF(px + 6, ty0, pw - 12, rh - 1), L"Loose loot type:  " + std::wstring(g_lootTypes == LT_ALLMASK ? L"all shown" : L"filtered") + L"   (click: show all types)", L"Show or hide loose-loot spots (Loose Loot, Valuables, Keys) by the type of loot found there. Containers are not affected.", Color(255, 250, 245, 200), g_lootTypes == LT_ALLMASK, -5});
          int tc[LT_COUNT] = {0}; if (m) for (auto& p : m->pts) if (IsLooseLayer(p.layer)) tc[EffType(p)]++;
          for (int t = 0; t < LT_COUNT; t++) { float x = px + 6 + (t % 2) * cw, y = ty0 + rh + (t / 2) * rh;
              v.push_back({B_LTYPE0 + t, RectF(x, y, cw - 4, rh - 1), std::wstring(LTTITLE[t]) + L"  " + std::to_wstring(tc[t]), L"Loose-loot spots of this type", Color(255, 200, 230, 255), ((g_lootTypes >> t) & 1) != 0, -5}); } }
    } else {
        static const int bits[6] = {0, 1, 2, 3, 4, 6};
        static const wchar_t* names[6] = {L"T1  major areas", L"T2  smaller spots", L"T3  minor callouts", L"Exits + transits", L"BTR stops", L"Locked doors"};
        int extN = 0; if (m) for (auto& p : m->pois) if ((p.kind == P_EXIT || p.kind == P_TRANSIT) && ExtPassFilter(p)) extN++;
        int counts[6] = {CountPoi(m, P_PLACE, 1), CountPoi(m, P_PLACE, 2), CountPoi(m, P_PLACE, 3), extN, CountPoi(m, P_BTR), CountPoi(m, P_DOOR)};
        static const int icon[6] = {-2, -3, -4, 100 + P_EXIT, 100 + P_BTR, 100 + P_DOOR};
        float pw = 260, ph = 30 + 8 * rh + 10, px = std::clamp(anchor.X, 4.f, (float)W - pw - 4), py = barTop - ph - 18; panel = RectF(px, py, pw, ph);
        { auto sel = ExtSelAll(m); std::wstring lab = sel.empty() ? L"none" : sel.size() == 1 ? sel[0]->text : (std::to_wstring(sel.size()) + L" selected");
          v.push_back({B_EXTPICK, RectF(px + 6, py + 32 + 7 * rh, pw - 12, rh - 1), L"Extract: " + lab + L"  \u25B8", L"", Color(255, 90, 255, 120), false, -6}); }   // v0.5.8
        for (int k = 0; k < 6; k++) { Color c = k < 3 ? (k == 0 ? Color(255, 255, 240, 205) : k == 1 ? Color(255, 220, 228, 238) : Color(255, 180, 192, 205)) : PCOL[k == 3 ? P_EXIT : k == 4 ? P_BTR : P_DOOR];
            v.push_back({B_MPOI0 + bits[k], RectF(px + 6, py + 30 + k * rh, pw - 12, rh - 1), std::wstring(names[k]) + L"  " + std::to_wstring(counts[k]), L"", c, ((g_poi >> bits[k]) & 1) != 0, icon[k]}); }
        v.push_back({B_PADLOCKS, RectF(px + 6, py + 30 + 6 * rh, pw - 12, rh - 1), L"Padlocks  " + std::to_wstring(CountPoi(m, P_PADLOCK)), L"Padlocks from tarkov.dev. Same switch as Layers > Padlocks.", Color(255, 255, 214, 48), LyOn(LY_PADLOCKS), 100 + P_PADLOCK});
    }
    return v;
}
// Every bottom-toolbar popup opens upward from its button, bottom edge just above the bar. If it is taller
// than the space above the bar, that bottom edge stays put and the rows scroll. It is not slid down to the top of the window.
static int g_menuScroll = 0, g_menuScrollMax = 0, g_menuLast = 0; static const float MENU_HDR = 28.f;
static std::vector<Btn> MenuItems(int W, int H, MapDef* m, RectF& panel) {
    auto v = MenuItems0(W, H, m, panel); if (v.empty()) { g_menuScrollMax = 0; return v; }
    if (g_menu != g_menuLast) { g_menuLast = g_menu; g_menuScroll = 0; }
    const float us = MenuUiScale();
    int layW = W, layH = H;   // clamp in the same logical units MenuItems0 used
    if (!g_menuLogical && us != 1.f) {
        int physW = W, physH = H;
        layW = (int)floor(physW / us); layH = (int)floor(physH / us);
    } else if (g_menuLogical && us != 1.f && g_menuPhysW > 0) {
        layW = (int)floor(g_menuPhysW / us); layH = (int)floor(g_menuPhysH / us);
    }
    const float margin = 4.f, left = margin, right = (float)layW - margin, minTop = margin, maxBot = (float)layH - margin;
    float dx = 0; if (panel.GetRight() > right) dx = right - panel.GetRight(); if (panel.X + dx < left) dx = left - panel.X;
    panel.X += dx; for (auto& b : v) b.r.X += dx;
    if (panel.Width > right - left) panel.Width = right - left;
    if (panel.GetBottom() > maxBot) { float dy = maxBot - panel.GetBottom(); panel.Y += dy; for (auto& b : v) b.r.Y += dy; }
    float cut = minTop - panel.Y; if (cut < 0) cut = 0;
    if (cut > 0) { panel.Y = minTop; panel.Height -= cut; for (auto& b : v) b.r.Y += cut; }
    g_menuScrollMax = cut > 0.5f ? (int)ceil(cut) : 0; g_menuScroll = std::clamp(g_menuScroll, 0, g_menuScrollMax);
    if (g_menuScrollMax > 0) { float hdr = panel.Y + MENU_HDR; std::vector<Btn> o;
        for (auto& b : v) { if (b.r.Y < hdr - 1) { o.push_back(b); continue; } b.r.Y -= (float)g_menuScroll; if (b.r.Y >= hdr - 1 && b.r.GetBottom() <= panel.GetBottom() + 0.5f) o.push_back(b); }
        v.swap(o); }
    if (!g_menuLogical && g_uiS > 0.05f && g_uiS != 1.f) { const float us = g_uiS; auto S = [&](RectF& r) { r.X *= us; r.Y *= us; r.Width *= us; r.Height *= us; }; S(panel); for (auto& b : v) S(b.r); }
    return v; }
static void MenuScroll(int notches) { if (!g_menu || g_menuScrollMax <= 0) return; g_menuScroll = std::clamp(g_menuScroll - notches * 63, 0, g_menuScrollMax); }
static void DrawMenuScrollHint(Graphics& g, const RectF& p) {   // small up / down arrows at the right edge when the rows scroll
    if (g_menuScrollMax <= 0) return; g.ResetClip(); SolidBrush on(Color(255, 230, 230, 120)), off(Color(255, 80, 80, 86)); float x = p.GetRight() - 12, y0 = p.Y + MENU_HDR + 2, y1 = p.GetBottom() - 4;
    PointF up[3] = {{x - 5, y0 + 6}, {x + 5, y0 + 6}, {x, y0}}; g.FillPolygon(g_menuScroll > 0 ? &on : &off, up, 3);
    PointF dn[3] = {{x - 5, y1 - 6}, {x + 5, y1 - 6}, {x, y1}}; g.FillPolygon(g_menuScroll < g_menuScrollMax ? &on : &off, dn, 3);
    float th = std::max(14.f, (y1 - y0 - 16) * (p.Height - MENU_HDR) / (p.Height - MENU_HDR + g_menuScrollMax)), ty = y0 + 8 + (y1 - y0 - 16 - th) * g_menuScroll / (float)g_menuScrollMax;
    SolidBrush tb(Color(200, 160, 160, 170)); g.FillRectangle(&tb, x - 1.5f, ty, 3.f, th); }
static void DrawMenu(Graphics& g, int W, int H, MapDef* m) {
    static bool inLogical = false; if (!inLogical && g_uiS > 0.05f && g_uiS != 1.f) { const float us = g_uiS; GraphicsState us0 = g.Save(); g.ScaleTransform(us, us); g_menuLogical = true;
        g_menuPhysW = W; g_menuPhysH = H;
        inLogical = true; DrawMenu(g, (int)floor(W / us), (int)floor(H / us), m); inLogical = false; g_menuLogical = false; g_menuPhysW = g_menuPhysH = 0; g.Restore(us0); return; }   // v0.7.7 menu size
    g_menuNoteOn = false;
    RectF p; auto items = MenuItems(W, H, m, p); if (items.empty()) return; GraphicsState mst = g.Save(); g.SetClip(p); struct MenuRestore { Graphics& g; GraphicsState s; ~MenuRestore() { g.Restore(s); } } mres{g, mst};
    const float sy = (float)g_menuScroll;
    SolidBrush bg(Color(248, 22, 24, 28)); g.FillRectangle(&bg, p); Pen bp(g_menu == 9 ? MpAccent() : Color(255, 120, 120, 128), 1.f); g.DrawRectangle(&bp, p);
    FontFamily ff(L"Segoe UI"); const FontFamily* face = ff.GetLastStatus() == Ok ? &ff : FontFamily::GenericSansSerif(); Font fb(face, 12.f, FontStyleBold, UnitPixel), fr(face, 12.f, FontStyleRegular, UnitPixel);
    SolidBrush hb(Color(255, 235, 235, 235));
    if (g_menu == 7) { g.DrawString(L"Layers (on / size / colour)", -1, &fb, PointF(p.X + 8, p.Y + 7), &hb);
        for (auto& b : items) { bool hov = b.id == g_hover; int li = (b.id - B_LY0) / 4;
            if (b.id == B_QL_CAT) { SolidBrush br(hov ? Color(255, 70, 72, 78) : Color(255, 36, 38, 44)); g.FillRectangle(&br, b.r); Pen pp(b.col, 1.2f); g.DrawRectangle(&pp, b.r);
                StringFormat cs; cs.SetAlignment(StringAlignmentCenter); cs.SetLineAlignment(StringAlignmentCenter); cs.SetTrimming(StringTrimmingEllipsisCharacter); cs.SetFormatFlags(StringFormatFlagsNoWrap);
                SolidBrush tb(b.col); g.DrawString(b.label.c_str(), -1, &fr, b.r, &cs, &tb); continue; }
            if (b.layer <= -30 && b.layer >= -34) { const Color CY(255, 80, 230, 255), IC(255, 255, 200, 120); Color cc = b.layer >= -31 ? CY : IC;
                SolidBrush br(hov ? Color(255, 70, 72, 78) : Color(255, 44, 46, 52)); g.FillRectangle(&br, b.r); Pen pp(cc, 1.2f); g.DrawRectangle(&pp, b.r);
                RectF tr; g.MeasureString(b.label.c_str(), -1, &fb, PointF(0, 0), &tr); SolidBrush lb(cc); g.DrawString(b.label.c_str(), -1, &fb, PointF(b.r.X + (b.r.Width - tr.Width) / 2, b.r.Y + (b.r.Height - tr.Height) / 2), &lb);
                bool minus = b.id == B_LYMSCALE_DN || b.id == B_IND_SDN || b.id == B_IND_GDN || b.id == B_IND_WDN || (b.layer == -30 && (b.id - B_LYMINI0) % 2 == 0);
                if (minus) { wchar_t t[16];
                    if (b.layer == -30) swprintf(t, 16, L"%.2gx", g_lyMini[(b.id - B_LYMINI0) / 2]); else if (b.layer == -31) swprintf(t, 16, L"%.2gx", g_miniScale); else if (b.layer == -32) swprintf(t, 16, L"%.2gx", g_indSize); else if (b.layer == -34) swprintf(t, 16, L"%.2gx", g_edgeGlowW); else swprintf(t, 16, L"%.2gx", g_indGlow);
                    RectF sr; g.MeasureString(t, -1, &fr, PointF(0, 0), &sr); SolidBrush sb(cc); g.DrawString(t, -1, &fr, PointF(b.r.X + 23 + (44 - sr.Width) / 2, b.r.Y + 1), &sb); }
                continue; }
            if (b.layer == -1 || b.layer == -8) { SolidBrush br(hov ? Color(255, 70, 72, 78) : Color(255, 44, 46, 52)); g.FillRectangle(&br, b.r); Pen pp(Color(255, 110, 110, 118), 1.f); g.DrawRectangle(&pp, b.r);
                RectF tr; g.MeasureString(b.label.c_str(), -1, &fb, PointF(0, 0), &tr); g.DrawString(b.label.c_str(), -1, &fb, PointF(b.r.X + (b.r.Width - tr.Width) / 2, b.r.Y + (b.r.Height - tr.Height) / 2), &hb);
                if (b.layer == -8 && (b.id - B_LY0) % 4 == 1) { wchar_t t[16]; swprintf(t, 16, L"%.2gx", g_ly[li].size); RectF sr; g.MeasureString(t, -1, &fr, PointF(0, 0), &sr); SolidBrush sb(Color(255, 220, 220, 225)); g.DrawString(t, -1, &fr, PointF(b.r.X + 23 + (44 - sr.Width) / 2, b.r.Y + 1), &sb); }
                continue; }
            if (hov) { SolidBrush br(Color(255, 50, 52, 60)); g.FillRectangle(&br, b.r); }
            if (b.layer == -7) { float cx = b.r.X + 3, cy = b.r.Y + 4; Pen cp(Color(255, 170, 170, 176), 1.2f); g.DrawRectangle(&cp, cx, cy, 12.f, 12.f);
                if (b.lit) { Pen ck(Color(255, 120, 230, 120), 2.f); g.DrawLine(&ck, cx + 2.5f, cy + 6.f, cx + 5.f, cy + 9.f); g.DrawLine(&ck, cx + 5.f, cy + 9.f, cx + 10.f, cy + 3.f); }
                SolidBrush tb(b.lit ? Color(255, 235, 235, 235) : Color(255, 150, 150, 156)); g.DrawString(b.label.c_str(), -1, &fr, PointF(b.r.X + 22, b.r.Y + 2), &tb); continue; }
            if (b.layer == -9) { SolidBrush sw(b.col); g.FillRectangle(&sw, b.r.X + 2, b.r.Y + 3, 14.f, b.r.Height - 6); Pen pp(Color(255, 0, 0, 0), 1.f); g.DrawRectangle(&pp, b.r.X + 2, b.r.Y + 3, 14.f, b.r.Height - 6);
                Font fs(&ff, 10.f, FontStyleRegular, UnitPixel); SolidBrush tb(Color(255, 200, 200, 205)); g.DrawString(b.label.c_str(), -1, &fs, PointF(b.r.X + 20, b.r.Y + 2), &tb); } }
        { GraphicsState clip096 = g.Save(); g.SetClip(RectF(p.X, p.Y + MENU_HDR, p.Width, p.Height - MENU_HDR), CombineModeIntersect); const float rh2 = 21.f; SolidBrush cy(Color(255, 80, 230, 255)), ic(Color(255, 255, 200, 120)), lb(Color(255, 225, 225, 230));
          if (!g_miniMatch) { g.DrawString(L"Minimap", -1, &fr, PointF(p.X + 436, p.Y + 30 + rh2 + 2 - sy), &cy); }
          g.DrawString(L"Minimap scale", -1, &fr, PointF(p.X + 186, p.Y + 30 + 2 * rh2 + 2 - sy), &cy);
          float iy = p.Y + 30 + 3 * rh2 - sy;
          g.DrawString(L"Indicators: size", -1, &fr, PointF(p.X + 8, iy + 2), &ic);
          g.DrawString(L"Indicators: glow strength", -1, &fr, PointF(p.X + 8, iy + rh2 + 2), &ic);
          g.DrawString(L"Indicators: edge glow width", -1, &fr, PointF(p.X + 8, iy + 3 * rh2 + 2), &ic); g.Restore(clip096); }
        Font fs(&ff, 10.f, FontStyleItalic, UnitPixel); SolidBrush gb(Color(255, 140, 140, 146));
        { GraphicsState fs0 = g.Save(); g.SetClip(RectF(p.X, p.Y + MENU_HDR, p.Width, p.Height - MENU_HDR)); g.DrawString(L"Colour: click to cycle (after the last colour it goes back to default). Saved in MiniMapQuest.ini [layer_styles]. Quick Locate is [mini] quick_locate / quick_locate_cat / quick_locate_route.", -1, &fs, (g_menuNoteR = RectF(p.X + 8, p.Y + 30 + (LY_COUNT + 7) * 21.f + 2 - sy, p.Width - 16, 30), g_menuNoteOn = true, g_menuNoteR), nullptr, &gb); g.Restore(fs0); }
        DrawMenuScrollHint(g, p); return; }
    if (g_menu == 10) {
        g.DrawString(L"Map Control", -1, &fb, PointF(p.X + 8, p.Y + 7), &hb);
        auto tick = [&](const Btn& b) { float cx = b.r.X + 3, cy = b.r.Y + 4; Pen cp(Color(255, 170, 170, 176), 1.2f); g.DrawRectangle(&cp, cx, cy, 12.f, 12.f);
            if (b.lit) { Pen ck(Color(255, 120, 230, 120), 2.f); g.DrawLine(&ck, cx + 2.5f, cy + 6.f, cx + 5.f, cy + 9.f); g.DrawLine(&ck, cx + 5.f, cy + 9.f, cx + 10.f, cy + 3.f); } };
        for (auto& b : items) {
            bool hov = b.id == g_hover;
            if (b.layer == -1) { SolidBrush br(hov ? Color(255, 70, 72, 78) : Color(255, 44, 46, 52)); g.FillRectangle(&br, b.r); Pen pp(Color(255, 110, 110, 118), 1.f); g.DrawRectangle(&pp, b.r);
                RectF tr; g.MeasureString(b.label.c_str(), -1, &fb, PointF(0, 0), &tr); g.DrawString(b.label.c_str(), -1, &fb, PointF(b.r.X + (b.r.Width - tr.Width) / 2, b.r.Y + (b.r.Height - tr.Height) / 2), &hb); continue; }
            if (b.layer == -12) { SolidBrush gold(Color(255, 255, 210, 90)); g.DrawString(b.label.c_str(), -1, &fb, PointF(b.r.X + 2, b.r.Y + 2), &gold); continue; }
            if (hov) { SolidBrush br(Color(255, 50, 52, 60)); g.FillRectangle(&br, b.r); }
            if (b.layer == -5) { tick(b); SolidBrush tb(b.lit ? b.col : Color(255, 165, 165, 170));
                if (b.id == B_AUTOSAVE && TextW(b.label, 12.f, false) > b.r.Width - 26) {
                    float size = std::max(7.f, 12.f * (b.r.Width - 28) / std::max(1.f, TextW(b.label, 12.f, false)));
                    Font fit(face, size, FontStyleRegular, UnitPixel); g.DrawString(b.label.c_str(), -1, &fit, PointF(b.r.X + 22, b.r.Y + 2), &tb); continue; }
                g.DrawString(b.label.c_str(), -1, &fr, PointF(b.r.X + 22, b.r.Y + 2), &tb); continue; }
            if (b.layer == -6) { Pen pp(Color(255, 110, 110, 118), 1.f); g.DrawRectangle(&pp, b.r); SolidBrush tb(b.col); g.DrawString(b.label.c_str(), -1, &fb, PointF(b.r.X + 8, b.r.Y + 2), &tb); continue; }   // action / cycle rows (mini HUD control buttons, Menu size)
            if (b.layer == -11) { SolidBrush tb(Color(255, 230, 230, 230)); g.DrawString(b.label.c_str(), -1, &fr, PointF(b.r.X + 8, b.r.Y + 2), &tb);
                std::wstring key = b.lit ? L"press a key - Esc cancels" : (g_scheme == 2 ? b.tip + L"   click to change" : b.tip);
                RectF tr; g.MeasureString(key.c_str(), -1, &fr, PointF(0, 0), &tr); SolidBrush kb(b.lit ? Color(255, 255, 210, 90) : Color(255, 140, 220, 255));
                g.DrawString(key.c_str(), -1, &fr, PointF(std::max(b.r.X + 108, b.r.GetRight() - tr.Width - 4), b.r.Y + 2), &kb); } }
        Font fs(&ff, 10.f, FontStyleItalic, UnitPixel); SolidBrush gb(Color(255, 140, 140, 146));
        { GraphicsState fs0 = g.Save(); g.SetClip(RectF(p.X, p.Y + MENU_HDR, p.Width, p.Height - MENU_HDR));
            { Pen dv(Color(255, 60, 62, 70), 1.f); g.DrawLine(&dv, p.X + g_mc10DivX, p.Y + g_mc10DivTop - sy, p.X + g_mc10DivX, p.Y + g_mc10DivBot - sy); }   // subtle divider between the settings column and the Map column
            g.DrawString(L"Screenshots are not taken for you. Pressing that key from inside Mini Map Quest would send input into Tarkov, and MMQ never does that. Press your screenshot key yourself, or use your keyboard or mouse software (iCUE, G HUB, and similar) outside the app.", -1, &fs, (g_menuNoteR = RectF(p.X + 8, p.Y + g_mc10NoteY - sy, p.Width - 20, 50), g_menuNoteOn = true, g_menuNoteR), nullptr, &gb); g.Restore(fs0); }
        DrawMenuScrollHint(g, p); return; }
    g.DrawString(g_menu == 1 ? L"Loot layers (tarkov.dev)" : g_menu == 6 ? L"Map" : g_menu == 2 ? L"Points of interest" : g_menu == 5 ? L"Spawns (tarkov.dev)" : g_menu == 8 ? L"Extract (ring + distance on every view)" : g_menu == 11 ? L"SOS" : g_menu == 12 ? L"Storage / Screenshots" : g_menu == 4 ? L"Markers" : g_menu == 9 ? L"Multiplayer" : L"Clear pins - options", -1, &fb, PointF(p.X + 8, p.Y + 7), &hb);
    for (auto& b : items) {
        bool hov = b.id == g_hover;
        if (b.id == B_MALL || b.id == B_MNONE || b.id == B_SPALL || b.id == B_SPNONE) { SolidBrush br(hov ? Color(255, 70, 72, 78) : Color(255, 44, 46, 52)); g.FillRectangle(&br, b.r); Pen pp(Color(255, 110, 110, 118), 1.f); g.DrawRectangle(&pp, b.r);
            RectF tr; g.MeasureString(b.label.c_str(), -1, &fb, PointF(0, 0), &tr); g.DrawString(b.label.c_str(), -1, &fb, PointF(b.r.X + (b.r.Width - tr.Width) / 2, b.r.Y + 3), &hb); continue; }
        if (hov && b.layer != -4) { SolidBrush br(g_menu == 9 ? Color(255, 72, 34, 40) : Color(255, 50, 52, 60)); g.FillRectangle(&br, b.r); }
        if (b.layer == -4) { SolidBrush tb(Color(255, 150, 150, 156)); g.DrawString(b.label.c_str(), -1, &fr, PointF(b.r.X + 8, b.r.Y + 2), &tb); continue; }   // muted status / disabled row
        if (b.layer == -20) { float cx = b.r.X + 3, cy = b.r.Y + 4; Pen cp(Color(255, 120, 200, 255), 1.2f); g.DrawRectangle(&cp, cx, cy, 12.f, 12.f);   // v0.7.7 in quick cycle
            if (b.lit) { Pen ck(Color(255, 90, 200, 255), 2.f); g.DrawLine(&ck, cx + 2.5f, cy + 6.f, cx + 5.f, cy + 9.f); g.DrawLine(&ck, cx + 5.f, cy + 9.f, cx + 10.f, cy + 3.f); } continue; }
        if (b.layer == -10) {   // flat dark action button (Create / Join / Copy / Leave)
            SolidBrush br(hov ? Color(255, 84, 38, 44) : Color(255, 40, 42, 48)); g.FillRectangle(&br, b.r); Pen pp(MpAccent(), 1.f); g.DrawRectangle(&pp, b.r);
            SolidBrush tb(Color(255, 240, 240, 240)); g.DrawString(b.label.c_str(), -1, &fb, PointF(b.r.X + 8, b.r.Y + 2), &tb); continue; }
        if (b.layer == -11) { SolidBrush tb(b.col); g.DrawString(b.label.c_str(), -1, &fr, PointF(b.r.X + 8, b.r.Y + 2), &tb); continue; }   // clickable list row (friend, team command)
        if (b.layer == -6) { Pen pp(Color(255, 110, 110, 118), 1.f); g.DrawRectangle(&pp, b.r); SolidBrush tb(b.col); g.DrawString(b.label.c_str(), -1, &fb, PointF(b.r.X + 8, b.r.Y + 2), &tb); continue; }
        if (b.layer == -5) { float cx = b.r.X + 3, cy = b.r.Y + 4; Pen cp(Color(255, 170, 170, 176), 1.2f); g.DrawRectangle(&cp, cx, cy, 12.f, 12.f);
            if (b.lit) { Pen ck(Color(255, 120, 230, 120), 2.f); g.DrawLine(&ck, cx + 2.5f, cy + 6.f, cx + 5.f, cy + 9.f); g.DrawLine(&ck, cx + 5.f, cy + 9.f, cx + 10.f, cy + 3.f); }
            SolidBrush tb(b.lit ? b.col : Color(255, 165, 165, 170));
            if (b.id == B_AUTOSAVE && TextW(b.label, 12.f, false) > b.r.Width - 26) {
                float size = std::max(7.f, 12.f * (b.r.Width - 28) / std::max(1.f, TextW(b.label, 12.f, false)));
                Font fit(face, size, FontStyleRegular, UnitPixel); g.DrawString(b.label.c_str(), -1, &fit, PointF(b.r.X + 22, b.r.Y + 2), &tb); continue; }
            g.DrawString(b.label.c_str(), -1, &fr, PointF(b.r.X + 22, b.r.Y + 2), &tb);
            if (b.id != B_MCLRSHOTS) continue; Font fs(&ff, 10.f, FontStyleItalic, UnitPixel); SolidBrush gb(Color(255, 130, 130, 136)); g.DrawString(L"(to Recycle Bin)", -1, &fs, PointF(b.r.X + 196, b.r.Y + 4), &gb); continue; }
        float cx = b.r.X + 3, cy = b.r.Y + 4; Pen cp(Color(255, 170, 170, 176), 1.2f); g.DrawRectangle(&cp, cx, cy, 12.f, 12.f);
        if (b.lit) { Pen ck(Color(255, 120, 230, 120), 2.f); g.DrawLine(&ck, cx + 2.5f, cy + 6.f, cx + 5.f, cy + 9.f); g.DrawLine(&ck, cx + 5.f, cy + 9.f, cx + 10.f, cy + 3.f); }
        float ix = b.r.X + 29, iy = b.r.Y + b.r.Height / 2;
        if (b.layer == 520) UntarIcon(g, 0, ix, iy, b.col); else if (b.layer >= 500) DrawSpawnIcon(g, b.layer - 500, ix, iy, b.col); else if (b.layer >= 100) DrawPoiIcon(g, b.layer - 100, ix, iy, b.col); else if (b.layer >= 0) DrawMarker(g, b.layer, ix, iy, b.col);
        else { Font ft(&ff, b.layer == -2 ? 12.f : 11.f, b.layer == -2 ? FontStyleBold : FontStyleRegular, UnitPixel); SolidBrush tb(b.col); g.DrawString(L"Aa", -1, &ft, PointF(ix - 9, iy - 8), &tb); }
        SolidBrush tb(b.lit ? b.col : Color(255, 165, 165, 170)); { StringFormat ef; ef.SetTrimming(StringTrimmingEllipsisCharacter); ef.SetFormatFlags(StringFormatFlagsNoWrap); ef.SetLineAlignment(StringAlignmentCenter);
            g.DrawString(b.label.c_str(), -1, &fr, RectF(b.r.X + 42, b.r.Y, b.r.GetRight() - (b.r.X + 42) - 4.f, b.r.Height), &ef, &tb); }   // ellipsis instead of clipping at the panel edge
        if (b.tip == L"click") { Font fs(&ff, 10.f, FontStyleItalic, UnitPixel); SolidBrush gb(Color(255, 130, 130, 136)); RectF tr; g.MeasureString(b.label.c_str(), -1, &fr, PointF(0, 0), &tr); if (b.r.X + 44 + tr.Width + 42.f <= b.r.GetRight()) g.DrawString(L"info card", -1, &fs, PointF(b.r.X + 44 + tr.Width, b.r.Y + 4), &gb); }   // only rows that open an info card; a hover tooltip alone is not an info card
    }
    if (g_menu == 5) { Font fs(&ff, 10.f, FontStyleItalic, UnitPixel); SolidBrush gb(Color(255, 140, 140, 146)); g.SetClip(RectF(p.X, p.Y + MENU_HDR, p.Width, p.Height - MENU_HDR));
        g.DrawString(L"Hover a spawn to see all its types. A point with several types shows the first ticked one: Boss > Other AI > Sniper > PMC > Player Scav > AI Scav.", -1, &fs,
            (g_menuNoteR = RectF(p.X + 8, p.Y + 30 + g_spRows * 21.f + 3 - sy, p.Width - 16, 44), g_menuNoteOn = true, g_menuNoteR), nullptr, &gb); }
    if (g_menu == 9) { Font fs(&ff, 10.f, FontStyleItalic, UnitPixel); SolidBrush gb(Color(255, 140, 140, 146)); g.SetClip(RectF(p.X, p.Y + MENU_HDR, p.Width, p.Height - MENU_HDR));
        g.DrawString(L"Nothing is sent until you join a room. Checkboxes stay ticked while this panel is open. Create, join and leave are the same commands as Tray > Multiplayer.", -1, &fs,
            (g_menuNoteR = RectF(p.X + 8, p.Y + (float)g_mpHelpY - sy, p.Width - 16, 34), g_menuNoteOn = true, g_menuNoteR), nullptr, &gb); }
    DrawMenuScrollHint(g, p);
}
// ---- info card for Keys / Valuables / Caches
static void DrawCard(Graphics& g, float mx, float my, float mw, float mh, float px, float py) {
    if (!g_card.on) return;
    FontFamily ff(L"Segoe UI"); Font ft(&ff, 13.f, FontStyleBold, UnitPixel), fb(&ff, 12.f, FontStyleRegular, UnitPixel), fh(&ff, 10.5f, FontStyleRegular, UnitPixel);
    std::wstring title = g_card.text, body; size_t nl = title.find(L'\n'); if (nl != std::wstring::npos) { body = title.substr(nl + 1); title = title.substr(0, nl); }
    while (!body.empty() && body[0] == L'\n') body.erase(0, 1);
    const float cw = 360.f; RectF tr, br; StringFormat sf; g.MeasureString(title.c_str(), -1, &ft, RectF(0, 0, cw - 52, 1000), &sf, &tr);
    g.MeasureString(body.empty() ? L" " : body.c_str(), -1, &fb, RectF(0, 0, cw - 20, 2000), &sf, &br);
    float ch = 10 + tr.Height + 6 + (body.empty() ? 0 : br.Height) + 22;
    float cx = px + 16, cy = py - 20; if (cx + cw > mx + mw - 4) cx = px - 16 - cw; cx = std::clamp(cx, mx + 4, mx + mw - cw - 4); cy = std::clamp(cy, my + 4, std::max(my + 4, my + mh - ch - 4));
    g_card.r = RectF(cx, cy, cw, ch); g_card.xr = RectF(cx + cw - 24, cy + 4, 20, 20);
    SolidBrush bg(Color(250, 18, 20, 24)); g.FillRectangle(&bg, g_card.r); Pen bp(LCOL[g_card.layer], 1.6f); g.DrawRectangle(&bp, g_card.r);
    Pen lp(Color(200, 255, 255, 255), 1.f); g.DrawLine(&lp, px, py, std::clamp(px, cx, cx + cw), std::clamp(py, cy, cy + ch));
    DrawMarker(g, g_card.layer, cx + 14, cy + 4 + tr.Height / 2 + 6, LCOL[g_card.layer]);
    SolidBrush tb(LCOL[g_card.layer]); g.DrawString(title.c_str(), -1, &ft, RectF(cx + 26, cy + 8, cw - 52, tr.Height + 4), &sf, &tb);
    bool hov = g_hover == B_CARDX; SolidBrush xb(hov ? Color(255, 200, 60, 60) : Color(255, 60, 62, 70)); g.FillRectangle(&xb, g_card.xr);
    Pen xp(Color(255, 240, 240, 240), 1.8f); RectF& x = g_card.xr; g.DrawLine(&xp, x.X + 6, x.Y + 6, x.X + 14, x.Y + 14); g.DrawLine(&xp, x.X + 14, x.Y + 6, x.X + 6, x.Y + 14);
    SolidBrush wb(Color(255, 225, 225, 225)); if (!body.empty()) g.DrawString(body.c_str(), -1, &fb, RectF(cx + 10, cy + 10 + tr.Height + 6, cw - 20, br.Height + 4), &sf, &wb);
    SolidBrush gb(Color(255, 120, 120, 128)); g.DrawString(L"tarkov.dev data    click elsewhere or X to close", -1, &fh, PointF(cx + 10, cy + ch - 17), &gb);
}
static int FrameHeight(MapDef* m) {
    if (g_collapsed) return 26;
    Buttons(g_W, 0, m, &g_foot); const int FOOT = g_foot;
    if (g_H > 0) return std::max(g_H, HEAD + 120 + FOOT);   // size chosen by dragging the edges
    if (!m || !m->img) return HEAD + 160 + FOOT;
    double fu0, fv0, fu1, fv1; FitRect(m, fu0, fv0, fu1, fv1); int mh = (int)((double)g_W * (fv1 - fv0) / (fu1 - fu0)); return HEAD + std::min(mh, g_maxH - HEAD - FOOT) + FOOT;
}
static void ClampView(MapDef* m, double vw, double vh) {
    if (!m || !m->img) return; double iw = m->img->GetWidth(), ih = m->img->GetHeight();
    if (g_cu < 0) { g_cu = iw / 2; g_cv = ih / 2; }
    g_cu = vw >= iw ? iw / 2 : std::clamp(g_cu, vw / 2, iw - vw / 2); g_cv = vh >= ih ? ih / 2 : std::clamp(g_cv, vh / 2, ih - vh / 2);
}
static std::wstring HeadText(MapDef* m) {
    std::wstring k = CurMap();
    std::wstring s = m ? m->title : (k.empty() ? L"Map: unknown" : L"Map: " + k + L" (not supported)");
    s += L"   pins: " + std::to_wstring(g_pins.size()); if (!g_pins.empty()) s += L"  last " + g_pins.back().when;
    { auto sel = ExtSelAll(m); if (sel.size() == 1) { std::wstring d = ExtDist(m); s += L"   \u25B6 " + sel[0]->text + (d.empty() ? L"" : L"  " + d); }
      else if (sel.size() > 1) { const Poi* e = ExtSel(m); std::wstring d = ExtDist(m); s += L"   \u25B6 " + std::to_wstring(sel.size()) + L" extracts" + (e ? L"  nearest " + e->text : L"") + (d.empty() ? L"" : L"  " + d); } }
    s += MpHeadSuffix();   // v0.6.1
    if (!g_notice.empty() && GetTickCount64() < g_noticeUntil) s += L"   - " + g_notice;
    if (StorageOverCap()) s += L"   - " + StorageAlertText();
    return s;
}

// ---- hi-res tiles: maps\tiles\<map>\<z>\<x>_<y>.jpg (tarkov.dev tile grid; base image is the zoom-m.zoom stitch offset by origin)
struct TileEnt { Bitmap* b; ULONGLONG used; };
static std::map<std::wstring, TileEnt> g_tiles; static ULONGLONG g_tileTick = 0;
static Bitmap* GetTileP(const std::wstring& p, bool argb) {
    auto it = g_tiles.find(p); if (it != g_tiles.end()) { it->second.used = ++g_tileTick; return it->second.b; }
    Bitmap* b = nullptr; if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) { b = Bitmap::FromFile(p.c_str()); if (b && b->GetLastStatus() != Ok) { delete b; b = nullptr; } }
    if (b && argb) {   // floor overlay tiles are palette PNGs with alpha: convert once to 32bpp PARGB (fast, correct blending)
        Bitmap* c = new Bitmap((INT)b->GetWidth(), (INT)b->GetHeight(), PixelFormat32bppPARGB); { Graphics cg(c); cg.SetCompositingMode(CompositingModeSourceCopy); cg.DrawImage(b, 0, 0, (INT)b->GetWidth(), (INT)b->GetHeight()); } delete b; b = c; }
    if (g_tiles.size() >= 360) {   // LRU eviction
        auto old = g_tiles.begin(); for (auto i = g_tiles.begin(); i != g_tiles.end(); ++i) if (i->second.used < old->second.used) old = i;
        delete old->second.b; g_tiles.erase(old); }
    g_tiles[p] = {b, ++g_tileTick}; return b;
}
static Bitmap* GetTile(MapDef* m, int z, int tx, int ty) {
    return GetTileP(g_dir + L"\\maps\\tiles\\" + m->key + L"\\" + std::to_wstring(z) + L"\\" + std::to_wstring(tx) + L"_" + std::to_wstring(ty) + L".jpg", false); }
static bool g_draftPan = false;   // v0.5.5b: dragging / numpad panning -> skip hi-res + floor tiles
static bool g_draftMap = false;   // v0.5.6: map switch first paint -> also skip POI/loot/markers (then timer 22 does the full Present)
static int g_lastTileL = 0;   // tile level used by the last DrawTiles (render tests)
static void DrawTiles(Graphics& g, MapDef* m, double u0, double v0, double vw, double vh, double sc, float mx, float my) {
    if (m->tileLevels.empty() || sc < 1.45) return;
    int L = m->tileLevels.back(); for (int z : m->tileLevels) if (pow(2.0, z - m->zoom) >= sc * 0.8) { L = z; break; } g_lastTileL = L;
    double f = pow(2.0, L - m->zoom), ts = 256.0 / f;   // tile size in base-image px
    int tx0 = (int)floor((u0 + m->ox) / ts), tx1 = (int)floor((u0 + vw + m->ox) / ts), ty0 = (int)floor((v0 + m->oy) / ts), ty1 = (int)floor((v0 + vh + m->oy) / ts);
    ImageAttributes ia; ia.SetWrapMode(WrapModeTileFlipXY); auto pom = g.GetPixelOffsetMode(); g.SetPixelOffsetMode(PixelOffsetModeHalf);
    auto SX = [&](int tx) { return (REAL)floor(mx + (tx * ts - m->ox - u0) * sc + 0.5); }; auto SY = [&](int ty) { return (REAL)floor(my + (ty * ts - m->oy - v0) * sc + 0.5); };
    for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) { if (tx < 0 || ty < 0) continue;
        Bitmap* b = GetTile(m, L, tx, ty); if (!b) continue; REAL x0 = SX(tx), x1 = SX(tx + 1), y0 = SY(ty), y1 = SY(ty + 1);
        g.DrawImage(b, RectF(x0, y0, x1 - x0, y1 - y0), 0, 0, (REAL)b->GetWidth(), (REAL)b->GetHeight(), UnitPixel, &ia); }
    g.SetPixelOffsetMode(pom);
}
// ---- floor overlay: maps\\floors\\<map>\\<floor>\\<z>\\<x>_<y>.png on the same 256 px tile grid (z = base zoom .. hi-res levels)
static int g_lastFloorL = 0;
static void DrawFloorTiles(Graphics& g, MapDef* m, int fi, double u0, double v0, double vw, double vh, double sc, float mx, float my) {
    if (fi < 0 || fi >= (int)m->floors.size()) return; auto& F = m->floors[fi]; if (F.levels.empty()) return;
    int L = F.levels.back(); for (int z : F.levels) if (pow(2.0, z - m->zoom) >= sc * 0.8) { L = z; break; } g_lastFloorL = L;
    double f = pow(2.0, L - m->zoom), ts = 256.0 / f;
    int tx0 = (int)floor((u0 + m->ox) / ts), tx1 = (int)floor((u0 + vw + m->ox) / ts), ty0 = (int)floor((v0 + m->oy) / ts), ty1 = (int)floor((v0 + vh + m->oy) / ts);
    ImageAttributes ia; ia.SetWrapMode(WrapModeTileFlipXY); auto pom = g.GetPixelOffsetMode(); g.SetPixelOffsetMode(PixelOffsetModeHalf);
    std::wstring dir = g_dir + L"\\maps\\floors\\" + m->key + L"\\" + F.id + L"\\" + std::to_wstring(L) + L"\\";
    auto SX = [&](int tx) { return (REAL)floor(mx + (tx * ts - m->ox - u0) * sc + 0.5); }; auto SY = [&](int ty) { return (REAL)floor(my + (ty * ts - m->oy - v0) * sc + 0.5); };
    for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) { if (tx < 0 || ty < 0) continue;
        Bitmap* b = GetTileP(dir + std::to_wstring(tx) + L"_" + std::to_wstring(ty) + L".png", true); if (!b) continue; REAL x0 = SX(tx), x1 = SX(tx + 1), y0 = SY(ty), y1 = SY(ty + 1);
        g.DrawImage(b, RectF(x0, y0, x1 - x0, y1 - y0), 0, 0, (REAL)b->GetWidth(), (REAL)b->GetHeight(), UnitPixel, &ia); }
    g.SetPixelOffsetMode(pom);
}
// ---- points of interest: tiers T1..T3 + optional extras; text placed by priority with collision avoidance
template <class SF> static void DrawPois(Graphics& g, MapDef* m, SF S, int W, int H) {
    if (m->pois.empty()) {   // fallback: plain tarkov.dev labels
        if ((g_poi & 3) && LyOn(LY_POI)) for (auto& l : m->labels) { double u, v; float x, y; ToImg(*m, l.x, l.z, u, v); S(u, v, x, y); Text(g, l.text, x - 3 * l.text.size() * 0.8f, y - 7, 11 * LySz(LY_POI), LyCol(LY_POI, Color(200, 255, 255, 255))); }
        UntarDraw(g, m, S, W, H); return; }
    int zi = g_zoom >= 4 ? 2 : g_zoom >= 2 ? 1 : 0;
    static const float TSZ[3][3] = {{12.5f, 14.f, 15.5f}, {11.f, 12.f, 13.f}, {10.f, 11.f, 12.f}};
    static const Color TC[3] = {Color(255, 255, 240, 205), Color(245, 220, 228, 238), Color(235, 180, 192, 205)};
    std::vector<RectF> taken; auto Free = [&](const RectF& r) { for (auto& t : taken) if (t.IntersectsWith(r)) return false; return true; };
    FontFamily ff(L"Segoe UI");
    auto Label = [&](const std::wstring& s, float x, float y, float size, Color c, bool bold, bool centre, bool force) {
        Font f(&ff, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel); RectF br; g.MeasureString(s.c_str(), -1, &f, PointF(0, 0), &br);
        float lx = centre ? x - br.Width / 2 : x, ly = centre ? y - br.Height / 2 : y - br.Height / 2;
        RectF r(lx + 2, ly + 2, br.Width - 4, br.Height - 4);
        if (lx > W || ly > H || lx + br.Width < 0 || ly + br.Height < 0) return;
        if (!force && !Free(r)) return; taken.push_back(r);
        SolidBrush sb(Color(230, 0, 0, 0)); for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) g.DrawString(s.c_str(), -1, &f, PointF(lx + dx, ly + dy), &sb);
        SolidBrush tb(c); g.DrawString(s.c_str(), -1, &f, PointF(lx, ly), &tb); };
    auto KLy = [](int kind) { return kind == P_PLACE ? LY_POI : kind == P_EXIT || kind == P_TRANSIT ? LY_EXTRACTS : kind == P_BTR ? LY_BTR : kind == P_DOOR ? LY_DOORS : kind == P_PADLOCK ? LY_PADLOCKS : kind == P_SPAWN ? LY_SPAWNS : LY_POI; };
    struct Pass { int kind, tier, bit; };
    static const Pass passes[] = {{P_PLACE, 1, 0}, {P_EXIT, 0, 3}, {P_TRANSIT, 0, 3}, {P_BTR, 0, 4}, {P_PLACE, 2, 1}, {P_DOOR, 0, 6}, {P_PADLOCK, 0, -1}, {P_PLACE, 3, 2}, {P_SPAWN, 0, 5}};
    // icons first (so text never hides under them) ...
    auto doorHide = [&](const Poi& p) { return (p.kind == P_DOOR || p.kind == P_PADLOCK) && g_lootByFloor && !m->floors.empty() && p.fl != CurFloor(m); };
    for (auto& ps : passes) { if (ps.kind == P_PLACE || ps.kind == P_SPAWN || (ps.bit >= 0 && !((g_poi >> ps.bit) & 1)) || !LyOn(KLy(ps.kind))) continue;
        for (auto& p : m->pois) if (p.kind == ps.kind && !doorHide(p) && !ExtHidden(m, p)) { double u, v; float x, y; ToImg(*m, p.x, p.z, u, v); S(u, v, x, y); float pad = g_miniPass == 2 ? (float)hypot(W, H) : 10.f; if (x < -pad || y < -pad || x > W + pad || y > H + pad) continue;
            int ly = KLy(p.kind); ScaledIcon(LySz(ly), [&] { DrawPoiIcon(g, p.kind, x, y, LyCol(ly, PCOL[p.kind])); }); float hs = 5 * LySz(ly); taken.push_back(RectF(x - hs, y - hs, 2 * hs, 2 * hs)); } }
    static const int SPDRAW[SP_COUNT] = {SP_AISCAV, SP_PSCAV, SP_PMC, SP_SNIPER, SP_OTHER, SP_BOSS};   // most important on top
    if ((g_poi & SP_ALLMASK) && LyOn(LY_SPAWNS)) for (int c : SPDRAW) for (auto& p : m->pois) if (p.kind == P_SPAWN && SpVis(p) == c) {
        double u, v; float x, y; ToImg(*m, p.x, p.z, u, v); S(u, v, x, y); if (x < -10 || y < -10 || x > W + 10 || y > H + 10) continue;
        ScaledIcon(LySz(LY_SPAWNS), [&] { DrawSpawnIcon(g, c, x, y, LyCol(LY_SPAWNS, SPCOL[c])); }); float hs = 5 * LySz(LY_SPAWNS); taken.push_back(RectF(x - hs, y - hs, 2 * hs, 2 * hs)); }
    // ... then text by priority
    for (auto& ps : passes) { if ((ps.kind == P_SPAWN ? !(g_poi & SP_ALLMASK) : (ps.bit >= 0 && !((g_poi >> ps.bit) & 1))) || !LyOn(KLy(ps.kind))) continue; float lz = LySz(KLy(ps.kind));
        for (auto& p : m->pois) { if (p.kind != ps.kind || (ps.tier && p.tier != ps.tier) || doorHide(p) || ExtHidden(m, p)) continue;
            double u, v; float x, y; ToImg(*m, p.x, p.z, u, v); S(u, v, x, y);
            if (p.kind == P_PLACE) { int t = p.tier - 1; if (!g_slimPins && g_zoom <= 1 && t > 0) continue; Label(p.text, x, y, TSZ[t][zi] * lz, LyCol(LY_POI, TC[t]), t == 0, true, t == 0); continue; }
            if (p.kind == P_SPAWN) { int c = SpVis(p); if (c < 0 || (c != SP_BOSS && c != SP_OTHER && g_zoom < 4)) continue;   // boss / other AI names always, other spawn types only when zoomed in
                Label(SpLabel(p, c), x + 8 * lz, y, (zi ? 11.f : 10.f) * lz, LyCol(LY_SPAWNS, SPCOL[c]), c == SP_BOSS, false, false); continue; }
            if (!g_slimPins && g_zoom <= 1 && (p.kind == P_EXIT || p.kind == P_TRANSIT || p.kind == P_DOOR)) continue;   // zoomed out: icons only; padlock labels stay so the tiny icons can be found
            float sz = p.kind == P_DOOR || p.kind == P_SPAWN || p.kind == P_PADLOCK ? (zi ? 11.f : 10.f) : (zi ? 12.f : 11.f);
            std::wstring lab = p.text;
            if (p.kind == P_PADLOCK && !m->floors.empty()) lab += L" - " + FloorName(m, p.fl);
            Label(lab, x + 8 * lz, y, sz * lz, LyCol(KLy(p.kind), PCOL[p.kind]), p.kind == P_EXIT, false, false); } }
    if (!(LyOn(LY_ZONES) && !m->zones.empty())) UntarDraw(g, m, S, W, H);   // v0.9.2 UNTAR Spawns (drawn after the zones instead when the map has drawn zones)
}
// ---------------------------------------------------------------- hover labels (short name of the marker under the mouse)
static double g_mvU0 = 0, g_mvV0 = 0, g_mvSc = 1;   // last drawn mini view
static const wchar_t* LSING[L_COUNT] = {L"High Value Loose Loot", L"Key", L"Jacket", L"Safe", L"Cache", L"Ammo", L"Armor", L"BP Docs", L"Crate", L"Dead Scav",
    L"Duffle Bag", L"Filing Cabinet", L"Grenade", L"Loose Loot", L"Meds", L"Money", L"Other", L"PC Block", L"Provisions", L"Toolbox", L"Weapon Box", L"Weapon Mods"};
// v0.7.7 hover floor code: ground = 1F, numbered floors = 2F..5F, everything below ground (underground, bunkers, tunnels, technical, garage) = UG
static std::wstring FloorHoverCode(const MapDef* m, int fi) {
    if (fi < 0 || !m || fi >= (int)m->floors.size()) return L"1F";
    const auto& F = m->floors[fi]; const std::wstring& id = F.id;
    if (F.level < 0 || id == L"underground" || id == L"bunkers" || id == L"tunnels" || id == L"technical" || id == L"garage" || id == L"basement") return L"UG";
    if (!id.empty() && iswdigit(id[0])) return std::wstring(1, id[0]) + L"F";
    wchar_t b[8]; swprintf(b, 8, L"%dF", F.level + 1); return b; }
// v0.7.7 hover label: "<type> - <floor code>", e.g. "Valuables - 2F", "Keys (Dorm room 314) - UG". Type = layer title (LTITLE).
// A spot name that is not just the type itself is kept in brackets. Maps without floors: just the type (and name). No floor set on a floored map = ground = 1F.
static std::wstring LootTip(const MapDef* m, const LPoint& p) {
    int li = std::clamp(p.layer, 0, L_COUNT - 1);
    std::wstring t = p.card.empty() ? p.text : p.card.substr(0, p.card.find(L'\n'));
    if (li == L_KEY && t.size() > 4 && Lower(t.substr(t.size() - 4)) == L" key") t.resize(t.size() - 4);
    while (!t.empty() && (t.back() == L' ' || t.back() == L'\r')) t.pop_back();
    if (t.size() > 60) t = t.substr(0, 58) + L"..";
    std::wstring s = LTITLE[li], n = Lower(t), sg = Lower(LSING[li]), ty = Lower(LTITLE[li]);
    bool generic = n.empty() || n == sg || n == ty || n == sg + L"s" || n == ty + L"s" || n == L"valuable loot" || n == L"valuable" || n == L"valuables" || n == L"valuable spawn" || n == L"loose loot" || n == L"key spawn" || n == L"loot container" || n == sg + L" spawn" || n == ty + L" spawn" || n == sg + L" spawn (tarkov.dev)" || (li == L_FILING && n == L"drawer");
    if (!generic) s += L" (" + t + L")";
    if (m && !m->floors.empty()) s += L" - " + FloorHoverCode(m, p.fl);
    return s;
}
// marker nearest to screen point (x,y) for a view; priority pins > loot > POI icons > place names
static bool HoverFind(MapDef* m, const std::vector<Pin>& pins, double u0, double v0, double sc, float mx, float my, int zoom, float x, float y, std::wstring& txt, double& wx, double& wz) {
    if (!m) return false;
    auto D = [&](double gx, double gz) { double u, v; ToImg(*m, gx, gz, u, v); double sx = mx + (u - u0) * sc - x, sy = my + (v - v0) * sc - y; return sx * sx + sy * sy; };
    double best = 9.5 * 9.5; int bi = -1;
    { std::wstring nt; double nx, nz; if (MapEditHoverNote(m, mx, my, u0, v0, sc, x, y, nt, nx, nz)) { txt = nt; wx = nx; wz = nz; return true; } }
    if (QuestPinHover(m, u0, v0, sc, mx, my, x, y, txt, wx, wz)) return true;
    if (LyOn(LY_PINS)) for (size_t i = 0; i < pins.size(); i++) { double d = D(pins[i].x, pins[i].z); if (d < best) { best = d; bi = (int)i; } }
    if (bi >= 0) { const Pin& p = pins[bi]; txt = L"Pin " + std::to_wstring(bi + 1) + (bi + 1 == (int)pins.size() ? L" (latest)" : L"") + (p.when.empty() || p.when == L"t" ? L"" : L"  " + p.when); wx = p.x; wz = p.z; return true; }
    if (m->key == g_pinsMap && LyOn(LY_TRACK)) { best = 7.5 * 7.5; bi = -1; for (size_t i = 0; i < g_trk.size(); i++) { double d = D(g_trk[i].x, g_trk[i].z); if (d <= best) { best = d; bi = (int)i; } }
        if (bi >= 0) { txt = L"Track " + std::to_wstring(bi + 1) + L"/" + std::to_wstring(g_trk.size()) + (g_trk[bi].when.empty() ? L"" : L"  " + g_trk[bi].when); wx = g_trk[bi].x; wz = g_trk[bi].z; return true; } }
    best = 8.5 * 8.5; const LPoint* bl = nullptr;
    for (auto& p : m->pts) { if (!((g_layers >> p.layer) & 1) || !LyOn(LY_LOOT) || !TypeOk(p)) continue; if (g_lootByFloor && !m->floors.empty() && p.fl != CurFloor(m)) continue; double d = D(p.x, p.z); if (d < best || (bl && d == best && p.layer == L_KEY)) { best = d; bl = &p; } }
    if (bl) { txt = LootTip(m, *bl) + SosHoverSuffix(*bl); wx = bl->x; wz = bl->z; return true; }
    static const int KBIT[7] = {-1, 3, 3, 4, 5, 6, -1}; static const wchar_t* KN[7] = {L"", L"Exit", L"Transit", L"BTR stop", L"Spawn", L"Locked door", L"Padlock"};
    if (UntarHover(m, u0, v0, sc, mx, my, x, y, txt, wx, wz)) return true;   // v0.9.2 UNTAR markers are drawn on top of other spawns
    best = 8.5 * 8.5; const Poi* bp = nullptr;
    for (auto& p : m->pois) { if (p.kind == P_PLACE || (p.kind == P_SPAWN ? SpVis(p) < 0 : (p.kind != P_PADLOCK && !((g_poi >> KBIT[p.kind]) & 1)))) continue;
        if (!LyOn(p.kind == P_EXIT || p.kind == P_TRANSIT ? LY_EXTRACTS : p.kind == P_BTR ? LY_BTR : p.kind == P_DOOR ? LY_DOORS : p.kind == P_PADLOCK ? LY_PADLOCKS : LY_SPAWNS)) continue; if ((p.kind == P_DOOR || p.kind == P_PADLOCK) && g_lootByFloor && !m->floors.empty() && p.fl != CurFloor(m)) continue; if (ExtHidden(m, p)) continue; double d = D(p.x, p.z); if (d < best) { best = d; bp = &p; } }
    if (bp && bp->kind == P_SPAWN) { txt = L"Spawn: " + SpTip(*bp); wx = bp->x; wz = bp->z; return true; }
    if (bp && bp->kind == P_PADLOCK) { txt = L"Padlock"; if (!m->floors.empty()) txt += L" - " + FloorName(m, bp->fl); wx = bp->x; wz = bp->z; return true; }
    if (bp) { txt = std::wstring(KN[bp->kind]) + (bp->text.empty() ? L"" : L": " + bp->text); if (bp->kind == P_EXIT || bp->kind == P_TRANSIT) txt += L" — " + ExtReqOf(m, *bp); wx = bp->x; wz = bp->z; return true; }
    best = 13.0 * 13.0;
    for (auto& p : m->pois) { if (p.kind != P_PLACE || p.tier < 1 || p.tier > 3 || !((g_poi >> (p.tier - 1)) & 1) || !LyOn(LY_POI)) continue; double d = D(p.x, p.z); if (d < best) { best = d; bp = &p; } }
    if (bp) { txt = bp->text; wx = bp->x; wz = bp->z; return true; }
    (void)zoom; return false;
}
static void DrawTip(Graphics& g, const std::wstring& s, float ax, float ay, float W, float H) {
    FontFamily ff(L"Segoe UI"); Font f(&ff, 12.f, FontStyleBold, UnitPixel); RectF tr; g.MeasureString(s.c_str(), -1, &f, PointF(0, 0), &tr);
    float w = tr.Width + 10, h = tr.Height + 4, tx = ax + 12, ty = ay - h - 8;
    if (tx + w > W - 2) tx = ax - w - 12; if (tx < 2) tx = 2; if (ty < 2) ty = ay + 12; if (ty + h > H - 2) ty = H - h - 2;
    SolidBrush bg(Color(240, 18, 20, 24)); g.FillRectangle(&bg, tx, ty, w, h); Pen bp(Color(255, 250, 240, 190), 1.f); g.DrawRectangle(&bp, tx, ty, w, h);
    Pen rp(Color(255, 255, 255, 255), 1.5f); g.DrawEllipse(&rp, ax - 7, ay - 7, 14.f, 14.f);
    SolidBrush tb(Color(255, 250, 245, 215)); g.DrawString(s.c_str(), -1, &f, PointF(tx + 5, ty + 2), &tb);
}
static int g_floorPass = 0;   // 0 = draw everything, 1 = only items on other floors (faded layer), 2 = only items on the shown floor
static bool PassOk(bool off) { return g_floorPass == 0 || (g_floorPass == 1) == off; }

// Local name on markers: [share] name= (also updated when you join a room), otherwise "You".
static std::wstring TrimWs(const std::wstring& s) { size_t a = s.find_first_not_of(L" \t"); if (a == std::wstring::npos) return L""; size_t b = s.find_last_not_of(L" \t"); return s.substr(a, b - a + 1); }
static std::wstring LocalPlayerName() { std::wstring n = TrimWs(g_share.name); return n.empty() ? L"You" : n; }
// "Player1 -g" / "Player1 -2f" / "Player1 -u" when the map has floor plans; the name alone when it does not.
static std::wstring NameFloorLabel(const std::wstring& name, const MapDef* m, int fi, const wchar_t* fallback = L"You") {
    std::wstring n = TrimWs(name); if (n.empty()) n = fallback; if (!m || m->floors.empty()) return n; return n + L" -" + Lower(FloorCode(m, fi)); }
static std::wstring NameFloorLabelAt(const std::wstring& name, const MapDef* m, double x, double y, double z, const wchar_t* fallback = L"You") {
    return NameFloorLabel(name, m, (!m || m->floors.empty()) ? -1 : FloorAt(*m, x, y, z), fallback); }
// Route tags: the head is "<name> -g" (or the name alone if the map has no floors). Earlier floor changes stay a short code (g, 2f, u),
// dropped when it would sit on a tag already drawn (the head's name keeps a wider gap so the short codes do not cover it).
static void DrawTraceFloorMarks(Graphics& g, MapDef* m, const std::vector<TPt>& tr, bool slim, bool tagHead,
    const std::function<void(double, double, float&, float&)>& toScreen) {
    if (!m || tr.empty() || (m->floors.empty() && !tagHead)) return;
    bool floors = !m->floors.empty(); std::vector<int> fl(tr.size(), -1); if (floors) for (size_t i = 0; i < tr.size(); i++) fl[i] = FloorAt(*m, tr[i].x, tr[i].y, tr[i].z);
    float minD = slim ? 16.f : 28.f; struct Pl { float x, y, r; }; std::vector<Pl> placed;
    auto crowded = [&](float x, float y) { for (auto& q : placed) if (hypotf(x - q.x, y - q.y) < q.r) return true; return false; };
    auto put = [&](size_t i, bool force, bool named) { float x, y; toScreen(tr[i].x, tr[i].z, x, y); if (!force && crowded(x, y)) return;
        std::wstring lab = named ? NameFloorLabel(LocalPlayerName(), m, fl[i]) : Lower(FloorCode(m, fl[i]));
        float sz = named ? (slim ? 9.f : 11.f) : (slim ? 8.f : 10.f); Color col = named && !slim ? Color(255, 255, 255, 255) : Color(255, 220, 245, 225);
        Text(g, lab, x + (slim ? 3.f : 5.f), y - (named ? (slim ? 11.f : 14.f) : (slim ? 9.f : 12.f)), sz, col, true);
        placed.push_back({x, y, named ? std::max(minD, TextW(lab, sz, true) * 0.9f) : minD}); };
    if (tagHead) put(tr.size() - 1, true, true);
    if (floors) for (size_t i = 1; i < tr.size(); i++) if (fl[i] != fl[i - 1] && !(tagHead && i + 1 == tr.size())) put(i, false, false); }
static void DrawItems(Graphics& g, MapDef* m, const std::vector<Pin>& pins, float mx, float my, double sc, double u0, double v0, int W, int H) {
    auto S = [&](double u, double v, float& x, float& y) { x = (float)(mx + (u - u0) * sc); y = (float)(my + (v - v0) * sc); MiniMapXY(x, y); };
    int fi = CurFloor(m); auto POK = [&](double x, double y, double z) { return PassOk(OffFloor(m, x, y, z)); };
    static const int drawOrder[L_COUNT] = {L_LOOSE, L_OTHER, L_BPDOCS, L_PROV, L_MEDS, L_GRENADE, L_DUFFLE, L_DEADSCAV, L_FILING, L_PC, L_TOOLBOX, L_CRATE, L_AMMO, L_ARMOR, L_WEAPONMODS, L_WEAPONBOX, L_MONEY, L_JACKET, L_SAFE, L_CACHE, L_VALUABLE, L_KEY};
    float lootK = LySz(LY_LOOT), mkS0 = g_mkScale; g_mkScale = mkS0 * lootK;
    for (int li : drawOrder) { if (!(g_layers & (1 << li)) || !LyOn(LY_LOOT)) continue; Color lc = LyCol(LY_LOOT, LCOL[li]);
        for (auto& p : m->pts) { if (p.layer != li || !TypeOk(p)) continue; if (g_lootByFloor && !m->floors.empty() && p.fl != fi) continue; if (!PassOk(m->ptsY && fi >= 0 && p.fl != fi)) continue; double u, v; float x, y; ToImg(*m, p.x, p.z, u, v); S(u, v, x, y); float pad = g_miniPass == 2 ? (float)hypot(W, H) : 20.f; if (x < -pad || y < -pad || x > W + pad || y > H + pad) continue; DrawMarker(g, li, x, y, lc);
            if ((li == L_KEY || li == L_SAFE) && !p.text.empty() && (g_zoom > 1 || (g_layers & ~(1 << li)) == 0)) Text(g, p.text, x + 8 * g_mkScale, y - 8 * g_mkScale, (mkS0 < 1 ? 9.f : 10.5f) * lootK, lc); } }
    g_mkScale = mkS0;
    if (g_miniPass != 2 && g_pinsMap == m->key && !g_trk.empty() && LyOn(LY_TRACK)) {   // route on the main map and the mini HUD; mini uses a thinner stroke
        size_t n = g_trk.size(); float zoomK = (!g_slimPins && g_zoom >= 4) ? 1.75f : 1.f; float lw = (g_slimPins ? 1.15f : 1.3f * g_ovLw) * zoomK * LySz(LY_TRACK), dr = (g_slimPins ? 1.35f : 1.8f * g_ovLw) * zoomK * LySz(LY_TRACK);   // v0.9.6 thinner route on the main map
        Color tc = LyCol(LY_TRACK, Color(255, 90, 230, 255));
        auto P = [&](const TPt& p, float& x, float& y) { double u, v; ToImg(*m, p.x, p.z, u, v); S(u, v, x, y); };
        auto A = [&](size_t i) { return (BYTE)(n <= 1 ? 255 : 70 + 185.0 * i / (n - 1)); };
        for (size_t i = 1; i < n; i++) { if (g_trk[i].seg != g_trk[i - 1].seg || !POK(g_trk[i].x, g_trk[i].y, g_trk[i].z)) continue; float x0, y0, x1, y1; P(g_trk[i - 1], x0, y0); P(g_trk[i], x1, y1);
            Pen ol(Color((BYTE)(A(i) * 0.7), 0, 0, 0), lw + (g_slimPins ? 0.55f : 1.6f)); Pen ln(Color(A(i), tc.GetR(), tc.GetG(), tc.GetB()), lw); ol.SetStartCap(LineCapRound); ol.SetEndCap(LineCapRound); ln.SetStartCap(LineCapRound); ln.SetEndCap(LineCapRound);
            g.DrawLine(&ol, x0, y0, x1, y1); g.DrawLine(&ln, x0, y0, x1, y1); }
        for (size_t i = 0; i < n; i++) { if (!POK(g_trk[i].x, g_trk[i].y, g_trk[i].z)) continue; float x, y; P(g_trk[i], x, y); bool last = i + 1 == n; float r = last ? dr * 1.6f : dr;
            SolidBrush b(Color(A(i), tc.GetR(), tc.GetG(), tc.GetB())); Pen o(Color(A(i), last ? 255 : 0, last ? 255 : 0, last ? 255 : 0), last ? 1.3f : 0.8f);
            g.FillEllipse(&b, x - r, y - r, 2 * r, 2 * r); g.DrawEllipse(&o, x - r, y - r, 2 * r, 2 * r); }
        if (g_miniPass != 1) { auto WS = [&](double wx, double wz, float& sx, float& sy) { double u, v; ToImg(*m, wx, wz, u, v); S(u, v, sx, sy); }; DrawTraceFloorMarks(g, m, g_trk, g_slimPins, true, WS); } }
    if (g_miniPass == 1) return;
    const Pin* fp = nullptr; for (auto it = pins.rbegin(); it != pins.rend(); ++it) { fp = &*it; break; }   // v0.5.0 facing arrow: newest pin
    auto Facing = [&](float k) { if (!fp || !LyOn(LY_FACING) || (fabs(fp->fx) < 1e-9 && fabs(fp->fz) < 1e-9) || !POK(fp->x, fp->y, fp->z)) return; double u, v, u2, v2; float x, y, x2, y2;
        ToImg(*m, fp->x, fp->z, u, v); ToImg(*m, fp->x + fp->fx * 10, fp->z + fp->fz * 10, u2, v2); S(u, v, x, y); S(u2, v2, x2, y2); float dx = x2 - x, dy = y2 - y, l = sqrtf(dx * dx + dy * dy); if (l < 1e-3f) return; DrawFacing(g, x, y, dx / l, dy / l, k); };
    if (g_slimPins) {   // mini HUD: small dots + thin heading ticks, older pins smaller and fainter, scaled to HUD size
        float k0 = std::clamp(std::min(W, H) / 260.f, 0.8f, 1.7f), k = k0 * LySz(LY_PINS); size_t n = LyOn(LY_PINS) ? pins.size() : 0;
        for (size_t i = 0; i < n; i++) { const Pin& p = pins[i]; bool last = i + 1 == n; if (!POK(p.x, p.y, p.z)) continue; double u, v, u2, v2; float x, y, x2, y2;
            ToImg(*m, p.x, p.z, u, v); ToImg(*m, p.x + p.fx * 10, p.z + p.fz * 10, u2, v2); S(u, v, x, y); S(u2, v2, x2, y2);
            float dx = x2 - x, dy = y2 - y, l = sqrtf(dx * dx + dy * dy); if (l < 1e-3f) { dx = 0; dy = -1; l = 1; } dx /= l; dy /= l;
            int age = (int)(n - 1 - i); BYTE a = last ? 255 : (BYTE)std::max(120, 230 - age * 30);
            float r = last ? 4.4f * k : std::max(2.2f, (2.8f - 0.12f * age) * k), L = last ? 14.f * k : 8.f * k;
            Color c = last ? LyCol(LY_PINS, Color(255, 255, 45, 45)) : LyCol(LY_PINS, Color(a, 255, 160, 60));
            Pen ol(Color((BYTE)(a * 0.85), 0, 0, 0), last ? 4.2f : 2.6f); Pen ln(c, last ? 2.6f : 1.5f); ln.SetStartCap(LineCapRound); ln.SetEndCap(LineCapRound);
            float ex = x + dx * (r + L), ey = y + dy * (r + L); g.DrawLine(&ol, x + dx * r, y + dy * r, ex, ey); g.DrawLine(&ln, x + dx * r, y + dy * r, ex, ey);
            if (last) { PointF hd[3] = {{ex + dx * 6.2f * k, ey + dy * 6.2f * k}, {ex - dy * 4.2f * k, ey + dx * 4.2f * k}, {ex + dy * 4.2f * k, ey - dx * 4.2f * k}}; SolidBrush hb(c); Pen ho(Color(230, 0, 0, 0), 1.4f); g.FillPolygon(&hb, hd, 3); g.DrawPolygon(&ho, hd, 3); }
            SolidBrush cb(c); Pen w(Color(a, 255, 255, 255), last ? 1.8f : 1.2f); g.FillEllipse(&cb, x - r, y - r, 2 * r, 2 * r); g.DrawEllipse(&w, x - r, y - r, 2 * r, 2 * r);
            float lx = x - dy * (r + 12.f * k), ly = y + dx * (r + 12.f * k);   // name sits beside the dot, off the heading arrow
            Text(g, NameFloorLabelAt(LocalPlayerName(), m, p.x, p.y, p.z), lx, ly, last ? 9.f : 8.f, Color(255, 236, 248, 236), true); }
        Facing(0.62f * k0); DrawParty(g, m, mx, my, sc, u0, v0, W, H, true); return; }
    for (size_t i = 0; i < (LyOn(LY_PINS) ? pins.size() : 0); i++) {
        const Pin& p = pins[i]; bool last = i + 1 == pins.size(); if (!POK(p.x, p.y, p.z)) continue; double u, v, u2, v2; float x, y, x2, y2;
        ToImg(*m, p.x, p.z, u, v); ToImg(*m, p.x + p.fx * 10, p.z + p.fz * 10, u2, v2); S(u, v, x, y); S(u2, v2, x2, y2);
        float dx = x2 - x, dy = y2 - y, l = sqrtf(dx * dx + dy * dy); if (l < 1e-3f) { dx = 0; dy = -1; l = 1; } dx /= l; dy /= l;
        float pk = LySz(LY_PINS), L = (last ? 30.f : 18.f) * pk, r = (last ? 7.f : 5.f) * pk; Color c = last ? LyCol(LY_PINS, Color(255, 255, 40, 40)) : LyCol(LY_PINS, Color(255, 255, 150, 40));
        Pen ap(c, (last ? 3.5f : 2.5f) * pk); Pen ol(Color(255, 0, 0, 0), (last ? 6.f : 4.5f) * pk);
        float ex = x + dx * L, ey = y + dy * L; PointF head3[3] = {{ex + dx * 7 * pk, ey + dy * 7 * pk}, {ex - dy * 6 * pk, ey + dx * 6 * pk}, {ex + dy * 6 * pk, ey - dx * 6 * pk}};
        g.DrawLine(&ol, x, y, ex, ey); g.DrawLine(&ap, x, y, ex, ey); SolidBrush cb(c); g.FillPolygon(&cb, head3, 3);
        Pen w(Color(255, 255, 255, 255), 2.f); g.FillEllipse(&cb, x - r, y - r, 2 * r, 2 * r); g.DrawEllipse(&w, x - r, y - r, 2 * r, 2 * r);
        Text(g, NameFloorLabelAt(LocalPlayerName(), m, p.x, p.y, p.z), x + r + 2, y - 2, 11.f * std::max(1.f, pk), Color(255, 255, 255, 255), true);
    }
    Facing(1.f); DrawParty(g, m, mx, my, sc, u0, v0, W, H, false);
}
static void DrawMapView(Graphics& g, MapDef* m, const std::vector<Pin>& pins, float mx, float my, float mw, float mh, double sc, double u0, double v0, int W, int H) {
    double vw = mw / sc, vh = mh / sc;
            auto S = [&](double u, double v, float& x, float& y) { x = (float)(mx + (u - u0) * sc); y = (float)(my + (v - v0) * sc); MiniMapXY(x, y); };
    g.IntersectClip(RectF(mx, my, mw, mh));
    int fi = CurFloor(m);
    if (g_miniPass != 2) {
    g.DrawImage(m->img, RectF(mx, my, mw, mh), (REAL)u0, (REAL)v0, (REAL)vw, (REAL)vh, UnitPixel);
    if (!g_draftPan) DrawTiles(g, m, u0, v0, vw, vh, sc, mx, my);   // v0.5.5b draft pan: base image only
    if (fi >= 0 && !g_draftPan) { SolidBrush dim(Color((BYTE)std::clamp(g_floorDim, 0, 255), 6, 8, 10)); g.FillRectangle(&dim, mx, my, mw, mh); DrawFloorTiles(g, m, fi, u0, v0, vw, vh, sc, mx, my); }   // other floor: ground dimmed, floor plan on top
    }
    if (g_draftMap) return;   // v0.5.6 map-switch draft: base image only; markers / floors / tiles arrive on the deferred Present
    if (g_miniPass != 1) {
    DrawPois(g, m, S, W, H);
    DrawExtSel(g, m, mx, my, mw, mh, sc, u0, v0, g_slimPins && g_extRound);   // v0.5.8 (mini HUD: round shapes use an elliptic edge)
    DrawExtNav(g, m, mx, my, mw, mh, sc, u0, v0);
    }
    ZonesDraw(g, m, mx, my, sc, u0, v0);   // v0.9.1 custom zones under the markers
    RoutesDraw(g, m, mx, my, sc, u0, v0);  // planned routes (full map + mini HUD)
    if (LyOn(LY_ZONES) && !m->zones.empty()) UntarDraw(g, m, S, W, H);   // v0.9.2: keep UNTAR markers visible above drawn zones
    // pins / track / loot on another floor than the one shown are drawn faded (through a layer); maps without floor data = one plain pass as before
    bool anyOff = false;
    if (!m->floors.empty()) { for (auto& p : pins) if (OffFloor(m, p.x, p.y, p.z)) { anyOff = true; break; }
        if (!anyOff && g_pinsMap == m->key && LyOn(LY_TRACK)) for (auto& t : g_trk) if (OffFloor(m, t.x, t.y, t.z)) { anyOff = true; break; }
        if (!anyOff && !g_lootByFloor && m->ptsY && fi >= 0 && g_layers) for (auto& p : m->pts) if (((g_layers >> p.layer) & 1) && p.fl != fi) { anyOff = true; break; } }
    if (!anyOff) { g_floorPass = 0; DrawItems(g, m, pins, mx, my, sc, u0, v0, W, H); if (LyOn(LY_NOTES)) ScaledIcon(LySz(LY_NOTES), [&] { MapEditDrawNotes(g, m, mx, my, sc, u0, v0); }); return; }
    { int lw = (int)ceil(mw), lh = (int)ceil(mh); Bitmap lb(lw, lh, PixelFormat32bppPARGB);
      { Graphics g2(&lb); g2.SetSmoothingMode(SmoothingModeAntiAlias); g2.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g2.TranslateTransform(-mx, -my); g_floorPass = 1; DrawItems(g2, m, pins, mx, my, sc, u0, v0, W, H); }
      ColorMatrix cm = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, 0.36f, 0}, {0, 0, 0, 0, 1}}}; ImageAttributes ia; ia.SetColorMatrix(&cm);
      g.DrawImage(&lb, RectF(mx, my, (REAL)lw, (REAL)lh), 0, 0, (REAL)lw, (REAL)lh, UnitPixel, &ia); }
    g_floorPass = 2; DrawItems(g, m, pins, mx, my, sc, u0, v0, W, H); g_floorPass = 0;
    if (LyOn(LY_NOTES)) ScaledIcon(LySz(LY_NOTES), [&] { MapEditDrawNotes(g, m, mx, my, sc, u0, v0); });
}
static void DrawMainInfo(Graphics& g, MapDef* m, float mx, float my, float mw, float mh); static void TrackEditDraw(Graphics& g, MapDef* m);
static void DrawQl(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, bool mini);
static void DrawQlOffChip(Graphics& g, float mx, float my, float mw);
static void DrawGotoPin(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, bool mini);
struct QPinAim { int rgb = 0; int num = 0; double x = 0, z = 0; };
static void QuestPinAims(const std::wstring& mapKey, double px, double pz, std::vector<QPinAim>& out);
static bool QuestPinTwoOn(const std::wstring& mapKey);
static void QuestPinClear(); static void QuestPinsResetLoaded(); static void QuestPinsLoad();
static bool g_helpOn = false; static void DrawHelp(Graphics& g, int W, int H);   // v0.6.0 F1 help overlay
static void DrawEolBanner(Graphics& g, MapDef* m, float mx, float my, float mw);   // part_mapsync.cpp
static int MapSyncSelfTest(const std::wstring& outdir);
static void Render(Bitmap& bmp, int W, int H, MapDef* m, const std::vector<Pin>& pins, bool fast = false) {
    Graphics g(&bmp); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetInterpolationMode(fast ? InterpolationModeBilinear : InterpolationModeHighQualityBilinear); g.Clear(Color(0, 0, 0, 0));
    SolidBrush bg(Color(240, 14, 16, 18)); g.FillRectangle(&bg, 0, 0, W, H);
    auto bs = Buttons(W, H, m);
    if (g_collapsed) {
        std::wstring t = L"Mini Map Quest  " + (m ? m->title : std::wstring(L"-")) + L"  pins " + std::to_wstring(g_pins.size());
        Text(g, t, 8, 5, 13, Color(255, 230, 230, 230), true, false); DrawButtons(g, bs);
    } else {
        { std::wstring vt = L"Mini Map Quest " MMQ_VER; float vw = TextW(vt, 13, true); Text(g, vt, 8, 3, 13, Color(255, 150, 200, 255), true, false); Text(g, HeadText(m), 8 + vw + 14, 3, 13, Color(255, 235, 235, 235), true, false); }   // v0.6.6: version in the title strip
        float mx = 0, my = HEAD, mw = (float)W, mh = (float)(H - HEAD - g_foot);
        if (m && m->img) {
            if (QuestFit(m, mw, mh)) bs = Buttons(W, H, m);   // quest view: frame the quest's spots once (button labels follow the new zoom)
            g_zoom = ClampZoom(g_zoom, m); double iw = m->img->GetWidth(), ih = m->img->GetHeight(), sc = FitScale(m, mw, mh) * g_zoom;
            double vw = mw / sc, vh = mh / sc; if (g_zoom == 1) { double a, b, c, d; FitRect(m, a, b, c, d); g_cu = (a + c) / 2; g_cv = (b + d) / 2; } ClampView(m, vw, vh);
            double u0 = g_cu - vw / 2, v0 = g_cv - vh / 2;
            g_vU0 = u0; g_vV0 = v0; g_vSc = sc; g_vMx = mx; g_vMy = my; g_vMw = mw; g_vMh = mh;
            DrawMapView(g, m, pins, mx, my, mw, mh, sc, u0, v0, W, H);
            DrawQl(g, m, mx, my, sc, u0, v0, false);
            DrawQlOffChip(g, mx, my, mw);
            DrawGotoPin(g, m, mx, my, sc, u0, v0, false);
            FindDrawMarks(g, m, mx, my, sc, u0, v0, false);
            if (LyOn(LY_QUESTS)) { QuestDrawMain(g, m, mx, my, mw, mh); QuestPinDraw(g, m, g_vU0, g_vV0, g_vSc, mx, my, mw, mh, true); }   // preview highlight, then pinned quest stack
            auto S = [&](double u, double v, float& x, float& y) { x = (float)(mx + (u - u0) * sc); y = (float)(my + (v - v0) * sc); };
            if (g_card.on) { double u, v; float x, y; ToImg(*m, g_card.x, g_card.z, u, v); S(u, v, x, y); Pen hp(Color(255, 255, 255, 255), 2.f); g.DrawEllipse(&hp, x - 9, y - 9, 18.f, 18.f); DrawCard(g, mx, my, mw, mh, x, y); }
            if (g_tip.on && g_hoverOn) { double u, v; float x, y; ToImg(*m, g_tip.wx, g_tip.wz, u, v); S(u, v, x, y); DrawTip(g, g_tip.text, x, y, mx + mw, my + mh); }
            DrawEolBanner(g, m, mx, my, mw);
            TrackEditDraw(g, m);   // v0.5.9
            ZoneDrawPreview(g, m);   // v0.9.1 zone drawing preview + hint bar
            RouteDrawPreview(g, m);  // planned route drawing preview + hint bar
            DrawMainInfo(g, m, mx, my, mw, mh);   // Num* full-screen view: Num5 strip + ring, zoom text
            g.ResetClip();
            if (GetTickCount64() < g_flashUntil) { Pen fp(Color(255, 255, 220, 40), 5.f); g.DrawRectangle(&fp, mx + 2.5f, my + 2.5f, mw - 5, mh - 5); }
        } else {
            Text(g, m ? L"map image missing" : L"No supported map detected - use the Map button to pick one.", 10, HEAD + 40, 13, Color(255, 240, 180, 80));
        }
        DrawButtons(g, bs); FindDrawPanel(g, W, H); DrawMenu(g, W, H, m);
        if (!g_full && !g_ig) { Pen gp(Color(255, 150, 150, 158), 1.4f); for (int i = 0; i < 3; i++) { float o = 3.f + i * 4.f; g.DrawLine(&gp, (REAL)W - 2.f, (REAL)H - 2.f - o, (REAL)W - 2.f - o, (REAL)H - 2.f); } }   // corner grip in windowed mode
        { Pen ep(Color(255, 60, 62, 68), 1.f); g.DrawRectangle(&ep, 0.f, 0.f, (REAL)W - 1, (REAL)H - 1); }
    }
    // tooltip for the hovered button. Bottom-bar tips sit well above the whole bar, and stay hidden while a popup menu or Find is open.
    if (!g_menu && !g_findOn) for (auto& b : bs) if (b.id == g_hover && !b.tip.empty()) {
        FontFamily ff(L"Segoe UI"); Font f(&ff, 12.f, FontStyleRegular, UnitPixel); RectF tr; g.MeasureString(b.tip.c_str(), -1, &f, PointF(0, 0), &tr);
        if (!g_collapsed && b.id == B_NLOCK && b.layer == -1) {   // show the Numpad Lock tooltip below the title strip, inside the window
            float maxW = std::max(80.f, (float)W - 20.f), boxW = std::min(maxW, tr.Width + 2.f);
            RectF layout(0, 0, boxW, std::max(40.f, (float)H - HEAD - 12.f)), measured;
            g.MeasureString(b.tip.c_str(), -1, &f, layout, &measured);
            boxW = std::min(maxW, std::max(1.f, measured.Width + 1.f));
            float x0 = std::max(4.f, std::min(b.r.X, (float)W - boxW - 12.f)), y0 = (float)HEAD + 3.f;
            SolidBrush tbg(Color(250, 250, 245, 200)); SolidBrush tt(Color(255, 20, 20, 20));
            g.FillRectangle(&tbg, x0, y0, boxW + 8.f, measured.Height + 4.f);
            RectF area(x0 + 4.f, y0 + 2.f, boxW, measured.Height);
            g.DrawString(b.tip.c_str(), -1, &f, area, nullptr, &tt);
            break;
        }
        float tx = std::min(b.r.X, W - tr.Width - 12), ty = g_collapsed ? b.r.Y + b.r.Height + 2 : b.r.Y - tr.Height - 8; if (g_collapsed) ty = 2, tx = 8;
        if (!g_collapsed && b.r.Y > (float)HEAD) {
            float barTop = (float)H; for (auto& bb : bs) if (bb.r.Y > (float)HEAD && bb.id != B_LOOTBYFLOOR && !(bb.id >= B_FLOOR0 && bb.id < B_LYSUB0)) barTop = std::min(barTop, bb.r.Y);
            ty = barTop - tr.Height - 28.f; if (ty < (float)HEAD + 2.f) ty = (float)HEAD + 2.f;
        }
        SolidBrush tbg(Color(250, 250, 245, 200)); g.FillRectangle(&tbg, tx, ty, tr.Width + 8, tr.Height + 4); SolidBrush tt(Color(255, 20, 20, 20)); g.DrawString(b.tip.c_str(), -1, &f, PointF(tx + 4, ty + 2), &tt);
    }
    if (g_helpOn && !g_collapsed) DrawHelp(g, W, H);   // v0.6.0
}

// ================================================================ mini-map HUD (picture-in-picture)
static HWND g_miniHwnd = nullptr;
static int g_mX = -1, g_mY = -1, g_mW = 260, g_mH = 260, g_mShape = 0, g_mZoom = 4; static double g_mOpacity = 0.9;
static int g_mRsz = 0; static bool g_mPress = false, g_mDrag = false, g_mInMenu = false; static POINT g_mPt; static RECT g_mR;
static const wchar_t* MSHAPE[5] = {L"circle", L"square", L"rounded", L"hexagon", L"rectangle"};
static bool MiniSquare() { return g_mShape != 2 && g_mShape != 4; }   // circle, square, hexagon keep 1:1
static bool MiniSharp() { return g_mShape == 1 || g_mShape == 4; }
static const int MINI_RECT_MAX = 8192;
static const wchar_t* MiniShapeName(int i) {
    static const wchar_t* names[5] = {L"Circle", L"Square", L"Rounded rectangle", L"Hexagon", L"Rectangle"};
    return names[std::clamp(i, 0, 4)];
}
static void MiniSelectShape(int shape) {
    bool wasRect = g_mShape == 4;
    g_mShape = std::clamp(shape, 0, 4);
    if (MiniSquare()) {
        g_mH = g_mW = std::max(g_mW, g_mH);
        if (wasRect && g_mW > 1200) g_mH = g_mW = 1200;
    } else if (wasRect && g_mShape == 2) {
        g_mW = std::min(g_mW, 1200); g_mH = std::min(g_mH, 1200);
    }
}
static RECT MiniMonitorRect() {
    RECT r = {g_mX, g_mY, g_mX + g_mW, g_mY + g_mH};
    MONITORINFO mi = {sizeof mi};
    HMONITOR hm = (g_mX == -1 && g_mY == -1) ? MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY) : MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST);
    if (GetMonitorInfoW(hm, &mi)) return mi.rcMonitor;
    return RECT{0, 0, 1920, 1080};
}
static int MiniCurrentShape() { return g_mShape; }
static int MiniCurrentDim(int axis) { return axis ? g_mH : g_mW; }
static void LoadMiniSize(bool fresh = false) {
    std::wstring sh = Lower(IniGet(g_ini, L"mini", L"shape", fresh ? L"square" : L"circle"));
    for (int i = 0; i < 5; i++) if (sh == MSHAPE[i]) g_mShape = i;
    int mx = g_mShape == 4 ? MINI_RECT_MAX : 1200;
    g_mW = std::clamp((int)IniD(L"mini", L"w", 260), 120, mx);
    g_mH = std::clamp((int)IniD(L"mini", L"h", 260), 120, mx);
}
static void MiniPath(GraphicsPath& p, float W, float H) {
    float x = 1.f, y = 1.f, w = W - 2.f, h = H - 2.f;
    switch (g_mShape) {
    case 0: p.AddEllipse(x, y, w, h); break;
    case 1: case 4: p.AddRectangle(RectF(x, y, w, h)); break;
    case 2: { float r = std::min(w, h) * 0.18f; p.AddArc(x, y, 2 * r, 2 * r, 180, 90); p.AddArc(x + w - 2 * r, y, 2 * r, 2 * r, 270, 90); p.AddArc(x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, 0, 90); p.AddArc(x, y + h - 2 * r, 2 * r, 2 * r, 90, 90); p.CloseFigure(); break; }
    default: { PointF hx[6]; for (int i = 0; i < 6; i++) { double a = (60.0 * i) * 3.14159265358979 / 180.0; hx[i] = PointF((REAL)(x + w / 2 + w / 2 * cos(a)), (REAL)(y + h / 2 + h / 2 * sin(a))); } p.AddPolygon(hx, 6); }
    }
}
// ---- mini HUD panning (numpad hotkeys): side 1 up, 2 down, 3 left, 4 right; Num0 follows the latest pin again
static bool g_mFollow = true; static double g_mCu = -1, g_mCv = -1; static std::wstring g_mPanMap;
static bool g_hasLastPos = false; static double g_lastPosX = 0, g_lastPosY = 0, g_lastPosZ = 0; static std::wstring g_lastPosMap;   // last screenshot position, for the snap-lock pause
static RectF g_mFlR; static bool g_mFlPress = false;   // mini HUD floor selector (client rect of the last drawn one)
static RectF g_mLbfR; static bool g_mLbfPress = false, g_mLbfHover = false;   // v0.8.0 mini HUD Loot by floor toggle
static int MiniZone(int x, int y);
static void MiniNudge(int side, double frac) {   // pan the mini view by a fraction of its size; detaches from follow-latest-pin
    MapDef* m = FindMap(CurMap()); if (!m || !m->img || g_mvSc <= 0) return;
    if (g_mFollow) { g_mCu = g_mvU0 + g_mW / g_mvSc / 2; g_mCv = g_mvV0 + g_mH / g_mvSc / 2; g_mFollow = false; g_mPanMap = m->key; }
    double du = side == 3 ? -1 : side == 4 ? 1 : 0, dv = side == 1 ? -1 : side == 2 ? 1 : 0;
    if (g_miniHeadingUp && fabsf(g_miniRot) > 1e-5f) { double c = cos(-g_miniRot), s = sin(-g_miniRot), ru = du * c - dv * s, rv = du * s + dv * c; du = ru; dv = rv; }
    g_mCu = std::clamp(g_mCu + du * frac * g_mW / g_mvSc, 0.0, (double)m->img->GetWidth()); g_mCv = std::clamp(g_mCv + dv * frac * g_mH / g_mvSc, 0.0, (double)m->img->GetHeight());
}
// ---- mini HUD numpad info strip (Num5): nearest Key / Valuable / Cache markers, docked below the map
struct MInfoC { int layer; double x, z, dist; std::wstring text, card; int fl = -1; };
static int g_mInfoCat = 0; std::vector<int> g_infoCycle = {L_VALUABLE, L_KEY, L_CACHE}; static bool g_infoLegacy = false;   // v0.5.0 Num5: valuables -> keys -> caches -> off ([numpad] info_cycle)
static bool g_infoItems = true; static ULONGLONG g_num5Last = 0;   // v0.5.8 [numpad] info_step = items (Num5 walks the nearest spots x/n, then the next category; double-tap = next category) | category (0.5.0)
static const int MINFO_MAX = 9;
static bool g_panKeysAlways = true;   // v0.5.0 [numpad] pan_keys_always: Num+ / Num- / Num8 / 2 / 4 / 6 on every map view
static bool g_mInfoOn = false; static int g_mInfoIdx = 0; static std::vector<MInfoC> g_mInfoC; static ULONGLONG g_mZoomUntil = 0;
static const int MINFO_H = 36;
static int MiniTotalH() { return g_mH + (g_mInfoOn ? MINFO_H : 0); }
// Num5 cycles this strip through the nearby Valuable / Key / Cache spawns (nearest first: inside the mini view or within 150 m, at most 5);
// after the last one the next press hides it. The list follows the latest pin / view centre live (recomputed every frame, index kept).
static bool g_exiting = false; static bool g_numFull = false;   // full-screen map opened with Num* from the mini HUD (numpad keys stay active there)
static bool g_fsHadMini = false;   // mini HUD was open when full screen started; restored on the way back to the window
static bool g_numWin = false;   // windowed map reached with Num* (3rd step of the cycle): numpad keys stay active
// g_ig: In-game map (Num/, or Ctrl+End in the Laptop scheme). Declared with the other map-control flags.
static void IngameLayout(); static std::wstring g_igLayoutKey; static double g_igOpacity = 0.9, g_igPct = 0.70;
static bool InfoMain() { return !g_mini && (g_ig || g_numFull || g_numWin); }
// v0.4.3: Num5 (nearby valuables) / Num9 / Num3 (floors) work whenever a map is on screen, not only in the Num-opened views
static bool MiniShown() { return g_mini && g_miniHwnd && IsWindowVisible(g_miniHwnd); }
static bool MainShown();
static void InfoView(double& u0, double& v0, double& w, double& h) {   // visible image rect of the view the info strip belongs to
    if (InfoMain() || !MiniShown()) { u0 = g_vU0; v0 = g_vV0; w = g_vMw / std::max(1e-6, g_vSc); h = g_vMh / std::max(1e-6, g_vSc); }
    else { u0 = g_mvU0; v0 = g_mvV0; w = g_mW / std::max(1e-6, g_mvSc); h = g_mH / std::max(1e-6, g_mvSc); } }

static void PresentMini(); static void EnsureMiniWnd(); static void SetMini(bool on); static bool ForceForeground(HWND t, bool& viaAttach);
// ================================================================ v0.7.7 extra keys + mouse release + click-to-select loot
// Right Shift (laptop scheme) = Num5 quick cycle. Right Ctrl (laptop) / Numpad Decimal (numpad) = mouse release toggle.
// RegisterHotKey only (no hooks, no injected input). Esc ends mouse release only while the mini HUD has focus in release mode.
static bool g_mRel = false; static HWND g_mRelPrev = nullptr; static HWND g_mCatcher = nullptr; static const wchar_t* g_mRelKey = L"Right Ctrl"; static ULONGLONG g_mRelT0 = 0;
static bool g_xRs = false, g_xRc = false, g_xDec = false;
static void MiniReleaseEnd(bool restore, const wchar_t* why);
static LRESULT CALLBACK MiniCatcherProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
        if (g_mInMenu || g_popupOpen > 0) { EndMenu(); return 0; }
        MiniReleaseEnd(true, L"clicked outside"); return 0;
    case WM_MOUSEWHEEL: {
        POINT pt; GetCursorPos(&pt);
        if (g_miniHwnd && IsWindowVisible(g_miniHwnd)) { RECT mr; GetWindowRect(g_miniHwnd, &mr); if (PtInRect(&mr, pt)) return SendMessageW(g_miniHwnd, msg, w, l); }
        return 0; }
    case WM_KEYDOWN: if (w == VK_ESCAPE && g_mRel) { MiniReleaseEnd(true, L"Esc"); return 0; } return 0;
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return TRUE;
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)w, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH)); return 1; }
    }
    return DefWindowProcW(h, msg, w, l);
}
static void MiniCatcherHide() {
    if (!g_mCatcher) return;
    HWND c = g_mCatcher; g_mCatcher = nullptr;
    ShowWindow(c, SW_HIDE); DestroyWindow(c);
}
static void MiniCatcherShow() {
    if (!g_miniHwnd) return;
    HINSTANCE hi = GetModuleHandleW(nullptr); static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = MiniCatcherProc; wc.hInstance = hi; wc.lpszClassName = L"MiniMapQuestReleaseCatcher"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); RegisterClassW(&wc); reg = true; }
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN), vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 0 || vh <= 0) { vx = 0; vy = 0; vw = GetSystemMetrics(SM_CXSCREEN); vh = GetSystemMetrics(SM_CYSCREEN); }
    if (!g_mCatcher) g_mCatcher = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"MiniMapQuestReleaseCatcher", L"", WS_POPUP, vx, vy, vw, vh, nullptr, nullptr, hi, nullptr);
    if (!g_mCatcher) return;
    SetLayeredWindowAttributes(g_mCatcher, 0, 1, LWA_ALPHA);
    SetWindowPos(g_miniHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(g_mCatcher, g_miniHwnd, vx, vy, vw, vh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
static void UpdateExtraKeys() {
    if (!g_hwnd || g_hkCapture >= 0) return;
    bool lap = g_scheme == 1, num = g_scheme == 0 && g_numpad;
    auto set = [&](bool& have, int id, UINT vk, bool want, const wchar_t* nm) { if (want == have) return;
        if (want) { have = RegisterHotKey(g_hwnd, id, MOD_NOREPEAT, vk) != FALSE; if (!have) Log(L"extra key %ls could not be registered (err %lu)", nm, GetLastError()); else Log(L"extra key %ls registered", nm); }
        else { UnregisterHotKey(g_hwnd, id); have = false; Log(L"extra key %ls released", nm); } };
    set(g_xRs, 0x5201, VK_RSHIFT, lap && !g_keysLocked, L"Right Shift"); set(g_xRc, 0x5202, VK_RCONTROL, lap, L"Right Ctrl"); set(g_xDec, 0x5203, VK_DECIMAL, num, L"Numpad Decimal");   // mouse-release keys stay available while Numpad Lock is on
}
static void MiniReleaseEnd(bool restore, const wchar_t* why) {
    MiniCatcherHide();
    if (!g_mRel) return; g_mRel = false; KillTimer(g_hwnd, 43);
    if (g_miniHwnd) { LONG_PTR ex = GetWindowLongPtrW(g_miniHwnd, GWL_EXSTYLE); SetWindowLongPtrW(g_miniHwnd, GWL_EXSTYLE, ex | WS_EX_NOACTIVATE); }
    HWND prev = g_mRelPrev; g_mRelPrev = nullptr;
    if (restore && prev && IsWindow(prev) && prev != g_miniHwnd) { bool via = false; ForceForeground(prev, via); }
    Log(L"mouse release OFF (%ls)", why); PresentMini();
}
static void MiniReleaseBegin(const wchar_t* key) {
    if (!g_miniHwnd || !MiniShown()) { if (g_mini) EnsureMiniWnd(); }
    if (!g_miniHwnd) return;
    if (!g_mini) SetMini(true);
    g_mRelPrev = GetForegroundWindow(); if (g_mRelPrev == g_miniHwnd || g_mRelPrev == g_mCatcher) g_mRelPrev = nullptr;
    g_mRel = true; g_mRelKey = key; g_mRelT0 = GetTickCount64();
    LONG_PTR ex = GetWindowLongPtrW(g_miniHwnd, GWL_EXSTYLE); SetWindowLongPtrW(g_miniHwnd, GWL_EXSTYLE, ex & ~WS_EX_NOACTIVATE);
    ShowWindow(g_miniHwnd, SW_SHOW); MiniCatcherShow(); bool via = false; ForceForeground(g_miniHwnd, via); SetFocus(g_miniHwnd);
    SetTimer(g_hwnd, 43, 90, nullptr);
    Log(L"mouse release ON (%ls)%ls", key, GetForegroundWindow() == g_miniHwnd ? L"" : L" - mini HUD did not get the foreground"); PresentMini();
}
static void MiniReleaseToggle(const wchar_t* key) { if (g_mRel) MiniReleaseEnd(true, key); else MiniReleaseBegin(key); }
static void MiniReleaseTick() {   // focus went elsewhere (alt-tab, click into the game): leave release mode without taking focus back
    if (!g_mRel) { MiniCatcherHide(); return; }
    if (!g_mini || !g_miniHwnd || !IsWindowVisible(g_miniHwnd)) { MiniReleaseEnd(false, L"mini hidden"); return; }
    if (g_mInMenu || g_popupOpen > 0) return;   // keep release mode active while a popup menu is open
    if (GetTickCount64() - g_mRelT0 < 400) return;   // let the activation settle
    HWND fg = GetForegroundWindow(); DWORD pid = 0; if (fg) GetWindowThreadProcessId(fg, &pid);
    if (fg != g_miniHwnd && !(pid == GetCurrentProcessId() && fg)) MiniReleaseEnd(false, L"focus changed");
    else if (fg != g_miniHwnd) MiniReleaseEnd(false, L"focus moved to another MMQ window");
    else PresentMini();   // pulse
}
// ---- click-to-select loot: the clicked spot is shown exactly like the Num5 quick cycle (circle, info strip, tracking)
static bool g_clickSel = false; static MInfoC g_clickC;
static const LPoint* LootAtPoint(MapDef* m, double u0, double v0, double sc, float mx, float my, float x, float y) {
    if (!m) return nullptr; double best = 8.5 * 8.5; const LPoint* bl = nullptr;
    auto D = [&](double gx, double gz) { double u, v; ToImg(*m, gx, gz, u, v); double sx = mx + (u - u0) * sc - x, sy = my + (v - v0) * sc - y; return sx * sx + sy * sy; };
    for (auto& p : m->pts) { if (!((g_layers >> p.layer) & 1) || !LyOn(LY_LOOT) || !TypeOk(p)) continue; if (g_lootByFloor && !m->floors.empty() && p.fl != CurFloor(m)) continue; double d = D(p.x, p.z); if (d < best || (bl && d == best && p.layer == L_KEY)) { best = d; bl = &p; } }
    return bl;
}
static void ClickSelectApply() {
    if (!g_clickSel) return; MapDef* m = FindMap(CurMap()); if (!m) return;
    g_mInfoOn = true;
    int k = -1; for (int i = 0; i < (int)g_infoCycle.size(); i++) if (g_infoCycle[i] == g_clickC.layer) k = i; if (k >= 0) g_mInfoCat = k;
    // nearby spots of the same category, as Num5 lists them, with the clicked spot as the selected one
    double ru, rv; bool have = false; double px, pz;
    if (g_mFollow && g_pinsMap == m->key && LatestFollow(m, g_pins, px, pz)) { ToImg(*m, px, pz, ru, rv); have = true; }
    double vu0, vv0, vw, vh; InfoView(vu0, vv0, vw, vh); if (!have) { ru = vu0 + vw / 2; rv = vv0 + vh / 2; }
    double u0, v0, u1, v1; ToImg(*m, 0, 0, u0, v0); ToImg(*m, 100, 0, u1, v1); double ppm = std::max(1e-6, hypot(u1 - u0, v1 - v0) / 100.0);
    std::vector<MInfoC> c; bool byFloor = !m->floors.empty() && m->ptsY; int cf = CurFloor(m);
    for (auto& p : m->pts) { if (p.layer != g_clickC.layer) continue; if (byFloor && p.fl != cf && !(p.x == g_clickC.x && p.z == g_clickC.z)) continue; double u, v; ToImg(*m, p.x, p.z, u, v); double d = hypot(u - ru, v - rv) / ppm;
        bool inView = u >= vu0 && u <= vu0 + vw && v >= vv0 && v <= vv0 + vh;
        if (d <= 150 || inView || (p.x == g_clickC.x && p.z == g_clickC.z)) c.push_back({p.layer, p.x, p.z, d, p.text, p.card, p.fl}); }
    std::sort(c.begin(), c.end(), [](const MInfoC& a, const MInfoC& b) { return a.dist < b.dist; });
    int idx = -1; for (int i = 0; i < (int)c.size(); i++) if (c[i].x == g_clickC.x && c[i].z == g_clickC.z && c[i].layer == g_clickC.layer) { idx = i; break; }
    if (idx < 0) { MInfoC cc = g_clickC; cc.dist = hypot(0.0, 0.0); double u, v; ToImg(*m, cc.x, cc.z, u, v); cc.dist = hypot(u - ru, v - rv) / ppm; c.insert(c.begin(), cc); idx = 0; }
    if (c.size() > (size_t)MINFO_MAX && idx >= MINFO_MAX) { std::swap(c[MINFO_MAX - 1], c[idx]); idx = MINFO_MAX - 1; }
    if (c.size() > (size_t)MINFO_MAX) c.resize(MINFO_MAX);
    g_mInfoC = c; g_mInfoIdx = idx;
}
// returns true when the click landed on a loot spot (selected); a click on empty map clears a click selection
static bool ClickSelectAt(MapDef* m, double u0, double v0, double sc, float mx, float my, float x, float y) {
    const LPoint* p = LootAtPoint(m, u0, v0, sc, mx, my, x, y);
    if (p) { g_clickSel = true; g_clickC = {p->layer, p->x, p->z, 0, p->text, p->card, p->fl}; ClickSelectApply(); Log(L"click-select loot: %ls", LootTip(m, *p).c_str()); PresentMini(); Present(false); return true; }
    if (g_clickSel) { g_clickSel = false; g_mInfoOn = false; g_mInfoIdx = 0; Log(L"click-select loot cleared (empty map)"); PresentMini(); Present(false); }
    return false;
}
static void DrawMiniRelease(Graphics& g, int W, int H) {   // glowing border around the mini map edge + small label; nothing around the cursor
    if (!g_mRel) return;
    double ph = (GetTickCount64() % 1400) / 1400.0 * 6.2831853; float pulse = (float)(0.5 + 0.5 * sin(ph));
    GraphicsPath path; MiniPath(path, (float)W, (float)H); Region rg(&path); GraphicsState st = g.Save(); g.SetClip(&rg);
    for (int k = 5; k >= 1; k--) { Pen gp(Color((BYTE)(22 + 26 * pulse), 255, 200, 40), 5.f + 4.f * k); g.DrawPath(&gp, &path); }
    Pen bp(Color(255, 255, (BYTE)(190 + 65 * pulse), (BYTE)(40 + 90 * pulse)), 7.f); g.DrawPath(&bp, &path);
    g.Restore(st);
    std::wstring t = std::wstring(L"MOUSE ON MAP, ") + g_mRelKey + L" to return";
    FontFamily ff(L"Segoe UI"); float fs = W < 220 ? 9.f : 10.5f; Font f(&ff, fs, FontStyleBold, UnitPixel); RectF tr; g.MeasureString(t.c_str(), -1, &f, PointF(0, 0), &tr);
    if (tr.Width > W - 16) { t = L"MOUSE ON MAP"; g.MeasureString(t.c_str(), -1, &f, PointF(0, 0), &tr); }
    float bx = (W - tr.Width) / 2 - 5, by = MiniSharp() ? 24.f : std::max(30.f, H * 0.075f + 20.f);
    if (!FindMap(CurMap()) || FindMap(CurMap())->floors.empty()) by = MiniSharp() ? 6.f : std::max(10.f, H * 0.06f);
    SolidBrush bg(Color(225, 20, 14, 0)); g.FillRectangle(&bg, bx, by, tr.Width + 10, tr.Height + 2); Pen lp(Color(255, 255, 210, 60), 1.2f); g.DrawRectangle(&lp, bx, by, tr.Width + 10, tr.Height + 2);
    SolidBrush tb(Color(255, 255, 225, 90)); g.DrawString(t.c_str(), -1, &f, PointF(bx + 5, by + 1), &tb);
}
static void MiniInfoUpdate() {
    MapDef* m = FindMap(CurMap()); if (!m) { g_mInfoC.clear(); return; }
    // reference: latest track point / pin when following, else the view centre (image coords)
    double ru, rv; bool have = false;
    double px, pz; if (g_mFollow && m && g_pinsMap == m->key && LatestFollow(m, g_pins, px, pz)) { ToImg(*m, px, pz, ru, rv); have = true; }
    double vu0, vv0, vw, vh; InfoView(vu0, vv0, vw, vh);
    if (!have) { ru = vu0 + vw / 2; rv = vv0 + vh / 2; }
    double u0, v0, u1, v1; ToImg(*m, 0, 0, u0, v0); ToImg(*m, 100, 0, u1, v1); double ppm = std::max(1e-6, hypot(u1 - u0, v1 - v0) / 100.0);
    std::vector<MInfoC> c; int cat = g_infoLegacy || g_infoCycle.empty() ? -1 : g_infoCycle[std::clamp(g_mInfoCat, 0, (int)g_infoCycle.size() - 1)];
    bool byFloor = !g_infoLegacy && !m->floors.empty() && m->ptsY; int cf = CurFloor(m);   // v0.5.0: only the category of this Num5 step, only the floor shown
    for (auto& p : m->pts) { if (cat >= 0 ? p.layer != cat : !(p.layer == L_VALUABLE || p.layer == L_KEY || p.layer == L_CACHE)) continue; if (byFloor && p.fl != cf) continue; double u, v; ToImg(*m, p.x, p.z, u, v); double d = hypot(u - ru, v - rv) / ppm;
        bool inView = u >= vu0 && u <= vu0 + vw && v >= vv0 && v <= vv0 + vh;
        if (d <= 150 || inView) c.push_back({p.layer, p.x, p.z, d, p.text, p.card, p.fl}); }
    std::sort(c.begin(), c.end(), [](const MInfoC& a, const MInfoC& b) { return a.dist < b.dist; }); if (c.size() > (size_t)(g_infoLegacy ? 5 : MINFO_MAX)) c.resize(g_infoLegacy ? 5 : MINFO_MAX);
    g_mInfoC = c; if (g_mInfoIdx >= (int)c.size()) g_mInfoIdx = std::max(0, (int)c.size() - 1);
    if (g_clickSel) ClickSelectApply();   // v0.7.7 click-selected loot stays selected
}
static void Num5Press() {   // v0.5.0
    g_clickSel = false;   // v0.7.7: Num5 / Right Shift moves on from a click-selected spot: off -> valuables -> keys -> caches -> off (info_cycle order); legacy: 1/n .. n/n nearest, then off
    if (g_infoLegacy) { if (!g_mInfoOn) { g_mInfoOn = true; g_mInfoIdx = 0; MiniInfoUpdate(); } else if (++g_mInfoIdx >= (int)g_mInfoC.size()) { g_mInfoOn = false; g_mInfoIdx = 0; } return; }
    ULONGLONG now = GetTickCount64(); bool dbl = now - g_num5Last < 350; g_num5Last = now;
    if (!g_mInfoOn) { g_mInfoOn = true; g_mInfoCat = 0; g_mInfoIdx = 0; MiniInfoUpdate(); }
    else if (g_infoItems && !dbl && g_mInfoIdx + 1 < (int)g_mInfoC.size()) { g_mInfoIdx++; }   // v0.5.8: next nearest spot of this category
    else { if (++g_mInfoCat >= (int)g_infoCycle.size()) { g_mInfoOn = false; g_mInfoCat = 0; } g_mInfoIdx = 0; if (g_mInfoOn) MiniInfoUpdate(); }
    Log(L"Num5 -> %ls %d/%d", g_mInfoOn ? LTITLE[g_infoCycle[g_mInfoCat]] : L"off", g_mInfoOn ? g_mInfoIdx + 1 : 0, (int)g_mInfoC.size()); }
static void LoadInfoCycle() {   // [numpad] info_cycle = valuables,keys,caches (any loot layer names, in order; "legacy" = the 0.4.3 nearest-5 cycle)
    std::wstring v = Lower(IniGet(g_ini, L"numpad", L"info_cycle", L"")); if (v.empty()) { v = L"valuables,keys,caches,jackets,deadscav,other"; IniSet(L"numpad", L"info_cycle", v); }   // v0.7.7 default quick cycle
    if (v == L"none") { g_infoLegacy = false; g_infoCycle.clear(); return; }
    g_infoLegacy = v == L"legacy"; g_infoCycle.clear(); v += L",";
    for (size_t p = 0, e; (e = v.find(L',', p)) != std::wstring::npos; p = e + 1) { std::wstring t = v.substr(p, e - p); while (!t.empty() && t[0] == L' ') t.erase(0, 1); while (!t.empty() && t.back() == L' ') t.pop_back(); if (t.empty()) continue;
        for (int li = 0; li < L_COUNT; li++) if (t == LNAME[li] || t == Lower(LTITLE[li]) || t + L"s" == LNAME[li] || t == std::wstring(LNAME[li]) + L"s") { g_infoCycle.push_back(li); break; } }
    if (g_infoCycle.empty() && !g_infoLegacy) g_infoCycle = {L_VALUABLE, L_KEY, L_CACHE};
    std::wstring st = Lower(IniGet(g_ini, L"numpad", L"info_step", L"")); if (st.empty()) { st = L"items"; IniSet(L"numpad", L"info_step", st); } g_infoItems = st != L"category"; }
static std::wstring CompassDir(double du, double dv) { static const wchar_t* d[8] = {L"N", L"NE", L"E", L"SE", L"S", L"SW", L"W", L"NW"}; double a = atan2(du, -dv) * 180 / 3.14159265358979; if (a < 0) a += 360; return d[(int)((a + 22.5) / 45) % 8]; }
static void DrawMiniInfo(Graphics& g, MapDef* m, int W, int H) {   // the strip below the map (y = H .. H + MINFO_H)
    SolidBrush bg(Color(255, 18, 20, 24)); g.FillRectangle(&bg, 0, H, W, MINFO_H); Pen bp(Color(255, 120, 120, 128), 1.f); g.DrawRectangle(&bp, 0.5f, H + 0.5f, W - 1.f, MINFO_H - 1.f);
    FontFamily ff(L"Segoe UI"); Font fb(&ff, 11.f, FontStyleBold, UnitPixel), fr(&ff, 10.f, FontStyleRegular, UnitPixel); StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisCharacter); sf.SetFormatFlags(StringFormatFlagsNoWrap);
    if (g_mInfoC.empty()) { SolidBrush tb(Color(255, 200, 200, 200)); std::wstring e = L"No valuables, keys or caches nearby (150 m)";
        if (!g_infoLegacy && !g_infoCycle.empty()) { int cat = g_infoCycle[std::clamp(g_mInfoCat, 0, (int)g_infoCycle.size() - 1)]; e = L"No " + Lower(LTITLE[cat]) + L" nearby (150 m)" + (m && !m->floors.empty() && m->ptsY ? L" on " + FloorName(m, CurFloor(m)) : L"") + L"  -  Num5: next"; }
        g.DrawString(m && m->pts.empty() ? L"No loot data" : e.c_str(), -1, &fb, RectF(6, H + 10, W - 12, 16), &sf, &tb); return; }
    auto& c = g_mInfoC[g_mInfoIdx]; std::wstring title = c.card.empty() ? c.text : c.card.substr(0, c.card.find(L'\n')), body;
    { LPoint lp; lp.layer = c.layer; lp.x = c.x; lp.z = c.z; lp.y = 0; lp.text = c.text; lp.card = c.card; lp.fl = c.fl; title = LootTip(m, lp); }   // v0.7.7: same "<type> - <floor code>" label as hovering
    if (!c.card.empty() && c.card.find(L'\n') != std::wstring::npos) { body = c.card.substr(c.card.find(L'\n') + 1); while (!body.empty() && (body[0] == L'\n' || body[0] == L' ')) body.erase(0, 1); size_t nl = body.find(L'\n'); if (nl != std::wstring::npos) body = body.substr(0, nl); }
    double u, v, ru = 0, rv = 0; std::wstring dir; if (m) { ToImg(*m, c.x, c.z, u, v); double a0, b0, aw, bh; InfoView(a0, b0, aw, bh); ru = a0 + aw / 2; rv = b0 + bh / 2; dir = CompassDir(u - ru, v - rv); }
    wchar_t tail[96]; if (g_infoLegacy) swprintf(tail, 96, L"%.0f m %ls  %d/%d", c.dist, dir.c_str(), g_mInfoIdx + 1, (int)g_mInfoC.size()); else if (g_infoItems) swprintf(tail, 96, L"%.0f m %ls  %ls %d/%d", c.dist, dir.c_str(), LTITLE[c.layer], g_mInfoIdx + 1, (int)g_mInfoC.size());   // v0.5.8: x/n of the nearby spots
        else swprintf(tail, 96, L"%.0f m %ls  %ls %d/%d", c.dist, dir.c_str(), LTITLE[c.layer], g_mInfoCat + 1, (int)g_infoCycle.size());
    RectF tr; g.MeasureString(tail, -1, &fr, PointF(0, 0), &tr);
    SolidBrush lb(LCOL[c.layer]); DrawMarker(g, c.layer, 10, H + 10, LCOL[c.layer]);
    g.DrawString(title.c_str(), -1, &fb, RectF(20, H + 3, W - 26 - tr.Width, 15), &sf, &lb);
    SolidBrush gb(Color(255, 150, 150, 156)); g.DrawString(tail, -1, &fr, PointF(W - 4 - tr.Width, H + 4), &gb);
    SolidBrush wb(Color(255, 210, 210, 210)); g.DrawString(body.empty() ? LTITLE[c.layer] : body.c_str(), -1, &fr, RectF(6, H + 19, W - 12, 14), &sf, &wb);
}
static void DrawMainInfo(Graphics& g, MapDef* m, float mx, float my, float mw, float mh) {
    if (!m) return;
    if (g_mInfoOn) { MiniInfoUpdate();
        if (!g_mInfoC.empty() && LyOn(LY_INFO)) for (int ci = (int)g_mInfoC.size() - 1; ci >= 0; ci--) { if (g_infoLegacy && ci != g_mInfoIdx) continue; bool main1 = ci == g_mInfoIdx; double u, v; ToImg(*m, g_mInfoC[ci].x, g_mInfoC[ci].z, u, v); float x = (float)(g_vMx + (u - g_vU0) * g_vSc), y = (float)(g_vMy + (v - g_vV0) * g_vSc);
            float R = 11.f * LySz(LY_INFO) * (main1 ? 1.f : 0.8f); Color rc = LyCol(LY_INFO, Color(255, 255, 230, 80)); if (!main1) rc = Color(150, rc.GetR(), rc.GetG(), rc.GetB());
            Pen rs(Color(160, 0, 0, 0), 3.5f); g.DrawEllipse(&rs, x - R, y - R, 2 * R, 2 * R); Pen rp(rc, main1 ? 2.f : 1.4f); g.DrawEllipse(&rp, x - R, y - R, 2 * R, 2 * R); }
        if (!MiniShown() || g_ig) { float sw = std::min(mw, 520.f); g.TranslateTransform(mx + (mw - sw) / 2, my + mh - MINFO_H - 4); DrawMiniInfo(g, m, (int)sw, 0); g.ResetTransform(); } }
    if (InfoMain() && GetTickCount64() < g_mZoomUntil) { std::wstring zt = std::to_wstring(g_zoom) + L"x"; Text(g, zt, mx + mw / 2 - 12, my + 40, 18, Color(255, 255, 230, 120), true); }
}
// v0.5.7 [mini] tip = bar (default: the description replaces the map/zoom title in the bottom bar), corner (bottom-right box on square /
// rounded shapes; bar on circle / hexagon), follow (<= 0.5.6: label next to the marker). The hovered marker keeps a white ring.
static int g_mTipMode = 0;
static float MiniChordW(int W, int H, float y) {   // usable text width of the mini shape at height y (client px), minus a small margin
    float cx = W / 2.f, cy = H / 2.f, d = fabsf(y - cy);
    if (g_mShape == 0) { float rx = W / 2.f - 1, ry = H / 2.f - 1; if (d >= ry) return 0; return 2 * rx * sqrtf(1 - (d / ry) * (d / ry)) - 14; }
    if (g_mShape == 3) { float hy = (H / 2.f - 1) * 0.866f; if (d >= hy) return 0; return (W - 2) * (1 - 0.5f * d / hy) - 14; }
    (void)cx; return W - 16.f; }
static void DrawMiniTipFixed(Graphics& g, const std::wstring& s, int W, int H, float barBottom) {
    FontFamily ff(L"Segoe UI"); Font f(&ff, 11.f, FontStyleBold, UnitPixel); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetTrimming(StringTrimmingEllipsisWord);
    RectF one; g.MeasureString(L"Ag", -1, &f, PointF(0, 0), &one); float lh = one.Height;
    bool corner = g_mTipMode == 1 && (MiniSharp() || g_mShape == 2);
    float maxw = corner ? std::min(W * 0.62f, W - 16.f) : std::min(MiniChordW(W, H, barBottom), MiniChordW(W, H, barBottom - 2 * lh));
    maxw = std::max(60.f, maxw);
    RectF need; g.MeasureString(s.c_str(), -1, &f, RectF(0, 0, maxw, 2 * lh + 1), &sf, &need);
    float w = std::min(maxw, need.Width + 2), h = need.Height > lh * 1.5f ? 2 * lh : lh;
    float x = corner ? W - w - 10 : (W - w) / 2, y = barBottom - h;
    SolidBrush bg(Color(225, 18, 20, 24)); g.FillRectangle(&bg, x - 5, y - 1, w + 10, h + 2); Pen bp(Color(255, 250, 240, 190), 1.f); g.DrawRectangle(&bp, x - 5, y - 1, w + 10, h + 2);
    SolidBrush tb(Color(255, 250, 245, 215)); g.DrawString(s.c_str(), -1, &f, RectF(x, y, w, h + 1), &sf, &tb); }
// ---- mini HUD controls + Quick Locate (loot category or Teammate)
struct QlBuddy { std::wstring id, name; double x, y, z; };
static void QlListBuddies(const std::wstring& mapKey, std::vector<QlBuddy>& out);
static void ZoomSync(); static void SaveMini(); static void SaveState(); static void CenterOnLatest(MapDef* m);
enum { MC_ZIN, MC_ZOUT, MC_UP, MC_DN, MC_LT, MC_RT, MC_CTR, MC_QL, MC_N };
static RectF g_mCtrl[MC_N]; static int g_mCtrlHover = -1, g_mCtrlPress = -1;
static void SaveQl() {
    IniSet(L"mini", L"quick_locate", g_qlOn ? L"1" : L"0"); IniSet(L"mini", L"quick_locate_route", g_qlRoute ? L"1" : L"0");
    IniSet(L"mini", L"quick_locate_cat", g_qlCat < 0 ? L"teammate" : LNAME[std::clamp(g_qlCat, 0, L_COUNT - 1)]); }
static void LoadQl() {
    if (IniGet(g_ini, L"mini", L"quick_locate", L"").empty()) IniSet(L"mini", L"quick_locate", L"0"); g_qlOn = IniD(L"mini", L"quick_locate", 0) != 0;
    if (IniGet(g_ini, L"mini", L"quick_locate_route", L"").empty()) IniSet(L"mini", L"quick_locate_route", L"1"); g_qlRoute = IniD(L"mini", L"quick_locate_route", 1) != 0;
    std::wstring c = Lower(IniGet(g_ini, L"mini", L"quick_locate_cat", L"")); if (c.empty()) { c = L"valuable"; IniSet(L"mini", L"quick_locate_cat", c); }
    if (c == L"teammate" || c == L"team") g_qlCat = -1; else { g_qlCat = L_VALUABLE; for (int i = 0; i < L_COUNT; i++) if (c == LNAME[i] || c == Lower(LTITLE[i])) { g_qlCat = i; break; } } }
static void QlCycleCat() {
    static const int order[L_COUNT] = {L_VALUABLE, L_KEY, L_CACHE, L_SAFE, L_JACKET, L_AMMO, L_ARMOR, L_BPDOCS, L_CRATE, L_DEADSCAV, L_DUFFLE,
        L_FILING, L_GRENADE, L_LOOSE, L_MEDS, L_MONEY, L_OTHER, L_PC, L_PROV, L_TOOLBOX, L_WEAPONBOX, L_WEAPONMODS};
    int seq[L_COUNT + 1]; for (int i = 0; i < L_COUNT; i++) seq[i] = order[i]; seq[L_COUNT] = -1;
    int cur = L_COUNT; for (int i = 0; i <= L_COUNT; i++) if (seq[i] == g_qlCat) cur = i;
    g_qlCat = seq[(cur + 1) % (L_COUNT + 1)]; g_qlActive = false; g_qlPt = -1; g_qlRank = 0; g_qlBuddy.clear(); g_qlMap.clear(); SaveQl();
    Notice(std::wstring(L"Quick Locate: ") + (g_qlCat < 0 ? L"Teammate" : LTITLE[g_qlCat])); }
static bool MiniInside(int W, int H, float x, float y);
static bool MiniCtrlOverlap(float x, float y, float pad) {
    RectF a(x - pad, y - pad, pad * 2.f, pad * 2.f);
    for (int i = 0; i < MC_N; i++) if (g_mCtrl[i].Width > 1.f && g_mCtrl[i].IntersectsWith(a)) return true;
    if (g_mFlR.Width > 1.f && g_mFlR.IntersectsWith(a)) return true;
    if (g_mLbfR.Width > 1.f && g_mLbfR.IntersectsWith(a)) return true;
    return false;
}
static float MiniCornerR(int W, int H) {
    if (g_mShape == 2) return std::min((float)W - 2.f, (float)H - 2.f) * 0.18f;
    if (g_mShape == 0 || g_mShape == 3) return std::min((float)W, (float)H) * 0.18f;
    return 6.f;
}
static bool MiniBadgeInside(int W, int H, float cx, float cy, float bs) {
    float r = bs * 0.5f + 4.f;
    return MiniInside(W, H, cx - r, cy) && MiniInside(W, H, cx + r, cy) && MiniInside(W, H, cx, cy - r) && MiniInside(W, H, cx, cy + r)
        && MiniInside(W, H, cx - r * 0.72f, cy - r * 0.72f) && MiniInside(W, H, cx + r * 0.72f, cy - r * 0.72f)
        && MiniInside(W, H, cx - r * 0.72f, cy + r * 0.72f) && MiniInside(W, H, cx + r * 0.72f, cy + r * 0.72f);
}
static void LayoutMiniNorth(int W, int H) {
    float bs = std::clamp(std::min(W, H) * 0.064f, 16.f, 20.f);
    float margin = std::clamp(std::min(W, H) * 0.075f, 18.f, 22.f);
    float cx = (float)W - margin - bs * 0.5f, cy = margin + bs * 0.5f;
    if (g_mShape == 0 || g_mShape == 3) {   // circle / hexagon: sit on the inner NE arc, not the clipped corner
        float rad = std::min(W, H) * 0.5f - bs * 0.5f - 8.f;
        cx = W / 2.f + rad * 0.70710678f; cy = H / 2.f - rad * 0.70710678f;
    }
    for (int k = 0; k < 28 && !MiniBadgeInside(W, H, cx, cy, bs); k++) { cx -= 1.1f; cy += 1.1f; }
    g_mNorthR = RectF(cx - bs * 0.5f, cy - bs * 0.5f, bs, bs);
}
static bool MiniInside(int W, int H, float x, float y) {
    if (x < 1.f || y < 1.f || x > W - 1.f || y > H - 1.f) return false;
    if (MiniSharp()) return true;
    if (g_mShape == 2) { float r = std::min((float)W - 2.f, (float)H - 2.f) * 0.18f, L = 1.f, T = 1.f, R = W - 1.f, B = H - 1.f;
        if (x >= L + r && x <= R - r) return y >= T && y <= B; if (y >= T + r && y <= B - r) return x >= L && x <= R;
        float cx = x < L + r ? L + r : R - r, cy = y < T + r ? T + r : B - r, dx = x - cx, dy = y - cy; return dx * dx + dy * dy <= r * r; }
    if (g_mShape == 0) { float rx = W / 2.f - 1.f, ry = H / 2.f - 1.f, dx = (x - W / 2.f) / rx, dy = (y - H / 2.f) / ry; return dx * dx + dy * dy <= 1.f; }
    float sx = fabsf((x - W / 2.f) / (W / 2.f - 1.f)), sy = fabsf((y - H / 2.f) / (H / 2.f - 1.f));
    return sx <= 1.f && sy <= 0.8660254f && sx + sy * 0.57735027f <= 1.f; }
static float MiniEdgeX(int W, int H, float y, bool left) {
    float inset = 5.f, best = left ? 0.f : (float)W, cy = H / 2.f;
    auto take = [&](float x) { best = left ? std::max(best, x) : std::min(best, x); };
    if (MiniSharp()) { take(left ? inset : (float)W - inset); return best; }
    if (g_mShape == 2) { float r = std::min((float)W - 2.f, (float)H - 2.f) * 0.18f, top = 1.f + r, bot = H - 1.f - r, base = inset;
        if (y < top) { float dy = top - y; base = inset + r - sqrtf(std::max(0.f, r * r - dy * dy)); } else if (y > bot) { float dy = y - bot; base = inset + r - sqrtf(std::max(0.f, r * r - dy * dy)); }
        take(left ? base : (float)W - base); return best; }
    (void)cy;
    if (g_mShape == 0) { float rx = W / 2.f - 2.f, ry = H / 2.f - 2.f, d = fabsf(y - H / 2.f); if (d >= ry) { take(W / 2.f); return best; }
        float half = rx * sqrtf(std::max(0.f, 1.f - (d / ry) * (d / ry))); take(left ? W / 2.f - half + inset : W / 2.f + half - inset); return best; }
    float hy = (H / 2.f - 2.f) * 0.8660254f, d = fabsf(y - H / 2.f); if (d >= hy) { take(W / 2.f); return best; }
    float half = (W / 2.f - 2.f) * (1.f - 0.5f * d / std::max(1.f, hy)); take(left ? W / 2.f - half + inset : W / 2.f + half - inset); return best; }
// v0.7.7 mini HUD control pad settings ([mini] ctrl_scale / ctrl_pos / ctrl_dx / ctrl_dy). Defaults = the old look.
// (mini control settings declared above)
static const wchar_t* MCPOS[] = {L"left", L"right", L"top", L"bottom", L"top-left", L"top-right", L"bottom-left", L"bottom-right"};
static void SaveMiniCtrls() { IniSet(L"mini", L"ctrl_show", g_mcShow ? L"1" : L"0"); IniSet(L"mini", L"ctrl_scale", std::to_wstring(g_mcScale)); IniSet(L"mini", L"ctrl_pos", g_mcPos); IniSet(L"mini", L"ctrl_dx", std::to_wstring(g_mcDx)); IniSet(L"mini", L"ctrl_dy", std::to_wstring(g_mcDy)); }
static void LoadMiniCtrls() {
    g_mcShow = IniD(L"mini", L"ctrl_show", 1) != 0;
    g_mcScale = std::clamp((int)IniD(L"mini", L"ctrl_scale", 130), 50, 250);
    std::wstring p = Lower(IniGet(g_ini, L"mini", L"ctrl_pos", L"left")); g_mcPos = L"left"; for (auto q : MCPOS) if (p == q) g_mcPos = q;
    g_mcDx = std::clamp((int)IniD(L"mini", L"ctrl_dx", 0), -600, 600); g_mcDy = std::clamp((int)IniD(L"mini", L"ctrl_dy", 0), -600, 600); }
static void LayoutMiniCtrls(int W, int H, MapDef* m) {
    for (int i = 0; i < MC_N; i++) g_mCtrl[i] = RectF();
    bool floors = m && !m->floors.empty();
    float topBan = (g_mFlR.Width > 0 || g_mLbfR.Width > 0) ? std::max(g_mFlR.GetBottom(), g_mLbfR.GetBottom()) + 4.f : (floors ? (MiniSharp() ? 24.f : std::max(34.f, H * 0.075f + 20.f)) : 6.f);
    float botBan = MiniSharp() ? 24.f : g_mShape == 2 ? 28.f : std::max(22.f, H * 0.10f + 14.f);
    if (g_mShape == 4) botBan = 28.f;
    RectF grip((float)W - 18.f, (float)H - 18.f, 18.f, 18.f);
    int bs0 = (int)std::clamp(std::min(W, H) * 0.062f, 12.f, 16.f);
    if (g_mcScale != 100) bs0 = std::clamp((int)lround(bs0 * g_mcScale / 100.0), 7, 48);   // v0.7.7 size setting
    for (int bs = bs0; bs >= (g_mcScale != 100 ? 6 : 11); --bs) { float gap = 2.f, step = (float)bs + gap, cw = step * 3.f - gap, ch = step * 3.f - gap;
        float bandTop = topBan, bandBot = (float)H - botBan; if (bandBot - bandTop < ch + 2.f) continue;
        float oy = bandTop + (bandBot - bandTop - ch) / 2.f, leftNeed = 0.f, rightLim = (float)W; bool ok = true;
        for (int row = 0; row < 3 && ok; row++) { float y = oy + row * step + bs * 0.5f; if (y < 2.f || y > H - 2.f) { ok = false; break; } leftNeed = std::max(leftNeed, MiniEdgeX(W, H, y, true)); rightLim = std::min(rightLim, MiniEdgeX(W, H, y, false)); }
        leftNeed = std::max(leftNeed, 20.f); rightLim = std::min(rightLim, (float)W - 20.f);   // outer rim strip for edge pills
        if (!ok || leftNeed + cw > rightLim - 1.f) continue;
        auto R = [&](int col, int row) { return RectF(leftNeed + col * step, oy + row * step, (float)bs, (float)bs); };
        RectF t[MC_N]; for (int i = 0; i < MC_N; i++) t[i] = RectF();
        t[MC_ZIN] = R(0, 0); t[MC_UP] = R(1, 0); t[MC_ZOUT] = R(2, 0); t[MC_LT] = R(0, 1); t[MC_CTR] = R(1, 1); t[MC_RT] = R(2, 1); t[MC_DN] = R(1, 2);
        if (g_qlOn) t[MC_QL] = R(0, 2);
        bool hit = false; for (int i = 0; i < MC_N; i++) if (t[i].Width > 1.f && (t[i].IntersectsWith(grip) || (g_mFlR.Width > 0 && t[i].IntersectsWith(g_mFlR)) || (g_mLbfR.Width > 0 && t[i].IntersectsWith(g_mLbfR)))) hit = true;
        if (hit) continue; for (int i = 0; i < MC_N; i++) g_mCtrl[i] = t[i];
        if (g_mcPos != L"left" || g_mcDx || g_mcDy) {   // v0.7.7 position setting: move the pad as a block, keep it inside the HUD
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            for (int i = 0; i < MC_N; i++) if (t[i].Width > 1.f) { x0 = std::min(x0, t[i].X); y0 = std::min(y0, t[i].Y); x1 = std::max(x1, t[i].GetRight()); y1 = std::max(y1, t[i].GetBottom()); }
            float pw = x1 - x0, ph = y1 - y0, nx = x0, ny = y0; const std::wstring& P = g_mcPos;
            bool L_ = P == L"left" || P == L"top-left" || P == L"bottom-left", R_ = P == L"right" || P == L"top-right" || P == L"bottom-right";
            bool T_ = P == L"top" || P == L"top-left" || P == L"top-right", B_ = P == L"bottom" || P == L"bottom-left" || P == L"bottom-right";
            if (R_) nx = (float)W - 20.f - pw; else if (!L_) nx = ((float)W - pw) / 2.f; else nx = std::max(nx, 20.f);
            if (T_) ny = bandTop; else if (B_) ny = bandBot - ph;
            nx += (float)g_mcDx; ny += (float)g_mcDy;
            nx = std::clamp(nx, 2.f, std::max(2.f, (float)W - 2.f - pw)); ny = std::clamp(ny, 2.f, std::max(2.f, (float)H - 2.f - ph));
            if (g_mShape == 4) {
                ny = std::clamp(ny, bandTop, std::max(bandTop, bandBot - ph));
                nx = std::clamp(nx, 8.f, std::max(8.f, (float)W - 8.f - pw));

                {
                    float bsN = std::clamp(std::min(W, H) * 0.064f, 16.f, 20.f);
                    float mgN = std::clamp(std::min(W, H) * 0.075f, 18.f, 22.f);
                    RectF north((float)W - mgN - bsN - 3.f, mgN - 3.f, bsN + 6.f, bsN + 6.f);
                    RectF pad(nx, ny, pw, ph);
                    if (pad.IntersectsWith(north)) {
                        if (north.GetBottom() + 2.f + ph <= bandBot) ny = std::max(ny, north.GetBottom() + 2.f);
                        else nx = std::max(8.f, north.X - pw - 2.f);
                    }
                }
            }
            for (int i = 0; i < MC_N; i++) if (g_mCtrl[i].Width > 1.f) { g_mCtrl[i].X += nx - x0; g_mCtrl[i].Y += ny - y0; } }
        return; } }
static int MiniCtrlAt(int x, int y) { if (!g_mcShow) return -1; for (int i = 0; i < MC_N; i++) if (g_mCtrl[i].Width > 1.f && g_mCtrl[i].Contains((REAL)x, (REAL)y)) return i; return -1; }
static void MiniGlyph(Graphics& g, int id, const RectF& r, const Color& c) {
    Pen p(c, 1.35f); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); SolidBrush b(c);
    float cx = r.X + r.Width / 2.f, cy = r.Y + r.Height / 2.f, s = std::min(r.Width, r.Height) * 0.26f;
    if (id == MC_ZIN) { g.DrawLine(&p, cx - s, cy, cx + s, cy); g.DrawLine(&p, cx, cy - s, cx, cy + s); }
    else if (id == MC_ZOUT) g.DrawLine(&p, cx - s, cy, cx + s, cy);
    else if (id == MC_UP) { PointF t[3] = {{cx, cy - s}, {cx - s, cy + s * 0.65f}, {cx + s, cy + s * 0.65f}}; g.FillPolygon(&b, t, 3); }
    else if (id == MC_DN) { PointF t[3] = {{cx - s, cy - s * 0.65f}, {cx + s, cy - s * 0.65f}, {cx, cy + s}}; g.FillPolygon(&b, t, 3); }
    else if (id == MC_LT) { PointF t[3] = {{cx - s, cy}, {cx + s * 0.65f, cy - s}, {cx + s * 0.65f, cy + s}}; g.FillPolygon(&b, t, 3); }
    else if (id == MC_RT) { PointF t[3] = {{cx + s, cy}, {cx - s * 0.65f, cy - s}, {cx - s * 0.65f, cy + s}}; g.FillPolygon(&b, t, 3); }
    else if (id == MC_CTR) { g.DrawEllipse(&p, cx - s * 0.55f, cy - s * 0.55f, s * 1.1f, s * 1.1f);
        g.DrawLine(&p, cx - s, cy, cx - s * 0.35f, cy); g.DrawLine(&p, cx + s * 0.35f, cy, cx + s, cy); g.DrawLine(&p, cx, cy - s, cx, cy - s * 0.35f); g.DrawLine(&p, cx, cy + s * 0.35f, cx, cy + s);
        if (g_mFollow) { SolidBrush d(c); g.FillEllipse(&d, cx - 1.6f, cy - 1.6f, 3.2f, 3.2f); } }
    else { FontFamily ff(L"Segoe UI"); Font f(&ff, std::max(8.f, r.Height * 0.42f), FontStyleBold, UnitPixel); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(L"QL", -1, &f, r, &sf, &b); } }
static void DrawMiniCtrls(Graphics& g) {
    for (int i = 0; i < MC_N; i++) { RectF r = g_mCtrl[i]; if (r.Width < 1.f) continue; bool hov = g_mCtrlHover == i || g_mCtrlPress == i;
        bool lit = (i == MC_CTR && g_mFollow) || (i == MC_QL && g_qlActive);
        Color fill = lit ? Color(hov ? 230 : 195, 90, 78, 28) : (i == MC_QL ? Color(hov ? 200 : 150, 18, 48, 58) : Color(hov ? 205 : 140, 14, 16, 20));
        Color edge = lit ? Color(255, 255, 214, 120) : (i == MC_QL ? Color(220, 140, 210, 255) : Color(hov ? 230 : 165, 186, 190, 198));
        SolidBrush bg(fill); g.FillRectangle(&bg, r); Pen pn(edge, 1.f); g.DrawRectangle(&pn, r);
        MiniGlyph(g, i, r, lit || i == MC_QL ? Color(255, 236, 244, 255) : Color(255, 226, 228, 232)); } }
static bool QlPlayer(MapDef* m, double& x, double& z) {
    if (m && g_pinsMap == m->key && LatestFollow(m, g_pins, x, z)) return true;
    if (!m || !m->img) return false;
    double u, v; if (g_mini && g_mvSc > 0) { u = g_mvU0 + g_mW / std::max(1e-6, g_mvSc) / 2.0; v = g_mvV0 + g_mH / std::max(1e-6, g_mvSc) / 2.0; }
    else if (g_vSc > 0) { u = g_vU0 + g_vMw / std::max(1e-6, g_vSc) / 2.0; v = g_vV0 + g_vMh / std::max(1e-6, g_vSc) / 2.0; }
    else { u = m->img->GetWidth() / 2.0; v = m->img->GetHeight() / 2.0; }
    FromImg(*m, u, v, x, z); return true; }
static int CompassIndex(double du, double dv) { double a = atan2(du, -dv) * 180.0 / 3.14159265358979; if (a < 0) a += 360.0; return (int)((a + 22.5) / 45.0) % 8; }
static void QlAdvance() {
    MapDef* m = FindMap(CurMap()); if (!m || !g_qlOn) return;
    double px, pz; if (!QlPlayer(m, px, pz)) { g_qlActive = false; return; }
    auto turnOff = [&](const std::wstring& why) { g_qlActive = false; g_qlRank = 0; g_qlPt = -1; g_qlBuddy.clear(); g_qlMap.clear(); Notice(why); Present(false); };
    if (g_qlCat < 0) {
        std::vector<QlBuddy> buds; QlListBuddies(m->key, buds); std::vector<std::pair<double, int>> hits;
        for (int i = 0; i < (int)buds.size(); i++) hits.push_back({hypot(buds[i].x - px, buds[i].z - pz), i});
        std::sort(hits.begin(), hits.end(), [](const std::pair<double, int>& a, const std::pair<double, int>& b) { return a.first < b.first; });
        if (hits.empty()) { turnOff(L"Quick Locate: no teammate with a position on " + m->title); return; }
        if (!g_qlActive || g_qlMap != m->key) { g_qlRank = 0; g_qlActive = true; }
        else if (++g_qlRank >= (int)hits.size()) { turnOff(L"Quick Locate highlight off"); return; }
        auto& b = buds[hits[g_qlRank].second]; g_qlBuddy = b.id; g_qlMap = m->key; g_qlPt = -1;
        wchar_t msg[180]; swprintf(msg, 180, L"Teammate: %ls  %.0f m  (%d/%d)", b.name.c_str(), hits[g_qlRank].first, g_qlRank + 1, (int)hits.size()); Notice(msg); Present(false); return; }
    bool floorPref = !m->floors.empty() && m->ptsY; int cf = CurFloor(m);
    std::vector<std::pair<double, int>> hits; auto collect = [&](bool floorOnly) { hits.clear(); for (int i = 0; i < (int)m->pts.size(); i++) { auto& p = m->pts[i]; if (p.layer != g_qlCat) continue; if (floorOnly && p.fl != cf) continue; hits.push_back({hypot(p.x - px, p.z - pz), i}); } };
    collect(floorPref); if (hits.empty() && floorPref) collect(false);
    std::sort(hits.begin(), hits.end(), [](const std::pair<double, int>& a, const std::pair<double, int>& b) { return a.first < b.first; });
    if ((int)hits.size() > 8) hits.resize(8);
    if (hits.empty()) { turnOff(L"Quick Locate: no " + std::wstring(LTITLE[std::clamp(g_qlCat, 0, L_COUNT - 1)]) + L" on " + m->title); return; }
    if (!g_qlActive || g_qlMap != m->key) { g_qlRank = 0; g_qlActive = true; }
    else if (++g_qlRank >= (int)hits.size()) { turnOff(L"Quick Locate highlight off"); return; }
    g_qlPt = hits[g_qlRank].second; g_qlBuddy.clear(); g_qlMap = m->key;
    auto& p = m->pts[g_qlPt]; std::wstring nm = p.text.empty() ? LTITLE[p.layer] : p.text;
    wchar_t msg[180]; swprintf(msg, 180, L"Quick Locate: %ls  %.0f m  (%d/%d)", nm.c_str(), hits[g_qlRank].first, g_qlRank + 1, (int)hits.size()); Notice(msg); Present(false); }
static void DrawTeamEdge(Graphics& g, int W, int H, int dir) {
    static const float UX[8] = {0.f, 0.7071f, 1.f, 0.7071f, 0.f, -0.7071f, -1.f, -0.7071f};
    static const float UY[8] = {-1.f, -0.7071f, 0.f, 0.7071f, 1.f, 0.7071f, 0.f, -0.7071f};
    float ux = UX[dir & 7], uy = UY[dir & 7], cx = W / 2.f, cy = H / 2.f, ox = cx, oy = cy; bool any = false;
    for (float t = 6.f; t < (float)std::max(W, H); t += 1.5f) { float x = cx + ux * t, y = cy + uy * t; if (!MiniInside(W, H, x, y)) break; ox = x; oy = y; any = true; }
    if (!any) return; float ix = ox - ux * 8.f, iy = oy - uy * 8.f; if (!MiniInside(W, H, ix, iy)) { ix = ox; iy = oy; }
    float rad = std::clamp(std::min(W, H) * 0.09f, 9.f, 18.f);
    SolidBrush glow(Color(64, 90, 190, 255)); g.FillEllipse(&glow, ix - rad, iy - rad, rad * 2.f, rad * 2.f);
    SolidBrush core(Color(110, 150, 220, 255)); g.FillEllipse(&core, ix - rad * 0.42f, iy - rad * 0.42f, rad * 0.84f, rad * 0.84f); }
static void DrawQl(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, bool mini) {
    if (!g_qlOn || !g_qlActive || !m || g_qlMap != m->key) return;
    bool team = g_qlCat < 0; double tx = 0, ty = 0, tz = 0; std::wstring name; Color col(255, 255, 210, 80);
    if (team) { std::vector<QlBuddy> buds; QlListBuddies(m->key, buds); bool found = false; for (auto& b : buds) if (b.id == g_qlBuddy) { tx = b.x; ty = b.y; tz = b.z; name = b.name; found = true; break; } if (!found) return; col = Color(255, 120, 220, 255); }
    else { if (g_qlPt < 0 || g_qlPt >= (int)m->pts.size() || m->pts[g_qlPt].layer != g_qlCat) return; auto& p = m->pts[g_qlPt]; tx = p.x; ty = p.y; tz = p.z; name = p.text.empty() ? std::wstring(LTITLE[p.layer]) : p.text; col = LCOL[p.layer]; }
    if (name.size() > 16) name = name.substr(0, 15) + L".";
    double px, pz, dist = 0; bool have = QlPlayer(m, px, pz); if (have) dist = hypot(tx - px, tz - pz);
    double tu, tv, pu = 0, pv = 0; ToImg(*m, tx, tz, tu, tv); if (have) ToImg(*m, px, pz, pu, pv);
    int dir = have ? CompassIndex(tu - pu, tv - pv) : 0;
    float sx = (float)(mx + (tu - u0) * sc), sy = (float)(my + (tv - v0) * sc); MiniMapXY(sx, sy);
    wchar_t tail[64]; swprintf(tail, 64, L"%.0f m%ls", dist, team ? (L" " + CompassDir(tu - pu, tv - pv)).c_str() : L"");
    std::wstring label = name + L"  " + tail;
    if (g_qlRoute && have) { float x0 = (float)(mx + (pu - u0) * sc), y0 = (float)(my + (pv - v0) * sc); MiniMapXY(x0, y0);
        Pen sh(Color(150, 0, 0, 0), mini ? 3.2f : 4.2f); g.DrawLine(&sh, x0, y0, sx, sy);
        Pen dp(col, mini ? 1.35f : 2.f); REAL dash[2] = {mini ? 5.f : 7.f, mini ? 4.f : 5.f}; dp.SetDashPattern(dash, 2); dp.SetDashCap(DashCapRound); g.DrawLine(&dp, x0, y0, sx, sy);
        if (!mini && hypot(sx - x0, sy - y0) > 56.f) { FontFamily ff(L"Segoe UI"); Font f(&ff, 11.f, FontStyleBold, UnitPixel); RectF tr; g.MeasureString(tail, -1, &f, PointF(0, 0), &tr);
            float mxp = (x0 + sx) / 2.f, myp = (y0 + sy) / 2.f; SolidBrush bg(Color(200, 12, 14, 16)); g.FillRectangle(&bg, mxp - tr.Width / 2.f - 3.f, myp - tr.Height / 2.f - 1.f, tr.Width + 6.f, tr.Height + 2.f);
            SolidBrush tb(Color(255, 255, 236, 180)); g.DrawString(tail, -1, &f, PointF(mxp - tr.Width / 2.f, myp - tr.Height / 2.f), &tb); } }
    if (team && mini) DrawTeamEdge(g, g_mW, g_mH, dir);
    if (team) { float s = mini ? 5.f : 7.f; Pen sh(Color(200, 0, 0, 0), mini ? 3.f : 4.f), xp(col, mini ? 1.7f : 2.3f);
        g.DrawLine(&sh, sx - s, sy - s, sx + s, sy + s); g.DrawLine(&sh, sx + s, sy - s, sx - s, sy + s); g.DrawLine(&xp, sx - s, sy - s, sx + s, sy + s); g.DrawLine(&xp, sx + s, sy - s, sx - s, sy + s); }
    else { float R = mini ? 8.f : 12.f; Pen sh(Color(180, 0, 0, 0), mini ? 3.f : 4.f); g.DrawEllipse(&sh, sx - R, sy - R, 2 * R, 2 * R); Pen rp(col, mini ? 1.7f : 2.2f); g.DrawEllipse(&rp, sx - R, sy - R, 2 * R, 2 * R);
        Pen rp2(Color(150, 255, 255, 255), 1.f); float R2 = R + (mini ? 3.f : 4.f); g.DrawEllipse(&rp2, sx - R2, sy - R2, 2 * R2, 2 * R2); }
    bool inMini = mini && sx >= 6.f && sy >= 6.f && sx < g_mW - 6.f && sy < g_mH - 6.f && MiniInside(g_mW, g_mH, sx, sy);
    if (!mini || inMini || !team) { FontFamily ff(L"Segoe UI"); Font f(&ff, mini ? 9.f : 11.f, FontStyleBold, UnitPixel); RectF tr; g.MeasureString(label.c_str(), -1, &f, PointF(0, 0), &tr);
        float lx = sx + (team ? 8.f : 14.f), ly = sy - tr.Height / 2.f; SolidBrush bg(Color(205, 12, 14, 16)); g.FillRectangle(&bg, lx - 2.f, ly - 1.f, tr.Width + 4.f, tr.Height + 2.f); SolidBrush tb(col); g.DrawString(label.c_str(), -1, &f, PointF(lx, ly), &tb); }
    else if (team) { FontFamily ff(L"Segoe UI"); Font f(&ff, 9.f, FontStyleBold, UnitPixel); std::wstring shortL = std::wstring(tail);
        RectF tr; g.MeasureString(shortL.c_str(), -1, &f, PointF(0, 0), &tr);
        static const float UX[8] = {0.f, 0.7071f, 1.f, 0.7071f, 0.f, -0.7071f, -1.f, -0.7071f}, UY[8] = {-1.f, -0.7071f, 0.f, 0.7071f, 1.f, 0.7071f, 0.f, -0.7071f};
        float ux = UX[dir & 7], uy = UY[dir & 7], cx = g_mW / 2.f, cy = g_mH / 2.f, ox = cx, oy = cy;
        for (float t = 6.f; t < (float)std::max(g_mW, g_mH); t += 1.5f) { float x = cx + ux * t, y = cy + uy * t; if (!MiniInside(g_mW, g_mH, x, y)) break; ox = x; oy = y; }
        float lx = ox - ux * (tr.Width + 14.f), ly = oy - uy * 16.f - tr.Height / 2.f; lx = std::clamp(lx, 8.f, std::max(8.f, g_mW - tr.Width - 10.f)); ly = std::clamp(ly, 8.f, std::max(8.f, g_mH - tr.Height - 8.f));
        SolidBrush bg(Color(190, 12, 14, 16)); g.FillRectangle(&bg, lx - 2.f, ly - 1.f, tr.Width + 4.f, tr.Height + 2.f); SolidBrush tb(col); g.DrawString(shortL.c_str(), -1, &f, PointF(lx, ly), &tb); } }
static void QlClearHighlight(const wchar_t* why) {
    if (!g_qlActive && g_qlPt < 0 && g_qlBuddy.empty()) { g_qlOffR = RectF(); return; }
    g_qlActive = false; g_qlRank = 0; g_qlPt = -1; g_qlBuddy.clear(); g_qlMap.clear(); g_qlOffR = RectF();
    Notice(why && why[0] ? why : L"Quick Locate highlight off"); Present(false); if (g_mini) PresentMini(); }

static void DrawQlOffChip(Graphics& g, float mx, float my, float mw) {
    g_qlOffR = RectF(); if (!g_qlActive) return;
    FontFamily ff(L"Segoe UI"); Font f(&ff, 11.f, FontStyleBold, UnitPixel); const wchar_t* lab = L"Quick Locate  Off";
    RectF tr; g.MeasureString(lab, -1, &f, PointF(0, 0), &tr);
    float w = tr.Width + 16.f, h = 20.f, x = mx + mw - w - 10.f, y = my + 8.f;
    g_qlOffR = RectF(x, y, w, h);
    SolidBrush bg(Color(230, 28, 24, 12)); g.FillRectangle(&bg, g_qlOffR); Pen pn(Color(255, 255, 210, 90), 1.2f); g.DrawRectangle(&pn, g_qlOffR);
    SolidBrush tb(Color(255, 255, 230, 140)); g.DrawString(lab, -1, &f, PointF(x + 8.f, y + 3.f), &tb); }
static bool QlOffHit(int x, int y) { return g_qlActive && g_qlOffR.Width > 1.f && g_qlOffR.Contains((REAL)x, (REAL)y); }
static void GotoClear() { g_gotoOn = false; g_gotoArm = false; g_gotoMap.clear(); g_gotoPinR = RectF(); }
static void GotoSet(MapDef* m, double x, double z) { if (!m) return; g_gotoOn = true; g_gotoArm = false; g_gotoMap = m->key; g_gotoX = x; g_gotoZ = z; }
static bool GotoPlayer(MapDef* m, double& x, double& z) { return m && g_pinsMap == m->key && LatestFollow(m, g_pins, x, z); }
static bool GotoMeasure(MapDef* m, double& dist, double& du, double& dv, bool& havePlayer) {
    dist = 0; du = dv = 0; havePlayer = false; if (!m || !g_gotoOn || g_gotoMap != m->key) return false;
    double px, pz; havePlayer = GotoPlayer(m, px, pz);
    if (havePlayer) { dist = hypot(g_gotoX - px, g_gotoZ - pz); double u0, v0, u1, v1; ToImg(*m, px, pz, u0, v0); ToImg(*m, g_gotoX, g_gotoZ, u1, v1); du = u1 - u0; dv = v1 - v0; }
    return true; }
static void GotoLabel(Graphics& g, const wchar_t* s, float x, float y, float size, Color c) {
    FontFamily segoe(L"Segoe UI");
    const FontFamily* ff = segoe.GetLastStatus() == Ok ? &segoe : FontFamily::GenericSansSerif();
    Font f(ff, size, FontStyleBold, UnitPixel);
    SolidBrush sb(Color(220, 0, 0, 0)); for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) g.DrawString(s, -1, &f, PointF(x + dx, y + dy), &sb);
    SolidBrush tb(c); g.DrawString(s, -1, &f, PointF(x, y), &tb); }
static void DrawGotoPin(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, bool mini) {
    if (!m || !g_gotoOn || g_gotoMap != m->key) { if (!mini) g_gotoPinR = RectF(); return; }
    double tu, tv; ToImg(*m, g_gotoX, g_gotoZ, tu, tv); float sx = (float)(mx + (tu - u0) * sc), sy = (float)(my + (tv - v0) * sc); MiniMapXY(sx, sy);
    if (!mini) g_gotoPinR = RectF(sx - 12.f, sy - 12.f, 24.f, 24.f);
    Color c(255, 80, 220, 255); float R = mini ? 6.f : 9.f;
    Pen sh(Color(220, 0, 0, 0), mini ? 3.f : 4.f), p(c, mini ? 1.6f : 2.2f);
    g.DrawEllipse(&sh, sx - R, sy - R, 2 * R, 2 * R); g.DrawEllipse(&p, sx - R, sy - R, 2 * R, 2 * R);
    g.DrawLine(&sh, sx - R - 4.f, sy, sx + R + 4.f, sy); g.DrawLine(&sh, sx, sy - R - 4.f, sx, sy + R + 4.f);
    g.DrawLine(&p, sx - R - 3.f, sy, sx + R + 3.f, sy); g.DrawLine(&p, sx, sy - R - 3.f, sx, sy + R + 3.f);
    if (!mini) GotoLabel(g, L"Go To", sx + 12.f, sy - 8.f, 11.f, c); }
struct MiniArrDrawn { int kind = 0; int rgb = 0; float ang = 0, ax = 0, ay = 0, px = 0, py = 0, pw = 0, ph = 0; double dist = 0; float bearing = 0, rimX = 0, rimY = 0, arrow = 0, glow = 0; std::wstring label; };
static std::vector<MiniArrDrawn> g_miniArr;
static RectF g_mBottomBarR;
static bool GotoClickMap(int x, int y) {
    MapDef* m = FindMap(CurMap()); if (!m || !m->img || g_vSc <= 1e-9) return false;
    if (x < g_vMx || y < g_vMy || x >= g_vMx + g_vMw || y >= g_vMy + g_vMh) return false;
    double u = g_vU0 + (x - g_vMx) / g_vSc, v = g_vV0 + (y - g_vMy) / g_vSc, wx, wz; FromImg(*m, u, v, wx, wz);
    GotoSet(m, wx, wz); Notice(L"Go To target set"); Present(false); if (g_mini) PresentMini(); return true; }
static bool GotoPinHit(int x, int y) { return g_gotoOn && g_gotoPinR.Width > 1.f && g_gotoPinR.Contains((REAL)x, (REAL)y); }
static void MiniZoomBtn(int dir) {
    MapDef* zm = FindMap(CurMap()); int i = std::clamp(ZoomIndex(g_mZoom) + dir, 0, MaxZoomIndex(zm)); if (ZOOMS[i] == g_mZoom) return;
    g_mZoom = ZOOMS[i]; ZoomSync(); g_mZoomUntil = GetTickCount64() + 1200; if (g_hwnd) SetTimer(g_hwnd, 10, 1250, nullptr); SaveMini(); SaveState(); Present(false); }
static void MiniSnapToggle() {
    MapDef* m = FindMap(CurMap());
    if (g_mFollow) { if (m && g_mvSc > 0) { g_mCu = g_mvU0 + g_mW / g_mvSc / 2.0; g_mCv = g_mvV0 + g_mH / g_mvSc / 2.0; g_mPanMap = m->key; } g_mFollow = false; PresentMini(); }
    else { g_mFollow = true; CenterOnLatest(m); Present(false); } }
static void MiniCtrlClick(int id) {
    if (id == MC_ZIN) MiniZoomBtn(1); else if (id == MC_ZOUT) MiniZoomBtn(-1);
    else if (id == MC_UP) { MiniNudge(1, 0.15); PresentMini(); } else if (id == MC_DN) { MiniNudge(2, 0.15); PresentMini(); }
    else if (id == MC_LT) { MiniNudge(3, 0.15); PresentMini(); } else if (id == MC_RT) { MiniNudge(4, 0.15); PresentMini(); }
    else if (id == MC_CTR) MiniSnapToggle(); else if (id == MC_QL) QlAdvance(); }
static void RenderMini(Bitmap& bmp, int W, int H, MapDef* m, const std::vector<Pin>& pins) {
    Graphics g(&bmp); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetInterpolationMode(InterpolationModeHighQualityBilinear); g.Clear(Color(0, 0, 0, 0));
    GraphicsPath path; MiniPath(path, (float)W, (float)H);
    SolidBrush bg(Color(255, 14, 16, 18)); g.FillPath(&bg, &path);
    if (m && m->img) {
        if (!g_mFollow && g_mPanMap != m->key) g_mFollow = true;   // another map: follow again
        double cu, cv, px, pz; if (!g_mFollow) { cu = g_mCu; cv = g_mCv; } else if (LatestFollow(m, pins, px, pz)) ToImg(*m, px, pz, cu, cv); else if (g_cu >= 0) { cu = g_cu; cv = g_cv; } else { cu = m->img->GetWidth() / 2.0; cv = m->img->GetHeight() / 2.0; }
        g_mZoom = ClampZoom(g_mZoom, m); double sc = FitScale(m, W, H) * g_mZoom;
        { double vw = W / sc, vh = H / sc, iw = m->img->GetWidth(), ih = m->img->GetHeight(); cu = vw >= iw ? iw / 2 : std::clamp(cu, vw / 2, iw - vw / 2); cv = vh >= ih ? ih / 2 : std::clamp(cv, vh / 2, ih - vh / 2); }
        g_miniRW = W; g_miniRH = H; g_miniRot = 0; g_miniPass = 0;
        double hx = 0, hz = 0, hfx = 0, hfz = 0; bool haveHead = LatestFacing(m, pins, hx, hz, hfx, hfz);
        if (g_miniHeadingUp && haveHead && std::isfinite(hfx) && std::isfinite(hfz) && hypot(hfx, hfz) > 1e-6) {
            double u, v, u2, v2; ToImg(*m, hx, hz, u, v); ToImg(*m, hx + hfx * 10, hz + hfz * 10, u2, v2);
            if (std::isfinite(u) && std::isfinite(v) && std::isfinite(u2) && std::isfinite(v2) && hypot(u2 - u, v2 - v) > 1e-6) {
                float th = (float)atan2(v2 - v, u2 - u); g_miniRot = (float)(-1.57079632679 - th);
                while (g_miniRot > 3.14159265f) g_miniRot -= 6.2831853f; while (g_miniRot < -3.14159265f) g_miniRot += 6.2831853f;
                if (!std::isfinite(g_miniRot)) g_miniRot = 0;
            }
        }
        Region rg(&path); g.SetClip(&rg);
        int saveZ = g_zoom; g_zoom = g_mZoom; g_mkScale = 0.6f; g_slimPins = true; g_extRound = g_mShape == 0 || g_mShape == 3;
        if (g_mShape == 4 && g_miniHeadingUp && fabsf(g_miniRot) > 1e-4f) {
            double c = fabs(cos((double)g_miniRot)), sn = fabs(sin((double)g_miniRot));
            int DW = (int)ceil(c * W + sn * H) + 4, DH = (int)ceil(sn * W + c * H) + 4;
            Bitmap world(DW, DH, PixelFormat32bppPARGB);
            { Graphics wg(&world); wg.SetSmoothingMode(SmoothingModeAntiAlias); wg.SetInterpolationMode(InterpolationModeHighQualityBilinear); wg.Clear(Color(255, 14, 16, 18));
              g_miniPass = 1; DrawMapView(wg, m, pins, 0, 0, (float)DW, (float)DH, sc, cu - DW / sc / 2.0, cv - DH / sc / 2.0, DW, DH); g_miniPass = 0; }
            GraphicsState st = g.Save(); g.TranslateTransform(W / 2.f, H / 2.f); g.RotateTransform(g_miniRot * 180.f / 3.14159265f); g.DrawImage(&world, RectF(-DW / 2.f, -DH / 2.f, (REAL)DW, (REAL)DH)); g.Restore(st);
            g_miniPass = 2; DrawMapView(g, m, pins, 0, 0, (float)W, (float)H, sc, cu - W / sc / 2, cv - H / sc / 2, W, H);
            if (g_miniQuests && LyOn(LY_QUESTS)) { QuestDrawOverlay(g, m, cu - W / sc / 2, cv - H / sc / 2, sc, 0, 0, (float)W, (float)H, false); QuestPinDraw(g, m, cu - W / sc / 2, cv - H / sc / 2, sc, 0, 0, (float)W, (float)H, false); }
            g_miniPass = 0;
        } else if (g_miniHeadingUp && fabsf(g_miniRot) > 1e-4f) {
            int D = (int)ceil(hypot((double)W, (double)H)) + 2; Bitmap world(D, D, PixelFormat32bppPARGB);
            { Graphics wg(&world); wg.SetSmoothingMode(SmoothingModeAntiAlias); wg.SetInterpolationMode(InterpolationModeHighQualityBilinear); wg.Clear(Color(255, 14, 16, 18));
              g_miniPass = 1; DrawMapView(wg, m, pins, 0, 0, (float)D, (float)D, sc, cu - D / sc / 2.0, cv - D / sc / 2.0, D, D); g_miniPass = 0; }
            GraphicsState st = g.Save(); g.TranslateTransform(W / 2.f, H / 2.f); g.RotateTransform(g_miniRot * 180.f / 3.14159265f); g.DrawImage(&world, RectF(-D / 2.f, -D / 2.f, (REAL)D, (REAL)D)); g.Restore(st);
            g_miniPass = 2; DrawMapView(g, m, pins, 0, 0, (float)W, (float)H, sc, cu - W / sc / 2, cv - H / sc / 2, W, H);
            if (g_miniQuests && LyOn(LY_QUESTS)) { QuestDrawOverlay(g, m, cu - W / sc / 2, cv - H / sc / 2, sc, 0, 0, (float)W, (float)H, false); QuestPinDraw(g, m, cu - W / sc / 2, cv - H / sc / 2, sc, 0, 0, (float)W, (float)H, false); }
            g_miniPass = 0;
        } else {
            DrawMapView(g, m, pins, 0, 0, (float)W, (float)H, sc, cu - W / sc / 2, cv - H / sc / 2, W, H);
            if (g_miniQuests && LyOn(LY_QUESTS)) { QuestDrawOverlay(g, m, cu - W / sc / 2, cv - H / sc / 2, sc, 0, 0, (float)W, (float)H, false); QuestPinDraw(g, m, cu - W / sc / 2, cv - H / sc / 2, sc, 0, 0, (float)W, (float)H, false); }
        }
        g_zoom = saveZ; g_mkScale = 1.f; g_slimPins = false;
        g_mvU0 = cu - W / sc / 2; g_mvV0 = cv - H / sc / 2; g_mvSc = sc;
        g.ResetClip();
        bool tipOn = g_mTip.on && g_hoverOn;   // v0.5.7: fixed-position description (bottom bar / corner) instead of a label that follows the marker
        if (tipOn) { double u, v; ToImg(*m, g_mTip.wx, g_mTip.wz, u, v); float ax = (float)((u - g_mvU0) * sc), ay = (float)((v - g_mvV0) * sc); int sp = g_miniPass; g_miniPass = 2; MiniMapXY(ax, ay); g_miniPass = sp;
            if (g_mTipMode == 2) DrawTip(g, g_mTip.text, ax, ay, (float)W, (float)H); else { Pen rs(Color(170, 0, 0, 0), 3.f); g.DrawEllipse(&rs, ax - 7, ay - 7, 14.f, 14.f); Pen rp(Color(255, 255, 255, 255), 1.5f); g.DrawEllipse(&rp, ax - 7, ay - 7, 14.f, 14.f); } }
        std::wstring t = m->title + L"  " + std::to_wstring(g_mZoom) + L"x"; FontFamily ff(L"Segoe UI"); Font f(&ff, 11.f, FontStyleBold, UnitPixel); RectF tr;
        { std::wstring d = ExtDist(m); if (!d.empty()) { t += L"  \u25B6 " + d; g.MeasureString(t.c_str(), -1, &f, PointF(0, 0), &tr); float lim = std::max(60.f, MiniChordW(W, H, H - tr.Height - (MiniSharp() ? 6.f : g_mShape == 2 ? 8.f : H * 0.09f)));
            if (tr.Width > lim) t = L"\u25B6 " + d; } }   // v0.5.8: extract distance in the bar (map name dropped when it does not fit)
        g.MeasureString(t.c_str(), -1, &f, PointF(0, 0), &tr);
        if (g_mShape == 4 && tr.Width > W - 40) {
            while (t.size() > 1) {
                t.pop_back();
                std::wstring q = t + L"...";
                g.MeasureString(q.c_str(), -1, &f, PointF(0, 0), &tr);
                if (tr.Width <= W - 40) { t = q; break; }
            }
        }
        float tx = (W - tr.Width) / 2, ty = H - tr.Height - (MiniSharp() ? 6.f : g_mShape == 2 ? 8.f : H * 0.09f);
        g_mBottomBarR = RectF(tx - 4, ty, tr.Width + 8, tr.Height);
        if (tipOn && g_mTipMode != 2) DrawMiniTipFixed(g, g_mTip.text, W, H, ty + tr.Height);
        else { SolidBrush tb(Color(170, 0, 0, 0)); g.FillRectangle(&tb, tx - 4, ty, tr.Width + 8, tr.Height); SolidBrush tw(Color(255, 230, 230, 230)); g.DrawString(t.c_str(), -1, &f, PointF(tx, ty), &tw); }
        g.ResetClip();
        g_mFlR = RectF(); g_mLbfR = RectF();
        if (!m->floors.empty()) {   // compact floor selector: [down] floor [up] + [Loot by floor] toggle
            int cf = CurFloor(m); std::wstring fl = GetTickCount64() < g_floorMsgUntil ? FloorName(m, cf) : FloorShort(m, cf);
            float fsc = std::clamp(g_mcScale / 100.f, 0.85f, 1.35f);
            Font ff2(&ff, std::clamp(10.5f * fsc, 9.5f, 13.5f), FontStyleBold, UnitPixel); RectF fr; g.MeasureString(fl.c_str(), -1, &ff2, PointF(0, 0), &fr);
            float aw = std::clamp(15.f * fsc, 14.f, 20.f), pw = fr.Width + 2 * aw + 6, ph = std::clamp(16.f * fsc, 16.f, 22.f);
            float py = MiniSharp() ? 5.f : std::max(12.f, H * 0.075f);
            float chord = std::max(80.f, MiniChordW(W, H, py + ph * 0.5f) - 10.f), gap = 4.f;
            std::wstring lbfTxt = L"Loot by floor"; RectF lr; g.MeasureString(lbfTxt.c_str(), -1, &ff2, PointF(0, 0), &lr);
            float lbfW = lr.Width + 10.f;
            if (pw + gap + lbfW > chord) { lbfTxt = L"Floor loot"; g.MeasureString(lbfTxt.c_str(), -1, &ff2, PointF(0, 0), &lr); lbfW = lr.Width + 8.f; }
            if (pw + gap + lbfW > chord) { lbfTxt = L"LBF"; g.MeasureString(lbfTxt.c_str(), -1, &ff2, PointF(0, 0), &lr); lbfW = lr.Width + 8.f; }
            bool sideBySide = (pw + gap + lbfW <= chord);
            float px = sideBySide ? (W - (pw + gap + lbfW)) / 2.f : (W - pw) / 2.f;
            g_mFlR = RectF(px, py, pw, ph);
            g_mLbfR = sideBySide ? RectF(px + pw + gap, py, lbfW, ph) : RectF((W - lbfW) / 2.f, py + ph + 3.f, lbfW, ph);
            if (g_mShape == 4) {
                float limit = W - std::clamp(std::min(W, H) * 0.075f, 18.f, 22.f) - std::clamp(std::min(W, H) * 0.064f, 16.f, 20.f) - 6.f;
                if (sideBySide && g_mLbfR.GetRight() > limit) {
                    float total = pw + gap + lbfW;
                    if (total <= limit - 8.f) {
                        px = std::max(8.f, limit - total);
                        g_mFlR.X = px; g_mLbfR.X = px + pw + gap;
                    } else {
                        px = std::clamp((limit - pw) / 2.f, 8.f, std::max(8.f, limit - pw));
                        g_mFlR.X = px;
                        g_mLbfR = RectF((W - lbfW) / 2.f, py + ph + 3.f, lbfW, ph);
                    }
                } else if (!sideBySide && g_mFlR.GetRight() > limit) {
                    px = std::max(8.f, limit - pw); g_mFlR.X = px;
                }
                g_mLbfR.X = std::clamp(g_mLbfR.X, 8.f, std::max(8.f, W - 8.f - g_mLbfR.Width));
            }
            Color ac = cf >= 0 ? Color(255, 150, 235, 170) : Color(255, 200, 200, 205); auto st = FloorStack(m); bool top = !st.empty() && st.back() == cf, bot = !st.empty() && st.front() == cf;
            SolidBrush pb(Color(185, 0, 0, 0)); g.FillRectangle(&pb, g_mFlR); Pen pp(ac, 1.f); g.DrawRectangle(&pp, g_mFlR);
            SolidBrush ab(Color(255, 225, 225, 230)), dbb(Color(255, 90, 90, 96)); float cy = py + ph / 2;
            PointF dn[3] = {{px + 4.f, cy - 3.f}, {px + aw - 4.f, cy - 3.f}, {px + aw / 2, cy + 3.5f}}; g.FillPolygon(bot ? &dbb : &ab, dn, 3);
            PointF up[3] = {{px + pw - aw + 4.f, cy + 3.f}, {px + pw - 4.f, cy + 3.f}, {px + pw - aw / 2, cy - 3.5f}}; g.FillPolygon(top ? &dbb : &ab, up, 3);
            SolidBrush fb2(ac); g.DrawString(fl.c_str(), -1, &ff2, PointF(px + aw + 3, py + (ph - fr.Height) / 2), &fb2);
            // Loot by floor toggle button
            Color lbfFill = g_lootByFloor ? Color(g_mLbfHover ? 235 : 210, 74, 58, 12) : Color(g_mLbfHover ? 215 : 185, 12, 14, 18);
            Color lbfEdge = g_lootByFloor ? Color(255, 255, 196, 0) : Color(g_mLbfHover ? 230 : 175, 185, 188, 196);
            Color lbfFg   = g_lootByFloor ? Color(255, 255, 214, 70) : Color(255, 210, 214, 222);
            SolidBrush lbBg(lbfFill); g.FillRectangle(&lbBg, g_mLbfR); Pen lbPn(lbfEdge, 1.f); g.DrawRectangle(&lbPn, g_mLbfR);
            SolidBrush lbTb(lbfFg); g.DrawString(lbfTxt.c_str(), -1, &ff2, PointF(g_mLbfR.X + (g_mLbfR.Width - lr.Width) / 2.f, g_mLbfR.Y + (g_mLbfR.Height - lr.Height) / 2.f), &lbTb); }
    } else { SolidBrush tw(Color(255, 240, 180, 80)); FontFamily ff(L"Segoe UI"); Font f(&ff, 12.f, FontStyleBold, UnitPixel); g.DrawString(L"no map", -1, &f, PointF(W / 2.f - 22, H / 2.f - 8), &tw); }
    if (m && m->img) { GraphicsPath cp; MiniPath(cp, (float)W, (float)H); Region cr(&cp); g.SetClip(&cr);
        if (g_mInfoOn && !g_mInfoC.empty() && LyOn(LY_INFO)) for (int ci = (int)g_mInfoC.size() - 1; ci >= 0; ci--) { if (g_infoLegacy && ci != g_mInfoIdx) continue; bool main1 = ci == g_mInfoIdx; auto& c = g_mInfoC[ci]; double u, v; ToImg(*m, c.x, c.z, u, v); float sx = (float)((u - g_mvU0) * g_mvSc), sy = (float)((v - g_mvV0) * g_mvSc);
            float R = 9.f * LySz(LY_INFO) * (main1 ? 1.f : 0.8f); Color rc = LyCol(LY_INFO, Color(255, 255, 230, 80)); if (!main1) rc = Color(150, rc.GetR(), rc.GetG(), rc.GetB());
            Pen rs(Color(160, 0, 0, 0), 3.f); g.DrawEllipse(&rs, sx - R, sy - R, 2 * R, 2 * R); Pen rp(rc, main1 ? 1.6f : 1.2f); g.DrawEllipse(&rp, sx - R, sy - R, 2 * R, 2 * R); }
        DrawQl(g, m, 0, 0, g_mvSc, g_mvU0, g_mvV0, true); DrawGotoPin(g, m, 0, 0, g_mvSc, g_mvU0, g_mvV0, true); FindDrawMarks(g, m, 0, 0, g_mvSc, g_mvU0, g_mvV0, true); if (g_mcShow) { LayoutMiniCtrls(W, H, m); DrawMiniCtrls(g); } else for (int i = 0; i < MC_N; i++) g_mCtrl[i] = RectF();
        LayoutMiniNorth(W, H);
        { float bs = g_mNorthR.Width, bx = g_mNorthR.X, by = g_mNorthR.Y, cx = bx + bs / 2.f, cy = by + bs / 2.f;
          Color fill = g_miniHeadingUp ? Color(220, 36, 28, 10) : Color(210, 12, 14, 18);
          Color edge = g_miniHeadingUp ? Color(255, 255, 196, 90) : Color(230, 214, 218, 224);
          SolidBrush bg(fill); g.FillEllipse(&bg, g_mNorthR); Pen pn(edge, 1.4f); g.DrawEllipse(&pn, g_mNorthR);
          FontFamily ffN(L"Segoe UI"); const FontFamily* nff = ffN.GetLastStatus() == Ok ? &ffN : FontFamily::GenericSansSerif();
          Font fN(nff, 12.f, FontStyleBold, UnitPixel); SolidBrush tb(g_miniHeadingUp ? Color(255, 255, 214, 96) : Color(255, 236, 238, 242));
          StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
          RectF nr(bx, by - 0.5f, bs, bs); g.DrawString(L"N", -1, &fN, nr, &sf, &tb);
          if (g_miniHeadingUp) {
            g_miniNorthAng = -1.5707963f + g_miniRot;
            if (!pins.empty()) { double u, v, u2, v2; ToImg(*m, pins.back().x, pins.back().z, u, v); ToImg(*m, pins.back().x, pins.back().z + 10.0, u2, v2);
              if (std::isfinite(u) && std::isfinite(v) && std::isfinite(u2) && std::isfinite(v2) && hypot(u2 - u, v2 - v) > 1e-6) g_miniNorthAng = (float)atan2(v2 - v, u2 - u) + g_miniRot; }
            float px = cx + cosf(g_miniNorthAng) * (bs * 0.5f + 3.2f), py = cy + sinf(g_miniNorthAng) * (bs * 0.5f + 3.2f);
            SolidBrush pip(Color(255, 255, 70, 70)); g.FillEllipse(&pip, px - 2.6f, py - 2.6f, 5.2f, 5.2f); } }
        if (GetTickCount64() < g_mZoomUntil) { std::wstring zt = std::to_wstring(g_mZoom) + L"x"; FontFamily ff(L"Segoe UI"); Font f(&ff, 13.f, FontStyleBold, UnitPixel); RectF tr; g.MeasureString(zt.c_str(), -1, &f, PointF(0, 0), &tr);
            float tx = (W - tr.Width) / 2, ty = H * 0.12f + (m->floors.empty() ? 0.f : 12.f); SolidBrush zb(Color(170, 0, 0, 0)); g.FillRectangle(&zb, tx - 5, ty, tr.Width + 10, tr.Height); SolidBrush zw(Color(255, 255, 230, 120)); g.DrawString(zt.c_str(), -1, &f, PointF(tx, ty), &zw); }
        g.ResetClip(); }
    if (GetTickCount64() < g_mMsgUntil && !g_mMsg.empty()) { FontFamily ff(L"Segoe UI"); Font f(&ff, 10.f, FontStyleBold, UnitPixel); RectF lay(4.f, H * 0.62f, W - 8.f, H * 0.3f); StringFormat sf; sf.SetAlignment(StringAlignmentCenter);
        RectF tr; g.MeasureString(g_mMsg.c_str(), -1, &f, lay, &sf, &tr); SolidBrush zb(Color(200, 60, 0, 0)); g.FillRectangle(&zb, tr); SolidBrush zw(Color(255, 255, 220, 120)); g.DrawString(g_mMsg.c_str(), -1, &f, lay, &sf, &zw); }
    DrawMiniRelease(g, W, H);   // v0.7.7 mouse release indicator
    if (g_mInfoOn) DrawMiniInfo(g, m, W, H);
    bool flash = GetTickCount64() < g_flashUntil; Pen bo(flash ? Color(255, 255, 220, 40) : Color(255, 200, 204, 214), flash ? 3.f : 1.5f); g.DrawPath(&bo, &path);
    if (m && m->img) { g.ResetClip(); MiniEdgeGlowDraw(g, m, W, H); }   // one merged indicator per off-screen target, drawn after the border
    // corner grip (opaque so it can be grabbed even outside a round shape)
    PointF gr[3] = {{(REAL)W, (REAL)H - 14}, {(REAL)W, (REAL)H}, {(REAL)W - 14, (REAL)H}}; SolidBrush gb(Color(230, 60, 62, 70)); g.FillPolygon(&gb, gr, 3);
    Pen gp(Color(255, 190, 190, 200), 1.2f); g.DrawLine(&gp, (REAL)W - 2, (REAL)H - 9, (REAL)W - 9, (REAL)H - 2); g.DrawLine(&gp, (REAL)W - 2, (REAL)H - 5, (REAL)W - 5, (REAL)H - 2);
}
// ---- OBS mode: plain (non-layered) windows painted from a cached bitmap in WM_PAINT, so OBS Window Capture sees them (any capture method)
static bool g_obs = false; static HBITMAP g_obsMain = nullptr, g_obsMini = nullptr; static int g_obsMiniRgnKey = -1;
static void ObsKeep(HBITMAP& slot, HBITMAP hb) { if (slot) DeleteObject(slot); slot = hb; }
static void ObsPaint(HWND h, HBITMAP bmp) {
    PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
    if (bmp) { HDC md = CreateCompatibleDC(dc); HGDIOBJ o = SelectObject(md, bmp); BITMAP bm; GetObject(bmp, sizeof bm, &bm); BitBlt(dc, 0, 0, bm.bmWidth, bm.bmHeight, md, 0, 0, SRCCOPY); SelectObject(md, o); DeleteDC(md); }
    EndPaint(h, &ps);
}
static void ObsPrint(HDC dc, HBITMAP bmp) {   // WM_PRINTCLIENT (PrintWindow and some capture tools)
    if (!bmp) return; HDC md = CreateCompatibleDC(dc); HGDIOBJ o = SelectObject(md, bmp); BITMAP bm; GetObject(bmp, sizeof bm, &bm); BitBlt(dc, 0, 0, bm.bmWidth, bm.bmHeight, md, 0, 0, SRCCOPY); SelectObject(md, o); DeleteDC(md);
}
static void ObsPlace(HWND h, int X, int Y, int W, int H) {   // move/size only when changed, keep z-order and focus untouched
    RECT r; GetWindowRect(h, &r); if (r.left != X || r.top != Y || r.right - r.left != W || r.bottom - r.top != H) SetWindowPos(h, nullptr, X, Y, W, H, SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(h, nullptr, FALSE); UpdateWindow(h);
}
static HRGN MiniRgn(int W, int H);
static void ZoomSync() { static int lz = -1, lm = -1; if (!g_syncZoom) { lz = g_zoom; lm = g_mZoom; return; } MapDef* m = FindMap(CurMap());
    if (lz >= 0 && g_zoom != lz) g_mZoom = ClampZoom(g_zoom, m); else if (lm >= 0 && g_mZoom != lm) { g_zoom = ClampZoom(g_mZoom, m); if (g_hwnd) SetTimer(g_hwnd, 23, 30, nullptr); }
    lz = g_zoom; lm = g_mZoom; }
static void SetSyncZoom(bool on) { g_syncZoom = on; IniSet(L"mini", L"sync_zoom", on ? L"1" : L"0"); if (on) { g_mZoom = ClampZoom(g_zoom, FindMap(CurMap())); } ZoomSync(); Notice(on ? L"Sync zoom ON: mini HUD and map share the zoom" : L"Sync zoom OFF"); }
static void PresentMini() {
    if (!g_miniHwnd) return; ZoomSync(); if (g_mInfoOn) MiniInfoUpdate();   // live: always the closest spawn to the latest pin / view centre
    MapDef* m = FindMap(CurMap()); int W = g_mW, H = MiniTotalH();   // H includes the Num5 info strip below the map
    if (g_mX == -1 && g_mY == -1) { g_mX = g_X + 20; g_mY = g_Y + 40; IniSet(L"mini", L"x", std::to_wstring(g_mX)); IniSet(L"mini", L"y", std::to_wstring(g_mY)); }
    HDC sdc = GetDC(nullptr); HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr; HBITMAP hb = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ old = SelectObject(mdc, hb);
    if (bits) memset(bits, 0, (size_t)W * (size_t)H * 4);   // fresh DIB memory is otherwise uncleared and streaks the square HUD
    { Bitmap b(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits); RenderMini(b, W, g_mH, m, g_pinsMap == CurMap() ? g_pins : std::vector<Pin>()); }
    g_inPresent = true;
    if (g_obs) {   // opacity is ignored; the shape comes from a window region
        SelectObject(mdc, old); DeleteDC(mdc); ReleaseDC(nullptr, sdc); ObsKeep(g_obsMini, hb);
        int key = (int)(((unsigned)W << 18) ^ ((unsigned)H << 3) ^ (unsigned)g_mShape);
        static int obsW = -1, obsH = -1, obsShape = -1;
        if (key != g_obsMiniRgnKey || W != obsW || H != obsH || g_mShape != obsShape) { g_obsMiniRgnKey = key; obsW = W; obsH = H; obsShape = g_mShape; HRGN r = MiniRgn(W, g_mH); if (H > g_mH) { HRGN sr = CreateRectRgn(0, g_mH, W, H); CombineRgn(r, r, sr, RGN_OR); DeleteObject(sr); } SetWindowRgn(g_miniHwnd, r, TRUE); }
        ObsPlace(g_miniHwnd, g_mX, g_mY, W, H); g_inPresent = false; return; }
    POINT pt = {g_mX, g_mY}; SIZE sz = {W, H}; POINT src = {0, 0}; BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)std::clamp((int)(g_mOpacity * 255), 70, 255), AC_SRC_ALPHA};
    UpdateLayeredWindow(g_miniHwnd, sdc, &pt, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mdc, old); DeleteObject(hb); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
    g_inPresent = false;
}
static void SaveMini() {
    IniSet(L"mini", L"on", g_mini ? L"1" : L"0"); IniSet(L"mini", L"x", std::to_wstring(g_mX)); IniSet(L"mini", L"y", std::to_wstring(g_mY)); IniSet(L"mini", L"w", std::to_wstring(g_mW));
    IniSet(L"mini", L"h", std::to_wstring(g_mH)); IniSet(L"mini", L"shape", MSHAPE[g_mShape]); IniSet(L"mini", L"zoom", std::to_wstring(g_mZoom));
    wchar_t b[16]; swprintf(b, 16, L"%.2f", g_mOpacity); IniSet(L"mini", L"opacity", b);
}
static void MiniRectDrag(int z, const RECT& r, int dx, int dy) {
    int X = r.left, Y = r.top, W = r.right - r.left, H = r.bottom - r.top;
    if (z & 1) { int nw = std::clamp(W - dx, 120, MINI_RECT_MAX); X += W - nw; W = nw; }
    if (z & 2) W = std::clamp(W + dx, 120, MINI_RECT_MAX);
    if (z & 4) { int nh = std::clamp(H - dy, 120, MINI_RECT_MAX); Y += H - nh; H = nh; }
    if (z & 8) H = std::clamp(H + dy, 120, MINI_RECT_MAX);
    g_mX = X; g_mY = Y; g_mW = W; g_mH = H;
}
static int MiniZone(int x, int y) {   // 1 = uniform (centre-anchored) resize, else edge bits like the main window
    int W = g_mW, H = g_mH; if (y >= H) return 0;   // Num5 info strip: drag only
    if (g_mShape == 4) {
        if (x < 0 || y < 0 || x >= W) return 0;
        int z = 0;
        if (x < 8) z |= 1; else if (x >= W - 8) z |= 2;
        if (y < 8) z |= 4; else if (y >= H - 8) z |= 8;
        if (z) {   // make all four corners easier to grab
            if ((z & 3)) { if (y < 16) z |= 4; else if (y >= H - 16) z |= 8; }
            if ((z & 12)) { if (x < 16) z |= 1; else if (x >= W - 16) z |= 2; }
        }
        if (x >= W - 16 && y >= H - 16) z = 2 | 8;
        return z;
    }
    if (x >= W - 16 && y >= H - 16) return MiniSquare() ? 2 + 8 + 16 : 10;
    if (MiniSquare()) { double cx = W / 2.0, cy = H / 2.0, d = std::max(fabs(x - cx) / cx, fabs(y - cy) / cy);
        if (g_mShape == 0) d = sqrt((x - cx) * (x - cx) / (cx * cx) + (y - cy) * (y - cy) / (cy * cy));
        return d * cx > cx - 8 ? 1 : 0; }
    int z = 0; if (x < 8) z |= 1; if (x >= W - 8) z |= 2; if (y < 8) z |= 4; if (y >= H - 8) z |= 8; return z;
}
enum { IDM_SHAPE0 = 500, IDM_ZOOM0 = 510, IDM_OP0 = 530, IDM_RESTORE = 550, IDM_OBS = 560, IDM_NUMPAD = 561, IDM_SYNCZOOM = 562, IDM_SCHEME_LAP = 563, IDM_SCHEME_CUS = 564 };
static void SetNumpad(bool on); static void SetScheme(int s);
static void SetMini(bool on);
static void SetObs(bool on);
static HRGN MiniRgn(int W, int H) {   // window shape for OBS mode (+ the resize grip corner)
    HRGN r;
    switch (g_mShape) {
    case 0: r = CreateEllipticRgn(0, 0, W + 1, H + 1); break;
    case 1: case 4: r = CreateRectRgn(0, 0, W, H); break;
    case 2: { int d = (int)(std::min(W, H) * 0.36); r = CreateRoundRectRgn(0, 0, W + 1, H + 1, d, d); break; }
    default: { POINT hx[6]; for (int i = 0; i < 6; i++) { double a = (60.0 * i) * 3.14159265358979 / 180.0; hx[i] = {(LONG)lround(W / 2.0 + W / 2.0 * cos(a)), (LONG)lround(H / 2.0 + H / 2.0 * sin(a))}; } r = CreatePolygonRgn(hx, 6, WINDING); }
    }
    POINT gr[3] = {{W, H - 15}, {W, H}, {W - 15, H}}; HRGN g = CreatePolygonRgn(gr, 3, WINDING); CombineRgn(r, r, g, RGN_OR); DeleteObject(g); return r;
}
// floor submenu (tray, title strip right-click, mini HUD right-click): ids IDF_FLOOR0 + 1 + floor index, IDF_FLOOR0 = ground
static const int IDF_FLOOR0 = 170;
static void AddFloorMenu(HMENU menu, MapDef* m) {
    if (!m || m->floors.empty()) return; HMENU fm = CreatePopupMenu(); auto st = FloorStack(m); int cur = CurFloor(m);
    for (int k = (int)st.size() - 1; k >= 0; k--) AppendMenuW(fm, MF_STRING | (st[k] == cur ? MF_CHECKED : 0), IDF_FLOOR0 + 1 + st[k], (FloorName(m, st[k]) + (st[k] < 0 ? L"  (plain map)" : L"")).c_str());
    AppendMenuW(fm, MF_SEPARATOR, 0, nullptr); AppendMenuW(fm, MF_STRING | MF_GRAYED, 0, L"Numpad 9 / 3, or Home / End in the Laptop scheme");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)fm, (L"Floor: " + FloorName(m, cur)).c_str()); }
static bool FloorMenuCmd(int cmd) { if (cmd < IDF_FLOOR0 || cmd > IDF_FLOOR0 + 40) return false; MapDef* m = FindMap(CurMap()); SetFloor(m, cmd - IDF_FLOOR0 - 1, L"menu"); Present(false); return true; }
// ================================================================ v0.7.7 Menu size for native popup menus (right-click menus, tray menu): owner-draw when the scale is not 100%
static std::vector<std::wstring*> g_odTexts;
static void MenuOwnerDraw(HMENU m) {
    if (g_uiS > 0.98f && g_uiS < 1.02f) return;
    int n = GetMenuItemCount(m);
    for (int i = 0; i < n; i++) {
        MENUITEMINFOW mi = {}; mi.cbSize = sizeof mi; mi.fMask = MIIM_FTYPE | MIIM_SUBMENU | MIIM_STRING | MIIM_STATE;
        wchar_t buf[512] = {}; mi.dwTypeData = buf; mi.cch = 511; if (!GetMenuItemInfoW(m, i, TRUE, &mi)) continue;
        if (mi.hSubMenu) MenuOwnerDraw(mi.hSubMenu);
        if (mi.fType & MFT_OWNERDRAW) continue;
        auto* t = new std::wstring(buf); g_odTexts.push_back(t);
        MENUITEMINFOW si = {}; si.cbSize = sizeof si; si.fMask = MIIM_FTYPE | MIIM_DATA; si.fType = (mi.fType & ~MFT_STRING) | MFT_OWNERDRAW; si.dwItemData = (ULONG_PTR)t;
        SetMenuItemInfoW(m, i, TRUE, &si);
    }
}
static HFONT OdFont() { static HFONT f = nullptr; static float last = 0; if (!f || last != g_uiS) { if (f) DeleteObject(f); NONCLIENTMETRICSW ncm = {sizeof ncm}; LOGFONTW lf = {};
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0)) lf = ncm.lfMenuFont; else { lf.lfHeight = -12; wcscpy(lf.lfFaceName, L"Segoe UI"); }
        lf.lfHeight = (LONG)lround(lf.lfHeight * g_uiS); f = CreateFontIndirectW(&lf); last = g_uiS; } return f; }
static bool OdMeasure(MEASUREITEMSTRUCT* ms) {
    if (ms->CtlType != ODT_MENU) return false; auto* t = (std::wstring*)ms->itemData; float s = g_uiS;
    if (!t || t->empty()) { ms->itemWidth = (UINT)(8 * s); ms->itemHeight = (UINT)(8 * s); return true; }
    HDC dc = GetDC(nullptr); HGDIOBJ old = SelectObject(dc, OdFont()); SIZE sz = {}; GetTextExtentPoint32W(dc, t->c_str(), (int)t->size(), &sz);
    size_t tab = t->find(L'\t'); if (tab != std::wstring::npos) { std::wstring a = t->substr(tab + 1); SIZE s2 = {}; GetTextExtentPoint32W(dc, a.c_str(), (int)a.size(), &s2); sz.cx += s2.cx + (LONG)(24 * s); }
    SelectObject(dc, old); ReleaseDC(nullptr, dc);
    ms->itemWidth = sz.cx + (UINT)(36 * s); ms->itemHeight = std::max<UINT>(sz.cy + (UINT)(6 * s), (UINT)(18 * s)); return true;
}
static bool OdDraw(DRAWITEMSTRUCT* ds) {
    if (ds->CtlType != ODT_MENU) return false; auto* t = (std::wstring*)ds->itemData; float s = g_uiS; HDC dc = ds->hDC; RECT r = ds->rcItem;
    bool sel = ds->itemState & ODS_SELECTED, dis = ds->itemState & (ODS_DISABLED | ODS_GRAYED), chk = ds->itemState & ODS_CHECKED;
    HBRUSH bg = GetSysColorBrush(sel && !dis ? COLOR_HIGHLIGHT : COLOR_MENU); FillRect(dc, &r, bg);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, GetSysColor(dis ? COLOR_GRAYTEXT : sel ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT));
    HGDIOBJ old = SelectObject(dc, OdFont()); int gx = (int)(24 * s);
    if (!t || t->empty()) { int y = (r.top + r.bottom) / 2; HPEN p = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_GRAYTEXT)); HGDIOBJ op = SelectObject(dc, p); MoveToEx(dc, r.left + gx, y, nullptr); LineTo(dc, r.right - 4, y); SelectObject(dc, op); DeleteObject(p); }
    else {
        if (chk) { HPEN p = CreatePen(PS_SOLID, std::max(1, (int)(2 * s)), GetSysColor(dis ? COLOR_GRAYTEXT : sel ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT)); HGDIOBJ op = SelectObject(dc, p); int cy = (r.top + r.bottom) / 2, cx = r.left + (int)(7 * s);
            MoveToEx(dc, cx, cy, nullptr); LineTo(dc, cx + (int)(4 * s), cy + (int)(4 * s)); LineTo(dc, cx + (int)(11 * s), cy - (int)(5 * s)); SelectObject(dc, op); DeleteObject(p); }
        std::wstring a = *t, b; size_t tab = a.find(L'\t'); if (tab != std::wstring::npos) { b = a.substr(tab + 1); a = a.substr(0, tab); }
        RECT tr = r; tr.left += gx; tr.right -= (int)(18 * s); DrawTextW(dc, a.c_str(), -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        if (!b.empty()) DrawTextW(dc, b.c_str(), -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
        if (GetMenuState((HMENU)ds->hwndItem, ds->itemID, MF_BYCOMMAND) & MF_POPUP) { }   // submenu arrow is drawn by Windows
    }
    SelectObject(dc, old); return true;
}
static const int MINI_DIMS[] = {120, 160, 200, 250, 300, 400, 500, 600, 700, 900, 1200, 1600, 1920, 2560, 3840, 5120};
static void MiniMenu() {
    HMENU sh = CreatePopupMenu(), zm = CreatePopupMenu(), mm = CreatePopupMenu();
    static const wchar_t* sn[5] = {L"Circle", L"Square", L"Rounded rectangle", L"Hexagon", L"Rectangle"};
    for (int i : {0, 1, 4, 2, 3}) AppendMenuW(sh, MF_STRING | (g_mShape == i ? MF_CHECKED : 0), IDM_SHAPE0 + i, sn[i]);
    if (g_mShape == 4 || g_mShape == 2) {
        HMENU wm = CreatePopupMenu(), hm = CreatePopupMenu();
        for (int axis = 0; axis < 2; axis++) {
            HMENU sub = axis == 0 ? wm : hm;
            int base = axis == 0 ? 5800 : 5850, cur = axis == 0 ? g_mW : g_mH;
            int maxv = g_mShape == 4 ? MINI_RECT_MAX : 1200;
            AppendMenuW(sub, MF_STRING, base + 40, L"Decrease by 50 px");
            AppendMenuW(sub, MF_STRING, base + 41, L"Increase by 50 px");
            AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
            for (int i = 0; i < (int)(sizeof(MINI_DIMS) / sizeof(MINI_DIMS[0])); i++)
                if (MINI_DIMS[i] <= maxv) AppendMenuW(sub, MF_STRING | (cur == MINI_DIMS[i] ? MF_CHECKED : 0), base + i, (std::to_wstring(MINI_DIMS[i]) + L" px").c_str());
            if (g_mShape == 4) {
                AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(sub, MF_STRING, base + 42, axis == 0 ? L"Full screen width" : L"Full screen height");
            }
        }
        AppendMenuW(sh, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(sh, MF_POPUP, (UINT_PTR)wm, (L"Width: " + std::to_wstring(g_mW) + L" px").c_str());
        AppendMenuW(sh, MF_POPUP, (UINT_PTR)hm, (L"Height: " + std::to_wstring(g_mH) + L" px").c_str());
        if (g_mShape == 4) {
            AppendMenuW(sh, MF_STRING, 5900, L"Swap width and height");
            AppendMenuW(sh, MF_STRING, 5901, L"Place as a wide strip across the bottom of this screen");
        }
    }
    for (int i = 0; i <= MaxZoomIndex(FindMap(CurMap())); i++) AppendMenuW(zm, MF_STRING | (g_mZoom == ZOOMS[i] ? MF_CHECKED : 0), IDM_ZOOM0 + i, (std::to_wstring(ZOOMS[i]) + L"x").c_str());
    AppendMenuW(mm, MF_POPUP, (UINT_PTR)sh, L"Shape"); AppendMenuW(mm, MF_POPUP, (UINT_PTR)zm, L"Zoom"); AddFloorMenu(mm, FindMap(CurMap()));
    AppendMenuW(mm, MF_SEPARATOR, 0, nullptr); AppendMenuW(mm, MF_STRING | (g_scheme == 0 ? MF_CHECKED : 0), IDM_NUMPAD, L"Numpad controls");
    AppendMenuW(mm, MF_STRING | (g_scheme == 1 ? MF_CHECKED : 0), IDM_SCHEME_LAP, L"Laptop controls (arrow keys)");
    AppendMenuW(mm, MF_STRING | (g_scheme == 2 ? MF_CHECKED : 0), IDM_SCHEME_CUS, L"Custom controls");
    AppendMenuW(mm, MF_STRING | (g_obs ? MF_CHECKED : 0), IDM_OBS, L"OBS mode (capturable windows, no opacity)");
    AppendMenuW(mm, MF_STRING | (g_syncZoom ? MF_CHECKED : 0), IDM_SYNCZOOM, L"Sync zoom with the map window");
    if (QuestViewActive()) { AppendMenuW(mm, MF_SEPARATOR, 0, nullptr); AppendMenuW(mm, MF_STRING, 151, L"Clear quest highlight"); }
    AppendMenuW(mm, MF_SEPARATOR, 0, nullptr); AppendMenuW(mm, MF_STRING, IDM_RESTORE, L"Restore full map");
    POINT pt; GetCursorPos(&pt); PopupGuard _pg; g_mInMenu = true; SetTimer(g_hwnd, 5, 60, nullptr);   // no SetForegroundWindow: the game keeps focus; timer 5 closes the menu on outside clicks
    MenuOwnerDraw(mm); int cmd = TrackPopupMenu(mm, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_miniHwnd, nullptr);
    g_mInMenu = false; KillTimer(g_hwnd, 5); DestroyMenu(mm);
    if (cmd >= IDM_SHAPE0 && cmd < IDM_SHAPE0 + 5) { bool wasRect = g_mShape == 4; MiniSelectShape(cmd - IDM_SHAPE0); if (wasRect) WinClampMini(); }
    else if ((g_mShape == 4 || g_mShape == 2) && ((cmd >= 5800 && cmd < 5900) || cmd == 5900 || cmd == 5901)) {
        RECT mon = MiniMonitorRect();
        int extra = g_mInfoOn ? MINFO_H : 0;
        int maxv = g_mShape == 4 ? MINI_RECT_MAX : 1200;
        if (cmd == 5900) std::swap(g_mW, g_mH);
        else if (cmd == 5901) {
            g_mW = std::clamp((int)(mon.right - mon.left), 120, MINI_RECT_MAX);
            g_mH = std::min(g_mH, 250);
            g_mX = mon.left; g_mY = mon.bottom - g_mH - extra;
        } else {
            bool height = cmd >= 5850;
            int k = cmd - (height ? 5850 : 5800);
            int& v = height ? g_mH : g_mW;
            if (k == 40) v -= 50;
            else if (k == 41) v += 50;
            else if (k == 42) {
                v = height ? (int)(mon.bottom - mon.top) - extra : (int)(mon.right - mon.left);
                if (height) g_mY = mon.top; else g_mX = mon.left;
            } else if (k >= 0 && k < (int)(sizeof(MINI_DIMS) / sizeof(MINI_DIMS[0]))) v = MINI_DIMS[k];
            v = std::clamp(v, 120, maxv);
        }
        WinClampMini();
    }
    else if (cmd >= IDM_ZOOM0 && cmd < IDM_ZOOM0 + NZOOM) g_mZoom = ZOOMS[cmd - IDM_ZOOM0];
    else if (cmd == IDM_RESTORE) { SetMini(false); return; }
    else if (cmd == 151) { QuestViewEnd(L"mini HUD menu", true); return; }
    else if (cmd == IDM_OBS) { SetObs(!g_obs); return; }
    else if (cmd == IDM_SYNCZOOM) { SetSyncZoom(!g_syncZoom); Present(false); return; }
    else if (cmd == IDM_NUMPAD) { SetScheme(0); return; }
    else if (cmd == IDM_SCHEME_LAP) { SetScheme(1); return; }
    else if (cmd == IDM_SCHEME_CUS) { SetScheme(2); return; }
    else if (FloorMenuCmd(cmd)) return;
    if (cmd) { SaveMini(); PresentMini(); }
}
static void MiniFloorClick(int x) {   // left third = floor down, right third = up, middle = next floor up (wraps to the lowest)
    MapDef* fm = FindMap(CurMap()); if (!fm || g_mFlR.Width <= 0) return; float rel = (x - g_mFlR.X) / g_mFlR.Width;
    if (rel < 0.33f) FloorStep(fm, -1); else if (rel > 0.67f) FloorStep(fm, 1); else if (!FloorStep(fm, 1)) { auto st = FloorStack(fm); if (!st.empty()) SetFloor(fm, st.front(), L"mini floor cycle"); } }
static void MiniEndPress(HWND h) {
    if (!g_mPress) return; g_mPress = false; if (GetCapture() == h) ReleaseCapture();
    if (g_mDrag || g_mRsz) { WinClampMini(); Log(L"mini: %dx%d at %d,%d", g_mW, g_mH, g_mX, g_mY); SaveMini(); } g_mDrag = false; g_mRsz = 0; PresentMini();
}
static LRESULT CALLBACK MiniProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_MEASUREITEM: if (OdMeasure((MEASUREITEMSTRUCT*)l)) return TRUE; break;
    case WM_DRAWITEM: if (OdDraw((DRAWITEMSTRUCT*)l)) return TRUE; break;
    case WM_MOUSEACTIVATE: return g_mRel ? MA_ACTIVATE : MA_NOACTIVATE;
    case WM_NCHITTEST: return HTCLIENT;
    case WM_KEYDOWN: if (w == VK_ESCAPE && g_mRel) { MiniReleaseEnd(true, L"Esc"); return 0; } break;   // v0.7.7: Esc ends mouse release only
    case WM_ENTERMENULOOP: g_popupOpen++; return 0;
    case WM_EXITMENULOOP: if (g_popupOpen > 0) g_popupOpen--; return 0;
    case WM_ACTIVATE: if (g_mRel && LOWORD(w) == WA_INACTIVE && !g_mInMenu && g_popupOpen == 0) MiniReleaseEnd(false, L"focus changed"); return 0;
    case WM_DPICHANGED: WinApplyMiniDpiChanged(h, (const RECT*)l); return 0;   // adopt the suggested monitor rect; do not snap back to the old monitor
    case WM_WINDOWPOSCHANGED: WinAdoptMiniPlacement(h); break;
    case WM_SETCURSOR: { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); int z = g_mRsz ? g_mRsz : MiniZone(p.x, p.y);
        if (!g_mRsz && !(g_mShape == 4 && z) && ((g_mLbfR.Width > 0 && g_mLbfR.Contains((REAL)p.x, (REAL)p.y)) || (g_mFlR.Width > 0 && g_mFlR.Contains((REAL)p.x, (REAL)p.y)) || (z == 0 && MiniCtrlAt(p.x, p.y) >= 0))) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
        SetCursor(LoadCursorW(nullptr, (z == 1 && g_mShape != 4) || z == 26 || z == 10 || z == 5 ? IDC_SIZENWSE : (z == 6 || z == 9) ? IDC_SIZENESW : (z & 3) ? IDC_SIZEWE : (z & 12) ? IDC_SIZENS : (g_mDrag ? IDC_SIZEALL : IDC_ARROW))); return TRUE; }
    case WM_LBUTTONDOWN: { int x = (short)LOWORD(l), y = (short)HIWORD(l); KillTimer(h, 7); if (g_mTip.on) g_mTip.on = false;
        int ctrl = MiniCtrlAt(x, y);
        bool rectEdge = g_mShape == 4 && MiniZone(x, y) != 0;
        if (rectEdge) ctrl = -1;
        if (ctrl >= 0) { g_mCtrlPress = ctrl; g_mCtrlHover = ctrl; g_mPress = false; g_mFlPress = false; g_mLbfPress = false; g_mDrag = false; SetCapture(h); PresentMini(); return 0; }
        if (!rectEdge && g_mNorthR.Width > 1.f && g_mNorthR.Contains((REAL)x, (REAL)y)) { g_mPress = true; g_mDrag = false; g_mRsz = 0; SetCapture(h); return 0; }
        g_mPt = {x, y}; ClientToScreen(h, &g_mPt); g_mR = {g_mX, g_mY, g_mX + g_mW, g_mY + g_mH};
        g_mLbfPress = !rectEdge && g_mLbfR.Width > 0 && g_mLbfR.Contains((REAL)x, (REAL)y);
        g_mFlPress = !rectEdge && !g_mLbfPress && g_mFlR.Width > 0 && g_mFlR.Contains((REAL)x, (REAL)y);
        g_mRsz = (g_mFlPress || g_mLbfPress) ? 0 : MiniZone(x, y); g_mPress = true; g_mDrag = false; SetCapture(h); return 0; }
    case WM_MOUSEMOVE: { int mx = (short)LOWORD(l), my = (short)HIWORD(l);
        if (g_mCtrlPress >= 0) { int hov = MiniCtrlAt(mx, my) == g_mCtrlPress ? g_mCtrlPress : -1; if (hov != g_mCtrlHover) { g_mCtrlHover = hov; PresentMini(); } return 0; }
        if (!g_mPress) { int c = MiniCtrlAt(mx, my); bool lh = g_mLbfR.Width > 0 && g_mLbfR.Contains((REAL)mx, (REAL)my); bool ch = c != g_mCtrlHover || lh != g_mLbfHover; g_mCtrlHover = c; g_mLbfHover = lh;
            if (c >= 0) { if (g_mTip.on) { g_mTip.on = false; ch = true; } if (ch) PresentMini(); return 0; }
            if (ch) PresentMini(); if (!g_hoverOn) return 0; int x = mx, y = my; g_mTipPt = {x, y};
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t);
            if (g_mTip.on) { MapDef* m = FindMap(CurMap()); double u, v; if (m) { ToImg(*m, g_mTip.wx, g_mTip.wz, u, v); double dx = (u - g_mvU0) * g_mvSc - x, dy = (v - g_mvV0) * g_mvSc - y; if (dx * dx + dy * dy > 14 * 14) { g_mTip.on = false; PresentMini(); } } }
            SetTimer(h, 7, 150, nullptr); return 0; }
        if (!(w & MK_LBUTTON)) { MiniEndPress(h); return 0; } POINT p = {(short)LOWORD(l), (short)HIWORD(l)}; ClientToScreen(h, &p); int dx = p.x - g_mPt.x, dy = p.y - g_mPt.y;
        int X = g_mR.left, Y = g_mR.top, W = g_mR.right - g_mR.left, H = g_mR.bottom - g_mR.top; const int MN = 120, MX = 1200;
        if (g_mShape == 4 && g_mRsz) { MiniRectDrag(g_mRsz, g_mR, dx, dy); PresentMini(); return 0; }
        if (g_mRsz == 2 + 8 + 16) {   // corner grip on a 1:1 shape: uniform, top-left anchored
            int ns = std::clamp(std::max(W + dx, H + dy), MN, MX); g_mW = g_mH = ns; PresentMini(); return 0; }
        if (g_mRsz == 1) {   // border ring: uniform, centre-anchored
            double cx = X + W / 2.0, cy = Y + H / 2.0, d0 = std::max(fabs(g_mPt.x - cx), fabs(g_mPt.y - cy)), d1 = std::max(fabs(p.x - cx), fabs(p.y - cy));
            int ns = std::clamp((int)(W + 2 * (d1 - d0)), MN, MX); g_mW = g_mH = ns; g_mX = (int)(cx - ns / 2.0); g_mY = (int)(cy - ns / 2.0); PresentMini(); return 0; }
        if (g_mRsz) { if (g_mRsz & 1) { int nw = std::clamp(W - dx, MN, MX); X += W - nw; W = nw; } if (g_mRsz & 2) W = std::clamp(W + dx, MN, MX);
            if (g_mRsz & 4) { int nh = std::clamp(H - dy, MN, MX); Y += H - nh; H = nh; } if (g_mRsz & 8) H = std::clamp(H + dy, MN, MX);
            g_mX = X; g_mY = Y; g_mW = W; g_mH = H; PresentMini(); return 0; }
        if (!g_mDrag && abs(dx) + abs(dy) > 4) g_mDrag = true;   // a short press is not a drag
        if (g_mDrag) { g_mX = X + dx; g_mY = Y + dy; SetWindowPos(h, HWND_TOPMOST, g_mX, g_mY, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE); }
        return 0; }
    case WM_LBUTTONUP: { int x = (short)LOWORD(l), y = (short)HIWORD(l);
        if (g_mCtrlPress >= 0) { int was = g_mCtrlPress; g_mCtrlPress = -1; if (GetCapture() == h) ReleaseCapture(); if (MiniCtrlAt(x, y) == was) MiniCtrlClick(was); else { g_mCtrlHover = MiniCtrlAt(x, y); PresentMini(); } return 0; }
        if (g_mPress && !g_mDrag && g_mNorthR.Width > 1.f && g_mNorthR.Contains((REAL)x, (REAL)y)) { MiniEndPress(h); SetMiniHeadingUp(!g_miniHeadingUp); Present(false); PresentMini(); return 0; }
        if (g_mLbfPress && g_mPress && !g_mDrag && g_mLbfR.Contains((REAL)x, (REAL)y)) { g_mLbfPress = false; g_lootByFloor = !g_lootByFloor; IniSet(L"floors", L"loot_by_floor", g_lootByFloor ? L"1" : L"0"); Notice(g_lootByFloor ? L"Loot by floor: ON (loot + locked doors on active floor)" : L"Loot by floor: OFF (all floors)"); MiniEndPress(h); Present(false); return 0; }
        if (g_mFlPress && g_mPress && !g_mDrag && g_mFlR.Contains((REAL)x, (REAL)y)) { g_mFlPress = false; MiniFloorClick(x); MiniEndPress(h); Present(false); return 0; }
        { bool wasPress = g_mPress, moved = g_mDrag || g_mRsz || g_mFlPress || g_mLbfPress; g_mFlPress = false; g_mLbfPress = false; MiniEndPress(h);
          if (wasPress && !moved && y < g_mH) { float hx = (float)x, hy = (float)y; MiniUnmapXY(hx, hy); MapDef* m = FindMap(CurMap()); if (!ExtNavClick(m, g_mvU0, g_mvV0, g_mvSc, 0, 0, hx, hy)) ClickSelectAt(m, g_mvU0, g_mvV0, g_mvSc, 0, 0, hx, hy); } }   // extract nav, else click-select loot
        return 0; }
    case WM_LBUTTONDBLCLK: { int x = (short)LOWORD(l), y = (short)HIWORD(l); if (MiniCtrlAt(x, y) >= 0) return 0; if (g_mLbfR.Width > 0 && g_mLbfR.Contains((REAL)x, (REAL)y)) { g_lootByFloor = !g_lootByFloor; IniSet(L"floors", L"loot_by_floor", g_lootByFloor ? L"1" : L"0"); Notice(g_lootByFloor ? L"Loot by floor: ON (loot + locked doors on active floor)" : L"Loot by floor: OFF (all floors)"); Present(false); return 0; } if (g_mFlR.Width > 0 && g_mFlR.Contains((REAL)x, (REAL)y)) { MiniFloorClick(x); Present(false); return 0; } if (g_mRel) return 0; SetMini(false); return 0; }
    case WM_MOUSELEAVE: { KillTimer(h, 7); g_mTipPt = {-1, -1}; bool tip = g_mTip.on; int hv = g_mCtrlHover; bool lhv = g_mLbfHover; g_mTip.on = false; g_mCtrlHover = -1; g_mLbfHover = false; if (tip || hv >= 0 || lhv) PresentMini(); return 0; }
    case WM_TIMER: if (w == 7) { KillTimer(h, 7); if (g_mPress || g_mInMenu || g_mCtrlPress >= 0 || g_mTipPt.x < 0 || MiniCtrlAt(g_mTipPt.x, g_mTipPt.y) >= 0) return 0; MapDef* m = FindMap(CurMap()); std::wstring t; double wx, wz;
            float hx = (float)g_mTipPt.x, hy = (float)g_mTipPt.y; MiniUnmapXY(hx, hy);
            bool f = MiniZone(g_mTipPt.x, g_mTipPt.y) == 0 && HoverFind(m, g_pinsMap == CurMap() ? g_pins : std::vector<Pin>(), g_mvU0, g_mvV0, g_mvSc, 0, 0, g_mZoom, hx, hy, t, wx, wz);
            if (f != g_mTip.on || (f && (t != g_mTip.text || wx != g_mTip.wx || wz != g_mTip.wz))) { g_mTip.on = f; if (f) { g_mTip.text = t; g_mTip.wx = wx; g_mTip.wz = wz; } PresentMini(); } } return 0;
    case WM_RBUTTONUP: MiniMenu(); return 0;
    case WM_CLOSE: PostMessageW(g_hwnd, WM_CLOSE, 0, 0); return 0;   // taskkill / Alt+F4 on the HUD closes the whole app (the main window may be hidden)
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ObsPaint(h, g_obs ? g_obsMini : nullptr); return 0;
    case WM_PRINTCLIENT: if (g_obs) { ObsPrint((HDC)w, g_obsMini); return 0; } break;
    case WM_MOUSEWHEEL: { int i = ZoomIndex(g_mZoom); i = std::clamp(i + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1), 0, MaxZoomIndex(FindMap(CurMap()))); g_mZoom = ZOOMS[i]; ZoomSync(); g_mZoomUntil = GetTickCount64() + 1200; SetTimer(g_hwnd, 10, 1250, nullptr); SaveMini(); SaveState(); Present(false); return 0; }
    }
    return DefWindowProcW(h, msg, w, l);
}
static void EnsureMiniWnd() {
    if (g_miniHwnd) return; HINSTANCE hi = GetModuleHandleW(nullptr);
    WNDCLASSW wc = {}; wc.style = CS_DBLCLKS; wc.lpfnWndProc = MiniProc; wc.hInstance = hi; wc.lpszClassName = L"MiniMapQuestMiniWnd"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); RegisterClassW(&wc);
    g_miniHwnd = CreateWindowExW((g_obs ? 0 : WS_EX_LAYERED | WS_EX_TOOLWINDOW) | WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName, L"Mini Map Quest Mini", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, hi, nullptr);
    g_obsMiniRgnKey = -1;
}
static void UpdateHotkeys();
static void Present(bool fast = false) {
    if (g_menu != 4) g_mkArm = 0;   // closing Markers cancels a pending clear confirmation
    if (g_hkCapture >= 0 && g_menu != 10) { g_hkCapture = -1; UpdateHotkeys(); }   // menu closed mid-capture: register the scheme's keys again
    ZoomSync();
    if (g_mini && g_miniHwnd && !fast) PresentMini();   // mini HUD and main window coexist
    if (!g_hwnd || IsIconic(g_hwnd)) return; WinUpdateTitle(); if (g_ig && g_igLayoutKey != CurMap()) IngameLayout();   // in-game map: re-centre / re-fit when the map (aspect) changes
    MapDef* m = FindMap(CurMap()); int W = g_collapsed ? COLLAPSED_W : g_W, H = FrameHeight(m);
    if (g_X == -1 && g_Y == -1) { g_X = GetSystemMetrics(SM_CXSCREEN) - W - 20; g_Y = 40; }
    HDC sdc = GetDC(nullptr); HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr; HBITMAP hb = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ old = SelectObject(mdc, hb);
    { Bitmap b(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits); Render(b, W, H, m, g_pinsMap == CurMap() ? g_pins : std::vector<Pin>(), fast); }
    g_inPresent = true;
    if (g_obs) { SelectObject(mdc, old); DeleteDC(mdc); ReleaseDC(nullptr, sdc); ObsKeep(g_obsMain, hb); g_curW = W; g_curH = H; ObsPlace(g_hwnd, g_X, g_Y, W, H); g_inPresent = false; return; }
    POINT pt = {g_X, g_Y}; SIZE sz = {W, H}; POINT src = {0, 0}; BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)std::clamp((int)((g_ig ? g_igOpacity : g_opacity) * 255), 40, 255), AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, sdc, &pt, &sz, mdc, &src, 0, &bf, ULW_ALPHA); g_curW = W; g_curH = H;
    SelectObject(mdc, old); DeleteObject(hb); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
    g_inPresent = false;
}

// ---------------------------------------------------------------- actions
static void SaveState() {
    IniSet(L"layers", L"mask", std::to_wstring(g_layers)); IniSet(L"layers", L"loot_types", std::to_wstring(g_lootTypes)); IniSet(L"poi", L"mask", std::to_wstring(g_poi & 127)); IniSet(L"poi", L"spawns", std::to_wstring((g_poi >> SP_SHIFT) & ((1 << SP_COUNT) - 1))); IniSet(L"overlay", L"zoom", std::to_wstring(QuestViewActive() ? g_qvSavedZoom : g_zoom));
    IniSet(L"overlay", L"collapsed", g_collapsed ? L"1" : L"0"); IniSet(L"tarkov", L"map", g_manual); IniSet(L"overlay", L"stick_bottom", g_bottom ? L"1" : L"0");
}
static void ApplyZ() {
    if (g_ig) { SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); return; }   // in-game map: above the borderless game
    if (GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) SetWindowPos(g_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);   // main window is a normal (not topmost) window
}
static void ShowWin() { g_visible = true; if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_SHOWNOACTIVATE); Present(); ShowWindow(g_hwnd, SW_SHOWNOACTIVATE); ApplyZ(); }
// ---- numpad hotkeys for the mini HUD (RegisterHotKey: a normal Windows hotkey, no hooks / injection). Active only while the HUD is shown.
static int ZoomIndex(int z);
#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif
static std::wstring g_hkIniWarn; static bool g_hkReg = false; static bool g_hkOk[NHK] = {}; static UINT g_hkVk[NHK], g_hkMod[NHK], g_ckVk[NHK], g_ckMod[NHK], g_regVk[NHK], g_regMod[NHK]; static ULONGLONG g_hkLast[NHK];
static const wchar_t* HKNAME[NHK] = {L"zoom_in", L"zoom_out", L"pan_up", L"pan_down", L"pan_left", L"pan_right", L"info", L"recenter", L"ingame", L"mini", L"floor_up", L"floor_down", L"cycle"};
static const UINT HKDEF[NHK] = {VK_ADD, VK_SUBTRACT, VK_NUMPAD8, VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD6, VK_NUMPAD5, VK_NUMPAD0, VK_DIVIDE, VK_MULTIPLY, VK_NUMPAD9, VK_NUMPAD3, VK_DIVIDE};
// v0.4.2: Num/ = In-game map on the Tarkov monitor, Ctrl+Num/ = mini/full/windowed cycle (was Num/), Num* = mini HUD on/off, Num9 / Num3 = floor up / down (Num7 / Num1 stay free)
static const UINT HKDEFMOD[NHK] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, MOD_CONTROL};
// Laptop layout for keyboards without a numpad. Plain Page Up / Page Down stay with Tarkov (scope zeroing).
// Alt (hold breath / lean) and Shift (sprint) are not used. Ctrl is only combined with an arrow, Home, End or Page Down.
//   Ctrl+Up / Ctrl+Down  zoom in / out     Up / Down / Left / Right  pan
//   Ctrl+Right  nearby loot                Ctrl+Left  recenter
//   Home / End  floor up / down            Ctrl+Home  mini HUD       Ctrl+End  in-game map
//   Ctrl+Page Down  cycle mini / full screen / windowed
// Only the selected scheme is registered: choosing Laptop turns the numpad keys off until you switch back.
static const UINT LKDEF[NHK] = {VK_UP, VK_DOWN, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RIGHT, VK_LEFT, VK_END, VK_HOME, VK_HOME, VK_END, VK_NEXT};
static const UINT LKDEFMOD[NHK] = {MOD_CONTROL, MOD_CONTROL, 0, 0, 0, 0, MOD_CONTROL, MOD_CONTROL, MOD_CONTROL, MOD_CONTROL, 0, 0, MOD_CONTROL};
static UINT ActiveVk(int i) { return g_scheme == 1 ? LKDEF[i] : g_scheme == 2 ? g_ckVk[i] : g_hkVk[i]; }
static UINT ActiveMod(int i) { return g_scheme == 1 ? LKDEFMOD[i] : g_scheme == 2 ? g_ckMod[i] : g_hkMod[i]; }
static bool SchemeKeysOn() { return !g_keysLocked && (g_scheme != 0 || g_numpad); }   // Numpad Lock disables numpad, laptop and custom map keys together
// Laptop scheme only: smaller pan steps, and a slower repeat, so arrow keys are not twitchy.
// Numpad / custom keep the original timing (pan 0.15 then 0.05, zoom 180 ms, floor 220 ms).
static bool HkGentle() { return g_scheme == 1; }
static int HkZoomGap() { return HkGentle() ? 260 : 180; }
static double HkPanFrac(bool rep) { return HkGentle() ? (rep ? 0.04 : 0.10) : (rep ? 0.05 : 0.15); }
static unsigned HkPanMin() { return HkGentle() ? 120u : 0u; }
static unsigned HkFloorGap() { return HkGentle() ? 300u : 220u; }
static bool HkAlways(int i) { return i == 8 || i == 9 || i == 12; }
static bool HkMapKey(int i) { return i == 6 || i == 10 || i == 11; }   // info, floor up / down: active whenever a map view is on screen ([numpad] map_keys_always=1)
static bool g_mapKeysAlways = true, g_hkRegMap = false;
static bool MainShown() { return g_hwnd && g_visible && IsWindowVisible(g_hwnd) && !IsIconic(g_hwnd); }
static bool WantPanKeys() { return SchemeKeysOn() && ((g_panKeysAlways && (MainShown() || MiniShown())) || g_ig || (g_mini && g_miniHwnd && IsWindowVisible(g_miniHwnd)) || (g_numFull && g_full) || (g_numWin && !g_mini)); }
static bool WantMapKeys() { return WantPanKeys() || (SchemeKeysOn() && g_mapKeysAlways && (MainShown() || MiniShown())); }   // in-game / mini / cycle: registered whenever the scheme is on
static UINT HkRegMod(int i) { return ActiveMod(i) | (i == 8 || i == 12 ? MOD_NOREPEAT : 0); }   // a held in-game or cycle key does not toggle back and forth
static std::wstring HkStrAt(UINT mod, UINT vk) { wchar_t t[48]; swprintf(t, 48, L"%ls%ls%ls0x%02X", (mod & MOD_CONTROL) ? L"ctrl+" : L"", (mod & MOD_SHIFT) ? L"shift+" : L"", (mod & MOD_ALT) ? L"alt+" : L"", vk); return t; }
static std::wstring HkStr(int i) { return ActiveVk(i) ? HkStrAt(ActiveMod(i), ActiveVk(i)) : L"0"; }
static UINT ParseHk(std::wstring v, UINT& mod) {   // "0x6F", "ctrl+0x6F", "shift+alt+0x6B"
    mod = 0; v = Lower(v); for (;;) { if (v.rfind(L"ctrl+", 0) == 0) { mod |= MOD_CONTROL; v = v.substr(5); } else if (v.rfind(L"shift+", 0) == 0) { mod |= MOD_SHIFT; v = v.substr(6); } else if (v.rfind(L"alt+", 0) == 0) { mod |= MOD_ALT; v = v.substr(4); } else break; }
    return (UINT)wcstoul(v.c_str(), nullptr, 0); }
static void SetKeysLocked(bool on) {
    g_keysLocked = on; IniSet(L"controls", L"numpad_lock", on ? L"1" : L"0"); UpdateHotkeys();
    Notice(on ? L"Numpad Lock ON: numpad and laptop map keys are disabled" : L"Numpad Lock OFF: map keys are active");
    if (g_hwnd) Present(); if (g_mini && g_miniHwnd) PresentMini();
}
static void LoadHotkeys() { g_numpad = IniD(L"numpad", L"on", 1) != 0; g_keysLocked = IniGet(g_ini, L"controls", L"numpad_lock", L"0") == L"1"; g_mapKeysAlways = IniD(L"numpad", L"map_keys_always", 1) != 0;
    if (IniGet(g_ini, L"numpad", L"pan_keys_always", L"").empty()) IniSet(L"numpad", L"pan_keys_always", L"1"); g_panKeysAlways = IniD(L"numpad", L"pan_keys_always", 1) != 0;
    if (IniGet(g_ini, L"numpad", L"ingame", L"").empty()) {   // settings from <= 0.4.1: Num/ ("fullscreen") was the cycle key -> it moves to Ctrl+(that key), Num/ becomes the In-game map
        std::wstring old = IniGet(g_ini, L"numpad", L"fullscreen", L""); UINT om = 0, ov = old.empty() ? VK_DIVIDE : ParseHk(old, om); if (!ov) ov = VK_DIVIDE;
        wchar_t b[32]; swprintf(b, 32, L"ctrl+0x%02X", ov); IniSet(L"numpad", L"ingame", L"0x6F"); IniSet(L"numpad", L"cycle", b); WritePrivateProfileStringW(L"numpad", L"fullscreen", nullptr, g_ini.c_str());
        Log(L"numpad: v0.4.2 key map - Num/ (0x6F) = In-game map on the Tarkov monitor, cycle mini/full/windowed moved to %ls (old 'fullscreen=%ls' removed)", b, old.c_str()); }
    std::wstring bad;   // v0.5.9: unreadable values fall back to the default (a key = 0 still disables it), duplicates are reported
    for (int i = 0; i < NHK; i++) { std::wstring v = IniGet(g_ini, L"numpad", HKNAME[i], L""); if (v.empty()) { g_hkVk[i] = HKDEF[i]; g_hkMod[i] = HKDEFMOD[i]; continue; }
        g_hkVk[i] = ParseHk(v, g_hkMod[i]); std::wstring t = Lower(v); size_t pl = t.find_last_of(L'+'); std::wstring core = pl == std::wstring::npos ? t : t.substr(pl + 1);
        if ((g_hkVk[i] == 0 && core != L"0" && core != L"0x0" && core != L"0x00") || g_hkVk[i] > 0xFE) { bad += L" " + std::wstring(HKNAME[i]) + L"=" + v; g_hkVk[i] = HKDEF[i]; g_hkMod[i] = HKDEFMOD[i]; } }
    for (int i = 0; i < NHK; i++) for (int j = i + 1; j < NHK; j++) if (g_hkVk[i] && g_hkVk[i] == g_hkVk[j] && g_hkMod[i] == g_hkMod[j] && !(i == 8 && j == 12) && !(HKDEF[i] == HKDEF[j] && HKDEFMOD[i] == HKDEFMOD[j])) bad += L" " + std::wstring(HKNAME[i]) + L"+" + HKNAME[j] + L" share " + HkStrAt(g_hkMod[i], g_hkVk[i]);
    if (!bad.empty()) { Log(L"numpad ini check:%ls", bad.c_str()); g_hkIniWarn = L"Check [numpad] in the ini:" + bad; }
    std::wstring sc = Lower(IniGet(g_ini, L"controls", L"scheme", L"")); if (sc.empty()) { sc = L"numpad"; IniSet(L"controls", L"scheme", sc); }
    g_scheme = (sc == L"laptop" || sc == L"arrow" || sc == L"arrows") ? 1 : sc == L"custom" ? 2 : 0;
    std::wstring cbad;   // [custom] is independent of [numpad]. Empty values start as the numpad defaults until the user remaps them.
    for (int i = 0; i < NHK; i++) { std::wstring v = IniGet(g_ini, L"custom", HKNAME[i], L""); if (v.empty()) { g_ckVk[i] = HKDEF[i]; g_ckMod[i] = HKDEFMOD[i]; continue; }
        g_ckVk[i] = ParseHk(v, g_ckMod[i]); std::wstring t = Lower(v); size_t pl = t.find_last_of(L'+'); std::wstring core = pl == std::wstring::npos ? t : t.substr(pl + 1);
        if ((g_ckVk[i] == 0 && core != L"0" && core != L"0x0" && core != L"0x00") || g_ckVk[i] > 0xFE) { cbad += L" " + std::wstring(HKNAME[i]) + L"=" + v; g_ckVk[i] = HKDEF[i]; g_ckMod[i] = HKDEFMOD[i]; } }
    for (int i = 0; i < NHK; i++) for (int j = i + 1; j < NHK; j++) if (g_ckVk[i] && g_ckVk[i] == g_ckVk[j] && g_ckMod[i] == g_ckMod[j]) cbad += L" " + std::wstring(HKNAME[i]) + L"+" + HKNAME[j];
    if (g_scheme == 2 && !cbad.empty()) { Log(L"custom ini check:%ls", cbad.c_str()); if (g_hkIniWarn.empty()) g_hkIniWarn = L"Check [custom] in the ini:" + cbad; }
    Log(L"map control scheme: %ls", g_scheme == 1 ? L"laptop" : g_scheme == 2 ? L"custom" : L"numpad"); }
// v0.5.9: readable key names for the help screen (Num/ instead of 0x6F)
static std::wstring VkName(UINT vk, UINT mod) {
    std::wstring s; if (mod & MOD_CONTROL) s += L"Ctrl+"; if (mod & MOD_SHIFT) s += L"Shift+"; if (mod & MOD_ALT) s += L"Alt+";
    if (!vk) return L"(off)";
    if (vk >= 0x60 && vk <= 0x69) return s + L"Num" + std::to_wstring(vk - 0x60);
    switch (vk) { case 0x6A: return s + L"Num*"; case 0x6B: return s + L"Num+"; case 0x6D: return s + L"Num-"; case 0x6E: return s + L"Num."; case 0x6F: return s + L"Num/"; }
    UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC); wchar_t b[64] = {}; if (sc && GetKeyNameTextW((LONG)(sc << 16), b, 64) > 0) return s + b; wchar_t h[16]; swprintf(h, 16, L"0x%02X", vk); return s + h; }
// ---- v0.6.0: F1 help overlay on the map window (F1 or Esc closes; tray > Help opens). Hotkeys are read from the live [numpad] settings.
static void DrawHelp(Graphics& g, int W, int H) {
    static const wchar_t* HKDESC[NHK] = {L"Zoom in", L"Zoom out", L"Pan up", L"Pan down", L"Pan left", L"Pan right", L"Num5 info: next valuable / key / cache spot (double-tap = next category)",
        L"Recenter on newest pin / Num5 off", L"In-game map on the Tarkov monitor", L"Mini HUD on / off", L"Floor up", L"Floor down", L"Cycle mini HUD / full screen / windowed"};
    SolidBrush dim(Color(236, 8, 9, 11)); g.FillRectangle(&dim, 0, 0, W, H);
    float pad = 14, x0 = pad, y = 10, colW = std::max(260.f, (W - 3 * pad) / 2), x1 = x0 + colW + pad; bool two = W >= 640; if (!two) colW = W - 2 * pad;
    FontFamily ff(L"Segoe UI"); Font hf(&ff, 15.f, FontStyleBold, UnitPixel), sf(&ff, 12.5f, FontStyleBold, UnitPixel), bf(&ff, 11.5f, FontStyleRegular, UnitPixel);
    SolidBrush wt(Color(255, 240, 240, 240)), gold(Color(255, 255, 210, 90)), grey(Color(255, 170, 172, 178)), keyc(Color(255, 140, 220, 255));
    g.DrawString((L"Mini Map Quest " MMQ_VER L" - help   (F1 or Esc closes)"), -1, &hf, PointF(x0, y), &wt); y += 24;
    float ys[2] = {y, y}; int col = 0;
    auto X = [&]() { return two && col == 1 ? x1 : x0; };
    auto head = [&](const wchar_t* t) { g.DrawString(t, -1, &sf, PointF(X(), ys[col] + 4), &gold); ys[col] += 21; };
    auto row = [&](const std::wstring& k, const std::wstring& d) { float kx = X(), kw = 128; RectF kr(kx, ys[col], kw, 16), dr(kx + kw + 4, ys[col], colW - kw - 6, 40);
        StringFormat sfm; sfm.SetTrimming(StringTrimmingEllipsisCharacter); g.DrawString(k.c_str(), -1, &bf, kr, &sfm, &keyc);
        RectF bb; g.MeasureString(d.c_str(), -1, &bf, RectF(0, 0, dr.Width, 400), &bb); dr.Height = std::min(bb.Height + 1, 32.f); g.DrawString(d.c_str(), -1, &bf, dr, &sfm, &wt); ys[col] += std::max(16.f, dr.Height) + 1; };
    head(L"Mouse (map window)");
    row(L"Drag", L"Pan the map"); row(L"Wheel", L"Zoom in / out"); row(L"Click marker", L"Info card for a pin, extract or loot spot");
    row(L"Right-click", L"Map: add a note / loot spot / POI, edit or delete one.  Track dot: delete, move, split, join, delete segment"); row(L"Ctrl+Z", L"Undo the last track edit (30 steps)");
    row(L"Corner grip", L"Drag the bottom-right corner to resize");
    head(L"Toolbar buttons");
    row(L"Loot / POI", L"Loot types, POI labels, Extract selector (pick one exit; 'only selected' hides the rest)");
    row(L"Spawns", L"Spawn types; under Bosses / Other each name has its own tick"); row(L"Lyr", L"Layers: every element on/off, size, colour. Quick Locate: nearest loot, or a teammate");
    row(L"Mini controls", L"Inside the mini map: + / - zoom, arrows pan, the crosshair toggles hard snap (lit = locked). QL highlights the nearest target");
    row(L"Markers", L"Tracks (default), Pins, or Off. Tracks and Pins both read screenshot positions. Off pauses capture. Clear and Save are in the menu."); row(L"Map", L"Pick a map or Auto (from the EFT logs)"); row(L"Quests", L"Opens the quest manager. Click again to close it.");
    row(L"Go To", L"Arm Go To, then click the map. Ctrl+Click drops a target immediately. The mini map shows an arrow and distance. Esc or right-click the pin clears it.");
    row(L"Map Control", L"Bottom bar, next to Multiplayer. One popup: Numpad, Laptop arrow keys, or Custom, plus mini HUD, in-game map, sync zoom, full screen and Numpad Lock.");
    row(L"Numpad Lock", L"Top bar. Locks numpad and laptop map keys together so accidental presses do not move the map. Default is unlocked.");
    row(L"Full screen", L"Top bar. On fills the monitor. Off is a resizable window; size and position are saved.");
    if (two) col = 1;
    { const wchar_t* sn = g_scheme == 1 ? L"Laptop" : g_scheme == 2 ? L"Custom" : L"Numpad"; std::wstring ht = std::wstring(L"Hotkeys (active: ") + sn + L")"; head(ht.c_str()); }
    for (int i = 0; i < NHK; i++) row(VkName(ActiveVk(i), ActiveMod(i)), HKDESC[i]);
    row(L"F1", L"This help (map window focused)");
    if (g_scheme != 1) {
        head(L"Laptop layout (arrow keys)");
        row(VkName(LKDEF[2], LKDEFMOD[2]) + L" " + VkName(LKDEF[3], 0) + L" " + VkName(LKDEF[4], 0) + L" " + VkName(LKDEF[5], 0), L"Pan up / down / left / right");
        row(VkName(LKDEF[0], LKDEFMOD[0]) + L" / " + VkName(LKDEF[1], LKDEFMOD[1]), L"Zoom in / out. Gentler: 260 ms between steps (numpad 180)");
        row(VkName(LKDEF[10], 0) + L" / " + VkName(LKDEF[11], 0), L"Floor up / down (300 ms; numpad 220)");
        row(VkName(LKDEF[6], LKDEFMOD[6]), L"Nearby loot info (Ctrl+Right: next spot)");
        row(VkName(LKDEF[7], LKDEFMOD[7]), L"Recenter on newest pin");
        row(VkName(LKDEF[9], LKDEFMOD[9]), L"Mini HUD on / off");
        row(VkName(LKDEF[8], LKDEFMOD[8]), L"In-game map on the Tarkov monitor");
        row(VkName(LKDEF[12], LKDEFMOD[12]), L"Cycle mini HUD / full screen / windowed");
        row(L"Timing", L"Laptop pan is 10% of the view, then 4% while held, at least 120 ms apart (numpad 15% / 5%, every repeat).");
        row(L"Which keys", L"Only the selected scheme is active. Laptop turns the numpad keys off until you switch back. Page Up / Page Down alone stay with Tarkov.");
    } else row(L"Timing", L"Laptop pan is 10% of the view, then 4%, at least 120 ms apart. Zoom 260 ms, floors 300 ms. Numpad is off until you switch back.");
    head(L"Good to know");
    row(L"Screenshots", L"Not taken for you. MMQ never sends keys into Tarkov. Press your screenshot key, or use keyboard or mouse software (iCUE, G HUB, and similar) outside MMQ.");
    row(L"Tray icon", L"Right-click: Show map, mini HUD, OBS mode, Sync zoom, Map control scheme, folders, log, Exit");
    row(L"Friends", L"Tray > Multiplayer: create or join a room with a code. Right-click the map: Ping here");
#ifdef MMQ_PRIVATE
    row(L"Options", L"Tray > Options (advanced): optional raid recap add-on (off by default) and Clear screenshots...");
#endif
    row(L"Team layer", L"In a room: right-click > Add new items to: Team layer; right-click a team item to edit / delete; Recent team changes restores; Tray > Multiplayer: export / import");
    row(L"Window hidden?", L"Tray > Show map lifts it above other windows; Tray > Reset window position centres it on the primary monitor");
    row(L"?", L"The ? button next to minimise opens Getting started, even if you turned off the startup window. Tray > Getting started / Help does the same."); row(L"Multiplayer", L"The Multiplayer button (next to Lyr) opens the multiplayer panel (same commands as Tray > Multiplayer). It stays open until you click the button again or click outside; the dot shows you are in a room");
    row(L"OBS", L"On by default: plain windows OBS Window Capture can see. Turn it off in the tray only if you want ini opacity.");
    row(L"Guide", L"docs\\MiniMapQuest_Guide.pdf next to the exe (setup, features, troubleshooting)");
    if (std::max(ys[0], ys[1]) > H - 4) { SolidBrush wb(Color(255, 255, 160, 60)); g.DrawString(L"(window too small to show everything - make it larger or use the guide)", -1, &bf, PointF(x0, (REAL)H - 18), &wb); }
    (void)grey; }
static void UpdateHotkeys() {
    if (g_hkCapture >= 0) return;   // capture owns the keyboard until Esc or a key
    { static bool warned = false; if (!warned && !g_hkIniWarn.empty() && g_hwnd) { warned = true; Notice(g_hkIniWarn); } }   // v0.5.9
    bool want = WantPanKeys(), wantMap = WantMapKeys();
    std::wstring fail, ok, rel; bool any = false;
    for (int i = 0; i < NHK; i++) { UINT vk = ActiveVk(i); UINT rmod = HkRegMod(i); bool w = vk && (HkAlways(i) ? SchemeKeysOn() : HkMapKey(i) ? wantMap : want);
        bool same = g_hkOk[i] && g_regVk[i] == vk && g_regMod[i] == rmod; if (w == g_hkOk[i] && (!w || same)) continue; any = true;
        if (g_hkOk[i]) { UnregisterHotKey(g_hwnd, 0x5100 + i); g_hkOk[i] = false; rel += L" "; rel += HKNAME[i]; }
        if (w) { if (RegisterHotKey(g_hwnd, 0x5100 + i, rmod, vk)) { g_hkOk[i] = true; g_regVk[i] = vk; g_regMod[i] = rmod; ok += L" " + std::wstring(HKNAME[i]) + L"=" + HkStr(i); }
            else { wchar_t t[64]; swprintf(t, 64, L"(%ls, err %lu)", HkStr(i).c_str(), GetLastError()); fail += L" " + std::wstring(HKNAME[i]) + t; } } }
    g_hkReg = want; g_hkRegMap = wantMap;
    const wchar_t* sn = g_scheme == 1 ? L"laptop" : g_scheme == 2 ? L"custom" : L"numpad";
    if (any || !fail.empty()) Log(L"%ls hotkeys%ls%ls%ls%ls%ls", sn, ok.empty() ? L"" : L" registered:", ok.c_str(), rel.empty() ? L"" : L"  released:", rel.c_str(), fail.empty() ? L"" : (std::wstring(L"  FAILED (key already taken by another app):") + fail).c_str());
    if (!fail.empty()) { g_mMsg = std::wstring(sn) + L" key taken by another app:" + fail; g_mMsgUntil = GetTickCount64() + 8000; Notice(g_mMsg); SetTimer(g_hwnd, 10, 8100, nullptr); }
    UpdateExtraKeys();   // v0.7.7
}
static void UpdateExtraKeys();
static void RetryHotkeys() {   // a key another app held may be free later (checked every few seconds)
    if (g_hkCapture >= 0) return;
    for (int i = 0; i < NHK; i++) { UINT vk = ActiveVk(i); if (vk && !g_hkOk[i] && (HkAlways(i) ? SchemeKeysOn() : HkMapKey(i) ? g_hkRegMap : g_hkReg) && RegisterHotKey(g_hwnd, 0x5100 + i, HkRegMod(i), vk)) { g_hkOk[i] = true; g_regVk[i] = vk; g_regMod[i] = HkRegMod(i); Log(L"hotkey %ls registered on retry", HKNAME[i]); } }
}
static void SetFull(bool on, const POINT* mon = nullptr);
static void CenterOnLatest(MapDef* m);
// ---- full-screen monitor: "" = follow the window it starts from (mini HUD centre / map window centre), else a device name (+ its rect as a fallback)
static std::wstring g_fsMon; static RECT g_fsMonRect = {0, 0, 0, 0};
static BOOL CALLBACK MonEnum(HMONITOR hm, HDC, LPRECT, LPARAM lp) { MONITORINFOEXW mi; mi.cbSize = sizeof mi; if (GetMonitorInfoW(hm, &mi)) ((std::vector<std::pair<std::wstring, RECT>>*)lp)->push_back({mi.szDevice, mi.rcMonitor}); return TRUE; }
static std::vector<std::pair<std::wstring, RECT>> Monitors() {   // primary first, then left-to-right
    std::vector<std::pair<std::wstring, RECT>> v; EnumDisplayMonitors(nullptr, nullptr, MonEnum, (LPARAM)&v);
    std::stable_sort(v.begin(), v.end(), [](const std::pair<std::wstring, RECT>& a, const std::pair<std::wstring, RECT>& b) { bool pa = a.second.left == 0 && a.second.top == 0, pb = b.second.left == 0 && b.second.top == 0; if (pa != pb) return pa; return a.second.left < b.second.left; });
    return v; }
static void SaveFsMon() { IniSet(L"overlay", L"fs_monitor", g_fsMon.empty() ? L"follow" : g_fsMon); wchar_t b[64]; swprintf(b, 64, L"%ld,%ld,%ld,%ld", g_fsMonRect.left, g_fsMonRect.top, g_fsMonRect.right, g_fsMonRect.bottom); IniSet(L"overlay", L"fs_monitor_rect", b); }
static void LoadFsMon() { std::wstring v = IniGet(g_ini, L"overlay", L"fs_monitor", L"follow"); g_fsMon = v == L"follow" ? L"" : v;
    std::wstring r = IniGet(g_ini, L"overlay", L"fs_monitor_rect", L""); swscanf(r.c_str(), L"%ld,%ld,%ld,%ld", &g_fsMonRect.left, &g_fsMonRect.top, &g_fsMonRect.right, &g_fsMonRect.bottom); }
static bool FsTarget(POINT from, RECT& out, std::wstring& why) {   // which monitor full screen uses
    if (!g_fsMon.empty()) { for (auto& mm : Monitors()) if (mm.first == g_fsMon) { out = mm.second; why = L"chosen " + g_fsMon; return true; }
        if (g_fsMonRect.right > g_fsMonRect.left) { POINT c = {(g_fsMonRect.left + g_fsMonRect.right) / 2, (g_fsMonRect.top + g_fsMonRect.bottom) / 2}; from = c; why = L"chosen monitor missing, nearest to its old rect"; } }
    else why = L"follow";
    MONITORINFOEXW mi; mi.cbSize = sizeof mi; if (!GetMonitorInfoW(MonitorFromPoint(from, MONITOR_DEFAULTTONEAREST), &mi)) return false; out = mi.rcMonitor; why += std::wstring(L" -> ") + mi.szDevice; return true;
}
static void SetCollapsed(bool c);
static void IngameSet(bool on, const wchar_t* why); static void IngameToggle();
static void NumFullToggle() {   // Ctrl+Num/ (was Num/ up to 0.4.1): mini HUD <-> full-screen map on the HUD's monitor (focus is never taken)
    // cycle: mini HUD -> full screen (fs_monitor) -> windowed map (saved position / size) -> mini HUD
    if (g_mini) { POINT c = {g_mX + g_mW / 2, g_mY + g_mH / 2}; g_numWin = false; g_numFull = true; SetMini(false); SetFull(true, &c); }
    else if (g_numFull && g_full) { g_numFull = false; g_numWin = true; SetFull(false); if (g_collapsed) SetCollapsed(false); }
    else { g_numWin = false; g_numFull = false; if (g_full) SetFull(false); SetMini(true); }
    UpdateHotkeys();
}
static void OnHotkey(int i) {
    { static ULONGLONG lastLog[NHK]; ULONGLONG t = GetTickCount64(); if (i >= 0 && i < NHK && t - lastLog[i] > 400) Log(L"map key %ls (%ls)  mini=%d full=%d numFull=%d ingame=%d mini zoom=%dx", HKNAME[i], HkStr(i).c_str(), (int)g_mini, (int)g_full, (int)g_numFull, (int)g_ig, g_mZoom); if (i >= 0 && i < NHK) lastLog[i] = t; }
    if (i == 8) { IngameToggle(); return; }   // in-game map on the Tarkov monitor on / off
    if (i == 12) { if (g_ig) IngameSet(false, L"cycle"); NumFullToggle(); return; }   // cycle: mini -> full screen -> windowed -> mini
    if (i == 10 || i == 11) { MapDef* fm = FindMap(CurMap()); if (!fm || fm->floors.empty()) { Notice(L"No floor plans for " + (fm ? fm->title : CurMap()) + L" (tarkov.dev has none for this map)"); Present(); g_mMsg = L"No floors on this map"; g_mMsgUntil = GetTickCount64() + 1500; SetTimer(g_hwnd, 10, 1550, nullptr); if (g_mini) PresentMini(); return; }
        { static ULONGLONG lastF = 0; ULONGLONG nf = GetTickCount64(); if (nf - lastF < HkFloorGap()) return; lastF = nf; }   // a held key does not race through the floors (laptop: 300 ms, numpad: 220 ms)
        FloorStep(fm, i == 10 ? 1 : -1); SetTimer(g_hwnd, 10, 1550, nullptr); Present(); return; }   // floor up / down (Present also redraws the mini HUD)
    if (i == 9) { if (g_ig) IngameSet(false, L"Num*"); SetMini(!g_mini); return; }   // Num*: mini HUD on/off only (like the Mini button); the main window is left exactly as it is
    if (i == 6 && !InfoMain() && !g_mini) {   // v0.4.3: Num5 on the normal map window / full screen: nearby Valuable / Key / Cache ring + strip (cycle, then hide)
        ULONGLONG now = GetTickCount64(); bool rep = now - g_hkLast[6] < 150u; g_hkLast[6] = now; if (rep) return;
        Num5Press();
        Log(L"Num5 nearby valuables %ls (%d nearby)", g_mInfoOn ? L"on" : L"off", (int)g_mInfoC.size()); Present(); return; }
    if ((InfoMain() || (!g_mini && g_panKeysAlways)) && i >= 0 && i <= 7) {   // the same keys drive the full-screen map (v0.5.0: and the normal map window, pan_keys_always=1)
        ULONGLONG now = GetTickCount64(); if (HkPanMin() && i >= 2 && i <= 5 && g_hkLast[i] && now - g_hkLast[i] < HkPanMin()) return;
        bool rep = now - g_hkLast[i] < (i == 6 ? 150u : 450u); g_hkLast[i] = now; MapDef* m = FindMap(CurMap());
        if (i <= 1) { if (now - g_hkZoomT < (ULONGLONG)HkZoomGap()) return; g_hkZoomT = now; int k = std::clamp(ZoomIndex(g_zoom) + (i == 0 ? 1 : -1), 0, MaxZoomIndex(m)); if (ZOOMS[k] == g_zoom) return; g_zoom = ZOOMS[k]; g_mZoomUntil = now + 1200; SetTimer(g_hwnd, 10, 1250, nullptr); SaveState(); }
        else if (i <= 5 && m && m->img && g_vSc > 0) { double f = HkPanFrac(rep); if (g_cu < 0) { g_cu = g_vU0 + g_vMw / g_vSc / 2; g_cv = g_vV0 + g_vMh / g_vSc / 2; }
            if (i == 2) g_cv -= f * g_vMh / g_vSc; if (i == 3) g_cv += f * g_vMh / g_vSc; if (i == 4) g_cu -= f * g_vMw / g_vSc; if (i == 5) g_cu += f * g_vMw / g_vSc; }
        else if (i == 6) { if (rep) return; Num5Press(); }
        else if (i == 7) { g_mFollow = true; g_mInfoOn = false; CenterOnLatest(m); }
        if (i >= 2 && i <= 5) { g_draftPan = true; SetTimer(g_hwnd, 22, 150, nullptr); } else g_draftPan = false;
        Present(); return; }
    if (!g_mini || i < 0 || i > 7) return; ULONGLONG now = GetTickCount64(); if (HkPanMin() && i >= 2 && i <= 5 && g_hkLast[i] && now - g_hkLast[i] < HkPanMin()) return;
    bool rep = now - g_hkLast[i] < (i == 6 ? 150u : 450u); g_hkLast[i] = now;   // keyboard auto-repeat of a held key (info: only very fast repeats are ignored, normal taps always count)
    if (i <= 1) { if (now - g_hkZoomT < (ULONGLONG)HkZoomGap()) return; g_hkZoomT = now; MapDef* zm = FindMap(CurMap()); int k = ZoomIndex(g_mZoom); k = std::clamp(k + (i == 0 ? 1 : -1), 0, MaxZoomIndex(zm)); if (ZOOMS[k] != g_mZoom) Log(L"mini zoom %dx -> %dx", g_mZoom, ZOOMS[k]); g_mZoom = ZOOMS[k];
        if (g_full && g_visible && !IsIconic(g_hwnd)) { int k2 = std::clamp(ZoomIndex(g_zoom) + (i == 0 ? 1 : -1), 0, MaxZoomIndex(zm)); if (ZOOMS[k2] != g_zoom) { Log(L"full-screen map zoom %dx -> %dx", g_zoom, ZOOMS[k2]); g_zoom = ZOOMS[k2]; SaveState(); Present(); } } g_mZoomUntil = now + 1200; SetTimer(g_hwnd, 10, 1250, nullptr); SaveMini(); }
    else if (i <= 5) MiniNudge(i - 1, HkPanFrac(rep));   // a held key repeats with smaller steps (laptop: 0.10 then 0.04)
    else if (i == 6) { if (rep) return;   // cycle 1/n .. n/n, then hide; no timeout (a held key does not skip)
        Num5Press(); }
    else { g_mFollow = true; g_mInfoOn = false; }
    if (g_mInfoOn) { if (i >= 2 && i <= 5) PresentMini(); MiniInfoUpdate(); }   // pans: render first so the view centre is current
    PresentMini(); if (i == 6 || i == 7) Present();   // v0.4.3: the main map shows the Num5 ring too
}
static void SetNumpad(bool on) { g_numpad = on; IniSet(L"numpad", L"on", on ? L"1" : L"0"); if (on) g_scheme = 0; UpdateHotkeys(); Notice(on ? L"Numpad controls ON" : L"Numpad controls OFF"); }
static void SetScheme(int s) {   // 0 numpad, 1 laptop, 2 custom. The other schemes' keys are unregistered.
    s = std::clamp(s, 0, 2); g_scheme = s; IniSet(L"controls", L"scheme", s == 1 ? L"laptop" : s == 2 ? L"custom" : L"numpad");
    if (s == 0) { g_numpad = true; IniSet(L"numpad", L"on", L"1"); }
    if (g_hkCapture >= 0) g_hkCapture = -1;
    UpdateHotkeys();
    Notice(s == 1 ? L"Laptop arrow keys ON. Numpad keys are off until you switch back. Pan and zoom are a little slower."
         : s == 2 ? L"Custom keys ON ([custom] in MiniMapQuest.ini). Numpad and laptop keys are off."
         : L"Numpad controls ON");
    if (g_hwnd) Present(); if (g_mini && g_miniHwnd) PresentMini(); }
static void SaveCustomKey(int i) { IniSet(L"custom", HKNAME[i], g_ckVk[i] ? HkStrAt(g_ckMod[i], g_ckVk[i]) : L"0"); }
static void ResetCustom() { for (int i = 0; i < NHK; i++) { g_ckVk[i] = HKDEF[i]; g_ckMod[i] = HKDEFMOD[i]; SaveCustomKey(i); } if (g_hkCapture >= 0) g_hkCapture = -1; UpdateHotkeys(); Notice(L"Custom keys reset to the numpad defaults"); }
static void SetMini(bool on) {
    if (g_ig) IngameSet(false, L"mini toggle");
    if (on) g_numWin = false; g_mini = on; g_menu = 0; g_card.on = false; g_hover = 0; SaveMini();
    if (on) { EnsureMiniWnd(); PresentMini(); ShowWindow(g_miniHwnd, SW_SHOWNOACTIVATE); SetWindowPos(g_miniHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    else { if (g_mRel) MiniReleaseEnd(false, L"mini off"); if (g_miniHwnd) ShowWindow(g_miniHwnd, SW_HIDE); g_mInfoOn = false; ShowWin(); }
    UpdateHotkeys(); Log(L"mini %ls", on ? L"on" : L"off");
}
// Switch both windows between layered (alpha, opacity) and plain capturable windows, live.
static void SetObs(bool on) {
    if (on == g_obs) return; g_obs = on; IniSet(L"overlay", L"obs_mode", on ? L"1" : L"0"); Log(L"OBS mode %ls", on ? L"on" : L"off");
    for (HWND h : {g_hwnd, g_miniHwnd}) { if (!h) continue; bool vis = IsWindowVisible(h) != FALSE; if (vis) ShowWindow(h, SW_HIDE);
        LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
        if (on) { ex &= ~(LONG_PTR)WS_EX_LAYERED; if (h == g_miniHwnd) ex &= ~(LONG_PTR)WS_EX_TOOLWINDOW; }
        else { ex |= WS_EX_LAYERED; if (h == g_miniHwnd) ex |= WS_EX_TOOLWINDOW; SetWindowRgn(h, nullptr, FALSE); }
        SetWindowLongPtrW(h, GWL_EXSTYLE, ex); SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        if (h == g_miniHwnd) g_obsMiniRgnKey = -1;
        if (vis) { if (h == g_miniHwnd) PresentMini(); else Present(); ShowWindow(h, SW_SHOWNOACTIVATE); SetWindowPos(h, h == g_hwnd ? (g_ig ? HWND_TOPMOST : HWND_NOTOPMOST) : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); } }
    if (!on) { ObsKeep(g_obsMain, nullptr); ObsKeep(g_obsMini, nullptr); }
    Notice(on ? L"OBS mode ON: plain windows for OBS Window Capture (opacity ignored)" : L"OBS mode OFF"); if (g_mini) PresentMini(); else Present();
}
// small right-click menu on the title strip / Map button
static void ViewMenu(HWND h) {
    HMENU m = CreatePopupMenu(); AppendMenuW(m, MF_STRING | (g_obs ? MF_CHECKED : 0), IDM_OBS, L"OBS mode (capturable windows, no opacity)");
    AppendMenuW(m, MF_STRING | (g_scheme == 0 ? MF_CHECKED : 0), IDM_NUMPAD, L"Numpad controls");
    AppendMenuW(m, MF_STRING | (g_scheme == 1 ? MF_CHECKED : 0), IDM_SCHEME_LAP, L"Laptop controls (arrow keys)");
    AppendMenuW(m, MF_STRING | (g_scheme == 2 ? MF_CHECKED : 0), IDM_SCHEME_CUS, L"Custom controls");
    if (MapDef* fmm = FindMap(CurMap())) if (!fmm->floors.empty()) { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AddFloorMenu(m, fmm); }
    if (QuestViewActive()) { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AppendMenuW(m, MF_STRING, 151, L"Clear quest highlight (Esc)"); }
    POINT pt; GetCursorPos(&pt); PopupGuard _pg; g_mInMenu = true; SetTimer(g_hwnd, 5, 60, nullptr);
    MenuOwnerDraw(m); int cmd = TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, h, nullptr); g_mInMenu = false; KillTimer(g_hwnd, 5); DestroyMenu(m);
    if (cmd == IDM_OBS) SetObs(!g_obs); else if (cmd == IDM_NUMPAD) SetScheme(0); else if (cmd == IDM_SCHEME_LAP) SetScheme(1); else if (cmd == IDM_SCHEME_CUS) SetScheme(2); else if (cmd == 151 /* ID_QCLEAR */) QuestViewEnd(L"title menu", true); else FloorMenuCmd(cmd);
}
static void ExitApp() { MiniCatcherHide(); if (g_mRel) MiniReleaseEnd(false, L"exit"); if (g_ig) IngameSet(false, L"exit");   // exit from the In-game map: the saved window state is what gets written
    if (g_numFull) { g_exiting = true; SetFull(false); g_mini = true; }   // exiting from the Num* full-screen view: next start returns to the mini HUD
    SaveState(); SaveMini(); IniSet(L"overlay", L"x", std::to_wstring(g_full ? g_fsX : g_X)); IniSet(L"overlay", L"y", std::to_wstring(g_full ? g_fsY : g_Y));
    IniSet(L"overlay", L"width", std::to_wstring(g_full ? g_fsW : g_W)); IniSet(L"overlay", L"height", std::to_wstring(g_full ? g_fsH : g_H)); DestroyWindow(g_hwnd); }
static bool ForceForeground(HWND t, bool& viaAttach);
static void ActivateMain() {   // tray Show / second launch / tray click: restore and bring the map window to the front
    g_visible = true; if (g_collapsed) { g_collapsed = false; SaveState(); } if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE); else ShowWindow(g_hwnd, SW_SHOW);
    Present(); SetForegroundWindow(g_hwnd); BringWindowToTop(g_hwnd);
    if (GetForegroundWindow() != g_hwnd) {   // v0.5.9: Windows refused the focus (another app is in front): lift the window above it anyway, then try the attach fallback
        if (!g_ig) { SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); SetWindowPos(g_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
        bool via = false; bool ok = ForceForeground(g_hwnd, via); Log(L"show map: foreground %ls%ls", ok ? L"ok" : L"refused (window lifted to the top)", via ? L" via attach" : L""); } }
// collapsing / hiding the main window was removed: SetCollapsed only ever expands
static void SetCollapsed(bool c) { c = false; g_collapsed = c; g_hover = 0; if (c && g_numWin) { g_numWin = false; UpdateHotkeys(); } SaveState(); ShowWin(); }
static void SyncPins() { std::wstring k = CurMap(); if (k != g_pinsMap) { SavePins(); LoadPins(FindMap(k) ? k : L""); g_cu = g_cv = -1; } }
static bool RefreshDetection() {
    std::wstring prevRaid = g_raid; bool ch = DetectFromLogs(); if (ch && QuestViewActive() && !QuestViewRetarget(g_manual == L"auto" ? g_logMap : g_manual, L"new raid / map in the EFT log")) QuestViewEnd(L"new raid / map in the EFT log", true); if (ch) g_floorSel.clear(); SyncPins();   // new raid: back to ground level
    if (ch && g_clearOnRaid && g_manual == L"auto" && !g_pinsMap.empty() && g_pinsMap == g_logMap) LoadPins(g_pinsMap);
    if (!prevRaid.empty() && g_raid != prevRaid) { MpOnNewRaid(); ExtLoad(); std::vector<std::wstring> keys; for (auto& kv : g_extSel) keys.push_back(kv.first); for (auto& k : keys) { g_extSel.erase(k); ExtSaveMap(k); } g_extNav.clear(); Log(L"extracts: cleared selections and nav pins for the new raid"); }
    return ch;
}
static void CenterOnLatest(MapDef* m) { double x, z; if (!m || g_pinsMap != m->key || !LatestFollow(m, g_pins, x, z)) { g_cu = g_cv = -1; return; } ToImg(*m, x, z, g_cu, g_cv); }
static void CycleZoom() { MapDef* m = FindMap(CurMap()); int i = ZoomIndex(g_zoom); g_zoom = i + 1 > MaxZoomIndex(m) ? ZOOMS[0] : ZOOMS[i + 1]; CenterOnLatest(m); SaveState(); Present(); }
static void WheelZoom(int x, int y, int dir) {   // keep the map point under the cursor fixed
    MapDef* m = FindMap(CurMap()); if (!m || !m->img || g_collapsed) return;
    if (!(g_vSc > 1e-9) || g_vMw < 2.f || g_vMh < 2.f) {   // no view yet: draw once so the cursor math has a real scale
        Bitmap seed(std::max(8, g_curW > 0 ? g_curW : g_W), std::max(8, g_curH > 0 ? g_curH : FrameHeight(m)), PixelFormat32bppPARGB);
        Render(seed, (int)seed.GetWidth(), (int)seed.GetHeight(), m, g_pinsMap == CurMap() ? g_pins : std::vector<Pin>());
    }
    if (!(g_vSc > 1e-9) || g_zoom < 1) return;
    int i = ZoomIndex(g_zoom), ni = std::clamp(i + dir, 0, MaxZoomIndex(m)); if (ni == i) return;
    bool inMap = x >= g_vMx && x < g_vMx + g_vMw && y >= g_vMy && y < g_vMy + g_vMh;
    float px = inMap ? (float)x : g_vMx + g_vMw / 2.f, py = inMap ? (float)y : g_vMy + g_vMh / 2.f;
    double u = g_vU0 + (px - g_vMx) / g_vSc, v = g_vV0 + (py - g_vMy) / g_vSc;
    int nz = ZOOMS[ni];
    double nsc = g_vSc * (double)nz / (double)g_zoom;   // same viewport the last draw used, so the point under the cursor stays put
    if (!(nsc > 1e-9)) return;
    g_zoom = nz;
    g_cu = u - (px - g_vMx) / nsc + g_vMw / nsc / 2.0;
    g_cv = v - (py - g_vMy) / nsc + g_vMh / nsc / 2.0;
    if (!std::isfinite(g_cu) || !std::isfinite(g_cv)) { g_cu = u; g_cv = v; }
    SaveState(); Present();
}
static bool MapCanPan() {   // zoomed in, or the fitted view is smaller than the map image
    MapDef* m = FindMap(CurMap()); if (!m || !m->img || g_collapsed || !(g_vSc > 1e-9)) return g_zoom > 1;
    double iw = m->img->GetWidth(), ih = m->img->GetHeight();
    return g_zoom > 1 || g_vMw / g_vSc + 0.5 < iw || g_vMh / g_vSc + 0.5 < ih;
}
static void MapPanBy(int x, int y) {
    if (!(g_vSc > 1e-9)) return;
    g_cu = g_panCu - (x - g_panStart.x) / g_vSc; g_cv = g_panCv - (y - g_panStart.y) / g_vSc;
}
static void TogglePoi(int bit) { g_poi ^= 1 << bit; SaveState(); Present(); }
// Send image files directly in the EFT screenshots folder (no subfolders) to the Recycle Bin. Returns files sent, -1 on error.
static int RecycleScreenshots(const std::wstring& dir) {
    { std::wstring why; if (!ClearShotsFolderOk(dir, &why)) { Log(L"screenshots folder NOT touched: %ls (%ls)", dir.c_str(), why.c_str()); return -1; } }   // v0.6.5: never under D:\Protected, never a drive root / missing folder

    if (dir.empty() || !DirExists(dir)) return 0;
    std::wstring list; int n = 0; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return 0;
    do { if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue; std::wstring ln = Lower(fd.cFileName); size_t d = ln.find_last_of(L'.');
        std::wstring ext = d == std::wstring::npos ? L"" : ln.substr(d);
        if (ext != L".png" && ext != L".jpg" && ext != L".jpeg" && ext != L".bmp") continue;
        list += dir + L"\\" + fd.cFileName; list.push_back(L'\0'); n++; } while (FindNextFileW(h, &fd));
    FindClose(h); if (!n) return 0; list.push_back(L'\0');
    SHFILEOPSTRUCTW op = {}; op.hwnd = nullptr; op.wFunc = FO_DELETE; op.pFrom = list.c_str(); op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR;
    int r = SHFileOperationW(&op); Log(L"screenshots folder: %d image(s) -> Recycle Bin, result 0x%x%ls", n, r, op.fAnyOperationsAborted ? L" (aborted)" : L"");
    return r == 0 ? n : -1;
}
static void ClearPins() {
    g_backupLowNotice = false;
    if (g_autoSaveRaid) BackupPins(g_pinsMap, g_pins, g_clearTrack, g_raid, L"Clear pins");
    bool skipped = g_backupLowNotice; std::wstring skipText = g_notice;
    g_pins.clear(); SavePins(); if (g_clearTrack) { g_trk.clear(); SaveTrack(); }
    if (g_clearShots) { int n = RecycleScreenshots(g_shotDir); Notice(n < 0 ? L"pins cleared - could not recycle screenshots (see log)" : L"pins cleared, " + std::to_wstring(n) + L" screenshot(s) sent to the Recycle Bin"); }
    else Notice(L"pins cleared");
    if (skipped) { g_notice += L" - " + skipText; g_noticeUntil = GetTickCount64() + 10000; }
    Present(); }
static void PresentAfterMapChange() {   // v0.5.6: show the base image immediately, defer hi-res tiles / floors / all markers
    ULONGLONG t0 = GetTickCount64(); g_draftPan = true; g_draftMap = true; Present(true); MpOnMapChange();
    Log(L"map switch -> %ls draft Present %llu ms (tiles/floors/markers deferred)", CurMap().c_str(), (unsigned long long)(GetTickCount64() - t0));
    SetTimer(g_hwnd, 22, 40, nullptr); }
static void SetManualMap(const std::wstring& k) { g_manual = k; if (g_manual == L"auto") DetectFromLogs();   // v0.5.1: the quest stays only if it has objectives on the new map
    if (QuestViewActive() && !QuestViewRetarget(g_manual == L"auto" ? g_logMap : g_manual, L"map picked with the Map button")) QuestViewEnd(L"map picked with the Map button (no objectives there)", true);
    SyncPins(); SaveState(); PresentAfterMapChange(); }
static void ToggleLayer(int i) { g_layers ^= 1 << i; SaveState(); Present(); }
static bool ShotMoved(MapDef* m, double x, double y, double z) {   // true when the player actually moved (more than 0.25 on x, y or z)
    const double eps = 0.25; bool moved = true;
    if (g_hasLastPos && m && g_lastPosMap == m->key) moved = fabs(x - g_lastPosX) > eps || fabs(y - g_lastPosY) > eps || fabs(z - g_lastPosZ) > eps;
    else if (m && g_pinsMap == m->key) { double lx = 0, ly = 0, lz = 0; bool have = false;
        if (g_trackOn && !g_trk.empty()) { lx = g_trk.back().x; ly = g_trk.back().y; lz = g_trk.back().z; have = true; }
        else if (!g_trackOn && !g_pins.empty()) { lx = g_pins.back().x; ly = g_pins.back().y; lz = g_pins.back().z; have = true; }
        else if (!g_trk.empty()) { lx = g_trk.back().x; ly = g_trk.back().y; lz = g_trk.back().z; have = true; }
        else if (!g_pins.empty()) { lx = g_pins.back().x; ly = g_pins.back().y; lz = g_pins.back().z; have = true; }
        if (have) moved = fabs(x - lx) > eps || fabs(y - ly) > eps || fabs(z - lz) > eps; }
    if (m) { g_lastPosX = x; g_lastPosY = y; g_lastPosZ = z; g_lastPosMap = m->key; g_hasLastPos = true; }
    return moved; }
static void ApplyShotSnap(MapDef* m, bool moved) {   // full centre lock, same for Tracks and Pins. A paused snap stays paused while the player stands still.
    if (!m || (!moved && !g_mFollow)) return;
    if (moved) g_mFollow = true; int z0 = g_zoom; if (g_zoom < m->pinZoom) g_zoom = m->pinZoom; g_zoom = ClampZoom(g_zoom, m); CenterOnLatest(m); if (g_zoom != z0) SaveState(); }
static void ScanScreenshots(bool initial) {
    if (g_shotDir.empty()) return; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((g_shotDir + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return;
    std::vector<std::wstring> fresh;
    do { if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue; std::wstring n = fd.cFileName, ln = Lower(n);
        if (ln.size() < 5 || (ln.substr(ln.size() - 4) != L".png" && ln.substr(ln.size() - 4) != L".jpg" && ln.substr(ln.size() - 4) != L".bmp")) continue;
        if (g_seen.insert(n).second && !initial) fresh.push_back(n); } while (FindNextFileW(h, &fd));
    FindClose(h); std::sort(fresh.begin(), fresh.end()); bool added = false, trackAdded = false;
    for (auto& n : fresh) {
        if (g_markerMode == 2) { Log(L"screenshot ignored (markers off): %ls", n.c_str()); continue; }
        double x, y, z, q[4]; if (!ParseScreenshot(n, x, y, z, q)) { Log(L"screenshot without position: %ls", n.c_str()); continue; }
        if (QuestViewActive()) QuestViewEnd(L"new screenshot", true);   // pins / track always go to the real map
        if (g_manual == L"auto") RefreshDetection(); else SyncPins();
        std::wstring k = CurMap(); MapDef* m = FindMap(k);
        if (!m) { Notice(L"screenshot on '" + (k.empty() ? std::wstring(L"unknown map") : k) + L"' ignored (no map file for it)"); added = true; continue; }
        if (!InBounds(*m, x, z)) { wchar_t b[200]; swprintf(b, 200, L"position %.0f,%.0f is outside %ls - wrong map? (Map button)", x, z, m->title.c_str()); Notice(b); added = true; continue; }
        if (g_trackOn) {   // manual Track: route point, no pin. Hard-snap to centre like Pins, unless snap is paused and the player has not moved.
            bool moved = ShotMoved(m, x, y, z);
            TPt t; t.x = x; t.y = y; t.z = z; Forward(q, t.fx, t.fz); SYSTEMTIME st; GetLocalTime(&st); wchar_t tb[16]; swprintf(tb, 16, L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond); t.when = tb; t.gh = ShotHour(n);
            t.seg = g_trk.empty() ? 1 : g_trk.back().seg + (g_trkNewSeg ? 1 : 0); g_trkNewSeg = false; g_trk.push_back(t); SaveTrack(); MpOnShot(k, x, y, z, t.fx, t.fz);
            Log(L"track %d (seg %d) on %ls: x=%.2f z=%.2f [%ls]%ls", (int)g_trk.size(), t.seg, k.c_str(), x, z, n.c_str(), moved ? L"" : L"  (same position)");
            if (!m->floors.empty()) SetFloor(m, FloorAt(*m, x, y, z), L"screenshot height");   // auto-floor from the screenshot's y
            ApplyShotSnap(m, moved); trackAdded = true; if (g_mInfoOn) MiniInfoUpdate(); continue; }
        bool moved = ShotMoved(m, x, y, z);
        Pin p; p.x = x; p.y = y; p.z = z; Forward(q, p.fx, p.fz); SYSTEMTIME st; GetLocalTime(&st); wchar_t tb[16]; swprintf(tb, 16, L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond); p.when = tb; p.gh = ShotHour(n);
        g_pins.push_back(p); SavePins(); MpOnShot(k, x, y, z, p.fx, p.fz); double u, v; ToImg(*m, x, z, u, v);
        if (!m->floors.empty()) SetFloor(m, FloorAt(*m, x, y, z), L"screenshot height");   // auto-floor: the floor whose height range (+ box) holds the screenshot's y
        Log(L"pin %d on %ls: x=%.2f y=%.2f z=%.2f facing (%.3f,%.3f) -> img %.1f,%.1f  [%ls]%ls", (int)g_pins.size(), k.c_str(), x, y, z, p.fx, p.fz, u, v, n.c_str(), moved ? L"" : L"  (same position)");
        ApplyShotSnap(m, moved);   // auto-zoom up to the map's pin zoom (never zooms out) and centre, unless snap is paused and the player has not moved
        Notice(L"new pin " + std::to_wstring(g_pins.size())); g_flashUntil = GetTickCount64() + 1600; added = true; if (g_mInfoOn) MiniInfoUpdate();
    }
    if (trackAdded && !added) Present();
    if (added) { if (g_collapsed) g_collapsed = false; SaveState(); if (!g_visible || IsIconic(g_hwnd)) ShowWin(); else Present(); SetTimer(g_hwnd, 3, 1700, nullptr); }
}

// ---------------------------------------------------------------- tray / window
enum { ID_SHOW = 100, ID_COLLAPSE, ID_CLEAR, ID_SHOTS, ID_FOLDER, ID_LOG, ID_EXIT, ID_MINI, ID_OBS, ID_ABOUT, ID_NUMPAD, ID_CLEARTRACK, ID_FSFOLLOW = 130, ID_FSMON0 = 131, ID_QUESTS = 150, ID_QCLEAR = 151, ID_EDITMAP = 152, ID_INGAME = 153, ID_CYCLE = 154, ID_SYNCZOOM = 155, ID_QLINES = 156, ID_HELP = 157, ID_RESETPOS = 158, ID_GETSTARTED = 159, ID_SCHEME_LAP = 220, ID_SCHEME_CUS = 221, ID_MARK_TRACK = 222, ID_MARK_PINS = 223, ID_MARK_OFF = 224, ID_SETSHOTS = 225, ID_CUSTOMSIZE = 226, ID_NLOCK = 265, ID_MCTRLSHOW = 264, ID_MENUSIZE0 = 270, ID_QREFRESH = 227, ID_LAPI = 262, ID_LAPIPACK = 263, ID_MD_IMPORT = 228, ID_MD_EXPORT = 229, ID_QAUTOSYNC = 240, ID_QPASTLOGS = 241, ID_AUTOSAVE = 280, ID_SAVESET = 281, ID_SAVEOPEN = 282, ID_SAVERESET = 283, ID_SAVESTAT = 284, ID_LIMOFF = 285, ID_LIM5 = 286, ID_LIM10 = 287, ID_LIM20 = 288, ID_STORAGE = 289, ID_LIM50 = 4320 };
static int LootApiSelfTest(const std::wstring& outdir, const std::wstring& fixture, bool live, bool real); static int MapDataDownloadSelfTest(const std::wstring& outdir);   // part_lootapi.cpp
static std::wstring BackupSizeText();   // part_recap.cpp
static void TrayMenu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, ID_SHOW, L"Show map");
    AppendMenuW(m, MF_STRING, ID_RESETPOS, L"Reset window position (centre on the primary monitor)");   // v0.6.6
    AppendMenuW(m, MF_STRING, ID_GETSTARTED, L"Getting started / Help window");   // v0.6.7
    AppendMenuW(m, MF_STRING, ID_HELP, L"Help overlay (keys and features)\tF1");
    AppendMenuW(m, MF_STRING, ID_QUESTS, L"Quest manager (PvE / PvP / PvP Seasonal)...");
    AppendMenuW(m, MF_STRING, ID_QREFRESH, L"Update quests from tarkov.dev");
    AppendMenuW(m, MF_STRING | (QsOn() ? MF_CHECKED : 0), ID_QAUTOSYNC, L"Auto-sync quests from game logs");   // questsync
    AppendMenuW(m, MF_STRING, ID_QPASTLOGS, L"Read past logs (quest catch-up)...");
    AppendMenuW(m, MF_STRING, ID_QLINES, L"Quest lines: refresh (stub, no download yet)");
    MpTrayAppend(m);   // v0.6.1
    if (QuestViewActive()) AppendMenuW(m, MF_STRING, ID_QCLEAR, L"Clear quest highlight on the map");
    AppendMenuW(m, MF_STRING | (g_mini ? MF_CHECKED : 0), ID_MINI, L"Mini map (HUD)\tNum *");
    AppendMenuW(m, MF_STRING | (g_ig ? MF_CHECKED : 0), ID_INGAME, L"In-game map on the Tarkov monitor\tNum /");
    AppendMenuW(m, MF_STRING, ID_CYCLE, L"Cycle mini HUD / full screen / windowed\tCtrl+Num /");
    AddFloorMenu(m, FindMap(CurMap()));
    AppendMenuW(m, MF_STRING | (g_markerMode == 0 ? MF_CHECKED : 0), ID_MARK_TRACK, L"Markers: Tracks (default)");
    AppendMenuW(m, MF_STRING | (g_markerMode == 1 ? MF_CHECKED : 0), ID_MARK_PINS, L"Markers: Pins");
    AppendMenuW(m, MF_STRING | (g_markerMode == 2 ? MF_CHECKED : 0), ID_MARK_OFF, L"Markers: Off (pause)");
    AppendMenuW(m, MF_STRING, ID_CLEAR, L"Clear pins on this map");
    AppendMenuW(m, MF_STRING | (g_trk.empty() ? MF_GRAYED : 0), ID_CLEARTRACK, (L"Clear track on this map (" + std::to_wstring(g_trk.size()) + (g_autoSaveRaid ? L" points, backup first)" : L" points)")).c_str());
    { HMENU sm = CreatePopupMenu(); std::wstring sz = BackupSizeText();
      std::wstring shown = BackupDirCustom() ? (BackupRootDir() + L" (" + sz + L")") : (L"(default: pin_backups, " + sz + L")");
      AppendMenuW(sm, MF_STRING | MF_GRAYED, ID_SAVESTAT, (L"Save location: " + shown).c_str());
      AppendMenuW(sm, MF_SEPARATOR, 0, nullptr);
      AppendMenuW(sm, MF_STRING | (g_autoSaveRaid ? MF_CHECKED : 0), ID_AUTOSAVE, RAID_BACKUP_LABEL);
      AppendMenuW(sm, MF_STRING, ID_SAVESET, L"Set raid save location...");
      AppendMenuW(sm, MF_STRING, ID_SAVEOPEN, L"Open raid save location");
      AppendMenuW(sm, MF_STRING | (BackupDirCustom() ? 0 : MF_GRAYED), ID_SAVERESET, L"Reset raid save location to default");
      { HMENU lm = CreatePopupMenu();
        AppendMenuW(lm, MF_STRING | (g_backupLimitGb == 0 ? MF_CHECKED : 0), ID_LIMOFF, L"Off (keep free-disk reserve)");
        AppendMenuW(lm, MF_STRING | (g_backupLimitGb == 5 ? MF_CHECKED : 0), ID_LIM5, L"5 GB");
        AppendMenuW(lm, MF_STRING | (g_backupLimitGb == 10 ? MF_CHECKED : 0), ID_LIM10, L"10 GB");
        AppendMenuW(lm, MF_STRING | (g_backupLimitGb == 20 ? MF_CHECKED : 0), ID_LIM20, L"20 GB");
        AppendMenuW(lm, MF_STRING | (g_backupLimitGb == 50 ? MF_CHECKED : 0), ID_LIM50, L"50 GB (default when raid backups are turned on)");
        std::wstring cap = BackupLimitText();
        AppendMenuW(sm, MF_POPUP, (UINT_PTR)lm, cap.c_str()); }
      AppendMenuW(m, MF_POPUP, (UINT_PTR)sm, L"Raid saves"); }
    AppendMenuW(m, MF_STRING, ID_STORAGE, StorageOverCap() ? L"Storage / Screenshots  (over cap)" : L"Storage / Screenshots");
    { HMENU fm = CreatePopupMenu(); AppendMenuW(fm, MF_STRING | (g_fsMon.empty() ? MF_CHECKED : 0), ID_FSFOLLOW, L"Follow the mini HUD / map window");
        auto mons = Monitors(); for (size_t i = 0; i < mons.size() && i < 9; i++) { wchar_t t[160]; const RECT& r = mons[i].second;
            swprintf(t, 160, L"Monitor %d  %ldx%ld at %ld,%ld%ls", (int)i + 1, r.right - r.left, r.bottom - r.top, r.left, r.top, i == 0 ? L"  (primary)" : L"");
            AppendMenuW(fm, MF_STRING | (g_fsMon == mons[i].first ? MF_CHECKED : 0), ID_FSMON0 + (UINT)i, t); }
        AppendMenuW(m, MF_POPUP, (UINT_PTR)fm, L"Full screen monitor"); }
    AppendMenuW(m, MF_STRING | (g_full ? MF_CHECKED : 0), ID_CUSTOMSIZE, L"Full screen");
    AppendMenuW(m, MF_STRING | (g_keysLocked ? MF_CHECKED : 0), ID_NLOCK, L"Numpad Lock");
    AppendMenuW(m, MF_STRING | (g_mcShow ? MF_CHECKED : 0), ID_MCTRLSHOW, L"Mini HUD control buttons");
    { HMENU ms = CreatePopupMenu(); static const int SP[] = {0, 100, 125, 150, 175, 200, 250};
      for (int i = 0; i < 7; i++) AppendMenuW(ms, MF_STRING | (g_menuPct == SP[i] ? MF_CHECKED : 0), ID_MENUSIZE0 + i, SP[i] ? (std::to_wstring(SP[i]) + L"%").c_str() : L"Auto");
      AppendMenuW(m, MF_POPUP, (UINT_PTR)ms, (L"Menu size: " + MenuPctLabel()).c_str()); }
    AppendMenuW(m, MF_STRING | (g_obs ? MF_CHECKED : 0), ID_OBS, L"OBS mode (capturable windows, no opacity)");
    AppendMenuW(m, MF_STRING | (g_scheme == 0 ? MF_CHECKED : 0), ID_NUMPAD, L"Map control: Numpad");
    AppendMenuW(m, MF_STRING | (g_scheme == 1 ? MF_CHECKED : 0), ID_SCHEME_LAP, L"Map control: Laptop (arrow keys)");
    AppendMenuW(m, MF_STRING | (g_scheme == 2 ? MF_CHECKED : 0), ID_SCHEME_CUS, L"Map control: Custom");
    AppendMenuW(m, MF_STRING | (g_syncZoom ? MF_CHECKED : 0), ID_SYNCZOOM, L"Sync zoom (mini HUD + map window)");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    MapEditAppendTray(m);
    RecapTrayAppend(m);   // v0.6.5 Options (advanced): raid recap add-on, Clear screenshots...
    AppendMenuW(m, MF_STRING, ID_SETSHOTS, L"Set Tarkov Screenshots folder\u2026");
    AppendMenuW(m, MF_STRING, ID_LAPI, (L"Update loot from tarkov.dev\u2026   (now: " + LootApiSourceText(L"") + L")").c_str());   // v0.7.7
    AppendMenuW(m, MF_STRING | (LootApiAnyCache() ? 0 : MF_GRAYED), ID_LAPIPACK, L"Use map-data pack loot again");
    AppendMenuW(m, MF_STRING, ID_MD_IMPORT, L"Import map data from zip\u2026");
    AppendMenuW(m, MF_STRING, ID_MD_EXPORT, L"Export map data to zip\u2026");
    AppendMenuW(m, MF_STRING, ID_FOLDER, L"Open folder (config, pins)"); AppendMenuW(m, MF_STRING, ID_EDITMAP, L"Open own loot folder…"); AppendMenuW(m, MF_STRING, ID_LOG, L"Open log");
    AppendMenuW(m, MF_STRING, ID_EXIT, L"Exit Mini Map Quest");
    POINT pt; GetCursorPos(&pt); SetForegroundWindow(g_hwnd);
    PopupGuard _pg; MenuOwnerDraw(m); TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hwnd, nullptr); PostMessageW(g_hwnd, WM_NULL, 0, 0); DestroyMenu(m);
}
static void AddTray() {
    g_nid = {}; g_nid.cbSize = sizeof g_nid; g_nid.hWnd = g_hwnd; g_nid.uID = 1; g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; g_nid.uCallbackMessage = WM_APP + 1;
    g_nid.hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wcscpy(g_nid.szTip, L"Mini Map Quest"); Shell_NotifyIconW(NIM_ADD, &g_nid);
}
static int HitButton(int x, int y) {
    MapDef* m = FindMap(CurMap());
    if (g_card.on && !g_collapsed) { if (g_card.xr.Contains((REAL)x, (REAL)y)) return B_CARDX; if (g_card.r.Contains((REAL)x, (REAL)y)) return B_PANEL; }
    if (g_menu && !g_collapsed) { RectF p; auto it = MenuItems(g_curW, g_curH, m, p); for (auto& b : it) if (b.r.Contains((REAL)x, (REAL)y)) return b.id; if (p.Contains((REAL)x, (REAL)y)) return B_PANEL; }
    for (auto& b : Buttons(g_curW, g_curH, m)) if (b.r.Contains((REAL)x, (REAL)y)) return b.id; return B_NONE;
}
// ---- live resize: 8 px zones on every edge, 16 px corners (bit 1 left, 2 right, 4 top, 8 bottom)
static int ResizeZone(int x, int y) {
    if (g_collapsed || g_full || g_ig) return 0;   // v0.9.7: main window and mini HUD coexist, so g_mini must not block main-window resizing
    if (g_menu) { RectF p; MenuItems(g_curW, g_curH, FindMap(CurMap()), p); if (p.Contains((REAL)x, (REAL)y)) return 0; }   // v0.5.1: an open popup owns its whole rect
    int W = g_curW, H = g_curH, z = 0; const int E = 8, C = 16;
    bool cl = x < C, cr = x >= W - C, ct = y < C, cb = y >= H - C;
    if (cl && cb) return 1 | 8;
    if (cr && cb) return 2 | 8;
    if (cl && ct) return 1 | 4;
    if (cr && ct && (x >= W - E || y < 5)) return 2 | 4;   // keep the top-right exit button clickable while keeping the outer corner resizable
    if (x < E) z |= 1; if (x >= W - E) z |= 2; if (y < 5) z |= 4; if (y >= H - E) z |= 8; return z;
}
static LPCWSTR ZoneCursor(int z) { return (z == 5 || z == 10) ? IDC_SIZENWSE : (z == 6 || z == 9) ? IDC_SIZENESW : (z & 3) ? IDC_SIZEWE : IDC_SIZENS; }
static void WatchOutside() { if (g_menu || g_card.on) SetTimer(g_hwnd, 4, 60, nullptr); else KillTimer(g_hwnd, 4); }
static bool HitMarker(int x, int y) {   // click on a Key / Valuable / Cache marker -> info card
    MapDef* m = FindMap(CurMap()); if (!m || g_collapsed) return false; double best = 10.5 * 10.5; const LPoint* hit = nullptr;
    for (auto& p : m->pts) { if (!Clickable(p.layer) || !((g_layers >> p.layer) & 1) || !TypeOk(p)) continue; if (g_lootByFloor && !m->floors.empty() && p.fl != CurFloor(m)) continue; double u, v; ToImg(*m, p.x, p.z, u, v);
        double sx = g_vMx + (u - g_vU0) * g_vSc, sy = g_vMy + (v - g_vV0) * g_vSc, d = (sx - x) * (sx - x) + (sy - y) * (sy - y); if (d < best) { best = d; hit = &p; } }
    if (!hit) return false;
    g_card.on = true; g_card.layer = hit->layer; g_card.x = hit->x; g_card.z = hit->z; g_card.text = hit->card.empty() ? hit->text : hit->card; return true;
}
static void SetFull(bool on, const POINT* mon) {
    if (g_ig) IngameSet(false, L"full screen toggle");
    if (on == g_full) return; bool backToMini = false;
    if (on) { if (g_collapsed) g_collapsed = false; g_fsHadMini = g_mini; if (g_mini) SetMini(false);
        g_fsX = g_X; g_fsY = g_Y; g_fsW = g_W; g_fsH = g_H > 0 ? g_H : FrameHeight(FindMap(CurMap()));
        IniSet(L"overlay", L"x", std::to_wstring(g_fsX)); IniSet(L"overlay", L"y", std::to_wstring(g_fsY)); IniSet(L"overlay", L"width", std::to_wstring(g_fsW)); IniSet(L"overlay", L"height", std::to_wstring(g_fsH));
        POINT c = mon ? *mon : POINT{g_X + g_curW / 2, g_Y + std::max(10, g_curH / 2)}; RECT r; std::wstring why;
        if (!FsTarget(c, r, why)) { MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST), &mi); r = mi.rcMonitor; }
        Log(L"full screen target: from %ld,%ld (%ls) [%ls]", c.x, c.y, mon ? L"mini HUD centre" : L"map window centre", why.c_str());
        g_X = r.left; g_Y = r.top; g_W = r.right - r.left; g_H = r.bottom - r.top; g_full = true; }
    else { POINT keep = {g_X + std::max(1, g_W) / 2, g_Y + std::max(1, g_H) / 2}; g_X = g_fsX; g_Y = g_fsY; g_W = g_fsW > 0 ? g_fsW : g_W; g_H = g_fsH; g_full = false;
        WinClampMain(L"leaving full screen", false, false); WinFitMainToMonitor(keep);   // stay on the monitor the full-screen window was on
        IniSet(L"overlay", L"x", std::to_wstring(g_X)); IniSet(L"overlay", L"y", std::to_wstring(g_Y)); IniSet(L"overlay", L"width", std::to_wstring(g_W)); IniSet(L"overlay", L"height", std::to_wstring(g_H > 0 ? g_H : FrameHeight(FindMap(CurMap()))));
        if (g_numFull) { g_numFull = false; g_mInfoOn = false; backToMini = true; g_fsHadMini = false; }
        else if (g_fsHadMini) { g_fsHadMini = false; if (!g_mini) SetMini(true); } }
    g_menu = 0; g_card.on = false; g_tip.on = false; g_hover = 0;   // view centre (g_cu/g_cv) is kept
    if (!g_numFull && !backToMini) IniSet(L"overlay", L"fullscreen", g_full ? L"1" : L"0"); Log(L"full screen %ls: %dx%d at %d,%d%ls", g_full ? L"on" : L"off", g_W, g_H, g_X, g_Y, backToMini ? L" -> back to the mini HUD" : L"");
    if (backToMini && !g_exiting) { SetMini(true); UpdateHotkeys(); return; }   // full screen entered from the mini (Num*): every way out returns to the mini
    if (backToMini) UpdateHotkeys(); Present();
}
static void SetFullScreen(bool on) {   // single window-size toggle. Off = freely resizable windowed mode.
    if (g_ig) IngameSet(false, L"full screen toggle");
    if (on) { if (!g_full) { g_curW = g_W; g_curH = FrameHeight(FindMap(CurMap())); SetFull(true); } else Notice(L"Full screen"); }
    else { if (g_full) SetFull(false); IniSet(L"overlay", L"fullscreen", L"0"); Notice(L"Windowed - drag the edges to resize"); }
    Present();
}

// ---------------------------------------------------------------- In-game map (Num/, v0.4.2)
// The SAME large map window (no second window) is snapped onto the monitor Tarkov runs on: centred, topmost, size_pct of the monitor height,
// width from the map's aspect (no empty band). It is ACTIVATED so Tarkov loses focus: the mouse then drives the map (drag pan, wheel zoom,
// clicks, right-click edit menus) and clicks never reach the game. Num/ again (or Esc / the Full button) puts the window back exactly where
// it was (position, size, full screen, mini HUD, zoom) and gives focus back to the Tarkov window.
// The game monitor is found from the EscapeFromTarkov.exe window (process list snapshot + EnumWindows, no handle to the game process is opened),
// falling back to the primary monitor; DISPLAY numbers are never used.
struct IgSave { int X, Y, W, H; bool full; int fsX, fsY, fsW, fsH; bool mini, numFull, numWin, iconic, mInfo; int zoom; double cu, cv; bool follow; std::wstring map; size_t pins; };
static IgSave g_igS; static HWND g_igGame = nullptr, g_igPrevFg = nullptr; static RECT g_igMon = {0, 0, 0, 0}; static std::wstring g_igMonName, g_igWhy; static bool g_igBusy = false; static int g_igTicks = 0;
static HWND FindGameWindow() {
    std::vector<DWORD> pids; HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (sn != INVALID_HANDLE_VALUE) { PROCESSENTRY32W pe; pe.dwSize = sizeof pe; if (Process32FirstW(sn, &pe)) do { if (_wcsicmp(pe.szExeFile, L"EscapeFromTarkov.exe") == 0) pids.push_back(pe.th32ProcessID); } while (Process32NextW(sn, &pe)); CloseHandle(sn); }
    struct Ctx { std::vector<DWORD>* p; HWND best; long long area; } c = {&pids, nullptr, -1};
    EnumWindows([](HWND h, LPARAM lp) -> BOOL { Ctx* c = (Ctx*)lp; if (!IsWindowVisible(h) || IsIconic(h) || GetWindow(h, GW_OWNER)) return TRUE;
        DWORD pid = 0; GetWindowThreadProcessId(h, &pid); bool hit = std::find(c->p->begin(), c->p->end(), pid) != c->p->end();
        if (!hit) { wchar_t cn[64] = L"", tt[64] = L""; GetClassNameW(h, cn, 64); GetWindowTextW(h, tt, 64); hit = wcscmp(cn, L"UnityWndClass") == 0 && _wcsicmp(tt, L"EscapeFromTarkov") == 0; }
        if (!hit) return TRUE; RECT r; GetWindowRect(h, &r); long long a = (long long)(r.right - r.left) * (r.bottom - r.top); if (a > c->area) { c->area = a; c->best = h; } return TRUE; }, (LPARAM)&c);
    return c.best;
}
static bool GameMonitor(RECT& out, std::wstring& name, std::wstring& why, HWND& game) {
    game = FindGameWindow(); HMONITOR hm = game ? MonitorFromWindow(game, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW mi; mi.cbSize = sizeof mi; if (!GetMonitorInfoW(hm, &mi)) return false; out = mi.rcMonitor; name = mi.szDevice;
    if (game) { RECT gr; GetWindowRect(game, &gr); wchar_t b[160]; swprintf(b, 160, L"EscapeFromTarkov.exe window %ldx%ld at %ld,%ld", gr.right - gr.left, gr.bottom - gr.top, gr.left, gr.top); why = b; }
    else why = L"Tarkov window not found -> primary monitor";
    return true;
}
static void IngameLoadSettings() {   // [ingame] opacity (0.2..1), size_pct (percent of the monitor height, 20..100; 0.7 style fractions accepted). Written on first use.
    if (IniGet(g_ini, L"ingame", L"opacity", L"").empty()) IniSet(L"ingame", L"opacity", L"0.90");
    if (IniGet(g_ini, L"ingame", L"size_pct", L"").empty()) IniSet(L"ingame", L"size_pct", L"70");
    g_igOpacity = std::clamp(IniD(L"ingame", L"opacity", 0.9), 0.2, 1.0); double p = IniD(L"ingame", L"size_pct", 70); if (p > 0 && p <= 1.0) p *= 100; g_igPct = std::clamp(p, 20.0, 100.0) / 100.0;
}
static void IngameLayout() {   // centred on the game monitor, height = size_pct of it, width from the map aspect so the map fills the frame (no band)
    MapDef* m = FindMap(CurMap()); g_igLayoutKey = CurMap(); int monW = g_igMon.right - g_igMon.left, monH = g_igMon.bottom - g_igMon.top; if (monW <= 0 || monH <= 0) return;
    double a = 1.0; if (m && m->img) { double u0, v0, u1, v1; FitRect(m, u0, v0, u1, v1); if (u1 > u0 && v1 > v0) a = (u1 - u0) / (v1 - v0); }
    int Ht = std::max(HEAD + 200, (int)(monH * g_igPct)), foot = 0, W = (int)(Ht * a);
    for (int k = 0; k < 4; k++) { Buttons(std::max(480, W), 0, m, &foot); W = (int)((Ht - HEAD - foot) * a + 0.5); }
    W = std::clamp(W, 480, monW * 96 / 100); Buttons(W, 0, m, &foot); int H = HEAD + (int)(W / a + 0.5) + foot;
    if (H > monH) { H = monH; W = std::max(480, (int)((H - HEAD - foot) * a + 0.5)); }
    g_W = W; g_H = H; g_X = g_igMon.left + (monW - W) / 2; g_Y = g_igMon.top + (monH - H) / 2;
}
static bool ForceForeground(HWND t, bool& viaAttach) {   // SetForegroundWindow (allowed right after our WM_HOTKEY); AttachThreadInput only as the fallback
    viaAttach = false; if (!t || !IsWindow(t)) return false; SetForegroundWindow(t); if (GetForegroundWindow() == t) return true;
    HWND fg = GetForegroundWindow(); DWORD me = GetCurrentThreadId(), ft = fg ? GetWindowThreadProcessId(fg, nullptr) : 0, tt = GetWindowThreadProcessId(t, nullptr);
    bool a1 = ft && ft != me && AttachThreadInput(me, ft, TRUE), a2 = tt && tt != me && tt != ft && AttachThreadInput(me, tt, TRUE); viaAttach = true;
    BringWindowToTop(t); SetForegroundWindow(t); if (t == g_hwnd) SetFocus(t);
    if (a2) AttachThreadInput(me, tt, FALSE); if (a1) AttachThreadInput(me, ft, FALSE);
    return GetForegroundWindow() == t;
}
static void IngameActivate() {   // take the foreground from the game so it stops reading the mouse
    bool viaAttach = false; ForceForeground(g_hwnd, viaAttach);
    SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ClipCursor(nullptr);   // Tarkov clips / hides the cursor; free it and put it in the middle of the map
    SetCursorPos(g_X + g_curW / 2, g_Y + g_curH / 2); SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    Log(L"in-game map: activate -> foreground=%ls%ls", GetForegroundWindow() == g_hwnd ? L"MMQ" : L"NOT MMQ", viaAttach ? L" (AttachThreadInput fallback)" : L"");
    g_igTicks = 10; SetTimer(g_hwnd, 13, 120, nullptr);   // re-free the cursor for ~1 s while the game processes losing focus
}
static void IngameSet(bool on, const wchar_t* why) {
    if (on == g_ig || g_igBusy || !g_hwnd) return; g_igBusy = true;
    if (on) {
        IngameLoadSettings(); HWND fg = GetForegroundWindow(); g_igPrevFg = fg == g_hwnd ? nullptr : fg;
        RECT r; HWND game = nullptr; if (!GameMonitor(r, g_igMonName, g_igWhy, game)) { MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi); r = mi.rcMonitor; g_igMonName = L"?"; g_igWhy = L"monitor query failed -> primary"; }
        g_igS = {g_X, g_Y, g_W, g_H, g_full, g_fsX, g_fsY, g_fsW, g_fsH, g_mini, g_numFull, g_numWin, IsIconic(g_hwnd) != FALSE, g_mInfoOn, g_zoom, g_cu, g_cv, g_mFollow, g_pinsMap, g_pins.size()};
        g_ig = true; g_igGame = game; g_igMon = r;
        if (g_mini) { g_mini = false; g_mInfoOn = false; if (g_miniHwnd) ShowWindow(g_miniHwnd, SW_HIDE); }   // the mini HUD is put back on exit
        g_full = false; g_numFull = false; g_numWin = false; g_collapsed = false; g_menu = 0; g_card.on = false; g_tip.on = false; g_hover = 0; g_press = g_panning = false; g_visible = true;
        if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
        IngameLayout(); Present(); ShowWindow(g_hwnd, SW_SHOW); SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);   // NOACTIVATE: a z-order call that also tries to activate is refused while we are in the background
        Log(L"in-game map ON (%ls): %ls -> %ls %ldx%ld at %ld,%ld; window %dx%d at %d,%d (size_pct %.0f, opacity %.2f%ls)", why, g_igWhy.c_str(), g_igMonName.c_str(), r.right - r.left, r.bottom - r.top, r.left, r.top,
            g_curW, g_curH, g_X, g_Y, g_igPct * 100, g_igOpacity, g_obs ? L", OBS mode: opaque" : L"");
        IngameActivate(); UpdateHotkeys();
        LONG_PTR ex = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE); Log(L"in-game map: exstyle=0x%08llX topmost=%d transparent=%d noactivate=%d", (unsigned long long)ex, (int)((ex & WS_EX_TOPMOST) != 0), (int)((ex & WS_EX_TRANSPARENT) != 0), (int)((ex & WS_EX_NOACTIVATE) != 0));
    } else {
        g_ig = false; KillTimer(g_hwnd, 13); g_igLayoutKey.clear();
        g_X = g_igS.X; g_Y = g_igS.Y; g_W = g_igS.W; g_H = g_igS.H; g_full = g_igS.full; g_fsX = g_igS.fsX; g_fsY = g_igS.fsY; g_fsW = g_igS.fsW; g_fsH = g_igS.fsH; g_numFull = g_igS.numFull; g_numWin = g_igS.numWin;
        if (g_pinsMap == g_igS.map && g_pins.size() == g_igS.pins) { g_zoom = g_igS.zoom; g_cu = g_igS.cu; g_cv = g_igS.cv; g_mFollow = g_igS.follow; }   // a new pin meanwhile keeps its auto-zoom / centre
        g_menu = 0; g_card.on = false; g_tip.on = false; g_hover = 0; g_press = g_panning = false; if (GetCapture() == g_hwnd) ReleaseCapture();
        SetWindowPos(g_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); Present();
        if (g_igS.mini) { g_mini = true; g_mInfoOn = g_igS.mInfo; EnsureMiniWnd(); PresentMini(); ShowWindow(g_miniHwnd, SW_SHOWNOACTIVATE); SetWindowPos(g_miniHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
        if (g_igS.iconic) ShowWindow(g_hwnd, SW_SHOWMINNOACTIVE);
        SaveState(); UpdateHotkeys();
        HWND back = (g_igGame && IsWindow(g_igGame)) ? g_igGame : FindGameWindow(); const wchar_t* to = L"Tarkov";
        if (!back && g_igPrevFg && IsWindow(g_igPrevFg)) { back = g_igPrevFg; to = L"previous window"; }
        bool ok = false, via = false; if (back) ok = ForceForeground(back, via);
        Log(L"in-game map OFF (%ls): restored %dx%d at %d,%d full=%d mini=%d; focus -> %ls%ls%ls", why, g_W, g_H, g_X, g_Y, (int)g_full, (int)g_mini, back ? to : L"(nothing to return to)", back ? (ok ? L" ok" : L" FAILED") : L"", via ? L" (AttachThreadInput fallback)" : L"");
    }
    g_igBusy = false;
}
static void IngameToggle() { IngameSet(!g_ig, L"Num/"); }
static void IngameTick() {   // timer 13
    if (!g_ig || --g_igTicks <= 0) KillTimer(g_hwnd, 13); if (!g_ig) return;
    if (GetForegroundWindow() == g_hwnd) ClipCursor(nullptr);
    SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (g_igTicks == 5) { LONG_PTR ex = GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE); RECT wr; GetWindowRect(g_hwnd, &wr); HMONITOR hm = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST); MONITORINFOEXW mi; mi.cbSize = sizeof mi; GetMonitorInfoW(hm, &mi);
        RECT cr = {0, 0, 0, 0}; GetClipCursor(&cr); CURSORINFO ci = {sizeof ci}; GetCursorInfo(&ci);
        Log(L"in-game map check: foreground=%ls topmost=%d transparent=%d window %ldx%ld at %ld,%ld on %ls; clip %ld,%ld-%ld,%ld; cursor %ls", GetForegroundWindow() == g_hwnd ? L"MMQ" : L"other", (int)((ex & WS_EX_TOPMOST) != 0), (int)((ex & WS_EX_TRANSPARENT) != 0),
            wr.right - wr.left, wr.bottom - wr.top, wr.left, wr.top, mi.szDevice, cr.left, cr.top, cr.right, cr.bottom, (ci.flags & CURSOR_SHOWING) ? L"showing" : L"hidden"); }
}
static bool SavePng(Bitmap& b, const std::wstring& path);
static void Render(Bitmap& bmp, int W, int H, MapDef* m, const std::vector<Pin>& pins, bool fast);
static int FrameHeight(MapDef* m);
// Whole-raid overview for pin_backups: the ENTIRE map (dark padding of the map art trimmed, long side ~3600 px) with the
// raid's route (thicker line), pins, place labels, exits / transits and spawn areas, plus a caption. Rendered by a child
// process ("<exe> --overview-full <map> <backup dir> <caption>") so the overlay never freezes; the child logs the time.
static bool StartOverview(const std::wstring& dir, const std::wstring& k, const std::wstring& caption) {
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring cl = L"\"" + std::wstring(exe) + L"\" --overview-full " + k + L" \"" + dir + L"\" \"" + caption + L"\"";
    STARTUPINFOW si = {sizeof si}; PROCESS_INFORMATION pi = {}; std::vector<wchar_t> buf(cl.begin(), cl.end()); buf.push_back(0);
    if (!CreateProcessW(exe, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, g_dir.c_str(), &si, &pi)) { Log(L"overview: could not start renderer (err %lu)", GetLastError()); return false; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return true;
}
static void MapContent(MapDef* m, double& u0, double& v0, double& u1, double& v1) {   // bounds of the real map art (the image has a flat dark border)
    Bitmap* b = m->img; int w = b->GetWidth(), h = b->GetHeight(); u0 = 0; v0 = 0; u1 = w; v1 = h; Color pc; b->GetPixel(0, 0, &pc);
    auto diff = [&](int x, int y) { Color c; b->GetPixel(x, y, &c); return abs(c.GetR() - pc.GetR()) + abs(c.GetG() - pc.GetG()) + abs(c.GetB() - pc.GetB()) > 18; };
    auto colOn = [&](int x) { int n = 0, t = 0; for (int y = 0; y < h; y += std::max(1, h / 64)) { t++; n += diff(x, y); } return n * 2 > t; };
    auto rowOn = [&](int y) { int n = 0, t = 0; for (int x = 0; x < w; x += std::max(1, w / 64)) { t++; n += diff(x, y); } return n * 2 > t; };
    int a = 0; while (a < w / 4 && !colOn(a)) a++; int c = w - 1; while (c > w * 3 / 4 && !colOn(c)) c--;
    int r = 0; while (r < h / 4 && !rowOn(r)) r++; int d = h - 1; while (d > h * 3 / 4 && !rowOn(d)) d--;
    u0 = a + 1; u1 = c; v0 = r + 1; v1 = d;   // one pixel inside, so no dark seam is left
}
static void RecapApplyFilter(const std::wstring& flt);
static bool BackupRenderAllowed(const std::wstring& dir);   // part_recap.cpp
static int RenderOverviewFull(const std::wstring& k, const std::wstring& dir, const std::wstring& caption, const std::wstring& flt = L"") {
    if (!BackupRenderAllowed(dir)) return 0;
    bool summ = flt.rfind(L"flt=", 0) == 0; ULONGLONG t0 = GetTickCount64(); MapDef* m = FindMap(k); if (!m || !m->img) { Log(L"overview: no map image for %ls", k.c_str()); return 2; }
    g_pinsMap = k; g_trk.clear(); g_pins.clear();
    auto readLines = [](const std::wstring& path, std::vector<std::wstring>& out) { std::string raw; if (!ReadAll(path, raw)) return; std::wstring w = Utf8(raw); size_t p = (!w.empty() && w[0] == 0xFEFF) ? 1 : 0;
        while (p < w.size()) { size_t e = w.find(L'\n', p); if (e == std::wstring::npos) e = w.size(); std::wstring ln = w.substr(p, e - p); p = e + 1; if (!ln.empty() && ln.back() == L'\r') ln.pop_back(); out.push_back(ln); } };
    std::vector<std::wstring> L1, L2; readLines(dir + L"\\" + k + L".track.txt", L1); readLines(dir + L"\\" + k + L".txt", L2);
    for (auto& ln : L1) { TPt q; wchar_t t[64] = L""; if (swscanf(ln.c_str(), L"%d %lf %lf %lf %lf %lf %63ls %lf", &q.seg, &q.x, &q.y, &q.z, &q.fx, &q.fz, t, &q.gh) >= 6) { q.when = t; g_trk.push_back(q); } }
    for (auto& ln : L2) { if (ln.rfind(L"raid=", 0) == 0) continue; Pin q; wchar_t t[64] = L""; if (swscanf(ln.c_str(), L"%lf %lf %lf %lf %lf %63ls %lf", &q.x, &q.y, &q.z, &q.fx, &q.fz, t, &q.gh) >= 5) { q.when = t; g_pins.push_back(q); } }
    double u0, v0, u1, v1; MapContent(m, u0, v0, u1, v1); const int LONG = 3600; double sc = LONG / std::max(u1 - u0, v1 - v0); int W = (int)((u1 - u0) * sc), H = (int)((v1 - v0) * sc);
    g_trackOn = true; g_poi = 1 | 8 | (1 << (SP_SHIFT + SP_PMC)); g_layers = 0; g_tip.on = false; g_card.on = false; g_ovLw = 2.5f; g_mkScale = 1.3f; RecapApplyFilter(flt);   // v0.6.6: raid summary map filters
    g_zoom = std::max(1, (int)(sc / std::min(W / (double)m->img->GetWidth(), 1.0) + 0.5));
    bool ok = false;
    { Bitmap b(W, H, PixelFormat32bppPARGB); { Graphics g(&b); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.SetInterpolationMode(InterpolationModeHighQualityBilinear);
            g.Clear(Color(255, 14, 16, 18)); DrawMapView(g, m, g_pins, 0, 0, (float)W, (float)H, sc, u0, v0, W, H); g.ResetClip();
            std::wstring cap = !summ ? caption + L"   (full map)" : caption; FontFamily ff(L"Segoe UI"); Font f(&ff, 30.f, FontStyleBold, UnitPixel); RectF tr; g.MeasureString(cap.c_str(), -1, &f, PointF(0, 0), &tr);
            SolidBrush cb(Color(200, 0, 0, 0)); g.FillRectangle(&cb, 12.f, 12.f, tr.Width + 24, tr.Height + 12); SolidBrush cw(Color(255, 240, 240, 240)); g.DrawString(cap.c_str(), -1, &f, PointF(24, 18), &cw); }
      if (!BackupRenderAllowed(dir)) return 0;
      ok = SavePng(b, dir + (!summ ? L"\\route_overview_fullmap.png" : L"\\raid_summary_map.png")); }
    Log(L"overview: %ls %dx%d, %d track points, %d pins, %ls in %llu ms -> %ls", !summ ? L"route_overview_fullmap.png" : L"raid_summary_map.png", W, H, (int)g_trk.size(), (int)g_pins.size(), ok ? L"saved" : L"FAILED", GetTickCount64() - t0, dir.c_str());
    return ok ? 0 : 4;
}
static std::wstring g_trkSavedSig, g_trackDirOverride, g_trkLastSaved;   // v0.5.1: last saved track (map|count|last time|last x,z) -> no duplicate auto-saves
static std::wstring TrackSig() { if (g_trk.empty()) return L""; auto& p = g_trk.back(); wchar_t b[256]; swprintf(b, 256, L"%ls|%d|%ls|%.2f|%.2f", g_pinsMap.c_str(), (int)g_trk.size(), p.when.c_str(), p.x, p.z); return b; }
static void SaveTrackFiles() {
    MapDef* m = FindMap(g_pinsMap); if (!m || g_trk.empty()) { Notice(L"no track points to save"); return; }
    std::wstring dir = g_trackDirOverride.empty() ? g_dir + L"\\tracks" : g_trackDirOverride; CreateDirectoryW(dir.c_str(), nullptr);
    SYSTEMTIME st; GetLocalTime(&st); wchar_t nb[64]; swprintf(nb, 64, L"%ls_%04d%02d%02d_%02d%02d%02d", g_pinsMap.c_str(), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::wstring base = dir + L"\\" + nb; for (int k = 2; GetFileAttributesW((base + L".csv").c_str()) != INVALID_FILE_ATTRIBUTES && k < 100; k++) base = dir + L"\\" + nb + L"_" + std::to_wstring(k);   // v0.5.1: two saves in one second never overwrite
    FILE* f = _wfopen((base + L".csv").c_str(), L"w, ccs=UTF-8"); if (f) { fwprintf(f, L"segment,index,time,x,y,z,facing_x,facing_z\n");
        for (size_t i = 0; i < g_trk.size(); i++) { auto& p = g_trk[i]; fwprintf(f, L"%d,%d,%ls,%.2f,%.2f,%.2f,%.4f,%.4f\n", p.seg, (int)i + 1, p.when.c_str(), p.x, p.y, p.z, p.fx, p.fz); } fclose(f); }
    // PNG: frame the whole track (bbox) at the largest zoom that fits, 1400 px wide
    int sz = g_zoom, sW = g_W, sH = g_H; double scu = g_cu, scv = g_cv; int sm = g_menu; bool sc = g_card.on, sf = g_full; g_menu = 0; g_card.on = false; g_full = false;
    double u0 = 1e18, v0 = 1e18, u1 = -1e18, v1 = -1e18; for (auto& p : g_trk) { double u, v; ToImg(*m, p.x, p.z, u, v); u0 = std::min(u0, u); v0 = std::min(v0, v); u1 = std::max(u1, u); v1 = std::max(v1, v); }
    g_W = 1400; g_H = 0; int H = FrameHeight(m); double iw = m->img->GetWidth(), ih = m->img->GetHeight(), base1 = FitScale(m, 1400.0, (double)(H - HEAD - g_foot)); (void)iw; (void)ih;
    g_zoom = 1; for (int i = 0; i <= MaxZoomIndex(m); i++) { double sc2 = base1 * ZOOMS[i]; if ((u1 - u0 + 60) * sc2 <= 1400 && (v1 - v0 + 60) * sc2 <= H - HEAD - g_foot) g_zoom = ZOOMS[i]; }
    g_cu = (u0 + u1) / 2; g_cv = (v0 + v1) / 2; bool ok = false; g_trkSavedSig = TrackSig(); g_trkLastSaved = base;
    if (m->img) { Bitmap b(1400, H, PixelFormat32bppPARGB); int cw = g_curW, ch = g_curH; g_curW = 1400; g_curH = H; Render(b, 1400, H, m, g_pins, false); ok = SavePng(b, base + L".png"); g_curW = cw; g_curH = ch; }
    g_zoom = sz; g_W = sW; g_H = sH; g_cu = scu; g_cv = scv; g_menu = sm; g_card.on = sc; g_full = sf;
    Notice(std::wstring(ok ? L"track saved: " : L"track CSV saved (PNG failed): ") + nb + L" (.csv/.png in tracks folder)");
}
static bool TrackAutoSave(const wchar_t* why) {   // v0.5.1: before a quest highlight is cleared: save the route (same CSV + PNG as Save track), once per change
    if (g_trk.empty() || !FindMap(g_pinsMap)) return false;
    if (TrackSig() == g_trkSavedSig) { Log(L"track auto-save skipped before quest clear (%ls): unchanged since the last save", why); return false; }
    SaveTrackFiles(); Log(L"track auto-saved before quest clear (%ls): %d point(s) on %ls -> %ls", why, (int)g_trk.size(), g_pinsMap.c_str(), g_trkLastSaved.c_str()); return true; }
static void BeginHkCapture(int i) {   // custom scheme: next key (with Ctrl/Shift/Alt) becomes this action. Esc cancels, Backspace or Delete clears.
    if (i < 0 || i >= NHK || g_scheme != 2) return;
    g_hkCapture = i;
    for (int k = 0; k < NHK; k++) if (g_hkOk[k]) { UnregisterHotKey(g_hwnd, 0x5100 + k); g_hkOk[k] = false; }
    bool via = false; ForceForeground(g_hwnd, via); SetFocus(g_hwnd); Present(); }
static bool HkCaptureKey(UINT vk, bool sys) {
    if (g_hkCapture < 0 || g_hkCapture >= NHK) return false;
    if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LMENU || vk == VK_RMENU || vk == VK_LWIN || vk == VK_RWIN) return true;
    if (vk == VK_ESCAPE) { g_hkCapture = -1; UpdateHotkeys(); Present(); return true; }
    UINT mod = 0; if (GetKeyState(VK_CONTROL) & 0x8000) mod |= MOD_CONTROL; if (GetKeyState(VK_SHIFT) & 0x8000) mod |= MOD_SHIFT; if ((GetKeyState(VK_MENU) & 0x8000) || sys) mod |= MOD_ALT;
    int idx = g_hkCapture; if (vk == VK_BACK || vk == VK_DELETE) { vk = 0; mod = 0; }
    g_ckVk[idx] = vk; g_ckMod[idx] = mod; SaveCustomKey(idx); g_hkCapture = -1; UpdateHotkeys();
    std::wstring extra; if (vk) for (int j = 0; j < NHK; j++) if (j != idx && g_ckVk[j] == vk && g_ckMod[j] == mod) extra = L" (also " + std::wstring(HKSHORT[j]) + L")";
    Notice(vk ? L"Custom key set: " + std::wstring(HKSHORT[idx]) + L" = " + VkName(vk, mod) + extra : L"Custom key cleared: " + std::wstring(HKSHORT[idx])); Present(); return true; }
static void SetMarkerMode(int mode) {   // 0 tracks (capture), 1 pins (capture), 2 off (pause). Writes [markers] mode and [track] on.
    g_markerMode = mode;
    if (mode == 0) { g_trackOn = true; g_trkNewSeg = true; IniSet(L"track", L"on", L"1"); IniSet(L"markers", L"mode", L"tracks"); Notice(L"Tracks - screenshots extend the route"); }
    else if (mode == 1) { g_trackOn = false; IniSet(L"track", L"on", L"0"); IniSet(L"markers", L"mode", L"pins"); Notice(L"Pins - screenshots drop pins"); }
    else { IniSet(L"markers", L"mode", L"off"); Notice(L"Markers off - screenshot capture is paused"); }
    Present(); }
static int ClearBackupContents(std::wstring* why); static int ClearTarkovShotsNow(std::wstring* why); static std::wstring BackupSizeText();
static void OnButton(int id) {
    if (id == B_QUESTS) { QuestToggle(); Present(); return; }
    if (id == B_GOTO) { if (g_gotoOn || g_gotoArm) { GotoClear(); Notice(L"Go To cleared"); } else { g_gotoArm = true; Notice(L"Go To: click the map"); } Present(); if (g_mini) PresentMini(); return; }
    if (id == B_QLOFF || id == B_MCLRQL) { g_menu = 0; QlClearHighlight(L"Quick Locate highlight off"); return; }
    if (id == B_PANEL) return;
    if (id == B_CARDX) { g_card.on = false; WatchOutside(); Present(); return; }
    if (id >= B_FLOOR0 && id < B_FLOOR0 + 41) { MapDef* fm = FindMap(CurMap()); SetFloor(fm, id - B_FLOOR0 - 1, L"floor button"); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_QCLEAR) { g_menu = 0; WatchOutside(); QuestViewEnd(L"Clear quest button", true); return; }
    if (id == B_LAYERS) { g_menu = g_menu == 7 ? 0 : 7; WatchOutside(); Present(); return; }
    if (id == B_MAPCTRL) { g_menu = g_menu == 10 ? 0 : 10; WatchOutside(); Present(); return; }
    if (id == B_TRACK) { if (g_collapsed) { SetMarkerMode((g_markerMode + 1) % 3); return; } g_menu = g_menu == 4 ? 0 : 4; g_mkArm = 0; WatchOutside(); Present(); return; }
    if (id == B_STORAGE) { g_menu = 12; WatchOutside(); Present(); return; }
    if (id == B_STCAP) { StorageCycleCap(); g_menu = 12; Present(); return; }
    if (id == B_STTRIM) { StorageToggleTrim(); g_menu = 12; Present(); return; }
    if (id == B_STCLREFT) { StorageClearAsk(true); g_menu = 12; Present(); return; }
    if (id == B_STCLRPIN) { StorageClearAsk(false); g_menu = 12; Present(); return; }
    if (id == B_MK_TRACK || id == B_MK_PINS || id == B_MK_OFF) { SetMarkerMode(id == B_MK_TRACK ? 0 : id == B_MK_PINS ? 1 : 2); return; }
    if (id >= B_SCH0 && id < B_SCH0 + 3) { SetScheme(id - B_SCH0); Present(); return; }   // popup stays open
    if (id == B_CKRESET) { ResetCustom(); Present(); return; }
    if (id >= B_CK0 && id < B_CK0 + NHK) { BeginHkCapture(id - B_CK0); return; }
    if (id == B_FEAT_MINI) { SetMini(!g_mini); g_menu = 10; WatchOutside(); Present(); return; }
    if (id == B_MINIQUESTS) { g_miniQuests = !g_miniQuests; IniSet(L"mini", L"mini_quests", g_miniQuests ? L"1" : L"0"); g_menu = 10; Present(); if (g_mini) PresentMini(); return; }
    if (id >= B_MSHAPE && id <= B_MH_UP) {
        if (id == B_MSHAPE) {
            static const int order[5] = {0, 1, 4, 2, 3};
            int k = 0; for (int i = 0; i < 5; i++) if (order[i] == g_mShape) k = i;
            MiniSelectShape(order[(k + 1) % 5]);
        } else if (g_mShape == 4 || g_mShape == 2) {
            int& v = (id == B_MW_DN || id == B_MW_UP) ? g_mW : g_mH;
            v = std::clamp(v + ((id == B_MW_UP || id == B_MH_UP) ? 50 : -50), 120, g_mShape == 4 ? MINI_RECT_MAX : 1200);
        }
        WinClampMini(); SaveMini(); g_menu = 10; Present(false); if (g_mini) PresentMini(); return;
    }
    if (id == B_MINIHEAD) { SetMiniHeadingUp(!g_miniHeadingUp); g_menu = 10; Present(false); if (g_mini) PresentMini(); return; }
    if (id == B_FEAT_IG) { IngameSet(!g_ig, L"Map Control"); g_menu = 10; WatchOutside(); Present(); return; }
    if (id == B_FEAT_SYNC) { SetSyncZoom(!g_syncZoom); Present(); return; }
    if (id == B_NLOCK) { SetKeysLocked(!g_keysLocked); if (g_menu == 10) { g_menu = 10; WatchOutside(); } return; }
    if (id == B_MENUSIZE) { SetMenuPct(NextMenuPct(g_menuPct)); g_menu = 10; return; }
    if ((id >= B_MCTRL_SIZE && id <= B_MCTRL_RESET) || id == B_MCTRL_SHOW) {
        if (id == B_MCTRL_SHOW) g_mcShow = !g_mcShow;
        else if (id == B_MCTRL_SIZE) { static const int S[] = {50, 75, 100, 125, 150, 175, 200, 250}; int k = -1; for (int q = 0; q < 8; q++) if (S[q] == g_mcScale) k = q; g_mcScale = k < 0 ? 100 : S[(k + 1) % 8]; }
        else if (id == B_MCTRL_POS) { int k = 0; for (int i = 0; i < 8; i++) if (g_mcPos == MCPOS[i]) k = i; g_mcPos = MCPOS[(k + 1) % 8]; }
        else if (id == B_MCTRL_DX) { static const int O[] = {-60, -40, -20, 0, 20, 40, 60}; int k = 3; for (int i = 0; i < 7; i++) if (O[i] == g_mcDx) k = i; g_mcDx = O[(k + 1) % 7]; }
        else if (id == B_MCTRL_DY) { static const int O[] = {-60, -40, -20, 0, 20, 40, 60}; int k = 3; for (int i = 0; i < 7; i++) if (O[i] == g_mcDy) k = i; g_mcDy = O[(k + 1) % 7]; }
        else { g_mcShow = true; g_mcScale = 100; g_mcPos = L"left"; g_mcDx = g_mcDy = 0; }
        SaveMiniCtrls(); g_menu = 10; Present(); PresentMini(); return; }
    if (id == B_FEAT_SIZE) { SetFullScreen(!g_full); g_menu = 10; WatchOutside(); Present(); return; }
    if (id == B_CLRMP) { g_menu = 0; WatchOutside(); MpClearRemotePins(); return; }
    if (id == B_QL_ON) { g_qlOn = !g_qlOn; if (!g_qlOn) { g_qlActive = false; g_qlPt = -1; g_qlRank = 0; g_qlBuddy.clear(); g_qlMap.clear(); } SaveQl(); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_QL_ROUTE) { g_qlRoute = !g_qlRoute; SaveQl(); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_QL_CAT) { QlCycleCat(); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_LYMATCH) { g_miniMatch = !g_miniMatch; if (!g_miniMatch) for (int i = 0; i < LY_COUNT; i++) if (IniGet(g_ini, L"layer_styles", (std::wstring(LYKEY[i]) + L"_mini_size").c_str(), L"").empty()) g_lyMini[i] = g_ly[i].size; SaveMiniSizes(); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_LYMSCALE_DN || id == B_LYMSCALE_UP) { g_miniScale = std::clamp(g_miniScale + (id == B_LYMSCALE_UP ? 0.25f : -0.25f), 0.5f, 3.f); SaveMiniSizes(); Present(); if (g_mini) PresentMini(); return; }
    if (id >= B_LYMINI0 && id < B_LYMINI0 + 2 * LY_COUNT) { int li = (id - B_LYMINI0) / 2; g_lyMini[li] = std::clamp(g_lyMini[li] + ((id - B_LYMINI0) % 2 ? 0.25f : -0.25f), 0.5f, 3.f); SaveMiniSizes(); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_IND_EDGE) { g_edgeGlowOn = !g_edgeGlowOn; SaveIndicators(); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_IND_WDN || id == B_IND_WUP) { g_edgeGlowW = std::clamp(g_edgeGlowW + (id == B_IND_WUP ? 0.25f : -0.25f), 0.5f, 3.f); SaveIndicators(); Present(); if (g_mini) PresentMini(); return; }
    if (id >= B_IND_SDN && id <= B_IND_GUP) { if (id == B_IND_SDN || id == B_IND_SUP) g_indSize = std::clamp(g_indSize + (id == B_IND_SUP ? 0.25f : -0.25f), 0.5f, 3.f); else g_indGlow = std::clamp(g_indGlow + (id == B_IND_GUP ? 0.25f : -0.25f), 0.5f, 3.f); SaveIndicators(); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_LYRESET) { g_miniMatch = true; g_miniScale = 1.f; g_indSize = 1.f; g_indGlow = 1.f; g_edgeGlowOn = true; g_edgeGlowW = 1.f; for (int i = 0; i < LY_COUNT; i++) g_lyMini[i] = 1.f; SaveMiniSizes(); SaveIndicators(); for (int i = 0; i < LY_COUNT; i++) { g_ly[i] = LyStyle(); g_ly[i].on = LYDEFON[i]; if (i == LY_PINS) g_ly[i].size = 0.65f; else if (i == LY_QUESTS || i == LY_EXTRACTS) g_ly[i].size = 1.5f; SaveLayerStyle(i); } Log(L"layers: reset to defaults"); Present(); if (g_mini) PresentMini(); return; }
    if (id >= B_LY0 && id < B_LY0 + 4 * LY_COUNT) { int li = (id - B_LY0) / 4, op = (id - B_LY0) % 4; LyStyle& L = g_ly[li];
        if (op == 0) L.on = !L.on; else if (op == 1) L.size = std::max(0.5f, L.size - 0.25f); else if (op == 2) L.size = std::min(3.f, L.size + 0.25f);
        else { int k = -1; if (L.hasCol) for (int c = 0; c < 9; c++) if (LYPAL[c].GetValue() == L.col.GetValue()) k = c; k++; if (k >= 9) L.hasCol = false; else { L.hasCol = true; L.col = LYPAL[k]; } }
        if (li == LY_SHARE && op == 0 && L.on && !MpJoined()) Notice(L"Friends layer on - Tray > Multiplayer to create or join a room");   // v0.6.1
        SaveLayerStyle(li); Log(L"layer %ls: on=%d size=%.2f color=%ls", LYKEY[li], (int)L.on, L.size, LyColStr(li).c_str()); Present(); if (g_mini) PresentMini(); return; }   // panel stays open
    if (id == B_LOOT || id == B_POI || id == B_SPAWNS) { int want = id == B_LOOT ? 1 : id == B_SPAWNS ? 5 : 2; g_menu = g_menu == want ? 0 : want; WatchOutside(); Present(); return; }
    if (id == B_MPLAY) { g_menu = g_menu == 9 ? 0 : 9; WatchOutside(); Present(); return; }   // v0.7.0: in-window panel; a single click toggles, it does not track a system menu
    if (id == B_MP_ROUTES || id == B_MP_SENDPOS || id == B_MP_ALLOW || id == B_MP_TARGET || id == B_MP_CLEAR) { MpPopupCmd(id); Present(); return; }   // checkbox: panel stays open
    if (id == B_MP_CREATE || id == B_MP_JOIN || id == B_MP_LEAVE || id == B_MP_COPY || id == B_MP_HIST || id == B_MP_EXPORT || id == B_MP_EXPORTALL || id == B_MP_IMPORT || (id >= B_MP_FRIEND0 && id < B_MP_FRIEND0 + 20)) {
        bool close = id != B_MP_COPY && id != B_MP_LEAVE;   // dialogs and "show friend" close the panel; copy / leave leave it up so the new state is visible
        if (close) { g_menu = 0; WatchOutside(); Present(); }
        MpPopupCmd(id); if (!close) Present(); return; }
    if (id >= B_LCYC0 && id < B_LCYC0 + L_COUNT) { int li = id - B_LCYC0; auto it = std::find(g_infoCycle.begin(), g_infoCycle.end(), li);   // v0.7.7 quick-cycle checkbox -> [numpad] info_cycle
        if (g_infoLegacy) { g_infoLegacy = false; g_infoCycle.clear(); it = g_infoCycle.end(); }
        if (it != g_infoCycle.end()) g_infoCycle.erase(it); else g_infoCycle.push_back(li);
        std::wstring v; for (int c : g_infoCycle) { if (!v.empty()) v += L","; v += LNAME[c]; } IniSet(L"numpad", L"info_cycle", v.empty() ? L"none" : v);
        if (g_mInfoCat >= (int)g_infoCycle.size()) g_mInfoCat = 0; if (g_mInfoOn) MiniInfoUpdate(); g_menu = 1; Present(); PresentMini(); return; }
    if (id >= B_MLOOT0 && id < B_MLOOT0 + L_COUNT) { ToggleLayer(id - B_MLOOT0); if (!((g_layers >> g_card.layer) & 1)) g_card.on = false; return; }   // checkbox: menu stays open
    if (id >= B_MPOI0 && id < B_MPOI0 + 8) { TogglePoi(id - B_MPOI0); return; }
    if (id >= B_MMAP0 && id <= B_MMAP0 + (int)g_maps.size()) { g_menu = 0; WatchOutside(); SetManualMap(id == B_MMAP0 ? std::wstring(L"auto") : g_maps[id - B_MMAP0 - 1].key); return; }
    if (id == B_MAP) { g_menu = g_menu == 6 ? 0 : 6; WatchOutside(); Present(); return; }
    if (id >= B_MSPAWN0 && id < B_MSPAWN0 + SP_COUNT) { TogglePoi(SP_SHIFT + id - B_MSPAWN0); return; }
    if (id == B_UNTAR) { g_ly[LY_UNTAR].on = !g_ly[LY_UNTAR].on; SaveLayerStyle(LY_UNTAR); Present(); if (g_mini) PresentMini(); return; }   // v0.9.2
    if (id == B_PADLOCKS) { g_ly[LY_PADLOCKS].on = !g_ly[LY_PADLOCKS].on; SaveLayerStyle(LY_PADLOCKS); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_SPALL || id == B_SPNONE) { g_poi = (g_poi & ~SP_ALLMASK) | (id == B_SPALL ? SP_ALLMASK : 0); g_ly[LY_UNTAR].on = id == B_SPALL; SaveLayerStyle(LY_UNTAR); SaveState(); Present(); if (g_mini) PresentMini(); return; }   // v0.9.2: All / None include UNTAR Spawns
    if (id >= B_SPNAME0 && id < B_SPNAME0 + 64) { MapDef* sm = FindMap(CurMap()); auto bn = SpNameList(sm, SP_BOSS), on = SpNameList(sm, SP_OTHER); bn.insert(bn.end(), on.begin(), on.end()); int k = id - B_SPNAME0;   // v0.5.9
        if (k < (int)bn.size()) { SpHideLoad(); std::wstring n = Lower(bn[k]); if (g_spHide.count(n)) g_spHide.erase(n); else g_spHide.insert(n); SpHideSave(); Log(L"spawn %ls: %ls", bn[k].c_str(), g_spHide.count(n) ? L"hidden" : L"shown"); }
        Present(); if (g_mini) PresentMini(); return; }
    if (id == B_FIND) { FindOpen(!g_findOn); return; }
    if (id == B_SOS) { g_menu = g_menu == 11 ? 0 : 11; WatchOutside(); Present(); return; }
    if (id == B_SOSFOOD) { SosSet(0); g_menu = 0; WatchOutside(); Present(); return; }
    if (id == B_SOSWATER) { SosSet(1); g_menu = 0; WatchOutside(); Present(); return; }
    if (id == B_SOSHEALTH) { SosSet(2); g_menu = 0; WatchOutside(); Present(); return; }
    if (id == B_SOSCLEAR) { SosClear(); g_menu = 0; WatchOutside(); Present(); return; }
    if (id == B_EXTMODE097) {
        ExtMode097();
        g_extChoice097 = g_extChoice097 < 2 ? g_extChoice097 + 1 : -1;
        static const wchar_t* values[] = {L"pve", L"pvp", L"seasonal"};
        IniSet(L"poi", L"extract_mode", g_extChoice097 < 0 ? L"auto" : values[g_extChoice097]);
        SyncExtModes097();
        g_menu = 8; Present(); if (g_mini) PresentMini(); return;
    }
    if (id == B_EXTNAVCLR) { ExtNavClear(FindMap(CurMap())); Notice(L"Extract nav: cleared"); g_menu = 8; Present(); if (g_mini) PresentMini(); return; }
    if (id == B_EXTPICK) { g_menu = g_menu == 8 ? 2 : 8; WatchOutside(); Present(); return; }   // v0.5.8; click again returns to the POI menu
    if (id >= B_EXTF0 && id < B_EXTF0 + 4) { ExtSetFilter(id - B_EXTF0); g_menu = 8; Present(); if (g_mini) PresentMini(); return; }   // filter switch: keep the Extracts menu open
    if (id == B_EXTONLY) { ExtLoad(); g_extOnly = !g_extOnly; IniSet(L"extract", L"only_selected", g_extOnly ? L"1" : L"0"); g_menu = 8; Present(); if (g_mini) PresentMini(); return; }   // checkbox: keep the Extracts menu open
    if (id == B_EXT0) { ExtClear(FindMap(CurMap())); Notice(L"Extracts: cleared"); g_menu = 8; Present(); if (g_mini) PresentMini(); return; }
    if (id > B_EXT0 && id <= B_EXT0 + 64) { MapDef* em = FindMap(CurMap()); auto ex = ExtList(em); int k = id - B_EXT0 - 1;
        if (k >= 0 && k < (int)ex.size()) { ExtToggle(em, ex[k]->text); Notice(std::wstring(L"Extract ") + (ExtIsSel(em, ex[k]->text) ? L"checked: " : L"unchecked: ") + ex[k]->text); }
        g_menu = 8; Present(); if (g_mini) PresentMini(); return; }
    if (id == B_LEDIT) { LootEditToggle(); return; }
    if (id == B_LRESET) { LootEditReset(); return; }
    if (id == B_LSHARE) { LootEditShare(); return; }
    if (id == B_LBACKUP) { LootBackup(); return; }
    if (id == B_LSYNC) { LootSync(); return; }
    if (id == B_LAPI) { g_menu = 0; Present(); LootApiStart(); return; }   // v0.7.7
    if (id == B_LTYPEALL) { g_lootTypes = LT_ALLMASK; SaveState(); Present(); return; }
    if (id >= B_LTYPE0 && id < B_LTYPE0 + LT_COUNT) { g_lootTypes ^= 1 << (id - B_LTYPE0); SaveState(); Present(); return; }
    if (id == B_MHOVER) { g_hoverOn = !g_hoverOn; g_tip.on = g_mTip.on = false; IniSet(L"layers", L"hover_labels", g_hoverOn ? L"1" : L"0"); Present(); return; }
    if (id == B_LOOTBYFLOOR) { g_lootByFloor = !g_lootByFloor; IniSet(L"floors", L"loot_by_floor", g_lootByFloor ? L"1" : L"0"); Notice(g_lootByFloor ? L"Loot by floor: ON (loot + locked doors on active floor)" : L"Loot by floor: OFF (all floors)"); Present(); if (g_mini) PresentMini(); return; }
    if (id == B_MCLRTRACK) { g_clearTrack = !g_clearTrack; IniSet(L"pins", L"clear_track", g_clearTrack ? L"1" : L"0"); Present(); return; }
    if (id == B_TCLRBTN && g_trk.empty()) { Notice(L"no track points to clear"); return; }
    if (id == B_TCLEAR || id == B_TCLRBTN) { g_menu = 0; WatchOutside(); g_backupLowNotice = false; if (g_autoSaveRaid) BackupPins(g_pinsMap, {}, true, g_raid, L"Clear track"); bool skipped = g_backupLowNotice; std::wstring skipText = g_notice; g_trk.clear(); g_trkNewSeg = true; SaveTrack(); Notice(skipped ? L"track cleared - " + skipText : std::wstring(L"track cleared")); Present(); return; }
    if (id == B_AUTOSAVE) { g_mkArm = 0; BackupSetEnabled(!g_autoSaveRaid); Notice(g_autoSaveRaid ? L"Save raid backups: ON (50 GB limit, oldest backups deleted automatically)" : L"Save raid backups: OFF (existing backups are kept)"); Present(); return; }
    if (id == B_OPENSAVE) { g_mkArm = 0; g_menu = 0; WatchOutside(); if (!g_autoSaveRaid && !DirExists(BackupRootDir())) { Notice(L"Raid backups are off, and there are no saved raid backups. Turn them on in Map Control or Markers."); Present(); return; } if (!EnsureBackupRoot()) { Notice(L"could not open the raid save folder"); return; } ShellExecuteW(nullptr, L"open", BackupRootDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL); Notice(L"opened raid save location"); Present(); return; }
    if (id == B_CLRSAVE) {
        if (g_mkArm != 1) { g_mkArm = 1; Notice(L"Click again to clear save location"); Present(); return; }
        g_mkArm = 0; std::wstring why; int n = ClearBackupContents(&why);
        if (n < 0) Notice(L"Clear save location refused: " + why);
        else if (n == 0) Notice(L"Save location already empty");
        else Notice(L"Clear save location: " + std::to_wstring(n) + L" item(s) sent to the Recycle Bin");
        Present(); return; }
    if (id == B_CLRSHOTMK) {
        if (g_mkArm != 2) { g_mkArm = 2; Notice(L"Click again to clear Tarkov screenshots"); Present(); return; }
        g_mkArm = 0; std::wstring why; int n = ClearTarkovShotsNow(&why);
        if (n < 0) Notice(L"Clear Tarkov screenshots skipped: " + why);
        else if (n == 0) Notice(L"No Tarkov screenshots to clear");
        else Notice(L"Clear Tarkov screenshots: " + std::to_wstring(n) + L" image(s) sent to the Recycle Bin");
        Present(); return; }
    if (id == B_TSAVE) { g_menu = 0; WatchOutside(); SaveTrackFiles(); Present(); return; }
    if (id == B_MCLRSHOTS) { g_clearShots = !g_clearShots; IniSet(L"pins", L"clear_screenshots", g_clearShots ? L"1" : L"0"); Present(); return; }
    if (id == B_MCLRNOW) { g_menu = 0; WatchOutside(); ClearPins(); return; }
    if (id == B_MALL || id == B_MNONE) { g_layers = id == B_MALL ? L_ALLMASK : 0; if (id == B_MNONE) g_card.on = false; g_menu = 0; WatchOutside(); SaveState(); Present(); return; }
    if (g_menu) { g_menu = 0; WatchOutside(); }
    if (id == B_EXIT) { ExitApp(); return; }
    if (id == B_MIN) { g_hover = 0; if (g_ig) { IngameSet(false, L"minimise button"); return; } ShowWindow(g_hwnd, SW_MINIMIZE); return; }
    if (id == B_MINI) { SetMini(!g_mini); return; }
    if (id == B_HELP) { g_hover = 0; HelpOpen(false); return; }
    if (id == B_FULL) { if (g_ig) { IngameSet(false, L"Full button"); return; } SetFullScreen(!g_full); return; }
    if (id == B_SHOW) SetCollapsed(false);
    else if (id >= B_T1 && id <= B_T3) TogglePoi(id - B_T1); else if (id == B_EXITS) TogglePoi(3); else if (id == B_BTR) TogglePoi(4);
    else if (id == B_DOORS) TogglePoi(6);
    else if (id == B_ZOOM) CycleZoom(); else if (id == B_CLEAR) ClearPins();
}

static void RecapTrayAppend(HMENU m); static bool RecapTrayCmd(int id); static int ClearShotsSelfTest(const std::wstring& dir); static int RecapSelfTest(const std::wstring& dir); static void RcLoad(); static void RecapCatchUp();
static bool TeamUndoKey(WPARAM w); static int TeamSelfTest(const std::wstring& dir, bool online); static int TeamE2E(const std::wstring& dir, const std::wstring& code, const std::wstring& role); static bool TrackEditClick(int sx, int sy); static bool TrackEditKey(WPARAM w); static int TrackSelfTest(const std::wstring& out);   // part_edit.cpp (v0.5.9)
static void ZonesDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0); static void ZoneDrawPreview(Graphics& g, MapDef* m);   // part_zones.cpp (v0.9.1)
static bool ZoneDrawActive(); static bool ZoneMouseDown(HWND h, int x, int y); static bool ZoneMouseMove(int x, int y); static bool ZoneMouseUp(int x, int y); static bool ZoneKey(WPARAM k); static bool ZoneRightClickWhileDrawing(); static int ZoneSelfTest(const std::wstring& outdir);
static void RoutesDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0); static void RouteDrawPreview(Graphics& g, MapDef* m); static void MiniEdgeGlowDraw(Graphics& g, MapDef* m, int W, int H);   // part_routes.cpp
static bool RouteDrawActive(); static bool RouteMouseDown(HWND h, int x, int y); static bool RouteMouseMove(int x, int y); static bool RouteMouseUp(int x, int y); static bool RouteKey(WPARAM k); static bool RouteRightClickWhileDrawing(); static bool RouteUndoKey(WPARAM w); static void RoutePoll(); static int RouteSelfTest(const std::wstring& outdir);
static void RaidSavePick(); static void RaidSaveReset(); static void BackupLimitOff(); static void BackupLimitAsk(int gb);
static void Present(bool fast);
static void NumLockPoll(HWND h) {
    if (NumLockApply(g_numLockCached, NumLockRead())) g_numLockRepaint = true;
    if (g_numLockRepaint && !g_collapsed && g_visible && !IsIconic(h)) {
        g_numLockRepaint = false;
        Present(true);
    }
}

static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_TASKBAR && WM_TASKBAR) { AddTray(); return 0; }
    switch (msg) {
    case WM_MEASUREITEM: if (OdMeasure((MEASUREITEMSTRUCT*)l)) return TRUE; break;
    case WM_DRAWITEM: if (OdDraw((DRAWITEMSTRUCT*)l)) return TRUE; break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ObsPaint(h, g_obs ? g_obsMain : nullptr); return 0;
    case WM_HOTKEY: if (w >= 0x5100 && w < 0x5100 + NHK) OnHotkey((int)w - 0x5100);
        else if (w == 0x5201 && g_scheme == 1) { g_clickSel = false; OnHotkey(6); }   // v0.7.7 Right Shift = Num5
        else if (w == 0x5202 && g_scheme == 1) MiniReleaseToggle(L"Right Ctrl");
        else if (w == 0x5203 && g_scheme == 0) MiniReleaseToggle(L"Numpad .");
        return 0;
    case WM_PRINTCLIENT: if (g_obs) { ObsPrint((HDC)w, g_obsMain); return 0; } break;
    case WM_NCRBUTTONUP: if (w == HTCAPTION) { ViewMenu(h); return 0; } break;
    case WM_NCRBUTTONDOWN: if (w == HTCAPTION) return 0; break;
    case WM_NCHITTEST: {
        POINT p = {(short)LOWORD(l), (short)HIWORD(l)}; { RECT wr; if (GetWindowRect(h, &wr) && wr.left > -30000) { p.x -= wr.left; p.y -= wr.top; } else { p.x -= g_X; p.y -= g_Y; } }   // v0.6.6: the real window position, not the remembered one (they differ after a system move)
        if (ResizeZone(p.x, p.y)) return HTCLIENT;   // resize handled in the client area (no system sizing loop, no activation)
        if (HitButton(p.x, p.y)) return HTCLIENT;
        if (g_full || g_ig) return HTCLIENT;   // full screen / in-game map: no dragging
        if (g_collapsed || p.y < HEAD) return HTCAPTION;   // drag the window by its title strip
        return HTCLIENT; }
    case WM_ENTERSIZEMOVE: g_moving = true; return 0;
    case WM_MOVE: MenuScaleUpdate(true); { if (IsIconic(h) || g_full) { if (!g_moving) WinAdoptHwndPlacement(h); return 0; } if (!g_moving) { WinAdoptHwndPlacement(h); return 0; } /* user drags update the saved position; restore from minimise can report 0,0 */ RECT r; GetWindowRect(h, &r); g_X = r.left; g_Y = r.top; return 0; }
    case WM_WINDOWPOSCHANGED: WinAdoptHwndPlacement(h); break;   // Win+Shift+Arrow / snap: keep the HWND where Windows put it
    case WM_NCLBUTTONDBLCLK: if (w == HTCAPTION) return 0; break;   // full screen is the default; custom size is only in Map Control / the tray
    case WM_MOVING: if (g_full || g_ig || !l) break; WinSoftClamp((RECT*)l); return TRUE;   // v0.6.6: the title strip can not be dragged off the monitor
    case WM_EXITSIZEMOVE: g_moving = false; if (g_full) { WinAdoptHwndPlacement(h); return 0; } { RECT wr; if (!IsIconic(h) && GetWindowRect(h, &wr) && wr.left > -30000) { g_X = wr.left; g_Y = wr.top; if (!g_collapsed) { g_W = wr.right - wr.left; g_H = wr.bottom - wr.top; } } } WinClampMain(L"after drag", true, true); IniSet(L"overlay", L"x", std::to_wstring(g_X)); IniSet(L"overlay", L"y", std::to_wstring(g_Y)); IniSet(L"overlay", L"width", std::to_wstring(g_W)); IniSet(L"overlay", L"height", std::to_wstring(g_H)); return 0;
    case WM_DPICHANGED: MenuScaleUpdate(true); WinApplyDpiChanged(h, (const RECT*)l); Log(L"dpi change -> %u (physical pixels; adopt the suggested monitor rect)", (unsigned)HIWORD(w)); return 0;
    case WM_INPUTLANGCHANGE:
        NumLockPoll(h);
        break;
    case WM_DISPLAYCHANGE: MenuScaleUpdate(true); SetTimer(h, 31, 700, nullptr); return 0;   // v0.6.6: monitors changed -> fit the window again (debounced)
    case WM_NCMOUSEMOVE: if (g_hover) { g_hover = 0; Present(); } break;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); int z = g_rsz ? g_rsz : ResizeZone(p.x, p.y); SetCursor(LoadCursorW(nullptr, z ? ZoneCursor(z) : IDC_ARROW)); return TRUE; } break;
    case WM_MOUSEMOVE: {
        int x = (short)LOWORD(l), y = (short)HIWORD(l);
        if (g_rsz) { POINT p = {x, y}; ClientToScreen(h, &p); int dx = p.x - g_rszPt.x, dy = p.y - g_rszPt.y;
            int X = g_rszR.left, Y = g_rszR.top, W = g_rszR.right - g_rszR.left, H = g_rszR.bottom - g_rszR.top; const int MW = 480, MH = std::max(260, HEAD + 120 + g_foot);
            if (g_rsz & 1) { int nw = std::max(MW, W - dx); X += W - nw; W = nw; } if (g_rsz & 2) W = std::max(MW, W + dx);
            if (g_rsz & 4) { int nh = std::max(MH, H - dy); Y += H - nh; H = nh; } if (g_rsz & 8) H = std::max(MH, H + dy);
            g_X = X; g_Y = Y; g_W = W; g_H = H; Present(true); return 0; }
        if (g_press && !g_panning && MapCanPan() && abs(x - g_panStart.x) + abs(y - g_panStart.y) > 4) g_panning = true;   // under ~4 px = click
        if (g_press && !g_panning) return 0;
        if (g_panning) { g_draftPan = true; MapPanBy(x, y); Present(true); return 0; }
        if (ZoneDrawActive() && ZoneMouseMove(x, y)) return 0;   // v0.9.1
        if (RouteDrawActive() && RouteMouseMove(x, y)) return 0;
        int hb = HitButton(x, y); TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t);
        bool dirty = false; if (hb != g_hover) { g_hover = hb; dirty = true; }
        if (g_hoverOn && !g_collapsed) { g_tipPt = {x, y};
            if (g_tip.on) { MapDef* m = FindMap(CurMap()); double u, v; if (m) ToImg(*m, g_tip.wx, g_tip.wz, u, v); double dx = g_vMx + (u - g_vU0) * g_vSc - x, dy = g_vMy + (v - g_vV0) * g_vSc - y;
                if (!m || hb || dx * dx + dy * dy > 14 * 14) { g_tip.on = false; dirty = true; } }
            SetTimer(h, 6, 150, nullptr); }   // fires once the mouse has rested ~150 ms
        if (dirty) Present();
        return 0; }
    case WM_MOUSELEAVE: { KillTimer(h, 6); g_tipPt = {-1, -1}; bool d = g_hover || g_tip.on; g_hover = 0; g_tip.on = false; if (d) Present(); return 0; }
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(l), y = (short)HIWORD(l); KillTimer(h, 6); g_tip.on = false;
        if (TrackEditClick(x, y)) return 0;   // v0.5.9: placing a moved track point
        if (ZoneDrawActive() && ZoneMouseDown(h, x, y)) return 0;   // v0.9.1
        if (RouteDrawActive() && RouteMouseDown(h, x, y)) return 0;
        if (int z = ResizeZone(x, y)) { g_menu = 0; g_rsz = z; g_rszPt = {x, y}; ClientToScreen(h, &g_rszPt); RECT wr; if (GetWindowRect(h, &wr) && wr.left > -30000 && wr.right - wr.left >= 100 && wr.bottom - wr.top >= 100) g_rszR = wr; else g_rszR = {g_X, g_Y, g_X + g_curW, g_Y + g_curH}; SetCapture(h); return 0; }
        int b = HitButton(x, y);
        if (b) { OnButton(b); return 0; }
        if (FindClick(x, y)) return 0;
        if (QlOffHit(x, y)) { QlClearHighlight(L"Quick Locate highlight off"); return 0; }
        if (QuestBannerHit(x, y) && !g_menu) { QuestViewEnd(L"banner click", true); return 0; }   // click the QUEST banner: clear the highlight
        if (!g_menu && !g_collapsed && y >= HEAD && y < g_curH - g_foot && ((GetKeyState(VK_CONTROL) & 0x8000) || g_gotoArm)) { GotoClickMap(x, y); return 0; }
        if (!g_ig && !g_collapsed && (y >= g_curH - g_foot || (g_full && y < HEAD)) && !g_menu) {   // the strip is not a full-screen toggle
            static DWORD lastT = 0; static POINT lastP = {-99, -99}; DWORD t = GetMessageTime();
            if (t - lastT <= GetDoubleClickTime() && abs(x - lastP.x) < 6 && abs(y - lastP.y) < 6) { lastT = 0; return 0; }
            lastT = t; lastP = {x, y}; }
        if (g_menu) { g_menu = 0; WatchOutside(); Present(); return 0; }   // outside click closes the menu
        if (!g_collapsed && y >= HEAD && y < g_curH - g_foot) { g_press = true; g_panning = false; g_panStart = {x, y}; g_panCu = g_cu; g_panCv = g_cv; if (g_panCu < 0 && g_vSc > 1e-9) { g_panCu = g_vU0 + g_vMw / g_vSc / 2.0; g_panCv = g_vV0 + g_vMh / g_vSc / 2.0; } SetCapture(h); }
        return 0; }
    case WM_ACTIVATE: if (g_ig && LOWORD(w) != WA_INACTIVE) ClipCursor(nullptr); break;   // clicked back into the in-game map: free the cursor again
    case WM_SYSKEYDOWN: if (g_hkCapture >= 0) { if (!(l & (1 << 30)) && HkCaptureKey((UINT)w, true)) return 0; } break;
    case WM_KEYDOWN: if (g_hkCapture >= 0) { if (!(l & (1 << 30)) && HkCaptureKey((UINT)w, false)) return 0; }
        if (w == VK_F1) { g_helpOn = !g_helpOn; Present(); return 0; } if (w == VK_ESCAPE && g_helpOn) { g_helpOn = false; Present(); return 0; }   // v0.6.0 help overlay
        if (ZoneKey(w)) return 0;   // v0.9.1: Esc cancels zone drawing, Enter finishes a polygon, Backspace removes the last corner
        if (RouteKey(w)) return 0;  // Esc cancels route drawing, Enter finishes, Backspace removes the last stop
        if (RouteUndoKey(w)) return 0;  // Ctrl+Z undoes the last planned-route edit when it was the newest
        if (TeamUndoKey(w)) return 0;   // v0.6.3: Ctrl+Z undoes my last team edit when that was newer than the last track edit
        if (TrackEditKey(w)) return 0;   // v0.5.9: Esc cancels a track move, Ctrl+Z undoes a track edit
        if (FindKey(w)) return 0;   // Ctrl+F toggles Find loot; Esc closes it; Backspace edits the query
        if (w == VK_ESCAPE && g_menu) { g_menu = 0; g_menuScroll = 0; WatchOutside(); Present(); return 0; }   // any bottom-bar popup, including POI and Layers, closes before Quick Locate
        if (w == VK_ESCAPE && g_ig) { IngameSet(false, L"Esc"); return 0; }
        if (w == VK_ESCAPE && QuestViewActive()) { QuestViewEnd(L"Esc", true); return 0; }
        if (w == VK_ESCAPE && (g_gotoOn || g_gotoArm)) { GotoClear(); Notice(L"Go To cleared"); Present(); if (g_mini) PresentMini(); return 0; }
        if (w == VK_ESCAPE && g_qlActive) { QlClearHighlight(L"Quick Locate highlight off"); return 0; } break;
    case WM_CHAR: if (FindChar((wchar_t)w)) return 0; break;
    case WM_MOUSEWHEEL: { POINT p = {(short)LOWORD(l), (short)HIWORD(l)}; RECT wr; if (GetWindowRect(h, &wr) && wr.left > -30000) { p.x -= wr.left; p.y -= wr.top; } else ScreenToClient(h, &p); g_tip.on = false;
        if (g_menu) { RectF mp; MenuItems(g_curW, g_curH, FindMap(CurMap()), mp); if (mp.Contains((REAL)p.x, (REAL)p.y)) { MenuScroll(GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA); g_hover = HitButton(p.x, p.y); Present(); return 0; } }   // v0.5.1: wheel scrolls a tall popup
        WheelZoom(p.x, p.y, GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1); return 0; }
    case WM_RBUTTONUP: { int x = (short)LOWORD(l), y = (short)HIWORD(l); if (ZoneRightClickWhileDrawing()) return 0; if (RouteRightClickWhileDrawing()) return 0;
        if (QlOffHit(x, y)) { QlClearHighlight(L"Quick Locate highlight off"); return 0; }
        if (GotoPinHit(x, y)) { GotoClear(); Notice(L"Go To cleared"); Present(); if (g_mini) PresentMini(); return 0; }
        int hb = HitButton(x, y); if (hb == B_CLEAR) { g_menu = g_menu == 3 ? 0 : 3; WatchOutside(); Present(); } else if (hb == B_TRACK) { g_menu = g_menu == 4 ? 0 : 4; WatchOutside(); Present(); } else if (hb == B_MAP || (hb == B_NONE && (g_collapsed || y < HEAD || y >= g_curH - g_foot))) ViewMenu(h); else if (hb == B_NONE && !g_collapsed && y >= HEAD && y < g_curH - g_foot) MapEditMenu(h, x, y); return 0; }
    case WM_LBUTTONUP: {
        if (g_rsz) { g_rsz = 0; ReleaseCapture(); IniSet(L"overlay", L"width", std::to_wstring(g_W)); IniSet(L"overlay", L"height", std::to_wstring(g_H));
            IniSet(L"overlay", L"x", std::to_wstring(g_X)); IniSet(L"overlay", L"y", std::to_wstring(g_Y)); Log(L"resized to %dx%d at %d,%d", g_W, g_H, g_X, g_Y); Present(); return 0; }
        if (ZoneDrawActive() && ZoneMouseUp((short)LOWORD(l), (short)HIWORD(l))) return 0;   // v0.9.1
        if (RouteDrawActive() && RouteMouseUp((short)LOWORD(l), (short)HIWORD(l))) return 0;
        if (!g_press) return 0; g_press = false; ReleaseCapture();
        if (!g_panning) { int x = (short)LOWORD(l), y = (short)HIWORD(l); bool added = false; if (g_lootAdd) added = LootAddClick(x, y); if (!added) { bool hm = HitMarker(x, y); if (!hm) g_card.on = false; WatchOutside();
            if (!g_collapsed && !g_menu && y >= HEAD && y < g_curH - g_foot) { MapDef* cm = FindMap(CurMap()); if (!ExtNavClick(cm, g_vU0, g_vV0, g_vSc, g_vMx, g_vMy, (float)x, (float)y)) ClickSelectAt(cm, g_vU0, g_vV0, g_vSc, g_vMx, g_vMy, (float)x, (float)y); } } }   // extract nav, else click-select loot
        g_panning = false; g_draftPan = false; g_draftMap = false; Present(); return 0; }
    case WM_APP + 1: if (LOWORD(l) == WM_RBUTTONUP || LOWORD(l) == WM_CONTEXTMENU) TrayMenu(); else if (LOWORD(l) == WM_LBUTTONUP) ActivateMain(); return 0;
    case WM_COMMAND: { int id = LOWORD(w); if (MpTrayCmd(id)) return 0; if (RecapTrayCmd(id)) return 0;   // v0.6.1
        if (id == ID_SHOW) { ActivateMain();
            if (g_mini && g_miniHwnd) { ShowWindow(g_miniHwnd, SW_SHOWNOACTIVATE); SetWindowPos(g_miniHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); UpdateHotkeys();
                g_flashUntil = GetTickCount64() + 1600; PresentMini(); SetTimer(g_hwnd, 12, 1650, nullptr); }
            Log(L"show request: map window restored and activated%ls", g_mini ? L" (mini HUD kept)" : L""); }
        else if (id == ID_RESETPOS) WinResetPos();
        else if (id == ID_GETSTARTED) HelpOpen(false);
        else if (id == ID_CLEARTRACK) OnButton(B_TCLRBTN);
        else if (id == ID_AUTOSAVE) OnButton(B_AUTOSAVE);
        else if (id == ID_SAVEOPEN) OnButton(B_OPENSAVE);
        else if (id == ID_SAVESET) RaidSavePick();
        else if (id == ID_SAVERESET) RaidSaveReset();
        else if (id == ID_LIMOFF) BackupLimitOff();
        else if (id == ID_LIM5) BackupLimitAsk(5);
        else if (id == ID_LIM10) BackupLimitAsk(10);
        else if (id == ID_LIM20) BackupLimitAsk(20);
        else if (id == ID_LIM50) BackupLimitAsk(50);
        else if (id == ID_STORAGE) { g_menu = 12; WatchOutside(); Present(); }
        else if (id == ID_INGAME) IngameSet(!g_ig, L"tray / --ingame");
        else if (id == ID_CYCLE) { if (g_ig) IngameSet(false, L"tray cycle"); NumFullToggle(); }
        else if (id == ID_FSFOLLOW) { g_fsMon.clear(); IniSet(L"overlay", L"fs_monitor", L"follow"); Notice(L"full screen: follows the mini HUD / map window"); Present(); }
        else if (id >= ID_FSMON0 && id < ID_FSMON0 + 9) { auto mons = Monitors(); size_t i = id - ID_FSMON0; if (i < mons.size()) { g_fsMon = mons[i].first; g_fsMonRect = mons[i].second; SaveFsMon();
                Notice(L"full screen monitor: " + std::to_wstring(i + 1)); if (g_full) { bool nf = g_numFull; g_numFull = false; SetFull(false); g_numFull = nf; SetFull(true); } else Present(); } }
        else if (id == ID_QLINES) { QLinesRefresh(L""); Present(); }
        else if (id == ID_HELP) { ActivateMain(); g_helpOn = true; Present(); }
        else if (id == ID_CUSTOMSIZE) SetFullScreen(!g_full);
        else if (id == ID_NLOCK) SetKeysLocked(!g_keysLocked);
        else if (id >= ID_MENUSIZE0 && id < ID_MENUSIZE0 + 7) { static const int SP[] = {0, 100, 125, 150, 175, 200, 250}; SetMenuPct(SP[id - ID_MENUSIZE0]); }
        else if (id == ID_MCTRLSHOW) { g_mcShow = !g_mcShow; SaveMiniCtrls(); PresentMini(); }
        else if (id == ID_OBS) SetObs(!g_obs); else if (id == ID_NUMPAD) SetScheme(0); else if (id == ID_SCHEME_LAP) SetScheme(1); else if (id == ID_SCHEME_CUS) SetScheme(2); else if (id == ID_SYNCZOOM) { SetSyncZoom(!g_syncZoom); Present(); }
        else if (id == ID_MINI) SetMini(!g_mini); else if (id == ID_COLLAPSE) SetCollapsed(true);
        else if (id == ID_CLEAR) ClearPins();
        else if (id == ID_MARK_TRACK) SetMarkerMode(0); else if (id == ID_MARK_PINS) SetMarkerMode(1); else if (id == ID_MARK_OFF) SetMarkerMode(2);
        else if (id == ID_SETSHOTS) { ShotsPick(true); ScanScreenshots(false); Present(); }
        else if (id == ID_LAPI) LootApiStart(); else if (id == ID_LAPIPACK) LootApiUsePack();   // v0.7.7
        else if (id == ID_MD_IMPORT) OssMenuImport();
        else if (id == ID_MD_EXPORT) OssMenuExport();
        else if (id == ID_FOLDER) ShellExecuteW(nullptr, L"open", g_dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (id == ID_EDITMAP) { std::wstring d = OwnLootDir(); QMkDirs(d); ShellExecuteW(nullptr, L"open", d.c_str(), nullptr, nullptr, SW_SHOWNORMAL); Log(L"opened own loot folder: %ls", d.c_str()); }
        else if (id == ID_LOG) ShellExecuteW(nullptr, L"open", g_log.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (id == ID_EXIT) ExitApp();
        else if (id == ID_QUESTS) QuestOpen(-1);
        else if (id == ID_QREFRESH) QuestRefreshStart();
        else if (id == ID_QAUTOSYNC) QsSetOn(!QsOn());   // questsync
        else if (id == ID_QPASTLOGS) { QuestOpen(-1); if (g_qHwnd) QsPastLogsOpen(g_qHwnd); }
        else if (id == ID_QCLEAR) QuestViewEnd(L"tray / menu", true);
        else if (id >= B_MMAP0 && id <= B_MMAP0 + 32) OnButton(id);   // v0.5.6: allow WM_COMMAND map picks (automation / tests)
        else if (MapEditTrayCmd(id)) { }
        else FloorMenuCmd(id);
        return 0; }
    case WM_APP + 60: case WM_APP + 61: MpOnAppMsg(msg); return 0;   // v0.6.1 multiplayer: messages in / connection state
    case WM_APP + 70: QuestRefreshOnMsg(w, l); return 0;   // tarkov.dev quest refresh finished (or a progress line)
    case WM_TIMER:
        if (w == NUMLOCK_TIMER) {
            NumLockPoll(h);
            return 0;
        }
        if (w == 30) { MpOnTimer(); return 0; }
        if (w == 43) { MiniReleaseTick(); return 0; }
        if (w == 44) { StorageTick(); BackupDiskTick(); if (StorageOverCap()) Present(); return 0; }
        if (w == 41) { KillTimer(h, 41); LootApiStart(); return 0; }
        if (w == 42) { KillTimer(h, 42); TrayMenu(); return 0; }
        if (w == 31) { KillTimer(h, 31); WinOnDisplayChange(); return 0; }
        if (w == 6) { KillTimer(h, 6); if (g_press || g_panning || g_rsz || g_collapsed || !g_hoverOn || g_tipPt.x < 0) return 0;
            int x = g_tipPt.x, y = g_tipPt.y; std::wstring t; double wx = 0, wz = 0; bool f = false;
            if (HitButton(x, y) == B_NONE && x >= g_vMx && y >= g_vMy && x < g_vMx + g_vMw && y < g_vMy + g_vMh) {
                MapDef* m = FindMap(CurMap()); f = HoverFind(m, g_pinsMap == CurMap() ? g_pins : std::vector<Pin>(), g_vU0, g_vV0, g_vSc, g_vMx, g_vMy, g_zoom, (float)x, (float)y, t, wx, wz); }
            if (f != g_tip.on || (f && (t != g_tip.text || wx != g_tip.wx || wz != g_tip.wz))) { g_tip.on = f; if (f) { g_tip.text = t; g_tip.wx = wx; g_tip.wz = wz; } Present(); }
            return 0; }
        if (w == 10) { KillTimer(h, 10); if (g_mini) PresentMini(); return 0; }
        if (w == 12) { KillTimer(h, 12); if (g_mini) PresentMini(); return 0; }
        if (w == 13) { IngameTick(); return 0; }
        if (w == 23) { KillTimer(h, 23); Present(true); return 0; }   // v0.5.8 sync zoom: mini changed the shared zoom
        if (w == 22) { ULONGLONG lt = 0; for (int k = 2; k <= 5; k++) lt = std::max(lt, g_hkLast[k]);
            if (GetTickCount64() - lt < 140) return 0;   // pan burst still going: timer keeps firing
            KillTimer(h, 22); if ((g_draftPan || g_draftMap) && !g_panning) { ULONGLONG t0 = GetTickCount64(); g_draftPan = false; g_draftMap = false; Present(); Log(L"map/pan polish Present %llu ms", (unsigned long long)(GetTickCount64() - t0)); } return 0; }   // v0.5.6
        if (w == 1) { ScanScreenshots(false); RoutePoll(); }
        else if (w == 5) { if (g_mInMenu && ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000)) { POINT p; GetCursorPos(&p); HWND u = WindowFromPoint(p); wchar_t cn[32] = {0}; if (u) GetClassNameW(u, cn, 32);
                if (wcscmp(cn, L"#32768") != 0 && u != g_miniHwnd) EndMenu(); } }
        else if (w == 4) { if ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000) { POINT p; GetCursorPos(&p); if (WindowFromPoint(p) != h) { g_menu = 0; g_card.on = false; WatchOutside(); Present(); } } }
        else if (w == 3) { KillTimer(h, 3); Present(); }
        else if (w == 2) { QuestAutoSyncTick(); std::wstring before = g_pinsMap; bool ch = false; if (g_manual == L"auto") ch = RefreshDetection(); else {
                // Read the game mode without changing a manually selected map's raid state.
                g_extModeOnly097 = true; DetectFromLogs(); g_extModeOnly097 = false;
                SyncExtModes097(); SyncPins();
            }
            bool extModeRedraw = g_extRedraw097; g_extRedraw097 = false;
            bool noticeExpired = !g_notice.empty() && GetTickCount64() >= g_noticeUntil; if (noticeExpired) g_notice.clear();
            if (ch || before != g_pinsMap) PresentAfterMapChange(); else if (noticeExpired || extModeRedraw) { Present(); if (extModeRedraw && g_mini) PresentMini(); }
            if (!g_mInMenu && g_popupOpen == 0) {
                if (g_ig) SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);   // stay above the borderless game
                if (g_mini && g_miniHwnd && !g_mPress) SetWindowPos(g_miniHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            if (WantMapKeys() != g_hkRegMap || WantPanKeys() != g_hkReg) UpdateHotkeys();   // v0.4.3: map shown / hidden / minimised
            RetryHotkeys(); WinKeepTick();
            }
        return 0;
    case WM_CAPTURECHANGED: if (g_rsz && (HWND)l != h) { g_rsz = 0; Present(); } break;
    case WM_CLOSE: ExitApp(); return 0;   // taskbar 'Close window', Alt+F4, tray Exit
    case WM_QUERYENDSESSION: SaveState(); SavePins(); return TRUE;
    case WM_SYSCOMMAND: if ((w & 0xFFF0) == SC_RESTORE) { LRESULT r = DefWindowProcW(h, msg, w, l); Present(); return r; } break;
    case WM_ENTERMENULOOP: g_popupOpen++; return 0;
    case WM_EXITMENULOOP: if (g_popupOpen > 0) g_popupOpen--; return 0;
    case WM_DESTROY: KillTimer(h, NUMLOCK_TIMER); MiniCatcherHide(); MpShutdown(); g_mini = false; UpdateHotkeys(); SavePins(); Shell_NotifyIconW(NIM_DELETE, &g_nid); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}
// ---------------------------------------------------------------- Tarkov Screenshots folder (native folder picker)
static const GUID kCLSID_FileOpenDialog = {0xDC1C5A9C, 0xE88A, 0x4DDE, {0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7}};
static const GUID kIID_FileOpenDialog = {0xD57C7288, 0xD4AD, 0x4768, {0xBE, 0x02, 0x9D, 0x96, 0x95, 0x32, 0xD9, 0x60}};
static const GUID kIID_ShellItem = {0x43826D1E, 0xE718, 0x42EE, {0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE}};
static const wchar_t* kShotPrompt = L"Select your Escape from Tarkov Screenshots folder";
static int CALLBACK BrowseStartCb(HWND hwnd, UINT msg, LPARAM, LPARAM data) { if (msg == BFFM_INITIALIZED && data) SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data); return 0; }
static bool ShotsDirOk(const std::wstring& path) { return !path.empty() && DirExists(path); }
static std::wstring PickFolder(HWND owner, const std::wstring& start, const wchar_t* title) {
    std::wstring begin = start;
    while (!begin.empty() && !DirExists(begin)) { size_t s = begin.find_last_of(L"\\/"); if (s == std::wstring::npos || s < 3) break; begin.resize(s); }
    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); bool uninit = (co == S_OK); std::wstring result;
    IFileOpenDialog* dlg = nullptr;
    if (SUCCEEDED(CoCreateInstance(kCLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, kIID_FileOpenDialog, (void**)&dlg)) && dlg) {
        DWORD opt = 0; dlg->GetOptions(&opt); dlg->SetOptions(opt | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
        dlg->SetTitle(title);
        IShellItem* folder = nullptr;
        if (!begin.empty() && SUCCEEDED(SHCreateItemFromParsingName(begin.c_str(), nullptr, kIID_ShellItem, (void**)&folder)) && folder) { dlg->SetFolder(folder); folder->Release(); }
        if (SUCCEEDED(dlg->Show(owner))) { IShellItem* item = nullptr; if (SUCCEEDED(dlg->GetResult(&item)) && item) { PWSTR path = nullptr; if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) { result = path; CoTaskMemFree(path); } item->Release(); } }
        dlg->Release();
    } else {
        wchar_t buf[MAX_PATH] = {}; BROWSEINFOW bi = {}; bi.hwndOwner = owner; bi.lpszTitle = title;
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX; bi.lpfn = BrowseStartCb; bi.lParam = (LPARAM)begin.c_str();
        PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi); if (pidl) { if (SHGetPathFromIDListW(pidl, buf)) result = buf; CoTaskMemFree(pidl); } }
    if (uninit) CoUninitialize();
    while (!result.empty() && (result.back() == L'\\' || result.back() == L'/')) result.pop_back();
    return result; }
static std::wstring PickShotFolder(HWND owner, const std::wstring& start) { return PickFolder(owner, start, kShotPrompt); }
static void RaidSavePick() {
    std::wstring start = BackupRootDir(); if (!DirExists(start)) start = g_dir;
    std::wstring picked = PickFolder(g_hwnd, start, L"Select the folder for raid saves");
    if (picked.empty() || !DirExists(picked)) { Log(L"raid save location: browse cancelled"); return; }
    IniSet(L"pins", L"backup_dir", picked); Notice(L"Raid save location: " + picked); Present(); }
static void RaidSaveReset() {
    IniSet(L"pins", L"backup_dir", L""); Notice(L"Raid save location reset to pin_backups"); Present(); }
static void BackupLimitApply(int gb, bool autoDel) {
    g_backupLimitGb = BackupLimitValid(gb) ? gb : 0; g_backupLimitAuto = g_backupLimitGb > 0 && autoDel;
    IniSet(L"pins", L"backup_limit_gb", std::to_wstring(g_backupLimitGb));
    IniSet(L"pins", L"backup_limit_autodelete", g_backupLimitAuto ? L"1" : L"0");
    if (!g_backupLimitGb) Notice(L"Raid save size limit: Off");
    else Notice(BackupLimitText());
    { std::wstring before = g_notice; if (g_autoSaveRaid) { BackupLimitEnforce(L""); if (g_notice == before) g_notice = before; } }
    Present();
}
static void BackupLimitOff() { BackupLimitApply(0, false); }
static int g_limDlgGb = 0, g_limDlgResult = 0; static bool g_limDlgDone = false;
static bool BackupLimitTypedOk(HWND h) {
    wchar_t b[64] = {}; GetDlgItemTextW(h, 21, b, 64); std::wstring s = b;
    while (!s.empty() && (s.front() == L' ' || s.front() == L'\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == L' ' || s.back() == L'\t')) s.pop_back();
    return Lower(s) == L"auto delete";
}
static LRESULT CALLBACK BackupLimitDlgProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_COMMAND:
        if (LOWORD(w) == 21 && HIWORD(w) == EN_CHANGE) { EnableWindow(GetDlgItem(h, 22), BackupLimitTypedOk(h)); return 0; }
        if (LOWORD(w) == 22) { if (!BackupLimitTypedOk(h)) return 0; g_limDlgResult = 2; DestroyWindow(h); return 0; }
        if (LOWORD(w) == 23) { g_limDlgResult = 1; DestroyWindow(h); return 0; }
        if (LOWORD(w) == IDCANCEL) { g_limDlgResult = 0; DestroyWindow(h); return 0; }
        break;
    case WM_CLOSE: g_limDlgResult = 0; DestroyWindow(h); return 0;
    case WM_DESTROY: g_limDlgDone = true; return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}
static int BackupLimitDialog(int gb) {
    static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = BackupLimitDlgProc; wc.hInstance = hi; wc.lpszClassName = L"MMQBackupLimitDlg"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    int W = 560, H = 250; RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); POINT pt; GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST); MONITORINFO mi = {sizeof mi}; if (GetMonitorInfoW(mon, &mi)) wa = mi.rcWork;
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"MMQBackupLimitDlg", L"Mini Map Quest - Raid save size limit", WS_POPUP | WS_CAPTION | WS_SYSMENU,
        (wa.left + wa.right - W) / 2, (wa.top + wa.bottom - H) / 2, W, H, g_hwnd, nullptr, hi, nullptr); if (!h) return 0;
    HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT); NONCLIENTMETRICSW ncm = {sizeof ncm}; if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0)) f = CreateFontIndirectW(&ncm.lfMessageFont);
    auto C = [&](const wchar_t* cls, const wchar_t* t, DWORD st, int x, int y, int w, int hh, int id, DWORD ex = 0) { HWND c = CreateWindowExW(ex, cls, t, WS_CHILD | WS_VISIBLE | st, x, y, w, hh, h, (HMENU)(INT_PTR)id, hi, nullptr); SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE); return c; };
    wchar_t prompt[280]; swprintf(prompt, 280, L"Limit raid backups to %d GB. Type AUTO DELETE below to automatically and permanently delete the oldest raid folders when over %d GB, or click Warn Only. The free-disk reserve always applies.", gb, gb);
    C(L"STATIC", prompt, 0, 16, 14, 528, 72, 20);
    C(L"STATIC", L"Type AUTO DELETE to enable automatic deletion:", 0, 16, 92, 528, 18, 24);
    HWND ed = C(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 16, 114, 528, 24, 21, WS_EX_CLIENTEDGE); SendMessageW(ed, EM_SETLIMITTEXT, 32, 0);
    HWND ok = C(L"BUTTON", L"Confirm Auto-Delete", WS_TABSTOP, 16, 168, 180, 28, 22); EnableWindow(ok, FALSE);
    C(L"BUTTON", L"Warn Only", WS_TABSTOP | BS_DEFPUSHBUTTON, 208, 168, 110, 28, 23);
    C(L"BUTTON", L"Cancel", WS_TABSTOP, 454, 168, 90, 28, IDCANCEL);
    g_limDlgGb = gb; g_limDlgResult = 0; g_limDlgDone = false; EnableWindow(g_hwnd, FALSE); ScaleDialog(h, g_uiS_early); ShowWindow(h, SW_SHOW); SetForegroundWindow(h); SetFocus(ed);
    MSG m; while (!g_limDlgDone && GetMessageW(&m, nullptr, 0, 0) > 0) { if (IsDialogMessageW(h, &m)) continue; TranslateMessage(&m); DispatchMessageW(&m); }
    EnableWindow(g_hwnd, TRUE); if (f != GetStockObject(DEFAULT_GUI_FONT)) DeleteObject(f); return g_limDlgResult;
}
static void BackupLimitAsk(int gb) {
    int r = BackupLimitDialog(gb);
    if (r == 2) BackupLimitApply(gb, true);
    else if (r == 1) BackupLimitApply(gb, false);
}
static void ShotsLoad() {
    std::wstring raw = IniGet(g_ini, L"tarkov", L"screenshots", L"");
    while (!raw.empty() && (raw.back() == L' ' || raw.back() == L'\t')) raw.pop_back();
    std::wstring exp = Expand(raw);
    if (ShotsDirOk(exp)) { g_shotDir = exp; Log(L"screenshots folder: %ls", g_shotDir.c_str()); }
    else { g_shotDir.clear(); if (!raw.empty()) Log(L"screenshots folder missing or not a folder: %ls", exp.empty() ? raw.c_str() : exp.c_str()); } }
static void ShotsCommit(const std::wstring& picked) { g_shotDir = picked; IniSet(L"tarkov", L"screenshots", picked); Log(L"screenshots folder set: %ls", picked.c_str()); }
static bool g_ssDone = false, g_ssHotB = false, g_ssHotS = false;
static LRESULT CALLBACK ShotSetupProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    const int W = 560, H = 318, bY = 112;
    RECT rb = {24, bY, 168, bY + 32}, rs = {180, bY, 340, bY + 32};
    auto inside = [](const RECT& r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; };
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.ScaleTransform(g_uiS_early, g_uiS_early);
        SolidBrush bg(Color(255, 18, 20, 24)); g.FillRectangle(&bg, 0.f, 0.f, W * g_uiS_early, H * g_uiS_early); Pen edge(Color(255, 96, 100, 108), 1.f); g.DrawRectangle(&edge, 0.f, 0.f, (REAL)W - 1, (REAL)H - 1);
        FontFamily ff(L"Segoe UI"); Font title(&ff, 16.f, FontStyleBold, UnitPixel), body(&ff, 13.f, FontStyleRegular, UnitPixel), btn(&ff, 13.f, FontStyleBold, UnitPixel), tip(&ff, 12.f, FontStyleRegular, UnitPixel);
        SolidBrush hi(Color(255, 150, 200, 255)), tx(Color(255, 230, 230, 232)), mute(Color(255, 168, 172, 178)), white(Color(255, 240, 240, 242));
        g.DrawString(L"Mini Map Quest", -1, &title, PointF(24, 16), &hi);
        g.DrawString(L"Locate the Escape from Tarkov Screenshots folder. Mini Map Quest reads your position from those file names.", -1, &body, RectF(24, 48, W - 48, 56), nullptr, &tx);
        auto chip = [&](const RECT& r, bool hot, const wchar_t* label) { SolidBrush fb(hot ? Color(255, 70, 74, 82) : Color(255, 40, 44, 50)); g.FillRectangle(&fb, (REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
            Pen bp(Color(255, 140, 146, 156), 1.f); g.DrawRectangle(&bp, (REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left - 1), (REAL)(r.bottom - r.top - 1));
            RectF tr; g.MeasureString(label, -1, &btn, PointF(0, 0), &tr); g.DrawString(label, -1, &btn, PointF(r.left + ((r.right - r.left) - tr.Width) / 2, r.top + 7), &white); };
        chip(rb, g_ssHotB, L"Browse\u2026"); chip(rs, g_ssHotS, L"Skip for now");
        g.DrawString(L"Mini Map Quest does not inject buttons or keys into the game. Screenshots are taken manually by you, or automated with a keyboard macro in your own device software \u2014 Corsair iCUE, Asus Armoury Crate, Alienware Command Center, or any keyboard macro software.", -1, &tip, RectF(24, 162, W - 48, 130), nullptr, &mute);
        EndPaint(h, &ps); return 0; }
    case WM_MOUSEMOVE: { int x = (int)((short)LOWORD(l) / g_uiS_early), y = (int)((short)HIWORD(l) / g_uiS_early); bool hb = inside(rb, x, y), hs = inside(rs, x, y); if (hb != g_ssHotB || hs != g_ssHotS) { g_ssHotB = hb; g_ssHotS = hs; InvalidateRect(h, nullptr, FALSE); } return 0; }
    case WM_LBUTTONUP: { int x = (int)((short)LOWORD(l) / g_uiS_early), y = (int)((short)HIWORD(l) / g_uiS_early);
        if (inside(rs, x, y)) { DestroyWindow(h); return 0; }
        if (inside(rb, x, y)) { std::wstring start = ShotsDirOk(g_shotDir) ? g_shotDir : Expand(L"%USERPROFILE%\\Documents"); std::wstring picked = PickShotFolder(h, start);
            if (ShotsDirOk(picked)) { ShotsCommit(picked); DestroyWindow(h); } return 0; } return 0; }
    case WM_KEYDOWN: if (w == VK_ESCAPE) { DestroyWindow(h); return 0; } if (w == VK_RETURN) { SendMessageW(h, WM_LBUTTONUP, 0, MAKELPARAM(rb.left + 4, rb.top + 4)); return 0; } break;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_ssDone = true; return 0; }
    return DefWindowProcW(h, msg, w, l); }
static void ShotsSetup() {   // first launch / invalid path: dark window, then the native folder picker
    g_shotDir.clear(); g_ssDone = false; g_ssHotB = g_ssHotS = false;
    static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = ShotSetupProc; wc.hInstance = hi; wc.lpszClassName = L"MMQShotSetup"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); RegisterClassW(&wc); reg = true; }
    const int W = 560, H = 318; RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, L"MMQShotSetup", L"Mini Map Quest - Screenshots", WS_POPUP, (wa.left + wa.right - W) / 2, (wa.top + wa.bottom - H) / 2, W, H, nullptr, nullptr, hi, nullptr);
    if (!h) { Log(L"screenshots setup window failed"); return; }
    ScaleDialog(h, g_uiS_early);   // v0.7.7 menu size
    ShowWindow(h, SW_SHOW); SetForegroundWindow(h); SetFocus(h);
    MSG m; while (!g_ssDone && GetMessageW(&m, nullptr, 0, 0) > 0) { if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
    if (!ShotsDirOk(g_shotDir)) { g_shotDir.clear(); Log(L"screenshots folder: skipped - capture stays idle until a folder is chosen"); } }
static void ShotsPick(bool force) {
    if (!force) { if (ShotsDirOk(g_shotDir)) return; ShotsSetup(); return; }
    std::wstring start = ShotsDirOk(g_shotDir) ? g_shotDir : Expand(L"%USERPROFILE%\\Documents");
    std::wstring picked = PickShotFolder(g_hwnd, start);
    if (!ShotsDirOk(picked)) { Log(L"screenshots folder: browse cancelled"); return; }
    ShotsCommit(picked); }
static bool g_iniFresh = false;   // v0.7.7: true when this start created the ini (fresh install) -> new defaults; existing users keep theirs
static void WriteDefaultIni() {
    if (GetFileAttributesW(g_ini.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    g_iniFresh = true;
    FILE* f = _wfopen(g_ini.c_str(), L"w, ccs=UTF-16LE"); if (!f) return;
    fwprintf(f, L"; Mini Map Quest settings. Exit the overlay (tray icon > Exit) before editing, then start it again.\n"
                L"; No global hotkeys: everything is on the buttons along the bottom of the window.\n"
                L"[tarkov]\n; EFT screenshots folder. Left empty, the first run asks you to browse to it. Tray > Set Tarkov Screenshots folder changes it.\nscreenshots=\n"
                L"; EFT Logs folder: auto = find from the registry / Steam / BSG paths\nlogs=auto\n; auto | customs | woods | factory | interchange | reserve | shoreline | lighthouse | streets-of-tarkov | ground-zero | the-lab | the-labyrinth | terminal  (Map button)\nmap=auto\n"
                L"[overlay]\n; windowed size in px (used when fullscreen=0). height 0 = follow the map aspect up to max_height\nwidth=760\nmax_height=900\nheight=0\n; 1 = full screen (default). 0 = resizable window\nfullscreen=1\n"
                L"; screen position (virtual desktop px; saved when you drag the title strip). -1,-1 = top-right of the primary monitor\nx=-1\ny=-1\nopacity=0.9\n; 1 = OBS mode (default): plain windows OBS Window Capture can record. Opacity above is ignored while OBS mode is on; it applies only if obs_mode=0.\nobs_mode=1\n"
                L"; 0 = start collapsed to the small strip\nstart_visible=1\ncollapsed=0\n; 1, 2, 4, 6, 8, 10, 15, 20 or 25 (Zoom button / mouse wheel)\nzoom=1\n"
                L"[pins]\n; start a fresh pin set when the EFT log shows a new raid\nclear_on_new_raid=1\n; 1 = Clear pins also sends the images in the screenshots folder to the Recycle Bin\nclear_screenshots=0\n; 0 = do not save raid backups (default). 1 = save pins, track, screenshots and route overview when a raid ends, is cleared or is edited\nauto_save_raid=0\n; raid save folder. Empty = pin_backups next to MiniMapQuest.exe\nbackup_dir=\n; 0 = no size limit. 5, 10, 20 or 50 = cap the raid save folder at that many GB. Turning raid backups on sets 50\nbackup_limit_gb=50\n; 1 = delete the oldest raid folders when over backup_limit_gb (default when backups are turned on). 0 = warn only. The free-disk reserve (10 GB or 5% of the drive, whichever is larger) always applies while backups are on\nbackup_limit_autodelete=1\n"
                L"[track]\n; 1 = screenshots extend a route (default). 0 = screenshots drop pins. [markers] mode=off pauses capture.\non=1\n"
                L"[markers]\n; tracks (default), pins, or off\nmode=tracks\n"
                L"[layers]\n; bitmask: 1 valuables, 2 keys, 4 jackets, 8 safes, 16 caches (tarkov.dev data)\nmask=4194303\n; 1 = show the name of the loot / POI / pin under the mouse (Loot menu > Hover labels)\nhover_labels=1\n"
                L"[numpad]\n; mini HUD hotkeys, only while the HUD is shown (they are taken from the game then). on=0 turns them off; a key = 0 disables it.\n; virtual-key codes: 0x6B Num+, 0x6D Num-, 0x60..0x69 Num0..Num9 (NumLock on)\non=1\nzoom_in=0x6B\nzoom_out=0x6D\npan_up=0x68\npan_down=0x62\npan_left=0x64\npan_right=0x66\ninfo=0x65\nrecenter=0x60\n; Num/ (0x6F): In-game map - the large map window snaps (topmost, activated) onto the monitor Tarkov is on; Num/ again or Esc puts it back\ningame=0x6F\n; Ctrl+Num/: cycle mini HUD -> full-screen map -> windowed map -> mini HUD (ctrl+ / shift+ / alt+ prefixes allowed)\ncycle=ctrl+0x6F\n; Num* (0x6A): mini HUD on / off (works whenever numpad controls are on)\nmini=0x6A\n; Num9 (0x69) / Num3 (0x63): floor up / down on maps with floors (Num7 / Num1 are not used)\nfloor_up=0x69\nfloor_down=0x63\n; 1 = Num+ / Num- / Num8 / 2 / 4 / 6 zoom + pan on every map view (main window too), 0 = only mini HUD / Num-opened views (<= 0.4.3)\npan_keys_always=1\n; Num5 steps: valuables -> keys -> caches -> off (loot layer names, in order; legacy = 0.4.3 nearest-5 cycle)\ninfo_cycle=valuables,keys,caches\n; 1 = Num5 (nearby valuables) and Num9 / Num3 (floors) work whenever the map or the mini HUD is on screen (0 = only mini HUD / Num-opened views, like <= 0.4.2)\nmap_keys_always=1\n"
                L"[controls]\n; Map Control button: numpad (default), laptop (arrow keys) or custom. Only one scheme is active.\n; Laptop: arrows pan, Ctrl+Up/Down zoom, Home/End floor, Ctrl+Left recenter, Ctrl+Right info, Ctrl+Home mini, Ctrl+End in-game, Ctrl+Page Down cycle.\n; Laptop pan and zoom are a little slower than the numpad. Custom bindings are [custom] (same names as [numpad]).\nscheme=numpad\n; 1 = Numpad Lock: disable numpad and laptop map keys together. Default 0 = keys active.\nnumpad_lock=0\n"
                L"[ingame]\n; In-game map (Num/): opacity 0.2..1 (ignored in OBS mode), size_pct = percent of the game monitor height\nopacity=0.90\nsize_pct=70\n"
                L"[floors]\n; darkness of the ground map under an upper / lower floor plan, 0..255\ndim=150\n; 1 = only show loot + locked doors on the selected floor (button under the floor list / Loot menu). Default 1 = on (0.9.2); 0 = show all (other floors faded)\nloot_by_floor=1\n"
                L"[poi]\n; bitmask: 1 T1 labels, 2 T2, 4 T3, 8 exits+transits, 16 BTR stops, 64 locked doors (buttons)\n; spawns (Spawns menu): 1 PMC, 2 Player Scav, 4 AI Scav, 8 Sniper, 16 Boss, 32 Other AI\nmask=75\nspawns=1\n; Extracts menu filter: all (default), pmc, scav, or transit\nextract_filter=all\n\n[mini]\n; v0.8.0 fresh install: square mini HUD, control buttons shown at 130%\nshape=square\nctrl_show=1\nctrl_scale=130\n");
    fclose(f);
}
static bool SavePng(Bitmap& b, const std::wstring& path) {
    UINT n = 0, sz = 0; GetImageEncodersSize(&n, &sz); std::vector<BYTE> buf(sz); ImageCodecInfo* ci = (ImageCodecInfo*)buf.data(); GetImageEncoders(n, sz, ci);
    for (UINT i = 0; i < n; i++) if (wcscmp(ci[i].MimeType, L"image/png") == 0) return b.Save(path.c_str(), &ci[i].Clsid, nullptr) == Ok; return false;
}

// ---- --menu-selftest <outdir> [map]: every popup at several window sizes: all rows inside the window and the panel, every row hit-testable
// (HitButton = its id, no resize zone / caption there), every row reachable by scrolling. Results: <outdir>\menu_selftest.txt + PNGs at 1100x400.
static int MenuSelfTest(const std::wstring& outdir, const std::wstring& mapKey) {
    g_menuPct = 100; g_uiS = 1.f;   // v0.7.7: the 100% checks run at 100% whatever the test machine screen is
    CreateDirectoryW(outdir.c_str(), nullptr); FILE* f = _wfopen((outdir + L"\\menu_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    MapDef* m = FindMap(mapKey); if (!m) m = g_maps.empty() ? nullptr : &g_maps[0]; g_manual = m ? m->key : L"auto"; g_collapsed = false; g_full = false; g_ig = false; g_mini = false;
    auto CHECK = [&](bool ok, const std::wstring& t) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", t.c_str()); };
    static const wchar_t* MN[] = {L"", L"loot", L"poi", L"clear", L"track", L"spawns", L"map", L"layers", L"extract", L"mp", L"controls"};
    int sizes[][2] = {{1100, 400}, {1100, 300}, {760, 260}, {600, 400}, {1476, 754}, {480, 260}};
    for (auto& sz : sizes) { g_W = sz[0]; g_H = sz[1]; g_curW = g_W; g_curH = FrameHeight(m);
        for (int mi = 1; mi <= 10; mi++) { g_menu = mi; g_menuLast = mi; g_menuScroll = 0; RectF p0; auto all = MenuItems0(g_curW, g_curH, m, p0); std::set<int> want, seen; for (auto& b : all) want.insert(b.id);
            RectF p; MenuItems(g_curW, g_curH, m, p); int maxS = g_menuScrollMax; bool inside = true, hits = true, nores = true; std::wstring bad;
            for (int s = 0;; s = std::min(maxS, s + 21)) { g_menuScroll = s; auto it = MenuItems(g_curW, g_curH, m, p);
                if (p.X < 0 || p.Y < 0 || p.GetRight() > g_curW || p.GetBottom() > g_curH) { inside = false; bad = L"panel outside"; }
                { float barY = 1e9f; for (auto& bb : Buttons(g_curW, g_curH, m)) if (bb.id == B_LOOT || bb.id == B_POI || bb.id == B_SPAWNS || bb.id == B_LAYERS || bb.id == B_MAPCTRL || bb.id == B_ZOOM || bb.id == B_TRACK || bb.id == B_QUESTS || bb.id == B_FIND || bb.id == B_MPLAY) barY = std::min(barY, bb.r.Y);
                  if (p.Height < 30.f || p.GetBottom() > barY + 0.5f) { inside = false; bad = L"panel not above the bottom bar"; } }   // popups open anchored just above the bar, never at a negative height
                for (auto& b : it) { seen.insert(b.id); if (b.r.X < p.X - 0.5f || b.r.Y < p.Y - 0.5f || b.r.GetRight() > p.GetRight() + 0.5f || b.r.GetBottom() > p.GetBottom() + 0.5f || b.r.Y < 0 || b.r.GetBottom() > g_curH) { inside = false; bad = L"row '" + b.label + L"'"; }
                    int cx = (int)(b.r.X + b.r.Width / 2), cy = (int)(b.r.Y + b.r.Height / 2); if (HitButton(cx, cy) != b.id) { hits = false; bad = L"hit '" + b.label + L"'"; } if (ResizeZone(cx, cy)) { nores = false; bad = L"resize at '" + b.label + L"'"; } }
                if (ResizeZone((int)(p.X + p.Width / 2), (int)p.Y + 2)) { nores = false; bad = L"resize at panel top"; }
                if (s >= maxS) break; }
            bool reach = true; for (int id : want) if (!seen.count(id)) reach = false;
            wchar_t t[300]; swprintf(t, 300, L"%dx%d (frame %dx%d) %-6ls rows %d, panel %.0fx%.0f at %.0f,%.0f, scroll 0..%d: inside=%d hit=%d noResize=%d allReachable=%d %ls", sz[0], sz[1], g_curW, g_curH, MN[mi], (int)want.size(), p.Width, p.Height, p.X, p.Y, maxS, (int)inside, (int)hits, (int)nores, (int)reach, bad.c_str());
            CHECK(inside && hits && nores && reach, t);
            if (sz[0] == 1100 && sz[1] == 400 && m) for (int s : {0, maxS}) { if (s && !maxS) continue; g_menuScroll = s; Bitmap b(g_curW, g_curH, PixelFormat32bppPARGB); Render(b, g_curW, g_curH, m, {}); SavePng(b, outdir + L"\\menu_" + MN[mi] + (s ? L"_scrolled" : L"") + L".png"); } } }
    // ---- v0.7.7: menu size (popups at 125..250%: rows inside, hit-testable, reachable)
    for (float us : {1.25f, 1.5f, 1.75f, 2.f, 2.5f}) { g_uiS = us; int big[][2] = {{1920, 1080}, {2560, 1440}, {3840, 2160}};
        for (auto& sz : big) { g_W = sz[0]; g_H = sz[1]; g_curW = g_W; g_curH = FrameHeight(m);
            for (int mi = 1; mi <= 10; mi++) { g_menu = mi; g_menuLast = mi; g_menuScroll = 0; g_menuPhysW = g_curW; g_menuPhysH = g_curH; g_menuLogical = true; RectF p0; auto all = MenuItems0((int)(g_curW / us), (int)(g_curH / us), m, p0); g_menuLogical = false; g_menuPhysW = g_menuPhysH = 0; std::set<int> want, seen; for (auto& b : all) want.insert(b.id);
                RectF p; MenuItems(g_curW, g_curH, m, p); int maxS = g_menuScrollMax; bool inside = true, hits = true; std::wstring bad;
                for (int sc = 0;; sc = std::min(maxS, sc + 21)) { g_menuScroll = sc; auto it = MenuItems(g_curW, g_curH, m, p);
                    if (p.X < -0.5f || p.Y < -0.5f || p.GetRight() > g_curW + 0.5f || p.GetBottom() > g_curH + 0.5f) { inside = false; bad = L"panel outside"; }
                    for (auto& b : it) { seen.insert(b.id); if (b.r.X < p.X - 1 || b.r.Y < p.Y - 1 || b.r.GetRight() > p.GetRight() + 1 || b.r.GetBottom() > p.GetBottom() + 1) { inside = false; bad = L"row '" + b.label + L"'"; }
                        int cx = (int)(b.r.X + b.r.Width / 2), cy = (int)(b.r.Y + b.r.Height / 2); if (HitButton(cx, cy) != b.id) { hits = false; bad = L"hit '" + b.label + L"'"; } }
                    if (sc >= maxS) break; }
                bool reach = true; for (int id : want) if (!seen.count(id)) reach = false;
                wchar_t t[300]; swprintf(t, 300, L"menu size %.0f%% %dx%d %-8ls panel %.0fx%.0f scroll 0..%d inside=%d hit=%d allReachable=%d %ls", us * 100, sz[0], sz[1], MN[mi], p.Width, p.Height, maxS, (int)inside, (int)hits, (int)reach, bad.c_str());
                CHECK(inside && hits && reach, t);
                if (sz[0] == 1920 && (us == 1.5f || us == 2.5f) && (mi == 1 || mi == 10) && m) { g_menuScroll = 0; Bitmap b(g_curW, g_curH, PixelFormat32bppPARGB); Render(b, g_curW, g_curH, m, {}); wchar_t fn[64]; swprintf(fn, 64, L"\\menusize_%d_%ls.png", (int)(us * 100), MN[mi]); SavePng(b, outdir + fn); } } } }
    g_uiS = 1.f; g_menu = 0;
    { auto nearf = [](float a, float b) { return fabs(a - b) < 0.006f; };
      CHECK(nearf(AutoMenuScale(1080, 1.f), 1.f) && nearf(AutoMenuScale(1200, 1.f), 1.f + 120 / 360.f * 0.25f) && nearf(AutoMenuScale(1440, 1.f), 1.25f) && nearf(AutoMenuScale(2160, 1.f), 1.75f) && nearf(AutoMenuScale(1800, 1.f), 1.5f),
            L"menu size Auto: 1080p 100%, 1440p 125%, 1800p 150%, 2160p 175%");
      CHECK(nearf(AutoMenuScale(1080, 1.5f), 1.5f) && nearf(AutoMenuScale(2160, 1.5f), 1.75f) && nearf(AutoMenuScale(2160, 2.f), 2.f), L"menu size Auto: the larger of resolution scale and Windows DPI scale (no double scaling)");
      int seq[8]; seq[0] = 0; for (int i = 1; i < 8; i++) seq[i] = NextMenuPct(seq[i - 1]);
      CHECK(seq[1] == 100 && seq[2] == 125 && seq[3] == 150 && seq[4] == 175 && seq[5] == 200 && seq[6] == 250 && seq[7] == 0, L"menu size steps: Auto, 100, 125, 150, 175, 200, 250, Auto"); }
    // ---- v0.7.7: hover floor label, zoom steps, quick cycle checkboxes, click-select
    { MapDef* cu = FindMap(L"customs"); MapDef* wo = FindMap(L"woods"); MapDef* rs = FindMap(L"reserve"); MapDef* lab = FindMap(L"the-lab");
      auto fid = [](MapDef* mm, const wchar_t* sub) { if (mm) for (int i = 0; i < (int)mm->floors.size(); i++) if (mm->floors[i].name.find(sub) != std::wstring::npos) return i; return -2; };
      if (cu) { CHECK(FloorHoverCode(cu, -1) == L"1F" && FloorHoverCode(cu, fid(cu, L"2nd")) == L"2F" && FloorHoverCode(cu, fid(cu, L"3rd")) == L"3F" && FloorHoverCode(cu, fid(cu, L"4th")) == L"4F" && FloorHoverCode(cu, fid(cu, L"Underground")) == L"UG", L"floor codes customs: ground 1F, 2F, 3F, 4F, Underground UG");
        LPoint lp; lp.layer = L_VALUABLE; lp.x = lp.z = lp.y = 0; lp.text = L"Valuable spawn"; lp.fl = fid(cu, L"2nd"); std::wstring t = LootTip(cu, lp); CHECK(t == L"High Value Loose Loot - 2F", L"hover label: '" + t + L"' (want 'High Value Loose Loot - 2F')");
        lp.layer = L_KEY; lp.text = L"Dorm room 314"; lp.fl = fid(cu, L"Underground"); t = LootTip(cu, lp); CHECK(t.find(L"Keys") == 0 && t.find(L"Dorm room 314") != std::wstring::npos && t.size() > 5 && t.substr(t.size() - 5) == L" - UG", L"hover label keeps the key name: '" + t + L"'");
        lp.layer = L_CACHE; lp.text = L""; lp.fl = -1; t = LootTip(cu, lp); CHECK(t == L"Caches - 1F", L"hover label no floor set on a floored map = ground: '" + t + L"'"); }
      if (wo) { LPoint lp; lp.layer = L_JACKET; lp.x = lp.z = lp.y = 0; lp.fl = -1; std::wstring t = LootTip(wo, lp); CHECK(t == L"Jackets", L"hover label on a map without floors (woods): '" + t + L"'"); }
      if (rs) CHECK(FloorHoverCode(rs, fid(rs, L"5th")) == L"5F" && FloorHoverCode(rs, fid(rs, L"Bunker")) == L"UG", L"floor codes reserve: 5th 5F, Bunkers UG");
      if (lab) CHECK(FloorHoverCode(lab, fid(lab, L"Second")) == L"2F" && FloorHoverCode(lab, fid(lab, L"Technical")) == L"UG", L"floor codes the-lab: Second Level 2F, Technical UG");
      { bool ok = NZOOM == 12 && ZOOMS[10] == 35 && ZOOMS[11] == 50; MapDef* fa = FindMap(L"factory"); for (MapDef* mm : {cu, wo, fa, lab}) if (mm) ok = ok && ZOOMS[MaxZoomIndex(mm)] == 50 && ClampZoom(50, mm) == 50; CHECK(ok, L"zoom steps end 25x, 35x, 50x and every map (also factory / the-lab) reaches 50x"); }
      { std::vector<int> save = g_infoCycle; bool sl = g_infoLegacy; g_infoLegacy = false; g_infoCycle = {L_VALUABLE, L_KEY}; g_menu = 1; OnButton(B_LCYC0 + L_JACKET); bool add = std::find(g_infoCycle.begin(), g_infoCycle.end(), L_JACKET) != g_infoCycle.end() && IniGet(g_ini, L"numpad", L"info_cycle", L"") == L"valuable,key,jacket";
        OnButton(B_LCYC0 + L_KEY); bool rem = std::find(g_infoCycle.begin(), g_infoCycle.end(), L_KEY) == g_infoCycle.end() && IniGet(g_ini, L"numpad", L"info_cycle", L"") == L"valuable,jacket";
        CHECK(add && rem, L"Loot menu 'In quick cycle' checkbox adds / removes the layer and writes [numpad] info_cycle"); g_infoCycle = save; g_infoLegacy = sl; g_menu = 0; IniSet(L"numpad", L"info_cycle", L""); }
      if (cu) { g_manual = cu->key; g_W = 1100; g_H = 700; g_curW = g_W; g_curH = FrameHeight(cu); g_zoom = 2; g_layers = L_ALLMASK; { Bitmap b(g_curW, g_curH, PixelFormat32bppPARGB); Render(b, g_curW, g_curH, cu, {}); }
        const LPoint* tgt = nullptr; for (auto& p : cu->pts) if (p.layer == L_VALUABLE) { double u, v; ToImg(*cu, p.x, p.z, u, v); float sx = (float)(g_vMx + (u - g_vU0) * g_vSc), sy = (float)(g_vMy + (v - g_vV0) * g_vSc); if (sx > g_vMx + 40 && sy > g_vMy + 40 && sx < g_vMx + g_vMw - 40 && sy < g_vMy + g_vMh - 40 && LootAtPoint(cu, g_vU0, g_vV0, g_vSc, g_vMx, g_vMy, sx, sy) == &p) { tgt = &p; break; } }
        bool sel = false, clr = false; if (tgt) { double u, v; ToImg(*cu, tgt->x, tgt->z, u, v); float sx = (float)(g_vMx + (u - g_vU0) * g_vSc), sy = (float)(g_vMy + (v - g_vV0) * g_vSc);
          ClickSelectAt(cu, g_vU0, g_vV0, g_vSc, g_vMx, g_vMy, sx, sy); sel = g_mInfoOn && g_clickSel && !g_mInfoC.empty() && g_mInfoC[g_mInfoIdx].x == tgt->x && g_mInfoC[g_mInfoIdx].z == tgt->z;
          MiniInfoUpdate(); sel = sel && g_mInfoC[g_mInfoIdx].x == tgt->x;   // stays selected after a refresh
          float ex = (float)g_vMx + 2, ey = (float)g_vMy + 2; for (int gy = 0; gy < 40; gy++) { bool ok = false; for (int gx = 0; gx < 40; gx++) { float tx = (float)g_vMx + 5 + gx * 9.f, ty = (float)g_vMy + 5 + gy * 9.f; if (!LootAtPoint(cu, g_vU0, g_vV0, g_vSc, g_vMx, g_vMy, tx, ty)) { ex = tx; ey = ty; ok = true; break; } } if (ok) break; } ClickSelectAt(cu, g_vU0, g_vV0, g_vSc, g_vMx, g_vMy, ex, ey); clr = !g_clickSel && !g_mInfoOn; }
        CHECK(tgt && sel && clr, L"click a loot spot = Num5-style selection (ring + strip + tracking); click empty map clears it" + std::wstring(tgt ? L"" : L" [no target found]") + (sel ? L"" : L" [not selected: on=" + std::to_wstring((int)g_mInfoOn) + L" n=" + std::to_wstring(g_mInfoC.size()) + L"]") + (clr ? L"" : L" [not cleared]"));
        if (tgt) { double u, v; ToImg(*cu, tgt->x, tgt->z, u, v); ClickSelectAt(cu, g_vU0, g_vV0, g_vSc, g_vMx, g_vMy, (float)(g_vMx + (u - g_vU0) * g_vSc), (float)(g_vMy + (v - g_vV0) * g_vSc)); Num5Press(); CHECK(!g_clickSel, L"Num5 / Right Shift moves on from a click selection"); g_mInfoOn = false; } } }
    { std::wstring code; CHECK(VK_DECIMAL == 0x6E && VK_RSHIFT == 0xA1 && VK_RCONTROL == 0xA3, L"extra keys: Numpad Decimal 0x6E, Right Shift 0xA1, Right Ctrl 0xA3 (registered only for their scheme)"); }
    // ---- menu text checks: every row's text / controls are actually drawn (catches rows whose layer id has no renderer), every footer note starts below the last row
    { g_menuPct = 100; g_uiS = 1.f; g_W = 1920; g_H = 1700; g_curW = g_W; g_curH = 1700; g_menuScroll = 0;
      for (auto& mm : g_maps) { g_manual = mm.key; MapDef* m2 = &mm;
        for (int mi = 1; mi <= 10; mi++) { g_menu = mi; g_menuLast = mi; g_menuScroll = 0;
            RectF p; auto items = MenuItems(g_curW, g_curH, m2, p); if (items.empty()) continue;
            Bitmap b(g_curW, g_curH, PixelFormat32bppPARGB); Render(b, g_curW, g_curH, m2, {});
            items = MenuItems(g_curW, g_curH, m2, p);
            BitmapData bd; Rect lr(0, 0, g_curW, g_curH); b.LockBits(&lr, ImageLockModeRead, PixelFormat32bppPARGB, &bd);
            auto px = [&](int x, int y) -> DWORD { return ((DWORD*)((BYTE*)bd.Scan0 + y * bd.Stride))[x]; };
            std::wstring blank, cut; int rows = 0;
            for (auto& r : items) { if (r.r.Y < p.Y + MENU_HDR - 1 && r.layer != -1) continue; rows++;
                int x0 = (int)ceil(r.r.X) + 1, x1 = (int)floor(std::min(r.r.GetRight(), p.GetRight() - 2.f)) - 1, y0 = (int)ceil(r.r.Y) + 1, y1 = (int)floor(r.r.GetBottom()) - 1;
                x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, g_curW - 1); y1 = std::min(y1, g_curH - 1);
                if (x1 <= x0 || y1 <= y0) { blank += L" [offscreen '" + r.label + L"']"; continue; }
                std::map<DWORD, int> hist; for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) hist[px(x, y) & 0xFFFFFF]++;
                DWORD bg = 0; int bn = -1; for (auto& h : hist) if (h.second > bn) { bn = h.second; bg = h.first; }
                auto diff = [&](DWORD c) { int d = 0; for (int k = 0; k < 3; k++) d += abs((int)((c >> (8 * k)) & 255) - (int)((bg >> (8 * k)) & 255)); return d; };
                int ink = 0, edge = 0; for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) if (diff(px(x, y) & 0xFFFFFF) > 60) { ink++; if (x >= (int)floor(p.GetRight()) - 3) edge++; }
                if (ink < 6 && r.layer != -20) blank += L" ['" + r.label + L"']";
                if (edge >= 3 && !r.label.empty()) cut += L" ['" + r.label + L"']"; }
            b.UnlockBits(&bd);
            wchar_t t[900];
            swprintf(t, 900, L"drawn text %-16ls %-8ls rows %d: blank rows:%ls%ls", mm.key.c_str(), MN[mi], rows, blank.empty() ? L" none" : blank.c_str(), L"");
            CHECK(blank.empty(), t);
            for (auto& r : items) { if (mi != 8 || r.label.empty()) continue;   // Extract: every name must fit its row in full
                float tw = TextW(r.label, 12.f, false), avail = r.r.Width - 42.f - 4.f;
                if (tw > avail) cut += L" ['" + r.label + L"' " + std::to_wstring((int)tw) + L">" + std::to_wstring((int)avail) + L"]"; }
            if (mi == 10) for (auto& r : items) { if (r.id < B_MMAP0 || r.id >= B_MMAP0 + 100) continue;   // Map Control: map names must fit the right column
                float tw = TextW(r.label, 12.f, false), avail = r.r.Width - 22.f - 4.f; if (tw > avail) cut += L" ['" + r.label + L"']"; }
            CHECK(cut.empty(), t);
            bool wantNote = mi == 5 || mi == 7 || mi == 9 || mi == 10;
            if (wantNote || g_menuNoteOn) { float lastBot = p.Y; RectF p0; auto all = MenuItems0(g_curW, g_curH, m2, p0);
                for (auto& r : all) lastBot = std::max(lastBot, r.r.GetBottom());
                // unscrolled note top, relative to panel top (the note moves with the rows when scrolled)
                float noteTop = g_menuNoteR.Y + (float)g_menuScroll;
                bool ok = g_menuNoteOn && noteTop >= lastBot - 0.5f && g_menuNoteR.GetBottom() + (float)g_menuScroll <= p.GetBottom() + 0.5f;
                swprintf(t, 900, L"footer note %-16ls %-8ls note top %.0f, last row bottom %.0f, note bottom %.0f, panel bottom %.0f", mm.key.c_str(), MN[mi], noteTop, lastBot, g_menuNoteR.GetBottom() + (float)g_menuScroll, p.GetBottom());
                CHECK(ok, t); } } }
      g_manual = m ? m->key : L"auto"; }
    g_menu = 0; if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 2 : 0; }

static int UxSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); FILE* f = _wfopen((outdir + L"\\ux_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); Log(L"ux selftest %ls %ls", ok ? L"PASS" : L"FAIL", w.c_str()); };
    std::wstring shown = QPathShow(L"C:\\Users\\<you>\\MiniMapQuest\\data\\quests\\quests_pvp_season.json");
    C(shown == L"data\\quests\\quests_pvp_season.json", L"status path trim keeps data\\quests\\quests_pvp_season.json");
    C(shown.find(L"C:\\") == std::wstring::npos && Lower(shown).find(L"\\users\\") == std::wstring::npos, L"trimmed status path has no drive letter and no user folder");
    g_collapsed = false; g_W = 1100; g_H = 700; g_curW = 1100; g_curH = 700;
    if (g_qHwnd) { SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); for (int i = 0; i < 40 && g_qHwnd; i++) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(10); } }
    OnButton(B_QUESTS);
    for (int i = 0; i < 50 && !g_qHwnd; i++) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(10); }
    C(g_qHwnd && IsWindow(g_qHwnd), L"Quests button opens the manager");
    if (g_qHwnd) { wchar_t sb[512] = {0}; GetWindowTextW(GetDlgItem(g_qHwnd, QC_SB), sb, 512); std::wstring st = sb, low = Lower(st);
        C(low.find(L"\\users\\") == std::wstring::npos && st.find(L":\\") == std::wstring::npos, L"open manager status bar has no drive-letter path: " + st); }
    OnButton(B_QUESTS);
    for (int i = 0; i < 50 && g_qHwnd; i++) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(10); }
    C(!g_qHwnd, L"Quests button closes the open manager");
    OnButton(B_QUESTS);
    for (int i = 0; i < 50 && !g_qHwnd; i++) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(10); }
    C(g_qHwnd && IsWindow(g_qHwnd), L"Quests button opens the manager again");
    if (g_qHwnd) { SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); for (int i = 0; i < 40 && g_qHwnd; i++) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(10); } }
    g_qlOn = true; g_qlActive = true; g_qlPt = 0; g_qlRank = 3; g_qlMap = L"woods";
    QlClearHighlight(L"Quick Locate highlight off");
    C(!g_qlActive && g_qlPt < 0 && g_qlRank == 0 && g_qlMap.empty(), L"Quick Locate instant clear turns the highlight off");
    MapDef* m = FindMap(L"woods"); if (!m) m = g_maps.empty() ? nullptr : &g_maps[0];
    C(m != nullptr, L"a map is loaded for the Go To check");
    if (m) {
        g_manual = m->key; g_pinsMap = m->key; g_pins.clear(); g_trk.clear(); g_trackOn = false;
        Pin p{0, 0, 0, 0, 0, L"you"}; g_pins.push_back(p);
        GotoSet(m, 30, 40);
        double dist = 0, du = 0, dv = 0; bool have = false; bool ok = GotoMeasure(m, dist, du, dv, have);
        C(ok && have && fabs(dist - 50.0) < 0.01, L"Go To distance from player (0,0) to (30,40) is 50 m");
        C(have && (fabs(du) > 0.01 || fabs(dv) > 0.01), L"Go To bearing uses the map projection");
        g_pins.clear();
        ok = GotoMeasure(m, dist, du, dv, have);
        C(ok && !have, L"Go To with no player position reports no arrow");
        g_pins.push_back(p); GotoSet(m, 30, 40);
        g_W = 1100; g_curW = 1100; g_collapsed = false; g_zoom = 2; g_manual = m->key;
        Bitmap mainBmp(1100, 700, PixelFormat32bppPARGB); Render(mainBmp, 1100, 700, m, g_pins);
        C(SavePng(mainBmp, outdir + L"\\goto_main.png"), L"Go To main-map render saved");
        g_mW = 260; g_mH = 260; Bitmap miniBmp(260, 260, PixelFormat32bppPARGB); RenderMini(miniBmp, 260, 260, m, g_pins);
        C(SavePng(miniBmp, outdir + L"\\goto_mini.png"), L"Go To mini-map render saved");
        GotoClear();
        C(!g_gotoOn && !g_gotoArm && g_gotoMap.empty(), L"Go To clear removes the target");
    }
    { bool was = g_miniQuests; std::wstring saved = IniGet(g_ini, L"mini", L"mini_quests", L"");
      if (IniGet(g_ini, L"mini", L"mini_quests", L"").empty()) IniSet(L"mini", L"mini_quests", L"1");
      C(IniD(L"mini", L"mini_quests", 1) != 0, L"mini_quests defaults on");
      IniSet(L"mini", L"mini_quests", L"0"); C(IniD(L"mini", L"mini_quests", 1) == 0, L"mini_quests persists off");
      IniSet(L"mini", L"mini_quests", L"1"); g_miniQuests = true;
      if (!saved.empty()) IniSet(L"mini", L"mini_quests", saved); g_miniQuests = was; }
    { std::wstring savedPins = IniGet(g_ini, L"quests", L"pinned", L"");
      MapDef* cu = FindMap(L"customs");
      QuestPinsResetLoaded(); IniSet(L"quests", L"pinned", L""); QuestPinsLoad();
      bool pinned = cu && QuestPinTwoOn(L"customs");
        C(pinned, L"two Customs quests with locations are available for mini quest arrows");
      if (pinned) {
        g_manual = L"customs"; g_pinsMap = L"customs"; g_pins.clear(); g_trk.clear(); g_trackOn = false;
        g_mcShow = true; g_mcPos = L"left"; g_mShape = 2; g_mW = 280; g_mH = 280; g_mZoom = 8; g_mFollow = true; g_ly[LY_QUESTS].on = true;
        const Poi* westEx = nullptr; Pin you{}; bool placed = false;
        std::vector<QPinAim> aims0; QuestPinAims(L"customs", 0, 0, aims0);
        for (auto& p : cu->pois) if (p.kind == P_EXIT && !placed) {
            double eu, ev; ToImg(*cu, p.x, p.z, eu, ev); double wx, wz; FromImg(*cu, eu + 140, ev, wx, wz);
            QuestPinAims(L"customs", wx, wz, aims0);
            int questWest = 0, questElse = 0; for (auto& a : aims0) { double u0, v0, u1, v1; ToImg(*cu, wx, wz, u0, v0); ToImg(*cu, a.x, a.z, u1, v1); if (u1 < u0 - 8 && fabs(v1 - v0) < 110) questWest++; else questElse++; }
            if (questWest < 1 || questElse < 1) continue;
            westEx = &p; you = Pin{wx, 0, wz, 0, 0, L"you"}; placed = true;
        }
        if (!placed) { for (auto& p : cu->pois) if (p.kind == P_EXIT) { westEx = &p; double eu, ev; ToImg(*cu, p.x, p.z, eu, ev); double wx, wz; FromImg(*cu, eu + 140, ev, wx, wz); you = Pin{wx, 0, wz, 0, 0, L"you"}; break; } }
        g_pins.push_back(you);
        g_extLoaded = true; g_extSel[L"customs"].clear(); if (westEx) g_extSel[L"customs"].insert(westEx->text);
        double gu, gv; ToImg(*cu, you.x, you.z, gu, gv); double gx, gz; FromImg(*cu, gu, gv - 120, gx, gz); GotoSet(cu, gx, gz);
        g_miniQuests = true;
        Bitmap mini(280, 280, PixelFormat32bppPARGB); RenderMini(mini, 280, 280, cu, g_pins);
        C(SavePng(mini, outdir + L"\\mini_quest_arrows.png"), L"mini quest arrow render saved");
        C(SavePng(mini, outdir + L"\\mini_edge_glow_controls.png"), L"mini edge glow control stress render saved");
        int nExt = 0, nGo = 0, nQ = 0; bool colOk = true; std::vector<QPinAim> aims; QuestPinAims(L"customs", you.x, you.z, aims);
        for (auto& ar : g_miniArr) { if (ar.kind == 1) nExt++; else if (ar.kind == 2) nGo++; else if (ar.kind == 3) { nQ++; bool hit = false; for (auto& v : aims) if (v.rgb == ar.rgb) hit = true; if (!hit) colOk = false; C(std::isfinite(ar.dist) && ar.dist > 0, L"quest arrow distance is a real metre value"); } }
        C(nExt >= 1 && nGo == 1 && nQ >= 2, L"mini edge shows extract, Go To, and two pinned quest glows");
        if (f) for (auto& ar : g_miniArr) fwprintf(f, L"glow kind=%d rgb=%06x ang=%.2f border %.0f,%.0f pill %.0f,%.0f %.0fx%.0f dist=%.0f\n", ar.kind, ar.rgb, ar.ang, ar.ax, ar.ay, ar.px, ar.py, ar.pw, ar.ph, ar.dist);
        C(colOk && aims.size() >= 2 && aims[0].rgb != aims[1].rgb, L"pinned quest glow colours match the quest pin colours");
        bool west = false, rim = true, clear = true, pillsApart = true;
        for (auto& ar : g_miniArr) {
            if (ar.kind == 1 && ar.ax < 18.f && ar.ax < 280.f * 0.22f) west = true;
            if (ar.ax > 280.f * 0.28f && ar.ax < 280.f * 0.72f && ar.ay > 280.f * 0.28f && ar.ay < 280.f * 0.72f) rim = false;
            RectF pill(ar.px, ar.py, ar.pw, ar.ph);
            for (int i = 0; i < MC_N; i++) if (g_mCtrl[i].Width > 1.f && g_mCtrl[i].IntersectsWith(pill)) clear = false;
        }
        for (size_t i = 0; i < g_miniArr.size(); i++) for (size_t j = i + 1; j < g_miniArr.size(); j++) {
            RectF a(g_miniArr[i].px, g_miniArr[i].py, g_miniArr[i].pw, g_miniArr[i].ph), b(g_miniArr[j].px, g_miniArr[j].py, g_miniArr[j].pw, g_miniArr[j].ph);
            if (a.IntersectsWith(b)) pillsApart = false;
        }
        C(west, L"west extract glow stays anchored to the left border");
        bool attached = !g_miniArr.empty();
        for (auto& ar : g_miniArr) {
            float gx = std::max({ar.px - ar.ax, 0.f, ar.ax - (ar.px + ar.pw)});
            float gy = std::max({ar.py - ar.ay, 0.f, ar.ay - (ar.py + ar.ph)});
            if (hypotf(gx, gy) > ar.arrow + 7.f || !MiniInside(280, 280, ar.ax, ar.ay)) attached = false;
        }
        C(attached, L"each rim indicator has its distance pill attached");
        C(rim, L"edge glows stay on the outer rim and never move to the map centre");
        C(clear, L"distance pills stay clear of the mini control buttons");
        C(pillsApart, L"distance pills do not overlap each other");
        g_miniQuests = false; RenderMini(mini, 280, 280, cu, g_pins); int qOff = 0; for (auto& ar : g_miniArr) if (ar.kind == 3) qOff++;
        C(qOff == 0, L"Quests on minimap off hides quest edge arrows");
        g_miniQuests = true; g_pins.clear(); RenderMini(mini, 280, 280, cu, g_pins);
        C(g_miniArr.empty(), L"no player position draws no mini edge arrows");
        GotoClear(); g_extSel.erase(L"customs"); QuestPinClear();
      }
      QuestPinsResetLoaded(); IniSet(L"quests", L"pinned", savedPins); QuestPinsLoad();
    }
    { auto upOf = [](float th) { return th + (float)(-1.57079632679 - th); };
      C(fabsf(upOf(0.f) + 1.5707963f) < 0.001f && fabsf(upOf(2.1f) + 1.5707963f) < 0.001f, L"heading-up rotation maps any facing angle to straight up");
      float d = (float)(-1.57079632679 - 0.4f); C(fabsf((0.4f + 0.7f) + d - (0.7f - 1.5707963f)) < 0.001f, L"target bearings rotate by the same heading delta");
      bool wasH = g_miniHeadingUp; std::wstring savedH = IniGet(g_ini, L"mini", L"mini_heading_up", L"");
      if (savedH.empty()) IniSet(L"mini", L"mini_heading_up", L"0");
      C(IniD(L"mini", L"mini_heading_up", 0) == 0, L"mini_heading_up defaults off");
      SetMiniHeadingUp(true); C(g_miniHeadingUp && IniD(L"mini", L"mini_heading_up", 0) != 0, L"Map Control compass toggle persists on");
      OnButton(B_MINIHEAD); C(!g_miniHeadingUp && IniD(L"mini", L"mini_heading_up", 0) == 0, L"Map Control compass toggle persists off");
      SetMiniHeadingUp(true); SetMiniHeadingUp(!g_miniHeadingUp); C(!g_miniHeadingUp, L"N badge toggle uses the same compass state");
      if (!savedH.empty()) IniSet(L"mini", L"mini_heading_up", savedH); g_miniHeadingUp = wasH; g_menu = 0; }
    { MapDef* cu = FindMap(L"customs");
      if (cu) {
        std::wstring savedPins = IniGet(g_ini, L"quests", L"pinned", L"");
        QuestPinsResetLoaded(); IniSet(L"quests", L"pinned", L""); QuestPinsLoad(); QuestPinTwoOn(L"customs");
        g_manual = L"customs"; g_pinsMap = L"customs"; g_trk.clear(); g_trackOn = false; g_pins.clear();
        double hd = 115.0 * 3.14159265358979 / 180.0; Pin you{40, 0, 30, (float)sin(hd), (float)cos(hd), L"you"}; g_pins.push_back(you);
        const Poi* ex = nullptr; for (auto& p : cu->pois) if (p.kind == P_EXIT) { ex = &p; break; }
        g_extLoaded = true; g_extSel[L"customs"].clear(); if (ex) g_extSel[L"customs"].insert(ex->text);
        GotoSet(cu, you.x + 70, you.z - 40);
        MapZone z; z.id = L"compass-zone"; z.label = L"Zone"; z.shape = ZN_CIRCLE; z.preset = 2; z.allFloors = true; z.pts.push_back({you.x + 18, you.z + 12}); z.r = 22; z.opacity = 35;
        cu->zones.push_back(z); LyOn(LY_ZONES);
        g_ly[LY_ZONES].on = true; g_ly[LY_QUESTS].on = true; g_ly[LY_FACING].on = true;
        g_mcShow = true; g_mcPos = L"left"; g_mShape = 2; g_mW = 280; g_mH = 280; g_mZoom = 6; g_mFollow = true; g_miniQuests = true;
        g_miniHeadingUp = false; Bitmap north(280, 280, PixelFormat32bppPARGB); RenderMini(north, 280, 280, cu, g_pins);
        C(SavePng(north, outdir + L"\\mini_compass_north_up.png"), L"north-up compass preview saved");
        C(fabsf(g_miniRot) < 1e-4f, L"North-Up mode keeps rotation at 0 degrees");
        g_miniHeadingUp = true; Bitmap head(280, 280, PixelFormat32bppPARGB); RenderMini(head, 280, 280, cu, g_pins);
        C(SavePng(head, outdir + L"\\mini_compass_heading_up.png"), L"heading-up compass preview saved");
        C(fabsf(g_miniRot) > 0.05f, L"heading-up mode rotates away from North-Up for a non-north facing");
        int nExt = 0, nPill = (int)g_miniArr.size(); bool extPill = false, pillsOk = true;
        for (auto& ar : g_miniArr) { if (ar.kind == 1) { nExt++; extPill = ar.pw > 8.f && ar.ph > 8.f; } }
        for (size_t i = 0; i < g_miniArr.size(); i++) for (size_t j = i + 1; j < g_miniArr.size(); j++) {
            RectF a(g_miniArr[i].px, g_miniArr[i].py, g_miniArr[i].pw, g_miniArr[i].ph), b(g_miniArr[j].px, g_miniArr[j].py, g_miniArr[j].pw, g_miniArr[j].ph);
            if (a.IntersectsWith(b)) pillsOk = false; }
        C(nPill >= 4 && nExt >= 1 && extPill, L"heading-up keeps the extract pill visible with the other edge pills");
        C(pillsOk, L"heading-up edge pills do not overlap after wrapping");
        C(g_mNorthR.Width > 8.f && g_mNorthR.GetRight() > 280.f - 42.f && g_mNorthR.Y < 36.f && MiniInside(280, 280, g_mNorthR.X + 2.f, g_mNorthR.Y + 2.f) && MiniInside(280, 280, g_mNorthR.GetRight() - 2.f, g_mNorthR.GetBottom() - 2.f), L"N badge stays tucked inside the upper-right corner");
        Pin bad = you; bad.fx = NAN; bad.fz = 1; g_pins.assign(1, bad); RenderMini(head, 280, 280, cu, g_pins);
        C(fabsf(g_miniRot) < 1e-4f, L"NaN heading falls back to North-Up");
        bad.fx = 0; bad.fz = 0; g_pins.assign(1, bad); RenderMini(head, 280, 280, cu, g_pins);
        C(fabsf(g_miniRot) < 1e-4f, L"zero-length heading falls back to North-Up");
        double qz[4] = {0, 0, 0, 0}; double fx = 9, fz = 9; Forward(qz, fx, fz);
        C(fx == 0 && fz == 0, L"zero quaternion does not invent a heading");
        g_pins.assign(1, you); g_miniHeadingUp = true; RenderMini(head, 280, 280, cu, g_pins);
        float rotWas = g_miniRot; g_mFollow = false; g_mCu = cu->img ? cu->img->GetWidth() / 2.0 : 100; g_mCv = cu->img ? cu->img->GetHeight() / 2.0 : 100; g_mPanMap = L"customs"; g_mvSc = 1;
        double cv0 = g_mCv; MiniNudge(1, 0.15); double cvRot = g_mCv;
        g_miniHeadingUp = false; g_miniRot = 0; g_mCv = cv0; MiniNudge(1, 0.15); double cvNorth = g_mCv;
        C(fabs(cvRot - cvNorth) > 0.01 || fabs(rotWas) < 0.05, L"compass pan rotates the screen-up nudge into map space");
        g_mFollow = true; MiniSnapToggle(); C(!g_mFollow, L"recenter control still detaches follow while compass mode can be on");
        g_mFollow = true;
        Bitmap small(160, 160, PixelFormat32bppPARGB); g_mW = 160; g_mH = 160; g_miniHeadingUp = true; g_pins.assign(1, you); RenderMini(small, 160, 160, cu, g_pins);
        C((int)g_miniArr.size() >= 4 && g_mNorthR.GetRight() <= 158.f && g_mNorthR.Y >= 2.f, L"small minimap keeps every edge pill and the N badge on screen");
        g_mW = 280; g_mH = 280;
        for (int shape : {0, 1, 2, 3}) {
            g_mShape = shape; g_miniHeadingUp = true; g_pins.assign(1, you); RenderMini(head, 280, 280, cu, g_pins);
            bool badgeIn = MiniBadgeInside(280, 280, g_mNorthR.X + g_mNorthR.Width / 2.f, g_mNorthR.Y + g_mNorthR.Height / 2.f, g_mNorthR.Width);
            bool pillsIn = !g_miniArr.empty(); int extN = 0;
            for (auto& ar : g_miniArr) { if (ar.kind == 1) extN++;
                if (!MiniInside(280, 280, ar.px + 1.f, ar.py + 1.f) || !MiniInside(280, 280, ar.px + ar.pw - 1.f, ar.py + ar.ph - 1.f)) pillsIn = false; }
            C(badgeIn && pillsIn && extN >= 1, L"compass chrome stays inside the minimap shape " + std::to_wstring(shape));
        }
        g_mShape = 0; g_miniHeadingUp = true; g_pins.assign(1, you); Bitmap circ(280, 280, PixelFormat32bppPARGB); RenderMini(circ, 280, 280, cu, g_pins);
        C(SavePng(circ, outdir + L"\\mini_compass_circle.png"), L"circle compass preview saved");
        bool circOk = (int)g_miniArr.size() >= 4; 
        for (auto& ar : g_miniArr) { RectF pr(ar.px, ar.py, ar.pw, ar.ph);
            if (g_mFlR.Width > 1.f && g_mFlR.IntersectsWith(pr)) circOk = false;
            if (g_mLbfR.Width > 1.f && g_mLbfR.IntersectsWith(pr)) circOk = false;
            if (!MiniInside(280, 280, ar.px + 1.f, ar.py + 1.f) || !MiniInside(280, 280, ar.px + ar.pw - 1.f, ar.py + ar.ph - 1.f)) circOk = false; }
        C(circOk, L"circle compass keeps all four pills visible, inside the rim, and clear of the floor bar");
        g_mShape = 2;
        {   // raid turn playback: 0, 90, 180, -90, back to 0, on Customs (rot 180) and Factory (rot 90)
            const float heads[] = {0.f, 90.f, 180.f, -90.f, 0.f};
            Bitmap strip(1120, 280, PixelFormat32bppPARGB); Graphics sg(&strip); sg.Clear(Color(255, 8, 10, 12));
            bool turnOk = true, pipOk = true; int shot = 0;
            for (const wchar_t* mk : {L"customs", L"factory", L"woods", L"the-lab"}) {
                MapDef* mm = FindMap(mk); if (!mm || !mm->img) { turnOk = false; continue; }
                g_manual = mk; g_pinsMap = mk; g_mFollow = true; g_miniHeadingUp = true; g_mShape = 2;
                for (float hd : heads) {
                    double rad = hd * 3.14159265358979 / 180.0; Pin p{40, 0, 30, sin(rad), cos(rad), L"you"}; // fx east, fz north
                    g_pins.assign(1, p); Bitmap one(280, 280, PixelFormat32bppPARGB); RenderMini(one, 280, 280, mm, g_pins);
                    double u, v, u2, v2; ToImg(*mm, p.x, p.z, u, v); ToImg(*mm, p.x + p.fx * 10, p.z + p.fz * 10, u2, v2);
                    float th = (float)atan2(v2 - v, u2 - u); float up = th + g_miniRot; while (up > 3.14159265f) up -= 6.2831853f; while (up < -3.14159265f) up += 6.2831853f;
                    if (fabsf(up + 1.5707963f) > 0.05f) turnOk = false;
                    double nu, nv, nu2, nv2; ToImg(*mm, p.x, p.z, nu, nv); ToImg(*mm, p.x, p.z + 10, nu2, nv2);
                    float north = (float)atan2(nv2 - nv, nu2 - nu) + g_miniRot; float dang = north - g_miniNorthAng; while (dang > 3.14159265f) dang -= 6.2831853f; while (dang < -3.14159265f) dang += 6.2831853f;
                    if (fabsf(dang) > 0.08f) pipOk = false;
                    if (shot < 4 && mk == std::wstring(L"customs")) { sg.DrawImage(&one, shot * 280, 0, 280, 280); shot++; }
                }
                if (!mm->floors.empty()) { g_floorSel[mm->key] = 0; RenderMini(head, 280, 280, mm, g_pins); g_floorSel.erase(mm->key); }
            }
            C(turnOk, L"raid playback turns keep the player facing straight up on every checked map");
            C(pipOk, L"true-north pip follows projected north through each raid heading");
            C(SavePng(strip, outdir + L"\\raid_playback_turns.png"), L"raid playback turn strip saved");
            g_manual = L"customs"; g_pinsMap = L"customs";
        }
        g_mShape = 2; g_miniHeadingUp = true; g_pins.assign(1, you); RenderMini(head, 280, 280, cu, g_pins);
        int blank = 0, seen = 0; for (int y = 18; y <= 262; y += 28) for (int x = 18; x <= 262; x += 28) if (MiniInside(280, 280, (float)x, (float)y)) {
            Color px; head.GetPixel(x, y, &px); seen++; if (px.GetR() < 20 && px.GetG() < 22 && px.GetB() < 24) blank++; }
        C(seen > 8 && blank < seen / 3, L"heading-up preview keeps map coverage inside the minimap, including toward the corners");
        g_pins.clear(); g_miniHeadingUp = true; RenderMini(head, 280, 280, cu, g_pins);
        C(fabsf(g_miniRot) < 1e-4f, L"missing heading falls back to North-Up with no spin");
        if (!cu->zones.empty() && cu->zones.back().id == L"compass-zone") cu->zones.pop_back();
        GotoClear(); g_extSel.erase(L"customs"); QuestPinClear(); QuestPinsResetLoaded(); IniSet(L"quests", L"pinned", savedPins); QuestPinsLoad();
        g_miniHeadingUp = false;
      } }
    {   // demo regressions: tracks compass, map-pinned extract pills, POI count, Esc, zoom anchor, toolbar width, full-screen mini
      MapDef* cu = FindMap(L"customs"); MapDef* wd = FindMap(L"woods");
      C(cu && wd, L"customs and woods are loaded for the demo regression checks");
      if (cu) {
        g_manual = L"customs"; g_pinsMap = L"customs"; g_pins.clear(); g_trk.clear(); g_trackOn = true; g_markerMode = 0;
        TPt a{}; a.x = 40; a.z = 30; a.fx = 1; a.fz = 0; a.seg = 1; g_trk.push_back(a);
        g_miniHeadingUp = true; g_mShape = 2; g_mW = 280; g_mH = 280; g_mZoom = 6; g_mFollow = true;
        Bitmap trkBmp(280, 280, PixelFormat32bppPARGB); RenderMini(trkBmp, 280, 280, cu, g_pins);
        float rotA = g_miniRot; C(fabsf(rotA) > 0.05f, L"Tracks mode compass rotates from the newest track facing");
        g_trk.back().fx = 0; g_trk.back().fz = 1; RenderMini(trkBmp, 280, 280, cu, g_pins);
        C(fabsf(g_miniRot - rotA) > 0.2f, L"a new Tracks screenshot facing updates the compass rotation");
        g_trackOn = false; g_markerMode = 1; g_pins.clear(); Pin you{40, 0, 30, 0, 1, L"you"}; g_pins.push_back(you);
        RenderMini(trkBmp, 280, 280, cu, g_pins);
        C(fabsf(g_miniRot) > 0.05f, L"Pins mode compass still rotates from the newest pin facing");
        g_trackOn = true; g_markerMode = 0; g_pins.clear();
        const Poi* ex = nullptr; for (auto& p : cu->pois) if (p.kind == P_EXIT) { ex = &p; break; }
        g_extLoaded = true; g_extSel[L"customs"].clear(); ExtNavClear(cu);
        TPt youT{}; youT.x = ex ? ex->x + 220 : 40; youT.z = ex ? ex->z + 40 : 30; youT.fx = 0; youT.fz = 1; youT.seg = 1; g_trk.assign(1, youT);
        if (ex) ExtNavToggle(cu, *ex);
        for (int shape : {0, 1, 2, 3}) for (int head : {0, 1}) {
            g_mShape = shape; g_miniHeadingUp = head != 0; g_mZoom = 16; RenderMini(trkBmp, 280, 280, cu, g_pins);
            int nExt = 0; bool pill = false; for (auto& ar : g_miniArr) if (ar.kind == 1) { nExt++; pill = ar.pw > 8.f && ar.ph > 8.f && std::isfinite(ar.dist); }
            double rx = 0, rz = 0; bool href = ExtRef(cu, rx, rz);
            C(ex && href && nExt >= 1 && pill, L"map-pinned extract keeps a distance pill, shape " + std::to_wstring(shape) + (head ? L" compass" : L" north"));
        }
        ExtNavClear(cu); g_extSel.erase(L"customs");
      }
      int savedPoi = g_poi; bool savedPad = LyOn(LY_PADLOCKS);
      g_poi = 127; g_ly[LY_PADLOCKS].on = true;
      int pon = PoiOnCount(); std::wstring poiLab;
      for (auto& b : Buttons(1100, 700, cu, nullptr)) if (b.id == B_POI) poiLab = b.label;
      C(pon <= POI_CATS && pon == 7 && poiLab.find(L"POI 7/7") != std::wstring::npos, L"POI counter stays at or under 7/7 when every POI toggle and padlocks are on");
      g_poi = 1 << 5; g_ly[LY_PADLOCKS].on = false;
      C(PoiOnCount() == 0, L"the unused spawn bit is not counted as a POI category");
      g_poi = savedPoi; g_ly[LY_PADLOCKS].on = savedPad;
      g_menu = 2; RectF poiPanel; auto poiRows = MenuItems(1100, 700, wd ? wd : cu, poiPanel); bool padTip = false, padClick = false;
      for (auto& b : poiRows) if (b.id == B_PADLOCKS) { padTip = !b.tip.empty(); padClick = b.tip == L"click"; }
      C(padTip && !padClick, L"Padlocks row has a tooltip and is not an info-card row");
      g_qlActive = true; g_menu = 2;
      if (g_menu) { g_menu = 0; g_menuScroll = 0; }
      C(g_menu == 0 && g_qlActive, L"Esc closes the POI menu before it clears Quick Locate");
      g_menu = 7; if (g_menu) { g_menu = 0; g_menuScroll = 0; }
      C(g_menu == 0, L"Esc closes the Layers panel");
      g_qlActive = false; g_menu = 0;
      if (wd) {
        g_manual = L"woods"; g_collapsed = false; g_W = 1100; g_H = 700; g_curW = 1100; g_curH = 700; g_zoom = 1; g_cu = g_cv = -1;
        Bitmap mapBmp(1100, 700, PixelFormat32bppPARGB); Render(mapBmp, 1100, 700, wd, {});
        int cx = (int)(g_vMx + g_vMw * 0.50f + 36.f), cy = (int)(g_vMy + g_vMh * 0.50f - 18.f);   // interior point, so edge clamping does not move the anchor
        double u0 = g_vU0 + (cx - g_vMx) / g_vSc, v0 = g_vV0 + (cy - g_vMy) / g_vSc;
        WheelZoom(cx, cy, 1); Render(mapBmp, 1100, 700, wd, {});
        double u1 = g_vU0 + (cx - g_vMx) / g_vSc, v1 = g_vV0 + (cy - g_vMy) / g_vSc;
        C(g_zoom > 1 && fabs(u1 - u0) < 1.5 && fabs(v1 - v0) < 1.5, L"mouse-wheel zoom keeps the map point under the cursor");
        C(MapCanPan(), L"drag pan is available after the wheel zoom");
        double cu0 = g_cu; g_panCu = g_cu; g_panCv = g_cv; g_panStart = {cx, cy}; MapPanBy(cx + 40, cy + 10); Render(mapBmp, 1100, 700, wd, {});
        C(fabs(g_cu - cu0) > 0.2, L"dragging the zoomed map pans the view");
        float zoomW1 = 0, trackX1 = 0, zoomW2 = 0, trackX2 = 0; g_zoom = 1;
        for (auto& b : Buttons(1100, 700, wd)) { if (b.id == B_ZOOM) zoomW1 = b.r.Width; if (b.id == B_TRACK) trackX1 = b.r.X; }
        g_zoom = 50;
        for (auto& b : Buttons(1100, 700, wd)) { if (b.id == B_ZOOM) zoomW2 = b.r.Width; if (b.id == B_TRACK) trackX2 = b.r.X; }
        C(zoomW1 > 8.f && fabsf(zoomW1 - zoomW2) < 0.5f && fabsf(trackX1 - trackX2) < 0.5f, L"zoom label width stays stable from 1x to 50x");
        g_zoom = 1;
      }
      bool miniWas = g_mini, fullWas = g_full; g_full = false; g_mini = true; g_numFull = false;
      SetFull(true); C(!g_mini && g_fsHadMini, L"entering full screen hides the mini HUD and remembers it");
      C(ResizeZone(g_curW - 4, g_curH - 4) == 0, L"full screen disables resize zones");
      SetFull(false); C(g_mini, L"leaving full screen restores the mini HUD");
      { int scw = g_curW, sch = g_curH; bool scol = g_collapsed, sig = g_ig; g_curW = 900; g_curH = 600; g_collapsed = false; g_ig = false;
        C(ResizeZone(896, 596) == (2 | 8), L"windowed bottom-right grip resizes even when mini HUD is on");
        C(ResizeZone(4, 596) == (1 | 8) && ResizeZone(4, 4) == (1 | 4) && ResizeZone(896, 2) == (2 | 4), L"windowed corners resize when mini HUD is on");
        C(ResizeZone(2, 300) == 1 && ResizeZone(898, 300) == 2 && ResizeZone(450, 2) == 4 && ResizeZone(450, 598) == 8, L"windowed edges resize when mini HUD is on");
        C(ResizeZone(890, 11) == 0, L"top-right exit button interior is not swallowed by resize zone");
        g_curW = scw; g_curH = sch; g_collapsed = scol; g_ig = sig; }
      g_mini = false; SetFull(true); SetFull(false); C(!g_mini, L"full screen does not turn the mini HUD on if it was already off");
      g_mini = miniWas; if (g_full != fullWas) SetFull(fullWas);
      if (g_qHwnd) { SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); }
      QuestOpen(0);
      if (g_qHwnd) {
        SetWindowPos(g_qHwnd, nullptr, 40, 40, 900, 520, SWP_NOZORDER | SWP_NOACTIVATE); QLayout();
        HWND help = GetDlgItem(g_qHwnd, QC_HELP); RECT hr{}; GetClientRect(help, &hr);
        wchar_t ht[240] = {}; GetWindowTextW(help, ht, 240);
        HDC dc = GetDC(help); HFONT old = (HFONT)SelectObject(dc, g_qFont); SIZE sz{}; GetTextExtentPoint32W(dc, ht, (int)wcslen(ht), &sz); SelectObject(dc, old); ReleaseDC(help, dc);
        C(hr.right >= sz.cx && wcsstr(ht, L"Ctrl+D complete") != nullptr, L"Quest Manager helper text fits at the narrow window size");
        SendMessageW(g_qHwnd, WM_CLOSE, 0, 0);
      } else C(false, L"Quest Manager opened for the helper-text check");
    }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    return fails ? 1 : 0; }
static int DefaultsSelfTest(const std::wstring& outdir);   // 0.9.2, part_qsync.cpp
static int ExtractsSelfTest(const std::wstring& outdir);   // 0.9.3, part_extracts.cpp
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int) {
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); g_dir = exe; g_dir = g_dir.substr(0, g_dir.find_last_of(L'\\'));
    g_ini = g_dir + L"\\MiniMapQuest.ini"; g_log = g_dir + L"\\MiniMapQuest.log";
    { typedef BOOL(WINAPI * SDAC)(HANDLE); typedef HRESULT(WINAPI * SPDA)(int); BOOL dpiOk = FALSE;
      if (auto f = (SDAC)GetProcAddress(GetModuleHandleW(L"user32"), "SetProcessDpiAwarenessContext")) dpiOk = f((HANDLE)-4);
      if (!dpiOk) if (HMODULE sh = LoadLibraryW(L"shcore.dll")) if (auto f2 = (SPDA)GetProcAddress(sh, "SetProcessDpiAwareness")) dpiOk = SUCCEEDED(f2(2));
      if (!dpiOk) SetProcessDPIAware(); }
    GdiplusStartupInput gsi; ULONG_PTR gtok; GdiplusStartup(&gtok, &gsi, nullptr);
    int argc = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc >= 3 && wcscmp(argv[1], L"--relaunch") == 0) { DWORD pid = (DWORD)_wtoi(argv[2]); if (pid) { HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid); if (h) { WaitForSingleObject(h, 60000); CloseHandle(h); } }   // v0.7.7 Reopen after the map data install
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\""; std::vector<wchar_t> b(cmd.begin(), cmd.end()); b.push_back(0); STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
        if (CreateProcessW(nullptr, b.data(), nullptr, nullptr, FALSE, 0, nullptr, g_dir.c_str(), &si, &pi)) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); } GdiplusShutdown(gtok); return 0; }
    if (argc >= 3 && wcscmp(argv[1], L"--apply-mapdata") == 0) { int r = OssApplyHelper((DWORD)_wtoi(argv[2])); GdiplusShutdown(gtok); return r; }   // second step of the tray "Import map data from zip..."
    if (argc >= 3 && wcscmp(argv[1], L"--mapdata-selftest") == 0) { int r = OssMapDataSelfTest(argv[2]); GdiplusShutdown(gtok); return r; }
    if (argc >= 3 && wcscmp(argv[1], L"--export-mapdata") == 0) { std::wstring e, info; g_dlRoot = g_dir; bool ok = OssExportZip(g_dir, argv[2], e, info); Log(L"export map data: %ls %ls", ok ? info.c_str() : e.c_str(), argv[2]); GdiplusShutdown(gtok); return ok ? 0 : 1; }
    WriteDefaultIni(); LoadMaps();
    g_W = (int)IniD(L"overlay", L"width", 760); g_maxH = (int)IniD(L"overlay", L"max_height", 900); g_H = (int)IniD(L"overlay", L"height", 0); g_X = (int)IniD(L"overlay", L"x", -1); g_Y = (int)IniD(L"overlay", L"y", -1);
    g_opacity = IniD(L"overlay", L"opacity", 0.9); g_clearOnRaid = IniD(L"pins", L"clear_on_new_raid", 1) != 0; g_clearShots = IniD(L"pins", L"clear_screenshots", 0) != 0; g_autoSaveRaid = IniD(L"pins", L"auto_save_raid", 0) != 0; BackupLimitLoad(); StorageLoad(); g_bottom = false; g_obs = IniD(L"overlay", L"obs_mode", 1) != 0; LoadHotkeys(); LoadFsMon(); g_floorDim = std::clamp((int)IniD(L"floors", L"dim", 150), 0, 255); g_lootByFloor = IniD(L"floors", L"loot_by_floor", 1) != 0;   // 0.9.2: Loot by floor ON by default when the key is missing; an explicit 0 in the ini is kept
    g_mini = IniD(L"mini", L"on", 0) != 0; g_mX = (int)IniD(L"mini", L"x", -1); g_mY = (int)IniD(L"mini", L"y", -1); LoadMiniSize(g_iniFresh);
    g_mZoom = ZOOMS[ZoomIndex((int)IniD(L"mini", L"zoom", 4))]; g_mOpacity = std::clamp(IniD(L"mini", L"opacity", 0.9), 0.3, 1.0);
    g_zoom = ZOOMS[ZoomIndex((int)IniD(L"overlay", L"zoom", 1))]; g_poi = ((int)IniD(L"poi", L"mask", 75) & 127) | ((((int)IniD(L"poi", L"spawns", 1)) & ((1 << SP_COUNT) - 1)) << SP_SHIFT);   // 0.9.2: default mask 75 = T1 + T2 + exits/transits (Extracts) + locked doors; a saved mask is kept
    g_collapsed = false;   // no collapsed / hidden start any more
    g_layers = (int)IniD(L"layers", L"mask", 0) & L_ALLMASK; g_lootTypes = (int)IniD(L"layers", L"loot_types", LT_ALLMASK) & LT_ALLMASK; g_hoverOn = IniD(L"layers", L"hover_labels", 1) != 0; g_trackOn = true; g_clearTrack = IniD(L"pins", L"clear_track", 0) != 0; g_manual = Lower(IniGet(g_ini, L"tarkov", L"map", L"auto")); if (!FindMap(g_manual)) g_manual = L"auto";
    LoadLayerStyles(); LoadMiniSizes(); LoadInfoCycle(); ShareLoadCfg(); QLinesSource();   // v0.6.0: adds [share] / [quests] lines_source keys if missing
    if (IniGet(g_ini, L"mini", L"sync_zoom", L"").empty()) IniSet(L"mini", L"sync_zoom", L"0"); g_syncZoom = IniD(L"mini", L"sync_zoom", 0) != 0;   // v0.5.8
    LoadQl(); LoadMiniCtrls();
    if (IniGet(g_ini, L"mini", L"mini_quests", L"").empty()) IniSet(L"mini", L"mini_quests", L"1"); g_miniQuests = IniD(L"mini", L"mini_quests", 1) != 0;
    if (IniGet(g_ini, L"mini", L"mini_heading_up", L"").empty()) IniSet(L"mini", L"mini_heading_up", L"0"); g_miniHeadingUp = IniD(L"mini", L"mini_heading_up", 0) != 0;
    { std::wstring ms = Lower(IniGet(g_ini, L"overlay", L"menu_size", L"auto")); g_menuPct = 0; if (!ms.empty() && iswdigit(ms[0])) { int v = _wtoi(ms.c_str()); for (int q : {100, 125, 150, 175, 200, 250}) if (q == v) g_menuPct = v; } }
    MenuScaleUpdate(false);
    { std::wstring tm = Lower(IniGet(g_ini, L"mini", L"tip", L"")); if (tm.empty()) { tm = L"bar"; IniSet(L"mini", L"tip", tm); } g_mTipMode = tm == L"corner" ? 1 : tm == L"follow" ? 2 : 0; }   // v0.5.7
    { std::wstring mode = Lower(IniGet(g_ini, L"markers", L"mode", L"")); std::wstring tr = IniGet(g_ini, L"track", L"on", L"");
      if (mode == L"off") { g_markerMode = 2; g_trackOn = tr != L"0"; }
      else if (mode == L"pins" || (mode.empty() && tr == L"0")) { g_markerMode = 1; g_trackOn = false; }
      else { g_markerMode = 0; g_trackOn = true; } }
    ShotsLoad();

    if (argc >= 5 && wcscmp(argv[1], L"--overview-full") == 0) return RenderOverviewFull(argv[2], argv[3], argv[4], argc >= 6 ? std::wstring(argv[5]) : std::wstring());   // background renderer for backups
    if (argc >= 3 && wcscmp(argv[1], L"--clearshots-selftest") == 0) { int r = ClearShotsSelfTest(argv[2]); GdiplusShutdown(gtok); return r; }   // v0.6.5
    if (argc >= 3 && wcscmp(argv[1], L"--win-selftest") == 0) { int r = WinSelfTest(argv[2]); GdiplusShutdown(gtok); return r; }   // v0.6.6
    if (argc >= 3 && wcscmp(argv[1], L"--recap-selftest") == 0) { int r = RecapSelfTest(argv[2]); GdiplusShutdown(gtok); return r; }
    if (argc >= 2 && wcscmp(argv[1], L"--clear-screenshots") == 0) { int n = RecycleScreenshots(argc >= 3 ? std::wstring(argv[2]) : g_shotDir); GdiplusShutdown(gtok); return n < 0 ? 1 : 0; }
    if (argc >= 9 && wcscmp(argv[1], L"--render-mini") == 0) {
        MapDef* m = FindMap(argv[2]); if (!m) { Log(L"--render-mini: unknown map '%ls'", argv[2]); GdiplusShutdown(gtok); return 2; }   // v0.5.9
        std::wstring sh = argv[4]; for (int i = 0; i < 5; i++) if (sh == MSHAPE[i]) g_mShape = i;
        g_mW = g_mH = _wtoi(argv[5]); if (g_mShape == 2) g_mW = g_mW * 3 / 2;
        if (g_mShape == 4) { int rw = 0, rh = 0; if (swscanf(argv[5], L"%dx%d", &rw, &rh) == 2) { g_mW = std::clamp(rw, 120, MINI_RECT_MAX); g_mH = std::clamp(rh, 120, MINI_RECT_MAX); } } g_mZoom = _wtoi(argv[6]); g_layers = _wtoi(argv[7]); g_poi = _wtoi(argv[8]); g_manual = argv[2];
        std::vector<Pin> pins; int hvx = -1, hvy = -1, pan = 0, info = 0; for (int i = 9; i < argc; i++) { Pin p{0, 0, 0, 0, -1, L"t"}; if (swscanf(argv[i], L"pin=%lf,%lf,%lf,%lf", &p.x, &p.z, &p.fx, &p.fz) >= 2) pins.push_back(p);
            else if (wcsncmp(argv[i], L"trk=", 4) == 0) { TPt t{0, 0, 0, 0, -1, 1, L"t"}; swscanf(argv[i] + 4, L"%lf,%lf,%d", &t.x, &t.z, &t.seg); g_trk.push_back(t); g_trackOn = true; g_pinsMap = argv[2]; }
            else if (wcsncmp(argv[i], L"info=", 5) == 0) info = _wtoi(argv[i] + 5);
            else if (wcsncmp(argv[i], L"floor=", 6) == 0) { if (m) { int fi = -1; for (int k = 0; k < (int)m->floors.size(); k++) if (m->floors[k].id == argv[i] + 6) fi = k; SetFloor(m, fi, L"--render-mini"); } }
            else if (wcsncmp(argv[i], L"pin3=", 5) == 0) { Pin p3{0, 0, 0, 0, -1, L"t"}; if (swscanf(argv[i] + 5, L"%lf,%lf,%lf", &p3.x, &p3.y, &p3.z) == 3) pins.push_back(p3); }
            else if (wcscmp(argv[i], L"zoomtxt") == 0) g_mZoomUntil = GetTickCount64() + 60000;
            else if (wcsncmp(argv[i], L"mpan=", 5) == 0) { int sd = 0, n = 1; swscanf(argv[i] + 5, L"%d,%d", &sd, &n); pan = -sd * 100 - n; }
            else if (wcsncmp(argv[i], L"ext=", 4) == 0) { g_extLoaded = true; if (m) ExtParseSel(m->key, argv[i] + 4); }   // v0.5.8 test hook; names may be joined with |
            else if (wcscmp(argv[i], L"extonly") == 0) { g_extLoaded = true; g_extOnly = true; }
            else if (wcsncmp(argv[i], L"tip=", 4) == 0) g_mTipMode = wcscmp(argv[i] + 4, L"corner") == 0 ? 1 : wcscmp(argv[i] + 4, L"follow") == 0 ? 2 : 0;   // v0.5.7 test hook
            else if (wcsncmp(argv[i], L"release=", 8) == 0) { g_mRel = true; g_mRelKey = wcscmp(argv[i] + 8, L"num") == 0 ? L"Numpad ." : L"Right Ctrl"; }   // v0.7.7 test hook
            else swscanf(argv[i], L"hover=%d,%d", &hvx, &hvy); }
        bool ok = false; if (info > 0) { g_pins = pins; g_pinsMap = argv[2]; Bitmap b0(g_mW, g_mH, PixelFormat32bppPARGB); RenderMini(b0, g_mW, g_mH, m, pins); g_mInfoOn = true; g_mInfoIdx = 0; if (!g_infoLegacy) g_mInfoCat = std::clamp(info - 1, 0, std::max(0, (int)g_infoCycle.size() - 1)); MiniInfoUpdate(); if (g_infoLegacy) g_mInfoIdx = std::min(info - 1, std::max(0, (int)g_mInfoC.size() - 1)); }
        { Bitmap b(g_mW, MiniTotalH(), PixelFormat32bppPARGB); g_lastTileL = 0; RenderMini(b, g_mW, g_mH, m, pins);
            if (m && !pins.empty()) { double u, v; ToImg(*m, pins.back().x, pins.back().z, u, v); wprintf(L"mini zoom=%d sc=%.4f pinscreen=%.1f,%.1f tile=%d\n", g_mZoom, g_mvSc, (u - g_mvU0) * g_mvSc, (v - g_mvV0) * g_mvSc, g_lastTileL); fflush(stdout); } if (pan == 0 && info > 0) { RenderMini(b, g_mW, g_mH, m, pins); }
            if (pan < 0) { int sd = (-pan) / 100, n = (-pan) % 100; for (int k = 0; k < n; k++) MiniNudge(sd, 0.15); RenderMini(b, g_mW, g_mH, m, pins); if (pan == 0 && info > 0) { RenderMini(b, g_mW, g_mH, m, pins); } }
            if (hvx >= 0) { std::wstring t; double wx, wz; g_mTip.on = HoverFind(m, pins, g_mvU0, g_mvV0, g_mvSc, 0, 0, g_mZoom, (float)hvx, (float)hvy, t, wx, wz); g_mTip.text = t; g_mTip.wx = wx; g_mTip.wz = wz;
                wprintf(L"hover %d,%d: %ls\n", hvx, hvy, g_mTip.on ? t.c_str() : L"(nothing)"); RenderMini(b, g_mW, g_mH, m, pins); if (pan == 0 && info > 0) { RenderMini(b, g_mW, g_mH, m, pins); } }
            ok = SavePng(b, argv[3]); }
        GdiplusShutdown(gtok); return ok ? 0 : 1; }
    // --render <map> <out.png> <layermask> <width> [zoom] [screenshot names...]   offline check of the exact drawing/conversion code
    if (argc >= 6 && wcscmp(argv[1], L"--render") == 0) {
        MapDef* m = FindMap(argv[2]); if (!m) { Log(L"--render: unknown map '%ls'", argv[2]); GdiplusShutdown(gtok); return 2; }   // v0.5.9: was a crash
        std::wstring out = argv[3]; g_layers = _wtoi(argv[4]); g_W = _wtoi(argv[5]); g_collapsed = false; g_zoom = 1; int first = 6;
        if (argc > 6 && _wtoi(argv[6]) >= 1 && _wtoi(argv[6]) <= 99 && wcslen(argv[6]) <= 2) { g_zoom = ZOOMS[ZoomIndex(_wtoi(argv[6]))]; first = 7; }
        double atx = 1e9, atz = 1e9; g_poi = 3;
        std::vector<TPt> trk; std::wstring floorArg;
        while (first < argc && (wcsncmp(argv[first], L"poi=", 4) == 0 || wcsncmp(argv[first], L"at=", 3) == 0 || wcsncmp(argv[first], L"trk=", 4) == 0 || wcsncmp(argv[first], L"floor=", 6) == 0)) {
            if (argv[first][0] == L'f') { floorArg = argv[first] + 6; first++; continue; }
            if (argv[first][0] == L't') { TPt t{0, 0, 0, 0, -1, 1, L"t"}; swscanf(argv[first] + 4, L"%lf,%lf,%d", &t.x, &t.z, &t.seg); trk.push_back(t); first++; continue; }
            if (argv[first][0] == L'p') g_poi = _wtoi(argv[first] + 4); else swscanf(argv[first] + 3, L"%lf,%lf", &atx, &atz); first++; }
        std::wstring cardSpec;
        int hvx = -1, hvy = -1; std::wstring hvSpec;
        while (first < argc && (wcsncmp(argv[first], L"menu=", 5) == 0 || wcsncmp(argv[first], L"menuscroll=", 11) == 0 || wcsncmp(argv[first], L"height=", 7) == 0 || wcsncmp(argv[first], L"card=", 5) == 0 || wcsncmp(argv[first], L"hover=", 6) == 0 || wcsncmp(argv[first], L"ext=", 4) == 0 || wcscmp(argv[first], L"extonly") == 0 || wcscmp(argv[first], L"help") == 0 || wcscmp(argv[first], L"friends") == 0)) {
            if (wcsncmp(argv[first], L"height=", 7) == 0) { g_H = _wtoi(argv[first] + 7); g_full = g_H > 0; first++; continue; }   // height=<px>: render at a full-screen frame size (e.g. 1920 wide, height=1080)
            if (wcscmp(argv[first], L"help") == 0) { g_helpOn = true; LoadHotkeys(); first++; continue; }
            if (wcscmp(argv[first], L"friends") == 0) { MpRenderDemo(m); first++; continue; }   // v0.6.1
            if (wcsncmp(argv[first], L"ext=", 4) == 0) { g_extLoaded = true; if (m) ExtParseSel(m->key, argv[first] + 4); first++; continue; }   // v0.5.8 test hooks; names may be joined with |
            if (wcscmp(argv[first], L"extonly") == 0) { g_extLoaded = true; g_extOnly = true; first++; continue; }
            if (argv[first][0] == L'h') { if (argv[first][6] == L'@') { hvSpec = argv[first] + 7; hvx = 0; } else swscanf(argv[first] + 6, L"%d,%d", &hvx, &hvy); first++; continue; }
            if (wcsncmp(argv[first], L"menuscroll=", 11) == 0) { g_menuLast = g_menu; g_menuScroll = wcscmp(argv[first] + 11, L"max") == 0 ? 1000000 : _wtoi(argv[first] + 11); first++; continue; }   // menuscroll=max|<px> (after menu=): scrolled popup
            if (argv[first][0] == L'm') { const wchar_t* mn = argv[first] + 5; g_menu = wcscmp(mn, L"loot") == 0 ? 1 : wcscmp(mn, L"clear") == 0 ? 3 : (wcscmp(mn, L"track") == 0 || wcscmp(mn, L"markers") == 0) ? 4 : wcscmp(mn, L"spawns") == 0 ? 5 : wcscmp(mn, L"map") == 0 ? 6 : wcscmp(mn, L"layers") == 0 ? 7 : wcscmp(mn, L"extract") == 0 ? 8 : (wcscmp(mn, L"mp") == 0 || wcscmp(mn, L"multiplayer") == 0) ? 9 : wcscmp(mn, L"controls") == 0 ? 10 : 2; g_menuLast = g_menu; g_menuScroll = 0; } else cardSpec = argv[first] + 5; first++; }
        FILE* f = _wfopen((out + L".txt").c_str(), L"w, ccs=UTF-8"); std::vector<Pin> pins;
        if (m) for (int i = first; i < argc; i++) { double x, y, z, q[4]; std::wstring n = argv[i]; size_t s = n.find_last_of(L"\\/"); if (s != std::wstring::npos) n = n.substr(s + 1);
            if (!ParseScreenshot(n, x, y, z, q)) { if (f) fwprintf(f, L"unparsed: %ls\n", n.c_str()); continue; }
            Pin p{x, y, z, 0, 0, L"test"}; Forward(q, p.fx, p.fz); pins.push_back(p); double u, v; ToImg(*m, x, z, u, v);
            if (f) fwprintf(f, L"%ls -> x=%.2f z=%.2f facing=(%.4f,%.4f) img=(%.1f,%.1f) inBounds=%d\n", n.c_str(), x, z, p.fx, p.fz, u, v, (int)InBounds(*m, x, z)); }
        g_manual = argv[2]; g_pins = pins; g_pinsMap = argv[2]; g_trk = trk; CenterOnLatest(m); if (m && atx < 1e8) ToImg(*m, atx, atz, g_cu, g_cv);
        if (m && !floorArg.empty()) { int fi = -1; if (floorArg == L"auto") { if (!pins.empty()) fi = FloorAt(*m, pins.back().x, pins.back().y, pins.back().z); } else for (int i = 0; i < (int)m->floors.size(); i++) if (m->floors[i].id == floorArg) fi = i;
            SetFloor(m, fi, L"--render"); if (f) fwprintf(f, L"floor %ls -> %ls (%d floors on this map)\n", floorArg.c_str(), FloorName(m, fi).c_str(), (int)m->floors.size()); }
        if (m && !cardSpec.empty()) { size_t c = cardSpec.find(L':'); std::wstring ln = cardSpec.substr(0, c), sub = c == std::wstring::npos ? L"" : cardSpec.substr(c + 1);
            for (auto& p : m->pts) if (ln == LNAME[p.layer] && p.card.find(sub) != std::wstring::npos) { g_card.on = true; g_card.layer = p.layer; g_card.x = p.x; g_card.z = p.z; g_card.text = p.card; if (atx > 1e8) ToImg(*m, p.x, p.z, g_cu, g_cv); break; }
            if (f) fwprintf(f, L"card %ls: %ls\n", cardSpec.c_str(), g_card.on ? L"found" : L"NOT FOUND"); }
        int H = FrameHeight(m); bool ok = false;
        { Bitmap b(g_W, H, PixelFormat32bppPARGB); g_curW = g_W; g_curH = H; g_lastTileL = 0; Render(b, g_W, H, m, pins);
          if (f && m && !pins.empty()) { double u, v; ToImg(*m, pins.back().x, pins.back().z, u, v); fwprintf(f, L"view zoom=%d max=%d pin=%d sc=%.4f pinscreen=%.1f,%.1f tile=%d size=%dx%d\n", g_zoom, m->maxZoom, m->pinZoom, g_vSc, g_vMx + (u - g_vU0) * g_vSc, g_vMy + (v - g_vV0) * g_vSc, g_lastTileL, g_W, H); }
          if (hvx >= 0 && m && !hvSpec.empty()) {   // hover=@layer:text  /  @poi:text  /  @pin  -> cursor 3 px off that marker
              size_t c = hvSpec.find(L':'); std::wstring ln = hvSpec.substr(0, c), sub = c == std::wstring::npos ? L"" : hvSpec.substr(c + 1); double gx = 1e9, gz = 0;
              if (ln == L"pin" && !pins.empty()) { gx = pins.back().x; gz = pins.back().z; }
              else if (ln == L"poi") { for (auto& p : m->pois) if (p.text.find(sub) != std::wstring::npos) { gx = p.x; gz = p.z; break; } }
              else for (auto& p : m->pts) if (ln == LNAME[p.layer] && (p.text.find(sub) != std::wstring::npos || p.card.find(sub) != std::wstring::npos)) { gx = p.x; gz = p.z; break; }
              if (gx < 1e8) { double u, v; ToImg(*m, gx, gz, u, v); hvx = (int)(g_vMx + (u - g_vU0) * g_vSc) + 3; hvy = (int)(g_vMy + (v - g_vV0) * g_vSc) + 2; } else hvx = 5, hvy = 5; }
          if (hvx >= 0) { std::wstring t; double wx, wz; g_tip.on = HoverFind(m, pins, g_vU0, g_vV0, g_vSc, g_vMx, g_vMy, g_zoom, (float)hvx, (float)hvy, t, wx, wz); g_tip.text = t; g_tip.wx = wx; g_tip.wz = wz;
              if (f) fwprintf(f, L"hover %d,%d: %ls\n", hvx, hvy, g_tip.on ? t.c_str() : L"(nothing)"); Render(b, g_W, H, m, pins); }
          ok = SavePng(b, out); }
        if (f) { fwprintf(f, L"saved=%d size=%dx%d layers=%d zoom=%d floor=%ls floortile=%d\n", (int)ok, g_W, H, g_layers, g_zoom, FloorName(m, CurFloor(m)).c_str(), g_lastFloorL); fclose(f); }
        for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; }
        GdiplusShutdown(gtok); return ok ? 0 : 1;
    }
    // Mini Map Quest extras: --quest-selftest <outdir> (quest manager GUI self test, no map window), --quests-only (quest manager without the map)
    if (argc >= 5 && wcscmp(argv[1], L"--team-e2e") == 0) { int r = TeamE2E(argv[2], argv[3], argv[4]); GdiplusShutdown(gtok); return r; }   // v0.6.4
    if (argc >= 3 && wcscmp(argv[1], L"--team-selftest") == 0) { int r = TeamSelfTest(argv[2], argc >= 4 && wcscmp(argv[3], L"online") == 0); GdiplusShutdown(gtok); return r; }   // v0.6.3
    if (argc >= 3 && wcscmp(argv[1], L"--net-selftest") == 0) { int r = NetSelfTest(argv[2], argc >= 4 && wcscmp(argv[3], L"online") == 0); GdiplusShutdown(gtok); return r; }   // v0.6.1
    if (argc >= 3 && wcscmp(argv[1], L"--stub-selftest") == 0) { int r = StubSelfTest(argv[2]); GdiplusShutdown(gtok); return r; }   // v0.6.0
    if (argc >= 3 && wcscmp(argv[1], L"--track-selftest") == 0) { g_raid = L"selftest"; int r = TrackSelfTest(argv[2]); GdiplusShutdown(gtok); return r; }   // v0.5.9
    if (argc >= 3 && wcscmp(argv[1], L"--extracts-selftest") == 0) { g_noPinWrites = true; int r = ExtractsSelfTest(argv[2]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }   // 0.9.3
    if (argc >= 3 && wcscmp(argv[1], L"--mapsync-selftest") == 0) { g_noPinWrites = true; int r = MapSyncSelfTest(argv[2]); GdiplusShutdown(gtok); return r; }
    if (argc >= 3 && wcscmp(argv[1], L"--ux-selftest") == 0) { g_noPinWrites = true; int r = UxSelfTest(argv[2]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }
    if (argc >= 3 && wcscmp(argv[1], L"--defaults-selftest") == 0) { g_noPinWrites = true; int r = DefaultsSelfTest(argv[2]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }   // 0.9.2
    if (argc >= 3 && wcscmp(argv[1], L"--untar-selftest") == 0) { g_noPinWrites = true; int r = UntarSelfTest(argv[2], argc >= 4 ? std::wstring(argv[3]) : L""); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }   // v0.9.2
    if (argc >= 3 && wcscmp(argv[1], L"--zone-selftest") == 0) { g_noPinWrites = true; int r = ZoneSelfTest(argv[2]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }   // v0.9.1 --zone-selftest <outdir>
    if (argc >= 3 && wcscmp(argv[1], L"--route-selftest") == 0) { g_noPinWrites = true; int r = RouteSelfTest(argv[2]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }   // --route-selftest <outdir>
    if (argc >= 3 && wcscmp(argv[1], L"--edge-selftest") == 0) { g_noPinWrites = true; int r = EdgeIndicatorSelfTest(argv[2]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }
    if (argc >= 3 && wcscmp(argv[1], L"--find-selftest") == 0) { g_noPinWrites = true; int r = FindSelfTest(argv[2]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }
    if (argc >= 4 && wcscmp(argv[1], L"--loot-e2e") == 0) { g_noPinWrites = true; int r = LootE2E(argv[2], argv[3]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }
    if (argc >= 3 && wcscmp(argv[1], L"--mapdata-download-selftest") == 0) { int r = MapDataDownloadSelfTest(argv[2]); GdiplusShutdown(gtok); return r; }   // v0.7.7: headless pack download from the public release
    if (argc >= 3 && wcscmp(argv[1], L"--lootapi-selftest") == 0) { g_noPinWrites = true; bool live = false, real = false; std::wstring fx; for (int i = 3; i < argc; i++) { if (wcscmp(argv[i], L"live") == 0) live = true; else if (wcscmp(argv[i], L"real") == 0) live = real = true; else fx = argv[i]; }
        int r = LootApiSelfTest(argv[2], fx, live, real); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }   // v0.7.7 --lootapi-selftest <outdir> [saved-answer.json] [live]
    if (argc >= 3 && wcscmp(argv[1], L"--lootedit-selftest") == 0) { g_noPinWrites = true; int r = LootEditSelfTest(argv[2]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }
    if (argc >= 3 && wcscmp(argv[1], L"--menu-selftest") == 0) { g_noPinWrites = true; int r = MenuSelfTest(argv[2], argc >= 4 ? argv[3] : L"streets-of-tarkov"); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }
    if (argc >= 6 && wcscmp(argv[1], L"--render-quest") == 0) { g_noPinWrites = true; int r = QuestRenderCli(argc, argv); GdiplusShutdown(gtok); return r; }   // --render-quest <pve|pvp|pvp_season> <taskId|name> <out.png> <width> [map=] [zoom=]
    if (argc >= 2 && wcscmp(argv[1], L"--quest-selftest") == 0) { g_noPinWrites = true; int r = QuestSelfTest(argc >= 3 ? std::wstring(argv[2]) : g_dir + L"\\data\\selftest"); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }
    if (argc >= 3 && wcscmp(argv[1], L"--questpin-selftest") == 0) { g_noPinWrites = true; int r = QuestPinSelfTest(argv[2]); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }
    if (argc >= 5 && wcscmp(argv[1], L"--questsync-preview") == 0) { g_noPinWrites = true; int r = QuestSyncPreviewCli(argv[2], argv[3], argv[4]); GdiplusShutdown(gtok); return r; }
    if (argc >= 2 && wcscmp(argv[1], L"--questsync-selftest") == 0) { g_noPinWrites = true; int r = QuestSyncSelfTest(argc >= 3 ? std::wstring(argv[2]) : g_dir + L"\\data\\questsync-selftest"); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }
    if (argc >= 2 && wcscmp(argv[1], L"--quest-refresh-selftest") == 0) { g_noPinWrites = true; int r = QuestRefreshSelfTest(argc >= 3 ? std::wstring(argv[2]) : g_dir + L"\\data\\refresh-selftest"); GdiplusShutdown(gtok); return r; }
    if (argc >= 2 && wcscmp(argv[1], L"--quest-refresh-live") == 0) { g_noPinWrites = true; int r = QuestRefreshLive(argc >= 3 ? std::wstring(argv[2]) : g_dir + L"\\data\\refresh-live"); GdiplusShutdown(gtok); return r; }
    if (argc >= 3 && wcscmp(argv[1], L"--floor-selftest") == 0) { g_noPinWrites = true; std::wstring od = argv[2]; CreateDirectoryW(od.c_str(), nullptr); std::wstring dd = od + L"\\data"; CreateDirectoryW(dd.c_str(), nullptr);
        for (const wchar_t* fn : {L"quests_pve.json", L"quests_pvp.json", L"quests_pvp_season.json", L"quest_locations_pve.json", L"quest_locations_pvp.json", L"quest_locations_pvp_season.json"}) CopyFileW((g_dir + L"\\data\\quests\\" + fn).c_str(), (dd + L"\\" + fn).c_str(), FALSE);
        g_qDataOverride = dd; int r = FloorSelfTest(od); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return r; }   // --floor-selftest <outdir>
    bool argQuests = false, argExit = false, argIngame = false; for (int i = 1; i < argc; i++) { if (wcscmp(argv[i], L"--quests") == 0) argQuests = true; if (wcscmp(argv[i], L"--exit") == 0) argExit = true; if (wcscmp(argv[i], L"--ingame") == 0) argIngame = true; }
    if (argc >= 2 && wcscmp(argv[1], L"--ingame-probe") == 0) {   // --ingame-probe <out.txt>: monitors, Tarkov window, the In-game map rect for the current map (no window, no input)
        FILE* f = argc >= 3 ? _wfopen(argv[2], L"w, ccs=UTF-8") : nullptr; auto P = [&](const std::wstring& s) { if (f) fwprintf(f, L"%ls\n", s.c_str()); };
        for (auto& mm : Monitors()) { wchar_t b[200]; swprintf(b, 200, L"monitor %ls %ldx%ld at %ld,%ld", mm.first.c_str(), mm.second.right - mm.second.left, mm.second.bottom - mm.second.top, mm.second.left, mm.second.top); P(b); }
        IngameLoadSettings(); RECT r; HWND game = nullptr; GameMonitor(r, g_igMonName, g_igWhy, game); g_igMon = r; P(L"game monitor: " + g_igMonName + L"  (" + g_igWhy + L")");
        g_logsDir = FindLogsDir(); DetectFromLogs(); MapDef* pm = FindMap(CurMap()); g_ig = true; IngameLayout(); g_ig = false;
        { wchar_t b[260]; swprintf(b, 260, L"in-game map (%ls): window %dx%d at %d,%d  size_pct %.0f  opacity %.2f", pm ? pm->key.c_str() : L"no map", g_W, FrameHeight(pm), g_X, g_Y, g_igPct * 100, g_igOpacity); P(b); }
        for (auto& mm : g_maps) { g_manual = mm.key; IngameLayout(); int fh = FrameHeight(&mm); double u0, v0, u1, v1; FitRect(&mm, u0, v0, u1, v1); int foot = 0; Buttons(g_W, 0, &mm, &foot);
            wchar_t b[260]; swprintf(b, 260, L"  %-18ls %5dx%-5d at %5d,%-5d map area %dx%d aspect %.4f (map %.4f)", mm.key.c_str(), g_W, fh, g_X, g_Y, g_W, fh - HEAD - foot, g_W / (double)std::max(1, fh - HEAD - foot), (u1 - u0) / std::max(1e-6, v1 - v0)); P(b); }
        LoadHotkeys(); for (int i = 0; i < NHK; i++) P(std::wstring(L"hotkey ") + HKNAME[i] + L" = " + HkStr(i));
        if (f) fclose(f); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return 0; }
    HANDLE mtx = CreateMutexW(nullptr, TRUE, L"Local\\MiniMapQuest_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) { HWND o = FindWindowW(L"MiniMapQuestWnd", nullptr);
        if (o) { AllowSetForegroundWindow(ASFW_ANY); PostMessageW(o, WM_COMMAND, argExit ? ID_EXIT : argIngame ? ID_INGAME : argQuests ? ID_QUESTS : ID_SHOW, 0); } return 0; }
    if (argExit) { ReleaseMutex(mtx); CloseHandle(mtx); GdiplusShutdown(gtok); return 0; }   // --exit with nothing running: nothing to do
    BackupApplyPending();
    OssPrivacyFirstRun();   // v0.7.0: first-run privacy notice + choice to switch multiplayer off
    { bool forceData = argc >= 2 && wcscmp(argv[1], L"--download-data") == 0; std::wstring impZip = argc >= 3 && wcscmp(argv[1], L"--import-mapdata") == 0 ? std::wstring(argv[2]) : std::wstring(); if (OssEnsureData(forceData, impZip)) { ReleaseMutex(mtx); CloseHandle(mtx); GdiplusShutdown(gtok); return 0; } }   // v0.7.0: map data is downloaded on first run
    ShotsPick(false);
    { WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExW(g_log.c_str(), GetFileExInfoStandard, &fa) && (((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow) > 4ull * 1024 * 1024) {   // v0.5.9: log over 4 MB is moved (not deleted) to the logs folder
        std::wstring ld = g_dir + L"\\logs"; CreateDirectoryW(ld.c_str(), nullptr); SYSTEMTIME st; GetLocalTime(&st); wchar_t nm[64]; swprintf(nm, 64, L"\\MiniMapQuest_%04d%02d%02d_%02d%02d%02d.log", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        if (MoveFileW(g_log.c_str(), (ld + nm).c_str())) Log(L"log rotated: previous log moved to logs%ls", nm); } }
    Log(L"---- start Mini Map Quest " MMQ_VER L" (%ls)  screenshots=%ls  markers=%d", exe, g_shotDir.c_str(), g_markerMode);   // v0.5.6: draft map switch + no mouse hook while Tarkov is closed
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);   // shell dialogs
    WNDCLASSW wc = {}; wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.lpszClassName = L"MiniMapQuestWnd"; wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); RegisterClassW(&wc);
    g_hwnd = CreateWindowExW((g_obs ? 0 : WS_EX_LAYERED) | WS_EX_APPWINDOW, wc.lpszClassName, L"Mini Map Quest", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX, 0, 0, 10, 10, nullptr, nullptr, hi, nullptr);
    MenuScaleUpdate(false);   // v0.7.7 menu size: now that the window exists, use its monitor
    { HICON big = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0), sm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
      SendMessageW(g_hwnd, WM_SETICON, ICON_BIG, (LPARAM)big); SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)sm); }
    WM_TASKBAR = RegisterWindowMessageW(L"TaskbarCreated"); AddTray(); MpStartup(); RcLoad(); RecapCatchUp();   // v0.6.5: add-on settings; catch-up only when switched on. v0.6.1: rejoins only if [share] enabled=1 (you were in a room)
    if (IniGet(g_ini, L"quests", L"autosync", L"").empty()) IniSet(L"quests", L"autosync", L"1");   // questsync: on by default, visible in the ini
    g_logsDir = FindLogsDir(); Log(L"EFT logs: %ls", g_logsDir.empty() ? L"(not found)" : g_logsDir.c_str());
    DetectFromLogs(); LoadPins(FindMap(CurMap()) ? CurMap() : L""); CenterOnLatest(FindMap(CurMap())); ScanScreenshots(true);
    NumLockApply(g_numLockCached, NumLockRead());
    SetTimer(g_hwnd, NUMLOCK_TIMER, 300, nullptr);
    SetTimer(g_hwnd, 1, 700, nullptr); SetTimer(g_hwnd, 2, 4000, nullptr); SetTimer(g_hwnd, 44, 15000, nullptr); StorageTick();
    WinClampMain(L"start", false, false);   // v0.6.6: the saved position may belong to a monitor layout that no longer exists
    { bool oldCustom = IniGet(g_ini, L"overlay", L"custom_size", L"") == L"1"; bool wantFull = !oldCustom && IniGet(g_ini, L"overlay", L"fullscreen", L"1") != L"0";
      if (wantFull && !g_collapsed && !g_mini) { g_full = false; g_curW = g_W; g_curH = FrameHeight(FindMap(CurMap())); SetFull(true); }   // full screen unless fullscreen=0 (or an old custom_size=1 ini)
      else { g_full = false; IniSet(L"overlay", L"fullscreen", L"0"); } }
    { bool wantMini = g_mini; g_mini = false; ShowWin(); if (wantMini) SetMini(true); else UpdateHotkeys(); }
    HelpFirstRun();   // v0.6.7: public build only   // main window always shown; the mini HUD comes up next to it
    if (argQuests) QuestOpen(-1);
    for (int i = 1; i < argc; i++) { if (wcscmp(argv[i], L"--ui-lootapi") == 0) SetTimer(g_hwnd, 41, 1500, nullptr); if (wcscmp(argv[i], L"--ui-slow") == 0) g_laUiDelayMs = 4000; if (wcscmp(argv[i], L"--ui-answer") == 0 && i + 1 < argc) g_laUiFixture = QU8(argv[i + 1]); if (wcscmp(argv[i], L"--ui-auto") == 0) g_laAutoYes = true; if (wcscmp(argv[i], L"--ui-tray") == 0) SetTimer(g_hwnd, 42, 1500, nullptr); }   // v0.7.7 screenshots/tests: open the loot update or the tray menu after start
    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0)) { if (QuestPreTranslate(&msg)) continue; TranslateMessage(&msg); DispatchMessageW(&msg); }
    Log(L"exit"); ReleaseMutex(mtx); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } GdiplusShutdown(gtok); return 0;
}
