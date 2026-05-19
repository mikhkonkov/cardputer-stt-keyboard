# Cardputer STT server image.
#
# Base: python:3.12-slim. faster-whisper / CTranslate2 ship prebuilt wheels
# for 3.11–3.12. Stage 1: install deps. Stage 2: copy source.
#
# Build:  docker build -t cardputer-stt-server server/
# Run:    docker run --rm -p 9000:9000 \
#             -e CARDPUTER_STT_TOKEN="$(openssl rand -hex 24)" \
#             -v whisper-cache:/root/.cache \
#             cardputer-stt-server

FROM python:3.12-slim AS deps

ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    PIP_DISABLE_PIP_VERSION_CHECK=1 \
    PIP_NO_CACHE_DIR=1

# libgomp1 — OpenMP runtime needed by CTranslate2.
# ffmpeg — faster-whisper decodes audio through pyav/ffmpeg when given
# bytes; we validate WAVs at the API boundary but inference still uses
# the ffmpeg path.
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        libgomp1 \
        ffmpeg \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

# Install dependencies separately so the layer caches across source edits.
COPY pyproject.toml ./
RUN pip install --upgrade pip \
    && pip install \
        "fastapi>=0.110" \
        "uvicorn[standard]>=0.27" \
        "python-multipart>=0.0.9" \
        "faster-whisper>=1.0.3" \
        "pydantic>=2.6" \
        "pyyaml>=6.0" \
        "zeroconf>=0.131"

FROM deps AS final

WORKDIR /app
COPY server ./server

# Default model. Override with `-e CARDPUTER_STT_MODEL=medium` etc., or
# pass extra flags after the image name on `docker run`.
ENV CARDPUTER_STT_MODEL=small \
    CARDPUTER_STT_DEVICE=cpu \
    CARDPUTER_STT_COMPUTE=int8 \
    CARDPUTER_STT_PORT=9000 \
    CARDPUTER_STT_HOST=0.0.0.0

EXPOSE 9000

# mDNS announce can't reach the host LAN through Docker Desktop's NAT —
# disable by default. On native Linux + `--network host` you can drop the
# `--no-mdns` flag in the entrypoint.
ENTRYPOINT ["python", "-m", "server"]
CMD ["--model", "small", "--device", "cpu", "--compute-type", "int8", \
     "--no-mdns", "--host", "0.0.0.0", "--port", "9000"]
