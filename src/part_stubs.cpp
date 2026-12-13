
// ================================================================ v0.6.0 stubs (no network code anywhere in this file)
// ---- quest lines: data\quests\quest_lines.json  {version, source, fetched_at, mode, lines:[{id, trader, title, quests[], prereqs[], maps[]}]}
struct QLine { std::wstring id, trader, title; std::vector<std::wstring> quests, prereqs, maps; };
struct QLinesData { int version = 1; std::wstring source = L"none", fetched_at, mode = L"pve"; std::vector<QLine> lines; std::wstring err; bool loaded = false; };
static QLinesData g_qlines; static std::wstring g_qlinesOverride;   // override = self test folder
static std::wstring QLinesFile() { return (g_qlinesOverride.empty() ? QDataDir() : g_qlinesOverride) + L"\\quest_lines.json"; }
static std::wstring QLinesSource() { std::wstring s = IniGet(g_ini, L"quests", L"lines_source", L""); if (s.empty()) { IniSet(L"quests", L"lines_source", L"none"); s = L"none"; } return s; }
static std::vector<std::wstring> QLStrArr(const JV& o, const char* k) { std::vector<std::wstring> v; if (const JV* a = o.get(k)) if (a->t == JV::ARR) for (auto& x : a->a) if (x.t == JV::STR) v.push_back(QW(x.s)); return v; }
static bool QLinesLoad() {
    g_qlines = QLinesData(); g_qlines.loaded = true; std::wstring f = QLinesFile(); std::string raw;
    if (GetFileAttributesW(f.c_str()) == INVALID_FILE_ATTRIBUTES) { Log(L"quest lines: no file yet (%ls) - quests are grouped as \"(no line data)\"", f.c_str()); return true; }
    if (!ReadAll(f, raw)) { g_qlines.err = L"could not read " + f; Log(L"quest lines: %ls", g_qlines.err.c_str()); return false; }
    JV root; JParser jp; if (!jp.parse(raw, root) || root.t != JV::OBJ) { g_qlines.err = L"quest_lines.json is not valid JSON (file left as it is)"; Log(L"quest lines: %ls", g_qlines.err.c_str()); return false; }
    if (const JV* v = root.get("version")) if (v->t == JV::NUM) g_qlines.version = (int)v->n;
    g_qlines.source = JS(root, "source"); g_qlines.fetched_at = JS(root, "fetched_at"); g_qlines.mode = JS(root, "mode");
    if (const JV* a = root.get("lines")) if (a->t == JV::ARR) for (auto& o : a->a) { if (o.t != JV::OBJ) continue; QLine l; l.id = JS(o, "id"); l.trader = JS(o, "trader"); l.title = JS(o, "title");
        l.quests = QLStrArr(o, "quests"); l.prereqs = QLStrArr(o, "prereqs"); l.maps = QLStrArr(o, "maps"); g_qlines.lines.push_back(l); }
    Log(L"quest lines: loaded %d line(s) from %ls (source %ls, fetched %ls)", (int)g_qlines.lines.size(), f.c_str(), g_qlines.source.c_str(), g_qlines.fetched_at.c_str()); return true; }
static bool QLinesSave() {   // atomic write (tmp + move); only ever called by a future refresh or the self test
    std::wstring f = QLinesFile(); size_t sl = f.find_last_of(L'\\'); if (sl != std::wstring::npos) QMkDirs(f.substr(0, sl));
    JV root = JV::Obj(); root.set("version", JV::Num(g_qlines.version)); root.set("source", JV::Str(QU8(g_qlines.source))); root.set("fetched_at", JV::Str(QU8(g_qlines.fetched_at))); root.set("mode", JV::Str(QU8(g_qlines.mode)));
    auto arr = [](const std::vector<std::wstring>& v) { JV a = JV::Arr(); for (auto& s : v) a.a.push_back(JV::Str(QU8(s))); return a; };
    JV ls = JV::Arr(); for (auto& l : g_qlines.lines) { JV o = JV::Obj(); o.set("id", JV::Str(QU8(l.id))); o.set("trader", JV::Str(QU8(l.trader))); o.set("title", JV::Str(QU8(l.title)));
        o.set("quests", arr(l.quests)); o.set("prereqs", arr(l.prereqs)); o.set("maps", arr(l.maps)); ls.a.push_back(o); }
    root.set("lines", ls); std::string out; JWrite(root, out, 0); out += '\n'; std::wstring tmp = f + L".tmp";
    FILE* fp = _wfopen(tmp.c_str(), L"wb"); if (!fp) { Log(L"quest lines: cannot write %ls", tmp.c_str()); return false; } fwrite(out.data(), 1, out.size(), fp); fclose(fp);
    if (!MoveFileExW(tmp.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { Log(L"quest lines: save failed (err %lu)", GetLastError()); return false; }
    Log(L"quest lines: saved %d line(s) to %ls", (int)g_qlines.lines.size(), f.c_str()); return true; }
static bool QLinesRefresh(const std::wstring& source) {   // STUB: no download is built. Never touches the network or the file.
    std::wstring s = source.empty() ? QLinesSource() : source;
    if (s == L"none") Notice(L"Quest lines: no data source set ([quests] lines_source=none). Grouping shows \"(no line data)\".");
    else Notice(L"Quest lines: refresh from \"" + s + L"\" is not built yet (stub, no network). Local file unchanged.");
    return false; }
static std::wstring QLineOf(const std::wstring& questName, const std::wstring& trader) {   // grouping key for the quest manager
    if (!g_qlines.loaded) QLinesLoad(); std::wstring n = Lower(questName);
    for (auto& l : g_qlines.lines) for (auto& q : l.quests) if (Lower(q) == n) return (l.trader.empty() ? std::wstring() : l.trader + L": ") + l.title;
    (void)trader; return L"(no line data)"; }

// ---- multiplayer settings + legacy party.txt feed (v0.6.1: the real client is in part_net.cpp). [share] enabled=0, relay_url=, room=, name=
// One JSON object per line: {"v":1,"type":"hello|pos|trace|bye","room":..,"player":..,"map":..,"raid_id":..,"t":ms,"seq":n,"x":..,"y":..,"z":..,"fx":..,"fz":..}
struct ShareMsg { int v = 1; std::wstring type = L"pos", room, player, map, raid_id; double t = 0; long seq = 0; double x = 0, y = 0, z = 0, fx = 0, fz = 0; };
struct ShareCfg { bool enabled = false; std::wstring relay_url, room, name; };
static ShareCfg g_share; static long g_shareSeq = 0; static std::wstring g_partyOverride;
static void ShareLoadCfg() {
    const wchar_t* keys[4] = {L"enabled", L"relay_url", L"room", L"name"}; const wchar_t* defs[4] = {L"0", L"", L"", L""};
    for (int i = 0; i < 4; i++) { wchar_t b[8]; GetPrivateProfileStringW(L"share", keys[i], L"\x01", b, 8, g_ini.c_str()); if (b[0] == 1) IniSet(L"share", keys[i], defs[i]); }   // add missing keys only
    g_share.enabled = IniGet(g_ini, L"share", L"enabled", L"0") == L"1"; g_share.relay_url = IniGet(g_ini, L"share", L"relay_url", L""); g_share.room = IniGet(g_ini, L"share", L"room", L""); g_share.name = IniGet(g_ini, L"share", L"name", L""); }
static std::string ShareToJson(const ShareMsg& m) {
    JV o = JV::Obj(); o.set("v", JV::Num(m.v)); o.set("type", JV::Str(QU8(m.type))); o.set("room", JV::Str(QU8(m.room))); o.set("player", JV::Str(QU8(m.player))); o.set("map", JV::Str(QU8(m.map)));
    o.set("raid_id", JV::Str(QU8(m.raid_id))); o.set("t", JV::Num(m.t)); o.set("seq", JV::Num((double)m.seq));
    o.set("x", JV::Num(m.x)); o.set("y", JV::Num(m.y)); o.set("z", JV::Num(m.z)); o.set("fx", JV::Num(m.fx)); o.set("fz", JV::Num(m.fz));
    std::string s, c; JWrite(o, s, 0); for (size_t i = 0; i < s.size(); i++) { if (s[i] == '\n') { while (i + 1 < s.size() && s[i + 1] == ' ') i++; continue; } c += s[i]; } return c; }   // one line (strings never hold a raw newline)
static bool ShareFromJson(const std::string& line, ShareMsg& m) {
    JV o; JParser jp; if (!jp.parse(line, o) || o.t != JV::OBJ) return false; m = ShareMsg();
    auto N = [&](const char* k, double d) { const JV* v = o.get(k); return v && v->t == JV::NUM ? v->n : d; };
    m.v = (int)N("v", 1); m.type = JS(o, "type"); m.room = JS(o, "room"); m.player = JS(o, "player"); m.map = JS(o, "map"); m.raid_id = JS(o, "raid_id");
    m.t = N("t", 0); m.seq = (long)N("seq", 0); m.x = N("x", 0); m.y = N("y", 0); m.z = N("z", 0); m.fx = N("fx", 0); m.fz = N("fz", 0);
    return m.type == L"hello" || m.type == L"pos" || m.type == L"trace" || m.type == L"bye"; }
// Feed into the Party layer (pins\party.txt "name,x,z"). Only writes a file that MMQ created itself (first line "# shared traces (auto)"); a hand-made party.txt is never overwritten.
static bool ShareFeedParty(const std::vector<ShareMsg>& msgs) {
    std::wstring p = g_partyOverride.empty() ? g_save + L"\\pins\\party.txt" : g_partyOverride; const wchar_t* HDR = L"# shared traces (auto)";
    if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) { FILE* r = _wfopen(p.c_str(), L"r, ccs=UTF-8"); wchar_t first[64] = {}; if (r) { fgetws(first, 64, r); fclose(r); }
        if (wcsncmp(first, HDR, wcslen(HDR)) != 0) { Log(L"share: %ls was made by hand - not overwritten", p.c_str()); return false; } }
    std::map<std::wstring, ShareMsg> last; for (auto& m : msgs) if ((m.type == L"pos" || m.type == L"trace") && !m.player.empty()) { auto it = last.find(m.player); if (it == last.end() || m.seq >= it->second.seq) last[m.player] = m; }
    for (auto& m : msgs) if (m.type == L"bye") last.erase(m.player);
    FILE* f = _wfopen(p.c_str(), L"w, ccs=UTF-8"); if (!f) return false; fwprintf(f, L"%ls\n", HDR);
    for (auto& kv : last) fwprintf(f, L"%ls,%.1f,%.1f\n", kv.first.c_str(), kv.second.x, kv.second.z); fclose(f); return true; }

static int StubSelfTest(const std::wstring& dir) {   // --stub-selftest <dir>: quest lines + share message round trips, all inside <dir>
    CreateDirectoryW(dir.c_str(), nullptr); FILE* f = _wfopen((dir + L"\\stub_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); };
    g_qlinesOverride = dir; DeleteFileW(QLinesFile().c_str()); QLinesLoad(); C(g_qlines.lines.empty() && g_qlines.err.empty(), L"no quest_lines.json -> empty, no error");
    C(QLineOf(L"Debut", L"Prapor") == L"(no line data)", L"ungrouped quest -> \"(no line data)\"");
    g_qlines.source = L"test"; g_qlines.fetched_at = L"2026-12-02T12:00:00-05:00"; g_qlines.mode = L"pve";
    QLine l; l.id = L"prapor-1"; l.trader = L"Prapor"; l.title = L"Debut line"; l.quests = {L"Debut", L"Search Mission"}; l.prereqs = {}; l.maps = {L"customs", L"woods"}; g_qlines.lines.push_back(l);
    C(QLinesSave(), L"QLinesSave writes quest_lines.json"); QLinesLoad();
    C(g_qlines.lines.size() == 1 && g_qlines.lines[0].quests.size() == 2 && g_qlines.lines[0].maps[1] == L"woods" && g_qlines.source == L"test", L"QLinesLoad reads back the same data");
    C(QLineOf(L"search mission", L"") == L"Prapor: Debut line", L"quest found in a line (case-insensitive)");
    { std::string before; ReadAll(QLinesFile(), before); QLinesRefresh(L"tarkov.dev"); std::string after; ReadAll(QLinesFile(), after); C(before == after, L"QLinesRefresh stub leaves the file unchanged"); }
    ShareMsg m; m.type = L"pos"; m.room = L"r1"; m.player = L"Alpha"; m.map = L"customs"; m.raid_id = L"abc"; m.t = 1764694800000.0; m.seq = 7; m.x = 12.5; m.y = 1; m.z = -40.25; m.fx = 0.6; m.fz = 0.8;
    std::string js = ShareToJson(m); ShareMsg r; C(js.find('\n') == std::string::npos && ShareFromJson(js, r) && r.player == L"Alpha" && r.seq == 7 && r.z == -40.25 && r.fx == 0.6, L"ShareMsg JSON line round trip: " + QW(js));
    C(!ShareFromJson("{\"type\":\"nuke\"}", r), L"unknown message type rejected");
    g_partyOverride = dir + L"\\party.txt"; DeleteFileW(g_partyOverride.c_str());
    ShareMsg b = m; b.player = L"Bravo"; b.x = 100; b.z = 5; ShareMsg a2 = m; a2.seq = 8; a2.x = 13; ShareMsg bye = b; bye.type = L"bye";
    C(ShareFeedParty({m, b, a2}), L"party feed writes party.txt"); { std::string s; ReadAll(g_partyOverride, s); C(s.find("Alpha,13.0,-40.2") != std::string::npos && s.find("Bravo,100.0,5.0") != std::string::npos, L"party.txt has the newest position per player"); }
    ShareFeedParty({m, b, bye}); { std::string s; ReadAll(g_partyOverride, s); C(s.find("Bravo") == std::string::npos, L"bye removes the player"); }
    { FILE* h = _wfopen(g_partyOverride.c_str(), L"wb"); fputs("Me,1,2\n", h); fclose(h); C(!ShareFeedParty({m}), L"a hand-made party.txt is not overwritten"); std::string s; ReadAll(g_partyOverride, s); C(s == "Me,1,2\n", L"hand-made party.txt unchanged"); }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } g_qlinesOverride.clear(); g_partyOverride.clear(); g_qlines = QLinesData(); return fails ? 1 : 0; }
static std::wstring QLinesSummary(int tab) {   // quest manager "Lines..." button: quests of the current tab grouped by line
    QLinesLoad(); std::map<std::wstring, std::vector<std::wstring>> grp; for (auto& q : g_qc[tab].q) grp[QLineOf(q.name, q.trader)].push_back(q.name);
    std::wstring s = L"Quest lines (stub - no download is built)\r\nFile: " + QLinesFile() + L"\r\nSource: " + QLinesSource() + L"   lines in file: " + std::to_wstring(g_qlines.lines.size());
    if (!g_qlines.fetched_at.empty()) s += L"   fetched: " + g_qlines.fetched_at; if (!g_qlines.err.empty()) s += L"\r\nProblem: " + g_qlines.err;
    s += L"\r\n\r\n"; s += g_qc[tab].label; s += L" tab:";
    if (g_qc[tab].q.empty()) s += L" no quests";
    for (auto& kv : grp) { s += L"\r\n  " + kv.first + L"  (" + std::to_wstring(kv.second.size()) + L")"; int n = 0; for (auto& nm : kv.second) { if (++n > 6) { s += L"\r\n     ..."; break; } s += L"\r\n     " + nm; } }
    return s; }
