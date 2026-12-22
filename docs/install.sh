#!/usr/bin/env bash
# Auto-instalador y actualizador oficial de Pochy para Linux (x86_64, sin sudo).
# Apunta siempre a la ultima release en https://github.com/TsureAPPS/Pochy/releases/latest
#
# Uso:
#   curl -fsSL https://tsureapps.github.io/Pochy/install.sh | bash
#   curl -fsSL https://tsureapps.github.io/Pochy/install.sh | bash -s -- --force
#   curl -fsSL https://tsureapps.github.io/Pochy/install.sh | bash -s -- --uninstall

set -euo pipefail

REPO_SLUG="TsureAPPS/Pochy"
ASSET_NAME="pochy-linux-x86_64"
INSTALL_DIR="${POCHY_INSTALL_DIR:-$HOME/.local/bin}"
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}"
APP_DATA_DIR="${DATA_DIR}/pochy"
VERSION_FILE="${APP_DATA_DIR}/version"
DESKTOP_FILE="${DATA_DIR}/applications/pochy.desktop"
ICON_FILE="${DATA_DIR}/icons/hicolor/scalable/apps/pochy.svg"
ICON_URL="https://tsureapps.github.io/Pochy/favicon.svg"

FORCE="${POCHY_FORCE:-0}"
ADD_PATH=1
ADD_DESKTOP=1
UNINSTALL=0

usage() {
  cat <<'EOF'
Instalador y actualizador oficial de Pochy (Linux x86_64)

Opciones:
  -f, --force       Reinstalar incluso si ya tienes la ultima version
  -d, --dir <path>  Directorio de instalacion (por defecto: ~/.local/bin)
      --no-desktop  No crea el acceso directo (.desktop) ni icono en el menu
      --no-path     No modifica ~/.bashrc ni ~/.zshrc para agregar el PATH
      --uninstall   Elimina Pochy, su icono y su acceso directo del menu
  -h, --help        Muestra esta ayuda
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    -f|--force) FORCE=1; shift ;;
    -d|--dir)
      [[ $# -ge 2 ]] || { echo "Error: --dir requiere una ruta." >&2; exit 2; }
      INSTALL_DIR="$2"; shift 2 ;;
    --no-desktop) ADD_DESKTOP=0; shift ;;
    --no-path) ADD_PATH=0; shift ;;
    --uninstall) UNINSTALL=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "Opcion desconocida: $1" >&2; usage; exit 2 ;;
  esac
done

BIN_DEST="${INSTALL_DIR}/pochy"

if [[ "$UNINSTALL" -eq 1 ]]; then
  removed=0
  for target in "$BIN_DEST" "$DESKTOP_FILE" "$ICON_FILE" "$VERSION_FILE"; do
    if [[ -e "$target" || -L "$target" ]]; then
      rm -f "$target"
      removed=1
    fi
  done
  rmdir "$APP_DATA_DIR" 2>/dev/null || true
  if [[ "$removed" -eq 1 ]]; then
    echo "✓ Pochy desinstalado correctamente."
    echo "  (Tus perfiles guardados en ~/.config/pochy se conservaron.)"
  else
    echo "ℹ Pochy no estaba instalado en ${BIN_DEST}."
  fi
  exit 0
fi

if ! command -v curl >/dev/null 2>&1; then
  echo "Error: se requiere 'curl' para descargar Pochy." >&2
  exit 1
fi

OS_NAME="$(uname -s)"
ARCH_NAME="$(uname -m)"
if [[ "$OS_NAME" != "Linux" ]]; then
  echo "Error: este instalador es para Linux (sistema detectado: ${OS_NAME})." >&2
  exit 1
fi
if [[ "$ARCH_NAME" != "x86_64" && "$ARCH_NAME" != "amd64" ]]; then
  echo "Error: arquitectura no soportada actualmente (${ARCH_NAME}). Se requiere x86_64." >&2
  exit 1
fi

normalize_ver() {
  local v="${1:-}"
  v="${v#v}"
  v="${v#V}"
  printf '%s' "${v%%[[:space:]]*}"
}

resolve_latest_tag() {
  local effective_url tag=""
  effective_url="$(curl -fsSLI -o /dev/null -w '%{url_effective}' "https://github.com/${REPO_SLUG}/releases/latest" 2>/dev/null || true)"
  if [[ "$effective_url" == *"/releases/tag/"* ]]; then
    tag="${effective_url##*/releases/tag/}"
    tag="${tag%%\?*}"
    tag="${tag%%#*}"
  fi
  if [[ -z "$tag" ]]; then
    tag="$(curl -fsSL "https://api.github.com/repos/${REPO_SLUG}/releases/latest" 2>/dev/null \
      | sed -n 's/.*"tag_name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -n 1 || true)"
  fi
  printf '%s' "$tag"
}

ensure_shell_path() {
  local shell_rc="$HOME/.bashrc"
  if [[ "${SHELL:-}" == *zsh ]]; then
    shell_rc="$HOME/.zshrc"
  fi

  local path_line="export PATH=\"${INSTALL_DIR}:\$PATH\""
  if [[ ":$PATH:" != *":$INSTALL_DIR:"* ]]; then
    if [[ "$ADD_PATH" -eq 1 ]]; then
      touch "$shell_rc"
      if ! grep -Fq "$INSTALL_DIR" "$shell_rc" 2>/dev/null; then
        printf '\n# Pochy (TsureAPPS)\n%s\n' "$path_line" >> "$shell_rc"
        echo "✓ PATH de usuario agregado en ${shell_rc}"
      fi
      echo "→ Ejecuta 'source ${shell_rc}' o abre una nueva terminal para usar 'pochy'."
    else
      echo "⚠ ${INSTALL_DIR} no esta en tu PATH. Agrega a tu perfil:"
      echo "    ${path_line}"
    fi
  fi
}

install_desktop_entry() {
  if [[ "$ADD_DESKTOP" -ne 1 ]]; then
    return 0
  fi

  mkdir -p "$(dirname "$DESKTOP_FILE")" "$(dirname "$ICON_FILE")"

  if ! curl -fsSL "$ICON_URL" -o "$ICON_FILE" 2>/dev/null || [[ ! -s "$ICON_FILE" ]]; then
    cat > "$ICON_FILE" <<'SVG'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" fill="none">
  <rect width="64" height="64" rx="14" fill="#141619"/>
  <rect x="12" y="14" width="40" height="36" rx="11" fill="#ffffff"/>
  <rect x="16" y="18" width="32" height="22" rx="7" fill="#0f6cbd"/>
  <circle cx="26" cy="29" r="3" fill="#ffffff"/>
  <circle cx="38" cy="29" r="3" fill="#ffffff"/>
  <path d="M27.5 34.5c2.2 2 6.8 2 9 0" stroke="#ffffff" stroke-width="2.4" stroke-linecap="round"/>
  <rect x="24" y="43.5" width="16" height="3.2" rx="1.6" fill="#2899f5"/>
</svg>
SVG
  fi

  cat > "$DESKTOP_FILE" <<EOF
[Desktop Entry]
Type=Application
Name=Pochy
Comment=Personajes y GIFs animados flotando sobre tu escritorio
Exec=${BIN_DEST} %f
Icon=pochy
Terminal=false
Categories=Utility;Graphics;
MimeType=image/gif;image/png;image/jpeg;image/bmp;
StartupNotify=false
EOF

  if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$(dirname "$DESKTOP_FILE")" >/dev/null 2>&1 || true
  fi
  echo "✓ Acceso directo instalado en el menu de aplicaciones (${DESKTOP_FILE})"
}

echo "→ Consultando la ultima release de ${REPO_SLUG}..."
LATEST_TAG="$(resolve_latest_tag)"
LATEST_VER="$(normalize_ver "$LATEST_TAG")"

if [[ -n "$LATEST_TAG" ]]; then
  DOWNLOAD_URL="https://github.com/${REPO_SLUG}/releases/download/${LATEST_TAG}/${ASSET_NAME}"
else
  DOWNLOAD_URL="https://github.com/${REPO_SLUG}/releases/latest/download/${ASSET_NAME}"
fi

INSTALLED_VER=""
MODE="install"
if [[ -x "$BIN_DEST" ]]; then
  MODE="update"
  if [[ -f "$VERSION_FILE" ]]; then
    INSTALLED_VER="$(normalize_ver "$(cat "$VERSION_FILE" 2>/dev/null || true)")"
  fi
fi

if [[ "$MODE" == "update" && "$FORCE" -eq 0 && -n "$INSTALLED_VER" && -n "$LATEST_VER" && "$INSTALLED_VER" == "$LATEST_VER" ]]; then
  echo "✓ Pochy v${INSTALLED_VER} ya esta instalado y actualizado en ${BIN_DEST}."
  install_desktop_entry
  ensure_shell_path
  exit 0
fi

mkdir -p "$INSTALL_DIR" "$APP_DATA_DIR"
TMP_FILE="$(mktemp "${INSTALL_DIR}/.pochy.tmp.XXXXXX")"
cleanup() { rm -f "$TMP_FILE"; }
trap cleanup EXIT

if [[ "$MODE" == "update" ]]; then
  echo "↻ Actualizando Pochy (${INSTALLED_VER:+v${INSTALLED_VER} → }${LATEST_TAG:-latest})..."
else
  echo "↓ Instalando Pochy ${LATEST_TAG:-latest} en ${BIN_DEST}..."
fi

curl -fL --progress-bar "$DOWNLOAD_URL" -o "$TMP_FILE"

if [[ ! -s "$TMP_FILE" ]]; then
  echo "Error: el archivo descargado esta vacio." >&2
  exit 1
fi

if ! head -c 4 "$TMP_FILE" | grep -q $'\x7fELF'; then
  echo "Error: el archivo descargado no parece un binario Linux valido." >&2
  exit 1
fi

chmod 755 "$TMP_FILE"
mv -f "$TMP_FILE" "$BIN_DEST"
trap - EXIT

if [[ -n "$LATEST_TAG" ]]; then
  printf '%s\n' "$LATEST_TAG" > "$VERSION_FILE"
fi

if [[ "$MODE" == "update" ]]; then
  echo "✓ Pochy actualizado correctamente${LATEST_TAG:+ (${LATEST_TAG})} en ${BIN_DEST}"
else
  echo "✓ Pochy ${LATEST_TAG:-latest} instalado correctamente en ${BIN_DEST}"
fi

install_desktop_entry
ensure_shell_path
echo "→ Listo. Ejecuta 'pochy' o abre Pochy desde tu menu de aplicaciones."
