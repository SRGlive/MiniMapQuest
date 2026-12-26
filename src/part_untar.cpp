// ================================================================ v0.9.2: UNTAR Spawns layer (Season 2, UNTAR Control)
// tarkov.dev's map data (json.tarkov.dev/<mode>/maps, "spawns") tags Season 2 UNTAR spawn points with the categories
//   season02untar (UNTAR Patrol), season02untarqrf (UNTAR QRF), season02untarsniper (UNTAR Sniper), season02untarsecurity (UNTAR Security).
// Sources, first found wins, per map:
//   1. data\untar\<map>.untar.txt   written by "Update loot from tarkov.dev" (the same download already contains the map spawns)
//   2. maps\<map>.untar.txt         optional sidecar in the map data
//   3. UNTAR_BUILTIN                built into the exe (part_untardata.cpp), so the layer works out of the box with any map-data pack
// Kept apart from maps\<map>.poi.txt on purpose: a user's own POI file (data\poi\<map>.json) replaces poi.txt and would hide them.
// File lines: untar <mask> x z y zone      mask: 1 Patrol, 2 QRF, 4 Sniper, 8 Security
enum { UT_PATROL = 0, UT_QRF, UT_SNIPER, UT_SECURITY, UT_COUNT };
static const int UTBIT[UT_COUNT] = {1, 2, 4, 8};
static const wchar_t* UTNAME[UT_COUNT] = {L"UNTAR Patrol", L"UNTAR QRF", L"UNTAR Sniper", L"UNTAR Security"};
static const wchar_t* UTBADGE[UT_COUNT] = {L"P", L"Q", L"S", L"G"};   // badge letter: Patrol, QRF, Sniper, Guard (security)
struct UntarPt { int mask = 0; double x = 0, z = 0, y = 0; std::wstring zone; };
static std::map<std::wstring, std::vector<UntarPt>> g_untar;
static std::map<std::wstring, std::wstring> g_untarSrc;
static bool g_untarLoaded = false;
static const Color UNBLUE(255, 0, 158, 219);   // United Nations blue (#009EDB)

static std::vector<UntarPt> UntarParseText(const std::string& s) {
    std::vector<UntarPt> v;
    for (size_t p = 0; p < s.size();) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
        std::string ln = s.substr(p, e - p); p = e + 1; if (ln.empty() || ln[0] == '#') continue;
        char kd[16]; int mask = 0, n = 0; double x, z, y = 0;
        if (sscanf(ln.c_str(), "%15s %d %lf %lf %lf%n", kd, &mask, &x, &z, &y, &n) >= 4 && strcmp(kd, "untar") == 0 && mask > 0) {
            std::string t = ln.substr(n); while (!t.empty() && (t.back() == '\r' || t.back() == ' ' || t.back() == '\t')) t.pop_back(); while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.erase(t.begin());
            UntarPt u; u.mask = mask & 15; u.x = x; u.z = z; u.y = y; u.zone = Utf8(t); if (u.mask) v.push_back(u); } }
    return v; }
static std::wstring UntarLiveFile(const std::wstring& key) { return g_dir + L"\\data\\untar\\" + key + L".untar.txt"; }
static void UntarLoadAll() {
    g_untar.clear(); g_untarSrc.clear();
    for (auto& m : g_maps) {
        std::string s;
        if (ReadAll(UntarLiveFile(m.key), s) && s.find("untar-data") != std::string::npos) { g_untar[m.key] = UntarParseText(s); g_untarSrc[m.key] = L"tarkov.dev update"; continue; }
        if (ReadAll(g_dir + L"\\maps\\" + m.key + L".untar.txt", s)) { g_untar[m.key] = UntarParseText(s); g_untarSrc[m.key] = L"maps sidecar"; continue; }
        for (auto& b : UNTAR_BUILTIN) if (m.key == b.key) { g_untar[m.key] = UntarParseText(b.text); g_untarSrc[m.key] = L"built-in"; break; }
    }
    g_untarLoaded = true;
    for (auto& kv : g_untar) if (!kv.second.empty()) Log(L"untar %ls: %d UNTAR spawn points (%ls)", kv.first.c_str(), (int)kv.second.size(), g_untarSrc[kv.first].c_str());
}
static const std::vector<UntarPt>& UntarOf(const MapDef* m) { if (!g_untarLoaded) UntarLoadAll(); static const std::vector<UntarPt> none; if (!m) return none; auto it = g_untar.find(m->key); return it == g_untar.end() ? none : it->second; }
static int UntarCount(const MapDef* m, int t) { int n = 0; for (auto& u : UntarOf(m)) if (u.mask & UTBIT[t]) n++; return n; }
static int UntarPrimary(const UntarPt& u) { for (int t = 0; t < UT_COUNT; t++) if (u.mask & UTBIT[t]) return t; return UT_PATROL; }   // Patrol > QRF > Sniper > Security
static std::wstring UntarTip(const UntarPt& u) {
    std::wstring s; for (int t = 0; t < UT_COUNT; t++) if (u.mask & UTBIT[t]) { if (!s.empty()) s += L" + "; s += UTNAME[t]; }
    if (!u.zone.empty()) s += L" - " + u.zone;
    return s; }

// ---- marker: UN blue badge with a white letter (P patrol, Q QRF, S sniper, G security); shape differs per type as well
static void UntarIcon0(Graphics& g, int t, float x, float y, Color col) {
    SolidBrush b(col), w(Color(255, 255, 255, 255)); Pen k(Color(245, 255, 255, 255), 1.4f), o(Color(230, 0, 0, 0), 3.2f);
    switch (t) {
    case UT_QRF: { PointF d[4] = {{x, y - 7.5f}, {x + 7.5f, y}, {x, y + 7.5f}, {x - 7.5f, y}}; g.DrawPolygon(&o, d, 4); g.FillPolygon(&b, d, 4); g.DrawPolygon(&k, d, 4); break; }   // diamond
    case UT_SNIPER: { PointF tr[3] = {{x, y - 7.5f}, {x + 7.f, y + 5.5f}, {x - 7.f, y + 5.5f}}; g.DrawPolygon(&o, tr, 3); g.FillPolygon(&b, tr, 3); g.DrawPolygon(&k, tr, 3); break; }   // triangle
    case UT_SECURITY: { g.DrawRectangle(&o, x - 6.f, y - 6.f, 12.f, 12.f); g.FillRectangle(&b, x - 6.f, y - 6.f, 12.f, 12.f); g.DrawRectangle(&k, x - 6.f, y - 6.f, 12.f, 12.f); break; }   // square
    default: { g.DrawEllipse(&o, x - 6.5f, y - 6.5f, 13.f, 13.f); g.FillEllipse(&b, x - 6.5f, y - 6.5f, 13.f, 13.f); g.DrawEllipse(&k, x - 6.5f, y - 6.5f, 13.f, 13.f); break; }   // circle
    }
    FontFamily ff(L"Segoe UI"); Font f(&ff, t == UT_SNIPER ? 7.5f : 8.5f, FontStyleBold, UnitPixel); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(UTBADGE[t], -1, &f, RectF(x - 7.f, y - 6.5f + (t == UT_SNIPER ? 1.5f : 0.f), 14.f, 13.f), &sf, &w);
}
static void UntarIcon(Graphics& g, int t, float x, float y, Color col) {
    if (g_mkScale != 1.f) { GraphicsState st = g.Save(); g.TranslateTransform(x, y); g.ScaleTransform(g_mkScale, g_mkScale); UntarIcon0(g, t, 0, 0, col); g.Restore(st); return; }
    UntarIcon0(g, t, x, y, col); }

template <class SF> static void UntarDraw(Graphics& g, MapDef* m, SF S, int W, int H) {
    if (!m || !LyOn(LY_UNTAR)) return;
    const auto& v = UntarOf(m); if (v.empty()) return;
    Color col = LyCol(LY_UNTAR, UNBLUE); float lz = LySz(LY_UNTAR);
    GraphicsState st = g.Save(); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    static const int ORDER[UT_COUNT] = {UT_PATROL, UT_SECURITY, UT_SNIPER, UT_QRF};   // QRF on top
    for (int t : ORDER) for (auto& u : v) if (UntarPrimary(u) == t) {
        double iu, iv; float x, y; ToImg(*m, u.x, u.z, iu, iv); S(iu, iv, x, y); if (x < -12 || y < -12 || x > W + 12 || y > H + 12) continue;
        ScaledIcon(lz, [&] { UntarIcon(g, t, x, y, col); }); }
    if (g_zoom >= 4) {   // zoomed in: type label next to the badge, like the other spawn types
        FontFamily ff(L"Segoe UI");
        for (auto& u : v) { double iu, iv; float x, y; ToImg(*m, u.x, u.z, iu, iv); S(iu, iv, x, y); if (x < -12 || y < -12 || x > W + 12 || y > H + 12) continue;
            std::wstring s; for (int t = 0; t < UT_COUNT; t++) if (u.mask & UTBIT[t]) { if (!s.empty()) s += L" + "; s += UTNAME[t]; }
            Font f(&ff, 10.f * lz, FontStyleBold, UnitPixel); float lx = x + 9.f * lz, ly = y - 7.f * lz;
            SolidBrush sb(Color(230, 0, 0, 0)); for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) g.DrawString(s.c_str(), -1, &f, PointF(lx + dx, ly + dy), &sb);
            SolidBrush tb(col); g.DrawString(s.c_str(), -1, &f, PointF(lx, ly), &tb); } }
    g.Restore(st);
}
static bool UntarHover(MapDef* m, double u0, double v0, double sc, float mx, float my, float x, float y, std::wstring& txt, double& wx, double& wz) {
    if (!m || !LyOn(LY_UNTAR)) return false;
    double best = 9.0 * 9.0; const UntarPt* bu = nullptr;
    for (auto& u : UntarOf(m)) { double iu, iv; ToImg(*m, u.x, u.z, iu, iv); double sx = mx + (iu - u0) * sc - x, sy = my + (iv - v0) * sc - y, d = sx * sx + sy * sy; if (d < best) { best = d; bu = &u; } }
    if (!bu) return false;
    txt = UntarTip(*bu); wx = bu->x; wz = bu->z; return true; }

// ---- live tarkov.dev data: pull the season02untar* spawn categories out of a json.tarkov.dev <mode>/maps answer
static std::string UntarPrettyZone(std::string z) {
    if (z.rfind("Zone", 0) == 0) z = z.substr(4);
    for (char& c : z) if (c == '_' || c == '\t' || c == '\n' || c == '\r') c = ' ';
    std::string s;
    for (size_t i = 0; i < z.size(); i++) { char c = z[i];
        if (i > 0 && c >= 'A' && c <= 'Z' && ((z[i - 1] >= 'a' && z[i - 1] <= 'z') || (i + 1 < z.size() && z[i - 1] >= 'A' && z[i - 1] <= 'Z' && z[i + 1] >= 'a' && z[i + 1] <= 'z'))) s += ' ';
        if (i > 0 && c >= '0' && c <= '9' && ((z[i - 1] >= 'a' && z[i - 1] <= 'z') || (z[i - 1] >= 'A' && z[i - 1] <= 'Z'))) s += ' ';
        s += c; }
    std::string o; bool sp = true; for (char c : s) { if (c == ' ') { if (!sp) o += c; sp = true; } else { o += c; sp = false; } }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    if (o == "Old AZS") o = "Old Gas Station"; else if (o == "Clear Vill") o = "Village";
    return o; }
// UntarLive is declared in part_lootapi.cpp (before the download worker)
// Fills one "untar ..." line per spawn point that carries any season02untar* category. ground-zero-21 feeds MMQ's single Ground Zero map.
static bool UntarFromMapsJson(const std::string& raw, const std::wstring& date, const std::string& mode, UntarLive& out) {
    out = UntarLive(); JParser jp; JV root;
    if (!jp.parse(raw, root) || root.t != JV::OBJ) return false;
    const JV* data = root.get("data"); const JV* mm = data && data->t == JV::OBJ ? data->get("maps") : nullptr; if (!mm) return false;
    std::vector<const JV*> mlist; if (mm->t == JV::OBJ) for (auto& p : mm->o) mlist.push_back(&p.second); else if (mm->t == JV::ARR) for (auto& e : mm->a) mlist.push_back(&e);
    std::map<std::wstring, std::vector<std::string>> lines;
    for (const JV* m : mlist) { if (m->t != JV::OBJ) continue;
        std::wstring key = Utf8(LaS(*m, "normalizedName")); if (key == L"ground-zero-21") key = L"ground-zero";
        if (!FindMap(key)) continue;
        const JV* sp = LaArr(m, "spawns"); if (!sp) continue; out.sawSpawns = true;
        for (auto& s : sp->a) { if (s.t != JV::OBJ) continue; const JV* cats = LaArr(&s, "categories"); if (!cats) continue;
            int mask = 0; for (auto& c : cats->a) { if (c.t != JV::STR) continue; const std::string& n = c.s;
                if (n == "season02untar") mask |= 1; else if (n == "season02untarqrf") mask |= 2; else if (n == "season02untarsniper") mask |= 4; else if (n == "season02untarsecurity") mask |= 8; }
            double x, y, z; if (!mask || !LaPos(s, x, y, z)) continue;
            char b[96]; snprintf(b, sizeof b, "untar %d %.2f %.2f %.2f ", mask, x, z, y);
            lines[key].push_back(std::string(b) + UntarPrettyZone(LaS(s, "zoneName"))); } }
    if (!out.sawSpawns) return false;   // answer without spawn lists: keep what we have
    for (auto& m : g_maps) { auto it = lines.find(m.key); std::vector<std::string> ls = it == lines.end() ? std::vector<std::string>() : it->second;
        std::string body = "# untar-data  UNTAR spawns for Mini Map Quest: untar <mask> x z y zone   mask: 1 UNTAR Patrol, 2 UNTAR QRF, 4 UNTAR Sniper, 8 UNTAR Security\n"
            "# source: tarkov.dev JSON API (json.tarkov.dev/" + mode + "/maps spawns, categories season02untar*), " + QU8(date) + "\n";
        for (auto& l : ls) body += l + "\n";
        out.files[m.key] = body; out.points[m.key] = (int)ls.size(); }
    return true; }
static bool UntarSaveLive(const UntarLive& u, std::wstring& err) {
    if (u.files.empty()) return true;
    if (!QMkDirs(g_dir + L"\\data\\untar")) { err = L"could not create data\\untar"; return false; }
    for (auto& kv : u.files) if (!QWriteAtomic(UntarLiveFile(kv.first), kv.second, err)) return false;
    g_untarLoaded = false; UntarLoadAll();
    int tot = 0; for (auto& kv : u.points) tot += kv.second;
    Log(L"untar: %d UNTAR spawn points saved from tarkov.dev to data\\untar", tot);
    return true; }

// ---- --untar-selftest <outdir> [fresh-maps.json]: counts per map and type, labels, layer defaults, file precedence, live parser, hover + QC renders
static int UntarSelfTest(const std::wstring& outdir, const std::wstring& freshJson) {
    CreateDirectoryW(outdir.c_str(), nullptr);
    FILE* f = _wfopen((outdir + L"\\untar_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); };
    LoadLayerStyles();
    C(LyOn(LY_UNTAR), L"UNTAR Spawns layer is ON by default");
    C(std::wstring(LYTITLE[LY_UNTAR]) == L"UNTAR Spawns" && std::wstring(LYKEY[LY_UNTAR]) == L"untar", L"Layers panel row 'UNTAR Spawns', ini key [layer_styles] untar_on");
    g_untarLoaded = false; UntarLoadAll();
    struct Exp { const wchar_t* key; int p, q, s, g; };
    static const Exp EXP[] = {{L"customs", 15, 11, 3, 1}, {L"streets-of-tarkov", 10, 30, 0, 3}, {L"interchange", 8, 7, 3, 2}, {L"shoreline", 9, 7, 3, 0},
                              {L"woods", 4, 0, 4, 2}, {L"lighthouse", 4, 1, 3, 1}, {L"ground-zero", 0, 4, 0, 0}};
    int tp = 0, tq = 0, ts = 0, tg = 0;
    for (auto& e : EXP) { MapDef* m = FindMap(e.key); int c[4] = {0, 0, 0, 0}; for (int t = 0; t < 4; t++) c[t] = UntarCount(m, t);
        tp += c[0]; tq += c[1]; ts += c[2]; tg += c[3];
        wchar_t b[300]; swprintf(b, 300, L"%ls: Patrol %d, QRF %d, Sniper %d, Security %d (want %d/%d/%d/%d), %d points, source %ls", e.key, c[0], c[1], c[2], c[3], e.p, e.q, e.s, e.g, (int)UntarOf(m).size(), g_untarSrc.count(e.key) ? g_untarSrc[e.key].c_str() : L"-");
        C(m && c[0] == e.p && c[1] == e.q && c[2] == e.s && c[3] == e.g, b); }
    { wchar_t b[200]; swprintf(b, 200, L"total: Patrol %d, QRF %d, Sniper %d, Security %d (want 50/60/16/9)", tp, tq, ts, tg); C(tp == 50 && tq == 60 && ts == 16 && tg == 9, b); }
    for (auto& m : g_maps) { bool listed = false; for (auto& e : EXP) if (m.key == e.key) listed = true; if (!listed) C(UntarOf(&m).empty(), L"no UNTAR spawns on " + m.key); }
    // labels
    { UntarPt a; a.mask = 8; a.zone = L"Bear Camp"; C(UntarTip(a) == L"UNTAR Security - Bear Camp", L"hover label: '" + UntarTip(a) + L"'");
      UntarPt b; b.mask = 4; C(UntarTip(b) == L"UNTAR Sniper", L"hover label without zone: '" + UntarTip(b) + L"'");
      UntarPt c; c.mask = 1 | 4; c.zone = L"Center"; C(UntarTip(c) == L"UNTAR Patrol + UNTAR Sniper - Center", L"hover label, two types on one point: '" + UntarTip(c) + L"'");
      UntarPt d; d.mask = 2; d.zone = L"Sandbox"; C(UntarTip(d) == L"UNTAR QRF - Sandbox", L"hover label: '" + UntarTip(d) + L"'");
      C(UntarPrettyZone("ZoneScavBase") == "Scav Base" && UntarPrettyZone("Zone_Bridge") == "Bridge" && UntarPrettyZone("ZoneConcordia_1") == "Concordia 1" && UntarPrettyZone("ZoneSW01") == "SW 01" && UntarPrettyZone("ZoneIDEAPark") == "IDEA Park" && UntarPrettyZone("ZoneOldAZS") == "Old Gas Station",
        L"zone names: ZoneScavBase -> Scav Base, Zone_Bridge -> Bridge, ZoneConcordia_1 -> Concordia 1, ZoneSW01 -> SW 01, ZoneIDEAPark -> IDEA Park"); }
    // own POI file (data\poi\interchange.json) replaces poi.txt but must not hide UNTAR
    { MapDef* ic = FindMap(L"interchange"); C(ic && UntarOf(ic).size() == 19, L"interchange: 19 UNTAR points even when data\\poi\\interchange.json replaces poi.txt (own poi: " + std::wstring(ic && ic->ownPoi ? L"yes" : L"no") + L")"); }
    // coordinates land on the map image
    { int bad = 0, n = 0; for (auto& e : EXP) { MapDef* m = FindMap(e.key); if (!m) continue; for (auto& u : UntarOf(m)) { n++; double iu, iv; ToImg(*m, u.x, u.z, iu, iv);
            if (!m->img || iu < 0 || iv < 0 || iu > m->img->GetWidth() || iv > m->img->GetHeight()) bad++; } }
      C(bad == 0, L"all " + std::to_wstring(n) + L" UNTAR points map onto the map image (" + std::to_wstring(bad) + L" outside)"); }
    // hover
    { MapDef* cu = FindMap(L"customs"); if (cu && !UntarOf(cu).empty()) { const UntarPt& u = UntarOf(cu)[0]; double iu, iv; ToImg(*cu, u.x, u.z, iu, iv);
        std::wstring t; double wx, wz; bool hit = UntarHover(cu, 0, 0, 1.0, 0, 0, (float)iu + 2, (float)iv + 1, t, wx, wz);
        C(hit && t == UntarTip(u), L"hover over a customs UNTAR marker: '" + t + L"'");
        g_ly[LY_UNTAR].on = false; hit = UntarHover(cu, 0, 0, 1.0, 0, 0, (float)iu + 2, (float)iv + 1, t, wx, wz); g_ly[LY_UNTAR].on = true;
        C(!hit, L"layer off: UNTAR markers are not hovered"); } }
    // toggle persistence
    { g_ly[LY_UNTAR].on = false; SaveLayerStyle(LY_UNTAR); LoadLayerStyles(); bool off = !LyOn(LY_UNTAR);
      g_ly[LY_UNTAR].on = true; SaveLayerStyle(LY_UNTAR); LoadLayerStyles(); C(off && LyOn(LY_UNTAR), L"toggle saved in MiniMapQuest.ini [layer_styles] untar_on and reloaded (off, then on)"); }
    // live parser on a fresh json.tarkov.dev answer
    if (!freshJson.empty()) { std::string raw; C(ReadAll(freshJson, raw), L"fresh maps answer read");
        UntarLive lv; bool ok = UntarFromMapsJson(raw, L"2026-12-26", "regular", lv); C(ok, L"live parser found spawn lists in the tarkov.dev maps answer");
        bool same = ok; std::wstring det;
        for (auto& e : EXP) { auto pts = UntarParseText(lv.files.count(e.key) ? lv.files[e.key] : std::string()); const auto& bi = UntarOf(FindMap(e.key));
            bool eq = pts.size() == bi.size(); if (eq) for (size_t i = 0; i < pts.size(); i++) if (pts[i].mask != bi[i].mask || fabs(pts[i].x - bi[i].x) > 0.011 || fabs(pts[i].z - bi[i].z) > 0.011 || pts[i].zone != bi[i].zone) { eq = false; break; }
            if (!eq) same = false; det += std::wstring(e.key) + L" " + std::to_wstring(pts.size()) + L"/" + std::to_wstring(bi.size()) + (eq ? L"  " : L" DIFF  "); }
        for (auto& kv : lv.points) if (kv.second && std::wstring(kv.first) != L"customs") {}
        C(same, L"live parser output equals the built-in data on every map (points live/built-in): " + det);
        int other = 0; for (auto& kv : lv.points) { bool listed = false; for (auto& e : EXP) if (kv.first == e.key) listed = true; if (!listed) other += kv.second; }
        C(other == 0, L"live parser: no UNTAR points on other maps");
        // precedence: live file overrides built-in
        if (ok) { std::wstring e; QMkDirs(g_dir + L"\\data\\untar"); std::string one = "# untar-data test\nuntar 8 10.00 20.00 0.00 Test Zone\n"; QWriteAtomic(UntarLiveFile(L"woods"), one, e);
            g_untarLoaded = false; C(UntarOf(FindMap(L"woods")).size() == 1 && g_untarSrc[L"woods"] == L"tarkov.dev update", L"data\\untar\\woods.untar.txt (from Update loot) overrides the built-in points");
            DeleteFileW(UntarLiveFile(L"woods").c_str()); g_untarLoaded = false; C(UntarOf(FindMap(L"woods")).size() == 10, L"without it the built-in Woods points are back (10)"); } }
    // QC renders
    for (const wchar_t* key : {L"customs", L"streets-of-tarkov", L"ground-zero", L"interchange"}) { MapDef* m = FindMap(key); if (!m || !m->img) continue;
        double iw = m->img->GetWidth(), ih = m->img->GetHeight(); int W = 1600, H = (int)lround(1600 * ih / iw); double sc = W / iw;
        int saveZ = g_zoom; g_zoom = 4;
        Bitmap b(W, H, PixelFormat32bppPARGB);
        { Graphics g(&b); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.Clear(Color(255, 14, 16, 18));
          g_poi |= SP_ALLMASK; DrawMapView(g, m, g_pins, 0, 0, (float)W, (float)H, sc, 0, 0, W, H); g.ResetClip(); }
        g_zoom = saveZ;
        std::wstring out = outdir + L"\\untar_qc_" + key + L".png"; C(SavePng(b, out), L"QC render saved: untar_qc_" + std::wstring(key) + L".png"); }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 1 : 0;
}
