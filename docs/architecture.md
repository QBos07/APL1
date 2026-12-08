# Architecture and layers

apl1 is a local, single-process C23 terminal application. Notcurses presents
user-maintained Formula 1 team records; SQLite is the persistent source of
truth. There is no server, network data feed, or simulation engine. Reports
derive information from saved records rather than generating missing facts.

This document describes the implemented structure. Product intent is in
[REQUIREMENTS.md](../REQUIREMENTS.md); code conventions and verification commands
are in [CONTRIBUTING.md](../CONTRIBUTING.md).

## Layer map

| Area / CMake target | Responsibility | Representative entry points |
| --- | --- | --- |
| `src/main.c` / `apl1` | Process composition, startup order, cleanup, stderr reporting | `main` |
| `src/tui/` / `apl_tui` | Presentation, input, navigation, dialogs, commands, screen state | `shell.c`, `frame.c`, `screen_*.c` |
| `src/app/` / `apl_app` | Application lifecycle and use cases; transaction, audit, and cross-record coordination | `app.c`, `*_service.c`, `use_case.c` |
| `src/domain/` / `apl_domain` | Domain values and pure normalization, validation, and calculations | `team.c`, `reference.c`, `money.c`, `ledger.c`, `part.c`, `project.c`, `record.c` |
| `src/db/` / `apl_db` | SQLite connection, path selection, schema upgrades, SQL, and repositories | `connection.c`, `migrations.c`, `*_repository.c` |
| `src/core/` / `apl_core` | Shared errors, text utilities, and small dependency-free helpers | `error.h`, `text.h`, `util.h` |

These are static libraries, not independently deployed components. The
application layer calls concrete repositories; there is no repository interface
or dependency-injection framework between `app` and `db`.

### Build dependencies

The following are the direct project dependencies declared in
[`CMakeLists.txt`](../CMakeLists.txt), not a claim that every source file includes
every lower layer:

```text
apl1       -> apl_app, apl_tui, Notcurses
apl_tui    -> apl_core, apl_app, Notcurses (private)
apl_app    -> apl_core, apl_domain, apl_db
apl_db     -> apl_core, apl_domain, SQLite
apl_domain -> apl_core
apl_core   -> C standard library only
```

In the normal request flow, presentation calls application services, services
apply domain rules and coordinate repositories, and repositories execute SQL.
`core` is shared infrastructure, not an orchestration layer. `domain` has no
SQLite or Notcurses dependency; `db` never draws or handles terminal input;
`app` does not initialize or render Notcurses.

The CMake dependencies expose lower-layer headers transitively, so these
boundaries also depend on code review rather than strict header isolation.
There are existing presentation-to-persistence exceptions:
`shell.c` reads database path/schema metadata for Settings, and `screen_events.c`
reads existing outcomes and a season directly through repositories. TUI code
also uses repository list-release functions. These do not execute SQL in the
TUI, but mean the current implementation is not a strict service-only boundary.
New business operations should go through application services.

## Startup and shutdown

[`src/main.c`](../src/main.c) is the composition root:

1. Parse options through `app/args.c`. Help and usage errors do not require a
   terminal or open a database.
2. Start the Notcurses lifecycle with `apl_tui_start`. A terminal failure must
   happen before any database file is created.
3. Call `apl_app_start`, which resolves the database path, creates parent
   directories for an environment-derived default, opens the connection, and
   applies migrations. An explicit `--database` path must already have a usable
   parent directory.
4. Run `apl_tui_shell_run` with the initialized TUI and application.
5. Stop the application/database and then the TUI. Startup failures clean up
   resources already acquired; process failures are reported on stderr and
   mapped by `app/exit_code.c`.

`apl_app` owns the database connection. It does not own the terminal lifecycle;
`main` coordinates the two. The path precedence and public exit codes are
documented in the [README](../README.md#command-line-options).

## Presentation layer

The TUI separates terminal resources from models that can be tested headlessly:

- `lifecycle.c` starts/stops Notcurses; `input.c` adapts terminal input.
- `layout.c` computes geometry without a terminal context. `frame.c` owns child
  planes and drawing helpers; screens borrow regions for a draw.
- `navigation.c`, `focus.c`, `list.c`, `menu.c`, `dialog.c`, `status.c`, and
  `command_line.c` model navigation, focus, scrolling, menus, forms, messages,
  and command history.
- `command.c` and `command_routes.def` define command parsing/routes.
  `action.c` maps supported parsed requests to typed intents without persistence.
- `shell.c`, `shell_commands.c`, `shell_dialogs.c`, and `shell_common.c`
  coordinate input dispatch, dialogs, data refresh, and application calls.
  `shell_internal.h` holds their shared private state and declarations.
- `screen_*.c` group feature-specific presentation and handlers: Overview,
  Teams, People, reference records, Money, Development, Parts, Events, and
  History. `record_route.c` maps record identities to presentation destinations.
- `theme.c` and `text.c` provide semantic styles and UTF-8-safe presentation
  helpers. Focus/status must remain understandable without color.

Keyboard shortcuts, mouse actions, menus, and commands converge on shared
handlers/use cases rather than separate business implementations. Not every
command is handled by the typed-action mapper; the shell also dispatches
feature-specific commands. The [window/command parity document](window-command-parity.md)
records the supported routes.

## Application and domain layers

Application services accept application state and user-supplied values, invoke
domain normalization/validation, check related records and team scope, call
repositories, and return values or errors to presentation. Cross-record rules
that require saved state belong here rather than in a terminal form.

The service groups follow the product areas:

- Teams and references: `team_service`, `driver_service`, `membership_service`,
  `season_service`, and `car_service`.
- Finances: `ledger_service` and `budget_service`.
- Development and parts: `project_service`, `part_type_service`,
  `part_unit_service`, and `lifecycle_service`.
- Events/results: `event_service` and `outcome_service`, with `event_detail`
  and `outcome_summary` assembling read models.
- History: `activity_service`, with shared audit construction in `audit.c`.

Domain modules supply reusable types and pure rules, including text/date
validation, money parsing/calculation, record kinds, and project/part values.
They do not load records, manage transactions, or drive UI workflows.

### Example: creating a team

`apl_team_service_create` in `app/team_service.c` illustrates a complete write:

```text
menu/dialog or command handler
  -> apl_team_service_create
     -> normalize name and notes using domain/team
     -> begin transaction
     -> create team through team_repository
     -> set active team through settings_repository
     -> append activity event and field changes through activity_repository
     -> commit (or roll back on failure)
  -> presentation refreshes its lists/context or displays the error
```

The team, active selection, and audit record therefore commit together. The
transaction is owned by the use case, not by an individual repository method.
`app/use_case.c` provides common begin/commit/rollback and error-context helpers.

## Persistence and data integrity

Only production code in `src/db/` executes SQL. Repositories borrow the
application-owned connection and own/finalize their prepared statements locally.
They bind user values rather than constructing SQL from user input. A repository
operation may use multiple statements, but does not own a multi-operation
business transaction.

`connection.c` enables and verifies foreign keys, configures a five-second busy
timeout, and requests WAL journaling with `synchronous = NORMAL`.
`transaction.c` provides explicit transaction primitives used by services.
Database constraints complement service checks for relationships, uniqueness,
team isolation, and protected history.

`migrations_list.c` contains the ordered schema changes; `migrations.c` validates
the list, tracks applied versions in `apl_schema_migrations`, rejects a schema
newer than the executable understands, and applies each migration with its
version record in a transaction. A failed migration rolls itself back, not
earlier successfully applied migrations. Existing migration history is retained
when adding upgrades.

Team scope is not always a stored `team_id`: some records inherit ownership
through mandatory parents and expose it through read-only scoped views. Drivers
are shared identities with dated team memberships. See
[database-layout.md](database-layout.md) for ownership paths and integrity rules.
Financial corrections, outcome corrections, and activity history preserve
traceability rather than silently replacing historical facts.

## Ownership and errors across layers

- Public APIs use project-prefixed functions and caller-owned structs. Fallible
  operations return `apl_status`; optional `apl_error` outputs carry a bounded
  message and, where relevant, a form-field identity.
- SQLite and Notcurses failures are translated at their respective boundaries.
  Services add use-case context/field annotations; presentation chooses how to
  display the failure. There is no global last-error variable.
- Repositories can return allocated lists. Callers must follow the header's
  ownership contract and use the matching release function; do not retain
  borrowed pointers past their documented lifetime.
- Shell state owns its loaded presentation data; the frame owns terminal planes.
  Neither screens nor repositories take ownership of the application's database.

## Tests and extension points

| Location / target | Boundary exercised |
| --- | --- |
| `tests/unit/` / `apl1_tests` | Pure domain/core rules and argument/exit-code behavior; no terminal or database |
| `tests/integration/` / `apl1_tests` | SQLite repositories, migrations, service transactions, audit, isolation, lifecycle, and CLI behavior |
| `tests/tui/` / `apl1_tui_tests` | Headless presentation models, routing, controllers, command parity, and lifecycle behavior |
| `tests/support/` / `apl_test_support` | Shared fixtures/scenarios; test-only dependency |
| `scripts/smoke_tui.py` / optional `apl1_tui_smoke` | Real executable and interactive terminal workflows using Xvfb/xterm |

For a new feature, add pure rules/types to `domain`, persistence and any new
migration to `db`, and a service-owned use case to `app`. Then connect screens,
menus, and commands to that use case in `tui`. Add unit, integration, and routing
tests at the affected boundaries, and list new source files explicitly in
`CMakeLists.txt`. Keep SQL out of presentation and business rules out of drawing
code. Build/toolchain helpers live in `cmake/`, developer checks in `scripts/`,
CI in `.github/workflows/`, and planning/acceptance history in `work-items/`.
