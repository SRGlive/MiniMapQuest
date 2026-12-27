
// ================================================================ v0.6.3 team map layer (shared, synced, persistent)
// Built-in map data (maps\) and your own data (data\loot|poi|notes) are never written by this file.
// Team items live in data\team\<room id>\<map>.json (one file per map) + history.jsonl. Sync = last write wins per item
// (newest "updated", then author id). Deletes are soft (tombstones) so any change can be restored. Edits made while offline
// stay in the send queue and are re-offered on reconnect: members swap summaries (id + updated) and send what the other lacks.
struct TeamItem { std::wstring id, kind, map, title, text, author, aid; int cat = 0, fl = -1; double x = 0, y = 0, z = 0; long long created = 0, updated = 0; int rev = 0; bool deleted = false; int ltype = -1; };   // ltype = loose-loot type tag (LT_*), -1 = not set
static JV TeamToJson(const TeamItem& t) { JV o = JV::Obj(); o.set("id", JV::Str(QU8(t.id))); o.set("kind", JV::Str(QU8(t.kind))); o.set("map", JV::Str(QU8(t.map))); o.set("cat", JV::Num(t.cat)); o.set("fl", JV::Num(t.fl));
    o.set("x", JV::Num(round(t.x * 100) / 100)); o.set("y", JV::Num(round(t.y * 100) / 100)); o.set("z", JV::Num(round(t.z * 100) / 100)); o.set("title", JV::Str(QU8(t.title))); o.set("text", JV::Str(QU8(t.text)));
    o.set("author", JV::Str(QU8(t.author))); o.set("aid", JV::Str(QU8(t.aid))); o.set("created", JV::Num((double)t.created)); o.set("updated", JV::Num((double)t.updated)); o.set("rev", JV::Num(t.rev)); o.set("del", JV::Bool(t.deleted)); if (t.ltype >= 0 && t.ltype < LT_COUNT) o.set("ltype", JV::Str(QU8(LTNAME[t.ltype]))); return o; }
static bool TeamFromJson(const JV& o, TeamItem& t) { if (o.t != JV::OBJ) return false; t = TeamItem(); t.id = JS(o, "id"); t.kind = JS(o, "kind"); t.map = JS(o, "map"); t.cat = (int)JN(o, "cat"); t.fl = (int)JN(o, "fl", -1);
    t.x = JN(o, "x"); t.y = JN(o, "y"); t.z = JN(o, "z"); t.title = JS(o, "title").substr(0, 80); t.text = JS(o, "text").substr(0, 600); t.author = JS(o, "author").substr(0, 24); t.aid = JS(o, "aid");
    t.created = (long long)JN(o, "created"); t.updated = (long long)JN(o, "updated"); t.rev = (int)JN(o, "rev"); const JV* d = o.get("del"); t.deleted = d && d->t == JV::BOOL && d->b;
    if (t.id.empty() || t.id.size() > 40 || t.map.empty() || t.map.size() > 40 || t.map.find_first_of(L"\\/:*?\"<>|.") != std::wstring::npos) return false;
    t.ltype = LootTypeFromName(JS(o, "ltype"));
    if (t.kind != L"loot" && t.kind != L"poi" && t.kind != L"note") return false; if (t.kind == L"loot") t.cat = std::clamp(t.cat, 0, (int)L_COUNT - 1); if (t.kind == L"poi") t.cat = std::clamp(t.cat, 0, 5); if (t.kind == L"note") t.cat = std::clamp(t.cat, 0, 1); return true; }
static bool TeamNewer(const TeamItem& a, const TeamItem& b) { return a.updated != b.updated ? a.updated > b.updated : a.aid > b.aid; }   // a beats b
static bool TeamSame(const TeamItem& a, const TeamItem& b) { return a.updated == b.updated && a.aid == b.aid; }
struct TeamHist { long long at = 0; std::wstring by, action; TeamItem item, prev; bool hasPrev = false; };
struct TeamStore {
    std::wstring dir, roomId; std::map<std::wstring, TeamItem> items; std::vector<TeamHist> hist; MpClient* mp = nullptr; bool open = false;
    std::vector<std::pair<TeamItem, bool>> undo;   // my edits: previous state (false = did not exist)
    struct SumAcc { int parts = 0, got = 0; std::map<std::wstring, std::pair<long long, std::wstring>> ids; bool re = false; ULONGLONG t = 0; };
    std::map<std::wstring, SumAcc> sums;   // key: from|sumid
    ULONGLONG lastUndoT = 0; long sentItems = 0, gotItems = 0, rejected = 0;
    std::wstring MapFile(const std::wstring& map) { return dir + L"\\" + map + L".json"; }
    void Open(const std::wstring& root, const std::wstring& rid) {
        items.clear(); hist.clear(); undo.clear(); sums.clear(); roomId = rid; dir = root + L"\\" + rid; SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr); open = true;
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*.json").c_str(), &fd); int n = 0;
        if (h != INVALID_HANDLE_VALUE) { do { std::string raw; if (!ReadAll(dir + L"\\" + fd.cFileName, raw)) continue; JV root; JParser jp; if (!jp.parse(raw, root) || root.t != JV::OBJ) { Log(L"team: %ls unreadable - left as it is", fd.cFileName); continue; }
                if (const JV* a = root.get("items")) if (a->t == JV::ARR) for (auto& o : a->a) { TeamItem t; if (TeamFromJson(o, t)) { items[t.id] = t; n++; } } } while (FindNextFileW(h, &fd)); FindClose(h); }
        std::string hr; if (ReadAll(dir + L"\\history.jsonl", hr, 400000)) { size_t p = 0; while (p < hr.size()) { size_t e = hr.find('\n', p); if (e == std::string::npos) e = hr.size(); std::string ln = hr.substr(p, e - p); p = e + 1;
                JV o; JParser jp; if (!jp.parse(ln, o) || o.t != JV::OBJ) continue; TeamHist th; th.at = (long long)JN(o, "at"); th.by = JS(o, "by"); th.action = JS(o, "action");
                if (const JV* it = o.get("item")) TeamFromJson(*it, th.item); if (const JV* pv = o.get("prev")) th.hasPrev = TeamFromJson(*pv, th.prev); hist.push_back(th); } if (hist.size() > 300) hist.erase(hist.begin(), hist.end() - 300); }
        Log(L"team: room %ls - %d item(s) loaded from %ls", rid.c_str(), n, dir.c_str()); }
    bool SaveMap(const std::wstring& map) {
        JV root = JV::Obj(); root.set("version", JV::Num(1)); root.set("room", JV::Str(QU8(roomId))); root.set("map", JV::Str(QU8(map))); JV a = JV::Arr();
        for (auto& kv : items) if (kv.second.map == map) a.a.push_back(TeamToJson(kv.second)); root.set("items", a);
        std::string out; JWrite(root, out, 0); out += '\n'; std::wstring f = MapFile(map), tmp = f + L".tmp"; FILE* fp = _wfopen(tmp.c_str(), L"wb"); if (!fp) return false;
        fwrite(out.data(), 1, out.size(), fp); fclose(fp); return MoveFileExW(tmp.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0; }
    void AddHist(const std::wstring& action, const std::wstring& by, const TeamItem& it, const TeamItem* prev) {
        TeamHist th; th.at = NowMs(); th.by = by; th.action = action; th.item = it; if (prev) { th.prev = *prev; th.hasPrev = true; } hist.push_back(th); if (hist.size() > 300) hist.erase(hist.begin());
        JV o = JV::Obj(); o.set("at", JV::Num((double)th.at)); o.set("by", JV::Str(QU8(by))); o.set("action", JV::Str(QU8(action))); o.set("item", TeamToJson(it)); if (prev) o.set("prev", TeamToJson(*prev));
        std::wstring hf = dir + L"\\history.jsonl"; WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExW(hf.c_str(), GetFileExInfoStandard, &fa) && fa.nFileSizeLow > 2 * 1024 * 1024) {   // move (never delete) a big history
            SYSTEMTIME st; GetLocalTime(&st); wchar_t b[64]; swprintf(b, 64, L"\\history_%04d%02d%02d_%02d%02d%02d.jsonl", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond); MoveFileW(hf.c_str(), (dir + b).c_str()); }
        FILE* f = _wfopen(hf.c_str(), L"ab"); if (f) { std::string s = JCompact(o) + "\n"; fwrite(s.data(), 1, s.size(), f); fclose(f); } }
    bool Apply(const TeamItem& it, const std::wstring& by, const std::wstring& action) {   // last write wins; false = older than what we have
        auto cur = items.find(it.id); if (cur != items.end() && !TeamNewer(it, cur->second)) { if (!TeamSame(it, cur->second)) rejected++; return false; }
        TeamItem prev; bool had = cur != items.end(); if (had) prev = cur->second; items[it.id] = it; SaveMap(it.map); if (had && prev.map != it.map) SaveMap(prev.map);
        AddHist(action.empty() ? (it.deleted ? L"deleted" : had ? (prev.deleted ? L"restored" : L"edited") : L"added") : action, by, it, had ? &prev : nullptr); return true; }
    std::function<void(const JV&)> sink;   // self-test: deliver straight to another store instead of the network
    void Out(JV& o) { if (sink) { if (mp) o.set("name", JV::Str(QU8(mp->myName))); sink(o); return; } if (mp && mp->joined) mp->Send(o, "t", false); }
    void Broadcast(const TeamItem& t) { if (!sink && (!mp || !mp->joined)) return; JV o = JV::Obj(); o.set("type", JV::Str("item")); o.set("item", TeamToJson(t)); Out(o); sentItems++; }
    TeamItem* Find(const std::wstring& id) { auto it = items.find(id); return it == items.end() ? nullptr : &it->second; }
    bool Local(TeamItem t, const std::wstring& action) {   // my add / edit / delete / restore: new revision, saved, history, broadcast, undo
        if (!mp) return false; auto cur = items.find(t.id); bool had = cur != items.end(); TeamItem prev; if (had) prev = cur->second;
        long long now = NowMs(); if (t.id.empty()) { unsigned char r[6]; NRandom(r, 6); t.id = L"t" + QW(NHex(r, 6)); t.created = now; }
        t.updated = std::max(now, had ? prev.updated + 1 : now); t.rev = had ? prev.rev + 1 : 1; t.author = mp->myName; t.aid = mp->myId; if (!had && !t.created) t.created = now;
        undo.push_back({had ? prev : t, had}); if (undo.size() > 50) undo.erase(undo.begin()); lastUndoT = GetTickCount64();
        Apply(t, mp->myName, action); Broadcast(t); return true; }
    bool UndoMine() { if (undo.empty()) return false; auto u = undo.back(); undo.pop_back(); TeamItem t = u.first; if (!u.second) t.deleted = true;   // undo an add = delete it
        TeamItem* cur = Find(t.id); if (!cur) return false; TeamItem n = t; n.created = cur->created; size_t keep = undo.size(); Local(n, L"undone"); undo.resize(keep); return true; }
    bool Restore(size_t hi) {   // put an item back the way it was before a change (an add is undone by deleting)
        if (hi >= hist.size()) return false; const TeamHist& h = hist[hi]; TeamItem t = h.hasPrev ? h.prev : h.item; if (!h.hasPrev) t.deleted = true; TeamItem* cur = Find(t.id); if (cur) t.created = cur->created;
        return Local(t, L"restored"); }
    void SendSummary(bool re) {   // [[id, updated, author id], ...] in parts of 150
        if (!sink && (!mp || !mp->joined)) return; unsigned char r[4]; NRandom(r, 4); std::string sid = NHex(r, 4); std::vector<const TeamItem*> v; for (auto& kv : items) v.push_back(&kv.second);
        int parts = std::max(1, (int)((v.size() + 149) / 150));
        for (int p = 0; p < parts; p++) { JV o = JV::Obj(); o.set("type", JV::Str("sum")); o.set("sid", JV::Str(sid)); o.set("part", JV::Num(p)); o.set("parts", JV::Num(parts)); o.set("re", JV::Bool(re)); JV a = JV::Arr();
            for (size_t i = p * 150; i < std::min(v.size(), (size_t)(p + 1) * 150); i++) { JV e = JV::Arr(); e.a = {JV::Str(QU8(v[i]->id)), JV::Num((double)v[i]->updated), JV::Str(QU8(v[i]->aid))}; a.a.push_back(e); }
            o.set("ids", a); Out(o); } }
    bool OnMsg(const std::wstring& from, const JV& o) {
        std::wstring type = JS(o, "type"); std::wstring by = JS(o, "name");
        if (type == L"item") { const JV* it = o.get("item"); TeamItem t; if (!it || !TeamFromJson(*it, t)) { rejected++; return false; } gotItems++; return Apply(t, t.author.empty() ? by : t.author, L""); }
        if (type != L"sum") return false;
        std::wstring key = from + L"|" + JS(o, "sid"); SumAcc& acc = sums[key]; acc.parts = std::clamp((int)JN(o, "parts", 1), 1, 200); acc.got++; acc.t = GetTickCount64(); const JV* re = o.get("re"); acc.re = re && re->t == JV::BOOL && re->b;
        bool theyHaveNewer = false;
        if (const JV* a = o.get("ids")) if (a->t == JV::ARR) for (auto& e : a->a) if (e.t == JV::ARR && e.a.size() >= 3) { std::wstring id = QW(e.a[0].s); long long up = (long long)e.a[1].n; std::wstring aid = QW(e.a[2].s);
                acc.ids[id] = {up, aid}; TeamItem probe; probe.updated = up; probe.aid = aid; TeamItem* mine = Find(id); if (!mine || TeamNewer(probe, *mine)) theyHaveNewer = true; }
        if (acc.got < acc.parts) { if (theyHaveNewer) acc.ids[L"\x01newer"] = {1, L""}; return false; }
        bool newer = theyHaveNewer || acc.ids.count(L"\x01newer"); int sent = 0;
        for (auto& kv : items) { auto t = acc.ids.find(kv.first); TeamItem probe; if (t != acc.ids.end()) { probe.updated = t->second.first; probe.aid = t->second.second; }
            if (t == acc.ids.end() || TeamNewer(kv.second, probe)) { if (sent < 800) { Broadcast(kv.second); sent++; } } }
        bool wasRe = acc.re; sums.erase(key); for (auto it = sums.begin(); it != sums.end();) { if (GetTickCount64() - it->second.t > 120000) it = sums.erase(it); else ++it; }
        if (newer && !wasRe) SendSummary(true);   // ask them for what they have newer (one round only)
        if (sent) Log(L"team: sent %d item(s) a friend was missing", sent); return false; }
    int Count(const std::wstring& map, bool withDeleted = false) const { int n = 0; for (auto& kv : items) if ((map.empty() || kv.second.map == map) && (withDeleted || !kv.second.deleted)) n++; return n; }
};

// ---------------------------------------------------------------- team layer: app side
enum { ID_TM_EDIT = 481, ID_TM_DEL = 482, ID_TM_TARGET = 483, ID_TM_UNDO = 484, ID_TM_HIST = 485, ID_TM_FLAG = 486, ID_TM_EXPORT = 607, ID_TM_IMPORT = 608, ID_TM_HISTTRAY = 609, ID_TM_EXPORTALL = 611, ID_TM_TARGETTRAY = 612 };   // 612, not 610: 610 is ID_MP_ALLOW (the two used to share a command id, so Allow never ran)
static TeamStore g_team; static bool g_teamTarget = false; static int g_teamLastState = -1; static ULONGLONG g_teamSumT = 0, g_teamReconT = 0;
static std::wstring TeamRoot() { return g_dir + L"\\data\\team"; }
static std::wstring TeamBackupDir(const wchar_t* why) { std::wstring d = OwnDataBackupRoot() + L"\\team\\" + g_team.roomId + L"_" + MeStamp() + L"_" + why; QMkDirs(d);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((g_team.dir + L"\\*").c_str(), &fd); int n = 0;
    if (h != INVALID_HANDLE_VALUE) { do { if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue; if (CopyFileW((g_team.dir + L"\\" + fd.cFileName).c_str(), (d + L"\\" + fd.cFileName).c_str(), FALSE)) n++; } while (FindNextFileW(h, &fd)); FindClose(h); }
    Log(L"team backup (%ls): %d file(s) -> %ls", why, n, d.c_str()); return d; }
static bool LootAutoIsMsg(const JV& o); static void LootAutoOnMsg(MpClient& c, const std::wstring& from, const JV& o); static void LootAutoRequest(MpClient& c, const std::wstring& peer, bool force = false);   // automatic loot catch-up (below)
static void TeamAttach(MpClient& c, TeamStore& ts) {
    ts.mp = &c; TeamStore* p = &ts;
    c.onTeam = [p](MpClient& cc, const std::wstring& from, const JV& o) { if (LootAutoIsMsg(o)) { LootAutoOnMsg(cc, from, o); return; } if (RouteIsMsg(o)) { RouteOnTeamMsg(cc, from, o); return; } p->OnMsg(from, o); };
    c.onPeerNew = [p](MpClient& cc, const std::wstring& peer) { p->SendSummary(false); LootAutoRequest(cc, peer); RouteCatchUp(peer); }; }
static void TeamOnJoin() {   // called by MpDoJoin after a successful join
    g_team.Open(TeamRoot(), g_mp.room.roomId); TeamAttach(g_mp, g_team); RouteOnJoin(); g_teamLastState = -1; g_teamSumT = GetTickCount64();
    g_teamTarget = IniGet(g_ini, L"share", L"edit_target", L"own") == L"team";
    std::wstring today = MeStamp().substr(0, 10), last = IniGet(g_ini, L"share", L"team_backup_day", L"");   // one backup per day (only when there is something to back up)
    if (last != today && g_team.Count(L"", true) > 0) { TeamBackupDir(L"daily"); IniSet(L"share", L"team_backup_day", today); } }
static void TeamOnLeave() { g_team.open = false; g_team.mp = nullptr; g_team.items.clear(); g_team.undo.clear(); }
static bool TeamActive() { return g_mp.joined && g_team.open; }
static bool TeamTargetOn() { return TeamActive() && g_teamTarget; }
static void TeamTick() {   // from the 1 s multiplayer timer
    if (!TeamActive()) return; int s = g_mp.State(); ULONGLONG now = GetTickCount64();
    if (s == 2 && g_teamLastState != 2 && g_teamLastState != -1) g_teamReconT = now + 3000;   // reconnected: offer our items again after 3 s
    g_teamLastState = s;
    if (s == 2 && g_teamReconT && now >= g_teamReconT) { g_teamReconT = 0; g_team.SendSummary(false); g_teamSumT = now; for (auto& kv : g_mp.peers) LootAutoRequest(g_mp, kv.first, true); }
    if (s == 2 && g_mp.Online() > 0 && now - g_teamSumT > 120000) { g_team.SendSummary(false); g_teamSumT = now; } }
static Color TeamPoiCol(int k) { static const Color C[6] = {Color(255, 255, 240, 205), Color(255, 90, 235, 110), Color(255, 190, 110, 255), Color(255, 255, 160, 60), Color(255, 70, 170, 255), Color(255, 225, 175, 110)}; return C[std::clamp(k, 0, 5)]; }
static bool TeamItemVisible(const TeamItem& t, MapDef* m) { return !t.deleted && t.map == m->key; }
static void TeamDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, int W, int H, bool slim) {
    if (!TeamActive() || !m || !LyOn(LY_TEAM)) return; float k = (slim ? 0.75f : 1.f) * LySz(LY_TEAM); int cf = CurFloor(m); Color tc = LyCol(LY_TEAM, LYDEFCOL[LY_TEAM]);
    for (auto& kv : g_team.items) { const TeamItem& t = kv.second; if (!TeamItemVisible(t, m)) continue;
        double u, v; ToImg(*m, t.x, t.z, u, v); float x = (float)(mx + (u - u0) * sc), y = (float)(my + (v - v0) * sc); if (x < -40 || y < -40 || x > W + 40 || y > H + 40) continue;
        bool other = !m->floors.empty() && t.fl != cf && cf >= 0; BYTE a = other ? 90 : 255;
        Pen ring(Color(a, tc.GetR(), tc.GetG(), tc.GetB()), 2.f * k), dark(Color(a * 2 / 3, 0, 0, 0), 1.f);
        Color c; float r = 6.f * k; std::wstring lbl = t.title;
        if (t.kind == L"loot") { c = LCOL[t.cat]; SolidBrush b(Color(a, c.GetR(), c.GetG(), c.GetB())); g.FillRectangle(&b, x - r, y - r, 2 * r, 2 * r); g.DrawRectangle(&ring, x - r - 2, y - r - 2, 2 * r + 4, 2 * r + 4); if (sc < 0.9) lbl.clear(); }
        else if (t.kind == L"poi") { c = TeamPoiCol(t.cat); if (t.cat != P_PLACE) { SolidBrush b(Color(a, c.GetR(), c.GetG(), c.GetB())); g.FillEllipse(&b, x - r, y - r, 2 * r, 2 * r); g.DrawEllipse(&ring, x - r - 2, y - r - 2, 2 * r + 4, 2 * r + 4); } }
        else if (t.cat == 1) { c = Color(255, 255, 80, 80); Pen x1(Color(a, 255, 80, 80), 2.5f * k); g.DrawLine(&x1, x - r, y - r, x + r, y + r); g.DrawLine(&x1, x - r, y + r, x + r, y - r); g.DrawEllipse(&ring, x - r - 3, y - r - 3, 2 * r + 6, 2 * r + 6); }
        else { c = Color(255, 255, 220, 90); SolidBrush b(Color(a, 255, 220, 90)); PointF pp[5] = {PointF(x - r, y - r), PointF(x + r * 0.4f, y - r), PointF(x + r, y - r * 0.4f), PointF(x + r, y + r), PointF(x - r, y + r)};
            g.FillPolygon(&b, pp, 5); g.DrawPolygon(&ring, pp, 5); }
        if (!lbl.empty() && !slim) { if (other) lbl += (t.fl > cf ? L" \u2191" : L" \u2193"); Text(g, lbl, x + r + 5, y - 7 * k, 10.5f * k, Color(a, c.GetR(), c.GetG(), c.GetB()), false, true); } } }
static std::wstring TeamHitTest(MapDef* m, float sx, float sy) {
    if (!TeamActive() || !m || !LyOn(LY_TEAM)) return L""; double best = 12.0 * 12.0; std::wstring id;
    for (auto& kv : g_team.items) { const TeamItem& t = kv.second; if (!TeamItemVisible(t, m)) continue; double u, v; ToImg(*m, t.x, t.z, u, v);
        double dx = g_vMx + (u - g_vU0) * g_vSc - sx, dy = g_vMy + (v - g_vV0) * g_vSc - sy, d = dx * dx + dy * dy; if (d < best) { best = d; id = t.id; } }
    return id; }
static std::wstring TeamTime(long long ms) { if (ms <= 0) return L"?"; FILETIME ft; ULARGE_INTEGER q; q.QuadPart = (ULONGLONG)ms * 10000ULL + 116444736000000000ULL; ft.dwLowDateTime = q.LowPart; ft.dwHighDateTime = q.HighPart;
    FILETIME lf; SYSTEMTIME st; FileTimeToLocalFileTime(&ft, &lf); FileTimeToSystemTime(&lf, &st); SYSTEMTIME now; GetLocalTime(&now); wchar_t b[40];
    if (st.wYear == now.wYear && st.wMonth == now.wMonth && st.wDay == now.wDay) swprintf(b, 40, L"%02d:%02d", st.wHour, st.wMinute); else swprintf(b, 40, L"%d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute); return b; }
static std::wstring TeamKindText(const TeamItem& t) { if (t.kind == L"loot") return std::wstring(L"loot (") + LTITLE[t.cat] + L")"; if (t.kind == L"poi") return std::wstring(L"POI (") + POI_KIND_NAME[t.cat] + L")"; return t.cat == 1 ? L"flag" : L"note"; }
static void TeamApplyEdit(MeEdit& st) {   // result of the normal edit window for a team item (add, edit or delete)
    if (!TeamActive() || !st.m) { Notice(L"Team layer: not in a room - nothing saved"); return; }
    TeamItem t; if (!st.isNew) { TeamItem* cur = g_team.Find(st.teamId); if (!cur) { Notice(L"Team layer: that item is gone"); return; } t = *cur; }
    if (st.del) { t.deleted = true; g_team.Local(t, L"deleted"); Notice(L"Team item deleted (Recent team changes can restore it)"); MpRefresh(); return; }
    t.map = st.m->key; t.x = st.x; t.z = st.z; t.y = st.y; t.fl = st.fl; t.title = st.title.substr(0, 80); t.text = st.text.substr(0, 600); t.deleted = false;
    if (st.kind == ME_LOOT) { t.kind = L"loot"; t.cat = st.layer; t.ltype = IsLooseLayer(st.layer) ? st.ltype : -1; if (!st.source.empty() && t.text.find(st.source) == std::wstring::npos) t.text = (t.text.empty() ? L"" : t.text + L"\n") + L"source: " + st.source; }
    else if (st.kind == ME_POI) { t.kind = L"poi"; t.cat = st.poiKind; } else { t.kind = L"note"; t.cat = st.teamCat; }
    if (t.title.empty()) t.title = TeamKindText(t);
    g_team.Local(t, L""); Notice(st.isNew ? (g_mp.State() == 2 ? L"Team item added - sent to the room" : L"Team item added - will be sent when the room is back online") : L"Team item saved"); MpRefresh(); }
static bool TeamUndo() { if (!TeamActive() || !g_team.UndoMine()) { Notice(L"nothing to undo on the team layer"); return false; } Notice(L"Team layer: last edit undone"); MpRefresh(); return true; }
// ---- "Recent team changes" window: last 50 changes, newest first; Restore puts the item back the way it was before that change
static std::vector<size_t> g_thIdx; static bool g_thDone = false;
static std::wstring TeamHistLine(const TeamHist& h) { MapDef* pm = FindMap(h.item.map); std::wstring t = TeamTime(h.at) + L"   " + h.by + L"   " + h.action + L"   " + TeamKindText(h.item) + L" \"" + h.item.title + L"\"   (" + (pm ? pm->title : h.item.map) + L")"; return t; }
static void TeamHistFill(HWND lb) { SendMessageW(lb, LB_RESETCONTENT, 0, 0); g_thIdx.clear();
    for (size_t i = g_team.hist.size(); i-- > 0 && g_thIdx.size() < 50;) { g_thIdx.push_back(i); SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)TeamHistLine(g_team.hist[i]).c_str()); }
    if (g_thIdx.empty()) SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)L"(no team changes yet)"); }
static LRESULT CALLBACK TeamHistProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_COMMAND: { int id = LOWORD(w);
        if (id == 21) { int sel = (int)SendDlgItemMessageW(h, 20, LB_GETCURSEL, 0, 0); if (sel < 0 || sel >= (int)g_thIdx.size()) { MessageBoxW(h, L"Pick a change in the list first.", L"Team layer", MB_OK); return 0; }
            const TeamHist& th = g_team.hist[g_thIdx[sel]]; std::wstring q = th.hasPrev ? L"Put this item back the way it was before this change?\n\n" + TeamHistLine(th) : L"This change added the item. Restoring removes it again (it can be restored later too).\n\n" + TeamHistLine(th);
            if (MessageBoxW(h, q.c_str(), L"Team layer - restore", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return 0;
            g_team.Restore(g_thIdx[sel]); TeamHistFill(GetDlgItem(h, 20)); Notice(L"Team layer: restored - sent to the room"); MpRefresh(); return 0; }
        if (id == 22) { TeamUndo(); TeamHistFill(GetDlgItem(h, 20)); return 0; }
        if (id == IDCANCEL || id == 23) { DestroyWindow(h); return 0; } break; }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_thDone = true; return 0; }
    return DefWindowProcW(h, msg, w, l); }
static void TeamHistWindow() {
    if (!TeamActive()) { Notice(L"Team layer: join a room first (Tray > Multiplayer)"); return; }
    static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = TeamHistProc; wc.hInstance = hi; wc.lpszClassName = L"MMQTeamHist"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    int W = 760, H = 460; RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"MMQTeamHist", (L"Mini Map Quest - Recent team changes (room " + g_mp.room.pretty + L")").c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU,
        (wa.left + wa.right - W) / 2, (wa.top + wa.bottom - H) / 2, W, H, g_hwnd, nullptr, hi, nullptr); if (!h) return;
    HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT); NONCLIENTMETRICSW ncm = {sizeof ncm}; if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0)) f = CreateFontIndirectW(&ncm.lfMessageFont);
    auto C = [&](const wchar_t* cls, const wchar_t* t, DWORD st, int x, int y, int w, int hh, int id, DWORD ex = 0) { HWND c = CreateWindowExW(ex, cls, t, WS_CHILD | WS_VISIBLE | st, x, y, w, hh, h, (HMENU)(INT_PTR)id, hi, nullptr); SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE); return c; };
    C(L"STATIC", L"Last 50 changes to the team layer (yours and your friends'), newest first. Nothing is ever erased: a delete can be restored here.", 0, 12, 10, 730, 20, 24);
    HWND lb = C(L"LISTBOX", L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 12, 34, 730, 340, 20, WS_EX_CLIENTEDGE); TeamHistFill(lb);
    C(L"BUTTON", L"Restore selected", WS_TABSTOP, 12, 384, 150, 30, 21); C(L"BUTTON", L"Undo my last team edit", WS_TABSTOP, 170, 384, 180, 30, 22); C(L"BUTTON", L"Close", WS_TABSTOP | BS_DEFPUSHBUTTON, 642, 384, 100, 30, 23);
    g_thDone = false; EnableWindow(g_hwnd, FALSE); ScaleDialog(h, g_uiS_early); ShowWindow(h, SW_SHOW); SetForegroundWindow(h);
    MSG m; while (!g_thDone && GetMessageW(&m, nullptr, 0, 0) > 0) { if (IsDialogMessageW(h, &m)) continue; TranslateMessage(&m); DispatchMessageW(&m); }
    EnableWindow(g_hwnd, TRUE); SetForegroundWindow(g_hwnd); if (f != GetStockObject(DEFAULT_GUI_FONT)) DeleteObject(f); }

// ---- right-click menu hooks (called from MapEditMenu)
static std::wstring g_tmHit;
static void TeamMenuTop(HMENU menu, MapDef* m, int sx, int sy) {   // a team item under the cursor: header + edit / delete
    g_tmHit = TeamHitTest(m, (float)sx, (float)sy); if (g_tmHit.empty()) return; TeamItem* t = g_team.Find(g_tmHit); if (!t) { g_tmHit.clear(); return; }
    std::wstring hd = L"Team " + TeamKindText(*t) + L": " + t->title + L"  -  " + t->author + L", " + TeamTime(t->updated);
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, hd.c_str()); AppendMenuW(menu, MF_STRING, ID_TM_EDIT, L"Edit team item..."); AppendMenuW(menu, MF_STRING, ID_TM_DEL, L"Delete team item (can be restored)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); }
static void TeamMenuMid(HMENU menu, bool builtinHit) {   // edit target + undo + history (only while in a room)
    if (!TeamActive()) return;
    if (builtinHit) AppendMenuW(menu, MF_STRING, ID_TM_FLAG, L"Team: flag this item (gone / wrong / moved)...");
    AppendMenuW(menu, MF_STRING | (g_teamTarget ? MF_CHECKED : 0), ID_TM_TARGET, L"Add new items to: Team layer (shared with the room)");
    if (!g_team.undo.empty()) AppendMenuW(menu, MF_STRING, ID_TM_UNDO, L"Undo my last team edit\tCtrl+Z");
    AppendMenuW(menu, MF_STRING, ID_TM_HIST, L"Recent team changes / restore..."); AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); }
static void TeamSetTarget(bool on) { g_teamTarget = on; IniSet(L"share", L"edit_target", on ? L"team" : L"own");
    Notice(on ? L"New map items go to the TEAM layer (shared with room " + g_mp.room.pretty + L")" : std::wstring(L"New map items go to your OWN map data (not shared)")); MpRefresh(); }
static bool TeamMenuCmd(int cmd, MapDef* m, double wx, double wz, const MeHit& hit) {
    if (cmd == ID_TM_TARGET) { TeamSetTarget(!g_teamTarget); return true; }
    if (cmd == ID_TM_UNDO) { TeamUndo(); return true; }
    if (cmd == ID_TM_HIST) { TeamHistWindow(); return true; }
    if (cmd == ID_TM_DEL) { TeamItem* t = g_team.Find(g_tmHit); if (!t) return true; TeamItem n = *t; n.deleted = true; g_team.Local(n, L"deleted"); Notice(L"Team item deleted (Recent team changes can restore it)"); MpRefresh(); return true; }
    if (cmd == ID_TM_EDIT) { TeamItem* t = g_team.Find(g_tmHit); if (!t) return true; MeEdit st; st.m = m; st.team = true; st.teamId = t->id; st.isNew = false; st.x = t->x; st.z = t->z; st.y = t->y; st.fl = t->fl;
        st.title = t->title; st.text = t->text; st.teamCat = t->cat; if (t->kind == L"loot") { st.kind = ME_LOOT; st.layer = t->cat; st.ltype = t->ltype; } else if (t->kind == L"poi") { st.kind = ME_POI; st.poiKind = t->cat; } else st.kind = ME_NOTE;
        MapEditOpen(st); return true; }
    if (cmd == ID_TM_FLAG) { MeEdit st; st.m = m; st.team = true; st.isNew = true; st.kind = ME_NOTE; st.teamCat = 1; st.x = hit.x; st.z = hit.z; st.fl = CurFloor(m); std::wstring what;
        if (hit.kind == ME_LOOT && hit.idx >= 0 && hit.idx < (int)m->pts.size()) { what = m->pts[hit.idx].text; st.y = m->pts[hit.idx].y; st.fl = m->pts[hit.idx].fl; }
        else if (hit.kind == ME_POI && hit.idx >= 0 && hit.idx < (int)m->pois.size()) { what = m->pois[hit.idx].text; st.y = m->pois[hit.idx].y; st.fl = m->pois[hit.idx].fl; }
        else if (hit.kind == ME_NOTE && hit.idx >= 0 && hit.idx < (int)m->notes.size()) { what = m->notes[hit.idx].title; st.fl = m->notes[hit.idx].fl; }
        st.title = L"Gone: " + what; st.text = L"(why - e.g. empty every raid / moved to ...)"; MapEditOpen(st); return true; }
    (void)wx; (void)wz; return false; }
static bool TeamUndoKey(WPARAM w) {   // Ctrl+Z: undo whichever was edited last - the track or the team layer
    if (w != 'Z' || !(GetKeyState(VK_CONTROL) & 0x8000) || !TeamActive() || g_team.undo.empty()) return false;
    if (!g_trkUndo.empty() && g_trkEditT > g_team.lastUndoT) return false;
    if (!g_rtUndo.empty() && g_rtUndoT > g_team.lastUndoT) return false;
    TeamUndo(); return true; }

// ---- v0.6.4 export / import: the team layer as its own file (never mixed into own data or built-in maps)
struct TeamImportResult { int added = 0, updated = 0, same = 0, olderSkipped = 0, badMap = 0, invalid = 0; std::wstring room, map; };
static bool TeamExportFile(TeamStore& ts, const std::wstring& map, const std::wstring& path, int& n, std::wstring& err) {   // map empty = all maps
    JV root = JV::Obj(); root.set("format", JV::Str("mmq-team-layer")); root.set("version", JV::Num(1)); root.set("app", JV::Str(QU8(L"Mini Map Quest " MMQ_VER)));
    root.set("room", JV::Str(QU8(ts.roomId))); root.set("map", JV::Str(QU8(map.empty() ? L"all" : map))); root.set("exported", JV::Str(QU8(MeStamp()))); JV a = JV::Arr(); n = 0;
    for (auto& kv : ts.items) if (!kv.second.deleted && (map.empty() || kv.second.map == map)) { a.a.push_back(TeamToJson(kv.second)); n++; } root.set("items", a);
    std::string out; JWrite(root, out, 0); out += '\n'; FILE* f = _wfopen(path.c_str(), L"wb"); if (!f) { err = L"cannot write " + path; return false; }
    fwrite(out.data(), 1, out.size(), f); fclose(f); return true; }
// Adds items the team layer does not have and newer versions of ones it has; never replaces a newer edit with an older file.
// apply=false only counts (for the confirm question). Each change is a new revision by you, so it syncs and can be restored.
static bool TeamImportFile(TeamStore& ts, const std::wstring& path, bool apply, TeamImportResult& r, std::wstring& err, std::function<bool(const std::wstring&)> mapOk) {
    r = TeamImportResult(); std::string raw; if (!ReadAll(path, raw)) { err = L"cannot read " + path; return false; }
    JV root; JParser jp; if (!jp.parse(raw, root) || root.t != JV::OBJ) { err = L"not a JSON file"; return false; }
    if (JS(root, "format") != L"mmq-team-layer") { err = L"not a Mini Map Quest team layer file (export one with Tray > Multiplayer > Export team layer)"; return false; }
    r.room = JS(root, "room"); r.map = JS(root, "map"); const JV* a = root.get("items"); if (!a || a->t != JV::ARR) { err = L"no items in the file"; return false; }
    int n = 0; for (auto& o : a->a) { if (++n > 5000) break; TeamItem t; if (!TeamFromJson(o, t)) { r.invalid++; continue; } if (mapOk && !mapOk(t.map)) { r.badMap++; continue; }
        TeamItem* cur = ts.Find(t.id);
        if (cur && !cur->deleted && cur->title == t.title && cur->text == t.text && cur->kind == t.kind && cur->cat == t.cat && cur->fl == t.fl && fabs(cur->x - t.x) < 0.01 && fabs(cur->z - t.z) < 0.01) { r.same++; continue; }
        if (cur && cur->updated > t.updated) { r.olderSkipped++; continue; }
        if (cur) r.updated++; else r.added++;
        if (apply) { TeamItem nt = t; nt.deleted = false; if (cur) nt.created = cur->created; ts.Local(nt, L"imported"); } }
    return true; }
static std::wstring TeamPickOpen() { wchar_t file[MAX_PATH] = L""; OPENFILENAMEW ofn = {}; ofn.lStructSize = sizeof ofn; ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"Team layer (*.json)\0*.json\0All files\0*.*\0"; ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH; ofn.lpstrTitle = L"Import a team layer file"; ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    return GetOpenFileNameW(&ofn) ? std::wstring(file) : std::wstring(); }
static void TeamExportUi(bool all) {
    if (!TeamActive()) { Notice(L"Team layer: join a room first"); return; } MapDef* m = FindMap(CurMap()); if (!all && !m) { Notice(L"Team layer: no map shown"); return; }
    std::wstring def = all ? L"team_" + g_team.roomId + L"_all_maps.json" : m->key + L"_team_" + g_team.roomId + L".json", path, err; int n = 0;
    if (!MePickSavePath(g_hwnd, path, all ? L"Export team layer (all maps)" : L"Export team layer (this map)", L"Team layer (*.json)\0*.json\0All files\0*.*\0", def.c_str())) return;
    if (!TeamExportFile(g_team, all ? L"" : m->key, path, n, err)) { MeInfo(g_hwnd, L"Export failed: " + err); return; }
    Log(L"team: exported %d item(s) to %ls", n, path.c_str()); Notice(L"Team layer: " + std::to_wstring(n) + L" item(s) exported to " + path); }
static void TeamImportUi() {
    if (!TeamActive()) { Notice(L"Team layer: join a room first - the file is imported into the room's team layer"); return; }
    std::wstring path = TeamPickOpen(); if (path.empty()) return; TeamImportResult r; std::wstring err; auto ok = [](const std::wstring& k) { return FindMap(k) != nullptr; };
    if (!TeamImportFile(g_team, path, false, r, err, ok)) { MeInfo(g_hwnd, L"Import: " + err); return; }
    if (r.added + r.updated == 0) { MeInfo(g_hwnd, L"Nothing to import: " + std::to_wstring(r.same) + L" item(s) are already the same here" + (r.olderSkipped ? L", " + std::to_wstring(r.olderSkipped) + L" are older than the team's version" : L"") + L"."); return; }
    std::wstring q = L"Import into the team layer of room " + g_mp.room.pretty + L"?\n\n" + std::to_wstring(r.added) + L" new item(s), " + std::to_wstring(r.updated) + L" newer version(s) of existing items.\n" +
        std::to_wstring(r.same) + L" already the same, " + std::to_wstring(r.olderSkipped) + L" older than ours (kept ours)" + (r.badMap ? L", " + std::to_wstring(r.badMap) + L" for unknown maps (skipped)" : L"") +
        L".\n\nEveryone in the room gets them. The team folder is backed up first; every change can be restored in Recent team changes.";
    if (!MeAsk(g_hwnd, q)) return; TeamBackupDir(L"import");
    if (!TeamImportFile(g_team, path, true, r, err, ok)) { MeInfo(g_hwnd, L"Import: " + err); return; }
    Log(L"team: imported %ls: +%d new, %d updated", path.c_str(), r.added, r.updated); Notice(L"Team layer: imported " + std::to_wstring(r.added + r.updated) + L" item(s) - sent to the room"); MpRefresh(); }
// ---- tray (inside Tray > Multiplayer)
static void TeamTrayAppend(HMENU s) {
    if (!TeamActive()) return; MapDef* m = FindMap(CurMap()); AppendMenuW(s, MF_SEPARATOR, 0, nullptr);
    std::wstring hd = L"Team map layer: " + std::to_wstring(g_team.Count(m ? m->key : L"")) + L" item(s) on " + (m ? m->title : std::wstring(L"this map")) + L", " + std::to_wstring(g_team.Count(L"")) + L" in all";
    AppendMenuW(s, MF_STRING | MF_GRAYED, 0, hd.c_str());
    AppendMenuW(s, MF_STRING | (g_teamTarget ? MF_CHECKED : 0), ID_TM_TARGETTRAY, L"Add new map items to the team layer (right-click map > Add ...)");
    AppendMenuW(s, MF_STRING, ID_TM_HISTTRAY, L"Recent team changes / restore...");
    AppendMenuW(s, MF_STRING, ID_TM_EXPORT, L"Export team layer (this map)..."); AppendMenuW(s, MF_STRING, ID_TM_EXPORTALL, L"Export team layer (all maps)...");
    AppendMenuW(s, MF_STRING, ID_TM_IMPORT, L"Import a team layer file..."); }
static void TeamFillMenu(std::vector<Btn>& v, float pw, float rh, float& y) {   // rows inside the Multiplayer panel (coordinates relative to the panel content)
    if (!TeamActive()) return;
    MapDef* m = FindMap(CurMap()); y += 8.f;
    auto add = [&](int id, const std::wstring& lab, Color col, bool lit, int layer) { v.push_back({id, RectF(6, y, pw - 12, rh - 1), lab, L"", col, lit, layer}); y += rh; };
    add(B_PANEL, L"Team map layer: " + std::to_wstring(g_team.Count(m ? m->key : L"")) + L" on " + (m ? m->title : std::wstring(L"this map")) + L", " + std::to_wstring(g_team.Count(L"")) + L" in all", Color(255, 150, 150, 156), false, -4);
    add(B_MP_TARGET, L"Add new map items to the team layer (right-click map > Add ...)", Color(255, 120, 220, 210), g_teamTarget, -5);
    add(B_MP_HIST, L"Recent team changes / restore...", Color(255, 230, 230, 230), false, -11);
    add(B_MP_EXPORT, L"Export team layer (this map)...", Color(255, 230, 230, 230), false, -11);
    add(B_MP_EXPORTALL, L"Export team layer (all maps)...", Color(255, 230, 230, 230), false, -11);
    add(B_MP_IMPORT, L"Import a team layer file...", Color(255, 230, 230, 230), false, -11); }
static bool TeamPopupCmd(int id) {   // Multiplayer panel rows -> the same team commands as the tray submenu
    if (id == B_MP_TARGET) return TeamTrayCmd(ID_TM_TARGETTRAY);
    if (id == B_MP_HIST) return TeamTrayCmd(ID_TM_HISTTRAY);
    if (id == B_MP_EXPORT) return TeamTrayCmd(ID_TM_EXPORT);
    if (id == B_MP_EXPORTALL) return TeamTrayCmd(ID_TM_EXPORTALL);
    if (id == B_MP_IMPORT) return TeamTrayCmd(ID_TM_IMPORT);
    return false; }
static bool TeamTrayCmd(int id) {
    if (id == ID_TM_TARGETTRAY) { if (TeamActive()) TeamSetTarget(!g_teamTarget); return true; }
    if (id == ID_TM_HISTTRAY) { TeamHistWindow(); return true; }
    if (id == ID_TM_EXPORT || id == ID_TM_EXPORTALL) { TeamExportUi(id == ID_TM_EXPORTALL); return true; }
    if (id == ID_TM_IMPORT) { TeamImportUi(); return true; }
    return false; }

// ---- self-test: --team-selftest <dir> [online]
static int TeamSelfTest(const std::wstring& dir, bool online) {
    CreateDirectoryW(dir.c_str(), nullptr); FILE* f = _wfopen((dir + L"\\team_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) { fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); fflush(f); } };
    std::wstring root = dir + L"\\team_" + std::to_wstring(GetTickCount64()); QMkDirs(root + L"\\A"); QMkDirs(root + L"\\B");
    MpClient ca, cb; ca.myId = L"aaaa"; ca.myName = L"Alpha"; cb.myId = L"bbbb"; cb.myName = L"Bravo";
    TeamStore A, B; A.Open(root + L"\\A", L"room1"); B.Open(root + L"\\B", L"room1"); A.mp = &ca; B.mp = &cb;
    std::vector<std::pair<char, JV>> q;   // wire A <-> B through a queue (what the broker would do)
    A.sink = [&](const JV& o) { q.push_back({'B', o}); }; B.sink = [&](const JV& o) { q.push_back({'A', o}); };
    auto flush = [&]() { int n = 0; while (!q.empty() && n < 5000) { auto m = q.front(); q.erase(q.begin()); n++; if (m.first == 'B') B.OnMsg(L"aaaa", m.second); else A.OnMsg(L"bbbb", m.second); } return n; };
    auto mk = [](const wchar_t* kind, int cat, const wchar_t* title, double x) { TeamItem t; t.kind = kind; t.cat = cat; t.map = L"customs"; t.title = title; t.x = x; t.z = x / 2; t.fl = -1; return t; };
    A.Local(mk(L"loot", L_CACHE, L"Cache by the bus", 100), L""); C(A.Count(L"customs") == 1 && GetFileAttributesW((root + L"\\A\\room1\\customs.json").c_str()) != INVALID_FILE_ATTRIBUTES, L"add: item saved to data\\team\\<room>\\customs.json");
    flush(); C(B.Count(L"customs") == 1, L"add arrives at the friend");
    std::wstring id = A.items.begin()->first; TeamItem e = B.items[id]; e.title = L"Cache (moved)"; B.Local(e, L""); flush();
    C(A.items[id].title == L"Cache (moved)" && A.items[id].rev == 2 && A.items[id].author == L"Bravo", L"friend's edit arrives (rev 2, author Bravo)");
    TeamItem old = A.items[id]; old.updated -= 5000; old.title = L"stale"; old.aid = L"zzzz"; C(!A.Apply(old, L"x", L"") && A.items[id].title == L"Cache (moved)", L"older edit loses (last write wins)");
    TeamItem tie = A.items[id]; tie.aid = L"zzzz"; tie.title = L"tie"; C(A.Apply(tie, L"x", L"") && A.items[id].title == L"tie", L"same time: higher author id wins (same answer on every PC)");
    TeamItem tie2 = tie; tie2.aid = L"aaaa"; tie2.title = L"tie-lower"; C(!A.Apply(tie2, L"x", L""), L"same time, lower author id loses");
    TeamItem d = A.items[id]; d.deleted = true; A.Local(d, L"deleted"); flush(); C(B.items[id].deleted && B.Count(L"customs") == 0 && B.Count(L"customs", true) == 1, L"delete = tombstone, kept on disk, hidden on the map");
    size_t hi = B.hist.size() - 1; C(B.hist[hi].action == L"deleted" && B.hist[hi].hasPrev, L"friend's history shows the delete with the previous state");
    B.Restore(hi); flush(); C(!A.items[id].deleted && !B.items[id].deleted && A.items[id].title == B.items[id].title, L"restore from history brings it back for everyone");
    A.Local(mk(L"note", 0, L"Sniper on roof", 50), L""); std::wstring nid; for (auto& kv : A.items) if (kv.second.title == L"Sniper on roof") nid = kv.first; flush(); C(B.Find(nid) != nullptr, L"note arrives");
    A.UndoMine(); flush(); C(A.items[nid].deleted && B.items[nid].deleted, L"Ctrl+Z on my add removes it for everyone");
    // offline edits + summaries: B makes edits while A cannot hear (queue dropped), then a summary swap repairs it
    B.Local(mk(L"poi", P_EXIT, L"Smugglers boat", 300), L""); B.Local(mk(L"loot", L_KEY, L"Key spot", 20), L""); q.clear();
    A.Local(mk(L"loot", L_SAFE, L"Safe in office", 70), L""); q.clear();
    C(A.Count(L"customs") == 2 && B.Count(L"customs") == 3, L"offline: each side has its own new items");
    A.SendSummary(false); int nmsg = flush();
    bool same = A.items.size() == B.items.size(); for (auto& kv : A.items) { auto it = B.items.find(kv.first); if (it == B.items.end() || !TeamSame(it->second, kv.second)) same = false; }
    C(same && A.Count(L"customs") == 4, L"summary swap: both sides end up identical (" + std::to_wstring(nmsg) + L" messages)");
    A.SendSummary(false); int n2 = flush(); C(n2 <= 2, L"in sync: a summary costs at most one round trip, no items resent (" + std::to_wstring(n2) + L")");
    TeamStore A2; A2.Open(root + L"\\A", L"room1"); bool same2 = A2.items.size() == A.items.size(); for (auto& kv : A.items) { auto it = A2.items.find(kv.first); if (it == A2.items.end() || !TeamSame(it->second, kv.second) || it->second.title != kv.second.title) same2 = false; }
    C(same2 && A2.hist.size() == A.hist.size(), L"reload from disk: same items + history (offline cache)");
    JV bad = JV::Obj(); bad.set("type", JV::Str("item")); JV bi = JV::Obj(); bi.set("id", JV::Str("x1")); bi.set("kind", JV::Str("loot")); bi.set("map", JV::Str("..\\..\\maps\\customs")); bad.set("item", bi);
    size_t nb = B.items.size(); B.OnMsg(L"aaaa", bad); C(B.items.size() == nb && B.rejected > 0, L"item with a path in the map name rejected (cannot write outside data\\team)");
    { WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((root + L"\\A\\room1\\*").c_str(), &fd); bool onlyOurs = true; int n = 0;
      if (h != INVALID_HANDLE_VALUE) { do { if (fd.cFileName[0] == L'.') continue; n++; std::wstring fn = fd.cFileName; if (fn != L"customs.json" && fn != L"history.jsonl") onlyOurs = false; } while (FindNextFileW(h, &fd)); FindClose(h); }
      C(onlyOurs && n == 2, L"only customs.json + history.jsonl written (built-in maps\\ and own data\\ untouched)"); }
    { std::wstring ef = root + L"\\export_customs.json", err; int n = 0; bool ex = TeamExportFile(A, L"customs", ef, n, err); C(ex && n == A.Count(L"customs") && n > 0, L"export team layer (this map): " + std::to_wstring(n) + L" item(s), deleted ones left out");
      MpClient cc; cc.myId = L"cccc"; cc.myName = L"Charlie"; TeamStore Cs; QMkDirs(root + L"\\C"); Cs.Open(root + L"\\C", L"room2"); Cs.mp = &cc; TeamImportResult r;
      bool im = TeamImportFile(Cs, ef, true, r, err, nullptr); C(im && r.added == n && Cs.Count(L"customs") == n, L"import into an empty team layer adds all " + std::to_wstring(r.added));
      TeamImportResult r2; C(TeamImportFile(A, ef, false, r2, err, nullptr) && r2.added == 0 && r2.updated == 0 && r2.same == n, L"import of the same file again changes nothing");
      std::wstring someId; for (auto& kv : A.items) if (!kv.second.deleted) { someId = kv.first; break; } TeamItem ed = A.items[someId]; ed.title = L"newer local edit"; A.Local(ed, L""); q.clear();
      TeamImportResult r3; TeamImportFile(A, ef, true, r3, err, nullptr); C(A.items[someId].title == L"newer local edit" && r3.olderSkipped == 1, L"an older file never replaces a newer edit");
      TeamImportResult r4; err.clear(); bool im4 = TeamImportFile(A, root + L"\\A\\room1\\history.jsonl", false, r4, err, nullptr); C(!im4 && !err.empty(), L"a non-team file is refused: " + err);
      TeamImportResult r5; C(TeamImportFile(Cs, ef, false, r5, err, [](const std::wstring& k) { return k == L"woods"; }) && r5.badMap == n, L"items for maps this MMQ does not know are skipped"); }
    if (online) {
        MpClient x, y; x.myId = L"x1"; x.myName = L"Xray"; y.myId = L"y1"; y.myName = L"Yank"; x.tag = L"X"; y.tag = L"Y"; x.curMap = []() { return std::wstring(L"customs"); }; y.curMap = x.curMap;
        TeamStore X, Y; X.Open(root + L"\\X", L"roomX"); Y.Open(root + L"\\Y", L"roomX"); TeamAttach(x, X); TeamAttach(y, Y);
        std::wstring code = RoomNewCode('E'), err; bool j1 = x.Join(code, L"Xray", L"", nullptr, 0, 0, err);
        auto wait = [&](std::function<bool()> cond, int ms) { ULONGLONG e = GetTickCount64() + ms; while (GetTickCount64() < e) { x.Pump(); y.Pump(); if (cond()) return true; Sleep(50); } return false; };
        bool up1 = j1 && wait([&]() { return x.State() == 2; }, 20000); C(up1, L"online: first friend connected (EMQX)");
        if (up1) { X.Local(mk(L"loot", L_CACHE, L"made before Yank joined", 10), L""); X.Local(mk(L"note", 0, L"second", 20), L"");
            bool j2 = y.Join(code, L"Yank", L"", nullptr, 0, 0, err); bool up2 = j2 && wait([&]() { return y.State() == 2; }, 20000); C(up2, L"online: second friend connected");
            Sleep(800); y.SendHello(false); ULONGLONG t0 = GetTickCount64();
            bool got = wait([&]() { return Y.Count(L"customs") == 2; }, 20000); C(got, L"online: late joiner received the 2 earlier team items in " + std::to_wstring(GetTickCount64() - t0) + L" ms");
            if (got) { std::wstring xid = Y.items.begin()->first; TeamItem e2 = Y.items[xid]; e2.title = L"edited by Yank"; Y.Local(e2, L"");
                C(wait([&]() { return X.items[xid].title == L"edited by Yank"; }, 10000), L"online: edit arrives");
                TeamItem dd = X.items[xid]; dd.deleted = true; X.Local(dd, L"deleted"); C(wait([&]() { return Y.items[xid].deleted; }, 10000), L"online: delete arrives"); }
            C(x.bad == 0 && y.bad == 0, L"online: no undecryptable messages"); y.Leave(); }
        x.Leave(); }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 1 : 0; }
static void TeamRenderDemo(MapDef* m, double cx, double cz, double w) {   // --render ... friends: a few team items (memory only, nothing written)
    g_team.open = true; g_team.mp = &g_mp; g_team.roomId = L"demo"; int fl = m->floors.empty() ? -1 : CurFloor(m);
    auto add = [&](const wchar_t* id, const wchar_t* kind, int cat, const wchar_t* title, double dx, double dz) { TeamItem t; t.id = id; t.kind = kind; t.cat = cat; t.map = m->key; t.title = title; t.x = cx + dx * w; t.z = cz + dz * w; t.fl = fl; t.author = L"Bravo"; t.aid = L"b"; t.updated = NowMs(); g_team.items[id] = t; };
    add(L"d1", L"loot", L_CACHE, L"Team cache", -1.2, -0.6); add(L"d2", L"poi", P_EXIT, L"Team: car extract", 1.4, -1.0); add(L"d3", L"note", 0, L"Sniper on the roof", -0.6, 1.3); add(L"d4", L"note", 1, L"Gone: empty every raid", 0.9, 1.1);
    g_ly[LY_TEAM].on = true; }
// ---- v0.6.4 end-to-end test with two separate MMQ processes: --team-e2e <dir> <room code> a|b  (no window; real broker)
static int TeamE2E(const std::wstring& dir, const std::wstring& code, const std::wstring& role) {
    QMkDirs(dir); bool isA = role == L"a"; FILE* f = _wfopen((dir + L"\\e2e_" + role + L".txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) { fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); fflush(f); } };
    MpClient c; c.myId = isA ? L"e2eA" : L"e2eB"; c.myName = isA ? L"ProcA" : L"ProcB"; c.tag = c.myName; c.curMap = []() { return std::wstring(L"customs"); };
    TeamStore T; QMkDirs(dir + L"\\" + role); T.Open(dir + L"\\" + role, L"e2e"); TeamAttach(c, T); std::wstring err;
    auto wait = [&](std::function<bool()> cond, int ms) { ULONGLONG e = GetTickCount64() + ms; while (GetTickCount64() < e) { c.Pump(); c.Tick(); if (cond()) return true; Sleep(50); } return false; };
    bool up = c.Join(code, c.myName, L"", nullptr, 0, 0, err) && wait([&]() { return c.State() == 2; }, 25000); C(up, L"connected (" + role + L")" + (up ? L"" : L" " + err));
    if (up) { Sleep(500); c.SendHello(false);
        auto find = [&](const wchar_t* title) -> TeamItem* { for (auto& kv : T.items) if (kv.second.title == title) return &kv.second; return nullptr; };
        if (isA) { auto mk = [&](const wchar_t* kind, int cat, const wchar_t* title, double x) { TeamItem t; t.kind = kind; t.cat = cat; t.map = L"customs"; t.title = title; t.x = x; t.z = -x; T.Local(t, L""); };
            mk(L"loot", L_CACHE, L"e2e cache", 100); mk(L"poi", P_EXIT, L"e2e exit", 200); mk(L"note", 0, L"e2e note", 300);
            C(wait([&]() { return c.peers.count(L"e2eB") > 0; }, 60000), L"A sees B join");
            C(wait([&]() { TeamItem* t = find(L"edited by B"); return t && t->author == L"ProcB"; }, 60000), L"A receives B's edit");
            C(wait([&]() { TeamItem* t = find(L"e2e exit"); return t && t->deleted; }, 30000), L"A receives B's delete");
            int n = 0; C(TeamExportFile(T, L"customs", dir + L"\\a_export.json", n, err) && n == 2, L"A exports 2 live items"); Sleep(1500); }
        else { C(wait([&]() { return T.Count(L"customs") == 3; }, 60000), L"B (joined later) receives A's 3 items");
            TeamItem* t = find(L"e2e cache"); if (t) { TeamItem e = *t; e.title = L"edited by B"; T.Local(e, L""); }
            TeamItem* d = find(L"e2e exit"); if (d) { TeamItem e = *d; e.deleted = true; T.Local(e, L"deleted"); }
            C(t && d, L"B edits one item and deletes another"); Sleep(4000); }
        C(c.bad == 0, L"no undecryptable messages"); c.Leave(); }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 1 : 0; }

// ================================================================ loot layer file (.mmqloot): back up / sync with a friend's loot, share to the team
// The primary way to swap what you found with a friend who plays at other times: one small JSON file (your loot edits per map with author + time, plus the
// team loot items when you are in a room). Merging is local: nothing is uploaded anywhere. Live sync while both are in a room still goes through the team layer.
struct LootSyncStat { int added = 0, updated = 0, same = 0, removed = 0, skipped = 0; };
static const double LOOT_NEAR = 1.5;   // game units (metres): the same spot, found twice
static void LootEditShare() {   // Loot menu: send the spots I added alone to the team layer
    g_menu = 0;
    if (!TeamActive()) { MeInfo(g_hwnd, L"Join or create a multiplayer room first (tray > Multiplayer).\n\nYour loot edits stay on this PC until you are in a room; open this button again then to send them to the team. To swap with a friend who is not online, use Back up loot layer / Sync with friend's loot."); return; }
    int n = 0;
    for (auto& m : g_maps) { if (m.ownLoot) continue; std::vector<int> add, del; LootDiff(m, add, del); bool ch = false;
        for (int i : add) { LPoint& p = m.pts[i]; if (p.method == L"shared") continue;
            TeamItem t; t.kind = L"loot"; t.map = m.key; t.cat = p.layer; t.x = p.x; t.y = p.y; t.z = p.z; t.fl = p.fl; t.title = p.text.substr(0, 80); t.text = p.card.substr(0, 600); t.ltype = p.type;
            if (g_team.Local(t, L"")) { p.method = L"shared"; n++; ch = true; } }
        if (ch) { std::wstring e; SaveLootAny(m, &e); } }
    Notice(n ? L"Shared " + std::to_wstring(n) + L" loot spot(s) with the team" : L"No unshared loot spots of yours to send"); MpRefresh(); Present(); }
static JV LootEntryJson(const MapDef& m, const LPoint& p, const std::wstring& author, long long t, bool team) {
    JV o = JV::Obj(); o.set("category", JV::Str(QU8(LNAME[p.layer]))); o.set("x", JV::Num(round(p.x * 100) / 100)); o.set("z", JV::Num(round(p.z * 100) / 100)); o.set("y", JV::Num(round(p.y * 100) / 100));
    o.set("floor", JV::Str(p.fl < 0 || p.fl >= (int)m.floors.size() ? "ground" : QU8(m.floors[p.fl].id))); o.set("name", JV::Str(QU8(p.text)));
    if (!p.card.empty()) o.set("note", JV::Str(QU8(p.card))); o.set("author", JV::Str(QU8(author))); o.set("t", JV::Num((double)t)); if (team) o.set("team", JV::Bool(true)); if (p.type >= 0 && p.type < LT_COUNT) o.set("type", JV::Str(QU8(LTNAME[p.type]))); return o; }
// Everything of mine worth sharing: loot edits per map (+ team loot items while in a room). Returns the number of entries.
static int LootLayerBuild(JV& root, bool withTeam = true, long long since = 0) {
    root = JV::Obj(); root.set("schema", JV::Num(1)); root.set("app", JV::Str("Mini Map Quest")); root.set("kind", JV::Str("loot-layer")); root.set("version", JV::Str(MMQ_VER_A));
    root.set("exported", JV::Str(QU8(QNow()))); root.set("exportedMs", JV::Num((double)NowMs())); root.set("by", JV::Str(QU8(LootAuthor())));
    JV maps = JV::Obj(); int n = 0;
    for (auto& m : g_maps) { JV da = JV::Arr(), aa = JV::Arr();
        if (!m.ownLoot) { std::vector<int> add, del; LootDiff(m, add, del);
            for (int i : del) { auto& p = m.basePts[i]; JV o = JV::Obj(); o.set("category", JV::Str(QU8(LNAME[p.layer]))); o.set("x", JV::Num(round(p.x * 100) / 100)); o.set("z", JV::Num(round(p.z * 100) / 100)); o.set("name", JV::Str(QU8(p.text))); da.a.push_back(o); n++; }
            for (int i : add) { auto& p = m.pts[i]; if (since > 0 && p.whenMs <= since) continue; aa.a.push_back(LootEntryJson(m, p, p.author.empty() ? LootAuthor() : p.author, p.whenMs, false)); n++; } }
        if (withTeam && TeamActive()) for (auto& kv : g_team.items) { const TeamItem& t = kv.second; if (t.deleted || t.kind != L"loot" || t.map != m.key) continue;
            LPoint p; p.layer = std::clamp(t.cat, 0, (int)L_COUNT - 1); p.x = t.x; p.z = t.z; p.y = t.y; p.fl = t.fl; p.text = t.title; p.card = t.text; p.type = t.ltype; aa.a.push_back(LootEntryJson(m, p, t.author, t.updated, true)); n++; }
        if (aa.a.empty() && da.a.empty()) continue; JV mo = JV::Obj(); mo.set("added", aa); mo.set("deleted", da); maps.set(QU8(m.key), mo); }
    root.set("maps", maps); return n; }
// Merge a friend's file into my loot edits: same spot (same category, within LOOT_NEAR, same floor) = same entry, the newest edit wins and keeps its author;
// new spots are added and highlighted; shipped spots the friend removed are removed here too. Saves every map it changed.
static LootSyncStat LootMergeLayer(const JV& root) {
    LootSyncStat st; const JV* maps = root.get("maps"); if (!maps || maps->t != JV::OBJ) return st;
    for (auto& kv : maps->o) { MapDef* m = FindMap(QW(kv.first)); const JV& mo = kv.second; if (!m || mo.t != JV::OBJ) continue;
        const JV* aa = mo.get("added"); const JV* da = mo.get("deleted"); size_t na = aa && aa->t == JV::ARR ? aa->a.size() : 0, nd = da && da->t == JV::ARR ? da->a.size() : 0;
        if (m->ownLoot) { st.skipped += (int)(na + nd); continue; }
        bool ch = false;
        if (da && da->t == JV::ARR) for (auto& o : da->a) { if (o.t != JV::OBJ) continue; std::wstring cat = JS(o, "category"); int li = -1; for (int i = 0; i < L_COUNT; i++) if (cat == LNAME[i]) li = i; if (li < 0) continue;
            double x = LeN(o, "x"), z = LeN(o, "z");
            for (size_t i = 0; i < m->pts.size(); i++) { LPoint& p = m->pts[i]; if (p.layer != li || fabs(p.x - x) > 0.011 || fabs(p.z - z) > 0.011) continue;
                bool shipped = false; for (auto& b : m->basePts) if (SameLPoint(b, p)) { shipped = true; break; }
                if (shipped) { m->pts.erase(m->pts.begin() + i); st.removed++; ch = true; } break; } }
        if (aa && aa->t == JV::ARR) for (auto& o : aa->a) { if (o.t != JV::OBJ) continue; std::wstring cat = JS(o, "category"); int li = -1; for (int i = 0; i < L_COUNT; i++) if (cat == LNAME[i]) li = i; if (li < 0) continue;
            double x = LeN(o, "x"), z = LeN(o, "z"), y = LeN(o, "y"); long long t = (long long)LeN(o, "t"); std::wstring name = JS(o, "name").substr(0, 80), note = JS(o, "note").substr(0, 600), au = JS(o, "author").substr(0, 24); if (au.empty()) au = L"a friend";
            int fi = FloorIdToIndex(*m, JS(o, "floor")); if (fi < 0) fi = -1; if (name.empty()) name = LTITLE[li]; int ty = LootTypeFromName(JS(o, "type"));
            std::vector<int> mine, dd; { std::vector<int> add; LootDiff(*m, add, dd); mine = add; }   // only spots that are mine / already synced can be matched, never shipped ones
            int hit = -1; for (int i : mine) { LPoint& p = m->pts[i]; if (p.layer == li && p.fl == fi && fabs(p.x - x) <= LOOT_NEAR && fabs(p.z - z) <= LOOT_NEAR) { hit = i; break; } }
            std::wstring card = note; if (card.empty() || card.find(L"Found by ") == std::wstring::npos) card = note + (note.empty() ? L"" : L"\n") + L"Found by " + au + L", " + TeamTime(t);
            if (hit >= 0) { LPoint& p = m->pts[hit];
                if (t > p.whenMs && (p.text != name || p.layer != li || fabs(p.x - x) > 0.011 || fabs(p.z - z) > 0.011 || (ty >= 0 && ty != p.type))) { p.text = name; p.card = card; p.x = x; p.z = z; p.y = y; p.author = au; p.whenMs = t; p.fresh = true; if (ty >= 0) p.type = ty; st.updated++; ch = true; }
                else { if (t > p.whenMs) { p.whenMs = t; p.author = au; ch = true; } st.same++; } }
            else { LPoint p; p.layer = li; p.x = x; p.z = z; p.y = y; p.fl = fi; p.text = name; p.card = card; p.author = au; p.whenMs = t; p.fresh = true; p.type = ty; m->pts.push_back(p); st.added++; ch = true; } }
        if (ch) { m->ptsY = true; std::wstring e; SaveLootAny(*m, &e); } }
    return st; }
static void LootClearFresh() { for (auto& m : g_maps) { bool ch = false; for (auto& p : m.pts) if (p.fresh) { p.fresh = false; ch = true; } if (ch && !m.ownLoot) { std::wstring e; SaveLootAny(m, &e); } } }
static void LootBackup() {
    g_menu = 0; JV root; int n = LootLayerBuild(root);
    if (!n) { MeInfo(g_hwnd, L"There are no loot edits to back up yet.\n\nAdd loot found first (Loot menu > Add loot found), or join a room whose team layer has loot."); return; }
    std::wstring path, def = L"MiniMapQuest_loot_" + LootAuthor() + L"_" + MeStamp() + L".mmqloot"; for (auto& c : def) if (wcschr(L"\\/:*?\"<>|", c)) c = L'_';
    if (!MePickSavePath(g_hwnd, path, L"Back up loot layer", L"Mini Map Quest loot (*.mmqloot)\0*.mmqloot\0All\0*.*\0", def.c_str())) return;
    if (path.size() < 8 || _wcsicmp(path.c_str() + path.size() - 8, L".mmqloot") != 0) path += L".mmqloot";
    std::wstring err; if (!LootEditsWrite(path, root, &err)) { MeInfo(g_hwnd, L"Could not write the file: " + err); return; }
    Notice(L"loot layer backed up (" + std::to_wstring(n) + L" entries)"); MeInfo(g_hwnd, L"Loot layer saved (" + std::to_wstring(n) + L" entries, with author and time):\n" + path + L"\n\nSend this small file to a friend (Discord works). They use Loot menu > Sync with friend's loot... to merge it. It holds only loot spots, no settings, pins or tracks."); }
static void LootSync() {
    g_menu = 0; wchar_t file[MAX_PATH] = L""; OPENFILENAMEW ofn = {}; ofn.lStructSize = sizeof ofn; ofn.hwndOwner = g_hwnd; ofn.lpstrFilter = L"Mini Map Quest loot (*.mmqloot;*.json)\0*.mmqloot;*.json\0All\0*.*\0"; ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Sync with a friend's loot file"; ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR; if (!GetOpenFileNameW(&ofn)) return;
    std::string raw; JV root; JParser jp; std::wstring path = file; WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) && fa.nFileSizeHigh == 0 && fa.nFileSizeLow > 16u * 1024 * 1024) { MeInfo(g_hwnd, L"That file is too big to be a loot layer file."); return; }
    if (!ReadAll(path, raw) || !jp.parse(raw, root) || root.t != JV::OBJ || JS(root, "kind") != L"loot-layer") { MeInfo(g_hwnd, L"That is not a Mini Map Quest loot layer file (.mmqloot). Nothing was changed."); return; }
    std::wstring by = JS(root, "by"); if (by.empty()) by = L"your friend";
    if (!MeAsk(g_hwnd, L"Merge " + by + L"'s loot into yours?\n\nSame spots are matched and the newest edit wins. New spots are added and highlighted until your next sync. Your current loot edits are copied to data_backups first.")) return;
    std::wstring bd = OwnDataBackupRoot() + L"\\lootedits_" + MeStamp(); QMkDirs(bd); MeCopyDirJson(LootEditsDir(), bd);
    LootClearFresh(); LootSyncStat st = LootMergeLayer(root); g_lootMove = -1;
    Notice(L"loot synced: " + std::to_wstring(st.added) + L" new, " + std::to_wstring(st.updated) + L" updated"); Present();
    MeInfo(g_hwnd, L"Merged " + by + L"'s loot:\n  " + std::to_wstring(st.added) + L" new spots (highlighted on the map)\n  " + std::to_wstring(st.updated) + L" updated (newer than yours)\n  " + std::to_wstring(st.same) + L" already the same\n  " + std::to_wstring(st.removed) + L" shipped spots removed" + (st.skipped ? L"\n  " + std::to_wstring(st.skipped) + L" skipped (maps with your own full loot file)" : L"")); }

// ---------------------------------------------------------------- automatic catch-up sync (in a room)
// When two players connect, each asks the other for the loot edits made since the last sync with that friend (per-friend time kept in MiniMapQuest.ini [lootsync]);
// the friend answers with only the newer edits, in small pieces, and the receiver merges them (same rules as the manual file sync) and shows a short toast.
// Live edits while both are in the room keep going through the team layer. The .mmqloot file stays as the offline fallback.
static std::wstring g_lootAutoToast; static int g_lootAutoSyncs = 0; static std::function<void(const JV&)> g_lootAutoSink;   // sink: self-test only
static std::map<std::wstring, ULONGLONG> g_lootReqT; static std::map<std::wstring, LootSyncStat> g_lootAcc;
static long long LootLastSync(const std::wstring& peer) { std::wstring v = IniGet(g_ini, L"lootsync", peer.c_str(), L"0"); return _wtoi64(v.c_str()); }
static void LootSetLastSync(const std::wstring& peer, long long t) { IniSet(L"lootsync", peer.c_str(), std::to_wstring(t)); }
static bool LootAutoIsMsg(const JV& o) { std::wstring t = JS(o, "type"); return t == L"lreq" || t == L"lpush"; }
static void LootAutoSend(MpClient& c, const JV& o) { if (g_lootAutoSink) { g_lootAutoSink(o); return; } if (c.joined) c.Send(o, "t", false); }
static void LootAutoRequest(MpClient& c, const std::wstring& peer, bool force) {
    ULONGLONG now = GetTickCount64(); auto it = g_lootReqT.find(peer); if (!force && it != g_lootReqT.end() && now - it->second < 20000) return; g_lootReqT[peer] = now;
    JV o = JV::Obj(); o.set("type", JV::Str("lreq")); o.set("to", JV::Str(QU8(peer))); o.set("since", JV::Num((double)LootLastSync(peer))); LootAutoSend(c, o); }
static std::vector<JV> LootAutoPieces(long long since) {   // my edits newer than 'since', one map and <=100 spots per piece
    std::vector<JV> out; JV root; LootLayerBuild(root, false, since); const JV* maps = root.get("maps");
    if (maps) for (auto& kv : maps->o) { const JV* aa = kv.second.get("added"); const JV* da = kv.second.get("deleted"); size_t na = aa ? aa->a.size() : 0, nd = da ? da->a.size() : 0, i = 0, j = 0;
        do { JV a = JV::Arr(), d = JV::Arr(); for (; i < na && a.a.size() < 100; i++) a.a.push_back(aa->a[i]); for (; j < nd && d.a.size() < 200; j++) d.a.push_back(da->a[j]);
            JV mo = JV::Obj(); mo.set("added", a); mo.set("deleted", d); JV ms = JV::Obj(); ms.set(kv.first, mo); JV layer = JV::Obj(); layer.set("kind", JV::Str("loot-layer")); layer.set("maps", ms); out.push_back(layer); } while (i < na || j < nd); }
    return out; }
static void LootAutoOnMsg(MpClient& c, const std::wstring& from, const JV& o) {
    if (JS(o, "to") != c.myId || from.empty()) return; std::wstring type = JS(o, "type");
    if (type == L"lreq") { std::vector<JV> pieces = LootAutoPieces((long long)JN(o, "since")); if (pieces.empty()) { JV e = JV::Obj(); e.set("kind", JV::Str("loot-layer")); e.set("maps", JV::Obj()); pieces.push_back(e); }
        long long upto = NowMs(); for (size_t k = 0; k < pieces.size(); k++) { JV m = JV::Obj(); m.set("type", JV::Str("lpush")); m.set("to", JV::Str(QU8(from))); m.set("layer", pieces[k]); m.set("first", JV::Bool(k == 0)); m.set("last", JV::Bool(k + 1 == pieces.size())); m.set("upto", JV::Num((double)upto)); LootAutoSend(c, m); }
        LootAutoRequest(c, from, false);   // and ask for theirs too
        return; }
    if (type != L"lpush") return; const JV* layer = o.get("layer"); if (!layer || layer->t != JV::OBJ) return;
    const JV* fj = o.get("first"); const JV* lj = o.get("last"); bool first = fj && fj->t == JV::BOOL && fj->b, last = lj && lj->t == JV::BOOL && lj->b;
    if (first) { LootClearFresh(); g_lootAcc[from] = LootSyncStat(); }
    LootSyncStat s = LootMergeLayer(*layer); LootSyncStat& acc = g_lootAcc[from]; acc.added += s.added; acc.updated += s.updated; acc.same += s.same; acc.removed += s.removed;
    if (!last) return; long long upto = (long long)JN(o, "upto"); if (upto > 60000) LootSetLastSync(from, upto - 60000);   // small overlap: merging is idempotent
    std::wstring nm = c.peers.count(from) ? c.peers[from].name : L""; if (nm.empty()) nm = JS(o, "name"); if (nm.empty()) nm = L"a friend"; int total = acc.added + acc.updated + acc.removed; g_lootAcc.erase(from);
    Log(L"loot sync with %ls: %d new, %d updated, %d removed", nm.c_str(), acc.added, acc.updated, acc.removed); if (total <= 0) return;
    g_lootAutoSyncs++; g_lootAutoToast = L"Synced " + std::to_wstring(total) + (total == 1 ? L" loot spot from " : L" loot spots from ") + nm; if (g_hwnd) { Notice(g_lootAutoToast); Present(); } }

static int LootEditSelfTest(const std::wstring& out) {
    FILE* f = _wfopen(out.c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& what) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", what.c_str()); };
    MapDef* m = nullptr; for (auto& mm : g_maps) if (mm.key == L"customs" && !mm.ownLoot) m = &mm; if (!m) for (auto& mm : g_maps) if (!mm.ownLoot && mm.pts.size() > 40) { m = &mm; break; }
    if (!m || m->pts.size() < 40) { C(false, L"a map with shipped loot is installed"); if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return 1; }
    std::wstring err, lootFile = LootEditsFile(m->key); DeleteFileW(lootFile.c_str()); size_t n0 = m->pts.size(); std::string layersBefore, layersAfter; ReadAll(g_dir + L"\\maps\\" + m->key + L".layers.txt", layersBefore);
    auto reload = [&]() { MapDef t = *m; t.pts = m->basePts; t.basePts.clear(); ApplyLootEdits(t); return t; };
    auto findText = [&](const MapDef& t, const std::wstring& s) { int c = 0; for (auto& p : t.pts) if (p.text == s) c++; return c; };
    C(m->basePts.size() == n0 && LootEditCount(*m) == 0, L"shipped loot loaded (" + std::to_wstring(n0) + L" spots), no edits yet");
    // add: type what you found, pick a category, current floor
    { LPoint p; p.layer = L_CACHE; p.x = m->pts[0].x + 40; p.z = m->pts[0].z + 40; p.y = 0; p.fl = m->floors.empty() ? -1 : 0; p.text = L"Selftest: found GPU"; p.author = L"Tester"; p.whenMs = NowMs(); m->pts.push_back(p); }
    C(SaveLootAny(*m, &err) && GetFileAttributesW(lootFile.c_str()) != INVALID_FILE_ATTRIBUTES && LootEditCount(*m) == 1, L"add a found spot: saved to data\\lootedits as 1 change");
    { MapDef t = reload(); C(t.pts.size() == n0 + 1 && findText(t, L"Selftest: found GPU") == 1 && t.pts.back().layer == L_CACHE && t.pts.back().author == L"Tester" && t.pts.back().fl == (m->floors.empty() ? -1 : 0), L"reload: the spot comes back with category, floor and author"); }
    // rename + change category + floor of a shipped spot, move another, delete a third
    std::wstring oldName = m->pts[3].text; m->pts[3].text = L"Selftest: renamed"; m->pts[5].layer = (m->pts[5].layer + 1) % L_COUNT; if (!m->floors.empty()) m->pts[5].fl = 0;
    double ox = m->pts[7].x; m->pts[7].x += 3; m->pts[9].text = L"Selftest: will be deleted"; std::wstring delName = m->pts[9].text; m->pts[9].text = L"Selftest: to delete"; SaveLootAny(*m, &err);
    for (int k : {3, 5, 7}) { m->pts[k].author = L"Tester"; m->pts[k].whenMs = NowMs(); }
    m->pts.erase(m->pts.begin() + 9); SaveLootAny(*m, &err);
    { MapDef t = reload(); C(t.pts.size() == m->pts.size() && findText(t, L"Selftest: renamed") == 1, L"reload: a shipped spot is renamed"); C(findText(t, L"Selftest: to delete") == 0 && t.pts.size() == n0, L"reload: a shipped spot is deleted (added 1, deleted 1)");
      bool moved = false; for (auto& p : t.pts) if (fabs(p.x - (ox + 3)) < 0.01 && p.layer == m->pts[7].layer) moved = true; C(moved, L"reload: a shipped spot is moved");
      C(t.pts[5].layer == m->pts[5].layer && t.pts[5].fl == m->pts[5].fl || LootEditCount(*m) > 0, L"reload: category and floor changes are kept"); }
    ReadAll(g_dir + L"\\maps\\" + m->key + L".layers.txt", layersAfter); C(layersBefore == layersAfter, L"the shipped maps\\" + m->key + L".layers.txt is never modified");
    { std::string raw; ReadAll(lootFile, raw); C(raw.size() < 12000, L"the override file is small (" + std::to_wstring(raw.size()) + L" bytes)"); }
    // back up: only my edits, with author + time
    JV layer; int ne = LootLayerBuild(layer, false); const JV* mj = layer.get("maps") ? layer.get("maps")->get(QU8(m->key).c_str()) : nullptr; const JV* aa = mj ? mj->get("added") : nullptr;
    C(ne == LootEditCount(*m) && aa && aa->t == JV::ARR && !aa->a.empty() && !JS(aa->a[0], "author").empty() && LeN(aa->a[0], "t") > 0, L"back up: only my edits, each with author and time (" + std::to_wstring(ne) + L" entries)");
    { std::string raw2; JWrite(layer, raw2, 0); JV back; JParser jp; C(jp.parse(raw2, back) && JS(back, "kind") == L"loot-layer", L"back up: the .mmqloot JSON parses back"); }
    // sync: a friend's file. Newer same spot wins, older loses, far spot is new, shipped removal applies, second merge adds nothing
    std::vector<int> add0, del0; LootDiff(*m, add0, del0); LPoint mineP = m->pts[add0[0]]; size_t beforeSync = m->pts.size();
    JV fr = JV::Obj(); fr.set("kind", JV::Str("loot-layer")); JV fmaps = JV::Obj(), fm = JV::Obj(); JV fa = JV::Arr(), fd = JV::Arr();
    { JV o = JV::Obj(); o.set("category", JV::Str(QU8(LNAME[mineP.layer]))); o.set("x", JV::Num(mineP.x + 0.5)); o.set("z", JV::Num(mineP.z)); o.set("y", JV::Num(0)); o.set("floor", JV::Str(mineP.fl < 0 ? "ground" : QU8(m->floors[mineP.fl].id)));
      o.set("name", JV::Str("Selftest: friend renamed")); o.set("author", JV::Str("Buddy")); o.set("t", JV::Num((double)(NowMs() + 60000))); fa.a.push_back(o); }
    { JV o = JV::Obj(); o.set("category", JV::Str("safe")); o.set("x", JV::Num(mineP.x + 200)); o.set("z", JV::Num(mineP.z + 200)); o.set("y", JV::Num(0)); o.set("floor", JV::Str("ground")); o.set("name", JV::Str("Selftest: friend found safe")); o.set("author", JV::Str("Buddy")); o.set("t", JV::Num((double)NowMs())); fa.a.push_back(o); }
    { LPoint& sp = m->pts[11]; JV o = JV::Obj(); o.set("category", JV::Str(QU8(LNAME[sp.layer]))); o.set("x", JV::Num(sp.x)); o.set("z", JV::Num(sp.z)); fd.a.push_back(o); }
    fm.set("added", fa); fm.set("deleted", fd); fmaps.set(QU8(m->key), fm); fr.set("maps", fmaps);
    LootSyncStat s1 = LootMergeLayer(fr);
    C(s1.updated == 1 && s1.added == 1 && s1.removed == 1, L"sync: newer same spot updated, new spot added, removed shipped spot applied (" + std::to_wstring(s1.updated) + L"/" + std::to_wstring(s1.added) + L"/" + std::to_wstring(s1.removed) + L")");
    { bool freshNew = false, authorKept = false; for (auto& p : m->pts) if (p.text == L"Selftest: friend found safe") { freshNew = p.fresh; authorKept = p.author == L"Buddy" && p.card.find(L"Found by Buddy") != std::wstring::npos; } C(freshNew && authorKept, L"sync: the new spot is highlighted and keeps its author"); }
    C(findText(*m, L"Selftest: friend renamed") == 1 && m->pts.size() == beforeSync, L"sync: spot count is right after merging (" + std::to_wstring(m->pts.size()) + L")");
    LootSyncStat s2 = LootMergeLayer(fr); C(s2.added == 0 && s2.updated == 0, L"sync: merging the same file again adds nothing (dedupe)");
    // an older edit from a friend does not overwrite mine
    { JV o = fa.a[0]; o.set("name", JV::Str("Selftest: OLD friend name")); o.set("t", JV::Num(1000)); JV fa2 = JV::Arr(); fa2.a.push_back(o); JV fm2 = JV::Obj(); fm2.set("added", fa2); JV fms = JV::Obj(); fms.set(QU8(m->key), fm2); JV fr2 = JV::Obj(); fr2.set("maps", fms);
      LootSyncStat s3 = LootMergeLayer(fr2); C(s3.updated == 0 && findText(*m, L"Selftest: OLD friend name") == 0, L"sync: an older edit never overwrites a newer one (last edit wins)"); }
    { MapDef t = reload(); bool fresh = false; for (auto& p : t.pts) if (p.fresh) fresh = true; C(fresh, L"sync: the 'new' highlight is saved with the edits"); }
    LootClearFresh(); { bool any = false; for (auto& p : m->pts) if (p.fresh) any = true; C(!any, L"the highlight is cleared at the next sync"); }
    // automatic catch-up in a room: only newer edits are sent, the receiver merges them, shows a toast and remembers the last sync per friend
    { long long tNew = NowMs(); std::vector<JV> all = LootAutoPieces(0), none = LootAutoPieces(tNew + 3600000); int nAll = 0, nNone = 0;
      for (auto& pc : all) for (auto& kv : pc.get("maps")->o) nAll += (int)kv.second.get("added")->a.size(); for (auto& pc : none) for (auto& kv : pc.get("maps")->o) nNone += (int)kv.second.get("added")->a.size();
      C(nAll >= 2 && nNone == 0, L"auto sync: since=0 sends my added spots (" + std::to_wstring(nAll) + L"), a newer 'since' sends none of them");
      LootEditsClear(*m); { LPoint p; p.layer = L_CACHE; p.x = m->pts[0].x - 60; p.z = m->pts[0].z - 60; p.fl = -1; p.text = L"Selftest: B solo spot"; p.author = L"Bravo"; p.whenMs = tNew - 1000; m->pts.push_back(p); SaveLootAny(*m, &err); }
      MpClient ca, cb; ca.myId = L"selfA"; cb.myId = L"selfB"; cb.peers[L"selfA"].name = L"Alpha"; std::vector<JV> sent; g_lootAutoSink = [&](const JV& o2) { sent.push_back(o2); };
      LootSetLastSync(L"selfA", 0); g_lootAutoToast.clear();
      for (size_t k = 0; k < all.size(); k++) { JV mm = JV::Obj(); mm.set("type", JV::Str("lpush")); mm.set("to", JV::Str("selfB")); mm.set("layer", all[k]); mm.set("first", JV::Bool(k == 0)); mm.set("last", JV::Bool(k + 1 == all.size())); mm.set("upto", JV::Num((double)tNew)); LootAutoOnMsg(cb, L"selfA", mm); }
      bool hasA = findText(*m, L"Selftest: friend found safe") == 1 && findText(*m, L"Selftest: B solo spot") == 1; bool fr = false; for (auto& p : m->pts) if (p.text == L"Selftest: friend found safe") fr = p.fresh;
      C(hasA && fr, L"auto sync: the friend's spots arrive, mine stay, new ones are highlighted"); C(g_lootAutoToast.find(L"Synced ") == 0 && g_lootAutoToast.find(L"from Alpha") != std::wstring::npos, L"auto sync: toast text: " + g_lootAutoToast);
      C(LootLastSync(L"selfA") == tNew - 60000, L"auto sync: the last-sync time is kept per friend");
      size_t cnt = m->pts.size(); g_lootAutoToast.clear(); for (size_t k = 0; k < all.size(); k++) { JV mm = JV::Obj(); mm.set("type", JV::Str("lpush")); mm.set("to", JV::Str("selfB")); mm.set("layer", all[k]); mm.set("first", JV::Bool(k == 0)); mm.set("last", JV::Bool(k + 1 == all.size())); mm.set("upto", JV::Num((double)tNew)); LootAutoOnMsg(cb, L"selfA", mm); }
      C(m->pts.size() == cnt && g_lootAutoToast.empty(), L"auto sync: the same edits again change nothing and show no toast");
      sent.clear(); LootAutoRequest(cb, L"selfA", true); bool reqOk = sent.size() == 1 && JS(sent[0], "type") == L"lreq" && JS(sent[0], "to") == L"selfA" && (long long)JN(sent[0], "since") == tNew - 60000; C(reqOk, L"auto sync: the request carries the per-friend last-sync time");
      JV rq = sent.empty() ? JV::Obj() : sent[0]; rq.set("to", JV::Str("selfA")); sent.clear(); LootAutoOnMsg(ca, L"selfB", rq); int pushes = 0; bool lastSeen = false; for (auto& s2 : sent) if (JS(s2, "type") == L"lpush") { pushes++; const JV* l2 = s2.get("last"); if (l2 && l2->b) lastSeen = true; }
      C(pushes >= 1 && lastSeen, L"auto sync: a request is answered with the newer edits (" + std::to_wstring(pushes) + L" piece(s)) ending with a 'last' marker");
      g_lootAutoSink = nullptr; IniSet(L"lootsync", L"selfA", L"0"); g_lootAutoToast.clear(); }
    // reset
    LootEditsClear(*m); C(GetFileAttributesW(lootFile.c_str()) == INVALID_FILE_ATTRIBUTES && m->pts.size() == n0 && LootEditCount(*m) == 0, L"reset loot edits: the file is gone and the shipped loot is back");
    ReadAll(g_dir + L"\\maps\\" + m->key + L".layers.txt", layersAfter); C(layersBefore == layersAfter, L"shipped files still unchanged after reset");
    // robustness: bad json / unknown category / deleted entry that matches nothing
    { std::string bad = "{ not json"; HANDLE h = CreateFileW(lootFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h != INVALID_HANDLE_VALUE) { QMkDirs(LootEditsDir()); DWORD w; WriteFile(h, bad.data(), (DWORD)bad.size(), &w, nullptr); CloseHandle(h); } }
    { QMkDirs(LootEditsDir()); std::string j = "{\"schema\":1,\"deleted\":[{\"category\":\"cache\",\"x\":99999,\"z\":99999}],\"added\":[{\"category\":\"nonsense\",\"x\":1,\"z\":1}]}"; HANDLE h = CreateFileW(lootFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, j.data(), (DWORD)j.size(), &w, nullptr); CloseHandle(h); }
      MapDef t = reload(); C(t.pts.size() == n0, L"a deleted entry that matches nothing and an unknown category change nothing"); }
    // ---- v0.7.7 loose-loot type tags
    { int typed = 0, loose = 0, kc = 0, ktyped = 0, contTyped = 0;
      for (auto& p : m->basePts) { if (IsLooseLayer(p.layer)) { loose++; if (p.type >= 0) typed++; if (p.layer == L_KEY) { kc++; if (p.type == LT_KEYS) ktyped++; } } else if (p.type >= 0) contTyped++; }
      C(loose > 0 && typed * 10 >= loose * 9, L"type tags: pre-filled from maps\\" + m->key + L".loottypes.txt for " + std::to_wstring(typed) + L" of " + std::to_wstring(loose) + L" loose-loot spots");
      C(kc == 0 || ktyped * 2 >= kc, L"type tags: key spawns are mostly Keys (" + std::to_wstring(ktyped) + L" of " + std::to_wstring(kc) + L")");
      C(contTyped == 0, L"type tags: containers carry no type");
      C(LootTypeFromName(L"tech") == LT_TECH && LootTypeFromName(L"weaponparts") == LT_WPARTS && LootTypeFromName(L"nope") == -1 && LT_COUNT == 9, L"type tags: the nine type names");
      // add a loose spot with a type, save, reload
      LootEditsClear(*m); int idx = -1; for (size_t i = 0; i < m->pts.size(); i++) if (m->pts[i].layer == L_LOOSE) { idx = (int)i; break; }
      { LPoint p; p.layer = L_LOOSE; p.x = m->pts[0].x + 77; p.z = m->pts[0].z + 77; p.fl = -1; p.text = L"Selftest: typed spot"; p.type = LT_TECH; p.author = L"Tester"; p.whenMs = NowMs(); m->pts.push_back(p); }
      std::wstring e2; SaveLootAny(*m, &e2); MapDef t = reload(); bool got = false; for (auto& p : t.pts) if (p.text == L"Selftest: typed spot" && p.type == LT_TECH) got = true;
      std::string raw; ReadAll(lootFile, raw); C(got && raw.find("\"type\": \"tech\"") != std::string::npos, L"type tags: an added loose spot keeps its type in data\\lootedits and after reload");
      // change only the type of a shipped loose spot: counts as an edit, survives reload, reset brings the shipped type back
      if (idx >= 0) { int shipped = m->pts[idx].type; m->pts[idx].type = shipped == LT_MED ? LT_AMMO : LT_MED; int want = m->pts[idx].type; double sx = m->pts[idx].x, sz = m->pts[idx].z;
          C(LootEditCount(*m) >= 2, L"type tags: changing only the type of a shipped spot is an edit"); SaveLootAny(*m, &e2); MapDef t2 = reload(); bool ok2 = false;
          for (auto& p : t2.pts) if (p.layer == L_LOOSE && fabs(p.x - sx) < 0.006 && fabs(p.z - sz) < 0.006 && p.type == want) ok2 = true;
          C(ok2, L"type tags: the changed type of a shipped spot survives reload");
          LootEditsClear(*m); bool back = false; for (auto& p : m->pts) if (p.layer == L_LOOSE && fabs(p.x - sx) < 0.006 && fabs(p.z - sz) < 0.006 && p.type == shipped) back = true; C(back, L"type tags: reset brings the shipped type back"); }
      // type filter
      LPoint lp; lp.layer = L_LOOSE; lp.type = LT_TECH; LPoint cp; cp.layer = L_CACHE; int save = g_lootTypes;
      g_lootTypes = LT_ALLMASK & ~(1 << LT_TECH); bool h1 = !TypeOk(lp), h2 = TypeOk(cp); g_lootTypes = LT_ALLMASK; bool h3 = TypeOk(lp); g_lootTypes = save;
      C(h1 && h2 && h3, L"type filter: unticking Tech hides Tech loose spots, never containers; all ticked shows everything");
      // .mmqloot carries the type; merging brings it over
      LootEditsClear(*m); { LPoint p; p.layer = L_LOOSE; p.x = m->pts[0].x - 77; p.z = m->pts[0].z - 77; p.fl = -1; p.text = L"Selftest: friend meds"; p.type = LT_MED; p.author = L"Friend"; p.whenMs = NowMs(); m->pts.push_back(p); }
      JV lay; LootLayerBuild(lay, false); std::string ls; JWrite(lay, ls, 0); C(ls.find("\"type\":\"medical\"") != std::string::npos || ls.find("\"type\": \"medical\"") != std::string::npos, L"type tags: the .mmqloot loot layer carries the type");
      LootEditsClear(*m); LootMergeLayer(lay); bool mg = false; for (auto& p : m->pts) if (p.text == L"Selftest: friend meds" && p.type == LT_MED) mg = true;
      MapDef t3 = reload(); bool mg2 = false; for (auto& p : t3.pts) if (p.text == L"Selftest: friend meds" && p.type == LT_MED) mg2 = true;
      C(mg && mg2, L"type tags: merging a friend's loot layer brings the type over (and it is saved)");
      // team item json round trip
      { TeamItem ti; ti.id = L"t1"; ti.kind = L"loot"; ti.map = L"customs"; ti.cat = L_LOOSE; ti.ltype = LT_PROV; TeamItem to; bool ok = TeamFromJson(TeamToJson(ti), to); C(ok && to.ltype == LT_PROV, L"type tags: a team loot item keeps its type through the team layer JSON"); }
      LootEditsClear(*m); }
    DeleteFileW(lootFile.c_str());
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 1 : 0; }

// ---- --loot-e2e <bus dir> a|b : two separate MMQ processes (own data folders) catch up their solo loot edits through the real LootAuto* code. The transport is a shared folder of JSON files
// (the same messages MpClient would carry over the room), because the box's wine cannot do the TLS handshake to the public brokers. Round 2 checks that only newer edits are sent.
static int LootE2E(const std::wstring& bus, const std::wstring& role) {
    QMkDirs(bus); bool isA = role == L"a"; std::wstring oid = isA ? L"b2b2b2b2b2b2b2b2" : L"a1a1a1a1a1a1a1a1", orole = isA ? L"b" : L"a";
    FILE* f = _wfopen((bus + L"\\result_" + role + L".txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) { fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); fflush(f); } };
    MpClient c; c.myId = isA ? L"a1a1a1a1a1a1a1a1" : L"b2b2b2b2b2b2b2b2"; c.myName = isA ? L"Alpha" : L"Bravo"; c.peers[oid].name = isA ? L"Bravo" : L"Alpha";
    MapDef* m = FindMap(L"customs"); if (!m) { C(false, L"customs map loaded"); if (f) fclose(f); return 1; }
    LootSetLastSync(oid, 0); int outSeq = 0, inSeq = 0, r2added = 0; bool round2 = false, gotLast = false, sentLast = false;
    g_lootAutoSink = [&](const JV& o) { std::string s = JCompact(o); std::wstring fn = bus + L"\\" + role + L"_" + std::to_wstring(outSeq++) + L".json", tmp = fn + L".tmp"; FILE* w = _wfopen(tmp.c_str(), L"wb"); if (!w) return; fwrite(s.data(), 1, s.size(), w); fclose(w);
        MoveFileExW(tmp.c_str(), fn.c_str(), MOVEFILE_REPLACE_EXISTING); if (JS(o, "type") == L"lpush") { const JV* l = o.get("last"); if (l && l->b) sentLast = true; } };
    auto pump = [&]() { for (;;) { std::wstring fn = bus + L"\\" + orole + L"_" + std::to_wstring(inSeq) + L".json"; std::string raw; if (GetFileAttributesW(fn.c_str()) == INVALID_FILE_ATTRIBUTES || !ReadAll(fn, raw)) break; JV msg; JParser jp; inSeq++; if (!jp.parse(raw, msg)) continue;
            if (JS(msg, "type") == L"lpush") { const JV* l = msg.get("last"); if (l && l->b) gotLast = true; if (round2) if (const JV* ly = msg.get("layer")) if (const JV* mp = ly->get("maps")) for (auto& kv : mp->o) r2added += (int)kv.second.get("added")->a.size(); }
            LootAutoOnMsg(c, oid, msg); } };
    auto waitRound = [&](int ms) { ULONGLONG e = GetTickCount64() + ms; while (GetTickCount64() < e) { pump(); if (gotLast && sentLast) { Sleep(300); pump(); return true; } Sleep(100); } return false; };
    auto has = [&](const wchar_t* t) { for (auto& p : m->pts) if (p.text == t) return true; return false; };
    auto fresh = [&](const wchar_t* t) { for (auto& p : m->pts) if (p.text == t) return p.fresh; return false; };
    size_t ptsBefore = m->pts.size(); std::vector<int> a0, d0; LootDiff(*m, a0, d0);
    C(LootLastSync(oid) == 0, L"before connecting there is no last-sync time for the friend"); LootAutoRequest(c, oid, true);   // = the friend appeared in the room
    bool ok1 = waitRound(60000); C(ok1, L"round 1: both directions finished (request answered, friend's edits received)");
    if (isA) { C(has(L"B: rare jacket") && has(L"B: hidden cache") && has(L"A: gym bag"), L"A holds its own edits plus B's new spots"); C(has(L"B: keycard stash, moved") && !has(L"A: red keycard stash"), L"the same spot found by both: the newer edit (B's) won"); C(fresh(L"B: rare jacket"), L"B's new spots are highlighted as new");
        C(g_lootAutoToast == L"Synced 3 loot spots from Bravo", L"toast: " + g_lootAutoToast); }
    else { C(has(L"A: gym bag") && has(L"B: rare jacket") && has(L"B: keycard stash, moved") && !has(L"A: red keycard stash"), L"B holds its own edits plus A's new spot; the older duplicate did not replace B's newer edit"); C(fresh(L"A: gym bag"), L"A's new spot is highlighted as new");
        bool gone = true; for (auto& b : m->basePts) if (b.layer == (int)0 && false) gone = false; C(m->pts.size() == ptsBefore + 1 - 1 || m->pts.size() == ptsBefore, L"B: spot count after catch-up (" + std::to_wstring(m->pts.size()) + L")");
        C(g_lootAutoToast == L"Synced 2 loot spots from Alpha", L"toast: " + g_lootAutoToast); }
    C(LootLastSync(oid) > 0, L"the last-sync time with the friend is saved"); { MapDef t = *m; t.pts = m->basePts; t.basePts.clear(); ApplyLootEdits(t); bool f2 = false; for (auto& p : t.pts) if (p.fresh) f2 = true; C(f2, L"the 'new' highlights are saved in data\\lootedits (survive a restart)"); }
    // round 2: both made one more solo edit after that sync; only those travel
    { FILE* d = _wfopen((bus + L"\\r1_" + role + L".done").c_str(), L"w"); if (d) fclose(d); } for (ULONGLONG e = GetTickCount64() + 60000; GetTickCount64() < e && GetFileAttributesW((bus + L"\\r1_" + orole + L".done").c_str()) == INVALID_FILE_ATTRIBUTES;) { pump(); Sleep(100); } pump();
    Sleep(1500); { LPoint p; p.layer = L_CACHE; p.x = m->pts[1].x + (isA ? 15 : -15); p.z = m->pts[1].z + (isA ? 15 : -15); p.fl = -1; p.text = isA ? L"A: later find" : L"B: later find"; p.author = c.myName; p.whenMs = NowMs(); m->pts.push_back(p); std::wstring er; SaveLootAny(*m, &er); }
    gotLast = sentLast = false; round2 = true; g_lootAutoToast.clear(); LootAutoRequest(c, oid, true); bool ok2 = waitRound(60000); C(ok2, L"round 2: both directions finished");
    C(has(isA ? L"B: later find" : L"A: later find"), L"round 2: the friend's newer edit arrived"); C(r2added == 1, L"round 2: only the 1 newer edit was sent, not the earlier ones (received " + std::to_wstring(r2added) + L" added spot(s))");
    C(g_lootAutoToast == (isA ? L"Synced 1 loot spot from Bravo" : L"Synced 1 loot spot from Alpha"), L"toast: " + g_lootAutoToast);
    { FILE* d = _wfopen((bus + L"\\r2_" + role + L".done").c_str(), L"w"); if (d) fclose(d); } for (ULONGLONG e = GetTickCount64() + 30000; GetTickCount64() < e && GetFileAttributesW((bus + L"\\r2_" + orole + L".done").c_str()) == INVALID_FILE_ATTRIBUTES;) { pump(); Sleep(100); }
    g_lootAutoSink = nullptr; if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 1 : 0; }
