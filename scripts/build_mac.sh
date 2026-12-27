#!/usr/bin/env bash
set -euo pipefail

# Build, install into EDOPro-Fino/EDOPro.app and ad-hoc sign for macOS Apple Silicon (arm64).
# Usage:
#   ./scripts/build_mac.sh          # Fast incremental build
#   ./scripts/build_mac.sh --regen  # Regenerate premake5 Makefiles first, then build
#   ./scripts/build_mac.sh --clean  # Clean build objects before compiling

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CODE_DIR="$ROOT_DIR/codigo"
APP_DIR="$ROOT_DIR/EDOPro-Fino/EDOPro.app"
BIN_SRC="$CODE_DIR/bin/arm64/release/ygoprodll"
BIN_DST="$APP_DIR/Contents/MacOS/EDOPro"

REGEN=0
CLEAN=0
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 8)"

for arg in "$@"; do
	case "$arg" in
		--regen|-r) REGEN=1 ;;
		--clean|-c) CLEAN=1 ;;
		-h|--help)
			echo "Usage: $0 [--regen|-r] [--clean|-c]"
			exit 0
			;;
		*)
			echo "Unknown option: $arg" >&2
			exit 1
			;;
	esac
done

START_TS=$(date +%s)

cd "$CODE_DIR"

if [[ "$REGEN" -eq 1 || ! -f "$CODE_DIR/build/ygoprodll.make" ]]; then
	echo "==> Regenerating Makefiles with premake5 (arm64, miniaudio)..."
	premake5 gmake --architecture=arm64 --no-core=true --vcpkg-root=./vcpkg2 --sound=miniaudio --no-joystick=true
	# Clear stale .d/.o for moved fino files so GNU make picks up new paths cleanly
	rm -f "$CODE_DIR/obj/arm64/Release/ygoprodll"/fino_*.d "$CODE_DIR/obj/arm64/Release/ygoprodll"/fino_*.o
fi

if [[ "$CLEAN" -eq 1 ]]; then
	echo "==> Cleaning release_arm64 build artifacts..."
	make -C build config=release_arm64 clean
fi

echo "==> Building ygoprodll (release_arm64, -j$JOBS)..."
AR=ar \
CFLAGS="-mmacosx-version-min=11.0" \
CXXFLAGS="-mmacosx-version-min=11.0" \
LDFLAGS="-mmacosx-version-min=11.0" \
	make -C build -j"$JOBS" config=release_arm64 ygoprodll

if [[ -d "$APP_DIR" ]]; then
	echo "==> Installing binary to EDOPro-Fino/EDOPro.app..."
	cp "$BIN_SRC" "$BIN_DST"
	echo "==> Ad-hoc signing EDOPro.app..."
	codesign --force --deep --sign - "$APP_DIR"
else
	echo "Warning: $APP_DIR not found; skipping install & codesign."
fi

END_TS=$(date +%s)
echo "==> Done in $((END_TS - START_TS))s."
