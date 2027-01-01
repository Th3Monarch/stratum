#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

BINARY="${REPO_ROOT}/dist/stratum"
WGPU_LIB=""
FONTS_DIR="${REPO_ROOT}/fonts"
WALLPAPERS_DIR="${REPO_ROOT}/wallpapers"
VERSION="0.7.0"
OUT_DIR="${REPO_ROOT}/dist"
INCLUDE_FIRMWARE=1

while [[ $# -gt 0 ]]; do
  case "$1" in
    --binary) BINARY="$2"; shift 2 ;;
    --wgpu-lib) WGPU_LIB="$2"; shift 2 ;;
    --fonts) FONTS_DIR="$2"; shift 2 ;;
    --wallpapers) WALLPAPERS_DIR="$2"; shift 2 ;;
    --version) VERSION="$2"; shift 2 ;;
    --out) OUT_DIR="$2"; shift 2 ;;
    --no-firmware) INCLUDE_FIRMWARE=0; shift ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done

if [[ -z "$WGPU_LIB" ]]; then
  for cand in "${REPO_ROOT}/dist/lib/libwgpu_native.so" "${HOME}/.local/wgpu-native/lib/libwgpu_native.so"; do
    if [[ -f "$cand" ]]; then WGPU_LIB="$cand"; break; fi
  done
fi

if [[ "${EUID}" -ne 0 ]]; then
  echo "error: iso/build-iso.sh must run as root (use sudo)." >&2
  exit 1
fi

if [[ ! -f "$BINARY" ]]; then
  echo "error: Stratum binary not found at $BINARY" >&2
  exit 1
fi

if [[ ! -f "$FONTS_DIR/geist-regular.ttf" ]]; then
  echo "error: fonts not found at $FONTS_DIR" >&2
  exit 1
fi

if [[ -z "$WGPU_LIB" || ! -f "$WGPU_LIB" ]]; then
  echo "error: libwgpu_native.so not found (pass --wgpu-lib <path>)" >&2
  exit 1
fi

mkdir -p "$OUT_DIR"
WORK_DIR="$(mktemp -d /tmp/stratum-iso-XXXXXX)"
ROOTFS="$WORK_DIR/rootfs"
ISO_ROOT="$WORK_DIR/iso-root"
OVERLAY="$SCRIPT_DIR/rootfs-overlay"
RESOLV_BACKUP=""

cleanup() {
  set +e
  for mp in dev/pts dev proc sys; do
    if mountpoint -q "$ROOTFS/$mp"; then
      umount -lf "$ROOTFS/$mp" >/dev/null 2>&1 || true
    fi
  done
  rm -rf "$WORK_DIR"
}
trap cleanup EXIT

echo "==> [1/7] Bootstrapping Ubuntu 24.04 (noble) minimal rootfs..."
debootstrap --arch=amd64 --components=main,universe noble "$ROOTFS" http://archive.ubuntu.com/ubuntu

echo "==> [2/7] Configuring apt sources and bind mounts..."
cat > "$ROOTFS/etc/apt/sources.list" <<'EOF'
deb http://archive.ubuntu.com/ubuntu noble main restricted universe multiverse
deb http://archive.ubuntu.com/ubuntu noble-updates main restricted universe multiverse
deb http://archive.ubuntu.com/ubuntu noble-security main restricted universe multiverse
EOF

if [[ -L "$ROOTFS/etc/resolv.conf" || -f "$ROOTFS/etc/resolv.conf" ]]; then
  RESOLV_BACKUP="$WORK_DIR/resolv.conf.orig"
  cp -a "$ROOTFS/etc/resolv.conf" "$RESOLV_BACKUP"
  rm -f "$ROOTFS/etc/resolv.conf"
fi
cp /etc/resolv.conf "$ROOTFS/etc/resolv.conf"

mount --bind /dev "$ROOTFS/dev"
mount --bind /dev/pts "$ROOTFS/dev/pts"
mount -t proc proc "$ROOTFS/proc"
mount -t sysfs sysfs "$ROOTFS/sys"

echo "==> [3/7] Installing Linux kernel, labwc, XWayland, Browser, Screenshot, PipeWire, Wine 32/64 & DXVK..."
PKGS=(
  linux-image-generic
  live-boot
  live-boot-initramfs-tools
  systemd-sysv
  dbus
  dbus-user-session
  polkitd
  network-manager
  sudo
  labwc
  xwayland
  wl-clipboard
  wlr-randr
  grim
  slurp
  xdg-desktop-portal
  xdg-desktop-portal-wlr
  xdg-utils
  epiphany-browser
  glib-networking
  gsettings-desktop-schemas
  bluez
  brightnessctl
  seatd
  pipewire
  pipewire-pulse
  pipewire-alsa
  wireplumber
  libspa-0.2-modules
  wine
  wine64
  wine32:i386
  libvulkan1:i386
  fonts-dejavu-core
  file
  mesa-vulkan-drivers
  libvulkan1
  libegl-mesa0
  libgbm1
  libgl1-mesa-dri
  libdrm2
  libfreetype6
  libharfbuzz0b
  libfontconfig1
  libwayland-client0
  libwayland-egl1
  libxkbcommon0
  libxcb1
  libxcb-randr0
  libdbus-1-3
  ca-certificates
  curl
  iproute2
  iputils-ping
  nano
  less
  procps
  kbd
  openssh-client
  wpasupplicant
  iw
  rfkill
  pciutils
  usbutils
  parted
  dosfstools
  e2fsprogs
  squashfs-tools
  grub-common
  grub2-common
  grub-efi-amd64-bin
  grub-pc-bin
  os-prober
  efibootmgr
  rsync
)
if [[ "$INCLUDE_FIRMWARE" -eq 1 ]]; then
  PKGS+=(linux-firmware)
fi

chroot "$ROOTFS" dpkg --add-architecture i386
chroot "$ROOTFS" env DEBIAN_FRONTEND=noninteractive apt-get update
for dxpkg in dxvk dxvk-wine64-development dxvk-wine32-development:i386 mesa-vulkan-drivers:i386; do
  if chroot "$ROOTFS" apt-cache show "$dxpkg" >/dev/null 2>&1; then
    echo "    Including $dxpkg."
    PKGS+=("$dxpkg")
  fi
done
chroot "$ROOTFS" env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${PKGS[@]}"

echo "==> [4/7] Installing Stratum binary, libwgpu_native.so, fonts, wallpapers, toplevel bridge & overlay..."
mkdir -p "$ROOTFS/opt/stratum/fonts" "$ROOTFS/opt/stratum/wallpapers" "$ROOTFS/opt/stratum/lib" "$ROOTFS/etc/ld.so.conf.d"
cp "$BINARY" "$ROOTFS/opt/stratum/stratum"
chmod 0755 "$ROOTFS/opt/stratum/stratum"
cp "$WGPU_LIB" "$ROOTFS/opt/stratum/lib/libwgpu_native.so"
chmod 0755 "$ROOTFS/opt/stratum/lib/libwgpu_native.so"
echo "/opt/stratum/lib" > "$ROOTFS/etc/ld.so.conf.d/stratum.conf"
ln -sf /opt/stratum/stratum "$ROOTFS/usr/local/bin/stratum"
cp -r --no-preserve=ownership "$FONTS_DIR"/. "$ROOTFS/opt/stratum/fonts/"
if [[ -d "$WALLPAPERS_DIR" ]]; then
  cp -r --no-preserve=ownership "$WALLPAPERS_DIR"/. "$ROOTFS/opt/stratum/wallpapers/"
fi

TOPLEVEL_SRC="${SCRIPT_DIR}/stratum-toplevel.c"
TOPLEVEL_XML="${SCRIPT_DIR}/protocols/wlr-foreign-toplevel-management-unstable-v1.xml"
if [[ -f "$TOPLEVEL_SRC" && -f "$TOPLEVEL_XML" ]]; then
  echo "    Compiling Wayland wlr-foreign-toplevel bridge (stratum-toplevel)..."
  PROTO_GEN="$WORK_DIR/proto-gen"
  mkdir -p "$PROTO_GEN"
  wayland-scanner client-header "$TOPLEVEL_XML" "$PROTO_GEN/wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"
  wayland-scanner private-code "$TOPLEVEL_XML" "$PROTO_GEN/wlr-foreign-toplevel-management-unstable-v1-client-protocol.c"
  CC_HOST="$(command -v clang-19 || command -v clang || command -v gcc)"
  "$CC_HOST" -O2 -Wall -Wextra -I"$PROTO_GEN" \
    "$TOPLEVEL_SRC" "$PROTO_GEN/wlr-foreign-toplevel-management-unstable-v1-client-protocol.c" \
    -lwayland-client -o "$ROOTFS/usr/local/bin/stratum-toplevel"
  chmod 0755 "$ROOTFS/usr/local/bin/stratum-toplevel"
fi

chroot "$ROOTFS" /bin/bash -euo pipefail -c '
  if ! id -u stratum >/dev/null 2>&1; then
    useradd -m -s /bin/bash -G sudo,video,render,input,audio,netdev,plugdev stratum
  fi
  echo "stratum:stratum" | chpasswd
  systemctl enable NetworkManager.service
  systemctl enable seatd.service
  systemctl enable bluetooth.service 2>/dev/null || true
  systemctl disable systemd-networkd-wait-online.service 2>/dev/null || true
'

cp -r --no-preserve=ownership "$OVERLAY"/. "$ROOTFS/"
chown -R root:root "$ROOTFS/etc" "$ROOTFS/usr/local/bin"
chmod 0755 "$ROOTFS/etc/sudoers.d"
chmod 0600 "$ROOTFS/etc/netplan/01-network-manager-all.yaml"
sed -i "s/0\.7\.0/${VERSION}/g" "$ROOTFS/etc/os-release" "$ROOTFS/etc/issue"
chmod 0440 "$ROOTFS/etc/sudoers.d/stratum"
chmod 0755 "$ROOTFS/usr/local/bin/stratum-session" "$ROOTFS/usr/local/bin/stratum-wine-run" "$ROOTFS/usr/local/bin/stratum-install"
chmod 0755 "$ROOTFS/home/stratum/.config/labwc/autostart"
chown -R 1000:1000 "$ROOTFS/home/stratum"
chroot "$ROOTFS" /bin/bash -euo pipefail -c '
  if command -v wine >/dev/null && ! command -v wine64 >/dev/null; then
    ln -sf "$(command -v wine)" /usr/local/bin/wine64
  fi
'
chroot "$ROOTFS" systemctl enable stratum-boot-probe.service

echo "==> [5/7] Verifying binary dependencies, wgpu-native, sudo, tools & initramfs..."
chroot "$ROOTFS" /bin/bash -euo pipefail -c '
  ldconfig
  test -f /opt/stratum/lib/libwgpu_native.so
  echo "--- ldd /opt/stratum/stratum ---"
  ldd /opt/stratum/stratum
  if ldd /opt/stratum/stratum | grep -q "not found"; then
    echo "error: missing shared library for /opt/stratum/stratum" >&2
    exit 1
  fi
  if ! ldd /opt/stratum/stratum | grep -q "libwgpu_native.so"; then
    echo "error: /opt/stratum/stratum was built without libwgpu_native.so!" >&2
    exit 1
  fi
  echo "--- verifying sudoers ownership & passwordless sudo ---"
  su - stratum -c "sudo -n true"
  test -f /opt/stratum/fonts/geist-regular.ttf
  test -f /opt/stratum/wallpapers/stratum_bloom_dark.jpg
  if [[ -x /usr/local/bin/stratum-toplevel ]]; then
    echo "--- ldd /usr/local/bin/stratum-toplevel ---"
    ldd /usr/local/bin/stratum-toplevel
    if ldd /usr/local/bin/stratum-toplevel | grep -q "not found"; then
      echo "error: missing shared library for stratum-toplevel" >&2
      exit 1
    fi
    /usr/local/bin/stratum-toplevel --help
  fi
  command -v labwc >/dev/null
  command -v Xwayland >/dev/null
  command -v grim >/dev/null
  command -v slurp >/dev/null
  (command -v epiphany >/dev/null || command -v epiphany-browser >/dev/null)
  dpkg --print-foreign-architectures | grep -q i386
  dpkg -s wine32:i386 >/dev/null
  (command -v wine64 >/dev/null || command -v wine >/dev/null)
  echo "--- stratum-wine-run --status ---"
  /usr/local/bin/stratum-wine-run --status
  command -v wpctl >/dev/null
  command -v nmcli >/dev/null
  test -f /etc/NetworkManager/conf.d/10-stratum-managed.conf
  command -v stratum-install >/dev/null
  command -v grub-install >/dev/null
  command -v os-prober >/dev/null
  command -v unsquashfs >/dev/null
  update-initramfs -u -k all
  apt-get clean
  rm -rf /var/lib/apt/lists/* /tmp/* /var/tmp/*
  rm -rf /usr/share/doc/* /usr/share/man/* /usr/share/info/*
'

if [[ -n "$RESOLV_BACKUP" ]]; then
  rm -f "$ROOTFS/etc/resolv.conf"
  cp -a "$RESOLV_BACKUP" "$ROOTFS/etc/resolv.conf"
fi

# Unmount virtual filesystems before packing squashfs.
for mp in dev/pts dev proc sys; do
  umount "$ROOTFS/$mp"
done

echo "==> [6/7] Packing kernel, initrd & zstd-19 squashfs..."
mkdir -p "$ISO_ROOT/live" "$ISO_ROOT/boot/grub"
VMLINUZ="$(find "$ROOTFS/boot" -maxdepth 1 -name 'vmlinuz-*' | sort | tail -n 1)"
INITRD="$(find "$ROOTFS/boot" -maxdepth 1 -name 'initrd.img-*' | sort | tail -n 1)"
if [[ -z "$VMLINUZ" || -z "$INITRD" ]]; then
  echo "error: kernel or initrd missing in $ROOTFS/boot" >&2
  exit 1
fi
cp "$VMLINUZ" "$ISO_ROOT/live/vmlinuz"
cp "$INITRD" "$ISO_ROOT/live/initrd.img"

mksquashfs "$ROOTFS" "$ISO_ROOT/live/filesystem.squashfs" \
  -comp zstd -Xcompression-level 19 -b 1M -noappend

cat > "$ISO_ROOT/boot/grub/grub.cfg" <<EOF
set default="0"
set timeout=3

menuentry "StratumOS ${VERSION} (Live — Native GPU)" {
  linux /live/vmlinuz boot=live components quiet console=ttyS0,115200 console=tty0
  initrd /live/initrd.img
}

menuentry "StratumOS ${VERSION} (Safe Graphics / VM — Software Renderer)" {
  linux /live/vmlinuz boot=live components nomodeset stratum.swrender=1 console=ttyS0,115200 console=tty0
  initrd /live/initrd.img
}

menuentry "StratumOS ${VERSION} (Debug Shell / Serial Console)" {
  linux /live/vmlinuz boot=live components stratum.debug=1 console=ttyS0,115200 console=tty0
  initrd /live/initrd.img
}
EOF

ISO_PATH="$OUT_DIR/StratumOS-${VERSION}-x86_64.iso"
echo "==> [7/7] Building hybrid UEFI + BIOS ISO: $ISO_PATH"
grub-mkrescue -o "$ISO_PATH" "$ISO_ROOT" -- -volid STRATUMOS

ISO_BYTES="$(stat -c%s "$ISO_PATH")"
MAX_BYTES=2040109465
echo "ISO size: ${ISO_BYTES} bytes (limit: ${MAX_BYTES} bytes / 1.9 GiB)"
if [[ "$ISO_BYTES" -gt "$MAX_BYTES" ]]; then
  echo "error: ISO exceeds 1.9 GiB limit (${ISO_BYTES} bytes)" >&2
  exit 1
fi

(
  cd "$OUT_DIR"
  sha256sum "$(basename "$ISO_PATH")" > SHA256SUMS.txt
)

echo "==> ISO boot report:"
xorriso -indev "$ISO_PATH" -report_el_torito plain
ls -lh "$ISO_PATH" "$OUT_DIR/SHA256SUMS.txt"
