<div align="center">

# EVKey Linux

**A lightweight, native Wayland Vietnamese Input Method (IME) inspired by EVKey for Windows.**

[![Platform](https://img.shields.io/badge/Platform-Linux%20(Wayland)-blue?style=flat-square&logo=linux&logoColor=white)](#system-requirements)
[![Compositor](https://img.shields.io/badge/Tested%20On-Hyprland%20%7C%20Sway%20%7C%20wlroots-00ADD8?style=flat-square)](#system-requirements)
[![UI](https://img.shields.io/badge/GUI-Dear%20ImGui-orange?style=flat-square)](#features)
[![Language](https://img.shields.io/badge/Engine-C%2FC%2B%2B-00599C?style=flat-square&logo=cplusplus&logoColor=white)](#building-from-source)

*Fast Telex typing, Windows-compatible text macros, and a clean Dear ImGui interface — built directly on native Wayland protocols with zero `fcitx5` or `ibus` bloat.*

<br>

<img width="1366" height="768" alt="EVKey Linux Settings Interface" src="https://github.com/user-attachments/assets/668b9467-1a66-4fc9-a77b-a439119d1720" />

</div>

---

## Why EVKey Linux?

Typing Vietnamese on modern Wayland compositors like **Hyprland** or **Sway** often means wrestling with heavy IME frameworks, broken environment variables (`GTK_IM_MODULE`, `QT_IM_MODULE`), and inconsistent behavior across Electron/Chromium apps. Best suit for anyone who are already familiar with EVKey or Unikey on Window

**EVKey Linux** takes a minimalist, native approach:
* **Zero Framework Bloat:** Talks directly to your Wayland compositor via `zwp_input_method_manager_v2` and `zwp_virtual_keyboard_manager_v1`.
* **Familiar Windows EVKey Workflow:** Same clean two-tab layout, hotkeys, and `evkmacro.txt` compatibility so you can migrate your existing setup in seconds.
* **Lightweight & Fast:** Written in C/C++ with a hardware-accelerated **Dear ImGui** settings window and minimal background overhead.


---

## Features

- **Native Telex/VNI Engine:** Responsive Vietnamese character and tone mark composition.
- **Text-Expansion Macros:** Automatically expand short abbreviations into full phrases upon pressing `Space`, `Enter`, or punctuation. Fully compatible with Windows EVKey macro files.
- **Minimalist Dear ImGui Interface:**
  - **`Điều khiển` (Controls):** Toggle Vietnamese/English mode, configure typing behavior, and set global hotkeys.
  - **`Phím tắt` (Shortcuts):** Create, edit, and manage text-expansion macros.
- **System Tray Integration:** Quick status indicator and one-click access to settings from your bar/panel.

---

## System Requirements

- **Wayland Compositor:** Must support `zwp_input_method_manager_v2` and `zwp_virtual_keyboard_manager_v1`.
  - **Verified on:** **Hyprland (v0.57+)**, Sway, and other `wlroots`-based compositors (tested on CachyOS / Arch Linux).
  - **Not supported:** GNOME Wayland (uses a proprietary input protocol) and X11 sessions.
- **Single Active IME:** Wayland allows only **one** input method to bind to a seat at a time. Stop or disable `fcitx5` or `ibus` before launching EVKey. EVKey Linux is built on top a custom input engine, so it can conflict with other IME like `fcitx5` or `ibus` 

> [!NOTE]
> **Project Status:** This is an experimental, hobbyist project with an AI-assisted typing engine (AI Slop). While it runs smoothly as a daily driver on Hyprland/wlroots setups, you may encounter edge cases across different Wayland compositors or specific GUI toolkits. Bug reports and PRs are welcome!

---

## Building from Source

### 1. Install Dependencies

<details open>
<summary><b>Arch Linux / CachyOS / Manjaro</b></summary>

```bash
sudo pacman -S --needed base-devel wayland wayland-protocols cairo pango libxkbcommon fontconfig glfw json-c mesa gtk3 libayatana-appindicator
```
</details>

<details>
<summary><b>Ubuntu / Debian</b></summary>

```bash
sudo apt update
sudo apt install -y build-essential libwayland-dev wayland-protocols libcairo2-dev libpango1.0-dev libxkbcommon-dev libfontconfig1-dev libglfw3-dev libjson-c-dev libgl-dev libgtk-3-dev libayatana-appindicator3-dev
```
</details>

<details>
<summary><b>Fedora</b></summary>

```bash
sudo dnf install -y gcc-c++ make wayland-devel wayland-protocols-devel cairo-devel pango-devel libxkbcommon-devel fontconfig-devel glfw-devel json-c-devel mesa-libGL-devel gtk3-devel libayatana-appindicator-gtk3-devel
```
</details>

### 2. Clone & Compile

```bash
git clone [https://github.com/me1evac/EVKey-Linux.git](https://github.com/me1evac/EVKey-Linux.git)
cd EVKey-Linux
make
```

> *First-time build note: `make` automatically fetches Dear ImGui into `third_party/` and generates the required Wayland protocol headers.*

*(Optional)* Run the unit test suite to verify the typing engine:
```bash
make test