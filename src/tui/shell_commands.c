#include "tui/shell_internal.h"

#include <errno.h>

/* A route with CURRENT as its screen uses the current view. Other routes
 * either enter a root list or require the indicated parent record. */
#define SHELL_SCREEN_CURRENT SHELL_SCREEN_COUNT

typedef void (*window_handler)(shell_state *, uint32_t);

typedef struct window_command {
    bool registered;
    shell_screen screen;
    shell_screen list;
    window_handler handler;
    uint32_t key;
    apl_tui_menu_action menu;
} window_command;

static void next_view(shell_state *const state, const uint32_t key)
{
    (void)key;
    switch_section(state, true);
}

static void previous_view(shell_state *const state, const uint32_t key)
{
    (void)key;
    switch_section(state, false);
}

static void command_back(shell_state *const state, const uint32_t key)
{
    (void)key;
    handle_body_input(state, NCKEY_ESC);
}

static void command_parts_filter(shell_state *const state, const uint32_t key)
{
    if (state->screen == SHELL_SCREEN_PART_UNIT_LIST) {
        handle_part_unit_list_input(state, key);
        return;
    }
    if (state->screen != SHELL_SCREEN_PARTS_FITMENT) {
        set_section(state, APL_TUI_SECTION_PARTS);
    }
    if (!apl_tui_dialog_active(&state->dialog)) {
        handle_parts_fitment_input(state, key);
    }
}

static void command_cancel_batch(shell_state *const state, const uint32_t key)
{
    (void)key;
    if (!state->outcome_batch_active) {
        set_status_warning(state, "No outcome batch is open.");
        return;
    }
    handle_events_input(state, 'x');
}

static const window_command WINDOW_COMMANDS[APL_TUI_COMMAND_ID_COUNT] = {
#define WINDOW(id, name, args, summary, screen, list, handler, key, target, ...)                   \
    [APL_TUI_COMMAND_##id] = {true, SHELL_SCREEN_##screen,   SHELL_SCREEN_##list, handler,         \
                              key,  APL_TUI_MENU_ACTION_NONE},
#define MENU(id, name, summary, action)                                                            \
    [APL_TUI_COMMAND_##id] = {.registered = true, .menu = APL_TUI_MENU_ACTION_##action},
#define ALIAS_WINDOW(id, alias, ...) WINDOW(id, __VA_ARGS__)
#include "tui/command_routes.def"
#undef ALIAS_WINDOW
#undef MENU
#undef WINDOW
};

typedef struct list_window {
    shell_screen screen;
    apl_tui_section section;
    apl_tui_menu_action menu;
    uint32_t parts_key;
} list_window;

static const list_window LIST_WINDOWS[] = {
    {SHELL_SCREEN_TEAM_LIST, APL_TUI_SECTION_TEAMS, APL_TUI_MENU_ACTION_NONE, 0},
    {SHELL_SCREEN_SEASON_LIST, APL_TUI_SECTION_TEAMS, APL_TUI_MENU_ACTION_OPEN_SEASONS, 0},
    {SHELL_SCREEN_CAR_LIST, APL_TUI_SECTION_TEAMS, APL_TUI_MENU_ACTION_OPEN_CARS, 0},
    {SHELL_SCREEN_PEOPLE_LIST, APL_TUI_SECTION_PEOPLE, APL_TUI_MENU_ACTION_NONE, 0},
    {SHELL_SCREEN_HISTORY_LIST, APL_TUI_SECTION_HISTORY, APL_TUI_MENU_ACTION_NONE, 0},
    {SHELL_SCREEN_MONEY_LIST, APL_TUI_SECTION_MONEY, APL_TUI_MENU_ACTION_NONE, 0},
    {SHELL_SCREEN_BUDGET_LIST, APL_TUI_SECTION_MONEY, APL_TUI_MENU_ACTION_OPEN_BUDGETS, 0},
    {SHELL_SCREEN_PROJECT_LIST, APL_TUI_SECTION_DEVELOPMENT, APL_TUI_MENU_ACTION_NONE, 0},
    {SHELL_SCREEN_PARTS_FITMENT, APL_TUI_SECTION_PARTS, APL_TUI_MENU_ACTION_NONE, 0},
    {SHELL_SCREEN_PART_TYPE_LIST, APL_TUI_SECTION_PARTS, APL_TUI_MENU_ACTION_NONE, 'y'},
    {SHELL_SCREEN_PART_UNIT_LIST, APL_TUI_SECTION_PARTS, APL_TUI_MENU_ACTION_NONE, 'u'},
    {SHELL_SCREEN_EVENT_LIST, APL_TUI_SECTION_EVENTS, APL_TUI_MENU_ACTION_NONE, 0},
};

static bool ensure_command_screen(shell_state *const state, const shell_screen screen)
{
    if (screen == SHELL_SCREEN_CURRENT || screen == state->screen) {
        return true;
    }
    for (size_t index = 0; index < APL_COUNT_OF(LIST_WINDOWS); ++index) {
        const list_window *const window = &LIST_WINDOWS[index];
        if (screen != window->screen) {
            continue;
        }
        if (window->menu != APL_TUI_MENU_ACTION_NONE) {
            handle_menu_action(state, window->menu);
        } else {
            set_section(state, window->section);
            if (window->parts_key != 0 && !apl_tui_dialog_active(&state->dialog)) {
                handle_parts_fitment_input(state, window->parts_key);
            }
        }
        return state->screen == screen && !apl_tui_dialog_active(&state->dialog);
    }
    set_status_warning(state, "Open the parent record or view before running this command.");
    return false;
}

/* Only consider rows in the displayed scope. An absent ID cannot fall through
 * to the highlighted row, especially on a write or confirmation route. */
static int64_t command_row_id(const shell_state *const state, const size_t index)
{
#define ROW_ID(rows, count, member) ((index < (count)) ? (rows)[index].member : -1)
    switch (state->screen) {
    case SHELL_SCREEN_TEAM_LIST:
        return ROW_ID(state->teams, state->team_count, id);
    case SHELL_SCREEN_SEASON_LIST:
        return ROW_ID(state->seasons, state->season_count, id);
    case SHELL_SCREEN_CAR_LIST:
        return ROW_ID(state->cars, state->car_count, id);
    case SHELL_SCREEN_PEOPLE_LIST:
        return ROW_ID(state->drivers, state->driver_count, id);
    case SHELL_SCREEN_HISTORY_LIST:
        return ROW_ID(state->events, state->event_count, id);
    case SHELL_SCREEN_MONEY_LIST:
        return ROW_ID(state->entries, state->entry_count, id);
    case SHELL_SCREEN_BUDGET_LIST:
        return ROW_ID(state->budget_rows, state->budget_row_count, plan_id);
    case SHELL_SCREEN_PROJECT_LIST:
        return ROW_ID(state->projects, state->project_count, id);
    case SHELL_SCREEN_PART_UNIT_LIST:
        return ROW_ID(state->part_units, state->part_unit_count, id);
    case SHELL_SCREEN_PART_TYPE_LIST:
        return ROW_ID(state->part_types, state->part_type_count, id);
    case SHELL_SCREEN_EVENT_LIST:
        return ROW_ID(state->race_events, state->race_event_count, id);
    case SHELL_SCREEN_EVENT_DETAIL:
        return ROW_ID(state->race_event_detail.sessions, state->race_event_detail.session_count,
                      id);
    case SHELL_SCREEN_SESSION_DETAIL:
        return ROW_ID(state->race_session_detail.rows, state->race_session_detail.row_count,
                      driver.id);
    default:
        return -1;
    }
#undef ROW_ID
}

static int64_t positive_id(const char *const argument)
{
    if (!text_is_numeric(argument)) {
        return 0;
    }
    errno = 0;
    const int64_t value = strtoll(argument, nullptr, 10);
    return errno == 0 && value > 0 ? value : 0;
}

static bool select_command_row(shell_state *const state, const char *const argument)
{
    if (argument == nullptr) {
        if (command_row_id(state, state->list.selected) >= 0) {
            return true;
        }
        set_status_warning(state, "No row is selected in this view.");
        return false;
    }
    const int64_t id = positive_id(argument);
    if (id == 0) {
        set_status_error(state, "Use a positive numeric record ID.");
        return false;
    }
    for (size_t index = 0; command_row_id(state, index) >= 0; ++index) {
        if (command_row_id(state, index) == id) {
            apl_tui_list_select(&state->list, index);
            return true;
        }
    }
    set_status_warning(state, "No row with that ID is visible in this view's scope.");
    return false;
}

static void select_numbered_row(shell_state *const state, const char *const argument)
{
    if (argument != nullptr) {
        const int64_t row = positive_id(argument);
        if (row == 0 || (uint64_t)row > state->list.count) {
            set_status_warning(state, "Use a row number from 1 to %zu.", state->list.count);
            return;
        }
        apl_tui_list_select(&state->list, (size_t)row - 1);
    }
    if (state->list.count > 0) {
        set_status(state, "Selected row %zu of %zu.", state->list.selected + 1, state->list.count);
    } else {
        set_status_warning(state, "No rows are available in this view.");
    }
}

static bool prepare_target(shell_state *const state, const window_command *const route,
                           const char *const id)
{
    if (route->list == SHELL_SCREEN_CURRENT) {
        return ensure_command_screen(state, route->screen);
    }
    if (id == nullptr && state->screen == route->screen && route->list != route->screen) {
        return true;
    }
    const bool already_in_list = state->screen == route->list;
    if (!ensure_command_screen(state, route->list)) {
        return false;
    }
    if (!already_in_list && id == nullptr) {
        set_status_warning(state, "Select a row, then repeat the command or supply a record ID.");
        return false;
    }
    if (!select_command_row(state, id)) {
        return false;
    }
    if (route->list != route->screen) {
        handle_body_input(state, NCKEY_ENTER);
    }
    return state->screen == route->screen && !apl_tui_dialog_active(&state->dialog);
}

/* Apply options to the real dialog, then take its normal Save path when the
 * request is complete. Review/confirmation dialogs still require acceptance. */
void apply_command_form(shell_state *const state, const apl_tui_command_parse_result *const parsed)
{
    if (state->dialog.kind != APL_TUI_DIALOG_FORM || parsed->request.option_count == 0) {
        return;
    }
    const apl_tui_command_spec *const spec = parsed->spec;
    if (spec->option_count > state->dialog.form.field_count) {
        show_info_dialog(state, "Command error", "Command options do not match the form.");
        return;
    }
    bool complete = true;
    for (unsigned index = 0; index < state->dialog.form.field_count; ++index) {
        const char *const value =
            index < spec->option_count
                ? apl_tui_command_option_value(&parsed->request, spec->option_names[index])
                : nullptr;
        if (value != nullptr) {
            apl_tui_dialog_set_field_value(&state->dialog, index, value);
        }
        const apl_tui_dialog_field *const field = &state->dialog.form.fields[index];
        if (field->required && field->value[0] == '\0') {
            complete = false;
        }
    }
    if (complete) {
        const ncinput submit = {.id = NCKEY_ENTER};
        state->dialog.focus = state->dialog.form.field_count;
        handle_dialog_input(state, &submit);
    }
}

bool dispatch_window_command(shell_state *const state,
                             const apl_tui_command_parse_result *const parsed)
{
    const char *const id =
        parsed->request.positional_count > 0 ? parsed->request.positionals[0] : nullptr;
    if (parsed->request.id == APL_TUI_COMMAND_SELECT_ROW) {
        select_numbered_row(state, id);
        return true;
    }
    const window_command *const route = &WINDOW_COMMANDS[parsed->request.id];
    if (!route->registered) {
        return false;
    }
    apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
    if (route->menu != APL_TUI_MENU_ACTION_NONE) {
        handle_menu_action(state, route->menu);
        return true;
    }
    if (prepare_target(state, route, id) && route->handler != nullptr) {
        route->handler(state, route->key);
        apply_command_form(state, parsed);
    }
    return true;
}
