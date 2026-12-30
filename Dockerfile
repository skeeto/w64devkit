ARG VERSION=2.12.1 \
    PREFIX=/w64devkit
ARG VARIANT=x64

FROM debian:trixie-slim AS base
ARG PREFIX
ENV PREFIX=$PREFIX

RUN apt-get update && apt-get install --yes --no-install-recommends \
  build-essential cmake libgmp-dev libmpc-dev libmpfr-dev m4 meson \
  ninja-build p7zip-full python3 scons

COPY src/w64devkit.ico src/alias.c $PREFIX/src/

# Download stages: each independently downloads, verifies, and unpacks its
# own sources into /dl/. Version+hash ARGs are local to each stage so that
# changing one dependency only invalidates its own download stage cache.
# Source directories are normalized (no version in the directory name).

FROM base AS dl-cross
ARG BINUTILS_VERSION=2.47 \
    BINUTILS_SHA256=154ab23b60070e8f27013c22977f1129425d67d1e8acd6e13010e617811e4cff \
    GCC_VERSION=16.2.0 \
    GCC_SHA256=e6738e29597f733270731aa90600f37ffdc045079dfc27ec7e8192cc81085c3e \
    GMP_VERSION=6.3.0 \
    GMP_SHA256=a3c2b80201b89e68616f4ad30bc66aee4927c3ce50e33929ca819d5c43538898 \
    MCFGTHREAD_VERSION=2.3-ga.2 \
    MCFGTHREAD_SHA256=dc83df1382787580e23eb2f9c37fdc5b789abde7a3f298931ad798221418ecde \
    MINGW_VERSION=14.0.0 \
    MINGW_SHA256=6eaf921d9eb987d3820b364ea9775bc19b965ec81490b6fdd716526c28e1995c \
    MPC_VERSION=1.4.1 \
    MPC_SHA256=91204cd32f164bd3b7c992d4a6a8ce6519511aadab30f78b6982d0bf8d73e931 \
    MPFR_VERSION=4.2.2 \
    MPFR_SHA256=b67ba0383ef7e8a8563734e2e889ef5ec3c3b898a01d00fa0a6869ad81c6ce01
WORKDIR /dl
ADD --checksum=sha256:$BINUTILS_SHA256 \
    https://ftp.wayne.edu/gnu/binutils/binutils-$BINUTILS_VERSION.tar.xz ./
ADD --checksum=sha256:$GCC_SHA256 \
    https://ftp.wayne.edu/gnu/gcc/gcc-$GCC_VERSION/gcc-$GCC_VERSION.tar.xz ./
ADD --checksum=sha256:$GMP_SHA256 \
    https://ftp.wayne.edu/gnu/gmp/gmp-$GMP_VERSION.tar.xz ./
ADD --checksum=sha256:$MPC_SHA256 \
    https://ftp.wayne.edu/gnu/mpc/mpc-$MPC_VERSION.tar.xz ./
ADD --checksum=sha256:$MPFR_SHA256 \
    https://ftp.wayne.edu/gnu/mpfr/mpfr-$MPFR_VERSION.tar.xz ./
ADD --checksum=sha256:$MCFGTHREAD_SHA256 \
    https://github.com/lhmouse/mcfgthread/archive/refs/tags/v$MCFGTHREAD_VERSION.tar.gz \
    mcfgthread-$MCFGTHREAD_VERSION.tar.gz
ADD --checksum=sha256:$MINGW_SHA256 \
    https://downloads.sourceforge.net/project/mingw-w64/mingw-w64/mingw-w64-release/mingw-w64-v$MINGW_VERSION.tar.bz2 ./
RUN mkdir binutils \
 && tar xJf binutils-$BINUTILS_VERSION.tar.xz -C binutils --strip-components=1 \
 && mkdir gcc \
 && tar xJf gcc-$GCC_VERSION.tar.xz -C gcc --strip-components=1 \
 && mkdir gmp \
 && tar xJf gmp-$GMP_VERSION.tar.xz -C gmp --strip-components=1 \
 && mkdir mpc \
 && tar xJf mpc-$MPC_VERSION.tar.xz -C mpc --strip-components=1 \
 && mkdir mpfr \
 && tar xJf mpfr-$MPFR_VERSION.tar.xz -C mpfr --strip-components=1 \
 && mkdir mcfgthread \
 && tar xzf mcfgthread-$MCFGTHREAD_VERSION.tar.gz -C mcfgthread \
        --strip-components=1 \
 && mkdir mingw \
 && tar xjf mingw-w64-v$MINGW_VERSION.tar.bz2 -C mingw --strip-components=1

FROM base AS dl-gdb
ARG GDB_VERSION=18.1 \
    GDB_SHA256=cd9fc3fe2b47743840e42c1592d3d87f8302eb18639c0b8b4ba0898002e2348f \
    EXPAT_VERSION=2.11.0 \
    EXPAT_TAG=R_2_11_0 \
    EXPAT_SHA256=61e7614b602201c28a189dafee78f5bceaee192bbde46a930752ff09cf5542fa
WORKDIR /dl
ADD --checksum=sha256:$GDB_SHA256 \
    https://ftp.wayne.edu/gnu/gdb/gdb-$GDB_VERSION.tar.xz ./
ADD --checksum=sha256:$EXPAT_SHA256 \
    https://github.com/libexpat/libexpat/releases/download/$EXPAT_TAG/expat-$EXPAT_VERSION.tar.xz ./
RUN mkdir gdb \
 && tar xJf gdb-$GDB_VERSION.tar.xz -C gdb --strip-components=1 \
 && mkdir expat \
 && tar xJf expat-$EXPAT_VERSION.tar.xz -C expat --strip-components=1

FROM base AS dl-pdcurses
ARG PDCURSES_VERSION=3.9 \
    PDCURSES_SHA256=590dbe0f5835f66992df096d3602d0271103f90cf8557a5d124f693c2b40d7ec
WORKDIR /dl
ADD --checksum=sha256:$PDCURSES_SHA256 \
    https://downloads.sourceforge.net/project/pdcurses/pdcurses/$PDCURSES_VERSION/PDCurses-$PDCURSES_VERSION.tar.gz ./
RUN mkdir pdcurses \
 && tar xzf PDCurses-$PDCURSES_VERSION.tar.gz -C pdcurses --strip-components=1

FROM base AS dl-make
ARG MAKE_VERSION=4.4.1 \
    MAKE_SHA256=dd16fb1d67bfab79a72f5e8390735c49e3e8e70b4945a15ab1f81ddb78658fb3
WORKDIR /dl
ADD --checksum=sha256:$MAKE_SHA256 \
    https://ftp.wayne.edu/gnu/make/make-$MAKE_VERSION.tar.gz ./
RUN mkdir make \
 && tar xzf make-$MAKE_VERSION.tar.gz -C make --strip-components=1

FROM base AS dl-busybox
ARG BUSYBOX_VERSION=FRP-6354-g5f09fb446 \
    BUSYBOX_SHA256=b076d55e4aca74d57d4e77c2ca77abc94dd4926f424fa752889414e1b68f6ebc
WORKDIR /dl
ADD --checksum=sha256:$BUSYBOX_SHA256 \
    https://github.com/rmyorston/busybox-w32/archive/refs/tags/$BUSYBOX_VERSION.tar.gz \
    busybox-w32-$BUSYBOX_VERSION.tar.gz
RUN mkdir busybox \
 && tar xzf busybox-w32-$BUSYBOX_VERSION.tar.gz -C busybox --strip-components=1 \
 && echo $BUSYBOX_VERSION >busybox/.frp_describe

FROM base AS dl-vim
ARG VIM_VERSION=9.0 \
    VIM_SHA256=a6456bc154999d83d0c20d968ac7ba6e7df0d02f3cb6427fb248660bacfb336e
WORKDIR /dl
ADD --checksum=sha256:$VIM_SHA256 \
    https://ftp.nluug.nl/pub/vim/unix/vim-$VIM_VERSION.tar.bz2 ./
RUN mkdir vim \
 && tar xjf vim-$VIM_VERSION.tar.bz2 -C vim --strip-components=1

FROM base AS dl-quicktags
ARG QUICKTAGS_VERSION=0.2.0 \
    QUICKTAGS_SHA256=c55292068c43b638a4859b553017e425053ae67c9d709ad6b5ce69c581377f94
WORKDIR /dl
ADD --checksum=sha256:$QUICKTAGS_SHA256 \
    https://github.com/skeeto/quicktags/releases/download/v$QUICKTAGS_VERSION/quicktags-$QUICKTAGS_VERSION.tar.gz ./
RUN mkdir quicktags \
 && tar xzf quicktags-$QUICKTAGS_VERSION.tar.gz -C quicktags --strip-components=1

FROM base AS dl-zstd
ARG ZSTD_VERSION=1.6.0 \
    ZSTD_SHA256=2ba599ae2a257976278e7e71e998433a387bfd18aa7b78678229fd5d84f5e9b8
WORKDIR /dl
ADD --checksum=sha256:$ZSTD_SHA256 \
    https://github.com/facebook/zstd/releases/download/v$ZSTD_VERSION/zstd-$ZSTD_VERSION.tar.gz ./
RUN mkdir zstd \
 && tar xzf zstd-$ZSTD_VERSION.tar.gz -C zstd --strip-components=1

FROM base AS dl-tugz
ARG TUGZ_VERSION=1.3.0 \
    TUGZ_SHA256=2ae62a9bebbe5d3f3426057068841fc0fad65a8fb1c2be231c3033979e8d7c2e
WORKDIR /dl
ADD --checksum=sha256:$TUGZ_SHA256 \
    https://github.com/skeeto/tugz/releases/download/v$TUGZ_VERSION/tugz-$TUGZ_VERSION.tar.gz ./
RUN mkdir tugz \
 && tar xzf tugz-$TUGZ_VERSION.tar.gz -C tugz --strip-components=1

FROM base AS dl-quilt
ARG QUILT_VERSION=0.69.4 \
    QUILT_SHA256=21fd1d0a9710850cdde64f9fc5c8ebc42b7e3a34458bdf84dc04d9042d696541
WORKDIR /dl
ADD --checksum=sha256:$QUILT_SHA256 \
    https://github.com/skeeto/quilt.cpp/releases/download/v$QUILT_VERSION/quilt-$QUILT_VERSION.tar.gz ./
RUN mkdir quilt \
 && tar xzf quilt-$QUILT_VERSION.tar.gz -C quilt --strip-components=1

FROM base AS dl-u-config
ARG U_CONFIG_VERSION=0.35.0 \
    U_CONFIG_SHA256=2e42eb04ae1a5c6a3b02f9d7ef126895e24e35825b0d2690345806b21205d250
WORKDIR /dl
ADD --checksum=sha256:$U_CONFIG_SHA256 \
    https://github.com/skeeto/u-config/releases/download/v$U_CONFIG_VERSION/u-config-$U_CONFIG_VERSION.tar.gz ./
RUN mkdir u-config \
 && tar xzf u-config-$U_CONFIG_VERSION.tar.gz -C u-config --strip-components=1

FROM base AS dl-unabashed
ARG UNABASHED_VERSION=0.10.1 \
    UNABASHED_SHA256=14a74fc757b519ecd5af852844a7e94e9b5ba05abe64db9520f86d962532e6e2
WORKDIR /dl
ADD --checksum=sha256:$UNABASHED_SHA256 \
    https://github.com/skeeto/unabashed/releases/download/v$UNABASHED_VERSION/unabashed-$UNABASHED_VERSION.tar.gz ./
RUN mkdir unabashed \
 && tar xzf unabashed-$UNABASHED_VERSION.tar.gz -C unabashed --strip-components=1

FROM base AS dl-ccache
ARG CCACHE_VERSION=4.14.4 \
    CCACHE_SHA256=0f07db5da857f9aec867069799f643c8c44f11318521bfcaeb5633159f57310b \
    XXHASH_VERSION=0.8.4 \
    XXHASH_SHA256=5738270935e7c3d38a79b3adf7c9692566ce7895a25f67de43ad52ab504acd32
WORKDIR /dl
ADD --checksum=sha256:$CCACHE_SHA256 \
    https://github.com/ccache/ccache/releases/download/v$CCACHE_VERSION/ccache-$CCACHE_VERSION.tar.xz ./
ADD --checksum=sha256:$XXHASH_SHA256 \
    https://github.com/Cyan4973/xxhash/archive/refs/tags/v$XXHASH_VERSION.tar.gz \
    xxHash-$XXHASH_VERSION.tar.gz
RUN mkdir ccache \
 && tar xJf ccache-$CCACHE_VERSION.tar.xz -C ccache --strip-components=1 \
 && echo $CCACHE_VERSION >ccache/.version \
 && mkdir xxhash \
 && tar xzf xxHash-$XXHASH_VERSION.tar.gz -C xxhash --strip-components=1

FROM base AS dl-ninja
ARG NINJA_VERSION=1.13.2 \
    NINJA_SHA256=974d6b2f4eeefa25625d34da3cb36bdcebe7fbce40f4c16ac0835fd1c0cbae17
WORKDIR /dl
ADD --checksum=sha256:$NINJA_SHA256 \
    https://github.com/ninja-build/ninja/archive/refs/tags/v$NINJA_VERSION.tar.gz \
    ninja-$NINJA_VERSION.tar.gz
RUN mkdir ninja \
 && tar xzf ninja-$NINJA_VERSION.tar.gz -C ninja --strip-components=1

FROM base AS dl-cmake
ARG CMAKE_VERSION=4.5.1 \
    CMAKE_SHA256=a79bf33cbe05686fdf79c2bbbcfe5e8e62ad16d3d540fa737cbedfeed41fb69e
WORKDIR /dl
ADD --checksum=sha256:$CMAKE_SHA256 \
    https://github.com/Kitware/CMake/releases/download/v$CMAKE_VERSION/cmake-$CMAKE_VERSION.tar.gz ./
RUN mkdir cmake \
 && tar xzf cmake-$CMAKE_VERSION.tar.gz -C cmake --strip-components=1

FROM base AS dl-dcmake
ARG DCMAKE_VERSION=1.9.0 \
    DCMAKE_SHA256=fc79012db469c7c8d757d0559added0ba94459b1fda0c3e2d6cd28771e9e4349
WORKDIR /dl
ADD --checksum=sha256:$DCMAKE_SHA256 \
    https://github.com/skeeto/dcmake/releases/download/v$DCMAKE_VERSION/dcmake-$DCMAKE_VERSION.tar.gz ./
RUN mkdir dcmake \
 && tar xzf dcmake-$DCMAKE_VERSION.tar.gz -C dcmake --strip-components=1

FROM base AS dl-7z
ARG Z7_VERSION=2301 \
    Z7_SHA256=356071007360e5a1824d9904993e8b2480b51b570e8c9faf7c0f58ebe4bf9f74
WORKDIR /dl
ADD --checksum=sha256:$Z7_SHA256 \
    https://downloads.sourceforge.net/project/sevenzip/7-Zip/23.01/7z$Z7_VERSION-src.tar.xz ./
RUN mkdir 7z \
 && tar xJf 7z$Z7_VERSION-src.tar.xz -C 7z

FROM base AS dl-aas-sign
ARG AAS_SIGN_VERSION=1.2.1 \
    AAS_SIGN_SHA256=05933fe256c912d3e92d61062ec86b69dd793457e95588288855444fcd18b23b
WORKDIR /dl
ADD --checksum=sha256:$AAS_SIGN_SHA256 \
    https://github.com/skeeto/aas-sign/releases/download/v$AAS_SIGN_VERSION/aas-sign-$AAS_SIGN_VERSION.tar.gz ./
RUN mkdir aas-sign \
 && tar xzf aas-sign-$AAS_SIGN_VERSION.tar.gz -C aas-sign --strip-components=1

FROM base AS dl-nsis
ARG NSIS_VERSION=3.13 \
    NSIS_SHA256=a8ffe024602d46b6d766f9e1ce30c324ad2a24daeacd3efc2642d436a0c157ac
WORKDIR /dl
ADD --checksum=sha256:$NSIS_SHA256 \
    https://downloads.sourceforge.net/project/nsis/NSIS%203/$NSIS_VERSION/nsis-$NSIS_VERSION-src.tar.bz2 ./
RUN mkdir nsis \
 && tar xjf nsis-$NSIS_VERSION-src.tar.bz2 -C nsis --strip-components=1

# Build cross-compiler

FROM dl-cross AS variant-x64
ENV ARCH=x86_64-w64-mingw32 \
    GCC_ARCH_FLAG="--with-arch-32=pentium4 --with-fpmath=sse" \
    GCC_MULTILIB=enable \
    CRT_LIB32=enable \
    CRT_LIB64=enable \
    LARGE_ADDRESS_FLAG="" \
    BUSYBOX_CONFIG=mingw64u_defconfig \
    ZSTD_THREAD_FLAG="" \
    ZSTD_CLI_FLAGS=-DZSTDCLI_DECOMPRESS_WINDOWLOG=31 \
    CMAKE_WINNT_C_FLAGS="" \
    CMAKE_WINNT_CXX_FLAGS="" \
    NSIS_ARCH=amd64

FROM dl-cross AS variant-x86
ENV ARCH=i686-w64-mingw32 \
    GCC_ARCH_FLAG="--with-arch=pentium4 --with-fpmath=sse" \
    GCC_MULTILIB=disable \
    CRT_LIB32=enable \
    CRT_LIB64=disable \
    LARGE_ADDRESS_FLAG=-Wl,--large-address-aware \
    BUSYBOX_CONFIG=mingw32w_defconfig \
    ZSTD_THREAD_FLAG=HAVE_THREAD=0 \
    ZSTD_CLI_FLAGS="" \
    CMAKE_WINNT_C_FLAGS="-O2 -D_WIN32_WINNT=0x0601" \
    CMAKE_WINNT_CXX_FLAGS="-O2 -D_WIN32_WINNT=0x0601" \
    NSIS_ARCH=x86

# Quilt.cpp for the build host, which applies every patch queue below.
# The same build generates the amalgamation for the distributed quilt.exe.
FROM base AS host-quilt
COPY --from=dl-quilt /dl/quilt /dl/quilt
WORKDIR /x-quilt
RUN cmake -S /dl/quilt -B . -DCMAKE_BUILD_TYPE=Release \
 && cmake --build . -j$(nproc) --target quilt amalgam \
 && install -s quilt /usr/local/bin/

FROM variant-${VARIANT} AS cross
COPY --from=host-quilt /usr/local/bin/quilt /usr/local/bin/

WORKDIR /dl/binutils
COPY src/binutils/ $PREFIX/src/binutils/
# Patch queues are applied with quilt, ordered by each queue's series
# file. The .pc/ state is removed after each push: source trees are
# never popped, and a stale .pc would block pushing a second queue
# onto the same tree later (gcc then gcc-final).
RUN sed -ri 's/(static bool insert_timestamp = )/\1!/' ld/emultempl/pe*.em \
 && sed -ri 's/(int pe_enable_stdcall_fixup = )/\1!!/' ld/emultempl/pe*.em \
 && QUILT_PATCHES=$PREFIX/src/binutils quilt push -a \
 && rm -rf .pc
WORKDIR /x-binutils
RUN /dl/binutils/configure \
        --prefix=/bootstrap \
        --with-sysroot=/bootstrap \
        --target=$ARCH \
        --disable-nls \
        --with-static-standard-libraries \
        --disable-multilib \
 && make MAKEINFO=true -j$(nproc) \
 && make MAKEINFO=true install

# Fixes i686 Windows XP regression
# https://sourceforge.net/p/mingw-w64/bugs/821/
RUN sed -i /OpenThreadToken/d /dl/mingw/mingw-w64-crt/lib32/kernel32.def

COPY src/mingw/ $PREFIX/src/mingw/
RUN cd /dl/mingw \
 && QUILT_PATCHES=$PREFIX/src/mingw quilt push -a \
 && rm -rf .pc

WORKDIR /x-mingw-headers
RUN printf '#include <crtdefs.h>\n#if __has_include_next(<stddef.h>)\n#include_next <stddef.h>\n#endif\n' \
      >/dl/mingw/mingw-w64-headers/crt/stddef.h \
 && /dl/mingw/mingw-w64-headers/configure \
        --prefix=/bootstrap \
        --host=$ARCH \
        --with-default-msvcrt=msvcrt-os \
 && make -j$(nproc) \
 && make install

WORKDIR /bootstrap
RUN ln -s /bootstrap mingw

WORKDIR /x-gcc
COPY src/gcc/ $PREFIX/src/gcc/
RUN (cd /dl/gcc \
     && QUILT_PATCHES=$PREFIX/src/gcc quilt push -a \
     && rm -rf .pc) \
 && /dl/gcc/configure \
        --prefix=/bootstrap \
        --with-sysroot=/bootstrap \
        $GCC_ARCH_FLAG \
        --${GCC_MULTILIB}-multilib \
        --target=$ARCH \
        --enable-static \
        --disable-shared \
        --with-pic \
        --enable-languages=c,c++,fortran \
        --enable-libgomp \
        --enable-threads=mcf \
        --enable-tls \
        --enable-version-specific-runtime-libs \
        --disable-libstdcxx-verbose \
        --disable-dependency-tracking \
        --disable-nls \
        --disable-lto \
        CFLAGS_FOR_TARGET="-O2" \
        CXXFLAGS_FOR_TARGET="-O2" \
        LDFLAGS_FOR_TARGET="-s" \
        CFLAGS="-O2" \
        CXXFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) all-gcc \
 && make install-gcc

ENV PATH="/bootstrap/bin:${PATH}"

COPY src/libmemory.c src/libchkstk.S $PREFIX/src/
RUN mkdir -p $PREFIX/lib \
 && CC=$ARCH-gcc AR=$ARCH-ar DESTDIR=$PREFIX/lib/ \
        sh $PREFIX/src/libmemory.c \
 && ln $PREFIX/lib/libmemory.a /bootstrap/lib/ \
 && CC=$ARCH-gcc AR=$ARCH-ar DESTDIR=$PREFIX/lib/ \
        sh $PREFIX/src/libchkstk.S \
 && ln $PREFIX/lib/libchkstk.a /bootstrap/lib/ \
 && if [ "$GCC_MULTILIB" = enable ]; then \
        mkdir -p $PREFIX/lib32 /bootstrap/lib32 \
     && CC="$ARCH-gcc -m32" AR=$ARCH-ar DESTDIR=$PREFIX/lib32/ \
            sh $PREFIX/src/libmemory.c \
     && ln $PREFIX/lib32/libmemory.a /bootstrap/lib32/ \
     && CC="$ARCH-gcc -m32" AR=$ARCH-ar DESTDIR=$PREFIX/lib32/ \
            sh $PREFIX/src/libchkstk.S \
     && ln $PREFIX/lib32/libchkstk.a /bootstrap/lib32/ ; \
    fi

WORKDIR /x-mingw-crt
RUN /dl/mingw/mingw-w64-crt/configure \
        --prefix=/bootstrap \
        --host=$ARCH \
        --with-default-msvcrt=msvcrt-os \
        --disable-dependency-tracking \
        --${CRT_LIB32}-lib32 \
        --${CRT_LIB64}-lib64 \
        CFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && make install

WORKDIR /x-winpthreads
RUN /dl/mingw/mingw-w64-libraries/winpthreads/configure \
        --prefix=/bootstrap \
        --host=$ARCH \
        --enable-static \
        --disable-shared \
        CFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && make install

WORKDIR /x-winpthreads32
RUN if [ "$GCC_MULTILIB" = enable ]; then \
        /dl/mingw/mingw-w64-libraries/winpthreads/configure \
            --prefix=/bootstrap \
            --libdir=/bootstrap/lib32 \
            --host=$ARCH \
            --enable-static \
            --disable-shared \
            CC="$ARCH-gcc -m32" \
            CFLAGS="-O2" \
            LDFLAGS="-s" \
     && make -j$(nproc) \
     && make install ; \
    fi

# libgcc and libstdc++ are built on mcfgthread (--enable-threads=mcf), so
# it must be in place before the rest of GCC. Static only, like the rest
# of the runtime.
WORKDIR /x-mcfgthread
COPY src/mcfgthread.sh $PREFIX/src/
RUN sh $PREFIX/src/mcfgthread.sh /dl/mcfgthread /bootstrap /bootstrap/lib \
 && if [ "$GCC_MULTILIB" = enable ]; then \
        sh $PREFIX/src/mcfgthread.sh /dl/mcfgthread /bootstrap \
            /bootstrap/lib32 -m32 ; \
    fi

WORKDIR /x-gcc
RUN make -j$(nproc) \
 && make install

# Cross-compile GCC

# GCC has a UTF-8 manifest, and so passes UTF-8 file names to Binutils.
# Without the same manifest, Binutils receives them converted to the
# system code page, which loses any character outside of it. Link GCC's
# own manifest into each Binutils program, and later GDB. Windows XP
# accepts this manifest and ignores its code page (issue #315).
WORKDIR /binutils
RUN $ARCH-windres /dl/gcc/gcc/config/i386/utf8-mingw32.rc utf8-manifest.o \
 && /dl/binutils/configure \
        --prefix=$PREFIX \
        --with-sysroot=$PREFIX \
        --host=$ARCH \
        --target=$ARCH \
        --disable-nls \
        --with-static-standard-libraries \
        CFLAGS="-O2" \
        LDFLAGS="-s $LARGE_ADDRESS_FLAG -Wl,/binutils/utf8-manifest.o" \
 && make MAKEINFO=true tooldir=$PREFIX -j$(nproc) \
 && make MAKEINFO=true tooldir=$PREFIX install \
 && rm $PREFIX/bin/dllwrap.exe $PREFIX/bin/elfedit.exe $PREFIX/bin/readelf.exe

WORKDIR /gmp
RUN /dl/gmp/configure \
        --prefix=/deps \
        --host=$ARCH \
        --disable-assembly \
        --enable-static \
        --disable-shared \
        CC=$ARCH-gcc \
        CFLAGS="-std=gnu17 -O2" \
        CXXFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && make install

WORKDIR /mpfr
RUN /dl/mpfr/configure \
        --prefix=/deps \
        --host=$ARCH \
        --with-gmp=/deps \
        --enable-static \
        --disable-shared \
        CC=$ARCH-gcc \
        CFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && make install

WORKDIR /mpc
RUN /dl/mpc/configure \
        --prefix=/deps \
        --host=$ARCH \
        --with-gmp=/deps \
        --with-mpfr=/deps \
        --enable-static \
        --disable-shared \
        CC=$ARCH-gcc \
        CFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && make install

WORKDIR /zlib
RUN /dl/binutils/zlib/configure \
        --host=$ARCH \
        CFLAGS="-O2" \
 && make -j$(nproc) libz.a \
 && cp libz.a /deps/lib/ \
 && cp /dl/binutils/zlib/zlib.h /dl/binutils/zlib/zconf.h /deps/include/

WORKDIR /mingw-headers
RUN /dl/mingw/mingw-w64-headers/configure \
        --prefix=$PREFIX \
        --host=$ARCH \
        --enable-idl \
        --with-default-msvcrt=msvcrt-os \
 && make -j$(nproc) \
 && make install

WORKDIR /mingw-crt
RUN /dl/mingw/mingw-w64-crt/configure \
        --prefix=$PREFIX \
        --host=$ARCH \
        --with-default-msvcrt=msvcrt-os \
        --disable-dependency-tracking \
        --${CRT_LIB32}-lib32 \
        --${CRT_LIB64}-lib64 \
        CFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && make install

COPY src/threads.c $PREFIX/src/
COPY src/threads.h $PREFIX/include/
RUN $ARCH-gcc -c -Oz -I$PREFIX/include/ \
        -ffunction-sections -Wa,--no-pad-sections $PREFIX/src/threads.c \
 && $ARCH-ar r $PREFIX/lib/libmingwex.a threads.o \
 && if [ "$GCC_MULTILIB" = enable ]; then \
        $ARCH-gcc -m32 -c -Oz -I$PREFIX/include/ \
            -ffunction-sections -Wa,--no-pad-sections \
            -o threads32.o $PREFIX/src/threads.c \
     && $ARCH-ar r $PREFIX/lib32/libmingwex.a threads32.o ; \
    fi

WORKDIR /winpthreads
RUN /dl/mingw/mingw-w64-libraries/winpthreads/configure \
        --prefix=$PREFIX \
        --host=$ARCH \
        --enable-static \
        --disable-shared \
        CFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && make install

WORKDIR /winpthreads32
RUN if [ "$GCC_MULTILIB" = enable ]; then \
        /dl/mingw/mingw-w64-libraries/winpthreads/configure \
            --prefix=$PREFIX \
            --libdir=$PREFIX/lib32 \
            --host=$ARCH \
            --enable-static \
            --disable-shared \
            CC="$ARCH-gcc -m32" \
            CFLAGS="-O2" \
            LDFLAGS="-s" \
     && make -j$(nproc) \
     && make install ; \
    fi

WORKDIR /mcfgthread
RUN sh $PREFIX/src/mcfgthread.sh /dl/mcfgthread $PREFIX $PREFIX/lib \
 && if [ "$GCC_MULTILIB" = enable ]; then \
        sh $PREFIX/src/mcfgthread.sh /dl/mcfgthread $PREFIX \
            $PREFIX/lib32 -m32 ; \
    fi

# GCC needs iconv for -finput-charset and -fexec-charset, and GDB to print
# strings. Private to those two builds, so not installed in the kit, and
# apart from /deps so that nothing else detects it.
COPY src/libiconv.c src/iconv.h $PREFIX/src/
RUN mkdir -p /deps/iconv/include /deps/iconv/lib \
 && cp $PREFIX/src/iconv.h /deps/iconv/include/ \
 && CC=$ARCH-gcc AR=$ARCH-ar DESTDIR=/deps/iconv/lib/ \
        sh $PREFIX/src/libiconv.c

# GCC links its UTF-8 manifest only into the driver and compilers, which
# leaves out collect2, through which every file name passes on its way to
# the linker. Disable that and link the manifest into all of its programs
# like Binutils.
WORKDIR /gcc
COPY src/gcc-final/ $PREFIX/src/gcc-final/
RUN (cd /dl/gcc \
     && QUILT_PATCHES=$PREFIX/src/gcc-final quilt push -a \
     && rm -rf .pc) \
 && /dl/gcc/configure \
        --prefix=$PREFIX \
        --with-sysroot=$PREFIX \
        --with-native-system-header-dir=/include \
        $GCC_ARCH_FLAG \
        --${GCC_MULTILIB}-multilib \
        --target=$ARCH \
        --host=$ARCH \
        --enable-static \
        --disable-shared \
        --with-pic \
        --with-gmp=/deps \
        --with-mpc=/deps \
        --with-mpfr=/deps \
        --with-libiconv-prefix=/deps/iconv \
        --enable-languages=c,c++,fortran \
        --enable-libgomp \
        --enable-threads=mcf \
        --enable-tls \
        --enable-version-specific-runtime-libs \
        --disable-libstdcxx-verbose \
        --disable-dependency-tracking \
        --disable-lto \
        --disable-nls \
        --disable-win32-registry \
        --disable-win32-utf8-manifest \
        --enable-mingw-wildcard \
        CXX_FOR_TARGET="$ARCH-c++ -nostdinc++" \
        CFLAGS_FOR_TARGET="-O2" \
        CXXFLAGS_FOR_TARGET="-O2" \
        LDFLAGS_FOR_TARGET="-s" \
        CFLAGS="-O2" \
        CXXFLAGS="-O2" \
        LDFLAGS="-s $LARGE_ADDRESS_FLAG -Wl,/binutils/utf8-manifest.o" \
 && make -j$(nproc) \
 && make install \
 && rm -f $PREFIX/bin/ld.bfd.exe \
 && $ARCH-gcc -DEXE=g++.exe -DCMD=c++ \
        -Oz -fno-asynchronous-unwind-tables \
        -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/c++.exe \
        $PREFIX/src/alias.c -lkernel32

# Create various tool aliases
RUN $ARCH-gcc -DEXE=gcc.exe -DCMD=cc \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/cc.exe $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=gcc.exe -DCMD="cc -std=c99" \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/c99.exe $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=gcc.exe -DCMD="cc -ansi" \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/c89.exe $PREFIX/src/alias.c -lkernel32 \
 && printf '%s\n' addr2line ar as c++filt cpp dlltool g++ \
      gcc gcc-ar gcc-nm gcc-ranlib gcov gcov-dump gcov-tool gendef gfortran \
      ld nm objcopy objdump ranlib size strings strip uuidgen widl \
      windmc windres \
    | xargs -I{} -P$(nproc) \
          $ARCH-gcc -DEXE={}.exe -DCMD=$ARCH-{} \
            -Oz -fno-asynchronous-unwind-tables \
            -Wl,--gc-sections -s -nostdlib \
            -o $PREFIX/bin/$ARCH-{}.exe $PREFIX/src/alias.c -lkernel32

# Create i686 tool aliases
RUN if [ "$GCC_MULTILIB" = enable ]; then \
    printf '%s\n' addr2line ar c++filt gcc-ar gcc-nm gcc-ranlib gcov \
        gcov-dump gcov-tool gendef nm objcopy objdump ranlib size strings \
        strip uuidgen windmc \
    | xargs -I{} -P$(nproc) \
          $ARCH-gcc -DEXE={}.exe -DCMD=i686-w64-mingw32-{} \
            -Oz -fno-asynchronous-unwind-tables \
            -Wl,--gc-sections -s -nostdlib \
            -o $PREFIX/bin/i686-w64-mingw32-{}.exe \
            $PREFIX/src/alias.c -lkernel32 \
 && printf '%s\n' cpp gcc g++ gfortran \
    | xargs -I{} -P$(nproc) \
          $ARCH-gcc -DEXE={}.exe -DCMD="i686-w64-mingw32-{} -m32" \
            -Oz -fno-asynchronous-unwind-tables \
            -Wl,--gc-sections -s -nostdlib \
            -o $PREFIX/bin/i686-w64-mingw32-{}.exe \
            $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=as.exe -DCMD="i686-w64-mingw32-as --32" \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/i686-w64-mingw32-as.exe \
        $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=ld.exe -DCMD="i686-w64-mingw32-ld -m i386pe" \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/i686-w64-mingw32-ld.exe \
        $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=dlltool.exe \
        -DCMD="i686-w64-mingw32-dlltool -m i386 --as-flags=--32" \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/i686-w64-mingw32-dlltool.exe \
        $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=widl.exe \
        -DCMD="i686-w64-mingw32-widl --win32" \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/i686-w64-mingw32-widl.exe \
        $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=windres.exe \
        -DCMD="i686-w64-mingw32-windres --target=pe-i386" \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/i686-w64-mingw32-windres.exe \
        $PREFIX/src/alias.c -lkernel32 ; \
    fi

# Build some extra development tools

FROM cross AS build-gendef

WORKDIR /mingw-tools/gendef
RUN /dl/mingw/mingw-w64-tools/gendef/configure \
        --host=$ARCH \
        CFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && mkdir -p /out/bin \
 && cp gendef.exe /out/bin/

WORKDIR /dl/mingw/mingw-w64-tools/widl
COPY src/uuidgen.c $PREFIX/src/
RUN ./configure \
        --host=$ARCH \
        --prefix=$PREFIX \
        --with-widl-includedir=$PREFIX/include \
        CFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && cp widl.exe /out/bin/ \
 && $ARCH-gcc -nostartfiles -Oz -s -o /out/bin/uuidgen.exe \
        $PREFIX/src/uuidgen.c -lmemory

FROM cross AS build-quilt
COPY --from=host-quilt /x-quilt/quilt.cpp /out/src/
COPY --from=dl-quilt /dl/quilt/docs/quilt.1 /out/share/man/man1/
RUN mkdir -p /out/bin \
 && $ARCH-g++ -std=c++20 -O2 -fno-exceptions -s \
        -o /out/bin/quilt.exe /out/src/quilt.cpp

FROM cross AS build-u-config
COPY --from=dl-u-config /dl/ /dl/

WORKDIR /dl/u-config
RUN make amalgamation \
 && mkdir -p /out/bin /out/src /out/share/man/man1 \
 && cp pkg-config.c /out/src/ \
 && cp u-config.1 /out/share/man/man1/ \
 && $ARCH-gcc \
        -Oz -fno-asynchronous-unwind-tables -fno-builtin -Wl,--gc-sections \
        -s -nostdlib -o /out/bin/pkg-config.exe /out/src/pkg-config.c \
        -lkernel32 \
 && $ARCH-gcc -DEXE=pkg-config.exe -DCMD=pkg-config \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o /out/bin/$ARCH-pkg-config.exe $PREFIX/src/alias.c -lkernel32

# The shell: one image under four names, since its name picks the mode
# (sh, ash, lash: native paths; bash: MSYS2 paths), and a stub's extra
# process would cost every line make runs. Flags as unabashed's
# CMakeLists.txt; x86 also runs on XP.
FROM cross AS build-unabashed
COPY --from=dl-unabashed /dl/ /dl/
WORKDIR /dl/unabashed
RUN case $ARCH in \
      i686-*) XP_FLAG=-Wl,--major-subsystem-version=5,--minor-subsystem-version=1 ;; \
      *)      XP_FLAG= ;; \
    esac \
 && mkdir -p /out/bin /out/share/man/man1 \
 && $ARCH-g++ -nostartfiles -fno-exceptions -fno-rtti -O2 -s \
        $XP_FLAG $LARGE_ADDRESS_FLAG \
        -o /out/bin/sh.exe main_win32.cpp \
 && for n in ash lash bash; do cp /out/bin/sh.exe /out/bin/$n.exe; done \
 && cp unabashed.1 /out/share/man/man1/

# Build PDCurses once and reuse it for both gdb and ccmake.
FROM cross AS build-pdcurses
COPY --from=dl-pdcurses /dl/pdcurses /dl/pdcurses

WORKDIR /dl/pdcurses
RUN make -j$(nproc) -C wincon \
       CC=$ARCH-gcc AR=$ARCH-ar CFLAGS="-I.. -O2 -DPDC_WIDE -DPDC_FORCE_UTF8" pdcurses.a \
 && mkdir -p /deps/lib /deps/include \
 && cp wincon/pdcurses.a /deps/lib/libcurses.a \
 && cp curses.h /deps/include/curses.h

FROM cross AS build-gdb
COPY --from=dl-gdb /dl/ /dl/
COPY --from=build-pdcurses /deps/lib/libcurses.a /deps/lib/
COPY --from=build-pdcurses /deps/include/curses.h /deps/include/

WORKDIR /expat
RUN /dl/expat/configure \
        --prefix=/deps \
        --host=$ARCH \
        --disable-shared \
        --without-docbook \
        --without-examples \
        --without-tests \
        CFLAGS="-O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && make install

# GDB's configure looks for iconvlist without linking libiconv, so does not
# find it, and GDB would instead run whatever "iconv" is on PATH to learn
# which character sets it has.
WORKDIR /gdb
COPY src/gdb/ $PREFIX/src/gdb/
RUN (cd /dl/gdb \
     && QUILT_PATCHES=$PREFIX/src/gdb quilt push -a \
     && rm -rf .pc) \
 && sed -i 's/quiet = 0/quiet = 1/' /dl/gdb/gdb/main.c \
 && /dl/gdb/configure \
        --host=$ARCH \
        --enable-tui \
        --with-libiconv-prefix=/deps/iconv \
        CFLAGS="-std=gnu17 -O2 -D__MINGW_USE_VC2005_COMPAT -DPDC_WIDE -I/deps/include" \
        CXXFLAGS="-O2 -D__MINGW_USE_VC2005_COMPAT -DPDC_WIDE -I/deps/include" \
        LDFLAGS="-s -L/deps/lib $LARGE_ADDRESS_FLAG -Wl,/binutils/utf8-manifest.o" \
 && ac_cv_func_iconvlist=yes make MAKEINFO=true -j$(nproc) \
 && mkdir -p /out/bin /out/share/man/man1 /out/share/man/man5 \
 && cp gdb/.libs/gdb.exe gdbserver/gdbserver.exe /out/bin/ \
 && cp /dl/gdb/gdb/doc/gdb.1 /dl/gdb/gdb/doc/gdbserver.1 \
       /out/share/man/man1/ \
 && cp /dl/gdb/gdb/doc/gdbinit.5 /out/share/man/man5/

FROM cross AS build-make
COPY --from=dl-make /dl/ /dl/

WORKDIR /make
COPY src/make/ $PREFIX/src/make/
RUN (cd /dl/make \
     && QUILT_PATCHES=$PREFIX/src/make quilt push -a \
     && rm -rf .pc) \
 && /dl/make/configure \
        --host=$ARCH \
        --disable-nls \
        CFLAGS="-std=gnu17 -O2" \
        LDFLAGS="-s" \
 && make -j$(nproc) \
 && mkdir -p /out/bin /out/share/man/man1 \
 && cp make.exe /out/bin/ \
 && cp /dl/make/doc/make.1 /out/share/man/man1/ \
 && $ARCH-gcc -DEXE=make.exe -DCMD=make \
        -Oz -fno-asynchronous-unwind-tables \
        -Wl,--gc-sections -s -nostdlib \
        -o /out/bin/mingw32-make.exe $PREFIX/src/alias.c -lkernel32

FROM cross AS build-busybox
COPY --from=dl-busybox /dl/ /dl/

WORKDIR /dl/busybox
COPY src/busybox/ $PREFIX/src/busybox/
COPY src/busybox-alias.c src/busybox.config $PREFIX/src/
# Kconfig keeps the first assignment of each symbol, so prepended overrides
# win over the stock defconfig. Then fail if any override did not survive
# (unknown symbol, out of range, unmet dependency).
RUN QUILT_PATCHES=$PREFIX/src/busybox quilt push -a \
 && rm -rf .pc \
 && cat $PREFIX/src/busybox.config configs/$BUSYBOX_CONFIG \
        >configs/w64devkit_defconfig \
 && make w64devkit_defconfig \
 && ! grep -x 'CONFIG_.*\|# CONFIG_.* is not set' $PREFIX/src/busybox.config \
      | grep -vxFf .config \
 && make -j$(nproc) CROSS_COMPILE=$ARCH- \
    CONFIG_EXTRA_CFLAGS="-D_WIN32_WINNT=0x502" \
 && mkdir -p /out/bin \
 && cp busybox.exe /out/bin/

# Create BusyBox command aliases (like "busybox --install")
RUN $ARCH-gcc -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s \
      -nostdlib -o alias.exe $PREFIX/src/busybox-alias.c -lkernel32 \
 && printf '%s\n' arch awk base32 base64 basename bc bunzip2 bzcat \
      bzip2 cal cat cdrop chattr chmod cksum clear cmp comm cp cpio crc32 cut \
      date dc dd df diff dirname dos2unix du echo ed egrep env expand \
      expr factor false fgrep find flock fold free fsync getopt grep groups \
      hd head hexdump httpd iconv id inotifyd install ipcalc jn join kill \
      killall less ln logname ls lsattr lzcat lzma lzop lzopcat man \
      md5sum mkdir mktemp mv nc nl nproc od paste patch pdrop pgrep pidof \
      ping ping6 pipe_progress pkill printenv printf ps pwd readlink realpath \
      reset rev \
      rm rmdir sed seq sha1sum sha256sum sha384sum sha3sum sha512sum shred \
      shuf sleep sort split ssl_client stat stty sum sync tac tail tar tee \
      test time timeout touch \
      tr true truncate ts ttysize uname uncompress unexpand uniq unix2dos \
      unlzma unlzop unxz uptime usleep uudecode uuencode watch \
      wc wget which whoami whois xargs xz xzcat yes \
    | xargs -I{} cp alias.exe /out/bin/{}.exe

FROM cross AS build-vim
COPY --from=dl-vim /dl/ /dl/

WORKDIR /dl/vim
COPY src/rexxd.c $PREFIX/src/
COPY src/vim/ $PREFIX/src/vim/
RUN QUILT_PATCHES=$PREFIX/src/vim quilt push -a \
 && rm -rf .pc \
 && ARCH= make -C src -j$(nproc) -f Make_ming.mak CC="$ARCH-gcc -std=gnu17" \
        OPTIMIZE=SPEED STATIC_STDCPLUS=yes HAS_GCC_EH=no \
        UNDER_CYGWIN=yes CROSS=yes CROSS_COMPILE=$ARCH- \
        FEATURES=HUGE VIMDLL=yes NETBEANS=no WINVER=0x0501 \
 && $ARCH-strip src/vimrun.exe \
 && rm -rf runtime/tutor/tutor.* \
 && mkdir -p /out/bin /out/share \
 && cp -r runtime /out/share/vim \
 && cp src/vimrun.exe src/gvim.exe src/vim.exe src/*.dll /out/share/vim/ \
 && $ARCH-gcc -DEXE=../share/vim/gvim.exe -DCMD=gvim -DUNSET=SHELL \
        -mwindows \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o /out/bin/gvim.exe $PREFIX/src/alias.c -lkernel32 \
 && printf '%s\n' vim vi \
    | xargs -I{} -P$(nproc) \
          $ARCH-gcc -DEXE=../share/vim/vim.exe -DCMD=vim -DUNSET=SHELL \
            -Oz -fno-asynchronous-unwind-tables \
            -Wl,--gc-sections -s -nostdlib \
            -o /out/bin/{}.exe $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=../share/vim/vim.exe -DUNSET=SHELL \
        -DCMD='vim -N -u NONE "+e `=tempname()`" \
               "+r $VIMRUNTIME/tutor/tutor" +1d +w' \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o /out/bin/vimtutor.exe $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -nostartfiles -O2 -funroll-loops -s -o /out/bin/xxd.exe \
        $PREFIX/src/rexxd.c -lmemory

FROM cross AS build-quicktags
COPY --from=dl-quicktags /dl/ /dl/

WORKDIR /dl/quicktags
RUN mkdir -p /out/bin /out/share/man/man1 \
 && $ARCH-g++ -O2 -nostartfiles -static-libgcc -s \
        -Wl,--stack,0x800000 -Wl,--gc-sections $LARGE_ADDRESS_FLAG \
        -o /out/bin/ctags.exe main_win32.cpp \
 && cp man/ctags.1 /out/share/man/man1/

FROM cross AS build-zstd
COPY --from=dl-zstd /dl/ /dl/
COPY src/zstd/ $PREFIX/src/zstd/
RUN cd /dl/zstd \
 && QUILT_PATCHES=$PREFIX/src/zstd quilt push -a \
 && rm -rf .pc

WORKDIR /dl/zstd/lib
RUN make -j$(nproc) CC=$ARCH-gcc AR=$ARCH-ar CFLAGS="-O2" libzstd.a \
 && cp libzstd.a /deps/lib/ \
 && cp zstd.h zstd_errors.h zdict.h /deps/include/

WORKDIR /dl/zstd
RUN make -j$(nproc) -C programs zstd \
        CC=$ARCH-gcc CFLAGS="-O2 $ZSTD_CLI_FLAGS" \
        LDFLAGS="-s $LARGE_ADDRESS_FLAG" EXT=.exe \
        $ZSTD_THREAD_FLAG \
 && mkdir -p /out/bin /out/share/man/man1 \
 && cp programs/zstd.exe /out/bin/ \
 && cp programs/zstd.1 /out/share/man/man1/ \
 && $ARCH-gcc -DEXE=zstd.exe -DCMD=unzstd \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o /out/bin/unzstd.exe $PREFIX/src/alias.c -lkernel32

FROM cross AS build-tugz
COPY --from=dl-tugz /dl/ /dl/

WORKDIR /tugz
RUN cmake -P /dl/tugz/cmake/amalgamate.cmake \
 && mkdir -p /out/bin /out/share/man/man1 \
 && cp /dl/tugz/man/gzip.1 /dl/tugz/man/unzip.1 /dl/tugz/man/zip.1 \
       /out/share/man/man1/ \
 && printf '%s\n' gzip unzip zip \
    | xargs -I{} -P$(nproc) \
          $ARCH-gcc -O2 -nostartfiles -s $LARGE_ADDRESS_FLAG \
            -o /out/bin/{}.exe {}.c -lmemory \
 && printf '%s\n' gunzip zcat \
    | xargs -I{} -P$(nproc) \
          $ARCH-gcc -DEXE=gzip.exe -DCMD={} \
            -Oz -fno-asynchronous-unwind-tables \
            -Wl,--gc-sections -s -nostdlib \
            -o /out/bin/{}.exe $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=unzip.exe -DCMD=zipinfo \
        -Oz -fno-asynchronous-unwind-tables \
        -Wl,--gc-sections -s -nostdlib \
        -o /out/bin/zipinfo.exe $PREFIX/src/alias.c -lkernel32

FROM cross AS build-ccache
COPY --from=dl-ccache /dl/ /dl/
COPY --from=build-zstd /deps/ /deps/

WORKDIR /dl/xxhash
RUN make -j$(nproc) CC=$ARCH-gcc AR=$ARCH-ar CFLAGS="-O2" libxxhash.a \
 && cp libxxhash.a /deps/lib/ \
 && cp xxhash.h /deps/include/

WORKDIR /ccache
RUN cmake -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Windows \
        -DCMAKE_C_COMPILER=$ARCH-gcc \
        -DCMAKE_CXX_COMPILER=$ARCH-g++ \
        -DCMAKE_RC_COMPILER=$ARCH-windres \
        -DCMAKE_FIND_ROOT_PATH=/deps \
        -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
        -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
        -DCMAKE_EXE_LINKER_FLAGS="-s" \
        -DDEPS=LOCAL \
        -DREDIS_STORAGE_BACKEND=OFF \
        -DHTTP_STORAGE_BACKEND=OFF \
        -DENABLE_TESTING=OFF \
        -DENABLE_DOCUMENTATION=OFF \
        /dl/ccache \
 && make -j$(nproc) \
 && mkdir -p /out/bin /out/lib/ccache \
 && cp ccache.exe /out/bin/

RUN $ARCH-gcc -DEXE=ccache.exe -DCMD=gcc \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o /out/bin/ccache-gcc.exe $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc -DEXE=ccache.exe -DCMD=g++ \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o /out/bin/ccache-g++.exe $PREFIX/src/alias.c -lkernel32 \
 && printf '%s\n' gcc cc c89 c99 $ARCH-gcc \
    | xargs -I{} -P$(nproc) \
          $ARCH-gcc -DEXE=../../bin/ccache.exe -DCMD=gcc \
            -Oz -fno-asynchronous-unwind-tables \
            -Wl,--gc-sections -s -nostdlib \
            -o /out/lib/ccache/{}.com $PREFIX/src/alias.c -lkernel32 \
 && printf '%s\n' g++ c++ $ARCH-g++ \
    | xargs -I{} -P$(nproc) \
          $ARCH-gcc -DEXE=../../bin/ccache.exe -DCMD=g++ \
            -Oz -fno-asynchronous-unwind-tables \
            -Wl,--gc-sections -s -nostdlib \
            -o /out/lib/ccache/{}.com $PREFIX/src/alias.c -lkernel32

FROM cross AS build-ninja
COPY --from=dl-ninja /dl/ /dl/
COPY src/ninja/ $PREFIX/src/ninja/

WORKDIR /ninja
RUN (cd /dl/ninja \
     && QUILT_PATCHES=$PREFIX/src/ninja quilt push -a \
     && rm -rf .pc) \
 && cmake -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Windows \
        -DCMAKE_CXX_COMPILER=$ARCH-g++ \
        -DCMAKE_EXE_LINKER_FLAGS="-s" \
        -DBUILD_TESTING=OFF \
        /dl/ninja \
 && make -j$(nproc) \
 && mkdir -p /out/bin \
 && cp ninja.exe /out/bin/

FROM cross AS build-dcmake
COPY --from=dl-dcmake /dl/ /dl/

WORKDIR /dcmake
RUN cmake -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Windows \
        -DCMAKE_CXX_COMPILER=$ARCH-g++ \
        -DCMAKE_RC_COMPILER=$ARCH-windres \
        -DCMAKE_EXE_LINKER_FLAGS="-s" \
        /dl/dcmake \
 && make -j$(nproc) \
 && mkdir -p /out/bin /out/share/man/man1 \
 && cp dcmake.exe /out/bin/ \
 && cp /dl/dcmake/docs/dcmake.1 /out/share/man/man1/

FROM cross AS build-cmake
COPY --from=dl-cmake /dl/ /dl/
COPY --from=build-pdcurses /deps/lib/libcurses.a /deps/lib/
COPY --from=build-pdcurses /deps/include/curses.h /deps/include/

WORKDIR /cmake
COPY src/cmake/ $PREFIX/src/cmake/
RUN (cd /dl/cmake \
     && QUILT_PATCHES=$PREFIX/src/cmake quilt push -a \
     && rm -rf .pc) \
 && cmake -DCMAKE_C_FLAGS="$CMAKE_WINNT_C_FLAGS" \
        -DCMAKE_CXX_FLAGS="$CMAKE_WINNT_CXX_FLAGS" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Windows \
        -DCMAKE_C_COMPILER=$ARCH-gcc \
        -DCMAKE_CXX_COMPILER=$ARCH-g++ \
        -DCMAKE_RC_COMPILER=$ARCH-windres \
        -DCMAKE_EXE_LINKER_FLAGS="-s" \
        -DCMAKE_INSTALL_PREFIX=$PREFIX \
        -DBUILD_CursesDialog=ON \
        -DCURSES_LIBRARY=/deps/lib/libcurses.a \
        -DCURSES_INCLUDE_PATH=/deps/include \
        -DBUILD_QtDialog=OFF \
        -DBUILD_TESTING=OFF \
        -DCMAKE_USE_OPENSSL=OFF \
        /dl/cmake \
 && make -j$(nproc) \
 && DESTDIR=/out make install \
 && rm -rf /out$PREFIX/doc/ /out$PREFIX/man/ \
       /out$PREFIX/share/bash-completion/ \
       /out$PREFIX/share/emacs/ \
       /out$PREFIX/share/aclocal/ \
       /out$PREFIX/share/cmake-*/Help/

FROM cross AS build-7z
COPY --from=dl-7z /dl/ /dl/

WORKDIR /dl/7z
COPY src/7z.mak $PREFIX/src/
RUN sed -i s/CommCtrl/commctrl/ $(grep -Rl CommCtrl CPP/) \
 && sed -i s%7z\\.ico%$PREFIX/src/w64devkit.ico% \
           CPP/7zip/Bundles/SFXWin/resource.rc \
 && make -f $PREFIX/src/7z.mak -j$(nproc) CROSS=$ARCH-

# aas-sign: native Linux x86_64 binary used at run time inside the
# `signed` container. Built with the base image's Debian gcc (NOT the
# cross compiler).
FROM base AS build-aas-sign
COPY --from=dl-aas-sign /dl/aas-sign /dl/aas-sign
RUN cmake -B /aas-sign-build -S /dl/aas-sign -DCMAKE_BUILD_TYPE=Release \
 && cmake --build /aas-sign-build -j$(nproc) \
 && mkdir -p /out/usr/local/bin \
 && cp /aas-sign-build/aas-sign /out/usr/local/bin/

FROM cross AS build-aas-sign-w32
COPY --from=dl-aas-sign /dl/aas-sign /dl/aas-sign
RUN cmake -B /aas-sign-build-w32 -S /dl/aas-sign \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Windows \
        -DCMAKE_C_COMPILER=$ARCH-gcc \
        -DCMAKE_CXX_COMPILER=$ARCH-g++ \
        -DCMAKE_RC_COMPILER=$ARCH-windres \
        -DCMAKE_EXE_LINKER_FLAGS="-s" \
 && cmake --build /aas-sign-build-w32 -j$(nproc) \
 && mkdir -p /out$PREFIX/bin /out$PREFIX/share/man/man1 \
 && cp /aas-sign-build-w32/aas-sign.exe /out$PREFIX/bin/ \
 && cp /dl/aas-sign/aas-sign.1 /out$PREFIX/share/man/man1/

FROM cross AS build-nsis
COPY --from=dl-nsis /dl/nsis /dl/nsis
COPY src/nsis/ $PREFIX/src/nsis/
WORKDIR /dl/nsis
# NSIS links makensis with -s only if a test program so linked runs,
# which cannot happen when cross-compiling, so strip it after install.
RUN QUILT_PATCHES=$PREFIX/src/nsis quilt push -a \
 && rm -rf .pc \
 && scons -j$(nproc) \
        XGCC_W32_PREFIX=$ARCH- \
        TARGET_ARCH=$NSIS_ARCH \
        PREFIX=$PREFIX \
        PREFIX_BIN=$PREFIX/share/nsis/bin \
        PREFIX_DATA=$PREFIX/share/nsis \
        NSIS_CONFIG_CONST_DATA_PATH=no \
        PREFIX_DEST=/out \
        SKIPDOC=all \
        SKIPUTILS="NSIS Menu,Makensisw,VPatch/Source/GenPat,MakeLangId,zip2exe" \
        ZLIB_W32=/deps \
        install-compiler install-stubs install-includes install-plugins \
        install-contrib install-utils \
 && $ARCH-strip /out$PREFIX/share/nsis/bin/makensis.exe

# Also provide x86 stubs and plugins in the multilib kit so makensis
# can produce 32-bit installers ("Target x86-unicode"). NSIS never
# passes -m32 itself and derives every tool name from XGCC_W32_PREFIX,
# so present the multilib compiler through an i686 interface, wrapper
# scripts mirroring the kit's own i686 aliases. The wrappers embed
# absolute tool paths because scons scrubs the PATH of its
# subprocesses down to the directory holding the prefixed tools, so
# they cannot find /bootstrap/bin themselves. NSIS's zlib configure
# probe runs even for stub-only targets and link-tests with -m32, so
# it needs a 32-bit libz.a, built from Binutils' bundled zlib exactly
# like the 64-bit copy in /deps.
RUN if [ "$GCC_MULTILIB" = enable ]; then \
        printf '#!/bin/sh\nexec %s -m32 "$@"\n' "$(command -v $ARCH-gcc)" \
            >/usr/local/bin/i686-w64-mingw32-gcc \
     && printf '#!/bin/sh\nexec %s -m32 "$@"\n' "$(command -v $ARCH-g++)" \
            >/usr/local/bin/i686-w64-mingw32-g++ \
     && printf '#!/bin/sh\nexec %s --32 "$@"\n' "$(command -v $ARCH-as)" \
            >/usr/local/bin/i686-w64-mingw32-as \
     && printf '#!/bin/sh\nexec %s --target=pe-i386 "$@"\n' \
            "$(command -v $ARCH-windres)" \
            >/usr/local/bin/i686-w64-mingw32-windres \
     && printf '#!/bin/sh\nexec %s "$@"\n' "$(command -v $ARCH-ar)" \
            >/usr/local/bin/i686-w64-mingw32-ar \
     && printf '#!/bin/sh\nexec %s "$@"\n' "$(command -v $ARCH-ranlib)" \
            >/usr/local/bin/i686-w64-mingw32-ranlib \
     && chmod +x /usr/local/bin/i686-w64-mingw32-* \
     && mkdir -p /zlib32 /deps32/lib /deps32/include \
     && (cd /zlib32 \
         && /dl/binutils/zlib/configure --host=i686-w64-mingw32 \
                CFLAGS="-O2" \
         && make -j$(nproc) libz.a \
         && cp libz.a /deps32/lib/ \
         && cp /dl/binutils/zlib/zlib.h /dl/binutils/zlib/zconf.h \
               /deps32/include/) \
     && scons -j$(nproc) \
            XGCC_W32_PREFIX=i686-w64-mingw32- \
            TARGET_ARCH=x86 \
            PREFIX=$PREFIX \
            PREFIX_BIN=$PREFIX/share/nsis/bin \
            PREFIX_DATA=$PREFIX/share/nsis \
            NSIS_CONFIG_CONST_DATA_PATH=no \
            PREFIX_DEST=/out \
            SKIPDOC=all \
            SKIPUTILS="NSIS Menu,Makensisw,VPatch/Source/GenPat,MakeLangId,zip2exe" \
            ZLIB_W32=/deps32 \
            install-stubs install-plugins ; \
    fi

# Manual pages that need documentation tools to generate: CMake (Sphinx)
# and ccache (asciidoctor). The tools stay in this stage.
FROM base AS docs
RUN apt-get update \
 && apt-get install --yes --no-install-recommends \
      asciidoctor python3-sphinx \
 && rm -rf /var/lib/apt/lists/*
COPY --from=dl-cmake /dl/cmake /dl/cmake
COPY --from=dl-ccache /dl/ccache /dl/ccache
RUN mkdir -p /out/share/man/man1 /out/share/man/man7 \
 && VERBOSE=1 cmake -S /dl/cmake/Utilities/Sphinx -B /x-cmake-doc -DSPHINX_MAN=ON \
 && VERBOSE=1 cmake --build /x-cmake-doc \
 && rm /x-cmake-doc/man/cmake-gui.1 \
 && cp /x-cmake-doc/man/*.1 /out/share/man/man1/ \
 && cp /x-cmake-doc/man/*.7 /out/share/man/man7/
WORKDIR /dl/ccache
RUN bash doc/scripts/generate-manpage asciidoctor '' doc/ccache-doc.css \
        $(cat .version) doc/manual.adoc /out/share/man/man1/ccache.1

# Collect source tarballs
FROM base AS source
COPY --from=dl-cross /dl/*.* /source/
COPY --from=dl-gdb /dl/*.* /source/
COPY --from=dl-pdcurses /dl/*.* /source/
COPY --from=dl-make /dl/*.* /source/
COPY --from=dl-busybox /dl/*.* /source/
COPY --from=dl-vim /dl/*.* /source/
COPY --from=dl-quicktags /dl/*.* /source/
COPY --from=dl-zstd /dl/*.* /source/
COPY --from=dl-tugz /dl/*.* /source/
COPY --from=dl-quilt /dl/*.* /source/
COPY --from=dl-u-config /dl/*.* /source/
COPY --from=dl-unabashed /dl/*.* /source/
COPY --from=dl-ccache /dl/*.* /source/
COPY --from=dl-ninja /dl/*.* /source/
COPY --from=dl-cmake /dl/*.* /source/
COPY --from=dl-dcmake /dl/*.* /source/
COPY --from=dl-7z /dl/*.* /source/
COPY --from=dl-aas-sign /dl/*.* /source/
COPY --from=dl-nsis /dl/*.* /source/

# Pack up a release

FROM cross AS final
ARG VERSION

COPY --from=build-gendef /out/ $PREFIX/
COPY --from=build-quilt /out/ $PREFIX/
COPY --from=build-u-config /out/ $PREFIX/
COPY --from=build-unabashed /out/ $PREFIX/
COPY --from=build-gdb /out/ $PREFIX/
COPY --from=build-make /out/ $PREFIX/
COPY --from=build-busybox /out/ $PREFIX/
COPY --from=build-vim /out/ $PREFIX/
COPY --from=build-quicktags /out/ $PREFIX/
COPY --from=build-zstd /out/ $PREFIX/
COPY --from=build-tugz /out/ $PREFIX/
COPY --from=build-ccache /out/ $PREFIX/
COPY --from=build-ninja /out/ $PREFIX/
COPY --from=build-dcmake /out/ $PREFIX/
COPY --from=build-cmake /out$PREFIX/ $PREFIX/
COPY --from=build-7z /dl/7z/7z.sfx /7z/
COPY --from=build-nsis /out$PREFIX/ $PREFIX/
COPY --from=build-aas-sign-w32 /out$PREFIX/ $PREFIX/
COPY --from=docs /out/ $PREFIX/

COPY src $PREFIX/src
COPY etc $PREFIX/etc

WORKDIR /
# Binutils installs pages for its ELF tools, which are removed above, and
# some installs leave empty section directories (man3).
RUN rm -rf $PREFIX/share/info/ $PREFIX/share/gcc-* \
 && rm $PREFIX/share/man/man1/readelf.1 $PREFIX/share/man/man1/elfedit.1 \
 && find $PREFIX/share/man -type d -empty -delete
# Hand-written pages, and alias stubs replacing installed copies (g++.1)
COPY man/man1/ $PREFIX/share/man/man1/
COPY README.md Dockerfile w64devkit.ini $PREFIX/
RUN printf "id ICON \"$PREFIX/src/w64devkit.ico\"" >w64devkit.rc \
 && $ARCH-windres -o w64devkit.o w64devkit.rc \
 && $ARCH-gcc -DVERSION=$VERSION -Oz -nostdlib -fno-asynchronous-unwind-tables \
        -fno-builtin -Wl,--gc-sections -s -o $PREFIX/w64devkit.exe \
        $PREFIX/src/w64devkit.c w64devkit.o -lkernel32 -luser32 -lmemory \
 && $ARCH-gcc \
        -Oz -fno-asynchronous-unwind-tables \
        -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/debugbreak.exe $PREFIX/src/debugbreak.c \
        -lkernel32 \
 && $ARCH-gcc \
        -O2 -fno-asynchronous-unwind-tables -fno-builtin -Wl,--gc-sections \
        -s -nostdlib -o $PREFIX/bin/vc++filt.exe $PREFIX/src/vc++filt.c \
        -lkernel32 -lshell32 -ldbghelp \
 && $ARCH-gcc \
        -O2 -fno-asynchronous-unwind-tables -fno-builtin -Wl,--gc-sections \
        -s -nostdlib -o $PREFIX/bin/peports.exe $PREFIX/src/peports.c \
        -lkernel32 -lshell32 -lmemory \
 && $ARCH-gcc \
        -Oz -fno-asynchronous-unwind-tables -fno-builtin -Wl,--gc-sections \
        -s -nostdlib -o $PREFIX/bin/recycle.exe $PREFIX/src/recycle.c \
        -lkernel32 -lshell32 -lmemory \
 && $ARCH-gcc -DEXE=../share/nsis/bin/makensis.exe -DCMD=makensis \
        -Oz -fno-asynchronous-unwind-tables -Wl,--gc-sections -s -nostdlib \
        -o $PREFIX/bin/makensis.exe $PREFIX/src/alias.c -lkernel32 \
 && $ARCH-gcc \
        -Oz -fno-asynchronous-unwind-tables -fno-builtin -Wl,--gc-sections \
        -s -nostdlib -o $PREFIX/bin/make2compdb.exe $PREFIX/src/make2compdb.c \
        -lkernel32 -lshell32 -lmemory \
 && $ARCH-gcc -nostartfiles -O2 -s -o $PREFIX/bin/nroff.exe \
        $PREFIX/src/nroff.c -lmemory \
 && printf '.so man1/gcc.1\n' \
        >$PREFIX/share/man/man1/gcc-$($ARCH-gcc -dumpversion).1 \
 && ! grep -L -e '^\.TH' -e '^\.Dd' -e '^\.so ' $PREFIX/share/man/man*/* \
      | grep . \
 && sed -i s/'\<ARCH\>'/$ARCH/g $PREFIX/etc/profile \
 && mkdir -p $PREFIX/lib/pkgconfig \
 && cp /dl/mingw/COPYING.MinGW-w64-runtime/COPYING.MinGW-w64-runtime.txt \
        $PREFIX/ \
 && printf "\n===========\nwinpthreads\n===========\n\n" \
        >>$PREFIX/COPYING.MinGW-w64-runtime.txt . \
 && cat /dl/mingw/mingw-w64-libraries/winpthreads/COPYING \
        >>$PREFIX/COPYING.MinGW-w64-runtime.txt \
 && printf "\n===========\nmcfgthread\n===========\n\n" \
        >>$PREFIX/COPYING.MinGW-w64-runtime.txt \
 && cat /dl/mcfgthread/licenses/lgpl-3.0.txt \
        /dl/mcfgthread/licenses/gpl-3.0.txt \
        /dl/mcfgthread/licenses/gcc-exception-3.1.txt \
        >>$PREFIX/COPYING.MinGW-w64-runtime.txt \
 && echo $VERSION >$PREFIX/VERSION.txt

# Release target: signs every PE in the toolchain (~250 files), packs
# with 7z, then signs the resulting concatenated SFX. All signing runs
# at `docker run` time so secrets never enter the build cache.
FROM final AS signed
# aas-sign reaches GitHub OIDC and Azure over HTTPS at run time and
# needs the system trust store.
RUN apt-get update \
 && apt-get install --yes --no-install-recommends ca-certificates \
 && rm -rf /var/lib/apt/lists/*
COPY --from=build-aas-sign /out/usr/local/bin/aas-sign /usr/local/bin/aas-sign
COPY src/sign-and-pack.sh /
CMD ["sh", "/sign-and-pack.sh"]

# Default target: unsigned package, behaviorally identical to the old
# `final` (which packed and cat'd the SFX).
FROM final AS pack
RUN 7z a -mx=9 -mtm=- w64devkit.7z $PREFIX
CMD ["cat", "/7z/7z.sfx", "w64devkit.7z"]
