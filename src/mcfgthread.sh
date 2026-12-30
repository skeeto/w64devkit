#!/bin/sh
# Cross-compile and install a static mcfgthread using Meson.
#   $ sh mcfgthread.sh SRCDIR PREFIX LIBDIR [-m32]
# Builds in the current directory for $ARCH. With -m32, builds the 32-bit
# multilib using the x86_64 toolchain. Only the static library is kept.
set -e

src=$1
prefix=$2
libdir=$3
m32=$4

case "$ARCH$m32" in
i686-*|*-m32) cpu_family=x86    cpu=i686   ;;
x86_64-*)     cpu_family=x86_64 cpu=x86_64 ;;
*) printf 'mcfgthread.sh: unsupported ARCH: %s\n' "$ARCH" >&2; exit 1 ;;
esac

cflag= rcflag= dllflags=
if [ -n "$m32" ]; then
    cflag=", '-m32'"
    rcflag=", '--target=pe-i386'"
    dllflags=", '-m', 'i386', '--as-flags=--32'"
fi

build=$PWD/build$m32
cat >cross$m32.txt <<EOF
[binaries]
c = ['$ARCH-gcc'$cflag]
cpp = ['$ARCH-g++'$cflag]
ar = '$ARCH-ar'
strip = '$ARCH-strip'
windres = ['$ARCH-windres'$rcflag]
dlltool = ['$ARCH-dlltool'$dllflags]

[host_machine]
system = 'windows'
cpu_family = '$cpu_family'
cpu = '$cpu'
endian = 'little'

[properties]
skip_sanity_check = true
EOF

meson setup "$build" "$src" \
    --buildtype=release \
    --cross-file cross$m32.txt \
    --prefix="$prefix" \
    --bindir="$build/dll" \
    --includedir="$prefix/include" \
    --libdir="$libdir"
meson compile -C "$build"
meson install -C "$build"
rm -f "$libdir"/libmcfgthread*.dll.a
