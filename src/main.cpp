#include <mutex>
#include <thread>

#include "config.h"
#include "gui.h"
#include "ime.h"

int main() {
    evkey::Shared shared;
    shared.cfg = evkey::load_config();

    evkey::Ime ime(shared);
    std::thread ime_thread([&ime] { ime.run(); });

    evkey::run_gui(shared);

    {
        std::lock_guard<std::mutex> lock(shared.mutex);
        evkey::save_config(shared.cfg);
    }
    ime_thread.detach();
    return 0;
}
