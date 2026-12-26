#!/bin/bash
# Compiles ArrudeiaOS and flashes it to the JC3636F118 on the USB port.
# Used by the "Gravar na placa" button of the IDE.
#
#   scripts/deploy_board.sh            finds the board by itself
#   PORT=/dev/cu.x scripts/deploy_board.sh
#   scripts/deploy_board.sh --check    everything except compiling and flashing
set -euo pipefail
cd "$(dirname "$0")/.."

IDF_VERSION=6.1.1
ACTIVATE="$HOME/.espressif/tools/activate_idf_v$IDF_VERSION.sh"

fail() {
    printf '\n\033[31mNão gravado: %s\033[0m\n' "$1" >&2
    exit 1
}

find_port() {
    local ports=()
    local port
    for port in /dev/cu.usbmodem* /dev/ttyACM*; do
        if [ -e "$port" ]; then ports+=("$port"); fi
    done
    case ${#ports[@]} in
    0) fail "nenhuma placa encontrada. Confira o cabo USB (precisa ser de dados)." ;;
    1) PORT=${ports[0]} ;;
    *)
        echo "Mais de um aparelho conectado. Qual é a JC3636F118?"
        select port in "${ports[@]}"; do
            if [ -n "$port" ]; then PORT=$port; break; fi
        done
        [ -n "${PORT:-}" ] || fail "nenhuma porta escolhida."
        ;;
    esac
}

[ -n "${PORT:-}" ] || find_port
[ -e "$PORT" ] || fail "a porta $PORT não existe."
echo "Placa: $PORT"

# Another program on the port would break the flashing halfway.
user=$(lsof -t "$PORT" 2>/dev/null | xargs -n1 ps -o comm= -p 2>/dev/null | sort -u | tr '\n' ' ' || true)
[ -z "$user" ] || fail "a porta está em uso por: $user. Feche o monitor serial e tente de novo."

if [ -z "${IDF_PATH:-}" ]; then
    [ -f "$ACTIVATE" ] || fail "ESP-IDF $IDF_VERSION não encontrado em $ACTIVATE."
    set +eu  # not written for strict mode
    # shellcheck disable=SC1090
    source "$ACTIVATE" >/dev/null
    set -eu
fi
[ -n "${IDF_PATH:-}" ] || fail "o ESP-IDF não foi ativado."
echo "ESP-IDF: $IDF_PATH"

if [ "${1:-}" = "--check" ]; then
    echo "Tudo pronto para gravar."
    exit 0
fi

# The flashing tool refuses any chip other than the ESP32-S31.
make os-flash PORT="$PORT" || fail "veja o erro acima."
printf '\n\033[32mGravado. A placa já reiniciou com a versão nova.\033[0m\n'
