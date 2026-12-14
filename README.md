# EVKey Linux 

<img width="1366" height="768" alt="screenshot" src="https://github.com/user-attachments/assets/668b9467-1a66-4fc9-a77b-a439119d1720" />

**EVKey Linux** is a lightweight, native Wayland Vietnamese input method (IME) inspired by the popular **EVKey** for Windows. It brings fast Telex typing, custom text-expansion macros, and a clean graphical settings interface to modern Linux Wayland environments.

## Features

* **Telex Typing Engine:** Fast, accurate Vietnamese character and tone mark composition.

* **Text-Expansion Macros:** Automatically expand short abbreviations into full phrases (compatible with Windows EVKey macro files).

* **Graphical User Interface (GUI):** Built with Dear ImGui, featuring two intuitive tabs:

  * **`Điều khiển` (Controls):** Manage general typing behavior and settings.

  * **`Phím tắt` (Shortcuts):** Customize hotkeys and manage text macros.

* **System Tray Integration:** Easily check status and access settings from your desktop panel.

## System Requirements

Before installing, ensure your system meets the following requirements:

* **Display Server:** A Wayland compositor that supports the `zwp_input_method_manager_v2` and `zwp_virtual_keyboard_manager_v1` protocols.

  * *Verified working on:* **Hyprland (v0.57+)**, Sway, and other wlroots-based compositors. (CachyOS)

* **No Conflicting Input Methods:** Wayland only allows **one** input method to be active at a time. You must stop or disable other IMEs (like `fcitx5` or `ibus`) before running EVKey.

## Step-by-Step Building Guide 

### Step 1: Install Required Dependencies

Open your terminal and install the required build tools and libraries for your Linux distribution.

#### For Arch Linux / Manjaro:

```
sudo pacman -S --needed base-devel wayland wayland-protocols cairo pango libxkbcommon fontconfig glfw json-c mesa gtk3 libayatana-appindicator
```

#### For Ubuntu / Debian:

```
sudo apt update
sudo apt install -y build-essential libwayland-dev wayland-protocols libcairo2-dev libpango1.0-dev libxkbcommon-dev libfontconfig1-dev libglfw3-dev libjson-c-dev libgl-dev libgtk-3-dev libayatana-appindicator3-dev
```

#### For Fedora:

```
sudo dnf install -y gcc-c++ make wayland-devel wayland-protocols-devel cairo-devel pango-devel libxkbcommon-devel fontconfig-devel glfw-devel json-c-devel mesa-libGL-devel gtk3-devel libayatana-appindicator-gtk3-devel
```

### Step 2: Download and Build the Project

1. **Clone the repository** (or navigate to your downloaded source folder):

   ```
   git clone https://github.com/me1evac/EVKey-Linux.git
   cd evkey-linux
   ```

2. **Compile the application:**

   ```
   make
   ```

   *(Note: During the first build, `make` will automatically download Dear ImGui into the `third_party/` folder and generate the required Wayland protocol files.)*

3. **(Optional for Developers) Run unit tests:**

   ```
   make test
   ```

### Step 3: Stop Conflicting Input Methods

If you already have `fcitx5` or `ibus` running, EVKey will display a warning in its status line and retry connecting every 3 seconds.

To temporarily stop `fcitx5`, run:

```
systemctl --user stop fcitx5
```

*(Tip: For a permanent setup, remove `fcitx5` or `ibus` from your compositor's autostart configuration.)*

### Step 4: Launch EVKey

Run the compiled binary directly from your terminal:

```
./evkey

```

Once launched, look for the EVKey icon in your system tray or open the settings window to configure your preferences. *(Tip: Add the full path of `./evkey` to your Wayland compositor's startup config—such as `exec-once = /path/to/evkey` in `hyprland.conf`—so it starts automatically when you log in.)*

## How to Use (Shortcuts & Telex Guide)

### Toggle Vietnamese / English Mode

* **Default Hotkey:** `Ctrl + Space`

* You can change this shortcut in the **`Điều khiển`** tab to `Alt + Z`, `Ctrl + Shift`, or disable it (`None`).

## Configuration & Macros (For Advanced Users & Developers)

EVKey stores its configuration files in your user config directory (`~/.config/evkey/`):

* **Application Settings (`~/.config/evkey/config.ini`):** Automatically generated and updated whenever you make changes in the GUI.

* **Text-Expansion Macros (`~/.config/evkey/evkmacro.txt`):**

  * **Trigger:** Macros automatically expand when you press `Space`, `Enter`, or punctuation keys.

  * **Format:** Uses the standard Windows EVKey format (`abbreviation||expanded text`), encoded in **UTF-8 with BOM**.

  * **Custom Path Override:** If you want EVKey to prioritize an `evkmacro.txt` file located in the exact same folder as the `./evkey` executable, launch it with the `EVKEY_BIN_DIR` environment variable set:

    ```
    EVKEY_BIN_DIR=1 ./evkey
    
    ```

## Troubleshooting

* **EVKey isn't typing Vietnamese characters:**

  * Check if another IME (`fcitx5`, `ibus`) is running in the background using `ps aux | grep -E "fcitx|ibus"`.

  * Verify that your Wayland compositor supports `zwp_input_method_manager_v2` (for example, GNOME Wayland uses a different internal protocol and may not be supported).

* **Macros from Windows EVKey show garbled text:**

  * Ensure your `evkmacro.txt` file is saved with **UTF-8 with BOM** encoding.

## Warning

* **All the text engine is written by AI. This mean this project is an AI slop and can have various of issue on different enviroment (Such as GNOME).**

## Credits & Disclaimer

- Inspired by **EVKey** for Windows, created by [Lâm Quang Minh (lamquangminh)](https://github.com/lamquangminh).
- This is an **independent, unofficial open-source reimplementation** built for Linux/Wayland and is not affiliated with or endorsed by the original author.
- All trademarks and product names belong to their respective owners.

