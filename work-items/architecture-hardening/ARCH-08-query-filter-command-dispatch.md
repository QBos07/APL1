# ARCH-08 — Query filters and command dispatch

**Status:** Implemented

**Target:** Before work items 8.3–8.14

## Goal

Prepare for section-level search, persisted list position, and complete command
parity with every user-visible window action without building a universal query
language.

## Work list

- [x] Give each tab its own list selection and scroll offset; existing
      per-section filters remain explicit.
- [x] Share inclusive date-range and literal substring predicates in
       `src/db/sqlite_util.h`. Use explicit team scope and deterministic order
       in each query; repositories return the result count alongside the rows.
- [x] Reuse the team/date and team/category indexes. Migration 27 adds
       `(team_id, season_id, event_date, id)` for event-season filters.
       Literal substring search runs within the scoped set; a B-tree text
       index would not accelerate that predicate.
- [x] Move command dispatch toward a handler table keyed by action id, with the
       registry as the source of truth for supported window actions.
- [x] Keep incomplete commands routed to prefilled forms using the shared form
       definitions from ARCH-07.
- [x] Inventory window actions in the [parity matrix](../../docs/window-command-parity.md),
       including ledger and budget commands and their dialog handoffs.
- [x] Check enabled menu entries and registered body routes with shared parity
       tests, plus persistence and audit tests for representative workflows.

## Acceptance checks

- [x] Returning from a detail view restores the filtered list position.
- [x] Active filters and result counts are visible.
- [x] Adding a command does not require editing multiple unrelated switch blocks.
- [x] Query behavior stays scoped to the active team unless all-teams is chosen.
- [x] Registered window actions and their dialog handoffs are discoverable
       through command help and completion.

## Boundaries

- Do not build a generic query language or user-defined filter DSL.
- No saved named views or cross-team reporting in this item.
