// ================================================================ v0.9.3: new tarkov.dev extracts and transits (Season 2 map update, 2026-12-26)
// tarkov.dev's map data (json.tarkov.dev/regular/maps) added extracts on Customs, Woods, Lighthouse, Shoreline, Interchange, Streets of Tarkov and
// Ground Zero, and two Woods transits to End of the Line. The map-data pack (maps\<map>.poi.txt) carries them from this version on, but an older
// pack or a user's own POI file (data\poi\<map>.json, which replaces poi.txt) would not. So the new points are also built into the exe and merged
// in after poi.txt / the own POI file is loaded. A point is only added when it is not already there:
//   - an exit / transit of the same kind with the same name (faction tag such as (PMC) / (Scav) ignored) within 15 m, or
//   - for "Roadside Pipeline" on Interchange: any exit within 3 m (a hand-placed marker for it counts as already there).
// Positions are tarkov.dev game coordinates (x, z), the same as the x z columns of maps\<map>.poi.txt.
struct SeasonPt { const wchar_t* map; int kind; double x, z; const wchar_t* text; bool nearAny; };
static const SeasonPt SEASON_PTS[] = {
    {L"customs",           P_EXIT,    181.08,  213.25, L"UN Dorms V-Ex (PMC)",         false},
    {L"woods",             P_EXIT,    -60.67, -764.79, L"Village Ford (PMC)",          false},
    {L"woods",             P_EXIT,   -557.32,  -67.05, L"Abandoned UN Post",           false},
    {L"woods",             P_EXIT,   -485.33, -504.06, L"UN Bridge V-Ex (PMC)",        false},
    {L"woods",             P_TRANSIT, -268.23, -411.44, L"Transit to End of the Line", false},
    {L"woods",             P_TRANSIT, -156.91, -271.65, L"Transit to End of the Line", false},
    {L"lighthouse",        P_EXIT,   -364.40, -121.40, L"Passage to Shoreline",        false},
    {L"shoreline",         P_EXIT,   -543.13, -378.59, L"UN Road to North V-Ex (PMC)", false},
    {L"interchange",       P_EXIT,   -292.90, -291.00, L"Power plant transformer (Scav)", false},
    {L"interchange",       P_EXIT,    457.20,  386.10, L"Exit to Railway (PMC)",       false},
    {L"interchange",       P_EXIT,    -52.83, -417.03, L"Roadside Pipeline",           true},
    {L"interchange",       P_EXIT,   -302.89, -367.73, L"UN Power Station V-Ex (PMC)", false},
    {L"streets-of-tarkov", P_EXIT,   -267.04,  219.48, L"Sewer River",                 false},   // same spot and name as the existing Sewer River (PMC): normally already there
    {L"streets-of-tarkov", P_EXIT,     -2.19,  461.23, L"UN Primorsky V-Ex (PMC)",     false},
    {L"ground-zero",       P_EXIT,    -19.51,  114.94, L"UN Police Cordon V-Ex (PMC)", false},
    {L"ground-zero",       P_EXIT,     60.04,  109.00, L"Meat Truck Hatch",            false},
};
static std::wstring SeasonNormName(std::wstring s) {
    s = Lower(s);
    for (const wchar_t* tag : {L" (pmc)", L" (scav)", L" (co-op)", L" (coop)", L" (shared)"}) { size_t n = wcslen(tag); if (s.size() > n && s.compare(s.size() - n, n, tag) == 0) { s.resize(s.size() - n); break; } }
    while (!s.empty() && s.back() == L' ') s.pop_back();
    return s;
}
static bool SeasonPtPresent(const MapDef& m, const SeasonPt& s) {
    std::wstring want = SeasonNormName(s.text);
    for (auto& p : m.pois) {
        if (p.kind != s.kind) continue;
        double d = std::hypot(p.x - s.x, p.z - s.z);
        if (d <= 15.0 && SeasonNormName(p.text) == want) return true;
        if (s.nearAny && d <= 3.0) return true;
    }
    return false;
}
static void ApplySeasonExtracts(MapDef& m) {   // v0.9.3
    int added = 0;
    for (auto& s : SEASON_PTS) {
        if (m.key != s.map || SeasonPtPresent(m, s)) continue;
        Poi p; p.kind = s.kind; p.tier = 0; p.x = s.x; p.z = s.z; p.text = s.text; m.pois.push_back(p); added++;
    }
    if (added) Log(L"map %ls: %d new tarkov.dev extract/transit point(s) added (0.9.3 built-in)", m.key.c_str(), added);
}
// ---- 0.9.3 --extracts-selftest <outdir>: the new tarkov.dev extracts / transits are on each map exactly once, inside the map bounds
static int ExtractsSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); FILE* f = _wfopen((outdir + L"\\extracts_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); Log(L"extracts selftest %ls %ls", ok ? L"PASS" : L"FAIL", w.c_str()); };
    struct Exp { const wchar_t* key; int exits; int transits; };   // exits / transits in the stock poi.txt (0.9.3 map-data pack)
    static const Exp EXP[] = {{L"customs", 29, 4}, {L"woods", 23, 6}, {L"lighthouse", 13, 4}, {L"shoreline", 20, 4}, {L"interchange", 12, 2}, {L"streets-of-tarkov", 20, 3}, {L"ground-zero", 11, 1}, {L"factory", 10, 3}};
    for (auto& s : SEASON_PTS) {
        MapDef* m = FindMap(s.map); if (!m) { C(false, std::wstring(L"map missing: ") + s.map); continue; }
        int n = 0; for (auto& p : m->pois) if (p.kind == s.kind && SeasonNormName(p.text) == SeasonNormName(s.text) && std::hypot(p.x - s.x, p.z - s.z) <= 15.0) n++;
        bool nearMk = false; if (s.nearAny) for (auto& p : m->pois) if (p.kind == s.kind && std::hypot(p.x - s.x, p.z - s.z) <= 3.0) nearMk = true;
        wchar_t b[300]; swprintf(b, 300, L"%ls: %ls at %.1f, %.1f present %d time(s)%ls (own poi: %ls)", s.map, s.text, s.x, s.z, n, (s.nearAny && !n && nearMk) ? L", a marker within 3 m stands for it" : L"", m->ownPoi ? L"yes" : L"no");
        C(n == 1 || (s.nearAny && n == 0 && nearMk), b);
        double x0 = std::min(m->bx0, m->bx1), x1 = std::max(m->bx0, m->bx1), z0 = std::min(m->bz0, m->bz1), z1 = std::max(m->bz0, m->bz1);
        swprintf(b, 300, L"%ls: %ls inside map bounds", s.map, s.text);
        C(s.x >= x0 - 30 && s.x <= x1 + 30 && s.z >= z0 - 30 && s.z <= z1 + 30, b);
    }
    for (auto& e : EXP) {
        MapDef* m = FindMap(e.key); if (!m) continue;
        int ex = 0, tr = 0; for (auto& p : m->pois) { if (p.kind == P_EXIT) ex++; else if (p.kind == P_TRANSIT) tr++; }
        wchar_t b[200]; swprintf(b, 200, L"%ls: %d exits, %d transits (stock poi.txt expects %d / %d; own poi: %ls)", e.key, ex, tr, e.exits, e.transits, m->ownPoi ? L"yes" : L"no");
        C(m->ownPoi ? ex >= e.exits - 1 && tr >= e.transits : ex == e.exits && tr == e.transits, b);
    }
    // merging twice never duplicates
    { MapDef* w = FindMap(L"woods"); if (w) { size_t n0 = w->pois.size(); ApplySeasonExtracts(*w); C(w->pois.size() == n0, L"woods: applying the built-in points again adds nothing"); } }
    { MapDef* c = FindMap(L"customs"); if (c) {
        int oldF = g_extFilter; bool oldL = g_extLoaded; g_extLoaded = true;
        auto count = [&](int f) { g_extFilter = f; int n = 0; for (auto& p : c->pois) if ((p.kind == P_EXIT || p.kind == P_TRANSIT) && ExtPassFilter(p)) n++; return n; };
        int all = count(EXF_ALL), pmc = count(EXF_PMC), scav = count(EXF_SCAV), tr = count(EXF_TRANSIT);
        C(all > pmc && pmc > 0 && scav > 0 && tr > 0 && pmc + scav >= all - tr, L"customs extract filter: All / PMC / Scav / Transit each keep a non-empty subset");
        Poi pmcE{}, scavE{}, trE{}, shareE{}; pmcE.kind = scavE.kind = shareE.kind = P_EXIT; trE.kind = P_TRANSIT;
        pmcE.text = L"ZB-1011 (PMC)"; scavE.text = L"Old Road Gate (Scav)"; shareE.text = L"Smuggler's Boat (Shared)"; trE.text = L"Transit to Woods";
        g_extFilter = EXF_PMC; C(ExtPassFilter(pmcE) && !ExtPassFilter(scavE) && ExtPassFilter(shareE) && !ExtPassFilter(trE), L"PMC only keeps (PMC) and (Shared), hides (Scav) and transits");
        g_extFilter = EXF_SCAV; C(!ExtPassFilter(pmcE) && ExtPassFilter(scavE) && ExtPassFilter(shareE) && !ExtPassFilter(trE), L"Scav only keeps (Scav) and (Shared), hides (PMC) and transits");
        g_extFilter = EXF_TRANSIT; C(!ExtPassFilter(pmcE) && ExtPassFilter(trE), L"Transit only keeps transits");
        g_extSel[c->key].clear(); g_extSel[c->key].insert(L"ZB-1011 (PMC)"); g_extSel[c->key].insert(L"Crossroads");
        C(ExtIsSel(c, L"ZB-1011 (PMC)") && ExtIsSel(c, L"Crossroads") && g_extSel[c->key].size() == 2, L"extract multi-select keeps two checked names on Customs");
        ExtClear(c); C(!ExtIsSel(c, L"Crossroads") && g_extSel[c->key].empty(), L"Clear selected unchecks every extract on the map");
        std::vector<const Poi*> exits; for (auto& p : c->pois) if (p.kind == P_EXIT) exits.push_back(&p);
        C(exits.size() >= 4, L"Customs has at least four extracts for the nav pin cap");
        if (exits.size() >= 4) {
            ExtNavClear(c);
            ExtNavToggle(c, *exits[0]); ExtNavToggle(c, *exits[1]); ExtNavToggle(c, *exits[2]);
            C(ExtNavCount(c) == 3 && ExtNavHas(c, exits[0]->text) && ExtNavHas(c, exits[2]->text), L"extract nav pins three extracts");
            ExtNavToggle(c, *exits[3]);
            C(ExtNavCount(c) == 3 && !ExtNavHas(c, exits[0]->text) && ExtNavHas(c, exits[3]->text), L"a fourth extract nav pin replaces the oldest");
            ExtNavToggle(c, *exits[3]);
            C(!ExtNavHas(c, exits[3]->text) && ExtNavCount(c) == 2, L"clicking a pinned extract unpins it");
            int oldSos = g_sos; g_sos = 0;
            C(g_sos >= 0 && ExtNavCount(c) == 2, L"extract nav pins stay set while an SOS/Find gold-arrow track is active");
            g_sos = oldSos;
            ExtNavClear(c); C(ExtNavCount(c) == 0, L"Clear nav unpins every extract on the map");
        }
        g_extFilter = oldF; g_extLoaded = oldL; g_extSel.erase(c->key); g_extNav.erase(c->key);
      } }
    { MapDef* w = FindMap(L"woods"); const Poi* zb = nullptr, *flare = nullptr, *vex = nullptr, *plain = nullptr;
      if (w) for (auto& p : w->pois) if (p.kind == P_EXIT) { if (p.text.find(L"ZB-014") != std::wstring::npos) zb = &p; if (p.text.find(L"Flare") != std::wstring::npos) flare = &p; if (p.text == L"Bridge V-Ex (PMC)") vex = &p; if (p.text.find(L"Outskirts") != std::wstring::npos) plain = &p; }
      C(zb && ExtReqOf(w, *zb) == L"No item needed", L"ZB-014 hover requirement stays No item needed when the extract data has no item");
      C(flare && ExtReqOf(w, *flare) == L"Green flare/smoke", L"Flare extract requirement is Green flare/smoke");
      C(vex && ExtReqOf(w, *vex) == L"Cash (V-Ex)", L"V-Ex extract requirement is Cash (V-Ex)");
      C(plain && ExtReqOf(w, *plain) == L"No item needed", L"plain extract requirement is No item needed");
      if (w) { ExtLoad(); g_extSel[w->key].insert(L"Outskirts (PMC)"); ExtSaveMap(w->key); g_extSel.erase(w->key); ExtSaveMap(w->key); C(!ExtIsSel(w, L"Outskirts (PMC)"), L"clearing extract selection removes the saved Woods selection"); } }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    return fails ? 1 : 0;
}
