#!/usr/bin/env python3
"""Cross-build a self-contained Windows x64 package on Linux."""

import hashlib
import pathlib
import platform
import shutil
import subprocess
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEPS = ROOT / "build/windows-deps"
BUILD = ROOT / "build/windows"
DIST = ROOT / "build/apl1-windows-x64"
VERSION = "20261117"
TOOLCHAINS = {
    "x86_64": "e7a15a49a2ea95e9f3d8a9d0cfabe5052a4b10fb4777cc54de5a8c27b64bb701",
    "aarch64": "6d9442ead9ace3b3e4c3389bfef69f93f873305e0705e6cc60978ac895320872",
}
# MSYS2 clang64 uses the same UCRT/LLVM ABI as LLVM-MinGW. Only static
# core dependencies are needed; do not ship or link the multimedia DLLs.
PACKAGES = {
    "ncurses-6.6-5": "e54f773276fa09e3aacf2f4b13e73e029535d2ced8a2f0f81006fbb67f8abc80",
    "libunistring-1.5-1": "9ca57408572ec06ad613c432bbf980bf4932da9446cafb6c9738a0fdc382f006",
    "libiconv-1.19.1-1": "8d16ca846553838f36ea4098dc543e0261bc248f77228d6765f3419a2dfd48da",
    "libdeflate-1.26-1": "c8612c6296336c8336376d34ecbcb049295dfad24e833ba12cb918c0c0c58079",
}


def fetch(url, digest):
    destination = DEPS / url.rsplit("/", 1)[1]
    if not destination.exists():
        print(f"Downloading {url}", flush=True)
        urllib.request.urlretrieve(url, destination)
    if hashlib.sha256(destination.read_bytes()).hexdigest() != digest:
        raise RuntimeError(f"SHA-256 mismatch: {destination}")
    return destination


def main():
    import os

    DEPS.mkdir(parents=True, exist_ok=True)
    host = platform.machine()
    toolchain_name = f"llvm-mingw-{VERSION}-ucrt-ubuntu-22.04-{host}"
    archive = fetch(
        f"https://github.com/mstorsjo/llvm-mingw/releases/download/{VERSION}/{toolchain_name}.tar.xz",
        TOOLCHAINS[host],
    )
    toolchain = DEPS / toolchain_name
    if not toolchain.exists():
        subprocess.run(["tar", "-xf", str(archive), "-C", str(DEPS)], check=True)
    for package, digest in PACKAGES.items():
        archive = fetch(
            f"https://repo.msys2.org/mingw/clang64/mingw-w64-clang-x86_64-{package}-any.pkg.tar.zst",
            digest,
        )
        subprocess.run(["tar", "--zstd", "-xf", str(archive), "-C", str(DEPS)], check=True)
    env = dict(os.environ, LLVM_MINGW_ROOT=str(toolchain))
    subprocess.run(
        [
            "cmake", "-S", str(ROOT), "-B", str(BUILD),
            f"-DCMAKE_TOOLCHAIN_FILE={ROOT / 'cmake/toolchains/windows-llvm-mingw.cmake'}",
            f"-DAPL1_WINDOWS_DEPS={DEPS / 'clang64'}",
            "-DBUILD_TESTING=OFF", "-DCMAKE_BUILD_TYPE=Release",
        ],
        env=env, check=True,
    )
    subprocess.run(["cmake", "--build", str(BUILD), "--parallel"], env=env, check=True)
    subprocess.run(
        ["python3", str(ROOT / "scripts/check-windows-imports.py"),
         str(BUILD / "apl1.exe"), str(toolchain / "bin/llvm-objdump")],
        check=True,
    )
    DIST.mkdir(parents=True, exist_ok=True)
    shutil.copy2(BUILD / "apl1.exe", DIST / "apl1.exe")
    shutil.copytree(DEPS / "clang64/share/licenses", DIST / "licenses", dirs_exist_ok=True)
    shutil.copy2(BUILD / "_deps/apl_notcurses_source-src/COPYRIGHT", DIST / "licenses/notcurses.txt")
    # Preserve application objects so users can relink against modified LGPL
    # dependencies, rather than distributing an executable alone.
    relink = DIST / "relink"
    relink.mkdir(exist_ok=True)
    for archive in BUILD.glob("lib*.a"):
        if not archive.name.endswith(".dll.a"):
            shutil.copy2(archive, relink / archive.name)
    for name in ("ncursesw", "unistring", "iconv", "deflate"):
        shutil.copy2(DEPS / f"clang64/lib/lib{name}.a", relink / f"lib{name}.a")
    shutil.copy2(BUILD / "CMakeFiles/apl1.dir/src/main.c.obj", relink / "main.obj")
    (relink / "link.rsp").write_text(
        "-static -o apl1.exe main.obj -L. -Wl,--start-group "
        "-lapl_app -lapl_tui -lapl_db -lapl_domain -lapl_core "
        "-lsqlite3_vendor -lapl_notcurses_vendor -lncursesw -lunistring "
        "-liconv -ldeflate -lwinpthread -Wl,--end-group -lws2_32 -lsecur32\n"
    )
    shutil.copy2(ROOT / "docs/windows-build.md", DIST / "README.md")
    print(f"Windows package: {DIST}")


if __name__ == "__main__":
    main()
