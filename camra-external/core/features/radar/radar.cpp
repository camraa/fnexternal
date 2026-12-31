#include "radar.hpp"

#include "../../cache/cache.hpp"
#include "../../sdk/sdk.hpp"
#include "../features.hpp"
#include "../../../vendor/driver/driver.hpp"

#include <Windows.h>
#include <winhttp.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#pragma comment(lib, "winhttp.lib")

using namespace std::chrono;

namespace {

struct api_base {
    std::wstring host;
    INTERNET_PORT port{ 80 };
    bool https{ false };
};

bool parse_api_base(const char* base, api_base& out) {
    if (!base || !*base) return false;
    std::string b(base);

    if (b.rfind("http://", 0) == 0) { out.https = false; b = b.substr(7); }
    else if (b.rfind("https://", 0) == 0) { out.https = true; b = b.substr(8); }
    else return false;

    while (!b.empty() && b.back() == '/') b.pop_back();
    if (b.empty()) return false;

    const size_t colon = b.find(':');
    const std::string host = (colon == std::string::npos) ? b : b.substr(0, colon);
    if (host.empty()) return false;

    int port = out.https ? 443 : 80;
    if (colon != std::string::npos) {
        try { port = std::stoi(b.substr(colon + 1)); }
        catch (...) { return false; }
        if (port <= 0 || port > 65535) return false;
    }

    out.host.assign(host.begin(), host.end());
    out.port = (INTERNET_PORT)port;
    return true;
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '"' || c == '\\') out.push_back('\'');
        else if ((unsigned char)c < 32) out.push_back(' ');
        else out.push_back(c);
    }
    return out;
}

bool json_string_field(const std::string& body, const char* key, std::string& out) {
    const std::string k = std::string("\"") + key + "\":\"";
    const size_t p = body.find(k);
    if (p == std::string::npos) return false;
    const size_t s = p + k.size();
    const size_t e = body.find('"', s);
    if (e == std::string::npos || e - s > 256) return false;
    out = body.substr(s, e - s);
    return true;
}

int read_platform_id(uintptr_t player_state) {
    if (!player_state) return 0;

    struct fstring { uintptr_t array; int32_t count; int32_t max; };
    fstring ps = g_driver->read<fstring>(player_state + offsets::platform);
    if (g_driver->last_status != 0 || !ps.array || ps.array < 0x10000) return 0;
    if (ps.count <= 0 || ps.count > 64) return 0;

    int32_t len = (std::min)(ps.count - 1, 32);
    if (len <= 0) return 0;

    wchar_t buf[40]{};
    g_driver->read_memory(ps.array, buf, (size_t)len * sizeof(wchar_t));
    if (g_driver->last_status != 0) return 0;

    std::string s;
    for (int i = 0; i < len; i++) {
        if (!buf[i]) break;
        s.push_back(buf[i] < 128 ? (char)buf[i] : '?');
    }

    auto has = [&](const char* n) {
        std::string a = s, b = n;
        for (auto& c : a) if (c >= 'A' && c <= 'Z') c += 32;
        for (auto& c : b) if (c >= 'A' && c <= 'Z') c += 32;
        return a.find(b) != std::string::npos;
    };

    if (has("xbox") || has("scarlett") || has("xsx")) return 2;
    if (has("playstation") || has("ps4") || has("ps5") || has("psn")) return 3;
    if (has("switch") || has("nintendo") || has("nxhandheld")) return 4;
    if (has("android") || has("ios") || has("iphone") || has("ipad")) return 5;
    if (has("mac")) return 6;
    if (has("win")) return 1;
    return 0;
}

std::string level_triplet(uintptr_t lvl) {
    if (!lvl) return {};
    const int32_t na = g_driver->read<int32_t>(lvl + offsets::object_name);
    std::string a = na ? sdk::fname_p::get_fname(na) : std::string{};
    const uintptr_t o1 = g_driver->read<uintptr_t>(lvl + offsets::object_outer);
    const int32_t nb = o1 ? g_driver->read<int32_t>(o1 + offsets::object_name) : 0;
    std::string b = nb ? sdk::fname_p::get_fname(nb) : std::string{};
    const uintptr_t o2 = o1 ? g_driver->read<uintptr_t>(o1 + offsets::object_outer) : 0;
    const int32_t nc = o2 ? g_driver->read<int32_t>(o2 + offsets::object_name) : 0;
    std::string c = nc ? sdk::fname_p::get_fname(nc) : std::string{};
    return a + "|" + b + "|" + c;
}

bool has_ci(const std::string& hay, const char* needle) {
    std::string a = hay, b = needle;
    for (auto& c : a) if (c >= 'A' && c <= 'Z') c += 32;
    for (auto& c : b) if (c >= 'A' && c <= 'Z') c += 32;
    return a.find(b) != std::string::npos;
}

} // namespace

void radar_class::start() {
    bool expected = false;
    if (!m_running.compare_exchange_strong(expected, true)) return;
    m_worker = std::thread([this] { worker(); });
    m_worker.detach();
}

void radar_class::stop() {
    m_running = false;
    ws_close();
}

std::string radar_class::get_code() {
    std::lock_guard<std::mutex> lock(m_mtx);
    return m_code;
}

std::string radar_class::get_status() {
    std::lock_guard<std::mutex> lock(m_mtx);
    return m_status;
}

std::string radar_class::get_map() {
    std::lock_guard<std::mutex> lock(m_mtx);
    return m_map;
}

void radar_class::worker() {
    auto next = steady_clock::now();
    while (m_running) {
        // The radar must never take the process down: an escaping exception in a
        // detached thread reaches std::terminate.
        try { tick(); }
        catch (...) {
            ws_close();
            { std::lock_guard<std::mutex> lock(m_mtx); m_status = "blad wewnetrzny, ponawiam..."; }
            std::this_thread::sleep_for(seconds(1));
        }

        next += milliseconds(100);
        const auto now = steady_clock::now();
        if (next < now) next = now;
        std::this_thread::sleep_until(next);
    }
}

std::string radar_class::detect_map() {
    const uint64_t now = GetTickCount64();
    if (!m_cached_map.empty() && now - m_cached_map_at < 1000) return m_cached_map;

    std::string map = "unknown";
    if (entity_cache.uworld) {
        const uintptr_t persist = g_driver->read<uintptr_t>(entity_cache.uworld + offsets::persistent_level);
        const std::string pt = level_triplet(persist);

        const uintptr_t lvldata = g_driver->read<uintptr_t>(entity_cache.uworld + offsets::levels);
        const uintptr_t lvl = lvldata ? g_driver->read<uintptr_t>(lvldata) : 0;
        const std::string s1 = level_triplet(lvl);

        const std::string all = pt + ";" + s1;
        if (has_ci(all, "Frontend")) map = "lobby";
        else if (has_ci(all, "PiperBoot")) map = "surf";
        else if (has_ci(all, "WildEstate")) map = "spring";
        else if (has_ci(all, "PunchBerry")) map = "oasis";
        else if (has_ci(all, "Hera_V2_Terrain")) map = "br";
    }

    m_cached_map = map;
    m_cached_map_at = now;
    { std::lock_guard<std::mutex> lock(m_mtx); m_map = map; }
    return map;
}

bool radar_class::http_post(const std::string& path, const std::string& body, const std::string& cookie,
                            int& status_out, std::string& body_out, std::string& set_cookie_out) {
    status_out = 0;
    body_out.clear();
    set_cookie_out.clear();

    api_base api{};
    if (!parse_api_base(g_features.radar_api, api)) return false;

    HINTERNET session = WinHttpOpen(L"camra-radar/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpSetTimeouts(session, 4000, 4000, 4000, 4000);

    HINTERNET conn = WinHttpConnect(session, api.host.c_str(), api.port, 0);
    if (!conn) { WinHttpCloseHandle(session); return false; }

    std::wstring wpath(path.begin(), path.end());
    HINTERNET req = WinHttpOpenRequest(conn, L"POST", wpath.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, api.https ? WINHTTP_FLAG_SECURE : 0);
    if (!req) { WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return false; }

    std::wstring headers = L"Content-Type: application/json\r\n";
    if (!cookie.empty()) headers += L"Cookie: " + std::wstring(cookie.begin(), cookie.end()) + L"\r\n";

    bool ok = false;
    if (WinHttpSendRequest(req, headers.c_str(), (DWORD)-1, (LPVOID)body.data(), (DWORD)body.size(),
                           (DWORD)body.size(), 0) && WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        status_out = (int)status;

        wchar_t ckbuf[2048]{};
        DWORD cklen = sizeof(ckbuf);
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_SET_COOKIE, WINHTTP_HEADER_NAME_BY_INDEX,
                                ckbuf, &cklen, WINHTTP_NO_HEADER_INDEX))
            set_cookie_out.assign(ckbuf, ckbuf + cklen / sizeof(wchar_t));

        char buf[4096];
        DWORD n = 0;
        while (WinHttpReadData(req, buf, sizeof(buf), &n) && n > 0) {
            if (body_out.size() + n > 65536) break;
            body_out.append(buf, n);
        }
        ok = true;
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return ok;
}

bool radar_class::ensure_session() {
    {
        std::lock_guard<std::mutex> lock(m_mtx);
        if (!m_code.empty() && !m_ticket.empty()) return true;
    }

    std::string body = "{\"hwid\":\"" + json_escape("local") + "\"}";
    int status = 0;
    std::string response, set_cookie;
    if (!http_post("/api/radar/session", body, "", status, response, set_cookie)) return false;
    if (status != 200) return false;

    std::string code, ticket;
    if (!json_string_field(response, "code", code)) return false;
    json_string_field(response, "ticket", ticket);

    std::lock_guard<std::mutex> lock(m_mtx);
    m_code = code;
    m_ticket = ticket;
    m_status = "session";
    return true;
}

bool radar_class::ws_connect() {
    ws_close();

    std::string code, ticket;
    {
        std::lock_guard<std::mutex> lock(m_mtx);
        if (m_code.empty() || m_ticket.empty()) return false;
        code = m_code;
        ticket = m_ticket;
    }

    api_base api{};
    if (!parse_api_base(g_features.radar_api, api)) return false;

    HINTERNET session = WinHttpOpen(L"camra-radar/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpSetTimeouts(session, 3000, 3000, 3000, 3000);

    HINTERNET conn = WinHttpConnect(session, api.host.c_str(), api.port, 0);
    if (!conn) { WinHttpCloseHandle(session); return false; }

    std::string path = "/api/radar/ws?role=cheat&code=" + code + "&ticket=" + ticket;
    std::wstring wpath(path.begin(), path.end());

    HINTERNET req = WinHttpOpenRequest(conn, L"GET", wpath.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, api.https ? WINHTTP_FLAG_SECURE : 0);
    if (!req) { WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return false; }

    bool upgraded = false;
    if (WinHttpSetOption(req, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) &&
        WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (status == 101) {
            HINTERNET ws = WinHttpWebSocketCompleteUpgrade(req, 0);
            if (ws) {
                std::lock_guard<std::mutex> lock(m_mtx);
                m_ws_sess = session;
                m_ws_conn = conn;
                m_ws_req = req;
                m_ws = ws;
                m_ws_open = true;
                upgraded = true;
            }
        }
    }

    if (!upgraded) {
        WinHttpCloseHandle(req);
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        std::lock_guard<std::mutex> lock(m_mtx);
        m_status = "WS: brak polaczenia";
        return false;
    }

    return ws_drain_hello();
}

bool radar_class::ws_drain_hello() {
    uint8_t buf[512]{};
    DWORD read = 0;
    WINHTTP_WEB_SOCKET_BUFFER_TYPE type = WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE;

    HINTERNET ws = nullptr;
    { std::lock_guard<std::mutex> lock(m_mtx); ws = (HINTERNET)m_ws; }
    if (!ws) return false;

    DWORD err = WinHttpWebSocketReceive(ws, buf, sizeof(buf) - 1, &read, &type);
    if (err != NO_ERROR || read == 0) {
        ws_close();
        std::lock_guard<std::mutex> lock(m_mtx);
        m_status = "WS: brak hello";
        return false;
    }
    buf[read] = 0;

    const std::string hello((char*)buf, read);
    if (hello.find("\"error\"") != std::string::npos) {
        ws_close();
        std::lock_guard<std::mutex> lock(m_mtx);
        m_code.clear();
        m_ticket.clear();
        m_status = "zly ticket, nowa sesja...";
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mtx);
    m_status = "streaming" + (m_code.empty() ? std::string() : (" (" + m_code + ")"));
    return true;
}

void radar_class::ws_close() {
    HINTERNET ws = nullptr, req = nullptr, conn = nullptr, sess = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mtx);
        ws = (HINTERNET)m_ws;
        req = (HINTERNET)m_ws_req;
        conn = (HINTERNET)m_ws_conn;
        sess = (HINTERNET)m_ws_sess;
        m_ws = m_ws_req = m_ws_conn = m_ws_sess = nullptr;
        m_ws_open = false;
    }

    if (ws) {
        WinHttpWebSocketClose(ws, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
        WinHttpCloseHandle(ws);
    }
    if (req) WinHttpCloseHandle(req);
    if (conn) WinHttpCloseHandle(conn);
    if (sess) WinHttpCloseHandle(sess);
}

bool radar_class::ws_send(const std::string& data) {
    HINTERNET ws = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mtx);
        if (!m_ws_open || !m_ws) return false;
        ws = (HINTERNET)m_ws;
    }

    const DWORD err = WinHttpWebSocketSend(ws, WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
                                           (PVOID)data.data(), (DWORD)data.size());
    if (err != NO_ERROR) { ws_close(); return false; }
    return true;
}

void radar_class::tick() {
    if (!g_features.radar_enabled) {
        ws_close();
        std::lock_guard<std::mutex> lock(m_mtx);
        if (!m_code.empty()) { m_code.clear(); m_ticket.clear(); m_status = "disabled"; }
        return;
    }

    uintptr_t uworld = 0, local_pawn = 0;
    bool in_lobby = true;
    int local_team = 0;
    std::vector<cached_entity> players;
    {
        std::lock_guard<std::mutex> lock(entity_cache.mtx);
        uworld = entity_cache.uworld;
        in_lobby = entity_cache.in_lobby;
        local_pawn = entity_cache.local.player_pawn;
        local_team = entity_cache.local.team_id;
        players = entity_cache.m_players;
    }

    if (!uworld) {
        std::lock_guard<std::mutex> lock(m_mtx);
        m_status = "czekam na gre...";
        return;
    }

    const std::string map = "unknown";

    if (in_lobby && detect_map() == "lobby") {
        if (!ensure_session()) return;
        std::lock_guard<std::mutex> lock(m_mtx);
        m_status = m_code.empty() ? "lobby..." : ("lobby (kod: " + m_code + ")");
        return;
    }

    {
        static uintptr_t seen_world = 0;
        if (uworld != seen_world) {
            seen_world = uworld;
            { std::lock_guard<std::mutex> lock(m_wpn_mtx); m_weapons.clear(); }
            { std::lock_guard<std::mutex> lock(m_plat_mtx); m_plats.clear(); }
            { std::lock_guard<std::mutex> lock(m_pos_mtx); m_pos.clear(); }
        }
    }

    if (!ensure_session()) return;

    // ws_connect/ws_close take m_mtx internally and std::mutex is not recursive:
    // calling them while holding it threw system_error -> abort at match entry.
    bool need_connect = false;
    { std::lock_guard<std::mutex> lock(m_mtx); need_connect = !m_ws_open; }
    if (need_connect && !ws_connect()) return;

    sdk::camera_position radar_cam{};
    const bool have_cam = sdk::g_engine.camera_snapshot(radar_cam) && radar_cam.is_valid;

    static int last_team = 0;
    math::vector3 lpos{};
    math::vector3 lrot{};
    int lteam = local_team;

    if (local_pawn) {
        lpos = sdk::g_engine.get_actor_location(local_pawn);
        lrot = sdk::g_engine.get_actor_rotation(local_pawn);
        if (lteam) last_team = lteam;

        const bool plausible = lpos.is_valid() && !lpos.is_zero() &&
                               std::fabs(lpos.x) < 1e7 && std::fabs(lpos.y) < 1e7;
        if (!plausible && have_cam) { lpos = radar_cam.location; lrot = radar_cam.rotation; }
    } else if (have_cam) {
        lpos = radar_cam.location;
        lrot = radar_cam.rotation;
        lteam = last_team;
    }

    std::string frame;
    frame.reserve(4096);

    char head[256]{};
    snprintf(head, sizeof(head),
             "{\"t\":\"frame\",\"v\":1,\"map\":\"%s\",\"local\":[%.0f,%.0f,%.0f,%.1f,%d],\"players\":[",
             map.c_str(), lpos.x, lpos.y, lpos.z, lrot.y, lteam);
    frame += head;

    const uint64_t now = GetTickCount64();
    bool first = true;

    for (const auto& player : players) {
        if (!player.mesh || !player.pawn) continue;

        math::vector3 pos = sdk::g_engine.get_actor_location(player.pawn);
        math::vector3 rot = sdk::g_engine.get_actor_rotation(player.pawn);

        const bool have_rot = rot.is_valid() && std::fabs(rot.y) <= 360.0;
        float yaw = have_rot ? (float)rot.y : 0.0f;

        const bool plausible = pos.is_valid() && !pos.is_zero();

        if (!plausible) {
            std::lock_guard<std::mutex> lock(m_pos_mtx);
            auto it = m_pos.find(player.pawn);
            if (it == m_pos.end() || now - it->second.t > 1000) {
                if (it != m_pos.end()) m_pos.erase(it);
                continue;
            }
            pos = { it->second.x, it->second.y, it->second.z };
            if (!have_rot) yaw = it->second.yaw;
            it->second.t = now;
        } else {
            std::lock_guard<std::mutex> lock(m_pos_mtx);
            auto it = m_pos.find(player.pawn);
            if (it != m_pos.end() && !have_rot) yaw = it->second.yaw;
            m_pos[player.pawn] = { (float)pos.x, (float)pos.y, (float)pos.z, yaw, now };
        }

        const double dist = lpos.is_zero() ? 0.0 : lpos.distance(pos) / 100.0;

        std::string wname;
        {
            std::lock_guard<std::mutex> lock(m_wpn_mtx);
            auto it = m_weapons.find(player.pawn);
            if (it == m_weapons.end() || now - it->second.second > 2000) {
                std::string resolved;
                if (player.current_weapon) {
                    const uintptr_t wdata = g_driver->read<uintptr_t>(player.current_weapon + offsets::weapon_data);
                    if (wdata) {
                        const int32_t nidx = g_driver->read<int32_t>(wdata + offsets::item_name);
                        if (nidx) resolved = sdk::fname_p::get_fname(nidx);
                    }
                }
                m_weapons[player.pawn] = { resolved, now };
                wname = resolved;
            } else {
                wname = it->second.first;
            }
        }

        int plat = 0;
        if (player.player_state) {
            std::lock_guard<std::mutex> lock(m_plat_mtx);
            auto it = m_plats.find(player.player_state);
            if (it != m_plats.end()) plat = it->second;
            else {
                plat = read_platform_id(player.player_state);
                m_plats[player.player_state] = plat;
            }
        }

        char entry[192]{};
        snprintf(entry, sizeof(entry), "%s[%llu,%.0f,%.0f,%.0f,%.1f,%d,0,%.0f,%d]",
                 first ? "" : ",",
                 (unsigned long long)player.pawn,
                 pos.x, pos.y, pos.z, (double)yaw, player.team_id, dist, plat);
        frame += entry;
        first = false;

        (void)wname;
    }

    frame += "],\"nicks\":{}}";

    if (!ws_send(frame)) {
        std::lock_guard<std::mutex> lock(m_mtx);
        m_status = "reconnect...";
    }
}
