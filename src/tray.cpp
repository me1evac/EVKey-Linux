#include "tray.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <string>

#include "icon_data.h"

#include <gtk/gtk.h>
#include <libayatana-appindicator/app-indicator.h>

namespace evkey {
namespace {

Shared* g_shared = nullptr;
AppIndicator* g_ind = nullptr;
GtkCheckMenuItem* g_vi = nullptr;
GtkCheckMenuItem* g_en = nullptr;
bool g_syncing = false;  // ignore "toggled" while mirroring GUI state
bool g_icon_vi = false;

// EVKey's tray icon switches between an "E" and a "V" letter with the input
// language. The PNGs are embedded (include/icon_data.h) so the executable runs
// without an assets/ folder; AppIndicator takes an icon path, so write it out.
void set_tray_icon(bool vi) {
    g_icon_vi = vi;
    if (!g_ind) return;

    const char* rt = std::getenv("XDG_RUNTIME_DIR");
    std::string dir = rt && *rt ? std::string(rt) + "/evkey" : config_dir();
    mkdir(dir.c_str(), 0700);

    std::string path = dir + (vi ? "/ico-v-50.png" : "/ico-e-50.png");
    {
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(vi ? kIconV : kIconE),
                vi ? kIconV_len : kIconE_len);
    }
    app_indicator_set_icon_full(g_ind, path.c_str(), vi ? "Tiếng Việt" : "Tiếng Anh");
}

void request_gui() {
    if (!g_shared) return;
    std::lock_guard<std::mutex> lock(g_shared->mutex);
    g_shared->show_gui_request = true;
}

void on_option(GtkMenuItem*, gpointer) { request_gui(); }

void on_activate(AppIndicator*, gpointer) { request_gui(); }

void on_quit(GtkMenuItem*, gpointer) {
    if (!g_shared) return;
    std::lock_guard<std::mutex> lock(g_shared->mutex);
    g_shared->quit_request = true;
}

void on_language(GtkCheckMenuItem* item, gpointer user_data) {
    if (g_syncing || !g_shared || !gtk_check_menu_item_get_active(item)) return;
    const bool vi = GPOINTER_TO_INT(user_data) != 0;
    Config cfg;
    {
        std::lock_guard<std::mutex> lock(g_shared->mutex);
        g_shared->cfg.enabled = vi;
        cfg = g_shared->cfg;
    }
    save_config(cfg);
}

}  // namespace

void tray_start(Shared& shared) {
    g_shared = &shared;
    if (!gtk_init_check(nullptr, nullptr)) {
        std::fprintf(stderr, "evkey: GTK init failed, tray disabled\n");
        return;
    }

    AppIndicator* ind =
        app_indicator_new("evkey", "input-keyboard", APP_INDICATOR_CATEGORY_APPLICATION_STATUS);
    if (!ind) return;
    g_ind = ind;
    app_indicator_set_status(ind, APP_INDICATOR_STATUS_ACTIVE);
    app_indicator_set_title(ind, "EVKey");

    GtkWidget* menu = gtk_menu_new();
    GtkWidget* option = gtk_menu_item_new_with_label("Option");
    g_signal_connect(option, "activate", G_CALLBACK(on_option), nullptr);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), option);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

    GtkRadioMenuItem* vi_radio = GTK_RADIO_MENU_ITEM(
        gtk_radio_menu_item_new_with_label(nullptr, "Tiếng Việt"));
    GtkRadioMenuItem* en_radio =
        GTK_RADIO_MENU_ITEM(gtk_radio_menu_item_new_with_label_from_widget(vi_radio, "Tiếng Anh"));
    g_vi = GTK_CHECK_MENU_ITEM(vi_radio);
    g_en = GTK_CHECK_MENU_ITEM(en_radio);
    g_signal_connect(g_vi, "toggled", G_CALLBACK(on_language), GINT_TO_POINTER(1));
    g_signal_connect(g_en, "toggled", G_CALLBACK(on_language), GINT_TO_POINTER(0));
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), GTK_WIDGET(g_vi));
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), GTK_WIDGET(g_en));
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

    GtkWidget* quit = gtk_menu_item_new_with_label("Thoát");
    g_signal_connect(quit, "activate", G_CALLBACK(on_quit), nullptr);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), quit);
    gtk_widget_show_all(menu);
    app_indicator_set_menu(ind, GTK_MENU(menu));
    g_signal_connect(ind, "activate", G_CALLBACK(on_activate), nullptr);

    bool vi = true;
    {
        std::lock_guard<std::mutex> lock(shared.mutex);
        vi = shared.cfg.enabled;
    }
    g_syncing = true;
    gtk_check_menu_item_set_active(vi ? g_vi : g_en, TRUE);
    g_syncing = false;
    set_tray_icon(vi);
}

void tray_pump() {
    // The indicator lives on the default GLib main context, driven from this thread.
    while (g_main_context_pending(nullptr)) g_main_context_iteration(nullptr, FALSE);
    if (!g_vi || !g_shared) return;

    bool vi;
    {
        std::lock_guard<std::mutex> lock(g_shared->mutex);
        vi = g_shared->cfg.enabled;
    }
    if (gtk_check_menu_item_get_active(g_vi) != vi) {
        g_syncing = true;
        gtk_check_menu_item_set_active(vi ? g_vi : g_en, TRUE);
        g_syncing = false;
    }
    if (vi != g_icon_vi) set_tray_icon(vi);
}

}  // namespace evkey
