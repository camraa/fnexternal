#pragma once

#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <unordered_map>
#include <Windows.h>

class radar_class {
public:
    void start();
    void stop();
    std::string get_code();
    std::string get_status();
    std::string get_map();

private:
    void worker();
    void tick();

    bool http_post(const std::string& path, const std::string& body, const std::string& cookie,
                   int& status_out, std::string& body_out, std::string& set_cookie_out);
    bool ensure_session();
    bool ws_connect();
    void ws_close();
    bool ws_send(const std::string& data);
    bool ws_drain_hello();
    std::string detect_map();

    std::thread m_worker;
    std::atomic<bool> m_running{ false };
    std::mutex m_mtx;
    std::string m_code, m_ticket, m_status{ "disabled" }, m_map{ "unknown" };

    void* m_ws{ nullptr };
    void* m_ws_req{ nullptr };
    void* m_ws_conn{ nullptr };
    void* m_ws_sess{ nullptr };
    bool m_ws_open{ false };

    std::string m_cached_map{ "unknown" };
    uint64_t m_cached_map_at{ 0 };

    std::mutex m_wpn_mtx;
    std::unordered_map<uintptr_t, std::pair<std::string, uint64_t>> m_weapons;

    std::mutex m_plat_mtx;
    std::unordered_map<uintptr_t, int> m_plats;

    struct radar_pos { float x, y, z, yaw; uint64_t t; };
    std::mutex m_pos_mtx;
    std::unordered_map<uintptr_t, radar_pos> m_pos;
};

inline radar_class g_radar;
