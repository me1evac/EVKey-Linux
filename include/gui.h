#pragma once

#include "config.h"

namespace evkey {

// Settings window: two tabs, "Điều khiển" and "Phím tắt" (with macro manager).
// Closing the window hides it to the tray; returns only when the tray quits EVKey.
void run_gui(Shared& shared);

}  // namespace evkey
