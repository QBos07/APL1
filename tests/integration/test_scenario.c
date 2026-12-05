#include <string.h>

#include <criterion/criterion.h>

#include "app/activity_service.h"
#include "app/budget_service.h"
#include "app/ledger_service.h"
#include "scenario.h"

Test(scenario_fixture, builds_team_ledger_and_budget_graph)
{
    apl_error error;
    apl_error_init(&error);
    apl_test_scenario scenario = {};
    cr_assert_eq(apl_test_scenario_start(&scenario, &error), APL_OK, "scenario start failed: %s",
                 apl_error_message(&error));
    cr_assert_gt(scenario.team_id, 0);

    apl_ledger_totals totals = {};
    cr_assert_eq(
        apl_ledger_service_totals(&scenario.app, scenario.team_id, "", "", "", &totals, &error),
        APL_OK);
    cr_assert_eq(totals.balance.minor_units, 115000);
    cr_assert_eq(totals.income.minor_units, 25000);
    cr_assert_eq(totals.expense.minor_units, -10000);

    apl_budget_report_row *rows = nullptr;
    size_t count = 0;
    cr_assert_eq(apl_budget_service_report(&scenario.app, scenario.team_id, "", "", "Tyres", &rows,
                                           &count, &error),
                 APL_OK);
    cr_assert_eq(count, 1);
    cr_assert(rows[0].has_plan);
    cr_assert(rows[0].has_actual);
    cr_assert_eq(rows[0].planned.minor_units, 20000);
    cr_assert_eq(rows[0].actual.minor_units, 10000);
    apl_budget_service_free_report(rows);

    cr_assert_eq(apl_test_scenario_close(&scenario, &error), APL_OK);
}

Test(scenario_fixture, blocked_ledger_writes_leave_money_and_history_unchanged)
{
    apl_error error;
    apl_error_init(&error);
    apl_test_scenario scenario = {};
    cr_assert_eq(apl_test_scenario_start(&scenario, &error), APL_OK);
    sqlite3 *const handle = apl_db_handle(&scenario.app.db);
    /* The production timeout is covered separately; this test holds the lock
     * for the whole attempt, so waiting would not change the result. */
    cr_assert_eq(sqlite3_busy_timeout(handle, 0), SQLITE_OK);

    const apl_activity_filter filter = {.team_id = scenario.team_id};
    apl_activity_event *events = nullptr;
    size_t before = 0;
    cr_assert_eq(apl_activity_service_list(&scenario.app, &filter, &events, &before, &error),
                 APL_OK);
    apl_activity_service_free_events(events);

    apl_db_connection writer = {};
    cr_assert_eq(apl_db_open(&writer, scenario.path, &error), APL_OK);
    cr_assert_eq(
        sqlite3_exec(apl_db_handle(&writer), "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr),
        SQLITE_OK);
    apl_ledger_entry entry = {};
    cr_assert_eq(apl_ledger_service_post_expense(&scenario.app, scenario.team_id, "5.00",
                                                 "2026-01-07", "Tyres", "Blocked", &entry, &error),
                 APL_ERR_DB_QUERY);
    cr_assert_not_null(strstr(apl_error_message(&error), "Close other programs"));
    apl_db_close(&writer);

    cr_assert_eq(sqlite3_exec(handle, "PRAGMA query_only = ON;", nullptr, nullptr, nullptr),
                 SQLITE_OK);
    cr_assert_eq(apl_ledger_service_post_expense(&scenario.app, scenario.team_id, "5.00",
                                                 "2026-01-07", "Tyres", "Blocked", &entry, &error),
                 APL_ERR_DB_QUERY);
    cr_assert_not_null(
        strstr(apl_error_message(&error), "database and its directory are writable"));
    cr_assert_eq(sqlite3_exec(handle, "PRAGMA query_only = OFF;", nullptr, nullptr, nullptr),
                 SQLITE_OK);

    apl_ledger_totals totals = {};
    cr_assert_eq(
        apl_ledger_service_totals(&scenario.app, scenario.team_id, "", "", "", &totals, &error),
        APL_OK);
    cr_assert_eq(totals.entry_count, 3);
    cr_assert_eq(totals.balance.minor_units, 115000);
    size_t after = 0;
    cr_assert_eq(apl_activity_service_list(&scenario.app, &filter, &events, &after, &error),
                 APL_OK);
    cr_assert_eq(after, before);
    apl_activity_service_free_events(events);

    cr_assert_eq(apl_ledger_service_post_expense(&scenario.app, scenario.team_id, "5.00",
                                                 "2026-01-07", "Tyres", "Retry", &entry, &error),
                 APL_OK);
    cr_assert_eq(apl_test_scenario_close(&scenario, &error), APL_OK);
}
