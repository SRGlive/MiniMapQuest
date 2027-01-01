// Mini Map Quest 0.9.7 - free, unofficial, open-source map overlay for Escape from Tarkov (MIT licence, see LICENSE).
// It reads the EFT log files and screenshot file names only: no injection, no game-memory access, no input sending.
// Map data is NOT part of this repository: it is downloaded on first run (docs/MAPDATA.md). Source layout: build.sh concatenates the part*.cpp files.
#define MMQ_PUBLIC 1   // shared code paths of the public builds (help text, generic names)
#define MMQ_OSS 1      // open-source build: no PowerShell add-on, first-run privacy choice, map-data download
#define MMQ_VER L"0.9.7"
#define MMQ_VER_A "0.9.7"   // same version as a narrow string   // single source of the app version string (log, help, About); keep in step with MiniMapQuest.rc / manifest
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <commctrl.h>
#include <richedit.h>
#include <cctype>
#include <cstdint>
#include <shellapi.h>
#include <tlhelp32.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <commdlg.h>
#include <objidl.h>
#include <gdiplus.h>
#include <winhttp.h>   // v0.6.1 multiplayer: secure WebSocket (TLS by Windows)
#include <bcrypt.h>    // v0.6.1 multiplayer: SHA-256, PBKDF2, AES-256-GCM
#include <string>
#include <vector>
#include <set>
#include <map>
#include <array>
#include <tuple>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <algorithm>
#include <functional>
using namespace Gdiplus;

static const wchar_t* APPNAME = L"Mini Map Quest";
static std::wstring g_dir, g_ini, g_log;

// ---------------------------------------------------------------- utils
static void Log(const wchar_t* fmt, ...) {
    wchar_t buf[2048]; va_list a; va_start(a, fmt); _vsnwprintf(buf, 2047, fmt, a); va_end(a); buf[2047] = 0;
    SYSTEMTIME st; GetLocalTime(&st);
    FILE* f = _wfopen(g_log.c_str(), L"a, ccs=UTF-8");
    if (f) { fwprintf(f, L"%04d-%02d-%02d %02d:%02d:%02d  %ls\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, buf); fclose(f); }
}
static std::wstring IniGet(const std::wstring& file, const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
    wchar_t b[1024]; GetPrivateProfileStringW(sec, key, def, b, 1024, file.c_str()); return b;
}
static double IniD(const wchar_t* sec, const wchar_t* key, double def) {
    std::wstring s = IniGet(g_ini, sec, key, L""); return s.empty() ? def : _wtof(s.c_str());
}
static void IniSet(const wchar_t* sec, const wchar_t* key, const std::wstring& v) { WritePrivateProfileStringW(sec, key, v.c_str(), g_ini.c_str()); }
static std::wstring Expand(const std::wstring& s) { wchar_t b[2048]; ExpandEnvironmentStringsW(s.c_str(), b, 2048); return b; }
static bool DirExists(const std::wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static std::wstring Lower(std::wstring s) { for (auto& c : s) c = towlower(c); return s; }
static std::wstring Utf8(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); if (!w.empty() && w[0] == 0xFEFF) w.erase(0, 1); return w;   // drop the BOM that ccs=UTF-8 files start with
}
static bool ReadAll(const std::wstring& p, std::string& out, size_t maxTail = 0) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz); long long n = sz.QuadPart, off = 0;
    if (maxTail && n > (long long)maxTail) { off = n - maxTail; n = maxTail; LARGE_INTEGER o; o.QuadPart = off; SetFilePointerEx(h, o, nullptr, FILE_BEGIN); }
    out.resize((size_t)n); DWORD rd = 0; BOOL ok = ReadFile(h, &out[0], (DWORD)n, &rd, nullptr); out.resize(rd); CloseHandle(h); return ok;
}

// ---------------------------------------------------------------- maps
struct Label { double x, z; std::wstring text; };
struct LPoint { int layer; double x, z, y; std::wstring text, card; int fl = -1;   // fl = floor index from y (-1 ground / unknown)
    std::wstring id, source, method; bool needsReview = false; std::vector<std::wstring> plans;   // optional own-loot JSON fields (data\\loot)
    std::wstring author; long long whenMs = 0; bool fresh = false;   // loot edits: who found it, when (ms since 1970), highlighted as new since the last sync
    int type = -1;   // loose-loot type tag (LT_*): -1 = not set (shown as Other)
};
enum { P_PLACE, P_EXIT, P_TRANSIT, P_BTR, P_SPAWN, P_DOOR, P_PADLOCK };
struct Poi { int kind, tier; double x, z; std::wstring text; double y = 0; int fl = -1; };   // y optional; fl = floor (-1 ground) like LPoint
struct MapNote { double x = 0, z = 0, y = 0; int fl = -1; std::wstring id, title, text; };   // user map notes/pins (data\notes\<map>.json)
enum { ZN_POLY = 0, ZN_CIRCLE = 1 };   // v0.9.1 custom zones
struct ZPt { double x = 0, z = 0; };
struct MapZone {   // v0.9.1 custom zone drawn on the map (data\zones\<map>.json)
    std::wstring id, label;
    int shape = ZN_POLY, preset = 0;
    int fl = -1; bool allFloors = true;   // fl: -1 ground, >= 0 floor index (ignored when allFloors)
    int opacity = 35;                     // fill opacity, percent
    std::vector<ZPt> pts;                 // polygon vertices, or the circle centre (pts[0])
    double r = 0;                         // circle radius in world units
};
struct MapDef {
    std::wstring key, title; Bitmap* img = nullptr; int zoom = 0; double t[4] = {0}; double rot = 0, ox = 0, oy = 0;
    double bx0 = 0, bz0 = 0, bx1 = 0, bz1 = 0; std::vector<Label> labels; std::vector<LPoint> pts; std::vector<LPoint> basePts;   // basePts = the shipped loot before data\lootedits is applied (for the edit diff)
    std::vector<Poi> pois; std::vector<MapNote> notes; std::vector<MapZone> zones;   // v0.9.1 custom zones (data\zones\<map>.json)
    std::vector<int> tileLevels;   // hi-res tile levels found under maps\tiles\<key>\<z>
    std::vector<std::wstring> aliases;   // lower-case EFT location ids / scene names from the ini (log auto-detect)
    struct FloorExt { double h0, h1; std::vector<std::array<double, 4>> b; };   // height range + optional boxes (game x0,z0,x1,z1)
    struct FloorDef { std::wstring id, name, src; int level = 1; std::vector<FloorExt> ext; std::vector<int> levels; int covZ = -1; std::set<long long> cov; };   // cov = overlay tiles at level covZ (~10-25 m squares): where this floor has a plan
    std::vector<FloorDef> floors; bool ptsY = false;   // floor overlays (maps\floors\<key>\floors.txt); ptsY = loot has usable floor (height or own-data floor field)
    int extMode097 = -1;
    std::vector<std::pair<size_t, Poi>> extHidden097;
    std::vector<Poi> extAdded097;
    bool ownLoot = false, ownPoi = false;   // true once data\loot / data\poi is the live source (edits persist there)
    int maxZoom = 25, pinZoom = 4; double fit[4] = {0, 0, 0, 0};   // fit= u0,v0,u1,v1: the image part 1x shows (whole image if empty)   // ini maxzoom= / pinzoom= (default from the map size: big maps 25x, small maps less)
};
static std::vector<MapDef> g_maps;
// loot layers = loot categories. The first five keep their old bit (old [layers] mask values stay valid).
enum { L_VALUABLE, L_KEY, L_JACKET, L_SAFE, L_CACHE, L_AMMO, L_ARMOR, L_BPDOCS, L_CRATE, L_DEADSCAV, L_DUFFLE, L_FILING, L_GRENADE,
       L_LOOSE, L_MEDS, L_MONEY, L_OTHER, L_PC, L_PROV, L_TOOLBOX, L_WEAPONBOX, L_WEAPONMODS, L_COUNT };
static const int L_ALLMASK = (1 << L_COUNT) - 1;
static const wchar_t* LNAME[L_COUNT] = {L"valuable", L"key", L"jacket", L"safe", L"cache", L"ammo", L"armor", L"bpdocs", L"crate", L"deadscav", L"duffle",
    L"filing", L"grenade", L"loose", L"meds", L"money", L"other", L"pc", L"provisions", L"toolbox", L"weaponbox", L"weaponmods"};
static const wchar_t* LTITLE[L_COUNT] = {L"High Value Loose Loot", L"Keys", L"Jackets", L"Safes", L"Caches", L"Ammo Box", L"Armor", L"Battle Pass Docs", L"Crates", L"Dead Scavs",
    L"Duffle Bags", L"Filing Cabinets", L"Grenades", L"Loose Loot", L"Meds", L"Money", L"Other Loot", L"PC Blocks", L"Provisions", L"Toolboxes", L"Weapon Boxes", L"Weapon Mods"};
static const Color LCOL[L_COUNT] = {Color(255, 255, 196, 0), Color(255, 70, 215, 255), Color(255, 185, 120, 255), Color(255, 255, 60, 60), Color(255, 110, 245, 110),
    Color(255, 240, 140, 40), Color(255, 120, 150, 230), Color(255, 240, 235, 160), Color(255, 205, 155, 95), Color(255, 255, 120, 160),
    Color(255, 175, 135, 90), Color(255, 175, 180, 190), Color(255, 120, 175, 60), Color(255, 235, 235, 235), Color(255, 255, 255, 255),
    Color(255, 60, 210, 165), Color(255, 175, 175, 255), Color(255, 80, 150, 255), Color(255, 250, 215, 120), Color(255, 255, 110, 20),
    Color(255, 160, 180, 90), Color(255, 255, 100, 210)};
static bool Clickable(int li) { return li == L_KEY || li == L_VALUABLE || li == L_CACHE; }
// loose-loot type tags (v0.7.7): what kind of loot a loose-loot spot (loose / valuable / key spawn) holds
enum { LT_PROV, LT_TECH, LT_VAL, LT_MED, LT_WPARTS, LT_AMMO, LT_KEYS, LT_BARTER, LT_OTHER, LT_COUNT };
static const int LT_ALLMASK = (1 << LT_COUNT) - 1;
static const wchar_t* LTNAME[LT_COUNT] = {L"provisions", L"tech", L"valuables", L"medical", L"weaponparts", L"ammo", L"keys", L"barter", L"other"};
static const wchar_t* LTTITLE[LT_COUNT] = {L"Provisions (food & water)", L"Tech", L"Valuables", L"Medical", L"Weapon parts", L"Ammo", L"Keys", L"Barter", L"Other"};
static bool IsLooseLayer(int li) { return li == L_LOOSE || li == L_VALUABLE || li == L_KEY; }
static int LootTypeFromName(const std::wstring& s) { for (int i = 0; i < LT_COUNT; i++) if (s == LTNAME[i]) return i; return -1; }
static int g_lootTypes = LT_ALLMASK;   // Loot menu: loose-loot type filter (bit per LT_*)

static void ToImg(const MapDef& m, double x, double z, double& u, double& v) {
    // tarkov.dev: latLng = [z, x]; rotate by coordinateRotation; Leaflet L.Transformation(sx, ox, -sz, oy) at 2^zoom.
    double r = m.rot * 3.14159265358979323846 / 180.0, rx = x * cos(r) - z * sin(r), rz = x * sin(r) + z * cos(r), s = pow(2.0, m.zoom);
    u = s * (m.t[0] * rx + m.t[1]) - m.ox; v = s * (-m.t[2] * rz + m.t[3]) - m.oy;
}
static void FromImg(const MapDef& m, double u, double v, double& x, double& z) {
    // inverse of ToImg (same tarkov.dev transform)
    double s = pow(2.0, m.zoom), rx = ((u + m.ox) / s - m.t[1]) / (m.t[0] ? m.t[0] : 1e-9);
    double rz = (m.t[3] - (v + m.oy) / s) / (m.t[2] ? m.t[2] : 1e-9);
    double r = m.rot * 3.14159265358979323846 / 180.0;
    x = rx * cos(r) + rz * sin(r); z = -rx * sin(r) + rz * cos(r);
}
static bool InBounds(const MapDef& m, double x, double z, double margin = 30) {
    return x >= std::min(m.bx0, m.bx1) - margin && x <= std::max(m.bx0, m.bx1) + margin && z >= std::min(m.bz0, m.bz1) - margin && z <= std::max(m.bz0, m.bz1) + margin;
}
// floor whose height range (and box, if any) contains the point; -1 = ground level. First match in file order (tarkov.dev layer order).
static int FloorAt(const MapDef& m, double x, double y, double z) {
    // a height range alone is not enough (e.g. Shoreline's floors have no boxes, hills reach the same heights): the floor also needs a plan near the point
    auto covered = [&](const MapDef::FloorDef& F) { if (F.covZ < 0 || F.cov.empty()) return true; double r = m.rot * 3.14159265358979323846 / 180.0, rx = x * cos(r) - z * sin(r), rz = x * sin(r) + z * cos(r), s = pow(2.0, F.covZ);
        long long tx = (long long)floor(s * (m.t[0] * rx + m.t[1]) / 256.0), ty = (long long)floor(s * (-m.t[2] * rz + m.t[3]) / 256.0); return F.cov.count((tx << 32) | (ty & 0xffffffffLL)) > 0; };
    for (size_t i = 0; i < m.floors.size(); i++) { bool hit = false;
        for (auto& e : m.floors[i].ext) { if (y < e.h0 || y >= e.h1) continue; if (e.b.empty()) { hit = true; break; }
            for (auto& b : e.b) if (x >= std::min(b[0], b[2]) && x <= std::max(b[0], b[2]) && z >= std::min(b[1], b[3]) && z <= std::max(b[1], b[3])) { hit = true; break; } if (hit) break; }
        if (hit && covered(m.floors[i])) return (int)i; }
    return -1; }
// Prefer data\loot\<map>.json (own editable loot+floor) when present; falls back to layers.txt. Defined after JSON parser (part_rest).
static void ApplyOwnLoot(MapDef& m);
// v0.7.7: loot downloaded from the tarkov.dev API (part_lootapi.cpp) is kept in data\tarkovdev\<map>.layers.txt / .loottypes.txt and,
// when present, is read instead of the map-data pack's maps\<map>.layers.txt / .loottypes.txt (the pack files are never modified).
static std::wstring g_lootApiDirOverride;   // selftests only
static std::wstring LootApiDir() { return g_lootApiDirOverride.empty() ? g_dir + L"\\data\\tarkovdev" : g_lootApiDirOverride; }
static bool LootApiHas(const std::wstring& key) { return GetFileAttributesW((LootApiDir() + L"\\" + key + L".layers.txt").c_str()) != INVALID_FILE_ATTRIBUTES; }
static std::wstring LootLayersFile(const std::wstring& md, const std::wstring& key) { return LootApiHas(key) ? LootApiDir() + L"\\" + key + L".layers.txt" : md + L"\\" + key + L".layers.txt"; }
static std::wstring LootTypesFile(const std::wstring& key) { return LootApiHas(key) ? LootApiDir() + L"\\" + key + L".loottypes.txt" : g_dir + L"\\maps\\" + key + L".loottypes.txt"; }
static void LootApiStart(); static void LootApiUsePack(); static bool LootApiAnyCache(); static std::wstring LootApiSourceText(const std::wstring& key);
static bool g_laAutoYes = false;
static int g_laUiDelayMs = 0; static std::string g_laUiFixture;   // --ui-lootapi screenshots only (--ui-slow, --ui-answer <file>)
static void ApplyLootEdits(MapDef& m); static void ApplyLootTypes(MapDef& m); static bool MergeLootEditsFile(const std::wstring& src, const std::wstring& dst); static int LootEditSelfTest(const std::wstring& out); static int LootE2E(const std::wstring& bus, const std::wstring& role);
static bool SaveOwnLoot(const MapDef& m, std::wstring* err);
static void ApplyOwnPoi(MapDef& m);   // data\poi\<map>.json replaces pois when present
static void ApplySeasonExtracts(MapDef& m);   // v0.9.6 new tarkov.dev extracts / transits built into the exe (part_extracts.cpp)
static void MapSyncAfterLoad();   // 2026-12-28 tarkov.dev padlocks, extract/lock sync, End of the Line (part_mapsync.cpp)
static bool SaveOwnPoi(const MapDef& m, std::wstring* err);
static void ApplyOwnNotes(MapDef& m); // data\notes\<map>.json (additive user notes/pins)
static void ApplyOwnZones(MapDef& m); // v0.9.1 data\zones\<map>.json (custom polygon / circle zones)
static void ZonesDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0);   // v0.9.1 (part_zones.cpp)
static void ZoneDrawPreview(Graphics& g, MapDef* m);
static void ApplyOwnRoutes(MapDef& m); // routes\<map>.route.json (planned routes, part_routes.cpp)
static void RoutesDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0);
static void RouteDrawPreview(Graphics& g, MapDef* m);
static void MiniEdgeGlowDraw(Graphics& g, MapDef* m, int W, int H);
static int EdgeIndicatorSelfTest(const std::wstring& outdir);
static void RoutePoll();
static bool SaveOwnNotes(const MapDef& m, std::wstring* err);
static void AssignDoorFloors(MapDef& m);
// in-map edit (part_edit.cpp): right-click add/edit/delete, Save / Save As / export share pack
static void MapEditMenu(HWND h, int sx, int sy);
static void MapEditDrawNotes(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0);
static bool MapEditHoverNote(MapDef* m, float mx, float my, double u0, double v0, double sc, float x, float y, std::wstring& txt, double& wx, double& wz);
static void MapEditAppendTray(HMENU m);
static bool MapEditTrayCmd(int id);
static void MapEditLoadAll();
static void LoadFloors(MapDef& m, const std::wstring& md) {
    std::string s; std::wstring fd = md + L"\\floors\\" + m.key; if (!ReadAll(fd + L"\\floors.txt", s)) {
        for (const wchar_t* k : {L"customs", L"factory", L"ground-zero", L"interchange", L"reserve", L"shoreline", L"streets-of-tarkov", L"the-lab"})
            if (m.key == k) Log(L"map %ls: FLOOR DATA MISSING (%ls\\floors.txt) - no floor selector, Num9 / Num3 do nothing on this map", m.key.c_str(), fd.c_str());
        return; }
    for (size_t p = 0; p < s.size();) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size(); std::string ln = s.substr(p, e - p); p = e + 1;
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back(); if (ln.empty() || ln[0] == '#') continue;
        std::vector<std::string> f; for (size_t a = 0, b; ; a = b + 1) { b = ln.find('|', a); f.push_back(ln.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; }
        if (f[0] == "floor" && f.size() >= 4) { MapDef::FloorDef d; d.id = Utf8(f[1]); d.level = atoi(f[2].c_str()); d.name = Utf8(f[3]); if (f.size() > 4) d.src = Utf8(f[4]);
            for (int z = 1; z <= 8; z++) if (DirExists(fd + L"\\" + d.id + L"\\" + std::to_wstring(z))) d.levels.push_back(z);
            for (int z : d.levels) if (256.0 / (std::max(1e-6, m.t[0]) * pow(2.0, z)) >= 10.0) d.covZ = z;   // finest level whose 256 px tile is still >= 10 m
            if (d.covZ < 0 && !d.levels.empty()) d.covZ = d.levels.front();
            if (d.covZ >= 0) { WIN32_FIND_DATAW w; HANDLE h = FindFirstFileW((fd + L"\\" + d.id + L"\\" + std::to_wstring(d.covZ) + L"\\*.png").c_str(), &w);
                if (h != INVALID_HANDLE_VALUE) { do { long long tx, ty; if (swscanf(w.cFileName, L"%lld_%lld", &tx, &ty) == 2) d.cov.insert((tx << 32) | (ty & 0xffffffffLL)); } while (FindNextFileW(h, &w)); FindClose(h); } }
            if (!d.levels.empty()) m.floors.push_back(d); else Log(L"map %ls: floor %ls has no overlay tiles - skipped", m.key.c_str(), d.id.c_str()); }
        else if (f[0] == "ext" && f.size() >= 4) { std::wstring id = Utf8(f[1]); for (auto& d : m.floors) if (d.id == id) { MapDef::FloorExt x; x.h0 = atof(f[2].c_str()); x.h1 = atof(f[3].c_str());
                if (f.size() > 4) { std::string bs = f[4] + ";"; for (size_t a = 0, b; (b = bs.find(';', a)) != std::string::npos; a = b + 1) { std::array<double, 4> bb; if (sscanf(bs.substr(a, b - a).c_str(), "%lf,%lf,%lf,%lf", &bb[0], &bb[1], &bb[2], &bb[3]) == 4) x.b.push_back(bb); } }
                d.ext.push_back(x); } } }
    for (auto& p : m.pts) if (fabs(p.y) > 0.01) { m.ptsY = true; break; }
    if (m.ptsY) for (auto& p : m.pts) p.fl = FloorAt(m, p.x, p.y, p.z);
    std::wstring names; for (auto& d : m.floors) { std::wstring lv; for (int z : d.levels) lv += L" " + std::to_wstring(z); names += L" " + d.id + L" (z" + lv + L")"; }
    Log(L"map %ls: %d floor overlay(s):%ls%ls", m.key.c_str(), (int)m.floors.size(), names.c_str(), m.ptsY ? L"" : L" (loot points without height)"); }
static void LoadMaps() {
    std::wstring md = g_dir + L"\\maps"; std::vector<std::wstring> keys;   // every maps\<key>.ini is a map
    { WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW((md + L"\\*.ini").c_str(), &fd);
      if (fh != INVALID_HANDLE_VALUE) { do { if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue; std::wstring n = fd.cFileName; if (n.size() > 4) keys.push_back(Lower(n.substr(0, n.size() - 4))); } while (FindNextFileW(fh, &fd)); FindClose(fh); } }
    for (const std::wstring& kk : keys) { const wchar_t* k = kk.c_str();
        std::wstring ini = md + L"\\" + k + L".ini"; if (GetFileAttributesW(ini.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        MapDef m; m.key = k; m.title = IniGet(ini, L"map", L"title", k);
        { std::wstring a = Lower(IniGet(ini, L"map", L"aliases", L"")) + L","; for (size_t p = 0, e; (e = a.find(L',', p)) != std::wstring::npos; p = e + 1) { std::wstring t = a.substr(p, e - p); while (!t.empty() && t[0] == L' ') t.erase(0, 1); while (!t.empty() && t.back() == L' ') t.pop_back(); if (!t.empty()) m.aliases.push_back(t); } }
        m.zoom = _wtoi(IniGet(ini, L"map", L"zoom", L"0").c_str()); m.rot = _wtof(IniGet(ini, L"map", L"rotation", L"0").c_str());
        swscanf(IniGet(ini, L"map", L"transform", L"").c_str(), L"%lf,%lf,%lf,%lf", &m.t[0], &m.t[1], &m.t[2], &m.t[3]);
        swscanf(IniGet(ini, L"map", L"origin", L"").c_str(), L"%lf,%lf", &m.ox, &m.oy);
        swscanf(IniGet(ini, L"map", L"bounds", L"").c_str(), L"%lf,%lf,%lf,%lf", &m.bx0, &m.bz0, &m.bx1, &m.bz1);
        { double ext = std::max(fabs(m.bx1 - m.bx0), fabs(m.bz1 - m.bz0)); int dmax = ext >= 500 ? 25 : ext >= 250 ? 12 : 8, dpin = ext >= 500 ? 6 : ext >= 250 ? 4 : 2;
          m.maxZoom = std::clamp(_wtoi(IniGet(ini, L"map", L"maxzoom", std::to_wstring(dmax).c_str()).c_str()), 2, 25);
          m.maxZoom = 50;   // v0.7.7: 35x / 50x steps on every map (the ini maxzoom value is no longer a cap)
          m.pinZoom = std::clamp(_wtoi(IniGet(ini, L"map", L"pinzoom", std::to_wstring(dpin).c_str()).c_str()), 1, m.maxZoom);
          swscanf(IniGet(ini, L"map", L"fit", L"").c_str(), L"%lf,%lf,%lf,%lf", &m.fit[0], &m.fit[1], &m.fit[2], &m.fit[3]); }
        std::wstring imgp = md + L"\\" + IniGet(ini, L"map", L"image", (std::wstring(k) + L".jpg").c_str());
        m.img = Bitmap::FromFile(imgp.c_str()); if (m.img && m.img->GetLastStatus() != Ok) { delete m.img; m.img = nullptr; }
        std::string s;
        if (ReadAll(md + L"\\" + k + L".labels.txt", s)) {
            for (size_t p = 0; p < s.size();) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
                std::string ln = s.substr(p, e - p); p = e + 1; double x, z; int n = 0;
                if (sscanf(ln.c_str(), "%lf %lf %n", &x, &z, &n) >= 2 && n > 0) { std::string t = ln.substr(n); while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back(); m.labels.push_back({x, z, Utf8(t)}); } }
        }
        if (ReadAll(LootLayersFile(md, k), s)) {   // v0.7.7: tarkov.dev API copy when present, else the pack
            for (size_t p = 0; p < s.size();) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
                std::string ln = s.substr(p, e - p); p = e + 1; if (ln.empty() || ln[0] == '#') continue;
                char ly[32]; double x, z, y; int n = 0;
                if (sscanf(ln.c_str(), "%31s %lf %lf %lf %n", ly, &x, &z, &y, &n) >= 4) {
                    std::wstring lw = Utf8(ly); int li = -1; for (int i = 0; i < L_COUNT; i++) if (lw == LNAME[i]) li = i;
                    if (li < 0) continue; std::string t = n > 0 ? ln.substr(n) : ""; while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
                    std::string card; size_t tab = t.find('\t'); if (tab != std::string::npos) { card = t.substr(tab + 1); t = t.substr(0, tab); while (!t.empty() && t.back() == ' ') t.pop_back(); }
                    for (size_t q = 0; (q = card.find("\\n", q)) != std::string::npos;) card.replace(q, 2, "\n");
                    m.pts.push_back({li, x, z, y, Utf8(t), Utf8(card)});
                } }
        }
        if (ReadAll(md + L"\\" + k + L".poi.txt", s)) {
            static const char* KN[] = {"place", "exit", "transit", "btr", "spawn", "door", "padlock"};
            for (size_t p = 0; p < s.size();) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size();
                std::string ln = s.substr(p, e - p); p = e + 1; if (ln.empty() || ln[0] == '#') continue;
                char kd[32]; int tier = 0; double x, z; int n = 0;
                if (sscanf(ln.c_str(), "%31s %d %lf %lf %n", kd, &tier, &x, &z, &n) >= 4) {
                    int ki = -1; for (int i = 0; i < 7; i++) if (strcmp(kd, KN[i]) == 0) ki = i; if (ki < 0) continue;
                    std::string t = n > 0 ? ln.substr(n) : ""; while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
                    if (ki == P_PLACE) tier = std::clamp(tier, 1, 3);
                    if (ki == P_SPAWN && tier <= 0) tier = 1;   // spawn tier = category mask (1 PMC, 2 player Scav, 4 AI Scav, 8 sniper, 16 boss, 32 other AI); old files -> PMC
                    m.pois.push_back({ki, tier, x, z, Utf8(t)});
                } }
        }
        for (int z = 4; z <= 8; z++) if (z > m.zoom && DirExists(md + L"\\tiles\\" + k + L"\\" + std::to_wstring(z))) m.tileLevels.push_back(z);
        LoadFloors(m, md);
        ApplyOwnLoot(m);
        ApplyLootTypes(m);   // v0.7.7: pre-filled loose-loot type tags (maps\<map>.loottypes.txt)
        ApplyLootEdits(m);
        ApplyOwnPoi(m);
        ApplySeasonExtracts(m);   // v0.9.6
        ApplyOwnNotes(m);
        ApplyOwnZones(m);   // v0.9.1
        ApplyOwnRoutes(m);  // planned routes (routes\<map>.route.json)
        AssignDoorFloors(m);
        Log(L"map %ls: image %ls, %d labels, %d poi, %d notes, %d layer points, %d tile levels", k, m.img ? L"ok" : L"MISSING", (int)m.labels.size(), (int)m.pois.size(), (int)m.notes.size(), (int)m.pts.size(), (int)m.tileLevels.size());
        g_maps.push_back(m);
    }
    std::sort(g_maps.begin(), g_maps.end(), [](const MapDef& a, const MapDef& b) { return Lower(a.title) < Lower(b.title); });
    MapSyncAfterLoad();
}
static MapDef* FindMap(const std::wstring& k) { for (auto& m : g_maps) if (m.key == k) return &m; return nullptr; }

// ---------------------------------------------------------------- screenshots
struct Pin { double x, y, z, fx, fz; std::wstring when; double gh = -1; };   // gh = in-game hour from the screenshot name (-1 unknown)
static bool ParseScreenshot(const std::wstring& name, double& x, double& y, double& z, double q[4]) {
    // 2026-10-02[10-41]_-362.63, -32.91, 35.88_-0.00370, 0.98522, 0.02967, 0.16867_9.90 (0).png
    size_t a = name.find(L"]_"); if (a == std::wstring::npos) return false;
    std::wstring rest = name.substr(a + 2); size_t b = rest.find(L'_'); if (b == std::wstring::npos) return false;
    std::wstring pos = rest.substr(0, b), r2 = rest.substr(b + 1); size_t c = r2.find(L'_'); std::wstring rot = r2.substr(0, c);
    if (swscanf(pos.c_str(), L"%lf, %lf, %lf", &x, &y, &z) != 3) return false;
    if (swscanf(rot.c_str(), L"%lf, %lf, %lf, %lf", &q[0], &q[1], &q[2], &q[3]) != 4) { q[0] = q[1] = q[2] = 0; q[3] = 1; }
    return true;
}
static double ShotHour(const std::wstring& name) {   // last field before " (n).png" = in-game time as decimal hours (e.g. 17.37)
    size_t e = name.rfind(L" ("); if (e == std::wstring::npos) e = name.rfind(L'.'); size_t s = name.rfind(L'_', e); if (s == std::wstring::npos || e == std::wstring::npos) return -1;
    double h = -1; if (swscanf(name.substr(s + 1, e - s - 1).c_str(), L"%lf", &h) != 1 || h < 0 || h >= 24.5) return -1; return h;
}
static void Forward(const double q[4], double& fx, double& fz) {   // Unity quaternion (x,y,z,w) applied to (0,0,1)
    fx = 0; fz = 0; if (!q) return;
    for (int i = 0; i < 4; i++) if (!std::isfinite(q[i])) return;
    double ql = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); if (!std::isfinite(ql) || ql < 1e-6) return;
    fx = 2 * (q[0] * q[2] + q[3] * q[1]); fz = 1 - 2 * (q[0] * q[0] + q[1] * q[1]);
    double l = sqrt(fx * fx + fz * fz); if (std::isfinite(l) && l > 1e-6) { fx /= l; fz /= l; } else { fx = 0; fz = 0; }
}


// ---------------------------------------------------------------- v0.9.7: tarkov.dev extracts, December 31, 2026
// Reversible, in-memory changes. Bits: 1 = PvE (0), 2 = PvP (1), 4 = PvP Seasonal (2).
struct ExtDel097 { const wchar_t* map; double x, z; const wchar_t* text; int mask; };
static const ExtDel097 EXT_DEL097[] = {
    {L"customs", 181.08, 213.25, L"Dorms V-Ex (PMC)", 4},
    {L"customs", 310.39, -174.12, L"Old Gas Station (PMC)", 4},
    {L"customs", -10.25, -138.45, L"RUAF Roadblock (PMC)", 7},
    {L"customs", 181.08, 213.25, L"UN Dorms V-Ex (PMC)", 3},
    {L"factory", 44.89, -53.48, L"Gate 2 (PMC)", 7},
    {L"ground-zero", -19.51, 114.94, L"Police Cordon V-Ex (PMC)", 4},
    {L"ground-zero", -19.51, 114.94, L"UN Police Cordon V-Ex (PMC)", 3},
    {L"ground-zero", -527.87, 288.23, L"UN Roadblock South (PMC)", 7},
    {L"interchange", 457.20, 386.10, L"Exit to Railway (PMC)", 3},
    {L"interchange", -219.92, -37.02, L"Hole in the Fence (PMC)", 7},
    {L"interchange", -302.89, -367.73, L"Power Station V-Ex (PMC)", 4},
    {L"interchange", -302.89, -367.73, L"UN Power Station V-Ex (PMC)", 3},
    {L"lighthouse", -364.40, -121.40, L"Path to Shoreline (PMC)", 4},
    {L"shoreline", -196.08, -360.04, L"Cliff Descent (PMC)", 7},
    {L"shoreline", -543.13, -378.59, L"Road to North V-Ex (PMC)", 4},
    {L"shoreline", -543.13, -378.59, L"UN Road to North V-Ex (PMC)", 3},
    {L"streets-of-tarkov", -150.51, 500.13, L"Courtyard (PMC)", 4},
    {L"streets-of-tarkov", -2.19, 461.23, L"Primorsky Ave Taxi V-Ex (PMC)", 4},
    {L"streets-of-tarkov", -267.04, 219.48, L"Sewer River (PMC)", 4},
    {L"streets-of-tarkov", -2.19, 461.23, L"UN Primorsky V-Ex (PMC)", 3},
    {L"woods", -485.33, -504.06, L"Bridge V-Ex (PMC)", 4},
    {L"woods", -557.32, -67.05, L"Northern UN Roadblock (PMC)", 4},
    {L"woods", -485.33, -504.06, L"UN Bridge V-Ex (PMC)", 3},
    {L"woods", -557.32, -67.05, L"UN Roadblock North (PMC)", 4},
    {L"woods", -60.67, -764.79, L"Village Ford (PMC)", 3},
};
static const ExtDel097 EXT_KEEP097[] = {
    {L"customs", 181.08, 213.25, L"Dorms V-Ex (PMC)", 3},
    {L"customs", 310.71, -174.95, L"Old Gas Station (Scav)", 4},
    {L"customs", 181.77, 214.01, L"Old Road Gate (Scav)", 7},
    {L"customs", -9.44, -138.74, L"RUAF Roadblock (Scav)", 7},
    {L"customs", 181.08, 213.25, L"UN Dorms V-Ex (PMC)", 4},
    {L"ground-zero", -19.51, 114.94, L"Police Cordon V-Ex (PMC)", 3},
    {L"ground-zero", -19.51, 114.94, L"UN Police Cordon V-Ex (PMC)", 4},
    {L"interchange", -302.89, -367.73, L"Power Station V-Ex (PMC)", 3},
    {L"interchange", -302.89, -367.73, L"UN Power Station V-Ex (PMC)", 4},
    {L"lighthouse", -364.40, -121.40, L"Passage to Shoreline", 4},
    {L"lighthouse", -364.40, -121.40, L"Path to Shoreline (Scav)", 4},
    {L"shoreline", -543.13, -378.59, L"Road to North V-Ex (PMC)", 3},
    {L"shoreline", -200.80, -358.34, L"Rock Passage (PMC)", 7},
    {L"shoreline", -543.13, -378.59, L"UN Road to North V-Ex (PMC)", 4},
    {L"streets-of-tarkov", -2.19, 461.23, L"Primorsky Ave Taxi V-Ex (PMC)", 3},
    {L"streets-of-tarkov", -267.04, 219.48, L"Sewer River", 4},
    {L"streets-of-tarkov", -2.19, 461.23, L"UN Primorsky V-Ex (PMC)", 4},
    {L"woods", -557.32, -67.05, L"Abandoned UN Post", 4},
    {L"woods", -485.33, -504.06, L"Bridge V-Ex (PMC)", 3},
    {L"woods", -485.33, -504.06, L"UN Bridge V-Ex (PMC)", 4},
};
struct ExtReq097 { const wchar_t* map; double x, z; const wchar_t* name; const wchar_t* req; int mask; };
static const ExtReq097 EXT_REQ097[] = {
    {L"customs", -336.33, -86.39, L"UN Checkpoint", L"No item needed", 7},
    {L"customs", -336.18, -86.27, L"Crossroads", L"No item needed", 7},
    {L"customs", -316.05, -233.13, L"Trailer Park", L"No item needed", 7},
    {L"customs", -315.79, -231.76, L"Trailer Park", L"No item needed", 7},
    {L"customs", -153.36, -217.71, L"Railroad to Tarkov", L"No item needed", 7},
    {L"customs", -149.11, 46.68, L"Railroad to Port", L"No item needed", 7},
    {L"customs", -9.44, -138.74, L"RUAF Roadblock", L"No item needed", 7},
    {L"customs", 15.08, 126.29, L"Sniper Roadblock", L"No item needed", 7},
    {L"customs", 62.26, -174.48, L"Gate Near Medblock", L"No item needed", 7},
    {L"customs", 181.08, 213.25, L"Dorms V-Ex", L"Cash (V-Ex)", 3},
    {L"customs", 181.08, 213.25, L"UN Dorms V-Ex", L"Cash (V-Ex)", 4},
    {L"customs", 181.77, 214.01, L"Old Road Gate", L"No item needed", 7},
    {L"customs", 205.59, 3.31, L"Factory Shacks", L"No item needed", 7},
    {L"customs", 310.39, -174.12, L"Old Gas Station", L"No item needed", 3},
    {L"customs", 310.71, -174.95, L"Old Gas Station", L"No item needed", 7},
    {L"customs", 341.57, -25.85, L"Warehouse 4", L"No item needed", 7},
    {L"customs", 489.06, 221.39, L"Railroad to Military Base", L"No item needed", 7},
    {L"customs", 489.06, 221.39, L"Railroad to Reserve", L"No item needed", 7},
    {L"customs", 539.39, 200.34, L"Passage Between Rocks", L"No item needed", 7},
    {L"customs", 621.50, -126.48, L"ZB-1011", L"No item needed", 7},
    {L"customs", 625.57, -127.71, L"ZB-1011", L"No item needed", 7},
    {L"customs", 644.88, 126.87, L"Military Base CP", L"No item needed", 7},
    {L"customs", 644.88, 126.87, L"Reserve Checkpoint", L"No item needed", 7},
    {L"customs", 664.71, -55.33, L"Administration Gate", L"No item needed", 7},
    {L"ground-zero", -19.51, 114.94, L"Police Cordon V-Ex", L"Cash (V-Ex)", 3},
    {L"ground-zero", -19.51, 114.94, L"UN Police Cordon V-Ex", L"Cash (V-Ex)", 4},
    {L"interchange", -302.89, -367.73, L"Power Station V-Ex", L"Cash (V-Ex)", 3},
    {L"interchange", -302.89, -367.73, L"UN Power Station V-Ex", L"Cash (V-Ex)", 4},
    {L"interchange", -47.73, 44.06, L"Saferoom Exfil", L"Switch required", 7},
    {L"lighthouse", -328.95, -784.36, L"Road to Reserve V-Ex", L"Cash (V-Ex)", 3},
    {L"lighthouse", -328.95, -784.36, L"UN Road to Reserve V-Ex", L"Cash (V-Ex)", 4},
    {L"reserve", -121.48, 172.25, L"D-2", L"Switch required", 7},
    {L"reserve", 61.92, -190.54, L"Bunker Hermetic Door", L"Switch required", 7},
    {L"shoreline", -543.13, -378.59, L"Road to North V-Ex", L"Cash (V-Ex)", 3},
    {L"shoreline", -543.13, -378.59, L"UN Road to North V-Ex", L"Cash (V-Ex)", 4},
    {L"streets-of-tarkov", -2.19, 461.23, L"Primorsky Ave Taxi V-Ex", L"Cash (V-Ex)", 3},
    {L"streets-of-tarkov", -2.19, 461.23, L"UN Primorsky V-Ex", L"Cash (V-Ex)", 4},
    {L"the-lab", -145.06, -396.83, L"Ventilation Shaft", L"No item needed", 7},
    {L"woods", -485.33, -504.06, L"Bridge V-Ex", L"Cash (V-Ex)", 3},
    {L"woods", -485.33, -504.06, L"UN Bridge V-Ex", L"Cash (V-Ex)", 4},
};
static int g_extDetected097 = -1;     // last Session mode in the EFT application log
static int g_extChoice097 = -2;       // -2 = not loaded, -1 = automatic, 0..2 = manual choice
static bool g_extRedraw097 = false;
static bool ExtSame097(const Poi& a, const Poi& b) {
    return a.kind == b.kind && a.tier == b.tier && a.x == b.x && a.z == b.z && a.text == b.text && a.y == b.y && a.fl == b.fl;
}
static const wchar_t* ExtModeName097(int c) { return c == 0 ? L"PvE" : c == 2 ? L"PvP Seasonal" : L"PvP"; }
static int ExtMode097() {
    if (g_extChoice097 == -2) {
        std::wstring s = g_ini.empty() ? L"auto" : Lower(IniGet(g_ini, L"poi", L"extract_mode", L"auto"));
        g_extChoice097 = s == L"pve" ? 0 : s == L"pvp" ? 1 : s == L"seasonal" ? 2 : -1;
    }
    if (g_extChoice097 >= 0 && g_extChoice097 <= 2) return g_extChoice097;
    if (g_extDetected097 >= 0) return g_extDetected097;
    int t = g_ini.empty() ? 1 : (int)IniD(L"quests", L"tab", 1);
    return t >= 0 && t <= 2 ? t : 1;
}
static int ParseExtMode097(const std::string& s) {
    int mode = -1;
    size_t start = 0;
    while (start < s.size()) {
        size_t end = s.find('\n', start);
        if (end == std::string::npos) end = s.size();
        if (end - start >= 24 && isdigit((unsigned char)s[start]) && s[start + 4] == '-' && s[start + 10] == ' ') {
            size_t app = s.find("|application|", start);
            size_t a = s.find("Session mode: ", start);
            if (app != std::string::npos && app < end && a != std::string::npos && a < end) {
                a += 14;
                size_t b = a;
                while (b < end && s[b] != ' ' && s[b] != '|' && s[b] != '\r') b++;
                std::string v = s.substr(a, b - a);
                for (auto& ch : v) ch = (char)tolower((unsigned char)ch);
                int n = v == "pve" ? 0 : (v == "regular" || v == "pvp") ? 1 : (v == "pvpseason" || v == "seasonal" || v == "szn") ? 2 : -1;
                if (n >= 0) mode = n;
            }
        }
        start = end + 1;
    }
    return mode;
}
static bool ExtRemoved097(const std::wstring& map, int kind, double x, double z, const std::wstring& text, int mode) {
    if (kind != P_EXIT || mode < 0 || mode > 2) return false;
    for (auto& d : EXT_DEL097)
        if ((d.mask & (1 << mode)) && map == d.map && text == d.text && std::hypot(x - d.x, z - d.z) <= 15.0) return true;
    if (map == L"lighthouse" && std::hypot(x + 328.95, z + 784.36) <= 15.0) {
        const wchar_t* other = mode == 2 ? L"Road to Reserve V-Ex (PMC)" : L"UN Road to Reserve V-Ex (PMC)";
        if (text == other) return true;
    }
    return false;
}
static bool ExtHas097(const std::vector<Poi>& v, int kind, double x, double z, const std::wstring& text) {
    for (auto& p : v) if (p.kind == kind && p.text == text && std::hypot(p.x - x, p.z - z) <= 15.0) return true;
    return false;
}
// Undo only this update's changes; keep any edits the player made while the mode was active.
static std::vector<Poi> ExtBaseline097(const MapDef& m) {
    std::vector<Poi> v = m.pois;
    if (m.extMode097 < 0) return v;
    for (auto& a : m.extAdded097) {
        for (size_t i = v.size(); i-- > 0;) if (ExtSame097(v[i], a)) { v.erase(v.begin() + i); break; }
    }
    for (size_t i = m.extHidden097.size(); i-- > 0;) {
        auto& h = m.extHidden097[i];
        v.insert(v.begin() + std::min(h.first, v.size()), h.second);
    }
    return v;
}
static void ApplyExtModeMap097(MapDef& m, int mode) {
    if (m.extMode097 >= 0) m.pois = ExtBaseline097(m);
    m.extHidden097.clear(); m.extAdded097.clear();
    m.extMode097 = mode;
    if (mode < 0 || mode > 2) { m.extMode097 = -1; return; }
    for (size_t i = 0; i < m.pois.size();) {
        const Poi& p = m.pois[i];
        if (ExtRemoved097(m.key, p.kind, p.x, p.z, p.text, mode)) {
            m.extHidden097.push_back({i, p});
            m.pois.erase(m.pois.begin() + i);
        } else i++;
    }
    auto add = [&](double x, double z, const wchar_t* text) {
        if (ExtHas097(m.pois, P_EXIT, x, z, text)) return;
        Poi p{}; p.kind = P_EXIT; p.tier = 0; p.x = x; p.z = z; p.text = text;
        m.pois.push_back(p); m.extAdded097.push_back(p);
    };
    if (m.key == L"lighthouse") add(-328.95, -784.36, mode == 2 ? L"UN Road to Reserve V-Ex (PMC)" : L"Road to Reserve V-Ex (PMC)");
    if (m.key == L"streets-of-tarkov" && mode == 2) {
        // Older builds merged the shared Sewer River marker into the PMC marker at the same spot.
        if (!ExtHas097(m.pois, P_EXIT, -267.04, 219.48, L"Sewer River (Shared)")) add(-267.04, 219.48, L"Sewer River");
    }
}
static bool SyncExtModes097(bool force = false) {
    if (g_maps.empty()) return false;
    int mode = ExtMode097(); bool changed = false;
    for (auto& m : g_maps) if (force || m.extMode097 != mode) {
        if (m.extMode097 != mode) changed = true;
        ApplyExtModeMap097(m, mode);
    }
    if (changed) {
        g_extRedraw097 = true;
        Log(L"extracts: using %ls data (tarkov.dev 2026-12-31, %ls)", ExtModeName097(mode), g_extChoice097 >= 0 ? L"manual" : g_extDetected097 >= 0 ? L"EFT log" : L"saved quest mode");
    }
    return changed;
}
