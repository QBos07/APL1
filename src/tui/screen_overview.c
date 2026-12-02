#include "tui/shell_internal.h"

#include "core/text.h"

static constexpr unsigned FIRST_OVERVIEW_ROW = 2;
static constexpr size_t OVERVIEW_LINE_SIZE = 256;
static const char OVERVIEW_EMPTY[] = "No records";
static const char OVERVIEW_UNAVAILABLE[] = "Unavailable";

unsigned overview_viewport_rows(const unsigned body_rows)
{
    return body_rows > FIRST_OVERVIEW_ROW + 1 ? body_rows - FIRST_OVERVIEW_ROW - 1 : 0;
}

static void format_count(char *const value, const size_t size, const apl_status status,
                         const size_t count, const char *const singular, const char *const plural)
{
    if (status != APL_OK) {
        apl_text_copy(value, size, OVERVIEW_UNAVAILABLE);
    } else if (count == 0) {
        apl_text_copy(value, size, OVERVIEW_EMPTY);
    } else {
        (void)snprintf(value, size, "%zu %s", count, count == 1 ? singular : plural);
    }
}

static void load_season_overview(const shell_state *const state, const int64_t team_id,
                                 char *const value, const size_t size)
{
    if (state->selected_season_id > 0) {
        apl_season selected = {};
        const apl_status status = apl_season_service_get(
            state->app, team_id, state->selected_season_id, &selected, nullptr);
        apl_text_copy(value, size,
                      status != APL_OK         ? OVERVIEW_UNAVAILABLE
                      : selected.meta.archived ? "Unselected"
                                               : selected.label);
        return;
    }

    apl_season *seasons = nullptr;
    size_t count = 0;
    const apl_status status =
        apl_season_service_list(state->app, team_id, false, &seasons, &count, nullptr);
    apl_text_copy(value, size,
                  status != APL_OK ? OVERVIEW_UNAVAILABLE
                  : count == 0     ? OVERVIEW_EMPTY
                                   : "Unselected");
    apl_season_service_free_list(seasons);
}

static void load_money_overview(const shell_state *const state, const int64_t team_id,
                                char *const value, const size_t size)
{
    apl_ledger_totals totals = {};
    if (state->active_team.currency[0] == '\0') {
        apl_text_copy(value, size, "Set currency");
    } else if (apl_ledger_service_totals(state->app, team_id, "", "", "", &totals, nullptr) !=
               APL_OK) {
        apl_text_copy(value, size, OVERVIEW_UNAVAILABLE);
    } else if (totals.entry_count == 0) {
        apl_text_copy(value, size, OVERVIEW_EMPTY);
    } else {
        (void)apl_money_format(&totals.balance, value, size);
    }
}

static void load_event_overview(const apl_app *const app, const int64_t team_id, char *const value,
                                const size_t size)
{
    const apl_event_filter filter = {.team_id = team_id};
    apl_event *events = nullptr;
    size_t count = 0;
    const apl_status status = apl_event_service_search(app, &filter, &events, &count, nullptr);
    if (status != APL_OK) {
        apl_text_copy(value, size, OVERVIEW_UNAVAILABLE);
    } else if (count == 0) {
        apl_text_copy(value, size, OVERVIEW_EMPTY);
    } else {
        char today[APL_REFERENCE_DATE_MAX] = "";
        apl_reference_date_today_minus_days(0, today, sizeof(today));
        /* Events are ordered by date, then ID. Prefer the next event;
         * otherwise show the most recently dated record. */
        size_t index = 0;
        while (index + 1 < count && (today[0] == '\0' || strcmp(events[index].date, today) < 0)) {
            ++index;
        }
        (void)snprintf(value, size, "%s %s", events[index].date, events[index].name);
    }
    apl_event_repository_free_list(events);
}

void load_active_overview(shell_state *const state)
{
    const int64_t team_id = active_team_id(state);
    apl_tui_list_set_count(&state->list, team_id > 0 ? OVERVIEW_ROW_COUNT : 0);
    if (team_id == 0) {
        return;
    }

    apl_driver *drivers = nullptr;
    size_t count = 0;
    const size_t size = sizeof(state->overview_values[0]);
    apl_status status =
        apl_driver_service_list_for_team(state->app, team_id, false, &drivers, &count, nullptr);
    format_count(state->overview_values[OVERVIEW_PEOPLE], size, status, count, "driver", "drivers");
    apl_driver_service_free_list(drivers);

    load_season_overview(state, team_id, state->overview_values[OVERVIEW_SEASONS], size);
    load_money_overview(state, team_id, state->overview_values[OVERVIEW_MONEY], size);

    apl_project *projects = nullptr;
    const apl_project_filter project_filter = {.team_id = team_id};
    status = apl_project_service_list(state->app, &project_filter, &projects, &count, nullptr);
    format_count(state->overview_values[OVERVIEW_DEVELOPMENT], size, status, count, "project",
                 "projects");
    apl_project_service_free_list(projects);

    apl_part_unit *units = nullptr;
    const apl_part_unit_filter unit_filter = {.team_id = team_id};
    status = apl_part_unit_service_list(state->app, &unit_filter, &units, &count, nullptr);
    format_count(state->overview_values[OVERVIEW_PARTS], size, status, count, "unit", "units");
    apl_part_unit_service_free_list(units);

    load_event_overview(state->app, team_id, state->overview_values[OVERVIEW_EVENTS], size);
}

static const char *const OVERVIEW_LABELS[OVERVIEW_ROW_COUNT] = {
    [OVERVIEW_PEOPLE] = "People",       [OVERVIEW_SEASONS] = "Seasons",
    [OVERVIEW_MONEY] = "Money balance", [OVERVIEW_DEVELOPMENT] = "Development",
    [OVERVIEW_PARTS] = "Parts",         [OVERVIEW_EVENTS] = "Events & Outcomes",
};

static const char *overview_label(const size_t index, const unsigned width)
{
    if (width < 32) {
        switch ((overview_row)index) {
        case OVERVIEW_MONEY:
            return "Money";
        case OVERVIEW_DEVELOPMENT:
            return apl_tui_section_short_label(APL_TUI_SECTION_DEVELOPMENT);
        case OVERVIEW_EVENTS:
            return apl_tui_section_short_label(APL_TUI_SECTION_EVENTS);
        default:
            break;
        }
    }
    return OVERVIEW_LABELS[index];
}

static void draw_overview_line(struct ncplane *const body, const int row, const unsigned width,
                               const char *const text)
{
    if (strlen(text) <= width) {
        apl_tui_frame_draw_line(body, row, text);
        return;
    }

    static const char ellipsis[] = "\xe2\x80\xa6";
    char clipped[OVERVIEW_LINE_SIZE + sizeof(ellipsis)];
    apl_text_copy(clipped, sizeof(clipped), text);
    const size_t length = apl_tui_text_truncate_utf8(clipped, width - 1);
    memcpy(clipped + length, ellipsis, sizeof(ellipsis));
    (void)ncplane_putstr_yx(body, row, 0, clipped);
}

void load_all_teams_overview(shell_state *const state)
{
    apl_team_service_free_list(state->overview_teams);
    state->overview_teams = nullptr;
    size_t count = 0;
    state->overview_teams_unavailable =
        apl_team_service_list(state->app, true, &state->overview_teams, &count, nullptr) != APL_OK;
    apl_tui_list_set_count(&state->list, count);
}

static bool draw_overview_scope(const shell_state *const state, struct ncplane *const body,
                                const unsigned width)
{
    apl_tui_frame_draw_line(body, 0, "Overview");
    if (state->screen == SHELL_SCREEN_OVERVIEW_ALL) {
        apl_tui_frame_draw_line(body, 1, "All teams (* active)");
        if (state->overview_teams_unavailable) {
            apl_tui_frame_draw_line(body, 2, "Teams unavailable.");
        } else if (state->list.count == 0) {
            apl_tui_frame_draw_line(body, 2, "No teams recorded.");
            apl_tui_frame_draw_line(body, 3, "Use Teams to add one.");
        }
        return state->list.count > 0;
    }
    if (active_team_id(state) == 0) {
        apl_tui_frame_draw_line(body, 1, "No active team.");
        apl_tui_frame_draw_line(body, 2, "Use Teams to create");
        apl_tui_frame_draw_line(body, 3, "or select a team.");
        return false;
    }

    char scope[sizeof(state->active_team.name) + sizeof("Active team: ")];
    (void)snprintf(scope, sizeof(scope), "Active team: %s", state->active_team.name);
    draw_overview_line(body, 1, width, scope);
    return true;
}

void draw_overview(shell_state *const state)
{
    struct ncplane *const body = apl_tui_frame_plane(&state->frame, APL_TUI_REGION_BODY);
    if (body == nullptr) {
        return;
    }
    const unsigned width = apl_tui_frame_layout(&state->frame)->body.cols;
    if (!draw_overview_scope(state, body, width)) {
        return;
    }

    const size_t visible = apl_tui_list_visible_count(&state->list);
    for (size_t row = 0; row < visible; ++row) {
        const size_t index = state->list.offset + row;
        const bool selected = index == state->list.selected;
        char line[OVERVIEW_LINE_SIZE];
        const char marker = selected ? '>' : ' ';
        if (state->screen == SHELL_SCREEN_OVERVIEW_ALL) {
            const apl_team *const team = &state->overview_teams[index];
            const char *const status = team->id == active_team_id(state)
                                           ? "* "
                                           : (team->meta.archived ? "Archived: " : "");
            (void)snprintf(line, sizeof(line), "%c %s%s", marker, status, team->name);
        } else {
            const char *const label = overview_label(index, width);
            (void)snprintf(line, sizeof(line), "%c %s: %s", marker, label,
                           state->overview_values[index]);
        }
        apl_tui_theme_apply(&state->theme, body,
                            selected && state->focus.region == APL_TUI_FOCUS_BODY
                                ? APL_TUI_ROLE_SELECTION
                                : APL_TUI_ROLE_BODY);
        draw_overview_line(body, (int)(FIRST_OVERVIEW_ROW + row), width, line);
    }
    apl_tui_theme_reset(body);
}

void handle_overview_input(shell_state *const state, const uint32_t id)
{
    if (handle_body_list_navigation(state, id) || id != NCKEY_ENTER || state->list.count == 0) {
        return;
    }
    if (state->screen == SHELL_SCREEN_OVERVIEW_ALL) {
        const apl_team team = state->overview_teams[state->list.selected];
        set_section(state, APL_TUI_SECTION_TEAMS);
        if (!apl_tui_dialog_active(&state->dialog)) {
            open_team_detail(state, team);
        }
        return;
    }
    switch ((overview_row)state->list.selected) {
    case OVERVIEW_PEOPLE:
        handle_menu_action(state, APL_TUI_MENU_ACTION_OPEN_PEOPLE);
        break;
    case OVERVIEW_SEASONS:
        handle_menu_action(state, APL_TUI_MENU_ACTION_OPEN_SEASONS);
        break;
    case OVERVIEW_MONEY:
        handle_menu_action(state, APL_TUI_MENU_ACTION_OPEN_MONEY);
        break;
    case OVERVIEW_DEVELOPMENT:
        set_section(state, APL_TUI_SECTION_DEVELOPMENT);
        break;
    case OVERVIEW_PARTS:
        set_section(state, APL_TUI_SECTION_PARTS);
        break;
    case OVERVIEW_EVENTS:
        set_section(state, APL_TUI_SECTION_EVENTS);
        break;
    case OVERVIEW_ROW_COUNT:
        break;
    }
}

void handle_overview_mouse(shell_state *const state, const uint32_t id, const unsigned body_row)
{
    if (id == NCKEY_SCROLL_UP) {
        apl_tui_list_move(&state->list, -APL_TUI_SCROLL_STEP);
    } else if (id == NCKEY_SCROLL_DOWN) {
        apl_tui_list_move(&state->list, APL_TUI_SCROLL_STEP);
    } else if (id == NCKEY_BUTTON1 && body_row >= FIRST_OVERVIEW_ROW) {
        const size_t row = body_row - FIRST_OVERVIEW_ROW;
        if (row < apl_tui_list_visible_count(&state->list)) {
            apl_tui_list_select(&state->list, state->list.offset + row);
            handle_overview_input(state, NCKEY_ENTER);
        }
    }
}
