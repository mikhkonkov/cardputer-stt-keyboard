#!/usr/bin/env bash
# install.sh — set up a venv and install the Cardputer STT server.
# Linux / macOS. Run from the server/ directory.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

PY="${PYTHON:-python3}"

if ! command -v "$PY" >/dev/null 2>&1; then
    echo "Error: '$PY' not found. Set PYTHON=/path/to/python3.11 and re-run." >&2
    exit 1
fi

ver=$("$PY" -c 'import sys; print("%d.%d" % sys.version_info[:2])')
case "$ver" in
    3.11|3.12|3.13|3.14) ;;
    *)
        echo "Error: need Python 3.11–3.14 (got $ver). Set PYTHON to a supported interpreter." >&2
        exit 1
        ;;
esac

if [ ! -d .venv ]; then
    echo "Creating .venv with $PY ..."
    "$PY" -m venv .venv
fi

# shellcheck source=/dev/null
source .venv/bin/activate

python -m pip install --upgrade pip
python -m pip install -e ".[dev]"

cat <<EOF

Installed. To run:

    source .venv/bin/activate
    python -m server --token "\$(openssl rand -hex 24)" --model small

The token will be printed by uvicorn on first run; copy it into the
Cardputer config form.
EOF
