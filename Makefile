# Root Makefile — delegates to firmware/ and server/ sub-projects.
#
# Firmware targets forward to firmware/Makefile.
# Server targets run inside server/.venv if it exists.

FIRMWARE_DIR := firmware
SERVER_DIR   := server
SERVER_PY    := $(SERVER_DIR)/.venv/bin/python

.DEFAULT_GOAL := help
.PHONY: help \
        build flash upload monitor dev clean fullclean size erase rebuild tree \
        srv-install srv-reinstall srv-test srv-lint srv-run srv-url srv-rotate-token

help:
	@echo "Cardputer STT - root targets"
	@echo ""
	@echo "Firmware (forwarded to firmware/Makefile):"
	@echo "  make build       Compile firmware"
	@echo "  make flash       Compile + upload"
	@echo "  make monitor     Serial monitor (115200)"
	@echo "  make dev         Flash + monitor"
	@echo "  make size        Show firmware RAM/Flash usage"
	@echo "  make erase       Erase entire flash"
	@echo "  make clean       Remove build artifacts"
	@echo "  make fullclean   Wipe .pio/ entirely"
	@echo "  make rebuild     clean + build"
	@echo ""
	@echo "Server (native, macOS / Apple Silicon — mlx-whisper):"
	@echo "  make srv-install     Set up venv and install deps"
	@echo "  make srv-reinstall   Wipe venv, reinstall from scratch"
	@echo "  make srv-test        Run pytest"
	@echo "  make srv-lint        Run ruff + black --check"
	@echo "  make srv-run         Launch the STT server (needs CARDPUTER_STT_TOKEN)"
	@echo "  make srv-url         Print provision / transcribe URLs + token"
	@echo "  make srv-rotate-token  Generate a new token into server/.env"
	@echo ""
	@echo "Variables:"
	@echo "  UPLOAD_PORT=/dev/cu.usbmodem101   override autodetect"
	@echo "  MODEL=large-v3-turbo-q4           override server model"

# --- Firmware proxies ----------------------------------------------------

build flash upload monitor dev clean fullclean size erase rebuild tree:
	$(MAKE) -C $(FIRMWARE_DIR) $@ UPLOAD_PORT=$(UPLOAD_PORT)

# --- Server --------------------------------------------------------------

MODEL ?= large-v3-turbo-q4

srv-install:
	cd $(SERVER_DIR) && ./install.sh

srv-reinstall:
	rm -rf $(SERVER_DIR)/.venv
	cd $(SERVER_DIR) && ./install.sh

srv-test:
	cd $(SERVER_DIR) && .venv/bin/python -m pytest

srv-lint:
	cd $(SERVER_DIR) && .venv/bin/python -m ruff check . && .venv/bin/python -m black --check .

# Token resolution order: $CARDPUTER_STT_TOKEN env var, then
# $(SERVER_DIR)/.env (KEY=VALUE format). Fail fast with a helpful message
# if neither yields a value, instead of letting the server raise mid-startup.
srv-run:
	@TOK=$${CARDPUTER_STT_TOKEN:-}; \
	  [ -n "$$TOK" ] || TOK=$$(awk -F= '/^CARDPUTER_STT_TOKEN=/{print $$2}' $(SERVER_DIR)/.env 2>/dev/null); \
	  if [ -z "$$TOK" ]; then \
	    echo "Error: CARDPUTER_STT_TOKEN is not set (env or $(SERVER_DIR)/.env)."; \
	    echo "  export CARDPUTER_STT_TOKEN=\"\$$(openssl rand -hex 24)\""; \
	    exit 1; \
	  fi; \
	  cd $(SERVER_DIR) && CARDPUTER_STT_TOKEN="$$TOK" .venv/bin/python -m server --model $(MODEL)

# Generate a fresh 24-byte (48 hex char) token and write it to
# $(SERVER_DIR)/.env, replacing any existing CARDPUTER_STT_TOKEN line and
# preserving other keys. .env is gitignored — the token must never be
# committed. After running, re-provision the firmware with the new value.
srv-rotate-token:
	@TOK=$$(openssl rand -hex 24); \
	  ENV_FILE=$(SERVER_DIR)/.env; \
	  if [ -f "$$ENV_FILE" ]; then \
	    grep -v '^CARDPUTER_STT_TOKEN=' "$$ENV_FILE" > "$$ENV_FILE.tmp" || true; \
	    mv "$$ENV_FILE.tmp" "$$ENV_FILE"; \
	  fi; \
	  echo "CARDPUTER_STT_TOKEN=$$TOK" >> "$$ENV_FILE"; \
	  echo "New token written to $$ENV_FILE"; \
	  echo "  CARDPUTER_STT_TOKEN=$$TOK"; \
	  echo "Re-provision the firmware with this value."

# Print provisioning URL (localhost — Web Bluetooth needs a secure-context
# origin) with the server URL + token pre-baked as query parameters, plus
# the raw transcribe URL and token in case the user wants to paste them
# manually. LAN IP detected via common interfaces, falling back to the
# default route.
srv-url:
	@PORT=$${CARDPUTER_STT_PORT:-}; \
	  [ -n "$$PORT" ] || PORT=$$(awk -F= '/^CARDPUTER_STT_PORT/{print $$2}' $(SERVER_DIR)/.env 2>/dev/null); \
	  [ -n "$$PORT" ] || PORT=9000; \
	  IP=$$(ipconfig getifaddr en0 2>/dev/null); \
	  [ -n "$$IP" ] || IP=$$(ipconfig getifaddr en1 2>/dev/null); \
	  [ -n "$$IP" ] || IP=$$(ipconfig getifaddr $$(route -n get default 2>/dev/null | awk '/interface:/{print $$2}') 2>/dev/null); \
	  [ -n "$$IP" ] || IP=127.0.0.1; \
	  TOK=$${CARDPUTER_STT_TOKEN:-}; \
	  [ -n "$$TOK" ] || TOK=$$(awk -F= '/^CARDPUTER_STT_TOKEN/{print $$2}' $(SERVER_DIR)/.env 2>/dev/null); \
	  TRANSCRIBE="http://$$IP:$$PORT/transcribe"; \
	  ENC_URL=$$(python3 -c "import sys,urllib.parse;print(urllib.parse.quote(sys.argv[1],safe=''))" "$$TRANSCRIBE"); \
	  ENC_TOK=$$(python3 -c "import sys,urllib.parse;print(urllib.parse.quote(sys.argv[1],safe=''))" "$$TOK"); \
	  echo "Provision:   http://localhost:$$PORT/provision?url=$$ENC_URL&token=$$ENC_TOK"; \
	  echo "             (open in Chrome/Edge — form is pre-filled)"; \
	  echo "Transcribe:  $$TRANSCRIBE"; \
	  [ -n "$$TOK" ] && echo "Token:       $$TOK" || echo "Token:       (set CARDPUTER_STT_TOKEN or server/.env)"
