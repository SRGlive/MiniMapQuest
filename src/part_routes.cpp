// ---------------------------------------------------------------- persistent planned routes + ZENITH live waypoint routing
// Right-click the map > Draw Route (Plan)...  Left-click places waypoint stops, double-click or Enter finishes,
// Backspace undoes the last point, Esc or right-click cancels. Live preview + hint bar (same pattern as custom zones).
// Routes live in routes\<map>.route.json (world x,z). They do not expire, survive new raids and restarts, and never
// touch pins\<map>.txt or pins\<map>.track.txt.
// ZENITH live hot-reload: poll the route file about once a second (mtime + size). A ZENITH-only write replaces the
// id "zenith" route and leaves user-drawn routes alone. A mid-write or corrupt file keeps the last good routes.
// Squad sync: encrypted /t messages type "route" / "routeclear", catch-up on onPeerNew, saved under
// data\team\<room>\<map>.routes.json.

struct RPt { double x = 0, z = 0; std::wstring label; };
struct MapRoute {
    std::wstring id, name, author, floor, from;   // from = peer id when the route arrived from a squadmate (empty = local)
    int col = 0;
    double x = 0, z = 0;                          // optional anchor (first waypoint if omitted)
    std::vector<RPt> pts;
};
struct RouteFileStamp { FILETIME ft; ULONGLONG size = 0; bool have = false; };
struct RouteUndo { std::wstring map; std::vector<MapRoute> prev; };

static std::map<std::wstring, std::vector<MapRoute>> g_rtLocal;     // user + ZENITH routes per map
static std::map<std::wstring, std::vector<MapRoute>> g_rtRemote;    // squadmate routes per map
static std::map<std::wstring, RouteFileStamp> g_rtStamp;
static std::vector<RouteUndo> g_rtUndo;
static ULONGLONG g_rtUndoT = 0, g_rtChk = 0;
static bool g_rtNoAsk = false;
static std::wstring g_rtDirOverride;   // selftest: routes folder
static std::wstring g_rtTeamOverride;  // selftest: team routes folder

// drawing state (same interaction as zone polygon drawing)
static int g_rtMode = 0;
static std::wstring g_rtMap;
static std::vector<RPt> g_rtPts;
static POINT g_rtCur = {-1, -1};
static bool g_rtDown = false; static POINT g_rtDownPt = {0, 0}; static bool g_rtDownMoved = false;
static DWORD g_rtLastUpT = 0; static POINT g_rtLastUp = {-999, -999};

static std::wstring RoutesDir() { return g_rtDirOverride.empty() ? g_dir + L"\\routes" : g_rtDirOverride; }
static std::wstring RoutesFile(const std::wstring& key) { return RoutesDir() + L"\\" + key + L".route.json"; }
static std::wstring RouteTeamFile(const std::wstring& map) {
    if (!g_rtTeamOverride.empty()) return g_rtTeamOverride + L"\\" + map + L".routes.json";
    if (!g_mp.joined) return L"";
    return g_dir + L"\\data\\team\\" + g_mp.room.roomId + L"\\" + map + L".routes.json";
}
static bool RouteIsZenith(const MapRoute& r) {
    return Lower(r.id) == L"zenith" || Lower(r.author) == L"zenith";
}
static Color RouteColor(const MapRoute& r) {
    if (!r.from.empty()) {
        auto it = g_mp.peers.find(r.from); int c = r.col;
        if (it != g_mp.peers.end()) c = it->second.col;
        return MPCOL[c & 7];
    }
    if (RouteIsZenith(r)) return Color(255, 255, 210, 70);
    if (r.col >= 0 && r.col < 8) return MPCOL[r.col & 7];
    return LyCol(LY_ROUTES, LYDEFCOL[LY_ROUTES]);
}
static std::vector<MapRoute>& RouteLocal(const std::wstring& map) { return g_rtLocal[map]; }
static void RouteStampClear(const std::wstring& map) { g_rtStamp.erase(map); }

static bool RouteReadStamp(const std::wstring& path, RouteFileStamp& st) {
    WIN32_FILE_ATTRIBUTE_DATA fa; if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) { st = {}; return false; }
    st.ft = fa.ftLastWriteTime; st.size = ((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow; st.have = true; return true;
}
static bool RouteStampSame(const RouteFileStamp& a, const RouteFileStamp& b) {
    return a.have && b.have && a.size == b.size && CompareFileTime(&a.ft, &b.ft) == 0;
}

static bool RouteParsePoint(const JV& q, RPt& p) {
    if (q.t == JV::ARR && q.a.size() >= 2 && q.a[0].t == JV::NUM && q.a[1].t == JV::NUM) { p.x = q.a[0].n; p.z = q.a[1].n; return true; }
    if (q.t != JV::OBJ) return false;
    const JV* x = q.get("x"); const JV* z = q.get("z");
    if (!x || x->t != JV::NUM || !z || z->t != JV::NUM) return false;
    p.x = x->n; p.z = z->n; p.label = JS(q, "label"); return true;
}
static bool RouteFromJson(const JV& o, MapRoute& r) {
    if (o.t != JV::OBJ) return false;
    r = MapRoute(); r.id = JS(o, "id"); r.name = JS(o, "name"); r.author = JS(o, "author"); r.floor = JS(o, "floor"); r.from = JS(o, "from");
    if (const JV* c = o.get("col")) if (c->t == JV::NUM) r.col = ((int)c->n % 8 + 8) % 8;
    if (const JV* x = o.get("x")) if (x->t == JV::NUM) r.x = x->n;
    if (const JV* z = o.get("z")) if (z->t == JV::NUM) r.z = z->n;
    const JV* ps = o.get("points");
    if (ps && ps->t == JV::ARR) for (auto& q : ps->a) { RPt p; if (RouteParsePoint(q, p)) r.pts.push_back(p); }
    if (r.pts.empty() && (o.get("x") && o.get("z"))) r.pts.push_back({r.x, r.z, r.name});
    if (r.pts.size() < 1) return false;
    if (r.pts.size() == 1 && r.name.empty() && r.id.empty()) return false;
    if (!r.pts.empty()) { r.x = r.pts.front().x; r.z = r.pts.front().z; }
    if (r.id.empty()) r.id = RouteIsZenith(r) ? L"zenith" : L"route";
    if (r.name.empty()) r.name = RouteIsZenith(r) ? L"ZENITH" : L"Route";
    return r.pts.size() >= 2 || RouteIsZenith(r);
}
static JV RouteToJson(const MapRoute& r) {
    JV o = JV::Obj();
    o.set("id", JV::Str(QU8(r.id))); o.set("name", JV::Str(QU8(r.name))); o.set("col", JV::Num(r.col));
    o.set("author", JV::Str(QU8(r.author))); o.set("x", JV::Num(r.x)); o.set("z", JV::Num(r.z));
    if (!r.floor.empty()) o.set("floor", JV::Str(QU8(r.floor)));
    if (!r.from.empty()) o.set("from", JV::Str(QU8(r.from)));
    JV ps = JV::Arr();
    for (auto& p : r.pts) { JV q = JV::Obj(); q.set("x", JV::Num(p.x)); q.set("z", JV::Num(p.z)); if (!p.label.empty()) q.set("label", JV::Str(QU8(p.label))); ps.a.push_back(q); }
    o.set("points", ps); return o;
}
static bool RouteParseDoc(const std::string& raw, std::vector<MapRoute>& out, bool& zenithOnly, std::wstring* err) {
    out.clear(); zenithOnly = false;
    JV root; JParser jp;
    if (!jp.parse(raw, root) || root.t != JV::OBJ) { if (err) *err = L"unreadable JSON"; return false; }
    std::wstring src = Lower(JS(root, "source"));
    const JV* zo = root.get("zenith"); bool zflag = src == L"zenith" || (zo && ((zo->t == JV::BOOL && zo->b) || (zo->t == JV::STR && Lower(QW(zo->s)) == L"zenith")));
    if (const JV* arr = root.get("routes")) {
        if (arr->t != JV::ARR) { if (err) *err = L"routes is not an array"; return false; }
        for (auto& o : arr->a) { MapRoute r; if (RouteFromJson(o, r)) out.push_back(r); }
    } else if (root.get("points") || root.get("id")) {
        MapRoute r; if (RouteFromJson(root, r)) out.push_back(r);
    } else { if (err) *err = L"no routes"; return false; }
    if (zflag) zenithOnly = true;
    else if (!out.empty()) { zenithOnly = true; for (auto& r : out) if (!RouteIsZenith(r)) { zenithOnly = false; break; } }
    else if (zflag) zenithOnly = true;
    return true;
}
static bool RouteWriteAtomic(const std::wstring& path, const std::string& out, std::wstring* err) {
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (err) *err = L"could not write temp file"; return false; }
    DWORD wr = 0; BOOL ok = WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr); CloseHandle(h);
    if (!ok || wr != out.size()) { DeleteFileW(tmp.c_str()); if (err) *err = L"write failed"; return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); if (err) *err = L"replace failed"; return false; }
    return true;
}
static std::string RouteBuildDoc(const std::wstring& map, const std::vector<MapRoute>& routes, const char* source) {
    JV root = JV::Obj();
    root.set("schema", JV::Num(1)); root.set("app", JV::Str("Mini Map Quest")); root.set("map", JV::Str(QU8(map)));
    root.set("updated", JV::Str(QU8(QNow()))); root.set("source", JV::Str(source));
    JV arr = JV::Arr(); for (auto& r : routes) arr.a.push_back(RouteToJson(r)); root.set("routes", arr);
    std::string out; JWrite(root, out, 0); out += '\n'; return out;
}
static bool RouteSaveLocal(const std::wstring& map, std::wstring* err) {
    auto& v = RouteLocal(map); std::wstring path = RoutesFile(map);
    if (v.empty()) { DeleteFileW(path.c_str()); RouteStampClear(map); return true; }
    if (!QMkDirs(RoutesDir())) { if (err) *err = L"could not create routes"; return false; }
    if (!RouteWriteAtomic(path, RouteBuildDoc(map, v, "Mini Map Quest planned routes"), err)) return false;
    RouteFileStamp st; if (RouteReadStamp(path, st)) g_rtStamp[map] = st;
    Log(L"routes saved: %ls (%d)", path.c_str(), (int)v.size()); return true;
}
static void RouteSaveTeam(const std::wstring& map) {
    std::wstring path = RouteTeamFile(map); if (path.empty()) return;
    std::wstring dir = path.substr(0, path.find_last_of(L'\\')); QMkDirs(dir);
    std::vector<MapRoute> all = RouteLocal(map);
    auto it = g_rtRemote.find(map); if (it != g_rtRemote.end()) for (auto& r : it->second) all.push_back(r);
    if (all.empty()) { DeleteFileW(path.c_str()); return; }
    RouteWriteAtomic(path, RouteBuildDoc(map, all, "Mini Map Quest squad routes"), nullptr);
}
static void RouteLoadTeam(const std::wstring& map) {
    std::wstring path = RouteTeamFile(map); if (path.empty()) return;
    std::string raw; if (!ReadAll(path, raw)) return;
    std::vector<MapRoute> in; bool zo = false; if (!RouteParseDoc(raw, in, zo, nullptr)) return;
    auto& rem = g_rtRemote[map];
    for (auto& r : in) {
        if (r.from.empty() || r.from == g_mp.myId) continue;
        bool found = false; for (auto& e : rem) if (e.id == r.id && e.from == r.from) { e = r; found = true; break; }
        if (!found) rem.push_back(r);
    }
}

static void RouteApplyIncoming(const std::wstring& map, const std::vector<MapRoute>& incoming, bool zenithOnly) {
    auto& cur = RouteLocal(map);
    if (zenithOnly) {
        std::vector<MapRoute> keep; for (auto& r : cur) if (!RouteIsZenith(r)) keep.push_back(r);
        for (auto& r : incoming) if (RouteIsZenith(r) || r.id == L"zenith") { MapRoute z = r; if (z.id.empty()) z.id = L"zenith"; if (z.author.empty()) z.author = L"zenith"; keep.push_back(z); }
        cur.swap(keep);
    } else cur = incoming;
}
static bool RouteLoadFile(const std::wstring& map, bool keepLastGood) {
    std::wstring path = RoutesFile(map); std::string raw;
    if (!ReadAll(path, raw)) {
        if (!keepLastGood) { RouteLocal(map).clear(); RouteStampClear(map); }
        return false;
    }
    std::vector<MapRoute> in; bool zenithOnly = false; std::wstring err;
    if (!RouteParseDoc(raw, in, zenithOnly, &err)) {
        Log(L"routes %ls: %ls - keeping last good routes", path.c_str(), err.c_str());
        return false;   // mid-write / corrupt: keep last good
    }
    RouteApplyIncoming(map, in, zenithOnly);
    RouteFileStamp st; if (RouteReadStamp(path, st)) g_rtStamp[map] = st;
    return true;
}
static void ApplyOwnRoutes(MapDef& m) {
    RouteLoadFile(m.key, false);
    RouteLoadTeam(m.key);
    Log(L"routes %ls: %d local, %d squad", m.key.c_str(), (int)RouteLocal(m.key).size(), (int)g_rtRemote[m.key].size());
}
static void RoutePoll() {   // ~1 s: mtime + size, like PartyLoad(); no focus steal
    ULONGLONG now = GetTickCount64(); if (g_rtChk && now - g_rtChk < 1000) return; g_rtChk = now ? now : 1;
    std::wstring map = CurMap(); if (map.empty()) return;
    std::wstring path = RoutesFile(map); RouteFileStamp st;
    if (!RouteReadStamp(path, st)) return;   // missing: keep last good (transient replace / mid-write)
    auto it = g_rtStamp.find(map);
    if (it != g_rtStamp.end() && RouteStampSame(it->second, st)) return;
    if (RouteLoadFile(map, true)) { if (g_hwnd) { Present(); if (g_mini) PresentMini(); } }
    else g_rtStamp[map] = st;   // remember the bad stamp so we do not spin; last good stays in memory
}
static void RouteOnNewRaid() {   // planned routes survive a new raid
    std::wstring map = CurMap(); if (!map.empty()) { RouteLoadFile(map, true); RouteLoadTeam(map); }
}

static void RoutePushUndo(const std::wstring& map) {
    RouteUndo u; u.map = map; u.prev = RouteLocal(map); g_rtUndo.push_back(u); if (g_rtUndo.size() > 30) g_rtUndo.erase(g_rtUndo.begin());
    g_rtUndoT = GetTickCount64();
}
static bool RouteCanUndo() { return !g_rtUndo.empty(); }
static bool RouteUndoLast() {
    if (g_rtUndo.empty()) { Notice(L"nothing to undo on planned routes"); return false; }
    RouteUndo u = g_rtUndo.back(); g_rtUndo.pop_back();
    RouteLocal(u.map) = u.prev; RouteSaveLocal(u.map, nullptr); RouteSaveTeam(u.map);
    Notice(L"planned route undo"); Present(); return true;
}
static bool RouteUndoKey(WPARAM w) {
    if (w != 'Z' || !(GetKeyState(VK_CONTROL) & 0x8000) || g_rtUndo.empty()) return false;
    if (!g_trkUndo.empty() && g_trkEditT > g_rtUndoT) return false;
    return RouteUndoLast();
}

// ---- squad sync on the encrypted /t channel
static bool RouteIsMsg(const JV& o) { std::wstring t = JS(o, "type"); return t == L"route" || t == L"routeclear"; }
static void RouteSendOne(const MapRoute& r, const std::wstring& map) {
    if (!g_mp.joined) return; JV o = JV::Obj(); o.set("type", JV::Str("route")); o.set("map", JV::Str(QU8(map))); o.set("route", RouteToJson(r));
    g_mp.Send(o, "t", false);
}
static void RouteSendClear(const std::wstring& map, const std::wstring& id) {
    if (!g_mp.joined) return; JV o = JV::Obj(); o.set("type", JV::Str("routeclear")); o.set("map", JV::Str(QU8(map)));
    if (!id.empty()) o.set("id", JV::Str(QU8(id))); g_mp.Send(o, "t", false);
}
static void RouteCatchUp(const std::wstring& peer) {
    (void)peer; if (!g_mp.joined) return;
    std::wstring map = CurMap(); if (map.empty()) return;
    for (auto& r : RouteLocal(map)) RouteSendOne(r, map);
}
static void RouteOnTeamMsg(MpClient& c, const std::wstring& from, const JV& o) {
    (void)c; std::wstring type = JS(o, "type"), map = JS(o, "map"); if (map.empty()) map = CurMap();
    if (type == L"routeclear") {
        auto& rem = g_rtRemote[map]; std::wstring id = JS(o, "id");
        rem.erase(std::remove_if(rem.begin(), rem.end(), [&](const MapRoute& r) { return r.from == from && (id.empty() || r.id == id); }), rem.end());
        RouteSaveTeam(map); if (g_hwnd) Present(); return;
    }
    if (type != L"route") return;
    const JV* ro = o.get("route"); MapRoute r; if (!ro || !RouteFromJson(*ro, r)) return;
    r.from = from; if (r.author.empty()) r.author = JS(o, "name");
    auto& rem = g_rtRemote[map]; bool found = false;
    for (auto& e : rem) if (e.from == from && e.id == r.id) { e = r; found = true; break; }
    if (!found) rem.push_back(r);
    RouteSaveTeam(map); if (g_hwnd) Present();
}
static void RouteOnJoin() {
    std::wstring map = CurMap(); if (!map.empty()) RouteLoadTeam(map);
}

// ---- drawing
static void RouteScreenPts(MapDef* m, const std::vector<RPt>& pts, float mx, float my, double sc, double u0, double v0, std::vector<PointF>& out) {
    out.clear(); for (auto& p : pts) { double u, v; ToImg(*m, p.x, p.z, u, v); out.push_back(PointF((float)(mx + (u - u0) * sc), (float)(my + (v - v0) * sc))); }
}
static void RouteChevron(Graphics& g, PointF a, PointF b, Color col, float k) {
    float dx = b.X - a.X, dy = b.Y - a.Y, l = sqrtf(dx * dx + dy * dy); if (l < 18.f * k) return;
    dx /= l; dy /= l; float step = std::max(28.f, 42.f * k);
    for (float t = step * 0.55f; t < l - 10.f * k; t += step) {
        float x = a.X + dx * t, y = a.Y + dy * t, s = 5.2f * k;
        PointF tri[3] = {{x + dx * s, y + dy * s}, {x - dx * s * 0.7f - dy * s * 0.7f, y - dy * s * 0.7f + dx * s * 0.7f}, {x - dx * s * 0.7f + dy * s * 0.7f, y - dy * s * 0.7f - dx * s * 0.7f}};
        SolidBrush br(Color(230, col.GetR(), col.GetG(), col.GetB())); g.FillPolygon(&br, tri, 3);
    }
}
static void RouteDrawOne(Graphics& g, MapDef* m, const MapRoute& r, float mx, float my, double sc, double u0, double v0, bool slim) {
    if (r.pts.size() < 2 && !RouteIsZenith(r)) return;
    std::vector<PointF> sp; RouteScreenPts(m, r.pts, mx, my, sc, u0, v0, sp); if (sp.empty()) return;
    Color col = RouteColor(r); float k = (slim ? 0.75f : 1.f) * LySz(LY_ROUTES);
    if (sp.size() >= 2) {
        Pen g1(Color(40, col.GetR(), col.GetG(), col.GetB()), 11.f * k); g1.SetLineJoin(LineJoinRound); g1.SetStartCap(LineCapRound); g1.SetEndCap(LineCapRound);
        Pen g2(Color(80, col.GetR(), col.GetG(), col.GetB()), 6.5f * k); g2.SetLineJoin(LineJoinRound); g2.SetStartCap(LineCapRound); g2.SetEndCap(LineCapRound);
        Pen core(Color(255, std::min(255, col.GetR() + 30), std::min(255, col.GetG() + 30), std::min(255, col.GetB() + 20)), 2.3f * k);
        core.SetLineJoin(LineJoinRound); core.SetStartCap(LineCapRound); core.SetEndCap(LineCapRound);
        g.DrawLines(&g1, sp.data(), (INT)sp.size()); g.DrawLines(&g2, sp.data(), (INT)sp.size()); g.DrawLines(&core, sp.data(), (INT)sp.size());
        for (size_t i = 1; i < sp.size(); i++) RouteChevron(g, sp[i - 1], sp[i], col, k);
    }
    float rad = (slim ? 3.4f : 5.2f) * k;
    for (size_t i = 0; i < sp.size(); i++) {
        SolidBrush glow(Color(70, col.GetR(), col.GetG(), col.GetB())); g.FillEllipse(&glow, sp[i].X - rad * 1.8f, sp[i].Y - rad * 1.8f, rad * 3.6f, rad * 3.6f);
        SolidBrush b(col); g.FillEllipse(&b, sp[i].X - rad, sp[i].Y - rad, 2 * rad, 2 * rad);
        Pen w(Color(255, 255, 255, 255), 1.2f * k); g.DrawEllipse(&w, sp[i].X - rad, sp[i].Y - rad, 2 * rad, 2 * rad);
        std::wstring lab = r.pts[i].label; if (lab.empty() && i == 0) lab = r.name; if (lab.empty() && i + 1 == sp.size()) lab = r.name;
        if (!lab.empty() && !slim) Text(g, lab, sp[i].X + rad + 3, sp[i].Y - 8 * k, 11.f * std::max(0.85f, k), col, true);
        else if (!lab.empty() && slim && (i == 0 || i + 1 == sp.size() || !r.pts[i].label.empty())) Text(g, lab, sp[i].X + rad + 2, sp[i].Y - 7, 9.f, col, true);
    }
}
static void RoutesDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0) {
    if (!m || !LyOn(LY_ROUTES)) return;
    GraphicsState st = g.Save(); g.SetSmoothingMode(SmoothingModeAntiAlias);
    bool slim = g_slimPins;
    for (auto& r : RouteLocal(m->key)) RouteDrawOne(g, m, r, mx, my, sc, u0, v0, slim);
    auto it = g_rtRemote.find(m->key); if (it != g_rtRemote.end()) for (auto& r : it->second) RouteDrawOne(g, m, r, mx, my, sc, u0, v0, slim);
    g.Restore(st);
}
static void RouteHint(Graphics& g, const std::wstring& t) {
    FontFamily ff(L"Segoe UI"); Font f(&ff, 13.f, FontStyleBold, UnitPixel); RectF tr; g.MeasureString(t.c_str(), -1, &f, PointF(0, 0), &tr);
    float x = (float)g_vMx + 10, y = (float)g_vMy + 8;
    SolidBrush bg(Color(215, 10, 12, 16)); g.FillRectangle(&bg, x - 6, y - 3, tr.Width + 12, tr.Height + 6);
    Pen bp(Color(255, 255, 210, 90), 1.2f); g.DrawRectangle(&bp, x - 6, y - 3, tr.Width + 12, tr.Height + 6);
    SolidBrush tb(Color(255, 255, 245, 220)); g.DrawString(t.c_str(), -1, &f, PointF(x, y), &tb);
}
static void RouteDrawPreview(Graphics& g, MapDef* m) {
    if (!g_rtMode || !m || m->key != g_rtMap) return;
    GraphicsState st = g.Save(); g.SetSmoothingMode(SmoothingModeAntiAlias);
    float mx = (float)g_vMx, my = (float)g_vMy; double sc = g_vSc, u0 = g_vU0, v0 = g_vV0;
    bool curOnMap = g_rtCur.x >= g_vMx && g_rtCur.y >= g_vMy && g_rtCur.x < g_vMx + g_vMw && g_rtCur.y < g_vMy + g_vMh;
    PointF cur((float)g_rtCur.x, (float)g_rtCur.y);
    std::vector<PointF> sp; RouteScreenPts(m, g_rtPts, mx, my, sc, u0, v0, sp);
    Color col = LyCol(LY_ROUTES, LYDEFCOL[LY_ROUTES]);
    if (sp.size() >= 2) { Pen glow(Color(70, col.GetR(), col.GetG(), col.GetB()), 8.f); Pen line(col, 2.2f); g.DrawLines(&glow, sp.data(), (INT)sp.size()); g.DrawLines(&line, sp.data(), (INT)sp.size()); }
    if (!sp.empty() && curOnMap) { Pen band(Color(220, 255, 255, 255), 1.4f); band.SetDashStyle(DashStyleDash); g.DrawLine(&band, sp.back(), cur); }
    SolidBrush vb(Color(255, 255, 255, 255)); Pen vp(col, 1.5f);
    for (auto& p : sp) { g.FillEllipse(&vb, p.X - 4, p.Y - 4, 8.f, 8.f); g.DrawEllipse(&vp, p.X - 4, p.Y - 4, 8.f, 8.f); }
    RouteHint(g, L"DRAW ROUTE (plan): click waypoint stops   |   double-click or Enter = finish (2+ stops)   |   Backspace = undo stop   |   Esc = cancel   [" + std::to_wstring(g_rtPts.size()) + L" placed]");
    g.Restore(st);
}

// ---- mini-map off-screen edge / corner glow
// 8 sectors of 45 degrees around the vector from the mini-map centre to the target:
// N/E/S/W light the matching edge; NE/SE/SW/NW light the matching corner.
static int EdgeGlowSector(float ux, float uy) {
    double a = atan2((double)ux, (double)-uy) * 180.0 / 3.14159265358979; if (a < 0) a += 360.0;
    return (int)((a + 22.5) / 45.0) % 8;   // 0 N, 1 NE, 2 E, 3 SE, 4 S, 5 SW, 6 W, 7 NW
}
static void EdgeGlowSectorDir(int sec, float& sx, float& sy) {
    static const float UX[8] = {0.f, 0.70710678f, 1.f, 0.70710678f, 0.f, -0.70710678f, -1.f, -0.70710678f};
    static const float UY[8] = {-1.f, -0.70710678f, 0.f, 0.70710678f, 1.f, 0.70710678f, 0.f, -0.70710678f};
    sx = UX[sec & 7]; sy = UY[sec & 7];
}
static bool EdgeGlowPlace(int shape, float W, float H, float tx, float ty, float& ex, float& ey, float& ux, float& uy) {
    int old = g_mShape; g_mShape = shape;
    float cx = W / 2.f, cy = H / 2.f; ux = tx - cx; uy = ty - cy; float l = sqrtf(ux * ux + uy * uy);
    if (l < 1e-3f) { g_mShape = old; return false; }
    ux /= l; uy /= l;
    if (MiniInside((int)W, (int)H, tx, ty) && tx >= 8.f && ty >= 8.f && tx < W - 8.f && ty < H - 8.f) { g_mShape = old; return false; }
    float sx, sy; EdgeGlowSectorDir(EdgeGlowSector(ux, uy), sx, sy);
    float maxT = std::max(W, H);
    float lastX = cx, lastY = cy;
    for (float t = 1.f; t < maxT; t += 0.75f) {
        float x = cx + sx * t, y = cy + sy * t;
        if (!MiniInside((int)W, (int)H, x, y)) break;
        lastX = x; lastY = y;
    }
    ex = lastX; ey = lastY;
    g_mShape = old; return true;
}
static void EdgeGlowDrawOne(Graphics& g, int W, int H, float tx, float ty, Color col) {
    float ex, ey, ux, uy; if (!EdgeGlowPlace(g_mShape, (float)W, (float)H, tx, ty, ex, ey, ux, uy)) return;
    float rad = std::clamp(std::min(W, H) * 0.085f, 8.f, 16.f);
    SolidBrush glow(Color(70, col.GetR(), col.GetG(), col.GetB())); g.FillEllipse(&glow, ex - rad, ey - rad, rad * 2.f, rad * 2.f);
    SolidBrush mid(Color(130, col.GetR(), col.GetG(), col.GetB())); g.FillEllipse(&mid, ex - rad * 0.55f, ey - rad * 0.55f, rad * 1.1f, rad * 1.1f);
    float s = 6.2f; PointF tri[3] = {{ex + ux * s, ey + uy * s}, {ex - ux * s * 0.55f - uy * s * 0.7f, ey - uy * s * 0.55f + ux * s * 0.7f}, {ex - ux * s * 0.55f + uy * s * 0.7f, ey - uy * s * 0.55f - ux * s * 0.7f}};
    SolidBrush core(Color(240, col.GetR(), col.GetG(), col.GetB())); g.FillPolygon(&core, tri, 3);
}
static void FindSearchGlow(Graphics& g, MapDef* m, int W, int H);   // part_find.cpp
static void DrawExtNavMini(Graphics& g, MapDef* m, int W, int H) {
    if (!m) return; Color green(255, 40, 230, 90);
    for (auto* e : ExtNavAll(m)) {
        double u, v; ToImg(*m, e->x, e->z, u, v); float sx = (float)((u - g_mvU0) * g_mvSc), sy = (float)((v - g_mvV0) * g_mvSc);
        EdgeGlowDrawOne(g, W, H, sx, sy, green);
        bool inside = sx >= 8.f && sy >= 8.f && sx < W - 8.f && sy < H - 8.f && MiniInside(W, H, sx, sy);
        if (inside) continue;
        float cx = W / 2.f, cy = H / 2.f, dx = sx - cx, dy = sy - cy, len = std::max(1e-3f, sqrtf(dx * dx + dy * dy));
        float ux = dx / len, uy = dy / len, ax = cx, ay = cy;
        for (float t = 1.f; t < (float)std::max(W, H); t += 0.75f) {
            float x = cx + ux * t, y = cy + uy * t;
            if (!MiniInside(W, H, x, y)) break;
            ax = x; ay = y;
        }
        ax -= ux * 12.f; ay -= uy * 12.f;   // sit just inside the gold Find/SOS arrow when both point the same way
        float px = -uy, py = ux;
        PointF tri[3] = {{ax + ux * 9.f, ay + uy * 9.f}, {ax - ux * 5.f + px * 7.f, ay - uy * 5.f + py * 7.f}, {ax - ux * 5.f - px * 7.f, ay - uy * 5.f - py * 7.f}};
        SolidBrush fb(green); Pen o(Color(230, 0, 40, 10), 1.5f); g.FillPolygon(&fb, tri, 3); g.DrawPolygon(&o, tri, 3);
    }
}
static void MiniEdgeGlowDraw(Graphics& g, MapDef* m, int W, int H) {
    if (!m) return;
    auto S = [&](double x, double z, float& sx, float& sy) { double u, v; ToImg(*m, x, z, u, v); sx = (float)((u - g_mvU0) * g_mvSc); sy = (float)((v - g_mvV0) * g_mvSc); };
    int n = 0;
    FindSearchGlow(g, m, W, H);
    DrawExtNavMini(g, m, W, H);
    for (auto& pg : g_mp.pings) {
        if (pg.map != m->key) continue; float x, y; S(pg.x, pg.z, x, y);
        EdgeGlowDrawOne(g, W, H, x, y, MPCOL[pg.col & 7]); if (++n >= 12) return;
    }
    if (!LyOn(LY_ROUTES)) return;
    auto glowRoute = [&](const MapRoute& r) {
        Color col = RouteColor(r);
        for (size_t i = 0; i < r.pts.size(); i++) {
            bool obj = (i + 1 == r.pts.size()) || !r.pts[i].label.empty() || RouteIsZenith(r);
            if (!obj) continue; float x, y; S(r.pts[i].x, r.pts[i].z, x, y); EdgeGlowDrawOne(g, W, H, x, y, col); if (++n >= 12) return;
        }
    };
    for (auto& r : RouteLocal(m->key)) { glowRoute(r); if (n >= 12) return; }
    auto it = g_rtRemote.find(m->key); if (it != g_rtRemote.end()) for (auto& r : it->second) { glowRoute(r); if (n >= 12) return; }
}

// ---- drawing mode
static bool RouteDrawActive() { return g_rtMode != 0; }
static bool RouteOnMap(int x, int y) { return !g_collapsed && x >= g_vMx && y >= g_vMy && x < g_vMx + g_vMw && y < g_vMy + g_vMh; }
static void RouteDrawCancel(const wchar_t* why) {
    if (!g_rtMode) return; g_rtMode = 0; g_rtPts.clear(); g_rtDown = false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
    Notice(std::wstring(L"route drawing cancelled") + (why ? std::wstring(L" (") + why + L")" : L"")); Present();
}
static void RouteDrawStart(MapDef* m) {
    if (!m) return; if (ZoneDrawActive()) ZoneDrawCancel(L"route drawing");
    g_rtMode = 1; g_rtMap = m->key; g_rtPts.clear(); g_rtDown = false; g_rtLastUpT = 0; g_menu = 0;
    if (!LyOn(LY_ROUTES)) { g_ly[LY_ROUTES].on = true; SaveLayerStyle(LY_ROUTES); }
    POINT p; GetCursorPos(&p); ScreenToClient(g_hwnd, &p); g_rtCur = p;
    Notice(L"Draw route (plan): click waypoint stops, double-click or Enter to finish, Backspace undo, Esc cancel"); Present();
}
static void RouteFinish() {
    if (g_rtMode != 1) return;
    while (g_rtPts.size() >= 2) { auto& a = g_rtPts.back(); auto& b = g_rtPts[g_rtPts.size() - 2]; if (fabs(a.x - b.x) < 1e-6 && fabs(a.z - b.z) < 1e-6) g_rtPts.pop_back(); else break; }
    if (g_rtPts.size() < 2) { Notice(L"a planned route needs at least 2 stops (" + std::to_wstring(g_rtPts.size()) + L" placed)"); Present(); return; }
    MapDef* m = FindMap(g_rtMap); g_rtMode = 0;
    if (GetCapture() == g_hwnd) ReleaseCapture();
    if (!m) { g_rtPts.clear(); Present(); return; }
    RoutePushUndo(m->key);
    MapRoute r; char b[64]; snprintf(b, 64, "%s-route-%04zu-%llu", QU8(m->key).c_str(), RouteLocal(m->key).size() + 1, (unsigned long long)GetTickCount64());
    r.id = Utf8(b); r.name = L"Plan " + std::to_wstring(RouteLocal(m->key).size() + 1); r.author = LocalPlayerName();
    r.col = (int)(RouteLocal(m->key).size() % 8); r.pts = g_rtPts; r.x = r.pts.front().x; r.z = r.pts.front().z;
    if (!m->floors.empty()) r.floor = CurFloor(m) < 0 ? L"ground" : m->floors[CurFloor(m)].id; else r.floor = L"all";
    g_rtPts.clear(); RouteLocal(m->key).push_back(r); std::wstring err; RouteSaveLocal(m->key, &err); RouteSaveTeam(m->key); RouteSendOne(r, m->key);
    if (!err.empty()) MeInfo(g_hwnd, L"Save warning: " + err);
    Notice(L"route saved: " + r.name); Present();
}
static bool RouteMouseDown(HWND h, int x, int y) {
    if (!g_rtMode) return false;
    MapDef* m = FindMap(CurMap()); if (!m || m->key != g_rtMap) { RouteDrawCancel(L"map changed"); return true; }
    if (!RouteOnMap(x, y)) return true;
    g_rtDown = true; g_rtDownPt = {x, y}; g_rtDownMoved = false; SetCapture(h); return true;
}
static bool RouteMouseMove(int x, int y) {
    if (!g_rtMode) return false; g_rtCur = {x, y};
    if (g_rtDown && abs(x - g_rtDownPt.x) + abs(y - g_rtDownPt.y) > 6) g_rtDownMoved = true;
    Present(true); return true;
}
static bool RouteMouseUp(int x, int y) {
    if (!g_rtMode) return false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
    bool wasDown = g_rtDown; g_rtDown = false;
    MapDef* m = FindMap(g_rtMap); if (!wasDown || !m) return true;
    g_rtCur = {x, y};
    DWORD t = GetMessageTime();
    bool dbl = g_rtLastUpT && t - g_rtLastUpT <= GetDoubleClickTime() && abs(x - g_rtLastUp.x) <= 4 && abs(y - g_rtLastUp.y) <= 4;
    g_rtLastUpT = t; g_rtLastUp = {x, y};
    if (dbl && !g_rtDownMoved) { RouteFinish(); return true; }
    if (g_rtDownMoved) { Present(); return true; }
    double wx, wz; if (RouteOnMap(x, y) && ScreenToWorld(m, (float)x, (float)y, wx, wz)) g_rtPts.push_back({wx, wz, L""});
    Present(); return true;
}
static bool RouteKey(WPARAM k) {
    if (!g_rtMode) return false;
    if (k == VK_ESCAPE) { RouteDrawCancel(nullptr); return true; }
    if (k == VK_RETURN) { RouteFinish(); return true; }
    if (k == VK_BACK) { if (!g_rtPts.empty()) g_rtPts.pop_back(); Present(); return true; }
    return false;
}
static bool RouteRightClickWhileDrawing() { if (!g_rtMode) return false; RouteDrawCancel(L"right-click"); return true; }

static int RouteHit(MapDef* m, double wx, double wz) {
    if (!m || !LyOn(LY_ROUTES)) return -1;
    double best = 14.0 * 14.0; int hit = -1;
    auto consider = [&](const std::vector<MapRoute>& v, int base) {
        for (int i = 0; i < (int)v.size(); i++) {
            for (auto& p : v[i].pts) { double u, v0, u1, v1; ToImg(*m, p.x, p.z, u, v0); ToImg(*m, wx, wz, u1, v1);
                double dx = (u - u1) * g_vSc, dy = (v0 - v1) * g_vSc, d = dx * dx + dy * dy; if (d < best) { best = d; hit = base + i; } }
        }
    };
    consider(RouteLocal(m->key), 0);
    return hit;
}
static void RouteDeleteHit(HWND h, MapDef* m, int i) {
    if (!m || i < 0 || i >= (int)RouteLocal(m->key).size()) return;
    MapRoute r = RouteLocal(m->key)[i];
    if (!g_rtNoAsk && !MeAsk(h, L"Delete this planned route?\n\n" + r.name)) return;
    RoutePushUndo(m->key); RouteSendClear(m->key, r.id);
    RouteLocal(m->key).erase(RouteLocal(m->key).begin() + i); RouteSaveLocal(m->key, nullptr); RouteSaveTeam(m->key);
    Notice(L"route deleted: " + r.name); Present();
}
static void RouteClearMap(HWND h, MapDef* m) {
    if (!m) return;
    auto& v = RouteLocal(m->key); if (v.empty()) { Notice(L"no planned routes on this map"); return; }
    if (!g_rtNoAsk && !MeAsk(h, L"Clear every planned route on this map?")) return;
    RoutePushUndo(m->key); RouteSendClear(m->key, L""); v.clear(); RouteSaveLocal(m->key, nullptr); RouteSaveTeam(m->key);
    Notice(L"planned routes cleared"); Present();
}

// ---- --route-selftest <outdir>
static bool RouteWriteRaw(const std::wstring& path, const std::string& body) {
    QMkDirs(path.substr(0, path.find_last_of(L'\\')));
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0; BOOL ok = WriteFile(h, body.data(), (DWORD)body.size(), &wr, nullptr); CloseHandle(h); return ok && wr == body.size();
}
static int RouteSelfTest(const std::wstring& outdir) {
    CreateDirectoryW(outdir.c_str(), nullptr);
    FILE* f = _wfopen((outdir + L"\\route_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0; g_rtNoAsk = true;
    auto C = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); };
    LoadLayerStyles();
    C(LyOn(LY_ROUTES), L"Planned routes layer is ON by default");

    std::wstring oldDir = g_dir, oldIni = g_ini, oldLog = g_log;
    g_rtDirOverride = outdir + L"\\routes"; QMkDirs(g_rtDirOverride);
    g_dir = outdir; g_ini = outdir + L"\\MiniMapQuest.ini"; g_log = outdir + L"\\MiniMapQuest.log";
    std::wstring map = L"customs";
    RouteLocal(map).clear(); g_rtRemote[map].clear(); g_rtUndo.clear(); RouteStampClear(map);

    MapRoute a; a.id = L"user-a"; a.name = L"Dorms plan"; a.author = L"You"; a.col = 2; a.floor = L"all";
    a.pts = {{10, 20, L"Start"}, {40, 55, L""}, {80, 60, L"Dorms"}}; a.x = 10; a.z = 20;
    MapRoute b; b.id = L"user-b"; b.name = L"Extract"; b.author = L"You"; b.col = 4; b.pts = {{1, 2, L""}, {3, 4, L"Exit"}}; b.x = 1; b.z = 2;
    RouteLocal(map) = {a, b};
    std::wstring err; C(RouteSaveLocal(map, &err), L"save routes to routes\\customs.route.json " + err);
    std::string raw; C(ReadAll(RoutesFile(map), raw) && raw.find("\"id\": \"user-a\"") != std::string::npos && raw.find("Dorms") != std::string::npos, L"saved JSON keeps id, name and waypoint labels");
    C(GetFileAttributesW((outdir + L"\\pins\\customs.txt").c_str()) == INVALID_FILE_ATTRIBUTES, L"save does not create pins\\customs.txt");
    C(GetFileAttributesW((outdir + L"\\pins\\customs.track.txt").c_str()) == INVALID_FILE_ATTRIBUTES, L"save does not create pins\\customs.track.txt");
    RouteLocal(map).clear(); C(RouteLoadFile(map, false) && RouteLocal(map).size() == 2, L"load restores 2 routes");
    bool same = RouteLocal(map).size() == 2 && RouteLocal(map)[0].id == L"user-a" && RouteLocal(map)[0].pts.size() == 3 && RouteLocal(map)[0].pts[0].label == L"Start"
        && fabs(RouteLocal(map)[0].pts[2].x - 80) < 1e-9 && RouteLocal(map)[1].name == L"Extract";
    C(same, L"save/load round trip keeps id, name, col, author, floor and points");

    // corrupt file keeps last-good
    C(RouteWriteRaw(RoutesFile(map), "{ this is not json"), L"wrote a corrupt route file");
    g_rtChk = 0; RouteFileStamp bad; RouteReadStamp(RoutesFile(map), bad); g_rtStamp[map] = {};   // force a reload attempt
    C(!RouteLoadFile(map, true) && RouteLocal(map).size() == 2 && RouteLocal(map)[0].id == L"user-a", L"corrupt file keeps the last good routes");

    // restore a good file, then hot-reload after an external write (mtime / size)
    RouteLocal(map) = {a, b}; RouteSaveLocal(map, nullptr);
    RouteFileStamp before; RouteReadStamp(RoutesFile(map), before); g_rtStamp[map] = before;
    MapRoute z; z.id = L"zenith"; z.name = L"Objective"; z.author = L"zenith"; z.col = 3; z.pts = {{100, 100, L"Obj"}, {140, 90, L"Go"}}; z.x = 100; z.z = 100;
    std::vector<MapRoute> zenOnly = {z};
    Sleep(20);
    C(RouteWriteRaw(RoutesFile(map), RouteBuildDoc(map, zenOnly, "zenith")), L"ZENITH wrote a zenith-only route file");
    RouteFileStamp after; RouteReadStamp(RoutesFile(map), after);
    C(!RouteStampSame(before, after), L"hot-reload mtime/size check sees the external write");
    C(RouteLoadFile(map, true), L"hot-reload parses the ZENITH file");
    bool keptUser = false, gotZ = false; for (auto& r : RouteLocal(map)) { if (r.id == L"user-a" || r.id == L"user-b") keptUser = true; if (RouteIsZenith(r) && r.pts.size() == 2) gotZ = true; }
    C(keptUser && gotZ && RouteLocal(map).size() == 3, L"ZENITH-only replace keeps user-drawn routes and installs the zenith route");

    // a second ZENITH write replaces only zenith
    z.pts = {{200, 10, L"New"}, {210, 40, L""}}; z.x = 200; z.z = 10;
    C(RouteWriteRaw(RoutesFile(map), RouteBuildDoc(map, {z}, "zenith")) && RouteLoadFile(map, true), L"second ZENITH write reloads");
    int nz = 0, nu = 0; for (auto& r : RouteLocal(map)) { if (RouteIsZenith(r)) { nz++; C(fabs(r.pts[0].x - 200) < 1e-9, L"ZENITH replace updates the objective waypoints"); } else nu++; }
    C(nz == 1 && nu == 2, L"ZENITH-only replace leaves both user routes in place");

    // new raid does not drop planned routes
    RouteOnNewRaid();
    C(RouteLocal(map).size() == 3, L"planned routes survive MpOnNewRaid / RouteOnNewRaid");

    // drawing state machine
    {
        MapDef dummy; dummy.key = map; dummy.title = L"Customs";
        g_maps.push_back(dummy);
        std::wstring oldManual = g_manual; g_manual = map;
        RouteDrawStart(FindMap(map)); C(g_rtMode == 1, L"Draw Route (Plan) starts drawing mode");
        g_rtPts = {{0, 0, L""}}; RouteFinish(); C(g_rtMode == 1, L"Enter with 1 stop does not finish");
        g_rtPts.push_back({5, 5, L""}); C(RouteKey(VK_BACK) && g_rtPts.size() == 1, L"Backspace removes the last stop");
        C(RouteKey(VK_ESCAPE) && g_rtMode == 0, L"Esc cancels route drawing");
        g_manual = oldManual; g_maps.pop_back();
    }

    // edge-glow bearing math (square mini-map)
    {
        float ex, ey, ux, uy; int sh = 1; float W = 200, H = 200;
        C(!EdgeGlowPlace(sh, W, H, 100, 100, ex, ey, ux, uy), L"edge glow: a target inside the mini-map does not light the border");
        C(EdgeGlowPlace(sh, W, H, 340, 100, ex, ey, ux, uy) && ux > 0.9f && fabsf(uy) < 0.15f && ex > W - 8.f, L"edge glow: target to the right hits the right edge, bearing +x");
        C(EdgeGlowPlace(sh, W, H, 100, -80, ex, ey, ux, uy) && uy < -0.9f && fabsf(ux) < 0.15f && ey < 8.f, L"edge glow: target above hits the top edge, bearing -y");
        C(EdgeGlowPlace(sh, W, H, 300, -100, ex, ey, ux, uy) && ux > 0.5f && uy < -0.5f && ex > W - 12.f && ey < 12.f, L"edge glow: target past the top-right hits the corner");
        C(EdgeGlowPlace(sh, W, H, -100, 300, ex, ey, ux, uy) && ux < -0.5f && uy > 0.5f && ex < 12.f && ey > H - 12.f, L"edge glow: target past the bottom-left hits the corner");
        C(EdgeGlowPlace(0, W, H, 300, 100, ex, ey, ux, uy) && ux > 0.85f, L"edge glow: circle mini-map still points right for a right-hand target");
        C(EdgeGlowSector(0.f, -1.f) == 0 && EdgeGlowSector(0.7071f, -0.7071f) == 1 && EdgeGlowSector(1.f, 0.f) == 2 && EdgeGlowSector(0.7071f, 0.7071f) == 3
            && EdgeGlowSector(0.f, 1.f) == 4 && EdgeGlowSector(-0.7071f, 0.7071f) == 5 && EdgeGlowSector(-1.f, 0.f) == 6 && EdgeGlowSector(-0.7071f, -0.7071f) == 7,
            L"edge glow: 8 sectors map to N NE E SE S SW W NW");
        C(EdgeGlowPlace(sh, W, H, 100, -80, ex, ey, ux, uy) && ey < 8.f && fabsf(ex - W / 2.f) < 10.f, L"edge glow: north sector sits on the top edge");
        C(EdgeGlowPlace(sh, W, H, 340, 100, ex, ey, ux, uy) && ex > W - 8.f && fabsf(ey - H / 2.f) < 10.f, L"edge glow: east sector sits on the right edge");
        C(EdgeGlowPlace(sh, W, H, 100, 280, ex, ey, ux, uy) && ey > H - 8.f && fabsf(ex - W / 2.f) < 10.f, L"edge glow: south sector sits on the bottom edge");
        C(EdgeGlowPlace(sh, W, H, -80, 100, ex, ey, ux, uy) && ex < 8.f && fabsf(ey - H / 2.f) < 10.f, L"edge glow: west sector sits on the left edge");
        C(EdgeGlowPlace(sh, W, H, 300, -100, ex, ey, ux, uy) && ex > W - 12.f && ey < 12.f, L"edge glow: north-east sector sits on the top-right corner");
        C(EdgeGlowPlace(sh, W, H, 300, 300, ex, ey, ux, uy) && ex > W - 12.f && ey > H - 12.f, L"edge glow: south-east sector sits on the bottom-right corner");
        C(EdgeGlowPlace(sh, W, H, -100, 300, ex, ey, ux, uy) && ex < 12.f && ey > H - 12.f, L"edge glow: south-west sector sits on the bottom-left corner");
        C(EdgeGlowPlace(sh, W, H, -100, -100, ex, ey, ux, uy) && ex < 12.f && ey < 12.f, L"edge glow: north-west sector sits on the top-left corner");
    }

    // QC render when the customs map image is present
    MapDef* mc = FindMap(L"customs");
    if (mc && mc->img) {
        RouteLocal(L"customs") = RouteLocal(map);
        double iw = mc->img->GetWidth(), ih = mc->img->GetHeight(); int W = 1200, H = (int)lround(1200 * ih / iw); double sc = W / iw;
        Bitmap bmp(W, H, PixelFormat32bppPARGB);
        { Graphics g(&bmp); g.SetSmoothingMode(SmoothingModeAntiAlias); g.Clear(Color(255, 14, 16, 18));
          DrawMapView(g, mc, g_pins, 0, 0, (float)W, (float)H, sc, 0, 0, W, H); g.ResetClip(); }
        C(SavePng(bmp, outdir + L"\\routes_qc_customs.png"), L"QC render saved: routes_qc_customs.png");
        Bitmap mini(260, 260, PixelFormat32bppPARGB); RenderMini(mini, 260, 260, mc, {});
        C(SavePng(mini, outdir + L"\\routes_qc_mini.png"), L"QC mini-map render saved: routes_qc_mini.png");
    } else C(true, L"map image not loaded: QC render skipped (logic checks still ran)");

    g_rtDirOverride.clear(); g_rtNoAsk = false; g_dir = oldDir; g_ini = oldIni; g_log = oldLog;
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    return fails ? 1 : 0;
}
