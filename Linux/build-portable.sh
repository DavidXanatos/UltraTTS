#!/bin/bash
#
# Builds UltraTTS in an AlmaLinux 8 root, so that the result runs on any
# distribution with glibc 2.28 or newer instead of only on machines at least as
# new as this one.
#
# Usage: Linux/build-portable.sh [qt-prefix]
#
#   qt-prefix   the gcc_64 directory of an official Qt installation, e.g.
#               ~/Qt/6.8.3/gcc_64. Defaults to $QTDIR, then to the newest
#               ~/Qt/*/gcc_64 found.
#
# The host's Qt is mounted rather than installed into the root: Qt's official
# Linux binaries are themselves built against glibc 2.28 (up to Qt 6.8; newer
# ones need 2.34 and would raise the floor accordingly), so they run unchanged
# in there, moc and uic included.
#
# With podman or docker the root is a container image. Without either, the
# image's root filesystem is fetched straight from the registry and entered
# with bubblewrap - no daemon, no root privileges, nothing to install beyond
# bwrap, which most desktops have for Flatpak anyway. That copy is kept in
# ~/.cache/ultratts and reused.
#
# The output goes to Bin/linux-<arch> like that of an ordinary build, but the
# bundled libraries now come from the old root, which is the whole point.
#
set -eu

SRCDIR=$(cd "$(dirname "$0")/.." && pwd)
ARCH=$(uname -m)
OUTDIR="$SRCDIR/Bin/linux-$ARCH"
IMAGE=ultratts-portable
TOOLCHAIN=/opt/rh/gcc-toolset-13/root/usr/bin

QTPREFIX="${1:-${QTDIR:-}}"
if [ -z "$QTPREFIX" ]; then
	QTPREFIX=$(ls -d "$HOME"/Qt/*/gcc_64 2>/dev/null | sort -V | tail -1 || true)
fi
if [ -z "$QTPREFIX" ] || [ ! -d "$QTPREFIX/lib" ]; then
	echo "build-portable: no Qt found; pass the gcc_64 directory as the first argument" >&2
	exit 1
fi
QTPREFIX=$(cd "$QTPREFIX" && pwd)

#
# A build directory of its own, because CMake caches absolute compiler paths
# and the two toolchains are not interchangeable.
#
# UTTS_DEPLOY_REFRESH makes the deploy step replace every bundled library.
# Without it, the ones left by an earlier ordinary build - newer than the ones
# in the old root - would be kept as "already current", and with them the glibc
# floor of this machine.
#
BUILD_COMMANDS='
	export PATH='"$TOOLCHAIN"':$PATH
	export UTTS_DEPLOY_REFRESH=1
	cmake -S "$SRCDIR" -B "$SRCDIR/build-portable" -G "Unix Makefiles" \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_PREFIX_PATH="$QTPREFIX"
	cmake --build "$SRCDIR/build-portable" -j"$(nproc)"
	# The bundling is a step of linking the executable; make sure it runs even
	# when nothing had to be compiled.
	"$SRCDIR/Linux/deploy-linux.sh" "$SRCDIR/Bin/linux-$(uname -m)" "$QTPREFIX" "$SRCDIR/Bin/linux-$(uname -m)/UltraTTS"
'

#
# The executable in the output directory may be the one an ordinary build put
# there. It is newer than this build's object files, so make would see nothing
# to do and leave it - and it is tied to this machine's glibc. Without it, the
# link step runs.
#
if [ -f "${OUTDIR:?}/UltraTTS" ]; then
	rm -f -- "${OUTDIR:?}/UltraTTS"
fi

if command -v podman > /dev/null 2>&1; then
	RUNTIME=podman
elif command -v docker > /dev/null 2>&1; then
	RUNTIME=docker
elif command -v bwrap > /dev/null 2>&1; then
	RUNTIME=bwrap
else
	echo "build-portable: needs podman, docker or bubblewrap (bwrap)" >&2
	exit 1
fi

echo "build-portable: using $RUNTIME, Qt $QTPREFIX"

if [ "$RUNTIME" != bwrap ]; then
	$RUNTIME build -t "$IMAGE" -f "$SRCDIR/Linux/Dockerfile.portable" "$SRCDIR/Linux"

	# Mounted at the same paths as outside, so the paths CMake records are
	# valid on both sides. :z is for SELinux hosts; harmless elsewhere.
	$RUNTIME run --rm \
		-v "$SRCDIR":"$SRCDIR":z \
		-v "$QTPREFIX":"$QTPREFIX":ro,z \
		-e SRCDIR="$SRCDIR" -e QTPREFIX="$QTPREFIX" \
		"$IMAGE" bash -euc "$BUILD_COMMANDS"
else
	case "$ARCH" in
		x86_64)  IMAGE_ARCH=amd64 ;;
		aarch64) IMAGE_ARCH=arm64 ;;
		*) echo "build-portable: no AlmaLinux 8 image for $ARCH" >&2; exit 1 ;;
	esac

	CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/ultratts"
	ROOT="$CACHE/almalinux8-$IMAGE_ARCH"

	#
	# Inside, this user is root - of a user namespace, which is all installing
	# packages into a directory we own takes. --cap-add ALL keeps the
	# capabilities root would have there; bwrap drops them otherwise and rpm
	# cannot unpack. The mount points for the sources and Qt mirror their
	# paths outside.
	#
	enter()
	{
		root="$1"
		shift
		bwrap --bind "$root" / --dev /dev --proc /proc --tmpfs /tmp \
			--ro-bind /etc/resolv.conf /etc/resolv.conf \
			--unshare-user --uid 0 --gid 0 --cap-add ALL \
			--setenv HOME /root --setenv LANG C.UTF-8 \
			--setenv PATH /usr/sbin:/usr/bin \
			"$@"
	}

	if [ ! -d "$ROOT" ]; then
		echo "build-portable: setting up the AlmaLinux 8 build root in $ROOT (once, about 1 GB)"
		mkdir -p "$CACHE"

		# Assembled under a temporary name and moved into place when complete,
		# so an interrupted setup is never mistaken for a usable root.
		STAGING=$(mktemp -d "$CACHE/almalinux8-$IMAGE_ARCH.XXXXXX")
		python3 -I "$SRCDIR/Linux/pull-image.py" registry-1.docker.io library/almalinux 8 "$IMAGE_ARCH" "$STAGING"
		enter "$STAGING" --ro-bind "$SRCDIR/Linux/portable-setup.sh" /portable-setup.sh --chdir / -- sh /portable-setup.sh
		mv "$STAGING" "$ROOT"
	fi

	mkdir -p "$ROOT$SRCDIR" "$ROOT$QTPREFIX"
	enter "$ROOT" --bind "$SRCDIR" "$SRCDIR" --ro-bind "$QTPREFIX" "$QTPREFIX" \
		--setenv SRCDIR "$SRCDIR" --setenv QTPREFIX "$QTPREFIX" \
		--chdir "$SRCDIR" -- bash -euc "$BUILD_COMMANDS"
fi

#
# The floor is the highest glibc any shipped object asks for - the executable,
# but just as much every library bundled next to it.
#
FLOOR=$(for f in "$OUTDIR/UltraTTS" "$OUTDIR"/lib/*.so* "$OUTDIR"/plugins/*/*.so; do
		[ -f "$f" ] && objdump -T "$f" 2>/dev/null | grep -o 'GLIBC_[0-9.]*'
	done | sed 's/GLIBC_//' | sort -uV | tail -1)

echo
echo "build-portable: done - $OUTDIR"
echo "build-portable: runs on glibc $FLOOR and newer"
