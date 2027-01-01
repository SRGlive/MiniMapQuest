// ================================================================ Mini Map Quest: quest manager
static void MenuOwnerDraw(HMENU m); static bool OdMeasure(MEASUREITEMSTRUCT* ms); static bool OdDraw(DRAWITEMSTRUCT* ds);;
// Three fixed categories, in this order: PvE | PvP | PvP Seasonal. One JSON file per category in <app>\data\quests\.
// Automatic backup of the category file before every destructive action (delete, clear tab).
// Update quests (part_qrefresh.cpp) fills taskId / objective taskObjectiveId from tarkov.dev, source="tarkov.dev",
// and never clears status, notes, completed or a ticked objective. Log auto-detection is not built
// (source="log": type 10 started -> active, 11 failed, 12 finished -> done, by taskId).
#include <commctrl.h>
#include <functional>
static int QuestMapSelfTest(const std::wstring& outdir, const std::function<void(bool, const std::wstring&)>& check);   // part_qview.cpp

// ---------------------------------------------------------------- tiny JSON (UTF-8)
struct JV {
    enum T { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
    bool b = false; double n = 0; std::string s; std::vector<JV> a; std::vector<std::pair<std::string, JV>> o;
    const JV* get(const char* k) const { if (t != OBJ) return nullptr; for (auto& p : o) if (p.first == k) return &p.second; return nullptr; }
    void set(const std::string& k, const JV& v) { t = OBJ; for (auto& p : o) if (p.first == k) { p.second = v; return; } o.emplace_back(k, v); }
    static JV Str(const std::string& v) { JV j; j.t = STR; j.s = v; return j; }
    static JV Num(double v) { JV j; j.t = NUM; j.n = v; return j; }
    static JV Bool(bool v) { JV j; j.t = BOOL; j.b = v; return j; }
    static JV Arr() { JV j; j.t = ARR; return j; }
    static JV Obj() { JV j; j.t = OBJ; return j; }
};
struct JParser {
    const char* p; const char* e; std::string err;
    void ws() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
    bool fail(const char* m) { if (err.empty()) err = m; return false; }
    static void put(std::string& o, unsigned c) {
        if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); }
        else { o += (char)(0xF0 | (c >> 18)); o += (char)(0x80 | ((c >> 12) & 63)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); } }
    bool hex4(unsigned& v) { if (e - p < 4) return false; v = 0; for (int i = 0; i < 4; i++) { char c = *p++; v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else return false; } return true; }
    bool str(std::string& o) {
        if (p >= e || *p != '"') return fail("expected string"); p++;
        while (p < e && *p != '"') {
            if ((unsigned char)*p < 0x20) return fail("control character in string");
            if (*p != '\\') { o += *p++; continue; }
            if (++p >= e) return fail("bad escape"); char c = *p++;
            switch (c) { case '"': o += '"'; break; case '\\': o += '\\'; break; case '/': o += '/'; break; case 'b': o += '\b'; break; case 'f': o += '\f'; break;
                case 'n': o += '\n'; break; case 'r': o += '\r'; break; case 't': o += '\t'; break;
                case 'u': { unsigned v; if (!hex4(v)) return fail("bad \\u escape");
                    if (v >= 0xD800 && v < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; unsigned lo; if (!hex4(lo)) return fail("bad \\u escape"); if (lo >= 0xDC00 && lo < 0xE000) v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00); else { put(o, 0xFFFD); v = lo; } }
                    put(o, v); break; }
                default: return fail("bad escape"); } }
        if (p >= e) return fail("unterminated string"); p++; return true; }
    bool val(JV& v, int depth) {
        if (depth > 64) return fail("nested too deep"); ws(); if (p >= e) return fail("unexpected end");
        char c = *p;
        if (c == '{') { p++; v = JV::Obj(); ws(); if (p < e && *p == '}') { p++; return true; }
            for (;;) { ws(); std::string k; if (!str(k)) return false; ws(); if (p >= e || *p != ':') return fail("expected ':'"); p++;
                JV x; if (!val(x, depth + 1)) return false; v.o.emplace_back(k, x); ws(); if (p < e && *p == ',') { p++; continue; } if (p < e && *p == '}') { p++; return true; } return fail("expected ',' or '}'"); } }
        if (c == '[') { p++; v = JV::Arr(); ws(); if (p < e && *p == ']') { p++; return true; }
            for (;;) { JV x; if (!val(x, depth + 1)) return false; v.a.push_back(x); ws(); if (p < e && *p == ',') { p++; continue; } if (p < e && *p == ']') { p++; return true; } return fail("expected ',' or ']'"); } }
        if (c == '"') { v = JV(); v.t = JV::STR; return str(v.s); }
        if (e - p >= 4 && !strncmp(p, "true", 4)) { p += 4; v = JV::Bool(true); return true; }
        if (e - p >= 5 && !strncmp(p, "false", 5)) { p += 5; v = JV::Bool(false); return true; }
        if (e - p >= 4 && !strncmp(p, "null", 4)) { p += 4; v = JV(); return true; }
        if (c == '-' || (c >= '0' && c <= '9')) { const char* s = p; while (p < e && strchr("+-0123456789.eE", *p)) p++; std::string num(s, p); char* end = nullptr;
            double d = strtod(num.c_str(), &end); if (!end || *end) return fail("bad number"); v = JV::Num(d); return true; }
        return fail("unexpected character"); }
    bool parse(const std::string& in, JV& out) { p = in.data(); e = p + in.size();
        if (e - p >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;   // tolerate a BOM
        if (!val(out, 0)) return false; ws(); if (p != e) return fail("trailing data"); return true; }
};
static void JWrite(const JV& v, std::string& o, int ind) {
    auto nl = [&](int n) { o += '\n'; o.append(n * 2, ' '); };
    switch (v.t) {
    case JV::NUL: o += "null"; break; case JV::BOOL: o += v.b ? "true" : "false"; break;
    case JV::NUM: { char b[64]; if (v.n == (double)(long long)v.n && fabs(v.n) < 1e15) snprintf(b, 64, "%lld", (long long)v.n); else snprintf(b, 64, "%.17g", v.n); o += b; break; }
    case JV::STR: o += '"'; for (unsigned char c : v.s) { if (c == '"') o += "\\\""; else if (c == '\\') o += "\\\\"; else if (c == '\n') o += "\\n"; else if (c == '\r') o += "\\r"; else if (c == '\t') o += "\\t";
            else if (c < 0x20) { char b[8]; snprintf(b, 8, "\\u%04x", c); o += b; } else o += (char)c; } o += '"'; break;
    case JV::ARR: if (v.a.empty()) { o += "[]"; break; } o += '['; for (size_t i = 0; i < v.a.size(); i++) { if (i) o += ','; nl(ind + 1); JWrite(v.a[i], o, ind + 1); } nl(ind); o += ']'; break;
    case JV::OBJ: if (v.o.empty()) { o += "{}"; break; } o += '{'; for (size_t i = 0; i < v.o.size(); i++) { if (i) o += ','; nl(ind + 1); JWrite(JV::Str(v.o[i].first), o, ind + 1); o += ": "; JWrite(v.o[i].second, o, ind + 1); } nl(ind); o += '}'; break; }
}
static std::string QU8(const std::wstring& w) {
    if (w.empty()) return std::string(); int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr); return s; }
static std::wstring QW(const std::string& s) { return Utf8(s); }
static std::wstring JS(const JV& o, const char* k) { const JV* v = o.get(k); return v && v->t == JV::STR ? QW(v->s) : std::wstring(); }

// ---------------------------------------------------------------- data model
struct QObj { std::wstring id, taskObjId, text; bool done = false; JV extra; };
struct Quest {
    std::wstring id;          // local id ("local-...") - stable key inside this app
    std::wstring taskId;      // tarkov.dev task id (empty for manual entries; filled by the future import)
    std::wstring source = L"manual";   // manual | tarkov.dev | log
    std::wstring name, trader, map, status = L"active", notes, created, updated, completed;
    std::vector<QObj> objs; JV extra;   // extra = unknown keys, written back unchanged
};
struct QCat { const wchar_t* key; const wchar_t* label; const wchar_t* file; const char* gameMode; int season; std::vector<Quest> q; JV extra; bool loaded = false; std::wstring err; };
static QCat g_qc[3] = {
    {L"pve", L"PvE", L"quests_pve.json", "pve", 0, {}, {}, false, L""},
    {L"pvp", L"PvP", L"quests_pvp.json", "regular", 0, {}, {}, false, L""},
    {L"pvp-season", L"PvP Seasonal", L"quests_pvp_season.json", "pvp-season", 1, {}, {}, false, L""},
};
static const wchar_t* QSTATUS[5] = {L"active", L"available", L"locked", L"done", L"failed"};
static const wchar_t* QSTATUSL[5] = {L"Active", L"Available", L"Locked", L"Done", L"Failed"};
static const wchar_t* QTRADERS[] = {L"Prapor", L"Therapist", L"Fence", L"Skier", L"Peacekeeper", L"Mechanic", L"Ragman", L"Jaeger", L"Ref", L"Lightkeeper", L"BTR Driver"};
static const wchar_t* QMAPS[] = {L"Any", L"Customs", L"Factory", L"Ground Zero", L"Interchange", L"Lighthouse", L"Reserve", L"Shoreline", L"Streets of Tarkov", L"Terminal", L"The Lab", L"The Labyrinth", L"Woods"};
static int QStatusIdx(const std::wstring& s) { for (int i = 0; i < 5; i++) if (s == QSTATUS[i]) return i; return 0; }
static bool g_qTest = false; static std::vector<std::wstring> g_qBackupsMade; static std::wstring g_qLastSave;

static std::wstring QNow() {   // ISO 8601 local time with offset, e.g. 2026-10-04T09:41:12-04:00
    SYSTEMTIME st; GetLocalTime(&st); TIME_ZONE_INFORMATION tz; DWORD r = GetTimeZoneInformation(&tz);
    long bias = tz.Bias + (r == TIME_ZONE_ID_DAYLIGHT ? tz.DaylightBias : r == TIME_ZONE_ID_STANDARD ? tz.StandardBias : 0); long off = -bias;
    wchar_t b[64]; swprintf(b, 64, L"%04d-%02d-%02dT%02d:%02d:%02d%lc%02ld:%02ld", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, off < 0 ? L'-' : L'+', labs(off) / 60, labs(off) % 60); return b; }
static std::wstring QStamp() { SYSTEMTIME st; GetLocalTime(&st); wchar_t b[32]; swprintf(b, 32, L"%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond); return b; }
static std::wstring QNewId(const wchar_t* pre) {
    static unsigned ctr = 0; LARGE_INTEGER pc; QueryPerformanceCounter(&pc); unsigned long long x = pc.QuadPart ^ (GetTickCount64() << 20) ^ ((unsigned long long)GetCurrentProcessId() << 40) ^ (++ctr * 0x9E3779B97F4A7C15ULL);
    x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; wchar_t b[64]; swprintf(b, 64, L"%ls%016llx", pre, x); return b; }
static std::wstring g_qDataOverride, g_qBackupOverride;   // self test: works on a copy of the data folder, never on the real quest files
static std::wstring QDataDir() { if (!g_qDataOverride.empty()) return g_qDataOverride; std::wstring d = Expand(IniGet(g_ini, L"quests", L"data_dir", L"")); return d.empty() ? g_dir + L"\\data\\quests" : d; }
static std::wstring QBackupDir() {
    if (!g_qBackupOverride.empty()) return g_qBackupOverride;
    std::wstring d = Expand(IniGet(g_ini, L"quests", L"backup_dir", L"")); if (!d.empty()) return d;
        return QDataDir() + L"\\backups"; }
static bool QMkDirs(const std::wstring& d) { int r = SHCreateDirectoryExW(nullptr, d.c_str(), nullptr); return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS || r == ERROR_FILE_EXISTS || DirExists(d); }
static std::wstring QFile(int c) { return QDataDir() + L"\\" + g_qc[c].file; }
static std::wstring QPathShow(std::wstring f) {   // status bar: relative path only, never a drive letter or a user folder
    for (auto& ch : f) if (ch == L'/') ch = L'\\';
    std::wstring root = g_dir; for (auto& ch : root) if (ch == L'/') ch = L'\\';
    while (!root.empty() && root.back() == L'\\') root.pop_back();
    if (!root.empty() && f.size() > root.size() && _wcsnicmp(f.c_str(), root.c_str(), root.size()) == 0 && f[root.size()] == L'\\') f = f.substr(root.size() + 1);
    std::wstring low = Lower(f); size_t d = low.find(L"data\\quests\\");
    if (d != std::wstring::npos) f = f.substr(d);
    else if ((f.size() >= 2 && f[1] == L':') || low.find(L"\\users\\") != std::wstring::npos) { size_t s = f.find_last_of(L'\\'); if (s != std::wstring::npos) f = f.substr(s + 1); }
    return f; }
static std::wstring QFileShow(int c) { return QPathShow(QFile(c)); }
static std::wstring QStatusSafe(std::wstring s) {
    auto hide = [&](std::wstring full) {
        if (full.empty()) return; for (auto& ch : full) if (ch == L'/') ch = L'\\';
        std::wstring show = QPathShow(full); size_t p = 0;
        while ((p = s.find(full)) != std::wstring::npos) s.replace(p, full.size(), show);
    };
    hide(QDataDir()); hide(QBackupDir()); hide(g_dir);
    for (int c = 0; c < 3; c++) hide(QFile(c));
    std::wstring low = Lower(s);
    if (low.find(L"\\users\\") != std::wstring::npos || s.find(L":\\") != std::wstring::npos) {
        size_t p = low.find(L"data\\quests\\");
        if (p != std::wstring::npos) {
            size_t a = p; while (a > 0 && s[a - 1] != L' ') a--;
            size_t b = p; while (b < s.size() && s[b] != L' ') b++;
            s.replace(a, b - a, s.substr(p, b - p));
        }
    }
    return s; }

static JV QToJson(int c) {
    QCat& k = g_qc[c]; JV root = JV::Obj();
    root.set("schema", JV::Num(1)); root.set("app", JV::Str("Mini Map Quest")); root.set("category", JV::Str(QU8(k.key))); root.set("label", JV::Str(QU8(k.label)));
    root.set("gameMode", JV::Str(k.gameMode)); root.set("season", JV::Num(k.season)); root.set("updated", JV::Str(QU8(QNow())));
    JV arr = JV::Arr();
    for (auto& q : k.q) { JV o = JV::Obj();
        o.set("id", JV::Str(QU8(q.id))); o.set("taskId", JV::Str(QU8(q.taskId))); o.set("source", JV::Str(QU8(q.source)));
        o.set("name", JV::Str(QU8(q.name))); o.set("trader", JV::Str(QU8(q.trader))); o.set("map", JV::Str(QU8(q.map))); o.set("status", JV::Str(QU8(q.status)));
        JV oa = JV::Arr(); for (auto& ob : q.objs) { JV x = JV::Obj(); x.set("id", JV::Str(QU8(ob.id))); x.set("taskObjectiveId", JV::Str(QU8(ob.taskObjId))); x.set("text", JV::Str(QU8(ob.text))); x.set("done", JV::Bool(ob.done));
            for (auto& p : ob.extra.o) if (!x.get(p.first.c_str())) x.set(p.first, p.second); oa.a.push_back(x); }
        o.set("objectives", oa); o.set("notes", JV::Str(QU8(q.notes))); o.set("created", JV::Str(QU8(q.created))); o.set("updated", JV::Str(QU8(q.updated))); o.set("completed", JV::Str(QU8(q.completed)));
        for (auto& p : q.extra.o) if (!o.get(p.first.c_str())) o.set(p.first, p.second);
        arr.a.push_back(o); }
    root.set("quests", arr);
    for (auto& p : k.extra.o) if (!root.get(p.first.c_str())) root.set(p.first, p.second);
    return root; }
static void QFromJson(int c, const JV& root) {
    QCat& k = g_qc[c]; k.q.clear(); k.extra = JV::Obj();
    static const char* known[] = {"schema", "app", "category", "label", "gameMode", "season", "updated", "quests"};
    for (auto& p : root.o) { bool kn = false; for (auto* s : known) if (p.first == s) kn = true; if (!kn) k.extra.o.push_back(p); }
    if (const JV* s = root.get("season")) if (s->t == JV::NUM) k.season = (int)s->n;
    const JV* arr = root.get("quests"); if (!arr || arr->t != JV::ARR) return;
    static const char* qk[] = {"id", "taskId", "source", "name", "trader", "map", "status", "objectives", "notes", "created", "updated", "completed"};
    for (auto& o : arr->a) { if (o.t != JV::OBJ) continue; Quest q;
        q.id = JS(o, "id"); q.taskId = JS(o, "taskId"); q.source = JS(o, "source"); q.name = JS(o, "name"); q.trader = JS(o, "trader"); q.map = JS(o, "map");
        q.status = JS(o, "status"); q.notes = JS(o, "notes"); q.created = JS(o, "created"); q.updated = JS(o, "updated"); q.completed = JS(o, "completed");
        if (q.id.empty()) q.id = QNewId(L"local-"); if (q.source.empty()) q.source = L"manual"; q.status = QSTATUS[QStatusIdx(q.status)];
        if (const JV* oa = o.get("objectives")) if (oa->t == JV::ARR) for (auto& x : oa->a) { if (x.t != JV::OBJ) continue; QObj ob; ob.id = JS(x, "id"); ob.taskObjId = JS(x, "taskObjectiveId"); ob.text = JS(x, "text");
                const JV* d = x.get("done"); ob.done = d && d->t == JV::BOOL && d->b; if (ob.id.empty()) ob.id = QNewId(L"local-o-"); ob.extra = JV::Obj();
                for (auto& p : x.o) if (p.first != "id" && p.first != "taskObjectiveId" && p.first != "text" && p.first != "done") ob.extra.o.push_back(p); q.objs.push_back(ob); }
        q.extra = JV::Obj(); for (auto& p : o.o) { bool kn = false; for (auto* s : qk) if (p.first == s) kn = true; if (!kn) q.extra.o.push_back(p); }
        k.q.push_back(q); } }
static void TempS2Apply(int c); static void TempS2RememberRemoved(int c, const std::vector<std::wstring>& ids);   // TEMPORARY Season 2 quests (0.9.2), end of this file
static std::wstring QDisplayName(int c, const Quest& q);   // v0.9.6 (part_mapsync.cpp)
static void QuestSyncApply(int c);   // 2026-12-28 tarkov.dev quest additions (part_mapsync.cpp)
static bool QLoad(int c) {
    QCat& k = g_qc[c]; k.q.clear(); k.extra = JV::Obj(); k.err.clear(); k.loaded = true; std::wstring f = QFile(c); std::string raw;
    if (GetFileAttributesW(f.c_str()) == INVALID_FILE_ATTRIBUTES) { TempS2Apply(c); QuestSyncApply(c); Log(L"quests: %ls - no file yet (%ls)", k.label, f.c_str()); return true; }
    if (!ReadAll(f, raw)) { k.err = L"could not read " + f; Log(L"quests: %ls", k.err.c_str()); return false; }
    JV root; JParser jp; if (raw.find_first_not_of(" \t\r\n") == std::string::npos) { TempS2Apply(c); QuestSyncApply(c); return true; }
    if (!jp.parse(raw, root) || root.t != JV::OBJ) {   // keep the damaged file: copy it to the backup folder and start this tab empty
        std::wstring bd = QBackupDir(); QMkDirs(bd); std::wstring dst = bd + L"\\" + std::wstring(k.file).substr(0, wcslen(k.file) - 5) + L"_" + QStamp() + L"_unreadable.json";
        CopyFileW(f.c_str(), dst.c_str(), FALSE); MoveFileExW(f.c_str(), (f + L".unreadable_" + QStamp()).c_str(), MOVEFILE_REPLACE_EXISTING);
        k.err = L"quest file was unreadable (" + QW(jp.err.empty() ? "not a JSON object" : jp.err) + L"); a copy was saved to " + dst; Log(L"quests: %ls: %ls", k.label, k.err.c_str()); TempS2Apply(c); QuestSyncApply(c); return false; }
    QFromJson(c, root); TempS2Apply(c); QuestSyncApply(c); Log(L"quests: loaded %ls (%d quests) from %ls", k.label, (int)k.q.size(), f.c_str()); return true; }
static void QEnsureLoaded() { for (int c = 0; c < 3; c++) if (!g_qc[c].loaded) QLoad(c); }
static bool QSave(int c) {
    std::wstring d = QDataDir(); if (!QMkDirs(d)) { Log(L"quests: cannot create %ls", d.c_str()); return false; }
    std::string out; JWrite(QToJson(c), out, 0); out += '\n'; std::wstring f = QFile(c), tmp = f + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Log(L"quests: cannot write %ls (err %lu)", tmp.c_str(), GetLastError()); return false; }
    DWORD wr = 0; BOOL ok = WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr) && wr == out.size(); FlushFileBuffers(h); CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { Log(L"quests: save failed for %ls (err %lu)", f.c_str(), GetLastError()); DeleteFileW(tmp.c_str()); return false; }
    SYSTEMTIME st; GetLocalTime(&st); wchar_t b[96]; swprintf(b, 96, L"last saved: %ls %02d:%02d:%02d", g_qc[c].file, st.wHour, st.wMinute, st.wSecond); g_qLastSave = b; return true; }
// Backup of one category file before a destructive action. Returns the backup path ("" on failure).
static std::wstring QBackup(int c, const wchar_t* reason) {
    std::wstring bd = QBackupDir(); if (!QMkDirs(bd)) { Log(L"quests: cannot create backup folder %ls", bd.c_str()); return L""; }
    std::wstring stem = std::wstring(g_qc[c].file).substr(0, wcslen(g_qc[c].file) - 5), base = bd + L"\\" + stem + L"_" + QStamp() + L"_" + reason, dst = base + L".json";
    for (int i = 2; GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES; i++) dst = base + L"_" + std::to_wstring(i) + L".json";
    std::wstring f = QFile(c); bool ok;
    if (GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES) ok = CopyFileW(f.c_str(), dst.c_str(), TRUE) != 0;
    else { std::string out; JWrite(QToJson(c), out, 0); HANDLE h = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr); DWORD wr = 0;
        ok = h != INVALID_HANDLE_VALUE && WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr); if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    Log(L"quests: backup before %ls (%ls): %ls%ls", reason, g_qc[c].label, dst.c_str(), ok ? L"" : L" FAILED"); if (ok) g_qBackupsMade.push_back(dst); return ok ? dst : L""; }

// ---------------------------------------------------------------- quest manager window
static std::wstring QLineOf(const std::wstring& questName, const std::wstring& trader); static std::wstring QLinesSummary(int tab);   // part_stubs.cpp (v0.6.0)
static void QuestRefreshStart(); static void QuestRefreshOnMsg(WPARAM kind, LPARAM lp); static bool QuestRefreshBusy(); static std::wstring QuestRefreshBannerText(); static std::wstring QuestRefreshMetaLine(const Quest& q);   // part_qrefresh.cpp
static int QuestRefreshSelfTest(const std::wstring& outdir); static int QuestRefreshLive(const std::wstring& outdir);
enum { QC_TAB = 2001, QC_SEARCH, QC_FSTATUS, QC_FTRADER, QC_FMAP, QC_LIST, QC_OBJS, QC_NOTES, QC_ADD, QC_EDIT, QC_DEL, QC_DONE, QC_RESET, QC_CLEAR, QC_FOLDER, QC_ONTOP, QC_SB,
       QC_L1, QC_L2, QC_L3, QC_L4, QC_L5, QC_L6, QC_HELP, QC_SHOWMAP, QC_CLEARMAP, QC_FOLLOW, QC_LINES, QC_REFRESH, QC_BANNER, QC_AUTOSYNC, QC_PASTLOGS, QC_CLEARPIN };
static bool QuestPinOn(int cat, const Quest& q); static void QuestPinSet(int cat, int qi, bool on); static void QuestPinClear();
static void QuestPinDropDone(int cat, const Quest& q);
static bool QsOn(); static void QsSetOn(bool on); static void QsPastLogsOpen(HWND owner); static void QsMarkReopened(Quest& q); static void QuestAutoSyncTick(); static int QuestSyncSelfTest(const std::wstring& outdir); static int QuestSyncPreviewCli(const std::wstring& logs, const std::wstring& data, const std::wstring& out);   // part_qsync.cpp (0.7.7 questsync)
enum { QM_SHOW = 2300, QM_CLEAR, QM_EDIT, QM_DONE, QM_DEL, QM_PIN, QM_MAP0 = 2320 };   // list context menu
enum { QE_NAME = 2101, QE_TRADER, QE_MAP, QE_STATUS, QE_OBJS, QE_OBJTXT, QE_OADD, QE_OUPD, QE_ODEL, QE_OUP, QE_ODOWN, QE_NOTES, QE_SAVE, QE_CANCEL,
       QE_L1, QE_L2, QE_L3, QE_L4, QE_L5, QE_L6, QE_L7 };
static HWND g_qHwnd = nullptr, g_qEditHwnd = nullptr; static HFONT g_qFont = nullptr; static int g_qTab = 0, g_qDpi = 96, g_qSortCol = -1; static bool g_qSortAsc = true, g_qFill = false;
static std::function<void(HWND)> g_qEditHook;   // self test only: fills the edit window and presses Save
static int QS(int v) { return MulDiv(v, g_qDpi, 96); }
static UINT QDpiOf(HWND h) { typedef UINT(WINAPI * GDFW)(HWND); static GDFW f = (GDFW)GetProcAddress(GetModuleHandleW(L"user32"), "GetDpiForWindow"); UINT d = f && h ? f(h) : 0; if (!d) { HDC dc = GetDC(nullptr); d = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(nullptr, dc); } return d ? d : 96; }
static void QMakeFonts() { if (g_qFont) DeleteObject(g_qFont); g_qFont = CreateFontW(-MulDiv(9, g_qDpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); }
static void QSetFonts(HWND parent) { EnumChildWindows(parent, [](HWND c, LPARAM) -> BOOL { SendMessageW(c, WM_SETFONT, (WPARAM)g_qFont, TRUE); return TRUE; }, 0); }
static HWND QCtl(HWND p, const wchar_t* cls, const wchar_t* txt, DWORD st, int id, DWORD ex = 0) { return CreateWindowExW(ex, cls, txt, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | st, 0, 0, 10, 10, p, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr); }
static std::wstring QGetText(HWND h) { int n = GetWindowTextLengthW(h); std::wstring s(n + 1, 0); GetWindowTextW(h, &s[0], n + 1); s.resize(n); return s; }
static std::wstring QTrim(const std::wstring& s) { size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n"); return a == std::wstring::npos ? L"" : s.substr(a, b - a + 1); }
static std::wstring QCrLf(const std::wstring& s) { std::wstring o; for (wchar_t c : s) { if (c == L'\r') continue; if (c == L'\n') o += L"\r\n"; else o += c; } return o; }
static std::wstring QLf(const std::wstring& s) { std::wstring o; for (wchar_t c : s) if (c != L'\r') o += c; return o; }
static bool QAsk(HWND h, const std::wstring& t) { if (g_qTest) return true; return MessageBoxW(h, t.c_str(), L"Mini Map Quest - Quests", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES; }
static void QInfo(HWND h, const std::wstring& t) { if (g_qTest) { Log(L"quests (test) message: %ls", t.c_str()); return; } MessageBoxW(h, t.c_str(), L"Mini Map Quest - Quests", MB_OK | MB_ICONINFORMATION); }
static int QDoneObjs(const Quest& q) { int n = 0; for (auto& o : q.objs) n += o.done; return n; }
static Quest* QById(int c, const std::wstring& id) { for (auto& q : g_qc[c].q) if (q.id == id) return &q; return nullptr; }
static void QFillCombo(HWND cb, const std::vector<std::wstring>& items, const std::wstring& keep) {
    SendMessageW(cb, CB_RESETCONTENT, 0, 0); for (auto& s : items) SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)s.c_str());
    int i = keep.empty() ? 0 : (int)SendMessageW(cb, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)keep.c_str()); SendMessageW(cb, CB_SETCURSEL, i < 0 ? 0 : i, 0); }
static void QRefreshFilters() {   // trader / map filter lists = what the current tab contains
    HWND ft = GetDlgItem(g_qHwnd, QC_FTRADER), fm = GetDlgItem(g_qHwnd, QC_FMAP);
    std::wstring kt = QGetText(ft), km = QGetText(fm); std::set<std::wstring> ts, ms;
    for (auto& q : g_qc[g_qTab].q) { if (!q.trader.empty()) ts.insert(q.trader); if (!q.map.empty()) ms.insert(q.map); }
    std::vector<std::wstring> a{L"All traders"}, b{L"All maps"}; a.insert(a.end(), ts.begin(), ts.end()); b.insert(b.end(), ms.begin(), ms.end());
    g_qFill = true; QFillCombo(ft, a, kt); QFillCombo(fm, b, km); g_qFill = false; }
static bool QMatch(const Quest& q) {
    int fs = (int)SendMessageW(GetDlgItem(g_qHwnd, QC_FSTATUS), CB_GETCURSEL, 0, 0); int si = QStatusIdx(q.status);
    if (fs == 1 && (si == 3 || si == 4)) return false; if (fs >= 2 && si != fs - 2) return false;
    if (SendMessageW(GetDlgItem(g_qHwnd, QC_FTRADER), CB_GETCURSEL, 0, 0) > 0 && q.trader != QGetText(GetDlgItem(g_qHwnd, QC_FTRADER))) return false;
    if (SendMessageW(GetDlgItem(g_qHwnd, QC_FMAP), CB_GETCURSEL, 0, 0) > 0 && q.map != QGetText(GetDlgItem(g_qHwnd, QC_FMAP))) return false;
    std::wstring s = Lower(QTrim(QGetText(GetDlgItem(g_qHwnd, QC_SEARCH)))); if (s.empty()) return true;
    std::wstring hay = Lower(q.name + L"\n" + q.trader + L"\n" + q.map + L"\n" + q.notes + L"\n" + q.status); for (auto& o : q.objs) hay += L"\n" + Lower(o.text);
    size_t p = 0; while (p < s.size()) { size_t e = s.find(L' ', p); if (e == std::wstring::npos) e = s.size(); std::wstring w = s.substr(p, e - p); if (!w.empty() && hay.find(w) == std::wstring::npos) return false; p = e + 1; }   // every word must match
    return true; }
static std::vector<int> QSelected() { std::vector<int> v; HWND lv = GetDlgItem(g_qHwnd, QC_LIST); int i = -1;
    while ((i = ListView_GetNextItem(lv, i, LVNI_SELECTED)) >= 0) { LVITEMW it = {}; it.mask = LVIF_PARAM; it.iItem = i; ListView_GetItem(lv, &it); if (it.lParam >= 0 && it.lParam < (LPARAM)g_qc[g_qTab].q.size()) v.push_back((int)it.lParam); } return v; }
static void QUpdateDetail();
static void QUpdateTabs() { HWND t = GetDlgItem(g_qHwnd, QC_TAB); for (int c = 0; c < 3; c++) { int n = 0; for (auto& q : g_qc[c].q) n += QStatusIdx(q.status) != 3 && QStatusIdx(q.status) != 4;
        std::wstring s = std::wstring(g_qc[c].label) + L"  (" + std::to_wstring(n) + L" open / " + std::to_wstring(g_qc[c].q.size()) + L")"; TCITEMW ti = {}; ti.mask = TCIF_TEXT; ti.pszText = (LPWSTR)s.c_str(); TabCtrl_SetItem(t, c, &ti); } }
static void QStatusBar() { if (!g_qHwnd) return; QCat& k = g_qc[g_qTab]; int done = 0; for (auto& q : k.q) done += QStatusIdx(q.status) == 3;
    std::wstring s = std::wstring(k.label) + L": " + std::to_wstring(k.q.size()) + L" quests, " + std::to_wstring(done) + L" done, showing " + std::to_wstring(ListView_GetItemCount(GetDlgItem(g_qHwnd, QC_LIST))) + L"   |   " + QFileShow(g_qTab) + (g_qLastSave.empty() ? L"" : L"   |   " + g_qLastSave);
    if (!k.err.empty()) s = L"WARNING: " + QStatusSafe(k.err) + L"   |   " + s; SetWindowTextW(GetDlgItem(g_qHwnd, QC_SB), QStatusSafe(s).c_str()); }
static void QRefreshList(const std::vector<std::wstring>& keepIds = {}) {
    if (!g_qHwnd) return; HWND lv = GetDlgItem(g_qHwnd, QC_LIST); std::vector<std::wstring> keep = keepIds;
    if (keep.empty()) for (int i : QSelected()) keep.push_back(g_qc[g_qTab].q[i].id);
    auto& Q = g_qc[g_qTab].q; std::vector<int> idx; for (int i = 0; i < (int)Q.size(); i++) if (QMatch(Q[i])) idx.push_back(i);
    if (g_qSortCol >= 0) std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { const Quest &x = Q[a], &y = Q[b]; int r = 0;
        switch (g_qSortCol) { case 0: r = _wcsicmp(x.name.c_str(), y.name.c_str()); break; case 1: r = _wcsicmp(x.trader.c_str(), y.trader.c_str()); break; case 2: r = _wcsicmp(x.map.c_str(), y.map.c_str()); break;
            case 3: r = QStatusIdx(x.status) - QStatusIdx(y.status); break; case 4: { double fx = x.objs.empty() ? -1 : (double)QDoneObjs(x) / x.objs.size(), fy = y.objs.empty() ? -1 : (double)QDoneObjs(y) / y.objs.size(); r = fx < fy ? -1 : fx > fy; break; }
            default: r = x.updated.compare(y.updated); }
        return g_qSortAsc ? r < 0 : r > 0; });
    SendMessageW(lv, WM_SETREDRAW, FALSE, 0); g_qFill = true; ListView_DeleteAllItems(lv); int focus = -1;
    for (int n = 0; n < (int)idx.size(); n++) { const Quest& q = Q[idx[n]]; LVITEMW it = {}; it.mask = LVIF_TEXT | LVIF_PARAM; it.iItem = n; std::wstring disp = QDisplayName(g_qTab, q); it.pszText = (LPWSTR)disp.c_str(); it.lParam = idx[n]; int r = ListView_InsertItem(lv, &it);
        std::wstring ob = q.objs.empty() ? L"-" : std::to_wstring(QDoneObjs(q)) + L" / " + std::to_wstring(q.objs.size()), up = q.updated.substr(0, std::min<size_t>(16, q.updated.size())); for (auto& ch : up) if (ch == L'T') ch = L' ';
        ListView_SetItemText(lv, r, 1, (LPWSTR)q.trader.c_str()); ListView_SetItemText(lv, r, 2, (LPWSTR)q.map.c_str()); ListView_SetItemText(lv, r, 3, (LPWSTR)QSTATUSL[QStatusIdx(q.status)]);
        ListView_SetItemText(lv, r, 4, (LPWSTR)ob.c_str()); ListView_SetItemText(lv, r, 5, (LPWSTR)up.c_str());
        ListView_SetCheckState(lv, r, QuestPinOn(g_qTab, q));
        if (std::find(keep.begin(), keep.end(), q.id) != keep.end()) { ListView_SetItemState(lv, r, LVIS_SELECTED, LVIS_SELECTED); if (focus < 0) focus = r; } }
    if (focus >= 0) { ListView_SetItemState(lv, focus, LVIS_FOCUSED, LVIS_FOCUSED); ListView_EnsureVisible(lv, focus, FALSE); }
    g_qFill = false; SendMessageW(lv, WM_SETREDRAW, TRUE, 0); InvalidateRect(lv, nullptr, TRUE);
    QUpdateTabs(); QUpdateDetail(); QStatusBar(); }
static void QUpdateDetail() {
    HWND ov = GetDlgItem(g_qHwnd, QC_OBJS), nt = GetDlgItem(g_qHwnd, QC_NOTES); auto sel = QSelected(); const Quest* q = sel.empty() ? nullptr : &g_qc[g_qTab].q[sel[0]];
    g_qFill = true; ListView_DeleteAllItems(ov);
    if (q) for (int i = 0; i < (int)q->objs.size(); i++) { LVITEMW it = {}; it.mask = LVIF_TEXT | LVIF_PARAM; it.iItem = i; it.pszText = (LPWSTR)q->objs[i].text.c_str(); it.lParam = i; int r = ListView_InsertItem(ov, &it); ListView_SetCheckState(ov, r, q->objs[i].done); }
    g_qFill = false; EnableWindow(ov, q != nullptr);
    std::wstring d; if (q) { d = QDisplayName(g_qTab, *q) + L"\r\n" + (q->trader.empty() ? L"-" : q->trader) + L"  |  " + (q->map.empty() ? L"-" : q->map) + L"  |  " + QSTATUSL[QStatusIdx(q->status)];
        if (!q->completed.empty()) { std::wstring cd = q->completed.substr(0, 16); for (auto& ch : cd) if (ch == L'T') ch = L' '; d += L"  (completed " + cd + L")"; }
        d += L"\r\n" + QuestMapSummary(g_qTab, sel[0]);
        d += QuestRefreshMetaLine(*q);
        d += L"\r\nQuest line: " + QLineOf(q->name, q->trader);   // v0.6.0 (stub data: "(no line data)" until quest_lines.json exists)
        d += L"\r\n\r\n" + (q->notes.empty() ? std::wstring(L"(no notes)") : QCrLf(q->notes)); }
    SetWindowTextW(nt, d.c_str());
    bool allDone = !sel.empty(); for (int i : sel) if (QStatusIdx(g_qc[g_qTab].q[i].status) != 3) allDone = false;
    bool busy = QuestRefreshBusy();
    SetWindowTextW(GetDlgItem(g_qHwnd, QC_DONE), allDone ? L"Reopen" : L"Mark complete");
    SetWindowTextW(GetDlgItem(g_qHwnd, QC_REFRESH), busy ? L"Updating…" : L"Update quests");
    EnableWindow(GetDlgItem(g_qHwnd, QC_ADD), !busy); EnableWindow(GetDlgItem(g_qHwnd, QC_EDIT), !busy && sel.size() == 1); EnableWindow(GetDlgItem(g_qHwnd, QC_DEL), !busy && !sel.empty()); EnableWindow(GetDlgItem(g_qHwnd, QC_DONE), !busy && !sel.empty());
    EnableWindow(GetDlgItem(g_qHwnd, QC_RESET), !busy && !g_qc[g_qTab].q.empty()); EnableWindow(GetDlgItem(g_qHwnd, QC_CLEAR), !busy && !g_qc[g_qTab].q.empty()); EnableWindow(GetDlgItem(g_qHwnd, QC_REFRESH), !busy);
    EnableWindow(GetDlgItem(g_qHwnd, QC_SHOWMAP), sel.size() == 1); EnableWindow(GetDlgItem(g_qHwnd, QC_CLEARMAP), QuestViewActive()); }
static void QUpdateMapButtons() { if (g_qHwnd) EnableWindow(GetDlgItem(g_qHwnd, QC_CLEARMAP), QuestViewActive()); }
static bool g_qTestFollow = false;   // self test: the list follows the map only where the test wants it
static bool QFollow() { if (g_qTest && !g_qTestFollow) return false; return g_qHwnd && SendMessageW(GetDlgItem(g_qHwnd, QC_FOLLOW), BM_GETCHECK, 0, 0) == BST_CHECKED; }
static void QSbMsg(const std::wstring& s) { if (g_qHwnd && !s.empty()) SetWindowTextW(GetDlgItem(g_qHwnd, QC_SB), QStatusSafe(L"Map: " + s).c_str()); }
static void QShowSelOnMap(const std::wstring& mapPref = L"") { auto sel = QSelected(); if (sel.size() != 1) return; QSbMsg(QuestViewShow(g_qTab, sel[0], mapPref)); }
static bool g_qSelJust = false;   // v0.5.1: selection just changed (that click is a pick, not a re-pick)
static void QToggleSelOnMap() { auto sel = QSelected(); if (sel.size() != 1) return; bool on = QuestViewToggle(g_qTab, sel[0]); QSbMsg(on ? L"\"" + g_qc[g_qTab].q[sel[0]].name + L"\" shown on the map (pick it again to clear)" : L"Quest highlight cleared (route saved first if it changed)"); }
static void QSwitchTab(int c) { if (c < 0 || c > 2 || !g_qHwnd) return; g_qTab = c; TabCtrl_SetCurSel(GetDlgItem(g_qHwnd, QC_TAB), c); IniSet(L"quests", L"tab", std::to_wstring(c));
    g_qFill = true; ListView_DeleteAllItems(GetDlgItem(g_qHwnd, QC_LIST)); g_qFill = false; QRefreshFilters(); QRefreshList(); }

// ---- edit window (modal to the manager)
struct QEdit { int cat; bool isNew, done = false, ok = false; Quest q; };
static void QEditFillObjs(HWND h, QEdit* st, int sel) { HWND lv = GetDlgItem(h, QE_OBJS); g_qFill = true; ListView_DeleteAllItems(lv);
    for (int i = 0; i < (int)st->q.objs.size(); i++) { LVITEMW it = {}; it.mask = LVIF_TEXT; it.iItem = i; it.pszText = (LPWSTR)st->q.objs[i].text.c_str(); ListView_InsertItem(lv, &it); ListView_SetCheckState(lv, i, st->q.objs[i].done); }
    if (sel >= 0 && sel < (int)st->q.objs.size()) { ListView_SetItemState(lv, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); ListView_EnsureVisible(lv, sel, FALSE); } g_qFill = false; }
static void QEditSyncChecks(HWND h, QEdit* st) { HWND lv = GetDlgItem(h, QE_OBJS); for (int i = 0; i < (int)st->q.objs.size() && i < ListView_GetItemCount(lv); i++) st->q.objs[i].done = ListView_GetCheckState(lv, i) != 0; }
static int QEditSel(HWND h) { return ListView_GetNextItem(GetDlgItem(h, QE_OBJS), -1, LVNI_SELECTED); }
static void QEditLayout(HWND h) {
    RECT rc; GetClientRect(h, &rc); int W = rc.right, H = rc.bottom, m = QS(10), lh = QS(18), eh = QS(24), bh = QS(28), lw = QS(56), y = m, x2 = W / 2 + QS(4);
    auto mv = [&](int id, int x, int yy, int w, int hh) { MoveWindow(GetDlgItem(h, id), x, yy, std::max(1, w), std::max(1, hh), TRUE); };
    mv(QE_L1, m, y + QS(4), lw, lh); mv(QE_NAME, m + lw, y, W - 2 * m - lw, eh); y += eh + QS(8);
    mv(QE_L2, m, y + QS(4), lw, lh); mv(QE_TRADER, m + lw, y, W / 2 - m - lw - QS(4), QS(300)); mv(QE_L3, x2, y + QS(4), QS(40), lh); mv(QE_MAP, x2 + QS(40), y, W - m - x2 - QS(40), QS(300)); y += eh + QS(8);
    mv(QE_L4, m, y + QS(4), lw, lh); mv(QE_STATUS, m + lw, y, W / 2 - m - lw - QS(4), QS(200)); mv(QE_L7, x2, y + QS(4), W - m - x2, lh); y += eh + QS(12);
    int bottom = H - m - bh, avail = bottom - y - 2 * (lh + QS(2)) - eh - QS(12) - QS(6) - QS(10), objH = std::max(QS(60), avail * 58 / 100), notesH = std::max(QS(40), avail - objH);
    mv(QE_L5, m, y, W - 2 * m, lh); y += lh + QS(2); mv(QE_OBJS, m, y, W - 2 * m, objH); y += objH + QS(6);
    int bw = QS(62), bx = W - m - 5 * bw - 4 * QS(4); mv(QE_OBJTXT, m, y, bx - m - QS(6), eh);
    for (int i = 0; i < 5; i++) mv(QE_OADD + i, bx + i * (bw + QS(4)), y - QS(1), bw, eh + QS(2)); y += eh + QS(12);
    mv(QE_L6, m, y, W - 2 * m, lh); y += lh + QS(2); mv(QE_NOTES, m, y, W - 2 * m, notesH);
    mv(QE_SAVE, W - m - 2 * QS(96) - QS(8), bottom, QS(96), bh); mv(QE_CANCEL, W - m - QS(96), bottom, QS(96), bh);
    HWND lv = GetDlgItem(h, QE_OBJS); RECT lr; GetClientRect(lv, &lr); ListView_SetColumnWidth(lv, 0, lr.right - QS(4)); }
static LRESULT CALLBACK QEditProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    QEdit* st = (QEdit*)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: { st = (QEdit*)((CREATESTRUCTW*)l)->lpCreateParams; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)st);
        QCtl(h, L"STATIC", L"Name", 0, QE_L1); QCtl(h, L"EDIT", st->q.name.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, QE_NAME, WS_EX_CLIENTEDGE);
        QCtl(h, L"STATIC", L"Trader", 0, QE_L2); HWND tr = QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL, QE_TRADER);
        QCtl(h, L"STATIC", L"Map", 0, QE_L3); HWND mp = QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL, QE_MAP);
        QCtl(h, L"STATIC", L"Status", 0, QE_L4); HWND ss = QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, QE_STATUS);
        QCtl(h, L"STATIC", (L"Tab: " + std::wstring(g_qc[st->cat].label) + (st->q.source != L"manual" ? L"   source: " + st->q.source : L"")).c_str(), 0, QE_L7);
        for (auto* t : QTRADERS) SendMessageW(tr, CB_ADDSTRING, 0, (LPARAM)t); for (auto* t : QMAPS) SendMessageW(mp, CB_ADDSTRING, 0, (LPARAM)t); for (auto* t : QSTATUSL) SendMessageW(ss, CB_ADDSTRING, 0, (LPARAM)t);
        SetWindowTextW(tr, st->q.trader.c_str()); SetWindowTextW(mp, st->q.map.c_str()); SendMessageW(ss, CB_SETCURSEL, QStatusIdx(st->q.status), 0);
        QCtl(h, L"STATIC", L"Objectives (tick = done; select one to change, move or remove it)", 0, QE_L5);
        HWND lv = QCtl(h, WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_SINGLESEL | LVS_SHOWSELALWAYS, QE_OBJS, WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER); LVCOLUMNW col = {}; col.mask = LVCF_WIDTH; col.cx = QS(400); ListView_InsertColumn(lv, 0, &col);
        QCtl(h, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, QE_OBJTXT, WS_EX_CLIENTEDGE); SendMessageW(GetDlgItem(h, QE_OBJTXT), EM_SETCUEBANNER, TRUE, (LPARAM)L"Objective text (Enter adds it)");
        const wchar_t* bt[5] = {L"Add", L"Update", L"Remove", L"Up", L"Down"}; for (int i = 0; i < 5; i++) QCtl(h, L"BUTTON", bt[i], WS_TABSTOP | BS_PUSHBUTTON, QE_OADD + i);
        QCtl(h, L"STATIC", L"Notes", 0, QE_L6); QCtl(h, L"EDIT", QCrLf(st->q.notes).c_str(), WS_TABSTOP | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL, QE_NOTES, WS_EX_CLIENTEDGE);
        QCtl(h, L"BUTTON", L"Save", WS_TABSTOP | BS_DEFPUSHBUTTON, QE_SAVE); QCtl(h, L"BUTTON", L"Cancel", WS_TABSTOP | BS_PUSHBUTTON, QE_CANCEL);
        QSetFonts(h); QEditFillObjs(h, st, -1); QEditLayout(h); return 0; }
    case WM_SIZE: if (st) QEditLayout(h); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = {QS(480), QS(520)}; return 0;
    case WM_DPICHANGED: { g_qDpi = (int)lround(96 * g_uiS_early); QMakeFonts(); QSetFonts(h); if (g_qHwnd) { QSetFonts(g_qHwnd); } RECT* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_APP + 50: if (g_qEditHook) { auto hk = g_qEditHook; hk(h); } return 0;
    case WM_NOTIFY: { NMHDR* nh = (NMHDR*)l;
        if (st && nh->idFrom == QE_OBJS && nh->code == LVN_ITEMCHANGED && !g_qFill) { NMLISTVIEW* nv = (NMLISTVIEW*)l;
            if ((nv->uChanged & LVIF_STATE) && (nv->uNewState & LVIS_SELECTED) && !(nv->uOldState & LVIS_SELECTED) && nv->iItem >= 0 && nv->iItem < (int)st->q.objs.size()) SetWindowTextW(GetDlgItem(h, QE_OBJTXT), st->q.objs[nv->iItem].text.c_str()); }
        return 0; }
    case WM_COMMAND: { if (!st) return 0; int id = LOWORD(w); HWND ot = GetDlgItem(h, QE_OBJTXT);
        if (id == IDOK) { HWND f = GetFocus(); if (f == ot) id = QE_OADD; else if (f == GetDlgItem(h, QE_NOTES)) return 0; else id = QE_SAVE; }
        if (id == IDCANCEL || id == QE_CANCEL) { st->done = true; return 0; }
        if (id >= QE_OADD && id <= QE_ODOWN) { if (HIWORD(w) != BN_CLICKED && HIWORD(w) != 0) return 0; QEditSyncChecks(h, st); int s = QEditSel(h); std::wstring t = QTrim(QGetText(ot));
            if (id == QE_OADD) { if (t.empty()) { SetFocus(ot); return 0; } QObj o; o.id = QNewId(L"local-o-"); o.text = t; o.extra = JV::Obj(); st->q.objs.push_back(o); s = -1; SetWindowTextW(ot, L""); SetFocus(ot); }
            else if (s < 0) return 0;
            else if (id == QE_OUPD) { if (t.empty()) return 0; st->q.objs[s].text = t; }
            else if (id == QE_ODEL) { st->q.objs.erase(st->q.objs.begin() + s); if (s >= (int)st->q.objs.size()) s--; SetWindowTextW(ot, L""); }
            else if (id == QE_OUP && s > 0) { std::swap(st->q.objs[s], st->q.objs[s - 1]); s--; }
            else if (id == QE_ODOWN && s + 1 < (int)st->q.objs.size()) { std::swap(st->q.objs[s], st->q.objs[s + 1]); s++; }
            QEditFillObjs(h, st, s); if (id == QE_OADD) ListView_EnsureVisible(GetDlgItem(h, QE_OBJS), (int)st->q.objs.size() - 1, FALSE); return 0; }
        if (id == QE_SAVE) { std::wstring nm = QTrim(QGetText(GetDlgItem(h, QE_NAME)));
            if (nm.empty()) { QInfo(h, L"Please enter a quest name."); SetFocus(GetDlgItem(h, QE_NAME)); return 0; }
            QEditSyncChecks(h, st); std::wstring pend = QTrim(QGetText(ot));
            if (!pend.empty()) { QObj o; o.id = QNewId(L"local-o-"); o.text = pend; o.extra = JV::Obj(); st->q.objs.push_back(o); }   // typed but not added yet: keep it
            std::wstring old = st->q.status; st->q.name = nm; st->q.trader = QTrim(QGetText(GetDlgItem(h, QE_TRADER))); st->q.map = QTrim(QGetText(GetDlgItem(h, QE_MAP)));
            int si = (int)SendMessageW(GetDlgItem(h, QE_STATUS), CB_GETCURSEL, 0, 0); st->q.status = QSTATUS[si < 0 ? 0 : si]; st->q.notes = QLf(QGetText(GetDlgItem(h, QE_NOTES)));
            if (st->q.status == L"done" && (old != L"done" || st->q.completed.empty())) st->q.completed = QNow(); if (st->q.status != L"done") st->q.completed.clear();
            st->ok = true; st->done = true; return 0; }
        return 0; }
    case WM_CLOSE: if (st) st->done = true; return 0;
    }
    return DefWindowProcW(h, msg, w, l); }
static bool QEditQuest(HWND owner, int cat, Quest& q, bool isNew) {
    static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = QEditProc; wc.hInstance = hi; wc.lpszClassName = L"MiniMapQuestEditWnd"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc); reg = true; }
    QEdit st; st.cat = cat; st.isNew = isNew; st.q = q;
    RECT orc; GetWindowRect(owner, &orc); int w = QS(620), hh = QS(640), x = orc.left + ((orc.right - orc.left) - w) / 2, y = orc.top + QS(30);
    std::wstring title = std::wstring(isNew ? L"Add quest - " : L"Edit quest - ") + g_qc[cat].label + L" - Mini Map Quest";
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, L"MiniMapQuestEditWnd", title.c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, x, y, w, hh, owner, nullptr, hi, &st);
    if (!h) return false; g_qEditHwnd = h; EnableWindow(owner, FALSE); ShowWindow(h, SW_SHOW); SetForegroundWindow(h); SetFocus(GetDlgItem(h, QE_NAME));
    if (g_qEditHook) PostMessageW(h, WM_APP + 50, 0, 0);
    MSG m; while (!st.done) { BOOL r = GetMessageW(&m, nullptr, 0, 0); if (r <= 0) { PostQuitMessage((int)m.wParam); break; } if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
    EnableWindow(owner, TRUE); g_qEditHwnd = nullptr; DestroyWindow(h); SetForegroundWindow(owner);
    if (st.ok) { st.q.updated = QNow(); q = st.q; } return st.ok; }

static void QDoAdd() { if (QuestRefreshBusy()) { QInfo(g_qHwnd, L"Quest update is still running."); return; } if (g_qEditHwnd) return; Quest q; q.id = QNewId(L"local-"); q.created = QNow(); q.extra = JV::Obj(); int c = g_qTab;
    if (!QEditQuest(g_qHwnd, c, q, true)) return; g_qc[c].q.push_back(q); if (!QSave(c)) QInfo(g_qHwnd, L"Could not save " + QFile(c) + L" (see the log).");
    Log(L"quests: added \"%ls\" to %ls", q.name.c_str(), g_qc[c].label); QRefreshFilters(); QRefreshList({q.id}); }
static void QDoEdit() { if (QuestRefreshBusy()) { QInfo(g_qHwnd, L"Quest update is still running."); return; } if (g_qEditHwnd) return; auto sel = QSelected(); if (sel.size() != 1) return; int c = g_qTab; Quest q = g_qc[c].q[sel[0]]; std::wstring id = q.id; bool wasDone = QStatusIdx(q.status) == 3;
    if (!QEditQuest(g_qHwnd, c, q, false)) return; if (wasDone && QStatusIdx(q.status) != 3) QsMarkReopened(q); if (QStatusIdx(q.status) == 3) QuestPinDropDone(c, q); if (Quest* p = QById(c, id)) *p = q; if (!QSave(c)) QInfo(g_qHwnd, L"Could not save " + QFile(c) + L" (see the log).");
    Log(L"quests: edited \"%ls\" (%ls)", q.name.c_str(), g_qc[c].label); QRefreshFilters(); QRefreshList({id}); }
static void QDoDelete() { if (QuestRefreshBusy()) { QInfo(g_qHwnd, L"Quest update is still running."); return; } auto sel = QSelected(); if (sel.empty()) return; int c = g_qTab; std::wstring names;
    for (size_t i = 0; i < sel.size() && i < 8; i++) names += L"\n  - " + g_qc[c].q[sel[i]].name; if (sel.size() > 8) names += L"\n  ...";
    if (!QAsk(g_qHwnd, L"Delete " + std::to_wstring(sel.size()) + L" quest(s) from the " + g_qc[c].label + L" tab?" + names + L"\n\nA backup of " + g_qc[c].file + L" is saved first.")) return;
    std::wstring b = QBackup(c, L"before_delete"); if (b.empty() && !QAsk(g_qHwnd, L"The backup could not be written. Delete anyway?")) return;
    std::vector<std::wstring> ids; for (int i : sel) ids.push_back(g_qc[c].q[i].id); auto& Q = g_qc[c].q;
    TempS2RememberRemoved(c, ids);   // TEMPORARY Season 2 quests (0.9.2)
    Q.erase(std::remove_if(Q.begin(), Q.end(), [&](const Quest& q) { return std::find(ids.begin(), ids.end(), q.id) != ids.end(); }), Q.end());
    QSave(c); Log(L"quests: deleted %d from %ls", (int)ids.size(), g_qc[c].label); g_qFill = true; ListView_DeleteAllItems(GetDlgItem(g_qHwnd, QC_LIST)); g_qFill = false; QRefreshFilters(); QRefreshList(); }
static void QDoToggleDone() { if (QuestRefreshBusy()) { QInfo(g_qHwnd, L"Quest update is still running."); return; } auto sel = QSelected(); if (sel.empty()) return; int c = g_qTab; bool allDone = true; for (int i : sel) if (QStatusIdx(g_qc[c].q[i].status) != 3) allDone = false;
    std::vector<std::wstring> ids; std::wstring now = QNow();
    for (int i : sel) { Quest& q = g_qc[c].q[i]; ids.push_back(q.id);
        if (allDone) { q.status = L"active"; q.completed.clear(); QsMarkReopened(q); } else { q.status = L"done"; q.completed = now; for (auto& o : q.objs) o.done = true; QuestPinDropDone(c, q); } q.updated = now; }
    QSave(c); Log(L"quests: %ls %d quest(s) in %ls", allDone ? L"reopened" : L"completed", (int)ids.size(), g_qc[c].label); QRefreshList(ids); }
static void QDoReset() { if (QuestRefreshBusy()) { QInfo(g_qHwnd, L"Quest update is still running."); return; } int c = g_qTab; if (g_qc[c].q.empty()) return;
    if (!QAsk(g_qHwnd, L"Reset all quest progress on the " + std::wstring(g_qc[c].label) + L" tab back to active/unchecked?\n\nAll " + std::to_wstring(g_qc[c].q.size()) + L" quests will stay in the list, the other tabs are not touched, and a backup of " + g_qc[c].file + L" will be saved first.")) return;
    if (!QAsk(g_qHwnd, L"Are you sure? This will clear all completed quests and checked objectives on " + std::wstring(g_qc[c].label) + L".")) return;
    std::wstring b = QBackup(c, L"before_reset"); if (b.empty() && !QAsk(g_qHwnd, L"The backup could not be written. Reset progress anyway?")) return;
    std::wstring now = QNow();
    for (auto& q : g_qc[c].q) {
        q.status = L"active"; q.completed.clear();
        for (auto& o : q.objs) o.done = false;
        if (q.extra.t == JV::OBJ) q.extra.o.erase(std::remove_if(q.extra.o.begin(), q.extra.o.end(), [](const auto& p) { return p.first == "autosyncOverride"; }), q.extra.o.end());
        q.updated = now;
    }
    QSave(c); Log(L"quests: reset progress for %d quest(s) in %ls", (int)g_qc[c].q.size(), g_qc[c].label); QRefreshFilters(); QRefreshList(); }
static void QDoClear() { if (QuestRefreshBusy()) { QInfo(g_qHwnd, L"Quest update is still running."); return; } int c = g_qTab; if (g_qc[c].q.empty()) return;
    if (!QAsk(g_qHwnd, L"Remove ALL " + std::to_wstring(g_qc[c].q.size()) + L" quests from the " + g_qc[c].label + L" tab?\n\nThe other tabs are not touched. A backup of " + g_qc[c].file + L" is saved first.")) return;
    std::wstring b = QBackup(c, L"before_clear"); if (b.empty() && !QAsk(g_qHwnd, L"The backup could not be written. Clear anyway?")) return;
    { std::vector<std::wstring> ids; for (auto& q : g_qc[c].q) ids.push_back(q.id); TempS2RememberRemoved(c, ids); }   // TEMPORARY Season 2 quests (0.9.2)
    g_qc[c].q.clear(); QSave(c); Log(L"quests: cleared %ls", g_qc[c].label); g_qFill = true; ListView_DeleteAllItems(GetDlgItem(g_qHwnd, QC_LIST)); g_qFill = false; QRefreshFilters(); QRefreshList(); }

static void QLayout() {
    if (!g_qHwnd) return; RECT rc; GetClientRect(g_qHwnd, &rc); int W = rc.right, H = rc.bottom, m = QS(8), eh = QS(24), bh = QS(28);
    auto mv = [&](int id, int x, int y, int w, int h) { MoveWindow(GetDlgItem(g_qHwnd, id), x, y, std::max(1, w), std::max(1, h), TRUE); };
    HWND tab = GetDlgItem(g_qHwnd, QC_TAB); MoveWindow(tab, m, m, W - 2 * m, QS(40), FALSE); RECT ir = {}; TabCtrl_GetItemRect(tab, 0, &ir); int th = std::max(QS(22), (int)ir.bottom + QS(2)); mv(QC_TAB, m, m, W - 2 * m, th);
    int y = m + th + QS(8), x = m;
    int fixed = QS(46) + QS(12) + QS(46) + QS(118) + QS(48) + QS(138) + QS(34) + QS(150);
    mv(QC_L1, x, y + QS(4), QS(46), QS(18)); x += QS(46); int sw = std::max(QS(140), W - 2 * m - fixed); mv(QC_SEARCH, x, y, sw, eh); x += sw + QS(12);
    mv(QC_L2, x, y + QS(4), QS(46), QS(18)); x += QS(46); mv(QC_FSTATUS, x, y, QS(110), QS(300)); x += QS(118);
    mv(QC_L3, x, y + QS(4), QS(48), QS(18)); x += QS(48); mv(QC_FTRADER, x, y, QS(130), QS(300)); x += QS(138);
    mv(QC_L4, x, y + QS(4), QS(34), QS(18)); x += QS(34); mv(QC_FMAP, x, y, std::max(QS(100), W - m - x), QS(300));
    y += eh + QS(6); mv(QC_BANNER, m, y + QS(2), std::max(QS(80), W - 2 * m - QS(132) - QS(136) - QS(240)), QS(22)); mv(QC_REFRESH, W - m - QS(124), y, QS(124), bh);
    mv(QC_PASTLOGS, W - m - QS(124) - QS(136), y, QS(130), bh); mv(QC_AUTOSYNC, W - m - QS(124) - QS(136) - QS(240), y + QS(4), QS(234), QS(20)); y += bh + QS(6);   // questsync (fix: the row advance had ended up inside the comment, so the list and the right-hand buttons covered this row)
    int sbh = QS(22), helph = QS(18), by = H - sbh - QS(6) - helph - QS(4) - bh, lw = (W - 3 * m) * 60 / 100, rx = m + lw + m, rw = W - m - rx, mh = by - QS(8) - y;
    mv(QC_LIST, m, y, lw, mh);
    mv(QC_SHOWMAP, rx, y, QS(96), bh); mv(QC_CLEARMAP, rx + QS(100), y, QS(78), bh); mv(QC_CLEARPIN, rx + QS(182), y, QS(96), bh); mv(QC_FOLLOW, rx + QS(284), y + QS(4), std::max(QS(40), rw - QS(284)), QS(20));
    int ry = y + bh + QS(6), rh = mh - bh - QS(6);
    int oh = (rh - QS(44)) * 55 / 100; mv(QC_L5, rx, ry, rw, QS(18)); mv(QC_OBJS, rx, ry + QS(20), rw, oh);
    mv(QC_L6, rx, ry + QS(26) + oh, rw, QS(18)); mv(QC_NOTES, rx, ry + QS(46) + oh, rw, rh - oh - QS(46));
    const int ids[8] = {QC_ADD, QC_EDIT, QC_DEL, QC_DONE, QC_RESET, QC_CLEAR, QC_FOLDER, QC_LINES}; const int bw[8] = {90, 68, 68, 108, 108, 86, 86, 66}; x = m;
    for (int i = 0; i < 8; i++) { mv(ids[i], x, by, QS(bw[i]), bh); x += QS(bw[i]) + QS(i == 3 ? 16 : 5); }
    mv(QC_ONTOP, x + QS(8), by + QS(4), QS(112), QS(20));
    mv(QC_HELP, m, by + bh + QS(2), std::max(QS(40), W - 2 * m), helph);   // full width under the buttons so the helper text is not clipped
    mv(QC_SB, m, H - sbh - QS(2), W - 2 * m, sbh);
    HWND lv = GetDlgItem(g_qHwnd, QC_LIST); const int cw[6] = {230, 86, 110, 70, 74, 112}; for (int i = 0; i < 6; i++) ListView_SetColumnWidth(lv, i, QS(cw[i]));
    RECT orc; GetClientRect(GetDlgItem(g_qHwnd, QC_OBJS), &orc); ListView_SetColumnWidth(GetDlgItem(g_qHwnd, QC_OBJS), 0, std::max(10, (int)orc.right - QS(2))); }
static void QSavePos() { if (!g_qHwnd) return; WINDOWPLACEMENT wp = {sizeof wp}; GetWindowPlacement(g_qHwnd, &wp); RECT r = wp.rcNormalPosition;
    IniSet(L"quests", L"x", std::to_wstring(r.left)); IniSet(L"quests", L"y", std::to_wstring(r.top)); IniSet(L"quests", L"w", std::to_wstring(r.right - r.left)); IniSet(L"quests", L"h", std::to_wstring(r.bottom - r.top)); }
static LRESULT CALLBACK QProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_MEASUREITEM: if (OdMeasure((MEASUREITEMSTRUCT*)l)) return TRUE; break;
    case WM_DRAWITEM: if (OdDraw((DRAWITEMSTRUCT*)l)) return TRUE; break;
    case WM_CREATE: { g_qHwnd = h; HWND tab = QCtl(h, WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS, QC_TAB);
        for (int c = 0; c < 3; c++) { TCITEMW ti = {}; ti.mask = TCIF_TEXT; ti.pszText = (LPWSTR)g_qc[c].label; TabCtrl_InsertItem(tab, c, &ti); }
        QCtl(h, L"STATIC", L"Search", 0, QC_L1); HWND se = QCtl(h, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, QC_SEARCH, WS_EX_CLIENTEDGE); SendMessageW(se, EM_SETCUEBANNER, TRUE, (LPARAM)L"name, trader, map, objective or notes  (Ctrl+F)");
        QCtl(h, L"STATIC", L"Status", 0, QC_L2); HWND fs = QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, QC_FSTATUS);
        const wchar_t* fl[7] = {L"All", L"Open (not done)", L"Active", L"Available", L"Locked", L"Done", L"Failed"}; for (auto* s : fl) SendMessageW(fs, CB_ADDSTRING, 0, (LPARAM)s); SendMessageW(fs, CB_SETCURSEL, 0, 0);
        QCtl(h, L"STATIC", L"Trader", 0, QC_L3); QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, QC_FTRADER);
        QCtl(h, L"STATIC", L"Map", 0, QC_L4); QCtl(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, QC_FMAP);
        HWND lv = QCtl(h, WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS, QC_LIST, WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        const wchar_t* cn[6] = {L"Quest", L"Trader", L"Map", L"Status", L"Objectives", L"Updated"}; for (int i = 0; i < 6; i++) { LVCOLUMNW col = {}; col.mask = LVCF_TEXT | LVCF_WIDTH; col.pszText = (LPWSTR)cn[i]; col.cx = QS(90); ListView_InsertColumn(lv, i, &col); }
        QCtl(h, L"STATIC", L"Objectives (tick to mark done)", 0, QC_L5);
        HWND ov = QCtl(h, WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_SINGLESEL, QC_OBJS, WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(ov, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER); { LVCOLUMNW col = {}; col.mask = LVCF_WIDTH; col.cx = QS(300); ListView_InsertColumn(ov, 0, &col); }
        QCtl(h, L"STATIC", L"Details / notes", 0, QC_L6); QCtl(h, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, QC_NOTES, WS_EX_CLIENTEDGE);
        QCtl(h, L"BUTTON", L"Add quest...", WS_TABSTOP, QC_ADD); QCtl(h, L"BUTTON", L"Edit...", WS_TABSTOP, QC_EDIT); QCtl(h, L"BUTTON", L"Delete", WS_TABSTOP, QC_DEL);
        QCtl(h, L"BUTTON", L"Mark complete", WS_TABSTOP, QC_DONE); QCtl(h, L"BUTTON", L"Reset progress...", WS_TABSTOP, QC_RESET); QCtl(h, L"BUTTON", L"Clear tab...", WS_TABSTOP, QC_CLEAR); QCtl(h, L"BUTTON", L"Data folder", WS_TABSTOP, QC_FOLDER); QCtl(h, L"BUTTON", L"Lines...", WS_TABSTOP, QC_LINES);
        HWND ot = QCtl(h, L"BUTTON", L"Always on top", WS_TABSTOP | BS_AUTOCHECKBOX, QC_ONTOP); if (IniD(L"quests", L"on_top", 0) != 0) SendMessageW(ot, BM_SETCHECK, BST_CHECKED, 0);
        QCtl(h, L"STATIC", L"Checkbox = Mark on map (stays across raids) | click = preview | Esc clears preview | Ctrl+N add | Del | Ctrl+D complete", SS_LEFT | SS_ENDELLIPSIS, QC_HELP);
        QCtl(h, L"BUTTON", L"Show on map", WS_TABSTOP, QC_SHOWMAP); QCtl(h, L"BUTTON", L"Clear map", WS_TABSTOP, QC_CLEARMAP); QCtl(h, L"BUTTON", L"Clear pinned", WS_TABSTOP, QC_CLEARPIN);
        HWND fo = QCtl(h, L"BUTTON", L"Jump to the map when I click a quest", WS_TABSTOP | BS_AUTOCHECKBOX, QC_FOLLOW); if (IniD(L"quests", L"follow_map", 1) != 0) SendMessageW(fo, BM_SETCHECK, BST_CHECKED, 0);
        QCtl(h, L"STATIC", L"", SS_ENDELLIPSIS | SS_CENTERIMAGE | SS_SUNKEN, QC_BANNER);
        QCtl(h, L"BUTTON", L"Update quests", WS_TABSTOP, QC_REFRESH);
        HWND asc = QCtl(h, L"BUTTON", L"Auto-sync quests from game logs", WS_TABSTOP | BS_AUTOCHECKBOX, QC_AUTOSYNC); if (QsOn()) SendMessageW(asc, BM_SETCHECK, BST_CHECKED, 0);   // questsync
        QCtl(h, L"BUTTON", L"Read past logs...", WS_TABSTOP, QC_PASTLOGS);
        SetWindowTextW(GetDlgItem(h, QC_BANNER), QuestRefreshBusy() ? L"Checking tarkov.dev for new quests…" : QuestRefreshBannerText().c_str());
        QCtl(h, L"STATIC", L"", SS_ENDELLIPSIS | SS_SUNKEN | SS_CENTERIMAGE, QC_SB);
        QSetFonts(h); QLayout(); return 0; }
    case WM_SIZE: if (w != SIZE_MINIMIZED) QLayout(); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = {QS(900), QS(480)}; return 0;
    case WM_DPICHANGED: { g_qDpi = (int)lround(96 * g_uiS_early); QMakeFonts(); QSetFonts(h); RECT* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); QLayout(); return 0; }
    case WM_NOTIFY: { NMHDR* nh = (NMHDR*)l;
        if (nh->idFrom == QC_TAB && nh->code == TCN_SELCHANGE) { QSwitchTab(TabCtrl_GetCurSel(nh->hwndFrom)); return 0; }
        if (nh->idFrom == QC_LIST) {
            if (nh->code == LVN_ITEMCHANGED && !g_qFill && (((NMLISTVIEW*)l)->uChanged & LVIF_STATE)) { QUpdateDetail(); NMLISTVIEW* nv = (NMLISTVIEW*)l;
                if ((nv->uNewState ^ nv->uOldState) & LVIS_STATEIMAGEMASK) { int qi = (int)nv->lParam; bool on = ((nv->uNewState & LVIS_STATEIMAGEMASK) >> 12) == 2;
                    if ((nv->uOldState & LVIS_STATEIMAGEMASK) && qi >= 0 && qi < (int)g_qc[g_qTab].q.size()) QuestPinSet(g_qTab, qi, on); }
                if ((nv->uNewState & LVIS_SELECTED) && !(nv->uOldState & LVIS_SELECTED)) g_qSelJust = true;
                if (QFollow() && (nv->uNewState & LVIS_SELECTED) && !(nv->uOldState & LVIS_SELECTED)) SetTimer(h, 77, 200, nullptr);   // jump once the selection settles (no focus change)
                return 0; }
            if (nh->code == NM_RCLICK) { NMITEMACTIVATE* ia = (NMITEMACTIVATE*)l; if (ia->iItem < 0) return 0; auto sel = QSelected(); if (sel.empty()) return 0; KillTimer(h, 77);
                HMENU m = CreatePopupMenu(); bool one = sel.size() == 1; auto maps = one ? QuestMapsFor(g_qTab, sel[0]) : std::vector<std::pair<std::wstring, int>>();
                AppendMenuW(m, MF_STRING | (one ? 0 : MF_GRAYED), QM_SHOW, L"Show on map");
                if (maps.size() > 1) { HMENU sm = CreatePopupMenu(); for (size_t i = 0; i < maps.size() && i < 20; i++) AppendMenuW(sm, MF_STRING, QM_MAP0 + (UINT)i, (QTitle(maps[i].first) + (maps[i].second ? L"  (" + std::to_wstring(maps[i].second) + L" spots)" : std::wstring(L"  (map only)"))).c_str());
                    AppendMenuW(m, MF_POPUP, (UINT_PTR)sm, L"Show on map"); DeleteMenu(m, QM_SHOW, MF_BYCOMMAND); InsertMenuW(m, 0, MF_BYPOSITION | MF_STRING, QM_SHOW, L"Show on map (best map)"); }
                AppendMenuW(m, MF_STRING | (QuestViewActive() ? 0 : MF_GRAYED), QM_CLEAR, L"Clear map highlight\tEsc");
                AppendMenuW(m, MF_STRING | (one && QStatusIdx(g_qc[g_qTab].q[sel[0]].status) != 3 ? 0 : MF_GRAYED), QM_PIN, QuestPinOn(g_qTab, g_qc[g_qTab].q[sel[0]]) ? L"Unpin from map" : L"Mark on map");
                AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(m, MF_STRING | (one ? 0 : MF_GRAYED), QM_EDIT, L"Edit...\tEnter"); AppendMenuW(m, MF_STRING, QM_DONE, (std::wstring(QStatusIdx(g_qc[g_qTab].q[sel[0]].status) == 3 && one ? L"Reopen" : L"Mark complete") + L"\tCtrl+D").c_str()); AppendMenuW(m, MF_STRING, QM_DEL, L"Delete...\tDel");
                SetMenuDefaultItem(m, QM_SHOW, FALSE); POINT pt; GetCursorPos(&pt); PopupGuard _pg; MenuOwnerDraw(m); int cmd = TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0, h, nullptr); DestroyMenu(m);
                if (cmd == QM_SHOW) QToggleSelOnMap(); else if (cmd == QM_CLEAR) QuestViewEnd(L"quest manager menu", true); else if (cmd == QM_PIN) QuestPinSet(g_qTab, sel[0], !QuestPinOn(g_qTab, g_qc[g_qTab].q[sel[0]])); else if (cmd == QM_EDIT) QDoEdit(); else if (cmd == QM_DONE) QDoToggleDone(); else if (cmd == QM_DEL) QDoDelete();
                else if (cmd >= QM_MAP0 && cmd < QM_MAP0 + (int)maps.size()) QShowSelOnMap(maps[cmd - QM_MAP0].first);
                return 0; }
            if (nh->code == NM_CLICK) { int it = ((NMITEMACTIVATE*)l)->iItem; bool just = g_qSelJust; g_qSelJust = false;   // v0.5.1: click on the quest that is already selected = pick again -> toggle
                if (it >= 0 && !just && QFollow() && !g_qEditHwnd) { KillTimer(h, 77); SetTimer(h, 78, GetDoubleClickTime() + 20, nullptr); } return 0; }   // waits: a double-click (edit) cancels it
            if (nh->code == NM_DBLCLK) { KillTimer(h, 78); if (((NMITEMACTIVATE*)l)->iItem >= 0) { KillTimer(h, 77); QDoEdit(); } return 0; }
            if (nh->code == NM_RETURN) { QDoEdit(); return 0; }
            if (nh->code == LVN_KEYDOWN) { WORD vk = ((NMLVKEYDOWN*)l)->wVKey; if (vk == VK_DELETE) QDoDelete(); else if (vk == VK_F2) QDoEdit(); else if (vk == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) ListView_SetItemState(nh->hwndFrom, -1, LVIS_SELECTED, LVIS_SELECTED); return 0; }
            if (nh->code == LVN_COLUMNCLICK) { int c = ((NMLISTVIEW*)l)->iSubItem; if (c == g_qSortCol) g_qSortAsc = !g_qSortAsc; else { g_qSortCol = c; g_qSortAsc = true; } QRefreshList(); return 0; }
            if (nh->code == NM_CUSTOMDRAW) { NMLVCUSTOMDRAW* cd = (NMLVCUSTOMDRAW*)l;   // grey = done / locked, red = failed
                if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) { int i = (int)cd->nmcd.lItemlParam; if (i >= 0 && i < (int)g_qc[g_qTab].q.size()) { int s = QStatusIdx(g_qc[g_qTab].q[i].status);
                        if (s == 3) cd->clrText = RGB(110, 140, 110); else if (s == 4) cd->clrText = RGB(180, 40, 40); else if (s == 2) cd->clrText = RGB(130, 130, 130); } }
                return CDRF_DODEFAULT; } }
        if (nh->idFrom == QC_OBJS && nh->code == LVN_ITEMCHANGED && !g_qFill) { NMLISTVIEW* nv = (NMLISTVIEW*)l;   // objective ticked / unticked in the side panel -> saved at once
            if ((nv->uChanged & LVIF_STATE) && ((nv->uNewState ^ nv->uOldState) & LVIS_STATEIMAGEMASK) && (nv->uOldState & LVIS_STATEIMAGEMASK)) { auto sel = QSelected(); if (sel.empty()) return 0;
                Quest& q = g_qc[g_qTab].q[sel[0]]; int oi = nv->iItem; if (oi < 0 || oi >= (int)q.objs.size()) return 0; bool d = ((nv->uNewState & LVIS_STATEIMAGEMASK) >> 12) == 2;
                if (QuestRefreshBusy()) return 0;
                if (q.objs[oi].done != d) { q.objs[oi].done = d; q.updated = QNow(); QSave(g_qTab); Log(L"quests: objective %d of \"%ls\" -> %ls", oi + 1, q.name.c_str(), d ? L"done" : L"open"); PostMessageW(h, WM_APP + 51, 0, 0); } }
            return 0; }
        return 0; }
    case WM_TIMER: if (w == 78) { KillTimer(h, 78); if (!g_qEditHwnd) QToggleSelOnMap(); return 0; } if (w == 77) { KillTimer(h, 77); if (QFollow() && !g_qEditHwnd) QShowSelOnMap(); } return 0;
    case WM_APP + 51: { HWND lv = GetDlgItem(h, QC_LIST); for (int r = 0; r < ListView_GetItemCount(lv); r++) { LVITEMW it = {}; it.mask = LVIF_PARAM; it.iItem = r; ListView_GetItem(lv, &it);   // refresh the "x / y" column only
            if (it.lParam < 0 || it.lParam >= (LPARAM)g_qc[g_qTab].q.size()) continue; const Quest& q = g_qc[g_qTab].q[(int)it.lParam];
            std::wstring ob = q.objs.empty() ? L"-" : std::to_wstring(QDoneObjs(q)) + L" / " + std::to_wstring(q.objs.size()); ListView_SetItemText(lv, r, 4, (LPWSTR)ob.c_str()); }
        QStatusBar(); return 0; }
    case WM_COMMAND: { int id = LOWORD(w), code = HIWORD(w);
        if (id == QC_SEARCH) { if (code == EN_CHANGE) QRefreshList(); return 0; }
        if (id == QC_FSTATUS || id == QC_FTRADER || id == QC_FMAP) { if (code == CBN_SELCHANGE && !g_qFill) QRefreshList(); return 0; }
        if (id == IDOK) { if (GetFocus() == GetDlgItem(h, QC_LIST)) QDoEdit(); return 0; }
        if (id == IDCANCEL) { HWND se = GetDlgItem(h, QC_SEARCH); if (GetWindowTextLengthW(se)) SetWindowTextW(se, L""); else if (QuestViewActive()) QuestViewEnd(L"Esc in the quest manager", true); return 0; }
        if (id == QC_SHOWMAP) { QToggleSelOnMap(); return 0; }
        if (id == QC_CLEARMAP) { QuestViewEnd(L"Clear map button", true); return 0; }
        if (id == QC_CLEARPIN) { QuestPinClear(); QRefreshList(); return 0; }
        if (id == QC_FOLLOW) { bool on = QFollow(); IniSet(L"quests", L"follow_map", on ? L"1" : L"0"); return 0; }
        if (id == QC_ADD) QDoAdd(); else if (id == QC_EDIT) QDoEdit(); else if (id == QC_DEL) QDoDelete(); else if (id == QC_DONE) QDoToggleDone(); else if (id == QC_RESET) QDoReset(); else if (id == QC_CLEAR) QDoClear();
        else if (id == QC_LINES) MessageBoxW(h, QLinesSummary(g_qTab).c_str(), L"Mini Map Quest - Quest lines", MB_OK | MB_ICONINFORMATION);   // v0.6.0
        else if (id == QC_REFRESH) QuestRefreshStart();
        else if (id == QC_AUTOSYNC) QsSetOn(SendMessageW(GetDlgItem(h, QC_AUTOSYNC), BM_GETCHECK, 0, 0) == BST_CHECKED);   // questsync
        else if (id == QC_PASTLOGS) QsPastLogsOpen(h);
        else if (id == QC_FOLDER) { QMkDirs(QDataDir()); ShellExecuteW(h, L"open", QDataDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
        else if (id == QC_ONTOP) { bool on = SendMessageW(GetDlgItem(h, QC_ONTOP), BM_GETCHECK, 0, 0) == BST_CHECKED; SetWindowPos(h, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); IniSet(L"quests", L"on_top", on ? L"1" : L"0"); }
        return 0; }
    case WM_CLOSE: if (g_qEditHwnd) return 0; QSavePos(); DestroyWindow(h); return 0;
    case WM_APP + 70: QuestRefreshOnMsg(w, l); return 0;
    case WM_DESTROY: Log(L"quests: manager closed"); g_qHwnd = nullptr; return 0;
    }
    return DefWindowProcW(h, msg, w, l); }
// Called from the main message loop: keyboard navigation + shortcuts for the quest manager (nothing else is affected).
static bool QuestPreTranslate(MSG* m) {
    if (!g_qHwnd || !(m->hwnd == g_qHwnd || IsChild(g_qHwnd, m->hwnd))) return false;
    if (m->message == WM_KEYDOWN && (GetKeyState(VK_CONTROL) & 0x8000)) {
        if (m->wParam == 'F') { HWND se = GetDlgItem(g_qHwnd, QC_SEARCH); SetFocus(se); SendMessageW(se, EM_SETSEL, 0, -1); return true; }
        if (m->wParam == 'N') { QDoAdd(); return true; }
        if (m->wParam == 'D') { QDoToggleDone(); return true; }
        if (m->wParam == VK_TAB) { QSwitchTab((g_qTab + ((GetKeyState(VK_SHIFT) & 0x8000) ? 2 : 1)) % 3); return true; } }
    return IsDialogMessageW(g_qHwnd, m) != 0; }
// Open (or bring forward) the quest manager. tab -1 = the last used tab.
static void QuestOpen(int tab) {
    if (g_qHwnd) { if (IsIconic(g_qHwnd)) ShowWindow(g_qHwnd, SW_RESTORE); ShowWindow(g_qHwnd, SW_SHOW); SetForegroundWindow(g_qHwnd); if (tab >= 0) QSwitchTab(tab); return; }
    static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) { INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES | ICC_STANDARD_CLASSES}; InitCommonControlsEx(&ic);
        WNDCLASSW wc = {}; wc.lpfnWndProc = QProc; wc.hInstance = hi; wc.lpszClassName = L"MiniMapQuestQuestsWnd"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc); reg = true; }
    QEnsureLoaded();
    int x = (int)IniD(L"quests", L"x", -32000), y = (int)IniD(L"quests", L"y", -32000), w = (int)IniD(L"quests", L"w", 0), hh = (int)IniD(L"quests", L"h", 0);
    bool onScreen = x > -32000 && MonitorFromPoint(POINT{x + 60, y + 20}, MONITOR_DEFAULTTONULL) != nullptr;
    HMONITOR mon = onScreen ? MonitorFromPoint(POINT{x + 60, y + 20}, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    typedef HRESULT(WINAPI * GDFM)(HMONITOR, int, UINT*, UINT*); UINT dx = 96, dy = 96; if (HMODULE sh = LoadLibraryW(L"shcore.dll")) { if (auto f = (GDFM)GetProcAddress(sh, "GetDpiForMonitor")) f(mon, 0, &dx, &dy); } g_qDpi = (int)dx;
    MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(mon, &mi); RECT wa = mi.rcWork;
    if (w < QS(900) || hh < QS(480)) { w = std::min(QS(1180), (int)(wa.right - wa.left) - 40); hh = std::min(QS(720), (int)(wa.bottom - wa.top) - 40); }
    if (!onScreen) { x = wa.left + ((wa.right - wa.left) - w) / 2; y = wa.top + ((wa.bottom - wa.top) - hh) / 2; }
    QMakeFonts();
    HWND h = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_CONTROLPARENT, L"MiniMapQuestQuestsWnd", L"Mini Map Quest - Quests", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, w, hh, nullptr, nullptr, hi, nullptr);
    if (!h) { Log(L"quests: could not create the manager window (err %lu)", GetLastError()); return; }
    int d = (int)lround(96 * g_uiS_early); (void)QDpiOf(h); if (d != g_qDpi) { g_qDpi = d; QMakeFonts(); QSetFonts(h); QLayout(); }
    if (IniD(L"quests", L"on_top", 0) != 0) SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    int t = tab >= 0 ? tab : std::clamp((int)IniD(L"quests", L"tab", 0), 0, 2); ShowWindow(h, SW_SHOW); QSwitchTab(t); SetForegroundWindow(h); SetFocus(GetDlgItem(h, QC_LIST));
    Log(L"quests: manager opened (tab %ls, data %ls, backups %ls, dpi %d)", g_qc[t].label, QDataDir().c_str(), QBackupDir().c_str(), g_qDpi); }
static void QuestClose() { if (g_qHwnd) SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); }
static void QuestToggle() { if (g_qHwnd) QuestClose(); else QuestOpen(-1); }

// ---------------------------------------------------------------- self test: --quest-selftest <outdir>
// Drives the real manager + edit windows (fills fields, presses the buttons), checks the JSON on disk, reopens the manager
// to check loading, then deletes every entry it added and the backups those deletes produced. Results: <outdir>\quest_selftest.txt
static void QPump(int ms) { ULONGLONG end = GetTickCount64() + ms; MSG m;
    do { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { if (QuestPreTranslate(&m)) continue; TranslateMessage(&m); DispatchMessageW(&m); } Sleep(10); } while (GetTickCount64() < end); }
static bool QShot(HWND h, const std::wstring& path) {
    RECT r; GetWindowRect(h, &r); int w = r.right - r.left, hh = r.bottom - r.top; HDC sdc = GetDC(nullptr), dc = CreateCompatibleDC(sdc); HBITMAP bm = CreateCompatibleBitmap(sdc, w, hh); HGDIOBJ ob = SelectObject(dc, bm);
    BOOL ok = PrintWindow(h, dc, 2 /*PW_RENDERFULLCONTENT*/); SelectObject(dc, ob); bool saved = false;
    if (ok) { Bitmap b(bm, nullptr); UINT n = 0, sz = 0; GetImageEncodersSize(&n, &sz); std::vector<BYTE> buf(sz); ImageCodecInfo* ci = (ImageCodecInfo*)buf.data(); GetImageEncoders(n, sz, ci);
        for (UINT i = 0; i < n; i++) if (wcscmp(ci[i].MimeType, L"image/png") == 0) saved = b.Save(path.c_str(), &ci[i].Clsid, nullptr) == Ok; }
    DeleteObject(bm); DeleteDC(dc); ReleaseDC(nullptr, sdc); return saved; }
static bool QFileQuests(int c, JV& out) { out = JV(); std::string raw; if (!ReadAll(QFile(c), raw)) return false; JParser jp; return jp.parse(raw, out) && out.t == JV::OBJ; }
static const JV* QFindInFile(const JV& root, const std::wstring& name) { const JV* a = root.get("quests"); if (!a || a->t != JV::ARR) return nullptr; std::string n = QU8(name);
    for (auto& q : a->a) if (const JV* v = q.get("name")) if (v->s == n) return &q; return nullptr; }
static bool QObjDone(const JV* q, size_t i) { if (!q) return false; const JV* a = q->get("objectives"); if (!a || a->a.size() <= i) return false; const JV* d = a->a[i].get("done"); return d && d->b; }
static size_t QObjCount(const JV* q) { if (!q) return 0; const JV* a = q->get("objectives"); return a ? a->a.size() : 0; }
static int QListCount() { return ListView_GetItemCount(GetDlgItem(g_qHwnd, QC_LIST)); }
static bool QSelectByName(const std::wstring& name) { HWND lv = GetDlgItem(g_qHwnd, QC_LIST); ListView_SetItemState(lv, -1, 0, LVIS_SELECTED | LVIS_FOCUSED); bool f = false;
    for (int r = 0; r < ListView_GetItemCount(lv); r++) { LVITEMW it = {}; it.mask = LVIF_PARAM; it.iItem = r; ListView_GetItem(lv, &it); if (g_qc[g_qTab].q[(int)it.lParam].name == name) { ListView_SetItemState(lv, r, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); f = true; } }
    QPump(50); return f; }
static void QClick(HWND parent, int id) { SendMessageW(parent, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)GetDlgItem(parent, id)); }
static int QuestSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); g_qTest = true; std::vector<std::wstring> res; int fails = 0, checks = 0;
    {   // work on a copy of the data folder: the real quest files are never written by the test
        std::wstring real = QDataDir(), td = outdir + L"\\data", tb = outdir + L"\\backups"; QMkDirs(td); QMkDirs(tb); int n = 0;
        for (const wchar_t* pat : {L"\\quests_*.json", L"\\quest_locations_*.json"}) { WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW((real + pat).c_str(), &fd); if (fh == INVALID_HANDLE_VALUE) continue;
            do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && CopyFileW((real + L"\\" + fd.cFileName).c_str(), (td + L"\\" + fd.cFileName).c_str(), FALSE)) n++; } while (FindNextFileW(fh, &fd)); FindClose(fh); }
        g_qDataOverride = td; g_qBackupOverride = tb; for (int c = 0; c < 3; c++) { g_qc[c].loaded = false; g_qc[c].q.clear(); }
        res.push_back(L"INFO  test copy of " + std::to_wstring(n) + L" data file(s): " + real + L" -> " + td); }
    auto CHECK = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; res.push_back(std::wstring(ok ? L"PASS  " : L"FAIL  ") + what); Log(L"quest selftest %ls %ls", ok ? L"PASS" : L"FAIL", what.c_str()); };
    const std::wstring P = L"__MMQ_TEST__ ";
    Log(L"---- quest selftest start (data %ls, backups %ls)", QDataDir().c_str(), QBackupDir().c_str());
    QEnsureLoaded(); size_t pre[3]; for (int c = 0; c < 3; c++) { pre[c] = g_qc[c].q.size(); CHECK(g_qc[c].err.empty(), std::wstring(L"load ") + g_qc[c].label + L" (" + std::to_wstring(pre[c]) + L" existing quests)"); }
    QuestOpen(0); QPump(400); CHECK(g_qHwnd && IsWindow(g_qHwnd), L"quest manager window created");
    if (g_qHwnd) { wchar_t sb[512] = {0}; GetWindowTextW(GetDlgItem(g_qHwnd, QC_SB), sb, 512); std::wstring st = sb, low = Lower(st);
      bool leak = low.find(L"\\users\\") != std::wstring::npos || (st.size() >= 2 && iswalpha(st[0]) && st[1] == L':') || st.find(L":\\") != std::wstring::npos;
      CHECK(!leak && low.find(L"quests_") != std::wstring::npos, L"quest status bar shows a relative quest file, no drive letter or user folder: " + st); }
    { std::wstring shown = QPathShow(L"C:\\Users\\<you>\\MiniMapQuest\\data\\quests\\quests_pvp_season.json");
      CHECK(shown == L"data\\quests\\quests_pvp_season.json", L"status path trim keeps data\\quests\\quests_pvp_season.json"); }
    if (g_qHwnd) {
    { HWND tab = GetDlgItem(g_qHwnd, QC_TAB); CHECK(TabCtrl_GetItemCount(tab) == 3, L"exactly 3 tabs");
      for (int c = 0; c < 3; c++) { wchar_t b[128] = {0}; TCITEMW ti = {}; ti.mask = TCIF_TEXT; ti.pszText = b; ti.cchTextMax = 128; TabCtrl_GetItem(tab, c, &ti);
          CHECK(wcsncmp(b, g_qc[c].label, wcslen(g_qc[c].label)) == 0 && b[wcslen(g_qc[c].label)] == L' ', L"tab " + std::to_wstring(c + 1) + L" = '" + b + L"'"); } }
    for (int c = 0; c < 3; c++) {   // ---- add two quests per tab through the edit window
        QSwitchTab(c); QPump(50); std::wstring L = g_qc[c].label;
        g_qEditHook = [&, c, L](HWND d) { SetWindowTextW(GetDlgItem(d, QE_NAME), (P + L + L" quest 1").c_str()); SetWindowTextW(GetDlgItem(d, QE_TRADER), L"Prapor"); SetWindowTextW(GetDlgItem(d, QE_MAP), L"Customs");
            SendMessageW(GetDlgItem(d, QE_STATUS), CB_SETCURSEL, 0, 0);
            const wchar_t* ob[3] = {L"Find the \u00fcber stash (unicode test \u2713)", L"Kill 5 Scavs \"quoted\" \\ backslash", L"Survive and extract"};
            for (auto* o : ob) { SetWindowTextW(GetDlgItem(d, QE_OBJTXT), o); QClick(d, QE_OADD); }
            ListView_SetCheckState(GetDlgItem(d, QE_OBJS), 1, TRUE);
            SetWindowTextW(GetDlgItem(d, QE_NOTES), (L"note for " + L + L"\r\nsecond line").c_str());
            if (c == 0) { QPump(200); QShot(d, outdir + L"\\edit_window.png"); }
            QClick(d, QE_SAVE); };
        QClick(g_qHwnd, QC_ADD);
        g_qEditHook = [&, L](HWND d) { SetWindowTextW(GetDlgItem(d, QE_NAME), (P + L + L" quest 2").c_str()); SetWindowTextW(GetDlgItem(d, QE_TRADER), L"Therapist"); SetWindowTextW(GetDlgItem(d, QE_MAP), L"Woods");
            SendMessageW(GetDlgItem(d, QE_STATUS), CB_SETCURSEL, 1, 0); SetWindowTextW(GetDlgItem(d, QE_OBJTXT), L"Hand over 2 salewa"); QClick(d, QE_SAVE); };   // typed but not added: Save keeps it
        QClick(g_qHwnd, QC_ADD); g_qEditHook = nullptr; QPump(50);
        CHECK(QListCount() == (int)pre[c] + 2, L + L": list shows the 2 new quests (" + std::to_wstring(QListCount()) + L" rows)");
        JV root; bool rd = QFileQuests(c, root); CHECK(rd, L + L": " + g_qc[c].file + L" written, valid JSON");
        if (rd) { const JV* q1 = QFindInFile(root, P + L + L" quest 1"); const JV* q2 = QFindInFile(root, P + L + L" quest 2");
            const JV* cat = root.get("category"); CHECK(cat && QW(cat->s) == g_qc[c].key, L + L": file category = " + g_qc[c].key);
            bool f1 = q1 && JS(*q1, "trader") == L"Prapor" && JS(*q1, "map") == L"Customs" && JS(*q1, "status") == L"active" && JS(*q1, "notes") == L"note for " + L + L"\nsecond line" && JS(*q1, "source") == L"manual";
            const JV* oa = q1 ? q1->get("objectives") : nullptr;
            bool fo = QObjCount(q1) == 3 && !QObjDone(q1, 0) && QObjDone(q1, 1) && !QObjDone(q1, 2) && JS(oa->a[0], "text") == L"Find the \u00fcber stash (unicode test \u2713)" && JS(oa->a[1], "text") == L"Kill 5 Scavs \"quoted\" \\ backslash";
            CHECK(f1, L + L": quest 1 fields saved (name, trader, map, status, notes)"); CHECK(fo, L + L": quest 1 objectives saved with tick states (3, #2 ticked; unicode/quotes intact)");
            CHECK(q2 && JS(*q2, "status") == L"available" && QObjCount(q2) == 1, L + L": quest 2 saved (status Available, typed objective kept)"); }
    }
    {   bool iso = true; for (int c = 0; c < 3; c++) { JV r; if (!QFileQuests(c, r)) { iso = false; continue; } for (int o = 0; o < 3; o++) if (o != c && QFindInFile(r, P + g_qc[o].label + L" quest 1")) iso = false; }
        CHECK(iso, L"categories are separate files (no cross-tab entries)"); }
    {   // ---- edit, objective tick from the side panel, mark complete, search / filter
        QSwitchTab(1); std::wstring n1 = P + L"PvP quest 1"; CHECK(QSelectByName(n1), L"PvP: select quest 1");
        g_qEditHook = [&](HWND d) { SetWindowTextW(GetDlgItem(d, QE_NOTES), L"edited note"); SetWindowTextW(GetDlgItem(d, QE_OBJTXT), L"Objective 4 added on edit"); QClick(d, QE_OADD); QClick(d, QE_SAVE); };
        QClick(g_qHwnd, QC_EDIT); g_qEditHook = nullptr; QPump(50);
        JV r; QFileQuests(1, r); const JV* q = QFindInFile(r, n1); CHECK(q && JS(*q, "notes") == L"edited note" && QObjCount(q) == 4, L"PvP: Edit saved (notes changed, 4th objective added)");
        QSelectByName(n1); ListView_SetCheckState(GetDlgItem(g_qHwnd, QC_OBJS), 0, TRUE); QPump(100);
        QFileQuests(1, r); q = QFindInFile(r, n1); CHECK(QObjDone(q, 0), L"PvP: objective ticked in the side panel is saved immediately");
        QSwitchTab(0); std::wstring n2 = P + L"PvE quest 2"; QSelectByName(n2); QClick(g_qHwnd, QC_DONE); QPump(50);
        QFileQuests(0, r); q = QFindInFile(r, n2); CHECK(q && JS(*q, "status") == L"done" && !JS(*q, "completed").empty() && QObjDone(q, 0), L"PvE: Mark complete -> status done, completed time set, objectives ticked");
        QSelectByName(n2); QClick(g_qHwnd, QC_DONE); QPump(50); QFileQuests(0, r); q = QFindInFile(r, n2); CHECK(q && JS(*q, "status") == L"active" && JS(*q, "completed").empty(), L"PvE: Reopen -> status active again");
        QSelectByName(n2); QClick(g_qHwnd, QC_DONE); QPump(50);
        HWND se = GetDlgItem(g_qHwnd, QC_SEARCH); SetWindowTextW(se, L"__mmq_test__ quest 2"); QPump(50); CHECK(QListCount() == 1, L"PvE: search '__mmq_test__ quest 2' -> 1 row");
        SetWindowTextW(se, L"__mmq_test__ salewa"); QPump(50); CHECK(QListCount() == 1, L"PvE: search by objective text '__mmq_test__ salewa' -> 1 row");
        SetWindowTextW(se, L"nothing-matches-this"); QPump(50); CHECK(QListCount() == 0, L"PvE: search with no match -> 0 rows");
        SetWindowTextW(se, L""); QPump(30); SendMessageW(GetDlgItem(g_qHwnd, QC_FSTATUS), CB_SETCURSEL, 1, 0); QRefreshList(); CHECK(QListCount() == (int)pre[0] + 1, L"PvE: filter 'Open' hides the completed quest");
        SendMessageW(GetDlgItem(g_qHwnd, QC_FSTATUS), CB_SETCURSEL, 5, 0); QRefreshList(); CHECK(QListCount() == 1, L"PvE: filter 'Done' -> 1 row");
        SendMessageW(GetDlgItem(g_qHwnd, QC_FSTATUS), CB_SETCURSEL, 0, 0); QRefreshFilters(); HWND ft = GetDlgItem(g_qHwnd, QC_FTRADER); int ti = (int)SendMessageW(ft, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)L"Therapist");
        SendMessageW(ft, CB_SETCURSEL, ti, 0); QRefreshList(); CHECK(ti > 0 && QListCount() >= 1, L"PvE: trader filter 'Therapist'"); SendMessageW(ft, CB_SETCURSEL, 0, 0);
        HWND fm = GetDlgItem(g_qHwnd, QC_FMAP); int mi = (int)SendMessageW(fm, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)L"Customs"); SendMessageW(fm, CB_SETCURSEL, mi, 0); QRefreshList();
        CHECK(mi > 0 && QListCount() >= 1, L"PvE: map filter 'Customs'"); SendMessageW(fm, CB_SETCURSEL, 0, 0); QRefreshList(); }
    {   // ---- quest -> map jump (part_qview): needs the real quests copied above
        auto ck = [&](bool ok, const std::wstring& what) { CHECK(ok, what); }; int r = QuestMapSelfTest(outdir, ck); (void)r; }
    {   // ---- reload from disk: close the window, forget everything, reopen
        SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); QPump(100); CHECK(g_qHwnd == nullptr, L"manager window closed");
        for (int c = 0; c < 3; c++) { g_qc[c].loaded = false; g_qc[c].q.clear(); } QuestOpen(0); QPump(400); CHECK(g_qHwnd != nullptr, L"manager reopened (all data reloaded from disk)");
        for (int c = 0; g_qHwnd && c < 3; c++) { QSwitchTab(c); QPump(150); std::wstring L = g_qc[c].label; Quest* q1 = nullptr; for (auto& q : g_qc[c].q) if (q.name == P + L + L" quest 1") q1 = &q;
            CHECK(QListCount() == (int)pre[c] + 2 && q1 && q1->objs.size() == (c == 1 ? 4u : 3u) && q1->objs[1].done && q1->trader == L"Prapor", L + L": reloaded both quests with objectives and ticks");
            QSelectByName(P + L + L" quest 1"); QPump(250); CHECK(QShot(g_qHwnd, outdir + L"\\quests_" + g_qc[c].key + L".png"), L + L": screenshot quests_" + g_qc[c].key + L".png"); } }
    if (g_qHwnd) {   // ---- delete (backup first) in every tab
        for (int c = 0; c < 3; c++) { QSwitchTab(c); std::wstring L = g_qc[c].label; HWND lv = GetDlgItem(g_qHwnd, QC_LIST); ListView_SetItemState(lv, -1, 0, LVIS_SELECTED);
            for (int r = 0; r < QListCount(); r++) { LVITEMW it = {}; it.mask = LVIF_PARAM; it.iItem = r; ListView_GetItem(lv, &it); if (g_qc[c].q[(int)it.lParam].name.rfind(P, 0) == 0) ListView_SetItemState(lv, r, LVIS_SELECTED, LVIS_SELECTED); }
            size_t nb = g_qBackupsMade.size(); QClick(g_qHwnd, QC_DEL); QPump(50);
            bool bk = g_qBackupsMade.size() == nb + 1; std::string raw; bool bkHas = bk && ReadAll(g_qBackupsMade.back(), raw) && raw.find(QU8(P + L + L" quest 1")) != std::string::npos;
            CHECK(bkHas, L + L": backup written before delete, contains the entries (" + (bk ? g_qBackupsMade.back() : std::wstring(L"none")) + L")");
            JV r; QFileQuests(c, r); CHECK(QListCount() == (int)pre[c] && !QFindInFile(r, P + L + L" quest 1") && !QFindInFile(r, P + L + L" quest 2"), L + L": Delete removed the test quests (file + list)"); }
        for (int c = 0; c < 3; c++) {   // ---- clear tab (only where the tab had no real entries before the test)
            if (pre[c] != 0) { res.push_back(std::wstring(L"SKIP  clear test on ") + g_qc[c].label + L" (tab has real entries)"); continue; }
            QSwitchTab(c); g_qEditHook = [&](HWND d) { SetWindowTextW(GetDlgItem(d, QE_NAME), (P + L"clear me").c_str()); QClick(d, QE_SAVE); }; QClick(g_qHwnd, QC_ADD); g_qEditHook = nullptr;
            if (!g_qc[c].q.empty()) { QObj ob; ob.id = L"o1"; ob.text = L"Obj A"; ob.done = true; ob.extra = JV::Obj(); g_qc[c].q[0].objs.push_back(ob); g_qc[c].q[0].status = L"done"; g_qc[c].q[0].completed = QNow(); g_qc[c].q[0].extra.set("autosyncOverride", JV::Bool(true)); QSave(c); }
            size_t nbR = g_qBackupsMade.size(); QClick(g_qHwnd, QC_RESET); QPump(50);
            bool resetOk = g_qBackupsMade.size() == nbR + 1 && g_qc[c].q.size() == 1 && g_qc[c].q[0].status == L"active" && g_qc[c].q[0].completed.empty() && !g_qc[c].q[0].objs.empty() && !g_qc[c].q[0].objs[0].done && g_qc[c].q[0].extra.get("autosyncOverride") == nullptr;
            CHECK(resetOk, std::wstring(g_qc[c].label) + L": Reset progress -> backup written first, quest kept, status active, objectives unchecked, override cleared");
            size_t nb = g_qBackupsMade.size(); QClick(g_qHwnd, QC_CLEAR); QPump(50); JV r; QFileQuests(c, r); const JV* a = r.get("quests");
            CHECK(g_qBackupsMade.size() == nb + 1 && a && a->a.empty() && QListCount() == 0, std::wstring(g_qc[c].label) + L": Clear tab -> backup written first, tab empty"); }
        SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); QPump(100); }
    }
    {   // ---- final state + remove the backups this test produced (they only hold test entries)
        bool clean = true; for (int c = 0; c < 3; c++) { JV r; if (QFileQuests(c, r)) { const JV* a = r.get("quests"); if (!a || a->a.size() != pre[c]) clean = false; else for (auto& q : a->a) if (JS(q, "name").rfind(P, 0) == 0) clean = false; } }
        CHECK(clean, L"final: no test entries left, every tab back to its original count");
        int rm = 0; for (auto& b : g_qBackupsMade) if (DeleteFileW(b.c_str())) rm++; res.push_back(L"INFO  removed " + std::to_wstring(rm) + L" test backup file(s) from " + QBackupDir());
        res.push_back(L"INFO  data folder: " + QDataDir()); }
    { FILE* f = _wfopen((outdir + L"\\quest_selftest.txt").c_str(), L"w, ccs=UTF-8");
      if (f) { fwprintf(f, L"Mini Map Quest - quest manager self test  %ls\n%d checks, %d failed\n\n", QNow().c_str(), checks, fails); for (auto& s : res) fwprintf(f, L"%ls\n", s.c_str()); fclose(f); } }
    Log(L"---- quest selftest end: %d checks, %d failed", checks, fails); g_qTest = false; return fails ? 2 : 0; }

// ================================================================ TEMPORARY Season 2 quests (0.9.2) -- BEGIN
// tarkov.dev has no Season 2 tasks yet (checked 2026-12-26). These 10 quests were compiled from the wiki and community guides.
// They are built into the exe (no data file), added in memory when a tab is loaded, and marked with ids "temp_s2_...".
//   - UNTAR Control line (Peacekeeper, PvP Season only): PvP Seasonal tab.
//   - The Guiding Hand line (Jaeger, all modes): PvE, PvP and PvP Seasonal tabs.
// Deduplication: a temporary quest is skipped when the tab already has a quest that is not temporary with the same normalized name
// (lower case, "[UNTAR Control]" tag removed, punctuation ignored), so "Peace Begins with Me" matches "[UNTAR Control] Peace Begins with Me".
// Update quests links a temporary quest to the official tarkov.dev task by the same normalized name (QRFindManual), keeping its progress.
// A temporary quest deleted by the user is remembered in the tab file (root key "tempS2Removed") and is not added again.
// TO REMOVE LATER: delete this block (BEGIN..END), the TempS2* declarations above QLoad, the two TempS2Apply calls in QLoad,
// the TempS2RememberRemoved calls in QDoDelete / QDoClear, the TempS2IsTemp test in QRFindManual, the TempS2Dedup call in QRApply,
// and the TempS2Locs call in QLTaskOf (part_qview.cpp).
struct TempS2Loc { const wchar_t* map; double x, y, z; const wchar_t* label; };
struct TempS2Obj { const wchar_t* text; TempS2Loc loc; bool hasLoc; };
struct TempS2Quest { const wchar_t* id; const wchar_t* name; const wchar_t* trader; const wchar_t* map; bool seasonOnly; const wchar_t* notes; std::vector<TempS2Obj> objs; };
static const std::vector<TempS2Quest>& TempS2List() {
    static const std::vector<TempS2Quest> L = {
    {L"temp_s2_untar_control", L"[UNTAR Control]", L"Peacekeeper", L"Any", true,
     L"Temporary Season 2 quest (compiled from the wiki / community guides; tarkov.dev has not published it yet). Intro step of the UNTAR Control line (PvP Season). Objectives are not published yet. Leads to [UNTAR Control] Peace Begins with Me and [UNTAR Control] Reshaping the Market.",
     {{L"Objectives not published yet.", {}, false}}},
    {L"temp_s2_peace_begins_with_me", L"[UNTAR Control] Peace Begins with Me", L"Peacekeeper", L"Any", true,
     L"Temporary Season 2 quest (compiled from the wiki / community guides; tarkov.dev has not published it yet). Previous: [UNTAR Control]. Reward: 8,000 XP, 150 EUR, Colt M4A1, 3 STANAG 30-round magazines, 120 M855.",
     {{L"Kill 5 Scavs on any Season maps. Do not touch UNTAR, otherwise the quest will be reset or failed.", {}, false}}},
    {L"temp_s2_lay_the_cable", L"Lay the Cable [UNTAR Control]", L"Peacekeeper", L"Any", true,
     L"Temporary Season 2 quest (compiled from the wiki / community guides; tarkov.dev has not published it yet). Maps: Customs, Interchange. No coordinates published. English community guides: bring any Electronics or Provisions; Russian community guides: Electronics or batteries. Killing UNTAR resets it. Reward: 13,000 XP, 750 EUR, 2 Dan Jackiel whiskey, 2 Salewa.",
     {{L"Plant Electronics or Provisions at the UN observation post on Customs (two planting locations listed at the UN observation post).", {}, false},
      {L"Plant at the UNTAR checkpoint on Interchange, on the tables under the tent.", {}, false}}},
    {L"temp_s2_reshaping_the_market", L"[UNTAR Control] Reshaping the Market", L"Peacekeeper", L"Any", true,
     L"Temporary Season 2 quest (compiled from the wiki / community guides; tarkov.dev has not published it yet). Global task (Peace Market): the Flea Market opens for everyone after it is completed. Previous: [UNTAR Control].",
     {{L"Global task for all players: find and hand over fuel cans to unlock the Flea Market.", {}, false}}},
    {L"temp_s2_guiding_hand_failed_retreat", L"The Guiding Hand - Failed Retreat", L"Jaeger", L"Reserve", false,
     L"Temporary Season 2 quest (compiled from the wiki / community guides; tarkov.dev has not published it yet). Jaeger LL2, after contacting the port garrison on the intercom during the Tour story chapter. All three spots are in the north-west of Reserve near the armored train / depot. Map spots are approximate (transit point / barracks doors, not the quest zones). Reward: 28,000 XP, 275,000 RUB, 2 CMS. Next: The Guiding Hand - Trails.",
     {{L"Investigate the Woods transit area on Reserve", {L"reserve", 215.99, -6.34, -202.36, L"Woods transit area (approx.)"}, true},
      {L"Investigate the first guard barracks on Reserve", {L"reserve", 194.76, -5.8, -203.55, L"First guard barracks, RB-AO door (approx.)"}, true},
      {L"Investigate the second guard barracks on Reserve", {L"reserve", 189.65, -5.8, -224.79, L"Second guard barracks, RB-VO door (approx.)"}, true}}},
    {L"temp_s2_guiding_hand_trails", L"The Guiding Hand - Trails", L"Jaeger", L"Any", false,
     L"Temporary Season 2 quest (compiled from the wiki / community guides; tarkov.dev has not published it yet). Maps: Lighthouse, Woods, Customs. Pick up each note and read it for the objective to count. Map spots are approximate (the transit points; the bodies are near them). Reward: 28,000 XP, 275,000 RUB, 3 Aquamari, 2 water filters.",
     {{L"Find traces of Povodyr (Note about a mark) at the transition areas between Lighthouse and Shoreline", {L"lighthouse", -338.35, 17.54, -165.53, L"Lighthouse -> Shoreline transit (approx.)"}, true},
      {L"Find traces of Povodyr (Note about the blind ones) at the transition areas between Lighthouse and Woods", {L"woods", 496.04, -16.73, 348.29, L"Woods -> Lighthouse transit (approx.)"}, true},
      {L"Find traces of Povodyr (Note about a path in the night) at the transition areas between Customs and Reserve", {L"customs", 650.64, 1.59, 124.94, L"Customs -> Reserve transit (approx.)"}, true}}},
    {L"temp_s2_guiding_hand_the_mark", L"The Guiding Hand - The Mark", L"Jaeger", L"Any", false,
     L"Temporary Season 2 quest (compiled from community guides; tarkov.dev has not published it yet). Maps: Lighthouse, Reserve, Shoreline. The Killer's knife is bartered from Jaeger for a 6Kh5 bayonet + 2 dogtags. No coordinates published.",
     {{L"Plant a Killer's knife on Lighthouse: on the rocks up from the blue chalet (lower of the two, closest to the water treatment plant), at a set of sandbags.", {}, false},
      {L"Plant a Killer's knife on Reserve: behind the radar building (dome), near the cliff descent / Red Rebel extract, at a small container.", {}, false},
      {L"Plant a Killer's knife on Shoreline: behind the resort at the admin end, follow the river down toward the extract, at a spruce tree.", {}, false}}},
    {L"temp_s2_guiding_hand_blind_ones", L"The Guiding Hand - Blind Ones", L"Jaeger", L"Any", false,
     L"Temporary Season 2 quest (compiled from community guides; tarkov.dev has not published it yet). Maps: Woods, Lighthouse, Reserve.",
     {{L"Kill 2 PMCs in one of three locations (Woods, Lighthouse, Reserve) without dying.", {}, false}}},
    {L"temp_s2_guiding_hand_master_of_the_dark", L"The Guiding Hand - Master of The Dark", L"Jaeger", L"Any", false,
     L"Temporary Season 2 quest (compiled from community guides; tarkov.dev has not published it yet). Maps: Woods, Lighthouse, Customs, Interchange. English community guides: any 3 targets; Russian community guides: 3 targets on each of those maps.",
     {{L"Eliminate targets between 22:00 and 06:00 on Woods, Lighthouse, Customs and Interchange.", {}, false}}},
    {L"temp_s2_guiding_hand_in_beasts_skin", L"The Guiding Hand - In Beast's Skin", L"Jaeger", L"Any", false,
     L"Temporary Season 2 quest (compiled from community guides; tarkov.dev has not published it yet). No specific objectives published.",
     {{L"Complete the tasks that opened after completing The Guiding Hand - Trails.", {}, false}}},
    };
    return L; }
static bool TempS2IsTemp(const Quest& q) { return q.id.rfind(L"temp_s2_", 0) == 0 && (q.taskId.empty() || q.taskId.rfind(L"temp_s2_", 0) == 0); }
static bool TempS2InTab(const TempS2Quest& t, int c) { return !t.seasonOnly || c == 2; }
// normalized quest name: lower case, the "[UNTAR Control]" tag removed, punctuation -> space, spaces collapsed
static std::wstring TempS2NormName(const std::wstring& name) {
    std::wstring s = Lower(name), out;
    for (size_t i = 0; i < s.size();) { size_t a = s.find(L'[', i); if (a == std::wstring::npos) { out += s.substr(i); break; }
        size_t b = s.find(L']', a); if (b == std::wstring::npos) { out += s.substr(i); break; }
        std::wstring tag = s.substr(a + 1, b - a - 1); while (!tag.empty() && tag.front() == L' ') tag.erase(tag.begin()); while (!tag.empty() && tag.back() == L' ') tag.pop_back();
        out += s.substr(i, a - i); if (tag != L"untar control") out += s.substr(a, b - a + 1); else out += L' '; i = b + 1; }
    std::wstring r; bool sp = true;
    for (wchar_t ch : out) { bool alnum = iswalnum(ch) != 0; if (alnum) { r += ch; sp = false; } else if (!sp) { r += L' '; sp = true; } }
    while (!r.empty() && r.back() == L' ') r.pop_back();
    if (r.empty()) { std::wstring l = Lower(QTrim(name)); if (l.find(L"untar control") != std::wstring::npos) return L"untar control"; }
    return r; }
static bool TempS2Removed(int c, const std::wstring& id) { const JV* a = g_qc[c].extra.t == JV::OBJ ? g_qc[c].extra.get("tempS2Removed") : nullptr;
    if (a && a->t == JV::ARR) for (auto& v : a->a) if (v.t == JV::STR && QW(v.s) == id) return true; return false; }
static void TempS2RememberRemoved(int c, const std::vector<std::wstring>& ids) {
    QCat& k = g_qc[c]; if (k.extra.t != JV::OBJ) k.extra = JV::Obj();
    for (auto& id : ids) { if (id.rfind(L"temp_s2_", 0) != 0 || TempS2Removed(c, id)) continue;
        const JV* a = k.extra.get("tempS2Removed"); JV arr = a && a->t == JV::ARR ? *a : JV::Arr(); arr.a.push_back(JV::Str(QU8(id))); k.extra.set("tempS2Removed", arr);
        Log(L"quests: temporary Season 2 quest %ls removed by the user (%ls); it will not be added again", id.c_str(), k.label); } }
// drop temporary quests when an official / other quest with the same normalized name is in the tab. Returns how many were dropped.
static int TempS2Dedup(int c) {
    auto& Q = g_qc[c].q; std::set<std::wstring> official;
    { std::map<std::wstring,int> cnt; for (auto& q : Q) if (!TempS2IsTemp(q)) cnt[TempS2NormName(q.name)]++;
      for (auto& kv : cnt) if (kv.second == 1) official.insert(kv.first); }   // v0.9.6: duplicate official names are ambiguous, so they never match a temporary quest
    int dropped = 0; std::set<std::wstring> seenTemp;
    for (size_t i = 0; i < Q.size();) { bool drop = false;
        if (TempS2IsTemp(Q[i])) { std::wstring n = TempS2NormName(Q[i].name); if (official.count(n) || !seenTemp.insert(Q[i].id).second) drop = true; }
        if (drop) { Log(L"quests: temporary Season 2 quest \"%ls\" skipped in %ls (same quest already present)", Q[i].name.c_str(), g_qc[c].label); Q.erase(Q.begin() + i); dropped++; } else i++; }
    return dropped; }
static void TempS2Apply(int c) {
    if (c < 0 || c > 2) return; auto& Q = g_qc[c].q;
    TempS2Dedup(c);
    for (auto& t : TempS2List()) { if (!TempS2InTab(t, c) || TempS2Removed(c, t.id)) continue;
        bool have = false; for (auto& q : Q) if (q.id == t.id) have = true; if (have) continue;
        std::wstring n = TempS2NormName(t.name); int same = 0; for (auto& q : Q) if (!TempS2IsTemp(q) && TempS2NormName(q.name) == n) same++; bool dup = same == 1;   // v0.9.6
        if (dup) continue;
        Quest q; q.id = t.id; q.taskId = t.id;   // taskId = temp id: only used to find the built-in approximate spots; Update quests treats it as a hand-entered quest
        q.source = L"temp_s2"; q.name = t.name; q.trader = t.trader; q.map = t.map; q.status = L"available"; q.notes = t.notes; q.created = L"2026-12-26T00:00:00-05:00"; q.extra = JV::Obj();
        q.extra.set("temporary", JV::Bool(true)); q.extra.set("season2", JV::Bool(true));
        int k = 0; for (auto& o : t.objs) { QObj ob; ob.id = std::wstring(t.id) + L"_o" + std::to_wstring(++k); ob.text = o.text; ob.extra = JV::Obj(); q.objs.push_back(ob); }
        Q.push_back(std::move(q)); }
}
// ================================================================ TEMPORARY Season 2 quests (0.9.2) -- END
