#include <criterion/criterion.h>

#include "db_fixture.h"
#include "tui/shell_internal.h"

static void init_shell(shell_state *const state, apl_app *const app, const apl_team team)
{
    *state = (shell_state){.app = app,
                           .active_team = team,
                           .active_status = APL_ACTIVE_TEAM_ACTIVE,
                           .section = APL_TUI_SECTION_TEAMS,
                           .screen = SHELL_SCREEN_TEAM_LIST,
                           .any_teams = true};
    apl_tui_list_init(&state->list, 8);
    apl_tui_list_init(&state->tabs, 8);
    apl_tui_focus_init(&state->focus);
}

static void free_shell(shell_state *const state)
{
    free_reference_lists(state);
    apl_team_service_free_list(state->teams);
}

static void accept_dialog(shell_state *const state)
{
    if (state->dialog.kind == APL_TUI_DIALOG_CONFIRM) {
        state->dialog.focus = 1;
    } else if (state->dialog.kind == APL_TUI_DIALOG_FORM) {
        state->dialog.focus = state->dialog.field_count;
    }
    const ncinput enter = {.id = NCKEY_ENTER};
    handle_dialog_input(state, &enter);
}

static void cancel_dialog(shell_state *const state)
{
    const ncinput escape = {.id = NCKEY_ESC};
    handle_dialog_input(state, &escape);
}

static void enter_fields(shell_state *const state, const char *const *const fields,
                         const unsigned count)
{
    cr_assert_eq(state->dialog.kind, APL_TUI_DIALOG_FORM);
    cr_assert(state->dialog.field_count >= count);
    for (unsigned index = 0; index < count; ++index) {
        apl_tui_dialog_set_field_value(&state->dialog, index, fields[index]);
    }
    accept_dialog(state);
}

static void post_entry(shell_state *const state, const bool command, const uint32_t key,
                       const char *const line, const char *const amount, const char *const date,
                       const char *const category, const char *const description)
{
    if (command) {
        execute_shell_command(state, line);
    } else {
        handle_body_input(state, key);
        const char *const values[] = {amount, date, category, description};
        enter_fields(state, values, APL_COUNT_OF(values));
    }
    cr_assert_eq(state->dialog_context, SHELL_DIALOG_CONTEXT_MONEY_REVIEW, "%s; status: %s", line,
                 state->status.message);
    cr_assert_not_null(strstr(state->dialog.message, state->active_team.name));
    cr_assert_not_null(strstr(state->dialog.message, "Currency: EUR"));
    accept_dialog(state);
    cr_assert_eq(state->screen, SHELL_SCREEN_MONEY_DETAIL);
    handle_body_input(state, NCKEY_ESC);
}

static void ledger_workflow(shell_state *const state, const bool command)
{
    set_section(state, APL_TUI_SECTION_MONEY);
    post_entry(state, command, 'o',
               "money opening --amount -10.00 --date 2026-01-01 --category Start "
               "--description Opening",
               "-10.00", "2026-01-01", "Start", "Opening");
    post_entry(state, command, 'i',
               "money income --amount 100 --date 2026-01-02 --category Sponsorship "
               "--description Income",
               "100", "2026-01-02", "Sponsorship", "Income");
    post_entry(state, command, 'x',
               "money expense --amount 60 --date 2026-01-03 --category Tyres "
               "--description Expense",
               "60", "2026-01-03", "Tyres", "Expense");
    cr_assert_eq(state->entry_count, 3);
    const int64_t expense = state->entries[0].id;
    cr_assert_eq(state->entries[0].kind, APL_LEDGER_KIND_EXPENSE);

    if (command) {
        char line[160];
        (void)snprintf(line, sizeof(line), "money correct %lld --amount 40 --reason Exchange",
                       (long long)expense);
        execute_shell_command(state, line);
    } else {
        apl_tui_list_home(&state->list);
        handle_body_input(state, NCKEY_ENTER);
        handle_body_input(state, 'c');
        const char *const values[] = {"40", "2026-01-03", "Tyres", "Exchange"};
        enter_fields(state, values, APL_COUNT_OF(values));
    }
    cr_assert_eq(state->dialog_context, SHELL_DIALOG_CONTEXT_MONEY_CORRECT_REVIEW);
    accept_dialog(state);
    handle_body_input(state, NCKEY_ESC);

    if (command) {
        execute_shell_command(state, "budget new --start 2026-01-01 --end 2026-01-31 "
                                     "--category Tyres --amount 50");
    } else {
        handle_body_input(state, 'b');
        handle_body_input(state, 'n');
        const char *const values[] = {"2026-01-01", "2026-01-31", "Tyres", "50"};
        enter_fields(state, values, APL_COUNT_OF(values));
    }
    cr_assert_eq(state->dialog_context, SHELL_DIALOG_CONTEXT_BUDGET_REVIEW);
    accept_dialog(state);
    cr_assert_eq(state->screen, SHELL_SCREEN_BUDGET_LIST);
}

Test(tui_command_parity, paired_ledger_workflows_match_and_preserve_review)
{
    apl_test_db db = {};
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_db_open(&db, &error), APL_OK);
    apl_app app = {.db = db.connection};
    apl_team window_team = {}, command_team = {};
    cr_assert_eq(apl_team_service_create(&app, "Window team", "", &window_team, &error), APL_OK);
    cr_assert_eq(apl_team_service_create(&app, "Command team", "", &command_team, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_currency(&app, window_team.id, "EUR", &window_team, &error),
                 APL_OK);
    cr_assert_eq(apl_team_service_set_currency(&app, command_team.id, "EUR", &command_team, &error),
                 APL_OK);
    shell_state window, command;
    init_shell(&window, &app, window_team);
    init_shell(&command, &app, command_team);
    ledger_workflow(&window, false);
    ledger_workflow(&command, true);
    cr_assert_eq(window.budget_row_count, command.budget_row_count);
    cr_assert_gt(command.budget_row_count, 0);
    for (size_t index = 0; index < window.budget_row_count; ++index) {
        const apl_budget_report_row *const expected = &window.budget_rows[index];
        const apl_budget_report_row *const actual = &command.budget_rows[index];
        cr_assert_str_eq(expected->category, actual->category);
        cr_assert_eq(expected->planned.minor_units, actual->planned.minor_units);
        cr_assert_eq(expected->actual.minor_units, actual->actual.minor_units);
    }
    apl_ledger_totals expected = {}, actual = {};
    cr_assert_eq(apl_ledger_service_totals(&app, window_team.id, "", "", "", &expected, &error),
                 APL_OK);
    cr_assert_eq(apl_ledger_service_totals(&app, command_team.id, "", "", "", &actual, &error),
                 APL_OK);
    cr_assert_eq(expected.balance.minor_units, actual.balance.minor_units);
    cr_assert_eq(actual.balance.minor_units, 5000);

    execute_shell_command(&command, "money expense --date 2026-04-05 --description Cancel");
    cr_assert_eq(command.dialog_context, SHELL_DIALOG_CONTEXT_MONEY_ENTRY);
    cr_assert_str_eq(command.dialog.fields[1].value, "2026-04-05");
    cancel_dialog(&command);
    execute_shell_command(&command, "money expense --amount 0.001 --date 2026-04-05 "
                                    "--category Bad --description Invalid");
    cr_assert_eq(command.dialog_context, SHELL_DIALOG_CONTEXT_MONEY_REVIEW);
    accept_dialog(&command);
    cr_assert(apl_tui_dialog_active(&command.dialog));
    cancel_dialog(&command);
    execute_shell_command(&command, "money show 1");
    cr_assert_eq(command.screen, SHELL_SCREEN_MONEY_LIST);
    cr_assert_not_null(strstr(command.status.message, "scope"));
    cr_assert_eq(command.entry_count, 5);
    free_shell(&command);
    free_shell(&window);
    cr_assert_eq(apl_test_db_close(&db, &error), APL_OK);
}

Test(tui_command_parity, linked_part_replacement_requires_confirmation_and_uses_one_expense)
{
    apl_test_db db = {};
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_db_open(&db, &error), APL_OK);
    apl_app app = {.db = db.connection};
    apl_team team = {};
    cr_assert_eq(apl_team_service_create(&app, "Team", "", &team, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_currency(&app, team.id, "EUR", &team, &error), APL_OK);
    shell_state state;
    init_shell(&state, &app, team);

    execute_shell_command(&state, "car new --label Chassis");
    execute_shell_command(&state, "project new --title Aero --category Body");
    execute_shell_command(&state, "project edit Aero --description 'Front wing revisions'");
    cr_assert_str_eq(state.project_detail.description, "Front wing revisions");
    execute_shell_command(&state, "project filter --search revisions --category body");
    cr_assert_eq(state.project_count, 1);
    execute_shell_command(&state, "project expense 1 --amount 25 --date 2026-02-03 "
                                  "--category Aero --description 'Spare wing'");
    cr_assert_eq(state.dialog_context, SHELL_DIALOG_CONTEXT_MONEY_REVIEW);
    accept_dialog(&state);
    cr_assert_eq(state.entry_detail.project_id, 1);

    execute_shell_command(&state, "part-type new --category Aero --name Wing");
    cr_assert_eq(state.part_type_count, 1);
    execute_shell_command(&state, "part-unit new --type 1 --serial Old");
    cr_assert_eq(state.part_unit_detail.id, 1);
    execute_shell_command(&state, "part-unit new --type 1 --serial Spare");
    cr_assert_eq(state.part_unit_detail.id, 2);
    execute_shell_command(&state, "part-unit install 1 --car Chassis --position front "
                                  "--date 2026-02-01");
    cr_assert_eq(state.pending, SHELL_PENDING_APPLY_LIFECYCLE);
    accept_dialog(&state);
    execute_shell_command(&state, "part-unit replace 1 --new-unit 2 --car Chassis --position "
                                  "front --date 2026-02-10 --transaction 1");
    cr_assert_eq(state.pending, SHELL_PENDING_APPLY_REPLACE);
    cancel_dialog(&state);
    execute_shell_command(&state, "parts fitment");
    cr_assert_eq(state.fitment_count, 1);
    cr_assert_eq(state.fitment_rows[0].unit_id, 1);
    execute_shell_command(&state, "part-unit replace 1 --new-unit 2 --car Chassis --position "
                                  "front --date 2026-02-10 --transaction 1");
    cr_assert_eq(state.pending, SHELL_PENDING_APPLY_REPLACE);
    accept_dialog(&state);
    execute_shell_command(&state, "parts fitment");
    cr_assert_eq(state.fitment_count, 1);
    cr_assert_eq(state.fitment_rows[0].unit_id, 2);
    execute_shell_command(&state, "parts show-fitment");
    execute_shell_command(&state, "part-unit open-cost");
    cr_assert_eq(state.screen, SHELL_SCREEN_MONEY_DETAIL);
    cr_assert_eq(state.entry_detail.id, 1);
    execute_shell_command(&state, "back");
    cr_assert_eq(state.part_unit_detail.id, 2);
    execute_shell_command(&state, "money list");
    cr_assert_eq(state.entry_count, 1);
    free_shell(&state);
    cr_assert_eq(apl_test_db_close(&db, &error), APL_OK);
}

Test(tui_command_parity, batch_commands_preserve_missing_values_and_commit_only_after_review)
{
    apl_test_db db = {};
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_db_open(&db, &error), APL_OK);
    apl_app app = {.db = db.connection};
    apl_team team = {};
    cr_assert_eq(apl_team_service_create(&app, "Team", "", &team, &error), APL_OK);
    shell_state state;
    init_shell(&state, &app, team);

    execute_shell_command(&state, "driver new --name First");
    execute_shell_command(&state, "membership add --driver 1 --start 2026-01-01");
    execute_shell_command(&state, "driver new --name Second");
    execute_shell_command(&state, "membership add --driver 2 --start 2026-01-01");
    execute_shell_command(&state, "event new --name 'Race weekend'");
    cr_assert_eq(state.dialog_context, SHELL_DIALOG_CONTEXT_EVENT_CREATE);
    cr_assert_str_eq(state.dialog.fields[0].value, "Race weekend");
    cancel_dialog(&state);
    cr_assert_eq(state.race_event_count, 0);
    execute_shell_command(&state, "event new --name 'Race weekend' --date 2026-02-01");
    execute_shell_command(&state, "event show 1");
    execute_shell_command(&state, "session new --label Race");
    execute_shell_command(&state, "session show 1");
    cr_assert_eq(state.screen, SHELL_SCREEN_SESSION_DETAIL);
    cr_assert_eq(state.race_session_detail.row_count, 2);

    execute_shell_command(&state, "outcome batch");
    execute_shell_command(&state, "outcome enter 1 --laps 0");
    cr_assert_eq(state.outcome_batch_count, 1);
    execute_shell_command(&state, "outcome save");
    cr_assert(state.outcome_batch_active);
    cr_assert_not(state.race_session_detail.rows[0].has_outcome);
    execute_shell_command(&state, "outcome cancel");
    cr_assert_not(state.outcome_batch_active);

    execute_shell_command(&state, "outcome batch");
    execute_shell_command(&state, "outcome enter 1 --laps 0");
    execute_shell_command(&state, "outcome enter 2 --finish 2");
    execute_shell_command(&state, "outcome review");
    cr_assert_eq(state.screen, SHELL_SCREEN_OUTCOME_REVIEW);
    execute_shell_command(&state, "outcome save");
    cr_assert_eq(state.screen, SHELL_SCREEN_SESSION_DETAIL);
    cr_assert_not(state.outcome_batch_active);
    cr_assert(state.race_session_detail.rows[0].has_outcome);
    cr_assert(state.race_session_detail.rows[0].outcome.has_laps);
    cr_assert_eq(state.race_session_detail.rows[0].outcome.laps, 0);
    cr_assert_not(state.race_session_detail.rows[0].outcome.has_finish_position);
    cr_assert(state.race_session_detail.rows[1].has_outcome);
    cr_assert(state.race_session_detail.rows[1].outcome.has_finish_position);
    cr_assert_not(state.race_session_detail.rows[1].outcome.has_laps);

    execute_shell_command(&state, "outcome enter 1 --laps= --finish 1");
    cr_assert_eq(state.dialog_context, SHELL_DIALOG_CONTEXT_OUTCOME_REVIEW);
    cr_assert_not_null(strstr(state.dialog.message, "Before:"));
    cr_assert_not_null(strstr(state.dialog.message, "After:"));
    cancel_dialog(&state);
    cr_assert(state.race_session_detail.rows[0].outcome.has_laps);
    execute_shell_command(&state, "outcome enter 1 --laps= --finish 1");
    accept_dialog(&state);
    execute_shell_command(&state, "outcome history 1");
    cr_assert_eq(state.outcome_correction_count, 1);
    cr_assert(state.outcome_corrections[0].before.has_laps);
    cr_assert_not(state.outcome_corrections[0].after.has_laps);
    execute_shell_command(&state, "outcome toggle-values");
    cr_assert(state.outcome_history_after);
    execute_shell_command(&state, "back");
    execute_shell_command(&state, "outcome summary --from 2026-02-01");
    cr_assert_eq(state.dialog.kind, APL_TUI_DIALOG_ERROR);
    cr_assert_str_eq(state.dialog.title, "Recorded-value summary");
    free_shell(&state);
    cr_assert_eq(apl_test_db_close(&db, &error), APL_OK);
}

Test(tui_command_parity, reference_commands_preserve_team_scope_and_cancel_destructive_actions)
{
    apl_test_db db = {};
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_db_open(&db, &error), APL_OK);
    apl_app app = {.db = db.connection};
    apl_team team = {}, other = {};
    cr_assert_eq(apl_team_service_create(&app, "Team", "", &team, &error), APL_OK);
    cr_assert_eq(apl_team_service_create(&app, "Other team", "", &other, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_active(&app, team.id, &error), APL_OK);
    shell_state state;
    init_shell(&state, &app, team);

    execute_shell_command(&state, "team search --text Other");
    cr_assert_eq(state.team_count, 1);
    cr_assert_eq(state.teams[0].id, other.id);
    execute_shell_command(&state, "team edit 2 --notes 'Other garage'");
    cr_assert_str_eq(state.detail.notes, "Other garage");
    cr_assert_eq(active_team_id(&state), team.id);
    execute_shell_command(&state, "team archive");
    cr_assert_eq(state.pending, SHELL_PENDING_ARCHIVE_TEAM);
    cancel_dialog(&state);
    cr_assert_eq(apl_team_service_get(&app, other.id, &other, &error), APL_OK);
    cr_assert_not(other.meta.archived);
    execute_shell_command(&state, "team clear");
    cr_assert_eq(state.team_count, 2);

    execute_shell_command(&state, "season new --label Winter");
    execute_shell_command(&state, "season edit 1 --start 2026-01-01");
    cr_assert_str_eq(state.season_detail.start_date, "2026-01-01");
    execute_shell_command(&state, "season select Winter");
    cr_assert_eq(state.selected_season_id, 1);
    execute_shell_command(&state, "car new --label Spare");
    execute_shell_command(&state, "car edit 1 --chassis Prototype");
    cr_assert_str_eq(state.car_detail.chassis, "Prototype");
    execute_shell_command(&state, "car archive");
    cr_assert_eq(state.pending, SHELL_PENDING_ARCHIVE_CAR);
    accept_dialog(&state);
    cr_assert_eq(state.car_count, 0);
    execute_shell_command(&state, "car archived");
    cr_assert_eq(state.car_count, 1);
    cr_assert(state.cars[0].meta.archived);

    execute_shell_command(&state, "driver new --name Duplicate");
    execute_shell_command(&state, "driver new --name Duplicate");
    execute_shell_command(&state, "driver show Duplicate");
    cr_assert_eq(state.dialog_context, SHELL_DIALOG_CONTEXT_DRIVER_PICKER);
    cancel_dialog(&state);
    execute_shell_command(&state, "membership add --driver 1 --start 2026-02-01");
    apl_membership foreign = {};
    cr_assert_eq(apl_membership_service_create(&app, other.id, 1, "2026-03-01", "", "", "",
                                               &foreign, &error),
                 APL_OK);
    execute_shell_command(&state, "membership end --driver 1 --end 2026-04-01");
    cr_assert_eq(state.dialog_context, SHELL_DIALOG_CONTEXT_MEMBERSHIP_END);
    cr_assert_neq(state.dialog_record_id, foreign.id);
    cr_assert_str_eq(state.dialog.fields[1].value, "2026-04-01");
    cancel_dialog(&state);
    execute_shell_command(&state, "driver search --text Duplicate");
    cr_assert_eq(state.driver_count, 1);
    execute_shell_command(&state, "driver edit 1 --short First");
    cr_assert_str_eq(state.driver_detail.short_name, "First");
    execute_shell_command(&state, "driver scope");
    cr_assert_eq(state.driver_count, 2);
    execute_shell_command(&state, "driver archive 2");
    cr_assert_eq(state.pending, SHELL_PENDING_ARCHIVE_DRIVER);
    cancel_dialog(&state);

    execute_shell_command(&state, "history dates --from 2999-01-01");
    cr_assert_eq(state.event_count, 0);
    execute_shell_command(&state, "history clear");
    const size_t active_count = state.event_count;
    cr_assert_gt(active_count, 0);
    execute_shell_command(&state, "history scope");
    cr_assert_gt(state.event_count, active_count);
    execute_shell_command(&state, "history show");
    cr_assert_str_eq(state.dialog.title, "Activity detail");
    cancel_dialog(&state);
    execute_shell_command(&state, "select 2");
    cr_assert_eq(state.list.selected, 1);

    execute_shell_command(&state, "settings database");
    cr_assert_str_eq(state.dialog.title, "Database information");
    cancel_dialog(&state);
    execute_shell_command(&state, "help keys");
    cr_assert_str_eq(state.dialog.title, "Keyboard and mouse help");
    cancel_dialog(&state);
    execute_shell_command(&state, "help part-unit replace");
    cr_assert_not_null(strstr(state.dialog.message, "--transaction"));
    apl_tui_dialog_scroll_message(&state.dialog, 2);
    cr_assert_neq(apl_tui_dialog_visible_message(&state.dialog), state.dialog.message);
    cancel_dialog(&state);
    execute_shell_command(&state, "overview all");
    cr_assert_eq(state.section, APL_TUI_SECTION_OVERVIEW);
    cr_assert_not_null(strstr(state.status.message, "All-teams"));
    free_shell(&state);
    cr_assert_eq(apl_test_db_close(&db, &error), APL_OK);
}
