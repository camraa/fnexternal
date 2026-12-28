#pragma once

#include <Windows.h>
#include <cstdint>
#include <string>
#include <vector>

class config_class {
public:
    auto save(int slot) -> bool;
    auto load(int slot) -> bool;

    auto save_named(const std::string& name) -> bool;
    auto load_named(const std::string& name) -> bool;
    auto remove_named(const std::string& name) -> bool;
    auto list() -> std::vector<std::string>;

    static std::string sanitize_name(const std::string& raw);

private:
    auto save_path(const std::string& path) -> bool;
    auto load_path(const std::string& path) -> bool;
    auto get_config_path(int slot) -> std::string;
    auto get_named_path(const std::string& name) -> std::string;
    auto get_config_dir() -> std::string;
};

inline config_class g_config;
