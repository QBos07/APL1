# ARCH-05 — Record kinds and cross-feature links

**Status:** Implemented

**Target:** Before work items 5.5, 6.7, and 8.1

## Goal

Give audit/history rows a typed record identity so Phase 8 can open the affected
record, and decide how money, development, and parts records link to each other
without losing referential integrity.

## Work list

- [x] Add `apl_record_kind` with stable storage codes and display labels.
- [x] Use the registry when services append audit events.
- [x] Use the registry for History entity filters.
- [x] Add round-trip and unknown-code tests.
- [x] Add a `apl_record_ref` (`kind` + `id`) and a routing registry that maps a
      kind to a screen/open action.
- [x] Confirm the explicit nullable `transactions.project_id` relationship
      specified in [5.5](../phase-5/5.5-project-transaction-links.md); 5.5
      owns the implementation.
- [x] Confirm the explicit nullable lifecycle-event-to-transaction relationship
      in [6.7](../phase-6/6.7-replacement-cost-link.md) before its schema change;
      6.7 owns implementation. Do not introduce a generic polymorphic link table.
- [x] Register the project record kind in
      [5.1](../phase-5/5.1-project-schema-repository.md).
- [x] Register the update record kind in
      [5.3](../phase-5/5.3-development-update-schema-repository.md).
- [x] Register part-type, part-unit, and lifecycle-event record kinds in
      [6.1](../phase-6/6.1-part-type-schema-repository.md),
      [6.2](../phase-6/6.2-part-unit-schema-repository.md), and
      [6.3](../phase-6/6.3-lifecycle-schema.md) before their activity events.

## Acceptance checks

- [x] Audit events use stable record-kind codes instead of scattered literals.
- [x] Unknown/missing codes resolve to `APL_RECORD_NONE`.
- [x] Existing history filters and audit tests still pass.
- [x] Global History and `:history open` use the same record-kind routing.
       The shell controller tests cover supported kinds, missing targets,
       team scope, and the return to filtered history.
- [x] Project-linked transactions are counted once in ledger/project reports (5.5).
- [x] Replacement-linked transactions are counted once in ledger/parts reports (6.7).

## Boundaries

- The concrete Phase 5 project link is specified in 5.5. The Phase 6 replacement
  link uses the explicit nullable `transaction_id` foreign key confirmed in 6.7.
- Record kinds are append-only; do not renumber existing values.
