#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <cairo/cairo.h>
#include <pango/pango.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include "config.h"
#include "input-method-unstable-v2-client.h"
#include "telex.h"
#include "virtual-keyboard-unstable-v1-client.h"
#include "wlr-layer-shell-unstable-v1-client.h"

namespace evkey {

// Wayland IME daemon: implements zwp_input_method_v2 (IME side of the
// text-input stack), forwards keys with zwp_virtual_keyboard_v1 and draws the
// candidate bar on a wlr-layer-shell overlay.
class Ime {
public:
    explicit Ime(Shared& shared);
    ~Ime();

    void run();  // blocks; call on its own thread

private:
    struct OutputInfo {
        wl_output* output = nullptr;
        uint32_t global_name = 0;
        std::string name;
        int x = 0, y = 0, w = 0, h = 0;
        int scale = 1;
    };

    // Listener tables are static members so the private callbacks stay private.
    static const wl_registry_listener kRegistryListener;
    static const wl_output_listener kOutputListener;
    static const zwp_input_method_v2_listener kImListener;
    static const zwp_input_method_keyboard_grab_v2_listener kGrabListener;
    static const zwlr_layer_surface_v1_listener kLayerListener;

    // Config sync from the shared state.
    void sync_config();

    // Tear down Wayland state after the connection dies (objects must not be
    // destroyed: they belong to the dead display).
    void reset_wayland_state();

    // Wayland setup.
    bool connect_display();
    static void registry_global(void*, wl_registry*, uint32_t, const char*, uint32_t);
    static void registry_global_remove(void*, wl_registry*, uint32_t);
    static void output_geometry(void*, wl_output*, int32_t, int32_t, int32_t, int32_t, int32_t,
                                const char*, const char*, int32_t);
    static void output_mode(void*, wl_output*, uint32_t, int32_t, int32_t, int32_t);
    static void output_done(void*, wl_output*);
    static void output_scale(void*, wl_output*, int32_t);
    static void output_name(void*, wl_output*, const char*);
    static void output_description(void*, wl_output*, const char*);

    // zwp_input_method_v2.
    static void im_activate(void*, zwp_input_method_v2*);
    static void im_deactivate(void*, zwp_input_method_v2*);
    static void im_surrounding_text(void*, zwp_input_method_v2*, const char*, uint32_t, uint32_t);
    static void im_text_change_cause(void*, zwp_input_method_v2*, uint32_t);
    static void im_content_type(void*, zwp_input_method_v2*, uint32_t, uint32_t);
    static void im_done(void*, zwp_input_method_v2*);
    static void im_unavailable(void*, zwp_input_method_v2*);

    // zwp_input_method_keyboard_grab_v2 (grabbed keyboard).
    static void kb_keymap(void*, zwp_input_method_keyboard_grab_v2*, uint32_t, int32_t,
                          uint32_t);
    static void kb_key(void*, zwp_input_method_keyboard_grab_v2*, uint32_t, uint32_t,
                       uint32_t, uint32_t);
    static void kb_modifiers(void*, zwp_input_method_keyboard_grab_v2*, uint32_t, uint32_t,
                             uint32_t, uint32_t, uint32_t);
    static void kb_repeat_info(void*, zwp_input_method_keyboard_grab_v2*, int32_t, int32_t);

    // Candidate bar.
    static void bar_configure(void*, zwlr_layer_surface_v1*, uint32_t, uint32_t, uint32_t);
    static void bar_closed(void*, zwlr_layer_surface_v1*);

    void handle_key(uint32_t time, uint32_t key, uint32_t state);
    void apply_preedit();
    void commit_text(const std::string& text);
    bool toggle_pressed(xkb_keysym_t sym, bool ctrl, bool alt, bool shift);
    void toggle_enabled();

    bool hypr_cursor(int& x, int& y, std::string& monitor);
    OutputInfo* output_for_cursor(int x, int y, const std::string& monitor);

    void bar_show(const std::string& text, const std::string& hint);
    void bar_hide();
    void bar_ensure_surface(wl_output* output);
    void bar_destroy_surface();
    void bar_layout_size(const std::string& text, const std::string& hint, int& w, int& h);
    void bar_draw();
    void bar_position(int text_w, int text_h);

    Shared& shared_;
    TelexEngine engine_;

    wl_display* display_ = nullptr;
    wl_registry* registry_ = nullptr;
    wl_compositor* compositor_ = nullptr;
    wl_shm* shm_ = nullptr;
    wl_seat* seat_ = nullptr;
    zwp_input_method_manager_v2* im_manager_ = nullptr;
    zwp_input_method_v2* im_ = nullptr;
    zwp_virtual_keyboard_manager_v1* vkbd_manager_ = nullptr;
    zwp_virtual_keyboard_v1* vkbd_ = nullptr;
    zwlr_layer_shell_v1* layer_shell_ = nullptr;
    std::vector<OutputInfo> outputs_;

    zwp_input_method_keyboard_grab_v2* keyboard_grab_ = nullptr;
    xkb_context* xkb_ctx_ = nullptr;
    xkb_keymap* xkb_keymap_ = nullptr;
    xkb_state* xkb_state_ = nullptr;
    bool vkbd_keymap_sent_ = false;
    uint32_t done_count_ = 0;
    std::array<bool, 256> consumed_press_{};

    bool active_ = false;
    bool unavailable_ = false;
    std::string last_preedit_;

    // Candidate bar state.
    wl_surface* bar_surface_ = nullptr;
    zwlr_layer_surface_v1* bar_layer_ = nullptr;
    wl_output* bar_output_ = nullptr;
    wl_buffer* bar_buffer_ = nullptr;
    wl_shm_pool* bar_pool_ = nullptr;
    void* bar_data_ = nullptr;
    size_t bar_data_size_ = 0;
    cairo_surface_t* bar_cairo_ = nullptr;
    bool bar_configured_ = false;
    bool bar_visible_ = false;
    int bar_w_ = 0, bar_h_ = 0;      // requested logical size
    int bar_buf_w_ = 0, bar_buf_h_ = 0;  // allocated buffer (device px)
    int bar_scale_ = 1;
    std::string bar_text_;
    std::string bar_hint_;
};

}  // namespace evkey
