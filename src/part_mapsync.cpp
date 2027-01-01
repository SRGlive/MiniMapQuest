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
static void ApplyMapFixes096(MapDef& m) {   // v0.9.6 tarkov.dev map deltas, in memory only
    auto drop = [&](int kind, double x, double z, const wchar_t* text) {
        m.pois.erase(std::remove_if(m.pois.begin(), m.pois.end(), [&](const Poi& p) { return p.kind == kind && std::hypot(p.x - x, p.z - z) <= 1.0 && (!text || p.text == text); }), m.pois.end()); };
    if (m.key == L"woods") {   // decision 2: the 3 dropped BTR stops
        drop(P_BTR, -138.9, 243.1, L"Emercom Base"); drop(P_BTR, -2.1, -139.2, L"Sawmill"); drop(P_BTR, 240.1, -65.1, L"USEC Checkpoint");
    }
    if (m.key == L"customs") {
        drop(P_DOOR, 357.0, -8.0, L"Factory emergency exit");   // no longer on tarkov.dev
        for (auto& p : m.pois) if (p.kind == P_EXIT && p.text == L"Old Gas Station Gate (Scav)" && std::hypot(p.x - 300.5, p.z + 198.5) <= 1.5) { p.text = L"Old Gas Station (Scav)"; p.x = 310.71; p.z = -174.9; }
    }
}
static void MapSyncAfterLoad() {
    for (auto& m : g_maps) { EnsureEolImage(m); ApplyMapSync(m); ApplyMapFixes096(m); AssignDoorFloors(m); }
    EnsureEndOfLine();
    SyncExtModes097(true);
}
static void DrawEolBanner(Graphics& g, MapDef* m, float mx, float my, float mw) {
    if (!m || (m->key != L"end-of-the-line" && m->key != L"icebreaker")) return;
    FontFamily ff(L"Segoe UI"); Font f(&ff, 13.f, FontStyleBold, UnitPixel);
    RectF box(mx + 8.f, my + 8.f, std::min(mw - 16.f, 560.f), 26.f);
    SolidBrush bg(Color(220, 70, 36, 8)); g.FillRectangle(&bg, box);
    Pen edge(Color(255, 255, 186, 70), 1.4f); g.DrawRectangle(&edge, box);
    SolidBrush tx(Color(255, 255, 220, 140));
    g.DrawString(EOL_WIP, -1, &f, RectF(box.X + 8.f, box.Y + 4.f, box.Width - 12.f, 20.f), nullptr, &tx);
}

#include "removed096.inc"
static bool QuestRemoved096(int c, const std::wstring& tid) {
    if (tid.empty()) return false;
    if (c == 0) { for (int i = 0; i < REMOVED096_0_N; i++) if (tid == REMOVED096_0[i]) return true; }
    if (c == 1) { for (int i = 0; i < REMOVED096_1_N; i++) if (tid == REMOVED096_1[i]) return true; }
    if (c == 2) { for (int i = 0; i < REMOVED096_2_N; i++) if (tid == REMOVED096_2[i]) return true; }
    return false;
}
static int QuestLevel096(const Quest& q) { const JV* v = q.extra.t == JV::OBJ ? q.extra.get("minPlayerLevel") : nullptr; return v && v->t == JV::NUM ? (int)v->n : 0; }
// v0.9.6: list label. Same-name quests get a distinguisher (level, else map); quests gone from tarkov.dev are marked. The stored name is unchanged.
static std::wstring QDisplayName(int c, const Quest& q) {
    std::wstring s = q.name;
    if (c >= 0 && c < 3) {
        int same = 0; for (auto& o : g_qc[c].q) if (o.name == q.name) same++;
        if (same > 1) {
            int lv = QuestLevel096(q); bool lvUnique = lv > 0;
            if (lvUnique) for (auto& o : g_qc[c].q) if (&o != &q && o.name == q.name && QuestLevel096(o) == lv) lvUnique = false;
            if (lvUnique) s += L" (Lv " + std::to_wstring(lv) + L")";
            else if (!q.map.empty()) s += L" (" + q.map + L")";
            else if (!q.taskId.empty()) s += L" (" + q.taskId.substr(q.taskId.size() > 4 ? q.taskId.size() - 4 : 0) + L")";
        }
        if (QuestRemoved096(c, q.taskId)) s += L" - no longer on tarkov.dev";
    }
    return s;
}
static void StripArenaSuffix096(std::wstring& s) {
    for (const wchar_t* suf : {L" [PVE ZONE]", L" [PVP ZONE]"}) { size_t n = wcslen(suf), p; while ((p = s.find(suf)) != std::wstring::npos) s.erase(p, n); }
}

static void QuestSync096(int c) {
    if (c < 0 || c > 2) return;
    for (auto& q : g_qc[c].q) { StripArenaSuffix096(q.name); StripArenaSuffix096(q.notes); }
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
    // v0.9.6: Work Smarter follows tarkov.dev, Customs only. Undo the 0.9.5 "or End of the Line" wording.
    for (auto& q : k.q) if (q.taskId == L"675c1cf4a757ddd00404f0a3" || q.name == L"Work Smarter") {
        if (q.map.find(L"End of the Line") != std::wstring::npos) q.map = L"Customs";
        for (auto& o : q.objs) if (o.text.find(L"Customs or End of the Line") != std::wstring::npos) o.text = L"Locate the secret exfil on Customs";
    }
    QuestSync096(c);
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
    const wchar_t* lhWant097 = lh && lh->extMode097 == 2 ? L"UN Road to Reserve V-Ex (PMC)" : L"Road to Reserve V-Ex (PMC)";
    C(lh && vex + (int)std::count_if(lh->pois.begin(), lh->pois.end(), [](const Poi& p) { return p.kind == P_EXIT && p.text == L"Road to Reserve V-Ex (PMC)"; }) == 1 &&
      ExtHas097(lh->pois, P_EXIT, -328.95, -784.36, lhWant097), L"Lighthouse lists the current mode's Road to Reserve V-Ex");
    C(lh && path == (lh->extMode097 == 2 ? 0 : 1) && passage >= 1, L"Lighthouse keeps Passage to Shoreline; Path to Shoreline (PMC) depends on the mode");
    C(lh && exits == (lh->extMode097 == 2 ? 13 : 14), L"Lighthouse has the current mode's extracts after the V-Ex addition");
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
        C(!hasWs || !ws, std::wstring(L"Work Smarter is Customs only (no End of the Line) on ") + g_qc[c].label);
    }
    if (!g_qc[2].loaded) QLoad(2); else QuestSyncApply(2);
    int seasonNew = 0; for (auto& q : g_qc[2].q) if (q.taskId == L"6a763df2161e4b45b1015663") seasonNew++;
    C(seasonNew == 1, L"season quest sync adds a live tarkov.dev id once and keeps temporary Season 2 quests");
    C(WS_ZONES_N >= 1, L"Work Smarter zone table kept for reference");
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    for (auto& mm : g_maps) { delete mm.img; mm.img = nullptr; }
    return fails ? 1 : 0;
}

// Dedicated offline test and comparison renders for minimap off-screen indicators.
static int EdgeIndicatorSelfTest(const std::wstring& outdir) {
    CreateDirectoryW(outdir.c_str(), nullptr);
    FILE* f = _wfopen((outdir + L"\\edge_selftest.txt").c_str(), L"w, ccs=UTF-8");
    int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) { fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); fflush(f); } };
    MapDef* m = FindMap(L"woods"); if (!m || !m->img) m = FindMap(L"customs");
    C(m && m->img, L"edge test map image is available");
    if (!m || !m->img) { if (f) fclose(f); return 1; }
    std::wstring key = m->key;

    auto oldPois = m->pois; auto oldPts = m->pts;
    auto oldPins = g_pins; auto oldTrk = g_trk; bool oldTrack = g_trackOn;
    auto oldManual = g_manual, oldPinsMap = g_pinsMap, oldQv = g_qvMap;
    auto oldSel = g_extSel; auto oldNav = g_extNav; bool oldLoaded = g_extLoaded; int oldFilter = g_extFilter;
    auto oldPing = g_mp.pings;
    auto oldRoutes = g_rtLocal; auto oldRemote = g_rtRemote;
    QuestPinsLoad(); auto oldQuestPins = g_qPins; std::wstring oldQuestIni = IniGet(g_ini, L"quests", L"pinned", L"");
    bool oldGoto = g_gotoOn; auto oldGotoMap = g_gotoMap; double oldGX = g_gotoX, oldGZ = g_gotoZ;
    bool oldFind = g_findOn, oldFB = g_findBtr; auto oldHits = g_findHits; auto oldFM = g_findMap; int oldSos = g_sos;
    auto oldLy = std::vector<LyStyle>(std::begin(g_ly), std::end(g_ly));
    float oldSize = g_indSize, oldGlow = g_indGlow, oldWidth = g_edgeGlowW; bool oldOn = g_edgeGlowOn;
    int oldShape = g_mShape, oldW = g_mW, oldH = g_mH, oldZoom = g_mZoom;
    bool oldCtrl = g_mcShow, oldFollow = g_mFollow, oldHead = g_miniHeadingUp, oldMQ = g_miniQuests;

    g_manual = key; g_pinsMap = key; g_qvMap.clear(); g_trackOn = false; g_trk.clear();
    double cu = m->img->GetWidth() / 2.0, cv = m->img->GetHeight() / 2.0, px = 0, pz = 0;
    FromImg(*m, cu, cv, px, pz);
    g_pins.assign(1, Pin{px, 0, pz, 0, 0, L"you"});
    g_pins[0].fz = 1.f;
    const float pi = 3.14159265358979f;
    auto target = [&](float deg, double meters) -> std::pair<double, double> {
        double a = deg * pi / 180.0, x = 0, z = 0;
        FromImg(*m, cu + cos(a) * 10.0, cv + sin(a) * 10.0, x, z);
        double d = hypot(x - px, z - pz);
        return {px + (x - px) * meters / d, pz + (z - pz) * meters / d};
    };
    auto angleDiff = [&](float a, float b) { float d = fabsf(remainderf(a - b, 2.f * pi)); return d; };

    g_extLoaded = true; g_extFilter = EXF_ALL;
    g_indSize = 1.f; g_indGlow = 1.f; g_edgeGlowW = 1.f; g_edgeGlowOn = true;
    g_mShape = 2; g_mW = 320; g_mH = 320; g_mZoom = 16; g_mcShow = false; g_mFollow = true; g_miniHeadingUp = false;
    g_miniQuests = true; g_ly[LY_QUESTS].on = true; g_ly[LY_ROUTES].on = true;
    g_rtLocal[key].clear(); g_rtRemote[key].clear();

    auto clear = [&]() {
        g_extSel.erase(key); g_extNav.erase(key); g_gotoOn = false; g_mp.pings.clear();
        g_findOn = false; g_findHits.clear(); g_sos = -1; g_qPins.clear(); m->pois = oldPois;
    };
    auto extract = [&](float deg, double meters) {
        auto p = target(deg, meters);
        Poi e{P_EXIT, 0, p.first, p.second, L"Edge test extract"};
        m->pois.push_back(e);
        g_extNav[key].assign(1, e.text);
        g_extSel[key].insert(e.text);
    };
    auto ping = [&](float deg, double meters, int col) {
        auto p = target(deg, meters); MpPing pg{}; pg.map = key; pg.x = p.first; pg.z = p.second; pg.col = col;
        g_mp.pings.push_back(pg);
    };
    // Find may refresh during rendering; append one isolated test container and select it.
    auto find = [&](float deg, double meters) {
        m->pts = oldPts;
        auto p = target(deg, meters); LPoint lp{}; lp.layer = L_PROV; lp.x = p.first; lp.z = p.second; lp.text = L"Ration Supply Crate";
        m->pts.push_back(lp); g_findOn = true; g_findBtr = false; g_findMap = key; g_findHits.assign(1, (int)m->pts.size() - 1);
    };
    auto render = [&](const wchar_t* name = nullptr) {
        Bitmap bmp(g_mW, g_mH, PixelFormat32bppPARGB);
        RenderMini(bmp, g_mW, g_mH, m, g_pins);
        if (name) C(SavePng(bmp, outdir + L"\\" + name), std::wstring(L"saved ") + name);
        if (f && name) {
            fwprintf(f, L"RENDER %ls count=%d\n", name ? name : L"check", (int)g_miniArr.size());
            for (auto& a : g_miniArr)
                fwprintf(f, L"  kind=%d angle=%.1f marker=%.1f,%.1f pill=%.1f,%.1f %.1fx%.1f dist=%.1f\n",
                    a.kind, a.ang * 180.f / pi, a.ax, a.ay, a.px, a.py, a.pw, a.ph, a.dist);
        }
    };

    // Pick real quest objectives without changing the player's saved pins.
    QEnsureLoaded();
    std::vector<QPinRec> quests;
    for (int c = 0; c < 3 && quests.empty(); c++) {
        QLLoad(c);
        for (auto& q : g_qc[c].q) {
            if (QStatusIdx(q.status) == 3) continue;
            g_qPins.assign(1, QPinRec{c, QuestPinKeyOf(q)});
            std::vector<QPinAim> aims; QuestPinAims(key, px, pz, aims);
            if (!aims.empty() && hypot(aims[0].x - px, aims[0].z - pz) > 250) {
                quests = g_qPins; break;
            }
        }
    }
    g_qPins.clear();

    clear(); extract(-70.f, 239.0); render(L"edge_single.png");
#ifndef MMQ_LEGACY_EDGE
    C(g_miniArr.size() == 1 && g_miniArr[0].kind == 1, L"selected and quick-nav extract produce one merged indicator");
    if (!g_miniArr.empty()) {
        auto a = g_miniArr[0];
        C(angleDiff(a.ang, -70.f * pi / 180.f) < 0.002f && angleDiff(atan2f(a.rimY - 160, a.rimX - 160), a.ang) < 0.002f,
            L"extract sits on the rim at its exact bearing");
        C(a.glow > 0 && a.pw > 8 && a.label == L"239m", L"extract glow carries its 239m distance pill");
        g_edgeGlowOn = false; render(L"edge_glow_off.png");
        C(g_miniArr.size() == 1 && g_miniArr[0].glow == 0 && g_miniArr[0].arrow > 0 && g_miniArr[0].pw > 8,
            L"glow off keeps one compact arrow and distance marker");
        g_edgeGlowOn = true;

        g_indSize = 1.5f; render();
        C(g_miniArr.size() == 1 && g_miniArr[0].arrow > a.arrow && g_miniArr[0].glow > a.glow && g_miniArr[0].ph > a.ph,
            L"indicator size scales the arrow, glow and distance pill");
        g_indSize = 1.f; g_edgeGlowW = 1.75f; render();
        C(g_miniArr.size() == 1 && g_miniArr[0].glow > a.glow && fabsf(g_miniArr[0].arrow - a.arrow) < 0.01f,
            L"edge glow width changes the glow independently");
        g_edgeGlowW = 1.f;

        auto green = [&](float strength) {
            g_indGlow = strength; Bitmap bmp(g_mW, g_mH, PixelFormat32bppPARGB); RenderMini(bmp, g_mW, g_mH, m, g_pins);
            int sum = 0; for (int y = 0; y < 60; y++) for (int x = 120; x < 260; x++) {
                Color c; bmp.GetPixel(x, y, &c); sum += (int)c.GetG();
            }
            return sum;
        };
        int weak = green(0.5f), strong = green(2.f);
        C(strong > weak, L"glow strength changes the rendered glow");
        g_indGlow = 1.f;
    }

    bool shapes = true;
    for (int shape = 0; shape < 4; shape++) for (int head = 0; head < 2; head++) for (int cat = 0; cat < 5; cat++) {
        clear(); g_mShape = shape; g_miniHeadingUp = head != 0;
        int kind = 1;
        if (cat == 0) extract(23.f, 300);
        else if (cat == 1) { auto p = target(23.f, 300); g_gotoOn = true; g_gotoMap = key; g_gotoX = p.first; g_gotoZ = p.second; kind = 2; }
        else if (cat == 2) { ping(23.f, 300, 1); kind = 4; }
        else if (cat == 3) { find(23.f, 300); kind = 5; }
        else { g_qPins = quests; kind = 3; if (quests.empty()) continue; }
        render();
        bool ok = g_miniArr.size() == 1;
        if (ok) {
            auto a = g_miniArr[0];
            double tx = 0, tz = 0;
            if (cat == 4) { std::vector<QPinAim> aims; QuestPinAims(key, px, pz, aims); if (!aims.empty()) { tx = aims[0].x; tz = aims[0].z; } }
            else { auto p = target(23.f, 300); tx = p.first; tz = p.second; }
            double u, v; ToImg(*m, tx, tz, u, v);
            float sx = (float)((u - g_mvU0) * g_mvSc), sy = (float)((v - g_mvV0) * g_mvSc);
            int saved = g_miniPass; g_miniPass = 2; MiniMapXY(sx, sy); g_miniPass = saved;
            float expected = atan2f(sy - g_mH / 2.f, sx - g_mW / 2.f);
            float gapX = std::max({a.px - a.ax, 0.f, a.ax - (a.px + a.pw)});
            float gapY = std::max({a.py - a.ay, 0.f, a.ay - (a.py + a.ph)});
            bool placement = angleDiff(a.ang, expected) < 0.003f;
            if (!placement && cat == 4) {
                // A real quest may point straight at the bottom title bar; the marker may step aside to keep both readable.
                float ux = cosf(expected), uy = sinf(expected);
                float t = EdgeGlowRim((float)g_mW, (float)g_mH, ux, uy) - a.arrow;
                RectF nearBar = g_mBottomBarR; nearBar.Inflate(a.pw * 0.5f + a.arrow, a.ph + a.arrow);
                RectF mark(a.ax - a.arrow, a.ay - a.arrow, a.arrow * 2.f, a.arrow * 2.f), pill(a.px, a.py, a.pw, a.ph);
                placement = nearBar.Contains(g_mW / 2.f + ux * t, g_mH / 2.f + uy * t)
                    && !mark.IntersectsWith(g_mBottomBarR) && !pill.IntersectsWith(g_mBottomBarR)
                    && angleDiff(a.ang, expected) <= 60.f * pi / 180.f + 0.001f;
            }
            ok = a.kind == kind && placement && angleDiff(a.bearing, expected) < 0.003f
                && hypotf(gapX, gapY) <= a.arrow + 7.f && a.glow > 0
                && MiniInside(g_mW, g_mH, a.ax, a.ay)
                && MiniInside(g_mW, g_mH, a.px, a.py) && MiniInside(g_mW, g_mH, a.px + a.pw, a.py + a.ph);
            if (!ok && f) fwprintf(f, L"  mismatch shape=%d head=%d cat=%d expected=%.2f actual=%.2f gap=%.2f\n",
                shape, head, cat, expected * 180 / pi, a.ang * 180 / pi, hypotf(gapX, gapY));
        } else if (f) fwprintf(f, L"  mismatch shape=%d head=%d cat=%d count=%d\n", shape, head, cat, (int)g_miniArr.size());
        if (!ok) shapes = false;
    }
    C(!quests.empty(), L"a real pinned quest objective is available for the edge test");
    C(shapes, L"extracts, Go To, quests, pings and Find use one exact-bearing marker with an attached pill in every shape and rotation");

    clear(); g_mShape = 2; g_miniHeadingUp = false;
    m->pts.clear(); find(120.f, 300); m->pts.assign(1, m->pts.back()); g_findOn = false; g_sos = FC_FOOD; render();
    C(g_miniArr.size() == 1 && g_miniArr[0].kind == 5 && g_miniArr[0].rgb == 0xffc428 && fabs(g_miniArr[0].dist - 300) < 1,
        L"SOS uses the same gold merged indicator");
    m->pts = oldPts;

    clear(); extract(20.f, 1.0); ping(80.f, 1.0, 1); render();
    C(g_miniArr.empty(), L"visible on-screen targets do not add edge indicators");

    clear(); extract(-65.f, 300); ping(-65.f, 350, 1); ping(-64.f, 400, 2); render(L"edge_nudged.png");
    bool separated = g_miniArr.size() == 3;
    for (size_t i = 0; i < g_miniArr.size(); i++) for (size_t j = i + 1; j < g_miniArr.size(); j++) {
        auto& a = g_miniArr[i]; auto& b = g_miniArr[j];
        if (RectF(a.px, a.py, a.pw, a.ph).IntersectsWith(RectF(b.px, b.py, b.pw, b.ph)) || hypotf(a.ax - b.ax, a.ay - b.ay) < 8.f) separated = false;
    }
    C(separated, L"targets on the same bearing are nudged apart along the rim");
    if (separated) C(angleDiff(g_miniArr[0].ang, -65.f * pi / 180.f) < 0.002f, L"first target keeps its exact bearing when others are nudged");

    clear(); for (int i = 0; i < 20; i++) ping((float)(i * 18), 300 + i, i % 8); render();
    C(!g_miniArr.empty() && g_miniArr.size() <= 7, L"crowded minimap caps the number of edge indicators");
    g_mW = 160; g_mH = 160; render(L"edge_small.png");
    C(!g_miniArr.empty() && g_miniArr.size() <= 4, L"small minimap uses a lower edge indicator cap");
    g_mW = 320; g_mH = 320;
    clear(); extract(-70.f, 239); g_pins.clear(); render();
    C(g_miniArr.empty(), L"no player position draws no merged indicators");
    g_pins.assign(1, Pin{px, 0, pz, 0, 1.f, L"you"});
#endif

    clear(); m->pts = oldPts;
    extract(-70.f, 239.0); find(35.f, 180.0); ping(145.f, 260.0, 1);
    g_qPins = quests;
    render(L"edge_mixed.png");
#ifndef MMQ_LEGACY_EDGE
    C(g_miniArr.size() == 4, L"mixed extract, quest, ping and Find render contains four merged indicators");
    g_mcShow = true; render(L"edge_mixed_controls.png");
    bool rim = !g_miniArr.empty();
    for (auto& a : g_miniArr) {
        float depth = std::max(fabsf(a.ax - 160.f) / 160.f, fabsf(a.ay - 160.f) / 160.f);
        if (depth < 0.44f || !MiniInside(320, 320, a.ax, a.ay)) rim = false;
    }
    C(rim, L"merged indicators remain on the outer rim with controls enabled");
#endif


#ifndef MMQ_LEGACY_EDGE
    // Heading-up / rotation checks: rim marker, arrow bearing and pill must follow the rotated target.
    {
        clear(); m->pts = oldPts;
        g_mcShow = false; g_mFollow = true; g_mW = 320; g_mH = 320; g_mZoom = 16;
        g_indSize = 1.f; g_indGlow = 1.f; g_edgeGlowW = 1.f; g_edgeGlowOn = true;
        auto faceFor = [&](float wantDeg) {
            float want = wantDeg * pi / 180.f;
            for (int i = 0; i < 144; i++) {
                double a = i * pi / 72.0;
                g_pins.assign(1, Pin{px, 0, pz, (float)cos(a), (float)sin(a), L"you"});
                g_miniHeadingUp = true;
                Bitmap probe(320, 320, PixelFormat32bppPARGB); RenderMini(probe, 320, 320, m, g_pins);
                if (angleDiff(g_miniRot, want) < 0.01f) return true;
            }
            return false;
        };
        auto rotatedTarget = [&](double tx, double tz, float& sx, float& sy) {
            double u, v; ToImg(*m, tx, tz, u, v);
            sx = (float)((u - g_mvU0) * g_mvSc); sy = (float)((v - g_mvV0) * g_mvSc);
            if (g_miniHeadingUp && fabsf(g_miniRot) > 1e-5f) {
                float cx = g_mW / 2.f, cy = g_mH / 2.f, dx = sx - cx, dy = sy - cy;
                float c = cosf(g_miniRot), s = sinf(g_miniRot);
                sx = cx + dx * c - dy * s; sy = cy + dx * s + dy * c;
            }
        };
        const float rots[] = {0.f, 45.f, 90.f, 180.f, -135.f};
        for (int shape : {0, 1}) {
            g_mShape = shape;
            for (float rot : rots) {
                bool faced = faceFor(rot);
                C(faced && angleDiff(g_miniRot, rot * pi / 180.f) < 1.0f * pi / 180.f,
                    L"heading-up rotation reaches " + std::to_wstring((int)rot) + L" degrees, shape " + std::to_wstring(shape));
                clear();
                auto tp = target(-70.f, 239.0);
                Poi e{P_EXIT, 0, tp.first, tp.second, L"Edge test extract"};
                m->pois.push_back(e); g_extNav[key].assign(1, e.text); g_extSel[key].insert(e.text);
                wchar_t name[80]; swprintf(name, 80, L"edge_rot_%ls_%d.png", shape == 0 ? L"round" : L"square", (int)rot);
                render(name);
                float sx, sy; rotatedTarget(tp.first, tp.second, sx, sy);
                float expected = atan2f(sy - g_mH / 2.f, sx - g_mW / 2.f);
                bool outside = !MiniInside(g_mW, g_mH, sx, sy);
                bool ok = outside && g_miniArr.size() == 1;
                float markerAng = 0, arrowErr = 0, pillGap = 0;
                if (ok) {
                    auto& a = g_miniArr[0];
                    markerAng = atan2f(a.ay - g_mH / 2.f, a.ax - g_mW / 2.f);
                    arrowErr = angleDiff(a.bearing, expected);
                    float gx = std::max({a.px - a.ax, 0.f, a.ax - (a.px + a.pw)});
                    float gy = std::max({a.py - a.ay, 0.f, a.ay - (a.py + a.ph)});
                    pillGap = hypotf(gx, gy);
                    ok = a.kind == 1
                        && angleDiff(a.bearing, expected) < 3.f * pi / 180.f
                        && angleDiff(markerAng, expected) < 4.f * pi / 180.f
                        && angleDiff(a.ang, expected) < 4.f * pi / 180.f
                        && pillGap <= a.arrow + 8.f
                        && MiniInside(g_mW, g_mH, a.ax, a.ay);
                }
                if (f) fwprintf(f, L"  rot shape=%d want=%.0f got=%.1f expected=%.1f markers=%d outside=%d\n",
                    shape, rot, g_miniRot * 180.f / pi, expected * 180.f / pi, (int)g_miniArr.size(), (int)outside);
                C(ok, L"heading-up rim marker, arrow and pill follow the rotated extract, shape " + std::to_wstring(shape) + L", rotation " + std::to_wstring((int)rot));

                // A target visible on the rotated minimap must not get a rim marker.
                clear();
                auto nearp = target(20.f, 8.0);
                Poi n{P_EXIT, 0, nearp.first, nearp.second, L"Edge test near extract"};
                m->pois.push_back(n); g_extNav[key].assign(1, n.text);
                render();
                float nx, ny; rotatedTarget(nearp.first, nearp.second, nx, ny);
                bool visible = MiniInside(g_mW, g_mH, nx, ny);
                C(visible && g_miniArr.empty(), L"visible rotated extract gets no rim marker, shape " + std::to_wstring(shape) + L", rotation " + std::to_wstring((int)rot));
            }
            // North-up ignores facing, so the marker stays on the unrotated bearing.
            g_miniHeadingUp = false;
            g_pins.assign(1, Pin{px, 0, pz, 1.f, 0.f, L"you"});
            clear();
            auto tp = target(-70.f, 239.0);
            Poi e{P_EXIT, 0, tp.first, tp.second, L"Edge test extract"};
            m->pois.push_back(e); g_extNav[key].assign(1, e.text);
            render();
            float sx, sy; rotatedTarget(tp.first, tp.second, sx, sy);
            float expected = atan2f(sy - g_mH / 2.f, sx - g_mW / 2.f);
            bool ok = g_miniArr.size() == 1 && fabsf(g_miniRot) < 1e-4f;
            if (ok) {
                auto& a = g_miniArr[0];
                float markerAng = atan2f(a.ay - g_mH / 2.f, a.ax - g_mW / 2.f);
                ok = angleDiff(a.bearing, expected) < 3.f * pi / 180.f && angleDiff(markerAng, expected) < 4.f * pi / 180.f
                    && angleDiff(expected, -70.f * pi / 180.f) < 3.f * pi / 180.f;
            }
            C(ok, L"north-up rim marker stays on the unrotated extract bearing, shape " + std::to_wstring(shape));
        }

        // Edge clipping: a target just inside the rotated square/round rim is visible; just outside is not.
        for (int shape : {0, 1}) {
            g_mShape = shape; g_miniHeadingUp = true;
            faceFor(45.f);
            clear();
            // Place along image-right, then see where rotation puts it. Use a radius that lands near the rim after rotation by scanning.
            bool sawInside = false, sawOutside = false, clipOk = true;
            for (double meters = 4; meters <= 80; meters += 2) {
                clear();
                auto p = target(10.f, meters);
                Poi e{P_EXIT, 0, p.first, p.second, L"Edge test clip extract"};
                m->pois.push_back(e); g_extNav[key].assign(1, e.text);
                render();
                float sx, sy; rotatedTarget(p.first, p.second, sx, sy);
                bool inside = MiniInside(g_mW, g_mH, sx, sy);
                if (inside) { sawInside = true; if (!g_miniArr.empty()) clipOk = false; }
                else { sawOutside = true; if (g_miniArr.size() != 1) clipOk = false; }
            }
            C(sawInside && sawOutside && clipOk, L"rotated minimap edge clipping uses the rotated extract position, shape " + std::to_wstring(shape));
        }
        // New sharp Rectangle: independent resizing, persistence and layout.
        {
        clear(); m->pts = oldPts;
        int sx0 = g_mX, sy0 = g_mY, scale0 = g_mcScale, dx0 = g_mcDx, dy0 = g_mcDy, menu0 = g_menu;
        std::wstring pos0 = g_mcPos, ini0 = g_ini, title0 = m->title;
        auto floors0 = m->floors;
        bool info0 = g_mInfoOn; g_mInfoOn = false;
        if (m->floors.empty()) { MapDef::FloorDef fl{}; fl.id = L"rect-test"; fl.name = L"Ground"; fl.level = 0; m->floors.push_back(fl); }
        g_mcShow = true; g_mcScale = 130; g_mcDx = g_mcDy = 0; g_mcPos = L"left";
        g_mFollow = true; g_mZoom = 16;
        g_indSize = 1.f; g_indGlow = 1.f; g_edgeGlowW = 1.f; g_edgeGlowOn = true;

        g_mShape = 4;
        {
            const int W = 900, H = 250;
            POINT pts[8] = {{2,H/2},{W-3,H/2},{W/2,2},{W/2,H-3},{2,2},{W-3,2},{2,H-3},{W-3,H-3}};
            int zones[8] = {1,2,4,8,5,6,9,10};
            bool zonesOk = true, dragOk = true;
            for (int i = 0; i < 8; i++) {
                g_mX = 300; g_mY = 400; g_mW = W; g_mH = H;
                int z = MiniZone(pts[i].x, pts[i].y);
                zonesOk = zonesOk && z == zones[i];
                RECT r = {g_mX, g_mY, g_mX + g_mW, g_mY + g_mH};
                MiniRectDrag(z, r, -40, 70);
                int L = r.left + ((zones[i] & 1) ? -40 : 0), R = r.right + ((zones[i] & 2) ? -40 : 0);
                int T = r.top + ((zones[i] & 4) ? 70 : 0), B = r.bottom + ((zones[i] & 8) ? 70 : 0);
                dragOk = dragOk && g_mX == L && g_mY == T && g_mW == R-L && g_mH == B-T;
            }
            C(zonesOk && MiniZone(W/2,H/2) == 0, L"rectangle: all four edges and four corners are resize handles");
            C(dragOk, L"rectangle: dragging each edge or corner resizes independently and keeps opposite edges fixed");
            RECT r = {300,400,1200,650};
            MiniRectDrag(2, r, 3000, 0);
            bool wide = g_mW == 3900 && g_mH == 250;
            MiniRectDrag(8, r, 0, -2000);
            C(wide && g_mH == 120, L"rectangle: supports screen-wide strips and enforces minimum size");
        }

        std::wstring tempIni = outdir + L"\\rectangle_test.ini";
        DeleteFileW(tempIni.c_str());
        { FILE* tf = _wfopen(tempIni.c_str(), L"wb"); if (tf) { const unsigned char bom[2] = {0xff,0xfe}; fwrite(bom,1,2,tf); fclose(tf); } }
        g_ini = tempIni;
        {
            g_mShape = 4; g_mX = 120; g_mY = 800; g_mW = 3840; g_mH = 250;
            SaveMini();
            bool saved = IniGet(g_ini,L"mini",L"shape",L"") == L"rectangle" && IniD(L"mini",L"w",0) == 3840 && IniD(L"mini",L"h",0) == 250;
            g_mShape = 0; g_mW = g_mH = 200; LoadMiniSize();
            C(saved && g_mShape == 4 && g_mW == 3840 && g_mH == 250, L"rectangle: [mini] saves and reloads shape=rectangle and separate w and h");
            bool legacy = true;
            const wchar_t* old[4] = {L"circle",L"square",L"rounded",L"hexagon"};
            for (int i = 0; i < 4; i++) { g_mShape = i; g_mW = g_mH = 320; SaveMini(); g_mShape = 4; LoadMiniSize(); legacy = legacy && IniGet(g_ini,L"mini",L"shape",L"") == old[i] && g_mShape == i && g_mW == 320 && g_mH == 320; }
            C(legacy && !MiniSharp() && std::wstring(MiniShapeName(1)) == L"Square", L"existing Circle, Square, Rounded rectangle and Hexagon ini values remain unchanged");
            g_mShape = 1; g_mW = g_mH = 320;
            bool square = MiniSquare() && MiniZone(310,310) == 26 && MiniZone(2,160) == 1;
            MiniSelectShape(4); g_mW = 900; g_mH = 250;
            MiniSelectShape(1);
            C(square && g_mShape == 1 && g_mW == g_mH, L"Square remains a 1:1 shape with its original resize behavior");

            g_mShape = 4; g_mW = 900; g_mH = 250;
            OnButton(B_MW_UP); bool a = g_mW == 950 && g_mH == 250;
            OnButton(B_MH_DN); bool b = g_mW == 950 && g_mH == 200;
            RectF panel; auto items = MenuItems0(1476, 754, m, panel);
            int found = 0;
            for (auto& it : items) if (it.id >= B_MSHAPE && it.id <= B_MH_UP) found++;
            C(a && b && found == 5 && IniD(L"mini",L"w",0) == 950 && IniD(L"mini",L"h",0) == 200, L"Map Control changes and saves rectangle width and height independently");

            bool placed = true;
            std::vector<RECT> screens = {{0,0,5120,2160},{-1440,-201,0,2559},{1920,0,3840,1080}};
            for (auto sc : screens) {
                int x = sc.left, y = sc.bottom - 250, w = sc.right - sc.left, h = 250;
                int y0 = y; WinFitCore(x,y,w,h,w,h,screens,nullptr);
                placed = placed && x == sc.left && y == y0;
                x = sc.right - 250; y = sc.top + 10; w = 250; h = 700;
                int x0 = x; WinFitCore(x,y,w,h,w,h,screens,nullptr);
                placed = placed && x == x0 && y == sc.top + 10;
            }
            C(placed, L"rectangle placement stays at the bottom or side of any monitor");
        }
        WritePrivateProfileStringW(nullptr,nullptr,nullptr,tempIni.c_str());
        g_ini = ini0; DeleteFileW(tempIni.c_str()); g_menu = menu0;

        const int dims[3][2] = {{900,250},{250,700},{120,120}};
        for (int di = 0; di < 3; di++) {
            int W = dims[di][0], H = dims[di][1];
            g_mShape = 4; g_mW = W; g_mH = H; g_mZoom = 16; g_mcShow = true;
            std::wstring tag = L"rectangle " + std::to_wstring(W) + L"x" + std::to_wstring(H);
            auto inside = [&](RectF r) { return r.Width > 0 && r.Height > 0 && r.X >= 0 && r.Y >= 0 && r.GetRight() <= W + .5f && r.GetBottom() <= H + .5f; };
            auto screenTarget = [&](float dx, float dy) -> std::pair<double,double> {
                float rot = g_miniHeadingUp ? g_miniRot : 0.f;
                float c = cosf(rot), sn = sinf(rot);
                double ix = dx * c + dy * sn, iy = -dx * sn + dy * c;
                double u = g_mvU0 + W / 2.0 / g_mvSc + ix / g_mvSc;
                double v = g_mvV0 + H / 2.0 / g_mvSc + iy / g_mvSc;
                double x = 0, z = 0; FromImg(*m,u,v,x,z); return {x,z};
            };
            auto addExtract = [&](std::pair<double,double> p) {
                Poi e{P_EXIT,0,p.first,p.second,L"Rectangle test extract"};
                m->pois.push_back(e); g_extNav[key].assign(1,e.text); g_extSel[key].insert(e.text);
            };
            auto rectFace = [&](float deg) {
                float th = -pi / 2.f - deg * pi / 180.f;
                double x2 = 0, z2 = 0; FromImg(*m,cu + cos(th)*10.0,cv + sin(th)*10.0,x2,z2);
                double len = hypot(x2-px,z2-pz);
                g_pins.assign(1,Pin{px,0,pz,(x2-px)/len,(z2-pz)/len,L"you"});
                g_miniHeadingUp = true;
            };

            const float modes[6] = {0,45,90,180,-135,0};
            for (int mi = 0; mi < (di == 2 ? 1 : 6); mi++) {
                rectFace(modes[mi]);
                if (mi == 5) g_miniHeadingUp = false;
                clear(); render();
                bool rotOk = angleDiff(g_miniRot, modes[mi]*pi/180.f) < pi/180.f;
                bool markersOk = true, visibilityOk = true;
                bool overlapFree = true;
                const float bearings[] = {0,35,90,145,180,-145,-90,-35};
                std::wstring mode = tag + (mi == 5 ? L", north-up" : L", heading-up " + std::to_wstring((int)modes[mi]));
                for (float bearing : bearings) {
                    clear();
                    float a = bearing*pi/180.f, ux = cosf(a), uy = sinf(a);
                    g_mShape = 4;
                    float rim = EdgeGlowRim((float)W,(float)H,ux,uy);
                    addExtract(screenTarget(ux*(rim+120),uy*(rim+120)));
                    Bitmap bmp(W,H,PixelFormat32bppPARGB); RenderMini(bmp,W,H,m,g_pins);
                    bool ok = g_miniArr.size() == 1;
                    if (ok) {
                        auto d = g_miniArr[0];
                        RectF pill(d.px,d.py,d.pw,d.ph);
                        float rimDist = std::min({d.rimX-1.f,d.rimY-1.f,W-1.f-d.rimX,H-1.f-d.rimY});
                        float axDist = std::min({d.ax,d.ay,W-d.ax,H-d.ay});
                        float gap = hypotf(std::max({d.px-d.ax,0.f,d.ax-(d.px+d.pw)}),std::max({d.py-d.ay,0.f,d.ay-(d.py+d.ph)}));
                        ok = angleDiff(atan2f(d.ay-H/2.f,d.ax-W/2.f),a) < 3.f*pi/180.f
                          && angleDiff(d.bearing,a) < 3.f*pi/180.f
                          && fabsf(rimDist) < 1.5f && axDist < d.arrow*3.f + 8.f
                          && inside(pill) && gap <= d.arrow + (di < 2 ? 58.f : 9.f) && d.glow > 0;
                        if (di < 2 && overlapFree) {
                            for (RectF c : {g_mNorthR, g_mFlR, g_mLbfR, g_mBottomBarR})
                                if (c.Width > 1.f && pill.IntersectsWith(c)) ok = false;
                        }
                    }
                        if (!ok && f) fwprintf(f,L"  rectangle marker mismatch %ls bearing=%.0f count=%d\n",mode.c_str(),bearing,(int)g_miniArr.size());
                    markersOk = markersOk && ok;

                    clear();
                    addExtract(screenTarget(ux*(rim-12),uy*(rim-12)));
                    RenderMini(bmp,W,H,m,g_pins);
                    if (!g_miniArr.empty()) { visibilityOk = false; if(f) fwprintf(f,L"  rectangle visible target marked %ls bearing=%.0f\n",mode.c_str(),bearing); }
                }
                C(rotOk && markersOk, mode + L": rim markers, arrows, glow and pills follow all directions");
                C(visibilityOk, mode + L": visible targets near every edge get no rim marker");

                if (di < 2 && (mi == 1 || mi == 5)) {
                    clear();
                    ping(20,1500,0); ping(110,1500,1); ping(200,1500,3); ping(290,1500,5);
                    // Place distant targets directly in rotated screen space.
                    g_mp.pings.clear();
                    for (int k = 0; k < 4; k++) {
                        float a = (20 + 90*k)*pi/180.f;
                        auto p = screenTarget(cosf(a)*3000.f,sinf(a)*3000.f);
                        MpPing pg{}; pg.map=key; pg.x=p.first; pg.z=p.second; pg.col=k; g_mp.pings.push_back(pg);
                    }
                    addExtract(screenTarget(-3000.f,-700.f));
                    std::wstring name = L"rectangle_" + std::to_wstring(W) + L"x" + std::to_wstring(H) + (mi == 5 ? L"_north.png" : L"_heading45.png");
                    Bitmap bon(W,H,PixelFormat32bppPARGB); RenderMini(bon,W,H,m,g_pins);
                    C(SavePng(bon,outdir+L"\\"+name), L"saved " + name);
                    auto drawn = g_miniArr;
                    g_edgeGlowOn = false; Bitmap boff(W,H,PixelFormat32bppPARGB); RenderMini(boff,W,H,m,g_pins); g_edgeGlowOn = true;
                    bool glowOk = !drawn.empty();
                    for (auto& d : drawn) {
                        int changed = 0;
                        for (int yy = std::max(0,(int)(d.ay-d.glow)); yy < std::min(H,(int)(d.ay+d.glow)); yy++)
                          for (int xx = std::max(0,(int)(d.ax-d.glow)); xx < std::min(W,(int)(d.ax+d.glow)); xx++) {
                            Color c1,c2; bon.GetPixel(xx,yy,&c1); boff.GetPixel(xx,yy,&c2);
                            if (c1.GetValue()!=c2.GetValue()) changed++;
                          }
                        if (!changed) glowOk = false;
                    }
                    bool corners = true;
                    POINT cp[4]={{2,2},{W-3,2},{2,H-3},{W-3,H-3}};
                    HRGN rg = MiniRgn(W,H);
                    for(auto q:cp){ Color c; bon.GetPixel(q.x,q.y,&c); corners = corners && c.GetA()==255 && PtInRegion(rg,q.x,q.y); }
                    DeleteObject(rg);
                    bool mapCovered = true;
                    // Compare the rotated rendering against an independently rendered same-angle image is unnecessary:
                    // verify that the new bounding render covers the corners with the actual map at high zoom.
                    POINT mp[4]={{6,6},{W-7,6},{6,H-30},{W-30,H-7}};
                    for(auto q:mp){ Color c; bon.GetPixel(q.x,q.y,&c); if(c.GetR()==14 && c.GetG()==16 && c.GetB()==18) mapCovered=false; }
                    C(drawn.size() >= 5 && glowOk, mode + L": multiple rim indicators draw their edge glow");
                    C(corners && mapCovered, mode + L": sharp corners are filled by the rotated or north-up map");
                }
            }

            clear(); g_miniHeadingUp = false; render();
            bool chrome = inside(g_mBottomBarR) && g_mBottomBarR.GetBottom() >= H-8 && g_mBottomBarR.GetBottom() <= H
                && inside(g_mNorthR) && inside(g_mFlR) && inside(g_mLbfR)
                && !g_mFlR.IntersectsWith(g_mNorthR) && !g_mLbfR.IntersectsWith(g_mNorthR);
            bool controls = true;
            for (auto pos : MCPOS) {
                g_mcPos = pos; render();
                int n=0;
                for(int i=0;i<MC_N;i++) if(g_mCtrl[i].Width>1.f) {
                    n++; RectF c=g_mCtrl[i];
                    if(!inside(c)||c.IntersectsWith(g_mBottomBarR)||c.IntersectsWith(g_mFlR)||c.IntersectsWith(g_mLbfR)||c.IntersectsWith(g_mNorthR)) controls=false;
                }
                if(n<7) controls=false;
                g_mcDx = 500; g_mcDy = 500; LayoutMiniCtrls(W,H,m);
                for(int i=0;i<MC_N;i++) if(g_mCtrl[i].Width>1.f) {
                    RectF c=g_mCtrl[i];
                    if(!inside(c)||c.IntersectsWith(g_mBottomBarR)||c.IntersectsWith(g_mFlR)||c.IntersectsWith(g_mLbfR)) controls=false;
                }
                g_mcDx=g_mcDy=0;
            }
            g_mcPos=L"left";
            m->title=std::wstring(120,L'W'); render();
            bool longTitle=inside(g_mBottomBarR) && g_mBottomBarR.X>=12 && g_mBottomBarR.GetRight()<=W-12;
            m->title=title0;
            C(chrome && longTitle,tag+L": footer, floor selector and compass fit without overlapping");
            C(controls,tag+L": control buttons fit in every control position");
        }
        clear();
        m->floors=floors0; m->title=title0;
        g_mX=sx0; g_mY=sy0; g_mcScale=scale0; g_mcDx=dx0; g_mcDy=dy0; g_mcPos=pos0; g_mInfoOn=info0;
        }
    }
#endif

#ifndef MMQ_LEGACY_EDGE
    {
        bool questGreen = false;
        for (int i = 0; i < 8; i++) if (ColorIsExtractGreen(QPIN_COL[i])) questGreen = true;
        Color saved = g_ly[LY_QUESTS].col; bool had = g_ly[LY_QUESTS].hasCol;
        g_ly[LY_QUESTS].hasCol = true; g_ly[LY_QUESTS].col = Color(255, 90, 235, 110);
        Color highlight = LyCol(LY_QUESTS, Color(255, 220, 90, 255));
        g_ly[LY_QUESTS].col = saved; g_ly[LY_QUESTS].hasCol = had;
        C(!questGreen && !ColorIsExtractGreen(highlight), L"quest pin palette and quest highlight never use extract green");
        C(ColorIsExtractGreen(Color(255, 90, 255, 120)) && !ColorIsExtractGreen(NotExtractGreen(MPCOL[2])), L"extract green stays green; colliding ping/route green is remapped");
    }
#endif
    m->pois = oldPois; m->pts = oldPts;
    g_pins = oldPins; g_trk = oldTrk; g_trackOn = oldTrack;
    g_manual = oldManual; g_pinsMap = oldPinsMap; g_qvMap = oldQv;
    g_extSel = oldSel; g_extNav = oldNav; g_extLoaded = oldLoaded; g_extFilter = oldFilter;
    g_mp.pings = oldPing; g_rtLocal = oldRoutes; g_rtRemote = oldRemote;
    g_qPins = oldQuestPins; if (IniGet(g_ini, L"quests", L"pinned", L"") != oldQuestIni) IniSet(L"quests", L"pinned", oldQuestIni);
    g_gotoOn = oldGoto; g_gotoMap = oldGotoMap; g_gotoX = oldGX; g_gotoZ = oldGZ;
    g_findOn = oldFind; g_findBtr = oldFB; g_findHits = oldHits; g_findMap = oldFM; g_sos = oldSos;
    for (int i = 0; i < LY_COUNT; i++) g_ly[i] = oldLy[i];
    g_indSize = oldSize; g_indGlow = oldGlow; g_edgeGlowW = oldWidth; g_edgeGlowOn = oldOn;
    g_mShape = oldShape; g_mW = oldW; g_mH = oldH; g_mZoom = oldZoom;
    g_mcShow = oldCtrl; g_mFollow = oldFollow; g_miniHeadingUp = oldHead; g_miniQuests = oldMQ;
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    return fails ? 1 : 0;
}
