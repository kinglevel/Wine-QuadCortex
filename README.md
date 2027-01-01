# Quad Cortex Control on Linux (Wine)

A community guide to running Neural DSP's **Quad Cortex Control** desktop editor on Linux under Wine, connected to a Quad Cortex over USB.

Neural DSP ships Cortex Control for Windows and macOS only. If you play a Quad Cortex and run Linux, this repo is for you: it contains everything needed to get the editor working, and explains why each piece is there so you can fix it yourself when something changes.

New to Wine? You do not have to follow this by hand. See [The easy way](#the-easy-way-let-an-ai-assistant-do-it) below.

Got it working on a different distro, GPU or app version? Please [tell us](#contributing). Every report makes this guide more useful for the next person.

## The easy way: let an AI assistant do it

The recommended route for new users is to let an AI coding assistant such as [Claude Code](https://claude.com/claude-code) do the setup for you. This guide was worked out that way, and the steps differ slightly between distributions, so an assistant that can look at *your* system will get you there faster than copy-pasting commands.

1. Install Claude Code (or another assistant that can run commands on your machine).
2. Download the `Quad Cortex Control` Windows installer from Neural DSP's downloads page.
3. Open the assistant in a terminal and point it at this repo:

   ```
   Set up Quad Cortex Control under Wine on this machine by following
   https://github.com/kinglevel/Wine-QuadCortex
   The installer is in ~/Downloads. My Quad Cortex is connected over USB.
   ```

The assistant will read this README, adapt the package names to your distribution, and walk through the steps. A few things to know:

- It will ask for your approval before running commands. Read what it proposes, especially anything using `sudo` (the udev rule in step 1 needs it).
- If something goes wrong, tell it what you see ("the window is black", "stuck on connecting"). The [Troubleshooting](#troubleshooting) section gives it what it needs to diagnose the problem.
- If it finds a fix that is not in this guide, ask it to help you open an issue or pull request here.

Prefer to do it yourself? The full manual steps are below, and nothing in them requires an AI.

## What goes wrong, and why

Out of the box the app fails in three separate ways. Each needs its own fix:

| # | Symptom | Cause | Fix |
|---|---------|-------|-----|
| 1 | App never sees the device | The HID interface (`/dev/hidraw*`) is root-only | [udev rule](#1-device-permissions-udev) |
| 2 | App sees the device but never finishes connecting | The Quad Cortex STALLs the status stage of HID output reports, so Linux reports `EPIPE` for writes that actually succeeded | [`LD_PRELOAD` shim](#3-hid-write-shim) |
| 3 | Window is completely black | The app repaints on `IDXGIOutput::WaitForVBlank`, which Wine's built-in DXGI does not implement | [DXVK](#5-dxvk-fixes-the-black-window) |

## Tested with

| Component | Version |
|-----------|---------|
| Quad Cortex Control | 4.2.0 (Windows installer) |
| Wine | 11.23 (Arch `wine` package, 64-bit prefix, Windows 10 mode) |
| DXVK | 3.2.1 (via winetricks 20260125) |
| GPU / driver | NVIDIA RTX 3090, proprietary driver 620.85 |
| Session | Hyprland (Wayland), app runs through XWayland |
| Kernel | Linux 7.3 |
| Device | Quad Cortex, USB ID `152a:880a` |

Other distributions should work the same way; only the package names change.

## Repository layout

```
shim/qc_hid_shim.c                    LD_PRELOAD shim for the HID write stall
udev/70-quad-cortex.rules             gives the logged-in user access to the device
launcher/quad-cortex-control          launcher script (sets prefix + shim)
launcher/quad-cortex-control.desktop  app-launcher entry
```

## Requirements

- `wine` and `winetricks`
- `gcc` (to build the shim)
- A working **Vulkan** driver (DXVK needs it). Check with `vulkaninfo --summary`.
- The Windows installer `Quad Cortex Control v4.2.0.exe` from Neural DSP's downloads page

Arch:

```sh
sudo pacman -S wine winetricks gcc vulkan-tools
```

The separate Windows USB driver package (`Neural DSP Quad Cortex vX.Y.Z.exe`, a Thesycon ASIO driver) is **not** installed in this setup and is not needed for Cortex Control to connect.

## Setup

The paths below are the ones this guide uses. You can change them, but keep the launcher script in sync.

| What | Path |
|------|------|
| Wine prefix | `~/.local/share/wineprefixes/cortexcontrol` |
| Shim | `~/.local/lib/quad-cortex/qc_hid_shim.so` |
| Launcher | `~/.local/bin/quad-cortex-control` |

### 1. Device permissions (udev)

Cortex Control talks to the Quad Cortex over a USB HID interface. On Linux that is a `/dev/hidrawN` node, readable only by root by default.

```sh
sudo cp udev/70-quad-cortex.rules /etc/udev/rules.d/
sudo udevadm control --reload
sudo udevadm trigger --subsystem-match=hidraw
```

The rule tags the Quad Cortex's hidraw node with `uaccess`, which grants access to whoever is logged in at the seat. If the device was already plugged in, unplug and replug it.

Verify:

```sh
lsusb -d 152a:880a        # device is present
getfacl /dev/hidraw* 2>/dev/null | grep -B4 "user:$USER"   # your user has rw on one node
```

### 2. Create the Wine prefix and install the app

```sh
export WINEPREFIX="$HOME/.local/share/wineprefixes/cortexcontrol"
wineboot -i
wine "Quad Cortex Control v4.2.0.exe"
```

Click through the installer with the defaults. The app ends up in:

```
$WINEPREFIX/drive_c/Program Files/Neural DSP/Quad Cortex Control/Quad Cortex Control.exe
```

Do not start it from the installer's final page; it needs the next steps first.

### 3. HID write shim

The Quad Cortex accepts HID output reports sent over the control endpoint (`SET_REPORT`) but STALLs the status stage. Linux therefore returns `-1 / EPIPE` from `write()` on the hidraw node even though the device received and processed the data. Wine passes that failure on to Cortex Control, which then never finishes connecting.

`shim/qc_hid_shim.c` wraps `write()` and turns that one spurious error into success. It only acts when the file descriptor is a hidraw device with the Quad Cortex's vendor and product ID; every other write is untouched.

Build and install:

```sh
mkdir -p ~/.local/lib/quad-cortex
gcc -O2 -shared -fPIC -o ~/.local/lib/quad-cortex/qc_hid_shim.so shim/qc_hid_shim.c -ldl
```

Without the shim, Wine's log fills with:

```
err:hid:hidraw_device_set_output_report id 2 write failed error: 32 Broken pipe
```

### 4. Launcher

```sh
install -Dm755 launcher/quad-cortex-control ~/.local/bin/quad-cortex-control
```

The script sets `WINEPREFIX`, preloads the shim, and starts the app from its install directory. Always start the app through it, otherwise the shim is not loaded.

For an app-launcher entry, edit `launcher/quad-cortex-control.desktop` and replace `YOUR_USER` with your user name, then:

```sh
install -Dm644 launcher/quad-cortex-control.desktop \
  ~/.local/share/applications/quad-cortex-control.desktop
```

Wine's installer also creates its own entry under `~/.local/share/applications/wine/Programs/`. That one runs the exe without the shim, so either delete it or change its `Exec=` line to point at the launcher script. The `Icon=` name in the supplied `.desktop` file is the icon Wine extracted during install; if yours is named differently, look in `~/.local/share/icons/hicolor/*/apps/`.

### 5. DXVK (fixes the black window)

```sh
WINEPREFIX="$HOME/.local/share/wineprefixes/cortexcontrol" winetricks -q dxvk
```

This replaces `dxgi`, `d3d8`, `d3d9`, `d3d10core` and `d3d11` in the prefix with DXVK's builds and sets them to `native` in `HKCU\Software\Wine\DllOverrides`.

Why it is needed: Quad Cortex Control is built on JUCE 8. JUCE 8 on Windows drives all window repaints from a thread that blocks on `IDXGIOutput::WaitForVBlank`. Wine 11.23's built-in DXGI has that call as a stub:

```
fixme:dxgi:dxgi_output_WaitForVBlank iface ... stub!
```

The vblank callback never fires, so nothing is ever painted and the window stays black, even though the app is running and talking to the device. DXVK's DXGI implements the call (approximately: it logs `DxgiOutput::WaitForVBlank: Inaccurate`), which is enough.

The render engine setting inside the app does not help; its default is already the software renderer and the window is still black, because the repaint timer is the problem, not the renderer.

### 6. Run

Connect the Quad Cortex over USB, power it on, then:

```sh
quad-cortex-control
```

The window should show the grid of the current preset within a few seconds.

## Troubleshooting

**Black window.** DXVK is missing from the prefix or not active. Check:

```sh
WINEPREFIX="$HOME/.local/share/wineprefixes/cortexcontrol" \
  wine reg query 'HKCU\Software\Wine\DllOverrides'
```

`dxgi` and `d3d11` must be listed as `native`. Then confirm with a debug run (see below): you want `info:  DXVK: 3.x` in the output and no `dxgi_output_WaitForVBlank ... stub`. If DXVK fails to start, Vulkan is not working; fix `vulkaninfo` first.

**Stuck on the connecting screen, or the device is never found.**

- `lsusb -d 152a:880a` shows nothing: cable or device problem, not Wine.
- No `user:<you>:rw-` ACL on any `/dev/hidraw*`: the udev rule is not installed or the device was not replugged (step 1).
- `hidraw ... Broken pipe` errors in a debug run: the shim is not loaded. Start through the launcher script, and check that `~/.local/lib/quad-cortex/qc_hid_shim.so` exists.

**Launching does nothing.** The app is single-instance. If one is already running (possibly black or off-screen), a second launch exits immediately. Close the first:

```sh
pkill -f 'Quad Cortex Control.exe'
```

**Debug run.** The launcher respects an existing `WINEDEBUG`, so:

```sh
WINEDEBUG=fixme+all,err+all quad-cortex-control 2>&1 | tee /tmp/qcc-wine.log
```

The app's own log is at:

```
$WINEPREFIX/drive_c/users/$USER/AppData/Roaming/Neural DSP/Quad Cortex Control/logs/quad-cortex-control.log
```

Lines like `CANNOT FIND CHILD VIEW CONTROLLER: introScreenViewController` appear in it on every start, including working ones, and can be ignored.

**After a Wine upgrade.** Wine may refresh the prefix and put its built-in DLLs back. If the window goes black again, rerun step 5.

## Not covered / untested

These have not been tried in this setup, so nothing is claimed either way:

- Logging in to a Neural DSP account and Cortex Cloud features
- Firmware updates through Cortex Control (doing this through Wine is a risk; using the device's own Wi-Fi update is the safer route)
- Native Wayland Wine driver (this setup runs through XWayland)
- Non-NVIDIA GPUs
- Using the Quad Cortex as an audio interface from inside Wine

## Contributing

This is a community effort and contributions of any size are welcome. You do not need to write code to help.

- **It worked for you?** Open an issue titled "Works on ..." with your distribution, Wine version, GPU and Cortex Control version. That is how the [Tested with](#tested-with) table grows.
- **It did not work?** Open an issue with what you saw, the output of a [debug run](#troubleshooting), and the same version details. Please remove anything personal from logs before posting.
- **You tried something from the [untested list](#not-covered--untested)?** Tell us how it went, good or bad.
- **You have a fix or an improvement?** Pull requests are welcome, including small ones such as package names for another distribution or clearer wording.

Questions are fine too. If something in this guide is confusing, that is a bug in the guide.

## Uninstall

```sh
rm -rf ~/.local/share/wineprefixes/cortexcontrol
rm -rf ~/.local/lib/quad-cortex
rm -f  ~/.local/bin/quad-cortex-control
rm -f  ~/.local/share/applications/quad-cortex-control.desktop
sudo rm /etc/udev/rules.d/70-quad-cortex.rules && sudo udevadm control --reload
```

## Disclaimer

Unofficial. Not affiliated with or supported by Neural DSP. Quad Cortex and Cortex Control are trademarks of their owner; no Neural DSP software is included in this repository.
