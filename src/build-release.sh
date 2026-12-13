#!/usr/bin/env sh
set -euo pipefail

RELEASE_TARGET=$1

die() { echo "$*" >&2; exit 1; }

CONTAINER_CMD="$(command -v podman 2>/dev/null || command -v docker 2>/dev/null || true)"

[ -n "$CONTAINER_CMD" ] || die "docker or podman not found; can't build cross-container"

if [ "$RELEASE_TARGET" = 'linux-glibc' ]; then
	BLD_IMAGE='3dviewer-gnu-build'
	BLD_TARGET='glibc-release'
elif [ "$RELEASE_TARGET" = 'windows' ]; then
	BLD_IMAGE='3dviewer-mingw-build'
	BLD_TARGET='win64-release'
fi

"$CONTAINER_CMD" image inspect "$BLD_IMAGE" >/dev/null 2>&1 \
	|| "$CONTAINER_CMD" build --target "$BLD_TARGET" -t "$BLD_IMAGE" . \
	&& "$CONTAINER_CMD" run --rm --interactive --volume $(pwd):/wrksrc "$BLD_IMAGE"
