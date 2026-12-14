#include "ime.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include <json-c/json.h>
#include <pango/pangocairo.h>
#include <wayland-client.h>

#include "input-method-unstable-v2-client.h"
#include "virtual-keyboard-unstable-v1-client.h"
#include "wlr-layer-shell-unstable-v1-client.h"

namespace evkey {
namespace {

constexpr int kBarPad = 12;
constexpr int kBarGap = 14;
constexpr double kBarFontPt = 10.5;
constexpr int kBarRadius = 7;
constexpr uint32_t kLayerOverlay = 3;
constexpr uint32_t kAnchorTopLeft = 1 | 4;

std::string hypr_ipc(const std::string& cmd) {
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    const char* sig = std::getenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (!runtime || !sig) return {};
    const std::string path = std::string(runtime) + "/hypr/" + sig + "/.socket.sock";

    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return {};
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ::close(fd);
        return {};
    }
    if (::write(fd, cmd.data(), cmd.size()) < 0) {
        ::close(fd);
        return {};
    }
    std::string out;
    char buf[4096];
    ssize_t n;
    while ((n = ::read(fd, buf, sizeof(buf))) > 0) out.append(buf, static_cast<size_t>(n));
    ::close(fd);
    return out;
}

json_object* parse_json(const std::string& s) {
    if (s.empty()) return nullptr;
    return json_tokener_parse(s.c_str());
}

void set_status(Shared& shared, const std::string& text, bool ready) {
    std::lock_guard<std::mutex> lock(shared.mutex);
    shared.status = text;
    shared.ime_ready = ready;
}

}  // namespace

const wl_registry_listener Ime::kRegistryListener = {
    Ime::registry_global, Ime::registry_global_remove};

const wl_output_listener Ime::kOutputListener = {
    Ime::output_geometry, Ime::output_mode, Ime::output_done, Ime::output_scale,
    Ime::output_name, Ime::output_description};

const zwp_input_method_v2_listener Ime::kImListener = {
    Ime::im_activate, Ime::im_deactivate, Ime::im_surrounding_text,
    Ime::im_text_change_cause, Ime::im_content_type, Ime::im_done,
    Ime::im_unavailable};

const zwp_input_method_keyboard_grab_v2_listener Ime::kGrabListener = {
    Ime::kb_keymap, Ime::kb_key, Ime::kb_modifiers, Ime::kb_repeat_info};

const zwlr_layer_surface_v1_listener Ime::kLayerListener = {
    Ime::bar_configure, Ime::bar_closed};

Ime::Ime(Shared& shared) : shared_(shared), engine_() {}

Ime::~Ime() {}

void Ime::sync_config() {
    bool reload = false;
    std::string macro_file;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        engine_.set_tone_style(shared_.cfg.tone_style);
        engine_.set_method(shared_.cfg.method);
        engine_.set_macros_enabled(shared_.cfg.macros_enabled);
        if (shared_.macros_dirty) {
            shared_.macros_dirty = false;
            reload = true;
            macro_file = shared_.cfg.macro_file;
        }
    }
    if (reload) engine_.load_macros(macro_file);
}

bool Ime::connect_display() {
    display_ = wl_display_connect(nullptr);
    if (!display_) {
        set_status(shared_, "Không kết nối được Wayland", false);
        return false;
    }
    registry_ = wl_display_get_registry(display_);
    wl_registry_add_listener(registry_, &kRegistryListener, this);
    wl_display_roundtrip(display_);
    wl_display_roundtrip(display_);  // pick up output events

    if (!seat_ || !compositor_ || !shm_ || !im_manager_ || !vkbd_manager_) {
        std::string missing;
        if (!seat_) missing += "wl_seat ";
        if (!compositor_) missing += "wl_compositor ";
        if (!shm_) missing += "wl_shm ";
        if (!im_manager_) missing += "zwp_input_method_manager_v2 ";
        if (!vkbd_manager_) missing += "zwp_virtual_keyboard_manager_v1 ";
        set_status(shared_, "Thiếu giao thức: " + missing, false);
        wl_display_disconnect(display_);
        display_ = nullptr;
        return false;
    }

    im_ = zwp_input_method_manager_v2_get_input_method(im_manager_, seat_);
    zwp_input_method_v2_add_listener(im_, &kImListener, this);
    vkbd_ = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(vkbd_manager_, seat_);
    xkb_ctx_ = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    wl_display_roundtrip(display_);
    return true;
}

void Ime::run() {
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        engine_.set_tone_style(shared_.cfg.tone_style);
        engine_.set_method(shared_.cfg.method);
        engine_.set_macros_enabled(shared_.cfg.macros_enabled);
        engine_.load_macros(shared_.cfg.macro_file);
    }
    for (;;) {
        unavailable_ = false;
        if (!connect_display()) {
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }
        // "unavailable" can arrive during connect_display's roundtrip.
        if (!unavailable_) set_status(shared_, "EVKey đang chạy", true);
        while (!unavailable_ && wl_display_dispatch(display_) >= 0) {
        }
        const bool denied = unavailable_;
        reset_wayland_state();
        wl_display_disconnect(display_);
        display_ = nullptr;
        if (!denied) set_status(shared_, "Mất kết nối Wayland", false);
        std::this_thread::sleep_for(std::chrono::seconds(3));
    }
}

void Ime::reset_wayland_state() {
    // Objects belong to the dead display: null them, never destroy them.
    registry_ = nullptr;
    compositor_ = nullptr;
    shm_ = nullptr;
    seat_ = nullptr;
    im_manager_ = nullptr;
    im_ = nullptr;
    vkbd_manager_ = nullptr;
    vkbd_ = nullptr;
    layer_shell_ = nullptr;
    keyboard_grab_ = nullptr;
    outputs_.clear();

    bar_surface_ = nullptr;
    bar_layer_ = nullptr;
    bar_output_ = nullptr;
    bar_buffer_ = nullptr;
    bar_pool_ = nullptr;
    if (bar_cairo_) {
        cairo_surface_destroy(bar_cairo_);
        bar_cairo_ = nullptr;
    }
    if (bar_data_) {
        ::munmap(bar_data_, bar_data_size_);
        bar_data_ = nullptr;
    }
    bar_data_size_ = 0;
    bar_buf_w_ = bar_buf_h_ = 0;
    bar_configured_ = false;
    bar_visible_ = false;

    active_ = false;
    vkbd_keymap_sent_ = false;
    done_count_ = 0;
    consumed_press_.fill(false);
    engine_.reset();
    last_preedit_.clear();
}

// ---------------------------------------------------------------- registry

void Ime::registry_global(void* data, wl_registry* registry, uint32_t name,
                          const char* interface, uint32_t version) {
    auto* self = static_cast<Ime*>(data);
    if (std::strcmp(interface, wl_seat_interface.name) == 0) {
        self->seat_ = static_cast<wl_seat*>(
            wl_registry_bind(registry, name, &wl_seat_interface, std::min(version, 7u)));
    } else if (std::strcmp(interface, wl_compositor_interface.name) == 0) {
        self->compositor_ = static_cast<wl_compositor*>(
            wl_registry_bind(registry, name, &wl_compositor_interface, std::min(version, 4u)));
    } else if (std::strcmp(interface, wl_shm_interface.name) == 0) {
        self->shm_ = static_cast<wl_shm*>(
            wl_registry_bind(registry, name, &wl_shm_interface, 1));
    } else if (std::strcmp(interface, zwp_input_method_manager_v2_interface.name) == 0) {
        self->im_manager_ = static_cast<zwp_input_method_manager_v2*>(wl_registry_bind(
            registry, name, &zwp_input_method_manager_v2_interface, std::min(version, 1u)));
    } else if (std::strcmp(interface, zwp_virtual_keyboard_manager_v1_interface.name) == 0) {
        self->vkbd_manager_ = static_cast<zwp_virtual_keyboard_manager_v1*>(wl_registry_bind(
            registry, name, &zwp_virtual_keyboard_manager_v1_interface, 1));
    } else if (std::strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
        self->layer_shell_ = static_cast<zwlr_layer_shell_v1*>(wl_registry_bind(
            registry, name, &zwlr_layer_shell_v1_interface, std::min(version, 4u)));
    } else if (std::strcmp(interface, wl_output_interface.name) == 0 && self->outputs_.size() < 8) {
        OutputInfo info;
        info.global_name = name;
        info.output = static_cast<wl_output*>(
            wl_registry_bind(registry, name, &wl_output_interface, std::min(version, 4u)));
        wl_output_add_listener(info.output, &kOutputListener, self);
        self->outputs_.push_back(info);
    }
}

void Ime::registry_global_remove(void*, wl_registry*, uint32_t) {}

// ------------------------------------------------------------------ output

void Ime::output_geometry(void* data, wl_output* output, int32_t x, int32_t y,
                          int32_t, int32_t, int32_t, const char*, const char*, int32_t) {
    auto* self = static_cast<Ime*>(data);
    for (auto& info : self->outputs_) {
        if (info.output == output) {
            info.x = x;
            info.y = y;
        }
    }
}

void Ime::output_mode(void* data, wl_output* output, uint32_t, int32_t w, int32_t h,
                      int32_t) {
    auto* self = static_cast<Ime*>(data);
    for (auto& info : self->outputs_) {
        if (info.output == output) {
            info.w = w;
            info.h = h;
        }
    }
}

void Ime::output_done(void*, wl_output*) {}

void Ime::output_scale(void* data, wl_output* output, int32_t factor) {
    auto* self = static_cast<Ime*>(data);
    for (auto& info : self->outputs_) {
        if (info.output == output) info.scale = factor > 0 ? factor : 1;
    }
}

void Ime::output_name(void* data, wl_output* output, const char* name) {
    auto* self = static_cast<Ime*>(data);
    for (auto& info : self->outputs_) {
        if (info.output == output) info.name = name ? name : "";
    }
}

void Ime::output_description(void*, wl_output*, const char*) {}

// ------------------------------------------------------------ input method

void Ime::im_activate(void* data, zwp_input_method_v2*) {
    auto* self = static_cast<Ime*>(data);
    self->active_ = true;
    if (!self->keyboard_grab_) {
        self->keyboard_grab_ = zwp_input_method_v2_grab_keyboard(self->im_);
        if (self->keyboard_grab_) {
            zwp_input_method_keyboard_grab_v2_add_listener(self->keyboard_grab_,
                                                           &kGrabListener, self);
        }
    }
}

void Ime::im_deactivate(void* data, zwp_input_method_v2*) {
    auto* self = static_cast<Ime*>(data);
    self->active_ = false;
    if (self->keyboard_grab_) {
        zwp_input_method_keyboard_grab_v2_release(self->keyboard_grab_);
        self->keyboard_grab_ = nullptr;
    }
    self->engine_.reset();
    self->last_preedit_.clear();
    self->bar_hide();
}

void Ime::im_surrounding_text(void*, zwp_input_method_v2*, const char*, uint32_t, uint32_t) {}
void Ime::im_text_change_cause(void*, zwp_input_method_v2*, uint32_t) {}
void Ime::im_content_type(void*, zwp_input_method_v2*, uint32_t, uint32_t) {}
void Ime::im_done(void* data, zwp_input_method_v2*) {
    auto* self = static_cast<Ime*>(data);
    ++self->done_count_;
}

void Ime::im_unavailable(void* data, zwp_input_method_v2*) {
    auto* self = static_cast<Ime*>(data);
    self->unavailable_ = true;
    set_status(self->shared_,
               "[X] IME khác đang giữ chỗ. Tắt IME đó, EVKey sẽ tự thử lại.",
               false);
}

// ---------------------------------------------------------------- keyboard

void Ime::kb_keymap(void* data, zwp_input_method_keyboard_grab_v2*, uint32_t format,
                    int32_t fd, uint32_t size) {
    auto* self = static_cast<Ime*>(data);
    if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
        ::close(fd);
        return;
    }
    void* map = ::mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (map == MAP_FAILED) {
        ::close(fd);
        return;
    }
    if (self->xkb_keymap_) xkb_keymap_unref(self->xkb_keymap_);
    if (self->xkb_state_) xkb_state_unref(self->xkb_state_);
    self->xkb_keymap_ = xkb_keymap_new_from_string(
        self->xkb_ctx_, static_cast<const char*>(map), XKB_KEYMAP_FORMAT_TEXT_V1,
        XKB_KEYMAP_COMPILE_NO_FLAGS);
    self->xkb_state_ = self->xkb_keymap_ ? xkb_state_new(self->xkb_keymap_) : nullptr;
    ::munmap(map, size);

    if (self->vkbd_ && self->xkb_keymap_ && !self->vkbd_keymap_sent_) {
        const int dup_fd = ::dup(fd);
        if (dup_fd >= 0) {
            zwp_virtual_keyboard_v1_keymap(self->vkbd_, format, dup_fd, size);
            ::close(dup_fd);
            self->vkbd_keymap_sent_ = true;
        }
    }
    ::close(fd);
}

void Ime::kb_key(void* data, zwp_input_method_keyboard_grab_v2*, uint32_t serial,
                 uint32_t time, uint32_t key, uint32_t state) {
    (void)serial;
    auto* self = static_cast<Ime*>(data);
    self->handle_key(time, key, state);
}

void Ime::kb_modifiers(void* data, zwp_input_method_keyboard_grab_v2*, uint32_t serial,
                       uint32_t depressed, uint32_t latched, uint32_t locked,
                       uint32_t group) {
    (void)serial;
    auto* self = static_cast<Ime*>(data);
    if (self->xkb_state_) {
        xkb_state_update_mask(self->xkb_state_, depressed, latched, locked, 0, 0, group);
    }
    if (self->vkbd_) {
        zwp_virtual_keyboard_v1_modifiers(self->vkbd_, depressed, latched, locked, group);
    }
}

void Ime::kb_repeat_info(void*, zwp_input_method_keyboard_grab_v2*, int32_t, int32_t) {}

// ------------------------------------------------------------ key handling

bool Ime::toggle_pressed(xkb_keysym_t sym, bool ctrl, bool alt, bool) {
    std::string key;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        key = shared_.cfg.toggle_key;
    }
    if (key == "ctrl+space") return ctrl && !alt && sym == XKB_KEY_space;
    if (key == "alt+z") return alt && !ctrl && sym == XKB_KEY_z;
    if (key == "ctrl+shift") return ctrl && (sym == XKB_KEY_Shift_L || sym == XKB_KEY_Shift_R);
    return false;
}

void Ime::toggle_enabled() {
    Config copy;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        shared_.cfg.enabled = !shared_.cfg.enabled;
        copy = shared_.cfg;
    }
    save_config(copy);
    engine_.reset();
    commit_text("");
}

void Ime::handle_key(uint32_t time, uint32_t key, uint32_t state) {
    const bool pressed = state == WL_KEYBOARD_KEY_STATE_PRESSED;
    const bool consumed_release = key < 256 && !pressed && consumed_press_[key];

    if (!xkb_state_) return;
    const xkb_keysym_t sym = xkb_state_key_get_one_sym(xkb_state_, key + 8);
    const bool ctrl = xkb_state_mod_name_is_active(
                          xkb_state_, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0;
    const bool alt = xkb_state_mod_name_is_active(
                         xkb_state_, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0;
    const bool shift = xkb_state_mod_name_is_active(
                           xkb_state_, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0;
    const bool super = xkb_state_mod_name_is_active(
                           xkb_state_, XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE) > 0;

    if (pressed && toggle_pressed(sym, ctrl, alt, shift)) {
        if (key < 256) consumed_press_[key] = true;
        toggle_enabled();
        return;
    }
    if (consumed_release) {
        consumed_press_[key] = false;
        return;
    }

    sync_config();
    bool enabled;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        enabled = shared_.cfg.enabled;
    }

    auto forward = [&]() {
        if (!vkbd_) return;
        uint32_t dep = 0, lat = 0, lock = 0, group = 0;
        if (xkb_state_) {
            dep = xkb_state_serialize_mods(xkb_state_, XKB_STATE_MODS_DEPRESSED);
            lat = xkb_state_serialize_mods(xkb_state_, XKB_STATE_MODS_LATCHED);
            lock = xkb_state_serialize_mods(xkb_state_, XKB_STATE_MODS_LOCKED);
            group = xkb_state_serialize_layout(xkb_state_, XKB_STATE_LAYOUT_EFFECTIVE);
        }
        zwp_virtual_keyboard_v1_modifiers(vkbd_, dep, lat, lock, group);
        zwp_virtual_keyboard_v1_key(vkbd_, time, key, state);
    };

    if (!enabled || ctrl || alt || super) {
        if (!engine_.empty()) commit_text(engine_.commit_on_boundary());
        forward();
        return;
    }

    if (!pressed) {
        forward();
        return;
    }

    char buf[8] = {0};
    const int n = xkb_state_key_get_utf8(xkb_state_, key + 8, buf, sizeof(buf) - 1);

    if (n == 1 && std::isalpha(static_cast<unsigned char>(buf[0]))) {
        engine_.feed(static_cast<unsigned char>(buf[0]));
        apply_preedit();
        if (key < 256) consumed_press_[key] = true;
        return;
    }
    if (n == 1 && engine_.method() == InputMethod::Vni && buf[0] >= '0' && buf[0] <= '9') {
        engine_.feed(static_cast<unsigned char>(buf[0]));
        apply_preedit();
        if (key < 256) consumed_press_[key] = true;
        return;
    }
    if (sym == XKB_KEY_BackSpace && !engine_.empty()) {
        engine_.backspace();
        apply_preedit();
        if (key < 256) consumed_press_[key] = true;
        return;
    }
    if (sym == XKB_KEY_Escape && !engine_.empty()) {
        engine_.reset();
        apply_preedit();
        if (key < 256) consumed_press_[key] = true;
        return;
    }

    if (!engine_.empty()) commit_text(engine_.commit_on_boundary());
    forward();
}

void Ime::apply_preedit() {
    const std::string text = engine_.preedit();
    if (text == last_preedit_) return;
    last_preedit_ = text;
    if (im_) {
        zwp_input_method_v2_set_preedit_string(im_, text.c_str(), -1, -1);
        zwp_input_method_v2_commit(im_, done_count_);
    }
    if (text.empty()) {
        bar_hide();
    } else {
        bar_show(text, engine_.macro_suggestion());
    }
}

void Ime::commit_text(const std::string& text) {
    if (im_) {
        zwp_input_method_v2_set_preedit_string(im_, "", -1, -1);
        if (!text.empty()) zwp_input_method_v2_commit_string(im_, text.c_str());
        zwp_input_method_v2_commit(im_, done_count_);
    }
    last_preedit_.clear();
    bar_hide();
}

// ------------------------------------------------------- Hyprland position

bool Ime::hypr_cursor(int& x, int& y, std::string& monitor) {
    json_object* root = parse_json(hypr_ipc("j/cursorpos"));
    if (!root) return false;
    json_object* jx = nullptr;
    json_object* jy = nullptr;
    bool ok = json_object_object_get_ex(root, "x", &jx) &&
              json_object_object_get_ex(root, "y", &jy);
    if (ok) {
        x = json_object_get_int(jx);
        y = json_object_get_int(jy);
    }
    json_object_put(root);

    json_object* monitors = parse_json(hypr_ipc("j/monitors"));
    if (monitors) {
        const size_t count = json_object_array_length(monitors);
        for (size_t i = 0; i < count; ++i) {
            json_object* m = json_object_array_get_idx(monitors, i);
            json_object *jmx = nullptr, *jmy = nullptr, *jmw = nullptr, *jmh = nullptr,
                        *jname = nullptr;
            if (!json_object_object_get_ex(m, "x", &jmx)) continue;
            json_object_object_get_ex(m, "y", &jmy);
            json_object_object_get_ex(m, "width", &jmw);
            json_object_object_get_ex(m, "height", &jmh);
            json_object_object_get_ex(m, "name", &jname);
            const int mx = json_object_get_int(jmx);
            const int my = jmy ? json_object_get_int(jmy) : 0;
            const int mw = jmw ? json_object_get_int(jmw) : 1920;
            const int mh = jmh ? json_object_get_int(jmh) : 1080;
            if (x >= mx && x < mx + mw && y >= my && y < my + mh) {
                monitor = jname ? json_object_get_string(jname) : "";
                break;
            }
        }
        json_object_put(monitors);
    }
    return ok;
}

Ime::OutputInfo* Ime::output_for_cursor(int x, int y, const std::string& monitor) {
    if (!monitor.empty()) {
        for (auto& info : outputs_) {
            if (info.name == monitor) return &info;
        }
    }
    for (auto& info : outputs_) {
        if (info.w > 0 && x >= info.x && x < info.x + info.w && y >= info.y &&
            y < info.y + info.h) {
            return &info;
        }
    }
    return outputs_.empty() ? nullptr : &outputs_.front();
}

// ------------------------------------------------------------ candidate bar

void Ime::bar_layout_size(const std::string& text, const std::string& hint, int& w, int& h) {
    cairo_surface_t* tmp = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    cairo_t* cr = cairo_create(tmp);
    PangoLayout* layout = pango_cairo_create_layout(cr);

    PangoFontDescription* bold = pango_font_description_from_string("Noto Sans");
    pango_font_description_set_size(bold, static_cast<int>(kBarFontPt * PANGO_SCALE));
    pango_font_description_set_weight(bold, PANGO_WEIGHT_BOLD);
    pango_layout_set_font_description(layout, bold);

    int tw = 0, th = 0;
    pango_layout_set_text(layout, text.c_str(), -1);
    pango_layout_get_pixel_size(layout, &tw, &th);

    int hw = 0, hh = 0;
    if (!hint.empty()) {
        PangoFontDescription* normal = pango_font_description_from_string("Noto Sans");
        pango_font_description_set_size(normal, static_cast<int>(kBarFontPt * PANGO_SCALE));
        pango_layout_set_font_description(layout, normal);
        pango_layout_set_text(layout, ("→ " + hint).c_str(), -1);
        pango_layout_get_pixel_size(layout, &hw, &hh);
        pango_font_description_free(normal);
    }

    w = kBarPad * 2 + tw + (hw ? kBarGap + hw : 0);
    h = kBarPad * 2 + std::max(th, hh ? hh : th);
    w = std::max(w, 48);
    h = std::max(h, 28);

    pango_font_description_free(bold);
    g_object_unref(layout);
    cairo_destroy(cr);
    cairo_surface_destroy(tmp);
}

void Ime::bar_ensure_surface(wl_output* output) {
    bar_destroy_surface();
    bar_output_ = output;
    bar_surface_ = wl_compositor_create_surface(compositor_);
    if (!bar_surface_) return;
    wl_surface_set_buffer_scale(bar_surface_, bar_scale_);

    wl_region* region = wl_compositor_create_region(compositor_);
    wl_surface_set_input_region(bar_surface_, region);
    wl_region_destroy(region);

    bar_layer_ = zwlr_layer_shell_v1_get_layer_surface(
        layer_shell_, bar_surface_, output, kLayerOverlay, "evkey-candidate");
    if (!bar_layer_) return;
    zwlr_layer_surface_v1_add_listener(bar_layer_, &kLayerListener, this);
    zwlr_layer_surface_v1_set_keyboard_interactivity(bar_layer_, 0);
    zwlr_layer_surface_v1_set_anchor(bar_layer_, kAnchorTopLeft);
    zwlr_layer_surface_v1_set_exclusive_zone(bar_layer_, -1);
    zwlr_layer_surface_v1_set_size(bar_layer_, static_cast<uint32_t>(bar_w_),
                                   static_cast<uint32_t>(bar_h_));
    zwlr_layer_surface_v1_set_margin(bar_layer_, 0, 0, 0, 0);
    bar_configured_ = false;
    wl_surface_commit(bar_surface_);
}

void Ime::bar_destroy_surface() {
    if (bar_layer_) {
        zwlr_layer_surface_v1_destroy(bar_layer_);
        bar_layer_ = nullptr;
    }
    if (bar_surface_) {
        wl_surface_destroy(bar_surface_);
        bar_surface_ = nullptr;
    }
    bar_configured_ = false;
    bar_output_ = nullptr;
}

void Ime::bar_position(int text_w, int text_h) {
    (void)text_w;
    (void)text_h;
    if (!bar_layer_) return;

    int cx = 0, cy = 0;
    std::string monitor;
    const bool hypr = hypr_cursor(cx, cy, monitor);
    OutputInfo* info = hypr ? output_for_cursor(cx, cy, monitor) : nullptr;
    if (!info && !outputs_.empty()) info = &outputs_.front();

    int left = 0, top = 0;
    const int out_w = info && info->w > 0 ? info->w : 1920;
    const int out_h = info && info->h > 0 ? info->h : 1080;
    if (hypr) {
        const int ox = info ? info->x : 0;
        const int oy = info ? info->y : 0;
        left = (cx - ox) - bar_w_ / 2;
        top = (cy - oy) + 26;
    } else {
        left = (out_w - bar_w_) / 2;
        top = out_h - bar_h_ - 72;
    }
    left = std::clamp(left, 8, std::max(8, out_w - bar_w_ - 8));
    top = std::clamp(top, 8, std::max(8, out_h - bar_h_ - 8));
    zwlr_layer_surface_v1_set_margin(bar_layer_, top, 0, 0, left);
}

void Ime::bar_show(const std::string& text, const std::string& hint) {
    if (!layer_shell_ || !compositor_ || !shm_) return;
    bar_text_ = text;
    bar_hint_ = hint;
    bar_visible_ = true;

    int w = 0, h = 0;
    bar_layout_size(text, hint, w, h);

    int cx = 0, cy = 0;
    std::string monitor;
    const bool hypr = hypr_cursor(cx, cy, monitor);
    OutputInfo* info = hypr ? output_for_cursor(cx, cy, monitor) : nullptr;
    if (!info && !outputs_.empty()) info = &outputs_.front();
    wl_output* target = info ? info->output : nullptr;
    const int scale = info ? std::max(1, info->scale) : 1;

    const bool size_changed = (w != bar_w_ || h != bar_h_);
    bar_w_ = w;
    bar_h_ = h;

    if (!bar_surface_ || bar_output_ != target || scale != bar_scale_) {
        bar_scale_ = scale;
        bar_ensure_surface(target);
        bar_position(w, h);
        if (bar_surface_) wl_surface_commit(bar_surface_);
        return;
    }
    if (size_changed) {
        bar_configured_ = false;
        zwlr_layer_surface_v1_set_size(bar_layer_, static_cast<uint32_t>(w),
                                       static_cast<uint32_t>(h));
        bar_position(w, h);
        wl_surface_commit(bar_surface_);
        return;
    }
    bar_position(w, h);
    wl_surface_commit(bar_surface_);
    if (bar_configured_) bar_draw();
}

void Ime::bar_hide() {
    bar_visible_ = false;
    // Attaching NULL unmaps the layer surface, which Hyprland marks as unconfigured
    // and only reconfigures on a size change; re-attaching at the same size then
    // raises a fatal protocol error and kills the IME connection. Destroy instead.
    bar_destroy_surface();
}

void Ime::bar_configure(void* data, zwlr_layer_surface_v1* layer, uint32_t serial,
                        uint32_t width, uint32_t height) {
    auto* self = static_cast<Ime*>(data);
    zwlr_layer_surface_v1_ack_configure(layer, serial);
    if (width > 0) self->bar_w_ = static_cast<int>(width);
    if (height > 0) self->bar_h_ = static_cast<int>(height);
    self->bar_configured_ = true;
    if (self->bar_visible_) self->bar_draw();
}

void Ime::bar_closed(void* data, zwlr_layer_surface_v1*) {
    auto* self = static_cast<Ime*>(data);
    self->bar_destroy_surface();
    self->bar_visible_ = false;
}

void Ime::bar_draw() {
    if (!bar_surface_ || !bar_visible_ || !bar_configured_ || bar_w_ <= 0 || bar_h_ <= 0) {
        return;
    }
    const int pw = bar_w_ * bar_scale_;
    const int ph = bar_h_ * bar_scale_;

    if (pw != bar_buf_w_ || ph != bar_buf_h_ || !bar_buffer_) {
        if (bar_buffer_) {
            wl_buffer_destroy(bar_buffer_);
            bar_buffer_ = nullptr;
        }
        if (bar_cairo_) {
            cairo_surface_destroy(bar_cairo_);
            bar_cairo_ = nullptr;
        }
        if (bar_pool_) {
            wl_shm_pool_destroy(bar_pool_);
            bar_pool_ = nullptr;
        }
        if (bar_data_) {
            ::munmap(bar_data_, bar_data_size_);
            bar_data_ = nullptr;
        }

        const int stride = pw * 4;
        bar_data_size_ = static_cast<size_t>(stride) * static_cast<size_t>(ph);
        const int fd = ::memfd_create("evkey-bar", MFD_CLOEXEC);
        if (fd < 0) return;
        if (::ftruncate(fd, static_cast<off_t>(bar_data_size_)) < 0) {
            ::close(fd);
            return;
        }
        bar_data_ = ::mmap(nullptr, bar_data_size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (bar_data_ == MAP_FAILED) {
            bar_data_ = nullptr;
            ::close(fd);
            return;
        }
        bar_pool_ = wl_shm_create_pool(shm_, fd, static_cast<int32_t>(bar_data_size_));
        bar_buffer_ = wl_shm_pool_create_buffer(bar_pool_, 0, pw, ph, stride,
                                                WL_SHM_FORMAT_ARGB8888);
        wl_shm_pool_destroy(bar_pool_);
        bar_pool_ = nullptr;
        ::close(fd);
        bar_cairo_ = cairo_image_surface_create_for_data(
            static_cast<unsigned char*>(bar_data_), CAIRO_FORMAT_ARGB32, pw, ph, stride);
        bar_buf_w_ = pw;
        bar_buf_h_ = ph;
    }
    if (!bar_cairo_ || !bar_buffer_) return;

    cairo_t* cr = cairo_create(bar_cairo_);
    cairo_scale(cr, bar_scale_, bar_scale_);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    const double w = bar_w_, h = bar_h_;
    const double r = kBarRadius;
    cairo_new_sub_path(cr);
    cairo_arc(cr, w - r, r, r, -M_PI / 2, 0);
    cairo_arc(cr, w - r, h - r, r, 0, M_PI / 2);
    cairo_arc(cr, r, h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, r, r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
    cairo_set_source_rgba(cr, 0.118, 0.118, 0.133, 0.94);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.35, 0.35, 0.40, 1.0);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    PangoLayout* layout = pango_cairo_create_layout(cr);
    PangoFontDescription* bold = pango_font_description_from_string("Noto Sans");
    pango_font_description_set_size(bold, static_cast<int>(kBarFontPt * PANGO_SCALE));
    pango_font_description_set_weight(bold, PANGO_WEIGHT_BOLD);
    pango_layout_set_font_description(layout, bold);
    pango_layout_set_text(layout, bar_text_.c_str(), -1);
    int tw = 0, th = 0;
    pango_layout_get_pixel_size(layout, &tw, &th);
    cairo_set_source_rgba(cr, 0.95, 0.95, 0.95, 1.0);
    cairo_move_to(cr, kBarPad, (h - th) / 2.0);
    pango_cairo_show_layout(cr, layout);

    if (!bar_hint_.empty()) {
        PangoFontDescription* normal = pango_font_description_from_string("Noto Sans");
        pango_font_description_set_size(normal, static_cast<int>(kBarFontPt * PANGO_SCALE));
        pango_layout_set_font_description(layout, normal);
        const std::string hint = "→ " + bar_hint_;
        pango_layout_set_text(layout, hint.c_str(), -1);
        int hw = 0, hh = 0;
        pango_layout_get_pixel_size(layout, &hw, &hh);
        cairo_set_source_rgba(cr, 1.0, 0.84, 0.37, 1.0);
        cairo_move_to(cr, kBarPad + tw + kBarGap, (h - hh) / 2.0);
        pango_cairo_show_layout(cr, layout);
        pango_font_description_free(normal);
    }

    pango_font_description_free(bold);
    g_object_unref(layout);
    cairo_destroy(cr);
    cairo_surface_flush(bar_cairo_);

    wl_surface_attach(bar_surface_, bar_buffer_, 0, 0);
    wl_surface_damage(bar_surface_, 0, 0, bar_w_, bar_h_);
    wl_surface_commit(bar_surface_);
}

}  // namespace evkey
