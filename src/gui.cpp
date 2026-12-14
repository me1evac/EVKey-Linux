#include "gui.h"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <fontconfig/fontconfig.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <GLFW/glfw3.h>

#include "telex.h"
#include "tray.h"

namespace evkey {
namespace {

void glfw_error_callback(int code, const char* description) {
    std::fprintf(stderr, "GLFW error %d: %s\n", code, description);
}

std::string find_font(const char* pattern) {
    FcPattern* pat = FcNameParse(reinterpret_cast<const FcChar8*>(pattern));
    if (!pat) return {};
    FcConfigSubstitute(nullptr, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult result = FcResultNoMatch;
    FcPattern* match = FcFontMatch(nullptr, pat, &result);
    std::string path;
    if (match) {
        FcChar8* file = nullptr;
        if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file) {
            path = reinterpret_cast<const char*>(file);
        }
        FcPatternDestroy(match);
    }
    FcPatternDestroy(pat);
    return path;
}

void load_vietnamese_font(ImGuiIO& io) {
    // ASCII + Latin-1 + Latin Extended-A (ă ơ ư đ) + Latin Extended Additional
    // (all Vietnamese tone marks).
    static const ImWchar ranges[] = {0x0020, 0x00FF, 0x0100, 0x01FF,
                                     0x1E00, 0x1EFF, 0};
    std::string path = find_font("Noto Sans:style=Regular");
    if (path.empty()) path = find_font("sans-serif");
    if (!path.empty()) {
        if (io.Fonts->AddFontFromFileTTF(path.c_str(), 17.0f, nullptr, ranges)) return;
    }
    io.Fonts->AddFontDefault();
}

void save_from(Shared& shared, const Config& cfg) {
    {
        std::lock_guard<std::mutex> lock(shared.mutex);
        shared.cfg = cfg;
    }
    save_config(cfg);
}

void control_tab(Shared& shared) {
    Config cfg;
    bool ready = false;
    std::string status;
    {
        std::lock_guard<std::mutex> lock(shared.mutex);
        cfg = shared.cfg;
        ready = shared.ime_ready;
        status = shared.status;
    }

    ImGui::Spacing();
    bool changed = false;
    changed |= ImGui::Checkbox("Bật bộ gõ", &cfg.enabled);
    ImGui::SameLine();
    //ImGui::TextDisabled("(bật/tắt nhanh bằng phím tắt ở tab bên cạnh)");
    changed |= ImGui::Checkbox("Bật/Tắt tính năng gõ tắt", &cfg.macros_enabled);

    ImGui::Spacing();
    {
        static const char* const kMethods[] = {"Telex", "VNI"};
        const int current = cfg.method == InputMethod::Vni ? 1 : 0;
        if (ImGui::BeginCombo("Kiểu gõ", kMethods[current])) {
            for (int i = 0; i < 2; ++i) {
                if (ImGui::Selectable(kMethods[i], i == current)) {
                    cfg.method = i == 0 ? InputMethod::Telex : InputMethod::Vni;
                    changed = true;
                }
                if (i == current) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }

    if (cfg.method == InputMethod::Telex) {
        ImGui::Spacing();
        ImGui::SeparatorText("Đặt dấu thanh");
        if (ImGui::RadioButton("Kiểu mới: hòa, thúy",
                               cfg.tone_style == ToneStyle::Modern)) {
            cfg.tone_style = ToneStyle::Modern;
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("Kiểu cũ: hoà, thuý", cfg.tone_style == ToneStyle::Old)) {
            cfg.tone_style = ToneStyle::Old;
            changed = true;
        }
    }

    ImGui::Spacing();
    ImGui::SeparatorText("Gõ tắt");
    ImGui::TextWrapped("File config được lưu ở: %s", cfg.macro_file.c_str());
    if (ImGui::Button("Tải lại tệp gõ tắt")) {
        std::lock_guard<std::mutex> lock(shared.mutex);
        shared.macros_dirty = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(áp dụng từ lần gõ kế tiếp)");

    ImGui::Spacing();
    ImGui::Separator();
    if (ready) {
        ImGui::TextColored(ImVec4(0.40f, 0.85f, 0.45f, 1.0f), "● %s", status.c_str());
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.60f, 0.30f, 1.0f), "● %s", status.c_str());
    }

    if (changed) save_from(shared, cfg);
}

void shortcuts_tab(Shared& shared) {
    Config cfg;
    {
        std::lock_guard<std::mutex> lock(shared.mutex);
        cfg = shared.cfg;
    }

    struct Choice {
        const char* id;
        const char* label;
    };
    static const Choice choices[] = {{"ctrl+space", "Ctrl + Space"},
                                     {"alt+z", "Alt + Z"},
                                     {"ctrl+shift", "Ctrl + Shift"},
                                     {"none", "Không dùng"}};

    int current = 3;  // none
    for (int i = 0; i < 4; ++i) {
        if (cfg.toggle_key == choices[i].id) current = i;
    }

    bool changed = false;
    if (ImGui::BeginCombo("Phím bật/tắt bộ gõ", choices[current].label)) {
        for (int i = 0; i < 4; ++i) {
            const bool selected = (i == current);
            if (ImGui::Selectable(choices[i].label, selected)) {
                cfg.toggle_key = choices[i].id;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Phím tắt được xử lý trong mọi ứng dụng khi bộ gõ đang chạy.");

    // ImGui::Spacing();
    // ImGui::SeparatorText("Quy tắc Telex");
    // ImGui::TextUnformatted("s = sắc    f = huyền    r = hỏi    x = ngã    j = nặng    z = bỏ dấu");
    // ImGui::TextUnformatted("aa = â    ee = ê    oo = ô    w = ă / ơ / ư    dd = đ");
    // ImGui::TextUnformatted("Gõ hai lần dấu thanh để hủy dấu (ví dụ: ass = as).");

    // ImGui::Spacing();
    // ImGui::SeparatorText("Gõ tắt");
    // ImGui::TextUnformatted("Gõ tắt viết tắt rồi cách: ví dụ  vn<Space>  →  Việt Nam");
    // ImGui::TextUnformatted("Mỗi dòng trong evkmacro.txt:  viết_tắt||nội_dung");
    // ImGui::TextUnformatted("Bộ gõ sẽ hiện gợi ý mở rộng trên thanh ứng viên trước khi cách.");

    ImGui::Spacing();
    ImGui::SeparatorText("Quản lý gõ tắt");
    ImGui::TextWrapped("%s", cfg.macro_file.c_str());

    static MacroList macros;
    static std::string list_path;
    static char trigger[40] = "";
    static char expansion[240] = "";
    static std::string macro_error;
    if (list_path != cfg.macro_file) {
        macros = read_macros(cfg.macro_file);
        list_path = cfg.macro_file;
    }

    ImGui::SetNextItemWidth(110);
    ImGui::InputTextWithHint("##trigger", "Viết tắt", trigger, sizeof trigger);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(260);
    ImGui::InputTextWithHint("##expansion", "Nội dung thay thế", expansion,
                             sizeof expansion);
    ImGui::SameLine();
    if (ImGui::Button("Thêm")) {
        std::string t(trigger);
        for (char& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const std::string e(expansion);
        bool valid = !t.empty() && !e.empty() && t.size() <= 32 && e.size() < 200;
        for (char c : t) {
            if (!std::isalnum(static_cast<unsigned char>(c))) valid = false;
        }
        if (!valid) {
            macro_error = "Viết tắt chỉ gồm chữ/số, nội dung không được trống.";
        } else {
            bool replaced = false;
            for (auto& m : macros) {
                if (m.first == t) {
                    m.second = e;
                    replaced = true;
                }
            }
            if (!replaced) macros.emplace_back(t, e);
            if (write_macros(cfg.macro_file, macros)) {
                {
                    std::lock_guard<std::mutex> lock(shared.mutex);
                    shared.macros_dirty = true;
                }
                trigger[0] = expansion[0] = 0;
                macro_error.clear();
            } else {
                macro_error = "Không ghi được tệp gõ tắt.";
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Tải lại")) {
        macros = read_macros(cfg.macro_file);
        std::lock_guard<std::mutex> lock(shared.mutex);
        shared.macros_dirty = true;
    }
    if (!macro_error.empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", macro_error.c_str());
    }

    int remove = -1;
    if (ImGui::BeginTable("##macros", 3,
                          ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Viết tắt", ImGuiTableColumnFlags_WidthFixed, 100.0f);
        ImGui::TableSetupColumn("Nội dung");
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 50.0f);
        ImGui::TableHeadersRow();
        for (int i = 0; i < static_cast<int>(macros.size()); ++i) {
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(macros[i].first.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(macros[i].second.c_str());
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("[X]")) remove = i;
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (remove >= 0) {
        macros.erase(macros.begin() + remove);
        if (write_macros(cfg.macro_file, macros)) {
            std::lock_guard<std::mutex> lock(shared.mutex);
            shared.macros_dirty = true;
        } else {
            macro_error = "Không ghi được tệp gõ tắt.";
        }
    }

    if (changed) save_from(shared, cfg);
}

}  // namespace

void run_gui(Shared& shared) {
    tray_start(shared);

    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) return;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    GLFWwindow* window = glfwCreateWindow(620, 460, "EVKey Linux", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    load_vietnamese_font(io);

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    bool hidden = false;
    for (;;) {
        glfwPollEvents();

        bool show = false;
        bool quit = false;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            show = shared.show_gui_request;
            shared.show_gui_request = false;
            quit = shared.quit_request;
        }
        if (quit) break;
        if (show) {
            hidden = false;
            glfwShowWindow(window);
            glfwRestoreWindow(window);
            glfwFocusWindow(window);
        }
        // Closing the window keeps EVKey running in the background; reopen from the tray.
        if (glfwWindowShouldClose(window)) {
            glfwSetWindowShouldClose(window, GLFW_FALSE);
            glfwHideWindow(window);
            hidden = true;
        }
        if (!hidden && glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
            glfwHideWindow(window);
            hidden = true;
        }

        tray_pump();
        if (hidden) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin("##main", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoBringToFrontOnFocus);
        if (ImGui::BeginTabBar("##tabs")) {
            if (ImGui::BeginTabItem("Điều khiển")) {
                control_tab(shared);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Phím tắt")) {
                shortcuts_tab(shared);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        ImGui::Render();
        int width = 0, height = 0;
        glfwGetFramebufferSize(window, &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(0.09f, 0.09f, 0.10f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
}

}  // namespace evkey
