#include <criterion/criterion.h>

#include "tui/action.h"

static apl_tui_command_request parse_request(const char *line)
{
    const apl_tui_command_parse_result result = apl_tui_command_parse(line);
    cr_assert_eq(result.status, APL_TUI_COMMAND_OK);
    return result.request;
}

Test(tui_action, view_and_overview_are_navigation_only)
{
    apl_error error;
    apl_error_init(&error);
    apl_tui_action action = {};

    apl_tui_command_request request = parse_request("view money");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_SWITCH_SECTION);
    cr_assert_eq(action.section, APL_TUI_SECTION_MONEY);

    request = parse_request("overview");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_SWITCH_SECTION);
    cr_assert_eq(action.section, APL_TUI_SECTION_OVERVIEW);

    request = parse_request("overview all");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OVERVIEW_ALL);

    request = parse_request("view settings");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.section, APL_TUI_SECTION_SETTINGS);
}

Test(tui_action, team_commands_map_to_shared_intents)
{
    apl_error error;
    apl_error_init(&error);
    apl_tui_action action = {};

    apl_tui_command_request request = parse_request("team list");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_TEAM_LIST);

    request = parse_request("team switch \"Scuderia Ferrari\"");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_TEAM_SWITCH_TARGET);
    cr_assert_str_eq(action.target, "Scuderia Ferrari");

    request = parse_request("team create Ferrari --notes \"Historic team\"");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_CREATE_TEAM_DIRECT);
    cr_assert_str_eq(action.team_create.name, "Ferrari");
    cr_assert_str_eq(action.team_create.notes, "Historic team");

    request = parse_request("team create --name \"Red Bull\"");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_CREATE_TEAM_DIRECT);
    cr_assert_str_eq(action.team_create.name, "Red Bull");
    cr_assert_str_empty(action.team_create.notes);
}

Test(tui_action, phase_three_reference_commands_map_to_shared_intents)
{
    apl_error error;
    apl_error_init(&error);
    apl_tui_action action = {};

    apl_tui_command_request request =
        parse_request("driver new --name \"Alex Driver\" --short AD --notes N");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_CREATE_DRIVER_DIRECT);
    cr_assert_str_eq(action.driver_create.name, "Alex Driver");
    cr_assert_str_eq(action.driver_create.short_name, "AD");
    cr_assert_str_eq(action.driver_create.notes, "N");

    request = parse_request("driver new --short AD --notes N");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_DRIVER_CREATE_FORM);
    cr_assert_str_eq(action.driver_create.short_name, "AD");
    cr_assert_str_eq(action.driver_create.notes, "N");

    request = parse_request("driver show 7");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_DRIVER_SHOW);
    cr_assert_str_eq(action.target, "7");

    request =
        parse_request("membership add --driver 7 --start 2026-01-01 --end 2026-12-31 --role Seat");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_CREATE_MEMBERSHIP_DIRECT);
    cr_assert_str_eq(action.membership_add.driver, "7");
    cr_assert_str_eq(action.membership_add.start, "2026-01-01");
    cr_assert_str_eq(action.membership_add.end, "2026-12-31");
    cr_assert_str_eq(action.membership_add.role, "Seat");

    request = parse_request("membership add --driver 7");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_MEMBERSHIP_ADD_FORM);
    cr_assert_str_eq(action.membership_add.driver, "7");

    request = parse_request("membership end --driver 7 --end 2026-06-30");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_END_MEMBERSHIP_DIRECT);

    request = parse_request("season new --label 2026 --start 2026-01-01");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_CREATE_SEASON_DIRECT);
    cr_assert_str_eq(action.season_create.label, "2026");
    cr_assert_str_eq(action.season_create.start, "2026-01-01");

    request = parse_request("season new --start 2026-01-01 --notes N");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_SEASON_CREATE_FORM);
    cr_assert_str_eq(action.season_create.start, "2026-01-01");
    cr_assert_str_eq(action.season_create.notes, "N");

    request = parse_request("season select 2026");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_SEASON_SELECT_TARGET);

    request = parse_request("car new --label SF-26 --chassis C1");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_CREATE_CAR_DIRECT);
    cr_assert_str_eq(action.car_create.label, "SF-26");
    cr_assert_str_eq(action.car_create.chassis, "C1");

    request = parse_request("car new --chassis C1 --notes N");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_CAR_CREATE_FORM);
    cr_assert_str_eq(action.car_create.chassis, "C1");
    cr_assert_str_eq(action.car_create.notes, "N");

    request = parse_request("car show SF-26");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_CAR_SHOW);
}

Test(tui_action, help_about_version_and_quit)
{
    apl_error error;
    apl_error_init(&error);
    apl_tui_action action = {};

    apl_tui_command_request request = parse_request("help team switch");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_HELP);
    cr_assert_str_eq(action.help_query, "team switch");

    request = parse_request("about");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_ABOUT);

    request = parse_request("version");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_VERSION);

    request = parse_request("quit");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_QUIT);
}

Test(tui_action, empty_or_unknown_requests_are_rejected)
{
    apl_error error;
    apl_error_init(&error);
    apl_tui_action action = {};
    apl_tui_command_request request = {.id = APL_TUI_COMMAND_NONE};

    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_ERR_INVALID_ARGUMENT);
    cr_assert_eq(apl_tui_action_from_request(nullptr, &action, &error), APL_ERR_INVALID_ARGUMENT);
    cr_assert_str_eq(apl_tui_action_name(APL_TUI_ACTION_TEAM_SWITCH_TARGET), "team-switch-target");
}

Test(tui_action, project_and_budget_commands_map_to_shared_intents)
{
    apl_error error;
    apl_error_init(&error);
    apl_tui_action action = {};

    apl_tui_command_request request = parse_request("project list");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_PROJECT_LIST);

    request = parse_request(
        "project new --title Aero --category Body --status Open --target 2026-05-01 --season 2026 "
        "--car SF-26 --notes N");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_CREATE_PROJECT_DIRECT);
    cr_assert_str_eq(action.project_create.title, "Aero");
    cr_assert_str_eq(action.project_create.category, "Body");
    cr_assert_str_eq(action.project_create.status, "Open");
    cr_assert_str_eq(action.project_create.target_date, "2026-05-01");
    cr_assert_str_eq(action.project_create.season, "2026");
    cr_assert_str_eq(action.project_create.car, "SF-26");
    cr_assert_str_eq(action.project_create.notes, "N");

    request = parse_request("project new --category Body");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_PROJECT_CREATE_FORM);
    cr_assert_str_eq(action.project_create.category, "Body");

    request = parse_request("project show Aero");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_PROJECT_SHOW);
    cr_assert_str_eq(action.target, "Aero");

    request = parse_request("project log Aero --date 2026-01-10 --summary \"First update\"");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_LOG_PROJECT_UPDATE_DIRECT);
    cr_assert_str_eq(action.project_log.target, "Aero");
    cr_assert_str_eq(action.project_log.date, "2026-01-10");
    cr_assert_str_eq(action.project_log.summary, "First update");

    request = parse_request("project edit Aero");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_PROJECT_EDIT_FORM);
    cr_assert_str_eq(action.target, "Aero");

    request = parse_request("project archive Aero");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_ARCHIVE_PROJECT_TARGET);

    request = parse_request("project log Aero");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_PROJECT_LOG_FORM);

    request = parse_request("budget list");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_BUDGET_LIST);
    request = parse_request("budget new");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_OPEN_BUDGET_CREATE_FORM);
    request = parse_request("budget archive");
    cr_assert_eq(apl_tui_action_from_request(&request, &action, &error), APL_OK);
    cr_assert_eq(action.kind, APL_TUI_ACTION_ARCHIVE_BUDGET_SELECTED);
}
