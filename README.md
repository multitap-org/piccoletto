# piccoletto

piccolo's companion app. Use your phone as a gamepad for piccolo, play
piccolo's game on the phone (remote play), or move the connected devices
between ports. piccoletto never runs games itself: the game always runs on
piccolo.

Platforms: **Android** (APK, Android 9+; a legacy APK for Android 5+ with
OpenGL ES 2) and the desktop (Linux, Windows) for development.

## Features

### What's there

- **Pairing**: PAIR A DEVICE (a piccolo on the LAN pops its code up with the
  permissions it grants; you type it here) or ENTER A CODE (a piccolo
  elsewhere shows one), and GENERATE PAIRING CODE (the piccolo types this
  phone's code, sent with SEND CODE). Everything encrypted; the device asked
  has the code and grants the permissions. FORGET on both sides. Ping, packet
  loss and a speed test with each host.
- **GAMEPAD**: the phone as a controller (a RetroPad): multi-touch buttons and
  sticks, vibration, the port's LED; a real gamepad connected to the phone
  works too. EDIT LAYOUT (move, resize, pinch) on every layout.
- **REMOTE PLAY**: piccolo's picture and sound on the phone, lossless, at any
  aspect ratio (the pad as an overlay when it doesn't fit). PACING (LATENCY,
  BALANCED, SMOOTH) tunes the host's frame delay; lost audio is filled in.
  Shaders: piccolo's curated presets through librashader (Vulkan).
- **GO HEADLESS / PLAY ON <host>**: take the game to the phone (piccolo hides
  behind a tray icon) and give it back.
- **DEVICES** (SETTINGS granted): the host's ports, who plays on which, move a device.
- **Quick menu**: a sidebar from the right (the see-through arrow or hold
  START): the host, the other mode, SHADER, PACING, EDIT LAYOUT, DEVICES,
  touch controls, ROTATE, LEAVE.
- Permission changes on piccolo apply at once, without reconnecting.
- Portrait and landscape, ROTATE as a lock, gamepad navigation everywhere,
  SETTINGS (theme, language).
- Vulkan, or OpenGL ES when Vulkan isn't usable.

### Not there yet

- Buttons for piccolo's actions (save / load state, pause, reset...).
- REMOTE PLAY shaders on OpenGL ES; opacity and quality while streaming.
- Translations (the language setting is stored), HOTKEY mapping.
- iOS, the browser.
- Not tried yet: REMOTE PLAY on the legacy APK, a real Tegra 4.

## Build

```sh
git clone --recursive https://github.com/multitap-org/piccoletto.git
cmake -S piccoletto -B piccoletto/build -G Ninja
cmake --build piccoletto/build
./piccoletto/build/piccoletto
piccoletto/android/build-apk.sh [--legacy]   # the APK
```

Needs CMake 3.25+, Ninja, a C++20 compiler, the Vulkan loader + headers and
OpenSSL (WebRTC), plus the packages SDL wants on Linux. CI builds the APK,
the Flatpak and the Windows zip.

### Linux (Debian / Ubuntu)

```sh
git clone https://github.com/multitap-org/piccoletto.git
piccoletto/tools/build-linux.sh --deps
```

`tools/build-linux.sh` builds piccoletto and librashader (REMOTE PLAY's
slang shaders) and installs them to `~/.local/share/piccoletto`. It fetches
the submodules not checked out yet, and with `--deps` it first installs the
packages (apt, with sudo). The other options are `--debug`, `--test` and
`--no-librashader`; `--help` lists them. It's the same as piccolo's script,
and adds no menu entry.

### Windows

From the **MSYS2 UCRT64** shell (CLANGARM64 on ARM64), checked out with LF
endings:

```sh
pacman -Syu
git clone -c core.autocrlf=false https://github.com/multitap-org/piccoletto.git
piccoletto/tools/build-windows.sh --deps
```

`tools/build-windows.sh` builds piccoletto and librashader (REMOTE PLAY's
slang shaders) and deploys them to `%USERPROFILE%\piccoletto` with the MSYS2
DLLs they need. It fetches the submodules not checked out yet, and with
`--deps` it first installs the packages (`pacman -S --needed`; run
`pacman -Syu` first, until nothing is left). The other options are
`--debug`, `--test` and `--no-librashader`; `--help` lists them. It's the same as piccolo's script; piccolo's `docs/compilation.md` has
the steps one by one.

## Source layout

`src/` has piccolo's folders (`app`, `windows`, `widgets`, `net`, `input`,
`settings`, `ui`, `platform`) with the same jobs. One difference on purpose:
piccoletto's unit is a full screen, so the files in `src/windows/` are named
`*_screen` (`pair_screen`, `settings_screen`) where piccolo's are `*_window`.
Tests are in `tests/`.

MIT License (see LICENSE).
