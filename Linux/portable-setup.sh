#!/bin/sh
#
# Installs what the portable build needs into an AlmaLinux 8 root. Run inside
# that root - by Dockerfile.portable, or by build-portable.sh when it has to
# make do without a container runtime.
#
# The point of AlmaLinux 8 is its age: glibc 2.28, which is exactly what the
# official Qt 6.8 binaries require, so building here gives the lowest floor
# this Qt permits. The compiler is not the system's GCC 8 but gcc-toolset-13,
# which is built to produce binaries for the *system's* libstdc++: what GCC 13
# needs beyond it is linked in statically. The result runs on the libstdc++
# every glibc 2.28 system has, and none has to be shipped.
#
set -eu

# xcb-util-cursor, which Qt 6 will not start without, is only in EPEL here.
dnf -y install epel-release || true

#
# Toolchain; the headers of what is linked directly (libxcb for the global
# hotkeys, GL and CUPS because Qt's CMake packages insist on them); and the
# libraries Qt's own libraries refer to, which the linker wants to see.
#
# The xcb-util family and libxkbcommon are here for the deploy step, which
# copies them into the bundle - from this root, so they are the old versions.
#
# "|| true": without a container runtime only root exists in here, and the
# odd package that wants files owned by another user (openssh, pulled in by
# git) fails to unpack. None of those is needed; what is gets checked below.
#
dnf -y --setopt=install_weak_deps=False install \
	gcc-toolset-13-gcc gcc-toolset-13-gcc-c++ gcc-toolset-13-binutils \
	make cmake git-core unzip which perl-interpreter \
	libxcb-devel libX11-devel libglvnd-devel mesa-libGL-devel cups-devel \
	fontconfig freetype dbus-libs glib2 \
	libxkbcommon libxkbcommon-x11 \
	xcb-util xcb-util-image xcb-util-keysyms xcb-util-renderutil xcb-util-wm xcb-util-cursor \
	|| true
dnf clean all || true

missing=""
for f in /opt/rh/gcc-toolset-13/root/usr/bin/g++ /usr/bin/cmake /usr/bin/make /usr/bin/git \
         /usr/include/xcb/xcb.h /usr/include/GL/gl.h /usr/lib64/libxcb-cursor.so.0 /usr/lib64/libxkbcommon-x11.so.0; do
	[ -e "$f" ] || missing="$missing $f"
done
if [ -n "$missing" ]; then
	echo "portable-setup: not installed:$missing" >&2
	exit 1
fi
echo "portable-setup: build root ready"
