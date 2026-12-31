if [[ -z "${WAYLAND_DISPLAY:-}" && "$(tty 2>/dev/null || true)" == "/dev/tty1" ]]; then
  exec /usr/local/bin/stratum-session
fi
