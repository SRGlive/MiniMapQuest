// ================================================================ Mini Map Quest: show a quest on the map (click a quest -> jump)
// Objective locations come from data\quests\quest_locations_{pve,pvp,pvp_season}.json (generated from tarkov.dev, keyed by taskId;
// tarkov.dev world coords x/z = the same system the screenshot pins use, converted by ToImg). The quest files are never written here.
// The highlight is its own layer: it never touches g_pins / the track; it ends by itself on a new screenshot or a new raid.
struct QLoc { std::wstring map; bool zone = true; double x = 0, z = 0, y = 0; bool hasY = false; std::vector<std::pair<double, double>> outline; };
struct QLObj { std::wstring id, label, type; std::vector<QLoc> locs; };
struct QLTask { std::wstring name; std::vector<std::wstring> maps; std::vector<QLObj> objs; };
static std::map<std::wstring, QLTask> g_ql[3]; static bool g_qlTried[3] = {false, false, false}; static int g_qlLocs[3] = {0, 0, 0};
static std::wstring QLFile(int c) { std::wstring f = g_qc[c].file; return QDataDir() + L"\\quest_locations_" + f.substr(7); }   // quests_pve.json -> quest_locations_pve.json
static double QJN(const JV* v) { return v && v->t == JV::NUM ? v->n : 0; }
static void QLLoad(int c) {
    if (c < 0 || c > 2 || g_qlTried[c]) return; g_qlTried[c] = true; g_ql[c].clear(); g_qlLocs[c] = 0; std::wstring f = QLFile(c); std::string raw;
    if (!ReadAll(f, raw)) { Log(L"quest map: no location file %ls (quests open their map without markers)", f.c_str()); return; }
    JV root; JParser jp; if (!jp.parse(raw, root) || root.t != JV::OBJ) { Log(L"quest map: %ls unreadable (%hs)", f.c_str(), jp.err.c_str()); return; }
    const JV* t = root.get("tasks"); if (!t || t->t != JV::OBJ) return; int skipped = 0;
    for (auto& kv : t->o) { const JV& tv = kv.second; if (tv.t != JV::OBJ) continue; QLTask T; T.name = JS(tv, "name");
        if (const JV* ms = tv.get("maps")) if (ms->t == JV::ARR) for (auto& mm : ms->a) if (mm.t == JV::STR && FindMap(QW(mm.s))) T.maps.push_back(QW(mm.s));
        if (const JV* oa = tv.get("objectives")) if (oa->t == JV::ARR) for (auto& o : oa->a) { if (o.t != JV::OBJ) continue; QLObj O; O.id = JS(o, "id"); O.label = JS(o, "label"); O.type = JS(o, "type");
            if (const JV* la = o.get("locations")) if (la->t == JV::ARR) for (auto& l : la->a) { if (l.t != JV::OBJ) continue; QLoc L; L.map = JS(l, "map"); L.zone = JS(l, "kind") != L"possible"; L.x = QJN(l.get("x")); L.z = QJN(l.get("z")); if (const JV* yv = l.get("y")) if (yv->t == JV::NUM) { L.y = yv->n; L.hasY = true; }
                if (const JV* ol = l.get("outline")) if (ol->t == JV::ARR) for (auto& p : ol->a) if (p.t == JV::ARR && p.a.size() >= 2) L.outline.push_back({QJN(&p.a[0]), QJN(&p.a[1])});
                if (FindMap(L.map)) { O.locs.push_back(L); g_qlLocs[c]++; } else skipped++; }
            if (!O.locs.empty()) T.objs.push_back(O); }
        if (!T.objs.empty()) g_ql[c][QW(kv.first)] = T; }
    Log(L"quest map: %ls loaded, %d quests with %d locations%ls", f.c_str(), (int)g_ql[c].size(), g_qlLocs[c], skipped ? (L", " + std::to_wstring(skipped) + L" on maps without a map file").c_str() : L""); }
static std::wstring QuestMapKey(const std::wstring& title) {   // quest "map" field (Customs, The Lab, Any, ...) -> map key, "" if none
    std::wstring s = Lower(QTrim(title)); if (s.empty() || s == L"any") return L"";
    if (s == L"night factory") s = L"factory"; else if (s == L"labs" || s == L"lab") s = L"the lab"; else if (s == L"streets") s = L"streets of tarkov"; else if (s == L"labyrinth") s = L"the labyrinth";
    for (auto& m : g_maps) if (Lower(m.title) == s || m.key == s) return m.key; return L""; }
// TEMPORARY Season 2 quests (0.9.2): built-in approximate spots for the temporary quests (keyed by their temp_s2_ id)
static const QLTask* TempS2Locs(int cat, const Quest& q) {
    if (cat < 0 || cat > 2 || q.id.rfind(L"temp_s2_", 0) != 0) return nullptr;
    static std::map<std::wstring, QLTask> cache[3]; static bool built[3] = {false, false, false};
    if (!built[cat]) { built[cat] = true; for (auto& t : TempS2List()) { if (!TempS2InTab(t, cat)) continue; QLTask T; T.name = t.name; int k = 0;
        for (auto& o : t.objs) { k++; if (!o.hasLoc || !FindMap(o.loc.map)) continue; QLObj O; O.id = std::wstring(t.id) + L"_o" + std::to_wstring(k); O.label = o.loc.label; O.type = L"visit";
            QLoc L; L.map = o.loc.map; L.zone = false; L.x = o.loc.x; L.y = o.loc.y; L.z = o.loc.z; L.hasY = true; O.locs.push_back(L); T.objs.push_back(O);
            if (std::find(T.maps.begin(), T.maps.end(), L.map) == T.maps.end()) T.maps.push_back(L.map); }
        if (!T.objs.empty()) cache[cat][t.id] = T; } }
    auto it = cache[cat].find(q.id); return it == cache[cat].end() ? nullptr : &it->second; }
static const QLTask* QLTaskOf(int cat, const Quest& q) { QLLoad(cat); if (!q.taskId.empty()) { auto it = g_ql[cat].find(q.taskId); if (it != g_ql[cat].end()) return &it->second; }
    return TempS2Locs(cat, q); }   // TEMPORARY Season 2 quests (0.9.2)
static int QLCount(const QLTask* T, const std::wstring& k, int* objs = nullptr) { int n = 0, o = 0; if (T) for (auto& O : T->objs) { int a = 0; for (auto& L : O.locs) if (L.map == k) a++; n += a; o += a > 0; } if (objs) *objs = o; return n; }
static std::wstring QTitle(const std::wstring& k) { MapDef* m = FindMap(k); return m ? m->title : k; }

struct QVObj { int num = 0; std::wstring label; bool done = false; std::vector<QLoc> locs; };
struct QView { bool on = false, fit = false; int cat = 0, nLoc = 0; std::wstring qid, name, map, other; std::vector<QVObj> objs; int sZoom = 1; double sCu = -1, sCv = -1; RectF banner; std::wstring fMap; int sFloor = -1; bool fSet = false; };
static QView g_qv;
static bool QuestViewActive() { return g_qv.on; }
static void QUpdateMapButtons();
static void QuestViewEnd(const wchar_t* why, bool restore) {
    if (!g_qv.on) return; std::wstring was = g_qv.name; g_qv.on = false;   // v0.5.1: route saved first (highlight already off, so the PNG shows only pins + track); pins / track are never cleared here
    TrackAutoSave(why); g_qv.objs.clear(); g_qvMap.clear(); g_qv.banner = RectF();
    SyncPins(); (void)restore; g_zoom = g_qv.sZoom; g_cu = g_qv.sCu; g_cv = g_qv.sCv;   // always back to the view from before the quest
    if (g_qv.fSet) { if (MapDef* fm = FindMap(g_qv.fMap)) SetFloor(fm, g_qv.sFloor, L"quest highlight cleared"); g_qv.fSet = false; }   // and to the floor from before
    Log(L"quest map: highlight of \"%ls\" cleared (%ls)", was.c_str(), why);
    if (g_hwnd) { Present(); if (g_mini) PresentMini(); } QUpdateMapButtons(); }
// Show quest qi of category cat on the map. mapPref = a map key to use (context menu), "" = automatic. Returns a short status text.
static std::wstring QuestViewShow(int cat, int qi, const std::wstring& mapPref, bool* ok) {
    if (ok) *ok = false; if (cat < 0 || cat > 2 || qi < 0 || qi >= (int)g_qc[cat].q.size()) return L"";
    const Quest& q = g_qc[cat].q[qi]; const QLTask* T = QLTaskOf(cat, q); std::wstring qmap = QuestMapKey(q.map), key = mapPref;
    if (key.empty() && T) { if (!qmap.empty() && QLCount(T, qmap) > 0) key = qmap; else if (!T->maps.empty()) key = T->maps[0]; }
    if (key.empty()) key = qmap;
    if (key.empty() || !FindMap(key)) { if (g_qv.on) QuestViewEnd(L"selected quest has no map", true);
        std::wstring why = q.map.empty() || Lower(q.map) == L"any" ? L"no specific map (Any) and no objective locations" : L"no map file for '" + q.map + L"'";
        Log(L"quest map: \"%ls\" not shown: %ls", q.name.c_str(), why.c_str()); return L"\"" + q.name + L"\": " + why + L" - map not changed"; }
    if (!g_qv.on) { g_qv.sZoom = g_zoom; g_qv.sCu = g_cu; g_qv.sCv = g_cv; }
    g_qvSavedZoom = g_qv.sZoom; g_qv.on = true; g_qv.fit = true; g_qv.cat = cat; g_qv.qid = q.id; g_qv.name = q.name; g_qv.map = key; g_qv.objs.clear(); g_qv.nLoc = 0; g_qv.other.clear();
    if (T) { int seq = 0; for (auto& O : T->objs) { seq++; QVObj v; v.label = O.label; v.num = seq;
            for (size_t i = 0; i < q.objs.size(); i++) if (!O.id.empty() && q.objs[i].taskObjId == O.id) { v.num = (int)i + 1; v.done = q.objs[i].done; break; }
            for (auto& L : O.locs) if (L.map == key) v.locs.push_back(L);
            if (!v.locs.empty()) { g_qv.nLoc += (int)v.locs.size(); g_qv.objs.push_back(v); } }
        for (auto& k : T->maps) if (k != key) g_qv.other += (g_qv.other.empty() ? L"" : L", ") + QTitle(k); }
    std::sort(g_qv.objs.begin(), g_qv.objs.end(), [](const QVObj& a, const QVObj& b) { return a.num < b.num; });
    g_qvMap = key; g_card.on = false; g_menu = 0; g_tip.on = false; SyncPins();
    if (MapDef* fm = FindMap(key)) if (!fm->floors.empty()) {   // floor of the first open objective that has a height (else the first one with a height)
        const QLoc* pick = nullptr; for (int pass = 0; pass < 2 && !pick; pass++) for (auto& o : g_qv.objs) { if (pass == 0 && o.done) continue; for (auto& L : o.locs) if (L.hasY) { pick = &L; break; } if (pick) break; }
        if (pick) { if (!g_qv.fSet || g_qv.fMap != key) { if (g_qv.fSet) if (MapDef* om = FindMap(g_qv.fMap)) SetFloor(om, g_qv.sFloor, L"quest moved to another map"); g_qv.fMap = key; g_qv.sFloor = CurFloor(fm); g_qv.fSet = true; }
            SetFloor(fm, FloorAt(*fm, pick->x, pick->y, pick->z), L"quest objective height"); } }
    std::wstring st = L"\"" + q.name + L"\" on " + QTitle(key) + L": " + (g_qv.objs.empty() ? std::wstring(L"no objective locations in the data (map only)") : std::to_wstring(g_qv.objs.size()) + L" objective(s), " + std::to_wstring(g_qv.nLoc) + L" spot(s)") + (g_qv.other.empty() ? L"" : L"; also on " + g_qv.other);
    Log(L"quest map: show %ls", st.c_str());
    if (g_hwnd) { if (!g_visible || IsIconic(g_hwnd) || !IsWindowVisible(g_hwnd)) ShowWin(); else Present(); if (g_mini) PresentMini(); }
    QUpdateMapButtons(); if (ok) *ok = true; return st; }
// v0.5.1: map switch while a quest is shown: move the highlight to that map if the quest has objectives there (true), else false (caller clears)
static bool QuestViewRetarget(const std::wstring& key, const wchar_t* why) {
    if (!g_qv.on || key.empty()) return false; if (key == g_qv.map) return true; int c = g_qv.cat; if (c < 0 || c > 2) return false;
    for (int i = 0; i < (int)g_qc[c].q.size(); i++) if (g_qc[c].q[i].id == g_qv.qid) { const QLTask* T = QLTaskOf(c, g_qc[c].q[i]); if (!T || QLCount(T, key) <= 0) return false;
        bool ok = false; QuestViewShow(c, i, key, &ok); Log(L"quest map: \"%ls\" moved to %ls (%ls)", g_qv.name.c_str(), key.c_str(), why); return ok; }
    return false; }
// v0.5.1: picking the quest that is already shown clears it; any other quest is shown. Returns true if it is now shown.
static bool QuestViewToggle(int cat, int qi) {
    if (cat >= 0 && cat <= 2 && qi >= 0 && qi < (int)g_qc[cat].q.size() && g_qv.on && g_qv.cat == cat && g_qv.qid == g_qc[cat].q[qi].id) { QuestViewEnd(L"same quest picked again", true); return false; }
    bool ok = false; QuestViewShow(cat, qi, L"", &ok); return ok; }
// Called by Render before it computes the view: frame every highlighted spot (once per Show).
static bool QuestFit(MapDef* m, double mw, double mh) {
    if (!g_qv.on || !g_qv.fit || !m || !m->img || m->key != g_qv.map) return false; g_qv.fit = false;
    double u0 = 1e18, v0 = 1e18, u1 = -1e18, v1 = -1e18; int n = 0; auto add = [&](double x, double z) { double u, v; ToImg(*m, x, z, u, v); u0 = std::min(u0, u); v0 = std::min(v0, v); u1 = std::max(u1, u); v1 = std::max(v1, v); n++; };
    for (auto& o : g_qv.objs) for (auto& L : o.locs) { add(L.x, L.z); for (auto& p : L.outline) add(p.first, p.second); }
    if (!n) { g_zoom = 1; g_cu = g_cv = -1; return true; }
    // keep the spots clear of the banner (top) and the objective list (bottom-left), with room for the labels at the sides
    int rows = mh > 240 ? std::min((int)g_qv.objs.size(), mh > 520 ? 9 : 5) + ((int)g_qv.objs.size() > (mh > 520 ? 9 : 5)) : 0;
    double top = 44, bottom = rows ? 6.0 + 15.0 * rows + 16 : 24;
    double base = FitScale(m, mw, mh), aw = std::max(60.0, mw - 150), ah = std::max(60.0, mh - top - bottom); int cap = std::min(MaxZoomIndex(m), ZoomIndex(std::max(2, m->pinZoom))), best = 0;
    for (int i = 0; i <= cap; i++) { double sc = base * ZOOMS[i]; if ((u1 - u0) * sc <= aw && (v1 - v0) * sc <= ah) best = i; }
    g_zoom = ZOOMS[best]; double sc = base * g_zoom; g_cu = (u0 + u1) / 2; g_cv = (v0 + v1) / 2 + (bottom - top) / 2 / sc;
    if (g_zoom == 1) { /* Render centres 1x on the fit rect anyway */ }
    Log(L"quest map: framed %d point(s) on %ls at %dx (bbox %.0fx%.0f img px)", n, m->key.c_str(), g_zoom, u1 - u0, v1 - v0); return true; }
static const Color QVC(255, 255, 60, 200), QVD(255, 150, 150, 160);   // quest colour (magenta), done objectives grey
static void QDiamond(Graphics& g, float x, float y, float r, Color c, float a = 1.f) {
    PointF d[4] = {{x, y - r}, {x + r, y}, {x, y + r}, {x - r, y}}; SolidBrush b(c); Pen o(Color((BYTE)(255 * a), 0, 0, 0), 3.f); Pen w(Color((BYTE)(255 * a), 255, 255, 255), 1.6f);
    g.DrawPolygon(&o, d, 4); g.FillPolygon(&b, d, 4); g.DrawPolygon(&w, d, 4); }
static void QCenterText(Graphics& g, const std::wstring& s, float x, float y, float size, Color c) {
    FontFamily ff(L"Segoe UI"); Font f(&ff, size, FontStyleBold, UnitPixel); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    SolidBrush b(c); g.DrawString(s.c_str(), -1, &f, RectF(x - 20, y - 10, 40, 20), &sf, &b); }
// Draws the highlight into any view (main window: labels, banner, list; mini HUD: markers only).
static void QuestDrawOverlay(Graphics& g, MapDef* m, double u0, double v0, double sc, float mx, float my, float mw, float mh, bool full) {
    if (!g_qv.on || !m || m->key != g_qv.map) { if (full) g_qv.banner = RectF(); return; }
    auto S = [&](double x, double z, float& sx, float& sy) { double u, v; ToImg(*m, x, z, u, v); sx = (float)(mx + (u - u0) * sc); sy = (float)(my + (v - v0) * sc); MiniMapXY(sx, sy); };
    auto in = [&](float x, float y, float pad) { return x >= mx - pad && x <= mx + mw + pad && y >= my - pad && y <= my + mh + pad; };
    float k = LySz(LY_QUESTS); const Color QVCs = NotExtractGreen(LyCol(LY_QUESTS, QVC));   // v0.5.0 Layers: quest highlight size / colour
    auto Off = [&](const QLoc& L) { return L.hasY && OffFloor(m, L.x, L.y, L.z); };   // spot on another floor than the one shown: faded
    auto Fd = [](Color c, bool off) { return off ? Color((BYTE)(c.GetA() * 0.35f), c.GetR(), c.GetG(), c.GetB()) : c; };
    for (auto& o : g_qv.objs) { Color c0 = o.done ? QVD : QVCs;   // zone outlines
        for (auto& L : o.locs) { if (L.outline.size() < 3) continue; bool off = Off(L); Color c = Fd(c0, off); std::vector<PointF> p; for (auto& q : L.outline) { float x, y; S(q.first, q.second, x, y); p.push_back(PointF(x, y)); }
            SolidBrush fb(Color(o.done ? 30 : 55, c.GetR(), c.GetG(), c.GetB())); g.FillPolygon(&fb, p.data(), (INT)p.size());
            Pen ob(Color(off ? 70 : 200, 0, 0, 0), 3.5f * k); g.DrawPolygon(&ob, p.data(), (INT)p.size()); Pen op(c, 2.f * k); g.DrawPolygon(&op, p.data(), (INT)p.size()); } }
    struct Lab { float x, y; std::wstring s; Color c; }; std::vector<Lab> labs;
    struct Mk { float x, y; bool zone, outl, done; std::wstring nums; bool off; }; std::vector<Mk> mks;   // spots at the same place share one marker ("1,2")
    for (auto& o : g_qv.objs) { bool labelled = false; std::wstring num = std::to_wstring(o.num);
        for (auto& L : o.locs) { float x, y; S(L.x, L.z, x, y); if (!in(x, y, 12)) continue; bool merged = false;
            bool off = Off(L); for (auto& q : mks) if (q.zone == L.zone && q.off == off && fabsf(q.x - x) < 5 && fabsf(q.y - y) < 5) { if ((L"," + q.nums + L",").find(L"," + num + L",") == std::wstring::npos) q.nums += L"," + num; q.done = q.done && o.done; merged = true; break; }
            if (!merged) mks.push_back({x, y, L.zone, L.outline.size() >= 3, o.done, num, off});
            if (full && !labelled) { int lf = L.hasY && !m->floors.empty() ? FloorAt(*m, L.x, L.y, L.z) : -1; labs.push_back({x, y, num + L"  " + o.label + (lf >= 0 ? L"  [" + FloorName(m, lf) + L"]" : L"") + (o.done ? L"  \u2713" : L""), o.done ? QVD : QVCs}); labelled = true; } } }
    for (auto& q : mks) { Color c = Fd(q.done ? QVD : QVCs, q.off); float fs = (q.nums.size() > 2 ? 9.f : 10.5f) * k;
        if (q.zone) { float r = (q.nums.size() > 2 ? 13.f : 11.f) * k; QDiamond(g, q.x, q.y, r, c, q.off ? 0.35f : 1.f); if (full || k > 0.7f) QCenterText(g, q.nums, q.x, q.y + 0.5f, fs, Fd(Color(255, 255, 255, 255), q.off)); }
        else { float r = 7.f * k; Pen o2(Color(q.off ? 90 : 255, 0, 0, 0), 4.f * k); Pen p2(c, 2.6f * k); g.DrawEllipse(&o2, q.x - r, q.y - r, 2 * r, 2 * r); g.DrawEllipse(&p2, q.x - r, q.y - r, 2 * r, 2 * r);
            SolidBrush cb(c); g.FillEllipse(&cb, q.x - 2.f, q.y - 2.f, 4.f, 4.f); if (full) Text(g, q.nums + L"?", q.x + r + 1, q.y - 7, 10.f, c, true); } }
    if (!full) return;
    std::vector<RectF> used; for (auto& o : g_qv.objs) for (auto& L : o.locs) { float x, y; S(L.x, L.z, x, y); used.push_back(RectF(x - 12, y - 12, 24, 24)); }
    for (auto& lb : labs) { float w = TextW(lb.s, 11.f, true) + 10, h = 17;   // label boxes: right of the marker, else left / above / below; skipped if all collide
        RectF cand[6] = {RectF(lb.x + 15, lb.y - h / 2, w, h), RectF(lb.x - 15 - w, lb.y - h / 2, w, h), RectF(lb.x - w / 2, lb.y - 16 - h, w, h), RectF(lb.x - w / 2, lb.y + 16, w, h), RectF(lb.x + 15, lb.y - h - 6, w, h), RectF(lb.x + 15, lb.y + 6, w, h)};
        for (auto& r : cand) { bool hit = r.X < mx || r.Y < my + 30 || r.GetRight() > mx + mw || r.GetBottom() > my + mh; for (auto& u : used) if (!hit && r.IntersectsWith(u)) hit = true; if (hit) continue;
            SolidBrush bg(Color(215, 16, 10, 20)); g.FillRectangle(&bg, r); Pen bp(lb.c, 1.f); g.DrawRectangle(&bp, r); Text(g, lb.s, r.X + 5, r.Y + 1, 11.f, Color(255, 255, 235, 250), true, false); used.push_back(r); break; } }
    // banner (click it to clear) + numbered objective list
    std::wstring t = L"QUEST  " + g_qv.name + L"   \u00b7   " + (g_qv.objs.empty() ? std::wstring(L"no objective locations in the data (map only)") : std::to_wstring(g_qv.objs.size()) + L" objective(s), " + std::to_wstring(g_qv.nLoc) + L" spot(s)")
        + (g_qv.other.empty() ? L"" : L"   \u00b7   also on " + g_qv.other) + L"   \u00b7   Esc / click here = clear";
    float bw = std::min(mw - 12, TextW(t, 12.f, true) + 20); g_qv.banner = RectF(mx + 6, my + 6, bw, 22);
    { SolidBrush bg(Color(235, 26, 8, 30)); g.FillRectangle(&bg, g_qv.banner); SolidBrush st(QVCs); g.FillRectangle(&st, mx + 6, my + 6, 4.f, 22.f); Pen bp(QVCs, 1.f); g.DrawRectangle(&bp, g_qv.banner);
      FontFamily ff(L"Segoe UI"); Font f(&ff, 12.f, FontStyleBold, UnitPixel); StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisCharacter); sf.SetFormatFlags(StringFormatFlagsNoWrap);
      SolidBrush tb(Color(255, 255, 230, 250)); g.DrawString(t.c_str(), -1, &f, RectF(mx + 14, my + 9, bw - 16, 17), &sf, &tb); }
    if (!g_qv.objs.empty() && mh > 240) { int n = std::min((int)g_qv.objs.size(), mh > 520 ? 9 : 5); float lw = 0; std::vector<std::wstring> ln;
        for (int i = 0; i < n; i++) { auto& o = g_qv.objs[i]; ln.push_back(std::to_wstring(o.num) + L"  " + o.label + (o.done ? L"  \u2713" : L"") + (o.locs[0].zone || o.locs.size() < 2 ? L"" : L"  (one of " + std::to_wstring(o.locs.size()) + L" spots)")); lw = std::max(lw, TextW(ln.back(), 11.f, false)); }
        if ((int)g_qv.objs.size() > n) ln.push_back(L"+" + std::to_wstring(g_qv.objs.size() - n) + L" more");
        float w = std::min(std::min(mw - 12.f, mw * 0.36f), lw + 16), h = 6.f + 15.f * ln.size(), x = mx + 6, y = my + mh - h - 10.f;
        if (y < my + 32.f) y = my + 32.f;
        SolidBrush bg(Color(205, 16, 10, 20)); g.FillRectangle(&bg, x, y, w, h); Pen bp(Color(180, QVCs.GetR(), QVCs.GetG(), QVCs.GetB()), 1.f); g.DrawRectangle(&bp, x, y, w, h);
        FontFamily ff(L"Segoe UI"); Font f(&ff, 11.f, FontStyleRegular, UnitPixel); StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisCharacter); sf.SetFormatFlags(StringFormatFlagsNoWrap);
        for (size_t i = 0; i < ln.size(); i++) { bool dn = i < (size_t)n && g_qv.objs[i].done; SolidBrush tb(dn ? Color(255, 160, 160, 170) : Color(255, 240, 225, 245)); g.DrawString(ln[i].c_str(), -1, &f, RectF(x + 8, y + 3 + 15.f * i, w - 12, 15), &sf, &tb); } }
}
static void QuestDrawMain(Graphics& g, MapDef* m, float mx, float my, float mw, float mh) { QuestDrawOverlay(g, m, g_vU0, g_vV0, g_vSc, mx, my, mw, mh, true); }

// ---------------------------------------------------------------- pinned quests (Quest Stacker): stay across screenshots, raids and restarts
struct QPinRec { int cat = 0; std::wstring key; };
static std::vector<QPinRec> g_qPins;
static bool g_qPinsLoaded = false;
static const Color QPIN_COL[8] = {
    Color(255, 255, 60, 200), Color(255, 0, 196, 255), Color(255, 255, 176, 32), Color(255, 186, 120, 255),
    Color(255, 255, 96, 48), Color(255, 72, 120, 255), Color(255, 255, 214, 64), Color(255, 255, 120, 184) };
static std::wstring QuestPinKeyOf(const Quest& q) { return q.taskId.empty() ? q.id : q.taskId; }
static bool QuestPinSame(const QPinRec& p, int cat, const Quest& q) { return p.cat == cat && (p.key == q.id || (!q.taskId.empty() && p.key == q.taskId)); }
static void QuestPinsSave() {
    std::wstring s; for (auto& p : g_qPins) { if (!s.empty()) s += L";"; s += std::to_wstring(p.cat) + L":" + p.key; }
    IniSet(L"quests", L"pinned", s);
}
static void QuestPinsLoad() {
    if (g_qPinsLoaded) return; g_qPinsLoaded = true; g_qPins.clear();
    std::wstring s = IniGet(g_ini, L"quests", L"pinned", L""); size_t a = 0;
    while (a < s.size()) { size_t e = s.find(L';', a); std::wstring tok = s.substr(a, e == std::wstring::npos ? std::wstring::npos : e - a); a = e == std::wstring::npos ? s.size() : e + 1;
        size_t c = tok.find(L':'); if (c == std::wstring::npos || c == 0) continue; int cat = _wtoi(tok.substr(0, c).c_str()); std::wstring key = tok.substr(c + 1);
        if (cat < 0 || cat > 2 || key.empty()) continue; g_qPins.push_back({cat, key}); }
}
static Quest* QuestPinFind(const QPinRec& p) { if (p.cat < 0 || p.cat > 2) return nullptr; for (auto& q : g_qc[p.cat].q) if (q.id == p.key || q.taskId == p.key) return &q; return nullptr; }
static bool QuestOnMap(const Quest& q, const std::wstring& mapKey) {
    std::wstring s = q.map; size_t a = 0;
    while (a <= s.size()) { size_t e = s.find(L',', a); std::wstring part = QTrim(s.substr(a, e == std::wstring::npos ? std::wstring::npos : e - a));
        if (QuestMapKey(part) == mapKey) return true; if (e == std::wstring::npos) break; a = e + 1; }
    return false;
}
static bool QuestLocReal(const QLoc& L) { return !(L.outline.empty() && fabs(L.x) < 1e-4 && fabs(L.z) < 1e-4); }
struct QPinSpot { int num; Color col; std::wstring quest, obj; double x, y, z; bool hasY, zone, done = false; std::vector<std::pair<double, double>> outline; };
struct QPinRow { int num; Color col; std::wstring name; bool markers; };
static void QuestPinsSweep() {
    QuestPinsLoad(); QEnsureLoaded(); bool dirty = false;
    for (size_t i = 0; i < g_qPins.size();) { Quest* q = QuestPinFind(g_qPins[i]); if (q && QStatusIdx(q->status) == 3) { g_qPins.erase(g_qPins.begin() + (ptrdiff_t)i); dirty = true; } else i++; }
    if (dirty) QuestPinsSave();
}
static void QuestPinsFor(const std::wstring& mapKey, std::vector<QPinRow>& rows, std::vector<QPinSpot>& spots) {
    rows.clear(); spots.clear(); QuestPinsSweep(); int n = 0;
    for (auto& p : g_qPins) { Quest* q = QuestPinFind(p); if (!q || QStatusIdx(q->status) == 3) continue;
        const QLTask* T = QLTaskOf(p.cat, *q); std::vector<QPinSpot> add; bool on = QuestOnMap(*q, mapKey);
        if (T) for (auto& O : T->objs) { std::wstring obj = O.label.empty() ? O.type : O.label;
            bool done = false;
            for (size_t i = 0; i < q->objs.size(); i++) if (!O.id.empty() && q->objs[i].taskObjId == O.id) { obj = q->objs[i].text; done = q->objs[i].done; break; }
            for (auto& L : O.locs) if (L.map == mapKey && QuestLocReal(L)) { on = true; QPinSpot s; s.quest = q->name; s.obj = obj.empty() ? L"Objective" : obj; s.x = L.x; s.y = L.y; s.z = L.z; s.hasY = L.hasY; s.zone = L.zone; s.done = done; s.outline = L.outline; add.push_back(s); } }
        if (!on) continue; n++; Color col = QPIN_COL[(n - 1) % 8];
        rows.push_back({n, col, q->name, !add.empty()});
        for (auto& s : add) { s.num = n; s.col = col; spots.push_back(s); } }
}
static bool QuestPinOn(int cat, const Quest& q) { QuestPinsLoad(); for (auto& p : g_qPins) if (QuestPinSame(p, cat, q)) return true; return false; }
static void QuestPinSet(int cat, int qi, bool on) {
    if (cat < 0 || cat > 2 || qi < 0 || qi >= (int)g_qc[cat].q.size()) return; Quest& q = g_qc[cat].q[qi]; QuestPinsLoad();
    if (on && QStatusIdx(q.status) == 3) return;
    std::wstring key = QuestPinKeyOf(q); bool have = false;
    for (size_t i = 0; i < g_qPins.size();) { if (QuestPinSame(g_qPins[i], cat, q)) { have = true; if (!on) { g_qPins.erase(g_qPins.begin() + (ptrdiff_t)i); continue; } } i++; }
    if (on && !have) g_qPins.push_back({cat, key});
    if (on == have && on) return; QuestPinsSave(); if (g_hwnd) { Present(); if (g_mini) PresentMini(); }
    Log(L"quest pin: \"%ls\" %ls", q.name.c_str(), on ? L"pinned" : L"unpinned");
}
static void QuestPinClear() { QuestPinsLoad(); g_qPins.clear(); QuestPinsSave(); if (g_hwnd) { Present(); if (g_mini) PresentMini(); } Log(L"quest pin: cleared"); }
static void QuestPinDropKey(int cat, const std::wstring& key) {
    if (key.empty()) return; QuestPinsLoad(); size_t n = g_qPins.size();
    g_qPins.erase(std::remove_if(g_qPins.begin(), g_qPins.end(), [&](const QPinRec& p) { return p.cat == cat && p.key == key; }), g_qPins.end());
    if (g_qPins.size() != n) { QuestPinsSave(); if (g_hwnd) { Present(); if (g_mini) PresentMini(); } }
}
static void QuestPinDropDone(int cat, const Quest& q) { QuestPinDropKey(cat, q.id); if (!q.taskId.empty()) QuestPinDropKey(cat, q.taskId); }
static void QuestPinDraw(Graphics& g, MapDef* m, double u0, double v0, double sc, float mx, float my, float mw, float mh, bool full) {
    if (!m || !LyOn(LY_QUESTS)) return; std::vector<QPinRow> rows; std::vector<QPinSpot> spots; QuestPinsFor(m->key, rows, spots); if (rows.empty()) return;
    auto S = [&](double x, double z, float& sx, float& sy) { double u, v; ToImg(*m, x, z, u, v); sx = (float)(mx + (u - u0) * sc); sy = (float)(my + (v - v0) * sc); MiniMapXY(sx, sy); };
    float k = LySz(LY_QUESTS);   // v0.9.6: no minimap shrink for quest pins
    for (auto& s : spots) { float x, y; S(s.x, s.z, x, y); bool off = s.hasY && OffFloor(m, s.x, s.y, s.z); Color c = off ? Color((BYTE)(s.col.GetA() * 0.35f), s.col.GetR(), s.col.GetG(), s.col.GetB()) : s.col;
        if (s.outline.size() >= 3) { std::vector<PointF> p; for (auto& q : s.outline) { float px, py; S(q.first, q.second, px, py); p.push_back(PointF(px, py)); }
            SolidBrush fb(Color(off ? 28 : 50, c.GetR(), c.GetG(), c.GetB())); g.FillPolygon(&fb, p.data(), (INT)p.size()); Pen op(c, 1.6f * k); g.DrawPolygon(&op, p.data(), (INT)p.size()); }
        float r = 11.f * k; QDiamond(g, x, y, r, c, off ? 0.35f : 1.f); QCenterText(g, std::to_wstring(s.num), x, y + 0.5f, 10.f * k, Color(off ? 90 : 255, 255, 255, 255)); }
    if (!full) return;
    int n = std::min((int)rows.size(), 8); float lw = 0; std::vector<std::wstring> ln;
    for (int i = 0; i < n; i++) { std::wstring t = std::to_wstring(rows[i].num) + L"  " + rows[i].name + (rows[i].markers ? L"" : L"  (no map spot)"); if (t.size() > 42) t = t.substr(0, 40) + L".."; ln.push_back(t); lw = std::max(lw, TextW(t, 11.f, true)); }
    if ((int)rows.size() > n) ln.push_back(L"+" + std::to_wstring((int)rows.size() - n) + L" more");
    float w = std::min(std::min(mw - 16.f, mw * 0.36f), lw + 28.f), h = 8.f + 16.f * ln.size(), x = mx + mw - w - 8.f, y = my + 8.f;
    if (y + h > my + mh - 8.f) h = std::max(24.f, my + mh - 8.f - y);
    SolidBrush bg(Color(220, 16, 18, 22)); g.FillRectangle(&bg, x, y, w, h); Pen edge(Color(255, 220, 224, 230), 1.f); g.DrawRectangle(&edge, x, y, w, h);
    FontFamily ff(L"Segoe UI"); Font f(&ff, 11.f, FontStyleBold, UnitPixel);
    for (size_t i = 0; i < ln.size(); i++) { float ry = y + 4.f + 16.f * i;
        if (i < (size_t)n) { SolidBrush cb(rows[i].col); g.FillRectangle(&cb, x + 6.f, ry + 2.f, 10.f, 10.f); }
        SolidBrush tb(Color(255, 245, 245, 248)); g.DrawString(ln[i].c_str(), -1, &f, PointF(x + 20.f, ry), &tb); }
}
static bool QuestPinHover(MapDef* m, double u0, double v0, double sc, float mx, float my, float x, float y, std::wstring& txt, double& wx, double& wz) {
    if (!m || !LyOn(LY_QUESTS)) return false; std::vector<QPinRow> rows; std::vector<QPinSpot> spots; QuestPinsFor(m->key, rows, spots);
    double best = 12.0 * 12.0; const QPinSpot* hit = nullptr;
    for (auto& s : spots) { double u, v; ToImg(*m, s.x, s.z, u, v); double dx = mx + (u - u0) * sc - x, dy = my + (v - v0) * sc - y; double d = dx * dx + dy * dy; if (d < best) { best = d; hit = &s; } }
    if (!hit) return false; txt = std::to_wstring(hit->num) + L"  " + hit->quest + L" — " + hit->obj;
    if (!m->floors.empty()) { int fi = hit->hasY ? FloorAt(*m, hit->x, hit->y, hit->z) : -1; txt += L" — " + FloorHoverCode(m, fi); }
    wx = hit->x; wz = hit->z; return true; }

struct QPinView { int num = 0; int rgb = 0; std::wstring name; bool legendOnly = false; int markers = 0; std::wstring tip; };
static std::vector<QPinView> QuestPinViews(const std::wstring& mapKey) {
    std::vector<QPinRow> rows; std::vector<QPinSpot> spots; QuestPinsFor(mapKey, rows, spots); std::vector<QPinView> v;
    for (auto& r : rows) { QPinView o; o.num = r.num; o.rgb = (r.col.GetR() << 16) | (r.col.GetG() << 8) | r.col.GetB(); o.name = r.name; o.legendOnly = !r.markers; int mk = 0;
        for (auto& s : spots) if (s.num == r.num) { mk++; if (o.tip.empty()) o.tip = std::to_wstring(s.num) + L"  " + s.quest + L" — " + s.obj; } o.markers = mk; v.push_back(o); }
    return v; }
static int QuestPinCount() { QuestPinsLoad(); return (int)g_qPins.size(); }
static void QuestPinAims(const std::wstring& mapKey, double px, double pz, std::vector<QPinAim>& out) {
    out.clear(); std::vector<QPinRow> rows; std::vector<QPinSpot> spots; QuestPinsFor(mapKey, rows, spots);
    for (auto& r : rows) { const QPinSpot* best = nullptr; double bd = 1e18;
        for (auto& s : spots) if (s.num == r.num && !s.done) { double d = hypot(s.x - px, s.z - pz); if (d < bd) { bd = d; best = &s; } }
        if (!best) for (auto& s : spots) if (s.num == r.num) { double d = hypot(s.x - px, s.z - pz); if (d < bd) { bd = d; best = &s; } }
        if (best) out.push_back({(r.col.GetR() << 16) | (r.col.GetG() << 8) | r.col.GetB(), r.num, best->x, best->z}); }
}
static bool QuestPinTwoOn(const std::wstring& mapKey) {
    QEnsureLoaded(); int cat = 1; QLLoad(cat); auto& Q = g_qc[cat].q; int a = -1, b = -1;
    for (int i = 0; i < (int)Q.size(); i++) { const QLTask* T = QLTaskOf(cat, Q[i]); if (!T || QLCount(T, mapKey) <= 0) continue; if (a < 0) a = i; else if (Q[i].id != Q[a].id) { b = i; break; } }
    if (a < 0 || b < 0) return false; QuestPinSet(cat, a, true); QuestPinSet(cat, b, true); return QuestPinViews(mapKey).size() >= 2;
}
static void QuestPinsResetLoaded() { g_qPinsLoaded = false; g_qPins.clear(); }
static bool QuestBannerHit(int x, int y) { return g_qv.on && LyOn(LY_QUESTS) && g_qv.banner.Width > 0 && g_qv.banner.Contains((REAL)x, (REAL)y); }
// Short "where is it" text for the manager's details pane.
static std::wstring QuestMapSummary(int cat, int qi) {
    if (cat < 0 || cat > 2 || qi < 0 || qi >= (int)g_qc[cat].q.size()) return L""; const Quest& q = g_qc[cat].q[qi]; const QLTask* T = QLTaskOf(cat, q);
    if (T && !T->maps.empty()) { std::wstring s = L"On the map: "; for (size_t i = 0; i < T->maps.size(); i++) { int no = 0, n = QLCount(T, T->maps[i], &no); s += (i ? L", " : L"") + QTitle(T->maps[i]) + L" (" + std::to_wstring(no) + L" obj / " + std::to_wstring(n) + L" spots)"; } return s; }
    std::wstring k = QuestMapKey(q.map); if (!k.empty()) return L"On the map: no objective locations in the data - opens " + QTitle(k) + L" only";
    return L"On the map: no specific map / no locations"; }
// Context-menu helper: the maps a quest can be shown on (with locations first, then the quest's own map).
static std::vector<std::pair<std::wstring, int>> QuestMapsFor(int cat, int qi) {
    std::vector<std::pair<std::wstring, int>> v; if (cat < 0 || cat > 2 || qi < 0 || qi >= (int)g_qc[cat].q.size()) return v; const Quest& q = g_qc[cat].q[qi]; const QLTask* T = QLTaskOf(cat, q);
    if (T) for (auto& k : T->maps) v.push_back({k, QLCount(T, k)}); std::wstring k = QuestMapKey(q.map); bool have = false; for (auto& p : v) if (p.first == k) have = true; if (!k.empty() && !have) v.push_back({k, 0}); return v; }
// Drop the cached tarkov.dev spot files so the next quest click reads what Update quests just wrote. reshown = the quest on the map had its spots changed.
static void QuestLocsInvalidate() { for (int c = 0; c < 3; c++) g_qlTried[c] = false; }
static void QuestLocsReshow() {
    if (!g_qv.on || g_qv.cat < 0 || g_qv.cat > 2) return; int c = g_qv.cat; std::wstring pref = g_qv.map;
    for (int i = 0; i < (int)g_qc[c].q.size(); i++) if (g_qc[c].q[i].id == g_qv.qid) { bool ok = false; QuestViewShow(c, i, pref, &ok); return; } }

// ---- --render-quest <pve|pvp|pvp_season|0..2> <taskId | quest name> <out.png> <width> [map=<key>] [layers=<mask>] [zoom=<n>]   offline check of the quest view
static int QuestRenderCli(int argc, LPWSTR* argv) {
    std::wstring cs = argv[2]; int c = cs == L"pve" || cs == L"0" ? 0 : cs == L"pvp" || cs == L"1" ? 1 : 2; QEnsureLoaded(); QLLoad(c);
    std::wstring want = argv[3], out = argv[4], mapPref; int qi = -1; g_W = std::max(400, _wtoi(argv[5])); g_collapsed = false; g_layers = 0; g_poi = 3; g_zoom = 1; g_cu = g_cv = -1; int forceZoom = 0;
    for (int i = 6; i < argc; i++) { if (wcsncmp(argv[i], L"map=", 4) == 0) mapPref = argv[i] + 4; else if (wcsncmp(argv[i], L"layers=", 7) == 0) g_layers = _wtoi(argv[i] + 7); else if (wcsncmp(argv[i], L"zoom=", 5) == 0) forceZoom = _wtoi(argv[i] + 5); else if (wcsncmp(argv[i], L"poi=", 4) == 0) g_poi = _wtoi(argv[i] + 4); }
    auto& Q = g_qc[c].q; for (int i = 0; i < (int)Q.size() && qi < 0; i++) if (Q[i].taskId == want || Lower(Q[i].name) == Lower(want)) qi = i;
    for (int i = 0; i < (int)Q.size() && qi < 0; i++) if (Lower(Q[i].name).find(Lower(want)) != std::wstring::npos) qi = i;
    FILE* f = _wfopen((out + L".txt").c_str(), L"w, ccs=UTF-8"); if (!f) return 3;
    if (qi < 0) { fwprintf(f, L"quest not found: %ls\n", want.c_str()); fclose(f); return 2; }
    bool ok = false; std::wstring st = QuestViewShow(c, qi, mapPref, &ok); fwprintf(f, L"quest: %ls  taskId=%ls  map field=%ls\nstatus: %ls\nactive=%d curmap=%ls\n", Q[qi].name.c_str(), Q[qi].taskId.c_str(), Q[qi].map.c_str(), st.c_str(), (int)ok, CurMap().c_str());
    MapDef* m = FindMap(CurMap()); if (!m) { fclose(f); return ok ? 4 : 5; }
    int H = FrameHeight(m); bool saved = false;
    { Bitmap b(g_W, H, PixelFormat32bppPARGB); g_curW = g_W; g_curH = H; Render(b, g_W, H, m, {});
      if (forceZoom > 0) { g_zoom = ClampZoom(forceZoom, m); Render(b, g_W, H, m, {}); }
      fwprintf(f, L"view: zoom=%dx sc=%.4f u0=%.1f v0=%.1f size=%dx%d\n", g_zoom, g_vSc, g_vU0, g_vV0, g_W, H);
      for (auto& o : g_qv.objs) for (auto& L : o.locs) { double u, v; ToImg(*m, L.x, L.z, u, v); double sx = g_vMx + (u - g_vU0) * g_vSc, sy = g_vMy + (v - g_vV0) * g_vSc;
          const Poi* best = nullptr; double bd = 1e18; for (auto& p : m->pois) if (p.kind == P_PLACE) { double d = hypot(p.x - L.x, p.z - L.z); if (d < bd) { bd = d; best = &p; } }
          fwprintf(f, L"  obj %d [%ls] %ls: world x=%.1f z=%.1f -> img %.1f,%.1f -> screen %.0f,%.0f%ls | nearest place label: %ls (%.0f m)\n", o.num, L.zone ? L"zone" : L"possible", o.label.c_str(), L.x, L.z, u, v, sx, sy,
              L.outline.size() >= 3 ? (L"  outline " + std::to_wstring(L.outline.size()) + L" pts").c_str() : L"", best ? best->text.c_str() : L"-", bd); }
      saved = SavePng(b, out); }
    fwprintf(f, L"saved=%d\n", (int)saved); fclose(f); for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; } return saved ? 0 : 1; }

// ---- self test of the jump (called by QuestSelfTest with the manager open; no map window exists in the test)
static int QuestMapSelfTest(const std::wstring& outdir, const std::function<void(bool, const std::wstring&)>& CHECK) {
    for (int c = 0; c < 3; c++) { g_qlTried[c] = false; QLLoad(c); CHECK(g_ql[c].size() > 100 && g_qlLocs[c] > 300, std::wstring(L"map: ") + g_qc[c].label + L" location file loaded (" + std::to_wstring(g_ql[c].size()) + L" quests, " + std::to_wstring(g_qlLocs[c]) + L" spots)"); }
    std::wstring before = CurMap(); int c = 1; auto& Q = g_qc[c].q; auto qi_ok = [&](int i) { return i >= 0 && i < (int)Q.size(); };
    auto findQ = [&](const wchar_t* map, bool withLocs) { for (int i = 0; i < (int)Q.size(); i++) { const QLTask* T = QLTaskOf(c, Q[i]); bool has = T && QLCount(T, QuestMapKey(Q[i].map)) > 0;
            if (Lower(Q[i].map) == Lower(map) && (withLocs ? has : !T)) return i; } return -1; };
    const wchar_t* maps[4] = {L"Customs", L"Woods", L"Shoreline", L"The Lab"}; const wchar_t* keys[4] = {L"customs", L"woods", L"shoreline", L"the-lab"};
    for (int k = 0; k < 4; k++) { int qi = findQ(maps[k], true); if (qi < 0) { CHECK(false, std::wstring(L"map: no PvP quest with locations on ") + maps[k]); continue; }
        bool ok = false; std::wstring st = QuestViewShow(c, qi, L"", &ok); MapDef* m = FindMap(CurMap());
        CHECK(ok && CurMap() == keys[k] && !g_qv.objs.empty(), L"map: \"" + Q[qi].name + L"\" -> " + CurMap() + L", " + std::to_wstring(g_qv.objs.size()) + L" objective(s) highlighted");
        if (m && m->img) { int sw = g_W, sh = g_H, scw = g_curW, sch = g_curH; g_W = 900; g_H = 0; int H = FrameHeight(m); bool inside = true; int n = 0;
            { Bitmap b(900, H, PixelFormat32bppPARGB); g_curW = 900; g_curH = H; Render(b, 900, H, m, {});
              for (auto& o : g_qv.objs) for (auto& L : o.locs) { double u, v; ToImg(*m, L.x, L.z, u, v); double sx = g_vMx + (u - g_vU0) * g_vSc, sy = g_vMy + (v - g_vV0) * g_vSc; n++; if (sx < g_vMx || sy < g_vMy || sx > g_vMx + g_vMw || sy > g_vMy + g_vMh) inside = false; }
              SavePng(b, outdir + L"\\questmap_" + keys[k] + L".png"); }
            CHECK(inside && n > 0, L"map: " + std::wstring(maps[k]) + L" view framed all " + std::to_wstring(n) + L" spot(s) at " + std::to_wstring(g_zoom) + L"x (questmap_" + keys[k] + L".png)");
            g_W = sw; g_H = sh; g_curW = scw; g_curH = sch; } }
    QuestViewEnd(L"self test", true); CHECK(!QuestViewActive() && CurMap() == before, L"map: clear -> highlight off, map back to '" + before + L"'");
    { int qi = -1; for (int i = 0; i < (int)Q.size() && qi < 0; i++) if (Lower(Q[i].map) == L"any" && !QLTaskOf(c, Q[i])) qi = i;
      if (qi >= 0) { bool ok = true; QuestViewShow(c, qi, L"", &ok); CHECK(!ok && !QuestViewActive() && CurMap() == before, L"map: 'Any' quest without locations (\"" + Q[qi].name + L"\") leaves the map alone"); } }
    { int qi = findQ(L"Woods", false); if (qi < 0) qi = findQ(L"Customs", false);
      if (qi >= 0) { bool ok = false; QuestViewShow(c, qi, L"", &ok); CHECK(ok && g_qv.objs.empty() && CurMap() == QuestMapKey(Q[qi].map), L"map: quest without locations (\"" + Q[qi].name + L"\") opens " + CurMap() + L" only"); QuestViewEnd(L"self test", true); } }
    if (g_qHwnd) {   // click in the list -> jump (follow), Clear map button, Esc
        QSwitchTab(c); SendMessageW(GetDlgItem(g_qHwnd, QC_FOLLOW), BM_SETCHECK, BST_CHECKED, 0); g_qTestFollow = true; int qi = findQ(L"Shoreline", true);
        if (qi >= 0) { QSelectByName(Q[qi].name); QPump(500); CHECK(QuestViewActive() && g_qv.qid == Q[qi].id && CurMap() == L"shoreline", L"map: selecting \"" + Q[qi].name + L"\" in the list jumps to Shoreline");
            CHECK(IsWindowEnabled(GetDlgItem(g_qHwnd, QC_CLEARMAP)) != 0, L"map: 'Clear map' enabled while highlighted"); QShot(g_qHwnd, outdir + L"\\quests_with_map_buttons.png");
            QClick(g_qHwnd, QC_CLEARMAP); QPump(50); CHECK(!QuestViewActive() && CurMap() == before, L"map: 'Clear map' button clears it");
            QClick(g_qHwnd, QC_SHOWMAP); QPump(50); CHECK(QuestViewActive(), L"map: 'Show on map' button shows it again");
            SetWindowTextW(GetDlgItem(g_qHwnd, QC_SEARCH), L""); QPump(30); SendMessageW(g_qHwnd, WM_COMMAND, IDCANCEL, 0); QPump(30); CHECK(!QuestViewActive(), L"map: Esc in the manager clears it"); }
        g_qTestFollow = false; SendMessageW(GetDlgItem(g_qHwnd, QC_FOLLOW), BM_SETCHECK, IniD(L"quests", L"follow_map", 1) != 0 ? BST_CHECKED : BST_UNCHECKED, 0); }
    {   // v0.5.1: clearing - toggle, Clear button, map switch rules, Layers toggle, track auto-save (no duplicates), pins + track kept
        std::wstring keepManual = g_manual; int qc = findQ(L"Customs", true);
        if (qi_ok(qc)) { g_manual = L"customs"; g_qvMap.clear(); SyncPins(); std::wstring td = outdir + L"\\tracks"; g_trackDirOverride = td; CreateDirectoryW(td.c_str(), nullptr);
            auto nFiles = [&]() { int n = 0; WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW((td + L"\\*.csv").c_str(), &fd); if (fh != INVALID_HANDLE_VALUE) { do n++; while (FindNextFileW(fh, &fd)); FindClose(fh); } return n; };
            g_pins = {Pin{100, 1, -50, 0, 1, L"t1"}, Pin{120, 1, -40, 1, 0, L"t2"}}; g_trk.clear(); for (int i = 0; i < 3; i++) g_trk.push_back(TPt{100.0 + 10 * i, 1, -60.0 + 5 * i, 0, 1, 1, L"tr" + std::to_wstring(i)}); g_trackOn = true; g_trkSavedSig.clear();
            int f0 = nFiles(); bool sh = QuestViewToggle(c, qc); CHECK(sh && QuestViewActive() && CurMap() == L"customs", L"clear: pick \"" + Q[qc].name + L"\" -> shown on Customs");
            { auto bs = Buttons(900, 600, FindMap(L"customs")); bool has = false; for (auto& b : bs) if (b.id == B_QCLEAR) has = true; CHECK(has, L"clear: '\u2715 Clear quest' button in the bar while a quest is shown"); }
            LyStyle ls = g_ly[LY_QUESTS]; g_ly[LY_QUESTS].on = false; g_qv.banner = RectF(10, 30, 200, 22); CHECK(!QuestBannerHit(20, 40), L"clear: Layers 'quests' off -> no (invisible) banner click target"); g_ly[LY_QUESTS] = ls;
            QuestViewToggle(c, qc); CHECK(!QuestViewActive(), L"clear: picking the same quest again toggles it off");
            CHECK(g_pins.size() == 2 && g_trk.size() == 3, L"clear: pins (2) and track (3) kept after the clear (" + std::to_wstring(g_pins.size()) + L" / " + std::to_wstring(g_trk.size()) + L")");
            int f1 = nFiles(); CHECK(f1 == f0 + 1, L"clear: track auto-saved before the clear (" + std::to_wstring(f1 - f0) + L" new CSV in " + td + L")");
            QuestViewToggle(c, qc); OnButton(B_QCLEAR); int f2 = nFiles(); CHECK(!QuestViewActive() && f2 == f1, L"clear: 'Clear quest' button clears; unchanged track not saved again (" + std::to_wstring(f2 - f1) + L" new)");
            g_trk.push_back(TPt{140, 1, -45, 0, 1, 1, L"tr3"}); QuestViewToggle(c, qc); QuestViewEnd(L"Esc", true); int f3 = nFiles(); CHECK(f3 == f2 + 1 && g_trk.size() == 4 && g_pins.size() == 2, L"clear: track changed -> saved again on the next clear; pins / track still there");
            QuestViewToggle(c, qc); int other = -1; const QLTask* T = QLTaskOf(c, Q[qc]); for (auto& mm : g_maps) if (!T || QLCount(T, mm.key) == 0) { other = (int)(&mm - &g_maps[0]); break; }
            if (other >= 0) { SetManualMap(g_maps[other].key); CHECK(!QuestViewActive(), L"clear: switching to " + g_maps[other].key + L" (no objectives there) clears it"); }
            int q2 = -1; for (int i = 0; i < (int)Q.size() && q2 < 0; i++) { const QLTask* T2 = QLTaskOf(c, Q[i]); if (T2 && T2->maps.size() >= 2) q2 = i; }
            if (q2 >= 0) { const QLTask* T2 = QLTaskOf(c, Q[q2]); bool ok = false; QuestViewShow(c, q2, T2->maps[0], &ok); SetManualMap(T2->maps[1]);
                CHECK(QuestViewActive() && g_qv.map == T2->maps[1] && CurMap() == T2->maps[1], L"clear: \"" + Q[q2].name + L"\" stays on when switching to " + T2->maps[1] + L" (objectives there)"); QuestViewEnd(L"self test", true); }
            g_trackDirOverride.clear(); g_manual = keepManual; g_pins.clear(); g_trk.clear(); g_qvMap.clear(); SyncPins(); } }
    QuestViewEnd(L"self test end", true); return 0; }

static int QuestPinSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); FILE* f = _wfopen((outdir + L"\\questpin_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); Log(L"questpin %ls %ls", ok ? L"PASS" : L"FAIL", w.c_str()); };
    std::wstring saved = IniGet(g_ini, L"quests", L"pinned", L"");
    QEnsureLoaded(); QLLoad(1); auto& Q = g_qc[1].q; int a = -1, b = -1;
    for (int i = 0; i < (int)Q.size(); i++) { const QLTask* T = QLTaskOf(1, Q[i]); if (!T || QLCount(T, L"customs") <= 0 || QLCount(T, L"woods") > 0) continue; if (a < 0) a = i; else if (Q[i].id != Q[a].id) { b = i; break; } }
    C(a >= 0 && b >= 0, L"two Customs-only quests with locations are available to pin");
    QuestPinsResetLoaded(); IniSet(L"quests", L"pinned", L""); QuestPinsLoad();
    if (a >= 0 && b >= 0) {
        QuestPinSet(1, a, true); QuestPinSet(1, b, true);
        auto cu = QuestPinViews(L"customs"), wo = QuestPinViews(L"woods");
        C(cu.size() == 2 && cu[0].num == 1 && cu[1].num == 2 && cu[0].rgb != cu[1].rgb, L"two pinned Customs quests are numbered 1 and 2 in different colours");
        C(cu[0].markers > 0 && cu[1].markers > 0 && wo.empty(), L"markers stay on Customs and do not appear on Woods");
        C(cu[0].tip.find(cu[0].name) != std::wstring::npos && cu[0].tip.find(L" — ") != std::wstring::npos, L"hover text carries the quest number, name and objective");
        bool shown = false; QuestViewShow(1, a, L"customs", &shown); QuestViewEnd(L"new screenshot", true); QuestViewEnd(L"new raid / map in the EFT log", true);
        C(!QuestViewActive() && QuestPinCount() == 2 && QuestPinViews(L"customs").size() == 2, L"pinned quests stay after a screenshot and a new raid; the preview highlight does not");
        QuestPinsResetLoaded(); auto again = QuestPinViews(L"customs");
        C(again.size() == 2 && again[0].name == Q[a].name && again[1].name == Q[b].name, L"pinned quest ids reload from [quests] pinned=");
        std::wstring was = Q[a].status; Q[a].status = L"done"; QuestPinDropDone(1, Q[a]); auto left = QuestPinViews(L"customs");
        C(left.size() == 1 && left[0].name == Q[b].name, L"marking a quest done unpins it");
        Q[a].status = was;
        MapDef* m = FindMap(L"customs");
        if (m && !left.empty()) { std::vector<QPinRow> rows; std::vector<QPinSpot> spots; QuestPinsFor(L"customs", rows, spots);
            if (!spots.empty()) { double u, v; ToImg(*m, spots[0].x, spots[0].z, u, v); std::wstring tip; double wx, wz;
                C(QuestPinHover(m, u, v, 1, 0, 0, 0, 0, tip, wx, wz) && tip.find(L" — ") != std::wstring::npos && (!m->floors.empty() ? tip.find(L"F") != std::wstring::npos || tip.find(L"UG") != std::wstring::npos : true), L"hover on a pinned marker includes the objective and a floor code"); } }
    }
    int base = (int)Q.size();
    Quest none; none.id = L"pin-noloc"; none.name = L"No Coordinates"; none.map = L"Customs"; none.status = L"active"; none.taskId = L"pin-noloc"; Q.push_back(none);
    QLTask zero; zero.name = L"Zero"; zero.maps.push_back(L"customs"); QLObj zo; QLoc zl; zl.map = L"customs"; zl.x = 0; zl.z = 0; zo.label = L"bogus"; zo.locs.push_back(zl); zero.objs.push_back(zo); g_ql[1][L"pin-zero"] = zero;
    Quest zq; zq.id = L"pin-zero"; zq.taskId = L"pin-zero"; zq.name = L"Zero Spot"; zq.map = L"Customs"; zq.status = L"active"; Q.push_back(zq);
    QuestPinSet(1, base, true); QuestPinSet(1, base + 1, true);
    auto nl = QuestPinViews(L"customs"); bool noMark = false, noZero = false;
    for (auto& r : nl) { if (r.name == L"No Coordinates" && r.legendOnly && r.markers == 0) noMark = true; if (r.name == L"Zero Spot" && r.markers == 0) noZero = true; }
    C(noMark, L"a kill/extract quest with no zones is a legend reminder and draws no marker");
    C(noZero, L"a (0,0) location is not drawn as a pin");
    g_ly[LY_QUESTS].on = false;
    std::wstring junk; double jx = 0, jz = 0; C(!QuestPinHover(FindMap(L"customs"), 0, 0, 1, 0, 0, 0, 0, junk, jx, jz), L"quests layer off hides pinned markers");
    g_ly[LY_QUESTS].on = true;
    Quest done; done.id = L"pin-done"; done.taskId = L"pin-done"; done.name = L"Already Done"; done.map = L"Customs"; done.status = L"done"; Q.push_back(done);
    int before = QuestPinCount(); QuestPinSet(1, (int)Q.size() - 1, true); C(QuestPinCount() == before, L"a completed quest cannot be pinned");
    QuestPinClear(); C(QuestPinCount() == 0 && QuestPinViews(L"customs").empty(), L"Clear pinned removes every pin");
    Q.resize(base); g_ql[1].erase(L"pin-zero");
    IniSet(L"quests", L"pinned", saved); QuestPinsResetLoaded();
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    return fails ? 1 : 0;
}
