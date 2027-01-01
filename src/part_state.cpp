// ---------------------------------------------------------------- state
static HWND g_hwnd; static NOTIFYICONDATAW g_nid; static UINT WM_TASKBAR = 0;
static bool g_visible = true, g_collapsed = false; static int g_markerMode = 0; static int g_layers = 0;   // g_markerMode: 0 tracks, 1 pins, 2 off
static int g_zoom = 1; static double g_cu = -1, g_cv = -1;   // zoom level (ZOOMS) and view centre (map image px)
static std::wstring g_mMsg; static ULONGLONG g_mMsgUntil = 0;
static float g_mkScale = 1.f; static bool g_slimPins = false;   // mini HUD: smaller loot/POI markers, slim pins
static const int ZOOMS[] = {1, 2, 4, 6, 8, 10, 12, 16, 20, 25, 35, 50}; static const int NZOOM = 12;   // v0.7.7: 35x and 50x added   // per map capped by MapDef::maxZoom
static int ZoomIndex(int z) { for (int i = 0; i < NZOOM; i++) if (ZOOMS[i] >= z) return i; return NZOOM - 1; }
static int MaxZoomIndex(MapDef* m) { int mz = m ? m->maxZoom : 25, k = 0; for (int i = 0; i < NZOOM; i++) if (ZOOMS[i] <= mz) k = i; return k; }
static int ClampZoom(int z, MapDef* m) { return ZOOMS[std::min(ZoomIndex(z), MaxZoomIndex(m))]; }
static void FitRect(MapDef* m, double& u0, double& v0, double& u1, double& v1) {   // what 1x shows: the map's fit= rect, else the whole image
    double iw = m->img->GetWidth(), ih = m->img->GetHeight(); u0 = 0; v0 = 0; u1 = iw; v1 = ih;
    if (m->fit[2] > m->fit[0] + 16 && m->fit[3] > m->fit[1] + 16) { u0 = std::max(0.0, m->fit[0]); v0 = std::max(0.0, m->fit[1]); u1 = std::min(iw, m->fit[2]); v1 = std::min(ih, m->fit[3]); } }
static double FitScale(MapDef* m, double w, double h) { double u0, v0, u1, v1; FitRect(m, u0, v0, u1, v1); return std::min(w / (u1 - u0), h / (v1 - v0)); }
static ULONGLONG g_hkZoomT = 0;   // numpad zoom: one step per press (auto-repeat of a held key is throttled)
static int g_poi = 3;   // POI bits: 0-2 = place tiers T1..T3, 3 exits+transits, 4 BTR stops, 5 spawns, 6 locked doors
static int g_foot = 28;  // current footer height (button strip may wrap to 2 rows)
static std::wstring g_manual = L"auto";      // auto | <map key> (any maps\\<key>.ini)
static std::wstring g_logMap, g_logRaw, g_raid;   // detected from EFT logs
static void RecapOnBackup(const std::wstring& dir, const std::wstring& k, const std::wstring& caption, const wchar_t* reason); static bool ClearShotsFolderOk(const std::wstring& dir, std::wstring* why = nullptr);   // part_recap.cpp (v0.6.5)
static void RecapTrayAppend(HMENU m); static bool RecapTrayCmd(int id); static int ClearShotsSelfTest(const std::wstring& dir); static int RecapSelfTest(const std::wstring& dir); static void RcLoad(); static void RecapCatchUp(); static void RecapApplyFilter(const std::wstring& flt);
static std::wstring g_shotDir, g_logsDir, g_notice; static ULONGLONG g_noticeUntil = 0, g_flashUntil = 0;
static std::set<std::wstring> g_seen; static std::vector<Pin> g_pins; static std::wstring g_pinsMap;
static int g_H = 0, g_rsz = 0; static POINT g_rszPt; static RECT g_rszR; static bool g_mini = false;
static int g_W = 760, g_maxH = 900, g_X = -1, g_Y = -1, g_curW = 0, g_curH = 0; static double g_opacity = 0.9;
static bool g_clearOnRaid = true, g_clearShots = true, g_bottom = false, g_moving = false;   // g_bottom: stick to the bottom of the z-order instead of always-on-top
static bool g_inPresent = false;   // Present / ObsPlace is moving the HWND; ignore the matching WM_WINDOWPOSCHANGED
static int g_hover = 0; static bool g_panning = false, g_press = false; static POINT g_panStart; static double g_panCu, g_panCv;
static double g_vU0 = 0, g_vV0 = 0, g_vSc = 1; static float g_vMx = 0, g_vMy = 0, g_vMw = 0, g_vMh = 0;   // last drawn view

static std::wstring g_qvMap; static int g_qvSavedZoom = 1;   // quest view (part_qview): map shown while a quest is highlighted; zoom to keep in the ini meanwhile
static std::wstring CurMap() { if (!g_qvMap.empty()) return g_qvMap; return g_manual != L"auto" ? g_manual : g_logMap; }
// ---- floors (tarkov.dev floor overlays): selected floor per map, -1 = ground level (default; the plain base map)
static std::map<std::wstring, int> g_floorSel; static int g_floorDim = 150; static ULONGLONG g_floorMsgUntil = 0;
static bool g_lootByFloor = true;   // 0.9.2: ON by default
static int g_popupOpen = 0;
struct PopupGuard { PopupGuard() { g_popupOpen++; } ~PopupGuard() { if (g_popupOpen > 0) g_popupOpen--; } };   // ON = only draw loot + locked doors whose floor matches CurFloor (default OFF = all; off-floor loot faded)
static int CurFloor(const MapDef* m) { if (!m || m->floors.empty()) return -1; auto it = g_floorSel.find(m->key); return it == g_floorSel.end() || it->second >= (int)m->floors.size() ? -1 : it->second; }
static std::vector<int> FloorStack(const MapDef* m) {   // bottom .. top, ground (-1) at level 0
    std::vector<int> v; if (!m || m->floors.empty()) return v; v.push_back(-1); for (int i = 0; i < (int)m->floors.size(); i++) v.push_back(i);
    std::stable_sort(v.begin(), v.end(), [m](int a, int b) { return (a < 0 ? 0 : m->floors[a].level) < (b < 0 ? 0 : m->floors[b].level); }); return v; }
static std::wstring FloorName(const MapDef* m, int fi) { return fi < 0 || !m || fi >= (int)m->floors.size() ? std::wstring(L"Ground") : m->floors[fi].name; }
static std::wstring FloorShort(const MapDef* m, int fi) {
    if (fi < 0 || !m || fi >= (int)m->floors.size()) return L"G"; const std::wstring& id = m->floors[fi].id;
    if (id == L"underground") return L"UG"; if (id == L"bunkers") return L"BNK"; if (id == L"tunnels") return L"TUN"; if (id == L"technical") return L"TECH"; if (id == L"garage") return L"GAR";
    if (id.size() >= 3 && iswdigit(id[0])) return id.substr(0, 1) + L"F"; return id; }

// Short floor code for marker tags. Ground (and any floor that is not above ground) is G.
// A numbered plan is 1F, 2F, 3F... Underground, basement, bunker, tunnel, technical and garage plans are U.
static std::wstring FloorCode(const MapDef* m, int fi) {
    if (!m || fi < 0 || fi >= (int)m->floors.size()) return L"G";
    const auto& F = m->floors[fi]; const std::wstring& id = F.id;
    if (id == L"underground" || id == L"bunkers" || id == L"tunnels" || id == L"technical" || id == L"garage" || id == L"basement" || F.level < 0) return L"U";
    if (F.level <= 0) return L"G";
    if (!id.empty() && iswdigit(id[0])) { std::wstring c = std::wstring(1, id[0]) + L"F"; return c == L"1F" && F.level <= 0 ? L"G" : c; }
    wchar_t b[8]; swprintf(b, 8, L"%dF", F.level); return b; }
static bool OffFloor(const MapDef* m, double x, double y, double z) { return m && !m->floors.empty() && FloorAt(*m, x, y, z) != CurFloor(m); }
static void Present(bool fast); static void PresentMini(); static int FloorSelfTest(const std::wstring& outdir);
static void SetFloor(MapDef* m, int fi, const wchar_t* why) {
    if (!m || m->floors.empty()) return; if (fi >= (int)m->floors.size()) fi = -1; int was = CurFloor(m); g_floorSel[m->key] = fi; g_floorMsgUntil = GetTickCount64() + 1500;
    if (was != fi) Log(L"floor on %ls: %ls -> %ls (%ls)", m->key.c_str(), FloorName(m, was).c_str(), FloorName(m, fi).c_str(), why); }
static bool FloorStep(MapDef* m, int dir) {   // +1 up, -1 down; false at the top / bottom
    auto st = FloorStack(m); if (st.empty()) return false; int cur = CurFloor(m), k = 0; for (int i = 0; i < (int)st.size(); i++) if (st[i] == cur) k = i;
    int n = std::clamp(k + dir, 0, (int)st.size() - 1); g_floorMsgUntil = GetTickCount64() + 1500; if (n == k) return false; SetFloor(m, st[n], dir > 0 ? L"floor up" : L"floor down"); return true; }
// quest view (defined in part_qview.cpp)
static bool QuestViewActive(); static void QuestViewEnd(const wchar_t* why, bool restore); static bool QuestViewRetarget(const std::wstring& key, const wchar_t* why); static bool QuestViewToggle(int cat, int qi); static bool TrackAutoSave(const wchar_t* why); static std::wstring QuestViewShow(int cat, int qi, const std::wstring& mapPref, bool* ok = nullptr);
static bool QuestFit(MapDef* m, double mw, double mh); static void QuestDrawMain(Graphics& g, MapDef* m, float mx, float my, float mw, float mh);
static void QuestDrawOverlay(Graphics& g, MapDef* m, double u0, double v0, double sc, float mx, float my, float mw, float mh, bool full);
static void QuestPinDraw(Graphics& g, MapDef* m, double u0, double v0, double sc, float mx, float my, float mw, float mh, bool full);
static bool QuestPinHover(MapDef* m, double u0, double v0, double sc, float mx, float my, float x, float y, std::wstring& txt, double& wx, double& wz);
static int QuestPinSelfTest(const std::wstring& outdir);
static bool QuestBannerHit(int x, int y); static std::wstring QuestMapSummary(int cat, int qi); static std::vector<std::pair<std::wstring, int>> QuestMapsFor(int cat, int qi);
static std::wstring QTitle(const std::wstring& k); static int QuestRenderCli(int argc, LPWSTR* argv);
static void Notice(const std::wstring& s) { g_notice = s; g_noticeUntil = GetTickCount64() + 6000; Log(L"%ls", s.c_str()); }
static std::wstring PinsFile(const std::wstring& k) { return g_dir + L"\\pins\\" + k + L".txt"; }
static bool g_noPinWrites = false;   // --render-quest / --quest-selftest: never write pins\ (they only look at maps)
static void SavePins() {
    if (g_pinsMap.empty() || g_noPinWrites) return; CreateDirectoryW((g_dir + L"\\pins").c_str(), nullptr);
    FILE* f = _wfopen(PinsFile(g_pinsMap).c_str(), L"w, ccs=UTF-8"); if (!f) return;
    fwprintf(f, L"raid=%ls\n", g_raid.c_str());
    for (auto& p : g_pins) fwprintf(f, L"%.3f %.3f %.3f %.5f %.5f %ls %.2f\n", p.x, p.y, p.z, p.fx, p.fz, p.when.c_str(), p.gh);
    fclose(f);
}
// ---- manual Track layer: screenshots taken while Track is ON form a route (pins\<map>.track.txt), separate from pins
static float g_ovLw = 1.f;   // route line scale (full-map overview draws it thicker)
struct TPt { double x, y, z, fx, fz; int seg; std::wstring when; double gh = -1; };
static std::vector<TPt> g_trk; static bool g_trackOn = true, g_trkNewSeg = true, g_clearTrack = false;
static std::wstring g_trkRaid;   // v0.8.0: raid= header of the loaded .track.txt (empty for older files without it)   // tracks until the ini says otherwise
static std::wstring TrackFile(const std::wstring& k) { return g_dir + L"\\pins\\" + k + L".track.txt"; }
static void SaveTrack() {
    if (g_pinsMap.empty() || g_noPinWrites) return; CreateDirectoryW((g_dir + L"\\pins").c_str(), nullptr);
    FILE* f = _wfopen(TrackFile(g_pinsMap).c_str(), L"w, ccs=UTF-8"); if (!f) return;
    fwprintf(f, L"raid=%ls\n", g_raid.c_str());   // v0.8.0: remember the raid so a track-only map can auto-clear on a new raid
    g_trkRaid = g_raid;
    for (auto& p : g_trk) fwprintf(f, L"%d %.3f %.3f %.3f %.5f %.5f %ls %.2f\n", p.seg, p.x, p.y, p.z, p.fx, p.fz, p.when.c_str(), p.gh); fclose(f);
}
static void LoadTrack(const std::wstring& k) {
    g_trk.clear(); g_trkRaid.clear(); g_trkNewSeg = true; if (k.empty()) return; std::string s; if (!ReadAll(TrackFile(k), s)) return;
    std::wstring w = Utf8(s); size_t p = (!w.empty() && w[0] == 0xFEFF) ? 1 : 0;   // skip the BOM written by ccs=UTF-8
    while (p < w.size()) { size_t e = w.find(L'\n', p); if (e == std::wstring::npos) e = w.size(); std::wstring ln = w.substr(p, e - p); p = e + 1;
        if (!ln.empty() && ln.back() == L'\r') ln.pop_back();
        if (ln.rfind(L"raid=", 0) == 0) { g_trkRaid = ln.substr(5); continue; }   // v0.8.0 header (older files have none)
        TPt q; wchar_t t[64] = L""; if (swscanf(ln.c_str(), L"%d %lf %lf %lf %lf %lf %63ls %lf", &q.seg, &q.x, &q.y, &q.z, &q.fx, &q.fz, t, &q.gh) >= 6) { q.when = t; g_trk.push_back(q); } }
}
// ---- pin backups: before any clear, copy pins\<map>.txt (+ .track.txt when the track is cleared) to the raid save folder
// ([pins] backup_dir, or pin_backups next to the exe) as <Map>_YYYY-MM-DD_HHMM_<day|night|unknown>\
// The copied files keep the live format, so restoring = copying them back into pins\.
static bool g_autoSaveRaid = false;   // [pins] auto_save_raid: off by default; controls every raid backup
static int g_backupLimitGb = 50;      // [pins] backup_limit_gb: 0 = off, or 5 / 10 / 20 / 50
static bool g_backupLimitAuto = true;   // [pins] backup_limit_autodelete: 1 = delete oldest raid folders when over the cap
static const wchar_t* RAID_BACKUP_LABEL = L"Save raid backups (copies screenshots + tracks; uses disk space)";
static const wchar_t* RAID_BACKUP_TIP = L"Off by default. On = save pins, tracks, screenshots and a route image to the raid save folder when a new raid starts or you clear or edit a raid. Turning it on sets a 50 GB limit that deletes the oldest backups. MMQ always keeps at least 10 GB or 5% of the backup drive free while backups are on.";
static bool g_backupLowNotice = false;
static bool BackupLimitValid(int gb) { return gb == 5 || gb == 10 || gb == 20 || gb == 50; }
static void BackupLimitEnforce(const std::wstring& keepDir);   // part_recap.cpp
static std::wstring BackupLimitText(); static void BackupDiskTick();
static void BackupLimitLoad() {
    bool missing = IniGet(g_ini, L"pins", L"backup_limit_gb", L"").empty();
    int gb = (int)IniD(L"pins", L"backup_limit_gb", 50);
    g_backupLimitGb = BackupLimitValid(gb) ? gb : 0;
    g_backupLimitAuto = g_backupLimitGb > 0 && IniD(L"pins", L"backup_limit_autodelete", missing ? 1 : 0) != 0;
}
static void BackupSetEnabled(bool on) {
    g_autoSaveRaid = on;
    IniSet(L"pins", L"auto_save_raid", on ? L"1" : L"0");
    if (on) {
        g_backupLimitGb = 50; g_backupLimitAuto = true;
        IniSet(L"pins", L"backup_limit_gb", L"50");
        IniSet(L"pins", L"backup_limit_autodelete", L"1");
    }
}
// One-time change queued while an older MMQ was still running. Applied only by the main instance at startup.
static void BackupApplyPending() {
    std::wstring pending = g_ini + L".pending-raid-backups-off";
    if (GetFileAttributesW(pending.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    bool ok = WritePrivateProfileStringW(L"pins", L"auto_save_raid", L"0", g_ini.c_str()) != 0;
    ok = (WritePrivateProfileStringW(L"pins", L"backup_limit_gb", L"50", g_ini.c_str()) != 0) && ok;
    ok = (WritePrivateProfileStringW(L"pins", L"backup_limit_autodelete", L"1", g_ini.c_str()) != 0) && ok;
    g_autoSaveRaid = false; g_backupLimitGb = 50; g_backupLimitAuto = true;
    if (ok && IniGet(g_ini, L"pins", L"auto_save_raid", L"") == L"0") DeleteFileW(pending.c_str());
    Log(L"raid backups: queued change applied - backups off, limit 50 GB auto-delete%ls", ok ? L"" : L" (ini write incomplete; will retry)");
}
static std::wstring BackupRootDir() {
    std::wstring raw = IniGet(g_ini, L"pins", L"backup_dir", L"");
    while (!raw.empty() && (raw.back() == L' ' || raw.back() == L'\t')) raw.pop_back();
    while (!raw.empty() && (raw.front() == L' ' || raw.front() == L'\t')) raw.erase(raw.begin());
    if (!raw.empty()) { std::wstring exp = Expand(raw); if (!exp.empty()) return exp; }
    return g_dir + L"\\pin_backups";
}
static bool BackupDirCustom() {
    std::wstring raw = IniGet(g_ini, L"pins", L"backup_dir", L"");
    while (!raw.empty() && (raw.back() == L' ' || raw.back() == L'\t')) raw.pop_back();
    return !raw.empty();
}
static bool EnsureBackupRoot() {
    std::wstring root = BackupRootDir();
    int r = SHCreateDirectoryExW(nullptr, root.c_str(), nullptr);
    return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS || r == ERROR_FILE_EXISTS || DirExists(root);
}
static std::wstring DayNight(const std::vector<double>& hours) {   // EFT night ~22:00-05:00 in-game; majority vote over known hours
    int d = 0, n = 0; for (double h : hours) { if (h < 0) continue; if (h >= 5.0 && h < 22.0) d++; else n++; } return d + n == 0 ? L"unknown" : d >= n ? L"day" : L"night"; }
static bool StartOverview(const std::wstring& dir, const std::wstring& k, const std::wstring& caption);
static bool ParseScreenshot(const std::wstring& name, double& x, double& y, double& z, double q[4]);
// copy the EFT screenshots that created these pins / track points (matched by the position in the file name) into dir\screenshots
static int CopyRaidShots(const std::wstring& dir, const std::vector<Pin>& pins, const std::vector<TPt>& trk) {
    if (!g_autoSaveRaid || g_shotDir.empty() || (pins.empty() && trk.empty())) return 0; int n = 0; std::wstring sd = dir + L"\\screenshots";
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((g_shotDir + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return 0;
    auto near3 = [](double a, double b) { return fabs(a - b) < 0.006; };
    do { if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue; double x, y, z, q[4]; if (!ParseScreenshot(fd.cFileName, x, y, z, q)) continue;
        bool hit = false; for (auto& p : pins) if (near3(p.x, x) && near3(p.y, y) && near3(p.z, z)) { hit = true; break; }
        if (!hit) for (auto& t : trk) if (near3(t.x, x) && near3(t.y, y) && near3(t.z, z)) { hit = true; break; }
        if (!hit) continue; if (!n) CreateDirectoryW(sd.c_str(), nullptr);
        if (CopyFileW((g_shotDir + L"\\" + fd.cFileName).c_str(), (sd + L"\\" + fd.cFileName).c_str(), TRUE)) n++; } while (FindNextFileW(h, &fd));
    FindClose(h); return n;
}
static void BackupDeleteNew(const std::wstring& dir);   // part_recap.cpp
static bool BackupPreflight(const std::wstring& k, const std::vector<Pin>& pins, bool withTrack);   // part_recap.cpp
static bool g_backupTestNoRender = false;
static void BackupLowNotice(const wchar_t* text) {
    g_notice = text; g_noticeUntil = GetTickCount64() + 10000; g_backupLowNotice = true;
    Log(L"%ls", text);
}
static std::wstring BackupPins(const std::wstring& k, const std::vector<Pin>& pins, bool withTrack, const std::wstring& raid, const wchar_t* reason) {
    g_backupLowNotice = false;
    if (!g_autoSaveRaid) return L"";   // nothing is created, copied or written while raid backups are off
    if (k.empty() || (pins.empty() && !(withTrack && !g_trk.empty()))) return L"";
    std::vector<double> hrs; for (auto& p : pins) hrs.push_back(p.gh); if (withTrack) for (auto& t : g_trk) hrs.push_back(t.gh);
    std::wstring dn = DayNight(hrs), M = k; if (!M.empty()) M[0] = towupper(M[0]);
    SYSTEMTIME st; GetLocalTime(&st); wchar_t nb[96]; swprintf(nb, 96, L"%ls_%04d-%02d-%02d_%02d%02d_%ls", M.c_str(), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, dn.c_str());
    if (!BackupPreflight(k, pins, withTrack)) return L"";
    std::wstring root = BackupRootDir(); if (!EnsureBackupRoot()) { Log(L"pin backup FAILED: cannot create %ls", root.c_str()); return L""; } std::wstring dir = root + L"\\" + nb;
    for (int i = 2; GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES; i++) dir = root + L"\\" + nb + L"_" + std::to_wstring(i);
    if (!CreateDirectoryW(dir.c_str(), nullptr)) { Log(L"pin backup FAILED: cannot create %ls", dir.c_str()); return L""; }
    bool ok = true;
    if (!pins.empty()) {   // write from memory (identical to the pins file format) so it also works when the file was already replaced
        FILE* f = _wfopen((dir + L"\\" + k + L".txt").c_str(), L"w, ccs=UTF-8"); if (f) { fwprintf(f, L"raid=%ls\n", raid.c_str());
            for (auto& p : pins) fwprintf(f, L"%.3f %.3f %.3f %.5f %.5f %ls %.2f\n", p.x, p.y, p.z, p.fx, p.fz, p.when.c_str(), p.gh); fclose(f); } else ok = false; }
    if (withTrack && !g_trk.empty()) ok = CopyFileW(TrackFile(k).c_str(), (dir + L"\\" + k + L".track.txt").c_str(), FALSE) && ok;
    double h0 = 99, h1 = -1; for (double h : hrs) if (h >= 0) { h0 = std::min(h0, h); h1 = std::max(h1, h); }
    if (FILE* f = _wfopen((dir + L"\\info.txt").c_str(), L"w, ccs=UTF-8")) {
        fwprintf(f, L"map=%ls\ndate=%04d-%02d-%02d\nstart=%ls\nend=%ls\npins=%d\ntrack_points=%d\nraid_id=%ls\ndaynight=%ls\n", M.c_str(), st.wYear, st.wMonth, st.wDay,
            pins.empty() ? L"-" : pins.front().when.c_str(), pins.empty() ? L"-" : pins.back().when.c_str(), (int)pins.size(), withTrack ? (int)g_trk.size() : 0, raid.empty() ? L"unknown" : raid.c_str(), dn.c_str());
        if (h1 >= 0) fwprintf(f, L"ingame_hours=%.2f-%.2f\n", h0, h1); else fwprintf(f, L"ingame_hours=unknown\n");
        fwprintf(f, L"reason=%ls\nbacked_up=%02d:%02d:%02d\n; restore: copy %ls.txt%ls back into the pins folder while the overlay is closed\n", reason, st.wHour, st.wMinute, st.wSecond, k.c_str(), withTrack && !g_trk.empty() ? L" / .track.txt" : L"");
        fclose(f); } else ok = false;
    std::vector<TPt> trk; if (withTrack) trk = g_trk;
    int shots = CopyRaidShots(dir, pins, trk);   // before any recycle (Clear pins recycles only after this returns)
    wchar_t cap[160]; swprintf(cap, 160, L"%ls   %04d-%02d-%02d %02d:%02d   %ls   pins %d   track %d", M.c_str(), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, dn.c_str(), (int)pins.size(), (int)trk.size());
    g_backupLowNotice = false;
    BackupLimitEnforce(dir);   // size cap and free-disk reserve (never deletes this new folder)
    if (g_backupLowNotice) {
        // The drive dropped below its reserve while writing. Remove only the backup just created.
        BackupDeleteNew(dir);
        BackupLowNotice(L"Raid backup skipped: low disk space");
        return L"";
    }
    bool png = g_backupTestNoRender || StartOverview(dir, k, cap);   // full-map route_overview_fullmap.png, rendered by a background copy of this exe (UI never waits)
    Log(L"pin backup (%ls): %d pins%ls, %d screenshot(s) copied, full-map overview %ls -> %ls%ls", reason, (int)pins.size(), withTrack ? L" + track" : L"", shots, png ? L"rendering in background" : L"could NOT be started", dir.c_str(), ok ? L"" : L"  (INCOMPLETE)");
    RecapOnBackup(dir, k, cap, reason);   // v0.6.5: optional raid recap add-on (does nothing unless switched on)
    return dir;
}
static void LoadPins(const std::wstring& k) {
    if (k != g_pinsMap || g_trk.empty()) LoadTrack(k); else g_trkNewSeg = true;   // map change / new raid -> next track point starts a new segment
    g_pins.clear(); g_pinsMap = k; if (k.empty()) return; std::string s; bool havePins = ReadAll(PinsFile(k), s);   // v0.8.0: no early return when pins\<map>.txt is missing (track-only map)
    std::wstring w = havePins ? Utf8(s) : std::wstring(); std::wstring fileRaid; size_t p = 0;
    while (p < w.size()) { size_t e = w.find(L'\n', p); if (e == std::wstring::npos) e = w.size(); std::wstring ln = w.substr(p, e - p); p = e + 1;
        if (!ln.empty() && ln.back() == L'\r') ln.pop_back();
        if (ln.rfind(L"raid=", 0) == 0) { fileRaid = ln.substr(5); continue; }
        Pin q; wchar_t t[64] = L""; if (swscanf(ln.c_str(), L"%lf %lf %lf %lf %lf %63ls %lf", &q.x, &q.y, &q.z, &q.fx, &q.fz, t, &q.gh) >= 5) { q.when = t; g_pins.push_back(q); } }
    if (!havePins) fileRaid = g_trkRaid;   // v0.8.0: track-only map -> the raid comes from the track file header (empty for older track files)
    // pins belong to a raid: if the logs show a different raid on this map now, start fresh
    if (g_clearOnRaid && g_manual == L"auto" && g_logMap == k && !g_raid.empty() && fileRaid != g_raid && (!g_pins.empty() || !g_trk.empty())) {
        bool t = !g_trk.empty(); if (g_autoSaveRaid) BackupPins(k, g_pins, t, fileRaid, L"new raid auto-clear"); g_pins.clear(); SavePins();
        if (t) { g_trk.clear(); g_trkNewSeg = true; SaveTrack(); Log(L"track cleared for the new raid"); } }
}

// v0.7.7 Menu size for dialog windows: scales a dialog and its child controls (positions, sizes, fonts) by the menu scale.
static float g_uiS_early = 1.f;   // mirror of g_uiS (part_rest) for dialogs built in earlier parts
static std::vector<std::pair<HFONT, std::pair<HFONT, float>>> g_dlgFonts;
static HFONT DlgScaledFont(HFONT base, float s) {
    for (auto& e : g_dlgFonts) if (e.first == base && e.second.second == s) return e.second.first;
    LOGFONTW lf = {}; if (!base || !GetObjectW(base, sizeof lf, &lf)) { lf.lfHeight = -12; wcscpy(lf.lfFaceName, L"Segoe UI"); }
    lf.lfHeight = (LONG)lround(lf.lfHeight * s); HFONT f = CreateFontIndirectW(&lf); g_dlgFonts.push_back({base, {f, s}}); return f;
}
static BOOL CALLBACK DlgScaleChild(HWND c, LPARAM lp) {
    float s = *(float*)lp; HWND p = GetParent(c); RECT r; GetWindowRect(c, &r); MapWindowPoints(nullptr, p, (POINT*)&r, 2);
    MoveWindow(c, (int)lround(r.left * s), (int)lround(r.top * s), (int)lround((r.right - r.left) * s), (int)lround((r.bottom - r.top) * s), TRUE);
    HFONT base = (HFONT)SendMessageW(c, WM_GETFONT, 0, 0); if (!base) base = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    SendMessageW(c, WM_SETFONT, (WPARAM)DlgScaledFont(base, s), TRUE); return TRUE;
}
static void ScaleDialog(HWND h, float s) {
    if (!h || (s > 0.98f && s < 1.02f)) return;
    RECT w, c; GetWindowRect(h, &w); GetClientRect(h, &c);
    int fw = (w.right - w.left) - c.right, fh = (w.bottom - w.top) - c.bottom;
    int nw = (int)lround(c.right * s) + fw, nh = (int)lround(c.bottom * s) + fh;
    MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    int cx = (w.left + w.right) / 2, cy = (w.top + w.bottom) / 2;
    nw = std::min(nw, (int)(mi.rcWork.right - mi.rcWork.left)); nh = std::min(nh, (int)(mi.rcWork.bottom - mi.rcWork.top));
    int x = std::clamp(cx - nw / 2, (int)mi.rcWork.left, (int)mi.rcWork.right - nw), y = std::clamp(cy - nh / 2, (int)mi.rcWork.top, (int)mi.rcWork.bottom - nh);
    SetWindowPos(h, nullptr, x, y, nw, nh, SWP_NOZORDER | SWP_NOACTIVATE);
    EnumChildWindows(h, DlgScaleChild, (LPARAM)&s);
}
