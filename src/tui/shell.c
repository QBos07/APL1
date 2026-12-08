#include "tui/shell.h"

#include <limits.h>
#include <notcurses/notcurses.h>
#include <stdarg.h>
#include <stdckdint.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app/car_service.h"
#include "app/driver_service.h"
#include "app/project_service.h"
#include "app/season_service.h"
#include "app/team_service.h"
#include "app/version.h"
#include "db/migrations.h"
#include "domain/ledger.h"
#include "domain/record.h"
#include "tui/action.h"
#include "tui/command.h"
#include "tui/command_line.h"
#include "tui/dialog.h"
#include "tui/focus.h"
#include "tui/frame.h"
#include "tui/input.h"
#include "tui/list.h"
#include "tui/menu.h"
#include "tui/navigation.h"
#include "tui/status.h"
#include "tui/text.h"
#include "tui/theme.h"

#include "tui/shell_internal.h"

static void open_current_list_record(shell_state *state);
static void handle_input(shell_state *state, const ncinput *input);

static void show_section(shell_state *const state, const apl_tui_section section,
                         const shell_screen overview_screen)
{
    const size_t tab = apl_tui_section_tab_index(section);
    if (tab == SIZE_MAX) {
        return;
    }
    state->history_return_pending = false;
    if (state->section == APL_TUI_SECTION_EVENTS)
        clear_outcome_batch(state);
    state->project_return_pending = false;
    state->parts_return_pending = false;
    state->part_unit_return_to_fitment = false;
    const apl_tui_section previous = state->section;
    shell_save_view_state(state, previous);
    state->section = section;
    shell_restore_view_state(state, section);
    apl_tui_list_select(&state->tabs, tab);
    apl_error error;
    apl_error_init(&error);
    switch (section) {
    case APL_TUI_SECTION_OVERVIEW:
        if (state->screen != overview_screen) {
            apl_tui_list_home(&state->list);
        }
        state->screen = overview_screen;
        if (overview_screen == SHELL_SCREEN_OVERVIEW_ALL) {
            load_all_teams_overview(state);
        } else {
            load_active_overview(state);
        }
        break;
    case APL_TUI_SECTION_TEAMS:
        if (refresh_teams(state, active_team_id(state), &error) != APL_OK) {
            show_error_dialog(state, &error);
        }
        state->screen = state->any_teams ? SHELL_SCREEN_TEAM_LIST : SHELL_SCREEN_WELCOME;
        break;
    case APL_TUI_SECTION_PEOPLE:
        state->screen = SHELL_SCREEN_PEOPLE_LIST;
        if (load_people(state, 0, &error) != APL_OK) {
            show_error_dialog(state, &error);
        }
        break;
    case APL_TUI_SECTION_EVENTS:
        state->screen = SHELL_SCREEN_EVENT_LIST;
        if (load_race_events(state, &error) != APL_OK) {
            show_error_dialog(state, &error);
        }
        break;
    case APL_TUI_SECTION_HISTORY:
        state->screen = SHELL_SCREEN_HISTORY_LIST;
        if (load_history(state, &error) != APL_OK) {
            show_error_dialog(state, &error);
        }
        break;
    case APL_TUI_SECTION_MONEY:
        state->screen = SHELL_SCREEN_MONEY_LIST;
        if (load_ledger(state, 0, &error) != APL_OK) {
            show_error_dialog(state, &error);
        }
        break;
    case APL_TUI_SECTION_DEVELOPMENT:
        state->screen = SHELL_SCREEN_PROJECT_LIST;
        if (load_projects(state, 0, &error) != APL_OK) {
            show_error_dialog(state, &error);
        }
        break;
    case APL_TUI_SECTION_PARTS:
        state->screen = SHELL_SCREEN_PARTS_FITMENT;
        if (!reload_parts_with_filters(state, &error)) {
            show_error_dialog(state, &error);
        }
        break;
    case APL_TUI_SECTION_SETTINGS:
    case APL_TUI_SECTION_COUNT:
        break;
    }
    sync_status_context(state);
}

void set_section(shell_state *const state, const apl_tui_section section)
{
    show_section(state, section, SHELL_SCREEN_OVERVIEW_ACTIVE);
}

void switch_section(shell_state *const state, const bool forward)
{
    set_section(state, forward ? apl_tui_section_next(state->section)
                               : apl_tui_section_previous(state->section));
}

static bool format_database_path(const char *const path, char *const buffer, const size_t size)
{
    size_t length = 0;
    for (const unsigned char *cursor = (const unsigned char *)path; *cursor != '\0'; ++cursor) {
        if (*cursor < ' ' || *cursor == 0x7f) {
            const int written =
                snprintf(buffer + length, size - length, "\\x%02X", (unsigned)*cursor);
            if (written < 0 || (size_t)written >= size - length) {
                return false;
            }
            length += (size_t)written;
        } else {
            if (length + 1 >= size) {
                return false;
            }
            buffer[length++] = (char)*cursor;
        }
    }
    buffer[length] = '\0';
    return true;
}

static void show_reference_dialog(shell_state *const state, const char *const title,
                                  const char *const message, const apl_tui_message_wrap wrap)
{
    show_info_dialog(state, title, message);
    state->dialog.message_wrap = wrap;
}

static size_t latest_schema_version(void)
{
    size_t count = 0;
    (void)apl_db_migrations_list(&count);
    return count; /* Compiled migrations are contiguous and start at 1. */
}

static void show_database_information(shell_state *const state)
{
    const apl_db_connection *const db = state->app != nullptr ? &state->app->db : nullptr;
    const char *const path = apl_db_filename(db);
    const bool open = apl_db_handle(db) != nullptr;
    const size_t expected = latest_schema_version();
    char message[APL_TUI_DIALOG_MESSAGE_MAX];
    int version = 0;
    apl_error error;
    apl_error_init(&error);
    if (!open) {
        (void)snprintf(message, sizeof(message), "Schema version:\nUnavailable\n\nPath:\n");
    } else if (apl_db_current_version(db, &version, &error) != APL_OK) {
        (void)snprintf(message, sizeof(message), "Schema version:\nUnavailable: %s\n\nPath:\n",
                       apl_error_message(&error));
    } else {
        const char *const status = version == (int)expected  ? "Migrations current"
                                   : version < (int)expected ? "Migrations pending"
                                                             : "Schema too new";
        (void)snprintf(message, sizeof(message), "Schema version: %d\n%s\n\nPath:\n", version,
                       status);
    }

    const size_t length = strlen(message);
    char details[192];
    (void)snprintf(details, sizeof(details),
                   "\n\nConnection\n%s\nExpected schema: %zu\n\nChoose a file with:\n"
                   "apl1 --database <path>",
                   open ? "Open (SQLite)" : "Closed", expected);
    if (!format_database_path(path != nullptr ? path : "Unavailable", message + length,
                              sizeof(message) - length - strlen(details))) {
        (void)snprintf(message + length, sizeof(message) - length,
                       "Unavailable: too long to display.");
    }
    (void)apl_tui_text_append(message, sizeof(message), details);
    show_reference_dialog(state, "Database information", message, APL_TUI_MESSAGE_LITERAL);
}

void handle_menu_action(shell_state *const state, const apl_tui_menu_action action)
{
    switch (action) {
    case APL_TUI_MENU_ACTION_OVERVIEW_ACTIVE:
        set_section(state, APL_TUI_SECTION_OVERVIEW);
        set_status(state, "Active team overview.");
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
        return;
    case APL_TUI_MENU_ACTION_OVERVIEW_ALL:
        show_section(state, APL_TUI_SECTION_OVERVIEW, SHELL_SCREEN_OVERVIEW_ALL);
        set_status(state, "Team comparison. * marks the active team.");
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
        return;
    case APL_TUI_MENU_ACTION_OPEN_PEOPLE:
        state->people_all_teams = false;
        set_section(state, APL_TUI_SECTION_PEOPLE);
        set_status(state, "People: drivers associated with the active team.");
        return;
    case APL_TUI_MENU_ACTION_OPEN_SEASONS: {
        apl_error error;
        apl_error_init(&error);
        if (state->section != APL_TUI_SECTION_TEAMS) {
            set_section(state, APL_TUI_SECTION_TEAMS);
        }
        state->screen = SHELL_SCREEN_SEASON_LIST;
        if (load_seasons(state, 0, &error) != APL_OK) {
            show_error_dialog(state, &error);
        } else {
            sync_status_context(state);
            set_status(state, "Seasons/periods for the active team.");
        }
        return;
    }
    case APL_TUI_MENU_ACTION_OPEN_CARS: {
        apl_error error;
        apl_error_init(&error);
        if (state->section != APL_TUI_SECTION_TEAMS) {
            set_section(state, APL_TUI_SECTION_TEAMS);
        }
        state->screen = SHELL_SCREEN_CAR_LIST;
        if (load_cars(state, 0, &error) != APL_OK) {
            show_error_dialog(state, &error);
        } else {
            sync_status_context(state);
            set_status(state, "Cars/chassis for the active team.");
        }
        return;
    }
    case APL_TUI_MENU_ACTION_OPEN_MONEY: {
        set_section(state, APL_TUI_SECTION_MONEY);
        set_status(state, "Money ledger for the active team.");
        return;
    }
    case APL_TUI_MENU_ACTION_OPEN_BUDGETS: {
        apl_error error;
        apl_error_init(&error);
        if (state->section != APL_TUI_SECTION_MONEY) {
            set_section(state, APL_TUI_SECTION_MONEY);
        }
        state->budget_project_filter = 0;
        state->screen = SHELL_SCREEN_BUDGET_LIST;
        if (load_budget_report(state, &error) != APL_OK) {
            show_error_dialog(state, &error);
        } else {
            sync_status_context(state);
            set_status(state, "Budget report: planned versus recorded actual spending.");
        }
        return;
    }
    case APL_TUI_MENU_ACTION_DATABASE_INFO:
        show_database_information(state);
        return;
    case APL_TUI_MENU_ACTION_HELP_KEYBOARD:
        show_reference_dialog(
            state, "Keyboard & mouse",
            "Navigate\n"
            "F10: focus the menu bar\n"
            "Tab / Shift+Tab: cycle focus\n"
            ", / .: switch views\n"
            "t or F2: choose the active team\n\n"
            "Select and open\n"
            "Arrows: move selection\n"
            "Enter: open or confirm\n"
            "Esc: close or go back\n"
            "Click tabs, menu items and key hints. Double-click a team in Teams to open it.\n"
            "Wheel or Up/Down: scroll this help\n\n"
            "Run a command\n"
            ": opens the command line\n"
            "Tab: complete; Up/Down: recall\n"
            ":help lists commands\n\n"
            "Quit\n"
            "q exits from the main screen.",
            APL_TUI_MESSAGE_WORDS);
        return;
    case APL_TUI_MENU_ACTION_HELP_COMMANDS: {
        char help[APL_TUI_COMMAND_HELP_MAX];
        apl_tui_command_registry_help(help, sizeof(help));
        show_info_dialog(state, "Command help", help);
        return;
    }
    case APL_TUI_MENU_ACTION_ABOUT: {
        char version[128];
        apl1_version_info(version, sizeof(version));
        char message[768];
        (void)snprintf(message, sizeof(message),
                       "%s\n"
                       "Local Formula 1 team management\n\n"
                       "What you can track\n"
                       "Keep drivers and seasons, money, development, parts, and race outcomes "
                       "in one local SQLite database. History shows recorded changes.\n\n"
                       "Start here\n"
                       "Create or select a team in Teams, then open its Overview. "
                       "Use Compare teams for balances, projects, and events across teams.\n\n"
                       "Your records\n"
                       "apl1 uses the data you enter. It does not generate schedules, results, "
                       "or missing facts.",
                       version);
        show_reference_dialog(state, "About apl1", message, APL_TUI_MESSAGE_WORDS);
        return;
    }
    case APL_TUI_MENU_ACTION_VERSION: {
        char message[512];
        (void)snprintf(message, sizeof(message),
                       "Application\n%s %s\nBuild: %s\nSchema support: %zu\n\n"
                       "Runtime libraries\nSQLite: %s\nNotcurses: %s",
                       apl1_application_name(), apl1_version_string(), apl1_build_type(),
                       latest_schema_version(), sqlite3_libversion(), notcurses_version());
        show_reference_dialog(state, "Version information", message, APL_TUI_MESSAGE_WORDS);
        return;
    }
    case APL_TUI_MENU_ACTION_NONE:
        break;
    }
}

static unsigned keys_button_start(const unsigned columns)
{
    constexpr unsigned KEY_LABEL_WIDTH = 6; /* "[Keys]" */
    return (columns > KEY_LABEL_WIDTH + 2) ? columns - KEY_LABEL_WIDTH - 1 : columns;
}

static unsigned quit_button_start(const unsigned columns)
{
    const unsigned keys = keys_button_start(columns);
    return (keys > 7) ? keys - 7 : keys;
}

static void draw_window_bar(shell_state *const state)
{
    struct ncplane *const plane = apl_tui_frame_plane(&state->frame, APL_TUI_REGION_WINDOW);
    const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
    if (plane == nullptr || layout == nullptr) {
        return;
    }
    apl_tui_theme_apply(&state->theme, plane, APL_TUI_ROLE_WINDOW_BAR);
    for (unsigned column = 0; column < layout->window.cols; ++column) {
        (void)ncplane_putchar_yx(plane, 0, (int)column, ' ');
    }
    for (size_t index = 0; index < APL_TUI_MENU_GROUP_COUNT; ++index) {
        const apl_tui_menu_group group = (apl_tui_menu_group)index;
        const bool focused =
            state->focus.region == APL_TUI_FOCUS_WINDOW &&
            (state->menu.open ? state->menu.group == group : state->menu.group_focus == group);
        apl_tui_theme_apply(&state->theme, plane,
                            focused ? APL_TUI_ROLE_WINDOW_FOCUS : APL_TUI_ROLE_WINDOW_BAR);
        apl_tui_frame_draw_text(plane, 0, (int)apl_tui_menu_heading_offset(group),
                                apl_tui_menu_group_label(group));
    }
    if (layout->window.cols > 55) {
        apl_tui_theme_apply(&state->theme, plane, APL_TUI_ROLE_WINDOW_FOCUS);
        apl_tui_frame_draw_text(plane, 0, (int)quit_button_start(layout->window.cols), "[Quit]");
        apl_tui_frame_draw_text(plane, 0, (int)keys_button_start(layout->window.cols), "[Keys]");
    }
    apl_tui_theme_reset(plane);
}

static void draw_menu_popup(shell_state *const state)
{
    if (!state->menu.open) {
        return;
    }
    struct ncplane *const popup = apl_tui_frame_popup(&state->frame);
    if (popup == nullptr) {
        return;
    }
    unsigned rows = 0;
    unsigned cols = 0;
    ncplane_dim_yx(popup, &rows, &cols);
    if (rows < 3 || cols < 4) {
        return;
    }

    apl_tui_theme_apply(&state->theme, popup, APL_TUI_ROLE_MENU);
    for (unsigned y = 0; y < rows; ++y) {
        for (unsigned x = 0; x < cols; ++x) {
            (void)ncplane_putchar_yx(popup, (int)y, (int)x, ' ');
        }
    }

    for (unsigned x = 1; x + 1 < cols; ++x) {
        (void)ncplane_putchar_yx(popup, 0, (int)x, '-');
        (void)ncplane_putchar_yx(popup, (int)(rows - 1), (int)x, '-');
    }
    for (unsigned y = 1; y + 1 < rows; ++y) {
        (void)ncplane_putchar_yx(popup, (int)y, 0, '|');
        (void)ncplane_putchar_yx(popup, (int)y, (int)(cols - 1), '|');
    }
    (void)ncplane_putchar_yx(popup, 0, 0, '+');
    (void)ncplane_putchar_yx(popup, 0, (int)(cols - 1), '+');
    (void)ncplane_putchar_yx(popup, (int)(rows - 1), 0, '+');
    (void)ncplane_putchar_yx(popup, (int)(rows - 1), (int)(cols - 1), '+');

    const size_t count = apl_tui_menu_item_count(state->menu.group);
    for (size_t index = 0; index < count && index + 1 < rows - 1; ++index) {
        const apl_tui_menu_item *const item = apl_tui_menu_item_at(state->menu.group, index);
        const bool focused = index == state->menu.item_focus;
        char line[160];
        (void)snprintf(line, sizeof(line), "%c %s", focused ? '>' : ' ', item->label);
        apl_tui_theme_apply(&state->theme, popup,
                            !item->enabled
                                ? APL_TUI_ROLE_MENU_DISABLED
                                : (focused ? APL_TUI_ROLE_MENU_FOCUS : APL_TUI_ROLE_MENU));
        apl_tui_frame_draw_text(popup, (int)(index + 1), 1, line);
    }
    apl_tui_theme_reset(popup);
}

static void draw_tab_rail(shell_state *const state)
{
    struct ncplane *const rail = apl_tui_frame_plane(&state->frame, APL_TUI_REGION_TABS);
    const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
    if (rail == nullptr || layout == nullptr) {
        return;
    }

    const bool compact = layout->mode == APL_TUI_LAYOUT_COMPACT;
    const unsigned content_rows = (layout->tabs.rows > layout->team_switcher.rows)
                                      ? layout->tabs.rows - layout->team_switcher.rows
                                      : layout->tabs.rows;
    apl_tui_list_set_viewport_rows(&state->tabs, content_rows);
    const size_t tab = apl_tui_section_tab_index(state->section);
    if (tab != SIZE_MAX) {
        apl_tui_list_select(&state->tabs, tab);
    }

    const size_t visible = apl_tui_list_visible_count(&state->tabs);
    for (size_t offset = 0; offset < visible && offset < content_rows; ++offset) {
        const size_t index = state->tabs.offset + offset;
        const apl_tui_section section = apl_tui_section_tab_at(index);
        if (section == APL_TUI_SECTION_COUNT) {
            break;
        }
        const bool active = section == state->section;
        const bool focused = state->focus.region == APL_TUI_FOCUS_TABS && !state->team_focus &&
                             index == state->tabs.selected;
        const char *const label =
            compact ? apl_tui_section_short_label(section) : apl_tui_section_label(section);
        char line[64];
        (void)snprintf(line, sizeof(line), "%c%c %s", active ? '*' : ' ', focused ? '>' : ' ',
                       label);
        apl_tui_theme_apply(&state->theme, rail,
                            focused
                                ? APL_TUI_ROLE_TAB_FOCUS
                                : (active ? APL_TUI_ROLE_TAB_ACTIVE : APL_TUI_ROLE_TAB_INACTIVE));
        apl_tui_frame_draw_line(rail, (int)offset, line);
    }
    apl_tui_theme_reset(rail);
}

static void draw_team_switcher(shell_state *const state)
{
    struct ncplane *const rail = apl_tui_frame_plane(&state->frame, APL_TUI_REGION_TABS);
    const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
    if (rail == nullptr || layout == nullptr || layout->team_switcher.rows == 0) {
        return;
    }
    const unsigned start_row = layout->team_switcher.y - layout->tabs.y;
    const unsigned rows = layout->team_switcher.rows;
    const bool focused = state->focus.region == APL_TUI_FOCUS_TABS && state->team_focus;

    apl_tui_theme_apply(&state->theme, rail, focused ? APL_TUI_ROLE_TEAM_FOCUS : APL_TUI_ROLE_TEAM);
    if (rows >= 2) {
        apl_tui_frame_draw_line(rail, (int)start_row, "----------------------");
    }
    char line[APL_TUI_STATUS_TEAM_MAX + 16];
    (void)snprintf(line, sizeof(line), "%cTeam: %s", focused ? '>' : ' ',
                   active_status_has_team(state->active_status) ? state->active_team.name
                                                                : "(none)");
    apl_tui_frame_draw_line(rail, (int)(start_row + rows - 1), line);
    apl_tui_theme_reset(rail);
}

static const char *context_key_hint(const shell_state *const state)
{
    if (state->section == APL_TUI_SECTION_OVERVIEW && state->list.count > 0) {
        return "Enter open | Up/Down";
    }
    if (state->section == APL_TUI_SECTION_PEOPLE) {
        return (state->screen == SHELL_SCREEN_PERSON_DETAIL)
                   ? "m membership | d end | e edit | x archive | Esc back"
                   : "n new | Enter open | m membership | a archived | A all teams";
    }
    if (state->section == APL_TUI_SECTION_HISTORY) {
        return "/ search | a scope | f entity | g action | d dates | c clear | Enter detail";
    }
    if (state->section == APL_TUI_SECTION_EVENTS) {
        if (state->screen == SHELL_SCREEN_OUTCOME_REVIEW)
            return "Up/Down review | h/l text | Enter edit | s save | x cancel";
        if (state->outcome_batch_active)
            return "a stage row | r review | x cancel batch | Esc back";
        if (state->screen == SHELL_SCREEN_OUTCOME_HISTORY)
            return "Up/Down correction | v before/after | h/l scroll text | Esc";
        if (state->screen == SHELL_SCREEN_EVENT_LIST)
            return "n new event | f filters | c clear | Enter open | Esc back";
        if (state->screen == SHELL_SCREEN_EVENT_DETAIL)
            return "n new session | e edit event | s edit session | Enter open | Esc back";
        return "a enter/edit | b batch | u summary | Enter history | Esc";
    }
    if (state->section == APL_TUI_SECTION_DEVELOPMENT) {
        if (state->screen == SHELL_SCREEN_PROJECT_DETAIL) {
            return "u update | e edit | x archive | c cost | b budgets | Enter linked cost | "
                   "Esc projects";
        }
        return "n new | Enter open | f filters | a archived | c clear";
    }
    if (state->section == APL_TUI_SECTION_PARTS) {
        if (state->screen == SHELL_SCREEN_PART_UNIT_DETAIL) {
            return "i install | r remove | p repair | d dispose | R replace | c linked cost | e edit | "
                   "x archive | Esc register";
        }
        if (state->screen == SHELL_SCREEN_PART_TYPE_DETAIL) {
            return "e edit | x archive | n add unit | Esc types";
        }
        if (state->screen == SHELL_SCREEN_PART_TYPE_LIST) {
            return "n type | u units | Enter open | a archived";
        }
        if (state->screen == SHELL_SCREEN_PART_UNIT_LIST) {
            return "n unit | y types | Enter open | f filters | a archived | C clear";
        }
        return "n unit | u units | y types | Enter open | f filters | C clear";
    }
    if (state->section == APL_TUI_SECTION_MONEY) {
        if (state->screen == SHELL_SCREEN_MONEY_DETAIL) {
            return "c correct | Esc ledger";
        }
        if (state->screen == SHELL_SCREEN_BUDGET_LIST) {
            return "n plan | Enter edit | x archive | a archived | d dates | F category | c clear | "
                   "Esc ledger";
        }
        return "i income | x expense | o opening | u currency | b budgets | d dates | g kind | "
               "F category | / search/dates | c clear";
    }
    if (state->section != APL_TUI_SECTION_TEAMS) {
        return ", . views | : commands | m menu | q quit";
    }
    switch (state->screen) {
    case SHELL_SCREEN_WELCOME:
        return "n new team | q quit | : commands";
    case SHELL_SCREEN_TEAM_LIST:
        return "n new | Enter open | s switch | a archived";
    case SHELL_SCREEN_TEAM_DETAIL:
        return "e edit | x archive | o seasons | c cars | p people | f money | s switch";
    case SHELL_SCREEN_SEASON_LIST:
        return "n new | Enter open | a archived | Esc team";
    case SHELL_SCREEN_SEASON_DETAIL:
        return "e edit | x archive | s select | Esc seasons";
    case SHELL_SCREEN_CAR_LIST:
        return "n new | Enter open | a archived | Esc team";
    case SHELL_SCREEN_CAR_DETAIL:
        return "e edit | x archive | Esc cars";
    case SHELL_SCREEN_HISTORY_LIST:
        return "Enter detail | o open | a team | f type | d preset | D dates | c clear";
    case SHELL_SCREEN_COUNT:
    case SHELL_SCREEN_OVERVIEW_ACTIVE:
    case SHELL_SCREEN_OVERVIEW_ALL:
    case SHELL_SCREEN_PEOPLE_LIST:
    case SHELL_SCREEN_PERSON_DETAIL:
    case SHELL_SCREEN_MONEY_LIST:
    case SHELL_SCREEN_MONEY_DETAIL:
    case SHELL_SCREEN_BUDGET_LIST:
    case SHELL_SCREEN_PROJECT_LIST:
    case SHELL_SCREEN_PROJECT_DETAIL:
    case SHELL_SCREEN_PARTS_FITMENT:
    case SHELL_SCREEN_PART_TYPE_LIST:
    case SHELL_SCREEN_PART_TYPE_DETAIL:
    case SHELL_SCREEN_PART_UNIT_LIST:
    case SHELL_SCREEN_PART_UNIT_DETAIL:
    case SHELL_SCREEN_EVENT_LIST:
    case SHELL_SCREEN_EVENT_DETAIL:
    case SHELL_SCREEN_SESSION_DETAIL:
    case SHELL_SCREEN_OUTCOME_HISTORY:
    case SHELL_SCREEN_OUTCOME_REVIEW:
        break;
    }
    return ", . views | : commands | m menu | q quit";
}

static bool has_search_hints(const shell_state *const state)
{
    return state->screen == SHELL_SCREEN_TEAM_LIST || state->screen == SHELL_SCREEN_PEOPLE_LIST;
}

static const char *key_hint_actions(const shell_state *const state)
{
    return has_search_hints(state) ? "/ search | C clear | n new | a archived | Enter open"
                                   : context_key_hint(state);
}

static const char *people_scope_prefix(const shell_state *const state)
{
    return state->screen == SHELL_SCREEN_PEOPLE_LIST && state->people_all_teams ? "All teams | "
                                                                                : "";
}

static void format_key_hint_line(const shell_state *const state, char *const out,
                                 const size_t out_size)
{
    if (has_search_hints(state)) {
        const bool people = state->screen == SHELL_SCREEN_PEOPLE_LIST;
        const char *const query = people ? state->people_search : state->team_search;
        const size_t count = people ? state->driver_count : state->team_count;
        (void)snprintf(out, out_size, "%s%s | Search: %s | %zu results", people_scope_prefix(state),
                       key_hint_actions(state), query[0] ? query : "(none)", count);
        return;
    }
    (void)snprintf(out, out_size, "Keys: %s", key_hint_actions(state));
}

static void draw_key_hints(shell_state *const state)
{
    struct ncplane *const body = apl_tui_frame_plane(&state->frame, APL_TUI_REGION_BODY);
    const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
    if (body == nullptr || layout == nullptr || layout->body.rows == 0) {
        return;
    }
    char line[320];
    format_key_hint_line(state, line, sizeof(line));
    apl_tui_theme_apply(&state->theme, body,
                        state->focus.region == APL_TUI_FOCUS_BODY ? APL_TUI_ROLE_TAB_FOCUS
                                                                  : APL_TUI_ROLE_MUTED);
    apl_tui_frame_draw_line(body, (int)(layout->body.rows - 1), line);
    apl_tui_theme_reset(body);
}

/** Draw dialog text while preserving explicit newlines and blank lines.
 *
 * The regular word wrapper treats newlines as spaces, which turns command help
 * into an unreadable paragraph. Each logical line is wrapped independently so
 * headings and grouped entries stay on their own rows. */
static int draw_dialog_block(struct ncplane *const plane, const int row, const int col,
                             const int limit, const unsigned width, const char *const text)
{
    if (plane == nullptr || text == nullptr || width == 0) {
        return 0;
    }
    int current = row;
    const char *cursor = text;
    while (*cursor != '\0' && current < limit) {
        const char *const newline = strchr(cursor, '\n');
        size_t length = (newline != nullptr) ? (size_t)(newline - cursor) : strlen(cursor);
        if (length > 0) {
            char line[APL_TUI_DIALOG_MESSAGE_MAX];
            if (length >= sizeof(line)) {
                length = sizeof(line) - 1;
            }
            memcpy(line, cursor, length);
            line[length] = '\0';
            const unsigned used = apl_tui_frame_draw_wrapped(plane, current, col, width, line);
            current += (used > 0) ? (int)used : 1;
        } else {
            ++current;
        }
        if (newline == nullptr) {
            break;
        }
        cursor = newline + 1;
    }
    return current - row;
}

static void draw_dialog_message_line(struct ncplane *const overlay, const int row,
                                     const unsigned cols, const char *const message)
{
    if (overlay == nullptr || message == nullptr || cols <= 5) {
        return;
    }
    char line[APL_TUI_DIALOG_MESSAGE_MAX];
    (void)snprintf(line, sizeof(line), "%.*s", (int)(cols - 5), message);
    apl_tui_frame_draw_text(overlay, row, 2, line);
}

static void draw_reference_message(struct ncplane *const overlay, shell_state *const state,
                                   const int limit, const unsigned width)
{
    apl_tui_dialog *const dialog = &state->dialog;
    apl_tui_dialog_set_message_viewport(dialog, width, limit > 2 ? (unsigned)(limit - 2) : 0);
    const char *cursor = apl_tui_dialog_visible_message(dialog);
    char line[APL_TUI_DIALOG_MESSAGE_MAX];
    for (int row = 2; row < limit && *cursor != '\0'; ++row) {
        size_t length = 0;
        const char *const next = apl_tui_dialog_message_row(dialog, cursor, &length);
        const bool heading =
            cursor == dialog->message ||
            (cursor - dialog->message >= 2 && cursor[-1] == '\n' && cursor[-2] == '\n');
        apl_tui_theme_apply(&state->theme, overlay,
                            heading ? APL_TUI_ROLE_DIALOG_TITLE : APL_TUI_ROLE_DIALOG);
        memcpy(line, cursor, length);
        line[length] = '\0';
        (void)ncplane_putstr_yx(overlay, row, 2, line);
        cursor = next;
    }
}

static void draw_dialog(shell_state *const state)
{
    struct ncplane *const overlay = apl_tui_frame_overlay(&state->frame);
    if (overlay == nullptr) {
        return;
    }
    unsigned rows = 0;
    unsigned cols = 0;
    ncplane_dim_yx(overlay, &rows, &cols);
    if (rows < 3 || cols < 4) {
        return;
    }

    apl_tui_theme_apply(&state->theme, overlay, APL_TUI_ROLE_DIALOG);
    for (unsigned y = 0; y < rows; ++y) {
        for (unsigned x = 0; x < cols; ++x) {
            (void)ncplane_putchar_yx(overlay, (int)y, (int)x, ' ');
        }
    }

    apl_tui_theme_apply(&state->theme, overlay, APL_TUI_ROLE_DIALOG_TITLE);
    const int title_column = state->dialog.message_wrap != APL_TUI_MESSAGE_LOGICAL &&
                                     strlen(state->dialog.title) == cols - 2
                                 ? 1
                                 : 2;
    apl_tui_frame_draw_text(overlay, 1, title_column, state->dialog.title);
    apl_tui_theme_apply(&state->theme, overlay, APL_TUI_ROLE_DIALOG);
    if (state->dialog.kind == APL_TUI_DIALOG_CHOICE) {
        draw_dialog_message_line(overlay, 2, cols, state->dialog.message);
    }

    const int button_row = (int)rows - 2;
    const bool compact_buttons = cols < APL_TUI_DIALOG_STANDARD_BUTTON_COLS;
    switch (state->dialog.kind) {
    case APL_TUI_DIALOG_FORM: {
        apl_tui_dialog *const dialog = &state->dialog;
        const bool has_error = rows > 4 && dialog->form.validation[0] != '\0';
        const char *guidance = dialog->message;
        char validation_hint[48];
        if (has_error) {
            apl_tui_dialog_set_message_viewport(dialog, cols - 4, 1);
            if (dialog->message_max_offset > 0) {
                (void)snprintf(validation_hint, sizeof(validation_hint), "PgUp/Dn err %u/%u",
                               dialog->message_offset + 1, dialog->message_max_offset + 1);
                guidance = validation_hint;
            }
        }
        draw_dialog_message_line(overlay, 2, cols, guidance);
        const apl_tui_dialog_field_range visible =
            apl_tui_dialog_form_viewport(&state->dialog, rows);
        for (unsigned index = visible.first; index < visible.end; ++index) {
            const unsigned row = APL_TUI_DIALOG_CONTENT_ROW + index - visible.first;
            const apl_tui_dialog_field *const field = &state->dialog.form.fields[index];
            const bool focused = state->dialog.focus == index;
            size_t label_size = strlen(field->label);
            if (compact_buttons) {
                const char *const hint = strstr(field->label, " (");
                if (hint != nullptr) {
                    label_size = (size_t)(hint - field->label);
                }
            }
            char line[APL_TUI_DIALOG_FIELD_LABEL_MAX + APL_TUI_DIALOG_FIELD_VALUE_MAX + 24];
            (void)snprintf(line, sizeof(line), "%c %.*s: %s%s%s", focused ? '>' : ' ',
                           (int)label_size, field->label, field->value,
                           focused ? "\xe2\x96\x88" : "", field->invalid ? "  !" : "");
            apl_tui_theme_apply(&state->theme, overlay,
                                field->invalid
                                    ? APL_TUI_ROLE_ERROR
                                    : (focused ? APL_TUI_ROLE_SELECTION : APL_TUI_ROLE_BODY));
            apl_tui_frame_draw_text(overlay, (int)row, 2, line);
        }
        if (has_error) {
            const char *const text = apl_tui_dialog_visible_message(dialog);
            size_t length = 0;
            (void)apl_tui_dialog_message_row(dialog, text, &length);
            char line[APL_TUI_DIALOG_VALIDATION_MAX];
            memcpy(line, text, length);
            line[length] = '\0';
            apl_tui_theme_apply(&state->theme, overlay, APL_TUI_ROLE_ERROR);
            apl_tui_frame_draw_text(overlay, (int)rows - 3, 2, line);
        }
        apl_tui_theme_apply(&state->theme, overlay,
                            state->dialog.focus == state->dialog.form.field_count
                                ? APL_TUI_ROLE_SELECTION
                                : APL_TUI_ROLE_DIALOG);
        apl_tui_frame_draw_text(overlay, button_row, 2, "[ Save ]");
        apl_tui_theme_apply(&state->theme, overlay,
                            state->dialog.focus == state->dialog.form.field_count + 1
                                ? APL_TUI_ROLE_SELECTION
                                : APL_TUI_ROLE_DIALOG);
        apl_tui_frame_draw_text(overlay, button_row,
                                compact_buttons ? (int)APL_TUI_DIALOG_COMPACT_BUTTON_COLUMN : 14,
                                "[ Cancel ]");
        break;
    }
    case APL_TUI_DIALOG_CHOICE: {
        const unsigned visible = apl_tui_dialog_visible_options(&state->dialog, rows);
        apl_tui_dialog_set_viewport_rows(&state->dialog, visible);
        for (unsigned offset = 0; offset < visible; ++offset) {
            const unsigned index = state->dialog.choice.option_offset + offset;
            const apl_tui_dialog_option *const option =
                apl_tui_dialog_option_at(&state->dialog, index);
            if (option == nullptr) {
                break;
            }
            const bool focused = state->dialog.focus == index;
            char line[APL_TUI_DIALOG_OPTION_LABEL_MAX + 8];
            (void)snprintf(line, sizeof(line), "%c%c %s", focused ? '>' : ' ',
                           option->active ? '*' : ' ', option->label);
            apl_tui_theme_apply(&state->theme, overlay,
                                !option->enabled
                                    ? APL_TUI_ROLE_MENU_DISABLED
                                    : (focused ? APL_TUI_ROLE_SELECTION : APL_TUI_ROLE_BODY));
            apl_tui_frame_draw_text(overlay, (int)(APL_TUI_DIALOG_CONTENT_ROW + offset), 2, line);
        }
        apl_tui_theme_apply(&state->theme, overlay, APL_TUI_ROLE_MUTED);
        apl_tui_frame_draw_text(overlay, button_row, 2,
                                "Up/Down select   Enter choose   Esc cancel");
        break;
    }
    case APL_TUI_DIALOG_CONFIRM: {
        (void)draw_dialog_block(overlay, 2, 2, button_row, cols - 4,
                                apl_tui_dialog_visible_message(&state->dialog));
        apl_tui_theme_apply(&state->theme, overlay,
                            state->dialog.focus == 0 ? APL_TUI_ROLE_SELECTION
                                                     : APL_TUI_ROLE_DIALOG);
        apl_tui_frame_draw_text(overlay, button_row, 2,
                                compact_buttons ? "[Cancel]" : "[ Cancel ]");
        apl_tui_theme_apply(&state->theme, overlay,
                            state->dialog.focus == 1 ? APL_TUI_ROLE_SELECTION
                                                     : APL_TUI_ROLE_DIALOG);
        apl_tui_frame_draw_text(overlay, button_row,
                                compact_buttons ? (int)APL_TUI_DIALOG_COMPACT_BUTTON_COLUMN : 15,
                                compact_buttons ? "[Confirm]" : "[ Confirm ]");
        break;
    }
    case APL_TUI_DIALOG_ERROR: {
        if (state->dialog.message_wrap != APL_TUI_MESSAGE_LOGICAL) {
            draw_reference_message(overlay, state, button_row, cols - 4);
        } else {
            (void)draw_dialog_block(overlay, 2, 2, button_row, cols - 4,
                                    apl_tui_dialog_visible_message(&state->dialog));
        }
        apl_tui_theme_apply(&state->theme, overlay, APL_TUI_ROLE_SELECTION);
        apl_tui_frame_draw_text(overlay, button_row, 2, "[ OK ]");
        if (state->dialog.message_wrap != APL_TUI_MESSAGE_LOGICAL) {
            if (state->dialog.message_max_offset > 0) {
                apl_tui_frame_draw_text(overlay, button_row, 9, "Up/Down");
            }
        } else if (strchr(state->dialog.message, '\n') != nullptr) {
            apl_tui_frame_draw_text(overlay, button_row, 12, "Up/Down scroll");
        }
        break;
    }
    case APL_TUI_DIALOG_NONE:
        break;
    }

    /* Draw the frame last so long values can never overwrite its edges. */
    apl_tui_theme_apply(&state->theme, overlay, APL_TUI_ROLE_DIALOG);
    for (unsigned x = 1; x + 1 < cols; ++x) {
        (void)ncplane_putchar_yx(overlay, 0, (int)x, '-');
        (void)ncplane_putchar_yx(overlay, (int)(rows - 1), (int)x, '-');
    }
    for (unsigned y = 1; y + 1 < rows; ++y) {
        (void)ncplane_putchar_yx(overlay, (int)y, 0, '|');
        (void)ncplane_putchar_yx(overlay, (int)y, (int)(cols - 1), '|');
    }
    (void)ncplane_putchar_yx(overlay, 0, 0, '+');
    (void)ncplane_putchar_yx(overlay, 0, (int)(cols - 1), '+');
    (void)ncplane_putchar_yx(overlay, (int)(rows - 1), 0, '+');
    (void)ncplane_putchar_yx(overlay, (int)(rows - 1), (int)(cols - 1), '+');

    apl_tui_theme_reset(overlay);
}

static void draw_screen(shell_state *const state)
{
    draw_window_bar(state);
    draw_tab_rail(state);
    draw_team_switcher(state);

    if (state->section == APL_TUI_SECTION_OVERVIEW) {
        draw_overview(state);
    } else if (state->section == APL_TUI_SECTION_PEOPLE) {
        if (state->screen == SHELL_SCREEN_PERSON_DETAIL) {
            draw_person_detail(state);
        } else {
            draw_people_list(state);
        }
    } else if (state->section == APL_TUI_SECTION_EVENTS) {
        draw_events_screen(state);
    } else if (state->section == APL_TUI_SECTION_HISTORY) {
        draw_history_list(state);
    } else if (state->section == APL_TUI_SECTION_DEVELOPMENT) {
        if (state->screen == SHELL_SCREEN_PROJECT_DETAIL) {
            draw_project_detail(state);
        } else {
            draw_project_list(state);
        }
    } else if (state->section == APL_TUI_SECTION_MONEY) {
        if (state->screen == SHELL_SCREEN_MONEY_DETAIL) {
            draw_money_detail(state);
        } else if (state->screen == SHELL_SCREEN_BUDGET_LIST) {
            draw_budget_list(state);
        } else {
            draw_money_list(state);
        }
    } else if (state->section == APL_TUI_SECTION_PARTS) {
        switch (state->screen) {
        case SHELL_SCREEN_PART_TYPE_LIST:
            draw_part_type_list(state);
            break;
        case SHELL_SCREEN_PART_TYPE_DETAIL:
            draw_part_type_detail(state);
            break;
        case SHELL_SCREEN_PART_UNIT_LIST:
            draw_part_unit_list(state);
            break;
        case SHELL_SCREEN_PART_UNIT_DETAIL:
            draw_part_unit_detail(state);
            break;
        default:
            draw_parts_fitment(state);
            break;
        }
    } else if (state->section == APL_TUI_SECTION_TEAMS) {
        switch (state->screen) {
        case SHELL_SCREEN_WELCOME:
            draw_welcome(state);
            break;
        case SHELL_SCREEN_TEAM_LIST:
            draw_team_list(state);
            break;
        case SHELL_SCREEN_TEAM_DETAIL:
            draw_team_detail(state);
            break;
        case SHELL_SCREEN_SEASON_LIST:
            draw_season_list(state);
            break;
        case SHELL_SCREEN_SEASON_DETAIL:
            draw_season_detail(state);
            break;
        case SHELL_SCREEN_CAR_LIST:
            draw_car_list(state);
            break;
        case SHELL_SCREEN_CAR_DETAIL:
            draw_car_detail(state);
            break;
        case SHELL_SCREEN_COUNT:
        case SHELL_SCREEN_OVERVIEW_ACTIVE:
        case SHELL_SCREEN_OVERVIEW_ALL:
        case SHELL_SCREEN_PEOPLE_LIST:
        case SHELL_SCREEN_PERSON_DETAIL:
        case SHELL_SCREEN_HISTORY_LIST:
        case SHELL_SCREEN_MONEY_LIST:
        case SHELL_SCREEN_MONEY_DETAIL:
        case SHELL_SCREEN_BUDGET_LIST:
        case SHELL_SCREEN_PROJECT_LIST:
        case SHELL_SCREEN_PROJECT_DETAIL:
        case SHELL_SCREEN_PARTS_FITMENT:
        case SHELL_SCREEN_PART_TYPE_LIST:
        case SHELL_SCREEN_PART_TYPE_DETAIL:
        case SHELL_SCREEN_PART_UNIT_LIST:
        case SHELL_SCREEN_PART_UNIT_DETAIL:
        case SHELL_SCREEN_EVENT_LIST:
        case SHELL_SCREEN_EVENT_DETAIL:
        case SHELL_SCREEN_SESSION_DETAIL:
        case SHELL_SCREEN_OUTCOME_HISTORY:
        case SHELL_SCREEN_OUTCOME_REVIEW:
            break;
        }
    }

    draw_key_hints(state);

    struct ncplane *const status = apl_tui_frame_plane(&state->frame, APL_TUI_REGION_STATUS);
    const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
    if (status != nullptr && layout != nullptr) {
        apl_tui_style_role role = APL_TUI_ROLE_BODY;
        char line[768];
        if (apl_tui_command_line_is_open(&state->command_line)) {
            role = APL_TUI_ROLE_SELECTION;
            apl_tui_theme_apply(&state->theme, status, role);
            for (unsigned column = 0; column < layout->status.cols; ++column) {
                (void)ncplane_putchar_yx(status, 0, (int)column, ' ');
            }
            (void)apl_tui_command_line_render(&state->command_line, layout->status.cols, line,
                                              sizeof(line));
            apl_tui_frame_draw_line(status, 0, line);
            apl_tui_theme_reset(status);
        } else {
            if (state->focus.region == APL_TUI_FOCUS_STATUS) {
                role = APL_TUI_ROLE_TAB_FOCUS;
            } else if (state->status.message[0] != '\0') {
                switch (state->status.level) {
                case APL_TUI_STATUS_SUCCESS:
                    role = APL_TUI_ROLE_SUCCESS;
                    break;
                case APL_TUI_STATUS_WARNING:
                    role = APL_TUI_ROLE_WARNING;
                    break;
                case APL_TUI_STATUS_ERROR:
                    role = APL_TUI_ROLE_ERROR;
                    break;
                case APL_TUI_STATUS_INFO:
                    break;
                }
            }
            apl_tui_theme_apply(&state->theme, status, role);
            for (unsigned column = 0; column < layout->status.cols; ++column) {
                (void)ncplane_putchar_yx(status, 0, (int)column, ' ');
            }
            (void)apl_tui_status_render(&state->status, layout->status.cols, line, sizeof(line));
            apl_tui_frame_draw_line(status, 0, line);
            apl_tui_theme_reset(status);
        }
    }

    draw_menu_popup(state);

    if (apl_tui_dialog_active(&state->dialog)) {
        draw_dialog(state);
    }
}

static void update_command_suggestion(shell_state *const state)
{
    char suggestion[APL_TUI_COMMAND_SUGGESTION_MAX];
    apl_tui_command_complete(state->command_line.text, suggestion, sizeof(suggestion));
    if (strcmp(suggestion, state->command_line.text) == 0) {
        suggestion[0] = '\0';
    }
    apl_tui_command_line_set_suggestion(&state->command_line, suggestion);
}

static bool command_suggestion_applicable(const shell_state *const state)
{
    const char *const suggestion = state->command_line.suggestion;
    return suggestion[0] != '\0' && strcmp(suggestion, state->command_line.text) != 0 &&
           strstr(suggestion, " | ") == nullptr && strchr(suggestion, '<') == nullptr &&
           strchr(suggestion, '[') == nullptr;
}

static void open_command_line(shell_state *const state)
{
    if (apl_tui_dialog_active(&state->dialog)) {
        return;
    }
    apl_tui_command_line_open(&state->command_line);
    apl_tui_focus_push(&state->focus, APL_TUI_FOCUS_COMMAND);
    update_command_suggestion(state);
    set_status(state, "Enter runs the command; Esc cancels. Command history is session-local.");
}

static void close_command_line(shell_state *const state)
{
    apl_tui_command_line_close(&state->command_line);
    apl_tui_focus_pop(&state->focus);
}

static void copy_pending_membership_add(shell_state *const state,
                                        const apl_tui_action *const action)
{
    (void)snprintf(state->pending_start, sizeof(state->pending_start), "%s",
                   action->membership_add.start);
    (void)snprintf(state->pending_end, sizeof(state->pending_end), "%s",
                   action->membership_add.end);
    (void)snprintf(state->pending_role, sizeof(state->pending_role), "%s",
                   action->membership_add.role);
    (void)snprintf(state->pending_notes, sizeof(state->pending_notes), "%s",
                   action->membership_add.notes);
}

static bool command_open_membership_end(shell_state *const state, const int64_t driver_id,
                                        const char *const proposed_end, apl_error *const error)
{
    apl_driver driver = {};
    if (apl_driver_service_get(state->app, driver_id, &driver, error) != APL_OK) {
        return false;
    }
    open_person_detail(state, driver);
    return apl_tui_dialog_active(&state->dialog) ||
           open_current_membership_end(state, proposed_end, error);
}

/** Resolve a driver by id/name/unique prefix. Returns true when the command was
 *  handled (detail/form opened or an explicit choice presented). */
static bool dispatch_driver_target(shell_state *const state, const char *const target,
                                   const int mode, const apl_tui_action *const action,
                                   apl_error *const error)
{
    apl_driver *drivers = nullptr;
    size_t count = 0;
    if (apl_driver_service_list(state->app, true, &drivers, &count, error) != APL_OK) {
        return false;
    }
    const bool numeric = text_is_numeric(target);
    const int64_t target_id = numeric ? strtoll(target, nullptr, 10) : 0;
    size_t matches = 0;
    size_t first_exact = SIZE_MAX;
    size_t first_prefix = SIZE_MAX;
    for (size_t index = 0; index < count; ++index) {
        if (numeric) {
            if (drivers[index].id == target_id) {
                matches = 1;
                first_exact = index;
                break;
            }
            continue;
        }
        if (apl_tui_text_equal_ci(drivers[index].name, target)) {
            if (first_exact == SIZE_MAX) {
                first_exact = index;
            }
            ++matches;
        } else if (apl_tui_text_starts_with_ci(drivers[index].name, target)) {
            if (first_prefix == SIZE_MAX) {
                first_prefix = index;
            }
        }
    }
    size_t chosen = SIZE_MAX;
    if (matches == 1) {
        chosen = first_exact;
    } else if (!numeric && matches == 0 && first_prefix != SIZE_MAX) {
        size_t prefix_count = 0;
        for (size_t index = 0; index < count; ++index) {
            if (apl_tui_text_starts_with_ci(drivers[index].name, target) &&
                !apl_tui_text_equal_ci(drivers[index].name, target)) {
                ++prefix_count;
                chosen = index;
            }
        }
        if (prefix_count > 1) {
            chosen = SIZE_MAX;
        }
    }

    if (chosen != SIZE_MAX) {
        const int64_t driver_id = drivers[chosen].id;
        apl_driver_service_free_list(drivers);
        if (mode == 1 || mode == 3) {
            copy_pending_membership_add(state, action);
            if (mode == 1) {
                open_membership_add_dialog(state, driver_id, state->pending_start,
                                           state->pending_end, state->pending_role,
                                           state->pending_notes);
                return true;
            }
            state->dialog_driver_id = driver_id;
            state->section = APL_TUI_SECTION_PEOPLE;
            if (!perform_membership_add(state, action->membership_add.start,
                                        action->membership_add.end, action->membership_add.role,
                                        action->membership_add.notes, error)) {
                return false;
            }
            return true;
        }
        if (mode == 2 || mode == 4) {
            return command_open_membership_end(state, driver_id, action->membership_end.end, error);
        }
        apl_driver driver = {};
        if (apl_driver_service_get(state->app, driver_id, &driver, error) != APL_OK) {
            return false;
        }
        open_person_detail(state, driver);
        return true;
    }

    if (matches > 1 || (!numeric && first_prefix != SIZE_MAX)) {
        size_t candidate_count = 0;
        for (size_t index = 0; index < count; ++index) {
            const bool match = matches > 1
                                   ? apl_tui_text_equal_ci(drivers[index].name, target)
                                   : apl_tui_text_starts_with_ci(drivers[index].name, target);
            if (match) {
                drivers[candidate_count++] = drivers[index];
            }
        }
        if (mode == 1 || mode == 3) {
            copy_pending_membership_add(state, action);
        } else if (mode == 2 || mode == 4) {
            (void)snprintf(state->pending_end, sizeof(state->pending_end), "%s",
                           action->membership_end.end);
        }
        open_driver_choice(state, drivers, candidate_count,
                           (mode == 3)   ? 1
                           : (mode == 4) ? 2
                                         : mode);
        apl_driver_service_free_list(drivers);
        return true;
    }

    apl_driver_service_free_list(drivers);
    apl_error_set(error, APL_ERR_NOT_FOUND, "no driver matches '%s'", target);
    return false;
}

static void activate_season(shell_state *const state, const apl_season season)
{
    state->season_detail = season;
    state->section = APL_TUI_SECTION_TEAMS;
    state->screen = SHELL_SCREEN_SEASON_DETAIL;
    handle_season_detail_input(state, 's');
}

void finish_season_picker(shell_state *const state, const apl_tui_dialog_result result)
{
    const unsigned selected = apl_tui_dialog_selected_option(&state->dialog);
    if (result == APL_TUI_DIALOG_DISMISSED || selected == UINT_MAX) {
        close_shell_dialog(state);
        set_status(state, "Season selection cancelled.");
        return;
    }
    const int64_t id = state->dialog_choice_ids[selected];
    close_shell_dialog(state);
    apl_season season = {};
    apl_error error;
    apl_error_init(&error);
    if (apl_season_service_get(state->app, active_team_id(state), id, &season, &error) != APL_OK) {
        show_error_dialog(state, &error);
        return;
    }
    activate_season(state, season);
}

static bool dispatch_season_select(shell_state *const state, const char *const target,
                                   apl_error *const error)
{
    char normalized[APL_REFERENCE_LABEL_MAX];
    const apl_status status = apl_reference_optional_normalize(target, "season target", normalized,
                                                               sizeof(normalized), error);
    if (status != APL_OK) {
        return false;
    }
    const int64_t team_id = active_team_id(state);
    apl_season *seasons = nullptr;
    size_t count = 0;
    if (apl_season_service_list(state->app, team_id, true, &seasons, &count, error) != APL_OK) {
        return false;
    }
    const bool numeric = text_is_numeric(normalized);
    const int64_t target_id = numeric ? strtoll(normalized, nullptr, 10) : 0;
    size_t exact = 0, prefixes = 0;
    size_t choice = SIZE_MAX, prefix_choice = SIZE_MAX;
    for (size_t index = 0; index < count; ++index) {
        if (numeric ? seasons[index].id == target_id
                    : apl_tui_text_equal_ci(seasons[index].label, normalized)) {
            ++exact;
            choice = index;
        } else if (!numeric && apl_tui_text_starts_with_ci(seasons[index].label, normalized)) {
            ++prefixes;
            prefix_choice = index;
        }
    }
    const size_t matches = exact > 0 ? exact : prefixes;
    if (matches > 1) {
        apl_tui_dialog_open_choice(&state->dialog, "Choose a season",
                                   "Several active-team seasons match. Choose a stable ID.");
        for (size_t index = 0; index < count; ++index) {
            const bool match = exact > 0
                                   ? apl_tui_text_equal_ci(seasons[index].label, normalized)
                                   : apl_tui_text_starts_with_ci(seasons[index].label, normalized);
            if (!match) {
                continue;
            }
            char label[APL_TUI_DIALOG_OPTION_LABEL_MAX];
            (void)snprintf(label, sizeof(label), "#%lld %.120s", (long long)seasons[index].id,
                           seasons[index].label);
            const unsigned option = apl_tui_dialog_add_option(&state->dialog, label, true, false);
            if (option == UINT_MAX) {
                break;
            }
            state->dialog_choice_ids[option] = seasons[index].id;
        }
        state->dialog_context = SHELL_DIALOG_CONTEXT_SEASON_PICKER;
        apl_tui_focus_push(&state->focus, APL_TUI_FOCUS_DIALOG);
    } else if (matches == 1) {
        activate_season(state, seasons[exact > 0 ? choice : prefix_choice]);
    } else {
        apl_error_set(error, APL_ERR_NOT_FOUND, "no season matches '%s'; use its label or id",
                      normalized);
    }
    apl_season_service_free_list(seasons);
    return matches > 0;
}

static bool dispatch_car_show(shell_state *const state, const char *const target,
                              apl_error *const error)
{
    const int64_t team_id = active_team_id(state);
    apl_car *cars = nullptr;
    size_t count = 0;
    if (apl_car_service_list(state->app, team_id, true, &cars, &count, error) != APL_OK) {
        return false;
    }
    const bool numeric = text_is_numeric(target);
    const int64_t target_id = numeric ? strtoll(target, nullptr, 10) : 0;
    size_t matches = 0;
    apl_car chosen = {};
    for (size_t index = 0; index < count; ++index) {
        if ((numeric && cars[index].id == target_id) ||
            (!numeric && apl_tui_text_equal_ci(cars[index].label, target))) {
            chosen = cars[index];
            ++matches;
        }
    }
    apl_car_service_free_list(cars);
    if (matches != 1) {
        apl_error_set(error, APL_ERR_NOT_FOUND, "no unique car matches '%s'", target);
        return false;
    }
    state->car_detail = chosen;
    state->section = APL_TUI_SECTION_TEAMS;
    state->screen = SHELL_SCREEN_CAR_DETAIL;
    sync_status_context(state);
    set_status(state, "Car %s. e edit, x archive, Esc back.", chosen.label);
    return true;
}

static bool dispatch_project_show(shell_state *const state, const char *const target,
                                  apl_error *const error)
{
    apl_project_filter filter = {.team_id = active_team_id(state), .include_archived = true};
    apl_project *projects = nullptr;
    size_t count = 0;
    if (apl_project_service_list(state->app, &filter, &projects, &count, error) != APL_OK) {
        return false;
    }
    const bool numeric = text_is_numeric(target);
    const int64_t target_id = numeric ? strtoll(target, nullptr, 10) : 0;
    size_t matches = 0;
    apl_project chosen = {};
    for (size_t index = 0; index < count; ++index) {
        if ((numeric && projects[index].id == target_id) ||
            (!numeric && apl_tui_text_equal_ci(projects[index].title, target))) {
            chosen = projects[index];
            ++matches;
        }
    }
    apl_project_service_free_list(projects);
    if (matches != 1) {
        apl_error_set(error, APL_ERR_NOT_FOUND, "no unique project matches '%s'", target);
        return false;
    }
    open_project_detail(state, chosen);
    return true;
}

static void execute_command_line(shell_state *const state)
{
    if (apl_tui_command_line_empty(&state->command_line)) {
        close_command_line(state);
        return;
    }

    char line[APL_TUI_COMMAND_LINE_TEXT_MAX];
    (void)snprintf(line, sizeof(line), "%s", state->command_line.text);
    apl_tui_command_line_add_history(&state->command_line, line);
    close_command_line(state);
    execute_shell_command(state, line);
}

void execute_shell_command(shell_state *const state, const char *const line)
{
    const apl_tui_command_parse_result parsed = apl_tui_command_parse(line);
    if (parsed.status == APL_TUI_COMMAND_EMPTY) {
        return;
    }
    apl_tui_status_clear_message(&state->status);

    if (parsed.status == APL_TUI_COMMAND_INCOMPLETE && parsed.spec != nullptr &&
        parsed.spec->id == APL_TUI_COMMAND_TEAM_CREATE) {
        const char *const notes = apl_tui_command_option_value(&parsed.request, "notes");
        open_create_dialog(state, "", (notes != nullptr) ? notes : "");
        set_status(state, "Team name is missing; complete the form.");
        return;
    }
    if (parsed.status == APL_TUI_COMMAND_INCOMPLETE && parsed.spec != nullptr &&
        parsed.spec->id == APL_TUI_COMMAND_TEAM_SWITCH) {
        open_team_picker(state);
        return;
    }
    if (parsed.status == APL_TUI_COMMAND_INCOMPLETE && parsed.spec != nullptr &&
        parsed.spec->id == APL_TUI_COMMAND_SEASON_SELECT) {
        if (state->screen == SHELL_SCREEN_SEASON_DETAIL) {
            handle_season_detail_input(state, 's');
        } else {
            handle_menu_action(state, APL_TUI_MENU_ACTION_OPEN_SEASONS);
        }
        return;
    }
    if (parsed.status != APL_TUI_COMMAND_OK) {
        char message[APL_TUI_COMMAND_ERROR_MAX + APL_TUI_COMMAND_SUGGESTION_MAX + 4];
        (void)snprintf(message, sizeof(message), "%s %s", parsed.error, parsed.suggestion);
        set_status_error(state, "%s", message);
        show_info_dialog(state, "Command error", message);
        return;
    }
    if (dispatch_window_command(state, &parsed)) {
        return;
    }

    apl_error error;
    apl_error_init(&error);
    apl_tui_action action = {};
    if (apl_tui_action_from_request(&parsed.request, &action, &error) != APL_OK) {
        set_status_from_error(state, "Command failed", &error);
        show_info_dialog(state, "Command error", apl_error_message(&error));
        return;
    }

    switch (action.kind) {
    case APL_TUI_ACTION_SWITCH_SECTION:
        if (action.section == APL_TUI_SECTION_SETTINGS) {
            handle_menu_action(state, APL_TUI_MENU_ACTION_DATABASE_INFO);
            return;
        }
        if (parsed.request.id == APL_TUI_COMMAND_OVERVIEW) {
            handle_menu_action(state, APL_TUI_MENU_ACTION_OVERVIEW_ACTIVE);
            return;
        }
        set_section(state, action.section);
        set_status(state, "View: %s", apl_tui_section_label(action.section));
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
        return;
    case APL_TUI_ACTION_OVERVIEW_ALL:
        handle_menu_action(state, APL_TUI_MENU_ACTION_OVERVIEW_ALL);
        return;
    case APL_TUI_ACTION_OPEN_TEAM_LIST:
        set_section(state, APL_TUI_SECTION_TEAMS);
        set_status(state, "Teams");
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
        return;
    case APL_TUI_ACTION_OPEN_TEAM_PICKER:
        open_team_picker(state);
        return;
    case APL_TUI_ACTION_OPEN_TEAM_CREATE_FORM:
        open_create_form(state);
        return;
    case APL_TUI_ACTION_CREATE_TEAM_DIRECT:
        if (!perform_create(state, action.team_create.name, action.team_create.notes, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_TEAM_SWITCH_TARGET: {
        apl_team *teams = nullptr;
        size_t count = 0;
        if (apl_team_service_list(state->app, true, &teams, &count, &error) != APL_OK) {
            show_error_dialog(state, &error);
            return;
        }
        bool numeric = action.target[0] != '\0';
        for (const char *cursor = action.target; *cursor != '\0'; ++cursor) {
            if (*cursor < '0' || *cursor > '9') {
                numeric = false;
                break;
            }
        }
        const int64_t target_id = numeric ? strtoll(action.target, nullptr, 10) : 0;

        apl_team chosen = {};
        bool found = false;
        unsigned prefix_matches = 0;
        for (size_t index = 0; index < count; ++index) {
            if (numeric && teams[index].id == target_id) {
                chosen = teams[index];
                found = true;
                break;
            }
            if (!numeric && apl_tui_text_equal_ci(teams[index].name, action.target)) {
                chosen = teams[index];
                found = true;
                break;
            }
            if (!numeric && apl_tui_text_starts_with_ci(teams[index].name, action.target)) {
                ++prefix_matches;
                chosen = teams[index];
            }
        }
        if (!found && !numeric && prefix_matches == 1) {
            found = true;
        } else if (!found && !numeric && prefix_matches > 1) {
            apl_team_service_free_list(teams);
            set_status_warning(state, "Multiple teams match '%s'; choose one.", action.target);
            open_team_picker(state);
            return;
        }
        apl_team_service_free_list(teams);

        if (!found) {
            set_status_error(state, "No team matches '%s'.", action.target);
            char message[APL_TUI_COMMAND_ERROR_MAX];
            (void)snprintf(message, sizeof(message), "No team matches '%.180s'.", action.target);
            show_info_dialog(state, "Team not found", message);
            return;
        }
        if (chosen.meta.archived) {
            set_status_warning(state, "Archived team '%s' cannot be active.", chosen.name);
            show_info_dialog(state, "Archived team",
                             "Archived teams cannot be the active workspace.");
            return;
        }
        if (active_status_has_team(state->active_status) && state->active_team.id == chosen.id) {
            set_status(state, "Team '%s' is already active.", chosen.name);
            return;
        }
        perform_set_active(state, chosen.id, &error);
        if (!apl_error_is_success(&error)) {
            show_error_dialog(state, &error);
        }
        return;
    }
    case APL_TUI_ACTION_OPEN_DRIVER_LIST:
        state->people_all_teams = false;
        set_section(state, APL_TUI_SECTION_PEOPLE);
        state->screen = SHELL_SCREEN_PEOPLE_LIST;
        set_status(state, "People: drivers associated with the active team.");
        return;
    case APL_TUI_ACTION_OPEN_DRIVER_CREATE_FORM:
        open_driver_dialog(state, false, action.driver_create.name, action.driver_create.short_name,
                           action.driver_create.notes);
        return;
    case APL_TUI_ACTION_CREATE_DRIVER_DIRECT:
        if (!perform_driver_create(state, action.driver_create.name,
                                   action.driver_create.short_name, action.driver_create.notes,
                                   &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_DRIVER_SHOW:
        if (!dispatch_driver_target(state, action.target, 0, &action, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_MEMBERSHIP_ADD_FORM: {
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before adding a membership.");
            return;
        }
        copy_pending_membership_add(state, &action);
        if (action.membership_add.driver[0] != '\0') {
            if (!dispatch_driver_target(state, action.membership_add.driver, 1, &action, &error)) {
                show_error_dialog(state, &error);
            }
            return;
        }
        if (state->screen == SHELL_SCREEN_PERSON_DETAIL) {
            open_membership_add_dialog(state, state->driver_detail.id, state->pending_start,
                                       state->pending_end, state->pending_role,
                                       state->pending_notes);
            return;
        }
        apl_driver *drivers = nullptr;
        size_t count = 0;
        if (apl_driver_service_list_for_team(state->app, active_team_id(state), false, &drivers,
                                             &count, &error) != APL_OK) {
            show_error_dialog(state, &error);
            return;
        }
        if (count == 0) {
            apl_driver_service_free_list(drivers);
            show_info_dialog(state, "No drivers",
                             "Create a driver profile first, then add a team membership.");
            return;
        }
        if (count == 1) {
            const int64_t driver_id = drivers[0].id;
            apl_driver_service_free_list(drivers);
            open_membership_add_dialog(state, driver_id, state->pending_start, state->pending_end,
                                       state->pending_role, state->pending_notes);
            return;
        }
        open_driver_choice(state, drivers, count, 1);
        apl_driver_service_free_list(drivers);
        return;
    }
    case APL_TUI_ACTION_CREATE_MEMBERSHIP_DIRECT:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before adding a membership.");
            return;
        }
        if (!dispatch_driver_target(state, action.membership_add.driver, 3, &action, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_MEMBERSHIP_END_FORM: {
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before ending a membership.");
            return;
        }
        (void)snprintf(state->pending_end, sizeof(state->pending_end), "%s",
                       action.membership_end.end);
        if (action.membership_end.driver[0] != '\0') {
            if (!dispatch_driver_target(state, action.membership_end.driver, 2, &action, &error)) {
                show_error_dialog(state, &error);
            }
            return;
        }
        if (state->screen == SHELL_SCREEN_PERSON_DETAIL) {
            if (!open_current_membership_end(state, state->pending_end, &error)) {
                show_error_dialog(state, &error);
            }
            return;
        }
        apl_driver *drivers = nullptr;
        size_t count = 0;
        if (apl_driver_service_list_for_team(state->app, active_team_id(state), false, &drivers,
                                             &count, &error) != APL_OK) {
            show_error_dialog(state, &error);
            return;
        }
        if (count == 0) {
            apl_driver_service_free_list(drivers);
            show_info_dialog(state, "No drivers",
                             "There are no active-team drivers with a membership to end.");
            return;
        }
        if (count == 1) {
            const int64_t driver_id = drivers[0].id;
            apl_driver_service_free_list(drivers);
            if (!command_open_membership_end(state, driver_id, state->pending_end, &error)) {
                show_error_dialog(state, &error);
            }
            return;
        }
        open_driver_choice(state, drivers, count, 2);
        apl_driver_service_free_list(drivers);
        return;
    }
    case APL_TUI_ACTION_END_MEMBERSHIP_DIRECT:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before ending a membership.");
            return;
        }
        if (!dispatch_driver_target(state, action.membership_end.driver, 4, &action, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_SEASON_LIST:
        handle_menu_action(state, APL_TUI_MENU_ACTION_OPEN_SEASONS);
        return;
    case APL_TUI_ACTION_OPEN_SEASON_CREATE_FORM:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before creating a season.");
            return;
        }
        open_season_dialog(state, false, action.season_create.label, action.season_create.start,
                           action.season_create.end, action.season_create.notes);
        return;
    case APL_TUI_ACTION_CREATE_SEASON_DIRECT:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before creating a season.");
            return;
        }
        if (!perform_season_create(state, action.season_create.label, action.season_create.start,
                                   action.season_create.end, action.season_create.notes, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_SEASON_SELECT_TARGET:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before selecting a season.");
            return;
        }
        if (!dispatch_season_select(state, action.target, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_CAR_LIST:
        handle_menu_action(state, APL_TUI_MENU_ACTION_OPEN_CARS);
        return;
    case APL_TUI_ACTION_OPEN_CAR_CREATE_FORM:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before creating a car.");
            return;
        }
        open_car_dialog(state, false, action.car_create.label, action.car_create.chassis,
                        action.car_create.notes);
        return;
    case APL_TUI_ACTION_CREATE_CAR_DIRECT:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before creating a car.");
            return;
        }
        if (!perform_car_create(state, action.car_create.label, action.car_create.chassis,
                                action.car_create.notes, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_CAR_SHOW:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before opening a car.");
            return;
        }
        if (!dispatch_car_show(state, action.target, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_PROJECT_LIST:
        set_section(state, APL_TUI_SECTION_DEVELOPMENT);
        if (!apl_tui_dialog_active(&state->dialog)) {
            set_status(state, "Projects for the active team.");
        }
        return;
    case APL_TUI_ACTION_OPEN_PROJECT_CREATE_FORM:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before creating a project.");
            return;
        }
        open_project_create_form_prefilled(
            state, action.project_create.title, action.project_create.category,
            action.project_create.description, action.project_create.status,
            action.project_create.target_date, action.project_create.actual_date,
            action.project_create.season, action.project_create.car, action.project_create.notes);
        return;
    case APL_TUI_ACTION_CREATE_PROJECT_DIRECT:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before creating a project.");
            return;
        }
        if (!perform_project_create(
                state, action.project_create.title, action.project_create.category,
                action.project_create.description, action.project_create.status,
                action.project_create.target_date, action.project_create.actual_date,
                action.project_create.season, action.project_create.car,
                action.project_create.notes, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_PROJECT_SHOW:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before opening a project.");
            return;
        }
        if (!dispatch_project_show(state, action.target, &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_PROJECT_EDIT_FORM:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before editing a project.");
            return;
        }
        if (!dispatch_project_show(state, action.target, &error)) {
            show_error_dialog(state, &error);
            return;
        }
        handle_project_detail_input(state, 'e');
        apply_command_form(state, &parsed);
        return;
    case APL_TUI_ACTION_ARCHIVE_PROJECT_TARGET:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before archiving a project.");
            return;
        }
        if (!dispatch_project_show(state, action.target, &error)) {
            show_error_dialog(state, &error);
            return;
        }
        handle_project_detail_input(state, 'x');
        return;
    case APL_TUI_ACTION_OPEN_PROJECT_LOG_FORM:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before logging a project update.");
            return;
        }
        if (!dispatch_project_show(state, action.project_log.target, &error)) {
            show_error_dialog(state, &error);
            return;
        }
        open_project_update_dialog(state);
        if (action.project_log.date[0] != '\0') {
            (void)apl_tui_dialog_set_field_value(&state->dialog, 0, action.project_log.date);
        }
        if (action.project_log.summary[0] != '\0') {
            (void)apl_tui_dialog_set_field_value(&state->dialog, 1, action.project_log.summary);
        }
        if (action.project_log.status[0] != '\0') {
            (void)apl_tui_dialog_set_field_value(&state->dialog, 2, action.project_log.status);
        }
        if (action.project_log.notes[0] != '\0') {
            (void)apl_tui_dialog_set_field_value(&state->dialog, 3, action.project_log.notes);
        }
        return;
    case APL_TUI_ACTION_LOG_PROJECT_UPDATE_DIRECT:
        if (active_team_id(state) == 0) {
            show_info_dialog(state, "No active team",
                             "Select an active team before logging a project update.");
            return;
        }
        if (!dispatch_project_show(state, action.project_log.target, &error)) {
            show_error_dialog(state, &error);
            return;
        }
        state->dialog_project_id = state->project_detail.id;
        if (!perform_project_log_update(state, action.project_log.date, action.project_log.summary,
                                        action.project_log.status, action.project_log.notes,
                                        &error)) {
            show_error_dialog(state, &error);
        }
        return;
    case APL_TUI_ACTION_OPEN_BUDGET_LIST:
        handle_menu_action(state, APL_TUI_MENU_ACTION_OPEN_BUDGETS);
        return;
    case APL_TUI_ACTION_OPEN_BUDGET_CREATE_FORM:
    case APL_TUI_ACTION_ARCHIVE_BUDGET_SELECTED:
        /* Handled by the window command registry. */
        return;
    case APL_TUI_ACTION_OPEN_HELP: {
        char help[APL_TUI_COMMAND_HELP_MAX];
        const apl_tui_command_spec *spec = nullptr;
        if (action.help_query[0] != '\0') {
            spec = apl_tui_command_lookup(action.help_query);
        }
        if (spec != nullptr) {
            apl_tui_command_help(spec, help, sizeof(help));
        } else if (action.help_query[0] != '\0') {
            apl_tui_command_match_help(action.help_query, help, sizeof(help));
        } else {
            apl_tui_command_registry_help(help, sizeof(help));
        }
        show_info_dialog(state, "Command help", help);
        return;
    }
    case APL_TUI_ACTION_OPEN_ABOUT:
        handle_menu_action(state, APL_TUI_MENU_ACTION_ABOUT);
        return;
    case APL_TUI_ACTION_OPEN_VERSION:
        handle_menu_action(state, APL_TUI_MENU_ACTION_VERSION);
        return;
    case APL_TUI_ACTION_QUIT:
        state->quit = true;
        return;
    case APL_TUI_ACTION_NONE:
        break;
    }
}

static void handle_command_line_input(shell_state *const state, const ncinput *const input)
{
    const uint32_t id = input->id;
    if (id == NCKEY_ESC) {
        close_command_line(state);
        set_status(state, "Command cancelled.");
        return;
    }
    if (is_enter_key(id)) {
        execute_command_line(state);
        return;
    }
    if (id == NCKEY_UP) {
        apl_tui_command_line_history_previous(&state->command_line);
        update_command_suggestion(state);
        return;
    }
    if (id == NCKEY_DOWN) {
        apl_tui_command_line_history_next(&state->command_line);
        update_command_suggestion(state);
        return;
    }
    if (id == NCKEY_BACKSPACE || id == 127) {
        apl_tui_command_line_backspace(&state->command_line);
        update_command_suggestion(state);
        return;
    }
    if (id == NCKEY_TAB) {
        if (command_suggestion_applicable(state)) {
            apl_tui_command_line_set_text(&state->command_line, state->command_line.suggestion);
            update_command_suggestion(state);
        }
        return;
    }
    if (id >= 0x20 && id < PRETERUNICODEBASE && input->utf8[0] != '\0') {
        apl_tui_command_line_insert(&state->command_line, input->utf8);
        update_command_suggestion(state);
    }
}

static void handle_dialog_mouse(shell_state *const state, const ncinput *const input)
{
    const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
    if (layout == nullptr) {
        return;
    }
    const apl_tui_rect overlay = layout->overlay;
    if (!point_in_rect(overlay, input->y, input->x)) {
        return;
    }
    if (input->id == NCKEY_SCROLL_UP || input->id == NCKEY_SCROLL_DOWN) {
        handle_dialog_input(state, input);
        return;
    }
    if (input->id != NCKEY_BUTTON1) {
        return;
    }
    const unsigned local_row = (unsigned)(input->y - (int)overlay.y);
    const unsigned local_col = (unsigned)(input->x - (int)overlay.x);
    const unsigned control =
        apl_tui_dialog_control_at(&state->dialog, overlay.rows, overlay.cols, local_row, local_col);
    if (control == UINT_MAX) {
        return;
    }

    if (state->dialog.kind == APL_TUI_DIALOG_CHOICE) {
        apl_tui_dialog_select_option(&state->dialog, control);
    } else {
        if (state->dialog.kind == APL_TUI_DIALOG_FORM && control < state->dialog.form.field_count) {
            state->dialog.focus = control;
            return;
        }
        state->dialog.focus = control;
    }

    ncinput enter = {.id = NCKEY_ENTER};
    handle_dialog_input(state, &enter);
}

static void handle_list_mouse(shell_state *const state, const ncinput *const input)
{
    const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
    if (layout == nullptr) {
        return;
    }

    if (input->id == NCKEY_SCROLL_UP) {
        apl_tui_list_move(&state->list, -APL_TUI_SCROLL_STEP);
        return;
    }
    if (input->id == NCKEY_SCROLL_DOWN) {
        apl_tui_list_move(&state->list, APL_TUI_SCROLL_STEP);
        return;
    }
    if (input->id != NCKEY_BUTTON1 || !point_in_rect(layout->body, input->y, input->x)) {
        return;
    }

    size_t count = 0;
    int64_t record_id = 0;
    if (state->section == APL_TUI_SECTION_PEOPLE) {
        count = state->driver_count;
    } else if (state->section == APL_TUI_SECTION_HISTORY) {
        count = state->event_count;
    } else if (state->section == APL_TUI_SECTION_MONEY) {
        count = (state->screen == SHELL_SCREEN_BUDGET_LIST) ? state->budget_row_count
                                                            : state->entry_count;
    } else if (state->section == APL_TUI_SECTION_DEVELOPMENT) {
        if (state->screen == SHELL_SCREEN_PROJECT_DETAIL) {
            return;
        }
        count = state->project_count;
    } else if (state->section == APL_TUI_SECTION_PARTS) {
        if (state->screen == SHELL_SCREEN_PART_TYPE_LIST) {
            count = state->part_type_count;
        } else if (state->screen == SHELL_SCREEN_PART_UNIT_LIST) {
            count = state->part_unit_count;
        } else if (state->screen == SHELL_SCREEN_PARTS_FITMENT) {
            count = state->fitment_count;
        } else {
            return;
        }
    } else if (state->screen == SHELL_SCREEN_SEASON_LIST) {
        count = state->season_count;
    } else if (state->screen == SHELL_SCREEN_CAR_LIST) {
        count = state->car_count;
    } else {
        count = state->team_count;
    }

    const unsigned row = (unsigned)(input->y - (int)layout->body.y);
    unsigned row_offset = 0;
    if (state->section == APL_TUI_SECTION_HISTORY) {
        if (row == 1) {
            unsigned starts[5] = {};
            unsigned ends[5] = {};
            char filters[512];
            build_history_filter_bar(state, filters, sizeof(filters), starts, ends);
            const unsigned column = (unsigned)(input->x - (int)layout->body.x);
            static const uint32_t FILTER_KEYS[] = {'a', 'f', 'g', 'd', 'c'};
            for (unsigned button = 0; button < 5; ++button) {
                if (column >= starts[button] && column < ends[button] + 2) {
                    handle_history_input(state, FILTER_KEYS[button]);
                    return;
                }
            }
            return;
        }
        if (row == 2) {
            handle_history_input(state, '/');
            return;
        }
        if (row < 3) {
            return;
        }
        row_offset = 3;
    }
    if (state->section == APL_TUI_SECTION_PARTS) {
        const bool fitment = state->screen == SHELL_SCREEN_PARTS_FITMENT;
        const unsigned filter_row = fitment ? 2 : 1;
        if ((state->screen == SHELL_SCREEN_PART_UNIT_LIST || fitment) && row == filter_row) {
            unsigned starts[6] = {};
            unsigned ends[6] = {};
            char filters[512];
            build_parts_filter_bar(state, filters, sizeof(filters), starts, ends);
            const unsigned column = (unsigned)(input->x - (int)layout->body.x);
            for (unsigned button = 0; button < 6; ++button) {
                if (column >= starts[button] && column < ends[button] + 2) {
                    if (fitment) {
                        handle_parts_fitment_input(state, 'f');
                    } else {
                        handle_part_unit_list_input(state, 'f');
                    }
                    return;
                }
            }
            return;
        }
        if (fitment) {
            if (row < 5) {
                return;
            }
            row_offset = 5;
        } else if (state->screen == SHELL_SCREEN_PART_UNIT_LIST) {
            if (row < 3) {
                return;
            }
            row_offset = 3;
        } else if (state->screen == SHELL_SCREEN_PART_TYPE_LIST) {
            if (row < 2) {
                return;
            }
            row_offset = 2;
        }
    }
    if (state->section == APL_TUI_SECTION_MONEY) {
        if (state->screen == SHELL_SCREEN_MONEY_DETAIL) {
            return;
        }
        if (row == 1) {
            unsigned starts[4] = {};
            unsigned ends[4] = {};
            char filters[320];
            const bool budgets = state->screen == SHELL_SCREEN_BUDGET_LIST;
            if (budgets) {
                build_budget_filter_bar(state, filters, sizeof(filters), starts, ends);
            } else {
                build_money_filter_bar(state, filters, sizeof(filters), starts, ends);
            }
            const unsigned column = (unsigned)(input->x - (int)layout->body.x);
            const uint32_t ledger_keys[] = {'d', 'g', 'F', 'C'};
            const uint32_t budget_keys[] = {'d', 'F', 'C'};
            const unsigned button_count = budgets ? 3 : 4;
            for (unsigned button = 0; button < button_count; ++button) {
                if (column >= starts[button] && column < ends[button] + 2) {
                    const uint32_t key = budgets ? budget_keys[button] : ledger_keys[button];
                    if (budgets) {
                        handle_budget_list_input(state, key);
                    } else {
                        handle_money_list_input(state, key);
                    }
                    return;
                }
            }
            return;
        }
        if (row < 3) {
            return;
        }
        row_offset = 3;
    }
    if (state->section == APL_TUI_SECTION_DEVELOPMENT) {
        if (row == 1) {
            unsigned starts[5] = {};
            unsigned ends[5] = {};
            char filters[512];
            build_project_filter_bar(state, filters, sizeof(filters), starts, ends);
            const unsigned column = (unsigned)(input->x - (int)layout->body.x);
            const uint32_t project_keys[] = {'f', 'f', 'f', 'a', 'C'};
            for (unsigned button = 0; button < 5; ++button) {
                if (column >= starts[button] && column < ends[button] + 2) {
                    handle_project_list_input(state, project_keys[button]);
                    return;
                }
            }
            return;
        }
        if (row < 3) {
            return;
        }
        row_offset = 3;
    }
    const size_t index = state->list.offset + row - row_offset;
    if (index >= count) {
        return;
    }
    const bool was_selected = index == state->list.selected;
    apl_tui_list_select(&state->list, index);
    if (was_selected) {
        state->last_click_team_id = 0;
        state->last_click_ms = 0;
        open_current_list_record(state);
        return;
    }

    if (state->section == APL_TUI_SECTION_PEOPLE) {
        record_id = state->drivers[index].id;
    } else if (state->section == APL_TUI_SECTION_HISTORY) {
        record_id = state->events[index].id;
    } else if (state->section == APL_TUI_SECTION_MONEY) {
        record_id = (state->screen == SHELL_SCREEN_BUDGET_LIST) ? (int64_t)index + 1
                                                                : state->entries[index].id;
    } else if (state->section == APL_TUI_SECTION_DEVELOPMENT) {
        record_id = state->projects[index].id;
    } else if (state->section == APL_TUI_SECTION_PARTS) {
        if (state->screen == SHELL_SCREEN_PART_TYPE_LIST) {
            record_id = state->part_types[index].id;
        } else if (state->screen == SHELL_SCREEN_PART_UNIT_LIST) {
            record_id = state->part_units[index].id;
        } else if (state->screen == SHELL_SCREEN_PARTS_FITMENT) {
            record_id = state->fitment_rows[index].unit_id;
        } else {
            record_id = 0;
        }
    } else if (state->screen == SHELL_SCREEN_SEASON_LIST) {
        record_id = state->seasons[index].id;
    } else if (state->screen == SHELL_SCREEN_CAR_LIST) {
        record_id = state->cars[index].id;
    } else {
        record_id = state->teams[index].id;
    }

    const int64_t current = now_ms();
    if (state->last_click_team_id == record_id &&
        current - state->last_click_ms <= APL_TUI_DOUBLE_CLICK_MS) {
        state->last_click_team_id = 0;
        state->last_click_ms = 0;
        open_current_list_record(state);
    } else {
        state->last_click_team_id = record_id;
        state->last_click_ms = current;
    }
}

/** Make the persistent key-hint row clickable, using the same key handlers as
 *  the keyboard. This gives mouse access to actions such as Enter/open,
 *  membership add/end, edit, archive, and view switching. */
static bool handle_key_hint_mouse(shell_state *const state, const apl_tui_layout *const layout,
                                  const ncinput *const input)
{
    if (input->id != NCKEY_BUTTON1 || input->y != (int)(layout->body.y + layout->body.rows - 1)) {
        return false;
    }
    const unsigned prefix_width = has_search_hints(state)
                                      ? (unsigned)strlen(people_scope_prefix(state))
                                      : sizeof("Keys: ") - 1;
    const unsigned body_column = (unsigned)(input->x - (int)layout->body.x);
    if (body_column < prefix_width) {
        return true;
    }
    const unsigned column = body_column - prefix_width;
    const char *const line = key_hint_actions(state);
    const size_t length = strlen(line);
    if (column >= length) {
        return true;
    }
    size_t position = 0;
    while (position <= length) {
        size_t end = position;
        while (end < length && strncmp(line + end, " | ", 3) != 0) {
            ++end;
        }
        if (column >= position && column <= end) {
            const char *segment = line + position;
            while (*segment == ' ') {
                ++segment;
            }
            uint32_t key = 0;
            if (strncmp(segment, "Enter ", 6) == 0) {
                key = NCKEY_ENTER;
            } else if (strncmp(segment, "Esc", 3) == 0 &&
                       (segment[3] == ' ' || segment[3] == '\0')) {
                key = NCKEY_ESC;
            } else if (strncmp(segment, ": commands", 10) == 0) {
                key = ':';
            } else if (segment[0] == ',') {
                key = ',';
            } else {
                key = (uint32_t)(unsigned char)segment[0];
            }
            apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
            const ncinput synthesized = {.id = key};
            handle_input(state, &synthesized);
            return true;
        }
        if (end >= length) {
            break;
        }
        position = end + 3;
    }
    return true;
}

static void activate_menu_item(shell_state *const state)
{
    const apl_tui_menu_action action = apl_tui_menu_activate(&state->menu);
    if (action != APL_TUI_MENU_ACTION_NONE) {
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
        state->team_focus = false;
        handle_menu_action(state, action);
    }
}

static void handle_mouse(shell_state *const state, const ncinput *const input)
{
    if (input->evtype == NCTYPE_RELEASE || input->evtype == NCTYPE_REPEAT) {
        return;
    }
    /* Some IDE terminals deliver the same press twice. Drop an identical event
     * inside a few milliseconds; it is far faster than a human double-click. */
    const int64_t mouse_now = now_ms();
    if (input->id == state->last_mouse_id && input->y == state->last_mouse_y &&
        input->x == state->last_mouse_x && mouse_now - state->last_mouse_ms <= 25) {
        return;
    }
    state->last_mouse_id = input->id;
    state->last_mouse_y = input->y;
    state->last_mouse_x = input->x;
    state->last_mouse_ms = mouse_now;

    if (apl_tui_dialog_active(&state->dialog)) {
        handle_dialog_mouse(state, input);
        return;
    }

    if (state->menu.open) {
        if (input->id != NCKEY_BUTTON1) {
            return;
        }
        const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
        if (layout != nullptr) {
            const apl_tui_rect popup =
                apl_tui_menu_popup_rect(&state->menu, layout->rows, layout->cols);
            if (point_in_rect(popup, input->y, input->x)) {
                const unsigned row = (unsigned)(input->y - (int)popup.y);
                if (row >= 1 && row <= apl_tui_menu_item_count(state->menu.group)) {
                    state->menu.item_focus = row - 1;
                    activate_menu_item(state);
                }
                return;
            }
            if (point_in_rect(layout->window, input->y, input->x)) {
                const apl_tui_menu_group group = apl_tui_menu_group_at_column((unsigned)input->x);
                if (group < APL_TUI_MENU_GROUP_COUNT) {
                    apl_tui_menu_open(&state->menu, group);
                }
                return;
            }
        }
        apl_tui_menu_close(&state->menu);
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
        state->team_focus = false;
        return;
    }

    const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
    if (input->id == NCKEY_BUTTON1 && layout != nullptr &&
        point_in_rect(layout->tabs, input->y, input->x)) {
        const unsigned row = (unsigned)(input->y - (int)layout->tabs.y);
        const unsigned content_rows = (layout->tabs.rows > layout->team_switcher.rows)
                                          ? layout->tabs.rows - layout->team_switcher.rows
                                          : layout->tabs.rows;
        if (row < content_rows) {
            const size_t index = state->tabs.offset + row;
            if (index < apl_tui_section_tab_count()) {
                apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_TABS);
                state->team_focus = false;
                apl_tui_list_select(&state->tabs, index);
                set_section(state, apl_tui_section_tab_at(index));
            }
        } else if (point_in_rect(layout->team_switcher, input->y, input->x)) {
            apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_TABS);
            state->team_focus = true;
            open_team_picker(state);
        }
        return;
    }
    if (input->id == NCKEY_BUTTON1 && layout != nullptr &&
        point_in_rect(layout->status, input->y, input->x)) {
        const unsigned columns = layout->status.cols;
        const unsigned column = (unsigned)(input->x - (int)layout->status.x);
        if (column < apl_tui_status_team_hit_width(&state->status, columns)) {
            apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_STATUS);
            open_team_picker(state);
        } else if (column >= apl_tui_status_command_hit_start(&state->status, columns)) {
            apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_STATUS);
            open_command_line(state);
        }
        return;
    }
    if (input->id == NCKEY_BUTTON1 && layout != nullptr &&
        point_in_rect(layout->window, input->y, input->x)) {
        const apl_tui_menu_group group = apl_tui_menu_group_at_column((unsigned)input->x);
        if (group < APL_TUI_MENU_GROUP_COUNT) {
            apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_WINDOW);
            apl_tui_menu_focus_group(&state->menu, group);
            apl_tui_menu_open(&state->menu, group);
        } else if (layout->window.cols > 55 &&
                   (unsigned)input->x >= quit_button_start(layout->window.cols)) {
            if ((unsigned)input->x < keys_button_start(layout->window.cols)) {
                state->quit = true;
            } else {
                handle_menu_action(state, APL_TUI_MENU_ACTION_HELP_KEYBOARD);
            }
        }
        return;
    }

    if (input->id == NCKEY_BUTTON1 && layout != nullptr &&
        point_in_rect(layout->body, input->y, input->x)) {
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
        state->team_focus = false;
        if (handle_key_hint_mouse(state, layout, input)) {
            return;
        }
    }

    if (state->section == APL_TUI_SECTION_OVERVIEW) {
        if (layout != nullptr && point_in_rect(layout->body, input->y, input->x)) {
            handle_overview_mouse(state, input->id, (unsigned)(input->y - (int)layout->body.y));
        }
        return;
    }
    if (state->section == APL_TUI_SECTION_PEOPLE) {
        if (state->screen == SHELL_SCREEN_PEOPLE_LIST) {
            handle_list_mouse(state, input);
        }
        return;
    }
    if (state->section == APL_TUI_SECTION_HISTORY) {
        if (state->screen == SHELL_SCREEN_HISTORY_LIST) {
            handle_list_mouse(state, input);
        }
        return;
    }
    if (state->section == APL_TUI_SECTION_EVENTS) {
        if (layout != nullptr && point_in_rect(layout->body, input->y, input->x)) {
            handle_events_mouse(state, input->id, (unsigned)(input->y - (int)layout->body.y),
                                layout->body.rows);
        }
        return;
    }
    if (state->section == APL_TUI_SECTION_MONEY) {
        if (state->screen == SHELL_SCREEN_MONEY_LIST || state->screen == SHELL_SCREEN_BUDGET_LIST) {
            handle_list_mouse(state, input);
        }
        return;
    }
    if (state->section == APL_TUI_SECTION_DEVELOPMENT) {
        if (state->screen == SHELL_SCREEN_PROJECT_LIST) {
            handle_list_mouse(state, input);
        }
        return;
    }
    if (state->section == APL_TUI_SECTION_PARTS) {
        if (state->screen == SHELL_SCREEN_PARTS_FITMENT ||
            state->screen == SHELL_SCREEN_PART_TYPE_LIST ||
            state->screen == SHELL_SCREEN_PART_UNIT_LIST) {
            handle_list_mouse(state, input);
        }
        return;
    }
    if (state->section != APL_TUI_SECTION_TEAMS) {
        return;
    }
    switch (state->screen) {
    case SHELL_SCREEN_TEAM_LIST:
    case SHELL_SCREEN_SEASON_LIST:
    case SHELL_SCREEN_CAR_LIST:
        handle_list_mouse(state, input);
        break;
    default:
        break;
    }
}

static void open_current_list_record(shell_state *const state)
{
    if (state->section == APL_TUI_SECTION_PEOPLE) {
        open_selected_person(state);
    } else if (state->section == APL_TUI_SECTION_HISTORY) {
        handle_history_input(state, NCKEY_ENTER);
    } else if (state->section == APL_TUI_SECTION_MONEY) {
        if (state->screen == SHELL_SCREEN_MONEY_DETAIL) {
            return;
        }
        if (state->screen == SHELL_SCREEN_BUDGET_LIST) {
            open_selected_budget(state);
        } else {
            open_selected_money_entry(state);
        }
    } else if (state->section == APL_TUI_SECTION_DEVELOPMENT) {
        open_selected_project(state);
    } else if (state->section == APL_TUI_SECTION_PARTS) {
        if (state->screen == SHELL_SCREEN_PART_TYPE_LIST) {
            if (state->part_type_count > 0 && state->list.selected < state->part_type_count) {
                open_part_type_detail(state, state->part_types[state->list.selected]);
            }
        } else if (state->screen == SHELL_SCREEN_PART_UNIT_LIST) {
            open_selected_part_unit(state);
        } else if (state->screen == SHELL_SCREEN_PARTS_FITMENT) {
            handle_parts_fitment_input(state, NCKEY_ENTER);
        }
    } else if (state->screen == SHELL_SCREEN_SEASON_LIST) {
        open_selected_season(state);
    } else if (state->screen == SHELL_SCREEN_CAR_LIST) {
        open_selected_car(state);
    } else {
        open_selected_detail(state);
    }
}

void handle_window_input(shell_state *const state, const ncinput *const input)
{
    const uint32_t id = input->id;
    if (state->menu.open) {
        switch (id) {
        case NCKEY_LEFT:
            apl_tui_menu_move_group(&state->menu, -1);
            return;
        case NCKEY_RIGHT:
            apl_tui_menu_move_group(&state->menu, 1);
            return;
        case NCKEY_UP:
            apl_tui_menu_move_item(&state->menu, -1);
            return;
        case NCKEY_DOWN:
            apl_tui_menu_move_item(&state->menu, 1);
            return;
        case NCKEY_ESC:
            apl_tui_menu_close(&state->menu);
            return;
        case NCKEY_TAB:
            apl_tui_menu_close(&state->menu);
            apl_tui_focus_cycle(&state->focus, ncinput_shift_p(input) ? -1 : 1);
            return;
        default:
            break;
        }
        if (is_enter_key(id)) {
            activate_menu_item(state);
        }
        return;
    }

    switch (id) {
    case NCKEY_LEFT:
        apl_tui_menu_move_group(&state->menu, -1);
        return;
    case NCKEY_RIGHT:
        apl_tui_menu_move_group(&state->menu, 1);
        return;
    case NCKEY_DOWN:
    case NCKEY_UP:
        apl_tui_menu_open(&state->menu, state->menu.group_focus);
        return;
    case NCKEY_ESC:
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
        return;
    case NCKEY_TAB:
        apl_tui_focus_cycle(&state->focus, ncinput_shift_p(input) ? -1 : 1);
        return;
    default:
        break;
    }
    if (is_enter_key(id)) {
        apl_tui_menu_open(&state->menu, state->menu.group_focus);
    }
}

static void handle_tabs_input(shell_state *const state, const ncinput *const input)
{
    switch (input->id) {
    case NCKEY_UP:
        if (state->team_focus) {
            state->team_focus = false;
            return;
        }
        apl_tui_list_move(&state->tabs, -1);
        set_section(state, apl_tui_section_tab_at(state->tabs.selected));
        return;
    case NCKEY_DOWN:
        if (!state->team_focus && state->tabs.selected + 1 >= apl_tui_section_tab_count()) {
            state->team_focus = true;
            return;
        }
        if (state->team_focus) {
            return;
        }
        apl_tui_list_move(&state->tabs, 1);
        set_section(state, apl_tui_section_tab_at(state->tabs.selected));
        return;
    case NCKEY_PGUP:
        state->team_focus = false;
        apl_tui_list_page(&state->tabs, -1);
        set_section(state, apl_tui_section_tab_at(state->tabs.selected));
        return;
    case NCKEY_PGDOWN:
        state->team_focus = false;
        apl_tui_list_page(&state->tabs, 1);
        set_section(state, apl_tui_section_tab_at(state->tabs.selected));
        return;
    case NCKEY_HOME:
        state->team_focus = false;
        apl_tui_list_home(&state->tabs);
        set_section(state, apl_tui_section_tab_at(state->tabs.selected));
        return;
    case NCKEY_END:
        state->team_focus = false;
        apl_tui_list_end(&state->tabs);
        set_section(state, apl_tui_section_tab_at(state->tabs.selected));
        return;
    case NCKEY_TAB:
        apl_tui_focus_cycle(&state->focus, ncinput_shift_p(input) ? -1 : 1);
        return;
    case NCKEY_ESC:
        if (state->team_focus) {
            state->team_focus = false;
        } else {
            apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
        }
        return;
    default:
        break;
    }
    if (is_enter_key(input->id)) {
        if (state->team_focus) {
            open_team_picker(state);
        } else {
            set_section(state, apl_tui_section_tab_at(state->tabs.selected));
        }
    }
}

static void handle_status_input(shell_state *const state, const ncinput *const input)
{
    if (input->id == NCKEY_TAB) {
        apl_tui_focus_cycle(&state->focus, ncinput_shift_p(input) ? -1 : 1);
    } else if (input->id == NCKEY_ESC) {
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_BODY);
    } else if (is_enter_key(input->id) || input->id == 's' || input->id == 'S') {
        open_team_picker(state);
    }
}

static void handle_input(shell_state *const state, const ncinput *const input)
{
    const uint32_t id = input->id;
    /* Kitty/JetBrains-style terminals emit release events for each press. Only
     * presses (and repeats, for key auto-repeat) are actionable. */
    if (input->evtype == NCTYPE_RELEASE) {
        return;
    }
    if (apl_tui_dialog_active(&state->dialog)) {
        handle_dialog_input(state, input);
        return;
    }
    if (apl_tui_command_line_is_open(&state->command_line)) {
        handle_command_line_input(state, input);
        return;
    }
    if (id == ':') {
        open_command_line(state);
        return;
    }
    if (id == NCKEY_F10) {
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_WINDOW);
        return;
    }
    if (id == NCKEY_F02) {
        open_team_picker(state);
        return;
    }
    if (id == 't' || id == 'T') {
        open_team_picker(state);
        return;
    }
    if (id == 'q' || id == 'Q') {
        state->quit = true;
        return;
    }
    if (id == 'm' || id == 'M') {
        if (state->section == APL_TUI_SECTION_PEOPLE) {
            if (state->screen == SHELL_SCREEN_PERSON_DETAIL) {
                handle_person_detail_input(state, id);
            } else {
                handle_people_list_input(state, id);
            }
            return;
        }
        apl_tui_focus_set(&state->focus, APL_TUI_FOCUS_WINDOW);
        apl_tui_menu_open(&state->menu, state->menu.group_focus);
        return;
    }
    /* Easy view-switch keys for layouts where [ and ] need a modifier.
     * The bracket keys remain as aliases. */
    if (!state->menu.open && (id == ',' || id == '[')) {
        switch_section(state, false);
        return;
    }
    if (!state->menu.open && (id == '.' || id == ']')) {
        switch_section(state, true);
        return;
    }
    if (state->focus.region == APL_TUI_FOCUS_WINDOW) {
        handle_window_input(state, input);
        return;
    }
    if (state->focus.region == APL_TUI_FOCUS_TABS) {
        handle_tabs_input(state, input);
        return;
    }
    if (state->focus.region == APL_TUI_FOCUS_STATUS) {
        handle_status_input(state, input);
        return;
    }
    if (id == NCKEY_TAB) {
        apl_tui_menu_close(&state->menu);
        apl_tui_focus_cycle(&state->focus, ncinput_shift_p(input) ? -1 : 1);
        return;
    }
    handle_body_input(state, id);
}

void handle_body_input(shell_state *const state, const uint32_t id)
{
    if (state->section == APL_TUI_SECTION_OVERVIEW) {
        handle_overview_input(state, id);
        return;
    }
    if (state->section == APL_TUI_SECTION_PEOPLE) {
        if (state->screen == SHELL_SCREEN_PERSON_DETAIL) {
            handle_person_detail_input(state, id);
        } else {
            handle_people_list_input(state, id);
        }
        return;
    }
    if (state->section == APL_TUI_SECTION_HISTORY) {
        handle_history_input(state, id);
        return;
    }
    if (state->section == APL_TUI_SECTION_EVENTS) {
        handle_events_input(state, id);
        return;
    }
    if (state->section == APL_TUI_SECTION_DEVELOPMENT) {
        if (state->screen == SHELL_SCREEN_PROJECT_DETAIL) {
            handle_project_detail_input(state, id);
        } else {
            handle_project_list_input(state, id);
        }
        return;
    }
    if (state->section == APL_TUI_SECTION_MONEY) {
        if (state->screen == SHELL_SCREEN_MONEY_DETAIL) {
            handle_money_detail_input(state, id);
        } else if (state->screen == SHELL_SCREEN_BUDGET_LIST) {
            handle_budget_list_input(state, id);
        } else {
            handle_money_list_input(state, id);
        }
        return;
    }
    if (state->section == APL_TUI_SECTION_PARTS) {
        switch (state->screen) {
        case SHELL_SCREEN_PART_TYPE_LIST:
            handle_part_type_list_input(state, id);
            break;
        case SHELL_SCREEN_PART_TYPE_DETAIL:
            handle_part_type_detail_input(state, id);
            break;
        case SHELL_SCREEN_PART_UNIT_LIST:
            handle_part_unit_list_input(state, id);
            break;
        case SHELL_SCREEN_PART_UNIT_DETAIL:
            handle_part_unit_detail_input(state, id);
            break;
        default:
            handle_parts_fitment_input(state, id);
            break;
        }
        return;
    }
    if (state->section != APL_TUI_SECTION_TEAMS) {
        if (id == 'q' || id == 'Q') {
            state->quit = true;
        } else if (id == '[') {
            switch_section(state, false);
        } else if (id == ']') {
            switch_section(state, true);
        }
        return;
    }

    switch (state->screen) {
    case SHELL_SCREEN_WELCOME:
        handle_welcome_input(state, id);
        break;
    case SHELL_SCREEN_TEAM_LIST:
        handle_list_input(state, id);
        break;
    case SHELL_SCREEN_TEAM_DETAIL:
        handle_detail_input(state, id);
        break;
    case SHELL_SCREEN_SEASON_LIST:
        handle_season_list_input(state, id);
        break;
    case SHELL_SCREEN_SEASON_DETAIL:
        handle_season_detail_input(state, id);
        break;
    case SHELL_SCREEN_CAR_LIST:
        handle_car_list_input(state, id);
        break;
    case SHELL_SCREEN_CAR_DETAIL:
        handle_car_detail_input(state, id);
        break;
    case SHELL_SCREEN_COUNT:
    case SHELL_SCREEN_OVERVIEW_ACTIVE:
    case SHELL_SCREEN_OVERVIEW_ALL:
    case SHELL_SCREEN_PEOPLE_LIST:
    case SHELL_SCREEN_PERSON_DETAIL:
    case SHELL_SCREEN_HISTORY_LIST:
    case SHELL_SCREEN_MONEY_LIST:
    case SHELL_SCREEN_MONEY_DETAIL:
    case SHELL_SCREEN_BUDGET_LIST:
    case SHELL_SCREEN_PROJECT_LIST:
    case SHELL_SCREEN_PROJECT_DETAIL:
    case SHELL_SCREEN_PARTS_FITMENT:
    case SHELL_SCREEN_PART_TYPE_LIST:
    case SHELL_SCREEN_PART_TYPE_DETAIL:
    case SHELL_SCREEN_PART_UNIT_LIST:
    case SHELL_SCREEN_PART_UNIT_DETAIL:
    case SHELL_SCREEN_EVENT_LIST:
    case SHELL_SCREEN_EVENT_DETAIL:
    case SHELL_SCREEN_SESSION_DETAIL:
    case SHELL_SCREEN_OUTCOME_HISTORY:
    case SHELL_SCREEN_OUTCOME_REVIEW:
        if (id == 'q' || id == 'Q') {
            state->quit = true;
        }
        break;
    }
}

/** Load the initial team state and choose the starting screen. */
static apl_status initialize_state(shell_state *const state, apl_error *const error)
{
    state->section = apl_tui_section_default();
    state->screen = SHELL_SCREEN_WELCOME;
    state->include_archived = false;
    state->include_archived_seasons = false;
    state->include_archived_cars = false;
    state->include_archived_drivers = false;
    state->people_all_teams = false;
    state->history_all_teams = false;
    state->selected_season_id = 0;
    apl_tui_list_init(&state->list, 10);
    apl_tui_list_init(&state->tabs, 6);
    apl_tui_list_set_count(&state->tabs, apl_tui_section_tab_count());
    apl_tui_dialog_init(&state->dialog);
    apl_tui_menu_init(&state->menu);
    apl_tui_focus_init(&state->focus);
    apl_tui_status_init(&state->status);
    apl_tui_command_line_init(&state->command_line);
    sync_status_context(state);

    apl_status status = detect_any_teams(state, error);
    if (status != APL_OK) {
        return status;
    }
    status = refresh_active(state, error);
    if (status != APL_OK) {
        return status;
    }

    if (!state->any_teams) {
        state->screen = SHELL_SCREEN_WELCOME;
        return APL_OK;
    }

    status = refresh_teams(state, state->active_team.id, error);
    if (status != APL_OK) {
        return status;
    }

    state->screen = SHELL_SCREEN_TEAM_LIST;
    if (state->active_status == APL_ACTIVE_TEAM_FALLBACK) {
        set_status(state,
                   "Previously selected team was archived or missing; active team is now '%s'.",
                   state->active_team.name);
    } else if (state->active_status == APL_ACTIVE_TEAM_ACTIVE) {
        set_status_success(state, "Active team: %s", state->active_team.name);
    } else if (state->active_status == APL_ACTIVE_TEAM_NONE && state->team_count > 0) {
        set_status(state, "No active team selected. Use s to choose one.");
    }

    const apl_tui_layout *const layout = apl_tui_frame_layout(&state->frame);
    apl_tui_list_set_viewport_rows(&state->list, layout->body.rows);
    return APL_OK;
}

apl_status apl_tui_shell_run(const apl_tui *const tui, const apl_app *const app,
                             apl_error *const error)
{
    if (tui == nullptr || tui->notcurses == nullptr || app == nullptr) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT, "TUI shell requires a started TUI and app");
        return APL_ERR_INVALID_ARGUMENT;
    }

    shell_state state = {.app = app};
    const bool mouse_enabled = notcurses_mice_enable(tui->notcurses, NCMICE_BUTTON_EVENT) == 0;
    const char *const no_color = getenv("NO_COLOR");
    const bool color_capable = notcurses_canchangecolor(tui->notcurses) > 0 &&
                               (no_color == nullptr || no_color[0] == '\0');
    apl_tui_theme_init(&state.theme, color_capable);
    apl_status status = apl_tui_frame_start(&state.frame, tui, error);
    if (status != APL_OK) {
        apl_tui_frame_stop(&state.frame);
        return status;
    }

    status = initialize_state(&state, error);
    if (status != APL_OK) {
        apl_tui_frame_stop(&state.frame);
        apl_team_service_free_list(state.teams);
        return status;
    }

    while (!state.quit) {
        apl_tui_frame_set_overlay(&state.frame, apl_tui_dialog_active(&state.dialog));
        apl_tui_frame_set_popup(&state.frame, false, (apl_tui_rect){});
        status = apl_tui_frame_sync(&state.frame, tui, error);
        if (status != APL_OK) {
            break;
        }

        if (apl_tui_frame_normal(&state.frame)) {
            const apl_tui_layout *const layout = apl_tui_frame_layout(&state.frame);
            if (state.menu.open) {
                apl_tui_frame_set_popup(
                    &state.frame, true,
                    apl_tui_menu_popup_rect(&state.menu, layout->rows, layout->cols));
                status = apl_tui_frame_sync(&state.frame, tui, error);
                if (status != APL_OK) {
                    break;
                }
            }
            unsigned list_rows =
                (layout->body.rows > 1) ? layout->body.rows - 1 : layout->body.rows;
            if (state.section == APL_TUI_SECTION_HISTORY ||
                (state.section == APL_TUI_SECTION_MONEY &&
                 state.screen != SHELL_SCREEN_MONEY_DETAIL)) {
                list_rows = (layout->body.rows > 4) ? layout->body.rows - 4 : 0;
            } else if (state.section == APL_TUI_SECTION_OVERVIEW) {
                list_rows = overview_viewport_rows(state.screen, layout->body.rows);
            }
            apl_tui_list_set_viewport_rows(&state.list, list_rows);
            apl_tui_frame_begin(&state.frame);
            draw_screen(&state);
        }
        status = apl_tui_frame_render(&state.frame, error);
        if (status != APL_OK) {
            break;
        }

        ncinput input = {};
        input.id = notcurses_get_blocking(tui->notcurses, &input);
        apl_tui_input_normalize(&input);
        const uint32_t id = input.id;
        if (id == (uint32_t)-1) {
            apl_error_set(error, APL_ERR_TUI_INPUT, "terminal input became unavailable");
            status = APL_ERR_TUI_INPUT;
            break;
        }
        if (id == NCKEY_EOF) {
            apl_error_set(error, APL_ERR_TUI_INPUT, "terminal input reached EOF");
            status = APL_ERR_TUI_INPUT;
            break;
        }
        if (id == NCKEY_RESIZE) {
            continue;
        }
        if (!apl_tui_frame_normal(&state.frame)) {
            if (id == 'q' || id == 'Q') {
                state.quit = true;
            }
            continue;
        }
        if (nckey_mouse_p(id)) {
            handle_mouse(&state, &input);
            continue;
        }

        handle_input(&state, &input);
    }

    if (mouse_enabled) {
        (void)notcurses_mice_disable(tui->notcurses);
    }
    apl_tui_frame_stop(&state.frame);
    apl_team_service_free_list(state.teams);
    free(state.overview_teams);
    free_reference_lists(&state);
    free_picker_teams(&state);
    if (status == APL_OK) {
        apl_error_clear(error);
    }
    return status;
}
