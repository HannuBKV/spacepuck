#!/usr/bin/env bash
# Build HIDAPI (hidraw backend, static, no libusb) for the SpacePuck module.
#
# The plugin loads this library at link time from
#   ThirdParty/Hidapi/lib/<Platform>/libhidapi-hidraw.a
# and the headers from ThirdParty/Hidapi/include/hidapi/hidapi.h (already in the repo).
#
# Usage:  ./build_hidapi.sh            # builds for the running platform
# Requires: cmake + a C compiler (on Ubuntu: sudo apt install build-essential cmake)
set -euo pipefail

HIDAPI_REPO="${HIDAPI_REPO:-https://github.com/libusb/hidapi.git}"
# Pinned so builds are reproducible; bump deliberately.
HIDAPI_COMMIT="${HIDAPI_COMMIT:-2df47a9}"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="${WORK:-${TMPDIR:-/tmp}/spacepuck-hidapi}"

case "$(uname -s)" in
	Linux*)  PLATFORM=Linux ;;
	Darwin*) PLATFORM=Mac ;;
	*)       echo "unsupported platform: $(uname -s) (only Linux is wired up in this repo)" >&2; exit 1 ;;
esac

mkdir -p "$WORK"
if [ ! -d "$WORK/hidapi" ]; then
	git clone "$HIDAPI_REPO" "$WORK/hidapi"
fi
git -C "$WORK/hidapi" fetch --all --quiet
git -C "$WORK/hidapi" checkout --quiet "$HIDAPI_COMMIT"

if [ "$PLATFORM" = "Linux" ]; then
	GENERATOR=()
	if command -v ninja >/dev/null 2>&1; then
		GENERATOR=(-G Ninja)
	fi
	cmake -S "$WORK/hidapi" -B "$WORK/build" "${GENERATOR[@]}" \
		-DCMAKE_BUILD_TYPE=Release \
		-DHIDAPI_WITH_HIDRAW=ON \
		-DHIDAPI_WITH_LIBUSB=OFF \
		-DBUILD_SHARED_LIBS=OFF \
		-DHIDAPI_BUILD_TEST=OFF \
		-DCMAKE_POSITION_INDEPENDENT_CODE=ON
	cmake --build "$WORK/build" -j"$(nproc)"

	mkdir -p "$HERE/lib/Linux"
	cp "$WORK/build/src/linux/libhidapi-hidraw.a" "$HERE/lib/Linux/"
	# Keep the header in sync with the built library.
	cp "$WORK/hidapi/hidapi/hidapi.h" "$HERE/include/hidapi/hidapi.h"

	echo "built -> ThirdParty/Hidapi/lib/Linux/libhidapi-hidraw.a"
	echo "verify no unexpected deps:  nm -u ThirdParty/Hidapi/lib/Linux/libhidapi-hidraw.a | grep -E 'udev|usb' || echo none"
else
	echo "macOS: the plugin module is currently Linux-only; add a Mac branch here if you port it."
	exit 1
fi
