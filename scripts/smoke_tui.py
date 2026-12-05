#!/usr/bin/env python3
"""Reproducible TUI smoke test for apl1 (FH-01).

Runs the real application in a real terminal emulator (xterm on a private
Xvfb display), checks the startup screen, resizes the window and checks that
Notcurses redraws, sends the quit key, and verifies a clean exit and an
isolated database. It is deliberately not a terminal-compatibility suite: the
only simulated part is the window manager key/resize request from xdotool.

Why xterm rather than tmux? Notcurses 3.0 interrogates the terminal for its
palette. A detached tmux server (or screen) does not answer those queries, so
Notcurses blocks during initialization. xterm is a full terminal emulator and
answers them, which makes the harness deterministic and headless.

Dependencies: Python 3, Xvfb, xterm, and xdotool.

Examples:
    scripts/smoke_tui.py                         # find ./build/apl1 or cmake-build-*
    scripts/smoke_tui.py --app build/apl1 --timeout 30
    scripts/smoke_tui.py --output /tmp/apl1-smoke.log
"""

import argparse
import os
import re
import shlex
import shutil
import signal
import sqlite3
import subprocess
import sys
import tempfile
import time
import uuid
from contextlib import closing
from pathlib import Path

DEFAULT_TIMEOUT = 20.0
APP_CANDIDATES = (
    "build/apl1",
    "cmake-build-debug/apl1",
    "cmake-build-release/apl1",
    "cmake-build-relwithdebinfo/apl1",
)


class SmokeFailure(Exception):
    """A failed assertion with a human-readable explanation."""


class Smoke:
    def __init__(self, args: argparse.Namespace) -> None:
        self.args = args
        self.events: list[str] = []
        self.temp_dir = Path(tempfile.mkdtemp(prefix="apl1-smoke-"))
        self.database_path = self.temp_dir.resolve() / "overview  database.sqlite3"
        self.status_path = self.temp_dir / "app.status"
        self.xterm_log = self.temp_dir / "xterm.log"
        self.xvfb_log = self.temp_dir / "xvfb.log"
        self.app = args.app
        self.timeout = args.timeout
        self.title = f"apl1-smoke-{os.getpid()}-{uuid.uuid4().hex[:8]}"
        self.launch_count = 0
        self.display = ""
        self.display_env: dict[str, str] = {}
        self.xvfb: subprocess.Popen[bytes] | None = None
        self.xterm: subprocess.Popen[bytes] | None = None
        self.window_id = ""
        self.cell_width = 0.0
        self.cell_height = 0.0

    # ---------------------------------------------------------------- logging
    def log(self, message: str) -> None:
        line = f"[smoke] {message}"
        self.events.append(line)
        print(line, flush=True)

    def fail(self, message: str) -> None:
        raise SmokeFailure(message)

    def read_xterm_log(self) -> str:
        try:
            return self.xterm_log.read_bytes().decode("utf-8", "replace")
        except FileNotFoundError:
            return ""

    def visible_text(self) -> str:
        """Reconstruct the current terminal screen from the xterm log.

        Notcurses emits a cursor-addressed diff, so raw output is not a text
        transcript and unchanged cells are intentionally skipped. Applying the
        escape sequences to a character grid yields the actual visible screen,
        which makes assertions about the current state reliable.
        """
        raw = self.read_xterm_log()
        height = width = 400
        screen = [[" "] * width for _ in range(height)]
        row = column = 0
        saved = (0, 0)
        index = 0
        length = len(raw)
        while index < length:
            char = raw[index]
            if char == "\x1b":
                if index + 1 >= length:
                    break
                following = raw[index + 1]
                if following == "[":
                    cursor = index + 2
                    while (
                        cursor < length
                        and not ("@" <= raw[cursor] <= "~")
                    ):
                        cursor += 1
                    if cursor >= length:
                        break
                    params = raw[index + 2 : cursor]
                    final = raw[cursor]
                    index = cursor + 1
                    numbers = []
                    for part in params.lstrip("?<>=").split(";"):
                        try:
                            numbers.append(int(part))
                        except ValueError:
                            numbers.append(0)
                    if final in ("H", "f"):
                        row = max(0, (numbers[0] if numbers and numbers[0] else 1) - 1)
                        column = max(0, (numbers[1] if len(numbers) > 1 else 1) - 1)
                    elif final == "G":
                        column = max(0, (numbers[0] if numbers and numbers[0] else 1) - 1)
                    elif final == "d":
                        row = max(0, (numbers[0] if numbers and numbers[0] else 1) - 1)
                    elif final == "A":
                        row = max(0, row - (numbers[0] if numbers and numbers[0] else 1))
                    elif final == "B":
                        row = min(height - 1, row + (numbers[0] if numbers and numbers[0] else 1))
                    elif final == "C":
                        column = min(
                            width - 1, column + (numbers[0] if numbers and numbers[0] else 1)
                        )
                    elif final == "D":
                        column = max(0, column - (numbers[0] if numbers and numbers[0] else 1))
                    elif final == "J":
                        mode = numbers[0] if numbers else 0
                        if mode in (2, 3):
                            screen = [[" "] * width for _ in range(height)]
                        elif mode == 0:
                            for x in range(column, width):
                                screen[row][x] = " "
                            for y in range(row + 1, height):
                                screen[y] = [" "] * width
                    elif final == "K":
                        mode = numbers[0] if numbers else 0
                        if mode == 0:
                            for x in range(column, width):
                                screen[row][x] = " "
                        elif mode == 1:
                            for x in range(0, column + 1):
                                screen[row][x] = " "
                        elif mode == 2:
                            screen[row] = [" "] * width
                    elif final == "s":
                        saved = (row, column)
                    elif final == "u":
                        row, column = saved
                    continue
                if following == "(" and index + 2 < length:
                    index += 3
                    continue
                index += 2
                continue
            if char == "\r":
                column = 0
                index += 1
                continue
            if char == "\n":
                row = min(height - 1, row + 1)
                column = 0
                index += 1
                continue
            if char == "\b":
                column = max(0, column - 1)
                index += 1
                continue
            if char < " ":
                index += 1
                continue
            # read_xterm_log has already decoded UTF-8.
            if 0 <= row < height and 0 <= column < width:
                screen[row][column] = char
            column = min(width - 1, column + 1)
            index += 1

        rendered = []
        for line in screen:
            text = "".join(line).rstrip()
            if text:
                rendered.append(text)
        return "\n".join(rendered)

    # ------------------------------------------------------------- subprocess
    def run(self, command: list[str], *, env: dict[str, str] | None = None) -> str:
        result = subprocess.run(
            command,
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            timeout=self.timeout,
        )
        if result.returncode != 0:
            detail = (result.stderr or result.stdout).strip()
            self.fail(f"command failed ({result.returncode}): {shlex.join(command)}: {detail}")
        return result.stdout

    def wait_for(self, description: str, predicate, *, timeout: float | None = None) -> None:
        limit = self.timeout if timeout is None else timeout
        deadline = time.monotonic() + limit
        while time.monotonic() < deadline:
            if predicate():
                return
            time.sleep(0.05)
        self.fail(f"timed out after {limit:g}s waiting for {description}")

    # --------------------------------------------------------------- display
    def start_display(self) -> None:
        for number in range(90, 130):
            socket_path = Path(f"/tmp/.X11-unix/X{number}")
            lock_path = Path(f"/tmp/.X{number}-lock")
            if socket_path.exists() or lock_path.exists():
                continue
            display = f":{number}"
            with self.xvfb_log.open("wb") as log:
                process = subprocess.Popen(
                    [
                        "Xvfb",
                        display,
                        "-screen",
                        "0",
                        "1024x768x24",
                        "-nolisten",
                        "tcp",
                        "-ac",
                        "-noreset",
                    ],
                    stdout=log,
                    stderr=subprocess.STDOUT,
                    start_new_session=True,
                )
            try:
                self.wait_for(
                    f"Xvfb display {display}",
                    lambda: socket_path.exists() and process.poll() is None,
                    timeout=10.0,
                )
            except SmokeFailure:
                if process.poll() is None:
                    process.terminate()
                    process.wait(timeout=5)
                continue
            self.display = display
            self.xvfb = process
            self.display_env = {"DISPLAY": display}
            self.log(f"started Xvfb on {display}")
            return
        self.fail("could not allocate a free Xvfb display (tried :90 through :129)")

    # ---------------------------------------------------------------- xterm
    def start_xterm(
        self, geometry: str = "80x24", term: str = "xterm-256color", *, no_color: bool = False
    ) -> None:
        columns, rows = (int(part) for part in geometry.split("x"))
        self.launch_count += 1
        self.title = (
            f"apl1-smoke-{os.getpid()}-{uuid.uuid4().hex[:8]}-{self.launch_count}"
        )
        self.xterm_log = self.temp_dir / f"xterm-{self.launch_count}.log"
        self.status_path.unlink(missing_ok=True)
        env = os.environ.copy()
        env.update(
            {
                "DISPLAY": self.display,
                "XDG_DATA_HOME": str(self.temp_dir / "xdg"),
                "HOME": str(self.temp_dir / "home"),
                "TERM": term,
                "LANG": "C.UTF-8",
                "LC_ALL": "C.UTF-8",
            }
        )
        if no_color:
            env["NO_COLOR"] = "1"
        (self.temp_dir / "xdg").mkdir(exist_ok=True)
        (self.temp_dir / "home").mkdir(exist_ok=True)

        app_command = (
            f"{shlex.quote(str(self.app))} --database {shlex.quote(str(self.database_path))}; "
            f"status=$?; printf '%s' \"$status\" > {shlex.quote(str(self.status_path))}; "
            f"exit \"$status\""
        )
        stdio_log = self.temp_dir / f"xterm-{self.launch_count}-stdio.log"
        log = stdio_log.open("wb")
        self.xterm = subprocess.Popen(
            [
                "xterm",
                "-name",
                self.title,
                "-title",
                self.title,
                "-geometry",
                geometry,
                "-tn",
                term,
                "-l",
                "-lf",
                str(self.xterm_log),
                "-e",
                "sh",
                "-c",
                app_command,
            ],
            env=env,
            stdout=log,
            stderr=subprocess.STDOUT,
            start_new_session=True,
        )
        log.close()
        self.wait_for("xterm window", self._find_window, timeout=max(10.0, self.timeout))
        geometry = self.run(
            ["xdotool", "getwindowgeometry", "--shell", self.window_id],
            env=self.display_env,
        )
        width = height = 0
        for line in geometry.splitlines():
            if line.startswith("WIDTH="):
                width = int(line.split("=", 1)[1])
            elif line.startswith("HEIGHT="):
                height = int(line.split("=", 1)[1])
        if width <= 0 or height <= 0:
            self.fail(f"could not read the initial xterm geometry: {geometry!r}")
        self.cell_width = width / columns
        self.cell_height = height / rows
        time.sleep(0.4)
        self.run(
            ["xdotool", "windowfocus", "--sync", self.window_id],
            env=self.display_env,
        )
        self.log(f"started app in xterm window {self.window_id}")

    def _find_window(self) -> bool:
        result = subprocess.run(
            ["xdotool", "search", "--name", f"^{self.title}$"],
            env=self.display_env,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
        )
        identifiers = result.stdout.split()
        if not identifiers:
            return False
        self.window_id = identifiers[0]
        return True

    def wait_for_content(self, description: str, needles: tuple[str, ...]) -> None:
        def present() -> bool:
            text = self.visible_text()
            return all(needle in text for needle in needles)

        try:
            self.wait_for(description, present, timeout=10.0)
        except SmokeFailure as error:
            self.fail(f"{error}; visible screen: {self.visible_text()!r}")

    def send_keys(self, *keys: str) -> None:
        self.run(
            ["xdotool", "windowfocus", "--sync", self.window_id],
            env=self.display_env,
        )
        for key in keys:
            self.run(["xdotool", "key", key], env=self.display_env)
            time.sleep(0.08)

    def supports_terminal(self, term: str) -> bool:
        return (
            shutil.which("infocmp") is not None
            and subprocess.run(
                ["infocmp", term],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                check=False,
            ).returncode
            == 0
        )

    def terminal_rows(self) -> int:
        geometry = self.run(
            ["xdotool", "getwindowgeometry", "--shell", self.window_id],
            env=self.display_env,
        )
        height = 0
        for line in geometry.splitlines():
            if line.startswith("HEIGHT="):
                height = int(line.split("=", 1)[1])
        if height <= 0 or self.cell_height <= 0:
            self.fail(f"could not read xterm geometry: {geometry!r}")
        return max(1, int(height / self.cell_height))

    def terminal_columns(self) -> int:
        geometry = self.run(
            ["xdotool", "getwindowgeometry", "--shell", self.window_id],
            env=self.display_env,
        )
        width = 0
        for line in geometry.splitlines():
            if line.startswith("WIDTH="):
                width = int(line.split("=", 1)[1])
        if width <= 0 or self.cell_width <= 0:
            self.fail(f"could not read xterm geometry: {geometry!r}")
        return max(1, int(width / self.cell_width))

    def click_cell(self, row: int, column: int) -> None:
        self.run(
            ["xdotool", "windowfocus", "--sync", self.window_id],
            env=self.display_env,
        )
        geometry = self.run(
            ["xdotool", "getwindowgeometry", "--shell", self.window_id],
            env=self.display_env,
        )
        x_origin = y_origin = width = height = 0
        for line in geometry.splitlines():
            if line.startswith("X="):
                x_origin = int(line.split("=", 1)[1])
            elif line.startswith("Y="):
                y_origin = int(line.split("=", 1)[1])
            elif line.startswith("WIDTH="):
                width = int(line.split("=", 1)[1])
            elif line.startswith("HEIGHT="):
                height = int(line.split("=", 1)[1])
        if width <= 0 or height <= 0 or self.cell_width <= 0 or self.cell_height <= 0:
            self.fail(f"could not read xterm geometry for a click: {geometry!r}")
        x = x_origin + int(self.cell_width * (column + 0.5))
        y = y_origin + int(self.cell_height * (row + 0.5))
        self.run(
            ["xdotool", "mousemove", str(x), str(y), "click", "1"],
            env=self.display_env,
        )
        time.sleep(0.15)

    def type_text(self, text: str) -> None:
        self.run(
            ["xdotool", "windowfocus", "--sync", self.window_id],
            env=self.display_env,
        )
        self.run(["xdotool", "type", "--delay", "20", text], env=self.display_env)
        time.sleep(0.15)

    def run_command(self, text: str) -> None:
        self.type_text(":")
        self.type_text(text)
        self.send_keys("Return")

    def database_query(self, sql: str):
        with closing(sqlite3.connect(self.database_path)) as connection:
            return connection.execute(sql).fetchone()

    def wait_for_database(self, description: str, predicate) -> None:
        def ready() -> bool:
            if not self.database_path.is_file():
                return False
            try:
                return bool(predicate())
            except sqlite3.Error:
                return False

        self.wait_for(description, ready, timeout=10.0)

    def resize_and_check_redraw(
        self,
        needles: tuple[str, ...] = ("No teams have been added yet.",),
        wake_key: str = "Escape",
    ) -> None:
        geometry = self.run(
            ["xdotool", "getwindowgeometry", "--shell", self.window_id],
            env=self.display_env,
        )
        width = height = 0
        for line in geometry.splitlines():
            if line.startswith("WIDTH="):
                width = int(line.split("=", 1)[1])
            elif line.startswith("HEIGHT="):
                height = int(line.split("=", 1)[1])
        if width <= 0 or height <= 0:
            self.fail(f"could not read xterm geometry: {geometry!r}")

        log_size_before = len(self.read_xterm_log())

        new_width = width + 200
        new_height = height + 100
        self.run(
            ["xdotool", "windowsize", self.window_id, str(new_width), str(new_height)],
            env=self.display_env,
        )
        self.log(f"resized xterm window from {width}x{height} to {new_width}x{new_height}")

        # A key wakes the blocking input loop so the next frame is emitted at
        # the new geometry even on a bare Xvfb server without a window manager.
        self.send_keys(wake_key)
        self.wait_for(
            "output after resize",
            lambda: len(self.read_xterm_log()) > log_size_before,
            timeout=10.0,
        )
        self.wait_for_content("content after resize", needles)

    def quit(self) -> None:
        subprocess.run(
            ["xdotool", "windowfocus", "--sync", self.window_id],
            env=self.display_env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        self.send_keys("q")
        self.log("sent q to the application")
        self.wait_for_quit()

    def quit_via_button(self) -> None:
        columns = self.terminal_columns()
        self.click_cell(0, columns - 10)
        self.log("clicked the window-bar Quit button")
        self.wait_for_quit()

    def wait_for_quit(self) -> None:
        def exited() -> bool:
            finished = self.xterm is not None and self.xterm.poll() is not None
            status_ready = (
                self.status_path.exists() and self.status_path.read_text().strip() != ""
            )
            return finished and status_ready

        self.wait_for("application exit", exited, timeout=10.0)

    def check_exit_status(self) -> None:
        if not self.status_path.exists():
            self.fail("application did not record an exit status (crashed or was killed)")
        status = self.status_path.read_text().strip()
        if status != "0":
            self.fail(f"application exited with status {status}, expected 0")

    def check_window_cleanup(self) -> None:
        def window_gone() -> bool:
            result = subprocess.run(
                ["xdotool", "search", "--name", f"^{self.title}$"],
                env=self.display_env,
                stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL,
                text=True,
            )
            return not result.stdout.strip()

        self.wait_for("xterm window cleanup", window_gone, timeout=10.0)

    def check_database(self) -> None:
        if not self.database_path.is_file():
            self.fail(f"expected database was not created: {self.database_path}")
        try:
            with closing(sqlite3.connect(self.database_path)) as connection:
                version = connection.execute(
                    "SELECT COALESCE(MAX(version), 0) FROM apl_schema_migrations"
                ).fetchone()[0]
        except sqlite3.Error as error:
            self.fail(f"database is not a usable migrated apl1 database: {error}")
        if version != 27:
            self.fail(f"database schema version is {version}, expected 27")

        with closing(sqlite3.connect(self.database_path)) as connection:
            teams = connection.execute(
                "SELECT name, archived FROM teams ORDER BY id"
            ).fetchall()
            active = connection.execute(
                "SELECT t.name FROM app_settings s "
                "JOIN teams t ON t.id = s.active_team_id WHERE s.id = 1"
            ).fetchone()
        if teams != [("Ferrari", 0), ("McLaren", 0), ("Red Bull", 0)]:
            self.fail(f"unexpected team rows after smoke run: {teams!r}")
        if active != ("Ferrari",):
            self.fail(f"active team after smoke run is {active!r}, expected Ferrari")

        with closing(sqlite3.connect(self.database_path)) as connection:
            drivers = connection.execute("SELECT name, short_name FROM drivers").fetchall()
            seasons = connection.execute("SELECT label, start_date, end_date FROM seasons").fetchall()
            cars = connection.execute("SELECT label, chassis FROM cars").fetchall()
            memberships = connection.execute(
                "SELECT start_date, end_date, role FROM team_driver_memberships"
            ).fetchall()
            ledger = connection.execute(
                "SELECT kind, amount_minor, currency, entry_date, category FROM ledger_entries ORDER BY id"
            ).fetchall()
            budgets = connection.execute(
                "SELECT category, amount_minor, currency, start_date, end_date FROM budget_plans ORDER BY id"
            ).fetchall()
            projects = connection.execute(
                "SELECT title, status, target_date FROM projects ORDER BY id"
            ).fetchall()
            project_updates = connection.execute(
                "SELECT update_date, summary, status_change FROM project_updates ORDER BY id"
            ).fetchall()
            part_types = connection.execute(
                "SELECT category, name FROM part_types ORDER BY id"
            ).fetchall()
            part_units = connection.execute(
                "SELECT serial_number, part_number FROM part_units ORDER BY id"
            ).fetchall()
            lifecycle = connection.execute(
                "SELECT action, event_date, position FROM lifecycle_events ORDER BY id"
            ).fetchall()
            team_currency = connection.execute(
                "SELECT currency FROM teams WHERE name = 'Ferrari'"
            ).fetchone()
            activity = connection.execute(
                "SELECT action FROM activity_events ORDER BY id"
            ).fetchall()
        if drivers != [("Charles Leclerc", "CL")]:
            self.fail(f"unexpected driver rows after smoke run: {drivers!r}")
        if seasons != [("2026", "2026-01-01", "2026-12-31")]:
            self.fail(f"unexpected season rows after smoke run: {seasons!r}")
        if cars != [("SF-26", "C1")]:
            self.fail(f"unexpected car rows after smoke run: {cars!r}")
        if memberships != [("2026-01-01", None, "Race seat")]:
            self.fail(f"unexpected membership rows after smoke run: {memberships!r}")
        if team_currency != ("EUR",):
            self.fail(f"unexpected team currency after smoke run: {team_currency!r}")
        if ledger != [
            ("opening_balance", 100000, "EUR", "2026-01-01", "Opening"),
            ("expense", -25000, "EUR", "2026-01-05", "Tyres"),
            ("reversal", 25000, "EUR", "2026-01-05", "Tyres"),
            ("adjustment", -20000, "EUR", "2026-01-05", "Tyres"),
        ]:
            self.fail(f"unexpected ledger rows after smoke run: {ledger!r}")
        if budgets != [("Tyres", 30000, "EUR", "2026-01-01", "2026-01-31")]:
            self.fail(f"unexpected budget rows after smoke run: {budgets!r}")
        if projects != [("Aero", "", None)]:
            self.fail(f"unexpected project rows after smoke run: {projects!r}")
        if project_updates != [("2026-01-10", "First update", "")]:
            self.fail(f"unexpected project update rows after smoke run: {project_updates!r}")
        if part_types != [("Aero", "Front Wing")]:
            self.fail(f"unexpected part type rows after smoke run: {part_types!r}")
        if part_units != [("", "")]:
            self.fail(f"unexpected part unit rows after smoke run: {part_units!r}")
        if lifecycle != [("install", "2026-02-01", "front")]:
            self.fail(f"unexpected lifecycle rows after smoke run: {lifecycle!r}")
        expected_activity = [
            ("team_created",),
            ("team_created",),
            ("team_created",),
            ("driver_created",),
            ("membership_added",),
            ("season_created",),
            ("car_created",),
            ("team_currency_updated",),
            ("ledger_opening_balance",),
            ("ledger_expense",),
            ("budget_created",),
            ("ledger_corrected",),
            ("project_created",),
            ("project_update_logged",),
            ("part_type_created",),
            ("part_unit_created",),
            ("lifecycle_installed",),
            ("event_created",),
            ("session_created",),
            ("outcome_created",),
        ]
        if activity != expected_activity:
            self.fail(f"unexpected activity rows after smoke run: {activity!r}")

        default_database = self.temp_dir / "xdg" / "apl1" / "apl1.sqlite3"
        if default_database.exists():
            self.fail(
                f"the environment-derived database was created at {default_database} "
                "even though --database was supplied"
            )

    # ---------------------------------------------------------------- cleanup
    def stop_processes(self) -> None:
        for name, process in (("xterm", self.xterm), ("Xvfb", self.xvfb)):
            if process is None or process.poll() is not None:
                continue
            try:
                os.killpg(process.pid, signal.SIGTERM)
            except ProcessLookupError:
                continue
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                process.wait(timeout=5)
            self.log(f"terminated {name}")

    def write_output(self, *, failed: bool) -> Path | None:
        if self.args.output is None and not failed and not self.args.keep:
            return None
        if self.args.output is not None:
            destination = Path(self.args.output).expanduser()
            destination.parent.mkdir(parents=True, exist_ok=True)
            mode = "w"
        else:
            destination = self.temp_dir / "smoke.log"
            mode = "w"
        with destination.open(mode, encoding="utf-8") as output:
            output.write("\n".join(self.events))
            output.write("\n\n----- xterm output (raw) -----\n")
            output.write(self.read_xterm_log())
        return destination

    def check_team_isolation(self) -> None:
        self.start_xterm(geometry="120x24")
        self.wait_for_content("team isolation startup", ("Team: Ferrari",))
        self.run_command("team switch McLaren")
        self.wait_for_content("McLaren active", ("Team: McLaren",))
        self.run_command("money currency --code GBP")
        self.run_command("money income --amount 123.00 --date 2026-02-01 --category Sponsor --description 'McLaren sponsor'")
        self.wait_for_content("McLaren income review", ("Review money entry", "GBP 123.00"))
        self.send_keys("Return")
        self.wait_for_content("McLaren income saved", ("Saved Income GBP 123.00",))
        self.run_command("car new --label MCL-26 --chassis MC1")
        self.wait_for_content("McLaren car created", ("Identifier: MCL-26",))
        self.run_command("part-type new --category Brakes --name Disc")
        self.run_command("part-unit new --type 2 --serial MCL-1")
        self.run_command("part-unit install 2 --car MCL-26 --position rear --date 2026-02-02")
        self.wait_for_content("McLaren install review", ("Review lifecycle action", "MCL-26"))
        self.send_keys("Tab", "Return")
        self.wait_for_database(
            "McLaren installation",
            lambda: self.database_query("SELECT COUNT(*) FROM lifecycle_events WHERE team_id = 2")
            == (1,),
        )
        self.run_command("event new --name 'McLaren shakedown' --date 2026-02-20")
        self.wait_for_database(
            "McLaren event",
            lambda: self.database_query("SELECT name FROM events WHERE team_id = 2")
            == ("McLaren shakedown",),
        )

        views = (
            ("money", "Test tyres", "McLaren sponsor"),
            ("parts", "SF-26", "MCL-26"),
            ("events", "Race weekend", "McLaren shakedown"),
        )
        for team in ("McLaren", "Ferrari"):
            self.run_command(f"team switch {team}")
            for view, ferrari_record, mclaren_record in views:
                own, other = (ferrari_record, mclaren_record) if team == "Ferrari" else (
                    mclaren_record, ferrari_record
                )
                self.run_command(f"view {view}")
                self.wait_for_content(f"{team} default {view}", (f"Team: {team}", own))
                if other in self.visible_text():
                    self.fail(f"{team} default {view} showed another team's record: {other}")
        self.run_command("overview all")
        self.wait_for_content(
            "explicit all-teams comparison",
            ("All teams (* active)", "* Ferrari", "McLaren", "EUR 800.00", "GBP 123.00"),
        )
        self.run_command("team switch McLaren")
        self.run_command("membership add --driver 1 --start 2026-03-01 --role Reserve")
        self.wait_for_content("McLaren driver detail", ("Memberships: active team", "role: Reserve"))
        if "role: Race seat" in self.visible_text():
            self.fail("McLaren driver detail showed the Ferrari membership")
        self.run_command("team switch Ferrari")
        self.run_command("driver list")
        self.send_keys("Return")
        self.wait_for_content("Ferrari driver detail", ("Memberships: active team", "role: Race seat"))
        if "role: Reserve" in self.visible_text():
            self.fail("Ferrari driver detail showed the McLaren membership")
        self.run_command("driver scope")
        self.run_command("driver show 1")
        self.wait_for_content(
            "explicit all-teams driver detail", ("Memberships: all teams", "role: Race seat", "role: Reserve"),
        )
        self.log("shared-driver membership details respect People scope")
        self.quit()
        self.check_exit_status()
        self.check_window_cleanup()
        self.log("default Money, Parts, and Events isolated both populated teams")

    def check_replacement_workflow(self) -> None:
        self.start_xterm(geometry="120x26")
        self.wait_for_content("replacement workflow startup", ("Team: Ferrari",))
        self.run_command(
            "money expense --amount 75.00 --date 2026-02-05 --category Parts "
            "--description 'Spare front wing'"
        )
        self.wait_for_content("replacement expense review", ("Review money entry", "EUR -75.00"))
        self.send_keys("Return")
        self.wait_for_content("replacement expense saved", ("Spare front wing", "EUR -75.00"))
        expense_id, = self.database_query(
            "SELECT id FROM ledger_entries WHERE description = 'Spare front wing'"
        )
        self.run_command("part-unit new --type 1 --serial Replacement-Wing")
        self.wait_for_content("replacement unit saved", ("Part unit #", "Replacement-Wing"))
        new_id, = self.database_query(
            "SELECT id FROM part_units WHERE serial_number = 'Replacement-Wing'"
        )
        self.run_command(
            f"part-unit replace 1 --new-unit {new_id} --car SF-26 --position front "
            f"--date 2026-02-05 --reason Wear --transaction {expense_id}"
        )
        self.wait_for_content("replacement review", ("Confirm replacement", f"#{expense_id}", "SF-26"))
        self.send_keys("Tab", "Return")
        self.wait_for_content(
            "replacement saved",
            ("Replacement recorded", "2026-02-05", f"Expense #{expense_id}", "Spare front wing"),
        )
        self.quit()
        self.check_exit_status()
        self.check_window_cleanup()

        self.start_xterm(geometry="120x26")
        self.wait_for_content("replacement workflow restart", ("Team: Ferrari",))
        self.run_command("view development")
        self.send_keys("Return")
        self.wait_for_content("reopened project timeline", ("Project: Aero", "2026-01-10", "First update"))
        self.run_command("part-unit show 1")
        self.wait_for_content(
            "old unit history after restart",
            ("Lifecycle history (entered-date order)", "2026-02-01  Install",
             "2026-02-05  Replace", "Reason: Wear", f"Expense #{expense_id}"),
        )
        self.run_command("parts fitment")
        self.wait_for_content("reopened fitment", ("Recorded fitment slots: 1", "SF-26", "front"))
        self.send_keys("Return")
        self.wait_for_content(
            "reopened replacement unit",
            ("Replacement-Wing", "Current fitment: SF-26 at front", "2026-02-05  Replace",
             f"Expense #{expense_id}", "net cost EUR 75.00"),
        )
        self.send_keys("c")
        self.wait_for_content(
            "linked ledger detail", (f"Entry ID: #{expense_id}", "Spare front wing", "EUR -75.00"),
        )
        self.run_command("view history")
        self.wait_for_content(
            "replacement and link audit", ("History: active team", "lifecycle_replaced", "lifecycle_cost_linked"),
        )
        self.quit()
        self.check_exit_status()
        self.check_window_cleanup()
        self.log("project timeline, both unit histories, and linked expense survived restart")

    def check_outcome_workflow(self) -> None:
        self.start_xterm(geometry="120x26")
        self.wait_for_content("outcome workflow startup", ("Team: Ferrari",))
        self.run_command("driver new --name 'Second Driver'")
        self.wait_for_content("second driver created", ("Name: Second Driver",))
        self.run_command("membership add --driver 'Second Driver' --start 2026-01-01 --role Reserve")
        self.wait_for_content("second driver membership", ("2026-01-01 to open", "role: Reserve"))
        self.run_command("event show 1")
        self.wait_for_content("recorded event detail", ("Race weekend", "2026-02-15", "Race"))
        self.run_command("session show 1")
        self.wait_for_content(
            "zero laps and an absent outcome",
            ("Charles Leclerc | recorded", "laps:0", "Second Driver | no outcome record"),
        )
        self.run_command("outcome enter 2 --status Ran")
        self.wait_for_content(
            "recorded row with missing laps", ("Second Driver | recorded", "laps:not recorded status:Ran"),
        )
        self.run_command("outcome enter 1 --laps 12")
        self.wait_for_content(
            "outcome correction review", ("Review outcome correction", "Before:", "Laps: 0", "After:", "Laps: 12"),
        )
        self.send_keys("Tab", "Return")
        self.wait_for_content("correction saved", ("Outcome corrected.", "laps:12"))
        self.quit()
        self.check_exit_status()
        self.check_window_cleanup()

        self.start_xterm(geometry="120x26")
        self.wait_for_content("outcome workflow restart", ("Team: Ferrari",))
        self.run_command("event show 1")
        self.run_command("session show 1")
        self.wait_for_content(
            "reopened recorded values", ("Charles Leclerc | recorded", "laps:12",
                                         "Second Driver | recorded", "laps:not recorded status:Ran"),
        )
        self.run_command("outcome history 1")
        self.wait_for_content("reopened correction before", ("Correction 1/1", "Before:", "Laps: 0"))
        self.send_keys("v")
        self.wait_for_content("reopened correction after", ("Correction 1/1", "After:", "Laps: 12"))
        self.send_keys("Escape")
        self.run_command("outcome summary")
        self.send_keys("Return")
        self.wait_for_content(
            "reopened recorded-value summary",
            ("Recorded-value summary", "Team: Ferrari", "Event: Race weekend", "Session: Race",
             "Outcome records: 2", "Laps total: 12", "Outcomes with laps recorded: 1",
             "Outcomes with laps missing: 1", "Missing laps are excluded, not treated as zero."),
        )
        self.send_keys("Escape")
        self.quit()
        self.check_exit_status()
        self.check_window_cleanup()
        self.log("outcome correction history and scoped totals survived restart; missing laps stayed missing")

    def check_manual_restore(self) -> None:
        original = self.database_path
        for suffix in ("-wal", "-shm"):
            if original.with_name(original.name + suffix).exists():
                self.fail(f"{suffix} still exists after the last application instance closed")
        backup = self.temp_dir / "backup.sqlite3"
        restored = self.temp_dir / "restored.sqlite3"
        shutil.copyfile(original, backup)
        shutil.copyfile(backup, restored)
        self.database_path = restored
        try:
            self.start_xterm(geometry="120x26")
            self.wait_for_content("restored active team", ("Team: Ferrari",))
            self.run_command("settings database")
            self.wait_for_content("restored file is open", ("Database information", str(restored)))
            self.send_keys("Escape")
            self.run_command("view money")
            self.wait_for_content("restored financial records", ("Money: Ferrari", "Balance: EUR 725.00", "Spare front wing"))
            self.run_command("view history")
            self.wait_for_content("restored audit", ("History: active team", "lifecycle_cost_linked"))
            if self.database_query("PRAGMA integrity_check") != ("ok",):
                self.fail("restored database did not pass SQLite's integrity check")
            if self.database_query("PRAGMA foreign_key_check") is not None:
                self.fail("restored database has a broken foreign-key reference")
            self.quit()
            self.check_exit_status()
            self.check_window_cleanup()
        finally:
            self.database_path = original
        if backup.read_bytes() != original.read_bytes():
            self.fail("opening the restored copy changed the source or backup")
        self.log("manual cold-file backup and restore passed with the original and backup intact")

    def check_duplicate_team_validation(self) -> None:
        self.send_keys("n")
        self.wait_for_content("create team form", ("Create team", "> Name:", "[ Cancel ]"))
        self.type_text("Ferrari")
        self.send_keys("Return")
        self.wait_for_content(
            "duplicate team validation starts on page one",
            ("PgUp/Dn err 1/", "Name: Ferrari", "[error]", "[ Save ]", "[ Cancel ]"),
        )
        page_count = re.search(r"PgUp/Dn err 1/(\d+)", self.visible_text())
        if page_count is None:
            self.fail("could not read validation page count")
        last_page = int(page_count[1])
        self.send_keys(*(["Next"] * (last_page - 1)))
        self.wait_for_content(
            "duplicate team validation reaches the full reason",
            (f"PgUp/Dn err {last_page}/{last_page}", "exists", "Name: Ferrari", "[ Save ]", "[ Cancel ]"),
        )
        self.send_keys(*(["Prior"] * (last_page - 1)))
        self.wait_for_content("validation returns to page one", ("PgUp/Dn err 1/", "Name: Ferrari"))

    def run_checks(self) -> None:
        self.start_display()
        self.start_xterm()
        self.wait_for_content(
            "startup screen",
            (
                "Welcome to apl1.",
                "No teams have been added yet.",
                "Press n to create your first team.",
            ),
        )
        self.log("startup content is present")
        self.resize_and_check_redraw()
        self.log("resize produced a redraw")
        self.wait_for_content(
            "window bar labels",
            ("Overview", "Settings", "Help", "About"),
        )
        self.wait_for_content(
            "vertical tab rail",
            ("Teams", "People", "Money", "History"),
        )
        self.click_cell(3, 3)
        self.wait_for_content(
            "mouse tab switch",
            ("No active team.", "Use Teams to create or select a team.", "Press A"),
        )
        for view in ("events", "money", "development", "parts"):
            self.run_command(f"view {view}")
            self.wait_for_content(
                f"first-run {view}", ("No active team.", "Use Teams to create or select a team.")
            )
        self.run_command("view history")
        self.wait_for_content("first-run history", ("Choose an active team to view its history",))
        self.click_cell(2, 3)
        self.wait_for_content("tab return to Teams", ("No teams have been added yet.",))
        self.send_keys("Escape")
        self.send_keys("comma")
        self.wait_for_content("comma previous view", ("Overview", "No active team."))
        self.run_command("overview all")
        self.wait_for_content("empty all-teams overview", ("All teams", "No teams recorded."))
        self.send_keys("period")
        self.wait_for_content("period next view", ("No teams have been added yet.",))
        self.log("switched tabs by mouse and by the ,/. keys")
        self.send_keys("m")
        self.wait_for_content("keyboard menu dropdown", ("Active team overview", "Compare teams"))
        self.send_keys("Escape", "Escape")
        self.log("opened and closed the window menu by keyboard")
        self.click_cell(0, 3)
        self.wait_for_content("mouse menu dropdown", ("Active team overview",))
        self.send_keys("Escape", "Escape")
        self.log("opened and closed the window menu by mouse")

        columns = self.terminal_columns()
        self.click_cell(0, columns - 3)
        self.wait_for_content("window-bar keys button", ("Keyboard & mouse", "Navigate", "Run a command"))
        self.send_keys("Escape")
        self.log("opened contextual keyboard help from the window bar")

        self.send_keys("m", "Right", "Right", "Return")
        version = self.database_query("SELECT MAX(version) FROM apl_schema_migrations;")[0]
        schema = f"Schema version: {version}"
        self.wait_for_content(
            "database information dialog",
            ("Database information", schema, "Migrations current", str(self.database_path), "Open (SQLite)"),
        )
        dialog_screen = self.visible_text()
        if dialog_screen.count("| Database information") != 1:
            self.fail("database information title was rendered more than once")
        if dialog_screen.count(schema) != 1:
            self.fail("database schema status was rendered more than once")
        self.send_keys("Escape")
        self.send_keys("Escape")
        self.log("database information dialog rendered its first line once")

        for table in (
            "teams", "drivers", "team_driver_memberships", "seasons", "cars", "ledger_entries",
            "budget_plans", "projects", "part_types", "part_units", "lifecycle_events", "events",
            "event_sessions", "driver_outcomes", "activity_events",
        ):
            if self.database_query(f"SELECT COUNT(*) FROM {table};") != (0,):
                self.fail(f"browsing first-run views populated {table}")
        self.log("all first-run tabs offered guidance without creating records")

        self.send_keys("n")
        self.type_text("Ferrari")
        self.send_keys("Tab")
        self.type_text("Maranello")
        self.send_keys("Return")
        self.wait_for_database(
            "first team row",
            lambda: self.database_query("SELECT COUNT(*) FROM teams;") == (1,),
        )
        self.wait_for_content("creation detail", ("Name: Ferrari",))
        self.wait_for_content(
            "status bar team and view context",
            ("Ferrari \u00b7 Teams", ": commands"),
        )
        self.log("created Ferrari through the form")

        self.send_keys("Escape", "n")
        self.type_text("McLaren")
        self.send_keys("Return")
        self.wait_for_database(
            "second team row",
            lambda: self.database_query("SELECT COUNT(*) FROM teams;") == (2,),
        )
        self.log("created McLaren through the form")

        self.send_keys("t")
        self.wait_for_content("keyboard team picker", ("Switch active team", "McLaren"))
        self.send_keys("Up", "Return")
        self.wait_for_database(
            "switched active team",
            lambda: self.database_query(
                "SELECT t.name FROM app_settings s "
                "JOIN teams t ON t.id = s.active_team_id WHERE s.id = 1;"
            )
            == ("Ferrari",),
        )
        self.wait_for_content("rail and status active team", ("Team: Ferrari", "Ferrari · Teams"))
        self.log("switched active team to Ferrari with the team picker")

        rows = self.terminal_rows()
        self.click_cell(rows - 2, 3)
        self.wait_for_content("mouse rail team picker", ("Switch active team",))
        self.send_keys("Escape")
        self.click_cell(rows - 1, 2)
        self.wait_for_content("mouse status team picker", ("Switch active team",))
        self.send_keys("Escape")
        self.log("opened the team picker from the rail and status bar by mouse")

        # Command-line UI: cancel does nothing, a navigation command switches
        # views, incomplete action commands open prefilled dialogs, and complete
        # commands execute once through the same use cases.
        self.type_text(":")
        self.type_text("view money")
        self.send_keys("Escape")
        if "Money: Ferrari" in self.visible_text():
            self.fail("cancelling a command still changed the view")
        self.log("command cancel left the current view unchanged")

        self.type_text(":")
        self.type_text("view money")
        self.send_keys("Return")
        self.wait_for_content("command view switch", ("Money: Ferrari", "No reporting currency"))
        self.type_text(":")
        self.type_text("view t")
        self.wait_for_content("view argument completion", ("view teams",))
        self.send_keys("Tab")
        self.send_keys("Return")
        self.wait_for_content("completed view applies", ("Ferrari", "McLaren"))
        self.type_text(":")
        self.type_text("money")
        self.send_keys("Return")
        self.wait_for_content("direct view shortcut", ("Money: Ferrari", "No reporting currency"))
        self.type_text(":")
        self.type_text("tl")
        self.send_keys("Return")
        self.wait_for_content("command return to teams", ("Ferrari", "McLaren"))
        self.log("view completion, direct :money shortcut, and :tl applied their views")

        self.type_text(":")
        self.type_text("team create")
        self.send_keys("Return")
        self.wait_for_content("incomplete command form", ("Create team", "Name:"))
        self.send_keys("Escape")
        if self.database_query("SELECT COUNT(*) FROM teams;") != (2,):
            self.fail("cancelling the incomplete team command wrote a row")
        self.log("incomplete command opened the prefilled team form and cancelled cleanly")

        self.type_text(":")
        self.type_text('team create --name "Red Bull" --notes "Energy"')
        self.send_keys("Return")
        self.wait_for_database(
            "command-created team",
            lambda: self.database_query("SELECT COUNT(*) FROM teams;") == (3,),
        )
        self.wait_for_content("command-created detail", ("Name: Red Bull",))
        self.type_text(":")
        self.type_text("team switch Ferrari")
        self.send_keys("Return")
        self.wait_for_database(
            "command active team",
            lambda: self.database_query(
                "SELECT t.name FROM app_settings s "
                "JOIN teams t ON t.id = s.active_team_id WHERE s.id = 1;"
            )
            == ("Ferrari",),
        )
        self.send_keys("Escape")
        self.log("complete command created a team and switched teams")

        # Phase 3 reference records: driver, dated membership, season, car, and
        # the team-scoped activity history. Commands and dialogs use the same
        # validated application services.
        self.type_text(":")
        self.type_text('driver new --name "Charles Leclerc" --short CL')
        self.send_keys("Return")
        self.wait_for_content("driver command detail", ("Name: Charles Leclerc",))
        rows = self.terminal_rows()
        self.click_cell(rows - 2, 30)
        self.wait_for_content("membership form from mouse key hint", ("Add team membership", "Start date"))
        self.type_text("2026-01-01")
        self.send_keys("Tab", "Tab")
        self.type_text("Race seat")
        self.send_keys("Return")
        self.wait_for_database(
            "membership row",
            lambda: self.database_query("SELECT COUNT(*) FROM team_driver_memberships;")
            == (1,),
        )
        self.wait_for_content(
            "person detail membership",
            ("Name: Charles Leclerc", "2026-01-01 to open", "Race seat"),
        )
        self.log("created a driver and dated membership through the form")

        self.run_command("driver list")
        self.wait_for_content("People list search shortcuts", ("/ search", "C clear"))
        self.click_cell(rows - 2, 25)
        self.wait_for_content("People search opened by mouse", ("Search people",))
        self.type_text("Missing")
        self.send_keys("Return")
        self.wait_for_content("People search applied", ("No people match the search",))
        self.click_cell(rows - 2, 34)
        self.wait_for_content("People search cleared by mouse", ("Charles Leclerc", "Search: (none)"))

        self.type_text(":")
        self.type_text("season new --label 2026 --start 2026-01-01 --end 2026-12-31")
        self.send_keys("Return")
        self.wait_for_content("season command detail", ("Label: 2026", "2026-12-31"))
        self.type_text(":")
        self.type_text("car new --label SF-26 --chassis C1")
        self.send_keys("Return")
        self.wait_for_content("car command detail", ("Identifier: SF-26", "Chassis: C1"))
        self.type_text(":")
        self.type_text("history")
        self.send_keys("Return")
        self.wait_for_content(
            "history view",
            ("History: active team", "team_created", "membership_added", "Created team 'Ferrari'"),
        )
        self.click_cell(2, 36)
        self.wait_for_content("history entity filter changed by mouse", ("Ent:team",))
        self.click_cell(2, 45)
        self.wait_for_content("history action filter changed by mouse", ("Act:team:created",))
        self.click_cell(2, 74)
        self.wait_for_content(
            "history filters cleared by mouse", ("Ent:all", "Act:all")
        )
        self.click_cell(4, 25)
        if "Activity detail" not in self.visible_text():
            self.click_cell(4, 25)
        self.wait_for_content("history row mouse detail", ("Activity detail", "car_created"))
        self.send_keys("Escape")
        self.click_cell(3, 26)
        self.wait_for_content("History search opened by mouse", ("Search History",))
        self.type_text("sf-26")
        self.send_keys("Return")
        self.wait_for_content(
            "History search found the car", ("Search: sf-26", "(1 event)", "Created car 'SF-26'"),
        )
        self.run_command("history search --text=absent")
        self.wait_for_content("History search no results", ("Search: absent", "No activity matches"))
        self.run_command("history search --text=")
        self.wait_for_content("History search cleared", ("Search: (none)", "membership_added"))
        self.log("history filters and first row responded to mouse")
        self.type_text(":")
        self.type_text('driver show "Charles Leclerc"')
        self.send_keys("Return")
        self.wait_for_content("driver show command", ("Name: Charles Leclerc",))
        self.type_text(":")
        self.type_text("tl")
        self.send_keys("Return")
        self.wait_for_content("return to team list", ("Ferrari", "McLaren", "Red Bull"))
        self.click_cell(rows - 2, 25)
        self.wait_for_content("Teams search opened by mouse", ("Search teams",))
        self.type_text("Missing")
        self.send_keys("Return")
        self.wait_for_content("Teams search applied", ("No teams match the search",))
        self.click_cell(rows - 2, 34)
        self.wait_for_content("Teams search cleared by mouse", ("Ferrari", "McLaren", "Red Bull"))
        self.click_cell(1, 25)
        self.wait_for_content("team detail opened by mouse", ("Name: Ferrari", "Active-team records"))
        self.send_keys("Escape")
        self.log("season, car, history, and driver-show command routes applied")

        # Phase 4: choose a currency, post an opening balance and expense,
        # compare a plan with actuals, and correct the expense traceably.
        self.type_text(":")
        self.type_text("money")
        self.send_keys("Return")
        self.wait_for_content("money view before currency", ("Money: Ferrari", "No reporting currency"))
        self.click_cell(2, 24)
        self.wait_for_content("money date filter clicked", ("Date:30d",))
        self.click_cell(2, 58)
        self.wait_for_content("money filters cleared by mouse", ("Date:all", "Kind:all", "Category:all"))
        self.send_keys("u")
        self.wait_for_content("currency form", ("Reporting currency", "Currency"))
        self.type_text("EUR")
        self.send_keys("Return")
        self.wait_for_content("currency set", ("Currency: EUR",))
        self.wait_for_content(
            "currency set without a recorded balance",
            ("Balance: not recorded", "No ledger entries. Press o"),
        )

        self.send_keys("o")
        self.wait_for_content("opening form", ("Record opening balance", "Amount"))
        self.type_text("1000.00")
        self.send_keys("Tab")
        self.type_text("2026-01-01")
        self.send_keys("Tab")
        self.type_text("Opening")
        self.send_keys("Tab")
        self.type_text("Opening balance")
        self.send_keys("Return")
        self.wait_for_content("opening review", ("Review money entry", "EUR", "Opening"))
        self.send_keys("Return")
        self.wait_for_database(
            "opening balance row",
            lambda: self.database_query("SELECT COUNT(*) FROM ledger_entries;") == (1,),
        )
        self.wait_for_content("opening detail", ("Opening balance", "EUR 1000.00"))
        self.send_keys("Escape")

        self.send_keys("x")
        self.wait_for_content("expense form", ("Record expense", "Amount"))
        self.type_text("250.00")
        self.send_keys("Tab")
        self.type_text("2026-01-05")
        self.send_keys("Tab")
        self.type_text("Tyres")
        self.send_keys("Tab")
        self.type_text("Test tyres")
        self.send_keys("Return")
        self.wait_for_content("expense review", ("Review money entry", "EUR -250.00"))
        self.send_keys("Return")
        self.wait_for_database(
            "expense row",
            lambda: self.database_query("SELECT COUNT(*) FROM ledger_entries;") == (2,),
        )
        self.wait_for_content("expense detail", ("Expense", "EUR -250.00", "Entry ID: #2"))
        self.send_keys("Escape")
        self.run_command("money filter --description 'Test tyres'")
        self.wait_for_content("command-filtered ledger", ("Description: Test tyres", "1 result"))
        self.run_command("money clear")

        self.send_keys("b")
        self.wait_for_content("budget report", ("Budget report:", "unplanned"))
        self.send_keys("n")
        self.wait_for_content("budget form", ("Create budget plan", "Start date"))
        self.type_text("2026-01-01")
        self.send_keys("Tab")
        self.type_text("2026-01-31")
        self.send_keys("Tab", "Tab")
        self.type_text("300.00")
        self.send_keys("Tab", "Tab")
        self.type_text("January")
        self.send_keys("Return")
        self.wait_for_content("budget review", ("Review budget plan", "EUR", "Tyres"))
        self.send_keys("Return")
        self.wait_for_database(
            "budget plan row",
            lambda: self.database_query("SELECT COUNT(*) FROM budget_plans;") == (1,),
        )
        self.wait_for_content("budget comparison", ("Budget report:", "Tyres", "EUR 300.00", "EUR 250.00"))
        self.send_keys("Escape")

        self.send_keys("Return")
        self.wait_for_content("expense detail for correction", ("Activity:",))
        self.send_keys("c")
        self.wait_for_content("correction form", ("Correct money entry", "New amount"))
        self.type_text("200.00")
        self.send_keys("Tab", "Tab", "Tab")
        self.type_text("Corrected tyre price")
        self.send_keys("Return")
        self.wait_for_content("correction review", ("Review correction", "200.00"))
        self.send_keys("Return")
        self.wait_for_database(
            "correction rows",
            lambda: self.database_query("SELECT COUNT(*) FROM ledger_entries;") == (4,),
        )
        self.wait_for_content("correction detail", ("Adjustment", "EUR -200.00"))
        self.send_keys("Escape")
        self.send_keys("b")
        self.wait_for_content("corrected budget comparison", ("Budget report:", "EUR 200.00"))
        self.send_keys("Escape")
        self.type_text(":")
        self.type_text("tl")
        self.send_keys("Return")
        self.wait_for_content("return to teams after money", ("Ferrari", "McLaren", "Red Bull"))
        self.log("currency, opening balance, expense, budget, and correction flows persisted")

        # Phase 5: the Development view lists active-team projects, creates
        # one through the shared form path, and logs a dated update.
        self.type_text(":")
        self.type_text("view development")
        self.send_keys("Return")
        self.wait_for_content("development view", ("Development:", "No visible projects"))
        self.send_keys("n")
        self.wait_for_content("project form", ("Create project", "Title"))
        self.type_text("Aero")
        self.send_keys("Tab", "Tab", "Tab", "Tab", "Tab", "Tab", "Tab", "Tab")
        self.send_keys("Return")
        self.wait_for_database(
            "project row",
            lambda: self.database_query("SELECT COUNT(*) FROM projects;") == (1,),
        )
        self.wait_for_content("project detail", ("Project: Aero", "No updates recorded"))
        self.run_command("project log Aero --date 2026-01-10 --summary 'First update'")
        self.wait_for_database(
            "project update row",
            lambda: self.database_query("SELECT COUNT(*) FROM project_updates;") == (1,),
        )
        self.wait_for_content("project timeline", ("First update",))
        self.send_keys("Escape")
        self.wait_for_content("project list after detail", ("Aero",))
        self.type_text(":")
        self.type_text("tl")
        self.send_keys("Return")
        self.wait_for_content("return to teams after development", ("Ferrari", "McLaren"))
        self.log("created a project and logged a dated update through the forms")

        # Phase 6: create a user-defined part type and unit, then review and
        # record an install. This verifies the register is reachable from Parts
        # and that lifecycle changes refresh derived fitment.
        self.type_text(":")
        self.type_text("view parts")
        self.send_keys("Return")
        self.wait_for_content("parts fitment view", ("Recorded fitment slots", "Press y for part types"))
        self.click_cell(4, 40)
        self.send_keys("y")
        self.wait_for_content("part type register", ("Part types:", "No part types yet"))
        self.send_keys("n")
        self.wait_for_content("part type form", ("Create part type", "Category", "Name"))
        self.type_text("Aero")
        self.send_keys("Tab")
        self.type_text("Front Wing")
        self.send_keys("Return")
        self.wait_for_content("created part type", ("Part types: 1", "Front Wing", "Aero"))
        if self.database_query("SELECT COUNT(*) FROM part_types;") != (1,):
            self.fail("part type form did not persist exactly one type")

        self.send_keys("Return")
        self.wait_for_content("part type detail", ("Part type #", "Front Wing", "Aero"))
        self.send_keys("n")
        self.wait_for_content("part unit form", ("Create part unit", "Type ID"))
        self.send_keys("Return")
        self.wait_for_content("part unit detail", ("Part unit #", "Front Wing", "Current fitment"))
        if self.database_query("SELECT COUNT(*) FROM part_units;") != (1,):
            self.fail("part unit form did not persist exactly one unit")

        self.send_keys("i")
        self.wait_for_content("install form", ("Install", "Unit ID", "Date"))
        self.send_keys("Tab")
        self.type_text("SF-26")
        self.send_keys("Tab")
        self.type_text("front")
        self.send_keys("Tab")
        self.type_text("2026-02-01")
        self.send_keys("Return")
        self.wait_for_content("install review", ("Review lifecycle action", "Install unit", "Confirm"))
        self.send_keys("Tab", "Return")
        self.wait_for_database(
            "lifecycle install row",
            lambda: self.database_query(
                "SELECT COUNT(*) FROM lifecycle_events WHERE action = 'install';"
            )
            == (1,),
        )
        self.send_keys("Escape", "Escape")
        self.wait_for_content("derived fitment row", ("Recorded fitment slots: 1", "SF-26", "front"))
        self.run_command("parts filter --position front")
        self.wait_for_content("command-filtered fitment", ("Position:front", "SF-26"))
        self.log("created a part register entry and recorded an install through its review form")

        self.run_command("event new --name 'Race weekend' --date 2026-02-15")
        self.run_command("event show 1")
        self.run_command("session new --label Race")
        self.run_command("session show 1")
        self.wait_for_content("command opens session", ("Race weekend", "Charles Leclerc", "no outcome record"))
        self.run_command("outcome enter 1 --laps 0")
        self.wait_for_database(
            "outcome command row",
            lambda: self.database_query("SELECT laps, finish_position FROM driver_outcomes;")
            == (0, None),
        )
        self.log("event, session and outcome commands recorded values without filling missing fields")
        self.run_command("season select 1")
        self.run_command("overview active")
        self.wait_for_content(
            "populated active-team overview",
            (
                "Active team: Ferrari",
                "People: 1 driver",
                "Seasons: 2026",
                "Money balance: EUR 800.00",
                "Development: 1 project",
                "Parts: 1 unit",
                "Events & Outcomes: 2026-02-15 Race weekend",
                "Recent activity",
            ),
        )
        self.send_keys("Home", "Down", "Down", "Return")
        self.wait_for_content(
            "keyboard overview link opens Money", ("Money: Ferrari", "Balance: EUR 800.00")
        )

        self.run_command("overview all")
        self.wait_for_content(
            "populated all-teams overview",
            (
                "Team comparison", "All teams (* active)", "* Ferrari", "McLaren", "Red Bull",
                "Balance: EUR 800.00", "Projects: 1  Events: 1",
                "Balance: No currency", "Projects: 0  Events: 0",
            ),
        )
        self.click_cell(7, 25)
        self.wait_for_content(
            "mouse overview link opens another team", ("Name: McLaren", "Team: Ferrari")
        )
        if self.database_query("SELECT active_team_id FROM app_settings WHERE id = 1;") != (1,):
            self.fail("opening another team from the all-teams overview changed the active team")
        self.log("overview summaries and comparison links preserved the active-team scope")
        self.run_command("tl")
        self.wait_for_content("return to teams after parts", ("Ferrari", "McLaren"))

        self.type_text(":")
        self.type_text("team switch Missing")
        self.send_keys("Return")
        self.wait_for_content("unknown team error", ("Team not found",))
        self.send_keys("Escape")
        if self.database_query(
            "SELECT t.name FROM app_settings s "
            "JOIN teams t ON t.id = s.active_team_id WHERE s.id = 1;"
        ) != ("Ferrari",):
            self.fail("a failed team switch changed the active team")
        self.log("failed team command left the active team unchanged")

        self.type_text(":")
        self.type_text("version")
        self.send_keys("Return")
        self.wait_for_content("version command", ("0.1.0", "Build:", "SQLite:", "Notcurses:"))
        self.send_keys("Escape")

        self.type_text(":")
        self.type_text("help")
        self.send_keys("Return")
        self.wait_for_content(
            "formatted command help", ("Command help", "Tab completes", "(tl)", "Up/Down scroll")
        )
        help_screen = self.visible_text()
        if "- team list (tl)" not in help_screen:
            self.fail("command help lost its explicit line breaks")
        self.send_keys("Escape")
        self.log("command help kept one command per line")

        self.type_text(":")
        self.type_text("team create")
        self.send_keys("Return")
        self.wait_for_content("incomplete command form", ("Create team",))
        self.send_keys("Escape")
        self.send_keys("n")
        self.type_text("Ferrari")
        self.send_keys("Return")
        self.wait_for_content("duplicate validation", ("already exists",))
        if self.database_query("SELECT COUNT(*) FROM teams;") != (3,):
            self.fail("duplicate team validation wrote a row")
        self.send_keys("Escape")
        self.log("duplicate team names keep the form open without writing")

        rows = self.terminal_rows()
        columns = self.terminal_columns()
        self.click_cell(rows - 1, columns - 3)
        self.wait_for_content("mouse command prompt", (":|   view",))
        self.send_keys("Escape")
        self.log("opened the command prompt from the status hint by mouse")

        self.send_keys("m")
        self.resize_and_check_redraw(("Database information",), wake_key="F10")
        self.send_keys("Escape", "Escape")
        self.send_keys("t")
        self.resize_and_check_redraw(("Switch active team",), wake_key="F10")
        self.send_keys("Escape")
        self.log("resize kept the open menu and team dialog usable")

        self.quit()
        self.check_exit_status()
        self.log("application exited with status 0")
        self.check_window_cleanup()
        self.log("xterm window was cleaned up")

        # Relaunch the same database and verify the selected team persists.
        self.start_xterm(geometry="120x24")
        self.wait_for_content("relaunch screen", ("Ferrari",))
        if "No teams have been added yet." in self.read_xterm_log():
            self.fail("relaunch incorrectly showed the first-run welcome screen")
        self.wait_for_database(
            "persisted active team after relaunch",
            lambda: self.database_query(
                "SELECT t.name FROM app_settings s "
                "JOIN teams t ON t.id = s.active_team_id WHERE s.id = 1;"
            )
            == ("Ferrari",),
        )
        self.log("relaunch shows the persisted active team")
        self.run_command("view money")
        self.wait_for_content(
            "reopened ledger",
            ("Money: Ferrari", "Balance: EUR 800.00", "Opening balance", "Test tyres", "Reversal", "Adjustment"),
        )
        self.run_command("money show 2")
        self.wait_for_content(
            "reopened original expense and its corrections",
            ("Entry ID: #2", "EUR -250.00", "Test tyres", "Reversal", "Adjustment"),
        )
        for correction_id, kind, amount in ((3, "Reversal", "250.00"), (4, "Adjustment", "-200.00")):
            self.run_command(f"money show {correction_id}")
            self.wait_for_content(
                f"reopened {kind.lower()} relationship",
                (f"Entry ID: #{correction_id}", kind, f"EUR {amount}", "Corrects entry #2"),
            )
        self.run_command("budget report")
        self.wait_for_content(
            "reopened budget report",
            ("Budget report: Ferrari", "2026-01-01..2026-01-31", "Tyres",
             "EUR 300.00", "EUR 200.00", "remaining EUR 100.00"),
        )
        self.log("reopened ledger preserved its balance, correction links, and budget variance")
        self.run_command("event show 1")
        self.run_command("session show 1")
        self.wait_for_content("persisted command outcome", ("Charles Leclerc", "laps:0"))
        self.quit()
        self.check_exit_status()
        self.check_window_cleanup()

        monochrome_term = "xterm-mono" if self.supports_terminal("xterm-mono") else "xterm-256color"
        self.start_xterm(term=monochrome_term, no_color=True)
        self.wait_for_content(
            "no-color team and selection cues", ("Overview", ">* Ferrari", "Team: Ferrari", ": commands"),
        )
        self.check_duplicate_team_validation()
        cancel_row, cancel_col = next(
            (row, line.index("[ Cancel ]") + 2)
            for row, line in enumerate(self.visible_text().splitlines()) if "[ Cancel ]" in line
        )
        self.click_cell(cancel_row, cancel_col)
        self.wait_for_content("mouse cancelled no-color form", (">* Ferrari",))
        self.quit_via_button()
        self.check_exit_status()
        self.check_window_cleanup()
        self.log(f"NO_COLOR=1 ({monochrome_term}) retained selection, focus, and error cues")

        self.start_xterm(geometry="40x10")
        self.wait_for_content("compact startup", ("Overview", "Teams", "Parts"))
        self.send_keys("n")
        self.wait_for_content("compact dialog", ("Create team", "Name:", "Notes", "[ Save ]"))
        compact_screen = self.visible_text()
        if compact_screen.count("Create team") != 1:
            self.fail("compact dialog rendered its title more than once")
        self.type_text("Draft")
        self.run(
            ["xdotool", "windowsize", "--usehints", self.window_id, "36", "9"],
            env=self.display_env,
        )
        self.send_keys("F10")
        self.wait_for_content("below-minimum resize notice", ("Terminal too small",))
        self.run(
            ["xdotool", "windowsize", "--usehints", self.window_id, "40", "10"],
            env=self.display_env,
        )
        self.send_keys("F10")
        self.wait_for_content(
            "draft after compact resize", ("Create team", "Name: Draft", "[ Save ]", "[ Cancel ]"),
        )
        self.send_keys("Escape")
        self.wait_for_content("compact dialog returns to Teams", ("Team: Ferrari", "McLaren"))
        if self.database_query("SELECT COUNT(*) FROM teams") != (3,):
            self.fail("resizing and cancelling the compact form created a team")
        self.log("the 40x10 form retained its draft after shrinking below the supported size")
        self.check_duplicate_team_validation()
        self.send_keys("Escape")
        if self.database_query("SELECT COUNT(*) FROM teams") != (3,):
            self.fail("reading and dismissing validation created a team")
        self.log("validation is readable at 80x24 and 40x10 without losing form values")

        entries_before = self.database_query("SELECT COUNT(*) FROM ledger_entries")
        self.run_command("money expense")
        self.wait_for_content("compact expense form", ("Record expense", "> Amount:"))
        for value, next_field in (("25", "Date"), ("2026-02-01", "Category"), ("Parts", "Description")):
            self.type_text(value)
            self.send_keys("Tab")
            self.wait_for_content(f"compact focus reaches {next_field}", (f"> {next_field}:",))
        self.type_text("Draft")
        self.send_keys("Return")
        self.wait_for_content("compact review controls", ("Review money entry", "[Cancel]", "[Confirm]"))
        self.click_cell(7, 22)
        self.wait_for_content("compact review cancelled by mouse", ("Cancelled",))
        if self.database_query("SELECT COUNT(*) FROM ledger_entries") != entries_before:
            self.fail("cancelling the compact expense review wrote a ledger entry")
        self.run_command("overview active")
        self.wait_for_content(
            "compact overview", ("Active team: Ferrari", "Money: EUR 800.00", "Enter open")
        )
        self.run_command("select 6")
        self.wait_for_content("compact overview scroll and truncation", ("Events: 2026-02-15", "\u2026"))
        self.click_cell(7, 22)
        self.wait_for_content("compact mouse summary link", ("Events | Team:", "Search: all"))
        self.run_command("overview active")
        self.run_command("select 7")
        self.wait_for_content("compact recent activity", ("Recent activity",))
        self.send_keys("Return")
        self.wait_for_content("compact activity opens History", ("History: active team",))

        self.run_command("overview all")
        self.wait_for_content("compact team comparison", ("Team comparison", "Balance: EUR 800.00"))
        self.send_keys("Down")
        self.wait_for_content(
            "compact comparison scrolls to the next team",
            ("> McLaren", "Balance: No currency", "Proj:0  Events:0"),
        )
        self.click_cell(5, 24)
        self.wait_for_content("compact comparison opens team detail", ("Name: McLaren",))

        self.click_cell(0, 22)
        self.wait_for_content("compact Settings menu", ("Database information",))
        self.send_keys("Return")
        self.wait_for_content("compact database schema", ("Database information", schema, "Path:"))
        path_width = 40 - 18 - 4  # terminal, minus the compact rail and dialog margins
        path = str(self.database_path)
        final_index = (len(path) - 1) // path_width
        final_chunk = path[final_index * path_width:]
        # Match an entire literal content row, rather than a substring of the
        # schema version or another path chunk.
        final_row = f"| {final_chunk.ljust(path_width)} |"
        if final_row in self.visible_text():
            self.fail("compact database information showed the end of the path before scrolling")
        self.send_keys(*(["Down"] * (final_index + 1)))
        self.wait_for_content("compact database path scroll", (final_row,))
        self.send_keys("Escape")
        self.log("compact 40x10 overview scrolling, mouse navigation, and database path scrolling passed")

        self.run_command("help keys")
        self.wait_for_content("compact shortcuts", ("Keyboard & mouse", "Navigate", "Up/Down"))
        self.send_keys("End")
        self.wait_for_content("compact shortcut help reaches the end", ("Quit", "main screen."))
        self.send_keys("Home")
        self.wait_for_content("compact shortcut help returns to the start", ("Navigate", "F10:"))
        self.send_keys("Escape")
        self.run_command("about")
        self.wait_for_content("compact About", ("About apl1", "Local Formula 1"))
        self.send_keys("End")
        self.wait_for_content("compact About reaches the end", ("missing facts.",))
        self.send_keys("Escape")
        self.run_command("version")
        self.wait_for_content("compact Version", ("Version information", "Application", "Build:"))
        self.send_keys("Next")
        self.wait_for_content("compact Version runtime details", ("Runtime libraries", "Notcurses:"))
        self.send_keys("Escape")
        self.log("compact utility dialogs show their headings and scroll to the final details")
        self.quit()
        self.check_exit_status()
        self.check_window_cleanup()
        self.log("compact 40x10 dialog rendered once and cancelled cleanly")

        self.check_database()
        self.log("isolated database was created, migrated, and retained team state")
        self.check_team_isolation()
        self.check_replacement_workflow()
        self.check_outcome_workflow()
        self.check_manual_restore()


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Run the apl1 TUI startup/resize/quit smoke test in xterm on Xvfb.",
    )
    parser.add_argument(
        "--app",
        type=Path,
        help="path to the apl1 executable (default: search common build directories)",
    )
    parser.add_argument(
        "--timeout",
        type=float,
        default=DEFAULT_TIMEOUT,
        help=f"per-step timeout in seconds (default: {DEFAULT_TIMEOUT:g})",
    )
    parser.add_argument(
        "--output",
        type=Path,
        help="write the harness log and raw terminal output to this file "
        "(default: temporary directory, kept on failure)",
    )
    parser.add_argument(
        "--keep",
        action="store_true",
        help="keep the temporary directory (database and logs) after success",
    )
    return parser.parse_args(argv)


def find_app(requested: Path | None) -> Path:
    if requested is not None:
        candidates = [requested]
    else:
        candidates = [Path(candidate) for candidate in APP_CANDIDATES]
    for candidate in candidates:
        resolved = candidate.expanduser().resolve()
        if resolved.is_file() and os.access(resolved, os.X_OK):
            return resolved
    searched = ", ".join(str(candidate) for candidate in candidates)
    raise SmokeFailure(
        f"could not find an executable apl1 binary (searched: {searched}); "
        "build the project first or pass --app"
    )


def check_dependencies() -> None:
    missing = [tool for tool in ("Xvfb", "xterm", "xdotool") if shutil.which(tool) is None]
    if missing:
        raise SmokeFailure(
            "missing terminal-smoke dependencies: "
            + ", ".join(missing)
            + " (install Xvfb, xterm, and xdotool, or run with the TUI smoke test disabled)"
        )


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    if args.timeout <= 0:
        print("smoke_tui.py: --timeout must be positive", file=sys.stderr)
        return 2

    smoke: Smoke | None = None
    failed = False
    try:
        check_dependencies()
        smoke = Smoke(args)
        smoke.app = find_app(args.app)
        smoke.log(f"app: {smoke.app}")
        smoke.log(f"timeout: {smoke.timeout:g}s")
        smoke.run_checks()
        return 0
    except SmokeFailure as error:
        failed = True
        if smoke is not None:
            smoke.log(f"FAILED: {error}")
        else:
            print(f"smoke_tui.py: FAILED: {error}", file=sys.stderr)
        return 1
    finally:
        if smoke is not None:
            smoke.stop_processes()
            output = smoke.write_output(failed=failed)
            if output is not None:
                print(f"[smoke] output: {output}", flush=True)
            if failed or args.keep:
                print(f"[smoke] temporary directory: {smoke.temp_dir}", flush=True)
            else:
                shutil.rmtree(smoke.temp_dir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
