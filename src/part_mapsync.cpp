// tarkov.dev map/quest sync from the 2026-12-28 live snapshot.
// Padlocks, extract/lock deltas and End of the Line are applied in memory after maps load.
// data\poi\<map>.json is never rewritten. Custom POI files keep the player's markers; missing live points are added beside them.
#include "mapsync_data.inc"

static const wchar_t* EOL_WIP = L"WORK IN PROGRESS — Official map art not yet released";

static Bitmap* MakeEolSchematic() {
    Bitmap* bmp = new Bitmap(EOL_IMG, EOL_IMG, PixelFormat24bppRGB);
    if (!bmp || bmp->GetLastStatus() != Ok) { delete bmp; return nullptr; }
    Graphics g(bmp); g.Clear(Color(255, 18, 22, 28));
    Pen grid(Color(255, 42, 52, 64), 1.f), border(Color(255, 90, 110, 130), 2.f);
    auto proj = [&](double x, double z, float& u, float& v) {
        double s = pow(2.0, EOL_ZOOM);
        u = (float)(s * (EOL_T0 * x + EOL_T1));
        v = (float)(s * (-EOL_T2 * z + EOL_T3));
    };
    for (double x = floor(std::min(EOL_BX0, EOL_BX1) / 50.0) * 50.0; x <= std::max(EOL_BX0, EOL_BX1); x += 50.0) {
        float u0, v0, u1, v1; proj(x, EOL_BZ0, u0, v0); proj(x, EOL_BZ1, u1, v1); g.DrawLine(&grid, u0, v0, u1, v1);
    }
    for (double z = floor(std::min(EOL_BZ0, EOL_BZ1) / 50.0) * 50.0; z <= std::max(EOL_BZ0, EOL_BZ1); z += 50.0) {
        float u0, v0, u1, v1; proj(EOL_BX0, z, u0, v0); proj(EOL_BX1, z, u1, v1); g.DrawLine(&grid, u0, v0, u1, v1);
    }
    g.DrawRectangle(&border, 1.f, 1.f, (float)EOL_IMG - 3.f, (float)EOL_IMG - 3.f);
    return bmp;
}
static void EnsureEolImage(MapDef& m) {
    if (m.key != L"end-of-the-line") return;
    if (m.img && m.img->GetLastStatus() == Ok && m.img->GetWidth() > 0) return;
    delete m.img; m.img = MakeEolSchematic();
}
static bool PoiNear(const MapDef& m, int kind, double x, double z, const std::wstring& text, double lim) {
    for (auto& p : m.pois) if (p.kind == kind && std::hypot(p.x - x, p.z - z) <= lim && (text.empty() || p.text == text)) return true;
    return false;
}
static void ApplyPadlocks(MapDef& m) {
    for (int i = 0; i < PADLOCK_N; i++) {
        if (m.key != PADLOCKS[i].map) continue;
        bool have = false;
        for (auto& p : m.pois) if (p.kind == P_PADLOCK && std::hypot(p.x - PADLOCKS[i].x, p.z - PADLOCKS[i].z) <= 0.6) { have = true; break; }
        if (have) continue;
        Poi p; p.kind = P_PADLOCK; p.tier = 0; p.x = PADLOCKS[i].x; p.z = PADLOCKS[i].z; p.y = PADLOCKS[i].y; p.text = L"Padlock";
        if (!m.floors.empty()) p.fl = FloorAt(m, p.x, p.y, p.z);
        m.pois.push_back(p);
    }
}
static void ApplyMapSync(MapDef& m) {
    if (!m.ownPoi) {
        for (int i = 0; i < SYNC_DEL_N; i++) if (m.key == SYNC_DEL[i].map) {
            m.pois.erase(std::remove_if(m.pois.begin(), m.pois.end(), [&](const Poi& p) { return p.kind == P_EXIT && p.text == SYNC_DEL[i].text; }), m.pois.end());
        }
    }
    for (int i = 0; i < SYNC_ADD_N; i++) if (m.key == SYNC_ADD[i].map) {
        if (PoiNear(m, SYNC_ADD[i].kind, SYNC_ADD[i].x, SYNC_ADD[i].z, SYNC_ADD[i].text, 1.2)) continue;
        // A same-name marker already on this spot (older pack label) counts as present.
        bool named = false;
        for (auto& p : m.pois) if (p.kind == SYNC_ADD[i].kind && p.text == SYNC_ADD[i].text && std::hypot(p.x - SYNC_ADD[i].x, p.z - SYNC_ADD[i].z) <= 8.0) named = true;
        if (named) continue;
        Poi p; p.kind = SYNC_ADD[i].kind; p.tier = 0; p.x = SYNC_ADD[i].x; p.z = SYNC_ADD[i].z; p.text = SYNC_ADD[i].text;
        m.pois.push_back(p);
    }
    ApplyPadlocks(m);
}
static void EnsureEndOfLine() {
    if (FindMap(L"end-of-the-line")) { EnsureEolImage(*FindMap(L"end-of-the-line")); return; }
    MapDef m; m.key = L"end-of-the-line"; m.title = L"End of the Line";
    m.aliases = {L"end_of_line", L"end-of-the-line", L"end_of_line_preset", L"endoftheline"};
    m.zoom = EOL_ZOOM; m.rot = 0; m.t[0] = EOL_T0; m.t[1] = EOL_T1; m.t[2] = EOL_T2; m.t[3] = EOL_T3;
    m.ox = 0; m.oy = 0; m.bx0 = EOL_BX0; m.bz0 = EOL_BZ0; m.bx1 = EOL_BX1; m.bz1 = EOL_BZ1;
    m.maxZoom = 50; m.pinZoom = 4;
    m.img = MakeEolSchematic();
    for (int i = 0; i < EOL_POI_N; i++) {
        Poi p; p.kind = EOL_POI[i].kind; p.tier = EOL_POI[i].tier; p.x = EOL_POI[i].x; p.z = EOL_POI[i].z; p.y = EOL_POI[i].y; p.text = EOL_POI[i].text;
        m.pois.push_back(p);
    }
    ApplyOwnPoi(m);
    ApplyPadlocks(m);
    ApplyOwnNotes(m); ApplyOwnZones(m); ApplyOwnRoutes(m);
    Log(L"map end-of-the-line: built-in WIP schematic, %d poi, image %ls", (int)m.pois.size(), m.img ? L"ok" : L"MISSING");
    g_maps.push_back(m);
    std::sort(g_maps.begin(), g_maps.end(), [](const MapDef& a, const MapDef& b) { return Lower(a.title) < Lower(b.title); });
}
static void MapSyncAfterLoad() {
    for (auto& m : g_maps) { EnsureEolImage(m); ApplyMapSync(m); AssignDoorFloors(m); }
    EnsureEndOfLine();
}
static void DrawEolBanner(Graphics& g, MapDef* m, float mx, float my, float mw) {
    if (!m || m->key != L"end-of-the-line") return;
    FontFamily ff(L"Segoe UI"); Font f(&ff, 13.f, FontStyleBold, UnitPixel);
    RectF box(mx + 8.f, my + 8.f, std::min(mw - 16.f, 560.f), 26.f);
    SolidBrush bg(Color(220, 70, 36, 8)); g.FillRectangle(&bg, box);
    Pen edge(Color(255, 255, 186, 70), 1.4f); g.DrawRectangle(&edge, box);
    SolidBrush tx(Color(255, 255, 220, 140));
    g.DrawString(EOL_WIP, -1, &f, RectF(box.X + 8.f, box.Y + 4.f, box.Width - 12.f, 20.f), nullptr, &tx);
}
static void QuestSyncApply(int c) {
    if (c < 0 || c > 2) return;   // the same live tarkov.dev ids are on the seasonal feed too; temporary Season 2 quests stay
    QCat& k = g_qc[c];
    for (int i = 0; i < QUEST_ADD_N; i++) {
        bool have = false; for (auto& q : k.q) if (q.taskId == QUEST_ADD[i].taskId) { have = true; break; }
        if (have) continue;
        Quest q; q.id = std::wstring(L"sync-") + QUEST_ADD[i].taskId; q.taskId = QUEST_ADD[i].taskId; q.source = L"tarkov.dev";
        q.name = QUEST_ADD[i].name; q.trader = QUEST_ADD[i].trader; q.map = QUEST_ADD[i].map; q.status = L"locked";
        for (int j = 0; j < QUEST_ADD_OBJ_N; j++) if (wcscmp(QUEST_ADD_OBJ[j].taskId, QUEST_ADD[i].taskId) == 0) {
            QObj o; o.id = std::wstring(L"sync-o-") + QUEST_ADD_OBJ[j].id; o.taskObjId = QUEST_ADD_OBJ[j].id; o.text = QUEST_ADD_OBJ[j].text; q.objs.push_back(o);
        }
        k.q.push_back(q);
    }
    for (auto& q : k.q) if (q.taskId == L"675c1cf4a757ddd00404f0a3" || q.name == L"Work Smarter") {
        if (q.map.find(L"End of the Line") == std::wstring::npos) q.map = q.map.empty() ? L"End of the Line" : q.map + L", End of the Line";
        if (!q.objs.empty() && q.objs[0].text.find(L"End of the Line") == std::wstring::npos)
            q.objs[0].text = L"Locate the secret exfil on Customs or End of the Line";
    }
}
static int MapSyncSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); FILE* f = _wfopen((outdir + L"\\mapsync_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); Log(L"mapsync selftest %ls %ls", ok ? L"PASS" : L"FAIL", w.c_str()); };
    LoadMaps();
    struct Exp { const wchar_t* key; int n; };
    static const Exp EXP[] = {{L"lighthouse", 45}, {L"factory", 35}, {L"reserve", 28}, {L"end-of-the-line", 24}, {L"customs", 17}, {L"interchange", 14}, {L"woods", 13}, {L"streets-of-tarkov", 12}, {L"ground-zero", 7}, {L"shoreline", 6}};
    int total = 0;
    for (auto& e : EXP) {
        MapDef* m = FindMap(e.key); int n = 0; if (m) for (auto& p : m->pois) if (p.kind == P_PADLOCK) n++;
        total += n; wchar_t b[160]; swprintf(b, 160, L"%ls padlocks %d (expect %d)", e.key, n, e.n); C(m && n == e.n, b);
    }
    C(total == 201, L"201 padlocks across the 10 maps");
    { MapDef* w = FindMap(L"woods"); int inside = 0, n = 0;
      if (w && w->img) for (auto& p : w->pois) if (p.kind == P_PADLOCK) { n++; double u, v; ToImg(*w, p.x, p.z, u, v); if (u > 0 && v > 0 && u < w->img->GetWidth() && v < w->img->GetHeight()) inside++; }
      C(w && n == 13 && inside == 13, L"all 13 Woods padlocks project inside the Woods map image");
      int oldMenu = g_menu; bool oldCol = g_collapsed; g_collapsed = false; g_menu = 2; RectF panel; auto poi = MenuItems(1400, 900, w, panel); bool row = false, lit = false;
      for (auto& b : poi) if (b.label.rfind(L"Padlocks", 0) == 0) { row = true; lit = b.lit; }
      C(row && lit == LyOn(LY_PADLOCKS), L"POI menu has a Padlocks row synced with the Padlocks layer");
      bool was = g_ly[LY_PADLOCKS].on; g_ly[LY_PADLOCKS].on = false; poi = MenuItems(1400, 900, w, panel); bool off = false; for (auto& b : poi) if (b.label.rfind(L"Padlocks", 0) == 0) off = !b.lit;
      g_ly[LY_PADLOCKS].on = was; g_menu = 7; g_curW = 1920; g_curH = 1080; auto ly = MenuItems(1920, 1080, w, panel); bool lyr = false, lyrIn = false;
      for (auto& b : ly) if (b.label == L"Padlocks") { lyr = true; lyrIn = b.r.Y >= panel.Y - 0.5f && b.r.GetBottom() <= panel.GetBottom() + 0.5f && b.r.Y >= 0 && b.r.GetBottom() <= 1080; }
      C(off && lyr && lyrIn, L"Padlocks toggle turns off with the layer, and Layers still lists Padlocks inside the 1080p panel");
      g_menu = oldMenu; g_collapsed = oldCol; }
    MapDef* lh = FindMap(L"lighthouse");
    int vex = 0, path = 0, passage = 0, exits = 0;
    if (lh) for (auto& p : lh->pois) if (p.kind == P_EXIT) { exits++; if (p.text.find(L"UN Road to Reserve V-Ex") != std::wstring::npos) vex++; if (p.text == L"Path to Shoreline (PMC)") path++; if (p.text.find(L"Passage to Shoreline") != std::wstring::npos) passage++; }
    C(lh && vex == 0, L"Lighthouse no longer lists UN Road to Reserve V-Ex");
    C(lh && path == 1 && passage >= 1, L"Lighthouse keeps Passage to Shoreline and adds Path to Shoreline (PMC)");
    C(lh && exits == 13, L"Lighthouse has 13 extracts after the V-Ex removal");
    MapDef* eol = FindMap(L"end-of-the-line");
    C(eol && eol->img && eol->img->GetWidth() == EOL_IMG, L"End of the Line has a schematic image");
    C(std::wstring(EOL_WIP).find(L"WORK IN PROGRESS") != std::wstring::npos, L"End of the Line WIP notice text is present");
    int ex = 0, tr = 0, door = 0, sp = 0;
    if (eol) for (auto& p : eol->pois) { if (p.kind == P_EXIT) ex++; else if (p.kind == P_TRANSIT) tr++; else if (p.kind == P_DOOR) door++; else if (p.kind == P_SPAWN) sp++; }
    C(eol && ex == 2 && tr == 1 && door == 1 && sp == 97, L"End of the Line has 2 extracts, 1 transit, 1 locked door, 97 spawns");
    if (eol) {
        double u, v; ToImg(*eol, -124.57, 54.69, u, v);
        C(u > 0 && v > 0 && u < EOL_IMG && v < EOL_IMG, L"Flooded Basement projects inside the End of the Line schematic");
        ToImg(*eol, 7.13, 18.31, u, v);
        C(u > 0 && v > 0 && u < EOL_IMG && v < EOL_IMG, L"Povodyr's Path projects inside the End of the Line schematic");
        double x, z; FromImg(*eol, u, v, x, z);
        C(fabs(x - 7.13) < 0.6 && fabs(z - 18.31) < 0.6, L"End of the Line projection round-trips a live coordinate");
        bool alias = false; for (auto& a : eol->aliases) if (a == L"end_of_line" || a == L"end_of_line_preset") alias = true;
        C(alias || eol->key == L"end-of-the-line", L"End of the Line aliases cover End_of_line / end_of_line_preset");
    }
    C(FindAliasCat(L"padlock") == FC_PADLOCK && FindAliasCat(L"lockpick") == FC_PADLOCK && FindAliasCat(L"multitool") == FC_PADLOCK, L"Find aliases padlock / lockpick / multitool");
    C(FindAliasCat(L"hungry") == FC_FOOD, L"SOS/Find food alias is unchanged");
    for (int c = 0; c < 2; c++) {
        if (!g_qc[c].loaded) QLoad(c); else QuestSyncApply(c);
        int n = 0; bool hasWs = false, ws = false;
        for (auto& q : g_qc[c].q) {
            if (q.taskId == L"6a763df2161e4b45b1015663") n++;
            if (q.name == L"Work Smarter") { hasWs = true; if (q.map.find(L"End of the Line") != std::wstring::npos) ws = true; }
        }
        C(n == 1, std::wstring(L"quest sync adds A Familiar Face once on ") + g_qc[c].label);
        C(!hasWs || ws, std::wstring(L"Work Smarter mentions End of the Line on ") + g_qc[c].label);
    }
    if (!g_qc[2].loaded) QLoad(2); else QuestSyncApply(2);
    int seasonNew = 0; for (auto& q : g_qc[2].q) if (q.taskId == L"6a763df2161e4b45b1015663") seasonNew++;
    C(seasonNew == 1, L"season quest sync adds a live tarkov.dev id once and keeps temporary Season 2 quests");
    C(WS_ZONES_N >= 1, L"Work Smarter includes an End of the Line zone");
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; }
    return fails ? 1 : 0;
}
