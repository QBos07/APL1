#!/usr/bin/env python3
"""Reject non-system DLL imports, including compiler/runtime redistributables."""

import re
import subprocess
import sys

# Deliberately narrow allowlist, not just a ban on a few known library names.
SYSTEM_DLLS = {
    "advapi32.dll", "bcrypt.dll", "crypt32.dll", "gdi32.dll", "iphlpapi.dll",
    "kernel32.dll", "msvcrt.dll", "ntdll.dll", "ole32.dll", "oleaut32.dll",
    "secur32.dll", "shell32.dll", "shlwapi.dll", "ucrtbase.dll", "user32.dll",
    "userenv.dll", "version.dll", "winmm.dll", "ws2_32.dll",
}


def main():
    output = subprocess.check_output([sys.argv[2], "-p", sys.argv[1]], text=True)
    imports = re.findall(r"DLL Name:\s*(\S+)", output)
    if not imports:
        raise SystemExit("No PE imports found; dependency validation did not run")
    forbidden = [
        name for name in imports
        if name.lower() not in SYSTEM_DLLS
        and not re.fullmatch(r"api-ms-win-crt-[a-z0-9-]+\.dll", name.lower())
    ]
    print("Windows DLL imports: " + ", ".join(imports))
    if forbidden:
        raise SystemExit("Non-system DLL dependencies: " + ", ".join(forbidden))


if __name__ == "__main__":
    main()
