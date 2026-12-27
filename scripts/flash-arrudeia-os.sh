#!/usr/bin/env bash
# Compile and flash ArrudeiaOS to the JC3636F118 (ESP32-S31).
# Never flashes the S3 Arduino binary or the Magic prototype in idf/jc3636f118.
set -eo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ACTIVATE="${IDF_ACTIVATE:-$HOME/.espressif/tools/activate_idf_v6.1.1.sh}"
ASSUME_YES=0

if [[ "${1:-}" == "--yes" ]]; then
    ASSUME_YES=1
fi

if [[ ! -f "$ACTIVATE" ]]; then
    echo "ESP-IDF 6.1.1 não encontrado: $ACTIVATE"
    exit 1
fi

# The activate script reads unset shell vars.
# shellcheck disable=SC1090
source "$ACTIVATE"

detect_port() {
    local ports
    if [[ -n "${PORT:-}" ]]; then
        printf '%s\n' "$PORT"
        return 0
    fi
    ports="$(ls /dev/cu.usbmodem* 2>/dev/null || true)"
    if [[ -z "$ports" ]]; then
        echo "Nenhuma porta /dev/cu.usbmodem* encontrada. Conecte a placa pelo USB-C."
        echo "Portas atuais:"
        ls /dev/cu.usb* 2>/dev/null || true
        exit 1
    fi
    if [[ "$(printf '%s\n' "$ports" | wc -l | tr -d ' ')" -gt 1 ]]; then
        echo "Há mais de uma placa USB. Passe PORT=..."
        printf '%s\n' "$ports"
        exit 1
    fi
    printf '%s\n' "$ports"
}

confirm() {
    local answer
    if [[ "$ASSUME_YES" -eq 1 ]]; then
        return 0
    fi
    if [[ ! -t 0 ]]; then
        echo "Confirme com --yes para gravar sem terminal interativo."
        exit 1
    fi
    read -r -p "Gravar o ArrudeiaOS em $PORT? Isso substitui o firmware da placa. [s/N] " answer
    case "$answer" in
        s|S|sim|SIM|y|Y) return 0 ;;
        *) echo "Gravação cancelada."; exit 1 ;;
    esac
}

cd "$ROOT"
# What detect_port prints is captured: on failure, show it.
if ! FOUND="$(detect_port)"; then
    printf '\n%s\nNada foi gravado.\n' "$FOUND"
    exit 1
fi
PORT="$FOUND"

echo "Porta: $PORT"
confirm

echo "Lendo o chip (a placa reinicia nesta leitura)..."
CHIP_LOG="$(mktemp)"
if ! python -m esptool --port "$PORT" chip-id >"$CHIP_LOG" 2>&1; then
    if ! python -m esptool --chip esp32s31 --port "$PORT" chip-id >"$CHIP_LOG" 2>&1; then
        cat "$CHIP_LOG"
        rm -f "$CHIP_LOG"
        echo "Não consegui ler o chip em $PORT."
        exit 1
    fi
fi
cat "$CHIP_LOG"
if ! grep -qiE 'ESP32-S31|esp32s31' "$CHIP_LOG"; then
    rm -f "$CHIP_LOG"
    echo "A placa em $PORT não é ESP32-S31. Nada foi gravado."
    echo "O binário S3 e o protótipo de Magic não entram neste botão."
    exit 1
fi
rm -f "$CHIP_LOG"

echo "Compilando e gravando ArrudeiaOS..."
make os-flash PORT="$PORT"
echo "Gravação concluída."
