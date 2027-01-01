
// ================================================================ v0.6.6 window placement + Multiplayer button
// The map window is a borderless popup that MMQ positions itself (g_X, g_Y). Until 0.6.5 the saved position was used as is, so after a monitor
// was removed / re-arranged (virtual monitors, sleep, a different 5K2K / portrait layout) the window could sit outside every monitor with
// its title strip unreachable. All monitor maths is in physical pixels (the process is Per-Monitor-V2 aware).
// WinFitCore is pure (a list of work areas in, a rectangle out) so --win-selftest can check it with any monitor layout.
static std::vector<RECT> WinWorkAreas() {
    std::vector<RECT> v;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hm, HDC, LPRECT, LPARAM lp) -> BOOL { MONITORINFO mi = {sizeof mi}; if (GetMonitorInfoW(hm, &mi)) ((std::vector<RECT>*)lp)->push_back(mi.rcWork); return TRUE; }, (LPARAM)&v);
    if (v.empty()) { RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); v.push_back(wa); }
    return v;
}
static RECT WinPrimaryWork() {
    MONITORINFO mi = {sizeof mi}; if (GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi)) return mi.rcWork;
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); return wa; }
static long long WinOverlap(const RECT& a, const RECT& b) { long long w = std::min(a.right, b.right) - (long long)std::max(a.left, b.left), h = std::min(a.bottom, b.bottom) - (long long)std::max(a.top, b.top); return (w > 0 && h > 0) ? w * h : 0; }
static RECT WinPickWork(const RECT& r, const std::vector<RECT>& ws, const POINT* pref) {   // the monitor the window belongs on
    if (pref) { for (auto& w : ws) if (pref->x >= w.left && pref->x < w.right && pref->y >= w.top && pref->y < w.bottom) return w; }
    long long best = 0; const RECT* bw = nullptr; for (auto& w : ws) { long long o = WinOverlap(r, w); if (o > best) { best = o; bw = &w; } }
    if (bw) return *bw;
    double cx = (r.left + r.right) / 2.0, cy = (r.top + r.bottom) / 2.0, bd = 1e30; bw = &ws[0];   // no overlap at all: nearest work area
    for (auto& w : ws) { double dx = cx < w.left ? w.left - cx : cx > w.right ? cx - w.right : 0, dy = cy < w.top ? w.top - cy : cy > w.bottom ? cy - w.bottom : 0; double d = dx * dx + dy * dy; if (d < bd) { bd = d; bw = &w; } }
    return *bw; }
// Fit x,y,w,h fully inside one work area (shrinks w / h only when larger than the work area).
static void WinFitCore(int& x, int& y, int& w, int& h, int minW, int minH, const std::vector<RECT>& ws, const POINT* pref, RECT* waOut = nullptr) {
    RECT r = {x, y, x + w, y + h}; RECT wa = WinPickWork(r, ws, pref); int aw = wa.right - wa.left, ah = wa.bottom - wa.top;
    (void)minW; (void)minH; if (w > aw) w = aw; if (h > ah) h = ah;   // larger than the work area: shrink to it
    x = std::clamp(x, (int)wa.left, (int)(wa.right - w)); y = std::clamp(y, (int)wa.top, (int)(wa.bottom - h)); if (waOut) *waOut = wa; }
// Can the title strip still be grabbed? (>= 100 px wide and fully tall inside some work area)
static bool WinHeaderReachable(int x, int y, int w, int headH, const std::vector<RECT>& ws) {
    RECT hs = {x, y, x + w, y + headH}; for (auto& a : ws) { int iw = std::min(hs.right, a.right) - std::max(hs.left, a.left), ih = std::min(hs.bottom, a.bottom) - std::max(hs.top, a.top); if (iw >= std::min(100, w) && ih >= headH - 2) return true; } return false; }

static bool WinClampMain(const wchar_t* why, bool atCursor, bool doPresent) {
    if (!g_hwnd || g_full || g_ig) return false;
    MapDef* m = FindMap(CurMap()); auto ws = WinWorkAreas(); POINT cp = {0, 0}; GetCursorPos(&cp);
    if (g_X == -1 && g_Y == -1) { RECT p = WinPrimaryWork(); g_X = p.right - (g_collapsed ? COLLAPSED_W : g_W) - 20; g_Y = p.top + 40; }   // first start: top-right of the primary monitor's work area
    int W = g_collapsed ? COLLAPSED_W : g_W, H = FrameHeight(m); int x = g_X, y = g_Y, w = W, h = H; RECT wa;
    WinFitCore(x, y, w, h, g_collapsed ? W : 480, g_collapsed ? H : 260, ws, atCursor ? &cp : nullptr, &wa);
    if (!g_collapsed) { if (w != W) g_W = w; if (h != H) g_H = h; int H2 = FrameHeight(m); if (H2 != h) { h = H2; y = std::clamp(y, (int)wa.top, std::max((int)wa.top, (int)(wa.bottom - h))); } }
    bool ch = x != g_X || y != g_Y || w != W || h != H;
    if (ch) { Log(L"window placement (%ls): %dx%d at %d,%d was outside the monitor work area %ld,%ld-%ld,%ld -> %dx%d at %d,%d", why, W, H, g_X, g_Y, wa.left, wa.top, wa.right, wa.bottom, w, h, x, y);
        g_X = x; g_Y = y; IniSet(L"overlay", L"x", std::to_wstring(g_X)); IniSet(L"overlay", L"y", std::to_wstring(g_Y)); if (doPresent) Present(); }
    return ch; }
// While dragging (WM_MOVING): the title strip can never leave the work area of the monitor the cursor is on (soft limit; the full fit happens on drop).
static void WinSoftClamp(RECT* r) {
    POINT cp; GetCursorPos(&cp); auto ws = WinWorkAreas(); RECT wa = WinPickWork(*r, ws, &cp); int w = r->right - r->left, h = r->bottom - r->top;
    int x = std::clamp((int)r->left, (int)wa.left - (w - 120), (int)wa.right - 120), y = std::clamp((int)r->top, (int)wa.top, std::max((int)wa.top, (int)wa.bottom - 40));
    r->left = x; r->top = y; r->right = x + w; r->bottom = y + h; }
static void WinClampMini() {
    if (!g_miniHwnd) return; int W = g_mW, H = MiniTotalH(); if (g_mX == -1 && g_mY == -1) return;
    auto ws = WinWorkAreas(); int x = g_mX, y = g_mY, w = W, h = H;
    if (g_mShape == 4) {   // Rectangle overlay may sit anywhere on the physical screen, including the very bottom.
        std::vector<RECT> full;
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hm, HDC, LPRECT, LPARAM lp) -> BOOL {
            MONITORINFO mi = {sizeof mi}; if (GetMonitorInfoW(hm, &mi)) ((std::vector<RECT>*)lp)->push_back(mi.rcMonitor); return TRUE;
        }, (LPARAM)&full);
        if (!full.empty()) ws.swap(full);
    }
    WinFitCore(x, y, w, h, W, H, ws, nullptr);
    if (g_mShape == 4 && (w != W || h != H)) {
        g_mW = std::max(120, w);
        g_mH = std::max(120, h - (g_mInfoOn ? MINFO_H : 0));
        IniSet(L"mini", L"w", std::to_wstring(g_mW)); IniSet(L"mini", L"h", std::to_wstring(g_mH));
        if (IsWindowVisible(g_miniHwnd)) PresentMini();
    }   // the HUD keeps its size (w / h are only shrunk on screens smaller than the HUD)
    if (x != g_mX || y != g_mY) { Log(L"mini HUD placement: %d,%d was outside the monitors -> %d,%d", g_mX, g_mY, x, y); g_mX = x; g_mY = y; IniSet(L"mini", L"x", std::to_wstring(g_mX)); IniSet(L"mini", L"y", std::to_wstring(g_mY)); if (IsWindowVisible(g_miniHwnd)) PresentMini(); } }
static void WinResetPos() {   // tray > Reset window position
    if (!g_hwnd) return; if (g_ig) IngameSet(false, L"reset window position"); if (g_full) SetFull(false);
    if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
    RECT p = WinPrimaryWork(); MapDef* m = FindMap(CurMap()); int W = g_collapsed ? COLLAPSED_W : g_W, H = FrameHeight(m); int aw = p.right - p.left, ah = p.bottom - p.top;
    if (!g_collapsed) { if (W > aw) { g_W = std::max(aw, 100); W = g_W; } H = FrameHeight(m); if (H > ah) { g_H = ah; H = FrameHeight(m); } }
    g_X = p.left + (aw - W) / 2; g_Y = p.top + (ah - H) / 2; if (g_X < p.left) g_X = p.left; if (g_Y < p.top) g_Y = p.top;
    IniSet(L"overlay", L"x", std::to_wstring(g_X)); IniSet(L"overlay", L"y", std::to_wstring(g_Y)); g_visible = true;
    Log(L"reset window position: %dx%d at %d,%d (centre of the primary monitor work area %ld,%ld-%ld,%ld)", W, H, g_X, g_Y, p.left, p.top, p.right, p.bottom);
    WinClampMini(); Present(); ShowWindow(g_hwnd, SW_SHOWNOACTIVATE); ApplyZ(); Notice(L"Window moved to the centre of the primary monitor"); Present(); }
static void WinOnDisplayChange() {   // monitors added / removed / re-arranged / resolution or scale changed (debounced timer 31)
    Log(L"display change: %d monitor(s)", (int)WinWorkAreas().size());
    if (g_full && !g_ig) { bool nf = g_numFull; g_numFull = false; SetFull(false); g_numFull = nf; SetFull(true); }   // re-target the full-screen monitor (SetFull(false) already fits the windowed geometry)
    else if (!g_ig && !IsIconic(g_hwnd)) WinClampMain(L"display change", false, true);
    WinClampMini(); }
static void WinFitMainToMonitor(POINT pref) {   // keep the windowed map on the monitor that contains pref
    if (!g_hwnd || g_full || g_ig) return;
    MapDef* m = FindMap(CurMap()); auto ws = WinWorkAreas();
    int W = g_collapsed ? COLLAPSED_W : g_W, H = FrameHeight(m); int x = g_X, y = g_Y, w = W, h = H;
    WinFitCore(x, y, w, h, g_collapsed ? W : 480, g_collapsed ? H : 260, ws, &pref);
    if (!g_collapsed) { if (w != W) g_W = w; if (h != H) g_H = h; }
    if (x != g_X || y != g_Y) { g_X = x; g_Y = y; IniSet(L"overlay", L"x", std::to_wstring(g_X)); IniSet(L"overlay", L"y", std::to_wstring(g_Y)); }
}
static void WinAdoptHwndPlacement(HWND h) {   // Windows moved / snapped / Win+Shift+Arrow'd the window: keep it, do not let Present snap it back
    if (!h || h != g_hwnd || g_inPresent || g_moving || g_rsz || g_ig || IsIconic(h) || !g_visible) return;
    RECT r; if (!GetWindowRect(h, &r) || r.left <= -30000) return;
    int nw = r.right - r.left, nh = r.bottom - r.top; if (nw < 8 || nh < 8) return;
    if (g_full) {
        MONITORINFO mi = {sizeof mi}; if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) return;
        int X = mi.rcMonitor.left, Y = mi.rcMonitor.top, W = mi.rcMonitor.right - mi.rcMonitor.left, H = mi.rcMonitor.bottom - mi.rcMonitor.top;
        if (g_X == X && g_Y == Y && g_W == W && g_H == H && r.left == X && r.top == Y && nw == W && nh == H) return;
        Log(L"full screen moved to monitor %dx%d at %d,%d (was %dx%d at %d,%d)", W, H, X, Y, g_W, g_H, g_X, g_Y);
        g_X = X; g_Y = Y; g_W = W; g_H = H; MenuScaleUpdate(false); Present(); return;
    }
    bool moved = r.left != g_X || r.top != g_Y;
    bool sized = !g_full && !g_collapsed && (nw != g_curW || nh != g_curH) && g_curW > 0;
    if (!moved && !sized) return;
    g_X = r.left; g_Y = r.top;
    if (sized) { g_W = nw; g_H = nh; IniSet(L"overlay", L"width", std::to_wstring(g_W)); IniSet(L"overlay", L"height", std::to_wstring(g_H)); }
    MenuScaleUpdate(false);
    WinClampMain(L"system move", false, false);
    IniSet(L"overlay", L"x", std::to_wstring(g_X)); IniSet(L"overlay", L"y", std::to_wstring(g_Y));
    Log(L"window adopted system placement: %dx%d at %d,%d", g_collapsed ? COLLAPSED_W : g_W, FrameHeight(FindMap(CurMap())), g_X, g_Y);
    Present();
}
static bool WinRectOk(const RECT* r) { return r && r->right - r->left >= 8 && r->bottom - r->top >= 8 && r->left > -30000 && r->top > -30000; }
static RECT WinDpiPickMonitor(const RECT& suggested, const std::vector<RECT>& mons) {
    long long best = 0; const RECT* hit = nullptr;
    for (auto& m : mons) { long long o = WinOverlap(suggested, m); if (o > best) { best = o; hit = &m; } }
    if (hit) return *hit;
    if (mons.empty()) return suggested;
    double cx = (suggested.left + suggested.right) / 2.0, cy = (suggested.top + suggested.bottom) / 2.0, bd = 1e30; const RECT* closest = &mons[0];
    for (auto& m : mons) { double dx = cx < m.left ? m.left - cx : cx > m.right ? cx - m.right : 0, dy = cy < m.top ? m.top - cy : cy > m.bottom ? cy - m.bottom : 0; double d = dx * dx + dy * dy; if (d < bd) { bd = d; closest = &m; } }
    return *closest;
}
static RECT WinDpiAdoptRect(const RECT& suggested, bool full) {   // WM_DPICHANGED: use the suggested rect / its monitor, never the stale old-monitor rect
    if (!full) return suggested;
    MONITORINFO mi = {sizeof mi}; RECT out = suggested;
    if (GetMonitorInfoW(MonitorFromRect(&suggested, MONITOR_DEFAULTTONEAREST), &mi)) out = mi.rcMonitor;
    return out;
}
static void WinApplyDpiChanged(HWND h, const RECT* prc) {
    if (!h || h != g_hwnd || g_ig || g_rsz || IsIconic(h) || !g_visible) return;
    if (!WinRectOk(prc)) { WinAdoptHwndPlacement(h); return; }
    if (g_full) {
        RECT mon = WinDpiAdoptRect(*prc, true);
        int X = mon.left, Y = mon.top, W = mon.right - mon.left, H = mon.bottom - mon.top;
        g_X = X; g_Y = Y; g_W = W; g_H = H;
        SetWindowPos(h, nullptr, X, Y, W, H, SWP_NOZORDER | SWP_NOACTIVATE);
        MenuScaleUpdate(false); Present();
        Log(L"dpi change: full screen adopted monitor %dx%d at %d,%d", W, H, X, Y); return;
    }
    g_X = prc->left; g_Y = prc->top;
    if (!g_collapsed) { g_W = prc->right - prc->left; g_H = prc->bottom - prc->top; }
    int W = g_collapsed ? COLLAPSED_W : g_W, H = g_collapsed ? FrameHeight(FindMap(CurMap())) : g_H;
    SetWindowPos(h, nullptr, g_X, g_Y, W, H, SWP_NOZORDER | SWP_NOACTIVATE);
    MenuScaleUpdate(false);
    IniSet(L"overlay", L"x", std::to_wstring(g_X)); IniSet(L"overlay", L"y", std::to_wstring(g_Y));
    if (!g_collapsed) { IniSet(L"overlay", L"width", std::to_wstring(g_W)); IniSet(L"overlay", L"height", std::to_wstring(g_H)); }
    Log(L"dpi change: window adopted suggested rect %dx%d at %d,%d", W, H, g_X, g_Y);
    Present();
}
static void WinApplyMiniDpiChanged(HWND h, const RECT* prc) {
    if (!h || h != g_miniHwnd) return;
    if (!WinRectOk(prc)) { WinAdoptMiniPlacement(h); return; }
    g_mX = prc->left; g_mY = prc->top;
    SetWindowPos(h, nullptr, g_mX, g_mY, g_mW, g_mH, SWP_NOZORDER | SWP_NOACTIVATE);
    SaveMini(); if (IsWindowVisible(h)) PresentMini();
}
static void WinAdoptMiniPlacement(HWND h) {
    if (!h || h != g_miniHwnd || g_inPresent || g_mDrag || g_mRsz) return;
    RECT r; if (!GetWindowRect(h, &r) || r.left <= -30000) return;
    if (r.left == g_mX && r.top == g_mY) return;
    g_mX = r.left; g_mY = r.top; WinClampMini(); SaveMini(); if (IsWindowVisible(h)) PresentMini();
}
static void WinKeepTick() {   // every 4 s: if the title strip became unreachable for any reason, bring the window back
    if (!g_hwnd || g_full || g_ig || g_moving || g_rsz || IsIconic(g_hwnd) || !g_visible) return;
    int W = g_collapsed ? COLLAPSED_W : g_W; if (g_X == -1 && g_Y == -1) return;
    if (!WinHeaderReachable(g_X, g_Y, W, g_collapsed ? 26 : HEAD, WinWorkAreas())) WinClampMain(L"title strip was unreachable", false, true); }
static std::wstring WinTitleText() { std::wstring t = L"Mini Map Quest " MMQ_VER;   // no room code in the title (it can show in captures)
    if (g_mp.joined) { int s = g_mp.State(); if (s == 2) { int n = g_mp.Online(); t += L" - room online, " + std::to_wstring(n) + (n == 1 ? L" friend" : L" friends"); } else t += s == 1 ? L" - room connecting" : L" - room offline"; }
    return t; }
static void WinUpdateTitle() { static std::wstring last; if (!g_hwnd) return; std::wstring t = WinTitleText(); if (t != last) { last = t; SetWindowTextW(g_hwnd, t.c_str()); } }
// The Multiplayer button opens an in-window panel (g_menu == 9, drawn with the other popups). It used to call TrackPopupMenu
// from WM_LBUTTONDOWN without SetForegroundWindow, so Windows dismissed that system menu on the same click.

// ---- --win-selftest <outdir>: placement maths with a real multi-monitor layout (and some nasty ones)
static int WinSelfTest(const std::wstring& dir) {
    QMkDirs(dir); FILE* f = _wfopen((dir + L"\\win_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& t) { checks++; if (!ok) fails++; if (f) { fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", t.c_str()); fflush(f); } };
    // a real multi-monitor PC (physical px): 5K2K primary 150% (work 0,0-5120,2088), portrait 1440x2560 at -1440,-201, two 1920x1080 at x=5120
    std::vector<RECT> L = {{0, 0, 5120, 2088}, {-1440, -201, 0, 2359}, {5120, 1068, 7040, 2148}, {5120, -14, 7040, 1066}};
    auto fit = [&](int x, int y, int w, int h, const POINT* pref, RECT* wa = nullptr) { WinFitCore(x, y, w, h, 480, 260, L, pref, wa); return std::vector<int>{x, y, w, h}; };
    auto S = [](std::vector<int> v) { wchar_t b[100]; swprintf(b, 100, L"%dx%d at %d,%d", v[2], v[3], v[0], v[1]); return std::wstring(b); };
    auto v = fit(2726, -487, 1783, 1109, nullptr); C(v == std::vector<int>{2726, 0, 1783, 1109}, L"the saved 2726,-487 (monitor gone) comes back on the 5K2K, title at the top: " + S(v));
    v = fit(300, 400, 1783, 1109, nullptr); C(v == std::vector<int>{300, 400, 1783, 1109}, L"a window already inside a monitor is untouched: " + S(v));
    v = fit(-1000, -500, 1476, 754, nullptr); C(v[0] == -1440 && v[1] == -201 && v[2] == 1440, L"left portrait monitor: width shrinks to 1440, moves to its top-left: " + S(v));
    v = fit(7000, 3000, 760, 400, nullptr); C(v == std::vector<int>{6280, 1748, 760, 400}, L"far outside bottom-right -> nearest monitor (1920x1080 lower right), fully inside: " + S(v));
    v = fit(20000, 20000, 760, 400, nullptr); C(v[0] + v[2] <= 7040 && v[1] + v[3] <= 2148 && v[0] >= 5120, L"absurd saved position -> a monitor, fully inside: " + S(v));
    v = fit(-32000, -32000, 760, 400, nullptr); C(v[0] >= -1440 && v[1] >= -201 && v[0] + v[2] <= 7040, L"minimised-style -32000,-32000 -> on a monitor: " + S(v));
    v = fit(5000, 100, 1783, 1109, nullptr); C(v[0] >= 5120 || v[0] + v[2] <= 5120, L"straddling two monitors -> fully on the one with the bigger share: " + S(v));
    POINT c1 = {6000, 500}; v = fit(5000, 100, 1783, 1109, &c1); C(v[0] >= 5120 && v[1] == -14 && v[3] == 1080, L"dropped with the cursor on the upper 1080p: window goes there and shrinks to the 1080 work height: " + S(v));
    POINT c2 = {-500, 800}; v = fit(100, 100, 1783, 1109, &c2); C(v[0] == -1440 && v[2] == 1440, L"cursor on the portrait monitor -> it lands there: " + S(v));
    std::vector<RECT> one = {{0, 0, 1920, 1040}}; int x = 2726, y = -487, w = 1783, h = 1109; WinFitCore(x, y, w, h, 480, 260, one, nullptr); C(x == 137 && y == 0 && h == 1040, L"only one 1080p monitor left (others unplugged): window shrinks to the work area and sits on it: " + std::to_wstring(x) + L"," + std::to_wstring(y) + L" " + std::to_wstring(w) + L"x" + std::to_wstring(h));
    std::vector<RECT> tiny = {{0, 0, 400, 300}}; x = 50; y = 50; w = 760; h = 500; WinFitCore(x, y, w, h, 480, 260, tiny, nullptr); C(x == 0 && y == 0 && w == 400 && h == 300, L"work area smaller than the minimum size: fits the work area anyway");
    C(!WinHeaderReachable(2726, -487, 1783, 22, L), L"header at y=-487 is NOT reachable (the reported bug)"); C(WinHeaderReachable(2726, 0, 1783, 22, L), L"header at y=0 is reachable");
    C(!WinHeaderReachable(-3000, 100, 800, 22, L), L"header left of every monitor is not reachable"); C(WinHeaderReachable(-1500, 100, 800, 22, L), L"header mostly on the left monitor is reachable");
    C(WinHeaderReachable(5000, 100, 1783, 22, L), L"straddling the boundary keeps the header reachable (no forced snap while it can be grabbed)");
    C(!WinHeaderReachable(100, 2080, 800, 22, L), L"header cut off by the bottom of the work area is not reachable");
    // live monitors of this PC: every clamp result is inside some work area
    auto live = WinWorkAreas(); bool allIn = true; int n = 0; for (int tx : {-20000, -3000, 0, 2500, 6000, 20000}) for (int ty : {-20000, -600, 0, 900, 3000, 20000}) { int a = tx, b = ty, cw = 1200, ch = 700; WinFitCore(a, b, cw, ch, 480, 260, live, nullptr); n++; bool in = false; for (auto& wa : live) if (a >= wa.left && b >= wa.top && a + cw <= wa.right && b + ch <= wa.bottom) in = true; if (!in) allIn = false; }
    wchar_t lb[200]; swprintf(lb, 200, L"this PC: %d monitor work area(s); %d random saved positions all end fully inside one", (int)live.size(), n); C(allIn, lb);
    { RECT a = {-5000, -900, -4000, -200}; WinSoftClamp(&a); C(a.right - a.left == 1000 && a.bottom - a.top == 700, L"soft clamp keeps the size"); }
    {   // top-right chrome order and Numpad Lock label (hit-testing uses the same Buttons() rects)
        bool oldCol = g_collapsed; g_collapsed = false; int oldW = g_curW, oldH = g_curH;
        auto checkBar = [&](int W, int H) {
            g_curW = W; g_curH = H; auto bs = Buttons(W, H, nullptr); const Btn* lock = nullptr, *mini = nullptr, *help = nullptr, *mn = nullptr, *full = nullptr, *ex = nullptr;
            for (auto& b : bs) { if (b.id == B_NLOCK) lock = &b; else if (b.id == B_MINI) mini = &b; else if (b.id == B_HELP) help = &b; else if (b.id == B_MIN) mn = &b; else if (b.id == B_FULL) full = &b; else if (b.id == B_EXIT) ex = &b; }
            bool have = lock && mini && help && mn && full && ex;
            C(have, L"top bar has Numpad Lock, Mini, ?, minimise, Full Screen and exit at " + std::to_wstring(W) + L"x" + std::to_wstring(H));
            if (!have) return;
            C(lock->label == L"Numpad Lock", L"lock button label is Numpad Lock");
            C(lock->r.Width >= 108.f, L"Numpad Lock button is wide enough for the icon and label (" + std::to_wstring((int)lock->r.Width) + L" px)");
            C(lock->r.X < mini->r.X && mini->r.X < help->r.X && help->r.X < mn->r.X && mn->r.X < full->r.X && full->r.X < ex->r.X,
                L"top-right order is Numpad Lock, Mini, ?, minimise, Full Screen, exit");
            C(ex->r.GetRight() <= (float)W - 4.f && lock->r.X >= 8.f, L"top-right buttons stay inside the title strip");
            auto hit = [&](const Btn* b) { return HitButton((int)(b->r.X + b->r.Width / 2), (int)(b->r.Y + b->r.Height / 2)) == b->id; };
            C(hit(lock) && hit(mini) && hit(help) && hit(mn) && hit(full) && hit(ex), L"each top-right button hit-tests to its own id");
            const Btn* quests = nullptr, *find = nullptr, *sos = nullptr, *loot = nullptr;
            for (auto& b : bs) { if (b.id == B_QUESTS) quests = &b; else if (b.id == B_FIND) find = &b; else if (b.id == B_SOS) sos = &b; else if (b.id == B_LOOT) loot = &b; }
            C(quests && find && sos && loot && quests->r.X < find->r.X && find->r.X < sos->r.X && sos->r.GetRight() <= (float)W - 6.f && loot->r.GetRight() < quests->r.X,
                L"Quests, Find and SOS sit on the bottom-right, SOS at the far right");
        };
        checkBar(1100, 400); checkBar(760, 260); checkBar(1920, 400);
        g_collapsed = oldCol; g_curW = oldW; g_curH = oldH; }
    {   // keyboard Num Lock indicator: simulated states only; never changes the keyboard
        bool oldCol = g_collapsed, oldLock = g_keysLocked, oldHelp = g_helpOn, oldFind = g_findOn;
        int oldHover = g_hover, oldMenu = g_menu, oldCache = g_numLockCached, oldTest = g_numLockTestKey;
        SHORT actual = GetKeyState(VK_NUMLOCK);
        g_collapsed = false; g_helpOn = false; g_findOn = false; g_menu = 0; g_hover = 0;
        C(NumLockOff(0) && NumLockOff((SHORT)0x8000) && !NumLockOff(1) && !NumLockOff((SHORT)0x8001),
          L"keyboard Num Lock indicator reads the toggle bit, including when the key is held down");
        int state = -1; int changes = 0;
        for (SHORT key : {(SHORT)1, (SHORT)1, (SHORT)0, (SHORT)0, (SHORT)1, (SHORT)1}) if (NumLockApply(state, key)) changes++;
        C(changes == 3 && state == 0, L"keyboard Num Lock indicator changes only when the toggle state changes");

        for (int locked = 0; locked < 2; locked++) {
            g_keysLocked = locked != 0;
            g_numLockTestKey = 1; g_numLockCached = -1; auto on = Buttons(1100, 400, nullptr);
            Bitmap bon(1100, 400, PixelFormat32bppARGB); Render(bon, 1100, 400, nullptr, {});
            g_numLockTestKey = 0; NumLockApply(g_numLockCached, NumLockRead()); auto off = Buttons(1100, 400, nullptr);
            Bitmap boff(1100, 400, PixelFormat32bppARGB); Render(boff, 1100, 400, nullptr, {});
            bool same = on.size() == off.size(); const Btn* lon = nullptr; const Btn* loff = nullptr;
            for (size_t i = 0; i < on.size() && same; i++) {
                same = on[i].id == off[i].id && on[i].r.Equals(off[i].r) && on[i].label == off[i].label && on[i].lit == off[i].lit;
                if (on[i].id == B_NLOCK) { lon = &on[i]; loff = &off[i]; }
                else if (on[i].tip != off[i].tip) same = false;
            }
            std::wstring suffix = locked ? L" (MMQ Numpad Lock on)" : L" (MMQ Numpad Lock off)";
            C(same && lon && loff, L"keyboard Num Lock indicator preserves button layout and other tooltips" + suffix);
            if (!lon || !loff) continue;
            int px = (int)lon->r.X + 2, py = (int)lon->r.Y + 2;
            Color con, coff, restored; bon.GetPixel(px, py, &con); boff.GetPixel(px, py, &coff);
            C(coff.GetR() > coff.GetG() + 25 && coff.GetR() > coff.GetB() + 25, L"keyboard Num Lock OFF draws a red Numpad Lock button" + suffix);
            Color normal = locked ? Color(255, (BYTE)(255 * 0.30), (BYTE)(196 * 0.30), (BYTE)(90 * 0.30)) : Color(255, 36, 38, 42);
            C(con.GetR() == normal.GetR() && con.GetG() == normal.GetG() && con.GetB() == normal.GetB(), L"keyboard Num Lock ON keeps the normal Numpad Lock button" + suffix);
            C(loff->tip.find(NUMLOCK_WARNING) == 0 && loff->tip.find(lon->tip) != std::wstring::npos && lon->tip.find(NUMLOCK_WARNING) == std::wstring::npos,
              L"keyboard Num Lock warning tooltip appears only when Num Lock is OFF" + suffix);
            bool others = true;
            for (int y = 0; y < HEAD; y++) for (int x = 0; x < 1100; x++) {
                if (x >= (int)floor(lon->r.X) - 2 && x <= (int)ceil(lon->r.GetRight()) + 2) continue;
                Color c1, c2; bon.GetPixel(x, y, &c1); boff.GetPixel(x, y, &c2);
                if (c1.GetValue() != c2.GetValue()) others = false;
            }
            C(others, L"keyboard Num Lock indicator does not change the rest of the top bar" + suffix);

            if (!locked) {
                C(SavePng(boff, dir + L"\\numlock_off.png") && SavePng(bon, dir + L"\\numlock_on.png"), L"keyboard Num Lock preview images saved");
                g_hover = B_NLOCK;
                Bitmap tipoff(1100, 400, PixelFormat32bppARGB), tipon(1100, 400, PixelFormat32bppARGB);
                Bitmap ntip(480, 300, PixelFormat32bppARGB);
                Render(tipoff, 1100, 400, nullptr, {});
                Render(ntip, 480, 300, nullptr, {});
                SavePng(tipoff, dir + L"\\numlock_off_tooltip.png");
                SavePng(ntip, dir + L"\\numlock_narrow_tooltip.png");
                auto visibleTip = [&](Bitmap& bmp, int W) {
                    int count = 0;
                    for (int y = HEAD; y < HEAD + 20; y++) for (int x = 0; x < W; x++) {
                        Color c; bmp.GetPixel(x, y, &c);
                        if (c.GetR() >= 235 && c.GetG() >= 230 && c.GetB() >= 185 && c.GetB() <= 215) count++;
                    }
                    return count > 100;
                };
                C(visibleTip(tipoff, 1100) && visibleTip(ntip, 480), L"keyboard Num Lock tooltip is visible below the top bar in wide and narrow windows");
                g_numLockTestKey = 1; NumLockApply(g_numLockCached, NumLockRead());
                Render(tipon, 1100, 400, nullptr, {}); SavePng(tipon, dir + L"\\numlock_on_tooltip.png");
                g_hover = 0;
            }
            g_numLockTestKey = 1; NumLockApply(g_numLockCached, NumLockRead());
            Bitmap back(1100, 400, PixelFormat32bppARGB); Render(back, 1100, 400, nullptr, {}); back.GetPixel(px, py, &restored);
            C(restored.GetValue() == con.GetValue(), L"turning keyboard Num Lock back ON restores the normal button" + suffix);
        }
        g_numLockTestKey = -1; g_numLockCached = -1;
        SHORT after = GetKeyState(VK_NUMLOCK);
        C(NumLockWarning() == NumLockOff(after) || NumLockOff(actual) != NumLockOff(after), L"keyboard Num Lock indicator reads the actual Windows state");
        g_collapsed = oldCol; g_keysLocked = oldLock; g_helpOn = oldHelp; g_findOn = oldFind;
        g_hover = oldHover; g_menu = oldMenu; g_numLockCached = oldCache; g_numLockTestKey = oldTest;
    }
    {   // WM_DPICHANGED must follow the suggested rect onto the new monitor, not the stale old-monitor rect
        RECT oldMon = {0, 0, 5120, 2088}, newMon = {5120, -14, 7040, 1066};
        RECT stale = {2726, 200, 2726 + 1783, 200 + 1109};   // still on the 5K2K
        RECT suggested = {5300, 40, 5300 + 1280, 40 + 800};  // Windows suggested the 1080p monitor
        RECT adopted = WinDpiAdoptRect(suggested, false);
        C(adopted.left == suggested.left && adopted.top == suggested.top && adopted.left >= newMon.left && adopted.left < newMon.right,
            L"windowed DPI change adopts the suggested rect on the new monitor");
        C(!(adopted.left == stale.left && adopted.top == stale.top), L"windowed DPI change does not keep the stale old-monitor rect");
        RECT fullSug = {5300, 40, 6580, 840};
        RECT fullAd = WinDpiPickMonitor(fullSug, {oldMon, newMon});
        C(fullAd.left == newMon.left && fullAd.top == newMon.top && fullAd.right == newMon.right && fullAd.bottom == newMon.bottom,
            L"full-screen DPI change targets the monitor of the suggested rect, not the old monitor");
        RECT staleFull = WinDpiPickMonitor(stale, {oldMon, newMon});
        C(staleFull.left == oldMon.left, L"a stale full-screen rect still on the old monitor is recognised as the old monitor");
    }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 2 : 0; }
