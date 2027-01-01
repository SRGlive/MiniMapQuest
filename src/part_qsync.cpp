// ================================================================ Mini Map Quest: quest auto-sync from the EFT game logs (0.7.7 questsync, private test build)
// Read only. MMQ opens the game's own log files with GENERIC_READ and full sharing (the game keeps them open) and never writes,
// moves or deletes anything in the Logs folder. No process access, no input. Format (checked against real logs):
//   <Logs>\log_<date>_<time>_<version>\<date>_<version> push-notifications_000.log
//     "YYYY-MM-DD HH:MM:SS.mmm|<ver>|Info|push-notifications|Got notification | ChatMessageReceived" then a JSON block ending with a line "}".
//     message.type: 10 = quest started, 11 = failed, 12 = finished. message.templateId: "<24-hex quest id> <text key>" -> first token = tarkov.dev task id.
//   ... application_000.log: "Session mode: Pve | Regular | PvpSeason" and "...Profile ProfileId:<id> AccountId:<n>" -> which quest tab.
// Rules: only finishing (12) adds Done; failed (11) sets Failed unless Done; started (10) is only logged. A quest reopened by hand gets
// "autosyncOverride": true and is never re-marked. Ids not in the tab's quest list (dailies / weeklies) are skipped and logged.
// Live: the 4 s log poll (timer 2) reads new bytes of the newest session folder; offsets per push-notifications file are kept in
// <data>\quests\autosync_state.txt so nothing is applied twice. Read past logs: scan all folders, group by mode + profile, preview, back up, apply.

struct QsApp { std::string ts; int kind = 0; std::string val, acct; };            // kind 0 = session mode, 1 = profile
struct QsRaw { std::string ts; int type = 0; std::string tid; };
struct QsEv { std::string ts; int type = 0; std::string tid; int tab = -1; std::string prof; int folder = -1; };
struct QsStats { int events = 0, done = 0, already = 0, over = 0, unknown = 0, failed = 0, started = 0, nomode = 0; std::vector<std::wstring> doneNames; std::set<std::string> unknownIds; int inferred = 0, infAlready = 0, infSkip = 0, infExcl = 0; std::vector<std::wstring> infNames, infSkipNames, infExclNames; int infChain = 0, infFurthest = 0; std::vector<std::wstring> fdNames, fdAnchors; };

static std::map<std::wstring, unsigned long long> g_qsOff;     // "<folder>\<file>" -> bytes of push-notifications already applied
static bool g_qsStateLoaded = false; static std::wstring g_qsCurFolder, g_qsStateOverride;
static std::map<std::wstring, std::vector<QsApp>> g_qsApp; static std::map<std::wstring, unsigned long long> g_qsAppOff;   // per folder (memory only; re-read from 0 after a restart)
static std::map<std::string, int> g_qsProfTab;                 // profile id -> tab, learned from the app logs
static int g_qsLastTickEvents = 0; static bool g_qsPastOpen = false; static std::wstring g_qsLogsOverride;
static std::function<void(HWND)> g_qsPastHook;                 // self test only

static bool QsOn() { return IniD(L"quests", L"autosync", 1) != 0; }
static void QsSetOn(bool on) { IniSet(L"quests", L"autosync", on ? L"1" : L"0"); Log(L"quest auto-sync: %ls", on ? L"on" : L"off");
    if (g_qHwnd) SendMessageW(GetDlgItem(g_qHwnd, QC_AUTOSYNC), BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
static int QsModeTab(const std::string& m) { std::string s; for (char c : m) s += (char)tolower((unsigned char)c);
    if (s == "pve") return 0; if (s == "regular" || s == "pvp") return 1; if (s == "pvpseason" || s == "seasonal" || s == "szn") return 2; return -1; }
static bool QsIsHeader(const char* p, size_t n) { return n >= 24 && isdigit((unsigned char)p[0]) && isdigit((unsigned char)p[3]) && p[4] == '-' && p[7] == '-' && p[10] == ' ' && p[13] == ':' && p[16] == ':'; }
static bool QsHex24(const std::string& s) { if (s.size() != 24) return false; for (unsigned char c : s) if (!isxdigit(c)) return false; return true; }
static std::wstring QsLogsDir() { if (!g_qsLogsOverride.empty()) return g_qsLogsOverride; if (g_logsDir.empty() || !DirExists(g_logsDir)) g_logsDir = FindLogsDir(); return g_logsDir; }
static std::wstring QsStateFile() { return g_qsStateOverride.empty() ? QDataDir() + L"\\autosync_state.txt" : g_qsStateOverride; }

// Read bytes [off, end) of a file the game may be writing. Read only, shares read / write / delete with the writer.
static bool QsReadFrom(const std::wstring& p, unsigned long long off, std::string& out, unsigned long long& size) {
    out.clear(); size = 0; HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false; LARGE_INTEGER sz; if (!GetFileSizeEx(h, &sz)) { CloseHandle(h); return false; } size = (unsigned long long)sz.QuadPart;
    if (off >= size) { CloseHandle(h); return true; } unsigned long long want = std::min<unsigned long long>(size - off, 64ull << 20);
    LARGE_INTEGER o; o.QuadPart = (LONGLONG)off; SetFilePointerEx(h, o, nullptr, FILE_BEGIN); out.resize((size_t)want); size_t got = 0;
    while (got < want) { DWORD n = 0; if (!ReadFile(h, &out[got], (DWORD)std::min<unsigned long long>(want - got, 1u << 20), &n, nullptr) || !n) break; got += n; }
    out.resize(got); CloseHandle(h); return true; }

// Own parser for the push-notifications text. Only complete records are taken; *consumed = bytes of whole records (the rest waits for the game).
static void QsParsePush(const std::string& s, size_t& consumed, std::vector<QsRaw>& out) {
    size_t p = 0, done = 0; const std::string key = "Got notification | ChatMessageReceived";
    while (p < s.size()) {
        size_t eol = s.find('\n', p); if (eol == std::string::npos) break;
        size_t le = eol; if (le > p && s[le - 1] == '\r') le--;
        if (QsIsHeader(s.data() + p, le - p) && std::string(s, p, le - p).find(key) != std::string::npos) {
            size_t jb = eol + 1; if (jb >= s.size()) break;
            if (s[jb] != '{') { p = done = eol + 1; continue; }
            size_t q = jb, je = std::string::npos; bool broken = false;
            for (;;) { size_t e2 = s.find('\n', q); if (e2 == std::string::npos) break; size_t l2 = e2; if (l2 > q && s[l2 - 1] == '\r') l2--;
                if (l2 - q == 1 && s[q] == '}') { je = e2; break; } if (q != jb && QsIsHeader(s.data() + q, l2 - q)) { broken = true; break; } q = e2 + 1; }
            if (broken) { p = done = eol + 1; continue; }
            if (je == std::string::npos) break;   // JSON not finished yet
            JV root; JParser jp; std::string js(s, jb, je + 1 - jb);
            if (jp.parse(js, root) && root.t == JV::OBJ) { const JV* m = root.get("message");
                const JV* ty = m ? m->get("type") : nullptr; const JV* tp = m ? m->get("templateId") : nullptr;
                if (ty && ty->t == JV::NUM && tp && tp->t == JV::STR) { int t = (int)ty->n;
                    if (t == 10 || t == 11 || t == 12) { QsRaw r; r.ts = s.substr(p, 23); r.type = t; size_t sp = tp->s.find(' '); r.tid = tp->s.substr(0, sp); out.push_back(r); } } }
            p = done = je + 1; continue; }
        p = done = eol + 1; }
    consumed = done; }
// Own parser for the application log lines we need (complete lines only).
static void QsParseApp(const std::string& s, size_t& consumed, std::vector<QsApp>& out) {
    size_t p = 0, done = 0;
    while (p < s.size()) { size_t eol = s.find('\n', p); if (eol == std::string::npos) break; std::string line(s, p, eol - p); p = done = eol + 1;
        if (!QsIsHeader(line.data(), line.size())) continue; size_t a;
        if ((a = line.find("Session mode: ")) != std::string::npos) { size_t b = a + 14, e = line.find_first_of(" |\r\n", b); QsApp x; x.ts = line.substr(0, 23); x.kind = 0; x.val = line.substr(b, e == std::string::npos ? std::string::npos : e - b); out.push_back(x); continue; }
        if ((a = line.find("ProfileId:")) != std::string::npos && (line.find("SelectProfile") < a || line.find("SelectedProfile") < a)) { size_t b = a + 10, e = b; while (e < line.size() && isalnum((unsigned char)line[e])) e++;
            QsApp x; x.ts = line.substr(0, 23); x.kind = 1; x.val = line.substr(b, e - b); size_t c = line.find("AccountId:", e); if (c != std::string::npos) { size_t f = c + 10, g = f; while (g < line.size() && isdigit((unsigned char)line[g])) g++; x.acct = line.substr(f, g - f); }
            if (!x.val.empty()) out.push_back(x); } }
    consumed = done; }
// Which tab / profile was active at time ts in this folder.
static void QsResolve(const std::vector<QsApp>& app, const std::string& ts, int& tab, std::string& prof) {
    tab = -1; prof.clear(); for (auto& a : app) { if (a.ts > ts) break; if (a.kind == 0) { tab = QsModeTab(a.val); prof.clear(); } else prof = a.val; }
    if (tab < 0 && !prof.empty()) { auto it = g_qsProfTab.find(prof); if (it != g_qsProfTab.end()) tab = it->second; } }
static void QsLearnProfiles(const std::vector<QsApp>& app) { int tab = -1; for (auto& a : app) { if (a.kind == 0) tab = QsModeTab(a.val); else if (tab >= 0) g_qsProfTab[a.val] = tab; } }

static std::vector<std::wstring> QsFiles(const std::wstring& folder, const wchar_t* pat) { std::vector<std::wstring> v; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((folder + L"\\" + pat).c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) { do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) v.push_back(fd.cFileName); } while (FindNextFileW(h, &fd)); FindClose(h); } std::sort(v.begin(), v.end()); return v; }
struct QsFolder { std::wstring name; FILETIME ct = {0, 0}; std::string version; };
static std::vector<QsFolder> QsFolders(const std::wstring& logs) { std::vector<QsFolder> v; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((logs + L"\\*").c_str(), &fd); if (h == INVALID_HANDLE_VALUE) return v;
    do { if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.') { QsFolder f; f.name = fd.cFileName; f.ct = fd.ftCreationTime; size_t u = f.name.rfind(L'_'); if (u != std::wstring::npos) f.version = QU8(f.name.substr(u + 1)); v.push_back(f); } } while (FindNextFileW(h, &fd));
    FindClose(h); std::sort(v.begin(), v.end(), [](const QsFolder& a, const QsFolder& b) { int c = CompareFileTime(&a.ct, &b.ct); return c != 0 ? c < 0 : a.name < b.name; }); return v; }

static void QsLoadState() { if (g_qsStateLoaded) return; g_qsStateLoaded = true; g_qsOff.clear(); std::string s; if (!ReadAll(QsStateFile(), s)) return; size_t p = 0;
    while (p < s.size()) { size_t e = s.find('\n', p); if (e == std::string::npos) e = s.size(); std::string l(s, p, e - p); p = e + 1; if (!l.empty() && l.back() == '\r') l.pop_back();
        size_t t = l.rfind('\t'); if (t == std::string::npos || l.rfind("#", 0) == 0) continue; g_qsOff[QW(l.substr(0, t))] = strtoull(l.c_str() + t + 1, nullptr, 10); } }
static void QsSaveState() {
    std::string out = "# Mini Map Quest quest auto-sync: bytes of each game push-notifications log already applied (delete this file to re-read the current session)\n";
    for (auto& kv : g_qsOff) out += QU8(kv.first) + "\t" + std::to_string(kv.second) + "\n";
    QMkDirs(QDataDir()); std::wstring f = QsStateFile(), tmp = f + L".tmp"; HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0; WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr); CloseHandle(h); MoveFileExW(tmp.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING); }

static Quest* QsFind(std::vector<Quest>& v, const std::string& tid) { std::wstring w = QW(tid); for (auto& q : v) if (q.taskId == w) return &q; return nullptr; }
static bool QsOverridden(const Quest& q) { const JV* o = q.extra.t == JV::OBJ ? q.extra.get("autosyncOverride") : nullptr; return o && o->t == JV::BOOL && o->b; }
static void QsMarkReopened(Quest& q) { if (q.extra.t != JV::OBJ) q.extra = JV::Obj(); q.extra.set("autosyncOverride", JV::Bool(true)); }   // called by Reopen / Edit (done -> not done)
static std::wstring QsIso(const std::string& ts) { std::string t = ts.substr(0, 19); if (t.size() > 10) t[10] = 'T'; return QW(t); }
// Apply events to the three tab vectors (real ones, or copies for a preview).
static void QsApply(const std::vector<QsEv>& evs, std::vector<Quest>* tabs[3], QsStats& st, bool dirty[3], bool log) {
    for (auto& e : evs) { st.events++;
        if (e.tab < 0 || e.tab > 2) { st.nomode++; if (log) Log(L"quest auto-sync: event type %d for %ls at %ls skipped (game mode unknown)", e.type, QW(e.tid).c_str(), QW(e.ts).c_str()); continue; }
        if (e.type == 10) { st.started++; continue; }
        Quest* q = QsFind(*tabs[e.tab], e.tid);
        if (!q) { st.unknown++; if (st.unknownIds.insert(e.tid).second && log) Log(L"quest auto-sync: skipped unknown quest id %ls on %ls (not in the local list)", QW(e.tid).c_str(), g_qc[e.tab].label); continue; }
        int si = QStatusIdx(q->status);
        if (si == 3) { st.already++; continue; }
        if (QsOverridden(*q)) { st.over++; if (log) Log(L"quest auto-sync: \"%ls\" (%ls) %ls in the game log, but you reopened it by hand - left as it is", q->name.c_str(), g_qc[e.tab].label, e.type == 12 ? L"finished" : L"failed"); continue; }
        if (e.type == 12) { q->status = L"done"; q->completed = QsIso(e.ts); for (auto& o : q->objs) o.done = true; q->updated = QNow(); if (q->extra.t != JV::OBJ) q->extra = JV::Obj(); q->extra.set("autoDone", JV::Str("game log " + e.ts.substr(0, 19))); if (tabs[e.tab] == &g_qc[e.tab].q) QuestPinDropDone(e.tab, *q);
            dirty[e.tab] = true; st.done++; st.doneNames.push_back(q->name); if (log) Log(L"quest auto-sync: Quest done (auto): %ls (%ls, game log %ls)", q->name.c_str(), g_qc[e.tab].label, QW(e.ts.substr(0, 19)).c_str()); }
        else if (e.type == 11) { if (si != 4) { q->status = L"failed"; q->updated = QNow(); dirty[e.tab] = true; st.failed++; if (log) Log(L"quest auto-sync: \"%ls\" (%ls) failed in the game log - marked Failed", q->name.c_str(), g_qc[e.tab].label); } } } }
// ---------------------------------------------------------------- prerequisite inference (quest links from tarkov.dev, part_qlinks.cpp)
// If quest X was finished or started (type 10/12) in the logs, or is Done in MMQ, every quest that X requires to be complete was done
// before it, and so on back along the chain. Only taskRequirements with status exactly "complete" are edges. Quests on mutually exclusive
// branches (they fail each other, or a later quest accepts them failed) and quests on the skip list (players often leave them unfinished,
// default "Setup") are never inferred; the walk continues past them. Same manual-override rule as log events.
struct QsLink { int tab = 0; std::string id, name; std::vector<std::string> req, excl; std::string trader, flags; int lvl = 0, xp = 0; };
static std::vector<QsLink> g_qsLinks; static bool g_qsLinksLoaded = false;
static void QsLinksLoad() { if (g_qsLinksLoaded) return; g_qsLinksLoaded = true;
    for (int i = 0; kQsLinks[i]; i++) { std::string s = kQsLinks[i]; std::vector<std::string> f(1); for (char c : s) { if (c == '|') f.push_back(""); else f.back() += c; }
        if (f.size() < 3) continue; QsLink L; L.tab = atoi(f[0].c_str()); L.id = f[1]; L.name = f[2];
        auto split = [](const std::string& x, std::vector<std::string>& o) { std::string cur; for (char c : x) { if (c == ',') { if (!cur.empty()) o.push_back(cur); cur.clear(); } else cur += c; } if (!cur.empty()) o.push_back(cur); };
        if (f.size() > 3) split(f[3], L.req); if (f.size() > 4) split(f[4], L.excl);
        if (f.size() > 5) L.trader = f[5]; if (f.size() > 6) L.lvl = atoi(f[6].c_str()); if (f.size() > 7) L.xp = atoi(f[7].c_str()); if (f.size() > 8) L.flags = f[8];
        g_qsLinks.push_back(L); } }
static std::wstring QsSkipFile() { return QDataDir() + L"\\autosync_skip.txt"; }
static std::vector<std::wstring> QsSkipList() { std::vector<std::wstring> v; std::string s;
    if (ReadAll(QsSkipFile(), s)) { std::string cur; auto add = [&]() { std::wstring w = QTrim(QW(cur)); if (!w.empty() && w[0] != L'#') v.push_back(w); cur.clear(); };
        for (char c : s) { if (c == '\n' || c == '\r') add(); else cur += c; } add(); }
    else v.push_back(L"Setup");
    return v; }
static bool QsOnSkipList(const std::wstring& name, const std::vector<std::wstring>& skip) { for (auto& s : skip) if (_wcsicmp(s.c_str(), name.c_str()) == 0) return true; return false; }
static void QsAddName(std::vector<std::wstring>& v, const std::wstring& n) { if (std::find(v.begin(), v.end(), n) == v.end()) v.push_back(n); }
// Furthest-done rule (2026-12-18: Tarkov quests are mostly linear; a few extra checks are fine).
// Position of a quest = its minPlayerLevel; if 0, the highest position of its required-complete ancestors; if still 0, from its XP reward:
// XP <= 3000 -> 1, XP <= 10000 -> 6 (early side quests), XP <= 28000 -> 17, higher -> 33 (late; used for anchors only).
// For each of the 7 regular traders (not Fence, Lightkeeper, BTR Driver, Ref) the furthest position among that trader's seen quests
// (started/finished in the logs, or Done in MMQ; failed ignored) is the anchor. Every quest of that trader with a known position strictly
// below the anchor is marked done, unless it is level-0 with XP > 10000 and no levelled ancestor (position unknown: late/special side quests),
// kappa, faction-only, prestige, exclusive-branch, on the skip list, already done, seen but not finished, Failed, or reopened by hand.
static bool QsSpecialTrader(const std::string& t) { return t == "Fence" || t == "Lightkeeper" || t == "BTR Driver" || t == "Ref" || t == "?" || t.empty(); }
static int QsPos(const std::string& id, const std::map<std::string, const QsLink*>& byId, std::map<std::string, int>& memo, int depth = 0) {
    auto m = memo.find(id); if (m != memo.end()) return m->second; auto it = byId.find(id); if (it == byId.end() || depth > 40) return 0;
    const QsLink& L = *it->second; memo[id] = 0; int p = L.lvl;
    if (p == 0) for (auto& r : L.req) p = std::max(p, QsPos(r, byId, memo, depth + 1));
    if (p == 0 && L.xp > 0) p = L.xp <= 3000 ? 1 : L.xp <= 10000 ? 6 : L.xp <= 28000 ? 17 : 33;
    memo[id] = p; return p; }
static void QsFurthest(const std::set<std::string>& seen, const std::vector<Quest>& tab, int c, const std::map<std::string, const QsLink*>& byId,
                       const std::vector<std::wstring>& skip, QsStats& st, bool& dirty, bool log) {
    std::map<std::string, int> memo, best; std::map<std::string, std::string> bestId;
    for (auto& id : seen) { auto it = byId.find(id); if (it == byId.end() || QsSpecialTrader(it->second->trader)) continue;
        Quest* q = QsFind(const_cast<std::vector<Quest>&>(tab), id); if (q && QStatusIdx(q->status) == 4) continue;
        int p = QsPos(id, byId, memo); if (p <= 0) continue; const std::string& t = it->second->trader;
        if (!best.count(t) || p > best[t]) { best[t] = p; bestId[t] = id; } }
    for (auto& b : bestId) st.fdAnchors.push_back(QW(b.first) + L": " + QW(byId.find(b.second)->second->name) + L" (" + g_qc[c].label + L", pos " + std::to_wstring(best[b.first]) + L")");
    for (auto& qq : tab) { if (qq.taskId.empty()) continue; std::string id = QU8(qq.taskId); auto it = byId.find(id); if (it == byId.end()) continue; const QsLink& L = *it->second;
        auto b = best.find(L.trader); if (b == best.end() || QsSpecialTrader(L.trader)) continue;
        int si = QStatusIdx(qq.status); if (si == 3 || si == 4 || seen.count(id)) continue;
        if (!L.excl.empty() || QsOnSkipList(qq.name, skip) || L.flags.find_first_of("kfp") != std::string::npos) continue;
        if (L.lvl == 0 && L.xp > 10000) { bool viaLvl = false; std::vector<std::string> stk(L.req.begin(), L.req.end()); std::set<std::string> vis;
            while (!stk.empty() && !viaLvl) { std::string x = stk.back(); stk.pop_back(); if (!vis.insert(x).second) continue; auto z = byId.find(x); if (z == byId.end()) continue;
                if (z->second->lvl > 0) { viaLvl = true; break; } for (auto& r : z->second->req) stk.push_back(r); }
            if (!viaLvl) continue; }   // level-0, high XP, no levelled ancestor: position unknown, never inferred by furthest-done
        int p = QsPos(id, byId, memo); if (p <= 0 || p >= b->second) continue;
        Quest* q = QsFind(const_cast<std::vector<Quest>&>(tab), id);
        if (QsOverridden(*q)) { st.over++; if (log) Log(L"quest auto-sync: \"%ls\" (%ls) before your furthest %ls quest, but you reopened it by hand - left as it is", q->name.c_str(), g_qc[c].label, QW(L.trader).c_str()); continue; }
        q->status = L"done"; for (auto& o : q->objs) o.done = true; q->updated = QNow(); if (q->extra.t != JV::OBJ) q->extra = JV::Obj(); q->extra.set("autoDone", JV::Str("inferred from furthest quest")); if (&tab == &g_qc[c].q) QuestPinDropDone(c, *q);
        dirty = true; st.inferred++; st.infFurthest++; st.infNames.push_back(q->name); st.fdNames.push_back(q->name + L" (" + g_qc[c].label + L")");
        if (log) Log(L"quest auto-sync: Quest done (auto, furthest-done): %ls (%ls) - before %ls, your furthest %ls quest", q->name.c_str(), g_qc[c].label, QW(byId.find(bestId[L.trader])->second->name).c_str(), QW(L.trader).c_str()); } }
// Infer into tabs (real ones or preview copies). evidence = log events (types 10/12 count as "seen"). }
static void QsInfer(const std::vector<QsEv>& evidence, std::vector<Quest>* tabs[3], QsStats& st, bool dirty[3], bool log, int onlyTab = -1) {
    QsLinksLoad(); std::vector<std::wstring> skip = QsSkipList();
    for (int c = 0; c < 3; c++) { if (onlyTab >= 0 && c != onlyTab) continue;
        std::map<std::string, const QsLink*> byId; for (auto& L : g_qsLinks) if (L.tab == c) byId[L.id] = &L;
        std::set<std::string> seen;   // quests known to be started or finished
        for (auto& q : *tabs[c]) if (QStatusIdx(q.status) == 3 && !q.taskId.empty()) seen.insert(QU8(q.taskId));
        for (auto& e : evidence) if (e.tab == c && (e.type == 10 || e.type == 12)) seen.insert(e.tid);
        std::set<std::string> reached, visited; std::vector<std::string> stack(seen.begin(), seen.end());
        while (!stack.empty()) { std::string x = stack.back(); stack.pop_back(); if (!visited.insert(x).second) continue; auto it = byId.find(x); if (it == byId.end()) continue;
            for (auto& p : it->second->req) { reached.insert(p); stack.push_back(p); } }
        for (auto& p : reached) { Quest* q = QsFind(*tabs[c], p); if (!q) continue; int si = QStatusIdx(q->status);
            if (si == 3) { st.infAlready++; continue; }
            auto li = byId.find(p); std::wstring n = q->name + L" (" + g_qc[c].label + L")";
            if (li != byId.end() && !li->second->excl.empty()) { if (std::find(st.infExclNames.begin(), st.infExclNames.end(), n) == st.infExclNames.end()) { st.infExcl++; st.infExclNames.push_back(n); } continue; }
            if (QsOnSkipList(q->name, skip)) { if (std::find(st.infSkipNames.begin(), st.infSkipNames.end(), n) == st.infSkipNames.end()) { st.infSkip++; st.infSkipNames.push_back(n); } continue; }
            if (seen.count(p)) continue;   // started in the logs but not finished: not proved done
            if (si == 4) continue;         // marked Failed by hand or by a failed event: leave it
            if (QsOverridden(*q)) { st.over++; if (log) Log(L"quest auto-sync: \"%ls\" (%ls) inferred from later quests, but you reopened it by hand - left as it is", q->name.c_str(), g_qc[c].label); continue; }
            q->status = L"done"; for (auto& o : q->objs) o.done = true; q->updated = QNow(); if (q->extra.t != JV::OBJ) q->extra = JV::Obj(); q->extra.set("autoDone", JV::Str("inferred from later quests")); if (tabs[c] == &g_qc[c].q) QuestPinDropDone(c, *q);
            dirty[c] = true; st.inferred++; st.infChain++; st.infNames.push_back(q->name); if (log) Log(L"quest auto-sync: Quest done (auto, inferred): %ls (%ls) - a later quest requires it", q->name.c_str(), g_qc[c].label); }
        QsFurthest(seen, *tabs[c], c, byId, skip, st, dirty[c], log); } }
static void QsInferLive(const std::wstring& logs, std::vector<Quest>* tabs[3], QsStats& st, bool dirty[3]);
static void QsAfterApply(const QsStats& st, bool dirty[3], bool toast) {
    for (int c = 0; c < 3; c++) if (dirty[c]) QSave(c);
    std::vector<std::wstring> tn = st.doneNames; for (auto& n : st.infNames) tn.push_back(n + L" (inferred)"); if (toast && !tn.empty()) { std::wstring t = L"Quest done (auto): " + tn[0]; if (tn.size() > 1) t += L" (+" + std::to_wstring(tn.size() - 1) + L" more)"; Notice(t); if (g_hwnd) Present(); }   // visual only, no sound
    if (g_qHwnd && (dirty[0] || dirty[1] || dirty[2])) { QRefreshList(); QUpdateTabs(); QStatusBar(); } }

// One folder, live: read new app lines (for the mode), then new complete push records past the saved offset.
static void QsReadFolder(const std::wstring& logs, const std::wstring& folder, std::vector<QsEv>& evs, bool& stateChanged) {
    std::wstring fp = logs + L"\\" + folder; auto& app = g_qsApp[folder];
    for (auto& f : QsFiles(fp, L"*application*.log")) { std::wstring k = folder + L"\\" + f; unsigned long long off = g_qsAppOff[k], size = 0; std::string s;
        if (!QsReadFrom(fp + L"\\" + f, off, s, size)) continue; if (size < off) { off = 0; app.clear(); QsReadFrom(fp + L"\\" + f, 0, s, size); }
        size_t used = 0; QsParseApp(s, used, app); g_qsAppOff[k] = off + used; }
    std::stable_sort(app.begin(), app.end(), [](const QsApp& a, const QsApp& b) { return a.ts < b.ts; }); QsLearnProfiles(app);
    for (auto& f : QsFiles(fp, L"*push-notifications*.log")) { std::wstring k = folder + L"\\" + f; unsigned long long off = g_qsOff.count(k) ? g_qsOff[k] : 0, size = 0; std::string s;
        if (!QsReadFrom(fp + L"\\" + f, off, s, size)) continue;
        if (size < off) { Log(L"quest auto-sync: %ls got shorter, reading it again from the start", k.c_str()); off = 0; QsReadFrom(fp + L"\\" + f, 0, s, size); }
        size_t used = 0; std::vector<QsRaw> raw; QsParsePush(s, used, raw);
        for (auto& r : raw) { QsEv e; e.ts = r.ts; e.type = r.type; e.tid = r.tid; QsResolve(app, r.ts, e.tab, e.prof); evs.push_back(e); }
        if (!g_qsOff.count(k) || used) { g_qsOff[k] = off + used; stateChanged = true; } } }
// Called from the 4 s log poll.
static void QuestAutoSyncTick() {
    g_qsLastTickEvents = 0; if (!QsOn() || QuestRefreshBusy() || g_qEditHwnd || g_qsPastOpen) return;
    std::wstring logs = QsLogsDir(); if (logs.empty() || !DirExists(logs)) return;
    auto fl = QsFolders(logs); if (fl.empty()) return; std::wstring newest = fl.back().name;
    QsLoadState(); QEnsureLoaded(); std::vector<QsEv> evs; bool sc = false;
    if (!g_qsCurFolder.empty() && g_qsCurFolder != newest && DirExists(logs + L"\\" + g_qsCurFolder)) QsReadFolder(logs, g_qsCurFolder, evs, sc);   // finish the session that just ended
    if (g_qsCurFolder != newest) { g_qsCurFolder = newest; Log(L"quest auto-sync: watching %ls", newest.c_str()); }
    QsReadFolder(logs, newest, evs, sc);
    g_qsLastTickEvents = (int)evs.size();
    if (!evs.empty()) { std::vector<Quest>* tabs[3] = {&g_qc[0].q, &g_qc[1].q, &g_qc[2].q}; QsStats st; bool dirty[3] = {false, false, false}; QsApply(evs, tabs, st, dirty, true);
        QsInferLive(logs, tabs, st, dirty); QsAfterApply(st, dirty, true);
        if (st.inferred) Log(L"quest auto-sync: %d quest(s) inferred done from later quests (%d on the skip list, %d on exclusive branches not inferred)", st.inferred, st.infSkip, st.infExcl);
        Log(L"quest auto-sync: %d event(s): %d done, %d failed, %d started (logged only), %d already done, %d kept open by you, %d unknown id(s), %d without a game mode", st.events, st.done, st.failed, st.started, st.already, st.over, st.unknown, st.nomode); }
    if (sc) QsSaveState(); }

// ---------------------------------------------------------------- Read past logs
struct QsPast { std::vector<QsFolder> folders; std::vector<QsEv> evs; struct G { int tab = -1; std::string prof, acct; std::vector<int> sessions; int started = 0, finished = 0, failed = 0; }; std::vector<G> groups; std::wstring logs; };
static void QsScanAll(const std::wstring& logs, QsPast& P) {
    P = QsPast(); P.logs = logs; P.folders = QsFolders(logs); std::vector<std::vector<QsApp>> apps(P.folders.size());
    for (size_t i = 0; i < P.folders.size(); i++) { std::wstring fp = logs + L"\\" + P.folders[i].name;
        for (auto& f : QsFiles(fp, L"*application*.log")) { std::string s; unsigned long long sz; if (QsReadFrom(fp + L"\\" + f, 0, s, sz)) { size_t u; QsParseApp(s, u, apps[i]); } }
        std::stable_sort(apps[i].begin(), apps[i].end(), [](const QsApp& a, const QsApp& b) { return a.ts < b.ts; }); QsLearnProfiles(apps[i]); }
    auto group = [&](int tab, const std::string& prof) -> int { for (size_t g = 0; g < P.groups.size(); g++) if (P.groups[g].tab == tab && P.groups[g].prof == prof) return (int)g; QsPast::G g; g.tab = tab; g.prof = prof; P.groups.push_back(g); return (int)P.groups.size() - 1; };
    for (size_t i = 0; i < P.folders.size(); i++) { std::wstring fp = logs + L"\\" + P.folders[i].name;
        int tab = -1; for (auto& a : apps[i]) { if (a.kind == 0) tab = QsModeTab(a.val); else if (tab >= 0) { int g = group(tab, a.val); if (P.groups[g].acct.empty()) P.groups[g].acct = a.acct; auto& se = P.groups[g].sessions; if (std::find(se.begin(), se.end(), (int)i) == se.end()) se.push_back((int)i); } }
        for (auto& f : QsFiles(fp, L"*push-notifications*.log")) { std::string s; unsigned long long sz; if (!QsReadFrom(fp + L"\\" + f, 0, s, sz)) continue; size_t u; std::vector<QsRaw> raw; QsParsePush(s, u, raw);
            for (auto& r : raw) { QsEv e; e.ts = r.ts; e.type = r.type; e.tid = r.tid; e.folder = (int)i; QsResolve(apps[i], r.ts, e.tab, e.prof); P.evs.push_back(e);
                if (e.tab >= 0 && !e.prof.empty()) { int g = group(e.tab, e.prof); auto& G = P.groups[g]; (e.type == 10 ? G.started : e.type == 12 ? G.finished : G.failed)++; auto& se = G.sessions; if (std::find(se.begin(), se.end(), (int)i) == se.end()) se.push_back((int)i); } } } }
    for (auto& g : P.groups) std::sort(g.sessions.begin(), g.sessions.end());
    std::sort(P.groups.begin(), P.groups.end(), [](const QsPast::G& a, const QsPast::G& b) { return a.sessions.back() > b.sessions.back(); });   // most recent first
    Log(L"read past logs: %d session folder(s), %d quest event(s), %d profile group(s) in %ls", (int)P.folders.size(), (int)P.evs.size(), (int)P.groups.size(), logs.c_str()); }
static std::vector<QsEv> QsPick(const QsPast& P, int g, int fromFolder) { std::vector<QsEv> v; if (g < 0 || g >= (int)P.groups.size()) return v; const auto& G = P.groups[g];
    for (auto& e : P.evs) if (e.tab == G.tab && e.prof == G.prof && e.folder >= fromFolder) v.push_back(e); return v; }
static QsStats QsPreview(const QsPast& P, int g, int fromFolder) { QEnsureLoaded(); std::vector<Quest> cp[3] = {g_qc[0].q, g_qc[1].q, g_qc[2].q}; std::vector<Quest>* tabs[3] = {&cp[0], &cp[1], &cp[2]};
    QsStats st; bool dirty[3] = {false, false, false}; auto ev = QsPick(P, g, fromFolder); QsApply(ev, tabs, st, dirty, false); if (g >= 0) QsInfer(ev, tabs, st, dirty, false, P.groups[g].tab); return st; }
static std::wstring QsBackupAll(std::wstring* err) {   // data\quests\backup\<timestamp>\quests_*.json
    std::wstring base = QDataDir() + L"\\backup\\" + QStamp(), d = base; for (int i = 2; DirExists(d); i++) d = base + L"_" + std::to_wstring(i);
    if (!QMkDirs(d)) { if (err) *err = L"could not create " + d; return L""; }
    for (int c = 0; c < 3; c++) { std::wstring f = QFile(c), dst = d + L"\\" + g_qc[c].file; bool ok;
        if (GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES) ok = CopyFileW(f.c_str(), dst.c_str(), TRUE) != 0;
        else { std::string out; JWrite(QToJson(c), out, 0); HANDLE h = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr); DWORD wr = 0; ok = h != INVALID_HANDLE_VALUE && WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr); if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
        if (!ok) { if (err) *err = L"could not copy " + f + L" to " + dst; return L""; } }
    Log(L"read past logs: quest files backed up to %ls", d.c_str()); return d; }
static QsStats QsApplyPast(const QsPast& P, int g, int fromFolder, std::wstring& backup) { QsStats st; std::wstring err; backup = QsBackupAll(&err); if (backup.empty()) { Log(L"read past logs: %ls - nothing applied", err.c_str()); st.events = -1; return st; }
    QEnsureLoaded(); std::vector<Quest>* tabs[3] = {&g_qc[0].q, &g_qc[1].q, &g_qc[2].q}; bool dirty[3] = {false, false, false}; auto ev = QsPick(P, g, fromFolder); QsApply(ev, tabs, st, dirty, true); if (g >= 0) QsInfer(ev, tabs, st, dirty, true, P.groups[g].tab); QsAfterApply(st, dirty, false);
    Log(L"read past logs: inferred %d done from later quests (%d skip-list, %d exclusive-branch not inferred)", st.inferred, st.infSkip, st.infExcl);
    Log(L"read past logs: applied - %d done, %d failed, %d already done, %d kept open by you, %d unknown id(s)", st.done, st.failed, st.already, st.over, st.unknown); return st; }
static std::wstring QsShortProf(const std::string& p) { return QW(p.substr(0, std::min<size_t>(6, p.size()))) + L"..."; }
static std::wstring QsFolderDate(const QsFolder& f) { std::wstring n = f.name; if (n.rfind(L"log_", 0) == 0) n = n.substr(4); size_t a = n.find(L'_'); if (a == std::wstring::npos) return n; std::wstring d = n.substr(0, a); for (auto& c : d) if (c == L'.') c = L'-';
    size_t b = n.find(L'_', a + 1); std::wstring t = n.substr(a + 1, b == std::wstring::npos ? std::wstring::npos : b - a - 1); size_t k = t.rfind(L'-'); if (k != std::wstring::npos) t = t.substr(0, k); for (auto& c : t) if (c == L'-') c = L':'; return d + L" " + t; }
static std::wstring QsGroupLabel(const QsPast& P, int g) { const auto& G = P.groups[g]; std::wstring s = std::wstring(g_qc[G.tab].label) + L"  -  profile " + QsShortProf(G.prof) + L"  -  " + std::to_wstring(G.sessions.size()) + L" session(s)  " + QsFolderDate(P.folders[G.sessions.front()]).substr(0, 10) + L" to " + QsFolderDate(P.folders[G.sessions.back()]).substr(0, 10) + L"  -  " + std::to_wstring(G.finished) + L" finished, " + std::to_wstring(G.started) + L" started";
    for (size_t o = 0; o < P.groups.size(); o++) if ((int)o != g && P.groups[o].tab == G.tab && P.groups[o].sessions.back() < G.sessions.front()) { s += L"  (newer profile: likely after a wipe)"; break; } return s; }
static std::wstring QsPreviewText(const QsPast& P, int g, int from, const QsStats& st) { if (g < 0) return L"Pick a profile."; const auto& G = P.groups[g];
    std::wstring s = std::to_wstring(st.done) + L" from logs + " + std::to_wstring(st.inferred) + L" inferred from later quests will be marked done in the " + g_qc[G.tab].label + L" tab.";
    auto join = [](const std::vector<std::wstring>& v) { std::wstring o; for (size_t i = 0; i < v.size() && i < 6; i++) { if (i) o += L", "; o += v[i]; } if (v.size() > 6) o += L", ..."; return o; };
    if (!st.infSkipNames.empty()) s += L"\r\nNot inferred (skip list): " + join(st.infSkipNames) + L".";
    if (!st.infExclNames.empty()) s += L"\r\nNot inferred (exclusive branches): " + join(st.infExclNames) + L".";
    if (st.failed) s += L"  " + std::to_wstring(st.failed) + L" will be marked failed."; s += L"\r\nFrom " + QsFolderDate(P.folders[from]) + L":  " + std::to_wstring(st.events) + L" quest event(s) - " + std::to_wstring(st.already) + L" already done, " + std::to_wstring(st.over) + L" kept open by you, " + std::to_wstring(st.started) + L" started (no change), " + std::to_wstring(st.unknown) + L" skipped (dailies / weeklies / not in the list).";
    return s; }

enum { QP_L1 = 2501, QP_LIST, QP_L2, QP_FROM, QP_PREV, QP_APPLY, QP_CLOSE, QP_NOTE };
struct QsDlg { QsPast P; int g = -1; std::vector<int> from; bool done = false; };
static void QsDlgPreview(HWND h, QsDlg* d) { int fi = (int)SendMessageW(GetDlgItem(h, QP_FROM), CB_GETCURSEL, 0, 0); if (d->g < 0 || fi < 0 || fi >= (int)d->from.size()) { SetWindowTextW(GetDlgItem(h, QP_PREV), L"Pick a profile."); EnableWindow(GetDlgItem(h, QP_APPLY), FALSE); return; }
    QsStats st = QsPreview(d->P, d->g, d->from[fi]); SetWindowTextW(GetDlgItem(h, QP_PREV), QsPreviewText(d->P, d->g, d->from[fi], st).c_str()); EnableWindow(GetDlgItem(h, QP_APPLY), st.done + st.inferred + st.failed > 0); }   // inferred quests alone can be applied too
static void QsDlgFill(HWND h, QsDlg* d) { HWND cb = GetDlgItem(h, QP_FROM); SendMessageW(cb, CB_RESETCONTENT, 0, 0); d->from.clear(); d->g = (int)SendMessageW(GetDlgItem(h, QP_LIST), LB_GETCURSEL, 0, 0);
    if (d->g >= 0 && d->g < (int)d->P.groups.size()) { const auto& G = d->P.groups[d->g]; std::string pv;
        for (size_t k = 0; k < G.sessions.size(); k++) { const auto& f = d->P.folders[G.sessions[k]]; std::wstring s = QsFolderDate(f) + L"   game " + QW(f.version); if (k == 0) s += L"   (first log of this profile)"; else if (f.version.substr(0, f.version.rfind('.')) != pv) s += L"   (new game version)";
            pv = f.version.substr(0, f.version.rfind('.')); SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)s.c_str()); d->from.push_back(G.sessions[k]); }
        SendMessageW(cb, CB_SETCURSEL, 0, 0); } else d->g = -1; QsDlgPreview(h, d); }
static LRESULT CALLBACK QsDlgProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    QsDlg* d = (QsDlg*)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: { d = (QsDlg*)((CREATESTRUCTW*)l)->lpCreateParams; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d); int m = QS(10), W = QS(760), y = m;
        auto mk = [&](const wchar_t* cls, const wchar_t* t, DWORD st, int id, int x, int yy, int ww, int hh, DWORD ex = 0) { HWND c = CreateWindowExW(ex, cls, t, WS_CHILD | WS_VISIBLE | st, x, yy, ww, hh, h, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr); SendMessageW(c, WM_SETFONT, (WPARAM)g_qFont, TRUE); return c; };
        mk(L"STATIC", L"Profiles found in your game logs (read only - the logs are never changed). Each game mode has its own profile; a new profile id usually means a wipe.", 0, QP_L1, m, y, W - 2 * m, QS(34)); y += QS(36);
        HWND lb = mk(L"LISTBOX", L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, QP_LIST, m, y, W - 2 * m, QS(120), WS_EX_CLIENTEDGE); y += QS(126);
        for (int g = 0; g < (int)d->P.groups.size(); g++) SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)QsGroupLabel(d->P, g).c_str());
        mk(L"STATIC", L"Start from (session folder):", 0, QP_L2, m, y + QS(4), QS(180), QS(20)); mk(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, QP_FROM, m + QS(184), y, W - 2 * m - QS(184), QS(300)); y += QS(32);
        mk(L"STATIC", L"", SS_SUNKEN, QP_PREV, m, y, W - 2 * m, QS(96)); y += QS(102);
        mk(L"STATIC", L"Apply saves a copy of quests_pve / pvp / pvp_season.json in data\\quests\\backup\\<time>\\ first. Only Done and Failed are added; quests you reopened by hand stay open.", 0, QP_NOTE, m, y, W - 2 * m, QS(34)); y += QS(40);
        mk(L"BUTTON", L"Apply", WS_TABSTOP | BS_DEFPUSHBUTTON, QP_APPLY, W - m - QS(196), y, QS(92), QS(28)); mk(L"BUTTON", L"Close", WS_TABSTOP, QP_CLOSE, W - m - QS(96), y, QS(92), QS(28));
        if (!d->P.groups.empty()) SendMessageW(lb, LB_SETCURSEL, 0, 0); QsDlgFill(h, d);
        if (d->P.groups.empty()) SetWindowTextW(GetDlgItem(h, QP_PREV), (L"No quest events found in " + (d->P.logs.empty() ? std::wstring(L"(EFT Logs folder not found)") : d->P.logs)).c_str());
        return 0; }
    case WM_COMMAND: { int id = LOWORD(w), code = HIWORD(w);
        if (id == QP_LIST && code == LBN_SELCHANGE) { QsDlgFill(h, d); return 0; }
        if (id == QP_FROM && code == CBN_SELCHANGE) { QsDlgPreview(h, d); return 0; }
        if (id == QP_APPLY) { int fi = (int)SendMessageW(GetDlgItem(h, QP_FROM), CB_GETCURSEL, 0, 0); if (d->g < 0 || fi < 0) return 0; std::wstring bk; QsStats st = QsApplyPast(d->P, d->g, d->from[fi], bk);
            std::wstring t = st.events < 0 ? L"Nothing applied: the backup could not be written (see the log)." : L"Applied: " + std::to_wstring(st.done) + L" from logs + " + std::to_wstring(st.inferred) + L" inferred marked done, " + std::to_wstring(st.failed) + L" failed.\r\nBackup: " + bk;
            SetWindowTextW(GetDlgItem(h, QP_PREV), t.c_str()); EnableWindow(GetDlgItem(h, QP_APPLY), FALSE); return 0; }
        if (id == QP_CLOSE || id == IDCANCEL) { d->done = true; return 0; }
        return 0; }
    case WM_APP + 50: if (g_qsPastHook) { auto hk = g_qsPastHook; hk(h); } return 0;
    case WM_CLOSE: d->done = true; return 0; }
    return DefWindowProcW(h, msg, w, l); }
static void QsPastLogsOpen(HWND owner) {
    Log(L"read past logs: button clicked");
    if (g_qsPastOpen) { HWND d = FindWindowW(L"MiniMapQuestPastLogsWnd", nullptr); if (d) { ShowWindow(d, SW_SHOW); SetWindowPos(d, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); SetForegroundWindow(d); Log(L"read past logs: already open - brought to the front"); } return; }
    if (QuestRefreshBusy()) { QInfo(owner, L"Quest update is still running."); return; }
    std::wstring logs = QsLogsDir(); static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = QsDlgProc; wc.hInstance = hi; wc.lpszClassName = L"MiniMapQuestPastLogsWnd"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc); reg = true; }
    g_qsPastOpen = true; HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT)); QsDlg* d = new QsDlg(); QEnsureLoaded(); if (!logs.empty() && DirExists(logs)) QsScanAll(logs, d->P); SetCursor(oc);
    RECT orc = {100, 100, 900, 600}; if (owner) GetWindowRect(owner, &orc); int w = QS(780), hh = QS(470), x = orc.left + ((orc.right - orc.left) - w) / 2, y = orc.top + QS(40);
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT | WS_EX_TOPMOST, L"MiniMapQuestPastLogsWnd", L"Read past logs - quest catch-up - Mini Map Quest", WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, hh, owner, nullptr, hi, d);
    if (!h) { DWORD e = GetLastError(); g_qsPastOpen = false; delete d; Log(L"read past logs: could not create the dialog (err %lu)", e); QInfo(owner, L"Read past logs could not open its window (error " + std::to_wstring(e) + L")."); return; }
    {   // centre on the owner and keep the whole dialog inside that monitor's work area
        RECT dr; GetWindowRect(h, &dr); int dw = dr.right - dr.left, dh = dr.bottom - dr.top;
        int cx = orc.left + ((orc.right - orc.left) - dw) / 2, cy = orc.top + ((orc.bottom - orc.top) - dh) / 2;
        MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(MonitorFromRect(&orc, MONITOR_DEFAULTTONEAREST), &mi); RECT wa = mi.rcWork;
        cx = std::max((int)wa.left, std::min(cx, (int)wa.right - dw)); cy = std::max((int)wa.top, std::min(cy, (int)wa.bottom - dh));
        bool ownerTop = owner && (GetWindowLongPtrW(owner, GWL_EXSTYLE) & WS_EX_TOPMOST);
        SetWindowPos(h, ownerTop ? HWND_TOPMOST : HWND_TOP, cx, cy, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        Log(L"read past logs: dialog opened at %d,%d (%dx%d), %d profile group(s)%ls", cx, cy, dw, dh, (int)d->P.groups.size(), ownerTop ? L", topmost like the Quests window" : L""); }
    if (owner) EnableWindow(owner, FALSE); ShowWindow(h, SW_SHOW); SetForegroundWindow(h);
    if (!logs.empty() && DirExists(logs)) {} else Log(L"read past logs: EFT Logs folder not found (%ls)", logs.c_str());
    if (g_qsPastHook) PostMessageW(h, WM_APP + 50, 0, 0);
    MSG m; while (!d->done) { BOOL r = GetMessageW(&m, nullptr, 0, 0); if (r <= 0) { PostQuitMessage((int)m.wParam); break; } if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
    if (owner) EnableWindow(owner, TRUE); DestroyWindow(h); if (owner) SetForegroundWindow(owner); delete d; g_qsPastOpen = false; }

// ---------------------------------------------------------------- self test: --questsync-selftest <outdir>
// Writes sample game logs + quest files under <outdir> (never the real ones) and checks the parser, mode switch, offset resume,
// the manual-override rule, unknown ids, the setting, the Quests panel controls, Read past logs and that the logs stay unchanged.
static std::string QsRec(const char* ts, int type, const char* tid, const char* tail = " successMessageText") { char b[1024];
    snprintf(b, sizeof b, "%s|1.3.5.1.49322|Info|push-notifications|Got notification | ChatMessageReceived\n{\n  \"type\": \"new_message\",\n  \"eventId\": \"6a76b65773f8c841df10cf4a\",\n  \"message\": {\n    \"_id\": \"6a76b6579ea3a38ad709522d\",\n    \"type\": %d,\n    \"text\": \"quest started\",\n    \"templateId\": \"%s%s\",\n    \"hasRewards\": false\n  }\n}\n", ts, type, tid, tail); return b; }
static void QsAppend(const std::wstring& f, const std::string& s) { HANDLE h = CreateFileW(f.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return; DWORD wr; WriteFile(h, s.data(), (DWORD)s.size(), &wr, nullptr); CloseHandle(h); }
static int QuestSyncSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); g_qTest = true; int fails = 0, checks = 0; std::vector<std::wstring> res;
    auto CHECK = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; res.push_back(std::wstring(ok ? L"PASS  " : L"FAIL  ") + what); Log(L"questsync selftest %ls %ls", ok ? L"PASS" : L"FAIL", what.c_str()); };
    std::wstring dd = outdir + L"\\data", logs = outdir + L"\\logs"; QMkDirs(dd); QMkDirs(logs);
    for (auto& f : QsFolders(logs)) { for (auto& x : QsFiles(logs + L"\\" + f.name, L"*")) DeleteFileW((logs + L"\\" + f.name + L"\\" + x).c_str()); RemoveDirectoryW((logs + L"\\" + f.name).c_str()); }
    DeleteFileW((dd + L"\\autosync_state.txt").c_str());
    g_qDataOverride = dd; g_qBackupOverride = dd + L"\\backups"; g_qsLogsOverride = logs; std::wstring oldIni = IniGet(g_ini, L"quests", L"autosync", L"");
    const char* A = "5936d90786f7742b1420ba5b"; const char* B = "5936da9e86f7742d65037edf"; const char* C = "59674cd986f7744ab26e32f2"; const char* F = "5967530a86f77462ba22226b"; const char* D = "59675d6c86f7740a842fc482"; const char* S = "5967725e86f774601a446662";
    const char* DAILY = "61604635c725987e815b1a46"; const char* PROF_PVP = "631bdcbd29eb7662ab0000aa"; const char* PROF_PVE = "662acc0000000000000000bb";
    auto mkq = [&](const wchar_t* name, const char* tid) { Quest q; q.id = QNewId(L"local-"); q.taskId = QW(tid); q.source = L"tarkov.dev"; q.name = name; q.trader = L"Prapor"; q.map = L"Customs"; q.status = L"available"; q.extra = JV::Obj(); QObj o; o.id = QNewId(L"local-o-"); o.text = L"step"; o.extra = JV::Obj(); q.objs.push_back(o); return q; };
    auto reset = [&]() { for (int c = 0; c < 3; c++) { g_qc[c].q.clear(); g_qc[c].loaded = true; g_qc[c].err.clear(); }
        g_qc[1].q = {mkq(L"QS Alpha", A), mkq(L"QS Bravo", B), mkq(L"QS Charlie", C), mkq(L"QS Foxtrot", F), mkq(L"QS Delta", D)}; g_qc[0].q = {mkq(L"QS Alpha", A)}; g_qc[2].q = {mkq(L"QS Sierra", S)}; for (int c = 0; c < 3; c++) QSave(c); };
    auto st = [&](int c, const wchar_t* n) -> std::wstring { for (auto& q : g_qc[c].q) if (q.name == n) return q.status; return L"(missing)"; };
    auto inFile = [&](int c, const wchar_t* n) -> std::wstring { JV r; if (!QFileQuests(c, r)) return L"(no file)"; const JV* q = QFindInFile(r, n); return q ? JS(*q, "status") : L"(missing)"; };
    reset(); IniSet(L"quests", L"autosync", L"1");
    {   // ---- 1. parser
        std::string s = QsRec("2026-12-01 10:00:03.000", 10, C, " description") + "2026-12-01 10:00:03.500|1.3.5.1.49322|Info|push-notifications|Got notification | UserConfirmed\n" + QsRec("2026-12-01 10:00:04.000", 12, A) + QsRec("2026-12-01 10:00:05.000", 11, F, " failMessageText");
        std::string part = QsRec("2026-12-01 10:00:06.000", 12, B); std::string all = s + part.substr(0, part.size() / 2); size_t used = 0; std::vector<QsRaw> r; QsParsePush(all, used, r);
        CHECK(r.size() == 3 && r[0].type == 10 && r[1].type == 12 && r[2].type == 11, L"parser: types 10 / 12 / 11 read in order (" + std::to_wstring(r.size()) + L" records)");
        CHECK(r.size() == 3 && r[0].tid == C && r[1].tid == A && r[2].tid == F && QsHex24(r[1].tid), L"parser: quest id = first token of templateId");
        CHECK(used == s.size(), L"parser: a half-written record at the end is not consumed (" + std::to_wstring(used) + L" of " + std::to_wstring(all.size()) + L" bytes)");
        std::string crlf; for (char ch : s) { if (ch == '\n') crlf += '\r'; crlf += ch; } used = 0; r.clear(); QsParsePush(crlf, used, r); CHECK(r.size() == 3 && used == crlf.size(), L"parser: CRLF line ends");
        std::vector<QsApp> ap; size_t u2 = 0; QsParseApp("2026-12-01 10:00:01.000|1.3.5.1.49322|Info|application|Session mode: PvpSeason\n2026-12-01 10:00:02.000|1.3.5.1.49322|Info|application|CompleteSelectedProfile ProfileId:6a76b2aa00000000000000cc AccountId:42\n2026-12-01 10:00:09.000|x|Debug|application|TRACE-NetworkGameCreate profileStatus: 'Profileid: 1, Status: Busy'\n", u2, ap);
        CHECK(ap.size() == 2 && ap[0].kind == 0 && QsModeTab(ap[0].val) == 2 && ap[1].kind == 1 && ap[1].acct == "42", L"app log: Session mode PvpSeason -> Seasonal tab, profile + account read, TRACE line ignored"); }
    std::wstring F1 = L"log_2026.12.01_10-00-00_1.3.5.1.49322", F2 = L"log_2026.12.02_11-00-00_1.3.6.0.49400";
    std::wstring f1 = logs + L"\\" + F1; QMkDirs(f1); std::wstring app1 = f1 + L"\\2026.12.01_10-00-00_1.3.5.1.49322 application_000.log", push1 = f1 + L"\\2026.12.01_10-00-00_1.3.5.1.49322 push-notifications_000.log";
    std::string pfx = "|1.3.5.1.49322|Info|application|";
    QsAppend(app1, std::string("2026-12-01 10:00:01.000") + pfx + "Session mode: Regular\n2026-12-01 10:00:02.000" + pfx + "PrepareSelectedProfileLocally ProfileId:" + PROF_PVP + " AccountId:1234\n");
    HANDLE game = CreateFileW(push1.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, 0, nullptr);   // like the game: keeps its log open for writing
    auto gw = [&](const std::string& s) { DWORD wr; SetFilePointer(game, 0, nullptr, FILE_END); WriteFile(game, s.data(), (DWORD)s.size(), &wr, nullptr); FlushFileBuffers(game); };
    gw(QsRec("2026-12-01 10:00:03.000", 10, C, " description") + QsRec("2026-12-01 10:00:04.000", 12, A) + QsRec("2026-12-01 10:00:05.000", 11, F, " failMessageText") + QsRec("2026-12-01 10:00:05.500", 12, DAILY, " successMessageText 54cb57776803fa99248b456e 0") + QsRec("2026-12-01 10:00:06.000", 12, B));
    QsAppend(app1, std::string("2026-12-01 10:30:00.000") + pfx + "Session mode: Pve\n2026-12-01 10:30:01.000" + pfx + "CompleteSelectedProfile ProfileId:" + PROF_PVE + " AccountId:1234\n");
    gw(QsRec("2026-12-01 10:31:00.000", 12, A));
    g_notice.clear(); g_qsStateLoaded = false; g_qsOff.clear(); g_qsApp.clear(); g_qsAppOff.clear(); g_qsCurFolder.clear();
    QuestAutoSyncTick();
    CHECK(g_qsLastTickEvents == 6, L"live: 6 quest events read from a log the game holds open (" + std::to_wstring(g_qsLastTickEvents) + L")");
    CHECK(st(1, L"QS Alpha") == L"done" && st(1, L"QS Bravo") == L"done" && inFile(1, L"QS Alpha") == L"done", L"live: finished (12) -> Done in the PvP tab, saved to quests_pvp.json");
    CHECK(st(1, L"QS Foxtrot") == L"failed", L"live: failed (11) -> Failed");
    CHECK(st(1, L"QS Charlie") == L"available", L"live: started (10) only logged, status unchanged");
    CHECK(st(0, L"QS Alpha") == L"done" && inFile(0, L"QS Alpha") == L"done", L"mode switch: event after 'Session mode: Pve' went to the PvE tab");
    CHECK(st(2, L"QS Sierra") == L"available", L"mode switch: Seasonal tab untouched");
    CHECK(g_notice.rfind(L"Quest done (auto): ", 0) == 0, L"toast: \"" + g_notice + L"\"");
    { bool objs = true; for (auto& q : g_qc[1].q) if (q.name == L"QS Alpha") for (auto& o : q.objs) objs &= o.done; CHECK(objs, L"auto Done ticks the objectives like Mark complete"); }
    {   // ---- offset resume
        QsAppend(app1, std::string("2026-12-01 10:31:30.000") + pfx + "Session mode: Regular\n2026-12-01 10:31:31.000" + pfx + "PrepareSelectedProfileLocally ProfileId:" + PROF_PVP + " AccountId:1234\n");   // back to PvP for the rest
        unsigned long long sz = 0; std::string tmp; QsReadFrom(push1, 0, tmp, sz); std::wstring key = F1 + L"\\" + F1.substr(4) + L" push-notifications_000.log";
        std::string stf; ReadAll(dd + L"\\autosync_state.txt", stf); CHECK(g_qsOff[key] == sz && stf.find(std::to_string(sz)) != std::string::npos, L"offset: saved offset = file size (" + std::to_wstring(sz) + L") in autosync_state.txt");
        std::string rec = QsRec("2026-12-01 10:32:00.000", 12, C); gw(rec.substr(0, rec.size() / 2)); QuestAutoSyncTick();
        CHECK(st(1, L"QS Charlie") == L"available" && g_qsOff[key] == sz, L"offset: half-written record waits (offset unchanged)");
        gw(rec.substr(rec.size() / 2)); QuestAutoSyncTick(); CHECK(st(1, L"QS Charlie") == L"done" && g_qsLastTickEvents == 1, L"offset: completed record applied once (" + std::to_wstring(g_qsLastTickEvents) + L" new event)");
        QuestAutoSyncTick(); CHECK(g_qsLastTickEvents == 0, L"offset: next poll reads nothing new");
        g_qsStateLoaded = false; g_qsOff.clear(); g_qsApp.clear(); g_qsAppOff.clear(); g_qsCurFolder.clear(); QuestAutoSyncTick();
        CHECK(g_qsLastTickEvents == 0, L"offset: after a restart (state reloaded from disk) no line is applied again"); }
    {   // ---- manual override through the real Quests panel
        QuestOpen(1); QPump(150); bool sel = QSelectByName(L"QS Alpha"); QClick(g_qHwnd, QC_DONE); QPump(50);
        Quest* a = QsFind(g_qc[1].q, A); CHECK(sel && a && a->status != L"done" && QsOverridden(*a), L"override: Reopen in the Quests panel records autosyncOverride");
        JV r; QFileQuests(1, r); const JV* fq = QFindInFile(r, L"QS Alpha"); const JV* ov = fq ? fq->get("autosyncOverride") : nullptr; CHECK(ov && ov->t == JV::BOOL && ov->b, L"override: saved in quests_pvp.json");
        HWND cbx = GetDlgItem(g_qHwnd, QC_AUTOSYNC), pb = GetDlgItem(g_qHwnd, QC_PASTLOGS); wchar_t t1[96] = {}, t2[96] = {}; GetWindowTextW(cbx, t1, 96); GetWindowTextW(pb, t2, 96);
        CHECK(cbx && wcscmp(t1, L"Auto-sync quests from game logs") == 0 && SendMessageW(cbx, BM_GETCHECK, 0, 0) == BST_CHECKED, L"panel: checkbox \"" + std::wstring(t1) + L"\" is on (default)");
        CHECK(pb && wcscmp(t2, L"Read past logs...") == 0, L"panel: button \"" + std::wstring(t2) + L"\"");
        SendMessageW(cbx, BM_SETCHECK, BST_UNCHECKED, 0); QClick(g_qHwnd, QC_AUTOSYNC); CHECK(!QsOn() && IniGet(g_ini, L"quests", L"autosync", L"") == L"0", L"setting: unticking writes [quests] autosync=0");
        gw(QsRec("2026-12-01 10:40:00.000", 12, D)); QuestAutoSyncTick(); CHECK(st(1, L"QS Delta") == L"available" && g_qsLastTickEvents == 0, L"setting: off -> nothing read or applied");
        SendMessageW(cbx, BM_SETCHECK, BST_CHECKED, 0); QClick(g_qHwnd, QC_AUTOSYNC); CHECK(QsOn() && IniGet(g_ini, L"quests", L"autosync", L"") == L"1", L"setting: ticking writes [quests] autosync=1");
        QuestAutoSyncTick(); CHECK(st(1, L"QS Delta") == L"done", L"setting: back on -> the waiting line is applied");
        CloseHandle(game); game = nullptr;
        Sleep(30); std::wstring f2 = logs + L"\\" + F2; QMkDirs(f2); std::wstring app2 = f2 + L"\\2026.12.02_11-00-00_1.3.6.0.49400 application_000.log", push2 = f2 + L"\\2026.12.02_11-00-00_1.3.6.0.49400 push-notifications_000.log";
        QsAppend(app2, "2026-12-02 11:00:01.000|1.3.6.0.49400|Info|application|Session mode: Regular\n2026-12-02 11:00:02.000|1.3.6.0.49400|Info|application|CompleteSelectedProfile ProfileId:" + std::string(PROF_PVP) + " AccountId:1234\n");
        QsAppend(push2, QsRec("2026-12-02 11:05:00.000", 12, A) + QsRec("2026-12-02 11:06:00.000", 12, "aaaaaaaaaaaaaaaaaaaaaaaa"));
        QuestAutoSyncTick(); a = QsFind(g_qc[1].q, A);
        CHECK(g_qsCurFolder == F2 && g_qsLastTickEvents == 2, L"new session folder picked up (" + g_qsCurFolder + L")");
        CHECK(a && a->status != L"done", L"override: a later 'finished' line for the reopened quest leaves it open");
        SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); QPump(80); }
    {   // ---- Read past logs
        QsPast P; QsScanAll(logs, P);
        CHECK(P.folders.size() == 2 && P.groups.size() == 2, L"past: 2 session folders, 2 profile groups (" + std::to_wstring(P.groups.size()) + L")");
        int gp = -1; for (int g = 0; g < (int)P.groups.size(); g++) if (P.groups[g].tab == 1 && P.groups[g].prof == PROF_PVP) gp = g;
        CHECK(gp >= 0 && P.groups[gp].sessions.size() == 2 && P.groups[gp].finished == 7, L"past: PvP group has 2 sessions, 7 finished events");
        reset(); { Quest* a = QsFind(g_qc[1].q, A); QsMarkReopened(*a); a->status = L"active"; QSave(1); }
        QsStats pv = QsPreview(P, gp, 0); CHECK(pv.done == 3 && pv.failed == 1 && pv.over == 2 && pv.unknown == 2, L"past: preview from the first session = " + std::to_wstring(pv.done) + L" done, " + std::to_wstring(pv.failed) + L" failed, " + std::to_wstring(pv.over) + L" kept open, " + std::to_wstring(pv.unknown) + L" unknown");
        CHECK(QsPreviewText(P, gp, 0, pv).find(L"3 from logs + 0 inferred from later quests") != std::wstring::npos, L"past: preview text \"" + QsPreviewText(P, gp, 0, pv).substr(0, 60) + L"\"");
        CHECK(st(1, L"QS Bravo") == L"available", L"past: preview changes nothing");
        QsStats p2 = QsPreview(P, gp, P.groups[gp].sessions[1]); CHECK(p2.done == 0 && p2.over == 1 && p2.unknown == 1, L"past: start point = second session -> only its events");
        std::wstring bk; QsStats ap = QsApplyPast(P, gp, 0, bk);
        CHECK(!bk.empty() && bk.find(dd + L"\\backup\\") == 0 && GetFileAttributesW((bk + L"\\quests_pve.json").c_str()) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW((bk + L"\\quests_pvp.json").c_str()) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW((bk + L"\\quests_pvp_season.json").c_str()) != INVALID_FILE_ATTRIBUTES, L"past: backup of all 3 quest files in " + bk);
        CHECK(ap.done == 3 && inFile(1, L"QS Bravo") == L"done" && inFile(1, L"QS Foxtrot") == L"failed" && inFile(1, L"QS Alpha") == L"active" && inFile(0, L"QS Alpha") == L"available", L"past: applied to PvP only; reopened quest kept open; PvE untouched");
        reset(); QuestOpen(1); QPump(100); int lbn = -1; std::wstring prevTxt;
        g_qsPastHook = [&](HWND h) { lbn = (int)SendMessageW(GetDlgItem(h, QP_LIST), LB_GETCOUNT, 0, 0); for (int g = 0; g < lbn; g++) { SendMessageW(GetDlgItem(h, QP_LIST), LB_SETCURSEL, g, 0); QsDlgFill(h, (QsDlg*)GetWindowLongPtrW(h, GWLP_USERDATA)); wchar_t b[512] = {}; GetWindowTextW(GetDlgItem(h, QP_PREV), b, 512); if (wcsstr(b, L"PvP tab")) prevTxt = b; }
            SendMessageW(h, WM_COMMAND, MAKEWPARAM(QP_CLOSE, BN_CLICKED), 0); };
        QClick(g_qHwnd, QC_PASTLOGS); g_qsPastHook = nullptr;
        CHECK(lbn >= 2 && prevTxt.find(L"inferred from later quests will be marked done in the PvP tab") != std::wstring::npos, L"past: dialog from the Quests panel lists 2 profiles; preview \"" + prevTxt.substr(0, prevTxt.find(L'\r')) + L"\"");
        CHECK(st(1, L"QS Bravo") == L"available", L"past: closing the dialog without Apply changes nothing");
        SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); QPump(80); }

    {   // ---- fix checks: banner-row layout at several menu scales, clip siblings, Read past logs dialog visible and on top
        QuestOpen(1); QPump(120); int oldDpi = g_qDpi; bool layoutOk = true, clipOk = true; std::wstring lay;
        for (int pct : {100, 125, 150, 175, 200, 250}) { g_qDpi = MulDiv(96, pct, 100); QMakeFonts(); QSetFonts(g_qHwnd);
            SetWindowPos(g_qHwnd, nullptr, 0, 0, QS(1180), QS(760), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); QLayout(); QPump(30);
            const int ids[] = {QC_AUTOSYNC, QC_PASTLOGS, QC_REFRESH, QC_BANNER, QC_LIST, QC_SHOWMAP, QC_CLEARMAP, QC_FOLLOW}; RECT rr[8];
            for (int i = 0; i < 8; i++) { HWND c = GetDlgItem(g_qHwnd, ids[i]); GetWindowRect(c, &rr[i]); MapWindowPoints(nullptr, g_qHwnd, (POINT*)&rr[i], 2);
                if (!(GetWindowLongPtrW(c, GWL_STYLE) & WS_CLIPSIBLINGS)) clipOk = false; }
            for (int i = 0; i < 8; i++) for (int j = i + 1; j < 8; j++) { RECT x; if (IntersectRect(&x, &rr[i], &rr[j])) { layoutOk = false; lay += L" " + std::to_wstring(pct) + L"%:" + std::to_wstring(ids[i]) + L"/" + std::to_wstring(ids[j]); } }
            for (int i = 1; i < 3; i++) { POINT p = {(rr[i].left + rr[i].right) / 2, (rr[i].top + rr[i].bottom) / 2}; if (ChildWindowFromPointEx(g_qHwnd, p, CWP_SKIPINVISIBLE) != GetDlgItem(g_qHwnd, ids[i])) { layoutOk = false; lay += L" hit" + std::to_wstring(pct); } } }
        g_qDpi = oldDpi; QMakeFonts(); QSetFonts(g_qHwnd); QLayout(); QPump(30);
        CHECK(layoutOk, L"layout: auto-sync checkbox, Read past logs, Update quests, banner, list and right-hand buttons never overlap at menu size 100-250%, and clicks land on the buttons" + lay);
        CHECK(clipOk, L"layout: those controls have WS_CLIPSIBLINGS");
        SetWindowPos(g_qHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        bool vis = false, top = false, owned = false, inside = false, centred = false; std::wstring dt;
        g_qsPastHook = [&](HWND h) { vis = IsWindowVisible(h); top = (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; owned = GetWindow(h, GW_OWNER) == g_qHwnd;
            RECT d, o; GetWindowRect(h, &d); GetWindowRect(g_qHwnd, &o); MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
            inside = d.left >= mi.rcWork.left && d.top >= mi.rcWork.top && d.right <= mi.rcWork.right && d.bottom <= mi.rcWork.bottom;
            centred = abs((d.left + d.right) - (o.left + o.right)) <= 2 && abs((d.top + d.bottom) - (o.top + o.bottom)) <= 2;
            dt = L"visible=" + std::to_wstring(vis) + L" topmost=" + std::to_wstring(top) + L" owned=" + std::to_wstring(owned) + L" on screen=" + std::to_wstring(inside) + L" centred=" + std::to_wstring(centred);
            SendMessageW(h, WM_COMMAND, MAKEWPARAM(QP_CLOSE, BN_CLICKED), 0); };
        QClick(g_qHwnd, QC_PASTLOGS); g_qsPastHook = nullptr;
        CHECK(vis && top && owned && inside, L"dialog: Read past logs opens visible, owned by the Quests window, topmost while it is topmost, fully on screen (" + dt + L")");
        CHECK(centred, L"dialog: centred on the Quests window");
        SetWindowPos(g_qHwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); QPump(80); }
    {   // ---- prerequisite inference
        auto mk2 = [&](const wchar_t* name, const char* tid) { Quest q; q.id = QNewId(L"local-"); q.taskId = QW(tid); q.source = L"tarkov.dev"; q.name = name; q.trader = L"X"; q.status = L"available"; q.extra = JV::Obj(); return q; };
        auto setupTab = [&]() { for (int c = 0; c < 3; c++) { g_qc[c].q.clear(); g_qc[c].loaded = true; g_qc[c].err.clear(); }
            g_qc[1].q = {mk2(L"Gunsmith Master - Part 9", "5b47825886f77468074618d3"), mk2(L"Gunsmith Master - Part 10", "64f83bb69878a0569d6ecfbe"), mk2(L"Gunsmith Master - Part 11", "64f83bcdde58fc437700d8fa"), mk2(L"Gunsmith Master - Part 12", "676529af9c90953d090882e7"),
                         mk2(L"Postponed Reward [PVP ZONE]", "67e993f5ed537409f009da75"), mk2(L"Surprise Gift [PVP ZONE]", "67e993b1ac26bf29380a320b"), mk2(L"Setup", "5c1234c286f77406fa13baeb"), mk2(L"QS Alpha", A)};
            g_qc[0].q = {mk2(L"QS Alpha", A)}; for (int c = 0; c < 3; c++) QSave(c); };
        DeleteFileW(QsSkipFile().c_str());
        // past logs: only "started" for Part 12 and Postponed Reward
        std::wstring FI = L"log_2026.12.03_12-00-00_1.3.6.0.49400", fi = logs + L"\\" + FI; QMkDirs(fi);
        QsAppend(fi + L"\\2026.12.03_12-00-00_1.3.6.0.49400 application_000.log", "2026-12-03 12:00:01.000|1.3.6.0.49400|Info|application|Session mode: Regular\n2026-12-03 12:00:02.000|1.3.6.0.49400|Info|application|CompleteSelectedProfile ProfileId:" + std::string(PROF_PVP) + " AccountId:1234\n");
        QsAppend(fi + L"\\2026.12.03_12-00-00_1.3.6.0.49400 push-notifications_000.log", QsRec("2026-12-03 12:05:00.000", 10, "676529af9c90953d090882e7", " description") + QsRec("2026-12-03 12:06:00.000", 10, "67e993f5ed537409f009da75", " description"));
        setupTab(); QsPast P; QsScanAll(logs, P); int gp = -1; for (int g = 0; g < (int)P.groups.size(); g++) if (P.groups[g].tab == 1 && P.groups[g].prof == PROF_PVP) gp = g;
        QsStats pv = QsPreview(P, gp, 0); std::wstring pt = QsPreviewText(P, gp, 0, pv);
        CHECK(pv.inferred >= 3 && st(1, L"Gunsmith Master - Part 11") == L"available", L"infer: started Gunsmith Master - Part 12 -> " + std::to_wstring(pv.inferred) + L" inferred (parts 11, 10, 9), preview changes nothing");
        CHECK(pt.find(L"inferred from later quests will be marked done") != std::wstring::npos, L"infer: preview line \"N from logs + M inferred from later quests\"");
        CHECK(pv.infExcl == 1 && st(1, L"Surprise Gift [PVP ZONE]") == L"available" && pt.find(L"exclusive branches): Surprise Gift") != std::wstring::npos, L"infer: exclusive branch Surprise Gift is not inferred and is listed in the preview");
        // skip list: default Setup; custom file skips Part 11 but the walk continues to Part 10 and 9
        { HANDLE h = CreateFileW(QsSkipFile().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); const char* s = "# skip\nGunsmith Master - Part 11\n"; DWORD wr; WriteFile(h, s, (DWORD)strlen(s), &wr, nullptr); if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
        QsStats ps = QsPreview(P, gp, 0); std::wstring pst = QsPreviewText(P, gp, 0, ps);
        CHECK(ps.inferred == pv.inferred - 1 && ps.infSkip == 1 && pst.find(L"skip list): Gunsmith Master - Part 11") != std::wstring::npos, L"infer: skip list quest not inferred but shown; chain continues past it (" + std::to_wstring(ps.inferred) + L" inferred)");
        DeleteFileW(QsSkipFile().c_str());
        // manual override on an inferred quest
        setupTab(); { Quest* q = nullptr; for (auto& x : g_qc[1].q) if (x.name == L"Gunsmith Master - Part 10") q = &x; QsMarkReopened(*q); q->status = L"active"; QSave(1); }
        std::wstring bk; QsStats ap = QsApplyPast(P, gp, 0, bk);
        CHECK(ap.inferred == 2 && inFile(1, L"Gunsmith Master - Part 11") == L"done" && inFile(1, L"Gunsmith Master - Part 10") == L"active" && inFile(1, L"Gunsmith Master - Part 9") == L"done" && inFile(1, L"Gunsmith Master - Part 12") == L"available", L"infer: applied; reopened Part 10 kept open; started Part 12 itself not marked done");
        // live: a new started event infers the chain
        setupTab(); std::wstring F3 = L"log_2026.12.04_13-00-00_1.3.6.0.49400", f3 = logs + L"\\" + F3; Sleep(30); QMkDirs(f3);
        QsAppend(f3 + L"\\2026.12.04_13-00-00_1.3.6.0.49400 application_000.log", "2026-12-04 13:00:01.000|1.3.6.0.49400|Info|application|Session mode: Regular\n2026-12-04 13:00:02.000|1.3.6.0.49400|Info|application|CompleteSelectedProfile ProfileId:" + std::string(PROF_PVP) + " AccountId:1234\n");
        QsAppend(f3 + L"\\2026.12.04_13-00-00_1.3.6.0.49400 push-notifications_000.log", QsRec("2026-12-04 13:05:00.000", 10, "64f83bcdde58fc437700d8fa", " description"));
        g_qsStateLoaded = false; g_qsOff.clear(); g_qsApp.clear(); g_qsAppOff.clear(); g_qsCurFolder.clear(); QuestAutoSyncTick();
        CHECK(g_qsCurFolder == F3 && inFile(1, L"Gunsmith Master - Part 10") == L"done" && inFile(1, L"Gunsmith Master - Part 9") == L"done" && inFile(1, L"Gunsmith Master - Part 11") == L"available", L"infer live: started Part 11 -> Parts 10 and 9 marked done, Part 11 stays open"); }
    {   // ---- furthest-done rule (per trader, level/XP position)
        auto mk3 = [&](const wchar_t* name, const char* tid, const wchar_t* trader) { Quest q; q.id = QNewId(L"local-"); q.taskId = QW(tid); q.source = L"tarkov.dev"; q.name = name; q.trader = trader; q.status = L"locked"; q.extra = JV::Obj(); return q; };
        for (int c = 0; c < 3; c++) { g_qc[c].q.clear(); g_qc[c].loaded = true; g_qc[c].err.clear(); }
        g_qc[1].q = {mk3(L"Luxurious Life", "657315e1dccd301f1301416a", L"Prapor"), mk3(L"Background Check", "5936da9e86f7742d65037edf", L"Prapor"), mk3(L"Best Job in the World", "63a9ae24009ffc6a551631a5", L"Prapor"),
                     mk3(L"Oil Run", "59c124d686f774189b3c843f", L"Prapor"), mk3(L"Job for a Patriot", "64f5deac39e45b527a7c4232", L"Prapor"),
                     mk3(L"Setup", "5c1234c286f77406fa13baeb", L"Skier"), mk3(L"Collector", "5c51aac186f77432ea65c552", L"Fence"),
                     mk3(L"New Beginning", "6761f28a022f60bb320f3e95", L"Ragman"), mk3(L"Drip-Out - Part 1", "6613f3007f6666d56807c929", L"Ragman")};
        g_qc[1].q[4].status = L"active"; g_qc[0].q = {mk3(L"Luxurious Life", "657315e1dccd301f1301416a", L"Prapor")}; QsMarkReopened(g_qc[1].q[1]); for (int c = 0; c < 3; c++) QSave(c);
        std::wstring ff = logs + L"\\" + F2;   // reuse an existing session folder so the read-only file count stays the same
        QsAppend(ff + L"\\2026.12.02_11-00-00_1.3.6.0.49400 application_000.log", "2026-12-05 14:00:01.000|1.3.6.0.49400|Info|application|Session mode: Regular\n2026-12-05 14:00:02.000|1.3.6.0.49400|Info|application|CompleteSelectedProfile ProfileId:" + std::string(PROF_PVP) + " AccountId:1234\n");
        QsAppend(ff + L"\\2026.12.02_11-00-00_1.3.6.0.49400 push-notifications_000.log", QsRec("2026-12-05 14:05:00.000", 12, "64f5deac39e45b527a7c4232", " description") + QsRec("2026-12-05 14:06:00.000", 10, "6613f3007f6666d56807c929", " description"));
        DeleteFileW(QsSkipFile().c_str());
        QsPast P; QsScanAll(logs, P); int gp = -1; for (int g = 0; g < (int)P.groups.size(); g++) if (P.groups[g].tab == 1 && P.groups[g].prof == PROF_PVP) gp = g;
        QsStats pv = QsPreview(P, gp, 0); auto has = [&](const wchar_t* n) { for (auto& x : pv.fdNames) if (x == std::wstring(n) + L" (PvP)") return true; return false; };
CHECK(has(L"Luxurious Life"), L"furthest: Prapor anchor Job for a Patriot -> Luxurious Life (early Prapor starter, like Debut) inferred done in preview, nothing written (" + std::to_wstring(pv.infFurthest) + L" furthest-done) ");
        CHECK(!has(L"Best Job in the World") && !has(L"Oil Run"), L"furthest: level-0 late quest Best Job in the World and faction-only Oil Run not inferred");
        CHECK(!has(L"Background Check") && !has(L"Job for a Patriot"), L"furthest: quest reopened by hand (Background Check) and the started/finished anchor itself are not inferred");
        CHECK(!has(L"Setup") && !has(L"Collector"), L"furthest: skip-list Setup and Fence/kappa Collector not inferred");
        CHECK(has(L"New Beginning") && pv.infFurthest == 2, L"furthest: Ragman anchor Drip-Out - Part 1 -> New Beginning (L25) inferred too, nothing else (" + std::to_wstring(pv.infFurthest) + L")");
        CHECK(st(0, L"Luxurious Life") == L"locked", L"furthest: PvE tab untouched by the PvP profile"); }
    {   // ---- the game logs were only read
        unsigned long long s1 = 0, s2 = 0; std::string a1, a2; QsReadFrom(push1, 0, a1, s1); QsReadFrom(logs + L"\\" + F2 + L"\\2026.12.02_11-00-00_1.3.6.0.49400 push-notifications_000.log", 0, a2, s2);
        int nfiles = 0; for (auto& f : QsFolders(logs)) nfiles += (int)QsFiles(logs + L"\\" + f.name, L"*").size();
        CHECK(nfiles == 8 && a1.find("10:40:00.000") != std::string::npos && a1.find("autosync") == std::string::npos, L"read only: log folders still hold exactly the 4 files the test wrote, nothing added by MMQ"); }
    IniSet(L"quests", L"autosync", oldIni.empty() ? L"1" : oldIni.c_str());
    g_qsLogsOverride.clear(); g_qDataOverride.clear(); g_qBackupOverride.clear(); g_qsStateLoaded = false; g_qsOff.clear(); g_qsApp.clear(); g_qsAppOff.clear(); g_qsCurFolder.clear(); for (int c = 0; c < 3; c++) g_qc[c].loaded = false;
    { FILE* f = _wfopen((outdir + L"\\questsync_selftest.txt").c_str(), L"w, ccs=UTF-8");
      if (f) { fwprintf(f, L"Mini Map Quest - quest auto-sync self test  %ls\n%d checks, %d failed\n\n", QNow().c_str(), checks, fails); for (auto& s : res) fwprintf(f, L"%ls\n", s.c_str()); fclose(f); } }
    Log(L"---- questsync selftest end: %d checks, %d failed", checks, fails); g_qTest = false; return fails ? 2 : 0; }

// --questsync-preview <logs> <data> <out.txt>: dry run of Read past logs against copies (nothing is applied or written to <data>).
static int QuestSyncPreviewCli(const std::wstring& logs, const std::wstring& data, const std::wstring& out) {
    g_qTest = true; g_qDataOverride = data; g_qsLogsOverride = logs; for (int c = 0; c < 3; c++) { g_qc[c].q.clear(); g_qc[c].loaded = false; } QEnsureLoaded();
    QsPast P; QsScanAll(logs, P); std::string o = "folders " + std::to_string(P.folders.size()) + ", events " + std::to_string(P.evs.size()) + ", groups " + std::to_string(P.groups.size()) + "\n";
    for (int c = 0; c < 3; c++) o += QU8(g_qc[c].label) + ": " + std::to_string(g_qc[c].q.size()) + " quests loaded\n";
    for (int g = 0; g < (int)P.groups.size(); g++) { const auto& G = P.groups[g]; o += "\n== " + QU8(QsGroupLabel(P, g)) + "\n   started " + std::to_string(G.started) + ", finished " + std::to_string(G.finished) + ", failed " + std::to_string(G.failed) + "\n";
        QsStats s = QsPreview(P, g, G.sessions.front()); o += "   from first session: " + QU8(QsPreviewText(P, g, G.sessions.front(), s)) + "\n   done=" + std::to_string(s.done) + " already=" + std::to_string(s.already) + " failed=" + std::to_string(s.failed) + " kept=" + std::to_string(s.over) + " unknown=" + std::to_string(s.unknown) + "\n   names:";
        for (auto& n : s.doneNames) o += " [" + QU8(n) + "]"; o += "\n   inferred:"; for (auto& n : s.infNames) o += " [" + QU8(n) + "]"; o += "\n   not inferred (skip list):"; for (auto& n : s.infSkipNames) o += " [" + QU8(n) + "]"; o += "\n   not inferred (exclusive): "; for (auto& n : s.infExclNames) o += " [" + QU8(n) + "]"; o += "\n   furthest-done: " + std::to_string(s.infFurthest) + " (chain " + std::to_string(s.infChain) + ")"; for (auto& n : s.fdNames) o += " [" + QU8(n) + "]"; o += "\n   furthest anchors:"; for (auto& n : s.fdAnchors) o += " [" + QU8(n) + "]"; o += "\n   unknown ids:"; for (auto& u : s.unknownIds) o += " " + u; o += "\n"; }
    HANDLE h = CreateFileW(out.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return 1; DWORD wr; WriteFile(h, o.data(), (DWORD)o.size(), &wr, nullptr); CloseHandle(h); return 0; }
// Live inference: evidence = every quest event in all session folders (read only), so quests started earlier still count.
static void QsInferLive(const std::wstring& logs, std::vector<Quest>* tabs[3], QsStats& st, bool dirty[3]) { QsPast allP; QsScanAll(logs, allP); QsInfer(allP.evs, tabs, st, dirty, true); }

static void RaidBackupSelfTest(const std::wstring& outdir, const std::function<void(bool, const std::wstring&)>& C) {
    std::wstring oldDir = g_dir, oldIni = g_ini, oldShots = g_shotDir, oldMap = g_pinsMap;
    std::wstring oldRaid = g_raid, oldManual = g_manual, oldLogMap = g_logMap, oldTrackRaid = g_trkRaid, oldNotice = g_notice;
    auto oldPins = g_pins; auto oldTrk = g_trk; auto oldUndo = g_trkUndo; auto oldRc = g_rc;
    bool oldOn = g_autoSaveRaid, oldAuto = g_backupLimitAuto, oldClear = g_clearOnRaid, oldClearShots = g_clearShots, oldClearTrack = g_clearTrack;
    bool oldNoWrite = g_noPinWrites, oldFresh = g_iniFresh, oldNewSeg = g_trkNewSeg;
    int oldLimit = g_backupLimitGb, oldMenu = g_menu; ULONGLONG oldEdit = g_trkBkT;
    std::wstring d = outdir + L"\\raid_backups_" + std::to_wstring(GetTickCount64());
    QMkDirs(d); g_dir = d; g_ini = d + L"\\MiniMapQuest.ini"; g_shotDir = d + L"\\Screenshots"; QMkDirs(g_shotDir);
    const ULONGLONG G = BACKUP_GB;
    g_backupFakeDisk = true; g_backupFakeDiskOk = true; g_backupFakeTotal = 200 * G; g_backupFakeFree = 100 * G;
    g_backupTestNoRender = true; g_noPinWrites = false; g_rc = RcCfg{};
    std::wstring root = d + L"\\pin_backups";
    std::wstring shotName = L"2026-10-02[10-41]_10.00, 0.00, 20.00_0, 0, 0, 1_9.90 (0).png";
    auto wr = [&](const std::wstring& p, const std::string& body) { FILE* f = _wfopen(p.c_str(), L"wb"); if (f) { fwrite(body.data(), 1, body.size(), f); fclose(f); } };
    auto rd = [&](const std::wstring& p) { std::string b; ReadAll(p, b); return b; };
    auto exists = [&](const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; };
    auto utf16 = [&](const std::string& ascii) {
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, g_ini.c_str()); DeleteFileW(g_ini.c_str());
        std::string b("\xFF\xFE", 2); for (char c : ascii) { b.push_back(c); b.push_back('\0'); } wr(g_ini, b);
    };
    auto load = [&]() { WriteDefaultIni(); g_autoSaveRaid = IniD(L"pins", L"auto_save_raid", 0) != 0; BackupLimitLoad(); };
    auto fill = [&]() {
        g_pinsMap = L"customs"; g_raid = L"old";
        g_pins = {Pin{10, 0, 20, 0, 1, L"t", 12}};
        g_trk = {TPt{10, 0, 20, 0, 1, 1, L"t"}};
        SavePins(); SaveTrack();
    };
    auto count = [&]() { int n = 0; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) { do { if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.') n++; } while (FindNextFileW(h, &fd)); FindClose(h); } return n; };
    auto fakeRaid = [&](const std::wstring& name, int age, size_t bytes) {
        std::wstring p = root + L"\\" + name; QMkDirs(p);
        wr(p + L"\\info.txt", "map=Customs\ndate=2026-01-01\nraid_id=old\nreason=Clear pins\nbacked_up=00:00:00\n");
        wr(p + L"\\data.bin", std::string(bytes, 'x'));
        HANDLE h = CreateFileW(p.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            ULONGLONG t = 132000000000000000ull + (ULONGLONG)age * 1000000000ull;
            FILETIME ft{(DWORD)t, (DWORD)(t >> 32)}; SetFileTime(h, &ft, nullptr, &ft); CloseHandle(h);
        }
        return p;
    };
    wr(g_shotDir + L"\\" + shotName, "screenshot");
    g_clearOnRaid = true; g_clearShots = false; g_clearTrack = false; g_manual = L"auto"; g_logMap = L"customs";

    load();
    C(!g_autoSaveRaid && IniGet(g_ini, L"pins", L"auto_save_raid", L"") == L"0", L"raid backups: fresh install defaults OFF");
    C(g_backupLimitGb == 50 && g_backupLimitAuto, L"raid backups: fresh install limit is 50 GB with auto-delete");
    utf16("[overlay]\r\nopacity=0.9\r\n"); g_autoSaveRaid = true; load();
    C(!g_autoSaveRaid, L"raid backups: existing ini without the key defaults OFF");

    fill(); ClearPins();
    C(g_pins.empty() && g_trk.size() == 1 && rd(PinsFile(L"customs")).find("10.000") == std::string::npos && !exists(root),
      L"raid backups OFF: Clear pins clears pins and keeps the track as configured, without creating pin_backups");
    fill(); g_clearTrack = true; ClearPins(); g_clearTrack = false;
    C(g_pins.empty() && g_trk.empty() && !exists(root), L"raid backups OFF: Clear pins with track clears both and writes no backup");
    fill(); g_raid = L"new"; g_pinsMap = L"woods"; g_trk.clear(); LoadPins(L"customs");
    C(g_pins.empty() && g_trk.empty() && !exists(root), L"raid backups OFF: new raid clears old pins and track without a backup");
    fill(); OnButton(B_TCLRBTN);
    C(g_trk.empty() && !exists(root), L"raid backups OFF: Clear track clears the track without a backup");
    fill(); g_trkBkT = 0; TrkEditBegin(L"test");
    C(!exists(root), L"raid backups OFF: editing a track writes no backup");
    std::wstring direct = BackupPins(L"customs", g_pins, true, g_raid, L"Clear screenshots");
    C(direct.empty() && !exists(root), L"raid backups OFF: central backup writer refuses every reason");
    OnButton(B_OPENSAVE);
    C(!exists(root), L"raid backups OFF: opening a missing save folder does not create it");
    C(!BackupRenderAllowed(root + L"\\missing"), L"raid backups OFF: background route image is not written");

    std::wstring kept = fakeRaid(L"Customs_2026-01-01_0000_day", 1, 4096);
    std::string keptInfo = rd(kept + L"\\info.txt");
    g_backupFakeFree = 2 * G;
    fill(); ClearPins(); BackupLimitEnforce(L"");
    C(count() == 1 && exists(kept) && rd(kept + L"\\info.txt") == keptInfo, L"raid backups OFF: existing backups are kept even when disk space is low");

    // Raid Recap messages when there is no backup.
    std::wstring addon = RcAddonDir(); QMkDirs(addon);
    std::wstring rcScript = RcScript(); wr(rcScript, "test");
    C(RcStatusText().find(L"raid backups are off") != std::wstring::npos, L"Raid Recap status says raid backups are off");
    g_rc.enabled = true; size_t procs = g_rcProcs.size();
    RecapOnBackup(kept, L"customs", L"c", L"Clear pins"); RecapCatchUp();
    C(g_rcProcs.size() == procs, L"Raid Recap: automatic recap does not start while raid backups are off");
    g_rc.enabled = false;
    MoveFileW(root.c_str(), (d + L"\\saved_root").c_str());
    g_notice.clear(); RecapTrayCmd(ID_RC_NOW);
    C(g_notice.find(L"Raid backups are off") != std::wstring::npos && !exists(root), L"Raid Recap: no backups and backups off gives an explanatory notice");
    MoveFileW((d + L"\\saved_root").c_str(), root.c_str());
    DeleteFileW(rcScript.c_str());

    g_backupFakeFree = 100 * G;
    IniSet(L"pins", L"backup_limit_gb", L"0"); IniSet(L"pins", L"backup_limit_autodelete", L"0"); BackupLimitLoad();
    g_menu = 10; OnButton(B_AUTOSAVE);
    C(g_autoSaveRaid && g_backupLimitGb == 50 && g_backupLimitAuto &&
      IniGet(g_ini, L"pins", L"auto_save_raid", L"") == L"1" && IniGet(g_ini, L"pins", L"backup_limit_gb", L"") == L"50" &&
      IniGet(g_ini, L"pins", L"backup_limit_autodelete", L"") == L"1", L"raid backups: switching on sets and saves 50 GB auto-delete");

    bool menus = true;
    for (int menu : {4, 10}) {
        g_menu = menu; RectF panel; auto items = MenuItems0(1600, 1200, FindMap(L"customs"), panel); int found = 0;
        for (auto& b : items) if (b.id == B_AUTOSAVE) {
            found++;
            if (b.label != RAID_BACKUP_LABEL || !b.lit || b.layer != -5 || TextW(b.label, 12.f, false) > b.r.Width - 22 ||
                b.r.Y + b.r.Height > panel.Y + panel.Height) menus = false;
        }
        if (found != 1) menus = false;
    }
    C(menus, L"raid backups: Map Control and Markers show the labeled checkbox, checked and wide enough");

    fill(); ClearPins();
    std::wstring made;
    {
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) { do { std::wstring p = root + L"\\" + fd.cFileName;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.' && p != kept) made = p;
        } while (FindNextFileW(h, &fd)); FindClose(h); }
    }
    C(g_pins.empty() && count() == 2 && !made.empty() && exists(made + L"\\customs.txt") && exists(made + L"\\info.txt") &&
      exists(made + L"\\screenshots\\" + shotName), L"raid backups ON: Clear pins saves pins and copies the matching screenshot");
    if (!made.empty()) BackupRemoveTree(made);
    fill(); std::wstring clearTrackBackup = BackupPins(L"customs", g_pins, true, g_raid, L"Track edit");
    C(!clearTrackBackup.empty() && exists(clearTrackBackup + L"\\customs.track.txt"), L"raid backups ON: track snapshot is saved when requested");
    if (!clearTrackBackup.empty()) BackupRemoveTree(clearTrackBackup);

    BackupLimitLoad();
    C(g_backupLimitGb == 50 && g_backupLimitAuto, L"raid backups: 50 GB limit reloads from the ini");
    for (int lim : {5, 10, 20, 50}) {
        IniSet(L"pins", L"backup_limit_gb", std::to_wstring(lim)); BackupLimitLoad();
        C(g_backupLimitGb == lim, L"raid backups: " + std::to_wstring(lim) + L" GB limit is accepted");
    }

    // Effective limit with simulated free space.
    g_backupFakeTotal = 200 * G; g_backupFakeFree = 30 * G;
    g_backupLimitGb = 50; g_backupLimitAuto = true;
    std::wstring label = BackupLimitText();
    C(label.find(L"50 GB (auto-delete)") != std::wstring::npos && label.find(L"effective 20 GB (disk space)") != std::wstring::npos,
      L"raid backups: 30 GB free shows an effective 20 GB limit: " + label);
    g_backupFakeFree = 100 * G; label = BackupLimitText();
    C(label == L"Size limit: 50 GB (auto-delete)", L"raid backups: plenty of free space shows the configured limit: " + label);
    g_backupLimitGb = 0; g_backupFakeFree = 30 * G;
    C(BackupLimitText().find(L"effective 20 GB (disk space)") != std::wstring::npos, L"raid backups: free-disk reserve also limits backups when the size limit is Off");
    C(BackupDiskFloor(100 * G) == 10 * G && BackupDiskFloor(200 * G) == 10 * G && BackupDiskFloor(2000 * G) == 100 * G,
      L"raid backups: free-disk reserve is the larger of 10 GB and 5% of the drive");
    C(count() == 1, L"raid backups: reading the effective limit deletes nothing");

    std::wstring second = fakeRaid(L"Customs_2026-01-02_0000_day", 2, 1024 * 1024);
    std::wstring third = fakeRaid(L"Customs_2026-01-03_0000_day", 3, 1024 * 1024);
    std::wstring fourth = fakeRaid(L"Customs_2026-01-04_0000_day", 4, 1024 * 1024);
    std::wstring unrelated = root + L"\\unrelated"; QMkDirs(unrelated); wr(unrelated + L"\\notes.txt", "keep");

    // Warn-only size limits do not disable the mandatory free-disk reserve.
    g_backupLimitGb = 50; g_backupLimitAuto = false;
    g_backupFakeFree = 10 * G - 512 * 1024;
    BackupLimitEnforce(L"");
    C(!exists(kept) && !exists(second) && exists(third) && exists(fourth) && g_backupFakeFree >= 10 * G,
      L"raid backups: limit check deletes the oldest backups only until the free-disk reserve is restored");

    g_backupFakeTotal = 2000 * G; g_backupFakeFree = 100 * G - 512 * 1024;
    BackupLimitEnforce(fourth);
    C(!exists(third) && exists(fourth), L"raid backups: 5% reserve on a large drive deletes the oldest backup and keeps the protected one");

    g_backupFakeTotal = 200 * G; g_backupLimitGb = 0; g_backupLimitAuto = false;
    {
        HANDLE h = CreateFileW((fourth + L"\\large.bin").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD ret = 0;
            if (DeviceIoControl(h, 0x000900C4, nullptr, 0, nullptr, 0, &ret, nullptr)) {
                LARGE_INTEGER li; li.QuadPart = 64ll << 20;
                if (SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) SetEndOfFile(h);
            }
            CloseHandle(h);
        }
    }
    g_backupFakeFree = 10 * G + 1024;
    fill(); std::wstring pre = BackupPins(L"customs", g_pins, true, g_raid, L"Clear pins");
    C(!pre.empty() && !exists(fourth) && g_pins.size() == 1, L"raid backups: before writing, estimated backup size frees space by deleting old backups");
    if (!pre.empty()) BackupRemoveTree(pre);

    std::wstring small = fakeRaid(L"Customs_2026-01-05_0000_day", 5, 4096);
    g_backupFakeFree = 9 * G;
    fill(); ClearPins();
    C(g_pins.empty() && !exists(small) && count() == 1 && exists(unrelated + L"\\notes.txt") &&
      g_notice.find(L"Raid backup skipped: low disk space") != std::wstring::npos,
      L"raid backups: insufficient space skips the backup, still clears pins, keeps unrelated folders and shows a visual notice");
    fill(); g_raid = L"new"; g_pinsMap = L"woods"; g_trk.clear(); LoadPins(L"customs");
    C(g_pins.empty() && g_trk.empty() && count() == 1, L"raid backups: low disk space during a new raid skips backup and clears normally");
    g_backupFakeDiskOk = false; fill();
    C(BackupPins(L"customs", g_pins, true, g_raid, L"Clear pins").empty() && count() == 1, L"raid backups: unknown disk space skips the backup safely");
    g_backupFakeDiskOk = true;

    // Sparse files test the 50 GB cap without allocating 50 GB.
    g_backupFakeTotal = 2000 * G; g_backupFakeFree = 1000 * G;
    auto sparse = [&](const std::wstring& p, ULONGLONG size) {
        HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD ret = 0; bool ok = DeviceIoControl(h, 0x000900C4 /* FSCTL_SET_SPARSE */, nullptr, 0, nullptr, 0, &ret, nullptr) != 0;
        if (ok) { LARGE_INTEGER li; li.QuadPart = (LONGLONG)size; ok = SetFilePointerEx(h, li, nullptr, FILE_BEGIN) && SetEndOfFile(h); }
        CloseHandle(h); if (!ok) DeleteFileW(p.c_str()); return ok;
    };
    std::wstring a = fakeRaid(L"Customs_2026-02-01_0000_day", 1, 1);
    std::wstring b = fakeRaid(L"Customs_2026-02-02_0000_day", 2, 1);
    std::wstring c = fakeRaid(L"Customs_2026-02-03_0000_day", 3, 1);
    bool sp = sparse(a + L"\\large.bin", 21 * G) && sparse(b + L"\\large.bin", 21 * G) && sparse(c + L"\\large.bin", 21 * G);
    if (sp) {
        g_backupLimitGb = 50; g_backupLimitAuto = false; BackupLimitEnforce(c);
        C(exists(a) && exists(b) && exists(c), L"raid backups: warn-only size limit keeps backups when disk space is sufficient");
        g_backupLimitAuto = true; BackupLimitEnforce(c);
        C(!exists(a) && exists(b) && exists(c), L"raid backups: 50 GB auto-delete removes only the oldest backup needed");
        fill(); std::wstring next = BackupPins(L"customs", g_pins, true, g_raid, L"Clear pins");
        C(!next.empty() && BackupDirSize(root) <= 50 * G, L"raid backups: a new backup stays within the 50 GB limit");
    } else {
        C(false, L"raid backups: could not create sparse test files for the 50 GB limit");
    }

    g_menu = 10; OnButton(B_AUTOSAVE);
    C(!g_autoSaveRaid && IniGet(g_ini, L"pins", L"auto_save_raid", L"") == L"0" && exists(unrelated), L"raid backups: switching off saves OFF and keeps remaining folders");

    utf16("[overlay]\r\nopacity=0.8\r\n[pins]\r\nauto_save_raid=1\r\nbackup_limit_gb=0\r\nbackup_limit_autodelete=0\r\n");
    wr(g_ini + L".pending-raid-backups-off", "1");
    BackupApplyPending();
    std::string ini = rd(g_ini);
    C(!g_autoSaveRaid && IniGet(g_ini, L"pins", L"auto_save_raid", L"") == L"0" &&
      IniGet(g_ini, L"pins", L"backup_limit_gb", L"") == L"50" && IniGet(g_ini, L"pins", L"backup_limit_autodelete", L"") == L"1" &&
      IniGet(g_ini, L"overlay", L"opacity", L"") == L"0.8" && ini.size() >= 2 && (unsigned char)ini[0] == 0xFF && (unsigned char)ini[1] == 0xFE &&
      !exists(g_ini + L".pending-raid-backups-off"), L"raid backups: queued change applies once and preserves UTF-16 and other settings");
    IniSet(L"pins", L"auto_save_raid", L"1"); g_autoSaveRaid = true; BackupApplyPending();
    C(g_autoSaveRaid, L"raid backups: consumed queued change does not override a later choice");

    WritePrivateProfileStringW(nullptr, nullptr, nullptr, g_ini.c_str());
    BackupRemoveTree(d);
    g_backupFakeDisk = false; g_backupFakeDiskOk = true; g_backupLowWarned = false; g_backupLowNotice = false; g_backupTestNoRender = false;
    g_dir = oldDir; g_ini = oldIni; g_shotDir = oldShots; g_pinsMap = oldMap;
    g_raid = oldRaid; g_manual = oldManual; g_logMap = oldLogMap; g_trkRaid = oldTrackRaid; g_notice = oldNotice;
    g_pins = oldPins; g_trk = oldTrk; g_trkUndo = oldUndo; g_rc = oldRc;
    g_autoSaveRaid = oldOn; g_backupLimitAuto = oldAuto; g_clearOnRaid = oldClear; g_clearShots = oldClearShots; g_clearTrack = oldClearTrack;
    g_noPinWrites = oldNoWrite; g_iniFresh = oldFresh; g_trkNewSeg = oldNewSeg;
    g_backupLimitGb = oldLimit; g_menu = oldMenu; g_trkBkT = oldEdit;
}

// ---- 0.9.2 --defaults-selftest <outdir>: fresh startup (no ini) has Loot by floor, Extracts and Locked doors ON; explicit ini values are kept; temporary Season 2 quests
static int DefaultsSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); FILE* f = _wfopen((outdir + L"\\defaults_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); Log(L"defaults selftest %ls %ls", ok ? L"PASS" : L"FAIL", w.c_str()); };
    std::wstring oldIni = g_ini, oldDir = g_dir, oldQ = g_qDataOverride;
    std::wstring base = outdir + L"\\fresh"; QMkDirs(base);
    auto loadLikeStartup = [&]() {   // the same reads as wWinMain
        WriteDefaultIni();
        g_lootByFloor = IniD(L"floors", L"loot_by_floor", 1) != 0;
        g_poi = ((int)IniD(L"poi", L"mask", 75) & 127) | ((((int)IniD(L"poi", L"spawns", 1)) & ((1 << SP_COUNT) - 1)) << SP_SHIFT);
        LoadLayerStyles(); };
    auto writeIni = [&](const std::wstring& path, const std::string& body) { DeleteFileW(path.c_str()); HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD w = 0; WriteFile(h, body.data(), (DWORD)body.size(), &w, nullptr); CloseHandle(h); };
    // 1. fresh install: no ini at all
    { std::wstring d = base + L"\\a"; QMkDirs(d); g_dir = d; g_ini = d + L"\\MiniMapQuest.ini"; DeleteFileW(g_ini.c_str()); g_iniFresh = false;
      loadLikeStartup();
      C(g_iniFresh && GetFileAttributesW(g_ini.c_str()) != INVALID_FILE_ATTRIBUTES, L"fresh install: MiniMapQuest.ini created");
      C(g_lootByFloor, L"fresh install: Loot by floor ON");
      C(((g_poi >> 3) & 1) && LyOn(LY_EXTRACTS), L"fresh install: Extracts (exits + transits) ON");
      C(((g_poi >> 6) & 1) && LyOn(LY_DOORS), L"fresh install: Locked doors ON");
      C((g_poi & 3) == 3, L"fresh install: POI labels T1 + T2 unchanged");
      C(LyOn(LY_UNTAR), L"fresh install: UNTAR Spawns still ON");
      C(IniGet(g_ini, L"mini", L"ctrl_show", L"") == L"1" && IniGet(g_ini, L"mini", L"ctrl_scale", L"") == L"130", L"fresh install: mini map controls still ON at 130%");
      std::string raw; ReadAll(g_ini, raw); C(IniGet(g_ini, L"floors", L"loot_by_floor", L"") == L"1" && IniGet(g_ini, L"poi", L"mask", L"") == L"75", L"fresh install: new ini written with loot_by_floor=1 and [poi] mask=75"); }
    // 2. existing ini without these keys
    { std::wstring d = base + L"\\b"; QMkDirs(d); g_dir = d; g_ini = d + L"\\MiniMapQuest.ini"; g_iniFresh = false;
      writeIni(g_ini, "[overlay]\r\nopacity=0.9\r\n"); loadLikeStartup();
      C(!g_iniFresh && g_lootByFloor && ((g_poi >> 3) & 1) && ((g_poi >> 6) & 1), L"existing ini without the keys: Loot by floor, Extracts and Locked doors ON"); }
    // 3. explicit OFF in the ini is kept (still user-toggleable)
    { std::wstring d = base + L"\\c"; QMkDirs(d); g_dir = d; g_ini = d + L"\\MiniMapQuest.ini"; g_iniFresh = false;
      writeIni(g_ini, "[floors]\r\nloot_by_floor=0\r\n[poi]\r\nmask=3\r\n"); loadLikeStartup();
      C(!g_lootByFloor && !((g_poi >> 3) & 1) && !((g_poi >> 6) & 1), L"ini with loot_by_floor=0 and [poi] mask=3: all three stay OFF as saved"); }
    // 4. temporary Season 2 quests
    { std::wstring d = base + L"\\q"; QMkDirs(d); g_qDataOverride = d;
      auto reload = [&]() { for (int c = 0; c < 3; c++) { g_qc[c].loaded = false; g_qc[c].q.clear(); } QEnsureLoaded(); };
      auto count = [&](int c, const wchar_t* trader) { int n = 0; for (auto& q : g_qc[c].q) if (TempS2IsTemp(q) && q.trader == trader) n++; return n; };
      auto find = [&](int c, const std::wstring& id) -> Quest* { for (auto& q : g_qc[c].q) if (q.id == id) return &q; return nullptr; };
      reload();
      C(TempS2List().size() == 10, L"10 temporary Season 2 quests built in");
      C(count(0, L"Jaeger") == 6 && count(0, L"Peacekeeper") == 0, L"PvE tab: 6 temporary Guiding Hand quests (Jaeger), no UNTAR Control quests (" + std::to_wstring(count(0, L"Jaeger")) + L")");
      C(count(1, L"Jaeger") == 6 && count(1, L"Peacekeeper") == 0, L"PvP tab: 6 temporary Guiding Hand quests (Jaeger), no UNTAR Control quests (" + std::to_wstring(count(1, L"Jaeger")) + L")");
      C(count(2, L"Jaeger") == 6 && count(2, L"Peacekeeper") == 4, L"PvP Seasonal tab: 4 temporary UNTAR Control quests (Peacekeeper) + 6 Guiding Hand quests (Jaeger)");
      bool clean = true; for (int c = 0; c < 3; c++) for (auto& q : g_qc[c].q) if (TempS2IsTemp(q)) { if (q.name.empty() || q.objs.empty() || q.notes.find(L"Temporary Season 2 quest") == std::wstring::npos || q.source != L"temp_s2") clean = false; for (auto& o : q.objs) if (o.text.empty()) clean = false; }
      C(clean, L"every temporary quest has a name, trader, objectives and a 'Temporary Season 2 quest' note, source temp_s2");
      C(TempS2NormName(L"[UNTAR Control] Peace Begins with Me") == TempS2NormName(L"Peace Begins with Me") && TempS2NormName(L"Lay the Cable [UNTAR Control]") == L"lay the cable" && TempS2NormName(L"[UNTAR Control]") == L"untar control" && TempS2NormName(L"The Guiding Hand - Trails") == L"the guiding hand trails", L"normalized names: '[UNTAR Control]' tag and punctuation ignored");
      // approximate map spots
      { Quest* fr = find(0, L"temp_s2_guiding_hand_failed_retreat"); Quest* tr = find(2, L"temp_s2_guiding_hand_trails");
        const QLTask* A = fr ? QLTaskOf(0, *fr) : nullptr; const QLTask* B = tr ? QLTaskOf(2, *tr) : nullptr;
        C(A && QLCount(A, L"reserve") == 3, L"Failed Retreat: 3 approximate spots on Reserve");
        C(B && QLCount(B, L"lighthouse") == 1 && QLCount(B, L"woods") == 1 && QLCount(B, L"customs") == 1, L"Trails: approximate spots on Lighthouse, Woods and Customs"); }
      // saved temporary quests are not duplicated on the next load
      for (int c = 0; c < 3; c++) QSave(c);
      size_t n0 = g_qc[0].q.size(), n2 = g_qc[2].q.size(); reload();
      C(g_qc[0].q.size() == n0 && g_qc[2].q.size() == n2 && count(2, L"Peacekeeper") == 4 && count(0, L"Jaeger") == 6, L"reload after save: temporary quests kept once, not added twice");
      // official quest with the same name (different spelling of the tag) -> temporary one skipped
      { std::string body = "{\"schema\":1,\"quests\":[{\"id\":\"local-off1\",\"taskId\":\"0123456789abcdef01234567\",\"source\":\"tarkov.dev\",\"name\":\"Peace Begins with Me\",\"trader\":\"Peacekeeper\",\"map\":\"Any\",\"status\":\"available\",\"objectives\":[]},"
            "{\"id\":\"local-off2\",\"taskId\":\"0123456789abcdef01234568\",\"source\":\"tarkov.dev\",\"name\":\"the guiding hand: trails\",\"trader\":\"Jaeger\",\"map\":\"Any\",\"status\":\"available\",\"objectives\":[]}]}\n";
        writeIni(d + L"\\quests_pvp_season.json", body); writeIni(d + L"\\quests_pve.json", body); reload();
        bool s2pk = false, s2gh = false; for (auto& q : g_qc[2].q) if (TempS2IsTemp(q) && (q.id == L"temp_s2_peace_begins_with_me")) s2pk = true;
        for (int c : {0, 2}) for (auto& q : g_qc[c].q) if (TempS2IsTemp(q) && q.id == L"temp_s2_guiding_hand_trails") s2gh = true;
        C(!s2pk && count(2, L"Peacekeeper") == 3, L"PvP Seasonal: official 'Peace Begins with Me' present -> temporary '[UNTAR Control] Peace Begins with Me' skipped");
        C(!s2gh && count(0, L"Jaeger") == 5 && count(2, L"Jaeger") == 5, L"official 'the guiding hand: trails' present -> temporary 'The Guiding Hand - Trails' skipped (PvE + PvP Seasonal)");
        int same = 0; for (auto& q : g_qc[2].q) if (TempS2NormName(q.name) == L"peace begins with me") same++; C(same == 1, L"no duplicate Peace Begins with Me in the PvP Seasonal tab"); }
      // Update quests from tarkov.dev: official task linked to the temporary quest by normalized name, no duplicate
      { std::wstring d2 = base + L"\\r"; QMkDirs(d2); g_qDataOverride = d2; reload();
        Quest* t = find(2, L"temp_s2_lay_the_cable"); if (t) { t->status = L"done"; QSave(2); }
        QRTask r; r.id = L"abcdef0123456789abcdef01"; r.name = L"Lay the Cable"; r.trader = L"Peacekeeper"; r.mapTitle = L"Customs"; QRObj ro; ro.id = L"abcdef0123456789abcdef02"; ro.text = L"Plant the cable"; r.objs.push_back(ro);
        int added = 0, updated = 0, meta = 0; bool dirty = false; std::set<std::wstring> vis, nw; QRMergeQuests(2, {r}, added, updated, meta, dirty, vis, nw); TempS2Dedup(2);
        Quest* l = find(2, L"temp_s2_lay_the_cable"); int same = 0; for (auto& q : g_qc[2].q) if (TempS2NormName(q.name) == L"lay the cable") same++;
        C(added == 0 && l && l->taskId == r.id && l->status == L"done" && same == 1 && count(2, L"Peacekeeper") == 3, L"Update quests: official 'Lay the Cable' links to the temporary 'Lay the Cable [UNTAR Control]' (progress kept), no duplicate");
        QRTask r2; r2.id = L"abcdef0123456789abcdef03"; r2.name = L"The Guiding Hand - Blind Ones"; r2.trader = L"Jaeger";
        // simulate an official task that was added separately (e.g. name changed by the user on the temporary one)
        Quest off; off.id = L"local-off3"; off.taskId = r2.id; off.source = L"tarkov.dev"; off.name = r2.name; off.trader = L"Jaeger"; off.status = L"available"; off.extra = JV::Obj(); g_qc[1].q.push_back(off);
        int dd = TempS2Dedup(1); C(dd == 1 && count(1, L"Jaeger") == 5 && !find(1, L"temp_s2_guiding_hand_blind_ones"), L"refresh dedup: temporary Blind Ones dropped when the official Blind Ones is in the tab"); }
      // user deletes a temporary quest: it stays deleted
      { std::wstring d3 = base + L"\\d"; QMkDirs(d3); g_qDataOverride = d3; reload();
        TempS2RememberRemoved(0, {L"temp_s2_guiding_hand_the_mark"}); g_qc[0].q.erase(std::remove_if(g_qc[0].q.begin(), g_qc[0].q.end(), [](const Quest& q) { return q.id == L"temp_s2_guiding_hand_the_mark"; }), g_qc[0].q.end()); QSave(0);
        reload(); C(!find(0, L"temp_s2_guiding_hand_the_mark") && count(0, L"Jaeger") == 5 && count(1, L"Jaeger") == 6, L"deleted temporary quest stays deleted after reload (other tabs unchanged)"); }
    }
    g_ini = oldIni; g_dir = oldDir; g_qDataOverride = oldQ; for (int c = 0; c < 3; c++) { g_qc[c].loaded = false; g_qc[c].q.clear(); }
    RaidBackupSelfTest(outdir, C);
    g_ini = oldIni; g_dir = oldDir;
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    return fails ? 1 : 0; }
