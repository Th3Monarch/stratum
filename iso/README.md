# StratumOS Live ISO (`x86_64`)

Bootable hybrid **UEFI + Legacy BIOS** live image that boots straight into the **Stratum** native GPU desktop shell (`cage` Wayland compositor + `stratum --kiosk`, zero Electron/WebView) on top of Ubuntu 24.04 (`noble`) kernel + Mesa/Vulkan.

## Default Credentials

- **User:** `stratum` (autologins on `tty1` straight into StratumOS)
- **Password:** `stratum` (passwordless `sudo` enabled inside the live session)

## Boot Menu Options

1. **StratumOS (Live — Native GPU):** default mode for bare-metal PCs and GPU-accelerated VMs.
2. **StratumOS (Safe Graphics / VM — Software Renderer):** sets `nomodeset` and `stratum.swrender=1` (`WLR_RENDERER=pixman`, `LIBGL_ALWAYS_SOFTWARE=1`) for VirtualBox/QEMU or unsupported GPUs.
3. **StratumOS (Debug Shell / Serial Console):** drops straight to a bash shell on `tty1`.

If Stratum exits inside the live session, `stratum-session` presents a recovery menu (`[R] Restart`, `[S] Bash shell`, `[B] Reboot`, `[P] Poweroff`). Session logs are written to `/tmp/stratum-session.log`.

## Flashing to a USB Drive (Real PC / BIOS)

> **UEFI note:** Disable **Secure Boot** in your PC's BIOS/UEFI firmware settings (this open-source image is unsigned).

- **Windows:** use [Rufus](https://rufus.ie/) in **DD Image mode** (or [BalenaEtcher](https://etcher.balena.io/) / [Ventoy](https://www.ventoy.net/)).
- **Linux / macOS:**
  ```bash
  sudo dd if=StratumOS-0.1.0-x86_64.iso of=/dev/sdX bs=4M status=progress conv=fsync
  ```
  Replace `/dev/sdX` carefully with your USB device.

## Testing in QEMU

```bash
# UEFI (OVMF) with software rendering
qemu-system-x86_64 \
  -m 2048 -smp 2 \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -cdrom dist/StratumOS-0.1.0-x86_64.iso \
  -vga std -serial stdio
```

## Building Locally (Ubuntu 24.04)

```bash
sudo apt-get install -y debootstrap squashfs-tools xorriso grub-pc-bin grub-efi-amd64-bin grub-common mtools dosfstools
blood build --release shell -o dist/stratum
sudo bash iso/build-iso.sh --binary dist/stratum --fonts fonts --version 0.1.0 --out dist
```

Pass `--no-firmware` to omit `linux-firmware` for a smaller VM-only image.
