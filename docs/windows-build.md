# Windows build

Download `apl1-windows-x64` from a successful **Windows cross-build** workflow
run's **Artifacts** section and extract it. Run `apl1.exe` in an interactive
terminal on Windows 10/11 (x64); Windows Terminal is recommended. No MSYS2,
MinGW, SQLite installation, or Visual C++ redistributable is required.

Mintty must run native Windows programs through ConPTY (for example, launch
`mintty --pcon on` on versions supporting this option). Legacy MSYS/Cygwin pipe
terminals are not supported by the native Notcurses backend; use Windows
Terminal if ConPTY is unavailable.

Third-party libraries and the compiler support runtime are statically linked.
Only Windows system DLLs and the OS-provided Universal C Runtime are allowed;
CI checks the PE import table, runs headless startup checks, and exercises
the initial menu bar, translated shifted punctuation, single-key quit, and the
mouse Quit button inside ConPTY on a Windows runner. The interactive test also
checks that echo is disabled, the process exits, and console state is restored.
The build uses Notcurses Core without multimedia support.

The default database is `%LOCALAPPDATA%/apl1/apl1.sqlite3`. `XDG_DATA_HOME`,
when absolute, takes precedence. You can also use
`apl1.exe --database C:/path/to/apl1.sqlite3` (the parent directory must exist).

## Reproduce on Linux

Install CMake 4.2+, Python 3, tar, xz, zstd, and make, then run:

```sh
python3 scripts/build-windows.py
```

The script downloads SHA-256-pinned LLVM-MinGW (UCRT) and MSYS2 clang64 static
dependency archives, compiles SQLite from its pinned amalgamation, and writes
`build/apl1-windows-x64/`. It supports x86_64 and aarch64 Linux build hosts,
always targeting Windows x64. Cross-builds do not run the Criterion test suite;
the Linux CI jobs cover the application tests.

The package includes third-party license notices. Statically linked
libunistring and libiconv are LGPL-covered. The `relink/` directory contains
application object files and static libraries: replace a library, then run
LLVM-MinGW's `x86_64-w64-mingw32-clang @link.rsp` from that directory.
Dependency sources and Windows build recipes are available from the
[MSYS2 packaging repository](https://github.com/msys2/MINGW-packages)
(`mingw-w64-libunistring` 1.5-1 and `mingw-w64-libiconv` 1.19.1-1).
Distributors must also comply with applicable source-distribution requirements.
