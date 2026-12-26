#!/usr/bin/env bash
# Makes this computer build ArrudeiaOS versions that send and accept updates.
#
#   scripts/setup-updates.sh <address of arrudeia_os.bin> [key file]
#
# Creates the signing key if it does not exist and changes only the local
# firmware/sdkconfig, which is not in the repository. From then on every build
# here is signed. Does not touch eFuses or Secure Boot.
#
# Whoever has the key can publish an update, and without it nobody can: keep a
# copy in a safe place and never put it in the repository.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SDKCONFIG="${SDKCONFIG:-$ROOT/firmware/sdkconfig}"
ADDRESS="${1:-}"
KEY="${2:-$HOME/arrudeia-keys/updates.pem}"

fail() { echo "$1" >&2; exit 1; }

[[ -n "$ADDRESS" ]] || fail "Uso: scripts/setup-updates.sh <endereço do arrudeia_os.bin> [arquivo da chave]"
[[ "$ADDRESS" == https://* ]] || fail "O endereço precisa começar com https://"
[[ "$ADDRESS" != *[\"\\]* && "$KEY" != *[\"\\]* ]] || fail "Aspas e barras invertidas não são aceitas."
[[ "$KEY" == /* ]] || fail "Informe o caminho completo da chave."
[[ -f "$SDKCONFIG" ]] || fail "Rode 'make os-firmware' antes: falta $SDKCONFIG"

mkdir -p "$(dirname "$KEY")"
FOLDER="$(cd "$(dirname "$KEY")" && pwd -P)"
case "$FOLDER/" in
    "$(cd "$ROOT" && pwd -P)"/*) fail "A chave não pode ficar dentro do repositório." ;;
esac

if [[ ! -f "$KEY" ]]; then
    command -v espsecure >/dev/null || fail "Ative o ESP-IDF antes: falta o espsecure."
    (umask 077 && espsecure generate-signing-key --version 2 --scheme rsa3072 "$KEY")
    chmod 600 "$KEY"
    echo "Chave criada: $KEY. Guarde uma cópia em lugar seguro."
fi

# This chip checks RSA only. The build accepts any key, but an app signed with
# another kind does not pass its own check and restarts forever.
openssl rsa -in "$KEY" -noout -text 2>/dev/null | grep -q '3072 bit' || fail "A chave precisa ser RSA de 3072 bits: $KEY"

python3 - "$SDKCONFIG" "$ADDRESS" "$KEY" <<'PY'
import re
import sys

path, address, key = sys.argv[1:]
values = {
    "ARRUDEIA_UPDATE_URL": f'"{address}"',
    "SECURE_SIGNED_APPS_NO_SECURE_BOOT": "y",
    "SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT": "y",
    "SECURE_SIGNED_APPS_RSA_SCHEME": "y",
    "SECURE_BOOT_BUILD_SIGNED_BINARIES": "y",
    "SECURE_BOOT_SIGNING_KEY": f'"{key}"',
}
names = "|".join(values)
with open(path) as file:
    kept = [line for line in file if not re.match(rf"(# )?CONFIG_({names})[ =]", line)]
kept += [f"CONFIG_{name}={value}\n" for name, value in values.items()]
with open(path, "w") as file:
    file.writelines(kept)
PY
echo "Pronto. A próxima compilação será assinada. Grave uma vez pelo cabo para o aparelho aceitar atualizações."
