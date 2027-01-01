
// ================================================================ v0.6.1 multiplayer
// Transport: MQTT 3.1.1 over secure WebSocket (WinHTTP; TLS by Windows) to a free public broker
// (E = broker.emqx.io:8084, H = broker.hivemq.com:8884, or [share] relay_url). Nothing is sent until you join a room.
// Room code -> SHA-256 topic (unguessable) + PBKDF2 key; every payload is AES-256-GCM encrypted. The broker only sees noise.
typedef std::vector<unsigned char> NBytes;
static std::string NHex(const unsigned char* d, size_t n) { static const char* H = "0123456789abcdef"; std::string s; for (size_t i = 0; i < n; i++) { s += H[d[i] >> 4]; s += H[d[i] & 15]; } return s; }
static bool NSha256(const void* d, size_t n, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr; bool ok = false;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) {
        if (BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0) == 0) { ok = BCryptHashData(h, (PUCHAR)d, (ULONG)n, 0) == 0 && BCryptFinishHash(h, out, 32, 0) == 0; BCryptDestroyHash(h); }
        BCryptCloseAlgorithmProvider(a, 0); }
    return ok; }
static bool NPbkdf2(const std::string& pw, const std::string& salt, unsigned iters, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE a = nullptr; if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0) return false;
    bool ok = BCryptDeriveKeyPBKDF2(a, (PUCHAR)pw.data(), (ULONG)pw.size(), (PUCHAR)salt.data(), (ULONG)salt.size(), iters, out, 32, 0) == 0; BCryptCloseAlgorithmProvider(a, 0); return ok; }
static void NRandom(void* p, size_t n) { BCryptGenRandom(nullptr, (PUCHAR)p, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG); }
struct NKey { BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_KEY_HANDLE key = nullptr; bool ok = false;
    bool Init(const unsigned char raw[32]) { Free();
        if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0) return false;
        if (BCryptSetProperty(alg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0) != 0) return false;
        ok = BCryptGenerateSymmetricKey(alg, &key, nullptr, 0, (PUCHAR)raw, 32, 0) == 0; return ok; }
    void Free() { if (key) BCryptDestroyKey(key); if (alg) BCryptCloseAlgorithmProvider(alg, 0); key = nullptr; alg = nullptr; ok = false; }
    // sealed = 0x01 | nonce(12) | ciphertext | tag(16); aad = topic suffix so a message cannot be replayed into another channel type
    NBytes Seal(const std::string& pt, const std::string& aad) { NBytes o(1 + 12 + pt.size() + 16); o[0] = 1; NRandom(&o[1], 12);
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO ai; BCRYPT_INIT_AUTH_MODE_INFO(ai); ai.pbNonce = &o[1]; ai.cbNonce = 12; ai.pbTag = &o[13 + pt.size()]; ai.cbTag = 16;
        ai.pbAuthData = (PUCHAR)aad.data(); ai.cbAuthData = (ULONG)aad.size(); ULONG got = 0;
        if (!ok || BCryptEncrypt(key, (PUCHAR)pt.data(), (ULONG)pt.size(), &ai, nullptr, 0, pt.empty() ? nullptr : &o[13], (ULONG)pt.size(), &got, 0) != 0) return {}; return o; }
    bool Open(const NBytes& s, const std::string& aad, std::string& pt) { if (!ok || s.size() < 29 || s[0] != 1) return false; size_t n = s.size() - 29; pt.assign(n, '\0');
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO ai; BCRYPT_INIT_AUTH_MODE_INFO(ai); ai.pbNonce = (PUCHAR)&s[1]; ai.cbNonce = 12; ai.pbTag = (PUCHAR)&s[13 + n]; ai.cbTag = 16;
        ai.pbAuthData = (PUCHAR)aad.data(); ai.cbAuthData = (ULONG)aad.size(); ULONG got = 0;
        return BCryptDecrypt(key, n ? (PUCHAR)&s[13] : nullptr, (ULONG)n, &ai, nullptr, 0, n ? (PUCHAR)&pt[0] : nullptr, (ULONG)n, &got, 0) == 0; } };

// ---- room codes: "E-ABCD-EFGH-JKMN" (broker letter + 12 chars from a 32-letter alphabet without 0 O 1 I = 60 bits)
static const char* NALPHA = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
struct NRoom { std::wstring code, pretty, roomId; char broker = 'E'; std::string topic; NKey key; bool ok = false; };
static std::wstring RoomNewCode(char broker) { unsigned char r[12]; NRandom(r, 12); std::wstring c(1, (wchar_t)broker); for (int i = 0; i < 12; i++) c += (wchar_t)NALPHA[r[i] & 31]; return c; }
static std::wstring RoomPretty(const std::wstring& n) { return n.size() == 13 ? n.substr(0, 1) + L"-" + n.substr(1, 4) + L"-" + n.substr(5, 4) + L"-" + n.substr(9, 4) : n; }
static bool RoomNormalize(const std::wstring& raw, std::wstring& norm, std::wstring& err) {
    norm.clear(); for (wchar_t c : raw) { if (c == L'-' || c == L' ' || c == L'\t') continue; wchar_t u = towupper(c); if (u == L'O') u = L'0'; norm += u; }
    if (norm.size() != 13) { err = L"A room code has 13 letters/digits, like E-ABCD-EFGH-JKMN."; return false; }
    if (norm[0] != L'E' && norm[0] != L'H') { err = L"The room code must start with E or H."; return false; }
    for (size_t i = 1; i < 13; i++) if (!strchr(NALPHA, (char)norm[i]) || norm[i] > 127) { err = std::wstring(L"The room code has a character that is never used: '") + norm[i] + L"'."; return false; }
    return true; }
static bool RoomOpen(const std::wstring& raw, NRoom& r, std::wstring& err) {
    std::wstring n; if (!RoomNormalize(raw, n, err)) return false; std::string a = QU8(n); unsigned char h[32], k[32];
    std::string t = "mmq-topic-v1|" + a; NSha256(t.data(), t.size(), h); r.topic = "mmq1/" + NHex(h, 16);
    std::string ri = "mmq-room-v1|" + a; NSha256(ri.data(), ri.size(), h); r.roomId = QW(NHex(h, 6));
    if (!NPbkdf2(a, "mmq-key-v1", 100000, k) || !r.key.Init(k)) { err = L"Windows crypto (BCrypt) failed."; return false; }
    SecureZeroMemory(k, 32); r.code = n; r.pretty = RoomPretty(n); r.broker = (char)n[0]; r.ok = true; return true; }

// ---- MQTT 3.1.1 packets (QoS 0 only)
static void MqLen(NBytes& b, size_t n) { do { unsigned char c = n % 128; n /= 128; if (n) c |= 128; b.push_back(c); } while (n); }
static void MqStr(NBytes& b, const std::string& s) { b.push_back((unsigned char)(s.size() >> 8)); b.push_back((unsigned char)(s.size() & 255)); b.insert(b.end(), s.begin(), s.end()); }
static NBytes MqPack(unsigned char hdr, const NBytes& body) { NBytes p; p.push_back(hdr); MqLen(p, body.size()); p.insert(p.end(), body.begin(), body.end()); return p; }
static NBytes MqConnect(const std::string& cid, int keepAlive) { NBytes b; MqStr(b, "MQTT"); b.push_back(4); b.push_back(2); b.push_back((unsigned char)(keepAlive >> 8)); b.push_back((unsigned char)keepAlive); MqStr(b, cid); return MqPack(0x10, b); }
static NBytes MqSubscribe(const std::string& topic, int pid) { NBytes b; b.push_back((unsigned char)(pid >> 8)); b.push_back((unsigned char)pid); MqStr(b, topic); b.push_back(0); return MqPack(0x82, b); }
static NBytes MqPublish(const std::string& topic, const NBytes& payload) { NBytes b; MqStr(b, topic); b.insert(b.end(), payload.begin(), payload.end()); return MqPack(0x30, b); }
static bool MqTake(NBytes& buf, unsigned char& hdr, NBytes& body) {   // one complete packet from the stream buffer
    if (buf.size() < 2) return false; size_t n = 0, mul = 1, i = 1;
    for (;; i++) { if (i >= buf.size() || i > 4) return false; n += (buf[i] & 127) * mul; mul *= 128; if (!(buf[i] & 128)) break; }
    if (buf.size() < i + 1 + n) return false; hdr = buf[0]; body.assign(buf.begin() + i + 1, buf.begin() + i + 1 + n); buf.erase(buf.begin(), buf.begin() + i + 1 + n); return true; }
static bool MqParsePublish(unsigned char hdr, const NBytes& body, std::string& topic, NBytes& payload) {
    if ((hdr & 0xF0) != 0x30 || body.size() < 2) return false; size_t tl = (body[0] << 8) | body[1]; if (body.size() < 2 + tl) return false;
    topic.assign(body.begin() + 2, body.begin() + 2 + tl); size_t p = 2 + tl; if ((hdr & 6) != 0) p += 2; if (p > body.size()) return false; payload.assign(body.begin() + p, body.end()); return true; }

// ---- connection: one receive thread (connect, read, reconnect with backoff) + one send thread (queue, keepalive ping)
struct NetConn {
    std::wstring host, path; INTERNET_PORT port = 443; std::string clientId, sub;
    HINTERNET hS = nullptr, hC = nullptr, hW = nullptr; CRITICAL_SECTION cs; HANDLE thR = nullptr, thS = nullptr, evOut = nullptr, evStop = nullptr;
    std::vector<NBytes> out; std::vector<std::pair<std::string, NBytes>> in; volatile LONG state = 0, stop = 0;   // state: 0 off, 1 connecting, 2 online, 3 waiting to retry
    HWND notify = nullptr; UINT msgIn = 0, msgState = 0; std::wstring lastErr; int fails = 0; ULONGLONG lastRx = 0, lastPing = 0, onlineSince = 0; long sent = 0, recvd = 0, dropped = 0;
    NetConn() { InitializeCriticalSection(&cs); evOut = CreateEventW(nullptr, FALSE, FALSE, nullptr); evStop = CreateEventW(nullptr, TRUE, FALSE, nullptr); }
    ~NetConn() { Stop(); DeleteCriticalSection(&cs); CloseHandle(evOut); CloseHandle(evStop); }
    void SetState(LONG s, const std::wstring& err = L"") { EnterCriticalSection(&cs); if (!err.empty()) lastErr = err; LeaveCriticalSection(&cs); InterlockedExchange(&state, s); if (notify) PostMessageW(notify, msgState, 0, 0); }
    void CloseWs() { EnterCriticalSection(&cs); HINTERNET w = hW, c = hC, s = hS; hW = hC = hS = nullptr; LeaveCriticalSection(&cs); if (w) WinHttpCloseHandle(w); if (c) WinHttpCloseHandle(c); if (s) WinHttpCloseHandle(s); }
    bool SendRaw(const NBytes& p) { EnterCriticalSection(&cs); HINTERNET w = hW; DWORD e = w ? WinHttpWebSocketSend(w, WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE, (PVOID)p.data(), (DWORD)p.size()) : ERROR_INVALID_HANDLE; LeaveCriticalSection(&cs);
        if (e == 0) InterlockedIncrement(&sent); return e == 0; }
    std::wstring Err(const wchar_t* what) { wchar_t b[160]; swprintf(b, 160, L"%ls failed (error %lu)", what, GetLastError()); return b; }
    bool Open(std::wstring& err) {
        hS = WinHttpOpen(L"MiniMapQuest/" MMQ_VER, 4 /*WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY*/, nullptr, nullptr, 0); if (!hS) hS = WinHttpOpen(L"MiniMapQuest/" MMQ_VER, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
        if (!hS) { err = Err(L"WinHttpOpen"); return false; } WinHttpSetTimeouts(hS, 10000, 10000, 10000, 75000);
        hC = WinHttpConnect(hS, host.c_str(), port, 0); if (!hC) { err = Err(L"WinHttpConnect"); return false; }
        HINTERNET hR = WinHttpOpenRequest(hC, L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE); if (!hR) { err = Err(L"WinHttpOpenRequest"); return false; }
        bool ok = WinHttpSetOption(hR, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) && WinHttpSendRequest(hR, L"Sec-WebSocket-Protocol: mqtt\r\n", (DWORD)-1, nullptr, 0, 0, 0) && WinHttpReceiveResponse(hR, nullptr);
        if (!ok) { err = Err((L"TLS / WebSocket handshake with " + host).c_str()); WinHttpCloseHandle(hR); return false; }
        DWORD code = 0, len = sizeof code; WinHttpQueryHeaders(hR, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &len, nullptr);
        if (code != 101) { err = L"broker answered HTTP " + std::to_wstring(code) + L" instead of a WebSocket"; WinHttpCloseHandle(hR); return false; }
        HINTERNET w = WinHttpWebSocketCompleteUpgrade(hR, 0); WinHttpCloseHandle(hR); if (!w) { err = Err(L"WebSocket upgrade"); return false; }
        EnterCriticalSection(&cs); hW = w; LeaveCriticalSection(&cs); return true; }
    void RecvLoop() {
        static const int BACK[5] = {5, 10, 30, 60, 60};
        while (!stop) {
            SetState(1); std::wstring err; bool online = false;
            if (Open(err)) {
                lastRx = GetTickCount64(); SendRaw(MqConnect(clientId, 60)); NBytes buf, body; std::vector<unsigned char> rb(65536);
                for (;;) { DWORD got = 0; WINHTTP_WEB_SOCKET_BUFFER_TYPE bt; HINTERNET w; EnterCriticalSection(&cs); w = hW; LeaveCriticalSection(&cs); if (!w || stop) break;
                    DWORD e = WinHttpWebSocketReceive(w, rb.data(), (DWORD)rb.size(), &got, &bt); if (e != 0) { if (!stop) { wchar_t b[96]; swprintf(b, 96, L"connection lost (error %lu)", e); err = b; } break; }
                    if (bt == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) { err = L"broker closed the connection"; break; }
                    lastRx = GetTickCount64(); buf.insert(buf.end(), rb.begin(), rb.begin() + got); unsigned char hdr;
                    if (buf.size() > 4 * 1024 * 1024) { err = L"stream too large"; break; }
                    while (MqTake(buf, hdr, body)) {
                        if ((hdr & 0xF0) == 0x20) { if (body.size() >= 2 && body[1] == 0) { online = true; fails = 0; onlineSince = GetTickCount64(); SendRaw(MqSubscribe(sub, 1)); SetState(2, L""); SetEvent(evOut); }
                            else { err = L"broker refused the connection (code " + std::to_wstring(body.size() >= 2 ? body[1] : -1) + L")"; goto done; } }
                        else if ((hdr & 0xF0) == 0x30) { std::string t; NBytes p; if (MqParsePublish(hdr, body, t, p)) { EnterCriticalSection(&cs); if (in.size() < 2000) in.emplace_back(t, p); else dropped++; LeaveCriticalSection(&cs); InterlockedIncrement(&recvd); if (notify) PostMessageW(notify, msgIn, 0, 0); } } } }
            }
        done:
            CloseWs(); if (stop) break; if (!online) fails++; int wait = BACK[std::min(fails, 4)]; if (err.empty()) err = L"disconnected";
            SetState(3, err + L" - retrying in " + std::to_wstring(wait) + L" s"); if (WaitForSingleObject(evStop, wait * 1000) == WAIT_OBJECT_0) break; }
        SetState(0); }
    void SendLoop() {
        while (!stop) { HANDLE hs[2] = {evStop, evOut}; DWORD r = WaitForMultipleObjects(2, hs, FALSE, 5000); if (r == WAIT_OBJECT_0 || stop) break;
            if (state != 2) continue; ULONGLONG now = GetTickCount64();
            if (now - lastRx > 100000) { CloseWs(); continue; }   // no answer to two pings: reconnect
            if (now - lastPing > 30000) { lastPing = now; NBytes p = {0xC0, 0x00}; SendRaw(p); }
            for (;;) { NBytes p; EnterCriticalSection(&cs); if (!out.empty()) { p = std::move(out.front()); out.erase(out.begin()); } LeaveCriticalSection(&cs); if (p.empty()) break;
                if (!SendRaw(p)) { EnterCriticalSection(&cs); out.insert(out.begin(), p); LeaveCriticalSection(&cs); CloseWs(); break; }
                if (WaitForSingleObject(evStop, 60) == WAIT_OBJECT_0) break; } } }   // pacing: at most ~15 messages / s
    static DWORD WINAPI RThr(LPVOID p) { ((NetConn*)p)->RecvLoop(); return 0; }
    static DWORD WINAPI SThr(LPVOID p) { ((NetConn*)p)->SendLoop(); return 0; }
    void Start() { stop = 0; ResetEvent(evStop); fails = 0; thR = CreateThread(nullptr, 0, RThr, this, 0, nullptr); thS = CreateThread(nullptr, 0, SThr, this, 0, nullptr); }
    void Stop() { if (!thR && !thS) return; InterlockedExchange(&stop, 1); SetEvent(evStop);
        if (state == 2) { NBytes d = {0xE0, 0x00}; SendRaw(d); }
        CloseWs(); for (HANDLE* t : {&thR, &thS}) if (*t) { WaitForSingleObject(*t, 5000); CloseHandle(*t); *t = nullptr; } state = 0; }
    void Publish(const std::string& topic, const NBytes& payload, bool lowPriority) {   // queued; low priority (positions) are dropped first when the queue is long
        EnterCriticalSection(&cs); if (out.size() >= 400) { dropped++; if (lowPriority) { LeaveCriticalSection(&cs); return; } out.erase(out.begin()); }
        out.push_back(MqPublish(topic, payload)); LeaveCriticalSection(&cs); SetEvent(evOut); }
    bool Take(std::vector<std::pair<std::string, NBytes>>& v) { EnterCriticalSection(&cs); v.swap(in); in.clear(); LeaveCriticalSection(&cs); return !v.empty(); }
    std::wstring LastErr() { EnterCriticalSection(&cs); std::wstring e = lastErr; LeaveCriticalSection(&cs); return e; }
};
static void BrokerFor(char letter, const std::wstring& relayUrl, std::wstring& host, INTERNET_PORT& port, std::wstring& path) {
    if (!relayUrl.empty()) {   // wss://host:port/path
        std::wstring u = relayUrl; if (u.rfind(L"wss://", 0) == 0) u = u.substr(6); size_t sl = u.find(L'/'); path = sl == std::wstring::npos ? L"/mqtt" : u.substr(sl); u = u.substr(0, sl);
        size_t co = u.find(L':'); host = u.substr(0, co); port = co == std::wstring::npos ? 443 : (INTERNET_PORT)_wtoi(u.substr(co + 1).c_str()); return; }
    if (letter == 'H') { host = L"broker.hivemq.com"; port = 8884; path = L"/mqtt"; } else { host = L"broker.emqx.io"; port = 8084; path = L"/mqtt"; } }

// ---- room protocol (one JSON object per message, encrypted). Channels: <topic>/p = presence, positions, traces, pings; <topic>/t = team map layer
static long long NowMs() { FILETIME ft; GetSystemTimeAsFileTime(&ft); ULARGE_INTEGER u; u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime; return (long long)((u.QuadPart - 116444736000000000ULL) / 10000ULL); }
static const Color MPCOL[8] = {Color(255, 80, 200, 255), Color(255, 255, 120, 200), Color(255, 140, 255, 110), Color(255, 255, 190, 60), Color(255, 190, 140, 255), Color(255, 90, 255, 220), Color(255, 255, 110, 90), Color(255, 230, 230, 230)};
struct MpPeer { std::wstring id, name, ver, map, raid; int col = 0; double x = 0, y = 0, z = 0, fx = 0, fz = 1; bool hasPos = false; ULONGLONG seen = 0, posSeen = 0; long long posT = 0; long seq = -1;
    std::map<std::wstring, std::vector<TPt>> trace; };
struct MpPing { std::wstring from, name, map, label; int col = 0; double x = 0, y = 0, z = 0; ULONGLONG until = 0; };
static double JN(const JV& o, const char* k, double d = 0) { const JV* v = o.get(k); return v && v->t == JV::NUM ? v->n : d; }
static std::string JCompact(const JV& o) { std::string s, c; JWrite(o, s, 0); for (size_t i = 0; i < s.size(); i++) { if (s[i] == '\n') { while (i + 1 < s.size() && s[i + 1] == ' ') i++; continue; } c += s[i]; } return c; }
struct MpClient {
    NRoom room; NetConn* nc = nullptr; std::wstring myId, myName; int myCol = 0; long seq = 0; bool joined = false;
    std::map<std::wstring, MpPeer> peers; std::vector<MpPing> pings; ULONGLONG lastHello = 0, joinedAt = 0; long bad = 0, got = 0;
    std::function<std::wstring()> curMap, curRaid; std::function<std::vector<TPt>(const std::wstring&)> myTrace;
    std::function<void(MpClient&, const std::wstring& from, const JV& msg)> onTeam; std::function<void(MpClient&, const std::wstring& peerId)> onPeerNew;
    std::wstring tag = L"mp";   // log prefix (self test runs two clients)
    bool sendRoute = true;   // v0.6.2: off = receive only (tray > Multiplayer > Send my position)
    bool Join(const std::wstring& code, const std::wstring& name, const std::wstring& relayUrl, HWND notify, UINT msgIn, UINT msgState, std::wstring& err) {
        Leave(); NRoom r; if (!RoomOpen(code, r, err)) return false; room.key.Free(); room = r; r.key = NKey();   // key handles now owned by room
        myName = name.empty() ? L"player" : name.substr(0, 24); nc = new NetConn(); BrokerFor(room.broker, relayUrl, nc->host, nc->port, nc->path);
        unsigned char rnd[6]; NRandom(rnd, 6); nc->clientId = "mmq-" + NHex(rnd, 6); nc->sub = room.topic + "/#"; nc->notify = notify; nc->msgIn = msgIn; nc->msgState = msgState;
        nc->Start(); joined = true; joinedAt = GetTickCount64(); peers.clear(); pings.clear(); seq = 0;
        Log(L"%ls: joining room %ls (id %ls) on %ls:%u as \"%ls\"", tag.c_str(), room.pretty.c_str(), room.roomId.c_str(), nc->host.c_str(), (unsigned)nc->port, myName.c_str());
        SendHello(false); return true; }
    void Leave() { if (!nc) { joined = false; return; }
        if (joined && nc->state == 2) { JV o = JV::Obj(); o.set("type", JV::Str("bye")); Send(o, "p", false); ULONGLONG t0 = GetTickCount64(); for (;;) { EnterCriticalSection(&nc->cs); bool empty = nc->out.empty(); LeaveCriticalSection(&nc->cs); if (empty || GetTickCount64() - t0 > 800) break; Sleep(30); } Sleep(150); }
        nc->Stop(); delete nc; nc = nullptr; joined = false; peers.clear(); pings.clear(); Log(L"%ls: left room %ls", tag.c_str(), room.pretty.c_str()); }
    int State() const { return nc ? (int)nc->state : 0; }
    void Send(JV o, const char* chan, bool low) { if (!joined || !nc) return;
        o.set("v", JV::Num(1)); o.set("from", JV::Str(QU8(myId))); o.set("name", JV::Str(QU8(myName))); o.set("col", JV::Num(myCol)); o.set("t", JV::Num((double)NowMs())); o.set("seq", JV::Num(++seq));
        std::string js = JCompact(o); NBytes sealed = room.key.Seal(js, chan); if (sealed.empty()) { Log(L"%ls: encrypt failed", tag.c_str()); return; }
        nc->Publish(room.topic + "/" + chan, sealed, low); }
    void SendHello(bool reply) { JV o = JV::Obj(); o.set("type", JV::Str("hello")); o.set("re", JV::Bool(reply)); o.set("ver", JV::Str(QU8(MMQ_VER)));
        o.set("map", JV::Str(QU8(curMap ? curMap() : L""))); o.set("raid", JV::Str(QU8(curRaid ? curRaid() : L""))); Send(o, "p", false); lastHello = GetTickCount64(); }
    void SendPos(const std::wstring& map, double x, double y, double z, double fx, double fz) { JV o = JV::Obj(); o.set("type", JV::Str("pos")); o.set("map", JV::Str(QU8(map)));
        o.set("raid", JV::Str(QU8(curRaid ? curRaid() : L""))); o.set("x", JV::Num(round(x * 100) / 100)); o.set("y", JV::Num(round(y * 100) / 100)); o.set("z", JV::Num(round(z * 100) / 100));
        o.set("fx", JV::Num(round(fx * 1000) / 1000)); o.set("fz", JV::Num(round(fz * 1000) / 1000)); Send(o, "p", true); }
    void SendTrace(const std::wstring& map, const std::vector<TPt>& pts) {   // catch-up for a friend who just joined: whole route on this map in chunks of 150 points (newest 600)
        if (pts.empty()) return;   // do not publish a full empty trace: that used to wipe the friend's copy of the route while the arrow stayed
        size_t s0 = pts.size() > 600 ? pts.size() - 600 : 0;
        for (size_t i = s0, part = 0; i < pts.size(); i += 150, part++) { JV o = JV::Obj(); o.set("type", JV::Str("trace")); o.set("map", JV::Str(QU8(map))); o.set("full", JV::Bool(part == 0)); JV a = JV::Arr();
            for (size_t j = i; j < std::min(pts.size(), i + 150); j++) { JV p = JV::Arr(); p.a = {JV::Num(round(pts[j].x * 10) / 10), JV::Num(round(pts[j].y * 10) / 10), JV::Num(round(pts[j].z * 10) / 10), JV::Num(pts[j].seg)}; a.a.push_back(p); }
            o.set("pts", a); Send(o, "p", false); } }
    void SendPing(const std::wstring& map, double x, double y, double z, const std::wstring& label) { JV o = JV::Obj(); o.set("type", JV::Str("ping")); o.set("map", JV::Str(QU8(map)));
        o.set("x", JV::Num(round(x * 10) / 10)); o.set("y", JV::Num(round(y * 10) / 10)); o.set("z", JV::Num(round(z * 10) / 10)); o.set("label", JV::Str(QU8(label.substr(0, 40)))); Send(o, "p", false);
        MpPing pg; pg.from = myId; pg.name = myName; pg.col = myCol; pg.map = map; pg.x = x; pg.y = y; pg.z = z; pg.label = label; pg.until = GetTickCount64() + 120000; pings.push_back(pg); }
    void SendClear(const std::wstring& raid) { JV o = JV::Obj(); o.set("type", JV::Str("clear")); o.set("raid", JV::Str(QU8(raid))); Send(o, "p", false); }
    bool Pump() {   // UI thread: decrypt + apply everything received; true = something changed
        if (!nc) return false; std::vector<std::pair<std::string, NBytes>> v; if (!nc->Take(v)) return false; bool ch = false;
        for (auto& m : v) { if (m.first.compare(0, room.topic.size() + 1, room.topic + "/") != 0) continue; std::string chan = m.first.substr(room.topic.size() + 1);
            std::string pt; if (!room.key.Open(m.second, chan, pt)) { bad++; continue; } JV o; JParser jp; if (!jp.parse(pt, o) || o.t != JV::OBJ) { bad++; continue; }
            if ((int)JN(o, "v") != 1) { bad++; continue; } std::wstring from = JS(o, "from"); if (from.empty() || from == myId) continue; got++;
            if (chan == "t") { if (onTeam) onTeam(*this, from, o); ch = true; continue; }
            if (chan == "p") ch |= Handle(from, o); }
        return ch; }
    bool Handle(const std::wstring& from, const JV& o) {
        std::wstring type = JS(o, "type"); bool isNew = peers.find(from) == peers.end();
        if (type == L"bye") { auto it = peers.find(from); if (it != peers.end()) { Log(L"%ls: %ls left the room", tag.c_str(), it->second.name.c_str()); peers.erase(it); } return true; }
        MpPeer& p = peers[from]; p.id = from; p.name = JS(o, "name").substr(0, 24); p.col = ((int)JN(o, "col") % 8 + 8) % 8; p.seen = GetTickCount64();
        if (type == L"hello") { p.ver = JS(o, "ver"); p.map = JS(o, "map"); p.raid = JS(o, "raid"); const JV* re = o.get("re"); bool reply = re && re->t == JV::BOOL && re->b;
            if (isNew) Log(L"%ls: %ls joined (MMQ %ls, map %ls)", tag.c_str(), p.name.c_str(), p.ver.c_str(), p.map.c_str());
            if (!reply || isNew) { SendHello(true); std::wstring cm = curMap ? curMap() : L""; if (!cm.empty() && myTrace && sendRoute) SendTrace(cm, myTrace(cm)); if (onPeerNew) onPeerNew(*this, from); }
            return true; }
        if (type == L"pos") { long sq = (long)JN(o, "seq"); if (sq <= p.seq && !isNew) return false; p.seq = sq;
            p.map = JS(o, "map"); p.raid = JS(o, "raid"); p.x = JN(o, "x"); p.y = JN(o, "y"); p.z = JN(o, "z"); p.fx = JN(o, "fx"); p.fz = JN(o, "fz", 1); p.hasPos = true; p.posSeen = p.seen; p.posT = (long long)JN(o, "t");
            auto& tr = p.trace[p.map]; TPt t{p.x, p.y, p.z, p.fx, p.fz, tr.empty() ? 1 : tr.back().seg, L""}; if (tr.empty() || fabs(tr.back().x - t.x) > 0.05 || fabs(tr.back().z - t.z) > 0.05) tr.push_back(t); if (tr.size() > 2000) tr.erase(tr.begin());
            if (isNew) { SendHello(true); if (onPeerNew) onPeerNew(*this, from); } return true; }
        if (type == L"trace") { std::wstring mp = JS(o, "map"); auto& tr = p.trace[mp]; const JV* f = o.get("full"); if (f && f->t == JV::BOOL && f->b) tr.clear();
            if (const JV* a = o.get("pts")) if (a->t == JV::ARR) for (auto& q : a->a) if (q.t == JV::ARR && q.a.size() >= 3) { TPt t{q.a[0].n, q.a[1].n, q.a[2].n, 0, 1, q.a.size() > 3 ? (int)q.a[3].n : 1, L""}; tr.push_back(t); }
            if (tr.size() > 2000) tr.erase(tr.begin(), tr.begin() + (tr.size() - 2000)); return true; }
        if (type == L"clear") { p.trace.clear(); p.hasPos = false; pings.erase(std::remove_if(pings.begin(), pings.end(), [&](const MpPing& g) { return g.from == from; }), pings.end()); return true; }
        if (type == L"ping") { MpPing pg; pg.from = from; pg.name = p.name; pg.col = p.col; pg.map = JS(o, "map"); pg.x = JN(o, "x"); pg.y = JN(o, "y"); pg.z = JN(o, "z"); pg.label = JS(o, "label").substr(0, 40);
            pg.until = GetTickCount64() + 120000; pings.push_back(pg); if (pings.size() > 40) pings.erase(pings.begin()); return true; }
        return isNew; }
    bool Tick() {   // 1 s timer: heartbeat every 20 s, forget friends after 10 min of silence, expire pings
        if (!joined) return false; bool ch = false; ULONGLONG now = GetTickCount64();
        if (State() == 2 && now - lastHello > 20000) SendHello(true);
        for (auto it = peers.begin(); it != peers.end();) { if (now - it->second.seen > 600000) { Log(L"%ls: %ls timed out", tag.c_str(), it->second.name.c_str()); it = peers.erase(it); ch = true; } else ++it; }
        size_t n = pings.size(); pings.erase(std::remove_if(pings.begin(), pings.end(), [&](const MpPing& p) { return now > p.until; }), pings.end()); if (pings.size() != n) ch = true;
        return ch; }
    int Online() const { int n = 0; ULONGLONG now = GetTickCount64(); for (auto& kv : peers) if (now - kv.second.seen < 60000) n++; return n; }
};

// ---------------------------------------------------------------- multiplayer: app side (settings, tray, join window, drawing, hooks)
static void TeamRenderDemo(MapDef* m, double cx, double cz, double w); static void TeamOnJoin(); static void TeamOnLeave(); static void TeamTick(); static void TeamTrayAppend(HMENU s); static bool TeamTrayCmd(int id);   // part_team.cpp (v0.6.3)
static void TeamDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, int W, int H, bool slim);
enum { WM_MP_IN = WM_APP + 60, WM_MP_STATE = WM_APP + 61, MP_TIMER = 30,
       ID_MP_CREATE = 600, ID_MP_JOIN, ID_MP_LEAVE, ID_MP_COPY, ID_MP_ROUTES, ID_MP_STATUS, ID_MP_SENDPOS, ID_MP_ALLOW = 610, ID_MP_CLEAR = 613, ID_MP_FRIEND0 = 620, ID_MP_PING = 480 };
static MpClient g_mp; static bool g_mpRoutes = true, g_mpSendPos = true; static int g_mpLastState = -1;
static void QlListBuddies(const std::wstring& mapKey, std::vector<QlBuddy>& out) {   // teammates with a position on this map (Quick Locate)
    out.clear(); for (auto& kv : g_mp.peers) { const MpPeer& p = kv.second; if (!p.hasPos || p.map != mapKey) continue;
        QlBuddy b; b.id = kv.first; b.name = p.name.empty() ? L"Teammate" : p.name; b.x = p.x; b.y = p.y; b.z = p.z; out.push_back(b); } }
static std::wstring MpCurMap() { return CurMap(); }
static std::vector<TPt> MpMyTrace(const std::wstring& map) {   // my route on that map: the track if there is one, else the raid pins in order
    std::vector<TPt> v; if (map != g_pinsMap) return v; if (!g_trk.empty()) return g_trk;
    for (auto& p : g_pins) v.push_back(TPt{p.x, p.y, p.z, p.fx, p.fz, 1, L""}); return v; }
static void MpLoadIdentity() {
    std::wstring id = IniGet(g_ini, L"share", L"player_id", L""); if (id.size() != 16) { unsigned char r[8]; NRandom(r, 8); id = QW(NHex(r, 8)); IniSet(L"share", L"player_id", id); }
    g_mp.myId = id; std::wstring c = IniGet(g_ini, L"share", L"color", L""); if (c.empty()) { unsigned h = 0; for (wchar_t ch : id) h = h * 31 + ch; c = std::to_wstring(h % 8); IniSet(L"share", L"color", c); }
    g_mp.myCol = std::clamp(_wtoi(c.c_str()), 0, 7); std::wstring r = IniGet(g_ini, L"share", L"show_routes", L""); if (r.empty()) IniSet(L"share", L"show_routes", L"1"); else g_mpRoutes = r != L"0";
    std::wstring sp = IniGet(g_ini, L"share", L"send_position", L""); if (sp.empty()) IniSet(L"share", L"send_position", L"1"); else g_mpSendPos = sp != L"0";
    g_mp.sendRoute = g_mpSendPos; g_mp.curMap = MpCurMap; g_mp.curRaid = []() { return g_raid; }; g_mp.myTrace = MpMyTrace; }
static std::wstring MpStateText() {
    if (!g_mp.joined) return L"Not in a room (nothing is sent)";
    int s = g_mp.State(); std::wstring r = L"Room " + g_mp.room.pretty + L": ";
    if (s == 2) { int n = g_mp.Online(); return r + L"online, " + std::to_wstring(n) + (n == 1 ? L" friend" : L" friends") + L" here"; }
    if (s == 1) return r + L"connecting...";
    return r + L"offline - " + (g_mp.nc ? g_mp.nc->LastErr() : L""); }
static std::wstring MpHeadSuffix() { if (!g_mp.joined) return L""; int s = g_mp.State(); if (s == 2) return L"   \u25CF friends " + std::to_wstring(g_mp.Online()); return s == 1 ? L"   \u25CB room connecting" : L"   \u25CB room offline"; }
static bool MpJoined() { return g_mp.joined; }
static void MpDoJoin(const std::wstring& code, const std::wstring& name) {
    if (!OssMpAllowed()) { MessageBoxW(g_hwnd, L"Multiplayer is switched off. Tick 'Allow multiplayer (uses the network)' in the Multiplayer menu to turn it on.", L"Mini Map Quest - Multiplayer", MB_OK | MB_ICONINFORMATION); return; }
    std::wstring err; std::wstring relay = IniGet(g_ini, L"share", L"relay_url", L"");
    if (!g_mp.Join(code, name, relay, g_hwnd, WM_MP_IN, WM_MP_STATE, err)) { MessageBoxW(g_hwnd, err.c_str(), L"Mini Map Quest - Multiplayer", MB_OK | MB_ICONWARNING); return; }
    IniSet(L"share", L"enabled", L"1"); IniSet(L"share", L"room", g_mp.room.pretty); IniSet(L"share", L"name", g_mp.myName); g_share.name = g_mp.myName;
    if (!g_ly[LY_SHARE].on) { g_ly[LY_SHARE].on = true; SaveLayerStyle(LY_SHARE); }
    TeamOnJoin();
    SetTimer(g_hwnd, MP_TIMER, 1000, nullptr); Notice(L"Multiplayer: joining room " + g_mp.room.pretty + L" as " + g_mp.myName); Present(); }
static void MpDoLeave() { if (!g_mp.joined) return; std::wstring r = g_mp.room.pretty; g_mp.Leave(); TeamOnLeave(); KillTimer(g_hwnd, MP_TIMER); IniSet(L"share", L"enabled", L"0");
    Notice(L"Multiplayer: left room " + r + L" - nothing is sent any more"); Present(); if (g_mini) PresentMini(); }
static void MpStartup() {   // after the main window exists: rejoin only if you were in a room when MMQ closed ([share] enabled=1)
    MpLoadIdentity(); if (!OssMpAllowed() || IniGet(g_ini, L"share", L"enabled", L"0") != L"1") return; std::wstring room = IniGet(g_ini, L"share", L"room", L""); if (room.empty()) return;
    MpDoJoin(room, IniGet(g_ini, L"share", L"name", L"")); }
static void MpShutdown() { if (g_mp.joined) { g_mp.Leave(); } }   // keeps [share] enabled as it was, so the next start rejoins
static void MpOnShot(const std::wstring& map, double x, double y, double z, double fx, double fz) { if (g_mp.joined && g_mpSendPos) g_mp.SendPos(map, x, y, z, fx, fz); }
static void MpOnMapChange() { if (g_mp.joined && g_mp.State() == 2) g_mp.SendHello(true); }
static void MpRefresh() { Present(); if (g_mini) PresentMini(); }
static void MpClearMarkers() {
    for (auto& kv : g_mp.peers) { kv.second.trace.clear(); kv.second.hasPos = false; }
    g_mp.pings.clear();
    if (g_mp.joined) g_mp.SendClear(g_raid);
    Notice(g_mp.joined ? L"Multiplayer markers cleared - friends drop your previous trail too" : L"Multiplayer markers cleared");
    MpRefresh(); }
static void MpClearRemotePins() {   // remote teammate pins / routes / pings only. Local pins, the local track, and your published trail stay.
    int n = 0; for (auto& kv : g_mp.peers) { if (kv.second.hasPos || !kv.second.trace.empty()) n++; kv.second.trace.clear(); kv.second.hasPos = false; }
    n += (int)g_mp.pings.size(); g_mp.pings.clear();
    Notice(n ? L"Multiplayer pins cleared - your pins and track are unchanged" : L"No multiplayer pins to clear");
    Log(L"multiplayer pins cleared locally (%d), local pins and track kept", n); MpRefresh(); }
static void RouteOnNewRaid();   // planned routes survive a new raid (part_routes.cpp)
static void MpOnNewRaid() {
    bool any = !g_mp.peers.empty() || !g_mp.pings.empty();
    for (auto& kv : g_mp.peers) { kv.second.trace.clear(); kv.second.hasPos = false; }
    g_mp.pings.clear();
    if (g_mp.joined) { g_mp.SendClear(g_raid); Log(L"mp: new raid %ls - published clear", g_raid.c_str()); }
    RouteOnNewRaid();   // planned routes stay; only live trails / pings clear
    if (any) MpRefresh(); }
static void MpOnAppMsg(UINT msg) {
    if (msg == WM_MP_IN) { if (g_mp.Pump()) MpRefresh(); return; }
    int s = g_mp.State(); if (s != g_mpLastState) { if (s == 2) Notice(L"Multiplayer: connected to room " + g_mp.room.pretty); else if (s == 3 && g_mpLastState == 2) Notice(L"Multiplayer: connection lost - retrying (MMQ keeps working)");
        Log(L"mp: state %d %ls", s, g_mp.nc ? g_mp.nc->LastErr().c_str() : L""); g_mpLastState = s; MpRefresh(); } }
static void MpOnTimer() { bool ch = g_mp.Tick(); if (g_mp.Pump()) ch = true; TeamTick(); static ULONGLONG lastFade = 0; if (GetTickCount64() - lastFade > 15000) { lastFade = GetTickCount64(); ch = true; } if (ch) MpRefresh(); }
static void MpPingAt(MapDef* m, double x, double z) { if (!g_mp.joined || !m) return; double y = 0; if (!g_pins.empty()) y = g_pins.back().y; g_mp.SendPing(m->key, x, y, z, L""); Notice(L"Ping sent to the room"); MpRefresh(); }

// ---- join / create window (small modal popup: room code + your name)
static std::wstring g_mpDlgCode, g_mpDlgName; static bool g_mpDlgOk = false, g_mpDlgDone = false;
static LRESULT CALLBACK MpDlgProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_COMMAND: if (LOWORD(w) == IDOK) { wchar_t b[128]; GetDlgItemTextW(h, 11, b, 128); g_mpDlgCode = b; GetDlgItemTextW(h, 12, b, 128); g_mpDlgName = b;
            std::wstring n, err; if (!RoomNormalize(g_mpDlgCode, n, err)) { MessageBoxW(h, err.c_str(), L"Mini Map Quest - Multiplayer", MB_OK | MB_ICONWARNING); return 0; }
            if (g_mpDlgName.find_first_not_of(L' ') == std::wstring::npos) { MessageBoxW(h, L"Type the name your friends will see.", L"Mini Map Quest - Multiplayer", MB_OK | MB_ICONWARNING); return 0; }
            g_mpDlgOk = true; DestroyWindow(h); return 0; }
        if (LOWORD(w) == IDCANCEL) { DestroyWindow(h); return 0; } break;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_mpDlgDone = true; return 0; }
    return DefWindowProcW(h, msg, w, l); }
static bool MpDialog(bool create, std::wstring& code, std::wstring& name) {
    static bool reg = false; HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = MpDlgProc; wc.hInstance = hi; wc.lpszClassName = L"MMQMpDlg"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    int W = 460, H = 250; RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); POINT pt; GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST); MONITORINFO mi = {sizeof mi}; if (GetMonitorInfoW(mon, &mi)) wa = mi.rcWork;
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"MMQMpDlg", create ? L"Mini Map Quest - Create a room" : L"Mini Map Quest - Join a room", WS_POPUP | WS_CAPTION | WS_SYSMENU,
        (wa.left + wa.right - W) / 2, (wa.top + wa.bottom - H) / 2, W, H, g_hwnd, nullptr, hi, nullptr); if (!h) return false;
    HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT); NONCLIENTMETRICSW ncm = {sizeof ncm}; if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0)) f = CreateFontIndirectW(&ncm.lfMessageFont);
    auto C = [&](const wchar_t* cls, const wchar_t* t, DWORD st, int x, int y, int w, int hh, int id, DWORD ex = 0) { HWND c = CreateWindowExW(ex, cls, t, WS_CHILD | WS_VISIBLE | st, x, y, w, hh, h, (HMENU)(INT_PTR)id, hi, nullptr); SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE); return c; };
    C(L"STATIC", create ? L"New room code (already copied to the clipboard - send it to your friends):" : L"Room code from your friend (for example E-ABCD-EFGH-JKMN):", 0, 14, 12, 430, 20, 10);
    HWND ec = C(L"EDIT", code.c_str(), WS_TABSTOP | ES_AUTOHSCROLL | ES_UPPERCASE | (create ? ES_READONLY : 0), 14, 34, 300, 24, 11, WS_EX_CLIENTEDGE);
    C(L"STATIC", L"Your name (friends see it next to your arrow):", 0, 14, 68, 430, 20, 13);
    HWND en = C(L"EDIT", name.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, 14, 90, 300, 24, 12, WS_EX_CLIENTEDGE); SendMessageW(en, EM_SETLIMITTEXT, 24, 0);
    C(L"STATIC", L"Joining sends your map, position, route and team-layer edits to everyone with this code (encrypted). Leave room stops it.", 0, 14, 124, 430, 36, 14);
    C(L"BUTTON", create ? L"Create and join" : L"Join", WS_TABSTOP | BS_DEFPUSHBUTTON, 236, 172, 110, 28, IDOK); C(L"BUTTON", L"Cancel", WS_TABSTOP, 352, 172, 84, 28, IDCANCEL);
    g_mpDlgOk = false; g_mpDlgDone = false; EnableWindow(g_hwnd, FALSE); ScaleDialog(h, g_uiS_early); ShowWindow(h, SW_SHOW); SetForegroundWindow(h); SetFocus(create ? en : ec);
    MSG m; while (!g_mpDlgDone && GetMessageW(&m, nullptr, 0, 0) > 0) { if (IsDialogMessageW(h, &m)) continue; TranslateMessage(&m); DispatchMessageW(&m); }
    EnableWindow(g_hwnd, TRUE); if (f != GetStockObject(DEFAULT_GUI_FONT)) DeleteObject(f); if (g_mpDlgOk) { code = g_mpDlgCode; name = g_mpDlgName; } return g_mpDlgOk; }
static void MpCopyText(const std::wstring& s) { if (!OpenClipboard(g_hwnd)) return; EmptyClipboard(); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * 2);
    if (g) { memcpy(GlobalLock(g), s.c_str(), (s.size() + 1) * 2); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); } CloseClipboard(); }
static std::wstring MpDefaultName() { std::wstring n = IniGet(g_ini, L"share", L"name", L""); if (!n.empty()) return n; wchar_t b[64]; DWORD sz = 64; return L"Player"; }
static void MpBuildMenu(HMENU s) {   // contents of Tray > Multiplayer; also the Multiplayer button's popup (v0.6.6)
    AppendMenuW(s, MF_STRING | MF_GRAYED, ID_MP_STATUS, MpStateText().c_str()); AppendMenuW(s, MF_SEPARATOR, 0, nullptr);
    if (!g_mp.joined && !OssMpAllowed()) AppendMenuW(s, MF_STRING | MF_GRAYED, ID_MP_STATUS + 100, L"Multiplayer is switched off - nothing is sent");
    else if (!g_mp.joined) { AppendMenuW(s, MF_STRING, ID_MP_CREATE, L"Create a room (new code)..."); AppendMenuW(s, MF_STRING, ID_MP_JOIN, L"Join a room (paste code)..."); }
    else { AppendMenuW(s, MF_STRING, ID_MP_COPY, (L"Copy room code  " + g_mp.room.pretty).c_str()); AppendMenuW(s, MF_STRING, ID_MP_LEAVE, L"Leave room (stop sending)");
        AppendMenuW(s, MF_SEPARATOR, 0, nullptr); int i = 0; ULONGLONG now = GetTickCount64();
        for (auto& kv : g_mp.peers) { if (i >= 20) break; const MpPeer& p = kv.second; MapDef* pm = FindMap(p.map); unsigned age = (unsigned)((now - p.seen) / 1000);
            std::wstring t = p.name + L"  -  " + (pm ? pm->title : (p.map.empty() ? std::wstring(L"no map") : p.map)) + L"  -  " + (age < 60 ? L"online" : L"seen " + std::to_wstring(age / 60) + L" min ago");
            if (p.hasPos && p.map == CurMap()) t += L"  (click: show)"; AppendMenuW(s, MF_STRING | (p.hasPos ? 0 : MF_GRAYED), ID_MP_FRIEND0 + i++, t.c_str()); }
        if (g_mp.peers.empty()) AppendMenuW(s, MF_STRING | MF_GRAYED, ID_MP_FRIEND0, L"(no friends here yet)"); TeamTrayAppend(s); }
    AppendMenuW(s, MF_STRING, ID_MP_CLEAR, L"Clear multiplayer markers / routes");
    AppendMenuW(s, MF_SEPARATOR, 0, nullptr); AppendMenuW(s, MF_STRING | (g_mpRoutes ? MF_CHECKED : 0), ID_MP_ROUTES, L"Show friends' routes");
    AppendMenuW(s, MF_STRING | (g_mpSendPos ? MF_CHECKED : 0), ID_MP_SENDPOS, L"Send my position and route (off = only watch)");
    AppendMenuW(s, MF_SEPARATOR, 0, nullptr); AppendMenuW(s, MF_STRING | (OssMpAllowed() ? MF_CHECKED : 0), ID_MP_ALLOW, L"Allow multiplayer (uses the network)"); }
static std::wstring MpButtonLabel(Color& col, bool& lit, std::wstring& tip) {   // dot = in a room; red accent when not in a room (lit while the panel is open)
    int s = g_mp.joined ? g_mp.State() : 0;
    if (!g_mp.joined) { col = MpAccent(); lit = g_menu == 9; tip = L"Multiplayer: create or join a room with friends (same commands as Tray > Multiplayer). Not in a room - nothing is sent."; return L"Multiplayer \u25B4"; }
    if (s == 2) { col = Color(255, 90, 210, 120); lit = true; tip = L"In a room: online, " + std::to_wstring(g_mp.Online()) + L" friend(s) here. Click for the room panel (friends, team layer, send position, leave)."; return L"\u25CF Multiplayer " + std::to_wstring(g_mp.Online()) + L" \u25B4"; }
    col = Color(255, 255, 196, 0); lit = true; tip = std::wstring(L"In a room: ") + (s == 1 ? L"connecting..." : L"offline - MMQ keeps working and retries.") + L" Click for the room panel."; return L"\u25CB Multiplayer \u25B4"; }
// In-window panel (g_menu == 9). Rows are built in panel space; MenuItems() then clamps and scrolls them like the other popups.
static void TeamFillMenu(std::vector<Btn>& v, float pw, float rh, float& y); static bool TeamPopupCmd(int id);   // part_team.cpp
static void MpFillMenu(std::vector<Btn>& v, RectF& panel, float anchorX, float top, int W) {
    const float rh = 21.f, pw = 460.f; float px = std::clamp(anchorX, 4.f, (float)W - pw - 4);
    std::vector<Btn> rows; float y = 0;
    auto add = [&](int id, const std::wstring& lab, Color col, bool lit, int layer) { rows.push_back({id, RectF(6, y, pw - 12, rh - 1), lab, L"", col, lit, layer}); y += rh; };
    auto gap = [&]() { y += 8.f; };
    Color mute(255, 150, 150, 156);
    add(B_PANEL, MpStateText(), mute, false, -4);
    if (!g_mp.joined && !OssMpAllowed()) add(B_PANEL, L"Multiplayer is switched off - nothing is sent", mute, false, -4);
    else if (!g_mp.joined) { add(B_MP_CREATE, L"Create a room (new code)...", Color(255, 240, 240, 240), false, -10); add(B_MP_JOIN, L"Join a room (paste code)...", Color(255, 240, 240, 240), false, -10); }
    else {
        add(B_MP_COPY, L"Copy room code  " + g_mp.room.pretty, Color(255, 240, 240, 240), false, -10);
        add(B_MP_LEAVE, L"Leave room (stop sending)", Color(255, 240, 240, 240), false, -10); gap();
        if (g_mp.peers.empty()) add(B_PANEL, L"(no friends here yet)", mute, false, -4);
        else { int i = 0; ULONGLONG now = GetTickCount64();
            for (auto& kv : g_mp.peers) { if (i >= 20) break; const MpPeer& p = kv.second; MapDef* pm = FindMap(p.map); unsigned age = (unsigned)((now - p.seen) / 1000);
                std::wstring t = p.name + L"  -  " + (pm ? pm->title : (p.map.empty() ? std::wstring(L"no map") : p.map)) + L"  -  " + (age < 60 ? L"online" : L"seen " + std::to_wstring(age / 60) + L" min ago");
                if (p.hasPos && p.map == CurMap()) t += L"  (click: show)";
                if (p.hasPos) add(B_MP_FRIEND0 + i, t, Color(255, 230, 236, 245), true, -11); else add(B_PANEL, t, mute, false, -4); i++; } }
        TeamFillMenu(rows, pw, rh, y); }
    gap();
    add(B_MP_ROUTES, L"Show friends' routes", Color(255, 150, 190, 255), g_mpRoutes, -5);
    add(B_MP_SENDPOS, L"Send my position and route (off = only watch)", Color(255, 150, 210, 255), g_mpSendPos, -5);
    add(B_MP_ALLOW, L"Allow multiplayer (uses the network)", MpAccent(), OssMpAllowed(), -5);
    add(B_MP_CLEAR, L"Clear multiplayer markers / routes", Color(255, 255, 160, 120), false, -10);
    float ph = 30.f + y + 38.f, py = top - ph - 18; panel = RectF(px, py, pw, ph); g_mpHelpY = (int)(30.f + y + 4.f);
    for (auto& b : rows) { b.r.X += px; b.r.Y += py + 30.f; v.push_back(b); } }
static bool MpPopupCmd(int id) {   // panel rows -> the same actions as Tray > Multiplayer
    if (id == B_MP_CREATE) return MpTrayCmd(ID_MP_CREATE);
    if (id == B_MP_JOIN) return MpTrayCmd(ID_MP_JOIN);
    if (id == B_MP_LEAVE) return MpTrayCmd(ID_MP_LEAVE);
    if (id == B_MP_COPY) return MpTrayCmd(ID_MP_COPY);
    if (id == B_MP_ROUTES) return MpTrayCmd(ID_MP_ROUTES);
    if (id == B_MP_SENDPOS) return MpTrayCmd(ID_MP_SENDPOS);
    if (id == B_MP_CLEAR) { MpClearMarkers(); return true; }
    if (id == B_MP_ALLOW) { bool on = !OssMpAllowed(); if (!on && g_mp.joined) MpDoLeave(); IniSet(L"privacy", L"multiplayer", on ? L"1" : L"0");
        Notice(on ? L"Multiplayer allowed - nothing is sent until you join a room" : L"Multiplayer switched off - the network is not used"); return true; }   // not via MpTrayCmd: 610 used to collide with the team-target command
    if (id == B_MP_TARGET || id == B_MP_HIST || id == B_MP_EXPORT || id == B_MP_EXPORTALL || id == B_MP_IMPORT) return TeamPopupCmd(id);
    if (id >= B_MP_FRIEND0 && id < B_MP_FRIEND0 + 20) return MpTrayCmd(ID_MP_FRIEND0 + (id - B_MP_FRIEND0));
    return false; }
static void MpTrayAppend(HMENU m) {
    HMENU s = CreatePopupMenu(); MpBuildMenu(s);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)s, g_mp.joined ? (L"Multiplayer (" + std::to_wstring(g_mp.Online()) + L" online)").c_str() : L"Multiplayer (off)"); }
static bool MpTrayCmd(int id) {
    if (TeamTrayCmd(id)) return true;
    if (id == ID_MP_CREATE) { std::wstring code = RoomPretty(RoomNewCode('E')), name = MpDefaultName(); MpCopyText(code); if (MpDialog(true, code, name)) MpDoJoin(code, name); return true; }
    if (id == ID_MP_JOIN) { std::wstring code, name = MpDefaultName(); if (MpDialog(false, code, name)) MpDoJoin(code, name); return true; }
    if (id == ID_MP_LEAVE) { MpDoLeave(); return true; }
    if (id == ID_MP_CLEAR) { MpClearMarkers(); return true; }
    if (id == ID_MP_ALLOW) { bool on = !OssMpAllowed(); if (!on && g_mp.joined) MpDoLeave(); IniSet(L"privacy", L"multiplayer", on ? L"1" : L"0"); Notice(on ? L"Multiplayer allowed - nothing is sent until you join a room" : L"Multiplayer switched off - the network is not used"); return true; }
    if (id == ID_MP_COPY) { MpCopyText(g_mp.room.pretty); Notice(L"Room code copied: " + g_mp.room.pretty); return true; }
    if (id == ID_MP_SENDPOS) { g_mpSendPos = !g_mpSendPos; g_mp.sendRoute = g_mpSendPos; IniSet(L"share", L"send_position", g_mpSendPos ? L"1" : L"0");
        Notice(g_mpSendPos ? L"Multiplayer: sending your position again" : L"Multiplayer: your position is no longer sent (you still see friends)"); return true; }
    if (id >= ID_MP_FRIEND0 && id < ID_MP_FRIEND0 + 20) { int i = 0; for (auto& kv : g_mp.peers) { if (i++ != id - ID_MP_FRIEND0) continue; const MpPeer& p = kv.second; MapDef* m = FindMap(CurMap());
            if (!p.hasPos) return true; if (!m || p.map != m->key) { MapDef* pm = FindMap(p.map); Notice(p.name + L" is on " + (pm ? pm->title : p.map)); return true; }
            double u, v; ToImg(*m, p.x, p.z, u, v); if (g_zoom < m->pinZoom) g_zoom = m->pinZoom; g_cu = u; g_cv = v; g_mFollow = false; g_mCu = u; g_mCv = v; g_mPanMap = m->key;
            if (!m->floors.empty()) SetFloor(m, FloorAt(*m, p.x, p.y, p.z), L"friend shown"); ActivateMain(); Notice(L"showing " + p.name); MpRefresh(); return true; } return true; }
    if (id == ID_MP_ROUTES) { g_mpRoutes = !g_mpRoutes; IniSet(L"share", L"show_routes", g_mpRoutes ? L"1" : L"0"); MpRefresh(); return true; }
    return false; }

// ---- drawing friends: arrow + name at the newest position, dashed route, pings. Faded when older than 60 s or on another floor.
static void MpDraw(Graphics& g, MapDef* m, float mx, float my, double sc, double u0, double v0, int W, int H, bool slim) {
    TeamDraw(g, m, mx, my, sc, u0, v0, W, H, slim);   // v0.6.3: team layer under the friends
    if (!g_mp.joined || !m || !LyOn(LY_SHARE)) return; ULONGLONG now = GetTickCount64(); float k = (slim ? 0.75f : 1.f) * LySz(LY_SHARE); int cf = CurFloor(m);
    auto S = [&](double x, double z, float& sx, float& sy) { double u, v; ToImg(*m, x, z, u, v); sx = (float)(mx + (u - u0) * sc); sy = (float)(my + (v - v0) * sc); };
    for (auto& kv : g_mp.peers) { const MpPeer& p = kv.second; Color base = MPCOL[p.col & 7];
        if (g_mpRoutes) { auto it = p.trace.find(m->key); if (it != p.trace.end() && !it->second.empty()) { const auto& tr = it->second;
                float sw = (slim ? 1.25f : 2.2f) * k, hw = (slim ? 2.0f : 4.f) * k;
                Pen rp(Color(220, base.GetR(), base.GetG(), base.GetB()), sw); REAL dash[2] = {slim ? 3.f : 4.f, slim ? 2.f : 3.f}; rp.SetDashPattern(dash, 2); Pen ol(Color(140, 0, 0, 0), hw);
                for (size_t i = 1; i < tr.size(); i++) { if (tr[i].seg != tr[i - 1].seg) continue; float x0, y0, x1, y1; S(tr[i - 1].x, tr[i - 1].z, x0, y0); S(tr[i].x, tr[i].z, x1, y1); g.DrawLine(&ol, x0, y0, x1, y1); g.DrawLine(&rp, x0, y0, x1, y1); }
                float dr = (slim ? 1.6f : 2.4f) * k; SolidBrush db(Color(230, base.GetR(), base.GetG(), base.GetB()));
                for (size_t i = 0; i < tr.size(); i++) { float x, y; S(tr[i].x, tr[i].z, x, y); g.FillEllipse(&db, x - dr, y - dr, 2 * dr, 2 * dr); }
                DrawTraceFloorMarks(g, m, tr, slim, false, S); } }
        if (!p.hasPos || p.map != m->key) continue; float x, y; S(p.x, p.z, x, y);
        { float bx0 = mx + 14, by0 = my + 14, bx1 = (float)W - 14, by1 = (slim ? (float)H : (float)(g_vMy + g_vMh)) - 14;   // v0.6.2: off screen -> small arrow at the edge pointing at the friend
          if (x < bx0 || y < by0 || x > bx1 || y > by1) { float cx = (bx0 + bx1) / 2, cy = (by0 + by1) / 2, dx = x - cx, dy = y - cy, t = 1e9f;
              if (dx > 0.01f) t = std::min(t, (bx1 - cx) / dx); if (dx < -0.01f) t = std::min(t, (bx0 - cx) / dx); if (dy > 0.01f) t = std::min(t, (by1 - cy) / dy); if (dy < -0.01f) t = std::min(t, (by0 - cy) / dy);
              if (t > 1e8f) continue; float ex = cx + dx * t, ey = cy + dy * t, l = sqrtf(dx * dx + dy * dy); float ux = dx / l, uy = dy / l, kk = 8.f * k;
              PointF ar[3] = {{ex + ux * kk, ey + uy * kk}, {ex - uy * kk * 0.7f - ux * kk * 0.6f, ey + ux * kk * 0.7f - uy * kk * 0.6f}, {ex + uy * kk * 0.7f - ux * kk * 0.6f, ey - ux * kk * 0.7f - uy * kk * 0.6f}};
              SolidBrush eb(base); Pen eo(Color(255, 0, 0, 0), 2.f); g.DrawPolygon(&eo, ar, 3); g.FillPolygon(&eb, ar, 3);
              { std::wstring el = NameFloorLabelAt(p.name, m, p.x, p.y, p.z, L"player"); float es = slim ? 8.5f : 10.5f, tw = TextW(el, es, true);
                Text(g, el, std::clamp(ex - ux * (slim ? 16.f : 40.f) - 6.f, bx0, std::max(bx0, bx1 - tw - 2.f)), std::clamp(ey - uy * (slim ? 12.f : 22.f) - 7.f, by0, std::max(by0, by1 - (slim ? 11.f : 14.f))), es, base, true); } continue; } }
        unsigned age = (unsigned)((now - p.posSeen) / 1000); int fl = m->floors.empty() ? -1 : FloorAt(*m, p.x, p.y, p.z); bool otherFloor = cf >= 0 && fl >= 0 && fl != cf;
        BYTE a = age > 300 ? 110 : age > 60 ? 170 : 255; if (otherFloor) a = (BYTE)std::min<int>(a, 150); Color c(a, base.GetR(), base.GetG(), base.GetB());
        float x2, y2; S(p.x + p.fx * 10, p.z + p.fz * 10, x2, y2); float dx = x2 - x, dy = y2 - y, l = sqrtf(dx * dx + dy * dy); if (l < 1e-3f) { dx = 0; dy = -1; l = 1; } dx /= l; dy /= l;
        float r = 7.f * k, L = 16.f * k; PointF tri[3] = {{x + dx * (r + L), y + dy * (r + L)}, {x - dy * r * 0.9f, y + dx * r * 0.9f}, {x + dy * r * 0.9f, y - dx * r * 0.9f}};
        SolidBrush cb(c); Pen ol(Color(a, 0, 0, 0), 2.5f * k); g.DrawPolygon(&ol, tri, 3); g.FillPolygon(&cb, tri, 3);
        if (otherFloor) { Pen ring(c, 2.f * k); g.DrawEllipse(&ring, x - r, y - r, 2 * r, 2 * r); } else { g.FillEllipse(&cb, x - r, y - r, 2 * r, 2 * r); Pen w(Color(a, 255, 255, 255), 1.5f * k); g.DrawEllipse(&w, x - r, y - r, 2 * r, 2 * r); }
        std::wstring lab = NameFloorLabel(p.name, m, fl, L"player"); if (otherFloor && fl >= 0 && fl < (int)m->floors.size()) lab += (fl > cf ? L" \u2191" : L" \u2193") + std::wstring(L" ") + m->floors[fl].name;
        if (age >= 60) lab += L"  " + std::to_wstring(age / 60) + L"m";
        if (!slim) { double ox, oz; if (ExtRef(m, ox, oz)) { double u0_, v0_, u1_, v1_; ToImg(*m, ox, oz, u0_, v0_); ToImg(*m, p.x, p.z, u1_, v1_); wchar_t db[40]; swprintf(db, 40, L"  %.0f m %ls", hypot(p.x - ox, p.z - oz), CompassDir(u1_ - u0_, v1_ - v0_).c_str()); lab += db; } } Text(g, lab, x + r + 3, y - 8 * k, (slim ? 9.f : 11.5f) * std::max(0.85f, LySz(LY_SHARE)), c, true); }
    for (auto& pg : g_mp.pings) { if (pg.map != m->key) continue; float x, y; S(pg.x, pg.z, x, y); Color base = NotExtractGreen(MPCOL[pg.col & 7]); float ph = (float)((now / 120) % 10) / 10.f, rr = (10.f + 8.f * ph) * k;
        Pen p1(Color((BYTE)(255 * (1 - ph)), base.GetR(), base.GetG(), base.GetB()), 2.5f * k); g.DrawEllipse(&p1, x - rr, y - rr, 2 * rr, 2 * rr);
        PointF d[4] = {{x, y - 7 * k}, {x + 7 * k, y}, {x, y + 7 * k}, {x - 7 * k, y}}; SolidBrush b(base); Pen ol(Color(255, 0, 0, 0), 2.f); g.DrawPolygon(&ol, d, 4); g.FillPolygon(&b, d, 4);
        { std::wstring who = pg.from == g_mp.myId ? LocalPlayerName() : pg.name; if (TrimWs(who).empty()) who = L"player";
          std::wstring pl = who + (pg.label.empty() ? L" ping" : L": " + pg.label); if (!m->floors.empty()) pl += L" -" + Lower(FloorCode(m, FloorAt(*m, pg.x, pg.y, pg.z)));
          Text(g, pl, x + 10 * k, y - 18 * k, slim ? 9.f : 11.f, base, true); } } }

// ---- --net-selftest <dir> [online]: crypto, room codes, MQTT framing, protocol; "online" adds two clients talking through the real brokers
static int NetSelfTest(const std::wstring& dir, bool online) {
    CreateDirectoryW(dir.c_str(), nullptr); FILE* f = _wfopen((dir + L"\\net_selftest.txt").c_str(), L"w, ccs=UTF-8"); int fails = 0, checks = 0;
    auto C = [&](bool ok, const std::wstring& w) { checks++; if (!ok) fails++; if (f) { fwprintf(f, L"%ls  %ls\n", ok ? L"PASS" : L"FAIL", w.c_str()); fflush(f); } };
    unsigned char h[32]; NSha256("abc", 3, h); C(NHex(h, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", L"SHA-256 test vector");
    NPbkdf2("password", "salt", 1, h); C(NHex(h, 32) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b", L"PBKDF2-HMAC-SHA256 test vector");
    NRoom r1, r2, r3; std::wstring err, code = RoomNewCode('E');
    C(RoomOpen(code, r1, err) && r1.ok, L"room open " + RoomPretty(code)); std::wstring messy = Lower(RoomPretty(code)); messy.insert(3, L" ");
    C(RoomOpen(messy, r2, err) && r2.topic == r1.topic && r2.roomId == r1.roomId, L"same code typed lower-case with spaces -> same topic + room id");
    C(RoomOpen(RoomNewCode('H'), r3, err) && r3.topic != r1.topic && r3.broker == 'H', L"another code -> another topic; H = HiveMQ");
    std::wstring n; { bool r = RoomNormalize(L"E-ABCD-EFGH-JKM", n, err); C(!r, L"short code rejected: " + err); } C(!RoomNormalize(L"X-ABCD-EFGH-JKMN", n, err), L"unknown broker letter rejected");
    C(!RoomNormalize(L"E-ABCD-EFGH-JKM1", n, err), L"never-used character rejected");
    std::string msg = "{\"type\":\"pos\",\"x\":1.5}"; NBytes s = r1.key.Seal(msg, "p"); std::string out;
    C(s.size() == msg.size() + 29 && r1.key.Open(s, "p", out) && out == msg, L"AES-256-GCM seal / open round trip");
    C(std::search(s.begin(), s.end(), msg.begin(), msg.end()) == s.end(), L"ciphertext does not contain the plaintext");
    NBytes t = s; t[20] ^= 1; C(!r1.key.Open(t, "p", out), L"tampered message rejected"); C(!r1.key.Open(s, "t", out), L"message moved to another channel rejected");
    C(!r3.key.Open(s, "p", out), L"other room's key cannot read it"); NBytes s2 = r1.key.Seal(msg, "p"); C(s2 != s, L"same text encrypts differently each time (random nonce)");
    NBytes lb; MqLen(lb, 321); C(lb.size() == 2 && lb[0] == 0xC1 && lb[1] == 0x02, L"MQTT remaining-length encoding");
    NBytes pk = MqPublish("mmq1/abc/p", s), buf(pk.begin(), pk.begin() + 5); unsigned char hd; NBytes body; std::string tp; NBytes pl;
    C(!MqTake(buf, hd, body), L"half a packet is kept until the rest arrives"); buf.insert(buf.end(), pk.begin() + 5, pk.end()); buf.push_back(0xD0); buf.push_back(0);
    C(MqTake(buf, hd, body) && MqParsePublish(hd, body, tp, pl) && tp == "mmq1/abc/p" && pl == s && buf.size() == 2, L"PUBLISH parsed, next packet left in the buffer");
    // protocol without network
    MpClient a, b; a.myId = L"aaaa"; a.myName = L"Alpha"; b.myId = L"bbbb"; b.myName = L"Bravo"; a.tag = L"A"; b.tag = L"B";
    auto mk = [](const char* type) { JV o = JV::Obj(); o.set("v", JV::Num(1)); o.set("type", JV::Str(type)); o.set("name", JV::Str("Alpha")); o.set("col", JV::Num(2)); return o; };
    JV hp = mk("hello"); hp.set("map", JV::Str("customs")); b.Handle(L"aaaa", hp); C(b.peers.count(L"aaaa") && b.peers[L"aaaa"].map == L"customs", L"hello adds the friend");
    JV p1 = mk("pos"); p1.set("map", JV::Str("customs")); p1.set("seq", JV::Num(5)); p1.set("x", JV::Num(10)); p1.set("z", JV::Num(20)); b.Handle(L"aaaa", p1);
    JV p0 = mk("pos"); p0.set("map", JV::Str("customs")); p0.set("seq", JV::Num(4)); p0.set("x", JV::Num(99)); b.Handle(L"aaaa", p0);
    C(b.peers[L"aaaa"].hasPos && b.peers[L"aaaa"].x == 10 && b.peers[L"aaaa"].trace[L"customs"].size() == 1, L"pos updates the arrow; an older (out of order) pos is ignored");
    JV tr = mk("trace"); tr.set("map", JV::Str("customs")); tr.set("full", JV::Bool(true)); JV pa = JV::Arr(); for (int i = 0; i < 3; i++) { JV q = JV::Arr(); q.a = {JV::Num(i), JV::Num(0), JV::Num(i * 2), JV::Num(1)}; pa.a.push_back(q); } tr.set("pts", pa);
    b.Handle(L"aaaa", tr); C(b.peers[L"aaaa"].trace[L"customs"].size() == 3, L"full trace replaces the route (catch-up)");
    JV pg = mk("ping"); pg.set("map", JV::Str("customs")); pg.set("label", JV::Str("here")); b.Handle(L"aaaa", pg); C(b.pings.size() == 1 && b.pings[0].label == L"here", L"ping shows for 2 min");
    JV cl = mk("clear"); b.Handle(L"aaaa", cl); C(b.peers.count(L"aaaa") && !b.peers[L"aaaa"].hasPos && b.peers[L"aaaa"].trace.empty() && b.pings.empty(), L"clear drops that player's position, route and pings");
    b.Handle(L"aaaa", mk("bye")); C(!b.peers.count(L"aaaa"), L"bye removes the friend");
    if (online) for (char brk : {'E', 'H'}) {
        MpClient x, y; x.myId = L"x1"; x.myName = L"Xray"; y.myId = L"y1"; y.myName = L"Yank"; x.tag = L"X"; y.tag = L"Y";
        x.curMap = []() { return std::wstring(L"customs"); }; y.curMap = x.curMap;
        std::vector<TPt> route = {TPt{1, 0, 1, 0, 1, 1, L""}, TPt{5, 0, 5, 0, 1, 1, L""}, TPt{9, 0, 2, 0, 1, 1, L""}}; x.myTrace = [&](const std::wstring&) { return route; };
        std::wstring c2 = RoomNewCode(brk); std::wstring bn = brk == 'E' ? L"EMQX" : L"HiveMQ";
        ULONGLONG t0 = GetTickCount64(); bool j1 = x.Join(c2, L"Xray", L"", nullptr, 0, 0, err), j2 = y.Join(c2, L"Yank", L"", nullptr, 0, 0, err);
        auto wait = [&](std::function<bool()> cond, int ms) { ULONGLONG e = GetTickCount64() + ms; while (GetTickCount64() < e) { x.Pump(); y.Pump(); if (cond()) return true; Sleep(50); } return false; };
        bool up = j1 && j2 && wait([&]() { return x.State() == 2 && y.State() == 2; }, 20000);
        C(up, bn + L": both clients connected over TLS WebSocket (" + std::to_wstring(GetTickCount64() - t0) + L" ms)" + (up ? L"" : L" - " + (x.nc ? x.nc->LastErr() : L"")));
        if (!up) { x.Leave(); y.Leave(); continue; }
        Sleep(800); x.SendHello(false); bool met = wait([&]() { return y.peers.count(L"x1") && x.peers.count(L"y1"); }, 10000); C(met, bn + L": hello -> both see each other");
        C(wait([&]() { return y.peers.count(L"x1") && y.peers[L"x1"].trace[L"customs"].size() == 3; }, 10000), bn + L": route catch-up arrived (3 points)");
        ULONGLONG ts = GetTickCount64(); x.SendPos(L"customs", 12.5, 1, -7.25, 0, 1); bool gotPos = wait([&]() { return y.peers.count(L"x1") && y.peers[L"x1"].hasPos && y.peers[L"x1"].x == 12.5; }, 10000);
        C(gotPos, bn + L": position arrived in " + std::to_wstring(GetTickCount64() - ts) + L" ms");
        y.SendPing(L"customs", 3, 0, 4, L"loot"); C(wait([&]() { return !x.pings.empty(); }, 10000), bn + L": ping arrived");
        C(x.bad == 0 && y.bad == 0, bn + L": no undecryptable messages (other people on the broker never reach us)");
        x.Leave(); C(wait([&]() { return !y.peers.count(L"x1"); }, 10000), bn + L": leave -> friend removed"); y.Leave(); }
    if (f) { fwprintf(f, L"%d checks, %d failed\n", checks, fails); fclose(f); } return fails ? 1 : 0; }

static void MpRenderDemo(MapDef* m) {   // --render ... friends: two fake friends + a ping around the middle of the map (no network)
    if (!m) return; MpLoadIdentity(); g_mp.joined = true; g_mp.room.pretty = L"E-DEMO-DEMO-DEMO"; double cx = (m->bx0 + m->bx1) / 2, cz = (m->bz0 + m->bz1) / 2, w = fabs(m->bx1 - m->bx0) / 10;
    const wchar_t* nm[2] = {L"Bravo", L"Charlie"}; for (int i = 0; i < 2; i++) { MpPeer p; p.id = nm[i]; p.name = nm[i]; p.col = i * 3 + 1; p.map = m->key; p.hasPos = true; p.seen = p.posSeen = GetTickCount64() - (i ? 130000 : 2000);
        for (int j = 0; j < 8; j++) p.trace[m->key].push_back(TPt{cx + (i ? -1 : 1) * w * (0.2 + j * 0.15), 0, cz + w * (j % 3) * 0.3 - i * w, 0, 1, 1, L""});
        p.x = p.trace[m->key].back().x; p.z = p.trace[m->key].back().z; p.y = 0; p.fx = i ? -0.7 : 0.7; p.fz = 0.7; g_mp.peers[p.id] = p; }
    MpPing pg; pg.from = L"Bravo"; pg.name = L"Bravo"; pg.col = 1; pg.map = m->key; pg.x = cx; pg.z = cz + w; pg.label = L"loot here"; pg.until = GetTickCount64() + 60000; g_mp.pings.push_back(pg);
    g_ly[LY_SHARE].on = true; TeamRenderDemo(m, cx, cz, w); }
