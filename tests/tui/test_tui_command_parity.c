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
    free(state->overview_teams);
    free_reference_lists(state);
    apl_team_service_free_list(state->teams);
}

static void accept_dialog(shell_state *const state)
{
    if (state->dialog.kind == APL_TUI_DIALOG_CONFIRM) {
        state->dialog.focus = 1;
    } else if (state->dialog.kind == APL_TUI_DIALOG_FORM) {
        state->dialog.focus = state->dialog.form.field_count;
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
    cr_assert(state->dialog.form.field_count >= count);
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

static void assert_matching_money_audit(const apl_app *const app, const int64_t window_team,
                                        const int64_t command_team, const char *const kind)
{
    apl_error error;
    apl_error_init(&error);
    apl_activity_filter filter = {.team_id = window_team};
    (void)snprintf(filter.entity_type, sizeof(filter.entity_type), "%s", kind);
    apl_activity_event *window = nullptr, *command = nullptr;
    size_t window_count = 0, command_count = 0;
    cr_assert_eq(apl_activity_service_list(app, &filter, &window, &window_count, &error), APL_OK);
    filter.team_id = command_team;
    cr_assert_eq(apl_activity_service_list(app, &filter, &command, &command_count, &error), APL_OK);
    cr_assert_gt(window_count, 0);
    cr_assert_eq(window_count, command_count);
    for (size_t index = 0; index < window_count; ++index) {
        cr_assert_str_eq(window[index].action, command[index].action);
        apl_activity_change *before = nullptr, *after = nullptr;
        size_t before_count = 0, after_count = 0;
        apl_activity_event event = {};
        cr_assert_eq(
            apl_activity_service_get(app, window[index].id, &event, &before, &before_count, &error),
            APL_OK);
        cr_assert_eq(
            apl_activity_service_get(app, command[index].id, &event, &after, &after_count, &error),
            APL_OK);
        cr_assert_eq(before_count, after_count);
        for (size_t change = 0; change < before_count; ++change) {
            cr_assert_str_eq(before[change].field, after[change].field);
            cr_assert_eq(before[change].old_missing, after[change].old_missing);
            cr_assert_eq(before[change].new_missing, after[change].new_missing);
            if (strcmp(before[change].field, "reversed_entry") != 0 &&
                strcmp(before[change].field, "replacement_entry") != 0) {
                cr_assert_str_eq(before[change].old_value, after[change].old_value);
                cr_assert_str_eq(before[change].new_value, after[change].new_value);
            }
        }
        apl_activity_service_free_changes(after);
        apl_activity_service_free_changes(before);
    }
    apl_activity_service_free_events(command);
    apl_activity_service_free_events(window);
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
    assert_matching_money_audit(&app, window_team.id, command_team.id, "ledger_entry");
    assert_matching_money_audit(&app, window_team.id, command_team.id, "budget_plan");

    execute_shell_command(&command, "money expense --date 2026-04-05 --description Cancel");
    cr_assert_eq(command.dialog_context, SHELL_DIALOG_CONTEXT_MONEY_ENTRY);
    cr_assert_str_eq(command.dialog.form.fields[1].value, "2026-04-05");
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
    cr_assert_str_eq(state.dialog.form.fields[0].value, "Race weekend");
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
    execute_shell_command(&state, "season new --label 'Summer race'");
    execute_shell_command(&state, "season new --label 'Summer test'");
    execute_shell_command(&state, "season select Summer");
    cr_assert_eq(state.dialog_context, SHELL_DIALOG_CONTEXT_SEASON_PICKER);
    cr_assert_eq(state.dialog.choice.option_count, 2);
    cancel_dialog(&state);
    cr_assert_eq(state.selected_season_id, 1);
    execute_shell_command(&state, "season select 'Summer race'");
    cr_assert_eq(state.selected_season_id, 2);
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
    execute_shell_command(&state, "driver new --name Unrelated");
    execute_shell_command(&state, "driver show Duplicate");
    cr_assert_eq(state.dialog_context, SHELL_DIALOG_CONTEXT_DRIVER_PICKER);
    cr_assert_eq(state.dialog.choice.option_count, 2);
    cancel_dialog(&state);
    execute_shell_command(&state, "driver show Dup");
    cr_assert_eq(state.dialog_context, SHELL_DIALOG_CONTEXT_DRIVER_PICKER);
    cr_assert_eq(state.dialog.choice.option_count, 2);
    cancel_dialog(&state);
    execute_shell_command(&state, "driver show Unrel");
    cr_assert_eq(state.screen, SHELL_SCREEN_PERSON_DETAIL);
    cr_assert_str_eq(state.driver_detail.name, "Unrelated");
    execute_shell_command(&state, "membership add --driver 1 --start 2026-02-01 --role Race");
    apl_membership foreign = {};
    cr_assert_eq(apl_membership_service_create(&app, other.id, 1, "2026-03-01", "", "Reserve", "",
                                               &foreign, &error),
                 APL_OK);
    execute_shell_command(&state, "driver show 1");
    cr_assert_eq(state.membership_count, 1);
    cr_assert_str_eq(state.memberships[0].role, "Race");
    execute_shell_command(&state, "driver scope");
    execute_shell_command(&state, "driver show 1");
    cr_assert_eq(state.membership_count, 2);
    cr_assert_eq(state.memberships[1].id, foreign.id);
    execute_shell_command(&state, "membership end --driver 1 --end 2026-04-01");
    cr_assert_eq(state.dialog_context, SHELL_DIALOG_CONTEXT_MEMBERSHIP_END);
    cr_assert_neq(state.dialog_record_id, foreign.id);
    cr_assert_str_eq(state.dialog.form.fields[1].value, "2026-04-01");
    cancel_dialog(&state);
    execute_shell_command(&state, "driver list");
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
    handle_body_input(&state, '/');
    enter_fields(&state, (const char *[]){"other TEAM"}, 1);
    cr_assert_eq(state.event_count, 0);
    cr_assert(state.history_scope_has_activity);
    execute_shell_command(&state, "history scope");
    cr_assert_eq(state.event_count, 2);
    execute_shell_command(&state, "select 2");
    const int64_t selected_history_id = state.events[state.list.selected].id;
    execute_shell_command(&state, "history open");
    cr_assert_eq(state.screen, SHELL_SCREEN_TEAM_DETAIL);
    handle_body_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_history_id);
    cr_assert_str_eq(state.history_search, "other TEAM");

    execute_shell_command(&state, "history dates --from 2999-01-01");
    cr_assert_eq(state.event_count, 0);
    cr_assert_str_eq(state.history_search, "other TEAM");
    execute_shell_command(&state, "history dates --from=");
    cr_assert_eq(state.event_count, 2);
    execute_shell_command(&state, "history search --text 'Other garage'");
    cr_assert_eq(state.event_count, 0); /* A redacted notes snapshot. */
    execute_shell_command(&state, "history search --text=");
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
    cr_assert_str_eq(state.dialog.title, "Keyboard & mouse");
    cancel_dialog(&state);
    execute_shell_command(&state, "help part-unit replace");
    cr_assert_not_null(strstr(state.dialog.message, "--transaction"));
    apl_tui_dialog_scroll_message(&state.dialog, 2);
    cr_assert_neq(apl_tui_dialog_visible_message(&state.dialog), state.dialog.message);
    cancel_dialog(&state);
    execute_shell_command(&state, "overview all");
    cr_assert_eq(state.section, APL_TUI_SECTION_OVERVIEW);
    cr_assert_eq(state.screen, SHELL_SCREEN_OVERVIEW_ALL);
    cr_assert_eq(state.list.count, 2);
    execute_shell_command(&state, "select 2");
    const int64_t opened_team = state.overview_teams[state.list.selected].team.id;
    handle_body_input(&state, NCKEY_ENTER);
    cr_assert_eq(state.screen, SHELL_SCREEN_TEAM_DETAIL);
    cr_assert_eq(state.detail.id, opened_team);
    cr_assert_eq(active_team_id(&state), team.id);
    free_shell(&state);
    cr_assert_eq(apl_test_db_close(&db, &error), APL_OK);
}

Test(tui_command_parity, every_enabled_menu_action_reaches_its_named_destination)
{
    const struct menu_expectation {
        const char *command;
        shell_screen screen;
        const char *title;
        const char *message;
    } routes[] = {
        [APL_TUI_MENU_ACTION_OVERVIEW_ACTIVE] = {.command = "overview active",
                                                 .screen = SHELL_SCREEN_OVERVIEW_ACTIVE},
        [APL_TUI_MENU_ACTION_OVERVIEW_ALL] = {.command = "overview all",
                                              .screen = SHELL_SCREEN_OVERVIEW_ALL},
        [APL_TUI_MENU_ACTION_OPEN_PEOPLE] = {.command = "driver list",
                                             .screen = SHELL_SCREEN_PEOPLE_LIST},
        [APL_TUI_MENU_ACTION_OPEN_SEASONS] = {.command = "season list",
                                              .screen = SHELL_SCREEN_SEASON_LIST},
        [APL_TUI_MENU_ACTION_OPEN_CARS] = {.command = "car list", .screen = SHELL_SCREEN_CAR_LIST},
        [APL_TUI_MENU_ACTION_OPEN_MONEY] = {.command = "money list",
                                            .screen = SHELL_SCREEN_MONEY_LIST},
        [APL_TUI_MENU_ACTION_OPEN_BUDGETS] = {.command = "budget report",
                                              .screen = SHELL_SCREEN_BUDGET_LIST},
        [APL_TUI_MENU_ACTION_DATABASE_INFO] = {"settings database", SHELL_SCREEN_TEAM_LIST,
                                               "Database information", "Schema version:"},
        [APL_TUI_MENU_ACTION_HELP_KEYBOARD] = {"help keys", SHELL_SCREEN_TEAM_LIST,
                                               "Keyboard & mouse", "F10"},
        [APL_TUI_MENU_ACTION_HELP_COMMANDS] = {"help", SHELL_SCREEN_TEAM_LIST, "Command help",
                                               "overview"},
        [APL_TUI_MENU_ACTION_ABOUT] = {"about", SHELL_SCREEN_TEAM_LIST, "About apl1",
                                       "Formula 1 team management"},
        [APL_TUI_MENU_ACTION_VERSION] = {"version", SHELL_SCREEN_TEAM_LIST, "Version information",
                                         "Runtime libraries"},
    };
    apl_test_db db = {};
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_db_open(&db, &error), APL_OK);
    apl_app app = {.db = db.connection};
    apl_team team = {};
    char version[128];
    apl1_version_info(version, sizeof(version));
    cr_assert_eq(apl_team_service_create(&app, "Team", "", &team, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_currency(&app, team.id, "GBP", &team, &error), APL_OK);
    for (apl_tui_menu_group group = 0; group < APL_TUI_MENU_GROUP_COUNT; ++group) {
        for (size_t index = 0; index < apl_tui_menu_item_count(group); ++index) {
            const apl_tui_menu_item *const item = apl_tui_menu_item_at(group, index);
            if (!item->enabled) {
                continue;
            }
            cr_assert_lt(item->action, APL_COUNT_OF(routes), "%s", item->label);
            const struct menu_expectation *const route = &routes[item->action];
            const char *const line = route->command;
            cr_assert_not_null(line, "%s", item->label);
            shell_state window, command;
            init_shell(&window, &app, team);
            init_shell(&command, &app, team);
            apl_tui_menu_init(&window.menu);
            apl_tui_menu_open(&window.menu, group);
            apl_tui_focus_set(&window.focus, APL_TUI_FOCUS_WINDOW);
            for (size_t step = 0; step < index; ++step) {
                handle_window_input(&window, &(const ncinput){.id = NCKEY_DOWN});
            }
            handle_window_input(&window, &(const ncinput){.id = NCKEY_ENTER});
            cr_assert_not(window.menu.open, "%s", line);
            cr_assert_eq(window.screen, route->screen, "%s", line);
            if (route->title == nullptr) {
                cr_assert_not(apl_tui_dialog_active(&window.dialog), "%s", line);
                cr_assert_eq(window.focus.region, APL_TUI_FOCUS_BODY, "%s", line);
            } else {
                cr_assert_eq(window.focus.region, APL_TUI_FOCUS_DIALOG, "%s", line);
                cr_assert_str_eq(window.dialog.title, route->title, "%s", line);
                cr_assert_not_null(strstr(window.dialog.message, route->message), "%s", line);
            }
            if (item->action == APL_TUI_MENU_ACTION_HELP_KEYBOARD) {
                cr_assert_not_null(strstr(window.dialog.message, "Click tabs"));
                cr_assert_not_null(strstr(window.dialog.message, ":help"));
            } else if (item->action == APL_TUI_MENU_ACTION_ABOUT) {
                cr_assert_not_null(strstr(window.dialog.message, version));
                cr_assert_not_null(strstr(window.dialog.message, "Start here"));
            } else if (item->action == APL_TUI_MENU_ACTION_VERSION) {
                cr_assert_not_null(strstr(window.dialog.message, apl1_version_string()));
                cr_assert_not_null(strstr(window.dialog.message, apl1_build_type()));
                cr_assert_not_null(strstr(window.dialog.message, sqlite3_libversion()));
                cr_assert_not_null(strstr(window.dialog.message, notcurses_version()));
            }
            execute_shell_command(&command, line);
            cr_assert_eq(window.section, command.section, "%s", line);
            cr_assert_eq(window.screen, command.screen, "%s", line);
            cr_assert_eq(window.list.count, command.list.count, "%s", line);
            cr_assert_eq(window.dialog.kind, command.dialog.kind, "%s", line);
            cr_assert_str_eq(window.dialog.title, command.dialog.title, "%s", line);
            cr_assert_str_eq(window.dialog.message, command.dialog.message, "%s", line);
            free_shell(&command);
            free_shell(&window);
        }
    }
    cr_assert_eq(apl_test_db_close(&db, &error), APL_OK);
}

typedef struct parity_route {
    apl_tui_command_id id;
    const char *name;
    shell_screen screen;
    uint32_t key;
} parity_route;

static const parity_route BODY_ROUTES[] = {
#define SHELL_SCREEN_CURRENT SHELL_SCREEN_COUNT
#define WINDOW(id, name, args, summary, screen, list, handler, key, target, ...)                   \
    {APL_TUI_COMMAND_##id, name, SHELL_SCREEN_##screen, key},
#define MENU(...)
#define ALIAS_WINDOW(id, alias, ...) WINDOW(id, __VA_ARGS__)
#include "tui/command_routes.def"
#undef ALIAS_WINDOW
#undef MENU
#undef WINDOW
#undef SHELL_SCREEN_CURRENT
};

static void prepare_body_route(shell_state *const state, const shell_screen screen)
{
    static const char *const NAVIGATION[] = {
        [SHELL_SCREEN_TEAM_LIST] = "team list",
        [SHELL_SCREEN_TEAM_DETAIL] = "team show 1",
        [SHELL_SCREEN_SEASON_LIST] = "season list",
        [SHELL_SCREEN_SEASON_DETAIL] = "season show 1",
        [SHELL_SCREEN_CAR_LIST] = "car list",
        [SHELL_SCREEN_CAR_DETAIL] = "car show 1",
        [SHELL_SCREEN_PEOPLE_LIST] = "driver list",
        [SHELL_SCREEN_PERSON_DETAIL] = "driver show 1",
        [SHELL_SCREEN_HISTORY_LIST] = "history list",
        [SHELL_SCREEN_MONEY_LIST] = "money list",
        [SHELL_SCREEN_MONEY_DETAIL] = "money show 1",
        [SHELL_SCREEN_BUDGET_LIST] = "budget list",
        [SHELL_SCREEN_PROJECT_LIST] = "project list",
        [SHELL_SCREEN_PROJECT_DETAIL] = "project show 1",
        [SHELL_SCREEN_PARTS_FITMENT] = "parts fitment",
        [SHELL_SCREEN_PART_TYPE_LIST] = "part-type list",
        [SHELL_SCREEN_PART_TYPE_DETAIL] = "part-type show 1",
        [SHELL_SCREEN_PART_UNIT_LIST] = "part-unit list",
        [SHELL_SCREEN_PART_UNIT_DETAIL] = "part-unit show 1",
        [SHELL_SCREEN_EVENT_LIST] = "event list",
        [SHELL_SCREEN_EVENT_DETAIL] = "event show 1",
        [SHELL_SCREEN_SESSION_DETAIL] = "session show 1",
        [SHELL_SCREEN_OUTCOME_HISTORY] = "outcome history 1",
        [SHELL_SCREEN_OUTCOME_REVIEW] = "outcome review",
    };
    const char *const navigate = NAVIGATION[screen];
    cr_assert_not_null(navigate);
    if (screen == SHELL_SCREEN_TEAM_DETAIL) {
        execute_shell_command(state, "team list");
    }
    if (screen >= SHELL_SCREEN_SESSION_DETAIL && screen <= SHELL_SCREEN_OUTCOME_REVIEW) {
        execute_shell_command(state, "event show 1");
        if (screen != SHELL_SCREEN_SESSION_DETAIL) {
            execute_shell_command(state, "session show 1");
        }
        if (screen == SHELL_SCREEN_OUTCOME_REVIEW) {
            execute_shell_command(state, "outcome batch");
            execute_shell_command(state, "outcome enter 1 --laps 3");
        }
    }
    execute_shell_command(state, navigate);
    cr_assert_eq(state->screen, screen, "%s: %s", navigate, state->status.message);
}

Test(tui_command_parity, body_routes_share_window_navigation_dialogs_and_confirmation)
{
    apl_test_db db = {};
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_db_open(&db, &error), APL_OK);
    apl_app app = {.db = db.connection};
    apl_team team = {}, other = {};
    cr_assert_eq(apl_team_service_create(&app, "Active", "", &team, &error), APL_OK);
    cr_assert_eq(apl_team_service_create(&app, "Other", "", &other, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_active(&app, team.id, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_currency(&app, team.id, "EUR", &team, &error), APL_OK);
    shell_state fixture;
    init_shell(&fixture, &app, team);
    execute_shell_command(&fixture, "driver new --name Driver");
    execute_shell_command(&fixture, "membership add --driver 1 --start 2026-01-01");
    execute_shell_command(&fixture, "season new --label Season");
    execute_shell_command(&fixture, "car new --label Car");
    execute_shell_command(&fixture, "project new --title Project");
    execute_shell_command(&fixture, "project expense 1 --date 2026-02-01 --amount 30 "
                                    "--category Parts --description Wing");
    accept_dialog(&fixture);
    execute_shell_command(&fixture, "budget new --start 2026-01-01 --end 2026-12-31 "
                                    "--category Parts --amount 40");
    accept_dialog(&fixture);
    execute_shell_command(&fixture, "part-type new --category Aero --name Wing");
    execute_shell_command(&fixture, "part-unit new --type 1");
    execute_shell_command(&fixture, "part-unit install 1 --car Car --position front --date "
                                    "2026-01-20");
    accept_dialog(&fixture);
    execute_shell_command(&fixture, "event new --name Event --date 2026-03-01");
    execute_shell_command(&fixture, "event show 1");
    execute_shell_command(&fixture, "session new --label Race");
    execute_shell_command(&fixture, "session show 1");
    execute_shell_command(&fixture, "outcome enter 1 --laps 0");
    free_shell(&fixture);

    for (size_t index = 0; index < APL_COUNT_OF(BODY_ROUTES); ++index) {
        const parity_route *const route = &BODY_ROUTES[index];
        if (route->id == APL_TUI_COMMAND_OUTCOME_SAVE) {
            /* The separate batch test verifies all-or-none persistence. */
            continue;
        }
        shell_screen screen = route->screen;
        uint32_t key = route->key;
        if (screen == SHELL_SCREEN_COUNT) {
            if (route->id == APL_TUI_COMMAND_PARTS_FILTER ||
                route->id == APL_TUI_COMMAND_PARTS_CLEAR) {
                screen = SHELL_SCREEN_PART_UNIT_LIST;
            } else if (route->id == APL_TUI_COMMAND_OUTCOME_CANCEL) {
                screen = SHELL_SCREEN_OUTCOME_REVIEW;
                key = 'x';
            } else {
                screen = SHELL_SCREEN_PROJECT_LIST;
                key = NCKEY_ESC;
            }
        }
        shell_state window, command;
        init_shell(&window, &app, team);
        init_shell(&command, &app, team);
        prepare_body_route(&window, screen);
        prepare_body_route(&command, screen);
        if (route->id == APL_TUI_COMMAND_OUTCOME_REVIEW) {
            execute_shell_command(&window, "outcome batch");
            execute_shell_command(&window, "outcome enter 1 --laps 3");
            execute_shell_command(&command, "outcome batch");
            execute_shell_command(&command, "outcome enter 1 --laps 3");
        }
        if (route->id == APL_TUI_COMMAND_VIEW_NEXT || route->id == APL_TUI_COMMAND_VIEW_PREVIOUS) {
            switch_section(&window, route->id == APL_TUI_COMMAND_VIEW_NEXT);
        } else if (key != 0) {
            handle_body_input(&window, key);
        }
        execute_shell_command(&command, route->name);
        cr_assert_eq(window.section, command.section, "%s", route->name);
        cr_assert_eq(window.screen, command.screen, "%s", route->name);
        cr_assert_eq(window.list.count, command.list.count, "%s", route->name);
        cr_assert_eq(window.list.selected, command.list.selected, "%s", route->name);
        cr_assert_eq(window.dialog_context, command.dialog_context, "%s", route->name);
        cr_assert_eq(window.dialog.kind, command.dialog.kind, "%s", route->name);
        cr_assert_eq(window.pending, command.pending, "%s", route->name);
        cr_assert_str_eq(window.dialog.title, command.dialog.title, "%s", route->name);
        cr_assert_str_eq(window.dialog.message, command.dialog.message, "%s", route->name);
        if (window.dialog.kind == APL_TUI_DIALOG_FORM) {
            cr_assert_eq(window.dialog.form.field_count, command.dialog.form.field_count, "%s",
                         route->name);
            for (unsigned field = 0; field < window.dialog.form.field_count; ++field) {
                cr_assert_str_eq(window.dialog.form.fields[field].label,
                                 command.dialog.form.fields[field].label, "%s", route->name);
                cr_assert_str_eq(window.dialog.form.fields[field].value,
                                 command.dialog.form.fields[field].value, "%s", route->name);
                cr_assert_eq(window.dialog.form.fields[field].required,
                             command.dialog.form.fields[field].required, "%s", route->name);
            }
        }
        free_shell(&command);
        free_shell(&window);
    }
    cr_assert_eq(apl_test_db_close(&db, &error), APL_OK);
}
