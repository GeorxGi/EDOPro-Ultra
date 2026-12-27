#!/usr/bin/env bash
set -euo pipefail

# Build and package a clean, ready-to-run macOS Apple Silicon (arm64) release ZIP
# into ./releases/ without modifying your local EDOPro-Fino/ decks, pics or config.
#
# Usage:
#   ./scripts/release_mac.sh                      # Build + package clean ZIP
#   ./scripts/release_mac.sh --version v1.2       # Specify release version label
#   ./scripts/release_mac.sh --skip-build         # Reuse already-built EDOPro.app
#   ./scripts/release_mac.sh --regen              # Regenerate Makefiles before building
#   ./scripts/release_mac.sh --clean              # Clean build before packaging
#   ./scripts/release_mac.sh --no-repos           # Slim ZIP (downloads repos on first launch)

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SRC_DIR="$ROOT_DIR/EDOPro-Fino"
OUT_DIR="$ROOT_DIR/releases"

VERSION=""
SKIP_BUILD=0
INCLUDE_REPOS=1
BUILD_ARGS=()

while [[ $# -gt 0 ]]; do
	case "$1" in
		-v|--version)
			[[ $# -ge 2 ]] || { echo "Error: --version requires a value" >&2; exit 1; }
			VERSION="$2"
			shift 2
			;;
		--skip-build)
			SKIP_BUILD=1
			shift
			;;
		--regen|-r)
			BUILD_ARGS+=("--regen")
			shift
			;;
		--clean|-c)
			BUILD_ARGS+=("--clean")
			shift
			;;
		--no-repos|--slim)
			INCLUDE_REPOS=0
			shift
			;;
		-h|--help)
			sed -n '4,14p' "$0" | sed 's/^# \{0,1\}//'
			exit 0
			;;
		*)
			echo "Unknown option: $1" >&2
			exit 1
			;;
	esac
done

if [[ ! -d "$SRC_DIR/EDOPro.app" ]]; then
	echo "Error: $SRC_DIR/EDOPro.app not found." >&2
	exit 1
fi

if [[ -z "$VERSION" ]]; then
	if GIT_DESC="$(git -C "$ROOT_DIR" describe --tags --exact-match 2>/dev/null)"; then
		VERSION="$GIT_DESC"
	elif GIT_SHA="$(git -C "$ROOT_DIR" rev-parse --short HEAD 2>/dev/null)"; then
		VERSION="$(date +%Y%m%d)-$GIT_SHA"
	else
		VERSION="$(date +%Y%m%d)"
	fi
fi
# Sanitize version string for safe filenames
VERSION="${VERSION// /-}"
VERSION="${VERSION//\//-}"

START_TS=$(date +%s)

if [[ "$SKIP_BUILD" -eq 0 ]]; then
	echo "==> [1/4] Building EDOPro Ultra (macOS arm64)..."
	"$ROOT_DIR/scripts/build_mac.sh" ${BUILD_ARGS[@]+"${BUILD_ARGS[@]}"}
else
	echo "==> [1/4] Skipping build (--skip-build); reusing $SRC_DIR/EDOPro.app..."
fi

STAGE_ROOT="$(mktemp -d "${TMPDIR:-/tmp}/edopro-ultra-release.XXXXXX")"
trap 'rm -rf "$STAGE_ROOT"' EXIT
STAGE_DIR="$STAGE_ROOT/EDOPro-Ultra"
mkdir -p "$STAGE_DIR" "$OUT_DIR"

echo "==> [2/4] Staging clean bundle (excluding pics, replays, decks, caches)..."
RSYNC_EXCLUDES=(
	"--exclude=.DS_Store"
	"--exclude=._*"
	"--exclude=*.log"
	"--exclude=pics/*"
	"--exclude=replay/*"
	"--exclude=screenshots/*"
	"--exclude=deck/*"
	"--exclude=config/system.conf"
	"--exclude=config/user_configs.json"
)
if [[ "$INCLUDE_REPOS" -eq 0 ]]; then
	RSYNC_EXCLUDES+=("--exclude=repositories/*")
fi

rsync -a "${RSYNC_EXCLUDES[@]}" "$SRC_DIR/" "$STAGE_DIR/"

# Ensure required runtime directories exist cleanly
mkdir -p "$STAGE_DIR/pics" "$STAGE_DIR/replay" "$STAGE_DIR/screenshots" \
         "$STAGE_DIR/deck" "$STAGE_DIR/lflists" "$STAGE_DIR/repositories" "$STAGE_DIR/config"

# Generate sanitized system.conf with clean defaults (no personal nickname/deck/window state)
python3 - "$SRC_DIR/config/system.conf" "$STAGE_DIR/config/system.conf" <<'PY'
import sys

src, dst = sys.argv[1], sys.argv[2]
overrides = {
	"nickname": "Player",
	"gamename": "",
	"lastdeck": "",
	"windowStruct": "",
	"lasthost": "127.0.0.1",
	"vsync": "1",
	"maxFPS": "60",
	"fullscreen": "0",
	"showFPS": "0",
	"enable_music": "1",
	"enable_sound": "1",
	"music_volume": "35",
	"sound_volume": "60",
	"sound_backend": "miniaudio",
	"ultra_bloom": "1",
	"ultra_bloom_intensity": "42",
	"ultra_card_3d": "1",
	"ultra_foil_intensity": "100",
	"ultra_glass_blur": "1",
	"ultra_card_keywords": "1",
	"ultra_duel_vfx": "1",
	"ultra_ui_sfx": "1",
}

seen = set()
out_lines = []
try:
	with open(src, "r", encoding="utf-8") as f:
		lines = f.readlines()
except FileNotFoundError:
	lines = ["# Project Ignis: EDOPro system.conf\n"]

for line in lines:
	stripped = line.strip()
	if not stripped or stripped.startswith("#") or "=" not in line:
		out_lines.append(line)
		continue
	key = line.split("=", 1)[0].strip()
	if key in overrides:
		out_lines.append(f"{key} = {overrides[key]}\n")
		seen.add(key)
	else:
		out_lines.append(line)

for key, val in overrides.items():
	if key not in seen:
		out_lines.append(f"{key} = {val}\n")

with open(dst, "w", encoding="utf-8") as f:
	f.writelines(out_lines)
PY

cat > "$STAGE_DIR/config/user_configs.json" <<'JSON'
{
	"repos": [
	],
	"urls": [
	],
	"servers": [
	]
}
JSON

cat > "$STAGE_DIR/README_MACOS.txt" <<'TXT'
EDOPro Ultra — macOS Apple Silicon (arm64)
==========================================

Como abrir / How to launch:
1. Descomprime esta carpeta donde prefieras (ej. Aplicaciones o Escritorio).
   Unzip this folder anywhere you like (e.g. Applications or Desktop).
2. Abre "EDOPro.app".
   Open "EDOPro.app".

Si macOS muestra "app danada" o "desarrollador no verificado" (Gatekeeper):
If macOS warns "app is damaged" or "unverified developer" (Gatekeeper):
Abre la Terminal en esta carpeta y ejecuta / Open Terminal in this folder and run:

    xattr -cr EDOPro.app

Despues vuelve a abrir EDOPro.app normalmente.
Then launch EDOPro.app normally.
TXT

echo "==> [3/4] Cleaning extended attributes & signing EDOPro.app..."
xattr -cr "$STAGE_DIR" 2>/dev/null || true
codesign --force --deep --sign - "$STAGE_DIR/EDOPro.app"
codesign --verify --deep --strict "$STAGE_DIR/EDOPro.app"

SUFFIX=""
if [[ "$INCLUDE_REPOS" -eq 0 ]]; then
	SUFFIX="-slim"
fi
OUT_ZIP="$OUT_DIR/EDOPro-Ultra-macOS-arm64-${VERSION}${SUFFIX}.zip"
rm -f "$OUT_ZIP" "${OUT_ZIP}.sha256"

echo "==> [4/4] Compressing release archive..."
ditto -c -k --norsrc --keepParent "$STAGE_DIR" "$OUT_ZIP"
(
	cd "$OUT_DIR"
	shasum -a 256 "$(basename "$OUT_ZIP")" > "$(basename "$OUT_ZIP").sha256"
)

END_TS=$(date +%s)
SIZE_HR="$(du -sh "$OUT_ZIP" | awk '{print $1}')"
SHA_VAL="$(awk '{print $1}' "${OUT_ZIP}.sha256")"

echo ""
echo "==> Release ready in $((END_TS - START_TS))s!"
echo "    Archive : $OUT_ZIP ($SIZE_HR)"
echo "    SHA-256 : $SHA_VAL"
echo "    Checksum: ${OUT_ZIP}.sha256"
