// ================================================================ Mini Map Quest: floor self test  (--floor-selftest <outdir>)
// Checks the floor data / detection / selector / quest floor pick / screenshot auto-floor and renders every floor. Never writes pins (g_noPinWrites);
// quest data is read from a copy in <outdir>\data; the screenshot test uses <outdir>\shots.
static int FloorSelfTest(const std::wstring& outdir) {
    CreateDirectoryW(outdir.c_str(), nullptr); FILE* rf = _wfopen((outdir + L"\\floor_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto CHECK = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (rf) { fwprintf(rf, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); fflush(rf); } };
    // 1. data
    int withFloors = 0; for (auto& m : g_maps) if (!m.floors.empty()) { withFloors++; std::wstring s = m.key + L":"; for (auto& f : m.floors) { s += L" " + f.name + L" [" + f.id + L", level " + std::to_wstring(f.level) + L", z"; for (int z : f.levels) s += L" " + std::to_wstring(z); s += L", " + std::to_wstring(f.ext.size()) + L" height ranges]"; }
        CHECK(true, L"floors " + s); }
    CHECK(withFloors >= 8, L"maps with floors: " + std::to_wstring(withFloors));
    for (const wchar_t* k : {L"woods", L"lighthouse", L"terminal", L"the-labyrinth"}) { MapDef* m = FindMap(k); CHECK(m && m->floors.empty(), std::wstring(L"no floors (tarkov.dev has none): ") + k); }
    // 2. detection from height
    struct T { const wchar_t* map; double x, y, z; const wchar_t* want; };
    T tests[] = {{L"interchange", -50, 20, -50, L""}, {L"interchange", -50, 30, -50, L"2nd"}, {L"interchange", -50, 37, -50, L"3rd"}, {L"interchange", 300, 30, 300, L""},
                 {L"reserve", -100, -10, 50, L"bunkers"}, {L"reserve", -100, 0, 50, L""}, {L"the-lab", -200, 5, -350, L"2nd"}, {L"the-lab", -200, 0, -350, L""}, {L"the-lab", -200, -3, -350, L"technical"},
                 {L"factory", 0, -3, 0, L"tunnels"}, {L"factory", 0, 1, 0, L""}, {L"factory", 0, 7, 0, L"3rd"}, {L"ground-zero", 100, 20, 0, L"garage"},
                 {L"customs", 200, 1, 150, L""}, {L"shoreline", 0, -3, 0, L""}, {L"shoreline", -180, -8, -85, L"underground"},
                 {L"shoreline", 0, 0.5, 0, L""} /* floor height but no floor plan there (open ground) -> ground */, {L"streets-of-tarkov", 0, 8, 0, L""} /* v0.5.7: underground maxY is 6 since the 0.5.3 LexOs garage bump */, {L"streets-of-tarkov", 0, -8, 0, L"underground"}};
    for (auto& t : tests) { MapDef* m = FindMap(t.map); if (!m) { CHECK(false, std::wstring(L"map missing ") + t.map); continue; } int fi = FloorAt(*m, t.x, t.y, t.z); std::wstring got = fi < 0 ? L"" : m->floors[fi].id;
        wchar_t b[200]; swprintf(b, 200, L"FloorAt %ls x=%.0f y=%.1f z=%.0f -> %ls (want %ls)", t.map, t.x, t.y, t.z, got.empty() ? L"ground" : got.c_str(), *t.want ? t.want : L"ground"); CHECK(got == t.want, b); }
    // 2b. Dec 17 2026 raid data: corrected floor bands (overrides in build_floors.py). Real screenshot positions -> expected floor
    { struct R { const wchar_t* map; double x, y, z; const wchar_t* want; const wchar_t* note; };
      R raid[] = {
        {L"customs", 605.49, 2.80, -120.32, L"", L"pump station ground floor"}, {L"customs", 603.78, 2.92, -125.52, L"", L"pump station ground floor"},
        {L"customs", 617.11, 3.32, -132.28, L"", L"pump station stairs, lower part"}, {L"customs", 603.57, 6.11, -125.94, L"2nd", L"pump station upper level"},
        {L"customs", 574.15, 2.88, -111.98, L"", L"Warehouse 7 ground floor"}, {L"customs", 563.50, 3.73, -128.76, L"", L"Warehouse 7 ground floor"},
        {L"customs", 566.17, 5.47, -125.62, L"2nd", L"Warehouse 7 upper level"}, {L"customs", 571.65, 10.66, -124.04, L"2nd", L"Warehouse 7 top"},
        {L"streets-of-tarkov", -143.80, 2.19, -19.95, L"", L"Kilmov mall 1st floor"}, {L"streets-of-tarkov", -146.30, 2.46, -47.95, L"", L"Kilmov mall 1st floor"},
        {L"streets-of-tarkov", -149.11, 6.48, -45.32, L"2nd", L"Kilmov mall 2nd floor (boss floor)"}, {L"streets-of-tarkov", -159.43, 6.59, -12.07, L"2nd", L"Kilmov mall 2nd floor"},
        {L"streets-of-tarkov", -156.76, 10.98, -10.38, L"3rd", L"Kilmov mall 3rd floor"}, {L"streets-of-tarkov", -132.35, 11.07, -29.99, L"3rd", L"Kilmov mall 3rd floor"},
        {L"streets-of-tarkov", -117.08, 6.59, 61.04, L"2nd", L"Pinewood Hotel 2nd floor"}, {L"streets-of-tarkov", -42.30, 6.59, 43.31, L"2nd", L"Pinewood Hotel 2nd floor"},
        {L"streets-of-tarkov", 44.95, 5.70, 69.30, L"2nd", L"Primorsky 46-48 2nd floor"}, {L"streets-of-tarkov", 44.72, 8.55, 104.38, L"3rd", L"Primorsky 46-48 3rd floor"},
        {L"streets-of-tarkov", 46.78, 11.65, 68.05, L"4th", L"Primorsky 46-48 4th floor"}, {L"streets-of-tarkov", 48.59, 13.22, 138.04, L"4th", L"skybridge = 4th floor"},
        {L"streets-of-tarkov", 46.48, 2.71, 127.79, L"", L"Primorsky 46-48 ground floor"}, {L"streets-of-tarkov", -86.88, 9.10, 133.56, L"", L"courtyard building y~9 (unchanged, needs shots)"} };
      for (auto& t : raid) { MapDef* m = FindMap(t.map); if (!m) { CHECK(false, std::wstring(L"map missing ") + t.map); continue; } int fi = FloorAt(*m, t.x, t.y, t.z); std::wstring got = fi < 0 ? L"" : m->floors[fi].id;
        wchar_t b[260]; swprintf(b, 260, L"Dec 17 raid %ls x=%.2f y=%.2f z=%.2f -> %ls (want %ls): %ls", t.map, t.x, t.y, t.z, got.empty() ? L"ground" : got.c_str(), *t.want ? t.want : L"ground", t.note); CHECK(got == t.want, b); } }

    // 2c. Dec 21 2026: Zmeisky 5 (Streets) building-specific floors: ground <4.5, 2nd 4.5-7.5, 3rd 7.5-10.5, 4th 10.5-13.5, 5th 13.5+
    { struct R { double x, y, z; const wchar_t* want; const wchar_t* note; };
      R zm[] = {
        {120.07, 3.04, 147.05, L"", L"Zmeisky 5 ground"}, {124.74, 6.04, 144.10, L"2nd", L"Zmeisky 5 2nd"},
        {123.56, 8.98, 145.42, L"3rd", L"Zmeisky 5 3rd"}, {126.90, 12.01, 143.32, L"4th", L"Zmeisky 5 4th"},
        {125.14, 15.02, 143.64, L"5th", L"Zmeisky 5 5th"},
        {122.17, 10.75, 149.37, L"4th", L"Zmeisky 5 4th loot (tile without 4th plan drawing)"},
        {101.20, 15.00, 129.20, L"3rd", L"Zmeisky 3 neighbour unchanged (map-wide 3rd band)"} };
      MapDef* m = FindMap(L"streets-of-tarkov");
      for (auto& t : zm) { int fi = m ? FloorAt(*m, t.x, t.y, t.z) : -1; std::wstring got = (m && fi >= 0) ? m->floors[fi].id : L"";
        wchar_t b[260]; swprintf(b, 260, L"Dec 21 Zmeisky x=%.2f y=%.2f z=%.2f -> %ls (want %ls): %ls", t.x, t.y, t.z, got.empty() ? L"ground" : got.c_str(), *t.want ? t.want : L"ground", t.note); CHECK(m && got == t.want, b); } }
    // every floor is reachable: a point on its plan (centre of a covered tile inside one of its boxes) at a height in its range -> that floor; same spot at ground height -> ground
    for (auto& mm : g_maps) for (int i = 0; i < (int)mm.floors.size(); i++) { auto& F = mm.floors[i]; bool found = false; wchar_t b[260] = L"";
        double r = mm.rot * 3.14159265358979323846 / 180.0, s2 = pow(2.0, F.covZ);
        for (long long key : F.cov) { if (found) break; long long tx = key >> 32, ty = (long long)(int)(key & 0xffffffffLL);
            double rx = ((tx + 0.5) * 256.0 / s2 - mm.t[1]) / mm.t[0], rz = -(((ty + 0.5) * 256.0 / s2) - mm.t[3]) / mm.t[2];
            double x = rx * cos(r) + rz * sin(r), z = -rx * sin(r) + rz * cos(r);
            for (auto& e : F.ext) { double y = e.h0 < -9000 ? e.h1 - 1 : e.h1 > 9000 ? e.h0 + 1 : (e.h0 + e.h1) / 2; if (FloorAt(mm, x, y, z) != i) continue;
                double gy = -1000; for (double c : {0.0, -2.0, 1.0, -5.0, 20.0, -0.5}) { bool inAny = false; for (auto& e2 : F.ext) if (c >= e2.h0 && c < e2.h1) inAny = true; if (!inAny) { gy = c; break; } }
                int g0 = FloorAt(mm, x, gy, z); found = true; swprintf(b, 260, L"%ls %ls reachable: x=%.1f y=%.1f z=%.1f -> %ls;  same spot y=%.1f -> %ls", mm.key.c_str(), F.name.c_str(), x, y, z, FloorName(&mm, i).c_str(), gy, FloorName(&mm, g0).c_str()); break; } }
        CHECK(found, found ? b : (mm.key + L" " + F.name + L": no point on its plan maps back to it").c_str()); }
    // 3. selector order / stepping
    { MapDef* m = FindMap(L"reserve"); g_floorSel.clear(); CHECK(m && CurFloor(m) == -1, L"default floor = ground");
      if (m) { auto st = FloorStack(m); std::wstring o; for (int fi : st) o += FloorName(m, fi) + L" | "; CHECK(st.size() == m->floors.size() + 1 && st.front() >= 0 && m->floors[st.front()].id == L"bunkers", L"reserve stack bottom..top: " + o);
        FloorStep(m, 1); CHECK(CurFloor(m) >= 0 && m->floors[CurFloor(m)].id == L"2nd", L"Num9 from ground -> " + FloorName(m, CurFloor(m)));
        for (int i = 0; i < 10; i++) FloorStep(m, 1); CHECK(CurFloor(m) >= 0 && m->floors[CurFloor(m)].id == L"5th", L"up clamps at the top: " + FloorName(m, CurFloor(m)));
        for (int i = 0; i < 10; i++) FloorStep(m, -1); CHECK(CurFloor(m) >= 0 && m->floors[CurFloor(m)].id == L"bunkers", L"down clamps at the bottom: " + FloorName(m, CurFloor(m)));
        FloorStep(m, 1); CHECK(CurFloor(m) == -1, L"bunkers + up = ground"); } }
    { std::set<UINT> seen; bool dup = false; for (int i = 0; i < NHK; i++) { if (i == 12) continue; if (!seen.insert(HKDEF[i]).second) dup = true; }   // 12 = Ctrl+Num/ (same vk as Num/, other modifier)
      CHECK(!dup && HKDEF[10] == VK_NUMPAD9 && HKDEF[11] == VK_NUMPAD3, L"hotkeys: floor_up = Num9 (0x69), floor_down = Num3 (0x63), no clash with the other numpad keys; Num7 / Num1 unused"); }
    { bool alt = false, shift = false, pagePlain = false, dupL = false;
      for (int i = 0; i < NHK; i++) { if (LKDEFMOD[i] & MOD_ALT) alt = true; if (LKDEFMOD[i] & MOD_SHIFT) shift = true; if ((LKDEF[i] == VK_PRIOR || LKDEF[i] == VK_NEXT) && LKDEFMOD[i] == 0) pagePlain = true;
        for (int j = i + 1; j < NHK; j++) if (LKDEF[i] == LKDEF[j] && LKDEFMOD[i] == LKDEFMOD[j]) dupL = true; }
      CHECK(!alt && !shift && !pagePlain && !dupL, L"laptop keys: no Alt, no Shift, no plain Page Up/Down, no two actions on one combo");
      CHECK(LKDEF[2] == VK_UP && LKDEFMOD[2] == 0 && LKDEF[3] == VK_DOWN && LKDEF[4] == VK_LEFT && LKDEF[5] == VK_RIGHT && LKDEF[0] == VK_UP && LKDEFMOD[0] == MOD_CONTROL && LKDEF[1] == VK_DOWN && LKDEFMOD[1] == MOD_CONTROL, L"laptop: arrows pan, Ctrl+Up / Ctrl+Down zoom");
      CHECK(LKDEF[10] == VK_HOME && LKDEFMOD[10] == 0 && LKDEF[11] == VK_END && LKDEFMOD[11] == 0 && LKDEF[6] == VK_RIGHT && LKDEFMOD[6] == MOD_CONTROL && LKDEF[7] == VK_LEFT && LKDEFMOD[7] == MOD_CONTROL, L"laptop: Home / End floors, Ctrl+Right info, Ctrl+Left recenter");
      CHECK(LKDEF[9] == VK_HOME && LKDEFMOD[9] == MOD_CONTROL && LKDEF[8] == VK_END && LKDEFMOD[8] == MOD_CONTROL && LKDEF[12] == VK_NEXT && LKDEFMOD[12] == MOD_CONTROL, L"laptop: Ctrl+Home mini, Ctrl+End in-game, Ctrl+Page Down cycle");
      CHECK(HkPanFrac(false) < 0.15 && HkPanFrac(true) < 0.05 && HkZoomGap() > 180 && HkFloorGap() > 220 && HkPanMin() >= 100, L"laptop timing is gentler than the numpad (smaller pan, slower zoom and floor)"); }
    // 4. renders: every floor of every map at 1x, plus close-ups; the overlay must change the picture
    g_layers = 0; g_poi = 3; g_W = 900; g_H = 0; g_collapsed = false; g_menu = 0; g_card.on = false; g_qvMap.clear();
    for (auto& mm : g_maps) { MapDef* m = &mm; if (m->floors.empty() || !m->img) continue; g_manual = m->key; g_pins.clear(); g_pinsMap = m->key; g_trk.clear(); g_zoom = 1; g_cu = g_cv = -1;
        int H = FrameHeight(m); g_curW = 900; g_curH = H; std::vector<BYTE> ground;
        auto grab = [&](Bitmap& b) { std::vector<BYTE> v; BitmapData d; Rect r(0, HEAD, 900, H - HEAD - g_foot); if (b.LockBits(&r, ImageLockModeRead, PixelFormat32bppARGB, &d) == Ok) { for (UINT y = 0; y < d.Height; y += 3) { BYTE* p = (BYTE*)d.Scan0 + y * d.Stride; for (UINT x = 0; x < d.Width; x += 3) v.push_back(p[x * 4 + 1]); } b.UnlockBits(&d); } return v; };
        { g_floorSel.clear(); Bitmap b(900, H, PixelFormat32bppPARGB); Render(b, 900, H, m, {}); ground = grab(b); SavePng(b, outdir + L"\\floor_" + m->key + L"_ground.png"); }
        for (int fi = 0; fi < (int)m->floors.size(); fi++) { g_floorSel[m->key] = fi; Bitmap b(900, H, PixelFormat32bppPARGB); g_lastFloorL = 0; Render(b, 900, H, m, {}); auto v = grab(b); size_t diff = 0, bright = 0;
            for (size_t i = 0; i < v.size() && i < ground.size(); i++) { if (abs((int)v[i] - (int)ground[i]) > 12) diff++; if (v[i] > ground[i] + 12) bright++; }
            std::wstring fn = L"floor_" + m->key + L"_" + m->floors[fi].id + L".png"; SavePng(b, outdir + L"\\" + fn);
            CHECK(diff > v.size() / 5 && bright > 50, m->key + L" / " + m->floors[fi].name + L": ground dimmed + floor plan drawn (" + std::to_wstring(diff * 100 / std::max<size_t>(1, v.size())) + L"% px changed, " + std::to_wstring(bright) + L" brighter = floor plan; tile level " + std::to_wstring(g_lastFloorL) + L") " + fn); }
        g_floorSel.clear(); }
    // 5. pins on another floor are faded; the pin on the shown floor is not
    { MapDef* m = FindMap(L"interchange"); if (m && m->img) { g_manual = m->key; g_pinsMap = m->key; std::vector<Pin> pins = {{-60, 20, -60, 0, 1, L"t"}, {-40, 30, -40, 0, 1, L"t"}}; g_pins = pins; g_zoom = 6; double u, v; ToImg(*m, -50, -50, u, v); g_cu = u; g_cv = v;
        int H = FrameHeight(m); g_curW = 900; g_curH = H; auto px = [&](Bitmap& b, const Pin& p) { double pu, pv; ToImg(*m, p.x, p.z, pu, pv); int sx = (int)(g_vMx + (pu - g_vU0) * g_vSc), sy = (int)(g_vMy + (pv - g_vV0) * g_vSc); Color c; b.GetPixel(sx, sy, &c); return c; };
        SetFloor(m, FloorAt(*m, pins[1].x, pins[1].y, pins[1].z), L"self test");
        Bitmap b(900, H, PixelFormat32bppPARGB); Render(b, 900, H, m, pins); Color c0 = px(b, pins[0]), c1 = px(b, pins[1]); SavePng(b, outdir + L"\\floor_interchange_2nd_pins.png");
        wchar_t t[200]; swprintf(t, 200, L"interchange 2nd floor: latest pin (y=30) solid red %d,%d,%d; ground pin (y=20) faded %d,%d,%d (floor_interchange_2nd_pins.png)", c1.GetR(), c1.GetG(), c1.GetB(), c0.GetR(), c0.GetG(), c0.GetB());
        CHECK(CurFloor(m) >= 0 && m->floors[CurFloor(m)].id == L"2nd" && c1.GetR() > 200 && c1.GetG() < 90 && c0.GetR() < 200, t); g_pins.clear(); g_floorSel.clear(); } }
    // 6. screenshot auto-floor through the real ScanScreenshots path (shots folder in the test dir, pins never written)
    { MapDef* m = FindMap(L"the-lab"); std::wstring sd = outdir + L"\\shots"; CreateDirectoryW(sd.c_str(), nullptr);
      WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((sd + L"\\*.png").c_str(), &fd); if (h != INVALID_HANDLE_VALUE) { do DeleteFileW((sd + L"\\" + fd.cFileName).c_str()); while (FindNextFileW(h, &fd)); FindClose(h); }
      g_shotDir = sd; g_markerMode = 1; g_trackOn = false; g_manual = L"the-lab"; g_pinsMap.clear(); g_pins.clear(); g_seen.clear(); g_floorSel.clear(); ScanScreenshots(true);
      auto shot = [&](const wchar_t* n) { FILE* f = _wfopen((sd + L"\\" + n).c_str(), L"wb"); if (f) fclose(f); ScanScreenshots(false); };
      shot(L"2026-10-04[12-10]_-200.0, 5.1, -350.0_0, 0, 0, 1_12.00 (0).png");
      CHECK(m && g_pins.size() == 1 && CurFloor(m) >= 0 && m->floors[CurFloor(m)].id == L"2nd", L"screenshot y=5.1 on Lab -> " + FloorName(m, CurFloor(m)) + L" (pins in memory: " + std::to_wstring(g_pins.size()) + L")");
      shot(L"2026-10-04[12-11]_-200.0, -3.0, -350.0_0, 0, 0, 1_12.00 (0).png");
      CHECK(m && CurFloor(m) >= 0 && m->floors[CurFloor(m)].id == L"technical", L"screenshot y=-3 on Lab -> " + FloorName(m, CurFloor(m)));
      shot(L"2026-10-04[12-12]_-200.0, 0.5, -350.0_0, 0, 0, 1_12.00 (0).png");
      CHECK(m && CurFloor(m) == -1, L"screenshot y=0.5 on Lab -> " + FloorName(m, CurFloor(m)));
      CHECK(GetFileAttributesW((g_dir + L"\\pins\\the-lab.txt").c_str()) == INVALID_FILE_ATTRIBUTES || g_noPinWrites, L"no pins written (g_noPinWrites)");
      g_pins.clear(); g_pinsMap.clear(); g_shotDir.clear(); }
    // 7. quest objective height picks the floor; clearing restores the old floor
    { QEnsureLoaded(); int done = 0; std::set<std::wstring> usedMaps;
      for (int c = 0; c < 3 && done < 3; c++) { QLLoad(c); auto& Q = g_qc[c].q;
        for (int qi = 0; qi < (int)Q.size() && done < 3; qi++) { const QLTask* T = QLTaskOf(c, Q[qi]); if (!T) continue; const QLoc* hit = nullptr; MapDef* hm = nullptr;
            std::wstring qk = QuestMapKey(Q[qi].map); MapDef* qm = FindMap(qk); if (!qm || qm->floors.empty() || usedMaps.count(qk)) continue;
            for (auto& O : T->objs) { for (auto& L : O.locs) if (L.map == qk && L.hasY) { hit = &L; hm = qm; break; } if (hit) break; }   // the first spot with a height = the one the jump uses
            if (!hit || FloorAt(*hm, hit->x, hit->y, hit->z) < 0) continue; usedMaps.insert(qk);
            g_floorSel.clear(); g_qvMap.clear(); bool ok = false; QuestViewShow(c, qi, hm->key, &ok); int want = FloorAt(*hm, hit->x, hit->y, hit->z);
            bool openFirst = true; for (size_t i = 0; i < Q[qi].objs.size(); i++) if (Q[qi].objs[i].done) openFirst = false;
            CHECK(ok && (!openFirst || CurFloor(hm) == want), L"quest \"" + Q[qi].name + L"\" (" + hm->title + L") objective y=" + std::to_wstring((int)hit->y) + L" -> floor " + FloorName(hm, CurFloor(hm)));
            if (done == 0) { int H = FrameHeight(hm); Bitmap b(900, H, PixelFormat32bppPARGB); g_curW = 900; g_curH = H; Render(b, 900, H, hm, {}); SavePng(b, outdir + L"\\floor_quest_" + hm->key + L".png"); }
            QuestViewEnd(L"floor self test", true); CHECK(CurFloor(hm) == -1, L"quest cleared -> floor back to " + FloorName(hm, CurFloor(hm))); done++; } }
      CHECK(done >= 1, L"quests with an objective on an upper / lower floor tested: " + std::to_wstring(done)); }
    // 8. mini HUD with the compact selector (Lab 2nd level, Reserve bunkers)
    { g_mW = g_mH = 300; g_mShape = 0; g_mZoom = 4; g_mFollow = true;
      for (auto pr : {std::make_pair(L"the-lab", L"2nd"), std::make_pair(L"reserve", L"bunkers"), std::make_pair(L"interchange", L"2nd")}) { MapDef* m = FindMap(pr.first); if (!m) continue; g_manual = m->key; g_pinsMap = m->key;
        int fi = -1; for (int i = 0; i < (int)m->floors.size(); i++) if (m->floors[i].id == pr.second) fi = i; SetFloor(m, fi, L"self test"); g_floorMsgUntil = 0;
        std::vector<Pin> pins; if (m->key == L"reserve") pins.push_back({-100, -10, 50, 0, 1, L"t"}); else if (m->key == L"the-lab") pins.push_back({-200, 5, -350, 0, 1, L"t"}); else pins.push_back({-50, 30, -50, 0, 1, L"t"});
        Bitmap b(300, 300, PixelFormat32bppPARGB); RenderMini(b, 300, 300, m, pins); SavePng(b, outdir + L"\\floor_mini_" + m->key + L".png");
        CHECK(g_mFlR.Width > 20 && g_mFlR.Y > 8, L"mini HUD " + m->key + L": compact floor selector drawn (" + FloorShort(m, fi) + L") floor_mini_" + m->key + L".png"); }
      g_floorSel.clear(); }
    // 9. Loot by floor toggle: default OFF; ON hides off-floor loot on a multi-floor map with height data
    { MapDef* m = FindMap(L"interchange"); CHECK(m && m->ptsY && !m->floors.empty(), L"interchange has floors + loot heights for loot-by-floor test");
      int fi2 = -1; for (int i = 0; i < (int)m->floors.size(); i++) if (m->floors[i].id == L"2nd") fi2 = i; CHECK(fi2 >= 0, L"interchange has 2nd floor");
      int on2 = 0, off2 = 0, onG = 0; for (auto& p : m->pts) { if (p.fl == fi2) on2++; else off2++; if (p.fl < 0) onG++; }
      CHECK(on2 > 0 && off2 > 0, L"interchange loot split across floors: on 2nd=" + std::to_wstring(on2) + L" other=" + std::to_wstring(off2) + L" ground=" + std::to_wstring(onG));
      g_lootByFloor = false; g_layers = L_ALLMASK; g_floorSel.clear(); SetFloor(m, fi2, L"self test");
      auto bs = Buttons(900, 600, m); bool hasT = false; for (auto& b : bs) if (b.id == B_LOOTBYFLOOR) hasT = true;
      CHECK(hasT, L"floor column includes Loot by floor toggle on interchange");
      g_lootByFloor = true; // filter uses p.fl == CurFloor; count would-be-drawn
      int shown = 0; for (auto& p : m->pts) if (p.fl == CurFloor(m)) shown++;
      CHECK(shown == on2, L"loot-by-floor ON on 2nd: would show " + std::to_wstring(shown) + L" (want " + std::to_wstring(on2) + L")");
      SetFloor(m, -1, L"self test"); shown = 0; for (auto& p : m->pts) if (p.fl == CurFloor(m)) shown++;
      CHECK(shown == onG, L"loot-by-floor ON on ground: would show " + std::to_wstring(shown) + L" ground-tagged (want " + std::to_wstring(onG) + L")");
      g_lootByFloor = false; g_layers = 0; g_floorSel.clear(); }
    // 9b. Locked doors get a floor (near loot Y / hints) and are hidden by Loot by floor the same way as loot
    { MapDef* m = FindMap(L"the-lab");
      CHECK(m && !m->floors.empty(), L"the-lab has floors for door-floor test");
      int nDoor = 0, on2 = 0, onG = 0, onT = 0, fi2 = -1, fiT = -1;
      for (int i = 0; i < (int)m->floors.size(); i++) { if (m->floors[i].id == L"2nd") fi2 = i; if (m->floors[i].id == L"technical") fiT = i; }
      for (auto& p : m->pois) if (p.kind == P_DOOR) { nDoor++; if (p.fl == fi2) on2++; else if (p.fl == fiT) onT++; else if (p.fl < 0) onG++; }
      CHECK(nDoor >= 10 && (on2 > 0 || onT > 0), L"lab doors assigned floors: n=" + std::to_wstring(nDoor) + L" 2nd=" + std::to_wstring(on2) + L" tech=" + std::to_wstring(onT) + L" ground=" + std::to_wstring(onG));
      g_lootByFloor = true; SetFloor(m, fi2, L"self test");
      int shown = 0; for (auto& p : m->pois) if (p.kind == P_DOOR && p.fl == CurFloor(m)) shown++;
      CHECK(shown == on2, L"lab loot-by-floor ON on 2nd shows " + std::to_wstring(shown) + L" doors (want " + std::to_wstring(on2) + L")");
      g_lootByFloor = false; g_floorSel.clear(); }
    { MapDef* m = FindMap(L"customs");
      if (m && !m->floors.empty()) {
        int nDoor = 0, nUp = 0; for (auto& p : m->pois) if (p.kind == P_DOOR) { nDoor++; if (p.fl >= 0) nUp++; }
        if (nDoor > 0) CHECK(nUp > 0, L"customs doors: " + std::to_wstring(nDoor) + L" with " + std::to_wstring(nUp) + L" above-ground (F-label/cov)");
        else CHECK(true, L"customs has no locked doors in poi.txt");
      } }
    // 10. Own loot data: when data\loot\customs.json is present, Customs loads it (ptsY, floors assigned from the file's own y)
    { MapDef* m = FindMap(L"customs");
      if (m && m->ptsY && !m->floors.empty()) {
        int on2 = 0, onG = 0, onU = 0, fi2 = -1;
        for (int i = 0; i < (int)m->floors.size(); i++) if (m->floors[i].id == L"2nd") fi2 = i;
        for (auto& p : m->pts) { if (p.fl < 0) onG++; else if (p.fl == fi2) on2++; else if (m->floors[p.fl].id == L"underground") onU++; }
        CHECK(m->pts.size() >= 100 && on2 > 0 && fi2 >= 0, L"customs own loot: " + std::to_wstring((int)m->pts.size()) + L" pts, 2nd=" + std::to_wstring(on2) + L" ground=" + std::to_wstring(onG) + L" underground=" + std::to_wstring(onU));
        g_lootByFloor = true; SetFloor(m, fi2, L"self test");
        int shown = 0; for (auto& p : m->pts) if (p.fl == CurFloor(m)) shown++;
        CHECK(shown == on2 && shown > 0, L"customs loot-by-floor ON on 2nd shows " + std::to_wstring(shown));
        g_lootByFloor = false; g_floorSel.clear();
      } else { CHECK(true, L"customs own loot file not present in test dir (optional) — skipped"); } }
    // 11. Quests toolbar button opens (or focuses) the quest manager
    { g_collapsed = false; g_W = 1100; g_H = 700; g_curW = 1100; g_curH = 700; MapDef* m = FindMap(L"customs");
      auto bs = Buttons(1100, 700, m); int qid = -1; std::wstring qlab;
      for (auto& b : bs) if (b.id == B_QUESTS) { qid = b.id; qlab = b.label; }
      CHECK(qid == B_QUESTS && qlab == L"Quests", L"toolbar has Quests button (id=" + std::to_wstring(qid) + L", label=\"" + qlab + L"\")");
      HWND was = g_qHwnd; OnButton(B_QUESTS);
      for (int i = 0; i < 50 && !g_qHwnd; i++) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(10); }
      CHECK(g_qHwnd && IsWindow(g_qHwnd), L"Quests button opens quest manager (hwnd set)");
      HWND first = g_qHwnd; OnButton(B_QUESTS);
      for (int i = 0; i < 50 && g_qHwnd; i++) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(10); }
      CHECK(!g_qHwnd, L"Quests button again closes the open manager");
      OnButton(B_QUESTS);
      for (int i = 0; i < 50 && !g_qHwnd; i++) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(10); }
      CHECK(g_qHwnd && IsWindow(g_qHwnd) && g_qHwnd != first, L"Quests button opens the manager again after the toggle close");
      (void)first;
      if (g_qHwnd) { SendMessageW(g_qHwnd, WM_CLOSE, 0, 0);
        for (int i = 0; i < 50 && g_qHwnd; i++) { MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } Sleep(10); } }
      CHECK(!g_qHwnd, L"quest manager closed after Quests-button test"); (void)was; }
    if (rf) { fwprintf(rf, L"\n%d checks, %d failed\n", checks, fails); fclose(rf); }
    return fails ? 1 : 0;
}
