# Implementation work breakdown

This is a deliberately small-slice implementation plan for the product in [REQUIREMENTS.md](REQUIREMENTS.md). Items are ordered by dependency, not by how impressive they look in a demo. Finish and verify a slice before taking the next one. If one checkbox becomes too large, split it before implementation; do not bundle unrelated features into one change.

The early phases are decomposed into concrete tasks. Later ideas are intentionally kept as broader follow-up buckets until the core database and workflows have taught us what is actually needed.

## Working rules

- Each unchecked checkbox should be a focused change with a visible completion condition.
- Add unit tests with business rules and SQLite integration tests with repository behavior.
- Keep Notcurses out of domain/business-logic tests.
- Avoid adding UI actions that bypass the shared application/business operations.
- Do not create seeded teams, seasons, events, results, budgets, or other purported user data.
- Update this checklist only after implementation and verification, not when work merely starts.

## Phase 0 — Confirm the scaffold

Goal: know what builds today and clean up only the minimum needed to make small feature work straightforward.

- [x] **0.1 Verify the current configure/build/test commands.** [Work item](work-items/phase-0/0.1-baseline-build-test.md)
- [x] **0.2 Rename the test target and CTest test.** [Work item](work-items/phase-0/0.2-test-target-names.md)
- [x] **0.3 Confirm the initial source layout.** [Work item](work-items/phase-0/0.3-source-layout.md)
- [x] **0.4 Document the small-project code conventions.** [Work item](work-items/phase-0/0.4-code-conventions.md)

**Gate:** the existing placeholder app builds, and the test runner is easy to invoke by a documented command.

## Phase 1 — Application and database foundation

Goal: start and stop cleanly, open a local SQLite database, and evolve its schema safely.

- [x] **1.1 Add an application error type.** [Work item](work-items/phase-1/1.1-application-error-type.md)
- [x] **1.2 Add a SQLite connection lifecycle wrapper.** [Work item](work-items/phase-1/1.2-database-connection.md)
- [x] **1.3 Define and implement database-path resolution.** [Work item](work-items/phase-1/1.3-database-path.md)
- [x] **1.4 Enable and verify SQLite foreign keys.** [Work item](work-items/phase-1/1.4-foreign-keys.md)
- [x] **1.5 Add schema versioning and a migration runner.** [Work item](work-items/phase-1/1.5-migration-runner.md)
- [x] **1.6 Add the empty initial migration.** [Work item](work-items/phase-1/1.6-initial-migration.md)
- [x] **1.7 Prove migration failures roll back.** [Work item](work-items/phase-1/1.7-migration-rollback.md)
- [x] **1.8 Own the Notcurses initialize/stop lifecycle.** [Work item](work-items/phase-1/1.8-notcurses-lifecycle.md)
- [x] **1.9 Replace the placeholder with an empty TUI shell.** [Work item](work-items/phase-1/1.9-empty-tui-shell.md)
- [x] **1.10 Separate application lifecycle from interactive terminal input.** [Work item](work-items/phase-1/1.10-application-test-seam.md)

**Gate:** a new local database can be opened and migrated; the app handles startup/shutdown failures without crashing or creating fake records.

## Phase 1 follow-up — Foundation hardening

Phase 0 and Phase 1 are implemented, but the implementation review found reproducibility, build hygiene, and a few API gaps worth addressing before the feature code grows. These are new follow-ups, not changes to the completed Phase 0/1 records. Each has its own work file under [`work-items/foundation-hardening/`](work-items/foundation-hardening/).

### Recommended before or at Phase 2 start

- [x] **FH-01 Reproducible TUI smoke harness.** Replace the temporary pty responder with a checked-in script using tmux or a fuller terminal emulator. [Work item](work-items/foundation-hardening/FH-01-reproducible-tui-smoke.md)
- [x] **FH-03 Clean check script.** Automate fresh configure → build → CTest. [Work item](work-items/foundation-hardening/FH-03-clean-check-script.md)
- [x] **FH-04 CI.** Run formatting, static analysis, build/tests, and the TUI smoke test in GitHub Actions. [Work item](work-items/foundation-hardening/FH-04-continuous-integration.md)
- [x] **FH-05 Test-support target.** Remove integration-test headers from `apl_db`'s public include paths. [Work item](work-items/foundation-hardening/FH-05-test-support-library.md)
- [x] **FH-06 Temporary test directories.** Honor `TMPDIR` and clean nested test artifacts safely. [Work item](work-items/foundation-hardening/FH-06-test-temp-directories.md)
- [x] **2.0.1 TUI plane/resize decision.** Decide the screen layout and resize/re-render model before building Phase 2 screens. [Work item](work-items/phase-2/2.0.1-tui-layout-resize-decision.md)
- [x] **2.0.2 Mouse/focus decision.** Define mouse actions and their keyboard equivalents before implementing widgets. [Work item](work-items/phase-2/2.0.2-mouse-focus-decision.md)
- [x] **2.0.3 Repository ownership decision.** Define statement, connection, and transaction boundaries before team repository work. [Work item](work-items/phase-2/2.0.3-repository-ownership-decision.md)

### Useful hardening; can proceed alongside early Phase 2

- [x] **FH-02 Optional CTest TUI smoke.** Register the terminal smoke harness only behind an opt-in option. [Work item](work-items/foundation-hardening/FH-02-ctest-tui-smoke.md)
- [x] **FH-07 Sanitizer run.** Exercise the existing ASan/UBSan build options. [Work item](work-items/foundation-hardening/FH-07-sanitizer-test-run.md)
- [x] **FH-08 Formatting check.** Add `.clang-format` and a reproducible check. [Work item](work-items/foundation-hardening/FH-08-formatting-check.md)
- [x] **FH-09 Static-analysis baseline.** Run cppcheck or clang-tidy and triage findings. [Work item](work-items/foundation-hardening/FH-09-static-analysis-baseline.md)
- [x] **FH-10 Shared error-prefix helper.** Move migration error-context chaining into `src/core`. [Work item](work-items/foundation-hardening/FH-10-error-prefix-helper.md)
- [x] **FH-11 Distinct process exit codes.** Make failure categories machine-readable. [Work item](work-items/foundation-hardening/FH-11-process-exit-codes.md)
- [x] **FH-12 `--database` option.** Expose the existing configured database path from `main`. [Work item](work-items/foundation-hardening/FH-12-database-cli-option.md)

### Review findings already covered

- Error messages use a fixed 256-byte buffer, but truncation and NUL termination are explicitly documented and tested in 1.1; no size change is planned unless real usage shows the limit is inadequate.
- Path resolution tests the deterministic `_ex` function with injected XDG/HOME values. The environment-reading wrapper is documented as a thin `getenv` adapter; tests do not mutate process-global environment variables.
- Test binary policy is already documented in `CONTRIBUTING.md`: unit and SQLite integration tests share `apl1_tests`; terminal-independent TUI lifecycle tests use `apl1_tui_tests`.

## Phase 2 — Shared TUI shell and team workspaces

Goal: establish the navigation pattern and implement team creation and switching end to end.

Complete the 2.0.1 and 2.0.2 interaction decisions before implementing 2.1–2.4. Complete 2.0.3 before the team schema/repository work (2.5/2.6).

- [x] **2.0.1 Decide the TUI plane and resize model.** [Work item](work-items/phase-2/2.0.1-tui-layout-resize-decision.md)
- [x] **2.0.2 Decide the mouse and focus interaction model.** [Work item](work-items/phase-2/2.0.2-mouse-focus-decision.md)
- [x] **2.0.3 Define repository, statement, and transaction ownership.** [Work item](work-items/phase-2/2.0.3-repository-ownership-decision.md)

- [x] **2.1 Add the main navigation model.** [Work item](work-items/phase-2/2.1-navigation-model.md)
- [x] **2.2 Draw the shared screen frame.** [Work item](work-items/phase-2/2.2-shared-screen-frame.md)
- [x] **2.3 Add one reusable list/table interaction.** [Work item](work-items/phase-2/2.3-list-table-interaction.md)
- [x] **2.4 Add reusable confirmation and error dialogs.** [Work item](work-items/phase-2/2.4-confirmation-error-dialogs.md)
- [x] **2.5 Add the team table migration.** [Work item](work-items/phase-2/2.5-team-schema.md)
- [x] **2.6 Add team repository create/list/get operations.** [Work item](work-items/phase-2/2.6-team-repository-read-create.md)
- [x] **2.7 Add team use-case validation.** [Work item](work-items/phase-2/2.7-team-create-validation.md)
- [x] **2.9 Add persisted active-team setting.** Implement this before 2.8 so archiving the current team has a defined fallback. [Work item](work-items/phase-2/2.9-active-team-setting.md)
- [x] **2.8 Add team rename and archive operations.** Preserve IDs and history; depends on the active-team behavior in 2.9. [Work item](work-items/phase-2/2.8-team-rename-archive.md)
- [x] **2.10 Build the team list/switcher screen.** [Work item](work-items/phase-2/2.10-team-switcher-screen.md)
- [x] **2.11 Build the create-team form.** [Work item](work-items/phase-2/2.11-create-team-form.md)
- [x] **2.12 Build the team detail/edit screen.** [Work item](work-items/phase-2/2.12-team-detail-edit.md)
- [x] **2.13 Build the empty-database welcome flow.** [Work item](work-items/phase-2/2.13-empty-database-welcome.md)
- [x] **2.14 Add a team-isolation integration test.** [Work item](work-items/phase-2/2.14-team-isolation-test.md)
- [x] **2.15 Add a database code-coverage baseline.** After 2.5/2.6 land, use gcov to identify untested database paths without setting an arbitrary threshold. [Work item](work-items/phase-2/2.15-db-coverage-baseline.md)

**Gate:** the user can create two teams, switch between them, quit, relaunch, and see the selected team and separate data still present.

### Phase 2 verification (2026-11-24)

This record verifies the first implemented Phase 2 shell and team workflows. The
shell's header/body/actions/status layout was a completed baseline, but it is not
the final visual target. The selected window-bar/vertical-tabs/status-bar design
and command-line interactions are tracked separately below.

- `ctest --test-dir cmake-build-debug --output-on-failure`: 2/2 CTest tests pass
  (`apl1_unit_tests` 116/116 Criterion tests, `apl1_tui_tests` 25/25).
- `python3 scripts/smoke_tui.py --app cmake-build-debug/apl1`: passed the full
  gate flow — welcome, create Ferrari and McLaren, switch active team to Ferrari,
  quit with status 0, relaunch the same database, and verify Ferrari is still
  active. It also checks schema version 3 and the two persisted team rows.
- `./scripts/check.sh`, `./scripts/check-format.sh`, and
  `./scripts/check-static.sh` pass.
- `scripts/coverage.sh` records a 74.91% `src/db` line-coverage baseline in
  [2.15](work-items/phase-2/2.15-db-coverage-baseline.md); no threshold is enforced.

## Phase 2 follow-up — Modern TUI shell and ex-style commands

Goal: replace the first implemented screen arrangement with the product owner's
selected modern-TUI layout, while preserving the working team/data behavior and
the completed Phase 2 verification record above.

The target is a top **window/menu bar** with dropdowns, a left **vertical tab rail**,
a **main body** for the active view, and a bottom **status bar**. The active-team
switcher lives at the bottom of the tab rail and the team identity is repeated in
the status bar. Forms/selections use interactive dialogs. An ex-style `:` command
line supports both navigation shortcuts and structured actions: incomplete
commands open prefilled dialogs; complete valid commands execute the shared action.

- [x] **2.16 Redesign layout geometry.** [Work item](work-items/phase-2/2.16-redesign-layout-geometry.md)
- [x] **2.17 Add the window-bar dropdown menu model.** [Work item](work-items/phase-2/2.17-window-menu-model.md)
- [x] **2.18 Render and operate the window-bar dropdowns.** [Work item](work-items/phase-2/2.18-window-menu-rendering.md)
- [x] **2.19 Add the vertical view-tab rail.** [Work item](work-items/phase-2/2.19-vertical-view-tabs.md)
- [x] **2.20 Anchor the team switcher at the bottom of the tab rail.** [Work item](work-items/phase-2/2.20-team-switcher-rail.md)
- [x] **2.21 Implement the persistent status bar.** [Work item](work-items/phase-2/2.21-status-bar.md)
- [x] **2.22 Add a consistent color theme.** [Work item](work-items/phase-2/2.22-color-theme.md)
- [x] **2.23 Extend dialogs to support interactive forms.** [Work item](work-items/phase-2/2.23-interactive-form-dialogs.md)
- [x] **2.24 Move team create/edit/switch flows into dialogs.** [Work item](work-items/phase-2/2.24-team-flows-as-dialogs.md)
- [x] **2.25 Add the ex-style command line surface.** [Work item](work-items/phase-2/2.25-ex-command-line-ui.md)
- [x] **2.26 Add the command parser and registry.** [Work item](work-items/phase-2/2.26-command-parser-registry.md)
- [x] **2.27 Implement navigation and team command actions.** [Work item](work-items/phase-2/2.27-core-command-actions.md)
- [x] **2.28 Verify the redesigned shell and Phase 2 interaction parity.** [Work item](work-items/phase-2/2.28-redesign-smoke-and-parity.md)

**Redesign gate:** all primary views are reachable from vertical tabs; window-bar
menus open and operate; active team is switchable from the rail/status context;
dialogs work with keyboard and mouse; colors have a non-color fallback; and complete
versus incomplete ex commands behave as documented without bypassing business logic.

## Phase 3 — Shared records, people, and audit groundwork

Goal: add manually maintained people/season/car references and a user-inspectable, traceable history of team changes. Do not generate seasons, drivers, memberships, or cars.

- [x] **3.1 Add user-created season/period records.** [Work item](work-items/phase-3/3.1-season-records.md)
- [x] **3.2 Add driver profile records.** [Work item](work-items/phase-3/3.2-driver-profiles.md)
- [x] **3.3 Add dated team-driver membership records.** [Work item](work-items/phase-3/3.3-team-driver-membership.md)
- [x] **3.4 Add user-created car/chassis records.** [Work item](work-items/phase-3/3.4-car-records.md)
- [x] **3.5 Add the audit/activity schema and repository.** [Work item](work-items/phase-3/3.5-audit-schema-repository.md)
- [x] **3.6 Record team create/rename/archive activity.** [Work item](work-items/phase-3/3.6-team-audit-events.md)
- [x] **3.7 Define and record before/after values for team changes.** [Work item](work-items/phase-3/3.7-team-audit-change-policy.md)
- [x] **3.8 Build People views for drivers and team membership.** [Work item](work-items/phase-3/3.8-people-views.md)
- [x] **3.9 Build season/period views.** [Work item](work-items/phase-3/3.9-season-views.md)
- [x] **3.10 Build car/chassis reference views.** [Work item](work-items/phase-3/3.10-car-views.md)
- [x] **3.11 Add a team-scoped activity history view.** [Work item](work-items/phase-3/3.11-team-activity-history-view.md)
- [x] **3.12 Add commands for Phase 3 reference records.** [Work item](work-items/phase-3/3.12-reference-commands.md)

**Gate:** users can create and manage their own seasons, drivers, memberships, and cars; historical relationships remain intact; team changes are transactionally recorded and visible in History; and menus/dialogs/commands use the same operations.


### Phase 3 verification (2026-11-24)

- `ctest --test-dir cmake-build-debug --output-on-failure`: 2/2 CTest tests pass
  (`apl1_unit_tests` 178 Criterion tests, `apl1_tui_tests` 98 Criterion tests).
- New unit/integration coverage includes reference normalization and date rules,
  season/driver/membership/car repositories, service validation and team scope,
  append-only activity persistence and filters, team audit create/rename/
  archive/rollback behavior, and reference/membership audit events. Switching the
  active team is intentionally not recorded as team activity.
- Activity history records team create/rename/archive plus season,
  car, driver, and membership create/update/archive/end events. Teamless shared
  driver events are visible in active-team history while remaining explicitly
  attributed as shared identity events.
- `python3 scripts/smoke_tui.py --app cmake-build-debug/apl1` passes the full
  Phase 2 flow plus a user-entered driver and membership, a season, a car,
  the team-scoped History view, and command routes, then verifies schema version
  8 and the persisted rows.
- `./scripts/check-format.sh` and `./scripts/check-static.sh` pass.


## Architecture hardening — cross-phase prerequisites

These work items support multiple product phases and are tracked separately from the feature numbering. Checked items are implemented; remaining items are sequenced at their first dependent phase. See the [architecture-hardening roadmap](work-items/architecture-hardening/ARCH-00-roadmap-driven-architecture.md).

- [x] **ARCH-01 Shared write-use-case transaction plumbing.** Required for atomic audited writes in 4.5–4.6 and 5.2/5.4. [Work item](work-items/architecture-hardening/ARCH-01-shared-use-case-transaction.md)
- [x] **ARCH-02 Shared array-growth and overflow checks.** Required for new repository list operations, including 4.3. [Work item](work-items/architecture-hardening/ARCH-02-database-growth-overflow.md)
- [x] **ARCH-03 Structured field validation.** Required for money validation in 4.4 and reusable by later feature forms. [Work item](work-items/architecture-hardening/ARCH-03-structured-field-validation.md)
- [x] **ARCH-04 Shared record metadata.** Required before the Phase 5 project schema in 5.1. [Work item](work-items/architecture-hardening/ARCH-04-record-metadata-composition.md)
- [x] **ARCH-05 Record kinds and cross-feature links.** Register project/update record kinds before audited writes (5.2/5.4); confirm explicit transaction-to-project and part-to-transaction links before 5.5/6.7; finish record-opening routes by 8.1. [Work item](work-items/architecture-hardening/ARCH-05-record-kinds-and-links.md)
- [x] **ARCH-06 Money and ledger model.** Settled before Phase 4 money schema and corrections. [Work item](work-items/architecture-hardening/ARCH-06-money-and-ledger-model.md)
- [x] **ARCH-07 TUI shell decomposition.** Feature screens use dedicated screen modules rather than growing `shell.c` (4.8 onward, including 5.6–5.8). [Work item](work-items/architecture-hardening/ARCH-07-tui-shell-decomposition.md)
- [x] **ARCH-08 Query filters and command dispatch.** Shared filter predicates, scoped query indexes, and registry-backed window commands support 8.3–8.14. [Work item](work-items/architecture-hardening/ARCH-08-query-filter-command-dispatch.md)
- [x] **ARCH-09 Testing, operations, and CI.** Extend scenario fixtures as Phases 5–7 land; finish operational-failure coverage before Phase 10 hardening (10.3–10.6). [Work item](work-items/architecture-hardening/ARCH-09-testing-operations-ci.md)

**Sequencing rule:** An architecture item is a gate only at its documented target. ARCH-09’s remaining operational checks gate the listed Phase 10 review tasks.

## Phase 4 — Money ledger and budgets

Goal: deliver a trustworthy, testable money-management loop before adding dependent cost links.

- [x] **4.1 Choose the v1 amount/currency representation.** Document precision, display rules, and the one-currency-per-team or explicit-conversion policy before schema work. [Work item](work-items/phase-4/4.1-money-and-currency-policy.md)
- [x] **4.2 Add transaction/category schema.** Support user-entered income, expense, and opening-balance entries with dates, category, description, and team scope. [Work item](work-items/phase-4/4.2-ledger-schema.md)
- [x] **4.3 Add transaction repository create/list/get.** Use parameterized SQL and test values, ordering, filters, and team isolation. [Work item](work-items/phase-4/4.3-ledger-repository.md)
- [x] **4.4 Add amount and required-field validation.** Test zero, negative, precision, blank, and boundary cases according to the chosen money rules. [Work item](work-items/phase-4/4.4-ledger-validation.md)
- [x] **4.5 Add opening-balance use case.** Represent it as an explicit ledger entry; do not expose a separately editable balance field. [Work item](work-items/phase-4/4.5-opening-balance-use-case.md)
- [x] **4.6 Add income and expense use cases.** Save the transaction and audit activity atomically; do not block recording an actual expense merely because it exceeds a budget. [Work item](work-items/phase-4/4.6-income-expense-use-cases.md)
- [x] **4.7 Add balance and period/category totals.** Derive values from ledger entries and test empty ledgers, filters, and corrections. [Work item](work-items/phase-4/4.7-ledger-totals.md)
- [x] **4.8 Add transaction list and detail screens.** Show amount/date/category/description, current filters, and related history. [Work item](work-items/phase-4/4.8-transaction-list-detail.md)
- [x] **4.9 Add guided income, expense, and opening-balance forms.** Review team/currency and entered details before save. [Work item](work-items/phase-4/4.9-ledger-entry-forms.md)
- [x] **4.10 Add a traceable transaction-correction workflow.** Prefer reversal/adjustment entries; test that prior balance history remains explainable. [Work item](work-items/phase-4/4.10-transaction-corrections.md)
- [x] **4.11 Add budget-plan schema and repository.** Store user-entered period/category limits separately from actual transactions. [Work item](work-items/phase-4/4.11-budget-schema-repository.md)
- [x] **4.12 Add budget-plan validation and save use case.** Keep plan edits auditable and test category/period scope. [Work item](work-items/phase-4/4.12-budget-plan-use-case.md)
- [x] **4.13 Add budget-versus-actual report calculations.** Show plan, actual, and variance with filters and an overspend warning; never count a plan as actual spending. [Work item](work-items/phase-4/4.13-budget-report-calculations.md)
- [x] **4.14 Add budget list/edit forms and report screen.** Make no-plan and no-actual states explicit. [Work item](work-items/phase-4/4.14-budget-ui.md)

**Gate:** a user can enter an opening balance, post income/expenses, correct a posted amount traceably, and compare actuals with a manually entered budget.

## Phase 5 — Development records

Goal: record work and relate it to money and cars/parts without fabricating progress or performance.

- [x] **5.1 Add development-project schema and repository.** Support user-entered title, optional category/description/dates, status, notes, team, and optional season/car links. [Work item](work-items/phase-5/5.1-project-schema-repository.md)
- [x] **5.2 Add project create/edit/archive use cases.** Validate references and preserve audit history. [Work item](work-items/phase-5/5.2-project-use-cases.md)
- [x] **5.3 Add dated development-update schema and repository.** Each update has a date, summary, optional status change, and notes. [Work item](work-items/phase-5/5.3-development-update-schema-repository.md)
- [x] **5.4 Add project update use case.** Save update and audit history atomically; do not calculate a progress percentage. [Work item](work-items/phase-5/5.4-project-update-use-case.md)
- [x] **5.5 Link actual money transactions to a project.** Ensure reports count a linked expense once, not once in each feature. [Work item](work-items/phase-5/5.5-project-transaction-links.md)
- [x] **5.6 Add project list and filters.** Filter by status, season, and category where available. [Work item](work-items/phase-5/5.6-project-list-filters.md)
- [x] **5.7 Add project detail/timeline view.** Show entered project details, dated updates, and linked ledger transactions. [Work item](work-items/phase-5/5.7-project-detail-timeline.md)
- [x] **5.8 Add project create/update forms and command handoff.** Both entry points use the same use cases. [Work item](work-items/phase-5/5.8-project-forms-handoff.md)

**Gate:** users can create a project, log successive updates, link recorded costs, and review the timeline without simulated progress.

## Phase 6 — Parts and replacement history

Goal: track component identity and lifecycle changes without inferring inventory or reliability.

- [x] **6.1 Add part-type schema, repository, and core use cases.** Category/name are user-entered; serial number is not mandatory. [Work item](work-items/phase-6/6.1-part-type-schema-repository.md)
- [x] **6.2 Add individual part/unit schema, repository, and core use cases.** Link to a type and team; allow optional serial/part number and notes. [Work item](work-items/phase-6/6.2-part-unit-schema-repository.md)
- [x] **6.3 Add fitment/lifecycle-event schema.** Record install/remove/replace/repair/dispose events with user-entered date and optional car, position, event, reason, usage, and notes. [Work item](work-items/phase-6/6.3-lifecycle-schema.md)
- [x] **6.4 Add lifecycle repository queries.** Read current fitment and chronological history without overwriting old entries. [Work item](work-items/phase-6/6.4-lifecycle-repository.md)
- [x] **6.5 Add install/remove/repair/dispose use cases.** Validate references and save history atomically; test invalid transitions and rollback. [Work item](work-items/phase-6/6.5-lifecycle-use-cases.md)
- [x] **6.6 Add replacement use case.** Link old-unit removal and new-unit installation in one transaction; verify a failure leaves the old fitment unchanged. [Work item](work-items/phase-6/6.6-replacement-use-case.md)
- [x] **6.7 Link a replacement cost to one ledger transaction.** Display the relationship without double-counting costs. [Work item](work-items/phase-6/6.7-replacement-cost-link.md)
- [x] **6.8 Add current-fitment table and part-unit detail view.** Distinguish unknown/unrecorded fitment from “no part fitted.” [Work item](work-items/phase-6/6.8-fitment-and-unit-views.md)
- [x] **6.9 Add replacement workflow form.** Review car/position, old/new unit, date, and optional links before atomic save. [Work item](work-items/phase-6/6.9-replacement-form.md)
- [x] **6.10 Add parts-history filters.** Search part number/type and filter by car, date, and action. [Work item](work-items/phase-6/6.10-parts-history-filters.md)
- [x] **6.11 Add part register management screens and forms.** Create/select/edit/archive types and individual units without inferring inventory. [Work item](work-items/phase-6/6.11-part-register-views-forms.md)
- [x] **6.12 Add install/remove/repair/dispose forms.** Provide the non-replacement lifecycle workflows with explicit review and cancellation. [Work item](work-items/phase-6/6.12-lifecycle-forms.md)

**Gate:** users can maintain part types and individual units, record each supported lifecycle action, and perform an atomic replacement that changes derived current fitment while preserving old/new history and linking an actual ledger cost without double-counting.

## Phase 7 — Events and manually entered outcomes

Goal: let the user organize events and record, correct, and review driver outcomes; no simulation.

- [x] **7.1 Add user-created event schema and repository.** Store entered name/date plus optional season, location, and notes. [Work item](work-items/phase-7/7.1-event-schema-repository.md)
- [x] **7.2 Add user-created session schema and repository.** Support a session label without generating a race weekend. [Work item](work-items/phase-7/7.2-session-schema-repository.md)
- [x] **7.3 Add event/session create and edit use cases.** Validate team/season references and preserve history. [Work item](work-items/phase-7/7.3-event-session-use-cases.md)
- [x] **7.4 Decide and document the initial result-field set.** Keep optional fields optional; do not implement configurable custom fields until a concrete need is established. [Work item](work-items/phase-7/7.4-result-field-set.md)
- [x] **7.5 Add driver-outcome schema and repository.** Store only entered values and stable links to driver, event, and session. [Work item](work-items/phase-7/7.5-driver-outcome-schema-repository.md)
- [x] **7.6 Add outcome validation and save use case.** Handle duplicate driver/session entries explicitly and preserve missing values as missing. [Work item](work-items/phase-7/7.6-outcome-validation-save-use-case.md)
- [x] **7.7 Add batch outcome-entry operation.** Validate all rows and save all-or-none; test rollback on one invalid row. [Work item](work-items/phase-7/7.7-batch-outcome-entry.md)
- [x] **7.8 Add outcome correction history.** Show old/new values and audit corrections. [Work item](work-items/phase-7/7.8-outcome-correction-history.md)
- [x] **7.9 Add event/session detail and outcome table.** Clearly show which drivers have records and which have no recorded outcome. [Work item](work-items/phase-7/7.9-event-session-detail-outcomes.md)
- [x] **7.10 Add event and quick outcome-entry forms.** Support single-driver editing and multi-driver entry without requiring every result field. [Work item](work-items/phase-7/7.10-event-outcome-forms.md)
- [x] **7.11 Add recorded-value summaries.** Aggregate only fields with defined semantics; label filters and omit/identify missing data instead of treating it as zero. [Work item](work-items/phase-7/7.11-recorded-value-summaries.md)

**Gate:** users can enter an event and its outcomes manually, correct an outcome, and inspect honest summaries without generated schedules/results or an implicit points system.

## Phase 8 — Search, history, and feature command routes

Goal: make stored information quick to retrieve and make the command line a complete alternative to operating the windows directly. Every user-visible action offered by a window/menu—including navigation, list/detail, search/filter, create/edit/archive, correction, linking, and reports where applicable—must have a command equivalent. A command missing required values opens the same prefilled dialog; a complete command uses the same use case as the window action.

- [x] **8.1 Add a global history/activity list.** Filter by team, record type, and date; open the affected record. [Work item](work-items/phase-8/8.1-global-history-activity-list.md)
- [x] **8.2 Add before/after details for audited edits.** Begin with team and money records and expand only when feature-specific audit needs are clear. [Work item](work-items/phase-8/8.2-audited-edit-details.md)
- [x] **8.3 Add section-level text search for teams and people.** Preserve filters on return from detail. [Work item](work-items/phase-8/8.3-team-people-search.md)
- [x] **8.4 Add money filters and search.** Support date/period, category, type, and description. [Work item](work-items/phase-8/8.4-money-filters-search.md)
- [x] **8.5 Add development/parts/event filters.** Add per-section fields incrementally rather than building a universal query language. [Work item](work-items/phase-8/8.5-development-parts-event-filters.md)
- [x] **8.6 Inventory every window action and define the command-parity matrix.** Include existing Teams/People/reference commands and all Phase 4–7 windows; identify every missing or partial route before implementing the gaps. [Work item](work-items/phase-8/8.6-window-command-parity-inventory.md)
- [x] **8.7 Complete team, people, and reference commands.** Close Phase 2/3 gaps for every action available from those windows, including list/show/create/edit/archive and membership/season/car actions where supported. [Work item](work-items/phase-8/8.7-team-people-reference-commands.md)
- [x] **8.8 Add complete ledger and budget commands.** Cover transaction list/detail, opening balance, income, expense, correction/reversal, filters, budget plan create/edit/list, and report actions. [Work item](work-items/phase-8/8.8-ledger-budget-commands.md)
- [x] **8.9 Add complete development commands.** Cover project list/detail/create/edit/archive, dated update entry, and available filters/actions. [Work item](work-items/phase-8/8.9-development-commands.md)
- [x] **8.10 Add complete parts commands.** Cover part type/unit actions and every lifecycle operation, history/detail, filters, and linked transaction selection where supported by the Parts window. [Work item](work-items/phase-8/8.10-parts-commands.md)
- [x] **8.11 Add complete event and outcome commands.** Cover event/session actions, outcome list/detail/entry/batch/correction, and supported filters without inventing missing values. [Work item](work-items/phase-8/8.11-events-outcomes-commands.md)
- [x] **8.12 Add overview, history, and utility-window commands.** Cover available overview scopes, history filters/detail/open actions, and Settings/Help/About actions. [Work item](work-items/phase-8/8.12-overview-history-utility-commands.md)
- [x] **8.13 Complete command help, usage, and completion.** Generate discoverability from the registry for every implemented action, option, alias, and dialog handoff. [Work item](work-items/phase-8/8.13-command-help-completion.md)
- [x] **8.14 Verify window-command parity.** Exercise menu and body routes through both entry points and verify representative persisted workflows, errors, ambiguity, confirmations, and team scope. [Work item](work-items/phase-8/8.14-full-command-parity-verification.md)

The [window–command parity matrix](docs/window-command-parity.md) lists the
routes, shared behavior, and verification suites.

**Gate:** the parity matrix has no uncovered user-visible window actions. Every window action has a discoverable command equivalent; incomplete commands hand off to the matching dialog, complete commands use the same use case, and automated parity tests prove equivalent validation, confirmation, team scope, audit behavior, and persisted results. Low-level pointer movement/focus and terminal resizing are interaction mechanics, not separate domain commands.

## Phase 9 — Overview views and UI cleanup

Goal: replace overview placeholders with useful views and make menus and
application/database information accurate and discoverable.

- [x] **9.1 Add active-team overview shell.** Replace the placeholder screen with a titled view that identifies the active team and handles the no-active-team state. [Work item](work-items/phase-9/9.1-active-team-overview-shell.md)
- [x] **9.2 Add people and season overview rows.** Show small counts/active season from existing services and link to People/Seasons; test empty states. [Work item](work-items/phase-9/9.2-people-season-overview.md)
- [x] **9.3 Add money overview row.** Show the existing ledger balance (and currency) for the active team, with a route to Money and a clear no-data state. [Work item](work-items/phase-9/9.3-money-overview.md)
- [x] **9.4 Add development/parts overview rows.** Show compact active-team project/part summaries only where existing queries support them; link to their views. [Work item](work-items/phase-9/9.4-development-parts-overview.md)
- [x] **9.5 Add events overview row.** Show the next/recent event summary if available, otherwise a clear empty state; link to Events. [Work item](work-items/phase-9/9.5-events-overview.md)
- [x] **9.6 Add all-teams overview shell.** Replace the placeholder with a scoped list of teams and links to team-specific views; verify it does not change active-team scope. [Work item](work-items/phase-9/9.6-all-teams-overview.md)
- [x] **9.7 Show the configured database path.** Resolve the same path used at launch and display it in Database information, including truncation/scroll behavior. [Work item](work-items/phase-9/9.7-database-path-information.md)
- [x] **9.8 Show database schema status.** Display the current schema/migration version or a clear unavailable/error result; do not imply backup/restore support. [Work item](work-items/phase-9/9.8-database-schema-status.md)
- [x] **9.9 Remove dead-end menu entries.** Remove or disable the unavailable Season overview and Preferences options unless their functionality is implemented; remove the corresponding placeholder handlers. [Work item](work-items/phase-9/9.9-remove-dead-end-menu-items.md)
- [x] **9.10 Verify menu routes and version.** Check each remaining menu action, including About, Version, and Database information, and fix any route that does not reach its named view. [Work item](work-items/phase-9/9.10-menu-route-verification.md)
- [x] **9.11 Normalize overview empty states and labels.** Make terminology and no-data messaging consistent across the overview rows. [Work item](work-items/phase-9/9.11-overview-labels-empty-states.md)
- [x] **9.12 Test overview layout and scope.** Cover empty/populated records, team isolation, summary navigation, keyboard/mouse use, and narrow terminal sizes. [Work item](work-items/phase-9/9.12-overview-layout-scope-tests.md)

**Gate:** both overview actions display truthful, useful data with explicit scope; menu entries do not lead to dead ends; version and actual database information are accessible and accurate.

**Verification:** CTest passes with Clang 21 and GCC 15. The TUI tests cover
both overview scopes, missing versus unavailable data, every summary link and
menu route, scope preservation, and database metadata errors. The xterm smoke
test exercises keyboard and mouse navigation and verifies overview clipping and
database-path scrolling at 40×10.

## Phase 10 — MVP review and stability

Goal: verify the integrated product against the requirements before expanding scope.

- [x] **10.1 Review first-run and empty states.** Walk through a new database and ensure every empty view offers an appropriate next action without creating data. [Work item](work-items/phase-10/10.1-first-run-empty-state-review.md)
- [x] **10.2 Test end-to-end team isolation.** Verify team A's money, parts, and events never appear in team B's default views. [Work item](work-items/phase-10/10.2-team-isolation-workflow.md)
- [x] **10.3 Test end-to-end money workflow.** Opening balance → expense → correction → budget report, including persistence after reopen. [Work item](work-items/phase-10/10.3-money-workflow.md)
- [x] **10.4 Test development/parts workflow.** Log a project update and part replacement with linked transaction and inspect their history. [Work item](work-items/phase-10/10.4-development-parts-workflow.md)
- [x] **10.5 Test event/outcome workflow.** Create event/session/outcomes, correct one, and inspect missing-data behavior. [Work item](work-items/phase-10/10.5-event-outcome-workflow.md)
- [x] **10.6 Review database error handling.** Exercise locked/unwritable/corrupt or migration-failure cases where practical; show actionable messages and avoid partial writes. [Work item](work-items/phase-10/10.6-database-error-handling.md)
- [x] **10.7 Review terminal usability.** Test keyboard-only, mouse use, small terminal sizes, resize, and no-color operation. [Work item](work-items/phase-10/10.7-terminal-usability-review.md)
- [x] **10.8 Document database location and backup/restore guidance.** Do not claim backup support until it is tested. [Work item](work-items/phase-10/10.8-database-guidance.md)
- [x] **10.9 Recheck MVP acceptance criteria.** Review every criterion in `REQUIREMENTS.md`; record gaps as new small tasks rather than silently widening the release. [Work item](work-items/phase-10/10.9-mvp-acceptance-review.md)

**Gate:** the MVP acceptance criteria pass, user data survives restart, and failures do not silently corrupt or partially apply a record.

**Result:** Review complete; MVP gate not met. The [acceptance review](work-items/phase-10/10.9-mvp-acceptance-review.md) records evidence and the remaining gaps in criteria 2 and 7:

- [ ] [10.F1 Scope driver membership history to the selected team](work-items/phase-10/10.F1-scope-driver-membership-history.md).
- [ ] [10.F2 Show recent activity on the active-team overview](work-items/phase-10/10.F2-add-overview-recent-activity.md).
- [ ] [10.F3 Search the activity timeline](work-items/phase-10/10.F3-search-the-activity-timeline.md).

Terminal usability follow-up: [10.F4 Keep full validation errors readable in narrow terminals](work-items/phase-10/10.F4-show-complete-validation-errors.md).

## Later, deliberately not decomposed yet

Only split these into implementation-sized tasks after the MVP reveals a user need:

- CSV export/import, saved views, and richer reporting.
- User-configurable categories, custom result fields, scoring rules, or multiple currencies.
- More detailed contracts/personnel, stock/inventory movements, and attachments.
- Database backup automation, portability, and migration support for releases.
- Advanced filtering, cross-team reports, and additional Notcurses refinements.

These are not implicit commitments for v1. When one becomes relevant, define its user workflow and acceptance criteria first, then split it into small slices with tests.


### Phase 2 follow-up verification (2026-11-24)

- `./scripts/check.sh`, `./scripts/check-format.sh`, and
  `./scripts/check-static.sh` pass.
- `ctest --test-dir cmake-build-debug --output-on-failure`: 2/2 tests pass
  (`apl1_tests` 116/116, `apl1_tui_tests` 77/77).
- `python3 scripts/smoke_tui.py --app cmake-build-debug/apl1`: passes the
  redesigned menu/tab/status/dialog/command flow, resize-with-open-modal
  checks, persistence, and a limited-color (`xterm-mono`) launch.
- All 2.16-2.28 follow-up items are complete; the redesign gate is met.

### Phase 4 verification (2026-11-25)

- `./scripts/check.sh` and `./scripts/check-static.sh` pass.
- Unit/integration coverage includes ledger/budget schema and repositories,
  signed-entry validation, opening/income/expense use cases, derived totals,
  reversal/adjustment corrections, budget-plan auditing, planned-versus-actual
  calculations, team isolation, and currency-change protection.
- The TUI exposes the Money tab, Records-menu routes, currency selection,
  guided entry/correction forms with review, filters, transaction detail, and
  the budget report. The interactive smoke flow passes through currency,
  opening balance, expense, budget comparison, and correction persistence.
