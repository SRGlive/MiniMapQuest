// ---------------------------------------------------------------- Find loot: urgent item search + nearest-container highlight
// Bottom-bar Find (or Ctrl+F while MMQ is focused) opens a compact panel. Category chips and typed aliases
// rank matching containers on the current map. The nearest match gets a bright ring; other nearby matches get a
// softer ring. If that nearest match is off the mini-map, an amber merged edge indicator points to it.

enum { FC_FOOD, FC_WATER, FC_MEDS, FC_HBLED, FC_LBLED, FC_PK, FC_SURG, FC_TECH, FC_TOOLS, FC_FUEL, FC_VAL, FC_CLEAN, FC_BTR, FC_PADLOCK, FC_COUNT };
static const wchar_t* FCNAME[FC_COUNT] = {L"Food", L"Water", L"Meds", L"Heavy Bleed", L"Light Bleed", L"Painkillers", L"Surgery", L"Tech", L"Tools", L"Fuel", L"Valuables", L"Cleaning", L"BTR", L"Padlock"};
static bool g_findType = false;
static std::wstring g_findQ, g_findStatus, g_findMap;
static int g_findCat = -1;   // FC_* or -1 = container-name substring
static std::vector<int> g_findHits;   // indices into m->pts, or m->pois when g_findBtr
static bool g_findBtr = false;
static RectF g_findPanel, g_findEditR, g_findClearR, g_findChipR[FC_COUNT];

static std::wstring FindNorm(std::wstring s) {
    s = Lower(s);
    while (!s.empty() && (s.front() == L' ' || s.front() == L'\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == L' ' || s.back() == L'\t')) s.pop_back();
    std::wstring o; bool sp = false;
    for (wchar_t c : s) { if (c == L'\t') c = L' '; if (c == L' ') { if (!sp && !o.empty()) o.push_back(L' '); sp = true; } else { o.push_back(c); sp = false; } }
    while (!o.empty() && o.back() == L' ') o.pop_back();
    return o;
}
static bool FindHas(const std::wstring& hay, const wchar_t* needle) { return !hay.empty() && hay.find(needle) != std::wstring::npos; }
static int FindAliasCat(const std::wstring& raw) {
    std::wstring q = FindNorm(raw); if (q.empty()) return -1;
    struct A { const wchar_t* k; int c; };
    static const A T[] = {
        {L"food", FC_FOOD}, {L"hungry", FC_FOOD}, {L"energy", FC_FOOD}, {L"eat", FC_FOOD}, {L"snack", FC_FOOD}, {L"tushonka", FC_FOOD}, {L"sugar", FC_FOOD},
        {L"iskra", FC_FOOD}, {L"mre", FC_FOOD}, {L"alyonka", FC_FOOD}, {L"slickers", FC_FOOD}, {L"cond milk", FC_FOOD}, {L"oat", FC_FOOD},
        {L"water", FC_WATER}, {L"drink", FC_WATER}, {L"thirst", FC_WATER}, {L"hydration", FC_WATER}, {L"aquamari", FC_WATER}, {L"juice", FC_WATER},
        {L"milk", FC_WATER}, {L"max energy", FC_WATER}, {L"hot rod", FC_WATER},
        {L"meds", FC_MEDS}, {L"heal", FC_MEDS}, {L"health", FC_MEDS}, {L"medkit", FC_MEDS}, {L"cheese", FC_MEDS}, {L"ai-2", FC_MEDS}, {L"ai 2", FC_MEDS}, {L"salewa", FC_MEDS},
        {L"ifak", FC_MEDS}, {L"afak", FC_MEDS}, {L"grizzly", FC_MEDS}, {L"ledx", FC_MEDS},
        {L"heavy bleed", FC_HBLED}, {L"tourniquet", FC_HBLED}, {L"hemostat", FC_HBLED}, {L"calok", FC_HBLED}, {L"calok-b", FC_HBLED}, {L"fruit roll-up", FC_HBLED},
        {L"fruit roll up", FC_HBLED}, {L"esmarch", FC_HBLED},
        {L"light bleed", FC_LBLED}, {L"bandage", FC_LBLED},
        {L"painkiller", FC_PK}, {L"painkillers", FC_PK}, {L"pk", FC_PK}, {L"vaseline", FC_PK}, {L"golden star", FC_PK}, {L"ibuprofen", FC_PK},
        {L"morphine", FC_PK}, {L"propital", FC_PK},
        {L"surgery", FC_SURG}, {L"cms", FC_SURG}, {L"surv12", FC_SURG}, {L"surv 12", FC_SURG}, {L"blacked limb", FC_SURG},
        {L"tech", FC_TECH}, {L"electronics", FC_TECH}, {L"gpu", FC_TECH}, {L"graphics card", FC_TECH}, {L"computer", FC_TECH}, {L"psu", FC_TECH},
        {L"cpu", FC_TECH}, {L"ram", FC_TECH}, {L"ssd", FC_TECH}, {L"tetriz", FC_TECH}, {L"virtex", FC_TECH}, {L"cofdm", FC_TECH},
        {L"tools", FC_TOOLS}, {L"bolts", FC_TOOLS}, {L"nuts", FC_TOOLS}, {L"hose", FC_TOOLS}, {L"corrugated", FC_TOOLS}, {L"tape", FC_TOOLS},
        {L"bulb", FC_TOOLS}, {L"relay", FC_TOOLS},
        {L"fuel", FC_FUEL}, {L"matches", FC_FUEL}, {L"lighter", FC_FUEL}, {L"fire", FC_FUEL}, {L"zibbo", FC_FUEL},
        {L"valuables", FC_VAL}, {L"btc", FC_VAL}, {L"bitcoin", FC_VAL}, {L"rolex", FC_VAL}, {L"roler", FC_VAL}, {L"gold chain", FC_VAL},
        {L"lion", FC_VAL}, {L"vase", FC_VAL}, {L"gp coin", FC_VAL},
        {L"cleaning", FC_CLEAN}, {L"cleaner", FC_CLEAN}, {L"toilet bowl cleaner", FC_CLEAN}, {L"soap", FC_CLEAN}, {L"bleach", FC_CLEAN},
        {L"btr", FC_BTR}, {L"btr stop", FC_BTR}, {L"btr stops", FC_BTR},
        {L"padlock", FC_PADLOCK}, {L"padlocks", FC_PADLOCK}, {L"lockpick", FC_PADLOCK}, {L"multitool", FC_PADLOCK},
    };
    for (auto& a : T) if (q == a.k) return a.c;
    for (int i = 0; i < FC_COUNT; i++) if (q == Lower(FCNAME[i])) return i;
    return -1;
}
static bool FindNameHas(const std::wstring& name, const wchar_t* tok) { return FindHas(Lower(name), tok); }
enum { SOS_HIGH = 0, SOS_MED = 1, SOS_LOW = 2 };
static const double SOS_MUL[3] = {1.0, 1.6, 2.5};
static const wchar_t* SOS_TIERN[3] = {L"High", L"Medium", L"Low"};
static bool SosExcluded(const LPoint& p) {
    if (p.layer == L_FILING || p.layer == L_TOOLBOX || p.layer == L_AMMO || p.layer == L_GRENADE || p.layer == L_PC || p.layer == L_SAFE || p.layer == L_MONEY || p.layer == L_WEAPONBOX || p.layer == L_CRATE) return true;
    static const wchar_t* X[] = {L"technical supply crate", L"drawer", L"filing cabinet", L"toolbox", L"wooden ammo box", L"grenade box", L"pc block", L"safe", L"cash register", L"bank safe", L"bank cash register", L"scav body", L"lab technician body", L"wooden crate", L"weapon box"};
    for (auto* t : X) if (FindNameHas(p.text, t)) return true;
    return false;
}
static int SosChanceTier(int cat, const LPoint& p) {   // 0 High, 1 Medium, 2 Low, -1 excluded / no match
    if (cat != FC_FOOD && cat != FC_WATER && cat != FC_MEDS) return -1;
    if (SosExcluded(p)) return -1;
    bool shturm = FindNameHas(p.text, L"shturmans stash");
    bool ration = p.layer == L_PROV || FindNameHas(p.text, L"ration supply crate");
    bool suitcase = FindNameHas(p.text, L"plastic suitcase");
    bool civilian = FindNameHas(p.text, L"civilian body");
    bool duffle = p.layer == L_DUFFLE || FindNameHas(p.text, L"duffle bag");
    bool ground = FindNameHas(p.text, L"ground cache");
    bool barrel = FindNameHas(p.text, L"buried barrel cache");
    bool dead = p.layer == L_DEADSCAV || FindNameHas(p.text, L"dead scav");
    bool pmc = FindNameHas(p.text, L"pmc body");
    bool jacket = p.layer == L_JACKET || FindNameHas(p.text, L"jacket");
    bool looseProv = IsLooseLayer(p.layer) && EffType(p) == LT_PROV;
    bool looseMed = IsLooseLayer(p.layer) && EffType(p) == LT_MED;
    bool med = p.layer == L_MEDS || FindNameHas(p.text, L"medbag") || FindNameHas(p.text, L"medcase") || FindNameHas(p.text, L"medical supply crate");
    if (cat == FC_FOOD) {
        if (shturm) return -1;
        if (ration) return SOS_HIGH;
        if (suitcase || civilian || duffle || ground || barrel || looseProv) return SOS_MED;
        if (dead || pmc || jacket) return SOS_LOW;
    } else if (cat == FC_WATER) {
        if (shturm || pmc) return -1;
        if (ration) return SOS_HIGH;
        if (suitcase || looseProv) return SOS_MED;
        if (duffle || ground || barrel || dead || civilian || jacket) return SOS_LOW;
    } else {
        if (dead || pmc || jacket) return -1;
        if (med) return SOS_HIGH;
        if (looseMed) return SOS_MED;
        if (duffle || ground || barrel || shturm) return SOS_LOW;
    }
    return -1;
}
static double SosScore(double distM, bool differentFloor, int tier) {
    if (tier < 0 || tier > 2) return 1e18;
    return (distM + 10.0 + (differentFloor ? 35.0 : 0.0)) * SOS_MUL[tier];
}
static std::wstring SosHoverSuffix(const LPoint& p) {
    if (g_sos < 0) return L"";
    int tier = SosChanceTier(g_sos, p); if (tier < 0) return L"";
    const wchar_t* mode = g_sos == FC_FOOD ? L"food" : g_sos == FC_WATER ? L"water" : L"health";
    return std::wstring(L" (") + SOS_TIERN[tier] + L" " + mode + L")";
}
static bool SosRingDashed(int tier) { return tier == SOS_LOW; }   // High and Medium stay solid; only Low is dashed
static int SosVisibleCap() { return 12; }
static bool SosFloorFade(const MapDef* m, const LPoint& p, bool& fade) {
    fade = false; if (!m || m->floors.empty()) return true;
    if (p.fl == CurFloor(m)) return true;
    if (g_lootByFloor) return false;   // same rule as loot markers: hide other floors
    fade = true; return true;          // loot-by-floor off: keep the ring, but fade it
}
static int FindTier(int cat, const LPoint& p) {   // 0 primary, 1 secondary, -1 no match
    const std::wstring& n = p.text;
    auto any = [&](const wchar_t* const* t, int ntok) { for (int i = 0; i < ntok; i++) if (FindNameHas(n, t[i])) return true; return false; };
    static const wchar_t* FOOD_P[] = {L"ration supply"};
    static const wchar_t* FOOD_S[] = {L"duffle", L"sports bag", L"dead scav", L"ground cache", L"buried barrel", L"plastic suitcase"};
    static const wchar_t* WATER_S[] = {L"duffle", L"sports bag", L"dead scav", L"ground cache", L"buried barrel", L"plastic suitcase", L"jacket"};
    static const wchar_t* MEDS_P[] = {L"medical supply", L"medbag", L"med bag", L"medcase", L"med case", L"smu06"};
    static const wchar_t* MEDS_S[] = {L"duffle", L"sports bag", L"dead scav", L"ground cache", L"buried barrel"};
    static const wchar_t* BLEED_P[] = {L"medbag", L"medcase", L"medical supply"};
    static const wchar_t* BLEED_S[] = {L"duffle", L"sports bag", L"ground cache", L"buried barrel", L"jacket"};
    static const wchar_t* TECH_P[] = {L"pc block", L"technical supply", L"drawer"};
    static const wchar_t* TECH_S[] = {L"duffle", L"sports bag", L"dead scav", L"ground cache", L"buried barrel"};
    static const wchar_t* TOOL_P[] = {L"toolbox", L"technical supply"};
    static const wchar_t* TOOL_S[] = {L"duffle", L"sports bag", L"dead scav", L"ground cache", L"buried barrel", L"drawer", L"jacket"};
    static const wchar_t* FUEL_P[] = {L"technical supply", L"toolbox", L"drawer"};
    static const wchar_t* FUEL_S[] = {L"duffle", L"sports bag", L"dead scav", L"ground cache", L"buried barrel", L"jacket"};
    static const wchar_t* VAL_P[] = {L"safe", L"common fund", L"fund stash"};
    static const wchar_t* VAL_S[] = {L"duffle", L"sports bag", L"dead scav", L"ground cache", L"buried barrel", L"plastic suitcase", L"jacket"};
    static const wchar_t* CLN_P[] = {L"medical supply"};
    static const wchar_t* CLN_S[] = {L"duffle", L"sports bag", L"dead scav", L"ground cache", L"buried barrel", L"plastic suitcase"};
    bool looseProv = IsLooseLayer(p.layer) && EffType(p) == LT_PROV;
    bool looseMed = IsLooseLayer(p.layer) && EffType(p) == LT_MED;
    if (cat == FC_FOOD) { if (any(FOOD_P, 1) || p.layer == L_PROV || looseProv) return 0; }
    else if (cat == FC_WATER) { if (any(FOOD_P, 1) || p.layer == L_PROV || looseProv) return 0; }
    else if (cat == FC_MEDS) { if (any(MEDS_P, 6) || p.layer == L_MEDS || looseMed) return 0; }
    else if (cat == FC_HBLED || cat == FC_LBLED || cat == FC_PK || cat == FC_SURG) { if (any(BLEED_P, 3) || p.layer == L_MEDS || looseMed) return 0; }
    else if (cat == FC_TECH) { if (any(TECH_P, 3) || p.layer == L_PC || p.layer == L_FILING) return 0; if (any(TECH_S, 5)) return 1; }
    else if (cat == FC_TOOLS) { if (any(TOOL_P, 2) || p.layer == L_TOOLBOX) return 0; if (any(TOOL_S, 7)) return 1; }
    else if (cat == FC_FUEL) { if (any(FUEL_P, 3)) return 0; if (any(FUEL_S, 6)) return 1; }
    else if (cat == FC_VAL) { if (any(VAL_P, 3) || p.layer == L_SAFE) return 0; if (any(VAL_S, 7)) return 1; }
    else if (cat == FC_CLEAN) { if (any(CLN_P, 1)) return 0; if (any(CLN_S, 6)) return 1; }
    return -1;
}
// v0.9.7: Find loot search is disabled. SOS uses separate state and remains available.
static void FindRefresh() {
    g_findHits.clear(); g_findStatus.clear(); g_findCat = -1; g_findBtr = false; g_findMap.clear();
}
static void FindOpen(bool on) {
    g_findOn = on; g_findType = on; if (!on) { g_findQ.clear(); g_findHits.clear(); g_findStatus.clear(); g_findCat = -1; g_findBtr = false; }
    else FindRefresh();
    Present(); if (g_mini) PresentMini();
}
static void FindClear() { g_findQ.clear(); FindRefresh(); g_findType = true; Present(); if (g_mini) PresentMini(); }
static void FindSetQuery(const std::wstring& q) { g_findQ = q; FindRefresh(); Present(); if (g_mini) PresentMini(); }
static bool FindKeyInput(WPARAM w, bool ctrlF) {
    if (w == 'F' && ctrlF) { FindOpen(!g_findOn); return true; }
    if (!g_findOn) return false;
    if (w == VK_RETURN && g_findType) { FindRefresh(); return true; }
    if (w == VK_ESCAPE) { FindOpen(false); return true; }
    if (g_findType && w == VK_BACK) { if (!g_findQ.empty()) g_findQ.pop_back(); FindRefresh(); Present(); if (g_mini) PresentMini(); return true; }
    return false;
}
static bool FindKey(WPARAM w) {
    return FindKeyInput(w, (GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000));
}
static bool FindChar(wchar_t c) {
    if (!g_findOn || !g_findType) return false;
    if (c < 32 || c == 127) return c == 8;   // backspace already handled
    if (g_findQ.size() >= 40) return true;
    g_findQ.push_back(c); FindRefresh(); Present(); if (g_mini) PresentMini(); return true;
}
static bool FindClick(int x, int y) {
    if (!g_findOn || g_collapsed) return false;
    if (g_findClearR.Contains((REAL)x, (REAL)y)) { FindClear(); return true; }
    if (g_findEditR.Contains((REAL)x, (REAL)y)) { g_findType = true; Present(); return true; }
    if (g_findPanel.Contains((REAL)x, (REAL)y)) { g_findType = true; return true; }
    g_findType = false; return false;
}
static std::vector<int> g_sosHits, g_sosTier; static bool g_sosBtr = false; static std::wstring g_sosMap;
static void SosRefresh() {
    g_sosHits.clear(); g_sosTier.clear(); g_sosBtr = false; MapDef* m = FindMap(CurMap()); if (!m || g_sos < 0) return;
    double px, pz; QlPlayer(m, px, pz); bool floors = !m->floors.empty(); int cf = floors ? CurFloor(m) : -1;
    struct Hit { int i, tier; double score; }; std::vector<Hit> hits;
    for (int i = 0; i < (int)m->pts.size(); i++) {
        auto& p = m->pts[i]; int tier = SosChanceTier(g_sos, p); if (tier < 0) continue;
        bool off = floors && p.fl != cf; hits.push_back({i, tier, SosScore(hypot(p.x - px, p.z - pz), off, tier)});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { if (a.score != b.score) return a.score < b.score; return a.i < b.i; });
    for (auto& h : hits) { g_sosHits.push_back(h.i); g_sosTier.push_back(h.tier); } g_sosMap = m->key;
}
static void SosSet(int cat) {
    if (cat == g_sos) g_sos = -1; else g_sos = cat;
    SosRefresh(); Notice(g_sos < 0 ? L"SOS: off" : std::wstring(L"SOS: ") + (g_sos == FC_FOOD ? L"Food" : g_sos == FC_WATER ? L"Water" : L"Health"));
    Present(); if (g_mini) PresentMini();
}
static void SosClear() { g_sos = -1; g_sosHits.clear(); g_sosTier.clear(); Notice(L"SOS: off"); Present(); if (g_mini) PresentMini(); }
static int SosDrawnCount(MapDef* m) {
    if (!m) return 0; int n = 0, cap = std::min(SosVisibleCap(), (int)g_sosHits.size());
    for (int k = 0; k < cap; k++) { int i = g_sosHits[k]; if (i < 0 || i >= (int)m->pts.size()) continue; bool fade = false; if (SosFloorFade(m, m->pts[i], fade)) n++; }
    return n;
}
static void SosDrawMarks(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, bool mini) {
    int n = std::min(SosVisibleCap(), (int)g_sosHits.size());   // score every candidate, draw only the 12 best
    for (int k = n - 1; k >= 0; k--) {
        int i = g_sosHits[k]; if (i < 0 || i >= (int)m->pts.size()) continue;
        auto& p = m->pts[i]; bool fade = false; if (!SosFloorFade(m, p, fade)) continue;
        double u, v; ToImg(*m, p.x, p.z, u, v); float sx = (float)(mx + (u - u0) * sc), sy = (float)(my + (v - v0) * sc); MiniMapXY(sx, sy);
        bool best = k == 0; int tier = k < (int)g_sosTier.size() ? g_sosTier[k] : SosChanceTier(g_sos, p);
        float R = best ? (mini ? 10.f : 14.f) : (mini ? 6.f : 9.f);
        BYTE a = fade ? 90 : 255;
        Color col = best ? Color(a, 255, 196, 40) : (tier == SOS_LOW ? Color(fade ? 70 : 120, 255, 186, 70) : Color(fade ? 90 : 210, 255, 186, 70));
        if (best) { Pen glow(Color(fade ? 40 : 90, 255, 180, 40), mini ? 6.f : 8.f); g.DrawEllipse(&glow, sx - R - 3, sy - R - 3, 2 * (R + 3), 2 * (R + 3)); }
        Pen sh(Color(fade ? 70 : (best ? 180 : 110), 0, 0, 0), best ? 3.4f : 2.0f); g.DrawEllipse(&sh, sx - R, sy - R, 2 * R, 2 * R);
        Pen rp(col, best ? 2.2f : 1.4f); if (SosRingDashed(tier)) rp.SetDashStyle(DashStyleDash);   // Low, including a Low winner
        g.DrawEllipse(&rp, sx - R, sy - R, 2 * R, 2 * R);
        if (best && tier == SOS_LOW) Text(g, L"Low", sx + R + 3.f, sy - 7.f, mini ? 9.f : 11.f, Color(a, 255, 210, 90), true);
    }
}
static void FindDrawHits(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, bool mini, const std::vector<int>& hits, bool btr) {
    int n = std::min(12, (int)hits.size());
    for (int k = n - 1; k >= 0; k--) {
        int i = hits[k]; double wx = 0, wz = 0;
        if (btr) { if (i < 0 || i >= (int)m->pois.size() || m->pois[i].kind != P_BTR) continue; wx = m->pois[i].x; wz = m->pois[i].z; }
        else { if (i < 0 || i >= (int)m->pts.size()) continue; wx = m->pts[i].x; wz = m->pts[i].z; }
        double u, v; ToImg(*m, wx, wz, u, v); float sx = (float)(mx + (u - u0) * sc), sy = (float)(my + (v - v0) * sc); MiniMapXY(sx, sy);
        bool best = k == 0; float R = best ? (mini ? 10.f : 14.f) : (mini ? 6.f : 9.f);
        Color col = best ? Color(255, 255, 196, 40) : Color(170, 255, 186, 70);
        if (best) { Pen glow(Color(90, 255, 180, 40), mini ? 6.f : 8.f); g.DrawEllipse(&glow, sx - R - 3, sy - R - 3, 2 * (R + 3), 2 * (R + 3)); }
        Pen sh(Color(180, 0, 0, 0), best ? 3.4f : 2.2f); g.DrawEllipse(&sh, sx - R, sy - R, 2 * R, 2 * R);
        Pen rp(col, best ? 2.2f : 1.4f); g.DrawEllipse(&rp, sx - R, sy - R, 2 * R, 2 * R);
    }
}
static void FindDrawMarks(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, bool mini) {
    if (!m) return; SosRefresh();
    if (g_sos >= 0 && g_sosMap == m->key && !g_sosHits.empty()) SosDrawMarks(g, m, mx, my, sc, u0, v0, mini);
}
static void FindDrawPanel(Graphics& g, int W, int H) {
    g_findPanel = g_findEditR = g_findClearR = RectF(); for (int i = 0; i < FC_COUNT; i++) g_findChipR[i] = RectF();
    if (!g_findOn || g_collapsed) return;
    FindRefresh();
    float pw = std::min(620.f, (float)W - 16.f), ph = 172.f;
    float barTop = (float)H - 36.f, findRight = (float)W - 10.f;
    for (auto& b : Buttons(W, H, FindMap(CurMap()))) {
        if (b.id == B_FIND) findRight = b.r.GetRight();
        if (b.r.Y > (float)HEAD && b.id != B_LOOTBYFLOOR && !(b.id >= B_FLOOR0 && b.id < B_LYSUB0)) barTop = std::min(barTop, b.r.Y);
    }
    float px = std::clamp(findRight - pw, 8.f, std::max(8.f, (float)W - pw - 8.f));
    float py = barTop - ph - 18.f; if (py < (float)HEAD + 4.f) py = (float)HEAD + 4.f;
    g_findPanel = RectF(px, py, pw, ph);
    SolidBrush bg(Color(235, 16, 18, 22)); g.FillRectangle(&bg, g_findPanel); Pen edge(Color(255, 255, 186, 70), 1.4f); g.DrawRectangle(&edge, g_findPanel);
    FontFamily ff(L"Segoe UI"); Font title(&ff, 13.f, FontStyleBold, UnitPixel), body(&ff, 12.f, FontStyleRegular, UnitPixel), chip(&ff, 11.f, FontStyleBold, UnitPixel);
    SolidBrush hi(Color(255, 255, 206, 90)), tx(Color(255, 230, 230, 232)), mute(Color(255, 170, 174, 180));
    g.DrawString(L"Find loot", -1, &title, PointF(px + 10, py + 6), &hi);
    g.DrawString(L"Ctrl+F   Esc closes", -1, &body, PointF(px + pw - 128, py + 8), &mute);
    g_findEditR = RectF(px + 10, py + 28, pw - 86, 24); g_findClearR = RectF(px + pw - 70, py + 28, 60, 24);
    SolidBrush eb(Color(255, 28, 30, 36)); g.FillRectangle(&eb, g_findEditR); Pen ep(g_findType ? Color(255, 255, 196, 70) : Color(255, 110, 114, 122), 1.2f); g.DrawRectangle(&ep, g_findEditR);
    std::wstring shown = g_findQ.empty() ? L"food, water, meds, gpu, safe..." : g_findQ + (g_findType ? L"|" : L"");
    SolidBrush et(g_findQ.empty() ? Color(255, 140, 144, 150) : Color(255, 240, 240, 242)); g.DrawString(shown.c_str(), -1, &body, RectF(g_findEditR.X + 6, g_findEditR.Y + 3, g_findEditR.Width - 10, 20), nullptr, &et);
    SolidBrush cb(Color(255, 48, 36, 16)); g.FillRectangle(&cb, g_findClearR); Pen cp(Color(255, 255, 176, 70), 1.f); g.DrawRectangle(&cp, g_findClearR);
    StringFormat cs; cs.SetAlignment(StringAlignmentCenter); cs.SetLineAlignment(StringAlignmentCenter); SolidBrush ct(Color(255, 255, 220, 140)); g.DrawString(L"Clear", -1, &chip, g_findClearR, &cs, &ct);
    Pen divider(Color(255, 65, 67, 73), 1.f); g.DrawLine(&divider, px + 10.f, py + 61.f, px + pw - 10.f, py + 61.f);
    Font soon(&ff, 22.f, FontStyleBold, UnitPixel);
    g.DrawString(L"Coming soon", -1, &soon, RectF(px + 10, py + 75, pw - 20, 34), &cs, &tx);
    g.DrawString(L"Find loot search is disabled in this version.", -1, &body, RectF(px + 10, py + 114, pw - 20, 30), &cs, &mute);
    (void)H;
}
static bool FindEdgeTarget(MapDef* m, double& wx, double& wz) {
    if (!m) return false; SosRefresh();
    bool sos = g_sos >= 0 && g_sosMap == m->key && !g_sosHits.empty();
    if (!sos) return false;
    int i = g_sosHits[0]; bool btr = g_sosBtr;
    if (btr) { if (i < 0 || i >= (int)m->pois.size()) return false; wx = m->pois[i].x; wz = m->pois[i].z; }
    else { if (i < 0 || i >= (int)m->pts.size()) return false; wx = m->pts[i].x; wz = m->pts[i].z; }
    return true;
}
static int FindSelfTest(const std::wstring& outdir) {
    QMkDirs(outdir); FILE* f = _wfopen((outdir + L"\\find_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); Log(L"find selftest %ls %ls", ok ? L"PASS" : L"FAIL", w.c_str()); };
    C(FindAliasCat(L"hungry") == FC_FOOD && FindAliasCat(L"FOOD") == FC_FOOD && FindAliasCat(L"tushonka") == FC_FOOD, L"food aliases: hungry / FOOD / tushonka");
    C(FindAliasCat(L"thirst") == FC_WATER && FindAliasCat(L"aquamari") == FC_WATER && FindAliasCat(L"hot rod") == FC_WATER, L"water aliases: thirst / aquamari / hot rod");
    C(FindAliasCat(L"salewa") == FC_MEDS && FindAliasCat(L"ai-2") == FC_MEDS && FindAliasCat(L"ledx") == FC_MEDS, L"meds aliases: salewa / ai-2 / ledx");
    C(FindAliasCat(L"heavy bleed") == FC_HBLED && FindAliasCat(L"bandage") == FC_LBLED && FindAliasCat(L"pk") == FC_PK && FindAliasCat(L"surv12") == FC_SURG, L"bleed / pk / surgery aliases");
    C(FindAliasCat(L"gpu") == FC_TECH && FindAliasCat(L"graphics card") == FC_TECH && FindAliasCat(L"bolts") == FC_TOOLS && FindAliasCat(L"zibbo") == FC_FUEL, L"tech / tools / fuel aliases");
    C(FindAliasCat(L"roler") == FC_VAL && FindAliasCat(L"bitcoin") == FC_VAL && FindAliasCat(L"bleach") == FC_CLEAN, L"valuables / cleaning aliases");
    C(FindAliasCat(L"jacket") < 0 && FindAliasCat(L"ration") < 0, L"container names stay substring searches, not category aliases");
    C(FindAliasCat(L"btr") == FC_BTR && FindAliasCat(L"BTR") == FC_BTR && FindAliasCat(L"btr stop") == FC_BTR, L"BTR aliases: btr / BTR / btr stop");
    C(FindAliasCat(L"padlock") == FC_PADLOCK && FindAliasCat(L"lockpick") == FC_PADLOCK && FindAliasCat(L"multitool") == FC_PADLOCK, L"padlock aliases: padlock / lockpick / multitool");
    LPoint ration; ration.layer = L_PROV; ration.text = L"Ration Supply Crate";
    LPoint duffle; duffle.layer = L_DUFFLE; duffle.text = L"Duffle Bag";
    LPoint jacket; jacket.layer = L_JACKET; jacket.text = L"Jacket";
    LPoint med; med.layer = L_MEDS; med.text = L"Medbag";
    LPoint pc; pc.layer = L_PC; pc.text = L"Pc Block";
    LPoint safe; safe.layer = L_SAFE; safe.text = L"Safe";
    LPoint foodLoose; foodLoose.layer = L_LOOSE; foodLoose.text = L"Loose loot"; foodLoose.type = LT_PROV;
    LPoint medLoose; medLoose.layer = L_LOOSE; medLoose.text = L"Loose loot"; medLoose.type = LT_MED;
    C(FindTier(FC_FOOD, ration) == 0 && FindTier(FC_FOOD, foodLoose) == 0 && FindTier(FC_FOOD, duffle) < 0 && FindTier(FC_FOOD, jacket) < 0, L"Food: ration crate and provision spawns only");
    C(FindTier(FC_WATER, ration) == 0 && FindTier(FC_WATER, foodLoose) == 0 && FindTier(FC_WATER, jacket) < 0 && FindTier(FC_WATER, duffle) < 0, L"Water: ration crate and drink/provision spawns only");
    C(FindTier(FC_MEDS, med) == 0 && FindTier(FC_MEDS, medLoose) == 0 && FindTier(FC_MEDS, duffle) < 0, L"Health: medbag and medical spawns only");
    C(FindAliasCat(L"health") == FC_MEDS, L"health alias maps to Meds");
    LPoint suitcase; suitcase.layer = L_OTHER; suitcase.text = L"Plastic Suitcase";
    LPoint civilian; civilian.layer = L_OTHER; civilian.text = L"Civilian Body";
    LPoint pmc; pmc.layer = L_OTHER; pmc.text = L"Pmc Body";
    LPoint ground; ground.layer = L_CACHE; ground.text = L"Ground Cache";
    LPoint barrel; barrel.layer = L_CACHE; barrel.text = L"Buried Barrel Cache";
    LPoint stash; stash.layer = L_CACHE; stash.text = L"Shturmans Stash";
    LPoint dead; dead.layer = L_DEADSCAV; dead.text = L"Dead Scav";
    LPoint drawer; drawer.layer = L_FILING; drawer.text = L"Drawer";
    LPoint toolbox; toolbox.layer = L_TOOLBOX; toolbox.text = L"Toolbox";
    LPoint crate; crate.layer = L_CRATE; crate.text = L"Wooden Crate";
    LPoint medcase; medcase.layer = L_MEDS; medcase.text = L"Medcase";
    LPoint medcrate; medcrate.layer = L_MEDS; medcrate.text = L"Medical Supply Crate";
    C(SosChanceTier(FC_FOOD, ration) == SOS_HIGH && SosChanceTier(FC_FOOD, duffle) == SOS_MED && SosChanceTier(FC_FOOD, suitcase) == SOS_MED && SosChanceTier(FC_FOOD, ground) == SOS_MED && SosChanceTier(FC_FOOD, barrel) == SOS_MED && SosChanceTier(FC_FOOD, foodLoose) == SOS_MED && SosChanceTier(FC_FOOD, jacket) == SOS_LOW && SosChanceTier(FC_FOOD, dead) == SOS_LOW && SosChanceTier(FC_FOOD, pmc) == SOS_LOW && SosChanceTier(FC_FOOD, stash) < 0, L"SOS Food tiers: ration High, duffle/suitcase/caches Medium, jacket/dead scav/pmc Low, Shturman excluded");
    C(SosChanceTier(FC_WATER, ration) == SOS_HIGH && SosChanceTier(FC_WATER, suitcase) == SOS_MED && SosChanceTier(FC_WATER, foodLoose) == SOS_MED && SosChanceTier(FC_WATER, duffle) == SOS_LOW && SosChanceTier(FC_WATER, ground) == SOS_LOW && SosChanceTier(FC_WATER, barrel) == SOS_LOW && SosChanceTier(FC_WATER, jacket) == SOS_LOW && SosChanceTier(FC_WATER, pmc) < 0 && SosChanceTier(FC_WATER, stash) < 0, L"SOS Water tiers: ration High, suitcase/loose Medium, duffle/caches Low, Pmc Body and Shturman excluded");
    C(SosChanceTier(FC_MEDS, med) == SOS_HIGH && SosChanceTier(FC_MEDS, medcase) == SOS_HIGH && SosChanceTier(FC_MEDS, medcrate) == SOS_HIGH && SosChanceTier(FC_MEDS, medLoose) == SOS_MED && SosChanceTier(FC_MEDS, duffle) == SOS_LOW && SosChanceTier(FC_MEDS, ground) == SOS_LOW && SosChanceTier(FC_MEDS, barrel) == SOS_LOW && SosChanceTier(FC_MEDS, stash) == SOS_LOW && SosChanceTier(FC_MEDS, suitcase) < 0 && SosChanceTier(FC_MEDS, dead) < 0 && SosChanceTier(FC_MEDS, pmc) < 0 && SosChanceTier(FC_MEDS, jacket) < 0, L"SOS Health tiers: med containers High, loose medical Medium, duffle/caches/Shturman Low, suitcase/dead scav/pmc/jacket excluded");
    C(SosChanceTier(FC_FOOD, drawer) < 0 && SosChanceTier(FC_WATER, toolbox) < 0 && SosChanceTier(FC_MEDS, safe) < 0 && SosChanceTier(FC_FOOD, crate) < 0 && SosChanceTier(FC_FOOD, pc) < 0, L"SOS excludes Drawer, Toolbox, Safe, Wooden Crate, and PC Block");
    C(fabs(SosScore(100, false, SOS_HIGH) - 110.0) < 1e-9 && fabs(SosScore(40, false, SOS_LOW) - 125.0) < 1e-9 && SosScore(100, false, SOS_HIGH) < SosScore(40, false, SOS_LOW), L"SOS score: High 100 m (110) beats Low 40 m (125)");
    C(fabs(SosScore(25, false, SOS_LOW) - 87.5) < 1e-9 && SosScore(25, false, SOS_LOW) < SosScore(100, false, SOS_HIGH), L"SOS score: Low 25 m (87.5) beats High 100 m (110)");
    C(fabs(SosScore(100, true, SOS_HIGH) - 145.0) < 1e-9 && SosScore(80, false, SOS_HIGH) < SosScore(100, true, SOS_HIGH) && SosScore(50, true, SOS_HIGH) < SosScore(100, false, SOS_HIGH), L"SOS score: 35 m floor penalty is additive, not a hard same-floor lock");
    g_sos = -1; C(SosHoverSuffix(ration).empty(), L"SOS hover suffix stays empty while SOS is off");
    g_sos = FC_FOOD; C(SosHoverSuffix(ration) == L" (High food)" && SosHoverSuffix(duffle) == L" (Medium food)" && SosHoverSuffix(jacket) == L" (Low food)", L"SOS Food hover shows High / Medium / Low");
    g_sos = FC_WATER; C(SosHoverSuffix(duffle) == L" (Low water)", L"SOS Water hover: Duffle Bag (Low water)");
    g_sos = FC_MEDS; C(SosHoverSuffix(ground) == L" (Low health)", L"SOS Health hover: Ground Cache (Low health)");
    g_sos = -1; SosSet(FC_FOOD); C(g_sos == FC_FOOD, L"SOS Food activates"); SosSet(FC_FOOD); C(g_sos < 0, L"SOS Food toggles off");
    SosSet(FC_WATER); C(g_sos == FC_WATER, L"SOS Water activates"); SosSet(FC_MEDS); C(g_sos == FC_MEDS, L"SOS Health replaces Water");
    SosClear(); C(g_sos < 0 && g_sosHits.empty(), L"SOS Clear turns the emergency track off");
    { MapDef* c = FindMap(L"customs"); if (c) { std::wstring old = g_manual; g_manual = c->key;
        SosSet(FC_FOOD); C(g_sos == FC_FOOD && !g_sosHits.empty(), L"SOS Food finds a Customs match");
        if (!g_sosHits.empty()) { auto& p = c->pts[g_sosHits[0]]; C(SosChanceTier(FC_FOOD, p) >= 0, L"SOS Food primary hit is a Food chance-tier source"); }
        bool foodBad = false; for (int i : g_sosHits) if (SosChanceTier(FC_FOOD, c->pts[i]) < 0) foodBad = true;
        C(!foodBad, L"SOS Food hits stay on Food chance-tier sources");
        SosSet(FC_WATER); C(g_sos == FC_WATER && !g_sosHits.empty(), L"SOS Water finds a Customs match");
        if (!g_sosHits.empty()) { auto& p = c->pts[g_sosHits[0]]; C(SosChanceTier(FC_WATER, p) >= 0, L"SOS Water primary hit is a Water chance-tier source"); }
        bool waterBad = false; for (int i : g_sosHits) if (SosChanceTier(FC_WATER, c->pts[i]) < 0) waterBad = true;
        C(!waterBad, L"SOS Water hits stay on Water chance-tier sources");
        SosSet(FC_MEDS); C(g_sos == FC_MEDS && !g_sosHits.empty(), L"SOS Health finds a Customs match");
        if (!g_sosHits.empty()) { auto& p = c->pts[g_sosHits[0]]; C(SosChanceTier(FC_MEDS, p) >= 0, L"SOS Health primary hit is a Health chance-tier source"); }
        bool noisy = false; for (int i : g_sosHits) if (SosChanceTier(FC_MEDS, c->pts[i]) < 0) noisy = true;
        C(!noisy, L"SOS Health hits stay on Health chance-tier sources");
        SosClear(); g_manual = old; } }
    C(FindTier(FC_TECH, pc) == 0 && FindTier(FC_VAL, safe) == 0, L"Tech matches PC Block; Valuables matches Safe");
    C(FindHas(Lower(L"Ration Supply Crate"), L"ration") && FindHas(Lower(L"Dead Scav"), L"dead scav"), L"container-name substring matching");
    { float ex = 0, ey = 0, ux = 0, uy = 0; bool ok = EdgeGlowPlace(0, 200, 200, 180, -120, ex, ey, ux, uy);
      C(ok && fabsf(atan2f(ey - 100, ex - 100) - atan2f(-220, 80)) < 0.002f, L"Find/SOS edge indicator follows the exact bearing"); }
    C(!SosRingDashed(SOS_HIGH) && !SosRingDashed(SOS_MED) && SosRingDashed(SOS_LOW), L"SOS rings: High and Medium solid, Low dashed");
    C(SosChanceTier(FC_FOOD, ground) == SOS_MED && !SosRingDashed(SosChanceTier(FC_FOOD, ground)), L"Ground Cache in Food mode is Medium and draws a solid ring");
    C(SosRingDashed(SOS_LOW), L"a Low-tier SOS winner uses a dashed ring");
    { MapDef* ic = FindMap(L"interchange"); if (!ic) ic = FindMap(L"customs"); if (ic) { std::wstring old = g_manual; g_manual = ic->key; bool oldL = g_lootByFloor;
        SosSet(FC_FOOD); C((int)g_sosHits.size() > 12 && SosDrawnCount(ic) <= 12, L"SOS draws at most the 12 best-scoring rings");
        MapDef* flm = FindMap(L"customs"); if (flm && !flm->floors.empty()) { g_manual = flm->key; int other = 0;
            SetFloor(flm, other, L"self test"); g_lootByFloor = true; SosSet(FC_FOOD); if (g_sos != FC_FOOD) SosSet(FC_FOOD);
            bool hid = true; int cap = std::min(12, (int)g_sosHits.size());
            for (int k = 0; k < cap; k++) { bool fade = false; auto& p = flm->pts[g_sosHits[k]]; if (p.fl != CurFloor(flm) && SosFloorFade(flm, p, fade)) hid = false; }
            C(hid && SosDrawnCount(flm) <= 12, L"loot-by-floor hides SOS rings on other floors");
            g_lootByFloor = false; bool faded = false; LPoint off; off.fl = -1; if (CurFloor(flm) == -1) off.fl = 0; SosFloorFade(flm, off, faded); C(faded, L"with loot-by-floor off, other-floor SOS rings fade");
            SetFloor(flm, -1, L"self test");
        }
        g_lootByFloor = oldL; SosClear(); g_manual = old; } }
    {   // Find loot is coming soon: every entry point opens the same panel and no search runs
        bool oldOn = g_findOn, oldType = g_findType, oldCol = g_collapsed, oldHelp = g_helpOn, oldMini = g_mini;
        int oldMenu = g_menu, oldSos = g_sos, oldHover = g_hover;
        std::wstring oldManual = g_manual, oldQ = g_findQ;
        MapDef* c = FindMap(L"customs"); if (!c && !g_maps.empty()) c = &g_maps[0];
        if (c) g_manual = c->key;
        g_collapsed = false; g_helpOn = false; g_menu = 0; g_hover = 0; g_sos = -1;
        auto beforePins = g_pins.size(); auto beforePings = g_mp.pings.size();
        auto empty = [&]() { return g_findHits.empty() && g_findCat == -1 && g_findStatus.empty() && !g_findBtr; };
        FindOpen(false);
        OnButton(B_FIND);
        C(g_findOn && g_findType && empty(), L"Find button opens the coming-soon panel without results");
        Bitmap full(1100, 650, PixelFormat32bppARGB);
        Render(full, 1100, 650, c, {});
        bool noChips = true;
        for (int i = 0; i < FC_COUNT; i++) if (g_findChipR[i].Width != 0 || g_findChipR[i].Height != 0) noChips = false;
        C(noChips && g_findEditR.Width > 0 && g_findClearR.Width > 0, L"Find panel keeps the search box and removes all category buttons");
        C(SavePng(full, outdir + L"\\findloot_coming_soon_full.png"), L"Find loot coming-soon preview saved");
        {
            FILE* rect = _wfopen((outdir + L"\\findloot_panel.txt").c_str(), L"w");
            if (rect) { fprintf(rect, "%.2f %.2f %.2f %.2f\n", g_findPanel.X, g_findPanel.Y, g_findPanel.Width, g_findPanel.Height); fclose(rect); }
        }
        auto bottom = [&](Bitmap& bmp, std::vector<ARGB>& out) {
            out.clear();
            for (int y = (int)ceil(g_findPanel.Y + 56); y < (int)floor(g_findPanel.GetBottom() - 1); y++)
                for (int x = (int)ceil(g_findPanel.X + 2); x < (int)floor(g_findPanel.GetRight() - 2); x++) {
                    Color col; bmp.GetPixel(x, y, &col); out.push_back(col.GetValue());
                }
        };
        std::vector<ARGB> initial, after; bottom(full, initial);
        for (wchar_t ch : std::wstring(L"food")) FindChar(ch);
        bool enter = FindKeyInput(VK_RETURN, false);
        FindChar(L'\r');
        C(g_findQ == L"food" && enter && empty(), L"typing and Enter in Find do not run a search");
        bool queries = true;
        for (const wchar_t* q : {L"food", L"water", L"meds", L"gpu", L"BTR", L"padlock", L"safe", L"", L"%%%"}) {
            FindSetQuery(q); FindRefresh(); queries = queries && empty();
        }
        C(queries, L"Find queries and former category names produce no results");
        bool clicks = true;
        for (int yy = 60; yy < 170; yy += 12) for (int xx = 12; xx < (int)g_findPanel.Width - 10; xx += 40) {
            clicks = FindClick((int)g_findPanel.X + xx, (int)g_findPanel.Y + yy) && clicks && empty();
        }
        C(clicks && g_findQ == L"%%%", L"clicking below the Find search box does not select categories or run actions");

        bool markers = true;
        if (c) {
            Bitmap a(1100, 650, PixelFormat32bppARGB), b(1100, 650, PixelFormat32bppARGB);
            { Graphics ga(&a); ga.Clear(Color(0, 0, 0, 0)); }
            FindOpen(false);
            { Graphics ga(&a); FindDrawMarks(ga, c, 0, 30, 1.0, 0, 0, false); }
            FindOpen(true);
            g_findMap = c->key; g_findHits.assign(1, 0);   // simulate a leftover result
            { Graphics gb(&b); gb.Clear(Color(0, 0, 0, 0)); FindDrawMarks(gb, c, 0, 30, 1.0, 0, 0, false); }
            double wx = 0, wz = 0;
            markers = !FindEdgeTarget(c, wx, wz);
            Bitmap mb(300, 300, PixelFormat32bppARGB);
            { Graphics gm(&mb); gm.Clear(Color(0, 0, 0, 0)); FindDrawMarks(gm, c, 0, 0, 1.0, 0, 0, true); }
            for (int y = 0; y < 300 && markers; y += 3) for (int x = 0; x < 300; x += 3) {
                Color ca, cb, cm; a.GetPixel(x, y, &ca); b.GetPixel(x, y, &cb); mb.GetPixel(x, y, &cm);
                if (ca.GetValue() != cb.GetValue() || cm.GetA() != 0) { markers = false; break; }
            }
            FindRefresh();
        }
        C(markers, L"Find creates no map markers or edge indicators, even with leftover results");

        FindClick((int)(g_findClearR.X + 5), (int)(g_findClearR.Y + 5));
        C(g_findQ.empty() && empty(), L"Clear resets the Find search box without enabling search");
        OnButton(B_FIND);
        C(!g_findOn && empty(), L"Find button closes the panel");
        FindKeyInput('F', true);
        Bitmap shortcut(1100, 650, PixelFormat32bppARGB); Render(shortcut, 1100, 650, c, {}); bottom(shortcut, after);
        C(g_findOn && empty() && initial == after, L"Ctrl+F opens the same coming-soon Find panel");
        FindKeyInput(VK_ESCAPE, false);
        C(!g_findOn && empty(), L"Esc closes the coming-soon Find panel");
        C(g_pins.size() == beforePins && g_mp.pings.size() == beforePings && g_sos == -1, L"disabled Find creates no pins or pings and does not activate SOS");
        if (c) {
            SosSet(FC_FOOD); FindOpen(true); FindRefresh();
            double wx = 0, wz = 0;
            C(g_sos == FC_FOOD && (g_sosHits.empty() || FindEdgeTarget(c, wx, wz)), L"SOS remains available while Find is disabled");
            FindOpen(false); SosClear();
        }
        g_manual = oldManual; g_collapsed = oldCol; g_helpOn = oldHelp; g_mini = oldMini; g_menu = oldMenu; g_sos = oldSos; g_hover = oldHover;
        g_findOn = oldOn; g_findType = oldType; g_findQ = oldQ; FindRefresh();
        if (oldSos >= 0) SosRefresh();
    }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); }
    fails += EdgeIndicatorSelfTest(outdir);
    fails += StorageSelfTest(outdir);
    return fails ? 1 : 0;
}
