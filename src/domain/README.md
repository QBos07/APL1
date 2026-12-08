# src/domain/

Business rules and domain types: pure validation, normalization, and calculations.
Independent of SQLite and Notcurses. Application use cases live in `src/app`;
menus and commands share those services and the domain rules they invoke.

See [Architecture and layers](../../docs/architecture.md) for layer boundaries.

Team identity normalization/validation lives in `team.{h,c}`. Shared reference
rules for seasons/periods, drivers, memberships, cars, and audit values live in
`reference.{h,c}` (trimming, length limits, and real ISO date/range validation).
Tests for this code live in `tests/unit` and run without a terminal or database.
