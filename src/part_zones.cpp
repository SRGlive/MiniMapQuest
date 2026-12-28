// ---------------------------------------------------------------- v0.9.1 custom zones (polygon + circle) drawn on the map
// Right-click the map > Draw Zone (Polygon)... / Draw Zone (Circle)...  Zones are stored per map in data\zones\<map>.json in real
// world x,z coordinates, so they stay locked to the map at every zoom. Each zone has a label, a preset style (UNTAR blue, Landmines red,
// Caution yellow, Custom green / purple), a floor (one floor or All floors) and a fill opacity (default 35%).
// Right-click inside a zone > Edit Zone... / Delete Zone...   Layers panel > "Custom zones" shows / hides them (saved in the ini).

enum { ZP_UNTAR = 0, ZP_MINES, ZP_CAUTION, ZP_GREEN, ZP_PURPLE, ZP_COUNT };
static const wchar_t* ZP_NAME[ZP_COUNT] = {L"UNTAR (Blue)", L"Landmines (Red)", L"Caution (Yellow)", L"Custom (Green)", L"Custom (Purple)"};
static const char* ZP_KEY[ZP_COUNT] = {"untar", "landmines", "caution", "green", "purple"};
static const wchar_t* ZP_DEF[ZP_COUNT] = {L"UNTAR Control Point", L"Landmines", L"Caution", L"Zone", L"Zone"};
struct ZStyle { Color fill, border, pill, pillText; };
static ZStyle ZoneStyle(int p) {
    switch (p) {
    case ZP_MINES:   return {Color(255, 230, 40, 40),  Color(255, 255, 60, 50),  Color(235, 70, 8, 8),    Color(255, 255, 225, 120)};
    case ZP_CAUTION: return {Color(255, 245, 200, 30), Color(255, 255, 215, 40), Color(230, 40, 32, 4),   Color(255, 255, 230, 90)};
    case ZP_GREEN:   return {Color(255, 60, 210, 90),  Color(255, 80, 235, 110), Color(230, 6, 40, 14),   Color(255, 200, 255, 210)};
    case ZP_PURPLE:  return {Color(255, 175, 90, 245), Color(255, 195, 120, 255),Color(230, 34, 10, 56),  Color(255, 235, 215, 255)};
    default:         return {Color(255, 40, 120, 255), Color(255, 70, 160, 255), Color(235, 8, 28, 80),   Color(255, 235, 245, 255)};
    }
}
enum { ZD_LABEL = 521, ZD_PRESET = 522, ZD_FLOOR = 523, ZD_OPACITY = 524, ZD_SAVE = 525, ZD_CANCEL = 526, ZD_DELETE = 527, ZD_LBL = 528, ZD_LPRE = 529, ZD_LFL = 530, ZD_LOP = 531 };
static const int ZD_OPS[] = {10, 20, 25, 35, 50, 65, 80};
static const int ZD_NOPS = 7;

static std::wstring ZonesDir() { return g_dir + L"\\data\\zones"; }
static std::wstring ZonesFile(const std::wstring& key) { return ZonesDir() + L"\\" + key + L".json"; }

// drawing state
static int g_zdMode = 0;                  // 0 off, 1 polygon, 2 circle
static std::wstring g_zdMap;
static std::vector<ZPt> g_zdPts;          // polygon vertices so far
static bool g_zdCenter = false; static ZPt g_zdC;   // circle centre placed
static POINT g_zdCur = {-1, -1};          // last cursor position (screen, client coords)
static bool g_zdDown = false; static POINT g_zdDownPt = {0, 0}; static bool g_zdDownMoved = false;
static DWORD g_zdLastUpT = 0; static POINT g_zdLastUp = {-999, -999};
static bool g_znNoAsk = false;            // selftest: skip confirmation boxes

static bool ZoneVisibleOn(const MapDef* m, const MapZone& z) {
    if (!m || m->floors.empty() || z.allFloors) return true;
    return z.fl == CurFloor(m);
}
static bool ZonePointInPoly(const std::vector<ZPt>& p, double x, double z) {
    bool in = false; size_t n = p.size(); if (n < 3) return false;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        if (((p[i].z > z) != (p[j].z > z)) && (x < (p[j].x - p[i].x) * (z - p[i].z) / (p[j].z - p[i].z) + p[i].x)) in = !in;
    }
    return in;
}
static bool ZoneContains(const MapZone& z, double x, double zz) {
    if (z.shape == ZN_CIRCLE) { if (z.pts.empty()) return false; double dx = x - z.pts[0].x, dz = zz - z.pts[0].z; return dx * dx + dz * dz <= z.r * z.r; }
    return ZonePointInPoly(z.pts, x, zz);
}
static double ZoneArea(const MapZone& z) {   // for picking the smallest zone when several overlap
    if (z.shape == ZN_CIRCLE) return 3.14159265358979 * z.r * z.r;
    double a = 0; size_t n = z.pts.size(); for (size_t i = 0, j = n - 1; i < n; j = i++) a += (z.pts[j].x + z.pts[i].x) * (z.pts[j].z - z.pts[i].z);
    return fabs(a) / 2;
}
static int ZoneHit(MapDef* m, double wx, double wz) {   // topmost (smallest) visible zone under the world point, -1 none
    if (!m || !LyOn(LY_ZONES)) return -1; int best = -1; double ba = 1e300;
    for (int i = 0; i < (int)m->zones.size(); i++) { auto& z = m->zones[i]; if (!ZoneVisibleOn(m, z)) continue; if (ZoneContains(z, wx, wz)) { double a = ZoneArea(z); if (a < ba) { ba = a; best = i; } } }
    return best;
}

// ---- persistence: data\zones\<map>.json
static void ApplyOwnZones(MapDef& m) {
    m.zones.clear();
    std::wstring path = ZonesFile(m.key); std::string raw; if (!ReadAll(path, raw)) return;
    JV root; JParser jp;
    if (!jp.parse(raw, root) || root.t != JV::OBJ) { Log(L"zones %ls: unreadable - ignored", path.c_str()); return; }
    const JV* arr = root.get("zones"); if (!arr || arr->t != JV::ARR) return;
    for (auto& o : arr->a) {
        if (o.t != JV::OBJ) continue;
        MapZone z; z.id = JS(o, "id"); z.label = JS(o, "label");
        z.shape = JS(o, "shape") == L"circle" ? ZN_CIRCLE : ZN_POLY;
        std::wstring pk = JS(o, "preset"); z.preset = ZP_UNTAR; for (int i = 0; i < ZP_COUNT; i++) if (pk == Utf8(ZP_KEY[i])) z.preset = i;
        std::wstring fl = Lower(JS(o, "floor"));
        if (fl.empty() || fl == L"all") { z.allFloors = true; z.fl = -1; }
        else { int fi = FloorIdToIndex(m, fl); z.allFloors = false; z.fl = fi == -2 ? -1 : fi; }
        if (const JV* v = o.get("opacity")) if (v->t == JV::NUM) z.opacity = (int)std::clamp(v->n, 0.0, 100.0);
        if (z.shape == ZN_CIRCLE) {
            const JV* c = o.get("center"); if (c && c->t == JV::ARR && c->a.size() >= 2 && c->a[0].t == JV::NUM && c->a[1].t == JV::NUM) z.pts.push_back({c->a[0].n, c->a[1].n});
            if (const JV* v = o.get("radius")) if (v->t == JV::NUM) z.r = v->n;
            if (z.pts.empty() || z.r <= 0) continue;
        } else {
            const JV* ps = o.get("points");
            if (ps && ps->t == JV::ARR) for (auto& q : ps->a) if (q.t == JV::ARR && q.a.size() >= 2 && q.a[0].t == JV::NUM && q.a[1].t == JV::NUM) z.pts.push_back({q.a[0].n, q.a[1].n});
            if (z.pts.size() < 3) continue;
        }
        if (z.id.empty()) { char b[64]; snprintf(b, 64, "%s-zone-%04zu", QU8(m.key).c_str(), m.zones.size() + 1); z.id = Utf8(b); }
        m.zones.push_back(z);
    }
    Log(L"zones %ls: loaded %d zone(s)", path.c_str(), (int)m.zones.size());
}
static bool SaveOwnZones(const MapDef& m, std::wstring* err) {
    std::wstring path = ZonesFile(m.key);
    if (m.zones.empty()) { DeleteFileW(path.c_str()); return true; }
    if (!QMkDirs(ZonesDir())) { if (err) *err = L"could not create data\\zones"; return false; }
    JV root = JV::Obj();
    root.set("schema", JV::Num(1)); root.set("app", JV::Str("Mini Map Quest")); root.set("map", JV::Str(QU8(m.key)));
    root.set("version", JV::Str(MMQ_VER_A)); root.set("updated", JV::Str(QU8(QNow()))); root.set("source", JV::Str("Mini Map Quest custom zones"));
    JV arr = JV::Arr();
    for (size_t i = 0; i < m.zones.size(); i++) {
        const MapZone& z = m.zones[i]; JV o = JV::Obj();
        std::wstring id = z.id; if (id.empty()) { char b[64]; snprintf(b, 64, "%s-zone-%04zu", QU8(m.key).c_str(), i + 1); id = Utf8(b); }
        o.set("id", JV::Str(QU8(id))); o.set("shape", JV::Str(z.shape == ZN_CIRCLE ? "circle" : "polygon"));
        o.set("label", JV::Str(QU8(z.label))); o.set("preset", JV::Str(ZP_KEY[std::clamp(z.preset, 0, ZP_COUNT - 1)]));
        o.set("floor", JV::Str(z.allFloors ? "all" : (z.fl < 0 || z.fl >= (int)m.floors.size() ? "ground" : QU8(m.floors[z.fl].id))));
        o.set("opacity", JV::Num(z.opacity));
        if (z.shape == ZN_CIRCLE && !z.pts.empty()) { JV c = JV::Arr(); c.a.push_back(JV::Num(z.pts[0].x)); c.a.push_back(JV::Num(z.pts[0].z)); o.set("center", c); o.set("radius", JV::Num(z.r)); }
        else { JV ps = JV::Arr(); for (auto& p : z.pts) { JV q = JV::Arr(); q.a.push_back(JV::Num(p.x)); q.a.push_back(JV::Num(p.z)); ps.a.push_back(q); } o.set("points", ps); }
        arr.a.push_back(o);
    }
    root.set("zones", arr);
    std::string out; JWrite(root, out, 0); out += '\n';
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { if (err) *err = L"could not write temp file"; return false; }
    DWORD wr = 0; BOOL ok = WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr); CloseHandle(h);
    if (!ok || wr != out.size()) { DeleteFileW(tmp.c_str()); if (err) *err = L"write failed"; return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); if (err) *err = L"replace failed"; return false; }
    Log(L"zones saved: %ls (%d zones)", path.c_str(), (int)m.zones.size()); return true;
}

// ---- rendering
static void ZoneScreenPts(MapDef* m, const std::vector<ZPt>& pts, float mx, float my, double sc, double u0, double v0, std::vector<PointF>& out) {
    out.clear();
    for (auto& p : pts) { double u, v; ToImg(*m, p.x, p.z, u, v); float sx = (float)(mx + (u - u0) * sc), sy = (float)(my + (v - v0) * sc); MiniMapXY(sx, sy); out.push_back(PointF(sx, sy)); }
}
static void ZoneCircleRect(MapDef* m, const ZPt& c, double r, float mx, float my, double sc, double u0, double v0, RectF& rc, PointF& cc) {
    double u, v; ToImg(*m, c.x, c.z, u, v); float sx = (float)(mx + (u - u0) * sc), sy = (float)(my + (v - v0) * sc); MiniMapXY(sx, sy); cc = PointF(sx, sy);
    double u1, v1, u2, v2; ToImg(*m, c.x + r, c.z, u1, v1); ToImg(*m, c.x, c.z + r, u2, v2);
    float rx = (float)(hypot(u1 - u, v1 - v) * sc), ry = (float)(hypot(u2 - u, v2 - v) * sc);
    rc = RectF(cc.X - rx, cc.Y - ry, 2 * rx, 2 * ry);
}
static PointF ZoneLabelAnchor(const MapZone& z, const std::vector<PointF>& sp, const PointF& cc) {
    if (z.shape == ZN_CIRCLE || sp.empty()) return cc;
    float a = 0, cx = 0, cy = 0; size_t n = sp.size();
    for (size_t i = 0, j = n - 1; i < n; j = i++) { float f = sp[j].X * sp[i].Y - sp[i].X * sp[j].Y; a += f; cx += (sp[j].X + sp[i].X) * f; cy += (sp[j].Y + sp[i].Y) * f; }
    if (fabs(a) < 1e-3f) { cx = 0; cy = 0; for (auto& p : sp) { cx += p.X; cy += p.Y; } return PointF(cx / n, cy / n); }
    return PointF(cx / (3 * a), cy / (3 * a));
}
static void ZonePill(Graphics& g, const std::wstring& text, PointF at, int preset, float k) {
    if (text.empty()) return; ZStyle s = ZoneStyle(preset);
    FontFamily ff(L"Segoe UI"); Font f(&ff, std::clamp(12.f * k, 9.f, 22.f), FontStyleBold, UnitPixel);
    RectF tr; g.MeasureString(text.c_str(), -1, &f, PointF(0, 0), &tr);
    float pw = tr.Width + 10.f * k, ph = tr.Height + 3.f * k; RectF pr(at.X - pw / 2, at.Y - ph / 2, pw, ph);
    GraphicsPath path; float d = std::min(ph, 10.f * k);
    path.AddArc(pr.X, pr.Y, d, d, 180, 90); path.AddArc(pr.GetRight() - d, pr.Y, d, d, 270, 90);
    path.AddArc(pr.GetRight() - d, pr.GetBottom() - d, d, d, 0, 90); path.AddArc(pr.X, pr.GetBottom() - d, d, d, 90, 90); path.CloseFigure();
    SolidBrush bg(s.pill); g.FillPath(&bg, &path);
    Pen edge(Color(255, s.border.GetR(), s.border.GetG(), s.border.GetB()), 1.4f * std::max(0.8f, k)); g.DrawPath(&edge, &path);
    SolidBrush tb(s.pillText); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(text.c_str(), -1, &f, pr, &sf, &tb);
}
static void ZoneDrawOne(Graphics& g, MapDef* m, const MapZone& z, float mx, float my, double sc, double u0, double v0, bool label) {
    ZStyle s = ZoneStyle(z.preset); float k = std::clamp(g_mkScale, 0.6f, 2.f);
    BYTE fa = (BYTE)std::clamp((int)lround(z.opacity * 2.55), 0, 255);
    std::vector<PointF> sp; RectF cr; PointF cc;
    if (z.shape == ZN_CIRCLE) { if (z.pts.empty()) return; ZoneCircleRect(m, z.pts[0], z.r, mx, my, sc, u0, v0, cr, cc); }
    else { if (z.pts.size() < 3) return; ZoneScreenPts(m, z.pts, mx, my, sc, u0, v0, sp); }
    SolidBrush fill(Color(fa, s.fill.GetR(), s.fill.GetG(), s.fill.GetB()));
    if (z.shape == ZN_CIRCLE) g.FillEllipse(&fill, cr); else g.FillPolygon(&fill, sp.data(), (INT)sp.size());
    float bw = 2.2f * k;
    if (z.preset == ZP_MINES) {   // warning border: dark red band with yellow diagonal hatch on top
        Pen base(Color(255, 120, 10, 10), bw + 2.2f * k);
        if (z.shape == ZN_CIRCLE) g.DrawEllipse(&base, cr); else g.DrawPolygon(&base, sp.data(), (INT)sp.size());
        HatchBrush hb(HatchStyleForwardDiagonal, Color(255, 255, 215, 40), Color(0, 0, 0, 0)); Pen hp(&hb, bw + 1.2f * k);
        if (z.shape == ZN_CIRCLE) g.DrawEllipse(&hp, cr); else g.DrawPolygon(&hp, sp.data(), (INT)sp.size());
    } else {
        Pen pen(s.border, bw);
        if (z.preset == ZP_CAUTION) pen.SetDashStyle(DashStyleDash);
        if (z.shape == ZN_CIRCLE) g.DrawEllipse(&pen, cr); else g.DrawPolygon(&pen, sp.data(), (INT)sp.size());
        if (z.preset == ZP_UNTAR) { Pen inner(Color(150, 220, 235, 255), 1.f * k); RectF ir = cr; ir.Inflate(-bw, -bw);
            if (z.shape == ZN_CIRCLE) { if (ir.Width > 2 && ir.Height > 2) g.DrawEllipse(&inner, ir); } }
    }
    if (label) ZonePill(g, z.label, ZoneLabelAnchor(z, sp, cc), z.preset, k);
}
static void ZonesDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0) {
    if (!m || !LyOn(LY_ZONES) || m->zones.empty()) return;
    GraphicsState st = g.Save(); g.SetSmoothingMode(SmoothingModeAntiAlias);
    for (auto& z : m->zones) if (ZoneVisibleOn(m, z)) {
        if (g_miniPass == 2) { ZStyle s = ZoneStyle(z.preset); float k = std::clamp(g_mkScale, 0.6f, 2.f); std::vector<PointF> sp; RectF cr; PointF cc;
            if (z.shape == ZN_CIRCLE) { if (z.pts.empty()) continue; ZoneCircleRect(m, z.pts[0], z.r, mx, my, sc, u0, v0, cr, cc); }
            else { if (z.pts.size() < 3) continue; ZoneScreenPts(m, z.pts, mx, my, sc, u0, v0, sp); }
            ZonePill(g, z.label, ZoneLabelAnchor(z, sp, cc), z.preset, k); }
        else ZoneDrawOne(g, m, z, mx, my, sc, u0, v0, g_miniPass != 1);
    }
    g.Restore(st);
}
static void ZoneHint(Graphics& g, const std::wstring& t) {
    FontFamily ff(L"Segoe UI"); Font f(&ff, 13.f, FontStyleBold, UnitPixel); RectF tr; g.MeasureString(t.c_str(), -1, &f, PointF(0, 0), &tr);
    float x = (float)g_vMx + 10, y = (float)g_vMy + 8;
    SolidBrush bg(Color(215, 10, 12, 16)); g.FillRectangle(&bg, x - 6, y - 3, tr.Width + 12, tr.Height + 6);
    Pen bp(Color(255, 120, 200, 255), 1.2f); g.DrawRectangle(&bp, x - 6, y - 3, tr.Width + 12, tr.Height + 6);
    SolidBrush tb(Color(255, 235, 245, 255)); g.DrawString(t.c_str(), -1, &f, PointF(x, y), &tb);
}
static void ZoneDrawPreview(Graphics& g, MapDef* m) {   // live outline while drawing + hint bar
    if (!g_zdMode || !m || m->key != g_zdMap) return;
    GraphicsState st = g.Save(); g.SetSmoothingMode(SmoothingModeAntiAlias);
    float mx = (float)g_vMx, my = (float)g_vMy; double sc = g_vSc, u0 = g_vU0, v0 = g_vV0;
    bool curOnMap = g_zdCur.x >= g_vMx && g_zdCur.y >= g_vMy && g_zdCur.x < g_vMx + g_vMw && g_zdCur.y < g_vMy + g_vMh;
    PointF cur((float)g_zdCur.x, (float)g_zdCur.y);
    if (g_zdMode == 1) {
        std::vector<PointF> sp; ZoneScreenPts(m, g_zdPts, mx, my, sc, u0, v0, sp);
        Pen line(Color(255, 120, 220, 255), 2.f); Pen band(Color(220, 255, 255, 255), 1.4f); band.SetDashStyle(DashStyleDash);
        if (sp.size() >= 2) g.DrawLines(&line, sp.data(), (INT)sp.size());
        if (!sp.empty() && curOnMap) g.DrawLine(&band, sp.back(), cur);
        if (sp.size() >= 2 && curOnMap) { Pen close(Color(120, 255, 255, 255), 1.f); close.SetDashStyle(DashStyleDot); g.DrawLine(&close, cur, sp.front()); }
        SolidBrush vb(Color(255, 255, 255, 255)); Pen vp(Color(255, 20, 60, 120), 1.5f);
        for (auto& p : sp) { g.FillEllipse(&vb, p.X - 4, p.Y - 4, 8.f, 8.f); g.DrawEllipse(&vp, p.X - 4, p.Y - 4, 8.f, 8.f); }
        ZoneHint(g, L"DRAW ZONE (polygon): click corners   |   double-click or Enter = finish (3+ corners)   |   Backspace = undo corner   |   Esc = cancel   [" + std::to_wstring(g_zdPts.size()) + L" placed]");
    } else {
        if (g_zdCenter) {
            std::vector<PointF> cp; ZoneScreenPts(m, {g_zdC}, mx, my, sc, u0, v0, cp);
            double wx, wz; float rr = 0;
            if (curOnMap && ScreenToWorld(m, cur.X, cur.Y, wx, wz)) { double u, v, u1, v1; ToImg(*m, g_zdC.x, g_zdC.z, u, v); ToImg(*m, wx, wz, u1, v1); rr = (float)(hypot(u1 - u, v1 - v) * sc); }
            if (rr > 1 && !cp.empty()) { SolidBrush fb(Color(60, 120, 200, 255)); g.FillEllipse(&fb, cp[0].X - rr, cp[0].Y - rr, 2 * rr, 2 * rr);
                Pen rp(Color(255, 120, 220, 255), 2.f); g.DrawEllipse(&rp, cp[0].X - rr, cp[0].Y - rr, 2 * rr, 2 * rr);
                Pen rl(Color(220, 255, 255, 255), 1.2f); rl.SetDashStyle(DashStyleDash); g.DrawLine(&rl, cp[0], cur); }
            if (!cp.empty()) { SolidBrush cb(Color(255, 255, 255, 255)); g.FillEllipse(&cb, cp[0].X - 4, cp[0].Y - 4, 8.f, 8.f); }
            ZoneHint(g, L"DRAW ZONE (circle): move to set the radius, click to finish   |   Esc = cancel");
        } else ZoneHint(g, L"DRAW ZONE (circle): click the centre (or press, drag out and release)   |   Esc = cancel");
    }
    g.Restore(st);
}

// ---- save / edit dialog (same Win32 style as the map-edit dialog)
struct ZoneDlg { MapDef* m = nullptr; MapZone z; bool isNew = true, ok = false, del = false; };
static HWND g_zdHwnd = nullptr;
static void ZoneDlgLayout(HWND h) {
    RECT rc; GetClientRect(h, &rc); const float ms = g_uiS_early; int W = (int)(rc.right / ms), H = (int)(rc.bottom / ms), m = 12, row = 26, y = m, lw = 70;
    auto mv = [&](int id, int x, int yy, int w, int hh) { HWND c = GetDlgItem(h, id); if (c) MoveWindow(c, (int)lround(x * ms), (int)lround(yy * ms), std::max(1, (int)lround(w * ms)), std::max(1, (int)lround(hh * ms)), TRUE); };
    mv(ZD_LBL, m, y, W - 2 * m, 18); y += 22;
    mv(ZD_LABEL, m, y, W - 2 * m, row); y += row + 10;
    int cw = W - 2 * m - lw;
    mv(ZD_LPRE, m, y + 5, lw, 18); mv(ZD_PRESET, m + lw, y, cw, row + 120); y += row + 8;
    mv(ZD_LFL, m, y + 5, lw, 18); mv(ZD_FLOOR, m + lw, y, cw, row + 200); y += row + 8;
    mv(ZD_LOP, m, y + 5, lw, 18); mv(ZD_OPACITY, m + lw, y, 110, row + 160);
    int bw = 80; y = H - 40; mv(ZD_SAVE, W - m - 3 * bw - 16, y, bw, 28); mv(ZD_DELETE, W - m - 2 * bw - 8, y, bw, 28); mv(ZD_CANCEL, W - m - bw, y, bw, 28);
}
static void ZoneFillFloorCombo(HWND cb, MapDef* m, const MapZone& z) {
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"All floors");
    SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"Ground");
    int sel = z.allFloors ? 0 : 1;
    if (m) for (int i = 0; i < (int)m->floors.size(); i++) { SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)m->floors[i].name.c_str()); if (!z.allFloors && z.fl == i) sel = i + 2; }
    SendMessageW(cb, CB_SETCURSEL, sel, 0);
}
static LRESULT CALLBACK ZoneDlgProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    ZoneDlg* st = (ZoneDlg*)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        st = (ZoneDlg*)((CREATESTRUCTW*)l)->lpCreateParams; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)st);
        QCtl(h, L"STATIC", st->isNew ? L"New zone: label, style, floor and fill opacity" : L"Edit zone: label, style, floor and fill opacity", 0, ZD_LBL);
        QCtl(h, L"EDIT", st->z.label.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, ZD_LABEL, WS_EX_CLIENTEDGE);
        QCtl(h, L"STATIC", L"Style", 0, ZD_LPRE); QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, ZD_PRESET);
        QCtl(h, L"STATIC", L"Floor", 0, ZD_LFL); QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, ZD_FLOOR);
        QCtl(h, L"STATIC", L"Opacity", 0, ZD_LOP); QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, ZD_OPACITY);
        QCtl(h, L"BUTTON", L"Save", WS_TABSTOP | BS_DEFPUSHBUTTON, ZD_SAVE);
        QCtl(h, L"BUTTON", L"Delete", WS_TABSTOP, ZD_DELETE);
        QCtl(h, L"BUTTON", L"Cancel", WS_TABSTOP, ZD_CANCEL);
        if (st->isNew) ShowWindow(GetDlgItem(h, ZD_DELETE), SW_HIDE);
        SendMessageW(GetDlgItem(h, ZD_LABEL), EM_SETCUEBANNER, TRUE, (LPARAM)L"e.g. UNTAR Control Point, New Landmines");
        { HWND c = GetDlgItem(h, ZD_PRESET); for (int i = 0; i < ZP_COUNT; i++) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)ZP_NAME[i]); SendMessageW(c, CB_SETCURSEL, std::clamp(st->z.preset, 0, ZP_COUNT - 1), 0); }
        ZoneFillFloorCombo(GetDlgItem(h, ZD_FLOOR), st->m, st->z);
        { HWND c = GetDlgItem(h, ZD_OPACITY); int sel = 3, bd = 1000; for (int i = 0; i < ZD_NOPS; i++) { wchar_t b[16]; swprintf(b, 16, L"%d%%", ZD_OPS[i]); SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)b); if (abs(ZD_OPS[i] - st->z.opacity) < bd) { bd = abs(ZD_OPS[i] - st->z.opacity); sel = i; } } SendMessageW(c, CB_SETCURSEL, sel, 0); }
        ZoneDlgLayout(h); return 0; }
    case WM_SIZE: ZoneDlgLayout(h); return 0;
    case WM_COMMAND: {
        if (!st) return 0; int id = LOWORD(w);
        if (id == ZD_CANCEL || id == IDCANCEL) { st->ok = false; DestroyWindow(h); return 0; }
        if (id == ZD_DELETE) {
            if (!g_znNoAsk && !MeAsk(h, L"Delete this zone?\n\n" + (st->z.label.empty() ? std::wstring(L"Zone") : st->z.label))) return 0;
            st->del = true; st->ok = true; DestroyWindow(h); return 0; }
        if (id == ZD_SAVE || id == IDOK) {
            st->z.label = QTrim(QGetText(GetDlgItem(h, ZD_LABEL)));
            int p = (int)SendMessageW(GetDlgItem(h, ZD_PRESET), CB_GETCURSEL, 0, 0); st->z.preset = std::clamp(p < 0 ? 0 : p, 0, ZP_COUNT - 1);
            int f = (int)SendMessageW(GetDlgItem(h, ZD_FLOOR), CB_GETCURSEL, 0, 0);
            if (f <= 0) { st->z.allFloors = true; st->z.fl = -1; } else { st->z.allFloors = false; st->z.fl = f == 1 ? -1 : f - 2; }
            int o = (int)SendMessageW(GetDlgItem(h, ZD_OPACITY), CB_GETCURSEL, 0, 0); if (o >= 0 && o < ZD_NOPS) st->z.opacity = ZD_OPS[o];
            if (st->z.label.empty()) st->z.label = ZP_DEF[st->z.preset];
            st->ok = true; DestroyWindow(h); return 0; }
        return 0; }
    case WM_CLOSE: if (st) st->ok = false; DestroyWindow(h); return 0;
    case WM_DESTROY: g_zdHwnd = nullptr; return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}
static bool ZoneRunDialog(HWND owner, ZoneDlg& st) {
    if (g_zdHwnd || g_meHwnd) return false;
    static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = ZoneDlgProc; wc.hInstance = hi; wc.lpszClassName = L"MiniMapQuestZoneWnd";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc); reg = true; }
    std::wstring title = std::wstring(st.isNew ? L"Save zone" : L"Edit zone") + (st.z.shape == ZN_CIRCLE ? L" (circle)" : L" (polygon)") + L" - Mini Map Quest";
    int w = 440, hh = 270; RECT wr; GetWindowRect(owner ? owner : GetDesktopWindow(), &wr);
    int x = wr.left + (wr.right - wr.left - w) / 2, y = wr.top + (wr.bottom - wr.top - hh) / 2;
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, L"MiniMapQuestZoneWnd", title.c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, hh, owner, nullptr, hi, &st);
    if (!h) return false; g_zdHwnd = h;
    if (g_uiS_early < 0.98f || g_uiS_early > 1.02f) { RECT r; GetWindowRect(h, &r); SetWindowPos(h, nullptr, 0, 0, (int)lround((r.right - r.left) * g_uiS_early), (int)lround((r.bottom - r.top) * g_uiS_early), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        EnumChildWindows(h, [](HWND c, LPARAM) -> BOOL { HFONT b = (HFONT)SendMessageW(c, WM_GETFONT, 0, 0); SendMessageW(c, WM_SETFONT, (WPARAM)DlgScaledFont(b ? b : (HFONT)GetStockObject(DEFAULT_GUI_FONT), g_uiS_early), TRUE); return TRUE; }, 0); ZoneDlgLayout(h); }
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(h, SW_SHOW); SetForegroundWindow(h); SetFocus(GetDlgItem(h, ZD_LABEL)); SendMessageW(GetDlgItem(h, ZD_LABEL), EM_SETSEL, 0, -1);
    MSG msg; while (g_zdHwnd && GetMessageW(&msg, nullptr, 0, 0) > 0) { if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
    return st.ok;
}

// ---- drawing modes
static void ZoneDrawCancel(const wchar_t* why) {
    if (!g_zdMode) return; g_zdMode = 0; g_zdPts.clear(); g_zdCenter = false; g_zdDown = false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
    Notice(std::wstring(L"zone drawing cancelled") + (why ? std::wstring(L" (") + why + L")" : L"")); Present();
}
static void ZoneDrawStart(int mode, MapDef* m) {
    if (!m) return; g_zdMode = mode; g_zdMap = m->key; g_zdPts.clear(); g_zdCenter = false; g_zdDown = false; g_zdLastUpT = 0; g_menu = 0;
    if (!LyOn(LY_ZONES)) { g_ly[LY_ZONES].on = true; SaveLayerStyle(LY_ZONES); }   // drawing with the layer hidden would be confusing
    POINT p; GetCursorPos(&p); ScreenToClient(g_hwnd, &p); g_zdCur = p;
    Notice(mode == 1 ? L"Draw zone (polygon): click corners, double-click or Enter to finish, Backspace undo, Esc cancel" : L"Draw zone (circle): click the centre, then click the edge (or drag out and release), Esc cancel");
    Present();
}
static void ZoneFinishShape(MapZone z) {
    MapDef* m = FindMap(g_zdMap); g_zdMode = 0; g_zdPts.clear(); g_zdCenter = false; g_zdDown = false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
    if (!m) { Present(); return; }
    ZoneDlg d; d.m = m; d.z = z; d.isNew = true;
    d.z.fl = CurFloor(m); d.z.allFloors = m->floors.empty();   // multi-floor maps: default to the floor shown; maps without floors: all
    if (!m->floors.empty()) d.z.allFloors = false;
    d.z.opacity = 35; d.z.preset = ZP_UNTAR;
    Present();
    if (!ZoneRunDialog(g_hwnd, d)) { Notice(L"zone not saved"); Present(); return; }
    char b[64]; snprintf(b, 64, "%s-zone-%04zu-%llu", QU8(m->key).c_str(), m->zones.size() + 1, (unsigned long long)GetTickCount64()); d.z.id = Utf8(b);
    m->zones.push_back(d.z); std::wstring err; SaveOwnZones(*m, &err);
    if (!err.empty()) MeInfo(g_hwnd, L"Save warning: " + err);
    Notice(L"zone saved: " + d.z.label); Present();
}
static void ZonePolyFinish() {
    if (g_zdMode != 1) return;
    // drop a duplicated last corner (the second click of a double-click)
    while (g_zdPts.size() >= 2) { auto& a = g_zdPts.back(); auto& b = g_zdPts[g_zdPts.size() - 2]; if (fabs(a.x - b.x) < 1e-6 && fabs(a.z - b.z) < 1e-6) g_zdPts.pop_back(); else break; }
    if (g_zdPts.size() < 3) { Notice(L"a polygon zone needs at least 3 corners (" + std::to_wstring(g_zdPts.size()) + L" placed)"); Present(); return; }
    MapZone z; z.shape = ZN_POLY; z.pts = g_zdPts; ZoneFinishShape(z);
}
static bool ZoneDrawActive() { return g_zdMode != 0; }
static bool ZoneOnMap(int x, int y) { return !g_collapsed && x >= g_vMx && y >= g_vMy && x < g_vMx + g_vMw && y < g_vMy + g_vMh; }
static bool ZoneMouseDown(HWND h, int x, int y) {
    if (!g_zdMode) return false;
    MapDef* m = FindMap(CurMap()); if (!m || m->key != g_zdMap) { ZoneDrawCancel(L"map changed"); return true; }
    if (!ZoneOnMap(x, y)) return true;   // clicks on the bars are swallowed while drawing (Esc cancels)
    g_zdDown = true; g_zdDownPt = {x, y}; g_zdDownMoved = false; SetCapture(h); return true;
}
static bool ZoneMouseMove(int x, int y) {
    if (!g_zdMode) return false;
    g_zdCur = {x, y};
    if (g_zdDown && abs(x - g_zdDownPt.x) + abs(y - g_zdDownPt.y) > 6) g_zdDownMoved = true;
    Present(true); return true;
}
static bool ZoneMouseUp(int x, int y) {
    if (!g_zdMode) return false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
    bool wasDown = g_zdDown; g_zdDown = false;
    MapDef* m = FindMap(g_zdMap); if (!wasDown || !m) return true;
    g_zdCur = {x, y};
    if (g_zdMode == 1) {
        DWORD t = GetMessageTime();
        bool dbl = g_zdLastUpT && t - g_zdLastUpT <= GetDoubleClickTime() && abs(x - g_zdLastUp.x) <= 4 && abs(y - g_zdLastUp.y) <= 4;
        g_zdLastUpT = t; g_zdLastUp = {x, y};
        if (dbl && !g_zdDownMoved) { ZonePolyFinish(); return true; }
        if (g_zdDownMoved) { Present(); return true; }   // a drag is ignored (use the wheel / right-drag is not needed: zoom with wheel)
        double wx, wz; if (ZoneOnMap(x, y) && ScreenToWorld(m, (float)x, (float)y, wx, wz)) g_zdPts.push_back({wx, wz});
        Present(); return true;
    }
    // circle
    double wx, wz;
    if (!g_zdCenter) {
        if (g_zdDownMoved) {   // press at the centre, drag out, release = finish
            double cx, cz; if (!ScreenToWorld(m, (float)g_zdDownPt.x, (float)g_zdDownPt.y, cx, cz) || !ScreenToWorld(m, (float)x, (float)y, wx, wz)) { Present(); return true; }
            double r = hypot(wx - cx, wz - cz); if (r <= 0) { Present(); return true; }
            MapZone z; z.shape = ZN_CIRCLE; z.pts = {{cx, cz}}; z.r = r; ZoneFinishShape(z); return true; }
        if (ScreenToWorld(m, (float)x, (float)y, wx, wz)) { g_zdCenter = true; g_zdC = {wx, wz}; }
        Present(); return true;
    }
    if (g_zdDownMoved || !ZoneOnMap(x, y)) { Present(); return true; }
    if (!ScreenToWorld(m, (float)x, (float)y, wx, wz)) { Present(); return true; }
    double r = hypot(wx - g_zdC.x, wz - g_zdC.z);
    if (r * g_vSc < 3) { Notice(L"circle too small - move further from the centre"); Present(); return true; }
    MapZone z; z.shape = ZN_CIRCLE; z.pts = {g_zdC}; z.r = r; ZoneFinishShape(z); return true;
}
static bool ZoneKey(WPARAM k) {
    if (!g_zdMode) return false;
    if (k == VK_ESCAPE) { ZoneDrawCancel(nullptr); return true; }
    if (g_zdMode == 1 && k == VK_RETURN) { ZonePolyFinish(); return true; }
    if (g_zdMode == 1 && k == VK_BACK) { if (!g_zdPts.empty()) g_zdPts.pop_back(); Present(); return true; }
    return false;
}
static bool ZoneRightClickWhileDrawing() { if (!g_zdMode) return false; ZoneDrawCancel(L"right-click"); return true; }

// ---- right-click menu: edit / delete an existing zone
static void ZoneEditExisting(MapDef* m, int i) {
    if (!m || i < 0 || i >= (int)m->zones.size()) return;
    ZoneDlg d; d.m = m; d.z = m->zones[i]; d.isNew = false;
    if (!ZoneRunDialog(g_hwnd, d)) return;
    if (d.del) { m->zones.erase(m->zones.begin() + i); SaveOwnZones(*m, nullptr); Notice(L"zone deleted"); Present(); return; }
    d.z.id = m->zones[i].id; m->zones[i] = d.z; std::wstring err; SaveOwnZones(*m, &err);
    if (!err.empty()) MeInfo(g_hwnd, L"Save warning: " + err);
    Notice(L"zone saved: " + d.z.label); Present();
}
static void ZoneDeleteExisting(HWND h, MapDef* m, int i) {
    if (!m || i < 0 || i >= (int)m->zones.size()) return;
    std::wstring lab = m->zones[i].label.empty() ? L"Zone" : m->zones[i].label;
    if (!g_znNoAsk && !MeAsk(h, L"Delete this zone?\n\n" + lab)) return;
    m->zones.erase(m->zones.begin() + i); SaveOwnZones(*m, nullptr); Notice(L"zone deleted: " + lab); Present();
}

// ---- --zone-selftest <outdir>: zone hit tests, floor filter, save/load round trip (data\zones of this folder only) + QC render
static int ZoneSelfTest(const std::wstring& outdir) {
    CreateDirectoryW(outdir.c_str(), nullptr);
    FILE* f = _wfopen((outdir + L"\\zone_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0; g_znNoAsk = true;
    auto C = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); };
    LoadLayerStyles();
    C(LyOn(LY_ZONES), L"Custom zones layer is ON by default");
    // hit tests
    std::vector<ZPt> sq = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
    C(ZonePointInPoly(sq, 5, 5), L"polygon: centre is inside");
    C(!ZonePointInPoly(sq, 15, 5) && !ZonePointInPoly(sq, -1, 5) && !ZonePointInPoly(sq, 5, 11), L"polygon: outside points are outside");
    std::vector<ZPt> tri = {{0, 0}, {10, 0}, {0, 10}};
    C(ZonePointInPoly(tri, 2, 2) && !ZonePointInPoly(tri, 8, 8), L"triangle: inside / outside");
    MapZone cz; cz.shape = ZN_CIRCLE; cz.pts = {{100, 100}}; cz.r = 20;
    C(ZoneContains(cz, 110, 110) && ZoneContains(cz, 120, 100) && !ZoneContains(cz, 121, 100), L"circle: inside, on edge, outside");
    MapZone pz; pz.shape = ZN_POLY; pz.pts = sq;
    C(ZoneArea(cz) > 1200 && ZoneArea(cz) < 1300 && fabs(ZoneArea(pz) - 100) < 1e-6, L"zone area (overlap picking)");
    // maps
    MapDef* mc = FindMap(L"customs"); MapDef* mr = FindMap(L"reserve");
    C(mc && mc->img, L"customs map loaded");
    if (!mc || !mc->img) { if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return 1; }
    auto W2 = [&](MapDef* m, double fu, double fv) { ZPt p; FromImg(*m, m->img->GetWidth() * fu, m->img->GetHeight() * fv, p.x, p.z); return p; };
    // floor filter
    if (mr && !mr->floors.empty()) {
        MapZone a; a.allFloors = true; MapZone g; g.allFloors = false; g.fl = -1; MapZone u; u.allFloors = false; u.fl = 0;
        g_floorSel[mr->key] = -1;
        C(ZoneVisibleOn(mr, a) && ZoneVisibleOn(mr, g) && !ZoneVisibleOn(mr, u), L"reserve on Ground: all-floors + ground zones shown, upper-floor zone hidden");
        g_floorSel[mr->key] = 0;
        C(ZoneVisibleOn(mr, a) && !ZoneVisibleOn(mr, g) && ZoneVisibleOn(mr, u), L"reserve on " + mr->floors[0].name + L": all-floors + that floor shown, ground zone hidden");
        g_floorSel[mr->key] = -1;
    } else C(false, L"reserve with floors available for the floor-filter check");
    C(ZoneVisibleOn(mc, [&] { MapZone q; q.allFloors = false; q.fl = 3; return q; }()) || !mc->floors.empty(), L"maps without floors show every zone");
    // build sample zones on customs (world coords from image fractions)
    DeleteFileW(ZonesFile(L"customs").c_str()); mc->zones.clear();
    MapZone z1; z1.id = L"t1"; z1.shape = ZN_POLY; z1.preset = ZP_UNTAR; z1.label = L"UNTAR Control Point"; z1.allFloors = true; z1.opacity = 35;
    z1.pts = {W2(mc, 0.30, 0.30), W2(mc, 0.46, 0.28), W2(mc, 0.48, 0.42), W2(mc, 0.33, 0.44)};
    MapZone z2; z2.id = L"t2"; z2.shape = ZN_POLY; z2.preset = ZP_MINES; z2.label = L"New Landmines"; z2.allFloors = true; z2.opacity = 35;
    z2.pts = {W2(mc, 0.55, 0.55), W2(mc, 0.70, 0.53), W2(mc, 0.74, 0.66), W2(mc, 0.62, 0.70), W2(mc, 0.54, 0.64)};
    MapZone z3; z3.id = L"t3"; z3.shape = ZN_CIRCLE; z3.preset = ZP_CAUTION; z3.label = L"Caution"; z3.allFloors = false; z3.fl = -1; z3.opacity = 50;
    z3.pts = {W2(mc, 0.36, 0.66)}; { ZPt e = W2(mc, 0.43, 0.66); z3.r = hypot(e.x - z3.pts[0].x, e.z - z3.pts[0].z); }
    MapZone z4; z4.id = L"t4"; z4.shape = ZN_CIRCLE; z4.preset = ZP_PURPLE; z4.label = L"Custom Purple"; z4.allFloors = true; z4.opacity = 25;
    z4.pts = {W2(mc, 0.66, 0.30)}; { ZPt e = W2(mc, 0.72, 0.30); z4.r = hypot(e.x - z4.pts[0].x, e.z - z4.pts[0].z); }
    mc->zones = {z1, z2, z3, z4};
    std::wstring err; C(SaveOwnZones(*mc, &err), L"zones saved to data\\zones\\customs.json " + err);
    std::string raw; C(ReadAll(ZonesFile(L"customs"), raw) && raw.find("\"preset\": \"landmines\"") != std::string::npos, L"saved JSON names the landmines preset");
    mc->zones.clear(); ApplyOwnZones(*mc);
    bool same = mc->zones.size() == 4;
    if (same) for (int i = 0; i < 4; i++) { const MapZone& a = mc->zones[i]; const MapZone& b = (i == 0 ? z1 : i == 1 ? z2 : i == 2 ? z3 : z4);
        if (a.label != b.label || a.preset != b.preset || a.shape != b.shape || a.allFloors != b.allFloors || a.opacity != b.opacity || a.pts.size() != b.pts.size() || a.id != b.id) same = false;
        if (!b.allFloors && a.fl != b.fl) same = false;
        for (size_t k = 0; k < a.pts.size() && k < b.pts.size(); k++) if (fabs(a.pts[k].x - b.pts[k].x) > 1e-6 || fabs(a.pts[k].z - b.pts[k].z) > 1e-6) same = false;
        if (a.shape == ZN_CIRCLE && fabs(a.r - b.r) > 1e-6) same = false; }
    C(same, L"save/load round trip keeps label, preset, shape, floor, opacity, points and radius (" + std::to_wstring(mc->zones.size()) + L" zones)");
    // hit test through world coords
    { ZPt c = W2(mc, 0.39, 0.36); int h = ZoneHit(mc, c.x, c.z); C(h == 0, L"right-click inside the UNTAR polygon hits zone 0 (got " + std::to_wstring(h) + L")");
      ZPt d = W2(mc, 0.64, 0.61); h = ZoneHit(mc, d.x, d.z); C(h == 1, L"right-click inside the Landmines polygon hits zone 1 (got " + std::to_wstring(h) + L")");
      ZPt e = W2(mc, 0.36, 0.66); h = ZoneHit(mc, e.x, e.z); C(h == 2, L"right-click at the Caution circle centre hits zone 2 (got " + std::to_wstring(h) + L")");
      ZPt o = W2(mc, 0.10, 0.90); h = ZoneHit(mc, o.x, o.z); C(h == -1, L"right-click outside every zone hits none");
      g_ly[LY_ZONES].on = false; h = ZoneHit(mc, c.x, c.z); C(h == -1, L"layer off: zones are not hit"); g_ly[LY_ZONES].on = true; }
    // polygon drawing state machine (no dialog: finish needs >= 3 corners)
    { ZoneDrawStart(1, mc); C(g_zdMode == 1, L"Draw Zone (Polygon) starts polygon mode");
      g_zdPts = {z1.pts[0], z1.pts[1]}; ZonePolyFinish(); C(g_zdMode == 1 && mc->zones.size() == 4, L"Enter with 2 corners does not finish");
      C(ZoneKey(VK_BACK) && g_zdPts.size() == 1, L"Backspace removes the last corner");
      C(ZoneKey(VK_ESCAPE) && g_zdMode == 0, L"Esc cancels polygon drawing");
      ZoneDrawStart(2, mc); C(g_zdMode == 2 && !g_zdCenter, L"Draw Zone (Circle) starts circle mode");
      C(ZoneKey(VK_ESCAPE) && g_zdMode == 0, L"Esc cancels circle drawing"); }
    // delete
    { ZoneDeleteExisting(nullptr, mc, 3); std::string r2; ReadAll(ZonesFile(L"customs"), r2);
      C(mc->zones.size() == 3 && r2.find("Custom Purple") == std::string::npos, L"Delete Zone removes it and rewrites the file");
      mc->zones.push_back(z4); SaveOwnZones(*mc, nullptr); }
    // QC render: full customs map with the sample zones
    {
        double iw = mc->img->GetWidth(), ih = mc->img->GetHeight(); int W = 1500, H = (int)lround(1500 * ih / iw); double sc = W / iw;
        Bitmap b(W, H, PixelFormat32bppPARGB);
        { Graphics g(&b); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.Clear(Color(255, 14, 16, 18));
          DrawMapView(g, mc, g_pins, 0, 0, (float)W, (float)H, sc, 0, 0, W, H); g.ResetClip(); }
        bool ok = SavePng(b, outdir + L"\\zones_qc_customs.png");
        C(ok, L"QC render saved: zones_qc_customs.png");
    }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } g_znNoAsk = false; return fails ? 1 : 0;
}
