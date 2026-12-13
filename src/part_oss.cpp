
// ================================================================ v0.7.0 open-source build: first-run privacy choice + map-data download
// (1) Privacy notice on the first run with a choice to switch multiplayer (the only network feature) off for good.
// (2) The repository and the signed program contain NO map art / map data. On the first run MMQ offers to download the free
//     community map-data pack (see docs/MAPDATA.md) over HTTPS, checks its SHA-256, and unpacks it next to the exe.
// Nothing here runs a downloaded program: the pack is plain data (.ini .txt .json .jpg .png). No telemetry, no update check.
#ifndef MMQ_OSS_DATA_HOST
#define MMQ_OSS_DATA_HOST L"github.com"
#endif
#ifndef MMQ_OSS_DATA_PATH
#define MMQ_OSS_DATA_PATH L"/SRGlive/MiniMapQuest/releases/download/mapdata/MiniMapQuest-mapdata.zip"   // set by the maintainer before the first release (build.sh -D...)
#endif
static bool OssMpAllowed() { return IniD(L"privacy", L"multiplayer", 1) != 0; }
static void OssPrivacyFirstRun() {
    if (IniD(L"privacy", L"seen", 0) != 0) return;
    int r = MessageBoxW(nullptr,
        L"Mini Map Quest works fully offline: no account, no telemetry, no ads, no update checks.\n\n"
        L"Update quests (in the quest manager) does nothing until you click it. It only downloads the public quest list from tarkov.dev. Your progress is not uploaded.\n\n"
        L"The other network feature is optional MULTIPLAYER. It does nothing until you create or join a room; then it connects to a free public "
        L"MQTT server (broker.emqx.io or broker.hivemq.com) and sends your chosen display name, map, position and route, end-to-end encrypted "
        L"with a key made from the room code. The server operator can still see your IP address and message timing.\n\n"
        L"The map data (about 320 MB) is not part of the program. MMQ will ask before it downloads it from the project's release page.\n\n"
        L"Allow multiplayer?\n    Yes = multiplayer is available (still nothing is sent until you join a room)\n    No  = multiplayer is switched off (you can turn it on later in the Multiplayer menu)\n\n"
        L"Full text: PRIVACY.md next to the program, and the ? help window.",
        L"Mini Map Quest - privacy", MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
    IniSet(L"privacy", L"seen", L"1"); IniSet(L"privacy", L"multiplayer", r == IDYES ? L"1" : L"0");
    Log(L"privacy notice shown: multiplayer %ls", r == IDYES ? L"allowed" : L"switched off"); }

static volatile LONG g_dlDone = 0, g_dlCancel = 0, g_dlOk = 0; static volatile LONGLONG g_dlGot = 0, g_dlTotal = 0; static wchar_t g_dlMsg[600] = L"Starting...";
static HWND g_dlWnd = nullptr, g_dlTxt = nullptr, g_dlBar = nullptr, g_dlBtn = nullptr;
static void DlSay(const std::wstring& s) { wcsncpy(g_dlMsg, s.c_str(), 599); g_dlMsg[599] = 0; }
static bool OssSha256File(const std::wstring& path, std::string& hex) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr; bool ok = false; std::vector<unsigned char> buf(1 << 20); unsigned char out[32];
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) {
        if (BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0) == 0) {
            ok = true; DWORD n; while (ReadFile(f, buf.data(), (DWORD)buf.size(), &n, nullptr) && n) { if (BCryptHashData(h, buf.data(), n, 0) != 0) { ok = false; break; } }
            if (ok) ok = BCryptFinishHash(h, out, 32, 0) == 0; BCryptDestroyHash(h); }
        BCryptCloseAlgorithmProvider(a, 0); }
    CloseHandle(f); if (!ok) return false; static const char* H = "0123456789abcdef"; hex.clear(); for (int i = 0; i < 32; i++) { hex += H[out[i] >> 4]; hex += H[out[i] & 15]; } return true; }
// HTTPS GET (WinHTTP, TLS by Windows, redirects followed). Either streams to a file handle or collects into mem (small files).
static bool OssHttpGet(const std::wstring& url, HANDLE file, std::string* mem, std::wstring& err) {
    wchar_t host[256] = {0}, path[2048] = {0}; URL_COMPONENTS uc = {}; uc.dwStructSize = sizeof uc; uc.lpszHostName = host; uc.dwHostNameLength = 255; uc.lpszUrlPath = path; uc.dwUrlPathLength = 2047; uc.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) { err = L"bad download address"; return false; }
    if (uc.nScheme != INTERNET_SCHEME_HTTPS) { err = L"only https:// downloads are allowed"; return false; }
    std::wstring p = path; if (uc.dwExtraInfoLength && uc.lpszExtraInfo) p += std::wstring(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    HINTERNET s = WinHttpOpen(L"MiniMapQuest/" MMQ_VER, 4 /*AUTOMATIC_PROXY*/, nullptr, nullptr, 0); if (!s) s = WinHttpOpen(L"MiniMapQuest/" MMQ_VER, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!s) { err = L"network unavailable"; return false; } WinHttpSetTimeouts(s, 15000, 15000, 30000, 60000);
    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0); HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", p.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) : nullptr; bool ok = false;
    if (r && WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD code = 0, sz = sizeof code; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &sz, nullptr);
        if (code != 200) err = L"the server answered HTTP " + std::to_wstring(code) + L" (is the release published?)";
        else { DWORD cl = 0; sz = sizeof cl; if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &cl, &sz, nullptr)) g_dlTotal = cl;
            std::vector<char> buf(1 << 16); ok = true;
            for (;;) { if (g_dlCancel) { err = L"cancelled"; ok = false; break; } DWORD n = 0; if (!WinHttpReadData(r, buf.data(), (DWORD)buf.size(), &n)) { err = L"connection lost"; ok = false; break; } if (!n) break;
                if (file) { DWORD w; if (!WriteFile(file, buf.data(), n, &w, nullptr) || w != n) { err = L"could not write to disk (full?)"; ok = false; break; } } else if (mem) mem->append(buf.data(), n);
                InterlockedExchangeAdd64(&g_dlGot, n); } } }
    else err = L"could not connect (" + std::to_wstring(GetLastError()) + L")";
    if (r) WinHttpCloseHandle(r); if (c) WinHttpCloseHandle(c); WinHttpCloseHandle(s); return ok; }
static bool OssRunHidden(const std::wstring& cmd, DWORD& code) {
    STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {}; std::vector<wchar_t> b(cmd.begin(), cmd.end()); b.push_back(0);
    if (!CreateProcessW(nullptr, b.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
    WaitForSingleObject(pi.hProcess, 600000); GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); return true; }
static void OssRemoveTree(const std::wstring& dir) {   // only ever called for our own _mapdata_tmp folder
    if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) return; std::wstring l = dir; l.push_back(L'\0'); SHFILEOPSTRUCTW op = {}; op.wFunc = FO_DELETE; op.pFrom = l.c_str(); op.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI; SHFileOperationW(&op); }
static DWORD WINAPI OssDlThread(LPVOID) {
    std::wstring url = IniGet(g_ini, L"data", L"url", L""); if (url.empty()) url = std::wstring(L"https://") + MMQ_OSS_DATA_HOST + MMQ_OSS_DATA_PATH;
    std::wstring zip = g_dir + L"\\mapdata_download.zip", tmp = g_dir + L"\\_mapdata_tmp", err; std::string want, got;
    if (url.find(L'<') != std::wstring::npos) { DlSay(L"This build has no data address configured yet (maintainer: set MMQ_OSS_DATA_PATH). See docs/MAPDATA.md to install the data by hand."); goto fin; }
    {   DlSay(L"Reading the checksum..."); std::string sh; g_dlGot = g_dlTotal = 0;
        if (!OssHttpGet(url + L".sha256", nullptr, &sh, err)) { DlSay(L"Checksum download failed: " + err); goto fin; }
        for (char ch : sh) { if (isxdigit((unsigned char)ch)) want += (char)tolower(ch); else if (want.size() >= 64) break; else if (!isspace((unsigned char)ch)) { want.clear(); break; } }
        if (want.size() < 64) { DlSay(L"The checksum file is not valid."); goto fin; } want.resize(64);
        DlSay(L"Downloading map data..."); g_dlGot = g_dlTotal = 0; HANDLE f = CreateFileW((zip + L".part").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) { DlSay(L"Cannot write into the MMQ folder. Move MMQ to a folder you can write to."); goto fin; }
        bool ok = OssHttpGet(url, f, nullptr, err); CloseHandle(f); if (!ok) { DeleteFileW((zip + L".part").c_str()); DlSay(L"Download failed: " + err); goto fin; }
        DlSay(L"Checking the download (SHA-256)..."); if (!OssSha256File(zip + L".part", got) || got != want) { DeleteFileW((zip + L".part").c_str()); DlSay(L"The download does not match its checksum and was discarded."); goto fin; }
        MoveFileExW((zip + L".part").c_str(), zip.c_str(), MOVEFILE_REPLACE_EXISTING);
        DlSay(L"Unpacking (Windows tar.exe)..."); OssRemoveTree(tmp); CreateDirectoryW(tmp.c_str(), nullptr);
        wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); DWORD code = 1;
        if (!OssRunHidden(L"\"" + std::wstring(sys) + L"\\tar.exe\" -xf \"" + zip + L"\" -C \"" + tmp + L"\"", code) || code != 0) { DlSay(L"Unpacking failed (needs Windows 10 1803 or newer). Unpack the zip by hand: docs/MAPDATA.md."); goto fin; }
        if (GetFileAttributesW((tmp + L"\\maps").c_str()) == INVALID_FILE_ATTRIBUTES) { DlSay(L"The pack has no maps folder - discarded."); goto fin; }
        std::wstring maps = g_dir + L"\\maps"; if (GetFileAttributesW(maps.c_str()) != INVALID_FILE_ATTRIBUTES) { SYSTEMTIME st; GetLocalTime(&st); wchar_t nm[64]; swprintf(nm, 64, L"_old_%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond); MoveFileW(maps.c_str(), (maps + nm).c_str()); }   // old maps are kept, never deleted
        if (!MoveFileW((tmp + L"\\maps").c_str(), maps.c_str())) { DlSay(L"Could not move the maps into place."); goto fin; }
        if (GetFileAttributesW((tmp + L"\\data\\quests").c_str()) != INVALID_FILE_ATTRIBUTES) {   // quest lists: copied only where you do not have the file yet, so your own quest progress is never overwritten
            CreateDirectoryW((g_dir + L"\\data").c_str(), nullptr); CreateDirectoryW((g_dir + L"\\data\\quests").c_str(), nullptr);
            WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW((tmp + L"\\data\\quests\\*.json").c_str(), &fd);
            if (fh != INVALID_HANDLE_VALUE) { do { CopyFileW((tmp + L"\\data\\quests\\" + fd.cFileName).c_str(), (g_dir + L"\\data\\quests\\" + fd.cFileName).c_str(), TRUE); } while (FindNextFileW(fh, &fd)); FindClose(fh); } }
        for (const wchar_t* nf : {L"MAPDATA_LICENSE.txt"}) if (GetFileAttributesW((tmp + L"\\" + nf).c_str()) != INVALID_FILE_ATTRIBUTES) MoveFileExW((tmp + L"\\" + nf).c_str(), (g_dir + L"\\" + nf).c_str(), MOVEFILE_REPLACE_EXISTING);
        InterlockedExchange(&g_dlOk, 1); DlSay(L"Done."); }
fin:
    OssRemoveTree(tmp); DeleteFileW(zip.c_str());   // only our own temp files
    InterlockedExchange(&g_dlDone, 1); return 0; }
static LRESULT CALLBACK OssDlProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COMMAND && LOWORD(w) == 2) { InterlockedExchange(&g_dlCancel, 1); return 0; }
    if (m == WM_TIMER) { LONGLONG g = g_dlGot, t = g_dlTotal; std::wstring s = g_dlMsg; if (t > 0 && s.rfind(L"Downloading", 0) == 0) { wchar_t b[200]; swprintf(b, 200, L"Downloading map data... %lld / %lld MB", (long long)(g >> 20), (long long)(t >> 20)); s = b; SendMessageW(g_dlBar, PBM_SETPOS, (WPARAM)(g * 1000 / t), 0); } SetWindowTextW(g_dlTxt, s.c_str()); return 0; }
    if (m == WM_CLOSE) { InterlockedExchange(&g_dlCancel, 1); return 0; }
    return DefWindowProcW(h, m, w, l); }
// returns true when map data was installed
static bool OssDownloadData() {
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_PROGRESS_CLASS}; InitCommonControlsEx(&ic); HINSTANCE hi = GetModuleHandleW(nullptr);
    WNDCLASSW wc = {}; wc.lpfnWndProc = OssDlProc; wc.hInstance = hi; wc.lpszClassName = L"MMQDownloadWnd"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc);
    g_dlDone = g_dlCancel = g_dlOk = 0; g_dlGot = g_dlTotal = 0; DlSay(L"Starting...");
    g_dlWnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"Mini Map Quest - downloading map data", WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT, 520, 160, nullptr, nullptr, hi, nullptr);
    HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    g_dlTxt = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 14, 14, 480, 36, g_dlWnd, nullptr, hi, nullptr);
    g_dlBar = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | WS_VISIBLE, 14, 56, 480, 18, g_dlWnd, nullptr, hi, nullptr); SendMessageW(g_dlBar, PBM_SETRANGE32, 0, 1000);
    g_dlBtn = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 410, 86, 84, 26, g_dlWnd, (HMENU)(INT_PTR)2, hi, nullptr);
    for (HWND c : {g_dlTxt, g_dlBtn}) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    RECT rc = {0, 0, 520, 130}; AdjustWindowRect(&rc, WS_CAPTION | WS_SYSMENU, FALSE); SetWindowPos(g_dlWnd, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER);
    { RECT w; GetWindowRect(g_dlWnd, &w); int sx = GetSystemMetrics(SM_CXSCREEN), sy = GetSystemMetrics(SM_CYSCREEN); SetWindowPos(g_dlWnd, HWND_TOP, (sx - (w.right - w.left)) / 2, (sy - (w.bottom - w.top)) / 3, 0, 0, SWP_NOSIZE); }
    ShowWindow(g_dlWnd, SW_SHOW); SetTimer(g_dlWnd, 1, 200, nullptr); HANDLE th = CreateThread(nullptr, 0, OssDlThread, nullptr, 0, nullptr);
    MSG msg; while (!g_dlDone) { while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } MsgWaitForMultipleObjects(1, &th, FALSE, 100, QS_ALLINPUT); }
    WaitForSingleObject(th, 5000); CloseHandle(th); KillTimer(g_dlWnd, 1); DestroyWindow(g_dlWnd); g_dlWnd = nullptr;
    if (!g_dlOk) MessageBoxW(nullptr, (std::wstring(g_dlMsg) + L"\n\nSee docs\\MAPDATA.md (or the project page) to install the map data by hand.").c_str(), L"Mini Map Quest - map data", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
    return g_dlOk != 0; }
// Called once at start (after the single-instance check). Returns true when the program should exit now.
static bool OssEnsureData(bool force) {
    if (!g_maps.empty() && !force) return false;
    std::wstring url = IniGet(g_ini, L"data", L"url", L""); std::wstring host = url.empty() ? std::wstring(MMQ_OSS_DATA_HOST) : url;
    int r = MessageBoxW(nullptr, (std::wstring(g_maps.empty() ? L"Mini Map Quest needs its map data, which is not included in the program.\n\n" : L"Download the map data again?\n\n") +
        L"Download: about 320 MB (about 440 MB on disk) from " + host + L" (the project's release page).\nThe pack is free community map data from tarkov.dev (map art CC BY-NC-SA 4.0 by Shebuka and others, "
        L"data of the-hideout projects): personal, NON-COMMERCIAL use only. See THIRD_PARTY_NOTICES.md.\nIt is checked against a SHA-256 checksum and unpacked next to the program. Nothing is installed or run.\n\nDownload now?").c_str(),
        L"Mini Map Quest - map data", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST);
    if (r != IDYES) { if (g_maps.empty()) MessageBoxW(nullptr, L"Without map data Mini Map Quest cannot show a map, so it will close.\nStart it again to be asked once more, or install the data by hand (docs\\MAPDATA.md).", L"Mini Map Quest", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND); return g_maps.empty() || force; }
    bool ok = OssDownloadData(); Log(L"map data download: %ls", ok ? L"ok" : L"failed");
    if (!ok) return true;
    MessageBoxW(nullptr, L"The map data is installed. Mini Map Quest now closes; start it again to use the maps.", L"Mini Map Quest", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND); return true; }   // restart so every map-dependent setting is read with the maps present
