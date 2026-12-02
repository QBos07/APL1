#include "tui/shell_internal.h"

static constexpr unsigned FIRST_OVERVIEW_ROW = 2;

unsigned overview_viewport_rows(const unsigned body_rows)
{
    return body_rows > FIRST_OVERVIEW_ROW + 1 ? body_rows - FIRST_OVERVIEW_ROW - 1 : 0;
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
    char *const people = state->overview_values[OVERVIEW_PEOPLE];
    if (apl_driver_service_list_for_team(state->app, team_id, false, &drivers, &count, nullptr) !=
        APL_OK) {
        (void)snprintf(people, sizeof(state->overview_values[0]), "Unavailable");
    } else if (count == 0) {
        (void)snprintf(people, sizeof(state->overview_values[0]), "No drivers");
    } else {
        (void)snprintf(people, sizeof(state->overview_values[0]), "%zu %s", count,
                       count == 1 ? "driver" : "drivers");
    }
    apl_driver_service_free_list(drivers);

    char *const seasons = state->overview_values[OVERVIEW_SEASONS];
    const size_t size = sizeof(state->overview_values[0]);
    apl_season selected = {};
    if (state->selected_season_id == 0) {
        (void)snprintf(seasons, size, "None selected");
    } else if (apl_season_service_get(state->app, team_id, state->selected_season_id, &selected,
                                      nullptr) != APL_OK) {
        (void)snprintf(seasons, size, "Unavailable");
    } else {
        (void)snprintf(seasons, size, "%s",
                       selected.meta.archived ? "None selected" : selected.label);
    }

    char *const money = state->overview_values[OVERVIEW_MONEY];
    apl_ledger_totals totals = {};
    if (state->active_team.currency[0] == '\0') {
        (void)snprintf(money, size, "Set currency");
    } else if (apl_ledger_service_totals(state->app, team_id, "", "", "", &totals, nullptr) !=
               APL_OK) {
        (void)snprintf(money, size, "Unavailable");
    } else if (totals.entry_count == 0) {
        (void)snprintf(money, size, "No entries");
    } else {
        (void)apl_money_format(&totals.balance, money, size);
    }
}

static const char *const OVERVIEW_LABELS[OVERVIEW_ROW_COUNT] = {
    [OVERVIEW_PEOPLE] = "People",
    [OVERVIEW_SEASONS] = "Seasons",
    [OVERVIEW_MONEY] = "Money",
};

void draw_overview(shell_state *const state)
{
    struct ncplane *const body = apl_tui_frame_plane(&state->frame, APL_TUI_REGION_BODY);
    if (body == nullptr) {
        return;
    }

    apl_tui_frame_draw_line(body, 0, "Overview");

    if (active_team_id(state) == 0) {
        apl_tui_frame_draw_line(body, 1, "No active team.");
        apl_tui_frame_draw_line(body, 2, "Use Teams to create");
        apl_tui_frame_draw_line(body, 3, "or select a team.");
        return;
    }

    char scope[sizeof(state->active_team.name) + sizeof("Active team: ")];
    (void)snprintf(scope, sizeof(scope), "Active team: %s", state->active_team.name);
    apl_tui_frame_draw_line(body, 1, scope);

    const size_t visible = apl_tui_list_visible_count(&state->list);
    for (size_t row = 0; row < visible; ++row) {
        const size_t index = state->list.offset + row;
        const bool selected = index == state->list.selected;
        char line[256];
        (void)snprintf(line, sizeof(line), "%c %s: %s", selected ? '>' : ' ',
                       OVERVIEW_LABELS[index], state->overview_values[index]);
        apl_tui_theme_apply(&state->theme, body,
                            selected && state->focus.region == APL_TUI_FOCUS_BODY
                                ? APL_TUI_ROLE_SELECTION
                                : APL_TUI_ROLE_BODY);
        apl_tui_frame_draw_line(body, (int)(FIRST_OVERVIEW_ROW + row), line);
    }
    apl_tui_theme_reset(body);
}

void handle_overview_input(shell_state *const state, const uint32_t id)
{
    if (handle_body_list_navigation(state, id) || id != NCKEY_ENTER || state->list.count == 0) {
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
