#!/usr/bin/env bash
# TriniM server bootstrap (Linux).
set -euo pipefail

cd "$(dirname "$0")"

if [[ ! -x "./trinim-server" ]]; then
  echo "[trinim] trinim-server binary not found. Build it or extract the full release."
  exit 1
fi

if [[ ! -f "server.cfg" ]]; then
  if [[ -f "server.cfg.example" ]]; then
    echo "[trinim] server.cfg not found — copying server.cfg.example as a starting point."
    cp server.cfg.example server.cfg
  else
    echo "[trinim] server.cfg missing. Create one or restore server.cfg.example."
    exit 1
  fi
fi

echo "[trinim] starting server..."
exec ./trinim-server +exec server.cfg
