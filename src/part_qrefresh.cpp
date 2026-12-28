// ================================================================ Update quests from tarkov.dev (manual only)
// The button (and the tray item) is the only time MMQ contacts tarkov.dev for quests. Nothing here runs on a timer.
// 1. POST the public GraphQL query to api.tarkov.dev. That endpoint was retired in 2026 and usually answers
//    "GraphQL server unavailable"; a usable answer is still preferred when it comes back.
// 2. Otherwise GET the public JSON API at json.tarkov.dev (pve, regular, pvp-season), which is the list tarkov.dev itself uses.
// Names, traders and maps are joined from the *_en files. Quest progress (status, notes, completed, ticked objectives,
// local ids) is kept. Hand-entered quests stay. Coordinates already on disk stay where the download has no position.
// Writes are temp file + replace. A failed download does not touch the quest files.
#include <utility>
static void QuestLocsInvalidate(); static void QuestLocsReshow();   // part_qview.cpp

struct QRLoc { std::wstring map; bool zone = true; double x = 0, z = 0, y = 0; bool hasY = false; std::vector<std::pair<double, double>> outline; };
struct QRObj { std::wstring id, text, type; bool optional = false; std::vector<QRLoc> locs; };
struct QRTask {
    std::wstring id, name, trader, mapTitle, wiki, faction;
    int minLevel = 0, xp = 0; bool hasLevel = false, hasXp = false, kappa = false, lightkeeper = false;
    std::vector<QRObj> objs;
};
struct QRPack { bool ok = false; bool fromGql = false; std::wstring err, warn, detail; std::vector<QRTask> cat[3]; };

static volatile LONG g_qrBusy = 0; static CRITICAL_SECTION g_qrCs; static bool g_qrCsInit = false; static std::wstring g_qrLive;
static void QREnsureCs() { if (!g_qrCsInit) { InitializeCriticalSection(&g_qrCs); g_qrCsInit = true; } }
static bool QuestRefreshBusy() { return g_qrBusy != 0; }

static bool QHostOk(const std::wstring& host) { return _wcsicmp(host.c_str(), L"api.tarkov.dev") == 0 || _wcsicmp(host.c_str(), L"json.tarkov.dev") == 0; }
static bool QIsHexId(const std::string& s) { if (s.size() != 24) return false; for (unsigned char c : s) if (!isxdigit(c)) return false; return true; }
static bool QRNear(double a, double b) { return fabs(a - b) < 0.05; }
static std::wstring QMapKeyOf(const std::wstring& name) {
    std::wstring s = Lower(QTrim(name));
    if (s.empty() || s == L"any") return L"";
    if (s == L"factory" || s == L"night factory" || s == L"night-factory") return L"factory";
    if (s == L"customs") return L"customs";
    if (s == L"woods") return L"woods";
    if (s == L"lighthouse") return L"lighthouse";
    if (s == L"shoreline") return L"shoreline";
    if (s == L"reserve") return L"reserve";
    if (s == L"interchange") return L"interchange";
    if (s == L"streets" || s == L"streets of tarkov" || s == L"streets-of-tarkov") return L"streets-of-tarkov";
    if (s == L"lab" || s == L"labs" || s == L"the lab" || s == L"the-lab" || s == L"laboratory") return L"the-lab";
    if (s == L"ground zero" || s == L"ground-zero" || s == L"ground zero 21+" || s == L"ground zero 21" || s == L"ground-zero-21") return L"ground-zero";
    if (s == L"terminal") return L"terminal";
    if (s == L"labyrinth" || s == L"the labyrinth" || s == L"the-labyrinth") return L"the-labyrinth";
    if (s == L"end of the line" || s == L"end-of-the-line" || s == L"end_of_line" || s == L"end_of_line_preset") return L"end-of-the-line";
    return L"";
}
static std::wstring QMapTitleOf(const std::wstring& key) {
    if (key == L"factory") return L"Factory"; if (key == L"customs") return L"Customs"; if (key == L"woods") return L"Woods";
    if (key == L"lighthouse") return L"Lighthouse"; if (key == L"shoreline") return L"Shoreline"; if (key == L"reserve") return L"Reserve";
    if (key == L"interchange") return L"Interchange"; if (key == L"streets-of-tarkov") return L"Streets of Tarkov"; if (key == L"the-lab") return L"The Lab";
    if (key == L"ground-zero") return L"Ground Zero"; if (key == L"terminal") return L"Terminal"; if (key == L"the-labyrinth") return L"The Labyrinth"; if (key == L"end-of-the-line") return L"End of the Line";
    return L"";
}
static void QRAddLoc(std::vector<QRLoc>& v, QRLoc L) {
    if (L.map.empty()) return; if (L.outline.size() < 3) L.outline.clear();
    int kx = (int)llround(L.x * 10.0), kz = (int)llround(L.z * 10.0);
    for (auto& e : v) if (e.map == L.map && e.zone == L.zone && (int)llround(e.x * 10.0) == kx && (int)llround(e.z * 10.0) == kz) return;
    v.push_back(std::move(L));
}
static bool QRReadXYZ(const JV& p, QRLoc& L) {
    if (p.t != JV::OBJ) return false; const JV* x = p.get("x"), *z = p.get("z"); if (!x || x->t != JV::NUM || !z || z->t != JV::NUM) return false;
    L.x = x->n; L.z = z->n; if (const JV* y = p.get("y")) if (y->t == JV::NUM) { L.y = y->n; L.hasY = true; } return true;
}
static std::wstring QRMapNode(const JV& m, const std::map<std::string, std::wstring>* names) {
    if (m.t == JV::OBJ) { std::wstring k = QMapKeyOf(JS(m, "normalizedName")); if (k.empty()) k = QMapKeyOf(JS(m, "name")); return k; }
    if (m.t != JV::STR) return L"";
    if (names) { auto it = names->find(m.s + " Name"); if (it != names->end()) return QMapKeyOf(it->second); }
    return QMapKeyOf(QW(m.s));
}
static std::wstring QRLookup(const std::map<std::string, std::wstring>* names, const std::string& key) {
    if (!names || key.empty()) return L""; auto it = names->find(key); return it == names->end() ? L"" : it->second;
}
static void QRReadLocs(const JV& o, const std::map<std::string, std::wstring>* names, std::vector<QRLoc>& locs) {
    if (const JV* zs = o.get("zones")) if (zs->t == JV::ARR) for (auto& z : zs->a) { if (z.t != JV::OBJ) continue; QRLoc L; L.zone = true;
        if (const JV* m = z.get("map")) L.map = QRMapNode(*m, names); const JV* pos = z.get("position"); if (!pos || !QRReadXYZ(*pos, L)) continue;
        if (const JV* ol = z.get("outline")) if (ol->t == JV::ARR) for (auto& p : ol->a) { QRLoc t; if (QRReadXYZ(p, t)) L.outline.push_back({t.x, t.z}); }
        QRAddLoc(locs, L); }
    if (const JV* pl = o.get("possibleLocations")) if (pl->t == JV::ARR) for (auto& b : pl->a) { if (b.t != JV::OBJ) continue; std::wstring mk;
        if (const JV* m = b.get("map")) mk = QRMapNode(*m, names); const JV* ps = b.get("positions"); if (!ps || ps->t != JV::ARR) continue;
        for (auto& p : ps->a) { QRLoc L; L.zone = false; L.map = mk; if (QRReadXYZ(p, L)) QRAddLoc(locs, L); } }
}
static bool QRParseTask(const JV& o, const std::map<std::string, std::wstring>* names, QRTask& t) {
    if (o.t != JV::OBJ) return false; t = QRTask(); t.id = JS(o, "id"); if (t.id.empty()) return false;
    std::string rawName; if (const JV* n = o.get("name")) if (n->t == JV::STR) rawName = n->s;
    t.name = QTrim(QRLookup(names, rawName)); if (t.name.empty() && !names) t.name = QTrim(QW(rawName));
    if (t.name.empty()) return false; { std::string u8 = QU8(t.name); if (u8.size() >= 24 && QIsHexId(u8.substr(0, 24))) return false; }
    if (const JV* tr = o.get("trader")) { if (tr->t == JV::OBJ) t.trader = QTrim(JS(*tr, "name")); else if (tr->t == JV::STR) { t.trader = QRLookup(names, tr->s + " Nickname"); if (t.trader.empty()) t.trader = QRLookup(names, tr->s + " Name"); } }
    if (const JV* m = o.get("map")) if (m->t == JV::OBJ || m->t == JV::STR) t.mapTitle = QMapTitleOf(QRMapNode(*m, names));
    t.wiki = JS(o, "wikiLink"); t.faction = JS(o, "factionName");
    if (const JV* v = o.get("minPlayerLevel")) if (v->t == JV::NUM) { t.hasLevel = true; t.minLevel = (int)v->n; }
    if (const JV* v = o.get("experience")) if (v->t == JV::NUM) { t.hasXp = true; t.xp = (int)v->n; }
    if (const JV* v = o.get("kappaRequired")) if (v->t == JV::BOOL) t.kappa = v->b;
    if (const JV* v = o.get("lightkeeperRequired")) if (v->t == JV::BOOL) t.lightkeeper = v->b;
    if (const JV* oa = o.get("objectives")) if (oa->t == JV::ARR) for (auto& ob : oa->a) { if (ob.t != JV::OBJ) continue; QRObj q; q.id = JS(ob, "id"); q.type = JS(ob, "type");
        std::string rd; if (const JV* d = ob.get("description")) if (d->t == JV::STR) rd = d->s; q.text = QTrim(QRLookup(names, rd));
        if (q.text.empty() && !names && !QIsHexId(rd)) q.text = QTrim(QW(rd)); if (q.text.empty()) q.text = q.type.empty() ? L"Objective" : q.type;
        if (const JV* op = ob.get("optional")) q.optional = op->t == JV::BOOL && op->b; QRReadLocs(ob, names, q.locs); t.objs.push_back(std::move(q)); }
    return !t.name.empty();
}
static void QRParseAll(const JV& node, const std::map<std::string, std::wstring>* names, std::vector<QRTask>& out) {
    std::set<std::wstring> seen; auto add = [&](const JV& x, const std::string& key) { QRTask t; JV c = x; if (c.t == JV::OBJ && JS(c, "id").empty() && !key.empty()) c.set("id", JV::Str(key));
        if (!QRParseTask(c, names, t) || !seen.insert(t.id).second) return; out.push_back(std::move(t)); };
    if (node.t == JV::ARR) { for (auto& x : node.a) add(x, ""); }
    else if (node.t == JV::OBJ) { for (auto& p : node.o) add(p.second, p.first); }
}
static bool QRTakeGql(const std::string& body, std::vector<QRTask>& pve, std::vector<QRTask>& reg) {
    JV root; JParser jp; if (!jp.parse(body, root) || root.t != JV::OBJ) return false; const JV* data = root.get("data"); if (!data || data->t != JV::OBJ) return false;
    const JV* a = data->get("pve"), *b = data->get("regular"); if (!a || !b) return false; pve.clear(); reg.clear(); QRParseAll(*a, nullptr, pve); QRParseAll(*b, nullptr, reg); return !pve.empty() && !reg.empty();
}

static const char* QR_GQL = R"gql(
query { pve: tasks(lang: en, gameMode: pve) { ...T } regular: tasks(lang: en, gameMode: regular) { ...T } }
fragment Z on TaskZone { map { name normalizedName } position { x y z } outline { x y z } }
fragment T on Task { id name normalizedName minPlayerLevel experience kappaRequired lightkeeperRequired wikiLink factionName trader { name } map { name normalizedName }
  objectives { id description type optional maps { name normalizedName }
    ... on TaskObjectiveBasic { zones { ...Z } } ... on TaskObjectiveItem { zones { ...Z } } ... on TaskObjectiveMark { zones { ...Z } }
    ... on TaskObjectiveQuestItem { zones { ...Z } possibleLocations { map { name normalizedName } positions { x y z } } }
    ... on TaskObjectiveShoot { zones { ...Z } } ... on TaskObjectiveUseItem { zones { ...Z } } } }
)gql";
static std::string QRGqlBody() { std::string one; for (const char* p = QR_GQL; *p; p++) one += (*p == '\n' || *p == '\r' || *p == '\t') ? ' ' : *p; return std::string("{\"query\":\"") + one + "\"}"; }

// HTTPS to api.tarkov.dev or json.tarkov.dev only. Redirects are not followed. http is set when the server answers.
static LONGLONG g_qhBase = 0; static size_t g_qhMax = 32u * 1024u * 1024u; static bool g_qhGzip = false;   // v0.7.7 loot update: bytes already received, size cap, ask WinHTTP to unpack gzip
static volatile LONGLONG* g_qhProgress = nullptr;   // v0.7.7: bytes received so far (loot update progress window)
static bool QHttps(const std::wstring& host, const std::wstring& path, const wchar_t* method, const std::string* reqBody, std::string& resp, std::wstring& err, int& http) {
    http = 0; resp.clear(); if (!QHostOk(host)) { err = L"refusing a connection to a host that is not tarkov.dev"; return false; }
    if (path.empty() || path[0] != L'/') { err = L"bad tarkov.dev path"; return false; }
    HINTERNET ses = WinHttpOpen(L"MiniMapQuest/" MMQ_VER, 4 /*AUTOMATIC_PROXY*/, nullptr, nullptr, 0);
    if (!ses) ses = WinHttpOpen(L"MiniMapQuest/" MMQ_VER, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!ses) { err = L"network unavailable"; return false; }
    WinHttpSetTimeouts(ses, 10000, 15000, 30000, 120000);
    HINTERNET con = WinHttpConnect(ses, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET req = con ? WinHttpOpenRequest(con, method, path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    bool ok = false;
    if (req) {
        DWORD never = 0; WinHttpSetOption(req, 88 /*WINHTTP_OPTION_REDIRECT_POLICY*/, &never, sizeof never);   // NEVER: do not leave this host
        if (g_qhGzip) { DWORD dc = 3 /*WINHTTP_DECOMPRESSION_FLAG_ALL*/; WinHttpSetOption(req, 118 /*WINHTTP_OPTION_DECOMPRESSION*/, &dc, sizeof dc); }   // best effort: fewer bytes on the wire
        std::wstring hdr = L"Accept: application/json\r\n"; if (reqBody) hdr += L"Content-Type: application/json\r\n";
        DWORD len = reqBody ? (DWORD)reqBody->size() : 0;
        if (WinHttpSendRequest(req, hdr.c_str(), (DWORD)-1, reqBody && len ? (LPVOID)reqBody->data() : WINHTTP_NO_REQUEST_DATA, len, len, 0) && WinHttpReceiveResponse(req, nullptr)) {
            DWORD code = 0, sz = sizeof code; WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX); http = (int)code;
            for (;;) { char buf[1 << 15]; DWORD n = 0; if (!WinHttpReadData(req, buf, sizeof buf, &n)) { err = L"connection lost while reading the answer"; resp.clear(); break; } if (!n) { ok = true; break; }
                if (resp.size() + n > g_qhMax) { err = L"the answer from tarkov.dev was larger than " + std::to_wstring(g_qhMax >> 20) + L" MB and was discarded"; resp.clear(); break; } resp.append(buf, n); if (g_qhProgress) *g_qhProgress = g_qhBase + (LONGLONG)resp.size(); }
        } else { DWORD e = GetLastError(); wchar_t b[96]; swprintf(b, 96, L"could not reach %ls (%lu)", host.c_str(), e); err = b; }
    } else err = L"could not open a connection to " + host;
    if (req) WinHttpCloseHandle(req); if (con) WinHttpCloseHandle(con); WinHttpCloseHandle(ses);
    if (ok && !resp.empty() && resp.find_first_not_of(" \t\r\n") != std::string::npos) { char c = resp[resp.find_first_not_of(" \t\r\n")]; if (c != '{' && c != '[') { err = host + L" did not return JSON"; resp.clear(); return false; } }
    return ok;
}
static void (*g_qrStatusFn)(const std::wstring&) = nullptr;
static void QRStatus(const std::wstring& s) { if (g_qrStatusFn) g_qrStatusFn(s); }
static bool QRGetJson(const std::wstring& path, JV& out, std::wstring& err) {
    std::string body; int http = 0; if (!QHttps(L"json.tarkov.dev", path, L"GET", nullptr, body, err, http)) return false;
    if (http != 200) { err = L"json.tarkov.dev" + path + L" answered HTTP " + std::to_wstring(http); return false; }
    JParser jp; if (!jp.parse(body, out) || out.t != JV::OBJ) { err = L"json.tarkov.dev" + path + L" was not a JSON object"; return false; } return true;
}
static bool QRFillDict(const std::wstring& path, std::map<std::string, std::wstring>& dict, std::wstring& err) {
    JV root; if (!QRGetJson(path, root, err)) return false; const JV* data = root.get("data"); const JV* o = (data && data->t == JV::OBJ) ? data : &root; if (o->t != JV::OBJ) return true;
    for (auto& p : o->o) if (p.second.t == JV::STR) dict[p.first] = QW(p.second.s); return true;
}
static bool QRFetchJsonMode(int c, std::vector<QRTask>& out, std::wstring& err) {
    std::wstring mode = QW(g_qc[c].gameMode), base = L"/" + mode; JV tasks; std::map<std::string, std::wstring> dict;
    QRStatus(L"Checking tarkov.dev for new quests\u2026 (" + std::wstring(g_qc[c].label) + L")");
    if (!QRGetJson(base + L"/tasks", tasks, err)) return false;
    if (!QRFillDict(base + L"/tasks_en", dict, err)) return false;
    std::wstring e2; if (!QRFillDict(base + L"/traders_en", dict, e2) && mode != L"regular") QRFillDict(L"/regular/traders_en", dict, e2);
    e2.clear(); if (!QRFillDict(base + L"/maps_en", dict, e2) && mode != L"regular") QRFillDict(L"/regular/maps_en", dict, e2);
    const JV* data = tasks.get("data"); const JV* node = data && data->t == JV::OBJ ? data->get("tasks") : nullptr; if (!node) { err = L"json.tarkov.dev" + base + L"/tasks has no task list"; return false; }
    QRParseAll(*node, &dict, out); return true;
}
static bool QRFetch(QRPack& out) {
    out = QRPack(); QRStatus(L"Checking tarkov.dev for new quests\u2026");
    std::string body, resp; int http = 0; std::wstring err; std::string gql = QRGqlBody();
    bool httpOk = QHttps(L"api.tarkov.dev", L"/graphql", L"POST", &gql, resp, err, http);
    if (httpOk && http == 200 && QRTakeGql(resp, out.cat[0], out.cat[1])) { out.fromGql = true; out.detail += L"graphql: pve " + std::to_wstring(out.cat[0].size()) + L", pvp " + std::to_wstring(out.cat[1].size()) + L"\n"; }
    else { out.cat[0].clear(); out.cat[1].clear(); out.detail += L"graphql: " + (err.empty() ? L"HTTP " + std::to_wstring(http) : err) + L"\n";
        for (int c = 0; c < 2; c++) if (!QRFetchJsonMode(c, out.cat[c], err)) { out.err = L"Could not read quests from tarkov.dev. " + err; return false; } }
    for (int c = 0; c < 2; c++) if (out.cat[c].empty()) { out.err = std::wstring(g_qc[c].label) + L" quest list from tarkov.dev was empty. Your quest files were not changed."; return false; }
    std::wstring seasonErr; if (!QRFetchJsonMode(2, out.cat[2], seasonErr)) { out.warn = L"PvP Seasonal was not updated: " + seasonErr; out.detail += out.warn + L"\n"; out.cat[2].clear(); }
    else out.detail += L"json " + std::wstring(out.fromGql ? L"season" : L"all modes") + L": pve " + std::to_wstring(out.cat[0].size()) + L", pvp " + std::to_wstring(out.cat[1].size()) + L", season " + std::to_wstring(out.cat[2].size()) + L"\n";
    out.ok = true; return true;
}

static void JVDropKey(JV& o, const char* k) { if (o.t != JV::OBJ) return; std::vector<std::pair<std::string, JV>> n; for (auto& p : o.o) if (p.first != k) n.push_back(std::move(p)); o.o.swap(n); }
static bool QRSetStr(JV& extra, const char* k, const std::wstring& v, bool keepEmpty) {
    if (extra.t != JV::OBJ) extra = JV::Obj(); const JV* cur = extra.get(k); std::wstring was = cur && cur->t == JV::STR ? QW(cur->s) : L"";
    if (v.empty() && !keepEmpty) { if (cur) { JVDropKey(extra, k); return true; } return false; }
    if (v.empty()) return false; if (was == v) return false; extra.set(k, JV::Str(QU8(v))); return true;
}
static bool QRSetNum(JV& extra, const char* k, bool has, int v) {
    if (!has) return false; if (extra.t != JV::OBJ) extra = JV::Obj(); const JV* cur = extra.get(k); int was = cur && cur->t == JV::NUM ? (int)cur->n : 0; bool stored = cur && cur->t == JV::NUM;
    if (v <= 0) { if (stored) { JVDropKey(extra, k); return true; } return false; } if (stored && was == v) return false; extra.set(k, JV::Num(v)); return true;
}
static bool QRSetTrue(JV& extra, const char* k, bool v) {
    const JV* cur = extra.t == JV::OBJ ? extra.get(k) : nullptr; bool was = cur && cur->t == JV::BOOL && cur->b; if (v == was) return false;
    if (extra.t != JV::OBJ) extra = JV::Obj(); if (v) extra.set(k, JV::Bool(true)); else JVDropKey(extra, k); return true;
}
static bool QRSetObjMeta(QObj& ob, const QRObj& ro) {
    bool ch = false; if (!ro.type.empty() && QRSetStr(ob.extra, "type", ro.type, false)) ch = true;
    bool was = false; if (ob.extra.t == JV::OBJ) if (const JV* op = ob.extra.get("optional")) was = op->t == JV::BOOL && op->b;
    if (ro.optional != was) { if (ob.extra.t != JV::OBJ) ob.extra = JV::Obj(); if (ro.optional) ob.extra.set("optional", JV::Bool(true)); else JVDropKey(ob.extra, "optional"); ch = true; }
    return ch;
}
static bool QRSetQuestMeta(Quest& q, const QRTask& r) {
    bool ch = false;
    if (QRSetNum(q.extra, "minPlayerLevel", r.hasLevel, r.minLevel)) ch = true;
    if (QRSetNum(q.extra, "experience", r.hasXp, r.xp)) ch = true;
    if (QRSetTrue(q.extra, "kappaRequired", r.kappa)) ch = true;
    if (QRSetTrue(q.extra, "lightkeeperRequired", r.lightkeeper)) ch = true;
    if (QRSetStr(q.extra, "wikiLink", r.wiki, false)) ch = true;
    if ((r.faction == L"BEAR" || r.faction == L"USEC") && QRSetStr(q.extra, "factionName", r.faction, false)) ch = true;
    return ch;
}
static std::wstring QuestRefreshMetaLine(const Quest& q) {
    std::wstring s; auto num = [&](const char* k, const wchar_t* suf) { if (q.extra.t != JV::OBJ) return; const JV* v = q.extra.get(k); if (v && v->t == JV::NUM && v->n > 0) { if (!s.empty()) s += L"  \u00b7  "; s += std::to_wstring((int)v->n) + suf; } };
    num("minPlayerLevel", L""); if (!s.empty() && q.extra.get("minPlayerLevel")) { const JV* v = q.extra.get("minPlayerLevel"); if (v && v->t == JV::NUM && v->n > 0) { s = L"Level " + std::to_wstring((int)v->n); } }
    if (q.extra.t == JV::OBJ) if (const JV* v = q.extra.get("experience")) if (v->t == JV::NUM && v->n > 0) { if (!s.empty()) s += L"  \u00b7  "; s += std::to_wstring((int)v->n) + L" XP"; }
    if (q.extra.t == JV::OBJ) if (const JV* v = q.extra.get("kappaRequired")) if (v->t == JV::BOOL && v->b) { if (!s.empty()) s += L"  \u00b7  "; s += L"Kappa"; }
    if (q.extra.t == JV::OBJ) if (const JV* v = q.extra.get("lightkeeperRequired")) if (v->t == JV::BOOL && v->b) { if (!s.empty()) s += L"  \u00b7  "; s += L"Lightkeeper"; }
    if (q.extra.t == JV::OBJ) if (const JV* v = q.extra.get("factionName")) if (v->t == JV::STR && !v->s.empty()) { if (!s.empty()) s += L"  \u00b7  "; s += QW(v->s); }
    return s.empty() ? L"" : L"\r\n" + s;
}
static int QRFindTask(int c, const std::wstring& taskId) { for (int i = 0; i < (int)g_qc[c].q.size(); i++) if (g_qc[c].q[i].taskId == taskId) return i; return -1; }
static bool TempS2IsTemp(const Quest& q); static std::wstring TempS2NormName(const std::wstring& name); static int TempS2Dedup(int c);   // TEMPORARY Season 2 quests (0.9.2), part_quest.cpp
static int QRFindManual(int c, const std::wstring& name) {
    int found = -1; std::wstring n = Lower(QTrim(name));
    for (int i = 0; i < (int)g_qc[c].q.size(); i++) { if (!g_qc[c].q[i].taskId.empty()) continue; if (Lower(QTrim(g_qc[c].q[i].name)) != n) continue; if (found >= 0) return -1; found = i; }
    if (found >= 0) return found;
    // TEMPORARY Season 2 quests (0.9.2): link a temp_s2_ quest to the official task with the same normalized name (e.g. "Peace Begins with Me" = "[UNTAR Control] Peace Begins with Me")
    std::wstring nn = TempS2NormName(name);
    for (int i = 0; i < (int)g_qc[c].q.size(); i++) { if (!TempS2IsTemp(g_qc[c].q[i])) continue; if (TempS2NormName(g_qc[c].q[i].name) != nn) continue; if (found >= 0) return -1; found = i; }
    return found;
}
static void QRMergeQuests(int c, const std::vector<QRTask>& remote, int& added, int& updated, int& meta, bool& dirty, std::set<std::wstring>& visIds, std::set<std::wstring>& newIds) {
    dirty = false; if (remote.empty()) return;
    for (auto& r : remote) {
        int ix = QRFindTask(c, r.id); if (ix < 0) ix = QRFindManual(c, r.name); bool isNew = ix < 0; Quest q;
        if (isNew) { q.id = QNewId(L"local-"); q.created = QNow(); q.status = L"available"; q.extra = JV::Obj(); q.source = L"tarkov.dev"; q.taskId = r.id; q.name = r.name; q.trader = r.trader; q.map = r.mapTitle.empty() ? L"Any" : r.mapTitle;
            for (auto& ro : r.objs) { QObj o; o.id = QNewId(L"local-o-"); o.taskObjId = ro.id; o.text = ro.text; o.extra = JV::Obj(); QRSetObjMeta(o, ro); q.objs.push_back(std::move(o)); }
            QRSetQuestMeta(q, r); q.updated = QNow(); g_qc[c].q.push_back(std::move(q)); added++; newIds.insert(r.id); dirty = true; continue; }
        q = g_qc[c].q[ix]; bool vis = false, md = false;
        if (q.taskId != r.id) { q.taskId = r.id; vis = true; }
        if ((q.source.empty() || q.source == L"manual" || q.source == L"temp_s2") && q.source != L"tarkov.dev") { q.source = L"tarkov.dev"; vis = true; }   // temp_s2: TEMPORARY Season 2 quests (0.9.2)
        if (!r.name.empty() && q.name != r.name) { q.name = r.name; vis = true; }
        if (!r.trader.empty() && q.trader != r.trader) { q.trader = r.trader; vis = true; }
        if (!r.mapTitle.empty() && q.map != r.mapTitle) { q.map = r.mapTitle; vis = true; }
        std::vector<QObj> merged; std::vector<char> used(r.objs.size(), 0);
        for (auto& old : q.objs) { int f = -1;
            if (!old.taskObjId.empty()) for (int i = 0; i < (int)r.objs.size(); i++) if (!used[i] && r.objs[i].id == old.taskObjId) { f = i; break; }
            if (f < 0 && old.taskObjId.empty()) for (int i = 0; i < (int)r.objs.size(); i++) if (!used[i] && r.objs[i].text == old.text) { f = i; break; }
            if (f >= 0) { used[f] = 1; QObj ob = old; if (ob.text != r.objs[f].text) { ob.text = r.objs[f].text; vis = true; } if (ob.taskObjId != r.objs[f].id) { ob.taskObjId = r.objs[f].id; vis = true; } if (QRSetObjMeta(ob, r.objs[f])) md = true; merged.push_back(std::move(ob)); }
            else if (old.taskObjId.empty() || old.done) merged.push_back(old);
            else vis = true; }
        for (int i = 0; i < (int)r.objs.size(); i++) if (!used[i]) { QObj o; o.id = QNewId(L"local-o-"); o.taskObjId = r.objs[i].id; o.text = r.objs[i].text; o.extra = JV::Obj(); QRSetObjMeta(o, r.objs[i]); merged.push_back(std::move(o)); vis = true; }
        if (vis || md) q.objs.swap(merged);
        if (QRSetQuestMeta(q, r)) md = true;
        if (vis) { q.updated = QNow(); updated++; visIds.insert(r.id); dirty = true; g_qc[c].q[ix] = std::move(q); }
        else if (md) { meta++; dirty = true; g_qc[c].q[ix] = std::move(q); }
    }
}

static JV QRLocJson(const QRLoc& L) {
    JV o = JV::Obj(); o.set("map", JV::Str(QU8(L.map))); o.set("kind", JV::Str(L.zone ? "zone" : "possible")); o.set("x", JV::Num(L.x)); o.set("z", JV::Num(L.z)); if (L.hasY) o.set("y", JV::Num(L.y));
    if (L.outline.size() >= 3) { JV ol = JV::Arr(); for (auto& p : L.outline) { JV pt = JV::Arr(); pt.a.push_back(JV::Num(p.first)); pt.a.push_back(JV::Num(p.second)); ol.a.push_back(std::move(pt)); } o.set("outline", ol); }
    return o;
}
static bool QRLocEq(const JV& loc, const QRLoc& r) {
    if (loc.t != JV::OBJ) return false; if (JS(loc, "map") != r.map) return false; if ((JS(loc, "kind") != L"possible") != r.zone) return false;
    const JV* x = loc.get("x"), *z = loc.get("z"); if (!x || x->t != JV::NUM || !z || z->t != JV::NUM || !QRNear(x->n, r.x) || !QRNear(z->n, r.z)) return false;
    if (r.hasY) { const JV* y = loc.get("y"); if (!y || y->t != JV::NUM || !QRNear(y->n, r.y)) return false; }
    const JV* ol = loc.get("outline"); size_t n = ol && ol->t == JV::ARR ? ol->a.size() : 0; if (n != r.outline.size()) return false;
    for (size_t i = 0; i < n; i++) { if (ol->a[i].t != JV::ARR || ol->a[i].a.size() < 2 || ol->a[i].a[0].t != JV::NUM || ol->a[i].a[1].t != JV::NUM) return false; if (!QRNear(ol->a[i].a[0].n, r.outline[i].first) || !QRNear(ol->a[i].a[1].n, r.outline[i].second)) return false; }
    return true;
}
static bool QRLocListEq(const JV* arr, const std::vector<QRLoc>& locs) {
    size_t n = arr && arr->t == JV::ARR ? arr->a.size() : 0; if (n != locs.size()) return false; for (size_t i = 0; i < n; i++) if (!QRLocEq(arr->a[i], locs[i])) return false; return true;
}
static bool QWriteAtomic(const std::wstring& path, const std::string& body, std::wstring& err) {
    size_t sl = path.find_last_of(L'\\'); if (sl != std::wstring::npos && !QMkDirs(path.substr(0, sl))) { err = L"could not create the quest folder"; return false; }
    std::wstring tmp = path + L".tmp"; HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = L"could not write " + tmp; return false; }
    DWORD wr = 0; BOOL ok = WriteFile(h, body.data(), (DWORD)body.size(), &wr, nullptr) && wr == body.size(); FlushFileBuffers(h); CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(tmp.c_str()); err = L"could not replace " + path + L" (the previous file is unchanged)"; return false; }
    return true;
}
static bool QRBuildLoc(int c, const std::vector<QRTask>& remote, JV& root, bool& dirty, std::set<std::wstring>& changed, std::wstring& err) {
    dirty = false; root = JV::Obj(); std::wstring path = QLFile(c); bool exists = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (exists) { std::string raw; if (!ReadAll(path, raw)) { err = L"could not read " + path; return false; }
        if (raw.find_first_not_of(" \t\r\n") != std::string::npos) { JParser jp; if (!jp.parse(raw, root) || root.t != JV::OBJ) { err = std::wstring(g_qc[c].label) + L" location file was unreadable, so nothing was saved"; return false; } } }
    if (root.t != JV::OBJ) root = JV::Obj(); JV tasks = JV::Obj(); if (const JV* t = root.get("tasks")) if (t->t == JV::OBJ) tasks = *t;
    for (auto& rt : remote) {
        bool any = false; for (auto& o : rt.objs) if (!o.locs.empty()) any = true; std::string tid = QU8(rt.id); const JV* oldT = tasks.get(tid.c_str());
        if (!any) continue;   // no positions in this download: leave any hand-curated spots for this task exactly as they are
        JV node = oldT ? *oldT : JV::Obj(); bool taskDirty = !oldT;
        if (!rt.name.empty()) { std::string nm = QU8(rt.name); const JV* cur = node.get("name"); if (!cur || cur->t != JV::STR || cur->s != nm) { node.set("name", JV::Str(nm)); taskDirty = true; } }
        JV oldObjs = JV::Arr(); if (const JV* oa = node.get("objectives")) if (oa->t == JV::ARR) oldObjs = *oa;
        std::vector<char> used(oldObjs.a.size(), 0); JV newObjs = JV::Arr();
        for (auto& ro : rt.objs) { std::string oid = QU8(ro.id); int fi = -1; if (!oid.empty()) for (int i = 0; i < (int)oldObjs.a.size(); i++) if (!used[i] && oldObjs.a[i].t == JV::OBJ) { const JV* id = oldObjs.a[i].get("id"); if (id && id->t == JV::STR && id->s == oid) { fi = i; break; } }
            if (ro.locs.empty()) { if (fi >= 0) { newObjs.a.push_back(oldObjs.a[fi]); used[fi] = 1; } continue; }
            JV ob = fi >= 0 ? oldObjs.a[fi] : JV::Obj(); if (fi >= 0) used[fi] = 1; if (ob.t != JV::OBJ) ob = JV::Obj();
            if (!oid.empty()) ob.set("id", JV::Str(oid));
            if (!ro.text.empty()) { std::string lb = QU8(ro.text); const JV* cur = ob.get("label"); if (!cur || cur->t != JV::STR || cur->s != lb) { ob.set("label", JV::Str(lb)); taskDirty = true; } }
            if (!ro.type.empty()) { std::string ty = QU8(ro.type); const JV* cur = ob.get("type"); if (!cur || cur->t != JV::STR || cur->s != ty) { ob.set("type", JV::Str(ty)); taskDirty = true; } }
            if (!QRLocListEq(ob.get("locations"), ro.locs)) { JV la = JV::Arr(); for (auto& L : ro.locs) la.a.push_back(QRLocJson(L)); ob.set("locations", la); taskDirty = true; }
            newObjs.a.push_back(std::move(ob)); }
        for (int i = 0; i < (int)oldObjs.a.size(); i++) if (!used[i]) newObjs.a.push_back(oldObjs.a[i]);
        JV maps = JV::Arr(); std::set<std::string> seen;
        auto addM = [&](const std::string& m) { if (!m.empty() && seen.insert(m).second) maps.a.push_back(JV::Str(m)); };
        if (const JV* ms = node.get("maps")) if (ms->t == JV::ARR) for (auto& m : ms->a) if (m.t == JV::STR) addM(m.s);
        for (auto& ob : newObjs.a) if (ob.t == JV::OBJ) if (const JV* la = ob.get("locations")) if (la->t == JV::ARR) for (auto& loc : la->a) if (loc.t == JV::OBJ) if (const JV* m = loc.get("map")) if (m->t == JV::STR) addM(m->s);
        const JV* oldM = node.get("maps"); size_t on = oldM && oldM->t == JV::ARR ? oldM->a.size() : 0; bool md = on != maps.a.size();
        if (!md) for (size_t i = 0; i < on; i++) if (oldM->a[i].t != JV::STR || maps.a[i].t != JV::STR || oldM->a[i].s != maps.a[i].s) md = true;
        if (md) { node.set("maps", maps); taskDirty = true; }
        node.set("objectives", newObjs);
        if (taskDirty) { tasks.set(tid, node); dirty = true; changed.insert(rt.id); }
    }
    if (!dirty) return true;
    if (!root.get("schema")) root.set("schema", JV::Num(1));
    if (!root.get("source")) root.set("source", JV::Str("tarkov.dev"));
    root.set("tasks", tasks); return true;
}
static bool QRApply(QRPack& pack, int& added, int& updated, int& meta, std::wstring& err, std::set<std::wstring>& locChanged) {
    added = updated = meta = 0; JV locRoot[3]; bool locDirty[3] = {};
    for (int c = 0; c < 3; c++) if (!QRBuildLoc(c, pack.cat[c], locRoot[c], locDirty[c], locChanged, err)) return false;
    std::set<std::wstring> visIds, newIds; bool qDirty[3] = {};
    for (int c = 0; c < 3; c++) QRMergeQuests(c, pack.cat[c], added, updated, meta, qDirty[c], visIds, newIds);
    for (int c = 0; c < 3; c++) if (TempS2Dedup(c)) qDirty[c] = true;   // TEMPORARY Season 2 quests (0.9.2): drop a temporary quest once the official one with the same name is there
    for (auto& id : locChanged) if (!newIds.count(id) && !visIds.count(id)) { updated++; visIds.insert(id); }
    for (int c = 0; c < 3; c++) if (qDirty[c] && !QSave(c)) { err = L"could not save " + QFile(c) + L". That file was left as it was"; QLoad(c); return false; }
    for (int c = 0; c < 3; c++) if (locDirty[c]) { std::string body; JWrite(locRoot[c], body, 0); body += '\n'; if (!QWriteAtomic(QLFile(c), body, err)) return false; }
    return true;
}

static std::wstring QRResultText(int added, int updated, int total) {
    if (added == 0 && updated == 0) return L"Quest data is already up to date (" + std::to_wstring(total) + (total == 1 ? L" quest)" : L" quests)");
    return L"Quest data updated: " + std::to_wstring(added) + (added == 1 ? L" new quest" : L" new quests") + L", " + std::to_wstring(updated) + L" updated from tarkov.dev";
}
static std::wstring QuestRefreshBannerText() {
    std::wstring t = IniGet(g_ini, L"quests", L"last_refresh", L""); if (t.empty()) return L"Quest data is local. Update quests checks tarkov.dev when you click it.";
    std::wstring show = t.size() >= 16 ? t.substr(0, 16) : t; for (auto& ch : show) if (ch == L'T') ch = L' ';
    return L"Last tarkov.dev check " + show + L": " + IniGet(g_ini, L"quests", L"last_refresh_new", L"0") + L" new, " + IniGet(g_ini, L"quests", L"last_refresh_updated", L"0") + L" updated";
}
static void QRPostStatus(const std::wstring& s) { if (g_qrCsInit) { EnterCriticalSection(&g_qrCs); g_qrLive = s; LeaveCriticalSection(&g_qrCs); } HWND h = (g_hwnd && IsWindow(g_hwnd)) ? g_hwnd : ((g_qHwnd && IsWindow(g_qHwnd)) ? g_qHwnd : nullptr); if (h) PostMessageW(h, WM_APP + 70, 0, 0); }
static void QRBanner(const std::wstring& s) { if (g_qHwnd) SetWindowTextW(GetDlgItem(g_qHwnd, QC_BANNER), s.c_str()); }
static void QuestRefreshOnMsg(WPARAM kind, LPARAM lp) {
    if (kind == 0) { std::wstring s; if (g_qrCsInit) { EnterCriticalSection(&g_qrCs); s = g_qrLive; LeaveCriticalSection(&g_qrCs); } if (!s.empty()) QRBanner(s); return; }
    QRPack* pack = (QRPack*)lp; std::wstring msg;
    if (!pack || !pack->ok) { msg = L"Quest update failed: " + (pack && !pack->err.empty() ? pack->err : std::wstring(L"tarkov.dev did not answer.")) + L" Your quest files were not changed."; }
    else { int added = 0, updated = 0, meta = 0; std::wstring err; std::set<std::wstring> locChanged; QEnsureLoaded();
        std::wstring curId, curTask; if (g_qv.on && g_qv.cat >= 0 && g_qv.cat <= 2) for (auto& q : g_qc[g_qv.cat].q) if (q.id == g_qv.qid) { curId = q.id; curTask = q.taskId; break; }
        if (!QRApply(*pack, added, updated, meta, err, locChanged)) msg = L"Quest update failed: " + err;
        else { int total = 0; for (int c = 0; c < 3; c++) total += (int)g_qc[c].q.size(); msg = QRResultText(added, updated, total); if (!pack->warn.empty()) msg += L" " + pack->warn;
            IniSet(L"quests", L"last_refresh", QNow()); IniSet(L"quests", L"last_refresh_new", std::to_wstring(added)); IniSet(L"quests", L"last_refresh_updated", std::to_wstring(updated));
            Log(L"quests: %ls%ls", msg.c_str(), meta ? (L" (stored tarkov.dev details on " + std::to_wstring(meta) + L" unchanged quests)").c_str() : L"");
            if (!pack->detail.empty()) Log(L"quests: refresh detail: %ls", pack->detail.c_str());
            QuestLocsInvalidate(); if (!curTask.empty() && locChanged.count(curTask)) QuestLocsReshow();
            if (g_qHwnd) { QRefreshFilters(); QRefreshList(curId.empty() ? std::vector<std::wstring>() : std::vector<std::wstring>{curId}); } } }
    if (pack && pack->ok && msg.rfind(L"Quest update failed", 0) == 0) Log(L"quests: %ls", msg.c_str());
    if (!pack || !pack->ok) Log(L"quests: %ls", msg.c_str());
    QRBanner(msg); Notice(msg); if (g_hwnd) Present();
    InterlockedExchange(&g_qrBusy, 0); if (g_qHwnd) QUpdateDetail(); delete pack;
}
static DWORD WINAPI QRThread(LPVOID) {
    QRPack* pack = new QRPack(); QRFetch(*pack); HWND h = (g_hwnd && IsWindow(g_hwnd)) ? g_hwnd : ((g_qHwnd && IsWindow(g_qHwnd)) ? g_qHwnd : nullptr);
    if (!h || !PostMessageW(h, WM_APP + 70, 1, (LPARAM)pack)) { Log(L"quests: refresh finished but the window was gone (%ls)", pack->ok ? L"data was not applied" : pack->err.c_str()); delete pack; InterlockedExchange(&g_qrBusy, 0); }
    return 0;
}
static void QuestRefreshStart() {
    if (g_qEditHwnd) { Notice(L"Close the quest editor before updating quests."); if (g_hwnd) Present(); return; }
    if (InterlockedCompareExchange(&g_qrBusy, 1, 0) != 0) { Notice(L"Already checking tarkov.dev for new quests\u2026"); if (g_hwnd) Present(); return; }
    QEnsureLoaded(); QREnsureCs(); g_qrStatusFn = QRPostStatus; QRBanner(L"Checking tarkov.dev for new quests\u2026"); if (g_qHwnd) QUpdateDetail();
    Log(L"quests: refresh requested (tarkov.dev, manual)");
    HANDLE th = CreateThread(nullptr, 0, QRThread, nullptr, 0, nullptr);
    if (!th) { InterlockedExchange(&g_qrBusy, 0); if (g_qHwnd) QUpdateDetail(); Notice(L"Quest update failed: could not start the background check. Your quest files were not changed."); if (g_hwnd) Present(); return; }
    CloseHandle(th);
}

static int QuestRefreshSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); std::wstring td = outdir + L"\\quests"; QMkDirs(td); g_qDataOverride = td;
    for (int c = 0; c < 3; c++) { g_qc[c].q.clear(); g_qc[c].extra = JV::Obj(); g_qc[c].loaded = true; g_qc[c].err.clear(); }
    FILE* f = _wfopen((outdir + L"\\quest_refresh_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); };
    std::wstring err; std::string resp; int http = 0; bool refused = !QHttps(L"example.com", L"/", L"GET", nullptr, resp, err, http);
    C(refused && http == 0 && resp.empty(), L"refuses a host that is not tarkov.dev (" + err + L")");
    const char* gql = R"json({"data":{"pve":[{"id":"t1","name":"Debut","minPlayerLevel":1,"experience":1700,"kappaRequired":true,"lightkeeperRequired":false,"wikiLink":"https://example.com/debut","factionName":"Any","trader":{"name":"Prapor"},"map":{"name":"Customs","normalizedName":"customs"},"objectives":[{"id":"o1","description":"Find the \u00fcber key \"quoted\"","type":"findQuestItem","optional":false,"possibleLocations":[{"map":{"name":"Customs","normalizedName":"customs"},"positions":[{"x":10.5,"y":1,"z":-20.25}]}]},{"id":"o2","description":"Visit the dorms","type":"visit","optional":true,"zones":[{"map":{"name":"Ground Zero 21+","normalizedName":"ground-zero"},"position":{"x":100,"y":2,"z":50},"outline":[{"x":90,"y":2,"z":40},{"x":110,"y":2,"z":40},{"x":110,"y":2,"z":60}]},{"map":{"name":"Ground Zero","normalizedName":"ground-zero"},"position":{"x":100,"y":2,"z":50}}]}]}],"regular":[{"id":"t9","name":"Other","trader":{"name":"Skier"},"map":{"name":"Woods","normalizedName":"woods"},"objectives":[{"id":"ox","description":"One","type":"visit","optional":false}]}]}})json";
    std::vector<QRTask> pve, reg; C(QRTakeGql(gql, pve, reg) && pve.size() == 1 && reg.size() == 1 && pve[0].name == L"Debut" && pve[0].kappa && pve[0].minLevel == 1 && pve[0].mapTitle == L"Customs" && pve[0].objs.size() == 2 && pve[0].objs[0].text.find(L"\u00fcber") != std::wstring::npos && pve[0].objs[0].locs.size() == 1 && !pve[0].objs[0].locs[0].zone && pve[0].objs[1].locs.size() == 1 && pve[0].objs[1].locs[0].map == L"ground-zero" && pve[0].objs[1].locs[0].outline.size() == 3, L"graphql fixture parses, dedupes Ground Zero, keeps unicode");
    C(!QRTakeGql("{\"errors\":[\"GraphQL server unavailable. Try again later.\"]}", pve, reg), L"graphql error body is not a quest list");
    const char* js = R"json({"data":{"tasks":{"t2":{"id":"t2","name":"t2 name","trader":"tr1","map":"m1","minPlayerLevel":5,"experience":900,"kappaRequired":false,"lightkeeperRequired":true,"objectives":[{"id":"o9","description":"o9","type":"mark","optional":false,"zones":[{"map":"m1","position":{"x":1,"y":2,"z":3},"outline":[{"x":0,"y":2,"z":0},{"x":2,"y":2,"z":0},{"x":2,"y":2,"z":4}]}]}]}}}})json";
    JV jroot; JParser jp; std::map<std::string, std::wstring> dict; dict["t2 name"] = L"Shooting Cans"; dict["o9"] = L"Mark the tank"; dict["tr1 Nickname"] = L"Mechanic"; dict["m1 Name"] = L"Woods";
    std::vector<QRTask> one; C(jp.parse(js, jroot) && jroot.get("data") && jroot.get("data")->get("tasks"), L"json fixture parses");
    if (const JV* n = jroot.get("data") ? jroot.get("data")->get("tasks") : nullptr) QRParseAll(*n, &dict, one);
    C(one.size() == 1 && one[0].name == L"Shooting Cans" && one[0].trader == L"Mechanic" && one[0].mapTitle == L"Woods" && one[0].lightkeeper && one[0].objs.size() == 1 && one[0].objs[0].text == L"Mark the tank" && one[0].objs[0].locs.size() == 1 && one[0].objs[0].locs[0].map == L"woods", L"json API fixture joins names, trader, map and a zone");
    // progress, manual quests, locations
    Quest keep; keep.id = L"local-keep"; keep.taskId = L"t1"; keep.source = L"tarkov.dev"; keep.name = L"Debut"; keep.trader = L"Prapor"; keep.map = L"Customs"; keep.status = L"done"; keep.notes = L"KEEP-ME"; keep.completed = L"2020-01-02T03:04:05+00:00"; keep.created = keep.completed; keep.extra = JV::Obj();
    QObj ko; ko.id = L"local-o-keep"; ko.taskObjId = L"o1"; ko.text = L"old wording"; ko.done = true; ko.extra = JV::Obj(); keep.objs.push_back(ko);
    QObj custom; custom.id = L"local-o-mine"; custom.text = L"Bring my own item"; custom.done = true; custom.extra = JV::Obj(); keep.objs.push_back(custom);
    QObj gone; gone.id = L"local-o-gone"; gone.taskObjId = L"gone"; gone.text = L"Obsolete open step"; gone.done = false; gone.extra = JV::Obj(); keep.objs.push_back(gone);
    QObj goneDone; goneDone.id = L"local-o-gonedone"; goneDone.taskObjId = L"gone-done"; goneDone.text = L"Obsolete checked step"; goneDone.done = true; goneDone.extra = JV::Obj(); keep.objs.push_back(goneDone);
    g_qc[0].q.push_back(keep);
    Quest manual; manual.id = L"local-manual"; manual.source = L"manual"; manual.name = L"Shooting Cans"; manual.trader = L"Mechanic"; manual.map = L"Woods"; manual.status = L"active"; manual.notes = L"my note"; manual.created = QNow(); manual.extra = JV::Obj();
    QObj mo; mo.id = L"local-o-man"; mo.text = L"Mark the tank"; mo.done = true; mo.extra = JV::Obj(); manual.objs.push_back(mo); g_qc[1].q.push_back(manual);
    Quest mine; mine.id = L"local-mine"; mine.source = L"manual"; mine.name = L"My handwritten quest"; mine.status = L"active"; mine.notes = L"do not drop"; mine.created = QNow(); mine.extra = JV::Obj(); g_qc[0].q.push_back(mine);
    Quest stayed; stayed.id = L"local-stayed"; stayed.taskId = L"not-in-feed"; stayed.source = L"tarkov.dev"; stayed.name = L"Removed from the feed"; stayed.status = L"done"; stayed.completed = L"2019-05-05T00:00:00+00:00"; stayed.created = stayed.completed; stayed.extra = JV::Obj(); g_qc[0].q.push_back(stayed);
    // hand-curated spot the feed does not repeat, plus a spot the feed will replace
    JV loc = JV::Obj(); loc.set("schema", JV::Num(1)); JV tasks = JV::Obj(); JV node = JV::Obj(); node.set("name", JV::Str("Debut"));
    JV objs = JV::Arr(); JV hand = JV::Obj(); hand.set("id", JV::Str("hand")); hand.set("label", JV::Str("Hand spot")); JV hl = JV::Arr(); JV h1 = JV::Obj(); h1.set("map", JV::Str("customs")); h1.set("kind", JV::Str("zone")); h1.set("x", JV::Num(1)); h1.set("z", JV::Num(2)); hl.a.push_back(h1); hand.set("locations", hl); objs.a.push_back(hand);
    JV old = JV::Obj(); old.set("id", JV::Str("o1")); old.set("label", JV::Str("old")); JV ol = JV::Arr(); JV o1 = JV::Obj(); o1.set("map", JV::Str("woods")); o1.set("kind", JV::Str("zone")); o1.set("x", JV::Num(9)); o1.set("z", JV::Num(9)); ol.a.push_back(o1); old.set("locations", ol); objs.a.push_back(old);
    node.set("objectives", objs); tasks.set("t1", node); loc.set("tasks", tasks); std::string lob; JWrite(loc, lob, 0); C(QWriteAtomic(QLFile(0), lob + "\n", err), L"seed location file");
    QRPack pack; pack.ok = true; int added = 0, updated = 0, metaN = 0; std::set<std::wstring> locChanged; err.clear();
    // re-parse because QRTakeGql cleared on the error test
    pve.clear(); reg.clear(); QRTakeGql(gql, pve, reg); pack.cat[0] = pve; pack.cat[1] = one; if (!reg.empty()) pack.cat[1].push_back(reg[0]);
    C(QRApply(pack, added, updated, metaN, err, locChanged), L"apply " + err); C(added == 1 && updated >= 2, L"counts: added " + std::to_wstring(added) + L" updated " + std::to_wstring(updated));
    Quest* debut = nullptr; for (auto& q : g_qc[0].q) if (q.taskId == L"t1") debut = &q;
    bool prog = debut && debut->id == L"local-keep" && debut->status == L"done" && debut->notes == L"KEEP-ME" && debut->completed == L"2020-01-02T03:04:05+00:00";
    bool tick = false, customKept = false, obsoleteOpen = false, obsoleteDone = false; if (debut) for (auto& o : debut->objs) { if (o.taskObjId == L"o1" && o.done && o.text.find(L"\u00fcber") != std::wstring::npos && o.id == L"local-o-keep") tick = true; if (o.id == L"local-o-mine" && o.done) customKept = true; if (o.taskObjId == L"gone") obsoleteOpen = true; if (o.taskObjId == L"gone-done" && o.done) obsoleteDone = true; }
    C(prog && tick, L"completed quest, notes, completed time and the ticked objective survive a wording change");
    C(customKept && !obsoleteOpen && obsoleteDone, L"hand-added objective kept, unchecked obsolete step dropped, checked obsolete step kept");
    bool handwritten = false, stayedOk = false; for (auto& q : g_qc[0].q) { if (q.id == L"local-mine" && q.notes == L"do not drop" && q.taskId.empty()) handwritten = true; if (q.taskId == L"not-in-feed" && q.status == L"done") stayedOk = true; }
    C(handwritten && stayedOk, L"handwritten quest and a quest missing from the feed are both kept");
    Quest* cans = nullptr; for (auto& q : g_qc[1].q) if (q.name == L"Shooting Cans") cans = &q;
    C(cans && cans->id == L"local-manual" && cans->taskId == L"t2" && cans->source == L"tarkov.dev" && cans->status == L"active" && cans->notes == L"my note" && !cans->objs.empty() && cans->objs[0].done && cans->objs[0].taskObjId == L"o9", L"manual quest with the same name is linked and its tick is kept");
    if (cans && cans->extra.t == JV::OBJ) { const JV* lk = cans->extra.get("lightkeeperRequired"); C(lk && lk->t == JV::BOOL && lk->b, L"lightkeeper flag stored without clearing progress"); }
    else C(false, L"lightkeeper flag stored");
    std::string locRaw; C(ReadAll(QLFile(0), locRaw), L"location file still readable");
    JV loc2; JParser jp2; bool handKept = false, apiSpot = false, oldWoods = false;
    if (jp2.parse(locRaw, loc2)) { const JV* t = loc2.get("tasks"); const JV* n = t ? t->get("t1") : nullptr; const JV* oa = n ? n->get("objectives") : nullptr;
        if (oa && oa->t == JV::ARR) for (auto& o : oa->a) { std::string id = o.t == JV::OBJ && o.get("id") && o.get("id")->t == JV::STR ? o.get("id")->s : ""; const JV* la = o.get("locations");
            if (id == "hand" && la && la->t == JV::ARR && !la->a.empty() && la->a[0].get("x") && QRNear(la->a[0].get("x")->n, 1)) handKept = true;
            if (id == "o1" && la && la->t == JV::ARR) for (auto& L : la->a) { if (JS(L, "map") == L"customs") apiSpot = true; if (JS(L, "map") == L"woods") oldWoods = true; } } }
    C(handKept && apiSpot && !oldWoods, L"hand-curated spot kept, tarkov.dev spot written, stale spot replaced");
    std::string before; ReadAll(QFile(0), before); int a2 = 0, u2 = 0, m2 = 0; std::set<std::wstring> lc2; std::wstring e2;
    C(QRApply(pack, a2, u2, m2, e2, lc2) && a2 == 0 && u2 == 0, L"second apply adds 0 and updates 0 (" + std::to_wstring(a2) + L"/" + std::to_wstring(u2) + L") " + e2);
    std::string after; ReadAll(QFile(0), after); C(before == after, L"second apply does not rewrite an unchanged quest file");
    std::string lb, la; ReadAll(QLFile(0), lb); C(QRApply(pack, a2, u2, m2, e2, lc2), L"third apply"); ReadAll(QLFile(0), la); C(lb == la, L"second location apply does not rewrite an unchanged location file");
    C(GetFileAttributesW((QFile(0) + L".tmp").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW((QLFile(0) + L".tmp").c_str()) == INVALID_FILE_ATTRIBUTES, L"no temp file left behind");
    QuestOpen(0); QPump(400);
    C(g_qHwnd && GetDlgItem(g_qHwnd, QC_REFRESH) && GetDlgItem(g_qHwnd, QC_BANNER), L"quest window has the Update quests button and the status banner");
    wchar_t cap[80] = {}; if (g_qHwnd) GetWindowTextW(GetDlgItem(g_qHwnd, QC_REFRESH), cap, 80);
    C(wcscmp(cap, L"Update quests") == 0, std::wstring(L"button reads: ") + cap);
    wchar_t ban[240] = {}; if (g_qHwnd) GetWindowTextW(GetDlgItem(g_qHwnd, QC_BANNER), ban, 240);
    C(wcsstr(ban, L"tarkov.dev") != nullptr, std::wstring(L"banner: ") + ban);
    if (g_qHwnd) { SendMessageW(g_qHwnd, WM_CLOSE, 0, 0); QPump(150); }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } g_qDataOverride.clear(); return fails ? 1 : 0;
}
static int QuestRefreshLive(const std::wstring& outdir) {
    QMkDirs(outdir); std::wstring td = outdir + L"\\quests"; QMkDirs(td); g_qDataOverride = td;
    for (int c = 0; c < 3; c++) { g_qc[c].q.clear(); g_qc[c].extra = JV::Obj(); g_qc[c].loaded = true; g_qc[c].err.clear(); }
    FILE* f = _wfopen((outdir + L"\\quest_refresh_live.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); Log(L"quest refresh live %ls %ls", ok ? L"PASS" : L"FAIL", w.c_str()); };
    g_qrStatusFn = nullptr; QRPack pack; bool got = QRFetch(pack); C(got, got ? L"fetched " + pack.detail : pack.err); if (!got) { if (f) fclose(f); g_qDataOverride.clear(); return 1; }
    int added = 0, updated = 0, metaN = 0; std::wstring err; std::set<std::wstring> lc; C(QRApply(pack, added, updated, metaN, err, lc), L"apply " + err);
    int total = 0; for (int c = 0; c < 3; c++) total += (int)g_qc[c].q.size(); C(added > 100 && total == added, L"first import added " + std::to_wstring(added) + L" (total " + std::to_wstring(total) + L")");
    int cat = -1, ix = -1; for (int c = 0; c < 3 && cat < 0; c++) for (int i = 0; i < (int)g_qc[c].q.size(); i++) if (!g_qc[c].q[i].objs.empty() && !g_qc[c].q[i].objs[0].taskObjId.empty()) { cat = c; ix = i; break; }
    std::wstring id, task, obj; if (cat >= 0) { Quest& q = g_qc[cat].q[ix]; id = q.id; task = q.taskId; obj = q.objs[0].taskObjId; q.status = L"done"; q.completed = L"2020-01-01T00:00:00+00:00"; q.notes = L"KEEP-ME"; q.objs[0].done = true; C(QSave(cat), L"saved a done quest before the second fetch"); }
    QRPack pack2; C(QRFetch(pack2), pack2.ok ? L"second fetch" : pack2.err); int a2 = 0, u2 = 0, m2 = 0; std::set<std::wstring> lc2;
    if (pack2.ok) C(QRApply(pack2, a2, u2, m2, err, lc2), L"second apply " + err);
    C(a2 == 0 && u2 == 0 && m2 == 0, L"second import is a no-op (" + std::to_wstring(a2) + L" new, " + std::to_wstring(u2) + L" updated, " + std::to_wstring(m2) + L" detail-only)");
    bool prog = false; if (cat >= 0) for (auto& q : g_qc[cat].q) if (q.id == id) { bool d = false; for (auto& o : q.objs) if (o.taskObjId == obj && o.done) d = true; prog = q.status == L"done" && q.notes == L"KEEP-ME" && q.taskId == task && d; }
    C(prog, L"live refresh kept the completed quest, its note and the ticked objective");
    bool spots = false; for (int c = 0; c < 3 && !spots; c++) { std::string raw; if (!ReadAll(QLFile(c), raw)) continue; spots = raw.find("\"kind\": \"zone\"") != std::string::npos || raw.find("\"kind\": \"possible\"") != std::string::npos; }
    C(spots, L"location file contains tarkov.dev spots");
    if (f) { fwprintf(f, L"%d checks, %d failed\n%ls\n", checks, fails, pack.detail.c_str()); fclose(f); }
    g_qDataOverride.clear(); return fails ? 1 : 0;
}
