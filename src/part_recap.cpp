// NOTE (open-source build, v0.7.0): the add-on script below is NOT shipped and MMQ never starts PowerShell; the launcher code was removed.

// ================================================================ v0.6.5 / v0.6.6 optional add-on: raid recap + manual "Clear screenshots..."
// The add-on is a PowerShell script (addons\RaidRecap\RaidRecap.ps1) that MMQ starts hidden, at Idle priority, ONLY when [recap] enabled=1
// and a raid backup was just made (new raid / Clear pins). It never starts at boot; there is no scheduled task and no watcher.
#ifdef MMQ_PRIVATE
// Output goes to [recap] out_root\<raid>\ (default <MMQ folder>\recaps). Nothing under "VIDEO SHOTZ" or "!EFT\Screenshots" is ever written.
#else
// Output goes to [recap] out_root\<raid>\ (default <MMQ folder>\recaps). Nothing under "Protected Videos" or "Protected\Screenshots" is ever written.
#endif
enum { ID_RC_ENABLE = 4100, ID_RC_OUT_VIDEO, ID_RC_OUT_SHOTS, ID_RC_OUT_BOTH, ID_RC_MAP_OFF, ID_RC_MAP_MIN, ID_RC_MAP_CUR, ID_RC_MAP_PRESET, ID_RC_SAVEPRESET, ID_RC_OPEN, ID_RC_NOW, ID_RC_STATUS, ID_RC_CLEARSHOTS = 4120 };
static std::vector<HANDLE> g_rcProcs; static bool g_rcSkipOnce = false;
static std::wstring RcLowerNorm(const std::wstring& p) { wchar_t b[2048]; DWORD n = GetFullPathNameW(p.c_str(), 2048, b, nullptr); std::wstring s = n && n < 2048 ? std::wstring(b, n) : p;
    if (s.compare(0, 4, L"\\\\?\\") == 0) s = s.substr(4); for (auto& c : s) { c = towlower(c); if (c == L'/') c = L'\\'; } while (s.size() > 3 && s.back() == L'\\') s.pop_back(); return s; }
// true = this path is somewhere we must never write to / delete from
static bool RcForbidden(const std::wstring& path) { std::wstring s = RcLowerNorm(path) + L"\\";
#ifdef MMQ_PRIVATE
    if (s.rfind(L"d:\\!eft\\", 0) == 0) return true; return s.find(L"\\video shotz\\") != std::wstring::npos || s.find(L"\\!eft\\screenshots\\") != std::wstring::npos; }
#else
    if (s.rfind(L"d:\\protected\\", 0) == 0) return true; return s.find(L"\\protected videos\\") != std::wstring::npos || s.find(L"\\protected\\screenshots\\") != std::wstring::npos; }
#endif
// the real folder behind junctions / symlinks
static std::wstring RcFinalPath(const std::wstring& dir) {
    HANDLE h = CreateFileW(dir.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr); if (h == INVALID_HANDLE_VALUE) return L"";
    wchar_t b[2048]; DWORD n = GetFinalPathNameByHandleW(h, b, 2048, VOLUME_NAME_DOS); CloseHandle(h); if (!n || n >= 2048) return L""; return RcLowerNorm(b); }
// folder checks for the manual clear: false + reason when it must not be touched
static bool ClearShotsFolderOk(const std::wstring& dir, std::wstring* why) {
    auto no = [&](const wchar_t* w) { if (why) *why = w; return false; };
    if (dir.empty()) return no(L"no screenshot folder is configured ([tarkov] screenshots in MiniMapQuest.ini)");
    std::wstring s = RcLowerNorm(dir); if (s.size() < 4 || s[1] != L':' || s[2] != L'\\') return no(L"the screenshot folder is not a full drive path");
    size_t depth = 0; for (wchar_t c : s) if (c == L'\\') depth++; if (depth < 2) return no(L"the screenshot folder is a drive root - refused");
#ifdef MMQ_PRIVATE
    if (RcForbidden(s)) return no(L"the folder is under D:\\!EFT (your own video / screenshot storage) - refused");
#else
    if (RcForbidden(s)) return no(L"the folder is under D:\\Protected (a protected folder) - refused");
#endif
    DWORD a = GetFileAttributesW(dir.c_str()); if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return no(L"the screenshot folder does not exist");
    std::wstring fin = RcFinalPath(dir); if (fin.empty()) return no(L"cannot resolve the screenshot folder");
#ifdef MMQ_PRIVATE
    if (RcForbidden(fin)) return no(L"the folder is a link to somewhere under D:\\!EFT - refused");
#else
    if (RcForbidden(fin)) return no(L"the folder is a link to somewhere under D:\\Protected - refused");
#endif
    return true; }
struct ShotFile { std::wstring path; ULONGLONG size = 0; };
// only direct children of the folder: .png / .jpg / .jpeg, no sub-folders, no links
static std::vector<ShotFile> ClearShotsList(const std::wstring& dir) {
    std::vector<ShotFile> v; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return v;
    do { if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue; std::wstring ln = Lower(fd.cFileName); size_t d = ln.find_last_of(L'.'); if (d == std::wstring::npos) continue;
        std::wstring ext = ln.substr(d); if (ext != L".png" && ext != L".jpg" && ext != L".jpeg") continue;
        ShotFile f; f.path = dir + L"\\" + fd.cFileName; f.size = ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; v.push_back(f); } while (FindNextFileW(h, &fd));
    FindClose(h); return v; }
static bool BackupPathForbidden(const std::wstring& path) {
    if (RcForbidden(path)) return true;
    std::wstring s = RcLowerNorm(path) + L"\\";
    return s.find(L"\\video shotz\\") != std::wstring::npos || s.find(L"\\!eft\\") != std::wstring::npos
        || s.find(L"\\protected\\") != std::wstring::npos || s.find(L"\\protected videos\\") != std::wstring::npos
        || s.rfind(L"d:\\!eft\\", 0) == 0 || s.rfind(L"d:\\protected\\", 0) == 0;
}
static bool ClearBackupFolderOk(const std::wstring& dir, std::wstring* why) {
    auto no = [&](const wchar_t* w) { if (why) *why = w; return false; };
    if (dir.empty()) return no(L"the raid save folder is empty");
    std::wstring s = RcLowerNorm(dir); if (s.size() < 4 || s[1] != L':' || s[2] != L'\\') return no(L"the raid save folder is not a full drive path");
    size_t depth = 0; for (wchar_t c : s) if (c == L'\\') depth++; if (depth < 2) return no(L"the raid save folder is a drive root - refused");
    if (BackupPathForbidden(s)) return no(L"the raid save folder is a protected path - refused");
    DWORD a = GetFileAttributesW(dir.c_str()); if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return no(L"the raid save folder does not exist");
    if (a & FILE_ATTRIBUTE_REPARSE_POINT) return no(L"the raid save folder is a link - refused");
    std::wstring fin = RcFinalPath(dir); if (fin.empty()) return no(L"cannot resolve the raid save folder");
    if (BackupPathForbidden(fin)) return no(L"the raid save folder resolves to a protected path - refused");
    return true;
}
static int ClearBackupContents(std::wstring* why) {
    std::wstring root = BackupRootDir();
    if (!ClearBackupFolderOk(root, why)) return -1;
    std::vector<std::wstring> items; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;   // never follow a link out of the save folder
            items.push_back(root + L"\\" + fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (items.empty()) return 0;
    std::wstring list; for (auto& p : items) { list += p; list.push_back(L'\0'); } list.push_back(L'\0');
    SHFILEOPSTRUCTW op = {}; op.wFunc = FO_DELETE; op.pFrom = list.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR;
    int r = SHFileOperationW(&op); int n = 0; for (auto& p : items) if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) n++;
    Log(L"clear save location: %d of %d item(s) sent to the Recycle Bin, result 0x%x%ls", n, (int)items.size(), r, op.fAnyOperationsAborted ? L" (aborted)" : L"");
    if (GetFileAttributesW(root.c_str()) == INVALID_FILE_ATTRIBUTES) { if (why) *why = L"the save folder itself disappeared - stopped"; return -1; }
    return n;
}
static bool ClearShotsDelete(const std::vector<ShotFile>& v, bool recycle, int& deleted) {
    deleted = 0; if (v.empty()) return true; std::wstring list; for (auto& f : v) { list += f.path; list.push_back(L'\0'); } list.push_back(L'\0');
    SHFILEOPSTRUCTW op = {}; op.wFunc = FO_DELETE; op.pFrom = list.c_str(); op.fFlags = (recycle ? FOF_ALLOWUNDO : 0) | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR;
    int r = SHFileOperationW(&op); for (auto& f : v) if (GetFileAttributesW(f.path.c_str()) == INVALID_FILE_ATTRIBUTES) deleted++;
    Log(L"clear screenshots: %d of %d image(s) removed (%ls), result 0x%x%ls", deleted, (int)v.size(), recycle ? L"Recycle Bin" : L"permanently", r, op.fAnyOperationsAborted ? L" (aborted)" : L""); return r == 0; }

// ---- settings
struct RcCfg { bool enabled = false; std::wstring output = L"video", summary = L"minimal", outRoot, ffmpeg; };
static RcCfg g_rc;
static std::wstring RcAddonDir() { return g_dir + L"\\addons\\RaidRecap"; }
static std::wstring RcScript() { return RcAddonDir() + L"\\RaidRecap.ps1"; }
static bool RcInstalled() { return GetFileAttributesW(RcScript().c_str()) != INVALID_FILE_ATTRIBUTES; }
static std::wstring RcDefaultOut() { return g_dir + L"\\recaps"; }
static void RcLoad() {
    auto def = [&](const wchar_t* k, const wchar_t* v) { std::wstring c = IniGet(g_ini, L"recap", k, L"\x01"); if (c == L"\x01") { IniSet(L"recap", k, v); return std::wstring(v); } return c; };   // writes the defaults once so they can be edited
    g_rc.enabled = def(L"enabled", L"0") == L"1"; g_rc.output = Lower(def(L"output", L"video")); if (g_rc.output != L"shots" && g_rc.output != L"both") g_rc.output = L"video";
    g_rc.summary = Lower(def(L"summary_map", L"minimal")); if (g_rc.summary != L"off" && g_rc.summary != L"current" && g_rc.summary != L"preset") g_rc.summary = L"minimal";
    g_rc.outRoot = Expand(def(L"out_root", L"")); g_rc.ffmpeg = Expand(def(L"ffmpeg", L"")); def(L"since", L"0"); def(L"preset", L""); }
static std::wstring RcOutRoot() { return g_rc.outRoot.empty() ? RcDefaultOut() : g_rc.outRoot; }
static std::wstring RcFfmpeg() { if (!g_rc.ffmpeg.empty()) return GetFileAttributesW(g_rc.ffmpeg.c_str()) != INVALID_FILE_ATTRIBUTES ? g_rc.ffmpeg : L"";
    std::wstring a = RcAddonDir() + L"\\ffmpeg.exe"; if (GetFileAttributesW(a.c_str()) != INVALID_FILE_ATTRIBUTES) return a; wchar_t b[MAX_PATH]; return SearchPathW(nullptr, L"ffmpeg.exe", nullptr, MAX_PATH, b, nullptr) ? std::wstring(b) : L""; }

// ---- is a recap render running? (mutex of the script = same name as the original RaidPlayByPlay tool, or a process MMQ started that is still alive)
static bool RecapBusy() {
    for (auto it = g_rcProcs.begin(); it != g_rcProcs.end();) { if (WaitForSingleObject(*it, 0) == WAIT_TIMEOUT) return true; CloseHandle(*it); it = g_rcProcs.erase(it); }
    HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\RaidPlayByPlay_Render"); if (m) { CloseHandle(m); return true; } return false; }
static int ClearTarkovShotsNow(std::wstring* why) {
    if (RecapBusy()) { if (why) *why = L"a raid recap is running"; return -1; }
    if (!ClearShotsFolderOk(g_shotDir, why)) return -1;
    std::vector<ShotFile> v = ClearShotsList(g_shotDir); if (v.empty()) return 0;
    int n = 0; bool ok = ClearShotsDelete(v, true, n);
    if (!ok && n == 0) { if (why) *why = L"the Recycle Bin did not accept the screenshots"; return -1; }
    return n;
}
static ULONGLONG BackupDirSize(const std::wstring& root) {
    ULONGLONG total = 0; if (root.empty()) return 0; std::vector<std::wstring> stack; stack.push_back(root);
    while (!stack.empty()) {
        std::wstring dir = stack.back(); stack.pop_back(); WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;   // never follow a link out of the save folder
            std::wstring p = dir + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) stack.push_back(p);
            else total += ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return total;
}
static std::wstring BackupSizeLabel(ULONGLONG b) {
    wchar_t t[40];
    if (b >= (1ull << 30)) swprintf(t, 40, L"%.1f GB", b / (double)(1ull << 30));
    else if (b >= (1ull << 20)) swprintf(t, 40, L"%.1f MB", b / (double)(1ull << 20));
    else if (b >= 1024) swprintf(t, 40, L"%.0f KB", b / 1024.0);
    else swprintf(t, 40, L"%llu B", b);
    return t;
}
static std::wstring BackupSizeText() { return BackupSizeLabel(BackupDirSize(BackupRootDir())); }
static bool BackupRecyclePath(const std::wstring& path) {
    if (path.empty()) return false; std::wstring list = path; list.push_back(L'\0'); list.push_back(L'\0');
    SHFILEOPSTRUCTW op = {}; op.wFunc = FO_DELETE; op.pFrom = list.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR;
    SHFileOperationW(&op); return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
}
static bool BackupSamePath(const std::wstring& a, const std::wstring& b) { return Lower(RcLowerNorm(a)) == Lower(RcLowerNorm(b)); }
static const ULONGLONG BACKUP_GB = 1ull << 30;
static bool g_backupFakeDisk = false, g_backupFakeDiskOk = true;
static ULONGLONG g_backupFakeFree = 0, g_backupFakeTotal = 0;
static bool g_backupLowWarned = false;

static bool BackupDiskInfo(const std::wstring& root, ULONGLONG& freeB, ULONGLONG& totalB) {
    if (g_backupFakeDisk) { freeB = g_backupFakeFree; totalB = g_backupFakeTotal; return g_backupFakeDiskOk; }
    wchar_t buf[2048]; DWORD n = GetFullPathNameW(root.c_str(), 2048, buf, nullptr);
    std::wstring p = n && n < 2048 ? std::wstring(buf, n) : root;
    for (int guard = 0; guard < 256 && !p.empty(); guard++) {
        std::wstring q = p; if (q.back() != L'\\' && q.back() != L'/') q += L'\\';
        if (DirExists(q)) {
            ULARGE_INTEGER avail{}, total{}, totalFree{};
            if (!GetDiskFreeSpaceExW(q.c_str(), &avail, &total, &totalFree)) return false;
            freeB = avail.QuadPart; totalB = total.QuadPart; return true;
        }
        while (p.size() > 3 && (p.back() == L'\\' || p.back() == L'/')) p.pop_back();
        size_t sl = p.find_last_of(L"\\/");
        if (sl == std::wstring::npos || sl == 0) return false;
        std::wstring parent = (sl == 2 && p[1] == L':') ? p.substr(0, 3) : p.substr(0, sl);
        if (parent == p) return false;
        p = parent;
    }
    return false;
}
static ULONGLONG BackupDiskFloor(ULONGLONG totalB) { return std::max(10 * BACKUP_GB, totalB / 20); }
static bool BackupDiskFits(ULONGLONG freeB, ULONGLONG totalB, ULONGLONG need) {
    ULONGLONG floor = BackupDiskFloor(totalB);
    return freeB >= floor && freeB - floor >= need;
}
static bool BackupInside(const std::wstring& parent, const std::wstring& child) {
    if (parent.empty() || child.empty()) return false;
    std::wstring a = RcLowerNorm(parent), b = RcLowerNorm(child);
    while (!a.empty() && a.back() == L'\\') a.pop_back();
    return b == a || (b.size() > a.size() && b.compare(0, a.size(), a) == 0 && b[a.size()] == L'\\');
}
// Automatic deletion only touches folders that MMQ itself created as raid backups.
static bool BackupIsRaidFolder(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY) || (a & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    if (BackupPathForbidden(p)) return false;
    std::wstring fin = RcFinalPath(p); if (fin.empty() || BackupPathForbidden(fin)) return false;
    if (BackupInside(p, g_dir) || BackupInside(p, g_shotDir) || BackupInside(p, g_ini)) return false;
    std::wstring info = p + L"\\info.txt";
    DWORD ia = GetFileAttributesW(info.c_str());
    if (ia == INVALID_FILE_ATTRIBUTES || (ia & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return false;
    std::string raw; if (!ReadAll(info, raw)) return false;
    std::wstring w = Utf8(raw);
    return w.rfind(L"map=", 0) == 0 && w.find(L"\ndate=") != std::wstring::npos &&
           (w.find(L"\nraid_id=") != std::wstring::npos || w.find(L"\nbacked_up=") != std::wstring::npos);
}
// Permanent deletion actually frees space; moving backups to the Recycle Bin on the same drive would not.
static bool BackupRemoveTree(const std::wstring& p, int depth = 0) {
    DWORD a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) return true;
    if (depth > 64) return false;
    if (a & FILE_ATTRIBUTE_REPARSE_POINT) return (a & FILE_ATTRIBUTE_DIRECTORY) ? RemoveDirectoryW(p.c_str()) != 0 : DeleteFileW(p.c_str()) != 0;
    if (!(a & FILE_ATTRIBUTE_DIRECTORY)) {
        if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p.c_str(), a & ~FILE_ATTRIBUTE_READONLY);
        return DeleteFileW(p.c_str()) != 0;
    }
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((p + L"\\*").c_str(), &fd); bool ok = true;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            if (!BackupRemoveTree(p + L"\\" + fd.cFileName, depth + 1)) ok = false;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return RemoveDirectoryW(p.c_str()) != 0 && ok;
}
struct BackupRaidDir { std::wstring path; FILETIME created, written; };
static std::vector<BackupRaidDir> BackupOldRaids(const std::wstring& root, const std::wstring& keepDir) {
    std::vector<BackupRaidDir> raids; std::wstring why;
    if (!ClearBackupFolderOk(root, &why) || RecapBusy()) return raids;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.cFileName[0] == L'.') continue;
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            std::wstring p = root + L"\\" + fd.cFileName;
            if (!keepDir.empty() && BackupSamePath(p, keepDir)) continue;
            if (!BackupIsRaidFolder(p)) continue;
            raids.push_back({p, fd.ftCreationTime, fd.ftLastWriteTime});
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(raids.begin(), raids.end(), [](const BackupRaidDir& a, const BackupRaidDir& b) {
        LONG c = CompareFileTime(&a.created, &b.created); if (c) return c < 0;
        LONG w = CompareFileTime(&a.written, &b.written); if (w) return w < 0;
        return Lower(a.path) < Lower(b.path);
    });
    return raids;
}
static bool BackupDeleteOld(const std::wstring& root, const std::wstring& p, const wchar_t* why) {
    std::wstring err;
    if (!ClearBackupFolderOk(root, &err) || !BackupIsRaidFolder(p)) return false;
    ULONGLONG before = BackupDirSize(p);
    bool ok = BackupRemoveTree(p);
    if (g_backupFakeDisk && g_backupFakeDiskOk) {
        ULONGLONG after = DirExists(p) ? BackupDirSize(p) : 0;
        if (before > after) g_backupFakeFree = std::min(g_backupFakeTotal, g_backupFakeFree + (before - after));
    }
    Log(L"raid backup automatic deletion (%ls): %ls -> %ls", why, ok ? L"deleted" : L"could not fully delete", p.c_str());
    return ok;
}
static bool BackupEnsureDisk(const std::wstring& keepDir, ULONGLONG need) {
    if (!g_autoSaveRaid) return false;
    std::wstring root = BackupRootDir(); ULONGLONG freeB = 0, totalB = 0;
    if (!BackupDiskInfo(root, freeB, totalB)) return false;
    if (BackupDiskFits(freeB, totalB, need)) { g_backupLowWarned = false; return true; }
    for (auto& r : BackupOldRaids(root, keepDir)) {
        BackupDeleteOld(root, r.path, L"low disk space");
        if (!BackupDiskInfo(root, freeB, totalB)) return false;
        if (BackupDiskFits(freeB, totalB, need)) { g_backupLowWarned = false; return true; }
    }
    return false;
}
static std::wstring BackupGbText(ULONGLONG bytes) {
    wchar_t t[40]; swprintf(t, 40, L"%.1f", (double)bytes / (double)BACKUP_GB);
    std::wstring s = t; if (s.size() > 2 && s.compare(s.size() - 2, 2, L".0") == 0) s.resize(s.size() - 2);
    return s + L" GB";
}
// Read-only: opening the menu never deletes anything.
static std::wstring BackupLimitText() {
    std::wstring cap = g_backupLimitGb ? (L"Size limit: " + std::to_wstring(g_backupLimitGb) + L" GB" + (g_backupLimitAuto ? L" (auto-delete)" : L" (warn only)")) : L"Size limit: Off";
    std::wstring root = BackupRootDir(); ULONGLONG freeB = 0, totalB = 0;
    if (!BackupDiskInfo(root, freeB, totalB)) return cap + L" \u00B7 disk space unknown";
    ULONGLONG used = BackupDirSize(root), floor = BackupDiskFloor(totalB);
    ULONGLONG diskCap = freeB >= floor ? used + (freeB - floor) : (used > floor - freeB ? used - (floor - freeB) : 0);
    if (!g_backupLimitGb || diskCap < ((ULONGLONG)g_backupLimitGb << 30))
        cap += L" \u00B7 effective " + BackupGbText(diskCap) + L" (disk space)";
    return cap;
}
static ULONGLONG BackupImageReserve() {
    ULONGLONG r = 32ull << 20;
    if (g_rc.enabled && !g_rcSkipOnce && g_rc.summary != L"off") r += 32ull << 20;
    return r;
}
static ULONGLONG BackupFileBytes(const std::wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return 0;
    ULONGLONG n = ((ULONGLONG)d.nFileSizeHigh << 32) | d.nFileSizeLow;
    return (n + 4095) & ~4095ull;
}
static ULONGLONG BackupEstimate(const std::wstring& k, const std::vector<Pin>& pins, bool withTrack) {
    ULONGLONG n = BackupImageReserve() + 65536;
    for (auto& p : pins) n += 256 + p.when.size() * 4;
    if (withTrack && !g_trk.empty()) n += BackupFileBytes(TrackFile(k));
    if (!g_shotDir.empty()) {
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((g_shotDir + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            auto near3 = [](double a, double b) { return fabs(a - b) < 0.006; };
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                double x, y, z, q[4]; if (!ParseScreenshot(fd.cFileName, x, y, z, q)) continue;
                bool hit = false;
                for (auto& p : pins) if (near3(p.x, x) && near3(p.y, y) && near3(p.z, z)) { hit = true; break; }
                if (!hit && withTrack) for (auto& t : g_trk) if (near3(t.x, x) && near3(t.y, y) && near3(t.z, z)) { hit = true; break; }
                if (hit) n += BackupFileBytes(g_shotDir + L"\\" + fd.cFileName);
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    return n;
}
static void BackupLimitCheck(const std::wstring& keepDir, ULONGLONG incoming, bool beforeWrite) {
    if (!g_autoSaveRaid) return;
    std::wstring root = BackupRootDir(), why;
    if (g_backupLimitGb > 0 && ClearBackupFolderOk(root, &why)) {
        ULONGLONG cap = (ULONGLONG)g_backupLimitGb << 30, used = BackupDirSize(root) + incoming;
        if (used > cap && (!beforeWrite || g_backupLimitAuto)) {
            std::wstring usedLab = BackupSizeLabel(used), capLab = std::to_wstring(g_backupLimitGb) + L" GB";
            if (!g_backupLimitAuto) {
                Notice(L"Raid saves are over the " + capLab + L" limit (" + usedLab + L"). Oldest raids were not deleted (Warn Only).");
            } else {
                int n = 0;
                for (auto& r : BackupOldRaids(root, keepDir)) {
                    if (BackupDirSize(root) + incoming <= cap) break;
                    if (BackupDeleteOld(root, r.path, L"size limit")) n++;
                }
                used = BackupDirSize(root) + incoming; usedLab = BackupSizeLabel(used);
                if (n > 0) Notice(L"Raid saves were over " + capLab + L": " + std::to_wstring(n) + L" oldest raid folder(s) deleted (" + usedLab + L" left).");
                if (used > cap) Notice(L"Raid saves are still over " + capLab + L" (" + usedLab + L"). The newest raid folder was kept.");
            }
        }
    }
    if (!beforeWrite) {
        ULONGLONG need = keepDir.empty() ? 0 : BackupImageReserve();
        if (!BackupEnsureDisk(keepDir, need)) {
            if (!keepDir.empty() || !g_backupLowWarned) BackupLowNotice(L"Low disk space on the raid backup drive");
            g_backupLowWarned = true;
        }
    }
}
static void BackupLimitEnforce(const std::wstring& keepDir) { BackupLimitCheck(keepDir, 0, false); }
static bool BackupPreflight(const std::wstring& k, const std::vector<Pin>& pins, bool withTrack) {
    if (!g_autoSaveRaid) return false;
    ULONGLONG need = BackupEstimate(k, pins, withTrack);
    BackupLimitCheck(L"", need, true);
    if (BackupEnsureDisk(L"", need)) return true;
    BackupLowNotice(L"Raid backup skipped: low disk space");
    g_backupLowWarned = true;
    return false;
}
static bool BackupRenderAllowed(const std::wstring& dir) {
    std::wstring pending = g_ini + L".pending-raid-backups-off";
    if (GetFileAttributesW(pending.c_str()) != INVALID_FILE_ATTRIBUTES || IniD(L"pins", L"auto_save_raid", 0) == 0) {
        Log(L"overview: raid backups are off - image not saved"); return false;
    }
    if (!DirExists(dir)) { Log(L"overview: raid backup folder no longer exists - image not saved"); return false; }
    g_autoSaveRaid = true;
    ULONGLONG freeB = 0, totalB = 0;
    if (BackupDiskInfo(dir, freeB, totalB)) {
        // The image is reserved before the backup starts; only reclaim if the drive has since dropped.
        if (freeB >= BackupDiskFloor(totalB)) return true;
    }
    if (BackupEnsureDisk(dir, 0)) return true;
    Log(L"overview: low disk space - image not saved");
    return false;
}
static void BackupDeleteNew(const std::wstring& dir) {
    std::wstring root = BackupRootDir(), why;
    DWORD a = GetFileAttributesW(dir.c_str());
    if (!ClearBackupFolderOk(root, &why) || a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_REPARSE_POINT)) return;
    if (!BackupInside(root, dir) || BackupSamePath(root, dir) || BackupPathForbidden(dir)) return;
    BackupRemoveTree(dir);
}

static void BackupDiskTick() {
    static ULONGLONG last = 0; ULONGLONG now = GetTickCount64();
    if (!g_autoSaveRaid || (last && now - last < 60000)) return;
    last = now;
    ULONGLONG freeB = 0, totalB = 0;
    if (BackupDiskInfo(BackupRootDir(), freeB, totalB) && freeB >= BackupDiskFloor(totalB)) { g_backupLowWarned = false; return; }
    if (!BackupEnsureDisk(L"", 0) && !g_backupLowWarned) {
        BackupLowNotice(L"Low disk space on the raid backup drive");
        g_backupLowWarned = true;
    }
    Present();
}

// ---- summary map filters: "<mode>,<loot layers>,<poi mask>,<layer-style on mask>" given to the background renderer
static int RcMinimalLy() { return (1 << LY_TRACK) | (1 << LY_POI) | (1 << LY_EXTRACTS); }
static int RcCurrentLy() { int m = 0; for (int i = 0; i < LY_COUNT; i++) if (g_ly[i].on) m |= 1 << i; return m | (1 << LY_TRACK); }
static std::wstring RcFilterSpec(const std::wstring& mode) {
    wchar_t b[96]; if (mode == L"minimal") { swprintf(b, 96, L"flt=minimal,0,%d,%d", 1 | 2 | 8, RcMinimalLy()); return b; }
    if (mode == L"preset") { std::wstring p = IniGet(g_ini, L"recap", L"preset", L""); int a = 0, c = 0, d = 0; if (swscanf(p.c_str(), L"%d,%d,%d", &a, &c, &d) == 3) { swprintf(b, 96, L"flt=preset,%d,%d,%d", a, c, d | (1 << LY_TRACK)); return b; } }
    swprintf(b, 96, L"flt=current,%d,%d,%d", g_layers, g_poi, RcCurrentLy()); return b; }
// child renderer side: apply the spec to the globals (called by RenderOverviewFull after its own defaults)
static void RecapApplyFilter(const std::wstring& flt) {
    if (flt.rfind(L"flt=", 0) != 0) return; std::wstring s = flt.substr(4); size_t c = s.find(L','); if (c == std::wstring::npos) return; int a = 0, p = 0, l = 0;
    if (swscanf(s.c_str() + c + 1, L"%d,%d,%d", &a, &p, &l) != 3) return; g_layers = a & L_ALLMASK; g_poi = p; for (int i = 0; i < LY_COUNT; i++) g_ly[i].on = (l >> i) & 1; g_ly[LY_TRACK].on = true; g_trackOn = true; }

// ---- start the add-on for one raid backup folder
static bool RcLaunch(const std::wstring& dir, bool expectSummary, std::wstring* why = nullptr) {
    auto no = [&](const std::wstring& w) { if (why) *why = w; Log(L"recap: not started for %ls - %ls", dir.c_str(), w.c_str()); return false; };
    if (!RcInstalled()) return no(L"add-on files missing (" + RcScript() + L")");
#ifdef MMQ_PRIVATE
    std::wstring out = RcOutRoot(); if (RcForbidden(out)) return no(L"out_root is under VIDEO SHOTZ / !EFT\\Screenshots - refused");
#else
    std::wstring out = RcOutRoot(); if (RcForbidden(out)) return no(L"out_root is under Protected Videos / Protected\\Screenshots - refused");
#endif
    if (g_rc.output != L"shots" && RcFfmpeg().empty()) { if (g_rc.output == L"video") return no(L"ffmpeg.exe not found (set [recap] ffmpeg= or switch the output to screenshots)"); }
    if (!DirExists(out)) { if (out.compare(0, g_dir.size(), g_dir) == 0) QMkDirs(out); else return no(L"out_root " + out + L" is not available"); }
#ifdef MMQ_PRIVATE
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); std::wstring ps = std::wstring(sys) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    std::wstring ff = RcFfmpeg(); std::wstring cl = L"\"" + ps + L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + RcScript() + L"\" -BackupDir \"" + dir + L"\" -OutRoot \"" + out + L"\" -Output " + g_rc.output;
    if (g_rc.output != L"shots") cl += L" -Style clean";   // private build: pictures-only recap (3 s per screenshot, 1 s crossfades)
    if (!ff.empty() && !g_rc.ffmpeg.empty()) cl += L" -Ffmpeg \"" + ff + L"\""; if (expectSummary) cl += L" -ExpectSummary";
    STARTUPINFOW si = {sizeof si}; PROCESS_INFORMATION pi = {}; std::vector<wchar_t> buf(cl.begin(), cl.end()); buf.push_back(0);
    if (!CreateProcessW(ps.c_str(), buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | IDLE_PRIORITY_CLASS, nullptr, RcAddonDir().c_str(), &si, &pi)) return no(L"could not start PowerShell (error " + std::to_wstring(GetLastError()) + L")");
    CloseHandle(pi.hThread); g_rcProcs.push_back(pi.hProcess); Log(L"recap: started for %ls -> %ls (output %ls)", dir.c_str(), out.c_str(), g_rc.output.c_str()); return true; }
#else
    return no(L"the Raid recap add-on is not part of the open-source build"); }   // v0.7.0: no PowerShell is started by this build
#endif
static bool RcStartSummary(const std::wstring& dir, const std::wstring& k, const std::wstring& caption) {
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring cl = L"\"" + std::wstring(exe) + L"\" --overview-full " + k + L" \"" + dir + L"\" \"" + caption + L"\" " + RcFilterSpec(g_rc.summary);
    STARTUPINFOW si = {sizeof si}; PROCESS_INFORMATION pi = {}; std::vector<wchar_t> buf(cl.begin(), cl.end()); buf.push_back(0);
    if (!CreateProcessW(exe, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, g_dir.c_str(), &si, &pi)) { Log(L"recap: summary map renderer not started (error %lu)", GetLastError()); return false; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return true; }
// BackupPins hook: only for a finished raid (new raid auto-clear, Clear pins), only when the add-on is switched on
static void RecapOnBackup(const std::wstring& dir, const std::wstring& k, const std::wstring& caption, const wchar_t* reason) {
    if (!g_autoSaveRaid) { if (g_rc.enabled && !g_rcSkipOnce) Log(L"recap: raid backups are off - no recap made"); return; }
    if (!g_rc.enabled || g_rcSkipOnce) return; std::wstring r = reason ? reason : L""; if (r.rfind(L"new raid", 0) != 0 && r != L"Clear pins") return;
    bool sum = g_rc.summary != L"off"; if (sum) RcStartSummary(dir, k, caption + L"   (raid summary)"); RcLaunch(dir, sum); }
// MMQ start: raid folders made since the add-on was switched on (e.g. MMQ was closed when the raid ended), newest 5, only where no output folder exists yet
static void RecapCatchUp() {
    if (!g_autoSaveRaid) { if (g_rc.enabled) Log(L"recap: raid backups are off - startup catch-up skipped"); return; }
    if (!g_rc.enabled || !RcInstalled()) return; ULONGLONG since = (ULONGLONG)_wtoi64(IniGet(g_ini, L"recap", L"since", L"0").c_str()); if (!since) return;
    std::vector<std::pair<ULONGLONG, std::wstring>> v; WIN32_FIND_DATAW fd; std::wstring root = BackupRootDir(); HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue; ULONGLONG t = ((ULONGLONG)fd.ftCreationTime.dwHighDateTime << 32) | fd.ftCreationTime.dwLowDateTime;
        if (t > since && !DirExists(RcOutRoot() + L"\\" + fd.cFileName)) v.push_back({t, fd.cFileName}); } while (FindNextFileW(h, &fd)); FindClose(h);
    std::sort(v.begin(), v.end()); if (v.size() > 5) v.erase(v.begin(), v.end() - 5);
    for (auto& e : v) RcLaunch(root + L"\\" + e.second, GetFileAttributesW((root + L"\\" + e.second + L"\\raid_summary_map.png").c_str()) != INVALID_FILE_ATTRIBUTES); }

// ---- tray: Options (advanced)
static std::wstring RcStatusText() {
    std::wstring t = g_rc.enabled ? L"ON" : L"off"; if (!RcInstalled()) return L"Add-on files not found in addons\\RaidRecap - cannot be turned on";
    std::wstring ff = RcFfmpeg(); if (!g_autoSaveRaid) t += L"   raid backups are off - new raids are not recapped; existing backups can still be recapped"; t += L"   output " + RcOutRoot(); if (g_rc.output != L"shots") t += ff.empty() ? L"   (ffmpeg.exe not found - needed for the video)" : L"   ffmpeg ok"; if (RecapBusy()) t += L"   (rendering now)"; return t; }
static void RecapTrayAppend(HMENU m) {
#if defined(MMQ_OSS) && !defined(MMQ_PRIVATE)
    (void)m; return;   // v0.7.0: the Raid recap add-on is not part of the open-source build (no menu entry)
#endif
    HMENU o = CreatePopupMenu(), r = CreatePopupMenu(); bool inst = RcInstalled();
    AppendMenuW(r, MF_STRING | MF_GRAYED, ID_RC_STATUS, RcStatusText().c_str()); AppendMenuW(r, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(r, MF_STRING | (g_rc.enabled ? MF_CHECKED : 0) | (inst ? 0 : MF_GRAYED), ID_RC_ENABLE, L"Make a recap after each raid (off by default; only while MMQ runs)");
    AppendMenuW(r, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(r, MF_STRING | (g_rc.output == L"video" ? MF_CHECKED : 0), ID_RC_OUT_VIDEO, L"Output: recap video (playbyplay.mp4)");
    AppendMenuW(r, MF_STRING | (g_rc.output == L"shots" ? MF_CHECKED : 0), ID_RC_OUT_SHOTS, L"Output: screenshots folder + zip");
    AppendMenuW(r, MF_STRING | (g_rc.output == L"both" ? MF_CHECKED : 0), ID_RC_OUT_BOTH, L"Output: both");
    AppendMenuW(r, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(r, MF_STRING | (g_rc.summary == L"off" ? MF_CHECKED : 0), ID_RC_MAP_OFF, L"Raid summary map: off");
    AppendMenuW(r, MF_STRING | (g_rc.summary == L"minimal" ? MF_CHECKED : 0), ID_RC_MAP_MIN, L"Raid summary map: minimal (POIs + extracts + route)");
    AppendMenuW(r, MF_STRING | (g_rc.summary == L"current" ? MF_CHECKED : 0), ID_RC_MAP_CUR, L"Raid summary map: use my current filters at raid end");
    AppendMenuW(r, MF_STRING | (g_rc.summary == L"preset" ? MF_CHECKED : 0), ID_RC_MAP_PRESET, L"Raid summary map: my saved preset");
    AppendMenuW(r, MF_STRING, ID_RC_SAVEPRESET, L"Save my current filters as the preset");
    AppendMenuW(r, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(r, MF_STRING | (inst ? 0 : MF_GRAYED), ID_RC_NOW, L"Make a recap of the latest raid backup now"); AppendMenuW(r, MF_STRING, ID_RC_OPEN, L"Open the recap folder");
    AppendMenuW(o, MF_POPUP, (UINT_PTR)r, g_rc.enabled ? L"Raid recap add-on (ON)" : L"Raid recap add-on (optional, off)");
    AppendMenuW(o, MF_STRING, ID_RC_CLEARSHOTS, L"Clear screenshots...");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)o, L"Options (advanced)"); }
static std::wstring RcFmtSize(ULONGLONG b) { wchar_t t[40]; if (b >= 1048576) swprintf(t, 40, L"%.1f MB", b / 1048576.0); else swprintf(t, 40, L"%.0f KB", b / 1024.0); return t; }
static void ClearShotsUi() {
    std::wstring why; if (!ClearShotsFolderOk(g_shotDir, &why)) { MessageBoxW(g_hwnd, (L"Clear screenshots: nothing was touched.\n\n" + why).c_str(), L"Mini Map Quest - Clear screenshots", MB_OK | MB_ICONINFORMATION); return; }
    if (RecapBusy()) { MessageBoxW(g_hwnd, L"A raid recap is being made right now. Clear screenshots is paused so the recap keeps its frames.\n\nTry again when it has finished (Options > Raid recap add-on shows the state).", L"Mini Map Quest - Clear screenshots", MB_OK | MB_ICONINFORMATION); return; }
    std::vector<ShotFile> v = ClearShotsList(g_shotDir); if (v.empty()) { MessageBoxW(g_hwnd, (L"No .png / .jpg images in\n" + g_shotDir + L"\n\nNothing to clear.").c_str(), L"Mini Map Quest - Clear screenshots", MB_OK | MB_ICONINFORMATION); return; }
    ULONGLONG tot = 0; for (auto& f : v) tot += f.size; bool rec = GetDriveTypeW((g_shotDir.substr(0, 3)).c_str()) == DRIVE_FIXED; bool pend = !g_pins.empty() || !g_trk.empty();
    std::wstring q = L"Delete " + std::to_wstring(v.size()) + L" screenshot image(s), " + RcFmtSize(tot) + L", from\n" + g_shotDir + L"\n\n" + (rec ? L"They go to the Recycle Bin (you can restore them from there)." : L"This drive has no Recycle Bin: they are deleted PERMANENTLY.");
    q += L"\nOnly .png / .jpg files directly in that folder are removed. Nothing else is touched.";
    if (pend) q += g_autoSaveRaid ? L"\n\nYour current pins / route are backed up first (with their screenshots) so a later recap does not lose its frames." : L"\n\nRaid backups are off: your pins / route and these screenshots will not be backed up first.";
    q += L"\n\nDelete them?"; if (MessageBoxW(g_hwnd, q.c_str(), L"Mini Map Quest - Clear screenshots", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) { Notice(L"Clear screenshots: cancelled"); return; }
    if (RecapBusy()) { Notice(L"Clear screenshots: a recap started meanwhile - nothing deleted"); return; }
    if (pend && g_autoSaveRaid) { g_rcSkipOnce = true; BackupPins(g_pinsMap, g_pins, true, g_raid, L"Clear screenshots"); g_rcSkipOnce = false; }
    v = ClearShotsList(g_shotDir); int n = 0; bool ok = ClearShotsDelete(v, rec, n); Notice(ok ? L"Clear screenshots: " + std::to_wstring(n) + (rec ? L" image(s) sent to the Recycle Bin" : L" image(s) deleted") : L"Clear screenshots: not everything could be removed (see the log)"); Present(); }
static bool RecapTrayCmd(int id) {
    if (id == ID_RC_CLEARSHOTS) { ClearShotsUi(); return true; }
    if (id < ID_RC_ENABLE || id > ID_RC_STATUS) return false;
    auto S = [&](const wchar_t* k, const wchar_t* v) { IniSet(L"recap", k, v); };
    if (id == ID_RC_ENABLE) { if (!g_rc.enabled) { if (!RcInstalled()) { Notice(L"Raid recap add-on files are missing (addons\\RaidRecap)"); return true; }
            g_rc.enabled = true; S(L"enabled", L"1"); FILETIME ft; GetSystemTimeAsFileTime(&ft); S(L"since", std::to_wstring(((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime).c_str());
            if (!g_autoSaveRaid) { Notice(L"Raid recap is on, but raid backups are off. Turn on Save raid backups in Map Control to recap new raids."); return true; }
            Notice(L"Raid recap ON: after each finished raid a recap is made in " + RcOutRoot() + (g_rc.output != L"shots" && RcFfmpeg().empty() ? L"  (ffmpeg.exe not found - the video needs it)" : L"")); }
        else { g_rc.enabled = false; S(L"enabled", L"0"); Notice(L"Raid recap OFF (a recap already rendering finishes on its own)"); } return true; }
    if (id == ID_RC_OUT_VIDEO || id == ID_RC_OUT_SHOTS || id == ID_RC_OUT_BOTH) { g_rc.output = id == ID_RC_OUT_VIDEO ? L"video" : id == ID_RC_OUT_SHOTS ? L"shots" : L"both"; S(L"output", g_rc.output.c_str()); Notice(L"Raid recap output: " + g_rc.output); return true; }
    if (id >= ID_RC_MAP_OFF && id <= ID_RC_MAP_PRESET) { g_rc.summary = id == ID_RC_MAP_OFF ? L"off" : id == ID_RC_MAP_MIN ? L"minimal" : id == ID_RC_MAP_CUR ? L"current" : L"preset";
        if (g_rc.summary == L"preset" && IniGet(g_ini, L"recap", L"preset", L"").empty()) { g_rc.summary = L"current"; Notice(L"No preset saved yet - using your current filters (use 'Save my current filters as the preset')"); }
        else Notice(L"Raid summary map: " + g_rc.summary); S(L"summary_map", g_rc.summary.c_str()); return true; }
    if (id == ID_RC_SAVEPRESET) { wchar_t b[64]; swprintf(b, 64, L"%d,%d,%d", g_layers, g_poi, RcCurrentLy()); S(L"preset", b); Notice(L"Recap preset saved from your current filters (loot, POI, layers)"); return true; }
    if (id == ID_RC_OPEN) { std::wstring o = RcOutRoot(); QMkDirs(o); ShellExecuteW(nullptr, L"open", o.c_str(), nullptr, nullptr, SW_SHOWNORMAL); return true; }
    if (id == ID_RC_NOW) { std::wstring best; ULONGLONG bt = 0; WIN32_FIND_DATAW fd; std::wstring root = BackupRootDir(); HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) { do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue; ULONGLONG t = ((ULONGLONG)fd.ftCreationTime.dwHighDateTime << 32) | fd.ftCreationTime.dwLowDateTime; if (t > bt) { bt = t; best = fd.cFileName; } } while (FindNextFileW(h, &fd)); FindClose(h); }
        std::wstring why; if (best.empty()) Notice(g_autoSaveRaid ? L"No raid backups yet (the raid save folder is empty)" : L"Raid backups are off, and there are no saved raid backups to recap. Turn on Save raid backups in Map Control."); else if (RcLaunch(root + L"\\" + best, GetFileAttributesW((root + L"\\" + best + L"\\raid_summary_map.png").c_str()) != INVALID_FILE_ATTRIBUTES, &why)) Notice(L"Recap started for " + best + (g_autoSaveRaid ? L"" : L" (existing backup; raid backups are off)") + L" (runs quietly in the background; waits while Tarkov is running)"); else Notice(L"Recap not started: " + why); return true; }
    return true; }

// ---- self-tests: --clearshots-selftest <dir> (temp folders only) and --recap-selftest <dir>
static int ClearShotsSelfTest(const std::wstring& dir) {
    QMkDirs(dir); FILE* f = _wfopen((dir + L"\\clearshots_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) { fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); fflush(f); } };
    std::wstring root = dir + L"\\cs_" + std::to_wstring(GetTickCount64()), shots = root + L"\\Screenshots", other = root + L"\\Other", sub = shots + L"\\sub";
    QMkDirs(shots); QMkDirs(other); QMkDirs(sub);
    auto W = [&](const std::wstring& p, const char* data) { FILE* g = _wfopen(p.c_str(), L"wb"); if (g) { fwrite(data, 1, strlen(data), g); fclose(g); } };
    W(shots + L"\\a.png", "1234567890"); W(shots + L"\\b.jpg", "12345"); W(shots + L"\\c.jpeg", "123"); W(shots + L"\\E.PNG", "12"); W(shots + L"\\notes.txt", "keep"); W(shots + L"\\d.bmp", "keep"); W(sub + L"\\f.png", "keep"); W(other + L"\\x.png", "keep");
    std::vector<ShotFile> v = ClearShotsList(shots); ULONGLONG tot = 0; for (auto& s : v) tot += s.size;
    C(v.size() == 4 && tot == 20, L"lists only .png/.jpg/.jpeg directly in the folder (4 files, 20 bytes): " + std::to_wstring(v.size()) + L" / " + std::to_wstring(tot));
    std::wstring why;
#ifdef MMQ_PRIVATE
    bool r0 = ClearShotsFolderOk(L"D:\\!EFT\\Screenshots", &why); C(!r0 && !why.empty(), L"refuses D:\\!EFT\\Screenshots: " + why); C(!ClearShotsFolderOk(L"d:\\!eft", &why), L"refuses D:\\!EFT itself (any case)");
    C(!ClearShotsFolderOk(L"D:/!EFT/sub/../Screenshots", &why), L"refuses D:\\!EFT written with / and ..");
    C(!ClearShotsFolderOk(L"D:\\!EFT\\VIDEO SHOTZ", &why) && !ClearShotsFolderOk(L"E:\\x\\VIDEO SHOTZ\\a", &why), L"refuses VIDEO SHOTZ anywhere");
#else
    bool r0 = ClearShotsFolderOk(L"D:\\Protected\\Screenshots", &why); C(!r0 && !why.empty(), L"refuses D:\\Protected\\Screenshots: " + why); C(!ClearShotsFolderOk(L"d:\\protected", &why), L"refuses D:\\Protected itself (any case)");
    C(!ClearShotsFolderOk(L"D:/Protected/sub/../Screenshots", &why), L"refuses D:\\Protected written with / and ..");
    C(!ClearShotsFolderOk(L"D:\\Protected\\Protected Videos", &why) && !ClearShotsFolderOk(L"E:\\x\\Protected Videos\\a", &why), L"refuses Protected Videos anywhere");
#endif
    C(!ClearShotsFolderOk(L"C:\\", &why) && !ClearShotsFolderOk(L"", &why) && !ClearShotsFolderOk(L"Screenshots", &why), L"refuses a drive root, an empty and a relative path");
    C(!ClearShotsFolderOk(root + L"\\does_not_exist", &why), L"refuses a folder that does not exist"); why.clear(); bool okf = ClearShotsFolderOk(shots, &why); C(okf, L"accepts the temp screenshot folder: " + why);
    std::wstring jn = root + L"\\junc"; std::wstring cmd = L"cmd /c mklink /J \"" + jn + L"\" \"" + other + L"\" >nul"; _wsystem(cmd.c_str());
#ifdef MMQ_PRIVATE
    if (GetFileAttributesW(jn.c_str()) != INVALID_FILE_ATTRIBUTES) { std::wstring fp = RcFinalPath(jn); C(fp.size() > 5 && fp.find(L"\\other") != std::wstring::npos, L"a junction resolves to its real folder (so a link into D:\\!EFT would be refused): " + fp); } else C(true, L"(junction not creatable here - skipped)");
#else
    if (GetFileAttributesW(jn.c_str()) != INVALID_FILE_ATTRIBUTES) { std::wstring fp = RcFinalPath(jn); C(fp.size() > 5 && fp.find(L"\\other") != std::wstring::npos, L"a junction resolves to its real folder (so a link into D:\\Protected would be refused): " + fp); } else C(true, L"(junction not creatable here - skipped)");
#endif
    HANDLE mx = CreateMutexW(nullptr, FALSE, L"Local\\RaidPlayByPlay_Render"); C(RecapBusy(), L"detects a running recap render (RaidPlayByPlay_Render mutex)"); if (mx) CloseHandle(mx); C(!RecapBusy(), L"not busy when no render runs");
    int n = 0; bool ok = ClearShotsDelete(v, false, n);
    C(ok && n == 4 && GetFileAttributesW((shots + L"\\a.png").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW((shots + L"\\E.PNG").c_str()) == INVALID_FILE_ATTRIBUTES, L"the 4 images were deleted (temp folder, no Recycle Bin used in the test)");
    C(GetFileAttributesW((shots + L"\\notes.txt").c_str()) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW((shots + L"\\d.bmp").c_str()) != INVALID_FILE_ATTRIBUTES, L"other file types in the folder are untouched (txt, bmp)");
    C(GetFileAttributesW((sub + L"\\f.png").c_str()) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW((other + L"\\x.png").c_str()) != INVALID_FILE_ATTRIBUTES, L"sub-folders and other folders are untouched");
    C(ClearShotsList(shots).empty(), L"a second run finds nothing");
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 1 : 0; }
static int RecapSelfTest(const std::wstring& dir) {
    QMkDirs(dir); FILE* f = _wfopen((dir + L"\\recap_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) { fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); fflush(f); } };
    std::wstring ini = g_ini; g_ini = dir + L"\\recap_test.ini"; DeleteFileW(g_ini.c_str()); std::wstring dsave = g_dir; g_dir = dir + L"\\fakemmq"; QMkDirs(g_dir);
    RcLoad(); C(!g_rc.enabled && g_rc.output == L"video" && g_rc.summary == L"minimal", L"defaults: add-on OFF, output video, summary map minimal");
    C(IniGet(g_ini, L"recap", L"enabled", L"?") == L"0", L"defaults are written to the ini once ([recap] enabled=0)"); C(RcOutRoot() == g_dir + L"\\recaps", L"default output folder is inside the MMQ folder (relative, works on any PC)");
    C(!RcInstalled(), L"no add-on files -> cannot be switched on / started"); std::wstring why; bool l1 = RcLaunch(g_dir + L"\\pin_backups\\x", false, &why); C(!l1 && !why.empty(), L"start refused without add-on files: " + why);
    g_rc.enabled = false; RecapOnBackup(g_dir + L"\\pin_backups\\x", L"customs", L"c", L"Clear pins"); C(g_rcProcs.empty(), L"with the add-on off a raid backup starts nothing");
#ifdef MMQ_PRIVATE
    C(RcForbidden(L"D:\\!EFT\\VIDEO SHOTZ\\raid1") && RcForbidden(L"D:\\!EFT\\Screenshots") && RcForbidden(L"E:\\!EFT\\Screenshots\\a") && !RcForbidden(L"D:\\Other\\recaps"), L"out_root under VIDEO SHOTZ / !EFT\\Screenshots is forbidden");
    g_rc.outRoot = L"D:\\!EFT\\VIDEO SHOTZ"; QMkDirs(RcAddonDir()); { FILE* g = _wfopen(RcScript().c_str(), L"wb"); if (g) { fputs("# test", g); fclose(g); } }
    why.clear(); bool l2 = RcLaunch(g_dir + L"\\pin_backups\\x", false, &why); C(RcInstalled() && !l2 && why.find(L"VIDEO SHOTZ") != std::wstring::npos, L"start refused for out_root under VIDEO SHOTZ: " + why); g_rc.outRoot.clear();
    { g_rc.output = L"shots"; g_rc.outRoot.clear(); std::wstring marker = g_dir + L"\\launched.txt"; DeleteFileW(marker.c_str());   // fake add-on script: records its arguments, proves MMQ starts it hidden with the right switches
      FILE* g = _wfopen(RcScript().c_str(), L"wb"); if (g) { fputs("param([string]$BackupDir,[string]$OutRoot,[string]$Output,[switch]$ExpectSummary,[string]$Ffmpeg) \"$BackupDir|$OutRoot|$Output|$ExpectSummary\" | Set-Content -LiteralPath (Join-Path (Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path))) 'launched.txt')", g); fclose(g); }
      why.clear(); bool l3 = RcLaunch(g_dir + L"\\pin_backups\\Customs_x", true, &why); C(l3 && g_rcProcs.size() == 1, L"add-on starts (hidden powershell) when asked: " + why);
      if (l3) { WaitForSingleObject(g_rcProcs[0], 30000); std::string raw; bool got = ReadAll(marker, raw); std::wstring w = Utf8(raw); C(got && w.find(L"pin_backups\\Customs_x|") != std::wstring::npos && w.find(L"\\recaps|shots|True") != std::wstring::npos, L"it received -BackupDir, -OutRoot (default recaps folder inside MMQ), -Output shots, -ExpectSummary: " + w); RecapBusy(); }
      C(DirExists(g_dir + L"\\recaps"), L"the default recap folder is created inside the MMQ folder"); g_rc.output = L"video"; }
#else
    C(RcForbidden(L"D:\\Protected\\Protected Videos\\raid1") && RcForbidden(L"D:\\Protected\\Screenshots") && RcForbidden(L"E:\\Protected\\Screenshots\\a") && !RcForbidden(L"D:\\Other\\recaps"), L"out_root under Protected Videos / Protected\\Screenshots is forbidden");
    g_rc.outRoot = L"D:\\Protected\\Protected Videos"; QMkDirs(RcAddonDir()); { FILE* g = _wfopen(RcScript().c_str(), L"wb"); if (g) { fputs("# test", g); fclose(g); } }
    why.clear(); bool l2 = RcLaunch(g_dir + L"\\pin_backups\\x", false, &why); C(RcInstalled() && !l2 && why.find(L"Protected Videos") != std::wstring::npos, L"start refused for out_root under Protected Videos: " + why); g_rc.outRoot.clear();
#ifdef MMQ_PRIVATE
    { g_rc.output = L"shots"; g_rc.outRoot.clear(); std::wstring marker = g_dir + L"\\launched.txt"; DeleteFileW(marker.c_str());   // fake add-on script: records its arguments, proves MMQ starts it hidden with the right switches
      FILE* g = _wfopen(RcScript().c_str(), L"wb"); if (g) { fputs("param([string]$BackupDir,[string]$OutRoot,[string]$Output,[switch]$ExpectSummary,[string]$Ffmpeg) \"$BackupDir|$OutRoot|$Output|$ExpectSummary\" | Set-Content -LiteralPath (Join-Path (Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path))) 'launched.txt')", g); fclose(g); }
      why.clear(); bool l3 = RcLaunch(g_dir + L"\\pin_backups\\Customs_x", true, &why); C(l3 && g_rcProcs.size() == 1, L"add-on starts (hidden powershell) when asked: " + why);
      if (l3) { WaitForSingleObject(g_rcProcs[0], 30000); std::string raw; bool got = ReadAll(marker, raw); std::wstring w = Utf8(raw); C(got && w.find(L"pin_backups\\Customs_x|") != std::wstring::npos && w.find(L"\\recaps|shots|True") != std::wstring::npos, L"it received -BackupDir, -OutRoot (default recaps folder inside MMQ), -Output shots, -ExpectSummary: " + w); RecapBusy(); }
      C(DirExists(g_dir + L"\\recaps"), L"the default recap folder is created inside the MMQ folder"); g_rc.output = L"video"; }
#endif
#endif
    std::wstring mn = RcFilterSpec(L"minimal"); int a = -1, p = -1, l = -1; swscanf(mn.c_str(), L"flt=minimal,%d,%d,%d", &a, &p, &l);
    C(a == 0 && p == (1 | 2 | 8) && l == ((1 << LY_TRACK) | (1 << LY_POI) | (1 << LY_EXTRACTS)), L"minimal filter = route + POI labels + extracts only, no loot, no spawns, no pins: " + mn);
    g_layers = 5; g_poi = 77; g_ly[LY_LOOT].on = false; g_ly[LY_QUESTS].on = true; std::wstring cu = RcFilterSpec(L"current"); swscanf(cu.c_str(), L"flt=current,%d,%d,%d", &a, &p, &l);
    C(a == 5 && p == 77 && !((l >> LY_LOOT) & 1) && ((l >> LY_QUESTS) & 1) && ((l >> LY_TRACK) & 1), L"'current' filter carries my loot / POI / layer state (route always on): " + cu);
    IniSet(L"recap", L"preset", L"3,15,9"); std::wstring pr = RcFilterSpec(L"preset"); swscanf(pr.c_str(), L"flt=preset,%d,%d,%d", &a, &p, &l); C(a == 3 && p == 15 && (l & 9) == 9 && ((l >> LY_TRACK) & 1), L"saved preset is used: " + pr);
    IniSet(L"recap", L"preset", L""); std::wstring pr2 = RcFilterSpec(L"preset"); C(pr2.rfind(L"flt=current", 0) == 0, L"empty preset falls back to current filters");
    g_layers = 0; g_poi = 3; for (int i = 0; i < LY_COUNT; i++) g_ly[i].on = true; RecapApplyFilter(L"flt=minimal,0,11,49"); C(g_poi == 11 && g_ly[LY_TRACK].on && g_ly[LY_POI].on && g_ly[LY_EXTRACTS].on && !g_ly[LY_LOOT].on && !g_ly[LY_SPAWNS].on && !g_ly[LY_PINS].on && g_trackOn, L"the renderer applies a filter spec to the layer switches");
    g_ini = ini; g_dir = dsave; if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 1 : 0; }

// ---- screenshot storage limiter: EFT Screenshots + MMQ pin_backups
static int g_storeCapGb = 10; static bool g_storeTrim = false;
struct StoreStat { int files = 0; ULONGLONG bytes = 0; std::wstring path; bool ok = false; };
static StoreStat g_storeEft, g_storePin; static ULONGLONG g_storeTick = 0;
static bool StorageImageName(const std::wstring& name) {
    std::wstring ln = Lower(name); size_t d = ln.find_last_of(L'.'); if (d == std::wstring::npos) return false;
    std::wstring ext = ln.substr(d); return ext == L".png" || ext == L".jpg" || ext == L".jpeg";
}
static bool StorageLooksOk(const std::wstring& dir, bool eft) {
    std::wstring s = Lower(RcLowerNorm(dir));
    if (eft) return s.find(L"screenshot") != std::wstring::npos;
    size_t sl = s.find_last_of(L'\\'); std::wstring leaf = sl == std::wstring::npos ? s : s.substr(sl + 1);
    return leaf.find(L"pin_backups") != std::wstring::npos;
}
static bool StorageFolderOk(const std::wstring& dir, bool eft, std::wstring* why) {
    if (eft) { if (!ClearShotsFolderOk(dir, why)) return false; }
    else { if (!ClearBackupFolderOk(dir, why)) return false; }
    if (!StorageLooksOk(dir, eft)) { if (why) *why = eft ? L"the folder does not look like a Screenshots folder" : L"the folder does not look like a pin_backups folder"; return false; }
    return true;
}
static bool StorageLocked(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return false; }
    DWORD e = GetLastError(); return e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION;
}
struct StoreFile { std::wstring path; ULONGLONG size = 0; FILETIME written{}; };
static void StorageCollect(const std::wstring& dir, bool recurse, std::vector<StoreFile>& out) {
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        std::wstring p = dir + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (recurse) StorageCollect(p, true, out); continue; }
        if (!StorageImageName(fd.cFileName)) continue;
        StoreFile f; f.path = p; f.size = ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; f.written = fd.ftLastWriteTime; out.push_back(f);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
static StoreStat StorageScan(const std::wstring& dir, bool eft) {
    StoreStat s; s.path = dir; std::wstring why; if (!StorageFolderOk(dir, eft, &why)) return s;
    std::vector<StoreFile> v; StorageCollect(dir, !eft, v); s.ok = true; s.files = (int)v.size(); for (auto& f : v) s.bytes += f.size; return s;
}
static void StorageLoad() {
    int gb = (int)IniD(L"storage", L"cap_gb", 10); g_storeCapGb = (gb == 5 || gb == 10 || gb == 20) ? gb : 10;
    if (IniGet(g_ini, L"storage", L"cap_gb", L"").empty()) IniSet(L"storage", L"cap_gb", L"10");
    if (IniGet(g_ini, L"storage", L"auto_trim", L"").empty()) IniSet(L"storage", L"auto_trim", L"0");
    g_storeTrim = IniD(L"storage", L"auto_trim", 0) != 0;
}
static int StorageDeleteOldest(const std::wstring& dir, bool eft, ULONGLONG cap, int& skipped) {
    skipped = 0; std::wstring why; if (!StorageFolderOk(dir, eft, &why)) return 0;
    std::vector<StoreFile> v; StorageCollect(dir, !eft, v);
    std::sort(v.begin(), v.end(), [](const StoreFile& a, const StoreFile& b) { LONG c = CompareFileTime(&a.written, &b.written); if (c) return c < 0; return Lower(a.path) < Lower(b.path); });
    ULONGLONG used = 0; for (auto& f : v) used += f.size; int n = 0;
    for (auto& f : v) {
        if (used <= cap) break;
        if (StorageLocked(f.path)) { skipped++; continue; }
        if (DeleteFileW(f.path.c_str())) { used -= std::min(used, f.size); n++; }
        else skipped++;
    }
    return n;
}
static void StorageRemoveEmptyDirs(const std::wstring& root) {
    std::vector<std::wstring> dirs, stack; stack.push_back(root);
    while (!stack.empty()) {
        std::wstring dir = stack.back(); stack.pop_back(); WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) continue;
        do { if (fd.cFileName[0] == L'.' && (fd.cFileName[1] == 0 || (fd.cFileName[1] == L'.' && fd.cFileName[2] == 0))) continue;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) { std::wstring p = dir + L"\\" + fd.cFileName; dirs.push_back(p); stack.push_back(p); }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(dirs.begin(), dirs.end(), [](const std::wstring& a, const std::wstring& b) { return a.size() > b.size(); });
    for (auto& d : dirs) RemoveDirectoryW(d.c_str());   // only succeeds when the raid folder is empty
}
static void StorageTick() {
    ULONGLONG now = GetTickCount64(); if (g_storeTick && now - g_storeTick < 4000) return; g_storeTick = now;
    g_storeEft = StorageScan(g_shotDir, true);
    g_storePin = StorageScan(BackupRootDir(), false);
    if (!g_storeTrim) return;
    ULONGLONG cap = (ULONGLONG)g_storeCapGb << 30; int skip = 0;
    if (g_storeEft.ok && g_storeEft.bytes > cap) StorageDeleteOldest(g_storeEft.path, true, cap, skip);
    if (g_autoSaveRaid && g_storePin.ok && g_storePin.bytes > cap) { StorageDeleteOldest(g_storePin.path, false, cap, skip); StorageRemoveEmptyDirs(g_storePin.path); }
    g_storeEft = StorageScan(g_shotDir, true); g_storePin = StorageScan(BackupRootDir(), false);
}
static bool StorageOverCap() {
    ULONGLONG cap = (ULONGLONG)g_storeCapGb << 30;
    return (g_storeEft.ok && g_storeEft.bytes > cap) || (g_storePin.ok && g_storePin.bytes > cap);
}
static std::wstring StorageAlertText() { return L"STORAGE OVER CAP"; }
static std::wstring StorageLine(int which) {
    if (which == 0) return g_storeEft.ok ? (L"EFT Screenshots: " + std::to_wstring(g_storeEft.files) + L" files, " + BackupSizeLabel(g_storeEft.bytes)) : L"EFT Screenshots: folder not ready";
    if (which == 1) return g_storePin.ok ? (L"MMQ pin_backups: " + std::to_wstring(g_storePin.files) + L" files, " + BackupSizeLabel(g_storePin.bytes)) : L"MMQ pin_backups: folder not ready";
    if (which == 2) return L"Storage cap: " + std::to_wstring(g_storeCapGb) + L" GB per folder   (click: next)";
    return g_storeTrim ? L"Auto-trim: ON (oldest images first)" : L"Auto-trim: OFF (alert only)";
}
static void StorageCycleCap() { g_storeCapGb = g_storeCapGb == 5 ? 10 : g_storeCapGb == 10 ? 20 : 5; IniSet(L"storage", L"cap_gb", std::to_wstring(g_storeCapGb)); Notice(L"Storage cap: " + std::to_wstring(g_storeCapGb) + L" GB"); }
static void StorageToggleTrim() { g_storeTrim = !g_storeTrim; IniSet(L"storage", L"auto_trim", g_storeTrim ? L"1" : L"0"); Notice(g_storeTrim ? L"Storage auto-trim: ON" : L"Storage auto-trim: OFF (alert only)"); }
static int StorageClearImages(const std::wstring& dir, bool eft, int& skipped, std::wstring* why) {
    skipped = 0; if (!StorageFolderOk(dir, eft, why)) return -1;
    std::vector<StoreFile> v; StorageCollect(dir, !eft, v); int n = 0;
    for (auto& f : v) {
        if (StorageLocked(f.path)) { skipped++; continue; }
        if (DeleteFileW(f.path.c_str())) n++; else skipped++;
    }
    if (!eft) StorageRemoveEmptyDirs(dir);
    if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) { if (why) *why = L"the folder itself disappeared - stopped"; return -1; }
    return n;
}
static void StorageClearAsk(bool eft) {
    StorageTick(); StoreStat& s = eft ? g_storeEft : g_storePin; std::wstring dir = eft ? g_shotDir : BackupRootDir(); std::wstring why;
    if (!StorageFolderOk(dir, eft, &why)) { MessageBoxW(g_hwnd, (L"Nothing was deleted.\n\n" + why).c_str(), L"Mini Map Quest - Storage", MB_OK | MB_ICONINFORMATION); return; }
    s = StorageScan(dir, eft);
    std::wstring q = L"Delete " + std::to_wstring(s.files) + L" screenshot image(s), " + BackupSizeLabel(s.bytes) + L", from\n" + dir +
        L"\n\nOnly .png / .jpg / .jpeg files are removed. The folder itself and other files stay. Locked files are skipped.\n\nDelete them?";
    if (MessageBoxW(g_hwnd, q.c_str(), eft ? L"Mini Map Quest - Clear EFT Screenshots" : L"Mini Map Quest - Clear MMQ Pin Backups", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) { Notice(L"Storage clear cancelled"); return; }
    int skipped = 0; int n = StorageClearImages(dir, eft, skipped, &why);
    if (n < 0) Notice(L"Storage clear skipped: " + why);
    else Notice(std::wstring(eft ? L"EFT Screenshots: " : L"MMQ pin_backups: ") + std::to_wstring(n) + L" deleted, " + std::to_wstring(skipped) + L" skipped");
    g_storeTick = 0; StorageTick();
}
static bool StorageWriteTiny(const std::wstring& path, const char* body) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; WriteFile(h, body, (DWORD)strlen(body), &w, nullptr); CloseHandle(h); return true;
}
static int StorageSelfTest(const std::wstring& outdir) {
    int fails = 0, checks = 0; FILE* f = _wfopen((outdir + L"\\storage_selftest.txt").c_str(), L"w, ccs=UTF-8");
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); };
    std::wstring why;
    C(!StorageFolderOk(L"", true, &why) && !StorageFolderOk(L"C:\\", true, &why) && !StorageFolderOk(L"Screenshots", true, &why), L"storage refuses empty, drive-root, and relative screenshot paths");
    std::wstring root = outdir + L"\\store_tmp"; QMkDirs(root);
    std::wstring shots = root + L"\\Screenshots", pins = root + L"\\pin_backups", other = root + L"\\Documents";
    QMkDirs(shots); QMkDirs(pins); QMkDirs(other);
    why.clear(); C(StorageFolderOk(shots, true, &why), L"temp Screenshots folder is accepted: " + why);
    why.clear(); C(StorageFolderOk(pins, false, &why), L"temp pin_backups folder is accepted: " + why);
    why.clear(); C(!StorageFolderOk(other, true, &why) && !StorageFolderOk(other, false, &why), L"a folder that is not Screenshots or pin_backups is refused");
    StorageWriteTiny(shots + L"\\old.png", "old"); StorageWriteTiny(shots + L"\\new.jpg", "new!"); StorageWriteTiny(shots + L"\\note.txt", "keep");
    HANDLE hold = CreateFileW((shots + L"\\old.png").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    FILETIME oldT{}, newT{}; GetSystemTimeAsFileTime(&newT); oldT = newT; ULARGE_INTEGER u; u.LowPart = oldT.dwLowDateTime; u.HighPart = oldT.dwHighDateTime; u.QuadPart -= 600000000ULL; oldT.dwLowDateTime = u.LowPart; oldT.dwHighDateTime = u.HighPart;
    HANDLE ht = CreateFileW((shots + L"\\new.jpg").c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (ht != INVALID_HANDLE_VALUE) { SetFileTime(ht, nullptr, nullptr, &newT); CloseHandle(ht); }
    int skipped = 0; int n = StorageDeleteOldest(shots, true, 1, skipped);
    C(hold != INVALID_HANDLE_VALUE && skipped >= 1, L"auto-trim skips a locked screenshot");
    if (hold != INVALID_HANDLE_VALUE) CloseHandle(hold);
    C(GetFileAttributesW((shots + L"\\note.txt").c_str()) != INVALID_FILE_ATTRIBUTES, L"auto-trim leaves non-image files untouched");
    skipped = 0; n = StorageClearImages(shots, true, skipped, &why);
    C(n >= 1 && GetFileAttributesW((shots + L"\\note.txt").c_str()) != INVALID_FILE_ATTRIBUTES && DirExists(shots), L"Clear EFT Screenshots deletes images only and keeps the folder");
    std::wstring raid = pins + L"\\Customs_raid"; QMkDirs(raid); StorageWriteTiny(raid + L"\\shot.png", "png"); StorageWriteTiny(raid + L"\\pins.txt", "pins");
    skipped = 0; n = StorageClearImages(pins, false, skipped, &why);
    C(n == 1 && GetFileAttributesW((raid + L"\\pins.txt").c_str()) != INVALID_FILE_ATTRIBUTES && DirExists(pins), L"Clear MMQ Pin Backups deletes images, keeps pin_backups and non-image files");
    StorageWriteTiny(shots + L"\\a.png", "aaaa"); StorageWriteTiny(shots + L"\\b.png", "bbbbbbbb");
    HANDLE ha = CreateFileW((shots + L"\\a.png").c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (ha != INVALID_HANDLE_VALUE) { SetFileTime(ha, nullptr, nullptr, &oldT); CloseHandle(ha); }
    skipped = 0; StorageDeleteOldest(shots, true, 8, skipped);
    C(GetFileAttributesW((shots + L"\\a.png").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW((shots + L"\\b.png").c_str()) != INVALID_FILE_ATTRIBUTES, L"auto-trim deletes the oldest screenshot image first");
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    return fails;
}
