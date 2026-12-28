# Portable C, C++, and Fortran Development Kit for x64 and x86 Windows

[w64devkit][] is a Dockerfile that builds from source a small, portable
development suite for creating C and C++ applications on and for x86 and
x64 Windows. See "Releases" for pre-built, ready-to-use kits.

Included tools:

* [Mingw-w64 GCC][w64] : compilers, linker, assembler
* [GDB][gdb] : debugger
* [GNU Make][make] : standard build tool
* [CMake][cmake] with [Ninja][ninja] and [a debugger][dcmake] : build system
* [unabashed][ub] : a bash for Windows, as sh and bash
* [busybox-w32][bb] : standard unix utilities
* [Vim][vim] : powerful text editor
* [quicktags][ctags] : source navigation (ctags)
* [Ccache][ccache] : compiler cache
* [NSIS][nsis] : Windows installer compiler (`makensis`)
* [aas-sign][aas-sign] : Authenticode signing via Azure Trusted Signing

It is an **MSVCRT** toolchain with pthreads, C11 and C++11 threads, and
OpenMP. The 64-bit release is multilib, targeting both x64 and x86. All
runtime components are all static.

**Docker is not required to use the development kit**. It's merely a
reliable, clean environment for building the kit itself.

## Build

Build the image, then run it to produce a self-extracting 7z archive:

    docker build -t w64devkit .
    docker run --rm w64devkit >w64devkit-x64.exe

The default `x64` variant is a combined x64/x86 multilib toolchain. Select a
standalone x86 toolchain with a build argument:

    docker build --build-arg VARIANT=x86 -t w64devkit .

`multibuild.sh -a` builds both variants.

On Windows, `wslc` from WSL containers works as a drop-in replacement for
`docker` in these commands. For `multibuild.sh`, set `DOCKER=wslc`.

This takes about 15 minutes on modern systems. You will need an internet
connection during the first few minutes of the build. **Note:** Do not use
PowerShell because it lacks file redirection.

### Build via GitHub Actions

GitHub can build w64devkit for you. Fork the repository, enable GitHub
Actions, push your commits, then download the freshly-built artifacts.

## Usage

The self-extracting 7z archive contains tools in a typical unix-like
configuration. Extract wherever is convenient. Inside is `w64devkit.exe`,
which launches a console window with the environment configured and ready
to go. It is the easiest way to enter the development environment, and
requires no system changes. It also sets two extra environment variables:
`W64DEVKIT_HOME` to the installation root and `W64DEVKIT` to the version.

Alternatively, add the `w64devkit/bin` directory to your path. For
example, inside a `cmd.exe` console or batch script:

    set PATH=c:\path\to\w64devkit\bin;%PATH%

Then to start an interactive unix shell:

    sh -l

## Main features

* No installation required. Run it anywhere as any user. Simply delete
  when no longer needed.

* Fully offline. No internet access is ever required or attempted.

* A focus on static linking all runtime components.

* Trivial to build from source, meaning it's easy to tweak and adjust any
  part of the kit for your own requirements.

## Operating system support

The x64 kit requires Windows 7 or later, though some tools only support
Unicode ("wide") paths, inputs, and outputs on Windows 10 or later. The
toolchain targets Windows 7 by default.

The x86 kit requires Windows XP or later and an SSE2-capable processor
(e.g. at least Pentium 4); limited Unicode support. The toolchain targets
the same by default, with floating point math in SSE2 rather than x87
(`-mfpmath=sse`), as on x64. Runtimes contain SSE2 instructions, so GCC
`-march` will not reliably target less capable processors when runtimes
are linked (exception: `-lchkstk`). CMake, Ninja, CCache, and aas-sign
require at least Windows 7.

## Build cache

Prepending `$W64DEVKIT_HOME/lib/ccache` to your `PATH` will transparently
and automatically cache all builds in Ccache.

    PATH="$W64DEVKIT_HOME/lib/ccache;$PATH"

Or use `ccache`, `ccache-gcc`, or `ccache-g++` directly. You can activate
a suggested Ccache configuration via `w64devkit.ini`.

## Special linking considerations

Unique to w64devkit, `libmemory.a` is a library of fast `memset`,
`memcpy`, `memmove`, `memcmp`, and `strlen` implemented with SSE2, and on
x64 also with AVX2, used when the host supports it. When [not linking a
CRT][crt], linking `-lmemory` provides these definitions, particularly
when GCC requires them.

Also unique to w64devkit, `libchkstk.a` has a leaner, faster definition of
`___chkstk_ms` than GCC (`-lgcc`), as well as `__chkstk`, sometimes needed
when linking MSVC artifacts. Both are in the public domain and so, unlike
default implementations, do not involve complex licensing. When required
in a `-nostdlib` build, link `-lchkstk`.

Unlike traditional toolchains, import tables are not populated with junk
ordinal hints. If an explicit hint is not provided (i.e. via a DEF file),
then the hint is zeroed: "no data." Eliminating this random data makes
binaries more compressible and *theoretically* faster loading. See also:
`peports`.

## C11 threading runtime

The toolchain includes the C standard header `threads.h`, and the runtime
contains a fast, lean standard threads implementation. It is independent
of pthreads and involves no extra linker flags. It supports only Vista and
later, does not implement recursive or timed locks, and just like MSVC,
`thrd_current` returns a dummy handle only useful with `thrd_equal`. Using
this handle to join or detach will trap. Also like MSVC, `mtx_t` and
`cnd_t` support zero-initialization and their destructors are no-ops.

## Manual pages

w64devkit includes manual pages for its commands: GCC, Binutils, GDB,
Make, CMake, Ccache, ctags, Vim, the BusyBox utilities, and w64devkit's
own tools. Read them with `man`, e.g. `man gcc` or `man 7 cmake-commands`,
including for prefixed names like `x86_64-w64-mingw32-ld`. Pages are
formatted by w64devkit's own `nroff`, which also displays pages that are
not installed: `man ./page.1`. Set `MANPATH` to add directories of your
own pages, organized like `share/man`.

## Recommended downloadable, offline documentation

Beyond its manual pages and Vim's built-in documentation (`:help`),
w64devkit does not include documentation. However, you need not forgo
offline documentation alongside your offline development tools. This is a
list of recommended, no-cost, downloadable documentation complementing
w64devkit's capabilities. In rough order of importance:

* [cppreference][doc-cpp] (HTML), friendly documentation for the C and C++
  standard libraries.

* [GCC manuals][doc-gcc] (PDF, HTML), to reference GCC features,
  especially built-ins, intrinsics, and command line switches.

* [Win32 Help File][doc-win32] (CHM) is old, but official, Windows API
  documentation. Unfortunately much is missing, such as Winsock. (Offline
  Windows documentation has always been very hard to come by.)

* [C Standards][doc-std-c] and [C++ Standards][doc-std-cpp] (drafts), for
  figuring out how corner cases are intended to work.

* [The Open Group Base Specifications][sus]: Official specifications for
  unix utilities and functions, particularly the shell command language.

* [Intel Intrinsics Guide][doc-intr] (interactive HTML), a great resource
  when working with SIMD intrinsics. (Search for "Download" on the left.)

* [GNU Make manual][doc-make] (PDF, HTML)

* [GNU Binutils manuals][doc-ld] (PDF, HTML), particularly `ld` and `as`.

* [GDB manual][doc-gdb] (PDF)

* [Intel Software Developer Manuals][doc-intel] (PDF), for referencing x86
  instructions, when either studying compiler output with `objdump` or
  writing assembly.

## Library installation

Except for the standard libraries and Win32 import libraries, w64devkit
does not include libraries, but you can install additional libraries such
that the toolchain can find them naturally. There are three options:

1. The w64devkit installation directory is a sysroot (`lib/`, `include/`,
   etc.), so you can install the library directly into w64devkit the usual
   unix-like way. It's the easiest option, but requires re-installation
   after each w64devkit upgrade. If the library defines `.pc` files, the
   `pkg-config` command will automatically find and use them.

2. Append its installation directory to your `CPATH` and `LIBRARY_PATH`
   environment variables. Use `;` to delimit directories. You would likely
   do this in your `.profile`.

3. If it exists, append its `pkgconfig` directory to the `PKG_CONFIG_PATH`
   environment variable, then use the `pkg-config` command as usual. Use
   `;` to delimit directories

Both (1) and (3) are designed to work correctly even if w64devkit or the
libraries have paths containing spaces.

## Unique command-line programs

* `peports`: displays export and import tables of EXEs and DLLs. Like MSVC
  `dumpbin` options `/exports` and `/imports`; narrower and more precise
  than Binutils `objdump -p`. Useful for checking if exports and imports
  match your expectations. Complemented by `c++filt` and `vc++filt`, i.e.
  in a pipeline. Pronounced like *purports*.

* `vc++filt`: a `c++filt` for [Visual C++ name decorations][names]. Used
  to examine GCC-incompatible binaries, potentially to make some use of
  them anyway.

* [`make2compdb`][make2compdb]: generates a `compile_commands.json` JSON
  Compilation Database from `make` build system output. Use `-Bwn` and
  pipe the the output of `make` into this program:

      $ make -Bwn | make2compdb >compile_commands.json

* `recycle`: sends files and folders straight to the recycle bin. Faster
  than `rm -rf` and reversible. Composes well with Storage Sense automatic
  deletion of old Recycle Bin items.

* [`debugbreak`][debugbreak]: causes all debuggee processes to break in the
  debugger, like using Windows' F12 debugger hotkey. Especially useful for
  console subsystem programs.

* `nroff`: formats man(7) and mdoc(7) manual pages, including tbl tables,
  for the terminal. A small, self-contained stand-in for groff behind
  `man`, closely matching its layout. Use `-w` to check your own pages.

## Notes

`$HOME` can be set through the adjacent `w64devkit.ini` configuration, and
may even be relative to the `w64devkit/` directory. This is useful for
encapsulating the entire development environment, with home directory, on
removable, even read-only, media. Use a `.profile` in the home directory
to configure the environment further.

Neither Address Sanitizer (ASan) nor Thread Sanitizer (TSan) [has been
ported to Mingw-w64][san] ([also][san2]), but Undefined Behavior Sanitizer
(UBSan) works perfectly under GDB. With both `-fsanitize=undefined` and
`-fsanitize-trap`, GDB will [break precisely][break] on undefined
behavior, and it does not require linking with libsanitizer.

GCC options `-finput-charset` and `-fexec-charset`, and character set
conversion in GDB, use [a small iconv][iconv] built on the Windows code
page tables instead of GNU libiconv.

## Licenses

When distributing binaries built using w64devkit, your .exe will include
parts of this distribution. For the GCC runtime, including OpenMP, you're
covered by the [GCC Runtime Library Exception][gpl] so you do not need to
do anything. However the Mingw-w64 runtime [has the usual software license
headaches][bs] and you may need to comply with various BSD-style licenses
depending on the functionality used by your program: [MinGW-w64 runtime
licensing][lic1] and [winpthreads license][lic2]. To make this easy,
w64devkit includes the concatenated set of all licenses in the file
`COPYING.MinGW-w64-runtime.txt`, which should be distributed with your
binaries.

## See Also

* [LLVM MinGW][llvm-mingw]: similar goals, but with LLVM


[aas-sign]: https://github.com/skeeto/aas-sign
[bb]: https://frippery.org/busybox/
[break]: https://nullprogram.com/blog/2022/06/26/
[bs]: https://www.rdegges.com/2016/i-dont-give-a-shit-about-licensing/
[ccache]: https://ccache.dev/
[cmake]: https://cmake.org/
[crt]: https://nullprogram.com/blog/2023/02/15/
[dcmake]: https://github.com/skeeto/dcmake
[ctags]: https://github.com/skeeto/quicktags
[debugbreak]: https://nullprogram.com/blog/2022/07/31/
[doc-cpp]: https://en.cppreference.com/w/Cppreference:Archives
[doc-gcc]: https://gcc.gnu.org/onlinedocs/
[doc-gdb]: https://sourceware.org/gdb/current/onlinedocs/gdb.pdf
[doc-intel]: https://software.intel.com/content/www/us/en/develop/articles/intel-sdm.html
[doc-intr]: https://software.intel.com/sites/landingpage/IntrinsicsGuide/
[doc-ld]: https://sourceware.org/binutils/docs/
[doc-make]: https://www.gnu.org/software/make/manual/
[doc-std-c]: https://en.cppreference.com/w/c/links
[doc-std-cpp]: https://en.cppreference.com/w/cpp/links
[doc-win32]: https://web.archive.org/web/20220922051031/http://www.laurencejackson.com/win32/
[gdb]: https://www.gnu.org/software/gdb/
[gpl]: https://www.gnu.org/licenses/gcc-exception-3.1.en.html
[iconv]: src/libiconv.c
[lic1]: https://sourceforge.net/p/mingw-w64/mingw-w64/ci/master/tree/COPYING.MinGW-w64-runtime/COPYING.MinGW-w64-runtime.txt
[lic2]: https://sourceforge.net/p/mingw-w64/mingw-w64/ci/master/tree/mingw-w64-libraries/winpthreads/COPYING
[llvm-mingw]: https://github.com/mstorsjo/llvm-mingw
[make]: https://www.gnu.org/software/make/
[make2compdb]: https://github.com/skeeto/w64devkit/issues/251
[names]: https://learn.microsoft.com/en-us/cpp/build/reference/decorated-names
[ninja]: https://ninja-build.org/
[nsis]: https://nsis.sourceforge.io/
[san2]: https://groups.google.com/forum/#!topic/address-sanitizer/q0e5EBVKZT4
[san]: http://mingw-w64.org/doku.php/contribute#sanitizers_asan_tsan_usan
[sus]: https://pubs.opengroup.org/onlinepubs/9799919799/download/
[ub]: https://github.com/skeeto/unabashed
[vim]: https://www.vim.org/
[w64]: http://mingw-w64.org/
[w64devkit]: https://github.com/skeeto/w64devkit
