
// ================================================================ v0.6.7 in-app Getting started / Help window
// Opens on every launch unless [help] skip_startup=1. The ? button next to minimise, and Tray > Getting started / Help, always open it.
// A plain resizable window with read-only text: no network, no sounds, nothing is written except [help] in the ini.
static HWND g_helpHwnd = nullptr, g_helpEdit = nullptr, g_helpChk = nullptr, g_helpCopy = nullptr, g_helpClose = nullptr; static HFONT g_helpFont = nullptr; static int g_helpDpi = 96; static bool g_helpRich = false;
enum { HELP_CHK = 9101, HELP_COPY, HELP_CLOSE };
static std::wstring HelpText() {
    std::wstring t; auto L_ = [&](const wchar_t* s) { t += s; t += L"\r\n"; };
#ifdef MMQ_PUBLIC
    const bool pub = true;
#else
    const bool pub = false;
#endif
    L_(L"MINI MAP QUEST " MMQ_VER);
    L_(L"A free, open-source, unofficial map overlay for Escape from Tarkov (Windows). Not affiliated with or endorsed by Battlestate Games.");
    L_(L"Besides the log files and screenshot file names, MMQ checks whether EscapeFromTarkov.exe is running (process list and window position; no handle to the game is opened).");
    L_(L"It reads only the game's log files (to know the map) and the file names of your screenshots (they contain your position). It never touches the game process: no injection, no memory reading, no key or mouse sending. It plays no sounds and changes no audio or Windows settings.");
    L_(L"");
    L_(L"IMPORTANT - SCREENSHOTS: Mini Map Quest has no built-in automatic screenshot feature so anti-cheat never flags the app for sending input or hooking the game. To update your position automatically, use your gaming keyboard or mouse software (such as iCUE) to press your screenshot key, or take screenshots manually with a dedicated hotkey.");
    L_(L"");
    L_(L"1. INSTALL AND FIRST RUN");
    L_(L"- There is no installer. Unzip the release zip into a normal folder you can write to, for example C:\\Users\\<you>\\MiniMapQuest. Do not run it from inside the zip and do not put it in Program Files: MMQ keeps its settings, pins and data next to MiniMapQuest.exe.");
    L_(L"- If you downloaded the zip in a browser or from Discord, right-click the zip > Properties > tick Unblock > OK BEFORE unzipping. This removes the 'downloaded from the internet' mark and avoids extra warnings.");
    L_(L"- FIRST RUN: a privacy notice appears (you can switch multiplayer off for good), and because the map data is not inside the program, MMQ asks: Download (about 320 MB, from the project data page, checked with SHA-256) or Load from file (a MiniMapQuest-mapdata.zip someone shared). Later: tray menu > Import map data from zip / Export map data to zip, or start MiniMapQuest.exe --download-data. By hand: docs\\MAPDATA.md.");
    L_(L"- Double-click MiniMapQuest.exe. The map window opens and a tray icon appears next to the clock (it may be under the ^ arrow). MMQ never starts with Windows by itself; start it each time you want it.");
    L_(L"- The map is picked automatically from the Tarkov log files. If it is wrong, or nothing is detected yet, click the Map button in the bottom strip and choose one.");
    L_(L"- To close it: the X button at the right of the bottom strip, or tray icon > Exit Mini Map Quest.");
    L_(L"");
    L_(L"2. WINDOWS WARNINGS AND CODE SIGNING");
    L_(L"- Official releases from the project's GitHub page are code-signed: free code signing provided by SignPath.io, certificate by SignPath Foundation. Windows shows that name as the publisher. A very new release can still show 'Windows protected your PC' for a while until Windows learns it: More info > Run anyway.");
    L_(L"- Builds you compile yourself, or take from the CI 'artifacts' of a commit, are NOT signed and give the unknown-publisher warning. Smart App Control (Windows 11, Enforce mode) blocks unsigned programs and has no Run anyway button; MMQ never changes that setting.");
    L_(L"- Check a download: PowerShell in the folder:  Get-FileHash .\\MiniMapQuest.exe   and compare with the SHA256 listed on the release page.");
    L_(L"- MMQ does not download or run other programs. Its only network use: the one-time map-data download you approve (section 1), Update quests and Update loot from tarkov.dev when you click them (section 6), and multiplayer after you join a room (section 5).");
    L_(L"");
    L_(pub ? L"3. THE MAP WINDOW" : L"2. THE MAP WINDOW");
    L_(L"- Move it: drag the dark title strip at the top (it shows the version). Resize: drag an edge or corner. Lost or off-screen: tray icon > Reset window position.");
    L_(L"- Mouse wheel zooms; drag the map to pan; click a marker for its info card; right-click the map to add a note or spot.");
    L_(L"- Custom zones: right-click the map > Draw Zone (Polygon)... (click corners, double-click or Enter to finish, Backspace undo) or Draw Zone (Circle)... (click the centre, then the edge, or drag out). Pick a label, style (UNTAR, Landmines, Caution, Custom), floor and opacity. Right-click inside a zone to edit or delete it. Layers > Custom zones (drawn) shows or hides them.");
    L_(L"- Planned routes: right-click the map > Draw Route (Plan)... (click waypoint stops, double-click or Enter to finish, Backspace undo, Esc cancel). Routes stay after a new raid and a restart (routes\\<map>.route.json). Right-click a route to delete it, or Clear planned routes. Ctrl+Z undoes the last route edit. Layers > Planned routes shows or hides them. An external assistant can replace only the zenith objective route in that file; Mini Map Quest reloads it about once a second without taking focus.");
    L_(L"- UNTAR Spawns: Season 2 UNTAR spawn points from tarkov.dev, shown as UN blue badges: P = UNTAR Patrol, Q = UNTAR QRF, S = UNTAR Sniper, G = UNTAR Security. Turn them on or off with Spawns > UNTAR Spawns or Layers > UNTAR Spawns (on by default). Hover a badge for its type and zone. Update loot from tarkov.dev also refreshes them.");
    L_(L"- Loot menu > Add loot found: click the map, type what you found, pick a category (saved on the current floor). Right-click a spot to edit, move or delete it. Reset loot edits restores the shipped loot. In a multiplayer room your loot edits sync with friends (live, and an automatic catch-up when you connect). Back up loot layer / Sync with friend's loot swap a small .mmqloot file for friends who are never online together.");
    L_(L"- Bottom buttons (hover one for a tooltip): Loot, POI, Spawns, Lyr (layers on/off, size, colour), Multiplayer, Map Control (numpad / laptop / custom keys), Zoom, Map, Clear pins, Markers. Quests and Find sit on the bottom-right. Find (or Ctrl+F) opens Find loot, which is coming soon; search is disabled in this version. Top bar, right side: Numpad Lock, Mini, ? (this guide), minimise, Full Screen, exit. Full Screen off = a resizable window. Numpad Lock disables numpad and laptop map keys together. Floor buttons appear on the right edge on maps with several floors.");
    L_(L"- Markers (default Tracks): take a screenshot in Tarkov with your screenshot key (this guide assumes Insert; check Settings > Control). MMQ reads the position from the file name. Tracks extends your route. Pins drops a pin. Off pauses capture. The same menu clears or saves the track, toggles Save raid backups, opens the raid save folder, and has two-click Clear save location / Clear Tarkov screenshot folder (Recycle Bin). Tray > Raid saves shows the folder size and can set a size limit.");
    L_(L"- Raid backups: Map Control > Save raid backups (copies screenshots + tracks; uses disk space) is OFF by default. The same checkbox is in Markers and in the tray > Raid saves ([pins] auto_save_raid). Off = Clear pins, Clear track and new raids still clear as usual, without copying anything to pin_backups. Existing backups stay. Turning it on sets a 50 GB limit that permanently deletes the oldest raid backups; Tray > Raid saves offers Off, 5, 10, 20 or 50 GB. While backups are on, MMQ also deletes the oldest backups when needed to keep 10 GB or 5% of the backup drive free, whichever is larger. If there is still not enough space, it skips the backup and shows a silent notice. The menu shows the effective limit. Raid Recap needs raid backups for new raids."),
    L_(L"- MMQ does not press the screenshot key for you. Doing that from inside the app would send input into Tarkov, and MMQ never does that. Press the key yourself, or use your keyboard or mouse software (iCUE, G HUB, and similar) outside MMQ.");
    L_(L"- Mini HUD (Num*): a small always-on-top map. It draws the same pins and the same route as the main map. Each pin, each friend's marker and the newest point of your route show the player name and a short floor code (Player1 -g, Player1 -2f, Player1 -u). The name is [share] name= in the ini, or You when that is empty. Earlier points where the route changes floor stay short (g, 2f, u). A map with no floors shows the name only. Buttons inside it zoom, pan and lock hard snap (lit while snap is on; pan pauses it until you move or click the lock). Quick Locate, in the Layers panel, highlights the nearest loot container or a teammate. In-game map (Num/): a large map on the Tarkov monitor, Esc closes it.");
    L_(L"- OBS mode is on by default: plain windows that OBS Window Capture can see. Tray > OBS mode turns it off. Window opacity in the ini applies only while OBS mode is off.");
    L_(L"- F1 (with the map window focused) shows a one-page overview of every button and key.");
    L_(L"");
    L_(pub ? L"4. HOTKEYS" : L"3. HOTKEYS");
    L_(L"The Map Control button (bottom bar, next to Multiplayer) picks one scheme. Only that scheme is active.");
    L_(L"Numpad is the default and is unchanged. Choosing Laptop turns the numpad keys off until you switch back.");
    L_(L"");
    L_(L"NUMPAD (NumLock must be ON)");
    L_(L"  Num+ / Num-        zoom in / out");
    L_(L"  Num8 Num2 Num4 Num6   pan up / down / left / right");
    L_(L"  Num9 / Num3        floor up / down (maps with several floors)");
    L_(L"  Num5               info: walk the nearest valuables, keys, caches (double-tap = next category)");
    L_(L"  Num0               recentre on your newest pin");
    L_(L"  Num*               mini HUD on / off");
    L_(L"  Num/               in-game map on the Tarkov monitor (Esc closes)");
    L_(L"  Ctrl+Num/          cycle mini HUD / full screen / windowed");
    L_(L"");
    L_(L"LAPTOP (arrow keys; a little slower than the numpad)");
    L_(L"  Up Down Left Right    pan. First step is 10% of the view, then 4% while held, at least 120 ms apart");
    L_(L"  Ctrl+Up / Ctrl+Down   zoom in / out (260 ms between steps; numpad is 180 ms)");
    L_(L"  Home / End            floor up / down (300 ms; numpad is 220 ms)");
    L_(L"  Ctrl+Right            nearby loot info (next spot; double-tap = next category)");
    L_(L"  Ctrl+Left             recentre on your newest pin");
    L_(L"  Ctrl+Home             mini HUD on / off");
    L_(L"  Ctrl+End              in-game map (Esc closes)");
    L_(L"  Ctrl+Page Down        cycle mini HUD / full screen / windowed");
    L_(L"Page Up and Page Down alone are left for Tarkov's scope zeroing. Alt and Shift are not used.");
    L_(L"These keys are taken while a map view is shown, the same way the numpad keys are.");
    L_(L"");
    L_(L"CUSTOM");
    L_(L"In Map Control, choose Custom, click a binding, then press the key or combo you want (Esc cancels, Backspace clears).");
    L_(L"Saved in MiniMapQuest.ini under [custom]. Reset custom keys puts the numpad defaults back. Exit MMQ before editing the file by hand.");
    L_(L"");
    L_(L"  F1                 help overview (map window focused)");
    L_(L"  Ctrl+Z             undo your last track edit or team edit");
    L_(L"The same popup also toggles the mini HUD, the in-game map, sync zoom, full screen and Numpad Lock. The Mini button on the top bar is the same mini HUD switch.");
    L_(L"");
    L_(pub ? L"5. MULTIPLAYER: CREATE OR JOIN A ROOM, STEP BY STEP" : L"4. MULTIPLAYER: CREATE OR JOIN A ROOM, STEP BY STEP");
    L_(L"Everyone in the room needs Mini Map Quest (the same or a newer version) and a normal internet connection. No account, no port forwarding.");
    L_(L"To START a room (one person):");
    L_(L"  1. Click the Multiplayer button in the bottom strip (or tray icon > Multiplayer). The panel stays open; click the button again or click outside it to close.");
    L_(L"  2. Choose 'Create a room (new code)...'. Type the name your friends will see and press OK.");
    L_(L"  3. MMQ makes a code like E-ABCD-EFGH-JKMN and copies it to your clipboard. Send it to your friends yourself (Discord, text). Anyone who has the code can join, so only share it with people you trust.");
    L_(L"To JOIN (everyone else):");
    L_(L"  1. Click Multiplayer > 'Join a room (paste code)...'.");
    L_(L"  2. Paste the code, type your name, press OK.");
    L_(L"You are in when the Multiplayer button shows a green dot and a number (friends online). A hollow amber dot means connecting or offline: MMQ keeps working alone and retries by itself.");
    L_(L"Once you are in:");
    L_(L"  - Friends appear as coloured arrows with names, with their route as a dashed line. A position is sent each time a player takes an in-game screenshot, so ask everyone to take one now and then.");
    L_(L"  - Right-click the map > 'Ping here' shows a pulsing marker to everyone for 2 minutes.");
    L_(L"  - Clear multiplayer markers / routes (in the panel or the tray) drops everyone's trails and pings on your map and tells the room to drop yours. A new raid does the same automatically. The broker does not keep old messages.");
    L_(L"  - Multiplayer > click a friend in the list to centre the map on them. 'Send my position and route' off = you only watch.");
    L_(L"  - Team layer: tick 'Add new map items to the team layer' in the Multiplayer menu, then right-click the map to add spots, notes and POIs everyone in the room sees (teal ring). Deletes can be undone from 'Recent team changes / restore'.");
    L_(L"To LEAVE: Multiplayer > 'Leave room (stop sending)'. Nothing is sent when you are not in a room.");
    L_(L"Privacy: messages go through a free public broker (EMQX or HiveMQ) over an encrypted connection and are additionally encrypted with a key made from the room code, so the broker only sees random bytes. Your Windows user name is not sent; only the name you type and your map position / route.");
    L_(L"If the room will not connect: check the code, check that your firewall allows outbound HTTPS-style connections (ports 8084 / 8884), and that everyone is on a recent version. The window title and the bottom-strip button show the room state.");
    L_(L"");
    L_(pub ? L"6. FILES AND TROUBLESHOOTING" : L"5. FILES AND TROUBLESHOOTING");
    L_(L"- MiniMapQuest.ini: all settings (exit MMQ before editing). MiniMapQuest.log: what MMQ did (tray > Open log). pins\\ and tracks\\: your pins and routes. data\\: quests, your own notes and the team layer. maps\\: map images and data.");
    L_(L"- Update quests (quest manager, or the tray) downloads the public quest list from tarkov.dev only when you click it. Completed quests, ticked objectives and notes stay. Nothing is uploaded.");
    L_(L"- Update loot from tarkov.dev (Loot menu, or the tray) downloads the current loot spots for your maps from tarkov.dev's public JSON API (json.tarkov.dev; tarkov.dev retired its old GraphQL API) only when you click it: locations, simple names, categories, floors and loose-loot types; no prices (tarkov.dev's item file lists them; MMQ discards them as it reads), no item lists. Kept in data\\tarkovdev; the map-data pack is not changed. If tarkov.dev does not answer, MMQ offers the map-data pack (download or Load from file). Tray > Use map-data pack loot again switches back. Loot data courtesy of tarkov.dev; loose-loot spots from SPT (CC BY-NC-SA 4.0).");
    L_(L"- Wrong map / no map: Map button > pick it. No pins or route: Markers must be Tracks or Pins (not Off). Tray > Set Tarkov Screenshots folder if the shots are not picked up.");
    L_(L"- The window opens behind others: tray icon > Show map. Off-screen on a multi-monitor setup: tray icon > Reset window position.");
    L_(L"- Multiplayer off switch: Multiplayer menu > untick Allow multiplayer (uses the network). Privacy details: PRIVACY.md.");
    L_(L"- UNINSTALL: close MMQ (tray icon > Exit), then delete its folder. MMQ installs nothing, writes no registry keys, adds no startup entry, service or scheduled task. Your pins/notes live in that folder too (copy data\\ and pins\\ first if you want them).");
    L_(L"- More detail: docs\\GUIDE.md and press F1 in the map window.");
    L_(L"");
    if (pub) { L_(L"Map data comes from tarkov.dev and the sources it names (credits and licences: THIRD_PARTY_NOTICES.md and MAPDATA_LICENSE.txt; non-commercial use only). Escape from Tarkov is a trademark of Battlestate Games Limited; this tool is not affiliated with them."); L_(L""); }
    L_(L"This window opens every time Mini Map Quest starts. Tick \"Don't show this on startup\" to stop that. The ? button next to minimise, or tray icon > Getting started / Help, still opens it.");
    return t; }
static void HelpLayout() {
    if (!g_helpHwnd) return; RECT rc; GetClientRect(g_helpHwnd, &rc); auto S = [&](int v) { return MulDiv(v, g_helpDpi, 96); };
    int m = S(10), bh = S(28), cw = rc.right, ch = rc.bottom, by = ch - m - bh;
    MoveWindow(g_helpEdit, m, m, cw - 2 * m, std::max(S(60), by - 2 * m), TRUE);
    MoveWindow(g_helpChk, m, by + S(4), S(280), S(22), TRUE); MoveWindow(g_helpClose, cw - m - S(90), by, S(90), bh, TRUE); MoveWindow(g_helpCopy, cw - m - S(90) - S(8) - S(110), by, S(110), bh, TRUE); }
static void HelpFont(HWND h) { UINT d = 96; typedef UINT(WINAPI * GDW)(HWND); if (auto f = (GDW)GetProcAddress(GetModuleHandleW(L"user32"), "GetDpiForWindow")) d = f(h); if (!d) d = 96; g_helpDpi = (int)lround(96 * g_uiS_early); (void)d;   // v0.7.7 menu size (includes the DPI scale)
    if (g_helpFont) DeleteObject(g_helpFont); g_helpFont = CreateFontW(-MulDiv(10, g_helpDpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    for (HWND c : {g_helpEdit, g_helpChk, g_helpCopy, g_helpClose}) if (c) SendMessageW(c, WM_SETFONT, (WPARAM)g_helpFont, TRUE); }
static void HelpHighlightNotice(const std::wstring& txt) {
    if (!g_helpRich || !g_helpEdit) return;
    SendMessageW(g_helpEdit, EM_SETBKGNDCOLOR, 0, (LPARAM)RGB(255, 255, 255));
    const wchar_t* tag = L"IMPORTANT - SCREENSHOTS:";
    size_t pos = txt.find(tag);
    if (pos == std::wstring::npos) return;
    size_t end = txt.find(L"\r\n", pos);
    if (end == std::wstring::npos) end = txt.size();
    auto richIdx = [&](size_t idx) -> LONG { LONG n = 0; for (size_t i = 0; i < idx && i < txt.size(); i++) if (txt[i] != L'\r') n++; return n; };
    CHARRANGE cr = {richIdx(pos), richIdx(end)};
    SendMessageW(g_helpEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    CHARFORMAT2W cf = {}; cf.cbSize = sizeof cf; cf.dwMask = CFM_BACKCOLOR | CFM_COLOR; cf.crBackColor = RGB(255, 245, 157); cf.crTextColor = RGB(30, 25, 0);
    SendMessageW(g_helpEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    CHARRANGE crB = {richIdx(pos), richIdx(pos + wcslen(tag))};
    SendMessageW(g_helpEdit, EM_EXSETSEL, 0, (LPARAM)&crB);
    CHARFORMAT2W cfB = {}; cfB.cbSize = sizeof cfB; cfB.dwMask = CFM_BOLD; cfB.dwEffects = CFE_BOLD;
    SendMessageW(g_helpEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cfB);
    CHARRANGE cr0 = {0, 0}; SendMessageW(g_helpEdit, EM_EXSETSEL, 0, (LPARAM)&cr0);
}
static LRESULT CALLBACK HelpProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hi = GetModuleHandleW(nullptr);
        static bool richLoaded = false;
        if (!richLoaded) { LoadLibraryW(L"Msftedit.dll"); richLoaded = true; }
        g_helpEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"RICHEDIT50W", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, 0, 10, 10, h, nullptr, hi, nullptr);
        g_helpRich = g_helpEdit != nullptr;
        if (!g_helpEdit) g_helpEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, 0, 10, 10, h, nullptr, hi, nullptr);
        g_helpChk = CreateWindowExW(0, L"BUTTON", L"Don't show this on startup", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)(INT_PTR)HELP_CHK, hi, nullptr);
        g_helpCopy = CreateWindowExW(0, L"BUTTON", L"Copy text", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)(INT_PTR)HELP_COPY, hi, nullptr);
        g_helpClose = CreateWindowExW(0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)(INT_PTR)HELP_CLOSE, hi, nullptr);
        HelpFont(h); std::wstring ht = HelpText(); SetWindowTextW(g_helpEdit, ht.c_str()); HelpHighlightNotice(ht); SendMessageW(g_helpEdit, EM_SETSEL, 0, 0);
        SendMessageW(g_helpChk, BM_SETCHECK, IniD(L"help", L"skip_startup", 0) != 0 ? BST_CHECKED : BST_UNCHECKED, 0); return 0; }
    case WM_SIZE: HelpLayout(); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = {MulDiv(520, g_helpDpi, 96), MulDiv(380, g_helpDpi, 96)}; return 0;
    case WM_DPICHANGED: { HelpFont(h); HelpHighlightNotice(HelpText()); RECT* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); HelpLayout(); return 0; }
    case WM_CTLCOLORSTATIC: if ((HWND)l == g_helpEdit) { SetTextColor((HDC)w, RGB(20, 20, 20)); SetBkColor((HDC)w, RGB(255, 255, 255)); return (LRESULT)GetStockObject(WHITE_BRUSH); } break;
    case WM_COMMAND: switch (LOWORD(w)) {
        case HELP_CLOSE: DestroyWindow(h); return 0;
        case HELP_CHK: IniSet(L"help", L"skip_startup", SendMessageW(g_helpChk, BM_GETCHECK, 0, 0) == BST_CHECKED ? L"1" : L"0"); return 0;
        case HELP_COPY: { std::wstring t = HelpText(); if (OpenClipboard(h)) { EmptyClipboard(); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (t.size() + 1) * 2); if (g) { memcpy(GlobalLock(g), t.c_str(), (t.size() + 1) * 2); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); } CloseClipboard(); } return 0; } }
        break;
    case WM_KEYDOWN: if (w == VK_ESCAPE) { DestroyWindow(h); return 0; } break;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_helpHwnd = nullptr; g_helpEdit = g_helpChk = g_helpCopy = g_helpClose = nullptr; g_helpRich = false; if (g_helpFont) { DeleteObject(g_helpFont); g_helpFont = nullptr; } return 0;
    }
    return DefWindowProcW(h, msg, w, l); }
static void HelpOpen(bool firstRun) {
    if (g_helpHwnd) { ShowWindow(g_helpHwnd, SW_RESTORE); SetForegroundWindow(g_helpHwnd); return; }
    HINSTANCE hi = GetModuleHandleW(nullptr); static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = HelpProc; wc.hInstance = hi; wc.lpszClassName = L"MMQHelpWnd"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc); reg = true; }
    int W = 760, H = 700; auto ws = WinWorkAreas(); RECT mr = {0, 0, 0, 0}; if (g_hwnd && !IsIconic(g_hwnd)) GetWindowRect(g_hwnd, &mr); RECT wa = WinPickWork(mr, ws, nullptr);
    W = std::min(W, (int)(wa.right - wa.left) - 40); H = std::min(H, (int)(wa.bottom - wa.top) - 40); int x = wa.left + ((wa.right - wa.left) - W) / 2, y = wa.top + ((wa.bottom - wa.top) - H) / 2;
    std::wstring title = L"Mini Map Quest " MMQ_VER L" - Getting started";
    g_helpHwnd = CreateWindowExW(WS_EX_APPWINDOW, L"MMQHelpWnd", title.c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, W, H, nullptr, nullptr, hi, nullptr);
    if (!g_helpHwnd) { Log(L"help window: CreateWindow failed (%lu)", GetLastError()); return; }
    HelpFont(g_helpHwnd); HelpLayout(); ShowWindow(g_helpHwnd, SW_SHOW); SetForegroundWindow(g_helpHwnd); IniSet(L"help", L"seen", L"1"); Log(L"help window opened%ls", firstRun ? L" (first run)" : L""); }
static void HelpFirstRun() {   // every launch, unless [help] skip_startup=1 (the "Don't show this on startup" box)
#ifdef MMQ_PUBLIC
    if (IniD(L"help", L"skip_startup", 0) == 0) HelpOpen(true);
#endif
}
