// ---------------------------------------------------------------- in-map edit / add (v0.4.1 — loot Source field)
// Recreated UX inspired by Tarkov Overlay Alpha 0.07 (right-click notes, add spots, edit, backup before clear).
// NOT a wholesale copy of 0.07 code — Mini Map Quest persists to data\loot / data\poi / data\notes JSON.
// Right-click empty map: Add note / Add loot / Add door (etc). Right-click item: Edit / Delete (confirm).
// Tray: Save map data, Save As…, Export share pack, Back up / Reset own data.

enum { ME_NONE = 0, ME_LOOT, ME_POI, ME_NOTE, ME_PIN, ME_TRK };
struct MeHit { int kind = ME_NONE; int idx = -1; double x = 0, z = 0; };
enum {
    ID_ME_EDIT = 400, ID_ME_DEL = 401, ID_ME_ADDNOTE = 402, ID_ME_ADDDOOR = 403,
    ID_ME_ADDLOOT0 = 410, // + L_COUNT-1
    ID_ME_ADDPOI0 = 450,  // place/exit/transit/btr/spawn/door (0..5)
    ID_ME_MOVE = 477, ID_ME_DELPIN = 470, ID_TE_DEL = 471, ID_TE_MOVE = 472, ID_TE_SPLIT = 473, ID_TE_JOIN = 474, ID_TE_DELSEG = 475, ID_TE_UNDO = 476,   // v0.5.9 track editing
    ID_MAP_SAVE = 160, ID_MAP_SAVEAS = 161, ID_MAP_EXPORT = 162, ID_MAP_BACKUP = 163, ID_MAP_RESET = 164, ID_MAP_OPEN = 165, ID_MAP_OPENEXP = 166
};
enum { ME_NAME = 501, ME_CAT = 502, ME_FLOOR = 503, ME_BODY = 504, ME_SAVE = 505, ME_CANCEL = 506, ME_DELETE = 507, ME_LBL = 508, ME_SOURCE = 509, ME_SRCLBL = 510, ME_TYPE = 511, ME_TYPELBL = 512 };   // ME_TYPE: loose-loot type dropdown (v0.7.7)

struct MeEdit {
    int kind = ME_NONE; int idx = -1; bool isNew = false, ok = false, del = false;
    MapDef* m = nullptr;
    double x = 0, z = 0, y = 0; int fl = -1, layer = L_CACHE, poiKind = P_DOOR, poiTier = 0;
    std::wstring title, text, source;   // source = optional loot JSON "source" (tarkov.dev / …)
    int ltype = -1;   // loose-loot type tag (LT_*), -1 = not set
    bool team = false; std::wstring teamId; int teamCat = 0;   // v0.6.3: item of the shared team layer (part_team.cpp)
};
static void TeamApplyEdit(MeEdit& st); static bool TeamTargetOn(); static void TeamMenuTop(HMENU menu, MapDef* m, int sx, int sy); static void TeamMenuMid(HMENU menu, bool builtinHit);
static bool TeamMenuCmd(int cmd, MapDef* m, double wx, double wz, const MeHit& hit); static ULONGLONG g_trkEditT = 0;
static HWND g_meHwnd = nullptr;
// v0.9.1 custom zones (part_zones.cpp)
enum { ID_ZN_POLY = 480, ID_ZN_CIRCLE = 481, ID_ZN_EDIT = 482, ID_ZN_DEL = 483 };
static int ZoneHit(MapDef* m, double wx, double wz); static void ZoneDrawStart(int mode, MapDef* m); static void ZoneEditExisting(MapDef* m, int i); static void ZoneDeleteExisting(HWND h, MapDef* m, int i);
static std::wstring ZonesDir(); static std::wstring ZonesFile(const std::wstring& key);
enum { ID_RT_DRAW = 490, ID_RT_DEL = 491, ID_RT_CLEAR = 492, ID_RT_UNDO = 493 };
static void RouteDrawStart(MapDef* m); static int RouteHit(MapDef* m, double wx, double wz); static void RouteDeleteHit(HWND h, MapDef* m, int i); static void RouteClearMap(HWND h, MapDef* m); static bool RouteUndoLast(); static bool RouteCanUndo();
static MeEdit* g_meSt = nullptr;

static bool MeAsk(HWND h, const std::wstring& t) {
    return MessageBoxW(h ? h : g_hwnd, t.c_str(), L"Mini Map Quest - Map edit", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}
static void MeInfo(HWND h, const std::wstring& t) {
    MessageBoxW(h ? h : g_hwnd, t.c_str(), L"Mini Map Quest - Map edit", MB_OK | MB_ICONINFORMATION);
}
static std::wstring MeStamp() {
    SYSTEMTIME st; GetLocalTime(&st); wchar_t b[32];
    swprintf(b, 32, L"%04d-%02d-%02d_%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute); return b;
}
static bool MeCopyFile(const std::wstring& src, const std::wstring& dst) {
    return CopyFileW(src.c_str(), dst.c_str(), FALSE) != 0;
}
static int MeCopyDirJson(const std::wstring& srcDir, const std::wstring& dstDir) {
    if (!DirExists(srcDir)) return 0; QMkDirs(dstDir); int n = 0;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((srcDir + L"\\*.json").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (MeCopyFile(srcDir + L"\\" + fd.cFileName, dstDir + L"\\" + fd.cFileName)) n++;
    } while (FindNextFileW(h, &fd)); FindClose(h); return n;
}
static std::wstring BackupOwnMapData(const wchar_t* reason) {
    std::wstring root = OwnDataBackupRoot(); QMkDirs(root);
    std::wstring dir = root + L"\\" + MeStamp();
    if (reason && *reason) { std::wstring tag = reason; for (auto& c : tag) if (c == L' ' || c == L'/' || c == L'\\') c = L'_'; dir += L"_" + tag; }
    if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        Log(L"map-data backup FAILED: cannot create %ls", dir.c_str()); return L"";
    }
    int n = 0;
    n += MeCopyDirJson(OwnLootDir(), dir + L"\\loot");
    n += MeCopyDirJson(OwnPoiDir(), dir + L"\\poi");
    n += MeCopyDirJson(OwnNotesDir(), dir + L"\\notes");
    n += MeCopyDirJson(LootEditsDir(), dir + L"\\lootedits");
    n += MeCopyDirJson(ZonesDir(), dir + L"\\zones");   // v0.9.1 custom zones
    { FILE* f = _wfopen((dir + L"\\info.txt").c_str(), L"w, ccs=UTF-8");
      if (f) { fwprintf(f, L"reason=%ls\nbacked_up=%ls\nfiles=%d\n; restore: copy loot/poi/notes JSON back into data\\ while Mini Map Quest is closed\n", reason ? reason : L"", MeStamp().c_str(), n); fclose(f); } }
    Log(L"map-data backup (%ls): %d file(s) -> %ls", reason ? reason : L"", n, dir.c_str());
    return dir;
}

static bool EnsureOwnLoot(MapDef& m, std::wstring* err) {   // loot edits go to the small data\\lootedits override; only a map that already has a full own-loot file keeps writing that
    (void)err; m.ptsY = true; return true;
}
static std::wstring LootAuthor() { std::wstring n = IniGet(g_ini, L"share", L"name", L""); return n.empty() ? std::wstring(L"You") : n; }
static bool EnsureOwnPoi(MapDef& m, std::wstring* err) {
    if (m.ownPoi) return true;
    if (!SaveOwnPoi(m, err)) return false;
    m.ownPoi = true; return true;
}
static bool PersistMapEdits(MapDef& m, std::wstring* err) {
    std::wstring e;
    if (!SaveLootAny(m, &e)) { if (err) *err = e; return false; }
    if (m.ownPoi) {
        if (!SaveOwnPoi(m, &e)) { if (err) *err = e; return false; }
    }
    if (!SaveOwnNotes(m, &e)) { if (err) *err = e; return false; }
    return true;
}
static bool ScreenToWorld(MapDef* m, float sx, float sy, double& x, double& z) {
    if (!m || g_vSc <= 1e-9) return false;
    double u = g_vU0 + (sx - g_vMx) / g_vSc, v = g_vV0 + (sy - g_vMy) / g_vSc;
    FromImg(*m, u, v, x, z); return true;
}
static MeHit MapEditHit(MapDef* m, float sx, float sy) {
    MeHit h; if (!m || g_collapsed) return h;
    double best = 12.0 * 12.0;
    auto Dist = [&](double gx, double gz) {
        double u, v; ToImg(*m, gx, gz, u, v);
        double dx = g_vMx + (u - g_vU0) * g_vSc - sx, dy = g_vMy + (v - g_vV0) * g_vSc - sy;
        return dx * dx + dy * dy;
    };
    // notes first (user intent), then loot, then POI icons, then raid pins
    for (int i = 0; i < (int)m->notes.size(); i++) {
        if (g_lootByFloor && !m->floors.empty() && m->notes[i].fl != CurFloor(m)) continue;
        double d = Dist(m->notes[i].x, m->notes[i].z); if (d < best) { best = d; h = {ME_NOTE, i, m->notes[i].x, m->notes[i].z}; }
    }
    for (int i = 0; i < (int)m->pts.size(); i++) {
        auto& p = m->pts[i]; if (!((g_layers >> p.layer) & 1) && g_layers != 0) { /* still allow hit when layer off? skip */ }
        if (!((g_layers >> p.layer) & 1) || !TypeOk(p)) continue;
        if (g_lootByFloor && !m->floors.empty() && p.fl != CurFloor(m)) continue;
        double d = Dist(p.x, p.z); if (d < best) { best = d; h = {ME_LOOT, i, p.x, p.z}; }
    }
    static const int KBIT[6] = {-1, 3, 3, 4, 5, 6};
    for (int i = 0; i < (int)m->pois.size(); i++) {
        auto& p = m->pois[i];
        if (p.kind == P_PLACE) continue; // place labels are dense text; edit via empty-click add only
        if (p.kind == P_SPAWN ? SpVis(p) < 0 : (KBIT[p.kind] < 0 || !((g_poi >> KBIT[p.kind]) & 1))) continue;
        if (p.kind == P_DOOR && g_lootByFloor && !m->floors.empty() && p.fl != CurFloor(m)) continue;
        double d = Dist(p.x, p.z); if (d < best) { best = d; h = {ME_POI, i, p.x, p.z}; }
    }
    if (g_pinsMap == m->key) {
        for (int i = 0; i < (int)g_pins.size(); i++) {
            double d = Dist(g_pins[i].x, g_pins[i].z); if (d < best) { best = d; h = {ME_PIN, i, g_pins[i].x, g_pins[i].z}; }
        }
        if (g_trackOn && LyOn(LY_TRACK)) for (int i = 0; i < (int)g_trk.size(); i++) {   // v0.5.9: track points (only when the track is shown)
            double d = Dist(g_trk[i].x, g_trk[i].z); if (d < best) { best = d; h = {ME_TRK, i, g_trk[i].x, g_trk[i].z}; }
        }
    }
    return h;
}

static void MapEditDrawNotes(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0) {
    if (!m) return;
    for (auto& n : m->notes) {
        if (g_lootByFloor && !m->floors.empty() && n.fl != CurFloor(m)) continue;
        if (!PassOk(OffFloor(m, n.x, n.y, n.z))) continue;
        double u, v; ToImg(*m, n.x, n.z, u, v);
        float x = (float)(mx + (u - u0) * sc), y = (float)(my + (v - v0) * sc);
        SolidBrush fill(LyCol(LY_NOTES, Color(255, 255, 210, 60))); Pen ring(Color(255, 40, 30, 10), 1.4f);
        g.FillEllipse(&fill, x - 6.f * g_mkScale, y - 6.f * g_mkScale, 12.f * g_mkScale, 12.f * g_mkScale);
        g.DrawEllipse(&ring, x - 6.f * g_mkScale, y - 6.f * g_mkScale, 12.f * g_mkScale, 12.f * g_mkScale);
        FontFamily ff(L"Segoe UI"); Font f(&ff, 9.f * g_mkScale, FontStyleBold, UnitPixel);
        SolidBrush tb(Color(255, 255, 240, 180));
        std::wstring lab = n.title.empty() ? L"Note" : n.title;
        g.DrawString(lab.c_str(), -1, &f, PointF(x + 7.f * g_mkScale, y - 7.f * g_mkScale), &tb);
    }
}
static bool MapEditHoverNote(MapDef* m, float mx, float my, double u0, double v0, double sc, float x, float y, std::wstring& txt, double& wx, double& wz) {
    if (!m) return false; double best = 10.0 * 10.0; int bi = -1;
    for (int i = 0; i < (int)m->notes.size(); i++) {
        if (g_lootByFloor && !m->floors.empty() && m->notes[i].fl != CurFloor(m)) continue;
        double u, vv; ToImg(*m, m->notes[i].x, m->notes[i].z, u, vv);
        double dx = mx + (u - u0) * sc - x, dy = my + (vv - v0) * sc - y, d = dx * dx + dy * dy;
        if (d < best) { best = d; bi = i; }
    }
    if (bi < 0) return false;
    auto& n = m->notes[bi];
    txt = L"[user note] " + (n.title.empty() ? L"Note" : n.title);
    if (!n.text.empty()) { txt += L"\n"; txt += n.text.size() > 120 ? n.text.substr(0, 117) + L"..." : n.text; }
    wx = n.x; wz = n.z; return true;
}

static void MeFillFloorCombo(HWND cb, MapDef* m, int cur) {
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"Ground");
    int sel = 0;
    if (m) for (int i = 0; i < (int)m->floors.size(); i++) {
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)m->floors[i].name.c_str());
        if (i == cur) sel = i + 1;
    }
    if (cur < 0) sel = 0;
    SendMessageW(cb, CB_SETCURSEL, sel, 0);
}
static int MeFloorFromCombo(HWND cb) {
    int i = (int)SendMessageW(cb, CB_GETCURSEL, 0, 0); return i <= 0 ? -1 : i - 1;
}
static void MeFillCatLoot(HWND cb, int cur) {
    SendMessageW(cb, CB_RESETCONTENT, 0, 0); int sel = 0;
    for (int i = 0; i < L_COUNT; i++) {
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)LTITLE[i]);
        if (i == cur) sel = i;
    }
    SendMessageW(cb, CB_SETCURSEL, sel, 0);
}
static void MeFillCatPoi(HWND cb, int cur) {
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    static const wchar_t* N[] = {L"Place", L"Exit", L"Transit", L"BTR", L"Spawn", L"Locked door"};
    for (int i = 0; i < 6; i++) SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)N[i]);
    SendMessageW(cb, CB_SETCURSEL, cur < 0 || cur > 5 ? P_DOOR : cur, 0);
}

static void MeLayout(HWND h) {
    RECT rc; GetClientRect(h, &rc); const float ms = g_uiS_early; int W = (int)(rc.right / ms), H = (int)(rc.bottom / ms), m = 12, row = 26, y = m;   // v0.7.7 menu size
    MeEdit* st = (MeEdit*)GetWindowLongPtrW(h, GWLP_USERDATA);
    bool loot = st && st->kind == ME_LOOT;
    auto mv = [&](int id, int x, int yy, int w, int hh) { HWND c = GetDlgItem(h, id); if (c) MoveWindow(c, (int)lround(x * ms), (int)lround(yy * ms), std::max(1, (int)lround(w * ms)), std::max(1, (int)lround(hh * ms)), TRUE); };
    mv(ME_LBL, m, y, W - 2 * m, 18); y += 22;
    mv(ME_NAME, m, y, W - 2 * m, row); y += row + 8;
    mv(ME_CAT, m, y, (W - 2 * m - 8) / 2, row); mv(ME_FLOOR, m + (W - 2 * m - 8) / 2 + 8, y, (W - 2 * m - 8) / 2, row); y += row + 8;
    if (loot) { mv(ME_TYPELBL, m, y + 4, 56, 18); mv(ME_TYPE, m + 56, y, W - 2 * m - 56, row); y += row + 8; }
    else { mv(ME_TYPELBL, 0, 0, 0, 0); mv(ME_TYPE, 0, 0, 0, 0); }
    if (loot) {
        mv(ME_SRCLBL, m, y, 56, 18); mv(ME_SOURCE, m + 56, y - 2, W - 2 * m - 56, row); y += row + 8;
    } else {
        mv(ME_SRCLBL, 0, 0, 0, 0); mv(ME_SOURCE, 0, 0, 0, 0);
    }
    mv(ME_BODY, m, y, W - 2 * m, std::max(60, H - y - 50)); y = H - 40;
    int bw = 80; mv(ME_SAVE, W - m - 3 * bw - 16, y, bw, 28); mv(ME_DELETE, W - m - 2 * bw - 8, y, bw, 28); mv(ME_CANCEL, W - m - bw, y, bw, 28);
}
static LRESULT CALLBACK MeEditProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    MeEdit* st = (MeEdit*)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        st = (MeEdit*)((CREATESTRUCTW*)l)->lpCreateParams; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)st); g_meSt = st;
        QCtl(h, L"STATIC", st->kind == ME_LOOT ? (st->isNew ? L"Loot found: what is it, which category, which floor" : L"Loot spot") : st->kind == ME_POI ? L"POI / door" : L"User note", 0, ME_LBL);
        QCtl(h, L"EDIT", st->title.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, ME_NAME, WS_EX_CLIENTEDGE);
        QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, ME_CAT);
        QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, ME_FLOOR);
        QCtl(h, L"STATIC", L"Source", 0, ME_SRCLBL);
        QCtl(h, L"EDIT", st->source.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, ME_SOURCE, WS_EX_CLIENTEDGE);
        QCtl(h, L"STATIC", L"Type", 0, ME_TYPELBL);
        QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, ME_TYPE);
        QCtl(h, L"EDIT", st->text.c_str(), WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL, ME_BODY, WS_EX_CLIENTEDGE);
        QCtl(h, L"BUTTON", L"Save", WS_TABSTOP | BS_DEFPUSHBUTTON, ME_SAVE);
        QCtl(h, L"BUTTON", st->isNew ? L"" : L"Delete", WS_TABSTOP, ME_DELETE);
        QCtl(h, L"BUTTON", L"Cancel", WS_TABSTOP, ME_CANCEL);
        if (st->isNew) ShowWindow(GetDlgItem(h, ME_DELETE), SW_HIDE);
        if (st->kind == ME_NOTE) { ShowWindow(GetDlgItem(h, ME_CAT), SW_HIDE); }
        else if (st->kind == ME_LOOT) MeFillCatLoot(GetDlgItem(h, ME_CAT), st->layer);
        else MeFillCatPoi(GetDlgItem(h, ME_CAT), st->poiKind);
        MeFillFloorCombo(GetDlgItem(h, ME_FLOOR), st->m, st->fl);
        { HWND tc = GetDlgItem(h, ME_TYPE); SendMessageW(tc, CB_ADDSTRING, 0, (LPARAM)L"(not set)"); for (int i = 0; i < LT_COUNT; i++) SendMessageW(tc, CB_ADDSTRING, 0, (LPARAM)LTTITLE[i]);
          SendMessageW(tc, CB_SETCURSEL, st->ltype >= 0 && st->ltype < LT_COUNT ? st->ltype + 1 : 0, 0);
        bool showT = st->kind == ME_LOOT; ShowWindow(tc, showT ? SW_SHOW : SW_HIDE); ShowWindow(GetDlgItem(h, ME_TYPELBL), showT ? SW_SHOW : SW_HIDE);
          }   // the Type dropdown stays usable for every loot category; the type is only stored for loose-loot categories
        SendMessageW(GetDlgItem(h, ME_NAME), EM_SETCUEBANNER, TRUE, (LPARAM)L"Name / title");
        SendMessageW(GetDlgItem(h, ME_SOURCE), EM_SETCUEBANNER, TRUE, (LPARAM)L"Source (tarkov.dev, …)");
        if (st->kind != ME_LOOT) {
            ShowWindow(GetDlgItem(h, ME_SOURCE), SW_HIDE);
            ShowWindow(GetDlgItem(h, ME_SRCLBL), SW_HIDE);
        }
        MeLayout(h); return 0;
    }
    case WM_SIZE: MeLayout(h); return 0;
    case WM_COMMAND: {
        if (!st) return 0; int id = LOWORD(w);
        if (id == ME_CANCEL || id == IDCANCEL) { st->ok = false; DestroyWindow(h); return 0; }
        if (id == ME_DELETE) {
            if (!MeAsk(h, L"Delete this map item?\n\nThis cannot be undone (use tray → Back up map data first for a safety copy).")) return 0;
            st->del = true; st->ok = true; DestroyWindow(h); return 0;
        }
        if (id == ME_SAVE || id == IDOK) {
            st->title = QTrim(QGetText(GetDlgItem(h, ME_NAME)));
            st->text = QLf(QGetText(GetDlgItem(h, ME_BODY)));
            st->fl = MeFloorFromCombo(GetDlgItem(h, ME_FLOOR));
            if (st->kind == ME_LOOT) {
                st->source = QTrim(QGetText(GetDlgItem(h, ME_SOURCE)));
                int c = (int)SendMessageW(GetDlgItem(h, ME_CAT), CB_GETCURSEL, 0, 0);
                if (c < 0) c = L_CACHE; st->layer = c;
                { int t = (int)SendMessageW(GetDlgItem(h, ME_TYPE), CB_GETCURSEL, 0, 0); st->ltype = IsLooseLayer(st->layer) && t > 0 ? t - 1 : (IsLooseLayer(st->layer) ? -1 : st->ltype); }
                if (st->title.empty()) st->title = LTITLE[st->layer];
            } else if (st->kind == ME_POI) {
                int c = (int)SendMessageW(GetDlgItem(h, ME_CAT), CB_GETCURSEL, 0, 0);
                if (c < 0) c = P_DOOR; st->poiKind = c;
                if (st->title.empty()) st->title = POI_KIND_NAME[st->poiKind];
            } else if (st->title.empty()) st->title = L"Note";
            st->ok = true; DestroyWindow(h); return 0;
        }
        return 0;
    }
    case WM_CLOSE: if (st) st->ok = false; DestroyWindow(h); return 0;
    case WM_DESTROY: g_meHwnd = nullptr; g_meSt = nullptr; return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}
static bool MeRunDialog(HWND owner, MeEdit& st) {
    if (g_meHwnd) return false;
    static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) {
        WNDCLASSW wc = {}; wc.lpfnWndProc = MeEditProc; wc.hInstance = hi; wc.lpszClassName = L"MiniMapQuestMapEditWnd";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc); reg = true;
    }
    std::wstring title = std::wstring(st.team ? L"Team layer: " : L"") + (st.isNew ? L"Add " : L"Edit ");
    title += st.kind == ME_LOOT ? L"loot" : st.kind == ME_POI ? L"POI / door" : (st.team && st.teamCat == 1 ? L"flag" : L"note");
    title += L" - Mini Map Quest";
    int w = 440, hh = st.kind == ME_LOOT ? 394 : 320;
    RECT wr; GetWindowRect(owner ? owner : GetDesktopWindow(), &wr);
    int x = wr.left + (wr.right - wr.left - w) / 2, y = wr.top + (wr.bottom - wr.top - hh) / 2;
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, L"MiniMapQuestMapEditWnd", title.c_str(),
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, x, y, w, hh, owner, nullptr, hi, &st);
    if (!h) return false; g_meHwnd = h;
    if (g_uiS_early < 0.98f || g_uiS_early > 1.02f) { RECT r; GetWindowRect(h, &r); SetWindowPos(h, nullptr, 0, 0, (int)lround((r.right - r.left) * g_uiS_early), (int)lround((r.bottom - r.top) * g_uiS_early), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        EnumChildWindows(h, [](HWND c, LPARAM) -> BOOL { HFONT b = (HFONT)SendMessageW(c, WM_GETFONT, 0, 0); SendMessageW(c, WM_SETFONT, (WPARAM)DlgScaledFont(b ? b : (HFONT)GetStockObject(DEFAULT_GUI_FONT), g_uiS_early), TRUE); return TRUE; }, 0); MeLayout(h); }   // v0.7.7 menu size
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(h, SW_SHOW); SetForegroundWindow(h); SetFocus(GetDlgItem(h, ME_NAME));
    MSG msg; while (g_meHwnd && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
    return st.ok;
}

static void MeApplyResult(MeEdit& st) {
    MapDef* m = st.m; if (!m) return;
    std::wstring err;
    if (st.del) {
        if (st.kind == ME_LOOT && st.idx >= 0 && st.idx < (int)m->pts.size()) {
            if (!EnsureOwnLoot(*m, &err)) { MeInfo(g_hwnd, L"Could not create own loot file: " + err); return; }
            m->pts.erase(m->pts.begin() + st.idx); SaveLootAny(*m, &err);
        } else if (st.kind == ME_POI && st.idx >= 0 && st.idx < (int)m->pois.size()) {
            if (!EnsureOwnPoi(*m, &err)) { MeInfo(g_hwnd, L"Could not create own POI file: " + err); return; }
            m->pois.erase(m->pois.begin() + st.idx); SaveOwnPoi(*m, &err);
        } else if (st.kind == ME_NOTE && st.idx >= 0 && st.idx < (int)m->notes.size()) {
            m->notes.erase(m->notes.begin() + st.idx); SaveOwnNotes(*m, &err);
        }
        Notice(L"map item deleted"); Present(); return;
    }
    if (st.kind == ME_LOOT) {
        if (!EnsureOwnLoot(*m, &err)) { MeInfo(g_hwnd, L"Could not create own loot file: " + err); return; }
        if (st.isNew) {
            LPoint p; p.layer = st.layer; p.x = st.x; p.z = st.z; p.y = st.y; p.fl = st.fl; p.text = st.title.empty() ? std::wstring(LTITLE[st.layer]) : st.title; p.card = st.text; p.source = st.source;
            p.author = LootAuthor(); p.whenMs = NowMs(); if (IsLooseLayer(p.layer)) p.type = st.ltype; m->pts.push_back(p); m->ptsY = true;
        } else if (st.idx >= 0 && st.idx < (int)m->pts.size()) {
            auto& p = m->pts[st.idx]; p.layer = st.layer; p.fl = st.fl; p.text = st.title.empty() ? std::wstring(LTITLE[st.layer]) : st.title; p.card = st.text; p.source = st.source;
            p.author = LootAuthor(); p.whenMs = NowMs(); p.fresh = false; if (IsLooseLayer(p.layer)) p.type = st.ltype;
        }
        SaveLootAny(*m, &err);
    } else if (st.kind == ME_POI) {
        if (!EnsureOwnPoi(*m, &err)) { MeInfo(g_hwnd, L"Could not create own POI file: " + err); return; }
        if (st.isNew) {
            Poi p; p.kind = st.poiKind; p.tier = st.poiKind == P_PLACE ? 1 : (st.poiKind == P_SPAWN ? 1 : 0);
            p.x = st.x; p.z = st.z; p.y = st.y; p.fl = st.fl; p.text = st.title; m->pois.push_back(p);
        } else if (st.idx >= 0 && st.idx < (int)m->pois.size()) {
            auto& p = m->pois[st.idx]; p.kind = st.poiKind; p.fl = st.fl; p.text = st.title;
        }
        SaveOwnPoi(*m, &err);
    } else if (st.kind == ME_NOTE) {
        if (st.isNew) {
            MapNote n; n.x = st.x; n.z = st.z; n.y = st.y; n.fl = st.fl; n.title = st.title; n.text = st.text;
            char idb[64]; snprintf(idb, 64, "%s-note-%04zu", QU8(m->key).c_str(), m->notes.size() + 1); n.id = Utf8(idb);
            m->notes.push_back(n);
        } else if (st.idx >= 0 && st.idx < (int)m->notes.size()) {
            auto& n = m->notes[st.idx]; n.fl = st.fl; n.title = st.title; n.text = st.text;
        }
        SaveOwnNotes(*m, &err);
    }
    if (!err.empty()) MeInfo(g_hwnd, L"Save warning: " + err);
    Notice(st.isNew ? L"map item added" : L"map item saved"); Present();
}

static void MapEditOpen(MeEdit st) {
    if (!MeRunDialog(g_hwnd, st)) return;
    if (st.kind == ME_LOOT && st.isNew && !st.del) g_lastAddLayer = std::clamp(st.layer, 0, (int)L_COUNT - 1);
    if (st.team) { TeamApplyEdit(st); return; }   // v0.6.3: team items never touch own or built-in data
    MeApplyResult(st);
}

// ================================================================ loot edits UI (Loot menu > Add loot found / Reset; right-click a spot > Move)
static void LootEditToggle() {
    g_lootAdd = !g_lootAdd; g_menu = 0; WatchOutside();
    Notice(g_lootAdd ? L"Add loot found: click the map where you found it (Esc stops)" : L"Add loot found: off"); Present(); }
static bool LootAddClick(int x, int y) {   // WM_LBUTTONUP on the map (no drag) while add mode is on: type what you found, pick a category, saved on the current floor
    MapDef* m = FindMap(CurMap()); if (!g_lootAdd || !m || !m->img || g_collapsed) return false;
    if (x < g_vMx || y < g_vMy || x >= g_vMx + g_vMw || y >= g_vMy + g_vMh) return false;
    double wx = 0, wz = 0; if (!ScreenToWorld(m, (float)x, (float)y, wx, wz)) return false;
    MeEdit st; st.m = m; st.kind = ME_LOOT; st.isNew = true; st.x = wx; st.z = wz; st.y = 0; st.fl = CurFloor(m); st.layer = g_lastAddLayer; st.team = TeamTargetOn();
    MapEditOpen(st); return true; }
static bool LootMoveClick(int sx, int sy) {   // the next left click after right-click > Move this loot spot
    if (g_lootMove < 0) return false; MapDef* m = FindMap(CurMap()); int i = g_lootMove; g_lootMove = -1;
    if (!m || m->key != g_lootMoveMap || i >= (int)m->pts.size() || sx < g_vMx || sy < g_vMy || sx >= g_vMx + g_vMw || sy >= g_vMy + g_vMh) { Notice(L"move cancelled"); Present(); return true; }
    double x, z; if (!ScreenToWorld(m, (float)sx, (float)sy, x, z)) return true;
    LPoint& p = m->pts[i]; p.x = x; p.z = z; p.author = LootAuthor(); p.whenMs = NowMs(); p.fresh = false;
    std::wstring err; SaveLootAny(*m, &err); if (!err.empty()) MeInfo(g_hwnd, L"Save warning: " + err); Notice(L"loot spot moved"); Present(); return true; }
static bool LootEditKey(WPARAM w) {
    if (w != VK_ESCAPE) return false;
    if (g_lootMove >= 0) { g_lootMove = -1; Notice(L"move cancelled"); Present(); return true; }
    if (g_lootAdd) { g_lootAdd = false; Notice(L"Add loot found: off"); Present(); return true; }
    return false; }
static void LootEditDraw(Graphics& g, MapDef* m) {
    if (!m) return;
    if (g_lootAdd) Text(g, L"ADD LOOT FOUND: click the spot on the map  (Esc stops)", (float)g_vMx + 10, (float)g_vMy + 8, 12.f, Color(255, 120, 230, 150), true);
    for (auto& p : m->pts) { if (!p.fresh) continue; if (g_lootByFloor && !m->floors.empty() && p.fl != CurFloor(m)) continue;
        double u, v; ToImg(*m, p.x, p.z, u, v); float x = (float)(g_vMx + (u - g_vU0) * g_vSc), y = (float)(g_vMy + (v - g_vV0) * g_vSc);
        if (x < g_vMx - 20 || y < g_vMy - 20 || x > g_vMx + g_vMw + 20 || y > g_vMy + g_vMh + 20) continue;
        Pen pp(Color(255, 255, 90, 210), 2.f); g.DrawEllipse(&pp, x - 11, y - 11, 22.f, 22.f); Text(g, L"new", x + 12, y - 18, 10.f, Color(255, 255, 140, 225), true); }
    if (g_lootMove >= 0 && g_lootMove < (int)m->pts.size() && m->key == g_lootMoveMap) { auto& p = m->pts[g_lootMove]; double u, v; ToImg(*m, p.x, p.z, u, v);
        float x = (float)(g_vMx + (u - g_vU0) * g_vSc), y = (float)(g_vMy + (v - g_vV0) * g_vSc); Pen pp(Color(255, 255, 160, 40), 2.5f); g.DrawEllipse(&pp, x - 10, y - 10, 20.f, 20.f);
        Text(g, L"click the new spot (Esc cancels)", x + 12, y - 20, 11.f, Color(255, 255, 200, 90), true); } }
static void LootEditReset() {
    MapDef* m = FindMap(CurMap()); if (!m) return; g_menu = 0;
    if (m->ownLoot) { MeInfo(g_hwnd, L"This map uses your own full loot file (data\\loot). Use the tray's Reset map data to stock for it."); return; }
    int n = LootEditCount(*m); if (!n) { Notice(L"no loot edits on this map"); Present(); return; }
    if (!MeAsk(g_hwnd, L"Reset your loot edits on " + m->title + L"?\n\n" + std::to_wstring(n) + L" change(s) go: spots you added, moved, renamed or deleted. The shipped loot comes back.\nA copy of the edits file is kept in data_backups.")) return;
    std::wstring bd = OwnDataBackupRoot() + L"\\lootedits_" + MeStamp(); QMkDirs(bd); MeCopyFile(LootEditsFile(m->key), bd + L"\\" + m->key + L".json");
    LootEditsClear(*m); g_lootMove = -1; Notice(L"loot edits reset on " + m->title); Present(); }

// ================================================================ v0.5.9 track (trace) editing
// Right-click a track point: delete it, move it (next left-click on the map places it, Esc cancels), split the line there, join it to
// the previous part, or delete its whole segment. Every edit can be undone (Ctrl+Z on the map window or the right-click menu, 30 steps).
// The first edit in a 10-minute window backs the track up to pin_backups (same as Clear track).
static std::vector<std::vector<TPt>> g_trkUndo; static int g_trkMove = -1; static ULONGLONG g_trkBkT = 0; static bool g_teNoAsk = false;
static void TrkEditBegin(const wchar_t* what) { g_trkEditT = GetTickCount64();
    ULONGLONG now = GetTickCount64(); if (g_autoSaveRaid && (!g_trkBkT || now - g_trkBkT > 600000)) { BackupPins(g_pinsMap, {}, true, g_raid, L"Track edit"); g_trkBkT = now ? now : 1; }
    g_trkUndo.push_back(g_trk); if (g_trkUndo.size() > 30) g_trkUndo.erase(g_trkUndo.begin()); Log(L"track edit: %ls (%d points before)", what, (int)g_trk.size()); }
static void TrkEditDone(const std::wstring& msg) { SaveTrack(); Notice(msg); Present(); }
static int TrkSegStart(int i) { while (i > 0 && g_trk[i - 1].seg == g_trk[i].seg) i--; return i; }
static int TrkSegEnd(int i) { while (i + 1 < (int)g_trk.size() && g_trk[i + 1].seg == g_trk[i].seg) i++; return i; }
static bool TrackUndo() { if (g_trkUndo.empty()) { Notice(L"nothing to undo on the track"); return false; } g_trk = g_trkUndo.back(); g_trkUndo.pop_back(); g_trkMove = -1; TrkEditDone(L"track edit undone (" + std::to_wstring(g_trk.size()) + L" points)"); return true; }
static bool TrackEditClick(int sx, int sy) {   // WM_LBUTTONDOWN on the map window while a point is being moved
    if (LootMoveClick(sx, sy)) return true;
    if (g_trkMove < 0) return false; MapDef* m = FindMap(CurMap()); int i = g_trkMove; g_trkMove = -1;
    if (!m || m->key != g_pinsMap || i >= (int)g_trk.size() || sx < g_vMx || sy < g_vMy || sx >= g_vMx + g_vMw || sy >= g_vMy + g_vMh) { Notice(L"move cancelled"); Present(); return true; }
    double x, z; if (!ScreenToWorld(m, (float)sx, (float)sy, x, z)) return true; TrkEditBegin(L"move point"); g_trk[i].x = x; g_trk[i].z = z; TrkEditDone(L"track point " + std::to_wstring(i + 1) + L" moved"); return true; }
static bool TrackEditKey(WPARAM w) {
    if (LootEditKey(w)) return true;
    if (w == VK_ESCAPE && g_trkMove >= 0) { g_trkMove = -1; Notice(L"move cancelled"); Present(); return true; }
    if (w == 'Z' && (GetKeyState(VK_CONTROL) & 0x8000) && !g_trkUndo.empty()) { TrackUndo(); return true; } return false; }
static void TrackEditDraw(Graphics& g, MapDef* m) {   // the point being moved: orange ring + hint
    LootEditDraw(g, m);
    if (g_trkMove < 0 || !m || m->key != g_pinsMap || g_trkMove >= (int)g_trk.size()) return; double u, v; ToImg(*m, g_trk[g_trkMove].x, g_trk[g_trkMove].z, u, v);
    float x = (float)(g_vMx + (u - g_vU0) * g_vSc), y = (float)(g_vMy + (v - g_vV0) * g_vSc); Pen p(Color(255, 255, 160, 40), 2.5f); g.DrawEllipse(&p, x - 9, y - 9, 18.f, 18.f);
    Text(g, L"click the new spot (Esc cancels)", x + 12, y - 20, 11.f, Color(255, 255, 200, 90), true); }
static void TrackEditCmd(int cmd, int i) {
    if (cmd == ID_TE_UNDO) { TrackUndo(); return; }
    if (i < 0 || i >= (int)g_trk.size()) return;
    if (cmd == ID_TE_DEL) { TrkEditBegin(L"delete point"); g_trk.erase(g_trk.begin() + i); TrkEditDone(L"track point deleted (Ctrl+Z undoes)"); return; }
    if (cmd == ID_TE_MOVE) { g_trkMove = i; Notice(L"click the new spot for track point " + std::to_wstring(i + 1) + L" (Esc cancels)"); Present(); return; }
    if (cmd == ID_TE_SPLIT && i > 0 && g_trk[i - 1].seg == g_trk[i].seg) { TrkEditBegin(L"split"); int mx = 0; for (auto& t : g_trk) mx = std::max(mx, t.seg); int e = TrkSegEnd(i), ns = mx + 1; for (int j = i; j <= e; j++) g_trk[j].seg = ns; TrkEditDone(L"track split at point " + std::to_wstring(i + 1)); return; }
    if (cmd == ID_TE_JOIN && i > 0 && g_trk[i - 1].seg != g_trk[i].seg) { TrkEditBegin(L"join"); int e = TrkSegEnd(i), to = g_trk[i - 1].seg; for (int j = i; j <= e; j++) g_trk[j].seg = to; TrkEditDone(L"track joined at point " + std::to_wstring(i + 1)); return; }
    if (cmd == ID_TE_DELSEG) { int a = TrkSegStart(i), b = TrkSegEnd(i); if (!g_teNoAsk && !MeAsk(g_hwnd, L"Delete this track segment (" + std::to_wstring(b - a + 1) + L" points)?\n\nCtrl+Z or 'Undo last track edit' brings it back; a backup is in pin_backups.")) return;
        TrkEditBegin(L"delete segment"); g_trk.erase(g_trk.begin() + a, g_trk.begin() + b + 1); TrkEditDone(L"track segment deleted (" + std::to_wstring(b - a + 1) + L" points)"); return; } }
static void MapEditMenu(HWND h, int sx, int sy) {
    MapDef* m = FindMap(CurMap()); if (!m || !m->img || g_collapsed) return;
    if (sx < g_vMx || sy < g_vMy || sx >= g_vMx + g_vMw || sy >= g_vMy + g_vMh) return;
    double wx = 0, wz = 0; if (!ScreenToWorld(m, (float)sx, (float)sy, wx, wz)) return;
    MeHit hit = MapEditHit(m, (float)sx, (float)sy);
    int curFl = CurFloor(m);
    int zoneHit = hit.kind == ME_NONE ? ZoneHit(m, wx, wz) : -1;   // v0.9.1: right-click inside a custom zone (markers win)
    int routeHit = (hit.kind == ME_NONE && zoneHit < 0) ? RouteHit(m, wx, wz) : -1;

    HMENU menu = CreatePopupMenu();
    TeamMenuTop(menu, m, sx, sy);   // v0.6.3: team item under the cursor
    if (hit.kind == ME_LOOT || hit.kind == ME_POI || hit.kind == ME_NOTE) {
        AppendMenuW(menu, MF_STRING, ID_ME_EDIT, hit.kind == ME_NOTE ? L"Edit note..." : hit.kind == ME_LOOT ? L"Edit loot..." : L"Edit POI / door...");
        AppendMenuW(menu, MF_STRING, ID_ME_DEL, L"Delete...");
        if (hit.kind == ME_LOOT) AppendMenuW(menu, MF_STRING, ID_ME_MOVE, L"Move this loot spot (then click the new spot)");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    } else if (hit.kind == ME_PIN) {
        AppendMenuW(menu, MF_STRING, ID_ME_DELPIN, L"Delete this raid pin...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    } else if (zoneHit >= 0) {   // v0.9.1
        std::wstring zl = m->zones[zoneHit].label.empty() ? L"Zone" : m->zones[zoneHit].label;
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, (L"Zone: " + zl).c_str());
        AppendMenuW(menu, MF_STRING, ID_ZN_EDIT, L"Edit Zone...");
        AppendMenuW(menu, MF_STRING, ID_ZN_DEL, L"Delete Zone...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    } else if (routeHit >= 0) {
        AppendMenuW(menu, MF_STRING, ID_RT_DEL, L"Delete Route...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    } else if (hit.kind == ME_TRK) {   // v0.5.9
        int i = hit.idx, a = TrkSegStart(i), b = TrkSegEnd(i); std::wstring hd = L"Track point " + std::to_wstring(i + 1) + L"/" + std::to_wstring(g_trk.size()) + (g_trk[i].when.empty() ? L"" : L"  " + g_trk[i].when);
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, hd.c_str());
        AppendMenuW(menu, MF_STRING, ID_TE_DEL, L"Delete this track point");
        AppendMenuW(menu, MF_STRING, ID_TE_MOVE, L"Move this track point (then click the new spot)");
        if (i > 0 && g_trk[i - 1].seg == g_trk[i].seg) AppendMenuW(menu, MF_STRING, ID_TE_SPLIT, L"Split the track here (break the line)");
        if (i > 0 && g_trk[i - 1].seg != g_trk[i].seg) AppendMenuW(menu, MF_STRING, ID_TE_JOIN, L"Join to the previous part of the track");
        AppendMenuW(menu, MF_STRING, ID_TE_DELSEG, (L"Delete this track segment (" + std::to_wstring(b - a + 1) + L" points)...").c_str());
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    if (!g_trkUndo.empty()) { AppendMenuW(menu, MF_STRING, ID_TE_UNDO, L"Undo last track edit\tCtrl+Z"); AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); }
    if (MpJoined()) { AppendMenuW(menu, MF_STRING, ID_MP_PING, L"Ping here for friends (2 min)"); AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); }   // v0.6.1
    TeamMenuMid(menu, hit.kind == ME_LOOT || hit.kind == ME_POI || hit.kind == ME_NOTE);   // v0.6.3
    bool toTeam = TeamTargetOn(); const wchar_t* tp = toTeam ? L"Team: " : L"";
    AppendMenuW(menu, MF_STRING, ID_ME_ADDNOTE, (std::wstring(tp) + L"Add note here...").c_str());
    { HMENU loot = CreatePopupMenu();
      static const int favor[] = {L_CACHE, L_KEY, L_VALUABLE, L_SAFE, L_JACKET, L_AMMO, L_MEDS, L_LOOSE, L_OTHER};
      for (int li : favor) AppendMenuW(loot, MF_STRING, ID_ME_ADDLOOT0 + li, LTITLE[li]);
      AppendMenuW(loot, MF_SEPARATOR, 0, nullptr);
      for (int li = 0; li < L_COUNT; li++) {
        bool already = false; for (int f : favor) if (f == li) already = true;
        if (!already) AppendMenuW(loot, MF_STRING, ID_ME_ADDLOOT0 + li, LTITLE[li]);
      }
      AppendMenuW(menu, MF_POPUP, (UINT_PTR)loot, (std::wstring(tp) + L"Add loot spot here").c_str()); }
    { HMENU poi = CreatePopupMenu();
      static const wchar_t* N[] = {L"Place label", L"Exit", L"Transit", L"BTR stop", L"Spawn", L"Locked door"};
      for (int i = 0; i < 6; i++) AppendMenuW(poi, MF_STRING, ID_ME_ADDPOI0 + i, N[i]);
      AppendMenuW(menu, MF_POPUP, (UINT_PTR)poi, (std::wstring(tp) + L"Add POI / door here").c_str()); }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);   // v0.9.1 custom zones
    AppendMenuW(menu, MF_STRING, ID_ZN_POLY, L"Draw Zone (Polygon)...");
    AppendMenuW(menu, MF_STRING, ID_ZN_CIRCLE, L"Draw Zone (Circle)...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_RT_DRAW, L"Draw Route (Plan)...");
    AppendMenuW(menu, MF_STRING, ID_RT_CLEAR, L"Clear planned routes...");
    if (RouteCanUndo()) AppendMenuW(menu, MF_STRING, ID_RT_UNDO, L"Undo last route edit\tCtrl+Z");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_MAP_SAVE, L"Save map data");
    AppendMenuW(menu, MF_STRING, ID_MAP_SAVEAS, L"Save map data As...");
    AppendMenuW(menu, MF_STRING, ID_MAP_EXPORT, L"Export share pack (zip)...");

    POINT pt; GetCursorPos(&pt); SetForegroundWindow(h);
    PopupGuard _pg; MenuOwnerDraw(menu); int cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, h, nullptr);
    DestroyMenu(menu);
    if (!cmd) return;

    if (cmd == ID_ZN_POLY) { ZoneDrawStart(1, m); return; }   // v0.9.1
    if (cmd == ID_ZN_CIRCLE) { ZoneDrawStart(2, m); return; }
    if (cmd == ID_ZN_EDIT && zoneHit >= 0) { ZoneEditExisting(m, zoneHit); return; }
    if (cmd == ID_ZN_DEL && zoneHit >= 0) { ZoneDeleteExisting(h, m, zoneHit); return; }
    if (cmd == ID_RT_DRAW) { RouteDrawStart(m); return; }
    if (cmd == ID_RT_DEL && routeHit >= 0) { RouteDeleteHit(h, m, routeHit); return; }
    if (cmd == ID_RT_CLEAR) { RouteClearMap(h, m); return; }
    if (cmd == ID_RT_UNDO) { RouteUndoLast(); return; }
    if (cmd == ID_MP_PING) { MpPingAt(m, wx, wz); return; }   // v0.6.1
    if (TeamMenuCmd(cmd, m, wx, wz, hit)) return;   // v0.6.3
    if (cmd >= ID_TE_DEL && cmd <= ID_TE_UNDO) { TrackEditCmd(cmd, hit.kind == ME_TRK ? hit.idx : -1); return; }   // v0.5.9
    if (cmd == ID_ME_MOVE && hit.kind == ME_LOOT) { g_lootMove = hit.idx; g_lootMoveMap = m->key; g_menu = 0; Notice(L"click the new spot for this loot spot (Esc cancels)"); Present(); return; }
    if (cmd == ID_ME_EDIT && hit.kind != ME_NONE && hit.kind != ME_PIN && hit.kind != ME_TRK) {
        MeEdit st; st.m = m; st.kind = hit.kind; st.idx = hit.idx; st.isNew = false; st.x = hit.x; st.z = hit.z; st.fl = curFl;
        if (hit.kind == ME_LOOT) { auto& p = m->pts[hit.idx]; st.layer = p.layer; st.fl = p.fl; st.title = p.text; st.text = p.card; st.y = p.y; st.source = p.source; st.ltype = p.type; }
        else if (hit.kind == ME_POI) { auto& p = m->pois[hit.idx]; st.poiKind = p.kind; st.fl = p.fl; st.title = p.text; st.y = p.y; }
        else { auto& n = m->notes[hit.idx]; st.fl = n.fl; st.title = n.title; st.text = n.text; st.y = n.y; }
        MapEditOpen(st); return;
    }
    if (cmd == ID_ME_DEL && hit.kind != ME_NONE && hit.kind != ME_PIN && hit.kind != ME_TRK) {
        MeEdit st; st.m = m; st.kind = hit.kind; st.idx = hit.idx; st.del = true; st.ok = true;
        if (!MeAsk(h, L"Delete this map item?\n\nLoot/POI deletes are written to your own data files (stock maps\\ files are not changed).")) return;
        MeApplyResult(st); return;
    }
    if (cmd == ID_ME_DELPIN && hit.kind == ME_PIN && hit.idx >= 0 && hit.idx < (int)g_pins.size()) {
        if (!MeAsk(h, L"Delete this raid pin?")) return;
        g_pins.erase(g_pins.begin() + hit.idx); SavePins(); Notice(L"raid pin deleted"); Present(); return;
    }
    if (cmd == ID_ME_ADDNOTE) {
        MeEdit st; st.m = m; st.kind = ME_NOTE; st.isNew = true; st.x = wx; st.z = wz; st.fl = curFl; st.y = 0; st.team = toTeam;
        MapEditOpen(st); return;
    }
    if (cmd >= ID_ME_ADDLOOT0 && cmd < ID_ME_ADDLOOT0 + L_COUNT) {
        MeEdit st; st.m = m; st.kind = ME_LOOT; st.isNew = true; st.x = wx; st.z = wz; st.fl = curFl; st.layer = cmd - ID_ME_ADDLOOT0; st.team = toTeam;
        st.title = LTITLE[st.layer]; MapEditOpen(st); return;
    }
    if (cmd >= ID_ME_ADDPOI0 && cmd <= ID_ME_ADDPOI0 + 5) {
        MeEdit st; st.m = m; st.kind = ME_POI; st.isNew = true; st.x = wx; st.z = wz; st.fl = curFl; st.poiKind = cmd - ID_ME_ADDPOI0; st.team = toTeam;
        st.title = POI_KIND_NAME[st.poiKind]; MapEditOpen(st); return;
    }
    if (cmd == ID_MAP_SAVE || cmd == ID_MAP_SAVEAS || cmd == ID_MAP_EXPORT) MapEditTrayCmd(cmd);
}

static bool MePickSavePath(HWND owner, std::wstring& outPath, const wchar_t* title, const wchar_t* filter, const wchar_t* defName) {
    wchar_t file[MAX_PATH]; wcsncpy(file, defName, MAX_PATH - 1); file[MAX_PATH - 1] = 0;
    OPENFILENAMEW ofn = {}; ofn.lStructSize = sizeof ofn; ofn.hwndOwner = owner; ofn.lpstrFilter = filter;
    ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH; ofn.lpstrTitle = title; ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = L"json";
    if (!GetSaveFileNameW(&ofn)) return false; outPath = file; return true;
}
static bool MeWriteJsonCopy(const std::wstring& src, const std::wstring& dst) {
    return MeCopyFile(src, dst);
}

static void MapEditAppendTray(HMENU m) {
    HMENU sm = CreatePopupMenu();
    AppendMenuW(sm, MF_STRING, ID_MAP_SAVE, L"Save map data (current map)");
    AppendMenuW(sm, MF_STRING, ID_MAP_SAVEAS, L"Save map data As…");
    AppendMenuW(sm, MF_STRING, ID_MAP_EXPORT, L"Export share pack (zip)…");
    AppendMenuW(sm, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(sm, MF_STRING, ID_MAP_BACKUP, L"Back up map data…");
    AppendMenuW(sm, MF_STRING, ID_MAP_RESET, L"Reset map data to stock…");
    AppendMenuW(sm, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(sm, MF_STRING, ID_MAP_OPEN, L"Open data folder (loot / poi / notes)");
    AppendMenuW(sm, MF_STRING, ID_MAP_OPENEXP, L"Open exports folder");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)sm, L"Map edits (loot / notes / doors)");
}

static bool MapEditTrayCmd(int id) {
    MapDef* m = FindMap(CurMap());
    if (id == ID_MAP_OPEN) {
        QMkDirs(OwnLootDir()); QMkDirs(OwnPoiDir()); QMkDirs(OwnNotesDir());
        ShellExecuteW(nullptr, L"open", (g_dir + L"\\data").c_str(), nullptr, nullptr, SW_SHOWNORMAL); return true;
    }
    if (id == ID_MAP_OPENEXP) {
        QMkDirs(OwnExportsDir()); ShellExecuteW(nullptr, L"open", OwnExportsDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL); return true;
    }
    if (id == ID_MAP_BACKUP) {
        std::wstring d = BackupOwnMapData(L"manual");
        if (d.empty()) MeInfo(g_hwnd, L"Backup failed (see log).");
        else { Notice(L"map data backed up"); MeInfo(g_hwnd, L"Backed up to:\n" + d); }
        return true;
    }
    if (id == ID_MAP_RESET) {
        if (!m) { MeInfo(g_hwnd, L"No map selected."); return true; }
        if (!MeAsk(g_hwnd, L"Reset own map data for \"" + m->title + L"\" to stock maps\\ files?\n\n"
            L"Your current data\\loot / data\\poi / data\\notes for this map are backed up first, then removed. "
            L"The overlay reloads stock layers/poi and clears user notes for this map.")) return true;
        BackupOwnMapData(L"before_reset");
        DeleteFileW(OwnLootFile(m->key).c_str());
        DeleteFileW(OwnPoiFile(m->key).c_str());
        DeleteFileW(OwnNotesFile(m->key).c_str());
        DeleteFileW(LootEditsFile(m->key).c_str());
        DeleteFileW(ZonesFile(m->key).c_str()); m->zones.clear();   // v0.9.1 custom zones (backed up above)
        // reload stock by re-reading layers/poi from maps\ (notes cleared)
        m->ownLoot = false; m->ownPoi = false; m->notes.clear(); m->pts.clear(); m->pois.clear(); m->ptsY = false;
        m->extMode097 = -1; m->extHidden097.clear(); m->extAdded097.clear();
        std::wstring md = g_dir + L"\\maps"; std::string s;
        if (ReadAll(LootLayersFile(md, m->key), s)) {
            for (size_t p = 0; p < s.size();) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
                std::string ln = s.substr(p, e - p); p = e + 1; if (ln.empty() || ln[0] == '#') continue;
                char ly[32]; double x, z, y; int n = 0;
                if (sscanf(ln.c_str(), "%31s %lf %lf %lf %n", ly, &x, &z, &y, &n) >= 4) {
                    std::wstring lw = Utf8(ly); int li = -1; for (int i = 0; i < L_COUNT; i++) if (lw == LNAME[i]) li = i;
                    if (li < 0) continue; std::string t = n > 0 ? ln.substr(n) : ""; while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
                    std::string card; size_t tab = t.find('\t'); if (tab != std::string::npos) { card = t.substr(tab + 1); t = t.substr(0, tab); while (!t.empty() && t.back() == ' ') t.pop_back(); }
                    for (size_t q = 0; (q = card.find("\\n", q)) != std::string::npos;) card.replace(q, 2, "\n");
                    m->pts.push_back({li, x, z, y, Utf8(t), Utf8(card)});
                } }
        }
        if (ReadAll(md + L"\\" + m->key + L".poi.txt", s)) {
            static const char* KN[] = {"place", "exit", "transit", "btr", "spawn", "door"};
            for (size_t p = 0; p < s.size();) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
                std::string ln = s.substr(p, e - p); p = e + 1; if (ln.empty() || ln[0] == '#') continue;
                char kd[32]; int tier = 0; double x, z; int n = 0;
                if (sscanf(ln.c_str(), "%31s %d %lf %lf %n", kd, &tier, &x, &z, &n) >= 4) {
                    int ki = -1; for (int i = 0; i < 6; i++) if (strcmp(kd, KN[i]) == 0) ki = i; if (ki < 0) continue;
                    std::string t = n > 0 ? ln.substr(n) : ""; while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
                    if (ki == P_PLACE) tier = std::clamp(tier, 1, 3);
                    if (ki == P_SPAWN && tier <= 0) tier = 1;
                    m->pois.push_back({ki, tier, x, z, Utf8(t)});
                } }
        }
        for (auto& p : m->pts) if (fabs(p.y) > 0.01) { m->ptsY = true; break; }
        if (m->ptsY) for (auto& p : m->pts) p.fl = FloorAt(*m, p.x, p.y, p.z);
        ApplyLootTypes(*m);   // v0.7.7: keep the loose-loot type tags after a reset
        AssignDoorFloors(*m); m->basePts = m->pts;
        // Restore the built-in extract changes as well as the stock text file.
        ApplySeasonExtracts(*m);
        m->pois.erase(std::remove_if(m->pois.begin(), m->pois.end(), [&](const Poi& p) {
            return m->key == L"lighthouse" && p.kind == P_EXIT && p.text == L"UN Road to Reserve V-Ex (PMC)";
        }), m->pois.end());
        if (m->key == L"lighthouse" && !ExtHas097(m->pois, P_EXIT, -364.40, -121.40, L"Path to Shoreline (PMC)")) {
            Poi p{}; p.kind = P_EXIT; p.x = -364.40; p.z = -121.40; p.text = L"Path to Shoreline (PMC)"; m->pois.push_back(p);
        }
        if (m->key == L"ground-zero" && !ExtHas097(m->pois, P_EXIT, -527.87, 288.23, L"UN Roadblock South (PMC)")) {
            Poi p{}; p.kind = P_EXIT; p.x = -527.87; p.z = 288.23; p.text = L"UN Roadblock South (PMC)"; m->pois.push_back(p);
        }
        ApplyExtModeMap097(*m, ExtMode097());
        Notice(L"map data reset to stock for " + m->title); Present(); return true;
    }
    if (id == ID_MAP_SAVE) {
        if (!m) { MeInfo(g_hwnd, L"No map selected."); return true; }
        std::wstring err;
        if (!EnsureOwnLoot(*m, &err)) { MeInfo(g_hwnd, L"Save failed: " + err); return true; }
        if (!EnsureOwnPoi(*m, &err)) { MeInfo(g_hwnd, L"Save failed: " + err); return true; }
        if (!PersistMapEdits(*m, &err)) { MeInfo(g_hwnd, L"Save failed: " + err); return true; }
        Notice(L"map data saved (" + m->key + L")");
        MeInfo(g_hwnd, L"Saved:\n" + OwnLootFile(m->key) + L"\n" + OwnPoiFile(m->key) + L"\n" + OwnNotesFile(m->key));
        return true;
    }
    if (id == ID_MAP_SAVEAS) {
        if (!m) { MeInfo(g_hwnd, L"No map selected."); return true; }
        std::wstring err; EnsureOwnLoot(*m, &err); EnsureOwnPoi(*m, &err); PersistMapEdits(*m, &err);
        QMkDirs(OwnExportsDir());
        std::wstring path; wchar_t def[128]; swprintf(def, 128, L"%ls_loot.json", m->key.c_str());
        if (!MePickSavePath(g_hwnd, path, L"Save map loot As", L"JSON (*.json)\0*.json\0All\0*.*\0", def)) return true;
        if (!MeWriteJsonCopy(OwnLootFile(m->key), path)) { MeInfo(g_hwnd, L"Could not write " + path); return true; }
        // also offer poi/notes beside it
        std::wstring base = path; size_t slash = base.find_last_of(L"\\/"); std::wstring dir = slash == std::wstring::npos ? OwnExportsDir() : base.substr(0, slash);
        MeWriteJsonCopy(OwnPoiFile(m->key), dir + L"\\" + m->key + L"_poi.json");
        MeWriteJsonCopy(OwnNotesFile(m->key), dir + L"\\" + m->key + L"_notes.json");
        MeWriteJsonCopy(ZonesFile(m->key), dir + L"\\" + m->key + L"_zones.json");   // v0.9.1
        Notice(L"Save As done"); MeInfo(g_hwnd, L"Wrote:\n" + path + L"\n(+ _poi.json / _notes.json in same folder)"); return true;
    }
    if (id == ID_MAP_EXPORT) {
        // Share pack: zip data\loot + data\poi + data\notes into exports\
        QMkDirs(OwnExportsDir());
        // ensure current map persisted
        if (m) { std::wstring err; EnsureOwnLoot(*m, &err); EnsureOwnPoi(*m, &err); PersistMapEdits(*m, &err); }
        std::wstring stamp = MeStamp();
        std::wstring packDir = OwnExportsDir() + L"\\mapdata_" + stamp;
        QMkDirs(packDir);
        int n = 0;
        n += MeCopyDirJson(OwnLootDir(), packDir + L"\\loot");
        n += MeCopyDirJson(OwnPoiDir(), packDir + L"\\poi");
        n += MeCopyDirJson(OwnNotesDir(), packDir + L"\\notes");
        n += MeCopyDirJson(ZonesDir(), packDir + L"\\zones");   // v0.9.1 custom zones
        { FILE* f = _wfopen((packDir + L"\\README_SHARE.txt").c_str(), L"w, ccs=UTF-8");
          if (f) {
            fwprintf(f, L"Mini Map Quest — shareable map data pack\nCreated: %ls\n\n"
                L"Contents: loot\\  poi\\  notes\\  (JSON per map)\n\n"
                L"To use on another PC:\n"
                L"1. Close Mini Map Quest\n"
                L"2. Copy the JSON files into that install's data\\loot, data\\poi, data\\notes\n"
                L"   (merge or replace per map as you prefer; keep a backup of theirs first)\n"
                L"3. Start Mini Map Quest — own files load on top of / instead of stock maps\\ data\n\n"
                L"Stock maps\\*.layers.txt / *.poi.txt are never modified by the editor.\n", stamp.c_str());
            fclose(f);
          } }
        std::wstring zip = OwnExportsDir() + L"\\MiniMapQuest_mapdata_" + stamp + L".zip";
        // v0.7.0: zip with Windows' built-in tar.exe (no PowerShell)
        wchar_t sysd[MAX_PATH]; GetSystemDirectoryW(sysd, MAX_PATH);
        std::wstring ps = L"\"" + std::wstring(sysd) + L"\\tar.exe\" -a -c -f \"" + zip + L"\" -C \"" + packDir + L"\" .";
        STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi = {};
        std::vector<wchar_t> cmd(ps.begin(), ps.end()); cmd.push_back(0);
        BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
        if (ok) { WaitForSingleObject(pi.hProcess, 60000); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
        bool zipOk = GetFileAttributesW(zip.c_str()) != INVALID_FILE_ATTRIBUTES;
        Notice(zipOk ? L"share pack ready" : L"share folder ready (zip failed)");
        MeInfo(g_hwnd, zipOk
            ? (L"Share pack (" + std::to_wstring(n) + L" JSON files):\n" + zip + L"\n\nFolder also at:\n" + packDir)
            : (L"Copied " + std::to_wstring(n) + L" JSON files to:\n" + packDir + L"\n\nZip step failed — share that folder, or zip it yourself."));
        ShellExecuteW(nullptr, L"open", OwnExportsDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return true;
    }
    return false;
}

static void MapEditLoadAll() {
    // already applied during LoadMaps; kept as hook for future reload
}

// ---- --track-selftest <out.txt>: track editing on a synthetic 10-point track (testbed only: writes that folder's pins\customs.track.txt)
static int TrackSelfTest(const std::wstring& out) {
    FILE* f = _wfopen(out.c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0; g_teNoAsk = true;
    auto C = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); };
    g_pinsMap = L"customs"; g_trackOn = true; g_trk.clear(); for (int i = 0; i < 10; i++) { TPt t{(double)i * 10, 0, 0, 0, 1, 1, L"t"}; g_trk.push_back(t); }
    auto segs = [&]() { int n = 0; for (size_t i = 0; i < g_trk.size(); i++) if (i == 0 || g_trk[i].seg != g_trk[i - 1].seg) n++; return n; };
    TrackEditCmd(ID_TE_DEL, 3); C(g_trk.size() == 9 && g_trk[3].x == 40, L"delete point 4 -> 9 points, next point moved up");
    TrackEditCmd(ID_TE_SPLIT, 5); C(segs() == 2 && g_trk[4].seg != g_trk[5].seg, L"split at point 6 -> 2 segments");
    TrackEditCmd(ID_TE_SPLIT, 0); C(segs() == 2, L"split at the first point is ignored");
    TrackEditCmd(ID_TE_JOIN, 5); C(segs() == 1, L"join at point 6 -> 1 segment");
    TrackEditCmd(ID_TE_SPLIT, 6); TrackEditCmd(ID_TE_DELSEG, 7); C(g_trk.size() == 6 && segs() == 1, L"split at 7 then delete that segment -> 6 points");
    TrackUndo(); C(g_trk.size() == 9 && segs() == 2, L"undo restores the deleted segment");
    TrackUndo(); TrackUndo(); TrackUndo(); TrackUndo(); C(g_trk.size() == 10 && segs() == 1, L"undo back to the original 10 points");
    C(!TrackUndo(), L"undo with an empty stack does nothing");
    g_trkMove = 2; C(TrackEditKey(VK_ESCAPE) && g_trkMove == -1, L"Esc cancels a pending move");
    {   // v0.8.0: track-only map (no pins\customs.txt) still auto-clears the track on a new raid
        std::wstring svRaid = g_raid, svManual = g_manual, svLog = g_logMap, svPinsMap = g_pinsMap; bool svClear = g_clearOnRaid;
        std::wstring pd = g_dir + L"\\pins"; CreateDirectoryW(pd.c_str(), nullptr);
        auto wr = [&](const std::wstring& path, const std::string& body) { FILE* o = _wfopen(path.c_str(), L"wb"); if (o) { fwrite(body.data(), 1, body.size(), o); fclose(o); } };
        auto rd = [&](const std::wstring& path) { std::string b; ReadAll(path, b); return b; };
        auto backups = [&]() { int n = 0; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((BackupRootDir() + L"\\*").c_str(), &fd); if (h != INVALID_HANDLE_VALUE) { do { if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.') n++; } while (FindNextFileW(h, &fd)); FindClose(h); } return n; };
        const std::string pts = "1 10.000 0.000 0.000 0.00000 1.00000 t -1.00\n1 20.000 0.000 0.000 0.00000 1.00000 t -1.00\n1 30.000 0.000 0.000 0.00000 1.00000 t -1.00\n";
        auto setup = [&](const std::string& hdr) { DeleteFileW(PinsFile(L"customs").c_str()); wr(TrackFile(L"customs"), hdr + pts); g_pinsMap = L"woods"; g_trk.clear(); };   // force a fresh load from disk
        g_clearOnRaid = true; g_manual = L"auto"; g_logMap = L"customs";
        bool svBackup = g_autoSaveRaid; g_autoSaveRaid = true;
        int svLimit = g_backupLimitGb; bool svLimitAuto = g_backupLimitAuto; g_backupLimitGb = 50; g_backupLimitAuto = false;
        // a) same raid -> kept
        g_raid = L"raidB"; setup("raid=raidB\n"); LoadPins(L"customs");
        C(g_trk.size() == 3 && g_trkRaid == L"raidB", L"track-only, same raid: track kept (" + std::to_wstring(g_trk.size()) + L" points, raid '" + g_trkRaid + L"')");
        // b) older track file without raid= header, new raid -> backed up and cleared
        g_raid = L"raidC"; setup(""); int b0 = backups(); LoadPins(L"customs");
        std::string tf = rd(TrackFile(L"customs"));
        C(g_trk.empty() && backups() == b0 + 1 && tf.find("raid=raidC") != std::string::npos, L"track-only, old track file without raid=, new raid: backed up and cleared (" + std::to_wstring(g_trk.size()) + L" points, backups +" + std::to_wstring(backups() - b0) + L")");
        // c) track header from an older raid -> cleared; new points in the new raid survive a reload
        g_raid = L"raidD"; setup("raid=raidC\n"); b0 = backups(); LoadPins(L"customs");
        bool cleared = g_trk.empty() && backups() == b0 + 1;
        g_trk.push_back(TPt{50, 0, 0, 0, 1, 1, L"n1"}); g_trk.push_back(TPt{60, 0, 0, 0, 1, 1, L"n2"}); SaveTrack();
        g_pinsMap = L"woods"; g_trk.clear(); LoadPins(L"customs");
        C(cleared && g_trk.size() == 2 && g_trkRaid == L"raidD", L"track-only, older raid header: cleared + backed up; new points kept on reload in the same raid (" + std::to_wstring(g_trk.size()) + L" points)");
        // older reader safety: header line is not parsed as a point
        DeleteFileW(TrackFile(L"customs").c_str()); DeleteFileW(PinsFile(L"customs").c_str());
        g_autoSaveRaid = svBackup; g_backupLimitGb = svLimit; g_backupLimitAuto = svLimitAuto;
        g_raid = svRaid; g_manual = svManual; g_logMap = svLog; g_pinsMap = svPinsMap; g_clearOnRaid = svClear; g_trk.clear(); g_pins.clear(); }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } g_teNoAsk = false; return fails ? 1 : 0; }
