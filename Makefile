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
        srv-install srv-test srv-lint srv-run \
        srv-docker-build srv-docker-up srv-docker-down srv-docker-logs \
        srv-url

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
	@echo "Server (venv):"
	@echo "  make srv-install     Set up venv and install deps"
	@echo "  make srv-test        Run pytest"
	@echo "  make srv-lint        Run ruff + black --check"
	@echo "  make srv-run         Launch the STT server (needs CARDPUTER_STT_TOKEN)"
	@echo ""
	@echo "Server (Docker — recommended):"
	@echo "  make srv-docker-build  Build the cardputer-stt-server image"
	@echo "  make srv-docker-up     docker compose up -d (needs CARDPUTER_STT_TOKEN)"
	@echo "  make srv-docker-down   docker compose down"
	@echo "  make srv-docker-logs   Tail server logs"
	@echo "  make srv-url           Print provision / transcribe URLs + token"
	@echo ""
	@echo "Variables:"
	@echo "  UPLOAD_PORT=/dev/cu.usbmodem101   override autodetect"

# --- Firmware proxies ----------------------------------------------------

build flash upload monitor dev clean fullclean size erase rebuild tree:
	$(MAKE) -C $(FIRMWARE_DIR) $@ UPLOAD_PORT=$(UPLOAD_PORT)

# --- Server --------------------------------------------------------------

srv-install:
	cd $(SERVER_DIR) && ./install.sh

srv-test:
	cd $(SERVER_DIR) && $(SERVER_PY) -m pytest

srv-lint:
	cd $(SERVER_DIR) && $(SERVER_PY) -m ruff check . && $(SERVER_PY) -m black --check .

srv-run:
	cd $(SERVER_DIR) && $(SERVER_PY) -m server --model small

# --- Server (Docker) -----------------------------------------------------

srv-docker-build:
	cd $(SERVER_DIR) && docker build -t cardputer-stt-server .

srv-docker-up:
	cd $(SERVER_DIR) && docker compose up -d

srv-docker-down:
	cd $(SERVER_DIR) && docker compose down

srv-docker-logs:
	cd $(SERVER_DIR) && docker compose logs -f --tail 100

# Print provisioning URL (localhost — Web Bluetooth needs a secure-context
# origin) with the server URL + token pre-baked as query parameters, plus
# the raw transcribe URL and token in case the user wants to paste them
# manually. LAN IP detected via common interfaces, falling back to the
# default route.
srv-url:
	@PORT=$$(awk -F= '/^CARDPUTER_STT_PORT/{print $$2}' $(SERVER_DIR)/.env 2>/dev/null); \
	  [ -n "$$PORT" ] || PORT=9000; \
	  IP=$$(ipconfig getifaddr en0 2>/dev/null); \
	  [ -n "$$IP" ] || IP=$$(ipconfig getifaddr en1 2>/dev/null); \
	  [ -n "$$IP" ] || IP=$$(ipconfig getifaddr $$(route -n get default 2>/dev/null | awk '/interface:/{print $$2}') 2>/dev/null); \
	  [ -n "$$IP" ] || IP=127.0.0.1; \
	  TOK=$$(awk -F= '/^CARDPUTER_STT_TOKEN/{print $$2}' $(SERVER_DIR)/.env 2>/dev/null); \
	  TRANSCRIBE="http://$$IP:$$PORT/transcribe"; \
	  ENC_URL=$$(python3 -c "import sys,urllib.parse;print(urllib.parse.quote(sys.argv[1],safe=''))" "$$TRANSCRIBE"); \
	  ENC_TOK=$$(python3 -c "import sys,urllib.parse;print(urllib.parse.quote(sys.argv[1],safe=''))" "$$TOK"); \
	  echo "Provision:   http://localhost:$$PORT/provision?url=$$ENC_URL&token=$$ENC_TOK"; \
	  echo "             (open in Chrome/Edge — form is pre-filled)"; \
	  echo "Transcribe:  $$TRANSCRIBE"; \
	  [ -n "$$TOK" ] && echo "Token:       $$TOK" || echo "Token:       (no server/.env)"
