#include <string.h>
#include <wchar.h>

#include <criterion/criterion.h>

#include "db_fixture.h"
#include "db/migrations.h"
#include "tui/shell_internal.h"
#include "test_support.h"

Test(shell_controller, database_information_shows_the_open_filename)
{
    char dir[APL_TEST_DIR_MAX], path[APL_TEST_PATH_MAX];
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_temp_dir(dir, sizeof(dir), &error), APL_OK);
    const char filename[] = "Long  custom database filename with spaces.sqlite3";
    (void)snprintf(path, sizeof(path), "%s/%s", dir, filename);
    apl_app app = {};
    const apl_app_config config = {.database_path = path};
    cr_assert_eq(apl_app_start(&app, &config, &error), APL_OK);
    shell_state state = {.app = &app};
    execute_shell_command(&state, "settings database");
    cr_assert_eq(state.dialog.message_wrap, APL_TUI_MESSAGE_LITERAL);
    cr_assert_not_null(strstr(state.dialog.message, apl_db_filename(&app.db)));
    cr_assert_not_null(strstr(state.dialog.message, filename));
    int version = 0;
    cr_assert_eq(apl_db_current_version(&app.db, &version, &error), APL_OK);
    char schema[64];
    (void)snprintf(schema, sizeof(schema), "Schema version: %d", version);
    cr_assert_not_null(strstr(state.dialog.message, schema));
    cr_assert_not_null(strstr(state.dialog.message, "Migrations current"));
    cr_assert_not_null(strstr(state.dialog.message, "Open (SQLite)"));

    cr_assert_eq(sqlite3_exec(apl_db_handle(&app.db),
                              "DELETE FROM apl_schema_migrations WHERE version = "
                              "(SELECT MAX(version) FROM apl_schema_migrations)",
                              nullptr, nullptr, nullptr),
                 SQLITE_OK);
    execute_shell_command(&state, "view settings");
    cr_assert_not_null(strstr(state.dialog.message, "Migrations pending"));
    cr_assert_eq(sqlite3_exec(apl_db_handle(&app.db),
                              "ALTER TABLE apl_schema_migrations RENAME COLUMN version TO invalid",
                              nullptr, nullptr, nullptr),
                 SQLITE_OK);
    execute_shell_command(&state, "view settings");
    cr_assert_not_null(strstr(state.dialog.message, "Unavailable: cannot read schema version"));
    cr_assert_not_null(strstr(state.dialog.message, filename));
    apl_app_stop(&app);
    handle_menu_action(&state, APL_TUI_MENU_ACTION_DATABASE_INFO);
    cr_assert_not_null(strstr(state.dialog.message, "Schema version:\nUnavailable"));
    cr_assert_not_null(strstr(state.dialog.message, "Path:\nUnavailable"));
    cr_assert_not_null(strstr(state.dialog.message, "Connection\nClosed"));
    cr_assert_eq(apl_test_remove_temp_dir(dir, &error), APL_OK);
}

Test(shell_controller, overview_summarizes_people_season_and_money)
{
    char dir[APL_TEST_DIR_MAX], path[APL_TEST_PATH_MAX];
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_temp_dir(dir, sizeof(dir), &error), APL_OK);
    (void)snprintf(path, sizeof(path), "%s/data.sqlite3", dir);
    apl_app app = {};
    const apl_app_config config = {.database_path = path};
    cr_assert_eq(apl_app_start(&app, &config, &error), APL_OK);
    shell_state state = {.app = &app, .active_status = APL_ACTIVE_TEAM_ACTIVE};
    cr_assert_eq(apl_team_service_create(&app, "Alpha", "", &state.active_team, &error), APL_OK);

    handle_menu_action(&state, APL_TUI_MENU_ACTION_OVERVIEW_ACTIVE);
    cr_assert_eq(state.screen, SHELL_SCREEN_OVERVIEW_ACTIVE);
    cr_assert_str_eq(state.overview_values[OVERVIEW_PEOPLE], "No records");
    cr_assert_str_eq(state.overview_values[OVERVIEW_SEASONS], "No records");
    cr_assert_str_eq(state.overview_values[OVERVIEW_MONEY], "Set currency");

    apl_season season = {};
    cr_assert_eq(apl_season_service_create(&app, state.active_team.id, "2026", "2026-01-01", "", "",
                                           &season, &error),
                 APL_OK);
    execute_shell_command(&state, "overview active");
    cr_assert_str_eq(state.overview_values[OVERVIEW_SEASONS], "Unselected");
    state.selected_season_id = season.id;
    apl_team updated = {};
    cr_assert_eq(apl_team_service_set_currency(&app, state.active_team.id, "GBP", &updated, &error),
                 APL_OK);
    state.active_team = updated;
    execute_shell_command(&state, "overview active");
    cr_assert_str_eq(state.overview_values[OVERVIEW_MONEY], "No records");
    apl_ledger_entry entry = {};
    cr_assert_eq(apl_ledger_service_post_opening(&app, state.active_team.id, "0.00", "2026-01-01",
                                                 "Opening", "Opening balance", &entry, &error),
                 APL_OK);
    execute_shell_command(&state, "overview active");
    cr_assert_str_eq(state.overview_values[OVERVIEW_SEASONS], "2026");
    cr_assert_str_eq(state.overview_values[OVERVIEW_MONEY], "GBP 0.00");
    handle_body_input(&state, NCKEY_DOWN);
    handle_body_input(&state, NCKEY_ENTER);
    cr_assert_eq(state.screen, SHELL_SCREEN_SEASON_LIST);
    cr_assert_eq(state.season_count, 1);
    execute_shell_command(&state, "overview active");
    apl_tui_list_select(&state.list, OVERVIEW_MONEY);
    handle_body_input(&state, NCKEY_ENTER);
    cr_assert_eq(state.screen, SHELL_SCREEN_MONEY_LIST);
    cr_assert_eq(state.entry_count, 1);

    free_reference_lists(&state);
    apl_team_service_free_list(state.teams);
    apl_app_stop(&app);
    cr_assert_eq(apl_test_remove_temp_dir(dir, &error), APL_OK);
}

Test(shell_controller, overview_scopes_records_and_routes_every_summary_at_minimum_size)
{
    apl_test_db db = {};
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_db_open(&db, &error), APL_OK);
    apl_app app = {.db = db.connection};
    shell_state state = {.app = &app, .section = APL_TUI_SECTION_TEAMS};
    const apl_tui_layout layout = apl_tui_layout_compute(APL_TUI_MIN_ROWS, APL_TUI_MIN_COLS);
    const unsigned viewport =
        overview_viewport_rows(SHELL_SCREEN_OVERVIEW_ACTIVE, layout.body.rows);
    cr_assert_eq(viewport, 5);

    execute_shell_command(&state, "overview active");
    cr_assert_eq(state.screen, SHELL_SCREEN_OVERVIEW_ACTIVE);
    cr_assert_eq(state.list.count, 0);
    execute_shell_command(&state, "overview all");
    cr_assert_eq(state.screen, SHELL_SCREEN_OVERVIEW_ALL);
    cr_assert_eq(state.list.count, 0);
    cr_assert_not(state.overview_teams_unavailable);

    apl_team alpha = {}, beta = {}, archived = {};
    cr_assert_eq(apl_team_service_create(&app, "Alpha", "", &alpha, &error), APL_OK);
    cr_assert_eq(apl_team_service_create(&app, "Beta", "", &beta, &error), APL_OK);
    cr_assert_eq(apl_team_service_create(&app, "Archived", "", &archived, &error), APL_OK);
    cr_assert_eq(apl_team_service_archive(&app, archived.id, &archived, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_currency(&app, alpha.id, "GBP", &alpha, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_currency(&app, beta.id, "EUR", &beta, &error), APL_OK);
    apl_ledger_entry entry = {};
    cr_assert_eq(apl_ledger_service_post_income(&app, alpha.id, "12.30", "2026-01-01", "Prize",
                                                "Alpha income", &entry, &error),
                 APL_OK);
    apl_driver driver = {};
    apl_membership period = {};
    cr_assert_eq(apl_driver_service_create(&app, "Alpha Driver", "", "", &driver, &error), APL_OK);
    cr_assert_eq(apl_membership_service_create(&app, alpha.id, driver.id, "2026-01-01", "", "", "",
                                               &period, &error),
                 APL_OK);
    apl_season season = {};
    cr_assert_eq(
        apl_season_service_create(&app, alpha.id, "Alpha Season", "", "", "", &season, &error),
        APL_OK);
    apl_project project = {};
    cr_assert_eq(apl_project_service_create(&app, alpha.id, "Alpha Project", "", "", "", "", "", 0,
                                            0, "", &project, &error),
                 APL_OK);
    apl_part_type type = {};
    apl_part_unit unit = {};
    cr_assert_eq(
        apl_part_type_service_create(&app, alpha.id, "Aero", "Wing", "", "", &type, &error),
        APL_OK);
    cr_assert_eq(apl_part_unit_service_create(&app, alpha.id, type.id, "Alpha Wing", "", "", "",
                                              &unit, &error),
                 APL_OK);
    apl_event event = {};
    cr_assert_eq(apl_event_service_create(&app, alpha.id, 0, "Alpha Later", "9999-12-31", "", "",
                                          &event, &error),
                 APL_OK);
    cr_assert_eq(apl_event_service_create(&app, alpha.id, 0, "Alpha Next", "9999-01-01", "", "",
                                          &event, &error),
                 APL_OK);
    cr_assert_eq(apl_event_service_create(&app, beta.id, 0, "Beta Earlier", "2000-01-01", "", "",
                                          &event, &error),
                 APL_OK);
    cr_assert_eq(apl_event_service_create(&app, beta.id, 0, "Beta Recent", "2000-02-01", "", "",
                                          &event, &error),
                 APL_OK);

    perform_set_active(&state, alpha.id, &error);
    cr_assert_eq(state.screen, SHELL_SCREEN_OVERVIEW_ALL);
    cr_assert_eq(state.list.count, 3);
    cr_assert_eq(state.overview_teams[0].team.id, alpha.id);
    cr_assert_eq(state.overview_teams[1].team.id, beta.id);
    cr_assert(state.overview_teams[2].team.meta.archived);
    cr_assert_str_eq(state.overview_teams[0].balance, "GBP 12.30");
    cr_assert_str_eq(state.overview_teams[0].projects, "1");
    cr_assert_str_eq(state.overview_teams[0].events, "2");
    cr_assert_str_eq(state.overview_teams[1].balance, "No records");
    cr_assert_str_eq(state.overview_teams[1].projects, "0");
    cr_assert_str_eq(state.overview_teams[1].events, "2");
    cr_assert_str_eq(state.overview_teams[2].balance, "No currency");
    const unsigned comparison_viewport = overview_viewport_rows(state.screen, layout.body.rows);
    cr_assert_eq(comparison_viewport, 1);
    apl_tui_list_set_viewport_rows(&state.list, comparison_viewport);
    handle_overview_mouse(&state, NCKEY_BUTTON1, 5);
    cr_assert_eq(state.screen, SHELL_SCREEN_OVERVIEW_ALL);
    handle_body_input(&state, NCKEY_DOWN);
    cr_assert(apl_tui_list_index_visible(&state.list, 1));
    handle_overview_mouse(&state, NCKEY_BUTTON1, 4);
    cr_assert_eq(state.screen, SHELL_SCREEN_TEAM_DETAIL);
    cr_assert_eq(state.detail.id, beta.id);
    cr_assert_eq(active_team_id(&state), alpha.id);
    apl_team persisted = {};
    apl_active_team_status active_status = APL_ACTIVE_TEAM_NONE;
    cr_assert_eq(apl_team_service_active(&app, &persisted, &active_status, &error), APL_OK);
    cr_assert_eq(persisted.id, alpha.id);

    state.selected_season_id = season.id;
    execute_shell_command(&state, "overview active");
    cr_assert_eq(state.screen, SHELL_SCREEN_OVERVIEW_ACTIVE);
    cr_assert_str_eq(state.overview_values[OVERVIEW_PEOPLE], "1 driver");
    cr_assert_str_eq(state.overview_values[OVERVIEW_SEASONS], "Alpha Season");
    cr_assert_str_eq(state.overview_values[OVERVIEW_MONEY], "GBP 12.30");
    cr_assert_str_eq(state.overview_values[OVERVIEW_DEVELOPMENT], "1 project");
    cr_assert_str_eq(state.overview_values[OVERVIEW_PARTS], "1 unit");
    cr_assert_str_eq(state.overview_values[OVERVIEW_EVENTS], "9999-01-01 Alpha Next");
    cr_assert_eq(state.overview_activity_count, 3);
    for (size_t index = 0; index < state.overview_activity_count; ++index) {
        cr_assert_eq(state.overview_activity[index].team_id, alpha.id);
        cr_assert_neq(state.overview_activity[index].occurred_at[0], '\0');
    }
    perform_set_active(&state, alpha.id, &error);
    cr_assert_eq(state.selected_season_id, season.id);

    const shell_screen destinations[] = {
        [OVERVIEW_PEOPLE] = SHELL_SCREEN_PEOPLE_LIST,
        [OVERVIEW_SEASONS] = SHELL_SCREEN_SEASON_LIST,
        [OVERVIEW_MONEY] = SHELL_SCREEN_MONEY_LIST,
        [OVERVIEW_DEVELOPMENT] = SHELL_SCREEN_PROJECT_LIST,
        [OVERVIEW_PARTS] = SHELL_SCREEN_PARTS_FITMENT,
        [OVERVIEW_EVENTS] = SHELL_SCREEN_EVENT_LIST,
        [OVERVIEW_ROW_COUNT] = SHELL_SCREEN_HISTORY_LIST,
    };
    for (size_t index = 0; index < APL_COUNT_OF(destinations); ++index) {
        execute_shell_command(&state, "overview active");
        apl_tui_list_set_viewport_rows(&state.list, viewport);
        handle_body_input(&state, NCKEY_HOME);
        for (size_t step = 0; step < index; ++step) {
            handle_body_input(&state, NCKEY_DOWN);
        }
        cr_assert(apl_tui_list_index_visible(&state.list, index));
        handle_body_input(&state, NCKEY_ENTER);
        cr_assert_eq(state.screen, destinations[index]);
        cr_assert_eq(active_team_id(&state), alpha.id);
    }

    execute_shell_command(&state, "overview active");
    perform_set_active(&state, beta.id, &error);
    cr_assert_eq(state.screen, SHELL_SCREEN_OVERVIEW_ACTIVE);
    cr_assert_eq(active_team_id(&state), beta.id);
    cr_assert_eq(state.selected_season_id, 0);
    for (size_t index = OVERVIEW_PEOPLE; index < OVERVIEW_EVENTS; ++index) {
        cr_assert_str_eq(state.overview_values[index], "No records");
    }
    cr_assert_str_eq(state.overview_values[OVERVIEW_EVENTS], "2000-02-01 Beta Recent");
    cr_assert_gt(state.overview_activity_count, 0);
    cr_assert_eq(state.overview_activity[0].team_id, beta.id);

    app.db = (apl_db_connection){};
    execute_shell_command(&state, "overview active");
    for (size_t index = 0; index < OVERVIEW_ROW_COUNT; ++index) {
        cr_assert_str_eq(state.overview_values[index], "Unavailable");
    }
    cr_assert(state.overview_activity_unavailable);
    cr_assert_eq(state.overview_activity_count, 0);

    free_reference_lists(&state);
    free(state.overview_teams);
    apl_team_service_free_list(state.teams);
    cr_assert_eq(apl_test_db_close(&db, &error), APL_OK);
}

Test(shell_controller, history_filter_counts_include_all)
{
    cr_assert_eq(history_entity_filter_count(), 16);
    cr_assert_gt(history_action_filter_count(), history_entity_filter_count());
    cr_assert_str_eq(history_entity_filter_name(0), "");
    cr_assert_str_eq(history_entity_filter_name(1), "team");
    cr_assert_str_eq(history_entity_filter_name(7), "budget_plan");
    cr_assert_str_eq(history_entity_filter_name(8), "project");
    cr_assert_str_eq(history_entity_filter_name(9), "project_update");
    cr_assert_str_eq(history_entity_filter_name(10), "part_type");
    cr_assert_str_eq(history_entity_filter_name(11), "part_unit");
    cr_assert_str_eq(history_entity_filter_name(12), "lifecycle_event");
    cr_assert_str_eq(history_entity_filter_name(13), "event");
    cr_assert_str_eq(history_entity_filter_name(14), "event_session");
    cr_assert_str_eq(history_entity_filter_name(15), "driver_outcome");
    cr_assert_str_eq(history_action_filter_name(0), "");
    cr_assert_str_eq(history_action_filter_name(1), "team_created");
}

Test(shell_controller, section_search_composes_filters_and_restores_list_position)
{
    char dir[APL_TEST_DIR_MAX], path[APL_TEST_PATH_MAX];
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_temp_dir(dir, sizeof(dir), &error), APL_OK);
    (void)snprintf(path, sizeof(path), "%s/data.sqlite3", dir);
    apl_app app = {};
    const apl_app_config config = {.database_path = path};
    cr_assert_eq(apl_app_start(&app, &config, &error), APL_OK);
    apl_team team = {}, second = {};
    cr_assert_eq(apl_team_service_create(&app, "Alpha team", "", &team, &error), APL_OK);
    cr_assert_eq(apl_team_service_create(&app, "Beta team", "", &second, &error), APL_OK);
    apl_driver driver = {}, another = {};
    cr_assert_eq(apl_driver_service_create(&app, "Alex", "", "", &driver, &error), APL_OK);
    cr_assert_eq(apl_driver_service_create(&app, "Alicia", "", "", &another, &error), APL_OK);
    apl_membership membership = {};
    cr_assert_eq(apl_membership_service_create(&app, team.id, driver.id, "2026-01-01", "",
                                               "Reserve", "", &membership, &error),
                 APL_OK);
    cr_assert_eq(apl_membership_service_create(&app, team.id, another.id, "2026-01-01", "",
                                               "Reserve", "", &membership, &error),
                 APL_OK);
    shell_state state = {.app = &app,
                         .active_team = team,
                         .active_status = APL_ACTIVE_TEAM_ACTIVE,
                         .section = APL_TUI_SECTION_TEAMS,
                         .screen = SHELL_SCREEN_TEAM_LIST,
                         .any_teams = true};
    apl_tui_list_init(&state.list, 1);
    apl_tui_list_init(&state.tabs, 5);
    apl_tui_focus_init(&state.focus);
    cr_assert_eq(refresh_teams(&state, 0, &error), APL_OK);
    handle_list_input(&state, '/');
    apl_tui_dialog_set_field_value(&state.dialog, 0, "ALPHA");
    const ncinput enter = {.id = NCKEY_ENTER};
    handle_dialog_input(&state, &enter);
    cr_assert_eq(state.team_count, 1);
    cr_assert_eq(state.teams[0].id, team.id);
    open_selected_detail(&state);
    handle_detail_input(&state, NCKEY_ESC);
    cr_assert_str_eq(state.team_search, "ALPHA");
    cr_assert_eq(state.team_count, 1);
    handle_list_input(&state, 'C');
    cr_assert_eq(state.team_count, 2);
    state.include_archived = true;
    handle_list_input(&state, '/');
    apl_tui_dialog_set_field_value(&state.dialog, 0, "no match");
    handle_dialog_input(&state, &enter);
    cr_assert_eq(state.team_count, 0);
    handle_list_input(&state, 'C');
    cr_assert_eq(state.team_count, 2);
    cr_assert(state.include_archived);

    set_section(&state, APL_TUI_SECTION_PEOPLE);
    handle_people_list_input(&state, '/');
    apl_tui_dialog_set_field_value(&state.dialog, 0, "reserve");
    handle_dialog_input(&state, &enter);
    cr_assert_eq(state.driver_count, 2);
    apl_tui_list_select(&state.list, 1);
    const size_t offset = state.list.offset;
    const int64_t selected = state.drivers[state.list.selected].id;
    open_selected_person(&state);
    handle_person_detail_input(&state, NCKEY_ESC);
    cr_assert_str_eq(state.people_search, "reserve");
    cr_assert_eq(state.drivers[state.list.selected].id, selected);
    cr_assert_eq(state.list.offset, offset);
    handle_people_list_input(&state, 'C');
    cr_assert_eq(state.driver_count, 2);
    cr_assert_not(state.people_all_teams);
    cr_assert_str_empty(state.team_search);
    apl_team_service_free_list(state.teams);
    free_reference_lists(&state);
    apl_app_stop(&app);
    cr_assert_eq(apl_test_remove_temp_dir(dir, &error), APL_OK);
}

Test(shell_controller, money_search_composes_and_restores_detail_position)
{
    char dir[APL_TEST_DIR_MAX], path[APL_TEST_PATH_MAX];
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_temp_dir(dir, sizeof(dir), &error), APL_OK);
    (void)snprintf(path, sizeof(path), "%s/data.sqlite3", dir);
    apl_app app = {};
    const apl_app_config config = {.database_path = path};
    cr_assert_eq(apl_app_start(&app, &config, &error), APL_OK);
    apl_team team = {};
    cr_assert_eq(apl_team_service_create(&app, "Team", "", &team, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_currency(&app, team.id, "EUR", &team, &error), APL_OK);
    apl_ledger_entry first = {}, second = {};
    cr_assert_eq(apl_ledger_service_post_income(&app, team.id, "10", "2026-01-01", "Prize",
                                                "Race bonus", &first, &error),
                 APL_OK);
    cr_assert_eq(apl_ledger_service_post_income(&app, team.id, "20", "2026-01-02", "Prize",
                                                "Other bonus", &second, &error),
                 APL_OK);
    shell_state state = {.app = &app,
                         .active_team = team,
                         .active_status = APL_ACTIVE_TEAM_ACTIVE,
                         .section = APL_TUI_SECTION_MONEY,
                         .screen = SHELL_SCREEN_MONEY_LIST,
                         .money_kind_filter = 2};
    (void)snprintf(state.money_category_filter, sizeof(state.money_category_filter), "prize");
    apl_tui_list_init(&state.list, 1);
    apl_tui_focus_init(&state.focus);
    cr_assert_eq(load_ledger(&state, 0, &error), APL_OK);
    cr_assert_eq(state.entry_count, 2);
    handle_money_list_input(&state, '/');
    apl_tui_dialog_set_field_value(&state.dialog, 0, "BONUS");
    apl_tui_dialog_set_field_value(&state.dialog, 1, "2026-01-02");
    apl_tui_dialog_set_field_value(&state.dialog, 2, "2026-01-01");
    const ncinput enter = {.id = NCKEY_ENTER};
    handle_dialog_input(&state, &enter);
    cr_assert(apl_tui_dialog_active(&state.dialog));
    cr_assert(state.dialog.form.fields[2].invalid);
    apl_tui_dialog_set_field_value(&state.dialog, 2, "2026-01-02");
    handle_dialog_input(&state, &enter);
    cr_assert_eq(state.entry_count, 1);
    cr_assert_eq(state.entries[0].id, second.id);
    open_selected_money_entry(&state);
    handle_money_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_MONEY_LIST);
    cr_assert_eq(state.entries[state.list.selected].id, second.id);
    cr_assert_str_eq(state.money_description_search, "BONUS");
    cr_assert_str_eq(state.money_from_date, "2026-01-02");
    apl_ledger_totals totals = {};
    cr_assert_eq(apl_ledger_service_totals(&app, team.id, "", "", "", &totals, &error), APL_OK);
    cr_assert_eq(totals.balance.minor_units, 3000);
    handle_money_list_input(&state, 'C');
    cr_assert_eq(state.entry_count, 2);
    free_reference_lists(&state);
    apl_app_stop(&app);
    cr_assert_eq(apl_test_remove_temp_dir(dir, &error), APL_OK);
}

Test(shell_controller, history_rows_identify_records_and_empty_states)
{
    apl_activity_event event = {.entity_id = 42};
    (void)snprintf(event.entity_type, sizeof(event.entity_type), "ledger_entry");
    char identity[128];
    format_history_identity(&event, identity, sizeof(identity));
    cr_assert_str_eq(identity, "ledger_entry #42");
    event.entity_id = 0;
    format_history_identity(&event, identity, sizeof(identity));
    cr_assert_str_eq(identity, "ledger_entry (no id)");
    format_history_identity(nullptr, identity, sizeof(identity));
    cr_assert_str_eq(identity, "unknown record");

    shell_state state = {};
    cr_assert_str_eq(history_empty_message(&state),
                     "Choose an active team to view its history, or select all teams.");
    state.history_all_teams = true;
    cr_assert_str_eq(history_empty_message(&state), "No activity recorded in this scope yet.");
    state.history_entity_filter = 1;
    cr_assert_str_eq(history_empty_message(&state), "No activity recorded in this scope yet.");
    state.history_scope_has_activity = true;
    cr_assert_str_eq(history_empty_message(&state),
                     "No activity matches these filters. Clear filters to see more.");
}

Test(shell_controller, history_change_display_is_allowlisted_and_handles_missing_values)
{
    apl_activity_event event = {};
    apl_activity_change change = {.old_missing = true};
    (void)snprintf(event.entity_type, sizeof(event.entity_type), "team");
    (void)snprintf(change.field, sizeof(change.field), "name");
    (void)snprintf(change.new_value, sizeof(change.new_value), "New\nName");
    char out[2048];
    format_history_change(&event, &change, out, sizeof(out));
    cr_assert_not_null(strstr(out, "Before: (not recorded)"));
    cr_assert_not_null(strstr(out, "After: New?Name"));
    change.old_missing = false;
    (void)snprintf(change.old_value, sizeof(change.old_value), "%s", change.new_value);
    format_history_change(&event, &change, out, sizeof(out));
    cr_assert_not_null(strstr(out, "(unchanged)"));
    (void)snprintf(change.field, sizeof(change.field), "notes");
    (void)snprintf(change.new_value, sizeof(change.new_value), "secret");
    format_history_change(&event, &change, out, sizeof(out));
    cr_assert_not_null(strstr(out, "(redacted)"));
    cr_assert_null(strstr(out, "secret"));
    (void)snprintf(change.field, sizeof(change.field), "unknown");
    format_history_change(&event, &change, out, sizeof(out));
    cr_assert_not_null(strstr(out, "(not displayed)"));
    cr_assert_null(strstr(out, "secret"));
    (void)snprintf(event.entity_type, sizeof(event.entity_type), "ledger_entry");
    (void)snprintf(change.field, sizeof(change.field), "amount");
    (void)snprintf(change.old_value, sizeof(change.old_value), "10.00 EUR");
    (void)snprintf(change.new_value, sizeof(change.new_value), "reversed");
    format_history_change(&event, &change, out, sizeof(out));
    cr_assert_not_null(strstr(out, "Before: 10.00 EUR"));
    cr_assert_not_null(strstr(out, "After: reversed"));
    memset(change.new_value, 'x', sizeof(change.new_value));
    format_history_change(&event, &change, out, sizeof(out));
    cr_assert_not_null(strstr(out, "(invalid snapshot)"));
    memset(change.field, 'x', sizeof(change.field));
    format_history_change(&event, &change, out, sizeof(out));
    cr_assert_not_null(strstr(out, "(not displayed)"));
}

Test(shell_controller, persisted_audit_details_show_snapshots_and_open_target)
{
    char dir[APL_TEST_DIR_MAX], path[APL_TEST_PATH_MAX];
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_temp_dir(dir, sizeof(dir), &error), APL_OK);
    (void)snprintf(path, sizeof(path), "%s/data.sqlite3", dir);
    apl_app app = {};
    const apl_app_config config = {.database_path = path};
    cr_assert_eq(apl_app_start(&app, &config, &error), APL_OK);
    apl_team team = {};
    cr_assert_eq(apl_team_service_create(&app, "Before", "private", &team, &error), APL_OK);
    cr_assert_eq(apl_team_service_update(&app, team.id, "After", "secret", &team, &error), APL_OK);
    cr_assert_eq(apl_team_service_set_currency(&app, team.id, "EUR", &team, &error), APL_OK);
    apl_ledger_entry entry = {}, reversal = {}, replacement = {};
    cr_assert_eq(apl_ledger_service_post_income(&app, team.id, "10.00", "2026-01-01", "sales",
                                                "private description", &entry, &error),
                 APL_OK);
    cr_assert_eq(apl_ledger_service_correct(&app, team.id, entry.id, "12.00", "2026-01-02", "sales",
                                            "secret description", &reversal, &replacement, &error),
                 APL_OK);
    shell_state state = {.app = &app,
                         .active_team = team,
                         .active_status = APL_ACTIVE_TEAM_ACTIVE,
                         .section = APL_TUI_SECTION_HISTORY,
                         .screen = SHELL_SCREEN_HISTORY_LIST};
    apl_tui_list_init(&state.list, 5);
    apl_tui_list_init(&state.tabs, 5);
    apl_tui_focus_init(&state.focus);
    cr_assert_eq(load_history(&state, &error), APL_OK);
    size_t team_index = SIZE_MAX, correction_index = SIZE_MAX;
    for (size_t index = 0; index < state.event_count; ++index) {
        if (strcmp(state.events[index].action, "team_renamed") == 0)
            team_index = index;
        if (strcmp(state.events[index].action, "ledger_corrected") == 0)
            correction_index = index;
    }
    cr_assert_neq(team_index, SIZE_MAX);
    cr_assert_neq(correction_index, SIZE_MAX);
    apl_tui_list_select(&state.list, team_index);
    handle_history_input(&state, NCKEY_ENTER);
    cr_assert_not_null(strstr(state.dialog.message, "Before: Before"));
    cr_assert_not_null(strstr(state.dialog.message, "After: After"));
    cr_assert_not_null(strstr(state.dialog.message, "(redacted)"));
    cr_assert_null(strstr(state.dialog.message, "secret"));
    const ncinput open = {.id = 'o'};
    handle_dialog_input(&state, &open);
    cr_assert_eq(state.screen, SHELL_SCREEN_TEAM_DETAIL);
    handle_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    for (size_t index = 0; index < state.event_count; ++index) {
        if (strcmp(state.events[index].action, "ledger_corrected") == 0)
            correction_index = index;
    }
    apl_tui_list_select(&state.list, correction_index);
    handle_history_input(&state, NCKEY_ENTER);
    cr_assert_not_null(strstr(state.dialog.message, "Before:"));
    cr_assert_not_null(strstr(state.dialog.message, "After:"));
    cr_assert_not_null(strstr(state.dialog.message, "(redacted)"));
    cr_assert_null(strstr(state.dialog.message, "secret description"));
    const ncinput dismiss = {.id = NCKEY_ESC};
    handle_dialog_input(&state, &dismiss);
    apl_team_service_free_list(state.teams);
    free_reference_lists(&state);
    apl_app_stop(&app);
    cr_assert_eq(apl_test_remove_temp_dir(dir, &error), APL_OK);
}

Test(shell_controller, history_team_navigation_restores_filters_and_selection)
{
    char dir[APL_TEST_DIR_MAX];
    char path[APL_TEST_PATH_MAX];
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_temp_dir(dir, sizeof(dir), &error), APL_OK);
    (void)snprintf(path, sizeof(path), "%s/data.sqlite3", dir);
    apl_app app = {};
    const apl_app_config config = {.database_path = path};
    cr_assert_eq(apl_app_start(&app, &config, &error), APL_OK);
    apl_team team = {};
    cr_assert_eq(apl_team_service_create(&app, "History team", "", &team, &error), APL_OK);

    shell_state state = {.app = &app,
                         .active_team = team,
                         .active_status = APL_ACTIVE_TEAM_ACTIVE,
                         .section = APL_TUI_SECTION_HISTORY,
                         .screen = SHELL_SCREEN_HISTORY_LIST,
                         .history_entity_filter = 1};
    apl_tui_list_init(&state.list, 5);
    apl_tui_list_init(&state.tabs, 5);
    cr_assert_eq(load_history(&state, &error), APL_OK);
    cr_assert_gt(state.event_count, 0);
    const int64_t selected_id = state.events[state.list.selected].id;
    handle_history_input(&state, 'D');
    apl_tui_dialog_set_field_value(&state.dialog, 0, "2099-01-01");
    apl_tui_dialog_set_field_value(&state.dialog, 1, "2000-01-01");
    const ncinput enter = {.id = NCKEY_ENTER};
    handle_dialog_input(&state, &enter);
    cr_assert(apl_tui_dialog_active(&state.dialog));
    cr_assert(state.dialog.form.fields[1].invalid);
    apl_tui_dialog_set_field_value(&state.dialog, 0, "2000-01-01");
    apl_tui_dialog_set_field_value(&state.dialog, 1, "2099-12-31");
    handle_dialog_input(&state, &enter);
    cr_assert_not(apl_tui_dialog_active(&state.dialog));
    cr_assert_str_eq(state.history_from_date, "2000-01-01");
    cr_assert_str_eq(state.history_to_date, "2099-12-31");
    cr_assert_eq(state.event_count, 1);
    cr_assert_str_eq(state.events[0].entity_type, "team");
    cr_assert_eq(state.events[0].team_id, team.id);
    cr_assert_eq(open_history_record(&state, &state.events[state.list.selected], &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_TEAM_DETAIL);
    cr_assert_eq(state.detail.id, team.id);
    handle_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.history_entity_filter, 1);
    cr_assert_str_eq(state.history_from_date, "2000-01-01");
    cr_assert_str_eq(state.history_to_date, "2099-12-31");
    cr_assert_eq(state.events[state.list.selected].id, selected_id);
    cr_assert_not(state.history_return_pending);

    apl_season season = {};
    cr_assert_eq(apl_season_service_create(&app, team.id, "2026", "", "", "", &season, &error),
                 APL_OK);
    apl_activity_event target = {.team_id = team.id, .entity_id = season.id};
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "season");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_SEASON_DETAIL);
    cr_assert_eq(state.season_detail.id, season.id);
    handle_season_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_car car = {};
    cr_assert_eq(apl_car_service_create(&app, team.id, "Car", "", "", &car, &error), APL_OK);
    target.entity_id = car.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "car");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_CAR_DETAIL);
    cr_assert_eq(state.car_detail.id, car.id);
    handle_car_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_driver driver = {};
    cr_assert_eq(apl_driver_service_create(&app, "Driver", "", "", &driver, &error), APL_OK);
    target = (apl_activity_event){.entity_id = driver.id};
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "driver");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_PERSON_DETAIL);
    cr_assert_eq(state.driver_detail.id, driver.id);
    handle_person_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_membership membership = {};
    cr_assert_eq(apl_membership_service_create(&app, team.id, driver.id, "2026-01-01", "", "", "",
                                               &membership, &error),
                 APL_OK);
    target.team_id = team.id;
    target.entity_id = membership.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "membership");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_PERSON_DETAIL);
    cr_assert_eq(state.driver_detail.id, driver.id);
    cr_assert_eq(state.membership_count, 1);
    cr_assert_eq(state.memberships[0].id, membership.id);
    handle_person_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_part_type type = {};
    cr_assert_eq(apl_part_type_service_create(&app, team.id, "Aero", "Wing", "", "", &type, &error),
                 APL_OK);
    target = (apl_activity_event){.team_id = team.id, .entity_id = type.id};
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "part_type");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_PART_TYPE_DETAIL);
    cr_assert_eq(state.part_type_detail.id, type.id);
    handle_part_type_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_part_unit unit = {};
    cr_assert_eq(
        apl_part_unit_service_create(&app, team.id, type.id, "S1", "", "", "", &unit, &error),
        APL_OK);
    target.entity_id = unit.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "part_unit");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_PART_UNIT_DETAIL);
    cr_assert_eq(state.part_unit_detail.id, unit.id);
    handle_part_unit_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_lifecycle_event lifecycle = {};
    cr_assert_eq(apl_lifecycle_service_repair(&app, team.id, unit.id, 0, "", "2026-01-02", "", "",
                                              "", "", &lifecycle, &error),
                 APL_OK);
    target.entity_id = lifecycle.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "lifecycle_event");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_PART_UNIT_DETAIL);
    cr_assert_eq(state.part_unit_detail.id, unit.id);
    cr_assert_eq(state.unit_events[state.list.selected].event.id, lifecycle.id);
    handle_part_unit_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_event race = {};
    cr_assert_eq(
        apl_event_service_create(&app, team.id, 0, "Race", "2026-01-01", "", "", &race, &error),
        APL_OK);
    target = (apl_activity_event){.team_id = team.id, .entity_id = race.id};
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "event");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_EVENT_DETAIL);
    cr_assert_eq(state.race_event_detail.event.id, race.id);
    handle_events_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_event_session session = {};
    cr_assert_eq(apl_session_service_create(&app, team.id, race.id, "Race", &session, &error),
                 APL_OK);
    target.entity_id = session.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "event_session");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_SESSION_DETAIL);
    cr_assert_eq(state.race_session_detail.session.id, session.id);
    handle_events_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    const apl_outcome input = {
        .team_id = team.id, .event_id = race.id, .session_id = session.id, .driver_id = driver.id};
    apl_outcome outcome = {};
    cr_assert_eq(apl_outcome_service_save(&app, APL_OUTCOME_CREATE, &input, &outcome, &error),
                 APL_OK);
    target.entity_id = outcome.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "driver_outcome");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_SESSION_DETAIL);
    cr_assert_eq(state.race_session_detail.rows[state.list.selected].outcome.id, outcome.id);
    handle_events_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    cr_assert_eq(apl_team_service_set_currency(&app, team.id, "EUR", &team, &error), APL_OK);
    apl_budget_plan plan = {};
    cr_assert_eq(apl_budget_service_save(&app, team.id, 0, "2026-01-01", "2026-12-31", "100.00",
                                         "Aero", 0, "", &plan, &error),
                 APL_OK);
    target.entity_id = plan.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "budget_plan");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert(apl_tui_dialog_active(&state.dialog));
    cr_assert_not_null(strstr(state.dialog.message, "Aero"));
    cr_assert_not_null(strstr(state.dialog.message, "2026-01-01"));
    const ncinput dismiss = {.id = NCKEY_ESC};
    handle_dialog_input(&state, &dismiss);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);
    cr_assert_eq(apl_budget_service_archive(&app, team.id, plan.id, &plan, &error), APL_OK);
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_not_null(strstr(state.dialog.message, "(archived)"));
    handle_dialog_input(&state, &dismiss);

    apl_ledger_entry entry = {};
    cr_assert_eq(apl_ledger_service_post_income(&app, team.id, "12.00", "2026-01-01", "sales",
                                                "Income", &entry, &error),
                 APL_OK);
    target.entity_id = entry.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "ledger_entry");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_MONEY_DETAIL);
    cr_assert_eq(state.entry_detail.id, entry.id);
    handle_money_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_project project = {};
    cr_assert_eq(apl_project_service_create(&app, team.id, "Test project", "", "", "", "", "", 0, 0,
                                            "", &project, &error),
                 APL_OK);
    target.entity_id = project.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "project");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_PROJECT_DETAIL);
    cr_assert_eq(state.project_detail.id, project.id);
    handle_project_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);

    apl_project_update update = {};
    cr_assert_eq(apl_project_service_log_update(&app, team.id, project.id, "2026-02-01",
                                                "First update", "", "", &update, &project, &error),
                 APL_OK);
    target.entity_id = update.id;
    (void)snprintf(target.entity_type, sizeof(target.entity_type), "project_update");
    cr_assert_eq(open_history_record(&state, &target, &error), APL_OK);
    cr_assert_eq(state.screen, SHELL_SCREEN_PROJECT_DETAIL);
    cr_assert_eq(state.project_detail.id, project.id);
    cr_assert_eq(state.project_update_count, 1);
    cr_assert_eq(state.project_updates[0].id, update.id);
    handle_project_detail_input(&state, NCKEY_ESC);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    cr_assert_eq(state.events[state.list.selected].id, selected_id);
    target.team_id = team.id + 1000;
    cr_assert_eq(open_history_record(&state, &target, &error), APL_ERR_INVALID_ARGUMENT);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);

    apl_activity_event missing = {.entity_id = 999999};
    (void)snprintf(missing.entity_type, sizeof(missing.entity_type), "team");
    cr_assert_eq(open_history_record(&state, &missing, &error), APL_ERR_NOT_FOUND);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);
    (void)snprintf(missing.entity_type, sizeof(missing.entity_type), "unsupported");
    cr_assert_eq(open_history_record(&state, &missing, &error), APL_ERR_INVALID_ARGUMENT);
    cr_assert_eq(state.screen, SHELL_SCREEN_HISTORY_LIST);

    apl_team_service_free_list(state.teams);
    free_reference_lists(&state);
    apl_app_stop(&app);
    cr_assert_eq(apl_test_remove_temp_dir(dir, &error), APL_OK);
}

Test(shell_controller, money_and_budget_filter_bars_are_stable)
{
    shell_state state = {};
    state.money_date_preset = 1;
    state.money_kind_filter = 2;
    (void)snprintf(state.money_category_filter, sizeof(state.money_category_filter), "tyres");
    state.budget_date_preset = 3;
    (void)snprintf(state.budget_category_filter, sizeof(state.budget_category_filter), "fuel");

    char out[320];
    unsigned starts[4] = {};
    unsigned ends[4] = {};
    build_money_filter_bar(&state, out, sizeof(out), starts, ends);
    cr_assert_str_eq(out, "Date:30d  Kind:income  Category:tyres  Clear  ");
    cr_assert_lt(starts[0], ends[0]);
    cr_assert_lt(ends[0], starts[1]);
    cr_assert_lt(ends[1], starts[2]);
    cr_assert_lt(ends[2], starts[3]);
    cr_assert_eq(starts[3], (unsigned)strlen("Date:30d  Kind:income  Category:tyres  "));

    build_budget_filter_bar(&state, out, sizeof(out), starts, ends);
    cr_assert_str_eq(out, "Date:365d  Category:fuel  Clear  ");
    cr_assert_lt(ends[0], starts[1]);
    cr_assert_eq(starts[1], (unsigned)strlen("Date:365d  "));
}

Test(shell_controller, list_navigation_is_shared_without_a_terminal)
{
    shell_state state = {};
    apl_tui_list_init(&state.list, 5);
    apl_tui_list_set_count(&state.list, 10);
    apl_tui_list_select(&state.list, 5);

    cr_assert(handle_body_list_navigation(&state, NCKEY_UP));
    cr_assert_eq(state.list.selected, 4);
    cr_assert(handle_body_list_navigation(&state, NCKEY_DOWN));
    cr_assert_eq(state.list.selected, 5);
    cr_assert(handle_body_list_navigation(&state, NCKEY_HOME));
    cr_assert_eq(state.list.selected, 0);
    cr_assert(handle_body_list_navigation(&state, NCKEY_END));
    cr_assert_eq(state.list.selected, 9);
    cr_assert_not(handle_body_list_navigation(&state, 'x'));
}

Test(shell_controller, text_helpers_fit_rows_and_validate_numbers)
{
    char text[32];
    fit_text_with_ellipsis(text, sizeof(text), "short", 10);
    cr_assert_str_eq(text, "short");
    fit_text_with_ellipsis(text, sizeof(text), "long activity summary", 10);
    cr_assert_str_eq(text, "long ac...");
    fit_text_with_ellipsis(text, sizeof(text), "abcdef", 3);
    cr_assert_str_eq(text, "abc");

    cr_assert(text_is_numeric("123"));
    cr_assert_not(text_is_numeric(""));
    cr_assert_not(text_is_numeric("12a"));
}

Test(shell_controller, form_error_fields_map_to_dialog_inputs)
{
    apl_error error;
    apl_error_init(&error);
    apl_error_set(&error, APL_ERR_INVALID_ARGUMENT, "bad amount");
    apl_error_set_field(&error, APL_FIELD_AMOUNT);
    cr_assert_eq(money_form_error_field(&error), 0);
    apl_error_set_field(&error, APL_FIELD_DATE);
    cr_assert_eq(money_form_error_field(&error), 1);
    apl_error_set_field(&error, APL_FIELD_DESCRIPTION);
    cr_assert_eq(money_form_error_field(&error), 3);
    apl_error_set_field(&error, APL_FIELD_PERIOD);
    cr_assert_eq(budget_form_error_field(&error), 0);
    apl_error_set_field(&error, APL_FIELD_PROJECT);
    cr_assert_eq(budget_form_error_field(&error), 4);
    apl_error_set_field(&error, APL_FIELD_NOTES);
    cr_assert_eq(budget_form_error_field(&error), 5);
}

Test(shell_controller, each_tab_keeps_its_own_list_position)
{
    shell_state state = {};
    apl_tui_list_init(&state.list, 5);
    apl_tui_list_set_count(&state.list, 10);
    apl_tui_list_select(&state.list, 7);
    state.section = APL_TUI_SECTION_HISTORY;
    shell_save_view_state(&state, APL_TUI_SECTION_HISTORY);

    apl_tui_list_init(&state.list, 5);
    apl_tui_list_set_count(&state.list, 4);
    apl_tui_list_select(&state.list, 1);
    shell_save_view_state(&state, APL_TUI_SECTION_MONEY);

    shell_restore_view_state(&state, APL_TUI_SECTION_HISTORY);
    cr_assert_eq(state.list.selected, 7);
    cr_assert_eq(state.list.count, 10);
    shell_restore_view_state(&state, APL_TUI_SECTION_MONEY);
    cr_assert_eq(state.list.selected, 1);
    cr_assert_eq(state.list.count, 4);

    /* A tab that has not been visited starts from a clean list. */
    shell_restore_view_state(&state, APL_TUI_SECTION_PEOPLE);
    cr_assert_eq(state.list.selected, 0);
    cr_assert_eq(state.list.count, 0);
}

Test(shell_controller, project_filter_bar_and_form_error_fields_are_stable)
{
    shell_state state = {};
    (void)snprintf(state.project_status_filter, sizeof(state.project_status_filter), "in progress");
    (void)snprintf(state.project_category_filter, sizeof(state.project_category_filter), "aero");
    state.include_archived_projects = true;

    char out[512];
    unsigned starts[5] = {};
    unsigned ends[5] = {};
    build_project_filter_bar(&state, out, sizeof(out), starts, ends);
    cr_assert_str_eq(out, "Status:in progress  Season:any  Category:aero  Archived:yes  Clear  ");
    for (unsigned index = 0; index + 1 < 5; ++index) {
        cr_assert_lt(ends[index], starts[index + 1]);
    }

    apl_error error;
    apl_error_init(&error);
    apl_error_set_field(&error, APL_FIELD_TITLE);
    cr_assert_eq(project_form_error_field(&error), 0);
    apl_error_set_field(&error, APL_FIELD_DESCRIPTION);
    cr_assert_eq(project_form_error_field(&error), 2);
    apl_error_set_field(&error, APL_FIELD_TARGET_DATE);
    cr_assert_eq(project_form_error_field(&error), 4);
    apl_error_set_field(&error, APL_FIELD_CAR);
    cr_assert_eq(project_form_error_field(&error), 7);
    apl_error_set_field(&error, APL_FIELD_SUMMARY);
    cr_assert_eq(project_update_form_error_field(&error), 1);
    apl_error_set_field(&error, APL_FIELD_UPDATE_DATE);
    cr_assert_eq(project_update_form_error_field(&error), 0);
}

Test(shell_controller, parts_filter_bar_and_form_error_fields_are_stable)
{
    shell_state state = {};
    (void)snprintf(state.parts_action_filter, sizeof(state.parts_action_filter), "replace");
    (void)snprintf(state.parts_from_date, sizeof(state.parts_from_date), "2026-01-01");
    state.include_archived_part_units = true;

    char out[512];
    unsigned starts[6] = {};
    unsigned ends[6] = {};
    build_parts_filter_bar(&state, out, sizeof(out), starts, ends);
    cr_assert_str_eq(out, "Action:replace  Car:any  Position:any  Dates:2026-01-01..any  "
                          "Search:any  Type:any  ");
    for (unsigned index = 0; index + 1 < 6; ++index) {
        cr_assert_lt(ends[index], starts[index + 1]);
    }

    apl_error error;
    apl_error_init(&error);
    apl_error_set_field(&error, APL_FIELD_CATEGORY);
    cr_assert_eq(part_type_form_error_field(&error), 0);
    apl_error_set_field(&error, APL_FIELD_NAME);
    cr_assert_eq(part_type_form_error_field(&error), 1);
    apl_error_set_field(&error, APL_FIELD_DESCRIPTION);
    cr_assert_eq(part_type_form_error_field(&error), 2);

    apl_error_clear(&error);
    apl_error_set_field(&error, APL_FIELD_SERIAL_NUMBER);
    cr_assert_eq(part_unit_form_error_field(&error), 1);
    apl_error_set_field(&error, APL_FIELD_CONDITION);
    cr_assert_eq(part_unit_form_error_field(&error), 3);

    apl_error_init(&error);
    apl_error_set_field(&error, APL_FIELD_DATE);
    cr_assert_eq(lifecycle_form_error_field(&error), 3);
    apl_error_set_field(&error, APL_FIELD_POSITION);
    cr_assert_eq(lifecycle_form_error_field(&error), 2);
    apl_error_set_field(&error, APL_FIELD_CAR);
    cr_assert_eq(lifecycle_form_error_field(&error), 1);
}

Test(shell_controller, lifecycle_action_codes_and_labels_map_stably)
{
    cr_assert_eq(apl_lifecycle_action_from_code("install"), APL_LIFECYCLE_INSTALL);
    cr_assert_eq(apl_lifecycle_action_from_code("replace"), APL_LIFECYCLE_REPLACE);
    cr_assert_eq(apl_lifecycle_action_from_code("dispose"), APL_LIFECYCLE_DISPOSE);
    cr_assert_str_eq(apl_lifecycle_action_label(APL_LIFECYCLE_REPAIR), "Repair");
    cr_assert_str_eq(apl_lifecycle_action_label(APL_LIFECYCLE_REMOVE), "Remove");
    cr_assert_str_eq(apl_lifecycle_action_label(APL_LIFECYCLE_NONE), "Unknown");
}
