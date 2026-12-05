#include "tui/shell_internal.h"

#include "tui/record_route.h"

const char *history_entity_filter_name(const unsigned index)
{
    static const apl_record_kind KINDS[] = {
        APL_RECORD_NONE,
        APL_RECORD_TEAM,
        APL_RECORD_SEASON,
        APL_RECORD_DRIVER,
        APL_RECORD_MEMBERSHIP,
        APL_RECORD_CAR,
        APL_RECORD_LEDGER_ENTRY,
        APL_RECORD_BUDGET_PLAN,
        APL_RECORD_PROJECT,
        APL_RECORD_PROJECT_UPDATE,
        APL_RECORD_PART_TYPE,
        APL_RECORD_PART_UNIT,
        APL_RECORD_LIFECYCLE_EVENT,
        APL_RECORD_EVENT,
        APL_RECORD_SESSION,
        APL_RECORD_DRIVER_OUTCOME,
    };
    return (index < APL_COUNT_OF(KINDS)) ? apl_record_kind_code(KINDS[index]) : "";
}

const char *history_action_filter_name(const unsigned index)
{
    static const char *const NAMES[] = {
        "",
        "team_created",
        "team_renamed",
        "team_archived",
        "season_created",
        "season_updated",
        "season_archived",
        "car_created",
        "car_updated",
        "car_archived",
        "driver_created",
        "driver_updated",
        "driver_archived",
        "membership_added",
        "membership_updated",
        "membership_ended",
        "ledger_opening_balance",
        "ledger_income",
        "ledger_expense",
        "ledger_corrected",
        "budget_created",
        "budget_updated",
        "project_created",
        "project_updated",
        "project_archived",
        "project_update_logged",
        "project_status_changed",
        "team_currency_updated",
        "budget_archived",
        "part_type_created",
        "part_type_updated",
        "part_type_archived",
        "part_unit_created",
        "part_unit_updated",
        "part_unit_archived",
        "lifecycle_installed",
        "lifecycle_removed",
        "lifecycle_repaired",
        "lifecycle_disposed",
        "lifecycle_replaced",
        "lifecycle_cost_linked",
        "event_created",
        "event_updated",
        "session_created",
        "session_updated",
        "outcome_created",
        "outcome_updated",
    };
    return (index < APL_COUNT_OF(NAMES)) ? NAMES[index] : "";
}

unsigned history_entity_filter_count(void)
{
    unsigned count = 1; /* "all" plus every explicit record kind */
    while (history_entity_filter_name(count)[0] != '\0') {
        ++count;
    }
    return count;
}

unsigned history_action_filter_count(void)
{
    unsigned count = 1; /* "all" plus every explicit action */
    while (history_action_filter_name(count)[0] != '\0') {
        ++count;
    }
    return count;
}

apl_status load_history(shell_state *const state, apl_error *const error)
{
    const int64_t selected_id =
        state->events != nullptr && state->list.selected < state->event_count
            ? state->events[state->list.selected].id
            : 0;
    apl_activity_filter filter = {.exclude_team_selection = true};
    if (!state->history_all_teams) {
        filter.team_id = active_team_id(state);
    }
    (void)snprintf(filter.entity_type, sizeof(filter.entity_type), "%s",
                   history_entity_filter_name(state->history_entity_filter));
    (void)snprintf(filter.action, sizeof(filter.action), "%s",
                   history_action_filter_name(state->history_action_filter));
    (void)snprintf(filter.search, sizeof(filter.search), "%s", state->history_search);
    if (state->history_from_date[0] != '\0' || state->history_to_date[0] != '\0') {
        (void)snprintf(filter.from_date, sizeof(filter.from_date), "%s", state->history_from_date);
        (void)snprintf(filter.to_date, sizeof(filter.to_date), "%s", state->history_to_date);
    } else if (state->history_date_preset > 0) {
        const int days =
            (state->history_date_preset == 1) ? 7 : ((state->history_date_preset == 2) ? 30 : 365);
        apl_reference_date_today_minus_days(days, filter.from_date, sizeof(filter.from_date));
    }
    state->history_filter = filter;

    apl_activity_event *events = nullptr;
    size_t count = 0;
    apl_status status = APL_OK;
    if (state->history_all_teams || filter.team_id > 0) {
        status = apl_activity_service_list(state->app, &filter, &events, &count, error);
    }
    if (status != APL_OK) {
        return status;
    }
    bool scope_has_activity = count > 0;
    if (count == 0 &&
        (filter.entity_type[0] || filter.action[0] || filter.from_date[0] || filter.to_date[0] ||
         filter.search[0]) &&
        (state->history_all_teams || filter.team_id > 0)) {
        const apl_activity_filter scope = {
            .team_id = filter.team_id, .exclude_team_selection = true, .limit = 1};
        apl_activity_event *unfiltered = nullptr;
        size_t unfiltered_count = 0;
        status =
            apl_activity_service_list(state->app, &scope, &unfiltered, &unfiltered_count, error);
        if (status != APL_OK) {
            apl_activity_service_free_events(events);
            return status;
        }
        scope_has_activity = unfiltered_count > 0;
        apl_activity_service_free_events(unfiltered);
    }

    apl_activity_service_free_events(state->events);
    state->events = events;
    state->event_count = count;
    state->history_scope_has_activity = scope_has_activity;
    apl_tui_list_set_count(&state->list, count);
    for (size_t index = 0; index < count && selected_id > 0; ++index) {
        if (events[index].id == selected_id) {
            apl_tui_list_select(&state->list, index);
            break;
        }
    }
    return APL_OK;
}

const char *history_entity_filter_short_name(const unsigned index)
{
    static const char *const NAMES[] = {
        "all",     "team",   "season", "driver", "member",    "car",   "money",   "budget",
        "project", "update", "type",   "unit",   "lifecycle", "event", "session", "outcome"};
    return (index < APL_COUNT_OF(NAMES)) ? NAMES[index] : "all";
}

const char *history_action_filter_short_name(const unsigned index)
{
    static const char *const NAMES[] = {
        "all",
        "team:created",
        "team:renamed",
        "team:archived",
        "season:created",
        "season:updated",
        "season:archived",
        "car:created",
        "car:updated",
        "car:archived",
        "driver:created",
        "driver:updated",
        "driver:archived",
        "member:added",
        "member:updated",
        "member:ended",
        "money:opening",
        "money:income",
        "money:expense",
        "money:corrected",
        "budget:created",
        "budget:updated",
        "project:created",
        "project:updated",
        "project:archived",
        "project:update",
        "project:status",
        "team:currency",
        "budget:archived",
        "type:created",
        "type:updated",
        "type:archived",
        "unit:created",
        "unit:updated",
        "unit:archived",
        "part:install",
        "part:remove",
        "part:repair",
        "part:dispose",
        "part:replace",
        "part:cost",
        "event:created",
        "event:updated",
        "session:created",
        "session:updated",
        "outcome:created",
        "outcome:updated",
    };
    return (index < APL_COUNT_OF(NAMES)) ? NAMES[index] : "all";
}

const char *history_date_filter_short_name(const unsigned preset)
{
    switch (preset) {
    case 1:
        return "7d";
    case 2:
        return "30d";
    case 3:
        return "365d";
    default:
        return "all";
    }
}

void append_history_filter_button(char *const out, const size_t out_size, unsigned *const cursor,
                                  unsigned starts[5], unsigned ends[5], const unsigned index,
                                  const char *const label)
{
    starts[index] = *cursor;
    (void)apl_tui_text_append(out, out_size - *cursor, label);
    *cursor = (unsigned)strlen(out);
    ends[index] = *cursor;
    (void)apl_tui_text_append(out, out_size - *cursor, "  ");
    *cursor = (unsigned)strlen(out);
}

void build_history_filter_bar(const shell_state *const state, char *const out,
                              const size_t out_size, unsigned starts[5], unsigned ends[5])
{
    out[0] = '\0';
    unsigned cursor = 0;
    char label[96];
    (void)snprintf(label, sizeof(label), "Team:%s", state->history_all_teams ? "all" : "active");
    append_history_filter_button(out, out_size, &cursor, starts, ends, 0, label);
    (void)snprintf(label, sizeof(label), "Ent:%s",
                   history_entity_filter_short_name(state->history_entity_filter));
    append_history_filter_button(out, out_size, &cursor, starts, ends, 1, label);
    (void)snprintf(label, sizeof(label), "Act:%s",
                   history_action_filter_short_name(state->history_action_filter));
    append_history_filter_button(out, out_size, &cursor, starts, ends, 2, label);
    if (state->history_from_date[0] || state->history_to_date[0]) {
        (void)snprintf(label, sizeof(label), "Date:%s..%s",
                       state->history_from_date[0] ? state->history_from_date : "*",
                       state->history_to_date[0] ? state->history_to_date : "*");
    } else {
        (void)snprintf(label, sizeof(label), "Date:%s",
                       history_date_filter_short_name(state->history_date_preset));
    }
    append_history_filter_button(out, out_size, &cursor, starts, ends, 3, label);
    append_history_filter_button(out, out_size, &cursor, starts, ends, 4, "Clear");
}

void fit_text_with_ellipsis(char *const out, const size_t out_size, const char *const text,
                            const size_t width)
{
    if (out == nullptr || out_size == 0) {
        return;
    }
    out[0] = '\0';
    if (text == nullptr || width == 0) {
        return;
    }
    const size_t copy_limit = (width < out_size) ? width : out_size - 1;
    (void)snprintf(out, out_size, "%s", text);
    if (strlen(out) <= copy_limit) {
        return;
    }
    if (copy_limit <= 3) {
        (void)apl_tui_text_truncate_utf8(out, copy_limit);
        return;
    }
    (void)apl_tui_text_truncate_utf8(out, copy_limit - 3);
    (void)apl_tui_text_append(out, out_size, "...");
}

void format_history_identity(const apl_activity_event *const event, char *const out,
                             const size_t out_size)
{
    if (out == nullptr || out_size == 0) {
        return;
    }
    if (event == nullptr || event->entity_type[0] == '\0') {
        (void)snprintf(out, out_size, "unknown record");
    } else if (event->entity_id <= 0) {
        (void)snprintf(out, out_size, "%s (no id)", event->entity_type);
    } else {
        (void)snprintf(out, out_size, "%s #%lld", event->entity_type, (long long)event->entity_id);
    }
}

const char *history_empty_message(const shell_state *const state)
{
    if (!state->history_all_teams && active_team_id(state) <= 0) {
        return "Choose an active team to view its history, or select all teams.";
    }
    if (state->history_scope_has_activity) {
        return "No activity matches these filters. Clear filters to see more.";
    }
    return "No activity recorded in this scope yet.";
}

history_change_visibility history_change_classify(const apl_activity_event *const event,
                                                  const apl_activity_change *const change)
{
    if (event == nullptr || change == nullptr ||
        memchr(event->entity_type, '\0', sizeof(event->entity_type)) == nullptr ||
        memchr(change->field, '\0', sizeof(change->field)) == nullptr) {
        return HISTORY_CHANGE_UNSUPPORTED;
    }
    if (strcmp(change->field, "notes") == 0 || strcmp(change->field, "description") == 0) {
        return HISTORY_CHANGE_REDACTED;
    }
    const apl_record_kind kind = apl_record_kind_from_code(event->entity_type);
    if (kind == APL_RECORD_TEAM &&
        (strcmp(change->field, "name") == 0 || strcmp(change->field, "currency") == 0 ||
         strcmp(change->field, "archived") == 0)) {
        return HISTORY_CHANGE_DISPLAY;
    }
    if (kind == APL_RECORD_LEDGER_ENTRY &&
        (strcmp(change->field, "kind") == 0 || strcmp(change->field, "amount") == 0 ||
         strcmp(change->field, "date") == 0 || strcmp(change->field, "category") == 0 ||
         strcmp(change->field, "reversed_entry") == 0 ||
         strcmp(change->field, "replacement_entry") == 0)) {
        return HISTORY_CHANGE_DISPLAY;
    }
    return HISTORY_CHANGE_UNSUPPORTED;
}

static void safe_history_value(char *const out, const size_t size, const char *const value,
                               const bool missing)
{
    if (missing) {
        (void)snprintf(out, size, "(not recorded)");
        return;
    }
    size_t index = 0;
    while (index + 1 < size && value[index] != '\0') {
        const unsigned char c = (unsigned char)value[index];
        if (c < 32 || c == 127) {
            out[index] = '?';
        } else {
            out[index] = value[index];
        }
        ++index;
    }
    out[index] = '\0';
    if (index == 0) {
        (void)snprintf(out, size, "(empty)");
    }
}

void format_history_change(const apl_activity_event *const event,
                           const apl_activity_change *const change, char *const out,
                           const size_t out_size)
{
    if (out == nullptr || out_size == 0) {
        return;
    }
    const history_change_visibility visibility = history_change_classify(event, change);
    if (visibility != HISTORY_CHANGE_DISPLAY) {
        (void)snprintf(out, out_size, "%s",
                       visibility == HISTORY_CHANGE_REDACTED
                           ? "Sensitive field: (redacted)"
                           : "Unsupported field: (not displayed)");
        return;
    }
    if ((!change->old_missing &&
         memchr(change->old_value, '\0', sizeof(change->old_value)) == nullptr) ||
        (!change->new_missing &&
         memchr(change->new_value, '\0', sizeof(change->new_value)) == nullptr)) {
        (void)snprintf(out, out_size, "%s: (invalid snapshot)", change->field);
        return;
    }
    char before[APL_ACTIVITY_VALUE_MAX], after[APL_ACTIVITY_VALUE_MAX];
    safe_history_value(before, sizeof(before), change->old_value, change->old_missing);
    safe_history_value(after, sizeof(after), change->new_value, change->new_missing);
    const bool unchanged =
        change->old_missing == change->new_missing &&
        (change->old_missing || strcmp(change->old_value, change->new_value) == 0);
    (void)snprintf(out, out_size, "%s%s\n  Before: %s\n  After: %s", change->field,
                   unchanged ? " (unchanged)" : "", before, after);
}

void draw_history_list(shell_state *const state)
{
    struct ncplane *const body = apl_tui_frame_plane(&state->frame, APL_TUI_REGION_BODY);
    if (body == nullptr) {
        return;
    }
    const unsigned cols = apl_tui_frame_layout(&state->frame)->body.cols;
    const char *const scope = state->history_all_teams ? "all teams" : "active team";
    char header[256];
    (void)snprintf(header, sizeof(header), "History: %s (%zu event%s)", scope, state->event_count,
                   state->event_count == 1 ? "" : "s");
    apl_tui_frame_draw_line(body, 0, header);

    unsigned starts[5] = {};
    unsigned ends[5] = {};
    char filters[512];
    build_history_filter_bar(state, filters, sizeof(filters), starts, ends);
    apl_tui_theme_apply(&state->theme, body, APL_TUI_ROLE_BODY);
    apl_tui_frame_draw_line(body, 1, filters);
    apl_tui_theme_reset(body);
    char search_line[APL_TUI_COMMAND_WORD_MAX + 32];
    (void)snprintf(search_line, sizeof(search_line), "/ Search: %s",
                   state->history_search[0] ? state->history_search : "(none)");
    apl_tui_frame_draw_line(body, 2, search_line);

    const unsigned rows = apl_tui_frame_layout(&state->frame)->body.rows;
    if (state->event_count == 0) {
        apl_tui_frame_draw_line(body, 3, history_empty_message(state));
        return;
    }
    constexpr size_t ACTION_WIDTH = 22;
    constexpr size_t PREFIX_WIDTH = 1 + 1 + 16 + 2 + ACTION_WIDTH + 1;
    const bool compact = cols <= PREFIX_WIDTH;
    const size_t summary_width = compact ? cols - 2 : cols - PREFIX_WIDTH;
    const size_t visible = apl_tui_list_visible_count(&state->list);
    for (size_t offset = 0; offset < visible && offset + 3 < rows - 1; ++offset) {
        const size_t index = state->list.offset + offset;
        const apl_activity_event *const event = &state->events[index];
        const bool focused = index == state->list.selected;
        char stamp[17];
        (void)snprintf(stamp, sizeof(stamp), "%.16s", event->occurred_at);
        char action[ACTION_WIDTH + 1];
        fit_text_with_ellipsis(action, sizeof(action), event->action, ACTION_WIDTH);
        char identity[128];
        format_history_identity(event, identity, sizeof(identity));
        char context[APL_ACTIVITY_SUMMARY_MAX + 131];
        (void)snprintf(context, sizeof(context), "%s: %s", identity, event->summary);
        char summary[sizeof(context)];
        fit_text_with_ellipsis(summary, sizeof(summary), compact ? event->summary : context,
                               summary_width);
        char line[sizeof(summary) + 64];
        if (compact) {
            (void)snprintf(line, sizeof(line), "%c %s", focused ? '>' : ' ', summary);
        } else {
            (void)snprintf(line, sizeof(line), "%c %s  %-*s %s", focused ? '>' : ' ', stamp,
                           (int)ACTION_WIDTH, action, summary);
        }
        apl_tui_theme_apply(&state->theme, body,
                            focused ? APL_TUI_ROLE_SELECTION : APL_TUI_ROLE_BODY);
        apl_tui_frame_draw_line(body, (int)(offset + 3), line);
        apl_tui_theme_reset(body);
    }
}

void reload_history_with_status(shell_state *const state, const char *const message)
{
    apl_error error;
    apl_error_init(&error);
    if (load_history(state, &error) != APL_OK) {
        show_error_dialog(state, &error);
        return;
    }
    set_status(state, "%s", message);
}

apl_status open_history_record(shell_state *const state, const apl_activity_event *const event,
                               apl_error *const error)
{
    if (state == nullptr || event == nullptr || event->entity_id <= 0) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT, "This activity has no record to open.");
        return APL_ERR_INVALID_ARGUMENT;
    }
    const apl_record_kind kind = apl_record_kind_from_code(event->entity_type);
    const apl_tui_section section = apl_tui_record_section(kind);
    const int64_t id = event->entity_id;
    const int64_t team_id = active_team_id(state);
    if (section == APL_TUI_SECTION_SETTINGS || section == APL_TUI_SECTION_HISTORY) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT,
                      "Opening this record type from history is not supported yet.");
        return APL_ERR_INVALID_ARGUMENT;
    }
    if (kind != APL_RECORD_TEAM && kind != APL_RECORD_DRIVER &&
        (team_id <= 0 || event->team_id != team_id)) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT,
                      "Select the record's team as active before opening it.");
        return APL_ERR_INVALID_ARGUMENT;
    }
    if (kind == APL_RECORD_BUDGET_PLAN) {
        apl_budget_plan plan = {};
        const apl_status status = apl_budget_service_get(state->app, team_id, id, &plan, error);
        if (status != APL_OK) {
            return status;
        }
        char amount[80];
        (void)apl_money_format(&plan.amount, amount, sizeof(amount));
        char message[APL_TUI_DIALOG_MESSAGE_MAX];
        (void)snprintf(message, sizeof(message),
                       "Budget plan #%lld%s\nPeriod: %s to %s\nCategory: %s\nAmount: %s\n"
                       "Project ID: %lld\nSeason ID: %lld\nNotes: %s",
                       (long long)plan.id, plan.archived ? " (archived)" : "", plan.start_date,
                       plan.end_date, plan.category, amount, (long long)plan.project_id,
                       (long long)plan.season_id, plan.notes[0] ? plan.notes : "(none)");
        apl_tui_dialog_open_error(&state->dialog, "Budget plan", message);
        state->dialog_context = SHELL_DIALOG_CONTEXT_ACTIVITY_DETAIL;
        apl_tui_focus_push(&state->focus, APL_TUI_FOCUS_DIALOG);
        return APL_OK;
    }
    if (kind == APL_RECORD_SESSION || kind == APL_RECORD_DRIVER_OUTCOME) {
        apl_outcome outcome = {};
        int64_t session_id = id;
        if (kind == APL_RECORD_DRIVER_OUTCOME) {
            const apl_status status =
                apl_outcome_detail_get(state->app, team_id, id, &outcome, error);
            if (status != APL_OK) {
                return status;
            }
            session_id = outcome.session_id;
        }
        apl_session_detail detail = {};
        const apl_status status =
            apl_session_detail_load_by_id(state->app, team_id, session_id, &detail, error);
        if (status != APL_OK) {
            return status;
        }
        size_t selected = 0;
        if (kind == APL_RECORD_DRIVER_OUTCOME) {
            while (selected < detail.row_count &&
                   (!detail.rows[selected].has_outcome || detail.rows[selected].outcome.id != id)) {
                ++selected;
            }
            if (selected == detail.row_count) {
                apl_session_detail_free(&detail);
                apl_error_set(error, APL_ERR_NOT_FOUND,
                              "Outcome is not available in this session.");
                return APL_ERR_NOT_FOUND;
            }
        }
        set_section(state, section);
        apl_session_detail_free(&state->race_session_detail);
        state->race_session_detail = detail;
        state->screen = SHELL_SCREEN_SESSION_DETAIL;
        apl_tui_list_set_count(&state->list, detail.row_count);
        apl_tui_list_select(&state->list, selected);
    } else if (kind == APL_RECORD_EVENT) {
        apl_event_detail detail = {};
        const apl_status status = apl_event_detail_load(state->app, team_id, id, &detail, error);
        if (status != APL_OK) {
            return status;
        }
        set_section(state, section);
        apl_event_detail_free(&state->race_event_detail);
        state->race_event_detail = detail;
        state->screen = SHELL_SCREEN_EVENT_DETAIL;
        apl_tui_list_set_count(&state->list, detail.session_count);
        apl_tui_list_select(&state->list, 0);
    } else if (kind == APL_RECORD_TEAM) {
        apl_team team = {};
        const apl_status status = apl_team_service_get(state->app, id, &team, error);
        if (status != APL_OK) {
            return status;
        }
        set_section(state, section);
        state->detail = team;
        state->screen = SHELL_SCREEN_TEAM_DETAIL;
    } else if (kind == APL_RECORD_DRIVER || kind == APL_RECORD_MEMBERSHIP) {
        int64_t driver_id = id;
        if (kind == APL_RECORD_MEMBERSHIP) {
            apl_membership membership = {};
            const apl_status status =
                apl_membership_service_get(state->app, team_id, id, &membership, error);
            if (status != APL_OK) {
                return status;
            }
            driver_id = membership.driver_id;
        }
        apl_driver driver = {};
        apl_status status = apl_driver_service_get(state->app, driver_id, &driver, error);
        if (status == APL_OK) {
            status = load_driver_memberships(state, driver_id, error);
        }
        if (status != APL_OK) {
            return status;
        }
        set_section(state, section);
        state->driver_detail = driver;
        state->screen = SHELL_SCREEN_PERSON_DETAIL;
    } else if (kind == APL_RECORD_SEASON) {
        apl_season season = {};
        const apl_status status = apl_season_service_get(state->app, team_id, id, &season, error);
        if (status != APL_OK) {
            return status;
        }
        set_section(state, section);
        state->season_detail = season;
        state->screen = SHELL_SCREEN_SEASON_DETAIL;
    } else if (kind == APL_RECORD_CAR) {
        apl_car car = {};
        const apl_status status = apl_car_service_get(state->app, team_id, id, &car, error);
        if (status != APL_OK) {
            return status;
        }
        set_section(state, section);
        state->car_detail = car;
        state->screen = SHELL_SCREEN_CAR_DETAIL;
    } else if (kind == APL_RECORD_PART_TYPE) {
        apl_part_type type = {};
        const apl_status status = apl_part_type_service_get(state->app, team_id, id, &type, error);
        if (status != APL_OK) {
            return status;
        }
        set_section(state, section);
        state->part_type_detail = type;
        state->screen = SHELL_SCREEN_PART_TYPE_DETAIL;
    } else if (kind == APL_RECORD_PART_UNIT || kind == APL_RECORD_LIFECYCLE_EVENT) {
        int64_t unit_id = id;
        if (kind == APL_RECORD_LIFECYCLE_EVENT) {
            apl_lifecycle_event lifecycle = {};
            const apl_status status =
                apl_lifecycle_service_get(state->app, team_id, id, &lifecycle, error);
            if (status != APL_OK) {
                return status;
            }
            unit_id = lifecycle.unit_id > 0 ? lifecycle.unit_id : lifecycle.old_unit_id;
            if (unit_id <= 0) {
                apl_error_set(error, APL_ERR_NOT_FOUND,
                              "No part unit is available for this event.");
                return APL_ERR_NOT_FOUND;
            }
        }
        apl_part_unit unit = {};
        apl_status status = apl_part_unit_service_get(state->app, team_id, unit_id, &unit, error);
        if (status != APL_OK) {
            return status;
        }
        set_section(state, section);
        status = load_part_unit_detail(state, unit_id, error);
        if (status != APL_OK) {
            set_section(state, APL_TUI_SECTION_HISTORY);
            return status;
        }
        if (kind == APL_RECORD_LIFECYCLE_EVENT) {
            for (size_t index = 0; index < state->unit_event_count; ++index) {
                if (state->unit_events[index].event.id == id) {
                    apl_tui_list_select(&state->list, index);
                    break;
                }
            }
        }
        state->dialog_part_unit_id = unit_id;
        state->screen = SHELL_SCREEN_PART_UNIT_DETAIL;
    } else if (kind == APL_RECORD_LEDGER_ENTRY) {
        apl_ledger_entry entry = {};
        apl_status status = apl_ledger_service_get(state->app, team_id, id, &entry, error);
        if (status == APL_OK) {
            status = load_entry_activity(state, id, error);
        }
        if (status != APL_OK) {
            return status;
        }
        set_section(state, section);
        state->entry_detail = entry;
        state->screen = SHELL_SCREEN_MONEY_DETAIL;
    } else if (kind == APL_RECORD_PROJECT || kind == APL_RECORD_PROJECT_UPDATE) {
        int64_t project_id = id;
        if (kind == APL_RECORD_PROJECT_UPDATE) {
            apl_project_update update = {};
            const apl_status status =
                apl_project_service_get_update(state->app, team_id, id, &update, error);
            if (status != APL_OK) {
                return status;
            }
            project_id = update.project_id;
        }
        apl_project project = {};
        apl_status status =
            apl_project_service_get(state->app, team_id, project_id, &project, error);
        if (status != APL_OK) {
            return status;
        }
        set_section(state, section);
        status = load_project_detail(state, project_id, error);
        if (status != APL_OK) {
            set_section(state, APL_TUI_SECTION_HISTORY);
            return status;
        }
        state->screen = SHELL_SCREEN_PROJECT_DETAIL;
    } else {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT,
                      "Opening this record type from history is not supported yet.");
        return APL_ERR_INVALID_ARGUMENT;
    }
    state->history_return_pending = true;
    set_status(state, "Record from history. Esc returns to history.");
    return APL_OK;
}

void handle_history_input(shell_state *const state, const uint32_t id)
{
    if (handle_body_list_navigation(state, id)) {
        return;
    }
    switch (id) {
    case NCKEY_ESC:
        set_section(state, APL_TUI_SECTION_TEAMS);
        return;
    case '/':
        apl_tui_dialog_open_form(&state->dialog, "Search History",
                                 "Search visible activity summaries. Leave blank to clear.");
        (void)apl_tui_dialog_add_field(&state->dialog, "Search", state->history_search, false);
        state->dialog_context = SHELL_DIALOG_CONTEXT_SECTION_SEARCH;
        apl_tui_focus_push(&state->focus, APL_TUI_FOCUS_DIALOG);
        return;
    case 'a':
    case 'A':
        state->history_all_teams = !state->history_all_teams;
        reload_history_with_status(state, state->history_all_teams
                                              ? "History scope: all teams (explicit)."
                                              : "History scope: active team.");
        return;
    case 'f':
    case 'F':
        state->history_entity_filter =
            (state->history_entity_filter + 1) % history_entity_filter_count();
        reload_history_with_status(state, "Entity filter changed.");
        return;
    case 'g':
    case 'G':
        state->history_action_filter =
            (state->history_action_filter + 1) % history_action_filter_count();
        reload_history_with_status(state, "Action filter changed.");
        return;
    case 'd':
        state->history_from_date[0] = '\0';
        state->history_to_date[0] = '\0';
        state->history_date_preset = (state->history_date_preset + 1) % 4;
        reload_history_with_status(state, "Date filter changed.");
        return;
    case 'D':
        apl_tui_dialog_open_form(&state->dialog, "History date range",
                                 "Enter optional inclusive dates (YYYY-MM-DD).");
        (void)apl_tui_dialog_add_field(&state->dialog, "From", state->history_from_date, false);
        (void)apl_tui_dialog_add_field(&state->dialog, "To", state->history_to_date, false);
        state->dialog_context = SHELL_DIALOG_CONTEXT_HISTORY_DATES;
        apl_tui_focus_push(&state->focus, APL_TUI_FOCUS_DIALOG);
        return;
    case 'c':
    case 'C':
        state->history_all_teams = false;
        state->history_entity_filter = 0;
        state->history_action_filter = 0;
        state->history_date_preset = 0;
        state->history_from_date[0] = '\0';
        state->history_to_date[0] = '\0';
        state->history_search[0] = '\0';
        reload_history_with_status(state, "History filters cleared; scope is the active team.");
        return;
    case 'o':
    case 'O':
        if (state->event_count > 0 && state->list.selected < state->event_count) {
            apl_error error;
            apl_error_init(&error);
            if (open_history_record(state, &state->events[state->list.selected], &error) !=
                APL_OK) {
                show_error_dialog(state, &error);
            }
        } else {
            set_status_warning(state, "No history entry is selected.");
        }
        return;
    case 'q':
    case 'Q':
        state->quit = true;
        return;
    default:
        break;
    }
    if (is_enter_key(id) && state->event_count > 0 && state->list.selected < state->event_count) {
        const int64_t event_id = state->events[state->list.selected].id;
        apl_activity_event event = {};
        apl_activity_change *changes = nullptr;
        size_t change_count = 0;
        apl_error error;
        apl_error_init(&error);
        if (apl_activity_service_get(state->app, event_id, &event, &changes, &change_count,
                                     &error) != APL_OK) {
            show_error_dialog(state, &error);
            return;
        }
        char message[APL_TUI_DIALOG_MESSAGE_MAX];
        int used = snprintf(message, sizeof(message),
                            "%s\nAction: %s\nRecord: %s #%lld\nWhen: %s\n"
                            "Esc returns to history; o opens the record.\n",
                            event.summary, event.action, event.entity_type,
                            (long long)event.entity_id, event.occurred_at);
        if (change_count == 0 && used > 0 && (size_t)used < sizeof(message)) {
            used += snprintf(message + (size_t)used, sizeof(message) - (size_t)used,
                             "\nNo field snapshots recorded.");
        }
        for (size_t index = 0; index < change_count && used > 0 && (size_t)used < sizeof(message);
             ++index) {
            char rendered[2 * APL_ACTIVITY_VALUE_MAX + 128];
            format_history_change(&event, &changes[index], rendered, sizeof(rendered));
            used += snprintf(message + (size_t)used, sizeof(message) - (size_t)used, "\n%s\n",
                             rendered);
        }
        apl_activity_service_free_changes(changes);
        apl_tui_dialog_open_error(&state->dialog, "Activity detail", message);
        state->dialog_context = SHELL_DIALOG_CONTEXT_ACTIVITY_DETAIL;
        apl_tui_focus_push(&state->focus, APL_TUI_FOCUS_DIALOG);
        return;
    }
}
