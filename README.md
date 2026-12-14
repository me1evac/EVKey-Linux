# EVKey Linux

A Wayland Vietnamese input method modelled on EVKey (Windows): Telex typing,
text-expansion macros and a Dear ImGui settings window with two tabs,
`Điều khiển` and `Phím tắt`.

## Build

```sh
make          # downloads Dear ImGui into third_party/, generates protocols
make test     # Telex unit tests
./evkey
```

Dependencies: g++, wayland-client, wayland-scanner, cairo, pangocairo,
xkbcommon, fontconfig, glfw3, json-c, OpenGL, gtk3, libayatana-appindicator3.

## Requirements

An input-method-capable compositor. Verified on Hyprland 0.57 with
`zwp_input_method_manager_v2` and `zwp_virtual_keyboard_manager_v1`.

Only one input method can own the compositor's IME slot. If another IME
(fcitx5, ibus...) is running, EVKey reports that in the status line and retries
every 3 seconds. Stop the other IME, e.g.:

```sh
systemctl --user stop fcitx5     # or remove it from autostart
```

## Configuration

`~/.config/evkey/config.ini` is written by the GUI. The macro file defaults to
`~/.config/evkey/evkmacro.txt` (EVKey format: `abbrev||expansion`, UTF-8 with
BOM). Set `EVKEY_BIN_DIR` to prefer an `evkmacro.txt` next to the executable.

## Shortcuts

- Toggle engine: Ctrl+Space (configurable: Alt+Z, Ctrl+Shift, none)
- Telex: `s f r x j` = sắc huyền hỏi ngã nặng, `z` removes tone
- `aa ee oo` = â ê ô, `w` = ă ơ ư, `uo+w` = ươ, `dd` = đ
- Macro expansion on space/punctuation/enter

## Notes

- The candidate bar is a layer-shell overlay placed near the mouse pointer
  (Hyprland IPC), horizontally below it, clamped to the monitor.
- The tray icon shows `V` in Vietnamese mode and `E` in English mode
  (`assets/icons8-{v,e}-50.png`), and switches live.
- Not implemented: VNI, custom user dictionary, per-application settings,
  charset conversion, autostart.
