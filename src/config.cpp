#include "config.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace evkey {

std::string config_dir() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    std::string base;
    if (xdg && *xdg) {
        base = xdg;
    } else {
        const char* home = std::getenv("HOME");
        base = home ? home : ".";
        base += "/.config";
    }
    return base + "/evkey";
}

static std::string config_path() {
    return config_dir() + "/config.ini";
}

std::string default_macro_file() {
    // Prefer a macro file shipped next to the executable (EVKey's format),
    // otherwise keep EVKey's evkmacro.txt name in the config directory.
    const char* exe_dir = std::getenv("EVKEY_BIN_DIR");
    if (exe_dir && *exe_dir) {
        std::string p = std::string(exe_dir) + "/evkmacro.txt";
        if (access(p.c_str(), R_OK) == 0) return p;
    }
    std::string p = config_dir() + "/evkmacro.txt";
    return p;
}

Config load_config() {
    Config cfg;
    cfg.macro_file = default_macro_file();

    std::ifstream file(config_path());
    if (!file.is_open()) return cfg;

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);

        if (key == "enabled") cfg.enabled = value == "1";
        else if (key == "macros") cfg.macros_enabled = value == "1";
        else if (key == "tone_style") cfg.tone_style = value == "old" ? ToneStyle::Old : ToneStyle::Modern;
        else if (key == "method") cfg.method = value == "vni" ? InputMethod::Vni : InputMethod::Telex;
        else if (key == "toggle_key") cfg.toggle_key = value;
        else if (key == "macro_file" && !value.empty()) cfg.macro_file = value;
    }
    return cfg;
}

void save_config(const Config& cfg) {
    const std::string dir = config_dir();
    ::mkdir(dir.c_str(), 0755);

    std::ofstream file(config_path());
    if (!file.is_open()) return;
    file << "enabled=" << (cfg.enabled ? 1 : 0) << "\n";
    file << "macros=" << (cfg.macros_enabled ? 1 : 0) << "\n";
    file << "tone_style=" << (cfg.tone_style == ToneStyle::Old ? "old" : "modern") << "\n";
    file << "method=" << (cfg.method == InputMethod::Vni ? "vni" : "telex") << "\n";
    file << "toggle_key=" << cfg.toggle_key << "\n";
    file << "macro_file=" << cfg.macro_file << "\n";
}

}  // namespace evkey
