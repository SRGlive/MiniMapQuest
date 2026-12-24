
// ================================================================ v0.7.0 open-source build: first-run privacy choice + map-data download
// (1) Privacy notice on the first run with a choice to switch multiplayer (the only network feature) off for good.
// (2) The repository and the signed program contain NO map art / map data. On the first run MMQ offers to download the free
//     community map-data pack (see docs/MAPDATA.md) over HTTPS, checks its SHA-256, and unpacks it next to the exe.
// Nothing here runs a downloaded program: the pack is plain data (.ini .txt .json .jpg .png). No telemetry, no update check.
#ifndef MMQ_OSS_DATA_HOST
#define MMQ_OSS_DATA_HOST L"github.com"
#endif
#ifndef MMQ_OSS_DATA_PATH
#define MMQ_OSS_DATA_PATH L"/SRGlive/MiniMapQuest-mapdata/releases/download/mapdata/MiniMapQuest-mapdata.zip"   // set by the maintainer before the first release (build.sh -D...)
#endif
static bool OssMpAllowed() { return IniD(L"privacy", L"multiplayer", 1) != 0; }
static void OssPrivacyFirstRun() {
    if (IniD(L"privacy", L"seen", 0) != 0) return;
    int r = MessageBoxW(nullptr,
        L"Mini Map Quest works fully offline: no account, no telemetry, no ads, no update checks.\n\n"
        L"Update quests (in the quest manager) and Update loot from tarkov.dev do nothing until you click them. They only download the public quest list or loot spots from tarkov.dev. Your progress is not uploaded.\n\n"
        L"The other network feature is optional MULTIPLAYER. It does nothing until you create or join a room; then it connects to a free public "
        L"MQTT server (broker.emqx.io or broker.hivemq.com) and sends your chosen display name, map, position and route, end-to-end encrypted "
        L"with a key made from the room code. The server operator can still see your IP address and message timing.\n\n"
        L"The map data (about 320 MB) is not part of the program. MMQ will ask first: download it from the project's data page, or load a zip someone shared.\n\n"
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
static bool OssMkDirs(const std::wstring& d) { int r = SHCreateDirectoryExW(nullptr, d.c_str(), nullptr); return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS || r == ERROR_FILE_EXISTS; }
static void OssRemoveTree(const std::wstring& dir) {   // only ever called for our own _mapdata_tmp folder and the self-test folders
    if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) return; std::wstring l = dir; l.push_back(L'\0'); SHFILEOPSTRUCTW op = {}; op.wFunc = FO_DELETE; op.pFrom = l.c_str(); op.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI; SHFileOperationW(&op); }

// ---------------------------------------------------------------- v0.7.0 map-data pack: own zip reader/writer (no tar.exe, no third-party code)
// The pack is plain data. Before anything is unpacked, the zip's file list is validated: only maps\, data\quests\*.json and MAPDATA_LICENSE.txt,
// only .ini .txt .json .jpg .png, no absolute or '..' paths, no backslashes/drive letters, no encryption, no zip64. Every file's CRC-32 is checked.
static uint32_t g_crcTab[256]; static bool g_crcInit = false;
static uint32_t ZCrc(uint32_t c, const unsigned char* p, size_t n) {
    if (!g_crcInit) { for (uint32_t i = 0; i < 256; i++) { uint32_t x = i; for (int k = 0; k < 8; k++) x = (x & 1) ? (0xEDB88320u ^ (x >> 1)) : (x >> 1); g_crcTab[i] = x; } g_crcInit = true; }
    c = ~c; while (n--) c = g_crcTab[(c ^ *p++) & 0xFF] ^ (c >> 8); return ~c; }
// ---- inflate (RFC 1951), written for this project
struct InfS { const unsigned char* in; size_t inLen, inPos; unsigned long bitbuf; int bitcnt; unsigned char* out; size_t outLen, outPos; bool err; };
struct InfHuff { short count[16]; short symbol[288]; };
static unsigned InfBits(InfS& s, int need) {
    unsigned long v = s.bitbuf; while (s.bitcnt < need) { if (s.inPos >= s.inLen) { s.err = true; return 0; } v |= (unsigned long)s.in[s.inPos++] << s.bitcnt; s.bitcnt += 8; }
    s.bitbuf = v >> need; s.bitcnt -= need; return (unsigned)(v & ((1UL << need) - 1)); }
static int InfDecode(InfS& s, const InfHuff& h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) { code |= (int)InfBits(s, 1); if (s.err) return -1; int cnt = h.count[len]; if (code - cnt < first) return h.symbol[index + (code - first)]; index += cnt; first += cnt; first <<= 1; code <<= 1; }
    return -1; }
static int InfBuild(InfHuff& h, const short* length, int n) {   // >=0 ok (0 = complete), <0 over-subscribed
    short offs[16]; for (int l = 0; l <= 15; l++) h.count[l] = 0; for (int i = 0; i < n; i++) h.count[length[i]]++;
    if (h.count[0] == n) return 0; int left = 1; for (int l = 1; l <= 15; l++) { left <<= 1; left -= h.count[l]; if (left < 0) return left; }
    offs[1] = 0; for (int l = 1; l < 15; l++) offs[l + 1] = (short)(offs[l] + h.count[l]); for (int i = 0; i < n; i++) if (length[i]) h.symbol[offs[length[i]]++] = (short)i; return left; }
static bool InfCodes(InfS& s, const InfHuff& lc, const InfHuff& dc) {
    static const short LB[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}, LE[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0},
        DB[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577}, DE[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    for (;;) { int sym = InfDecode(s, lc); if (sym < 0) return false;
        if (sym < 256) { if (s.outPos >= s.outLen) return false; s.out[s.outPos++] = (unsigned char)sym; }
        else if (sym == 256) return true;
        else { sym -= 257; if (sym >= 29) return false; unsigned len = LB[sym] + InfBits(s, LE[sym]); int ds = InfDecode(s, dc); if (ds < 0 || ds >= 30) return false; unsigned dist = DB[ds] + InfBits(s, DE[ds]);
            if (s.err || dist > s.outPos || s.outPos + len > s.outLen) return false; for (unsigned i = 0; i < len; i++) { s.out[s.outPos] = s.out[s.outPos - dist]; s.outPos++; } } } }
static bool InfBlock(InfS& s, int type) {
    if (type == 0) { s.bitbuf = 0; s.bitcnt = 0; if (s.inPos + 4 > s.inLen) return false; unsigned len = s.in[s.inPos] | (s.in[s.inPos + 1] << 8), nl = s.in[s.inPos + 2] | (s.in[s.inPos + 3] << 8); s.inPos += 4;
        if (len != (~nl & 0xFFFF) || s.inPos + len > s.inLen || s.outPos + len > s.outLen) return false; memcpy(s.out + s.outPos, s.in + s.inPos, len); s.inPos += len; s.outPos += len; return true; }
    static InfHuff fl, fd; static bool fixedInit = false;
    if (type == 1) { if (!fixedInit) { short l[288]; int i = 0; for (; i < 144; i++) l[i] = 8; for (; i < 256; i++) l[i] = 9; for (; i < 280; i++) l[i] = 7; for (; i < 288; i++) l[i] = 8; InfBuild(fl, l, 288); short d[30]; for (i = 0; i < 30; i++) d[i] = 5; InfBuild(fd, d, 30); fixedInit = true; } return InfCodes(s, fl, fd); }
    if (type != 2) return false;
    static const short ORD[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15}; short lengths[320]; int nlen = (int)InfBits(s, 5) + 257, ndist = (int)InfBits(s, 5) + 1, ncode = (int)InfBits(s, 4) + 4;
    if (s.err || nlen > 286 || ndist > 30) return false; int i = 0; for (; i < ncode; i++) lengths[ORD[i]] = (short)InfBits(s, 3); for (; i < 19; i++) lengths[ORD[i]] = 0;
    InfHuff lc, dc; if (InfBuild(lc, lengths, 19) != 0) return false; int idx = 0;
    while (idx < nlen + ndist) { int sym = InfDecode(s, lc); if (sym < 0) return false; if (sym < 16) lengths[idx++] = (short)sym;
        else { int len = 0; if (sym == 16) { if (idx == 0) return false; len = lengths[idx - 1]; sym = 3 + (int)InfBits(s, 2); } else if (sym == 17) sym = 3 + (int)InfBits(s, 3); else sym = 11 + (int)InfBits(s, 7);
            if (s.err || idx + sym > nlen + ndist) return false; while (sym--) lengths[idx++] = (short)len; } }
    if (lengths[256] == 0) return false; if (InfBuild(lc, lengths, nlen) < 0 || InfBuild(dc, lengths + nlen, ndist) < 0) return false; return InfCodes(s, lc, dc); }
static bool Inflate(const unsigned char* in, size_t inLen, unsigned char* out, size_t outLen) {
    InfS s = {in, inLen, 0, 0, 0, out, outLen, 0, false}; unsigned last;
    do { last = InfBits(s, 1); unsigned type = InfBits(s, 2); if (s.err || !InfBlock(s, (int)type) || s.err) return false; } while (!last);
    return s.outPos == s.outLen; }
// ---- zip directory
struct ZEnt { std::string name; uint16_t flags = 0, method = 0; uint32_t crc = 0, csize = 0, usize = 0, lho = 0; };
static uint32_t Z16(const unsigned char* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t Z32(const unsigned char* p) { return Z16(p) | (Z16(p + 2) << 16); }
static bool ZReadAt(HANDLE f, ULONGLONG off, void* buf, size_t n) {
    LARGE_INTEGER li; li.QuadPart = (LONGLONG)off; if (!SetFilePointerEx(f, li, nullptr, FILE_BEGIN)) return false; unsigned char* p = (unsigned char*)buf;
    while (n) { DWORD c = (DWORD)std::min<size_t>(n, 1u << 24), g = 0; if (!ReadFile(f, p, c, &g, nullptr) || !g) return false; p += g; n -= g; } return true; }
static bool ZipList(HANDLE f, std::vector<ZEnt>& out, std::wstring& err) {
    LARGE_INTEGER sz; if (!GetFileSizeEx(f, &sz) || sz.QuadPart < 22) { err = L"This file is too small to be a zip file."; return false; }
    size_t tail = (size_t)std::min<LONGLONG>(sz.QuadPart, 65557); std::vector<unsigned char> t(tail);
    if (!ZReadAt(f, (ULONGLONG)(sz.QuadPart - (LONGLONG)tail), t.data(), tail)) { err = L"The file cannot be read."; return false; }
    int e = -1; for (int i = (int)tail - 22; i >= 0; i--) if (Z32(&t[i]) == 0x06054b50u) { e = i; break; }
    if (e < 0) { err = L"This is not a zip file (no zip directory found)."; return false; }
    unsigned n = Z16(&t[e + 10]), cdSize = Z32(&t[e + 12]), cdOff = Z32(&t[e + 16]);
    if (n == 0xFFFF || cdSize == 0xFFFFFFFFu || cdOff == 0xFFFFFFFFu) { err = L"Zip64 archives are not supported."; return false; }
    if (!n || (ULONGLONG)cdOff + cdSize > (ULONGLONG)sz.QuadPart) { err = L"The zip file is empty or damaged (bad directory)."; return false; }
    std::vector<unsigned char> cd(cdSize); if (!ZReadAt(f, cdOff, cd.data(), cdSize)) { err = L"The file cannot be read."; return false; }
    size_t p = 0;
    for (unsigned i = 0; i < n; i++) {
        if (p + 46 > cdSize || Z32(&cd[p]) != 0x02014b50u) { err = L"The zip file is damaged (bad directory entry)."; return false; }
        ZEnt z; z.flags = (uint16_t)Z16(&cd[p + 8]); z.method = (uint16_t)Z16(&cd[p + 10]); z.crc = Z32(&cd[p + 16]); z.csize = Z32(&cd[p + 20]); z.usize = Z32(&cd[p + 24]); z.lho = Z32(&cd[p + 42]);
        size_t nl = Z16(&cd[p + 28]), el = Z16(&cd[p + 30]), cl = Z16(&cd[p + 32]); if (p + 46 + nl + el + cl > cdSize) { err = L"The zip file is damaged (bad directory entry)."; return false; }
        z.name.assign((const char*)&cd[p + 46], nl); out.push_back(z); p += 46 + nl + el + cl; }
    return true; }
static bool ZipExtOk(const std::string& n) {
    size_t d = n.find_last_of('.'); if (d == std::string::npos) return false; std::string e = n.substr(d); for (auto& c : e) c = (char)tolower((unsigned char)c);
    return e == ".ini" || e == ".txt" || e == ".json" || e == ".jpg" || e == ".png"; }
static bool ZipNameSafe(const std::string& n0, bool& isDir) {   // false = unsafe name
    std::string n = n0; isDir = !n.empty() && n.back() == '/'; if (isDir) n.pop_back(); if (n.empty() || n.size() > 220 || n[0] == '/') return false;
    for (unsigned char c : n) if (c < 0x20 || c >= 0x7f || strchr("\\:*?\"<>|", c)) return false;
    size_t s = 0; while (s <= n.size()) { size_t e = n.find('/', s); if (e == std::string::npos) e = n.size(); std::string c = n.substr(s, e - s);
        if (c.empty() || c == "." || c == ".." || c.back() == '.' || c.back() == ' ') return false; s = e + 1; }
    return true; }
static std::wstring ZNameW(const std::string& n) { std::wstring w(n.begin(), n.end()); for (auto& c : w) if (c == L'/') c = L'\\'; return w; }
static std::wstring ZShow(const std::string& n) { std::wstring w; for (unsigned char c : n) { if (w.size() >= 60) { w += L"..."; break; } w += (c >= 0x20 && c < 0x7f) ? (wchar_t)c : L'?'; } return w; }
// Checks the whole file list. Nothing is written. totalU = bytes to unpack.
static bool ZipValidatePack(const std::vector<ZEnt>& v, std::wstring& err, ULONGLONG& totalU) {
    std::set<std::string> seen; bool hasIni = false; totalU = 0; unsigned nFiles = 0;
    if (v.size() > 60000) { err = L"This zip has too many files (" + std::to_wstring(v.size()) + L") to be a map-data pack."; return false; }
    for (const ZEnt& z : v) {
        bool isDir; if (!ZipNameSafe(z.name, isDir)) { err = L"This zip contains an unsafe or invalid file name ('" + ZShow(z.name) + L"'), so it was rejected. Nothing was unpacked."; return false; }
        std::string n = z.name; if (isDir) n.pop_back(); std::string low = n; for (auto& c : low) c = (char)tolower((unsigned char)c);
        if (!seen.insert(low).second) { err = L"This zip lists the same file twice ('" + ZShow(z.name) + L"'), so it was rejected."; return false; }
        auto under = [&](const char* pre) { size_t k = strlen(pre); return low.size() > k && low.compare(0, k, pre) == 0 && low[k] == '/'; };
        if (isDir) { if (low == "maps" || low == "data" || low == "data/quests" || low == "data/lootedits" || under("maps")) continue; err = L"This is not a Mini Map Quest map-data pack: it contains the folder '" + ZShow(z.name) + L"'. Only maps, data\\quests and data\\lootedits are allowed."; return false; }
        bool okTop = low == "mapdata_license.txt" || under("maps") || (under("data/quests") && low.find('/', 12) == std::string::npos) || (under("data/lootedits") && low.find('/', 15) == std::string::npos);
        if (!okTop) { err = L"This is not a Mini Map Quest map-data pack: it contains '" + ZShow(z.name) + L"'. A pack holds only maps\\ and data\\quests\\ files (plus MAPDATA_LICENSE.txt). Nothing was unpacked."; return false; }
        if (!ZipExtOk(low)) { err = L"This is not a map-data pack: '" + ZShow(z.name) + L"' is not a .ini, .txt, .json, .jpg or .png file. Nothing was unpacked."; return false; }
        if (z.flags & 0x41) { err = L"This zip is encrypted ('" + ZShow(z.name) + L"'), which map-data packs never are."; return false; }
        if (z.method != 0 && z.method != 8) { err = L"This zip uses an unsupported compression method for '" + ZShow(z.name) + L"'."; return false; }
        if (z.method == 0 && z.csize != z.usize) { err = L"The zip file is damaged ('" + ZShow(z.name) + L"')."; return false; }
        if (z.usize > (512u << 20) || z.csize > (512u << 20)) { err = L"'" + ZShow(z.name) + L"' is unreasonably large for a map-data pack."; return false; }
        if (z.usize == 0 && z.csize > 4) { err = L"The zip file is damaged ('" + ZShow(z.name) + L"')."; return false; }
        if (low.size() > 9 && low.compare(0, 5, "maps/") == 0 && low.find('/', 5) == std::string::npos && low.compare(low.size() - 4, 4, ".ini") == 0) hasIni = true;
        totalU += z.usize; nFiles++; if (totalU > (4ull << 30)) { err = L"This zip would unpack to more than 4 GB, which is not a map-data pack."; return false; } }
    if (!hasIni) { err = L"This is not a map-data pack: it has no maps\\<map>.ini file."; return false; }
    if (!nFiles) { err = L"The zip has no files."; return false; }
    return true; }
static bool OssExtractAll(HANDLE f, const std::vector<ZEnt>& v, const std::wstring& dest, std::wstring& err) {
    std::set<std::wstring> made; std::vector<unsigned char> cb, ob;
    for (const ZEnt& z : v) {
        if (g_dlCancel) { err = L"Cancelled."; return false; }
        bool isDir; ZipNameSafe(z.name, isDir); std::wstring rel = ZNameW(z.name); if (isDir) { rel.pop_back(); OssMkDirs(dest + L"\\" + rel); continue; }
        unsigned char lh[30]; if (!ZReadAt(f, z.lho, lh, 30) || Z32(lh) != 0x04034b50u) { err = L"The zip file is damaged (bad entry for '" + ZShow(z.name) + L"')."; return false; }
        ULONGLONG doff = (ULONGLONG)z.lho + 30 + Z16(lh + 26) + Z16(lh + 28); cb.resize(z.csize); ob.resize(z.usize);
        if (z.csize && !ZReadAt(f, doff, cb.data(), z.csize)) { err = L"The zip file is truncated ('" + ZShow(z.name) + L"')."; return false; }
        if (z.method == 0) { if (z.usize) memcpy(ob.data(), cb.data(), z.usize); }
        else if (!Inflate(cb.data(), z.csize, ob.data(), z.usize)) { err = L"The zip file is damaged: '" + ZShow(z.name) + L"' cannot be unpacked."; return false; }
        if (ZCrc(0, ob.data(), z.usize) != z.crc) { err = L"The zip file is damaged: checksum (CRC-32) mismatch in '" + ZShow(z.name) + L"'."; return false; }
        std::wstring full = dest + L"\\" + rel, dir = full.substr(0, full.find_last_of(L'\\')); if (made.insert(dir).second) OssMkDirs(dir);
        HANDLE o = CreateFileW(full.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); DWORD w = 0;
        if (o == INVALID_HANDLE_VALUE || (z.usize && (!WriteFile(o, ob.data(), z.usize, &w, nullptr) || w != z.usize))) { if (o != INVALID_HANDLE_VALUE) CloseHandle(o); err = L"Could not write '" + ZShow(z.name) + L"' (disk full or folder not writable?)."; return false; }
        CloseHandle(o); InterlockedExchangeAdd64(&g_dlGot, z.usize); }
    return true; }
// Validates a zip and unpacks it into <root>\_mapdata_tmp (nothing else is touched). The zip itself is only read.
static bool OssStageZip(const std::wstring& root, const std::wstring& zip, std::wstring& err) {
    HANDLE f = CreateFileW(zip.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { err = L"The zip file cannot be opened."; return false; }
    std::vector<ZEnt> v; ULONGLONG total = 0; DlSay(L"Checking the zip..."); bool ok = ZipList(f, v, err) && ZipValidatePack(v, err, total);
    if (ok) { ULARGE_INTEGER fr; if (GetDiskFreeSpaceExW(root.c_str(), &fr, nullptr, nullptr) && fr.QuadPart < total + total / 10 + (64ull << 20)) { err = L"Not enough free disk space: about " + std::to_wstring((total + total / 10) >> 20) + L" MB are needed next to the program."; ok = false; } }
    if (ok) { std::wstring tmp = root + L"\\_mapdata_tmp"; OssRemoveTree(tmp); OssMkDirs(tmp); g_dlGot = 0; g_dlTotal = (LONGLONG)total; DlSay(L"Unpacking map data...");
        ok = OssExtractAll(f, v, tmp, err); if (!ok) OssRemoveTree(tmp); }
    CloseHandle(f); return ok; }
// Moves the staged pack into place: maps\ (an existing maps\ is renamed to maps_old_<time>, never deleted), quest lists only where missing, licence file.
static bool OssSwapIn(const std::wstring& root, std::wstring& err) {
    std::wstring tmp = root + L"\\_mapdata_tmp", maps = root + L"\\maps", old;
    if (GetFileAttributesW((tmp + L"\\maps").c_str()) == INVALID_FILE_ATTRIBUTES) { err = L"The pack has no maps folder - discarded."; OssRemoveTree(tmp); return false; }
    if (GetFileAttributesW(maps.c_str()) != INVALID_FILE_ATTRIBUTES) { SYSTEMTIME st; GetLocalTime(&st); wchar_t nm[64]; swprintf(nm, 64, L"_old_%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond); old = maps + nm;
        bool mv = false; for (int i = 0; i < 10 && !(mv = MoveFileW(maps.c_str(), old.c_str()) != 0); i++) Sleep(500);
        if (!mv) { err = L"The current maps folder is in use and cannot be replaced. Close Mini Map Quest and try again."; OssRemoveTree(tmp); return false; } }
    if (!MoveFileW((tmp + L"\\maps").c_str(), maps.c_str())) { if (!old.empty()) MoveFileW(old.c_str(), maps.c_str()); err = L"Could not move the maps into place."; OssRemoveTree(tmp); return false; }
    if (GetFileAttributesW((tmp + L"\\data\\quests").c_str()) != INVALID_FILE_ATTRIBUTES) {   // quest lists: copied only where you do not have the file yet, so your own quest progress is never overwritten
        OssMkDirs(root + L"\\data\\quests"); WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW((tmp + L"\\data\\quests\\*.json").c_str(), &fd);
        if (fh != INVALID_HANDLE_VALUE) { do { CopyFileW((tmp + L"\\data\\quests\\" + fd.cFileName).c_str(), (root + L"\\data\\quests\\" + fd.cFileName).c_str(), TRUE); } while (FindNextFileW(fh, &fd)); FindClose(fh); } }
    if (GetFileAttributesW((tmp + L"\\data\\lootedits").c_str()) != INVALID_FILE_ATTRIBUTES) {   // loot edits shared in the zip: merged into yours (same category + position = same entry), never replaced
        WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW((tmp + L"\\data\\lootedits\\*.json").c_str(), &fd);
        if (fh != INVALID_HANDLE_VALUE) { do { MergeLootEditsFile(tmp + L"\\data\\lootedits\\" + fd.cFileName, root + L"\\data\\lootedits\\" + fd.cFileName); } while (FindNextFileW(fh, &fd)); FindClose(fh); } }
    if (GetFileAttributesW((tmp + L"\\MAPDATA_LICENSE.txt").c_str()) != INVALID_FILE_ATTRIBUTES) MoveFileExW((tmp + L"\\MAPDATA_LICENSE.txt").c_str(), (root + L"\\MAPDATA_LICENSE.txt").c_str(), MOVEFILE_REPLACE_EXISTING);
    OssRemoveTree(tmp); return true; }
// ---- export: the stock maps (maps\ only, allowed file types) as a stored zip with the same layout as the release asset. Personal files are never included:
// settings, pins, tracks, logs, own loot/poi/notes, team data and quest progress live outside maps\ (data\quests holds your quest progress, so it is left out).
struct ZW { HANDLE f = INVALID_HANDLE_VALUE; ULONGLONG pos = 0; std::vector<ZEnt> ents; bool bad = false; };
static void ZwPut(ZW& z, const void* p, size_t n) { const unsigned char* c = (const unsigned char*)p; while (n && !z.bad) { DWORD w = 0, k = (DWORD)std::min<size_t>(n, 1u << 24); if (!WriteFile(z.f, c, k, &w, nullptr) || w != k) z.bad = true; c += k; n -= k; z.pos += k; } }
static void P16(std::vector<unsigned char>& b, unsigned v) { b.push_back(v & 255); b.push_back((v >> 8) & 255); }
static void P32(std::vector<unsigned char>& b, uint32_t v) { P16(b, v & 0xFFFF); P16(b, v >> 16); }
static bool ZwAdd(ZW& z, const std::string& name, const unsigned char* d, size_t n) {
    if (z.pos + n + 4096 > 0xFFFFFF00ull || n > 0x7FFFFFFFu) return false; ZEnt e; e.name = name; e.flags = 0x0800; e.method = 0; e.crc = ZCrc(0, d, n); e.csize = e.usize = (uint32_t)n; e.lho = (uint32_t)z.pos;
    std::vector<unsigned char> h; P32(h, 0x04034b50u); P16(h, 20); P16(h, 0x0800); P16(h, 0); P16(h, 0); P16(h, 0x5C21); P32(h, e.crc); P32(h, e.csize); P32(h, e.usize); P16(h, (unsigned)name.size()); P16(h, 0);
    ZwPut(z, h.data(), h.size()); ZwPut(z, name.data(), name.size()); if (n) ZwPut(z, d, n); z.ents.push_back(e); return !z.bad; }
static bool ZwFinish(ZW& z) {
    if (z.ents.size() > 65534) return false; ULONGLONG cdOff = z.pos; std::vector<unsigned char> b;
    for (const ZEnt& e : z.ents) { P32(b, 0x02014b50u); P16(b, 20); P16(b, 20); P16(b, e.flags); P16(b, 0); P16(b, 0); P16(b, 0x5C21); P32(b, e.crc); P32(b, e.csize); P32(b, e.usize); P16(b, (unsigned)e.name.size()); P16(b, 0); P16(b, 0); P16(b, 0); P16(b, 0); P32(b, 0); P32(b, e.lho); b.insert(b.end(), e.name.begin(), e.name.end()); }
    ZwPut(z, b.data(), b.size()); std::vector<unsigned char> t; P32(t, 0x06054b50u); P16(t, 0); P16(t, 0); P16(t, (unsigned)z.ents.size()); P16(t, (unsigned)z.ents.size()); P32(t, (uint32_t)b.size()); P32(t, (uint32_t)cdOff); P16(t, 0); ZwPut(z, t.data(), t.size()); return !z.bad; }
static const char* kPackLicence = "Mini Map Quest map-data pack (exported from an installed copy)\r\n=====================================\r\n"
    "UNOFFICIAL, FREE, NON-COMMERCIAL fan project: personal, non-commercial use only. Not affiliated with or endorsed by Battlestate Games Limited, tarkov.dev or the-hideout.\r\n"
    "Escape from Tarkov is a trademark and copyright of Battlestate Games Limited. Built from tarkov.dev's public data and the sources it names; tarkov.dev publishes no data licence.\r\n\r\n"
    " - Map art of Customs, Factory, Ground Zero, Interchange, Lighthouse, Reserve, Shoreline, Streets of Tarkov, Terminal and Woods: Shebuka and the contributors of\r\n"
    "   https://github.com/the-hideout/tarkov-dev-svg-maps, CC BY-NC-SA 4.0 (https://creativecommons.org/licenses/by-nc-sa/4.0/). Modified (rendered, tiled, converted).\r\n"
    "   Non-commercial; share-alike. The source forbids any use in cheat, radar or ESP software.\r\n"
    " - The Lab and The Labyrinth art: credited to tarkov.dev. Licence UNKNOWN / none found; included in good faith, removed on request.\r\n"
    " - Map definitions and labels: the-hideout/tarkov-dev src/data/maps.json, MIT, Copyright (c) 2019 Oskar Risberg.\r\n"
    " - Loot, spawn, extract and door data: from tarkov.dev's data, including Single Player Tarkov (Refringe, https://github.com/sp-tarkov/server-csharp), CC BY-NC-SA 4.0.\r\n"
    " - Basic loot locations: container positions and loose-loot spawn points from tarkov.dev's public data (https://tarkov.dev); the loose-loot spawn points (the High Value Loose Loot, Loose Loot and Key spawn markers) originate from Single Player Tarkov (SPT) server data, which tarkov.dev's data manager downloads, CC BY-NC-SA 4.0 (https://creativecommons.org/licenses/by-nc-sa/4.0/). Per-item lists and spawn chances were removed. Spots you add yourself need no credit.\r\n"
    "   Non-commercial; share-alike.\r\n"
    " - Quest lists: from tarkov.dev's API (its named sources: Tarkov Changes, EFT Wiki, TarkovTracker/tarkovdata). Licence UNKNOWN.\r\n\r\n"
    "Full notice, credits and licence texts: https://github.com/SRGlive/MiniMapQuest-mapdata (CREDITS.md and LICENSE).\r\n"
    "Takedown requests and questions: https://github.com/SRGlive/MiniMapQuest-mapdata/issues\r\nProvided as is, without warranty.\r\n";
static void OssCollect(const std::wstring& dir, const std::string& rel, std::vector<std::pair<std::wstring, std::string>>& out) {
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return;
    do { std::wstring n = fd.cFileName; if (n == L"." || n == L"..") continue; std::string nn; bool asc = true; for (wchar_t c : n) { if (c < 0x20 || c > 0x7e) asc = false; nn += (char)c; } if (!asc) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) OssCollect(dir + L"\\" + n, rel + nn + "/", out);
        else if (ZipExtOk(nn)) out.push_back({dir + L"\\" + n, rel + nn}); } while (FindNextFileW(h, &fd)); FindClose(h); }
static bool OssExportZip(const std::wstring& root, const std::wstring& zipPath, std::wstring& err, std::wstring& info) {
    std::vector<std::pair<std::wstring, std::string>> files; OssCollect(root + L"\\maps", "maps/", files); OssCollect(root + L"\\data\\lootedits", "data/lootedits/", files); bool ini = false;
    for (auto& p : files) if (p.second.size() > 9 && p.second.find('/', 5) == std::string::npos && p.second.compare(p.second.size() - 4, 4, ".ini") == 0) ini = true;
    if (!ini) { err = L"There is no map data to export (no maps\\<map>.ini next to the program)."; return false; }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    ULONGLONG total = 0; for (auto& p : files) { WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExW(p.first.c_str(), GetFileExInfoStandard, &fa)) total += ((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow; }
    if (total > 0xF0000000ull) { err = L"The map data is too big for a plain zip (over 3.7 GB)."; return false; }
    ULARGE_INTEGER fr; std::wstring dir = zipPath.substr(0, zipPath.find_last_of(L"\\/") == std::wstring::npos ? 0 : zipPath.find_last_of(L"\\/")); if (!dir.empty() && GetDiskFreeSpaceExW(dir.c_str(), &fr, nullptr, nullptr) && fr.QuadPart < total + (64ull << 20)) { err = L"Not enough free disk space for the zip (about " + std::to_wstring(total >> 20) + L" MB)."; return false; }
    ZW z; std::wstring part = zipPath + L".part"; z.f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (z.f == INVALID_HANDLE_VALUE) { err = L"Cannot write the zip there. Pick another folder."; return false; }
    g_dlGot = 0; g_dlTotal = (LONGLONG)total; DlSay(L"Exporting map data..."); bool ok = true; std::vector<unsigned char> buf;
    { std::string lic; HANDLE lf = CreateFileW((root + L"\\MAPDATA_LICENSE.txt").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (lf != INVALID_HANDLE_VALUE) { LARGE_INTEGER s; if (GetFileSizeEx(lf, &s) && s.QuadPart > 0 && s.QuadPart < 100000) { lic.resize((size_t)s.QuadPart); DWORD g = 0; if (!ReadFile(lf, &lic[0], (DWORD)lic.size(), &g, nullptr) || g != lic.size()) lic.clear(); } CloseHandle(lf); }
      if (lic.empty()) lic = kPackLicence; ok = ZwAdd(z, "MAPDATA_LICENSE.txt", (const unsigned char*)lic.data(), lic.size()); }
    for (size_t i = 0; ok && i < files.size(); i++) {
        if (g_dlCancel) { err = L"Cancelled."; ok = false; break; }
        HANDLE h = CreateFileW(files[i].first.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) continue;   // vanished: skip
        LARGE_INTEGER s; DWORD g = 0; bool rd = GetFileSizeEx(h, &s) && s.QuadPart <= 0x20000000; if (rd) { buf.resize((size_t)s.QuadPart); rd = !s.QuadPart || (ReadFile(h, buf.data(), (DWORD)buf.size(), &g, nullptr) && g == buf.size()); } CloseHandle(h);
        if (!rd) { err = L"Could not read '" + ZShow(files[i].second) + L"'."; ok = false; break; }
        if (!ZwAdd(z, files[i].second, buf.data(), buf.size())) { err = L"Could not write the zip (disk full?)."; ok = false; break; } InterlockedExchangeAdd64(&g_dlGot, (LONGLONG)buf.size()); }
    if (ok) ok = ZwFinish(z); if (!ok && err.empty()) err = L"Could not write the zip (disk full or file too big?).";
    LARGE_INTEGER zs = {}; if (ok) GetFileSizeEx(z.f, &zs); CloseHandle(z.f);
    if (!ok) { DeleteFileW(part.c_str()); return false; }
    // re-read what was written: a pack that does not validate is never handed out
    { HANDLE c = CreateFileW(part.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); std::vector<ZEnt> v; ULONGLONG t = 0; bool vok = c != INVALID_HANDLE_VALUE && ZipList(c, v, err) && ZipValidatePack(v, err, t); if (c != INVALID_HANDLE_VALUE) CloseHandle(c);
      if (!vok) { DeleteFileW(part.c_str()); if (err.empty()) err = L"The exported zip failed its own check."; return false; } }
    if (!MoveFileExW(part.c_str(), zipPath.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(part.c_str()); err = L"Could not save the zip there."; return false; }
    wchar_t b[200]; swprintf(b, 200, L"%d files, %lld MB", (int)z.ents.size(), (long long)(zs.QuadPart >> 20)); info = b; return true; }
// ---------------------------------------------------------------- download / import / export with the progress window
enum { DLM_DOWNLOAD = 0, DLM_IMPORT = 1, DLM_STAGE = 2, DLM_EXPORT = 3, DLM_LOOTAPI = 4, DLM_DLSTAGE = 5 };   // v0.7.7: 4 = loot from the tarkov.dev API, 5 = download the pack while MMQ runs (unpacked, applied after a restart)
static bool LaWorker(std::wstring& err); static void (*g_ossBeforeRestart)() = nullptr;
static int g_dlMode = DLM_DOWNLOAD; static std::wstring g_dlPath, g_dlRoot, g_dlInfo;
static bool OssParseSha(const std::string& sh, std::string& want) {
    want.clear(); for (char ch : sh) { if (isxdigit((unsigned char)ch)) want += (char)tolower(ch); else if (want.size() >= 64) break; else if (!isspace((unsigned char)ch)) { want.clear(); break; } }
    if (want.size() < 64) return false; want.resize(64); return true; }
static bool OssDoDownload(std::wstring& err, bool swap = true) {
    std::wstring url = IniGet(g_ini, L"data", L"url", L""); if (url.empty()) url = std::wstring(L"https://") + MMQ_OSS_DATA_HOST + MMQ_OSS_DATA_PATH;
    std::wstring zip = g_dlRoot + L"\\mapdata_download.zip", e2; std::string want, got, sh;
    if (url.find(L'<') != std::wstring::npos) { err = L"This build has no data address configured yet (maintainer: set MMQ_OSS_DATA_PATH). See docs/MAPDATA.md to install the data by hand."; return false; }
    DlSay(L"Reading the checksum..."); g_dlGot = g_dlTotal = 0;
    if (!OssHttpGet(url + L".sha256", nullptr, &sh, e2)) { err = L"Checksum download failed: " + e2; return false; }
    if (!OssParseSha(sh, want)) { err = L"The checksum file is not valid."; return false; }
    DlSay(L"Downloading map data..."); g_dlGot = g_dlTotal = 0; HANDLE f = CreateFileW((zip + L".part").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { err = L"Cannot write into the MMQ folder. Move MMQ to a folder you can write to."; return false; }
    bool ok = OssHttpGet(url, f, nullptr, e2); CloseHandle(f); if (!ok) { DeleteFileW((zip + L".part").c_str()); err = L"Download failed: " + e2; return false; }
    DlSay(L"Checking the download (SHA-256)..."); if (!OssSha256File(zip + L".part", got) || got != want) { DeleteFileW((zip + L".part").c_str()); err = L"The download does not match its checksum and was discarded."; return false; }
    MoveFileExW((zip + L".part").c_str(), zip.c_str(), MOVEFILE_REPLACE_EXISTING);
    ok = OssStageZip(g_dlRoot, zip, err) && (!swap || OssSwapIn(g_dlRoot, err)); DeleteFileW(zip.c_str()); return ok; }   // only our own temp file is deleted
static bool OssDoImport(bool swap, std::wstring& err) {
    std::wstring sc = g_dlPath + L".sha256"; HANDLE h = CreateFileW(sc.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {   // a checksum file beside the zip is checked when there is one
        char b[512]; DWORD g = 0; ReadFile(h, b, sizeof b - 1, &g, nullptr); CloseHandle(h); std::string want, got; DlSay(L"Checking the zip against its .sha256 file...");
        if (OssParseSha(std::string(b, g), want) && (!OssSha256File(g_dlPath, got) || got != want)) { err = L"The zip does not match the .sha256 file beside it, so it was not used."; return false; } }
    return OssStageZip(g_dlRoot, g_dlPath, err) && (!swap || OssSwapIn(g_dlRoot, err)); }
static DWORD WINAPI OssDlThread(LPVOID) {
    std::wstring err; bool ok;
    if (g_dlMode == DLM_EXPORT) ok = OssExportZip(g_dlRoot, g_dlPath, err, g_dlInfo); else if (g_dlMode == DLM_DOWNLOAD) ok = OssDoDownload(err); else if (g_dlMode == DLM_DLSTAGE) ok = OssDoDownload(err, false); else if (g_dlMode == DLM_LOOTAPI) ok = LaWorker(err); else ok = OssDoImport(g_dlMode == DLM_IMPORT, err);
    if (ok) { InterlockedExchange(&g_dlOk, 1); DlSay(L"Done."); } else DlSay(err.empty() ? L"Failed." : err);
    Log(L"map data %ls: %ls", g_dlMode == DLM_EXPORT ? L"export" : g_dlMode == DLM_DOWNLOAD || g_dlMode == DLM_DLSTAGE ? L"download" : g_dlMode == DLM_LOOTAPI ? L"loot from tarkov.dev" : L"import", ok ? L"ok" : g_dlMsg);
    InterlockedExchange(&g_dlDone, 1); return 0; }
static LRESULT CALLBACK OssDlProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COMMAND && LOWORD(w) == 2) { InterlockedExchange(&g_dlCancel, 1); return 0; }
    if (m == WM_TIMER) { LONGLONG g = g_dlGot, t = g_dlTotal; std::wstring s = g_dlMsg; if (t > 0 && (s.rfind(L"Downloading", 0) == 0 || s.rfind(L"Unpacking", 0) == 0 || s.rfind(L"Exporting", 0) == 0)) { wchar_t b[260]; swprintf(b, 260, L"%ls %lld / %lld MB", s.c_str(), (long long)(g >> 20), (long long)(t >> 20)); s = b; SendMessageW(g_dlBar, PBM_SETPOS, (WPARAM)(g * 1000 / t), 0); }
        else if (g_dlMode == DLM_LOOTAPI && t == 0 && g > 0 && s.rfind(L"Downloading", 0) == 0) { wchar_t b[260]; swprintf(b, 260, L"%ls %.1f MB received", s.c_str(), g / 1048576.0); s = b; SendMessageW(g_dlBar, PBM_SETPOS, (WPARAM)std::min<LONGLONG>(950, g * 1000 / (28 << 20)), 0); }
        else if (g_dlMode == DLM_LOOTAPI && s.rfind(L"Converting", 0) == 0) SendMessageW(g_dlBar, PBM_SETPOS, 970, 0);
        SetWindowTextW(g_dlTxt, s.c_str()); return 0; }
    if (m == WM_CLOSE) { InterlockedExchange(&g_dlCancel, 1); return 0; }
    return DefWindowProcW(h, m, w, l); }
// Runs one job with the progress window. Returns true when it succeeded. A failure is shown in a message box.
static bool OssDownloadData(int mode, const std::wstring& path) {
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_PROGRESS_CLASS}; InitCommonControlsEx(&ic); HINSTANCE hi = GetModuleHandleW(nullptr);
    WNDCLASSW wc = {}; wc.lpfnWndProc = OssDlProc; wc.hInstance = hi; wc.lpszClassName = L"MMQDownloadWnd"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc);
    g_dlMode = mode; g_dlPath = path; if (g_dlRoot.empty()) g_dlRoot = g_dir; g_dlInfo.clear(); g_dlDone = g_dlCancel = g_dlOk = 0; g_dlGot = g_dlTotal = 0; DlSay(L"Starting...");
    const wchar_t* title = mode == DLM_LOOTAPI ? L"Mini Map Quest - loot data from tarkov.dev" : mode == DLM_DOWNLOAD || mode == DLM_DLSTAGE ? L"Mini Map Quest - downloading map data" : mode == DLM_EXPORT ? L"Mini Map Quest - exporting map data" : L"Mini Map Quest - importing map data";
    g_dlWnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_TOPMOST, wc.lpszClassName, title, WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT, 520, 160, nullptr, nullptr, hi, nullptr);
    HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    g_dlTxt = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 14, 14, 480, 36, g_dlWnd, nullptr, hi, nullptr);
    g_dlBar = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | WS_VISIBLE, 14, 56, 480, 18, g_dlWnd, nullptr, hi, nullptr); SendMessageW(g_dlBar, PBM_SETRANGE32, 0, 1000);
    g_dlBtn = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 410, 86, 84, 26, g_dlWnd, (HMENU)(INT_PTR)2, hi, nullptr);
    for (HWND c : {g_dlTxt, g_dlBtn}) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    RECT rc = {0, 0, 520, 130}; AdjustWindowRect(&rc, WS_CAPTION | WS_SYSMENU, FALSE); SetWindowPos(g_dlWnd, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER);
    { RECT w; GetWindowRect(g_dlWnd, &w); int sx = GetSystemMetrics(SM_CXSCREEN), sy = GetSystemMetrics(SM_CYSCREEN); SetWindowPos(g_dlWnd, HWND_TOPMOST, (sx - (w.right - w.left)) / 2, (sy - (w.bottom - w.top)) / 3, 0, 0, SWP_NOSIZE); }
    ShowWindow(g_dlWnd, SW_SHOW); SetTimer(g_dlWnd, 1, 200, nullptr); HANDLE th = CreateThread(nullptr, 0, OssDlThread, nullptr, 0, nullptr);
    MSG msg; while (!g_dlDone) { while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); } MsgWaitForMultipleObjects(1, &th, FALSE, 100, QS_ALLINPUT); }
    WaitForSingleObject(th, 5000); CloseHandle(th); KillTimer(g_dlWnd, 1); DestroyWindow(g_dlWnd); g_dlWnd = nullptr;
    if (!g_dlOk && mode != DLM_LOOTAPI && !(g_dlCancel && wcscmp(g_dlMsg, L"Cancelled.") == 0)) MessageBoxW(nullptr, (std::wstring(g_dlMsg) + (mode == DLM_DOWNLOAD || mode == DLM_DLSTAGE ? L"\n\nSee docs\\MAPDATA.md (or the project page) to install the map data by hand." : L"")).c_str(), L"Mini Map Quest - map data", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
    return g_dlOk != 0; }
static bool OssPickZipOpen(HWND owner, std::wstring& out) {
    wchar_t file[MAX_PATH] = {}; OPENFILENAMEW ofn = {}; ofn.lStructSize = sizeof ofn; ofn.hwndOwner = owner; ofn.lpstrFilter = L"Map data zip (*.zip)\0*.zip\0All files\0*.*\0"; ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Select a MiniMapQuest-mapdata.zip"; ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&ofn)) return false; out = file; return true; }
// ---- first-run choice window (dark, like the screenshots-folder window): Download / Load from file / Close
static int g_dcChoice = 0, g_dcHot = -1; static bool g_dcDone = false; static std::wstring g_dcFile, g_dcText; static bool g_dcFirst = true;
static LRESULT CALLBACK OssChoiceProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    const int W = 640, H = 392, bY = 322; RECT rb[3] = {{24, bY, 244, bY + 34}, {256, bY, 416, bY + 34}, {428, bY, 548, bY + 34}};
    auto inside = [](const RECT& r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; };
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.ScaleTransform(g_uiS_early, g_uiS_early);
        SolidBrush bg(Color(255, 18, 20, 24)); g.FillRectangle(&bg, 0.f, 0.f, W * g_uiS_early, H * g_uiS_early); Pen edge(Color(255, 96, 100, 108), 1.f); g.DrawRectangle(&edge, 0.f, 0.f, (REAL)W - 1, (REAL)H - 1);
        FontFamily ff(L"Segoe UI"); Font title(&ff, 16.f, FontStyleBold, UnitPixel), body(&ff, 13.f, FontStyleRegular, UnitPixel), btn(&ff, 13.f, FontStyleBold, UnitPixel), tip(&ff, 12.f, FontStyleRegular, UnitPixel);
        SolidBrush hi(Color(255, 150, 200, 255)), tx(Color(255, 230, 230, 232)), mute(Color(255, 168, 172, 178)), white(Color(255, 240, 240, 242));
        g.DrawString(L"Mini Map Quest - map data", -1, &title, PointF(24, 16), &hi);
        g.DrawString(g_dcFirst ? L"Mini Map Quest needs its map data, which is not included in the program. Get it one of two ways:" : L"Install the map data again (the current maps folder is kept as maps_old_<time>):", -1, &body, RectF(24, 46, W - 48, 40), nullptr, &tx);
        g.DrawString(g_dcText.c_str(), -1, &body, RectF(24, 84, W - 48, 150), nullptr, &tx);
        g.DrawString(L"The data is free community map data from tarkov.dev and the sources it names (map art by Shebuka and others, CC BY-NC-SA 4.0; some parts have no known licence): personal, NON-COMMERCIAL use only. Credits: THIRD_PARTY_NOTICES.md. Nothing is installed or run; a zip is checked file by file before anything is unpacked.", -1, &tip, RectF(24, 238, W - 48, 70), nullptr, &mute);
        auto chip = [&](const RECT& r, bool hot, const wchar_t* label) { SolidBrush fb(hot ? Color(255, 70, 74, 82) : Color(255, 40, 44, 50)); g.FillRectangle(&fb, (REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
            Pen bp(Color(255, 140, 146, 156), 1.f); g.DrawRectangle(&bp, (REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left - 1), (REAL)(r.bottom - r.top - 1));
            RectF tr; g.MeasureString(label, -1, &btn, PointF(0, 0), &tr); g.DrawString(label, -1, &btn, PointF(r.left + ((r.right - r.left) - tr.Width) / 2, r.top + 8), &white); };
        chip(rb[0], g_dcHot == 0, L"Download (about 320 MB)"); chip(rb[1], g_dcHot == 1, L"Load from file\u2026"); chip(rb[2], g_dcHot == 2, g_dcFirst ? L"Close" : L"Cancel");
        EndPaint(h, &ps); return 0; }
    case WM_MOUSEMOVE: { int x = (int)((short)LOWORD(l) / g_uiS_early), y = (int)((short)HIWORD(l) / g_uiS_early), hot = -1; for (int i = 0; i < 3; i++) if (inside(rb[i], x, y)) hot = i; if (hot != g_dcHot) { g_dcHot = hot; InvalidateRect(h, nullptr, FALSE); } return 0; }
    case WM_LBUTTONUP: { int x = (int)((short)LOWORD(l) / g_uiS_early), y = (int)((short)HIWORD(l) / g_uiS_early);
        if (inside(rb[0], x, y)) { g_dcChoice = 1; DestroyWindow(h); return 0; }
        if (inside(rb[1], x, y)) { std::wstring f; if (OssPickZipOpen(h, f)) { g_dcFile = f; g_dcChoice = 2; DestroyWindow(h); } return 0; }
        if (inside(rb[2], x, y)) { g_dcChoice = 0; DestroyWindow(h); } return 0; }
    case WM_KEYDOWN: if (w == VK_ESCAPE) { g_dcChoice = 0; DestroyWindow(h); return 0; } if (w == VK_RETURN) { g_dcChoice = 1; DestroyWindow(h); return 0; } break;
    case WM_CLOSE: g_dcChoice = 0; DestroyWindow(h); return 0;
    case WM_DESTROY: g_dcDone = true; return 0; }
    return DefWindowProcW(h, msg, w, l); }
// returns 0 = close, 1 = download, 2 = load from file (path in file)
static int OssChooseSource(bool first, std::wstring& file) {
    std::wstring url = IniGet(g_ini, L"data", L"url", L""); std::wstring page = url; if (page.empty()) { page = std::wstring(MMQ_OSS_DATA_HOST) + MMQ_OSS_DATA_PATH; size_t k = page.find(L"/releases"); if (k != std::wstring::npos) page.resize(k); }
    else { size_t k = page.find(L"://"); if (k != std::wstring::npos) page = page.substr(k + 3); size_t s = page.find(L'/'); size_t r = page.find(L"/releases"); if (r != std::wstring::npos) page.resize(r); else if (s != std::wstring::npos) page.resize(s); }
    g_dcText = L"Download:  about 320 MB (about 440 MB on disk) from " + page + L" (the project's public map-data page). It is checked against a SHA-256 checksum and unpacked next to the program.\n\n"
               L"Load from file:  use a MiniMapQuest-mapdata.zip that someone shared with you (or that you exported from another copy of Mini Map Quest). No internet needed.";
    g_dcChoice = 0; g_dcHot = -1; g_dcDone = false; g_dcFile.clear(); g_dcFirst = first;
    static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = OssChoiceProc; wc.hInstance = hi; wc.lpszClassName = L"MMQDataChoice"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); RegisterClassW(&wc); reg = true; }
    const int W = 640, H = 392; RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, L"MMQDataChoice", L"Mini Map Quest - map data", WS_POPUP, (wa.left + wa.right - W) / 2, (wa.top + wa.bottom - H) / 2, W, H, nullptr, nullptr, hi, nullptr);
    if (!h) { Log(L"map data choice window failed"); return 0; }
    ScaleDialog(h, g_uiS_early);   // v0.7.7 menu size
    ShowWindow(h, SW_SHOW); SetForegroundWindow(h); SetFocus(h);
    MSG m; while (!g_dcDone && GetMessageW(&m, nullptr, 0, 0) > 0) { if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
    file = g_dcFile; return g_dcChoice; }
// Called once at start (after the single-instance check). Returns true when the program should exit now.
static bool OssEnsureData(bool force, const std::wstring& importZip = L"") {
    if (importZip.empty() && !g_maps.empty() && !force) return false;
    std::wstring file = importZip; int choice = importZip.empty() ? OssChooseSource(g_maps.empty(), file) : 2;
    if (choice == 0) { if (g_maps.empty()) MessageBoxW(nullptr, L"Without map data Mini Map Quest cannot show a map, so it will close.\nStart it again to be asked once more, or install the data by hand (docs\\MAPDATA.md).", L"Mini Map Quest", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND); return g_maps.empty() || force; }
    g_dlRoot = g_dir; bool ok = choice == 1 ? OssDownloadData(DLM_DOWNLOAD, L"") : OssDownloadData(DLM_IMPORT, file); Log(L"map data %ls: %ls", choice == 1 ? L"download" : L"import from file", ok ? L"ok" : L"failed");
    if (!ok) return true;
    { TASKDIALOG_BUTTON bt[] = {{100, L"Reopen\nClose Mini Map Quest and start it again with the maps"}, {IDCANCEL, L"Close"}}; TASKDIALOGCONFIG tc = {};   // v0.7.7: Reopen relaunches MMQ
        tc.cbSize = sizeof tc; tc.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW; tc.pszWindowTitle = L"Mini Map Quest";
        tc.pszMainIcon = TD_INFORMATION_ICON; tc.pszMainInstruction = L"The map data is installed."; tc.pszContent = L"Mini Map Quest needs to close and start again to use the maps.";
        tc.pButtons = bt; tc.cButtons = 2; tc.nDefaultButton = 100; int pressed = 0;
        if (FAILED(TaskDialogIndirect(&tc, &pressed, nullptr, nullptr))) pressed = MessageBoxW(nullptr, L"The map data is installed. Mini Map Quest now closes; start it again to use the maps.", L"Mini Map Quest", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND) == IDOK ? 100 : 0;
        if (pressed == 100) { wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --relaunch " + std::to_wstring(GetCurrentProcessId()); std::vector<wchar_t> b(cmd.begin(), cmd.end()); b.push_back(0);
            STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {}; if (CreateProcessW(nullptr, b.data(), nullptr, nullptr, FALSE, 0, nullptr, g_dir.c_str(), &si, &pi)) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); Log(L"map data installed: Reopen pressed, relaunching"); } } }
    return true; }   // restart so every map-dependent setting is read with the maps present
// ---- tray menu commands (Import / Export map data). While MMQ runs its map images are open, so an import is unpacked first and then put in place by a
// second short-lived copy of the program (--apply-mapdata) after this one has closed; it then starts MMQ again.
static void ExitApp();
static int OssApplyHelper(DWORD pid) {
    if (pid) { HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid); if (h) { WaitForSingleObject(h, 60000); CloseHandle(h); } }
    std::wstring tmp = g_dir + L"\\_mapdata_tmp", err; if (GetFileAttributesW((tmp + L"\\READY.txt").c_str()) == INVALID_FILE_ATTRIBUTES) return 0;
    DeleteFileW((tmp + L"\\READY.txt").c_str()); bool ok = OssSwapIn(g_dir, err); Log(L"map data import applied: %ls", ok ? L"ok" : err.c_str());
    if (!ok) MessageBoxW(nullptr, (err + L"\n\nThe previous map data was left as it was.").c_str(), L"Mini Map Quest - map data", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring cmd = L"\"" + std::wstring(exe) + L"\""; std::vector<wchar_t> b(cmd.begin(), cmd.end()); b.push_back(0);
    STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {}; if (CreateProcessW(nullptr, b.data(), nullptr, nullptr, FALSE, 0, nullptr, g_dir.c_str(), &si, &pi)) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); } return ok ? 0 : 1; }
static void OssRestartIntoNewMaps();
static void OssMenuImport() {
    std::wstring zip; if (!OssPickZipOpen(g_hwnd, zip)) return;
    if (MessageBoxW(g_hwnd, (L"Import map data from:\n" + zip + L"\n\nThe zip is checked file by file first. Then Mini Map Quest closes and starts again with the new maps. "
        L"Your current maps folder is kept as maps_old_<time> (delete it later if you like). Your settings, pins, tracks and quest progress are not touched.\n\nImport now?").c_str(), L"Mini Map Quest - import map data", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) != IDYES) return;
    g_dlRoot = g_dir; if (!OssDownloadData(DLM_STAGE, zip)) return;
    OssRestartIntoNewMaps(); }
// v0.7.7: the unpacked pack in _mapdata_tmp is put in place by a short second copy of MMQ after this one closes (shared by Import and the pack-download fallback)
static void OssRestartIntoNewMaps() {
    HANDLE m = CreateFileW((g_dir + L"\\_mapdata_tmp\\READY.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (m != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(m, "ready\r\n", 7, &w, nullptr); CloseHandle(m); }
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --apply-mapdata " + std::to_wstring(GetCurrentProcessId()); std::vector<wchar_t> b(cmd.begin(), cmd.end()); b.push_back(0);
    STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, b.data(), nullptr, nullptr, FALSE, 0, nullptr, g_dir.c_str(), &si, &pi)) { OssRemoveTree(g_dir + L"\\_mapdata_tmp"); MessageBoxW(g_hwnd, L"Could not start the step that puts the new maps in place. Nothing was changed.", L"Mini Map Quest - import map data", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST); return; }
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread); if (g_ossBeforeRestart) g_ossBeforeRestart(); Log(L"map data import unpacked; closing so the new maps can be put in place"); ExitApp(); }
// v0.7.7: fallback when the tarkov.dev loot update fails: download the map-data pack while MMQ runs, then restart into it (like Import map data from zip)
static void OssMenuDownload() {
    if (MessageBoxW(g_hwnd, L"Download the map-data pack (about 320 MB) from the project data page?\n\nIt is checked against its SHA-256 first. Then Mini Map Quest closes and starts again with it. "
        L"Your current maps folder is kept as maps_old_<time>. Your settings, pins, tracks, loot edits and quest progress are not touched.\n\nDownload now?", L"Mini Map Quest - map-data pack", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) != IDYES) return;
    g_dlRoot = g_dir; if (!OssDownloadData(DLM_DLSTAGE, L"")) return;
    OssRestartIntoNewMaps(); }
static void OssMenuExport() {
    wchar_t file[MAX_PATH] = L"MiniMapQuest-mapdata.zip"; OPENFILENAMEW ofn = {}; ofn.lStructSize = sizeof ofn; ofn.hwndOwner = g_hwnd; ofn.lpstrFilter = L"Map data zip (*.zip)\0*.zip\0"; ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Export map data to a zip"; ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR; ofn.lpstrDefExt = L"zip"; if (!GetSaveFileNameW(&ofn)) return;
    g_dlRoot = g_dir; std::wstring zip = file; if (!OssDownloadData(DLM_EXPORT, zip)) return;
    MessageBoxW(g_hwnd, (L"Exported " + g_dlInfo + L" to:\n" + zip + L"\n\nIt holds only the stock map data (maps, tiles, floors, labels, loot/POI layers), your loot edits (spots you added or changed) and the licence text. "
        L"Your settings, pins, tracks, own edits, team data and quest progress are not in it.\nThe other person uses Mini Map Quest's tray menu > Import map data from zip\u2026 (or \"Load from file\u2026\" on the first run).").c_str(),
        L"Mini Map Quest - export map data", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
    ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + zip + L"\"").c_str(), nullptr, SW_SHOWNORMAL); }
// ---- --mapdata-selftest <dir>: export / import round trip, a real deflate zip, and hostile or broken zips (all must be rejected, nothing written)
static const unsigned char kTestDeflateZip[] = {80,75,3,4,20,0,0,0,8,0,49,2,142,93,233,46,237,213,34,0,0,0,34,0,0,0,14,0,0,0,109,97,112,115,47,100,116,101,115,116,46,105,110,105,139,206,77,44,136,229,42,201,44,201,73,181,117,9,73,45,46,225,202,204,77,76,79,181,77,41,1,178,245,178,10,210,185,0,80,75,3,4,20,0,0,0,8,0,49,2,142,93,232,132,222,0,90,6,0,0,212,14,0,0,21,0,0,0,109,97,112,115,47,100,116,101,115,116,46,108,97,121,101,114,115,46,116,120,116,109,87,91,114,27,57,12,252,159,83,240,2,195,34,192,247,113,20,175,182,146,138,19,165,36,231,117,251,237,6,135,28,217,181,159,54,135,4,208,221,104,64,193,237,82,139,151,234,246,152,186,151,236,62,221,47,191,110,238,229,231,227,237,246,237,177,137,139,42,94,113,156,66,246,173,30,199,223,46,247,175,215,251,166,110,215,150,125,12,56,150,228,67,118,95,175,127,215,221,136,211,220,125,76,46,11,207,198,213,199,231,219,253,250,250,229,251,117,75,46,165,234,83,118,18,131,47,241,56,127,187,95,190,63,190,188,109,25,111,230,224,147,224,149,218,124,87,247,251,118,251,231,225,94,111,183,183,173,184,189,5,223,138,75,184,217,237,127,238,126,125,92,239,191,174,27,75,233,197,247,228,42,50,15,238,245,242,201,93,255,224,217,151,183,173,177,14,245,185,58,21,245,34,71,76,124,178,117,92,243,185,187,40,190,170,123,252,184,252,254,238,94,46,47,159,175,155,4,135,34,51,98,166,226,155,142,104,143,183,251,245,250,6,128,196,105,79,62,54,39,29,89,246,121,112,34,168,174,38,159,212,105,102,54,239,30,38,66,200,35,160,14,148,3,18,22,56,19,97,73,168,84,124,107,184,94,61,254,26,32,252,186,188,254,188,124,122,197,19,128,9,232,128,129,84,240,144,206,176,35,206,38,72,90,192,1,238,239,2,126,145,253,188,58,115,32,181,168,89,19,161,41,62,5,247,47,144,186,221,255,62,5,97,113,213,7,126,18,179,15,97,64,112,60,208,89,68,230,197,93,32,2,149,137,182,187,188,254,248,124,217,80,116,34,77,153,41,36,159,211,83,149,43,4,110,237,41,153,76,180,52,175,241,40,116,194,172,144,154,128,57,112,145,164,188,175,227,0,26,119,246,24,35,149,180,131,138,88,86,33,246,212,134,10,163,116,175,205,197,18,125,111,235,24,154,221,52,131,2,84,95,157,52,165,0,14,25,158,9,148,209,33,1,72,70,141,190,182,197,244,250,132,80,182,74,229,69,32,26,250,148,228,140,180,33,54,176,106,62,80,163,25,170,209,133,213,224,75,187,75,57,178,74,233,208,126,63,100,48,100,186,89,159,69,86,22,107,96,5,51,201,217,51,81,136,146,80,7,214,3,169,172,79,142,23,120,16,208,147,136,211,146,47,117,144,184,122,39,18,67,68,70,130,18,130,175,241,137,171,193,38,186,185,20,86,31,139,47,250,129,234,200,166,213,238,11,235,236,74,54,103,252,193,1,82,151,152,216,212,41,103,162,61,239,47,33,68,66,83,33,117,20,153,26,177,28,25,158,31,80,202,195,177,232,57,104,175,51,197,1,34,138,83,8,142,201,192,187,240,253,164,225,232,41,42,53,193,244,58,180,4,135,233,11,229,233,18,244,156,8,26,240,33,224,70,36,171,110,93,167,235,1,228,46,78,146,210,152,102,207,77,154,83,132,138,236,118,128,148,203,201,241,33,148,4,129,40,189,70,107,39,70,195,19,214,41,12,81,34,91,64,155,189,66,3,91,135,128,5,111,131,39,141,157,126,60,69,72,11,163,122,171,47,105,52,26,162,140,188,7,55,9,22,2,102,197,252,212,215,242,206,23,161,180,61,67,247,21,5,87,202,103,166,60,63,200,102,241,157,138,130,64,170,111,233,108,64,134,206,84,30,28,136,109,130,28,128,253,136,189,104,203,10,52,58,29,16,134,148,9,250,114,170,53,16,114,180,111,32,46,69,19,198,81,249,249,2,80,107,192,11,145,160,64,40,244,176,210,163,253,115,118,17,146,133,51,36,248,126,57,149,63,108,138,246,13,87,40,80,30,93,60,44,81,76,233,99,38,164,30,13,159,84,149,99,105,8,111,8,55,195,2,69,56,56,186,141,193,85,252,2,136,243,3,168,7,118,150,71,31,63,99,95,2,176,239,108,92,213,226,227,255,248,60,242,82,184,11,97,142,5,141,151,173,118,34,139,38,179,132,88,183,194,93,224,132,135,92,167,38,96,120,10,71,99,211,9,70,13,62,228,20,30,121,23,243,236,78,71,161,96,40,86,171,106,134,229,248,232,204,40,129,181,186,158,62,46,83,108,68,20,126,7,130,71,69,3,78,56,135,162,133,240,95,129,198,129,253,176,235,9,38,115,137,185,81,131,34,22,253,172,120,56,17,166,246,200,86,217,43,208,203,66,244,212,67,13,96,220,58,1,179,1,212,52,3,101,118,89,37,83,24,138,45,140,161,174,147,177,129,121,229,196,237,20,90,194,136,133,192,199,225,176,8,24,155,224,191,16,92,102,242,71,213,132,187,34,99,56,87,101,204,202,161,181,242,58,32,3,53,28,84,153,22,221,201,198,28,35,118,155,174,21,56,33,65,163,90,127,174,186,167,73,163,201,118,166,205,93,68,109,255,153,61,204,65,84,237,223,133,199,82,58,45,242,124,97,176,82,81,81,52,169,8,64,73,167,189,140,99,194,161,148,120,31,57,212,9,203,148,75,163,212,138,201,229,216,233,86,137,147,62,54,81,51,123,137,48,42,144,56,155,133,25,54,116,41,54,30,206,48,140,24,140,127,170,141,197,55,51,158,200,225,130,151,81,225,199,77,160,229,97,18,28,79,128,16,38,54,36,53,145,105,52,15,76,127,150,6,201,245,56,137,153,61,222,56,28,208,3,216,122,146,152,236,214,12,94,162,49,92,177,143,96,114,236,170,141,3,251,227,24,6,52,10,15,226,16,19,179,155,73,225,76,164,147,191,108,75,41,77,79,158,32,26,250,233,212,158,4,46,51,144,166,146,166,103,136,208,102,17,62,161,92,141,184,9,180,217,59,71,29,168,44,98,130,112,83,225,54,3,211,252,184,53,90,246,209,196,137,113,216,184,41,140,39,142,248,217,56,224,188,135,83,98,179,121,191,234,116,238,170,25,99,26,133,194,80,223,173,92,147,227,94,25,161,177,55,119,142,20,144,99,91,157,237,215,157,208,208,203,118,46,183,216,83,223,185,6,122,74,224,72,92,46,21,211,62,205,242,38,190,66,253,39,88,82,224,62,208,204,54,159,90,12,27,138,227,162,104,191,15,108,9,58,4,186,56,20,186,66,182,170,37,219,204,90,248,79,138,36,128,27,108,65,182,242,160,97,209,136,207,115,82,184,172,10,218,12,83,132,26,6,21,195,161,206,251,217,52,14,113,167,177,96,143,243,161,84,9,101,108,50,216,216,184,75,64,49,207,219,162,216,2,135,13,168,230,33,182,124,46,140,115,113,7,233,82,135,66,142,149,111,141,106,34,44,4,55,161,252,202,137,10,56,96,53,51,196,177,88,147,153,132,22,179,141,7,90,64,123,28,155,194,216,237,109,148,103,211,72,42,153,203,220,32,144,16,139,142,94,228,178,146,248,195,36,158,243,112,254,48,177,159,31,217,166,210,220,7,206,95,53,128,197,87,170,27,58,14,79,169,173,203,20,38,36,134,71,154,205,211,249,252,1,160,137,35,216,22,38,220,8,235,154,247,19,32,116,21,151,44,205,99,112,214,115,87,156,245,1,123,13,102,84,153,102,98,213,13,129,139,244,161,112,252,110,136,209,58,237,16,24,232,249,15,80,75,3,4,20,0,0,0,8,0,0,0,33,0,103,46,226,211,88,3,0,0,90,7,0,0,26,0,0,0,109,97,112,115,47,116,105,108,101,115,47,100,116,101,115,116,47,49,47,48,95,48,46,112,110,103,101,149,93,114,219,48,12,132,223,117,10,92,192,24,2,224,239,113,20,87,157,116,234,198,29,217,73,154,219,119,33,82,138,211,190,88,15,164,160,197,238,7,56,144,154,113,77,100,162,172,74,239,215,235,183,27,253,154,215,159,203,58,9,105,82,174,133,114,229,88,105,190,252,126,158,233,118,95,151,229,126,155,148,78,81,34,55,193,51,85,150,72,203,159,251,58,159,239,116,123,190,174,203,229,199,203,50,25,157,68,141,173,226,78,229,44,244,180,206,111,215,94,104,138,36,154,89,141,164,6,206,153,222,230,203,235,252,116,89,232,59,138,92,215,143,41,225,173,150,57,55,210,86,184,132,33,139,206,175,183,251,245,215,109,202,36,169,177,5,92,67,15,45,253,95,161,144,133,230,109,89,204,44,182,107,167,203,252,52,65,147,102,28,162,74,108,220,140,206,243,249,121,57,106,76,13,47,37,78,104,33,162,5,92,187,92,175,247,222,192,36,129,68,50,183,130,119,149,75,222,37,117,251,38,129,39,2,207,188,183,36,94,99,123,119,28,186,113,181,244,202,6,253,113,151,251,96,28,180,74,83,150,70,82,18,23,233,5,246,88,34,164,195,250,152,233,100,145,33,230,120,113,235,76,96,156,212,202,102,61,34,121,112,166,91,47,217,43,4,142,210,187,75,241,240,214,77,152,164,80,108,230,253,157,68,204,11,160,238,225,187,84,170,194,17,135,134,224,225,204,120,119,119,29,170,35,184,41,144,105,185,176,181,127,47,104,32,171,153,107,38,13,230,6,236,185,28,230,171,144,121,230,110,164,249,197,206,222,186,220,150,245,13,199,218,209,112,253,213,9,232,217,1,191,151,219,143,251,164,206,93,171,28,146,75,68,198,237,96,243,184,18,221,35,180,232,108,4,79,106,208,253,123,126,127,153,52,129,252,192,197,200,144,16,226,252,106,48,90,86,200,10,74,49,32,222,210,211,57,186,115,215,20,226,65,152,132,226,249,236,120,12,21,147,86,138,154,56,42,62,147,156,253,62,23,71,133,6,221,208,143,167,33,224,92,31,249,113,222,93,92,118,128,113,138,207,13,123,187,118,131,39,134,108,55,10,48,96,57,209,207,229,99,4,111,104,87,132,27,160,183,192,45,124,201,117,227,5,149,19,100,153,178,165,97,235,248,46,230,53,2,186,230,232,24,151,54,68,143,83,183,90,97,53,124,173,201,103,109,147,236,63,147,57,109,120,213,109,179,202,37,29,192,239,105,24,6,41,101,14,193,115,131,225,121,63,121,220,37,232,215,32,43,59,119,40,3,61,46,126,204,4,32,139,33,121,99,39,245,80,119,162,58,207,49,224,52,187,128,141,154,58,26,131,47,147,35,100,25,163,128,111,27,210,74,237,72,107,167,13,49,157,4,164,7,244,22,67,245,149,183,151,223,3,141,230,45,10,231,72,216,41,89,7,77,219,7,156,52,41,222,148,98,161,212,46,123,239,60,194,55,133,111,216,33,190,107,129,218,127,75,12,99,94,96,158,211,4,24,177,170,71,220,163,115,204,161,160,64,6,171,89,125,84,30,35,141,14,137,66,178,63,125,21,165,195,217,225,12,226,196,166,242,133,32,88,74,109,223,242,61,213,228,187,21,35,236,234,176,72,211,131,186,99,84,147,239,16,132,86,221,165,176,253,81,124,217,37,160,41,22,221,192,208,190,12,63,135,105,255,47,241,93,232,219,22,198,41,192,43,15,87,70,17,183,94,146,19,162,37,127,46,132,33,211,77,132,76,4,21,165,121,252,15,243,146,242,246,63,3,155,224,131,246,97,248,164,10,195,139,76,193,124,238,232,229,244,37,158,180,13,25,136,132,176,22,28,254,254,221,62,77,96,197,138,55,236,84,65,245,177,199,125,16,255,2,80,75,3,4,20,0,0,0,8,0,49,2,142,93,227,174,2,48,22,0,0,0,138,2,0,0,19,0,0,0,77,65,80,68,65,84,65,95,76,73,67,69,78,83,69,46,116,120,116,43,73,45,46,81,200,201,76,78,205,75,78,229,42,25,229,140,114,6,138,3,0,80,75,1,2,20,3,20,0,0,0,8,0,49,2,142,93,233,46,237,213,34,0,0,0,34,0,0,0,14,0,0,0,0,0,0,0,0,0,0,0,128,1,0,0,0,0,109,97,112,115,47,100,116,101,115,116,46,105,110,105,80,75,1,2,20,3,20,0,0,0,8,0,49,2,142,93,232,132,222,0,90,6,0,0,212,14,0,0,21,0,0,0,0,0,0,0,0,0,0,0,128,1,78,0,0,0,109,97,112,115,47,100,116,101,115,116,46,108,97,121,101,114,115,46,116,120,116,80,75,1,2,20,3,20,0,0,0,8,0,0,0,33,0,103,46,226,211,88,3,0,0,90,7,0,0,26,0,0,0,0,0,0,0,0,0,0,0,128,1,219,6,0,0,109,97,112,115,47,116,105,108,101,115,47,100,116,101,115,116,47,49,47,48,95,48,46,112,110,103,80,75,1,2,20,3,20,0,0,0,8,0,49,2,142,93,227,174,2,48,22,0,0,0,138,2,0,0,19,0,0,0,0,0,0,0,0,0,0,0,128,1,107,10,0,0,77,65,80,68,65,84,65,95,76,73,67,69,78,83,69,46,116,120,116,80,75,5,6,0,0,0,0,4,0,4,0,8,1,0,0,178,10,0,0,0,0};
static const size_t kTestDeflateLayers = 3796, kTestDeflateTile = 1882;

static std::string OstRead(const std::wstring& p) { std::string s; HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return s;
    LARGE_INTEGER z; if (GetFileSizeEx(h, &z) && z.QuadPart > 0) { s.resize((size_t)z.QuadPart); DWORD g = 0; if (!ReadFile(h, &s[0], (DWORD)s.size(), &g, nullptr) || g != s.size()) s.clear(); } CloseHandle(h); return s; }
static bool OstWrite(const std::wstring& p, const std::string& d) { OssMkDirs(p.substr(0, p.find_last_of(L'\\'))); HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return false; DWORD w = 0; bool ok = !d.size() || (WriteFile(h, d.data(), (DWORD)d.size(), &w, nullptr) && w == d.size()); CloseHandle(h); return ok; }
static bool OstZip(const std::wstring& p, const std::vector<std::pair<std::string, std::string>>& items) {
    ZW z; z.f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (z.f == INVALID_HANDLE_VALUE) return false;
    for (auto& it : items) ZwAdd(z, it.first, (const unsigned char*)it.second.data(), it.second.size()); bool ok = ZwFinish(z); CloseHandle(z.f); return ok; }
static int OssMapDataSelfTest(const std::wstring& dir) {
    OssRemoveTree(dir); OssMkDirs(dir); FILE* f = _wfopen((dir + L"\\mapdata_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); };
    std::wstring A = dir + L"\\A", B = dir + L"\\B", D = dir + L"\\D"; std::string big; for (int i = 0; i < 70000; i++) big += (char)(i * 31 + (i >> 8));
    std::vector<std::pair<std::string, std::string>> stock = {{"maps/a.ini", "[map]\ntitle=A\nimage=a.jpg\n"}, {"maps/a.jpg", big}, {"maps/a.layers.txt", "ammo 1 2 3 Box\n"}, {"maps/tiles/a/1/0_0.png", std::string("\x89PNG\r\n", 6) + big.substr(0, 999)},
        {"maps/floors/a/floors.txt", "1st\n"}, {"maps/empty.txt", ""}};
    for (auto& s : stock) OstWrite(A + L"\\" + ZNameW(s.first), s.second);
    OstWrite(A + L"\\maps\\evil.exe", "MZ"); OstWrite(A + L"\\MiniMapQuest.ini", "[x]\n"); OstWrite(A + L"\\data\\quests\\quests_pve.json", "{\"progress\":\"mine\"}"); OstWrite(A + L"\\data\\loot\\own.json", "{}"); OstWrite(A + L"\\pins\\a.pins.txt", "pin\n"); OstWrite(A + L"\\MiniMapQuest.log", "log\n");
    // 1. export
    std::wstring err, info, zipA = dir + L"\\MiniMapQuest-mapdata.zip"; bool ok = OssExportZip(A, zipA, err, info); C(ok, L"export ok: " + info + err);
    std::vector<ZEnt> v; { HANDLE h = CreateFileW(zipA.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); if (h != INVALID_HANDLE_VALUE) { ZipList(h, v, err); CloseHandle(h); } }
    std::set<std::string> names; for (auto& e : v) names.insert(e.name);
    C(names.size() == 7 + (names.count("data/lootedits/a.json") ? 1 : 0) && names.count("MAPDATA_LICENSE.txt") && names.count("maps/a.ini") && names.count("maps/tiles/a/1/0_0.png") && names.count("maps/floors/a/floors.txt"), L"export holds exactly the 6 stock files + licence (" + std::to_wstring(names.size()) + L" entries)");
    C(!names.count("maps/evil.exe") && !names.count("MiniMapQuest.ini") && !names.count("data/quests/quests_pve.json") && !names.count("data/loot/own.json") && !names.count("pins/a.pins.txt") && !names.count("MiniMapQuest.log"), L"export leaves out .exe, settings, quest progress, own loot, pins, log");
    ULONGLONG tot = 0; err.clear(); C(ZipValidatePack(v, err, tot), L"exported zip validates");
    // 2. import into a fresh folder, then over an existing maps folder
    C(OssStageZip(B, zipA, err) && OssSwapIn(B, err), L"import into an empty folder: " + err);
    bool same = true; for (auto& s : stock) if (OstRead(B + L"\\" + ZNameW(s.first)) != s.second || GetFileAttributesW((B + L"\\" + ZNameW(s.first)).c_str()) == INVALID_FILE_ATTRIBUTES) same = false;
    C(same, L"imported files are byte-identical to the exported ones"); C(GetFileAttributesW((B + L"\\MAPDATA_LICENSE.txt").c_str()) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW((B + L"\\_mapdata_tmp").c_str()) == INVALID_FILE_ATTRIBUTES, L"licence installed, temp folder gone");
    OstWrite(B + L"\\data\\quests\\quests_pve.json", "{\"progress\":\"keep me\"}"); std::wstring zq = dir + L"\\withquests.zip";
    OstZip(zq, {{"maps/a.ini", "[map]\ntitle=A2\n"}, {"maps/b.ini", "[map]\ntitle=B\n"}, {"data/quests/quests_pve.json", "NEW"}, {"data/quests/quests_pvp.json", "NEWPVP"}});
    C(OssStageZip(B, zq, err) && OssSwapIn(B, err), L"re-import over existing maps: " + err);
    int olds = 0; { WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((B + L"\\maps_old_*").c_str(), &fd); if (h != INVALID_HANDLE_VALUE) { do olds++; while (FindNextFileW(h, &fd)); FindClose(h); } }
    C(olds == 1 && OstRead(B + L"\\maps\\a.ini").find("A2") != std::string::npos && GetFileAttributesW((B + L"\\maps\\a.jpg").c_str()) == INVALID_FILE_ATTRIBUTES, L"old maps folder kept as maps_old_<time>, new maps in place");
    C(OstRead(B + L"\\data\\quests\\quests_pve.json") == "{\"progress\":\"keep me\"}" && OstRead(B + L"\\data\\quests\\quests_pvp.json") == "NEWPVP", L"existing quest file never overwritten, missing one added");
    // 3. a real deflate zip (fixed + dynamic Huffman blocks, written by Python's zlib): CRC-checked unpack
    OstWrite(dir + L"\\deflate.zip", std::string((const char*)kTestDeflateZip, sizeof kTestDeflateZip));
    C(OssStageZip(D, dir + L"\\deflate.zip", err) && OssSwapIn(D, err), L"deflate zip unpacks (CRC-32 verified): " + err);
    C(OstRead(D + L"\\maps\\dtest.layers.txt").size() == kTestDeflateLayers && OstRead(D + L"\\maps\\tiles\\dtest\\1\\0_0.png").size() == kTestDeflateTile && OstRead(D + L"\\maps\\dtest.ini").find("title=DTest") != std::string::npos, L"deflate zip file sizes and content match");
    // 4. bad zips: each must be refused with a message and leave nothing behind
    const std::string ini = "[map]\ntitle=X\n"; int n = 0;
    auto bad = [&](const wchar_t* label, const std::vector<std::pair<std::string, std::string>>& items) { std::wstring root = dir + L"\\N" + std::to_wstring(++n), z = dir + L"\\bad" + std::to_wstring(n) + L".zip"; OstZip(z, items); std::wstring e;
        bool rej = !OssStageZip(root, z, e); bool clean = GetFileAttributesW((root + L"\\maps").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW((root + L"\\_mapdata_tmp").c_str()) == INVALID_FILE_ATTRIBUTES;
        C(rej && clean && !e.empty(), std::wstring(L"rejected: ") + label + L"  ->  " + e); };
    bad(L"path traversal ../evil.txt", {{"maps/a.ini", ini}, {"../evil.txt", "x"}}); bad(L"path traversal maps/../../x.ini", {{"maps/a.ini", ini}, {"maps/../../x.ini", "x"}});
    bad(L"absolute path /maps/a.ini", {{"/maps/a.ini", ini}}); bad(L"backslash name maps\\a.ini", {{"maps\\a.ini", ini}}); bad(L"drive letter C:/maps/a.ini", {{"C:/maps/a.ini", ini}});
    bad(L"program file maps/run.exe", {{"maps/a.ini", ini}, {"maps/run.exe", "MZ"}}); bad(L"top-level junk readme.txt", {{"maps/a.ini", ini}, {"readme.txt", "x"}}); bad(L"program MiniMapQuest.exe", {{"maps/a.ini", ini}, {"MiniMapQuest.exe", "MZ"}});
    bad(L"no maps/<map>.ini", {{"MAPDATA_LICENSE.txt", "x"}, {"maps/a.txt", "x"}}); bad(L"data/loot (own data, not stock)", {{"maps/a.ini", ini}, {"data/loot/x.json", "{}"}}); bad(L"data/quests/sub/x.json", {{"maps/a.ini", ini}, {"data/quests/sub/x.json", "{}"}});
    bad(L"same file twice", {{"maps/a.ini", ini}, {"maps/A.ini", ini}}); bad(L"empty zip", {});
    { std::wstring root = dir + L"\\N" + std::to_wstring(++n), z = dir + L"\\bad" + std::to_wstring(n) + L".zip", e; OstWrite(z, "this is not a zip file at all, just text that is long enough to look at"); C(!OssStageZip(root, z, e) && !e.empty(), L"rejected: not a zip -> " + e); }
    { std::wstring root = dir + L"\\N" + std::to_wstring(++n), z = dir + L"\\bad" + std::to_wstring(n) + L".zip", e; std::string d = OstRead(zipA); OstWrite(z, d.substr(0, d.size() / 2)); C(!OssStageZip(root, z, e) && !e.empty(), L"rejected: truncated zip -> " + e); }
    { std::wstring root = dir + L"\\N" + std::to_wstring(++n), z = dir + L"\\bad" + std::to_wstring(n) + L".zip", e; std::string d = OstRead(zipA); size_t pos = 0; for (auto& en : v) if (en.name == "maps/a.layers.txt") pos = en.lho + 30 + en.name.size(); d[pos] ^= 0x55; OstWrite(z, d);
      bool rej = !OssStageZip(root, z, e); C(rej && e.find(L"CRC") != std::wstring::npos && GetFileAttributesW((root + L"\\_mapdata_tmp").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW((root + L"\\maps").c_str()) == INVALID_FILE_ATTRIBUTES, L"rejected: corrupted file (CRC-32) and temp files removed -> " + e); }
    C(GetFileAttributesW((dir + L"\\evil.txt").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW((dir + L"\\..\\evil.txt").c_str()) == INVALID_FILE_ATTRIBUTES, L"nothing was written outside the target folders");
    // 5. loot edits travel in the zip and are merged on import (same category + position = same entry), never replaced; the validator allows only one level of .json there
    { std::wstring E = dir + L"\\E", F = dir + L"\\F", zl = dir + L"\\loot_export.zip", e2, i2;
      OstWrite(E + L"\\maps\\a.ini", "[map]\ntitle=A\nimage=a.jpg\n"); OstWrite(E + L"\\maps\\a.jpg", "jpg");
      OstWrite(E + L"\\data\\lootedits\\a.json", "{\"schema\":1,\"map\":\"a\",\"deleted\":[],\"added\":[{\"category\":\"cache\",\"x\":10,\"z\":20,\"y\":0,\"floor\":\"ground\",\"name\":\"Found stash\"}]}");
      bool okE = OssExportZip(E, zl, e2, i2); std::vector<ZEnt> lv; { HANDLE h = CreateFileW(zl.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); if (h != INVALID_HANDLE_VALUE) { ZipList(h, lv, e2); CloseHandle(h); } }
      std::set<std::string> ln; for (auto& en : lv) ln.insert(en.name); ULONGLONG tt = 0; std::wstring ve; C(okE && ln.count("data/lootedits/a.json") && ZipValidatePack(lv, ve, tt), L"export includes data/lootedits/a.json and the zip validates: " + e2 + ve);
      OstWrite(F + L"\\data\\lootedits\\a.json", "{\"schema\":1,\"map\":\"a\",\"deleted\":[],\"added\":[{\"category\":\"safe\",\"x\":50,\"z\":50,\"y\":0,\"floor\":\"ground\",\"name\":\"My own spot\"}]}");
      std::wstring ei; C(OssStageZip(F, zl, ei) && OssSwapIn(F, ei), L"import merges loot edits: " + ei);
      std::string mj = OstRead(F + L"\\data\\lootedits\\a.json"); auto cnt = [&](const std::string& n2) { int c = 0; for (size_t p = mj.find(n2); p != std::string::npos; p = mj.find(n2, p + 1)) c++; return c; };
      C(cnt("Found stash") == 1 && cnt("My own spot") == 1, L"after import both my spot and the zip's spot are there");
      ei.clear(); OssStageZip(F, zl, ei); OssSwapIn(F, ei); mj = OstRead(F + L"\\data\\lootedits\\a.json"); C(cnt("Found stash") == 1 && cnt("My own spot") == 1, L"importing the same zip again adds no duplicates");
      std::wstring eb; int nb = 0; auto badl = [&](const wchar_t* label, const std::vector<std::pair<std::string, std::string>>& items) { std::wstring root = dir + L"\\L" + std::to_wstring(++nb), z = dir + L"\\badl" + std::to_wstring(nb) + L".zip", e; OstZip(z, items); bool rej = !OssStageZip(root, z, e); C(rej && !e.empty(), std::wstring(L"rejected: ") + label); };
      badl(L"data/lootedits/sub/x.json", {{"maps/a.ini", "[map]\ntitle=X\n"}, {"data/lootedits/sub/x.json", "{}"}}); badl(L"data/lootedits/x.exe", {{"maps/a.ini", "[map]\ntitle=X\n"}, {"data/lootedits/x.exe", "MZ"}}); }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 1 : 0; }
