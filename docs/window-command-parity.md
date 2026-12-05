# Window–command parity

The routes below are the acceptance inventory for Phase 8. `ID` is a stable
record ID; where a route also accepts a name, ambiguous names require a choice
or an explicit ID. A selected-row route must stay within the scope displayed
by its list and must never substitute a different row for a missing ID.

Each command named in a row is a test case. For navigation and filters, compare
the screen, selection, scope, and results with the listed window action. For
forms, test prefill and cancellation, then fill/submit through both entry
points and compare the stored result and audit trail. For review or
confirmation, test both acceptance and dismissal. Existing commands still
need verification; being registered does not mean a row passes.

Use `:help` for the command list, `:help <family>` for the actions in a
family, and `:help <command>` for its options. Tab completes names, aliases,
and options. Quoted values may contain spaces; `--option=` clears an
optional field. For example, `:money expense --description "Spare tyres"`
opens the prefilled expense form. Including the amount, date, and category
goes directly to the normal money review. It still waits for confirmation.

| Work item | Window action | Command route | Scope and shared behavior |
| --- | --- | --- | --- |
| 8.12 | Tab selection, next/previous view, back from detail | `view`, `view next`, `view previous`, `back` | Main navigation; preserve list state and record return links. |
| 8.12 | Select a row without opening it | `select [row]` | One-based row number in the current list, including linked costs, fitment and correction history. |
| 8.12 | Overview menu: Active team overview, Compare teams | `overview active`, `overview all` | Active-team summaries and cross-team comparison of balances, projects, and events. Opening a team from the comparison preserves the active team. |
| 9, 10.F2 | Overview links: People, Seasons, Money, Development, Parts, Events, Recent activity, team details | `driver list`, `season list`, `money list`, `view development`, `view parts`, `view events`, `history list`, `team show <id>` | Use the same destination views. Recent activity opens active-team History. Include archived teams in the Teams directory before targeting an archived team by command. |
| 8.12 | Settings menu: database information | `settings database`, `view settings` | Same read-only diagnostics for the open file, connection, and installed versus supported schema. |
| 8.12 | Help menu: keyboard/mouse and command help | `help keys`, `help [command]` | Same shortcut reference and command registry help. |
| 8.12 | About menu: About and Version | `about`, `version` | Same getting-started information and build and runtime details. |
| 8.12 | Window-bar Quit button | `quit` | Same quit behavior. |
| 8.7 | Teams list, open team, switch via picker or explicit target | `team list`, `team show [ID]`, `team switch [name-or-ID]` | Team directory; switching may require a choice and changes active scope only after acceptance. |
| 8.7 | Search and clear, include archived teams | `team search`, `team clear`, `team archived` | Team directory; retains archive setting when clearing search. |
| 8.7 | New team, edit/rename, archive | `team create`, `team edit [ID]`, `team archive [ID]` | Team service; last active team cannot be archived; archive confirms. |
| 8.7 | Team detail shortcuts to People, Money, Seasons and Cars | `driver list`, `money list`, `season list`, `car list` | These windows use active team, independent of the team detail selected. |
| 8.7 | People list and driver detail, search and clear, archive visibility, all-team directory | `driver list`, `driver show`, `driver search`, `driver clear`, `driver archived`, `driver scope` | Active team by default; explicit directory-wide reads. |
| 8.7 | Driver create, edit and archive | `driver new`, `driver edit [ID]`, `driver archive [ID]` | Driver profile service; archive confirms. |
| 8.7 | Membership history, add, end | `driver show`, `membership add`, `membership end` | Driver detail displays membership history; add/end operate on the active team's periods. |
| 8.7 | Season list/detail, archive visibility, select | `season list`, `season show [ID]`, `season archived`, `season select` | Season service; active-team season context. |
| 8.7 | Season create, edit, archive | `season new`, `season edit [ID]`, `season archive [ID]` | Season service; archive confirms. |
| 8.7 | Car list/detail and archive visibility | `car list`, `car show`, `car archived` | Car service; active-team cars. |
| 8.7 | Car create, edit, archive | `car new`, `car edit [ID]`, `car archive [ID]` | Car service; archive confirms. |
| 8.8 | Ledger list, transaction detail, next/previous transaction | `money list`, `money show [ID]`, `money next`, `money previous` | Active-team ledger; includes immutable audit and linked entry information. |
| 8.8 | Currency setup, opening balance, income, expense | `money currency`, `money opening`, `money income`, `money expense` | Ledger/team services; posting shows review and currency; a budget warning does not block entry. |
| 8.8 | Correct, reverse, replace a transaction | `money correct [ID]` | Same form and review; blank replacement amount requests reversal; original record remains readable. |
| 8.8 | Date preset, kind cycle, category, description and date range, clear | `money period`, `money kind`, `money category`, `money filter`, `money clear` | Active-team ledger; filters affect rows and derived totals as in the window. |
| 8.8 | Budget report/list and row detail | `budget list`, `budget report`, `budget show [ID]` | Same planned-versus-actual calculation; no record when there is only an actual. |
| 8.8 | Create/set/edit/archive budget plan | `budget new`, `budget edit [ID]`, `budget archive [ID]` | Budget service; save and archive use the same review/confirmation. |
| 8.8 | Budget date preset, category, clear, archive visibility | `budget period`, `budget filter`, `budget clear`, `budget archived` | Active team and selected project if opened from Development. |
| 8.9 | Projects list, detail/timeline, status/season/category/search, clear, archive visibility | `project list`, `project show`, `project filter`, `project clear`, `project archived` | Active-team projects; preserve filtered list position on return. |
| 8.9 | Create, edit, archive, log a dated update | `project new`, `project edit`, `project archive`, `project log` | Project service; archive confirms; updates use recorded values only. |
| 8.9 | Linked cost detail, record expense against project, project budget report | `project open-cost`, `project expense`, `project budgets` | Current project; use same linked ledger entry or open same posting flow; derive actual costs from ledger. |
| 8.10 | Current fitment report and open fitted unit | `parts fitment`, `parts show-fitment` | Active team; keep unknown fitment distinct from a recorded empty position. |
| 8.10 | Part type list/detail and archived visibility | `part-type list`, `part-type show [ID]`, `part-type archived` | Active-team part type register. |
| 8.10 | Create/edit/archive part type, create unit of type | `part-type new`, `part-type edit [ID]`, `part-type archive [ID]`, `part-type new-unit` | Part service; same prefilled type for a new unit; archive confirms. |
| 8.10 | Unit list/detail and history, archive visibility, fitment/history filters and clear | `part-unit list`, `part-unit show [ID]`, `part-unit archived`, `parts filter`, `parts clear` | Active team; filter action/car/position/date/search/type in the applicable view. |
| 8.10 | Unit create/edit/archive, open linked ledger transaction | `part-unit new`, `part-unit edit [ID]`, `part-unit archive [ID]`, `part-unit open-cost` | Part service and existing ledger link; archive confirms. |
| 8.10 | Install/remove/replace/repair/dispose | `part-unit install`, `part-unit remove`, `part-unit replace`, `part-unit repair`, `part-unit dispose` | Lifecycle service; replace is atomic and may link a single existing ledger entry. |
| 8.11 | Events list/detail, name/location search, season and date filters, clear | `event list`, `event show [ID]`, `event filter`, `event clear` | Active team; event detail lists its sessions. |
| 8.11 | Create/edit event, create/edit session | `event new`, `event edit [ID]`, `session new`, `session edit [ID]` | Event service; session operations require a parent event. No archive control exists in these windows. |
| 8.11 | Open session/outcomes; entry/correction or correction history | `session list`, `session show [ID]`, `outcome list`, `outcome enter [driver-ID]`, `outcome history [driver-ID]` | Current event/session; use explicit roster driver; show prior/proposed values on correction. |
| 8.11 | Stage rows, review/edit, save or cancel a batch | `outcome batch`, `outcome enter [driver-ID]`, `outcome review`, `outcome revise`, `outcome save`, `outcome cancel` | Current session, staged rows only; save entire batch atomically. |
| 8.11 | Recorded-value summary and before/after correction display | `outcome summary`, `outcome toggle-values` | Summary uses the same filters and omits missing values. |
| 8.12 | History list, team scope, record kind, action, dates and clear | `history list`, `history scope`, `history entity`, `history action`, `history period`, `history dates`, `history clear` | Active team by default; explicit all-team reads; read-only. |
| 10.F3 | History text search (`/` or click the Search row) | `history search [--text value]` | Literal, ASCII-case-insensitive search of visible activity summaries. Leave the form blank or use `--text=` to clear only the search. |
| 8.12 | History activity detail and affected record | `history show [ID]`, `history open [ID]` | Existing record-route registry; report unrouteable records; return to the same filtered history. |

Pointer movement, focus changes, resizing, scrolling and cursor movement are
interaction mechanics. Form editing, choice selection and confirmation remain
available on the same dialogs reached through either entry point.

## Verification

- `tests/tui/test_tui_command.c` checks the entire registry, aliases, contextual
  help and option completion.
- `tests/tui/test_tui_command_parity.c` checks every enabled menu entry and
  exercises the window routes in `src/tui/command_routes.def` against their
  keyboard handlers. It compares navigation, selected rows, shared forms,
  and confirmation state. The same suite verifies complete and incomplete
  write workflows, including ledger and budget audit parity, team isolation,
  linked costs, and outcome corrections and batches.
- `scripts/smoke_tui.py` drives the real terminal UI, including ledger, project,
  parts and event commands, and reopens its database to verify persistence.
