#!/usr/bin/env bash
# One step to install and run the narration worker on Linux (Arch or other).
#   ./run.sh              install what's missing, then run in this terminal
#   ./run.sh --service    also install it as a user service that runs only with Atril: the app's
#                         launcher starts it, and it leaves once the app is closed and nothing is
#                         left to narrate
#   ./run.sh --remove-service
# First run: a browser page opens (http://127.0.0.1:8765) to sign in once.
set -euo pipefail
cd "$(dirname "$0")"

if ! command -v uv >/dev/null 2>&1; then
  echo "Installing uv (Python package manager)…"
  curl -LsSf https://astral.sh/uv/install.sh | sh
  export PATH="$HOME/.local/bin:$PATH"
fi

UNIT="$HOME/.config/systemd/user/atril-tts.service"
case "${1:-}" in
  --remove-service)
    systemctl --user disable --now atril-tts.service 2>/dev/null || true
    rm -f "$UNIT"; systemctl --user daemon-reload
    echo "Service removed."; exit 0 ;;
esac

# Python 3.12 + PyTorch (CUDA) + Kokoro + Chatterbox, into ./.venv (~6 GB).
uv sync --frozen

if [ "${1:-}" = "--service" ]; then
  mkdir -p "$(dirname "$UNIT")"
  cat > "$UNIT" <<UNITEOF
[Unit]
Description=Atril narration worker (TTS on the GPU)
After=network-online.target

# No [Install]: it does not start at login, Atril's launcher starts it.
[Service]
WorkingDirectory=$PWD
Environment=QUIT_WITH_APP=1
# Less VRAM fragmentation over long runs on the 4 GB GPU.
Environment=PYTORCH_CUDA_ALLOC_CONF=expandable_segments:True
ExecStart=$(command -v uv) run --frozen python -m worker
Restart=on-failure
RestartSec=30
Nice=10
UNITEOF
  APP="$HOME/.local/opt/atril/Atril.AppImage"
  mkdir -p "$HOME/.local/share/applications"
  cat > "$HOME/.local/share/applications/atril.desktop" <<APPEOF
[Desktop Entry]
Type=Application
Name=Atril
Comment=EPUB reader with narration (self-updates from GitHub Releases)
Exec=sh -c "systemctl --user start atril-tts.service; exec $APP"
Icon=$(cd .. && pwd)/client/src-tauri/icons/source.svg
Categories=Office;Viewer;
StartupWMClass=atril
APPEOF
  systemctl --user disable -q atril-tts.service 2>/dev/null || true  # until 2026-12-24 it started at login
  systemctl --user daemon-reload
  systemctl --user try-restart atril-tts.service
  echo "Service installed: it runs while Atril is open. Logs: journalctl --user -u atril-tts -f"
  exit 0
fi

exec uv run --frozen python -m worker
