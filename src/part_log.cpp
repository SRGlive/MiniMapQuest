// ---------------------------------------------------------------- EFT log detection
static std::wstring FindLogsDir() {
    std::wstring cfg = Expand(IniGet(g_ini, L"tarkov", L"logs", L"auto"));
    if (Lower(cfg) != L"auto" && DirExists(cfg)) return cfg;
    std::vector<std::wstring> cands;
    for (const wchar_t* root : {L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall", L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"}) {
        HKEY h; if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, root, 0, KEY_READ, &h) != ERROR_SUCCESS) continue;
        wchar_t sub[256]; for (DWORD i = 0;; i++) { DWORD n = 256; if (RegEnumKeyExW(h, i, sub, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            HKEY s; if (RegOpenKeyExW(h, sub, 0, KEY_READ, &s) != ERROR_SUCCESS) continue;
            wchar_t dn[512] = L"", il[1024] = L""; DWORD a = sizeof dn, b = sizeof il;
            RegQueryValueExW(s, L"DisplayName", nullptr, nullptr, (BYTE*)dn, &a); RegQueryValueExW(s, L"InstallLocation", nullptr, nullptr, (BYTE*)il, &b); RegCloseKey(s);
            if (wcscmp(dn, L"Escape from Tarkov") == 0 && il[0]) { cands.push_back(std::wstring(il) + L"\\build\\Logs"); cands.push_back(std::wstring(il) + L"\\Logs"); } }
        RegCloseKey(h);
    }
    for (const wchar_t* c : {L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Escape from Tarkov\\build\\Logs", L"C:\\Battlestate Games\\EFT\\Logs", L"C:\\Battlestate Games\\Escape from Tarkov\\Logs"}) cands.push_back(c);
    for (auto& c : cands) if (DirExists(c)) return c;
    return L"";
}
static std::wstring NormalizeLoc(std::wstring s) {
    s = Lower(s);
    for (auto& m : g_maps) { if (s == m.key) return m.key; for (auto& a : m.aliases) if (s == a) return m.key; }   // ini aliases= (EFT location id / scene bundle name)
    if (s == L"bigmap" || s.find(L"customs") != std::wstring::npos) return L"customs";
    if (s.find(L"woods") != std::wstring::npos) return L"woods";
    if (s.find(L"end_of_line") != std::wstring::npos || s.find(L"end-of-the-line") != std::wstring::npos || s.find(L"endoftheline") != std::wstring::npos) return L"end-of-the-line";
    return s;
}
static bool g_extModeOnly097 = false;
static bool DetectFromLogs() {   // returns true if map or raid changed
    if (g_logsDir.empty() || !DirExists(g_logsDir)) { g_logsDir = FindLogsDir(); if (g_logsDir.empty()) return false; }
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((g_logsDir + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return false;
    std::wstring best; FILETIME bt = {0, 0};
    do { if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.' && CompareFileTime(&fd.ftCreationTime, &bt) > 0) { bt = fd.ftCreationTime; best = fd.cFileName; } } while (FindNextFileW(h, &fd));
    FindClose(h); if (best.empty()) return false;
    std::wstring folder = g_logsDir + L"\\" + best, app; FILETIME at = {0, 0};
    h = FindFirstFileW((folder + L"\\*application*.log").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) { do { if (CompareFileTime(&fd.ftLastWriteTime, &at) > 0) { at = fd.ftLastWriteTime; app = fd.cFileName; } } while (FindNextFileW(h, &fd)); FindClose(h); }
    if (app.empty()) return false;
    std::string s; if (!ReadAll(folder + L"\\" + app, s, 8 << 20)) return false;
    int sessionMode = ParseExtMode097(s);
    static std::wstring cachedFolder;
    static int cachedMode = -1;
    if (cachedFolder != folder) { cachedFolder = folder; cachedMode = -1; }
    if (sessionMode < 0 && cachedMode >= 0) sessionMode = cachedMode;
    if (sessionMode < 0) {
        // The mode is written at the start of a session; later rotated or oversized logs may only hold the tail.
        std::vector<std::wstring> older;
        h = FindFirstFileW((folder + L"\\*application*.log").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do { if (app != fd.cFileName && fd.cFileName <= app) older.push_back(fd.cFileName); } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        std::sort(older.rbegin(), older.rend());
        for (auto& name : older) {
            std::string prior;
            if (ReadAll(folder + L"\\" + name, prior)) sessionMode = ParseExtMode097(prior);
            if (sessionMode >= 0) break;
        }
        if (sessionMode < 0 && s.size() >= (8 << 20)) {
            std::string full;
            if (ReadAll(folder + L"\\" + app, full)) sessionMode = ParseExtMode097(full);
        }
    }
    if (sessionMode >= 0) { g_extDetected097 = sessionMode; cachedMode = sessionMode; }
    SyncExtModes097();
    if (g_extModeOnly097) return false;
    // newest raid marker: "scene preset path:maps/<x>_preset.bundle" (PvP + PvE) or "TRACE-NetworkGameCreate ... Location: <id>," (PvP)
    size_t p1 = s.rfind("scene preset path:maps/"), p2 = s.rfind("Location: "), p = std::string::npos; std::string loc;
    if (p1 != std::string::npos && (p2 == std::string::npos || p1 > p2)) { p = p1; size_t a = p1 + 23, e = s.find_first_of(".\r\n", a); loc = s.substr(a, e - a); size_t u = loc.find("_preset"); if (u != std::string::npos) loc = loc.substr(0, u); }
    else if (p2 != std::string::npos) { p = p2; size_t a = p2 + 10, e = s.find_first_of(",\r\n", a); loc = s.substr(a, e - a); }
    if (p == std::string::npos) return false;
    size_t ls = s.rfind('\n', p); ls = ls == std::string::npos ? 0 : ls + 1;
    std::wstring raid = best + L"|" + Utf8(s.substr(ls, std::min<size_t>(23, p - ls)));
    // the scene preset line comes first and NetworkGameCreate a few seconds later: key the raid on the first marker after LocationLoaded-ish start
    if (p == p2 && p1 != std::string::npos && p2 > p1 && p2 - p1 < 400000) { size_t l1 = s.rfind('\n', p1); l1 = l1 == std::string::npos ? 0 : l1 + 1; raid = best + L"|" + Utf8(s.substr(l1, 23)); }
    std::wstring m = NormalizeLoc(Utf8(loc));
    bool changed = (m != g_logMap) || (raid != g_raid);
    if (changed) Log(L"log detection: %ls (raw '%ls', raid %ls, file %ls)", m.c_str(), Utf8(loc).c_str(), raid.c_str(), app.c_str());
    g_logMap = m; g_logRaw = Utf8(loc); g_raid = raid; return changed;
}

