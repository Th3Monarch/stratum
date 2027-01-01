# StratumOS Live ISO (`x86_64`)

Bootable hybrid **UEFI + Legacy BIOS** live image delivering a **Windows 11-ergonomics desktop** on top of the Ubuntu 24.04 (`noble`) Linux kernel: **`labwc` + `XWayland`**, **PipeWire** audio, **Wine/DXVK** `.exe` compatibility, and the **Stratum** native GPU shell (bottom `48px` taskbar, Start Menu, Quick Settings for Wi-Fi/audio, **Stratum Store**, and **Stratum Settings**).

## Default Credentials

- **User:** `stratum` (autologins on `tty1` straight into `labwc` + Stratum)
- **Password:** `stratum` (passwordless `sudo` enabled inside the live session)

## Boot Menu Options

1. **StratumOS (Live — Native GPU):** default mode for bare-metal PCs and GPU-accelerated VMs.
2. **StratumOS (Safe Graphics / VM — Software Renderer):** sets `nomodeset` and `stratum.swrender=1` (`WLR_RENDERER=pixman`, `LIBGL_ALWAYS_SOFTWARE=1`) for VirtualBox/QEMU or unsupported GPUs.
3. **StratumOS (Debug Shell / Serial Console):** drops straight to a bash shell on `tty1`.

## Windows-Like Desktop & `.exe` Apps

- **Multi-window compositor (`labwc` + `XWayland`):** real floating windows, `Alt+Tab`, `Win+Left/Right` snap, `Win+Up` maximize, `Win+D` show desktop, `Alt+F4` close.
- **Taskbar & Start Menu:** centered bottom `48px` taskbar (toggleable to Left in Settings / Quick Settings), Start Menu with pinned apps and power controls, and Quick Settings (`nmcli` Wi-Fi + `wpctl` PipeWire audio).
- **Windows `.exe` / `.msi` support:** click any `.exe` or `.msi` inside **Stratum Files** to run it via `stratum-wine-run` (Wine 64-bit prefix `~/.stratum-wine`, DXVK DLL overrides enabled when present). Logs: `/tmp/stratum-wine.log`.
- **Stratum Store:** 1-click non-snap `.deb` installer for GNOME Web, VLC, GIMP, LibreOffice Writer, dev tools, and system utilities.
- **Real Disk Installer (`Install OS`):** install permanently to SSD/NVMe in **Erase Disk (GPT: BIOS boot + 512 MiB EFI + ext4 root)** or **Dual-Boot (Existing Partition)** mode — preserves existing Windows EFI & NTFS partitions and adds Windows Boot Manager via `os-prober`, then launches the 3-step **First-Boot Welcome (OOBE)** on first startup from disk.

## Flashing to a USB Drive (Real PC / BIOS)

> **UEFI note:** Disable **Secure Boot** in your PC's BIOS/UEFI firmware settings (this open-source image is unsigned).

- **Windows:** use [Rufus](https://rufus.ie/) in **DD Image mode** (or [BalenaEtcher](https://etcher.balena.io/) / [Ventoy](https://www.ventoy.net/)).
- **Linux / macOS:**
  ```bash
  sudo dd if=StratumOS-0.4.2-x86_64.iso of=/dev/sdX bs=4M status=progress conv=fsync
  ```

## Testing in QEMU

```bash
qemu-system-x86_64 \
  -m 2048 -smp 2 \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -cdrom dist/StratumOS-0.4.2-x86_64.iso \
  -vga std -serial stdio
```

> **VirtualBox note:** `StratumOS 0.4.2` bundles `libwgpu_native.so` (`wgpu-native v29.0.1.1`), auto-manages Ethernet/NAT via `NetworkManager`, and automatically falls back to `pixman` + Mesa `lavapipe` software rendering if 3D acceleration is disabled in your VM. Use **BIOS** (`--firmware bios --longmode on --pae on`) and allocate at least **8–16 GB** for the virtual disk before running **Install OS**.
