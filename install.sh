#!/usr/bin/env bash
# One-step installer for the Pi airport display.
# Run from inside the project folder on the Pi:   bash install.sh
# Optional:  bash install.sh --kiosk    (also start full-screen Chromium on boot)
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
USER_NAME="$(id -un)"
KIOSK=0
[ "${1:-}" = "--kiosk" ] && KIOSK=1

if [ "$(id -u)" -eq 0 ]; then
  echo "Run this as your normal user (not with sudo); it asks for sudo when needed."; exit 1
fi

echo "==> Installing system packages"
sudo apt-get update
sudo apt-get install -y python3-venv

echo "==> Creating Python environment in $DIR/venv"
python3 -m venv "$DIR/venv"
"$DIR/venv/bin/pip" install -r "$DIR/requirements.txt"

echo "==> Installing the boot service (user: $USER_NAME)"
sed -e "s|^User=.*|User=$USER_NAME|" \
    -e "s|^WorkingDirectory=.*|WorkingDirectory=$DIR|" \
    -e "s|^ExecStart=.*|ExecStart=$DIR/venv/bin/python app.py|" \
    "$DIR/cap-display.service" | sudo tee /etc/systemd/system/cap-display.service >/dev/null
sudo systemctl daemon-reload
sudo systemctl enable --now cap-display

if [ "$KIOSK" -eq 1 ]; then
  echo "==> Setting up full-screen kiosk"
  BROWSER="$(command -v chromium-browser || command -v chromium || true)"
  if [ -z "$BROWSER" ]; then sudo apt-get install -y chromium-browser || sudo apt-get install -y chromium; BROWSER="$(command -v chromium-browser || command -v chromium)"; fi
  # XDG autostart works on both the X11 and Wayland (labwc/wayfire) Raspberry Pi OS desktops.
  # It waits for the app to answer before opening the browser.
  mkdir -p "$HOME/.config/autostart"
  cat > "$HOME/.config/autostart/cap-display.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=CAP Display
Exec=bash -c 'until curl -s localhost:5000 >/dev/null; do sleep 2; done; exec $BROWSER --kiosk --noerrdialogs --disable-infobars http://localhost:5000'
DESKTOP
  echo "Kiosk autostart written to $HOME/.config/autostart/cap-display.desktop"
fi

sleep 2
if systemctl is-active --quiet cap-display; then
  IP="$(hostname -I | awk '{print $1}')"
  echo
  echo "Done. Dashboard: http://$IP:5000"
  echo "Aircraft, weather and TAF come from the internet; the Pi needs a network connection."
else
  echo "Service did not start. Check:  journalctl -u cap-display -n 50"; exit 1
fi
