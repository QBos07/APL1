#!/usr/bin/env python3
"""Exercise the real Windows console through ConPTY (CI needs pywinpty/pyte)."""

import ctypes
import os
import pathlib
import queue
import subprocess
import sys
import tempfile
import threading
import time


def create_terminal_screen(write_input, columns=140, rows=40):
    """Render output and answer VT queries, including queries split across reads."""
    import pyte

    class ResponsiveScreen(pyte.Screen):
        def write_process_input(self, data):
            # pyte implements DA and DSR, but its default output callback is a
            # no-op. ConPTY can pass these queries through to its terminal.
            write_input(data)

    screen = ResponsiveScreen(columns, rows)
    return screen, pyte.Stream(screen)


def console_child(app):
    """Run inside ConPTY, sharing the app's console to inspect its modes."""
    from ctypes import wintypes

    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.GetStdHandle.argtypes = [wintypes.DWORD]
    kernel.GetStdHandle.restype = wintypes.HANDLE
    kernel.GetConsoleMode.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
    kernel.SetConsoleMode.argtypes = [wintypes.HANDLE, wintypes.DWORD]
    handles = [kernel.GetStdHandle(-10 & 0xFFFFFFFF), kernel.GetStdHandle(-11 & 0xFFFFFFFF)]

    def modes():
        result = []
        for handle in handles:
            mode = wintypes.DWORD()
            if not kernel.GetConsoleMode(handle, ctypes.byref(mode)):
                raise ctypes.WinError(ctypes.get_last_error())
            result.append(mode.value)
        return result

    original = modes()
    # Force the defaults that exposed the regression, even if the CI host
    # happens to start with raw input or VT output already enabled.
    assert kernel.SetConsoleMode(handles[0], original[0] | 0x0002 | 0x0004)
    assert kernel.SetConsoleMode(handles[1], original[1] & ~0x0004)
    before = modes()
    code_pages = (kernel.GetConsoleCP(), kernel.GetConsoleOutputCP())
    with tempfile.TemporaryDirectory(prefix="apl1-console-") as directory:
        process = subprocess.Popen([app, "--database", str(pathlib.Path(directory) / "test.sqlite3")])
        try:
            deadline = time.monotonic() + 15
            while time.monotonic() < deadline:
                current = modes()
                if current[0] & (0x0002 | 0x0004) == 0 and current[1] & 0x0004:
                    break
                assert process.poll() is None, "Application exited before configuring the console"
                time.sleep(0.05)
            else:
                raise AssertionError("Echo/line input still enabled or VT output disabled")
            assert process.wait(timeout=30) == 0, "Application failed to quit"
            assert modes() == before, ("Console modes not restored", before, modes())
            assert (kernel.GetConsoleCP(), kernel.GetConsoleOutputCP()) == code_pages
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
            for handle, mode in zip(handles, original):
                kernel.SetConsoleMode(handle, mode)
    print("WINDOWS_CONSOLE_SMOKE_OK", flush=True)


def smoke(app, quit_method):
    from winpty import PtyProcess
    from winpty.enums import Backend

    os.environ["PYWINPTY_BACKEND"] = str(Backend.ConPTY)
    terminal = PtyProcess.spawn(
        [sys.executable, str(pathlib.Path(__file__).resolve()), "--child", str(app)],
        dimensions=(40, 140),
        backend=Backend.ConPTY,
    )
    chunks = queue.Queue()

    def read_output():
        try:
            while True:
                chunks.put(terminal.read())
        except EOFError:
            chunks.put(None)

    threading.Thread(target=read_output, daemon=True).start()
    screen, stream = create_terminal_screen(terminal.write)
    output = ""
    phase = "initial menu bar"
    headings = ("Overview", "Records", "Settings", "Help", "About", "[Quit]", "[Keys]")
    deadline = time.monotonic() + 45
    try:
        while time.monotonic() < deadline:
            try:
                chunk = chunks.get(timeout=1)
            except queue.Empty:
                continue
            if chunk is None:
                break
            output += chunk
            stream.feed(chunk)
            if "Traceback (most recent call last):" in output:
                traceback = output[output.index("Traceback (most recent call last):"):]
                raise AssertionError(f"Console child failed during {phase}:\n{traceback}")
            visible = "\n".join(screen.display)
            if (
                phase == "initial menu bar"
                and "Welcome to apl1." in visible
                and all(label in screen.display[0] for label in headings)
            ):
                assert "^[[" not in visible, "Terminal query replies were echoed"
                # Kitty associated text: physical '.' with Shift produces ':'
                # on a German layout. Do not confuse physical key and text.
                terminal.write("\x1b[46;2;58u")
                phase = "shifted colon"
            elif phase == "shifted colon" and screen.display[-1].lstrip().startswith(":|"):
                terminal.write("\x1b")
                phase = "cancel command line"
            elif phase == "cancel command line" and not screen.display[-1].lstrip().startswith(":"):
                if quit_method == "mouse":
                    x = screen.display[0].index("[Quit]") + 2
                    terminal.write(f"\x1b[<0;{x};1M\x1b[<0;{x};1m")
                else:
                    terminal.write("q")  # No newline: canonical input must be off.
                phase = "process exit"
            if "WINDOWS_CONSOLE_SMOKE_OK" in output:
                assert phase == "process exit", f"Smoke test skipped phase: {phase}"
                print(f"ConPTY: initial bar, shifted colon, {quit_method} quit, state restored")
                return
        raise AssertionError(f"Interactive Windows smoke test stalled at: {phase}")
    finally:
        with pathlib.Path("windows-console-smoke.log").open("a", encoding="utf-8") as log:
            log.write(f"\n--- {quit_method}: {phase} ---\n{output}\n")
            log.write("\n--- rendered screen ---\n" + "\n".join(screen.display) + "\n")
        terminal.close(force=True)


if __name__ == "__main__":
    if os.name != "nt":
        raise SystemExit("This smoke test must run on Windows")
    if sys.argv[1] == "--child":
        console_child(sys.argv[2])
    else:
        pathlib.Path("windows-console-smoke.log").write_text("", encoding="utf-8")
        for method in ("q", "mouse"):
            smoke(pathlib.Path(sys.argv[1]).resolve(), method)
