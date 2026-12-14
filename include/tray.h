#pragma once

#include "config.h"

namespace evkey {

// StatusNotifierItem (AppIndicator) tray icon: option menu, language radio,
// quit. Call both from the GUI thread; tray_pump dispatches GTK/DBus events.
void tray_start(Shared& shared);
void tray_pump();

}  // namespace evkey
