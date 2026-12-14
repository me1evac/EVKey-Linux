#pragma once

#include <mutex>
#include <string>

#include "telex.h"

namespace evkey {

struct Config {
    bool enabled = true;
    bool macros_enabled = true;
    ToneStyle tone_style = ToneStyle::Modern;
    InputMethod method = InputMethod::Telex;
    std::string toggle_key = "ctrl+space";  // ctrl+space | alt+z | ctrl+shift | none
    std::string macro_file;                 // resolved at startup
};

// State shared between the ImGui thread and the Wayland IME thread.
struct Shared {
    std::mutex mutex;
    Config cfg;
    bool macros_dirty = false;
    bool ime_ready = false;
    bool show_gui_request = false;  // tray "Option" / left click
    bool quit_request = false;      // tray "Thoát"
    std::string status = "Đang kết nối Wayland...";
};

std::string config_dir();
std::string default_macro_file();
Config load_config();
void save_config(const Config& cfg);

}  // namespace evkey
