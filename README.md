# Stratum

A native GPU Desktop OS Shell built in **Blood `v0.0.29`** — zero Electron, zero WebView, zero JavaScript runtime. Designed with a solid matte graphite aesthetic (`Geist` + `JetBrains Mono`), a hybrid **Tiling + Floating** window manager, real OS telemetry, and five built-in desktop apps running in a single **~2.18 MB** native binary.

| Master-Stack Tiling + Taskbar (VirtualBox) | Wine Floating on `labwc` + `XWayland` | Command Palette (`Ctrl+K`) |
| --- | --- | --- |
| ![StratumOS desktop in VirtualBox](./docs/preview-tiling.png) | ![Wine running over Stratum Settings](./docs/preview-wine.png) | ![StratumOS command palette](./docs/preview-palette.png) |

## Architecture

Stratum is organized as a multi-package Blood `0.0.29` workspace so the pure window manager and OS layer stay decoupled from the GPU shell:

```
stratum/
├── hal/      # Multi-platform OS HAL (Win32/PSAPI/ShellExecute on Windows; /proc & sysctl stubs on Linux/macOS)
├── wm/       # Pure window manager engine (workspaces 1-5, Master-Stack tiling, floating rects, JSON config)
├── shell/    # GPU desktop shell (status bar, 4 window apps, Ctrl+K palette, background command worker)
├── fonts/    # Bundled Geist + JetBrains Mono TTFs (strictly 2 font families)
└── docs/     # Live D3D12 screenshots
```

## Milestone 1 Features

- **Hybrid Window Manager (`wm/`):**
  - 5 workspaces (`Ctrl+1..5`) with occupied-state dots on the top bar.
  - One-key toggle between **Master-Stack Tiling** and **Floating** (`Alt+T` or the top-bar pill).
  - Focus highlights, click-to-front z-order, mouse drag (titlebar) and bottom-right resize handle in Floating mode, maximize/restore (`+`/`-`), and close (`x`).
  - **Session & Power Menu:** `--kiosk` / `--fullscreen` launch flag (or `STRATUM_KIOSK=1`), `F11` fullscreen toggle, **Lock Screen** overlay, `Exit Stratum`, and 2-step confirmation modal for `Reboot` / `Shutdown` (ready for Linux BIOS/UEFI kiosk boot).
- **Top Status Bar (`40px` + `0.5px` hairline):**
  - Workspaces, quick app buttons, layout toggle, live `CPU %`, live `RAM`, local clock, and `Ctrl+K`.
- **Core 5 Real Apps:**
  - **Terminal:** executes real shell commands (`cmd.exe` / `/bin/sh`) asynchronously on a worker thread, with persistent `cwd`, `cd`/`clear`/`help`, and command history (`Up`/`Down`).
  - **Files:** browses real directories (`std.sys.Fs.list` + `stat`), creates files, jumps to Home/Config, and opens files directly in Editor.
  - **Editor:** opens, edits line-by-line, adds/deletes lines, and saves real files with `Ctrl+S` (including live-reloading `config.json`).
  - **Monitor:** real CPU %, Memory usage bar, uptime, and top 24 OS processes sorted by working set (`PID`, `PROCESS`, `RAM`).
  - **Command Palette (`Ctrl+K`):** open apps, switch workspaces, toggle Tiling/Floating, edit `config.json`, or launch pinned/arbitrary programs on the host PC.
- **Editable JSON config:** persisted at `%APPDATA%\Stratum\config.json` (Windows) or `~/.config/stratum/config.json` (POSIX).
- **Structured logging:** uses Blood `0.0.29`'s `std.Log` + `std.Log.Sim` for testable shell events.

## Shortcuts

| Shortcut | Action |
| --- | --- |
| `F11` | Toggle Fullscreen (also `--kiosk` / `STRATUM_KIOSK=1` on startup) |
| `Ctrl+K` | Open / close Command Palette |
| `Ctrl+1..5` | Switch workspace |
| `Alt+T` | Toggle Tiling / Floating layout |
| `Ctrl+S` | Save current file in Editor |
| `Esc` | Close palette / dismiss toast |
| `Up` / `Down` | Cycle Terminal command history (or Palette selection) |

## Build and test (Blood `v0.0.29`)

```powershell
blood pkg lock
blood check
blood test --engine native
blood build --release shell -o dist\stratum.exe
Copy-Item -Recurse -Force fonts dist\fonts
.\dist\stratum.exe
```

On Windows, apply `/SUBSYSTEM:WINDOWS` with `editbin.exe` if you want no console window behind `stratum.exe`.

## Verified (Milestone 1)

- **Environment:** Windows 11 Home (`10.0.26300`, x64), Blood `0.0.29` (`#1d5852f2`), Direct3D 12.
- `blood pkg lock` -> `10 verified dependencies` (`ui: ffi`).
- `blood check` -> `ok: check` across `hal`, `wm`, and `shell`.
- `blood test --engine native` -> `9/9 passed` (live Windows `HalFfi` telemetry, `wm` Master-Stack geometry + clamping + JSON round-trip, `ui.Scene` rendering for Tiling/Floating/Palette, `std.Log.Sim` event capture, and real temp-file Editor open/edit/save).
- `dist\stratum.exe` -> `2,287,104` bytes (~2.18 MB), live verified executing real `cmd.exe` commands, listing `C:\Users\Monarca`, monitoring live processes, saving `config.json`, and opening the `Ctrl+K` palette.

## Bootable Live ISO & Disk Installer (StratumOS 0.4.2 — Public Beta)

StratumOS ships a hybrid **UEFI + Legacy BIOS** live ISO builder ([`iso/build-iso.sh`](./iso/build-iso.sh)), a real disk installer ([`iso/rootfs-overlay/usr/local/bin/stratum-install`](./iso/rootfs-overlay/usr/local/bin/stratum-install)), and GitHub Actions CI ([`.github/workflows/build-iso.yml`](./.github/workflows/build-iso.yml)) delivering Windows 11 ergonomics on top of the Linux kernel:

- **Real Linux GPU renderer:** compiled with **`wgpu-native v29.0.1.1`** (`-DUI_LINUX_HAS_WGPU=1` via `BLOOD_CC` wrapper) + bundled `libwgpu_native.so` + automatic `pixman` / Mesa `lavapipe` fallback for VirtualBox/VMs without 3D acceleration.
- **`labwc` + `XWayland` + PipeWire + Wine/DXVK** preinstalled (`< 1.9 GiB` zstd-19 squashfs).
- Bottom `48px` taskbar (centered or left-aligned), **Start Menu**, **Quick Settings** (`nmcli` Wi-Fi + `wpctl` audio), **Stratum Store** (1-click non-snap `.deb` apps with auto-detect & **Open** button), **Stratum Settings**, **Install OS** (Erase Disk + Dual-Boot with Windows via `os-prober`), **First-Boot OOBE**, and click-to-run `.exe`/`.msi` inside **Files**.
- **Verified live in Oracle VirtualBox & QEMU UEFI:** auto-connected `Wired` Ethernet, `Ctrl+K`, Wine on `labwc`, Store installing `GNOME Web`, Live ISO (`STRATUMOS_READY ... wgpu=ok`), and installed onto an 8–16 GiB virtual disk booted with **no ISO attached** (`STRATUMOS_INSTALLED_READY ... wgpu=ok`).

### Beta Status & Known Limits

- Disable **Secure Boot** in BIOS/UEFI when booting on bare metal (image is unsigned).
- In **Oracle VirtualBox**, use **BIOS** (`--firmware bios --longmode on --pae on`) and an **>= 8–16 GB** virtual disk (VirtualBox's EDK2 UEFI rejects hybrid GPT/APM CD-ROM headers from `grub-mkrescue`).
- Wine is currently **64-bit** (`wine64`); 32-bit `i386` multiarch and a bundled DXVK tarball are planned next.
- Dual-boot alongside a real Windows NTFS partition has not yet been tested on bare metal.

See [`iso/README.md`](./iso/README.md) for USB flashing (Rufus DD / BalenaEtcher / Ventoy / `dd`), default credentials (`stratum` / `stratum`), and QEMU commands.

## Milestone C Roadmap (Next)

- **Hardware ecosystem:** Bluetooth UI, multi-monitor/scaling controls, USB automount (`udisks2`), PAM password lock screen, and `.exe` desktop shortcuts/icons + bundled DXVK tarball & 32-bit multiarch Wine.
- **Native macOS telemetry:** replace minimal `stratum_hal_posix.c` macOS stubs for `cpu_pct` and process RSS list.
- **Ffi.links selector migration:** move `hal/package.blood` to Blood `0.0.29`'s selector syntax.

## License

MIT — see [LICENSE](./LICENSE).
