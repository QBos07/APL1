#include "tui/shell_internal.h"

static const char *dialog_value(const shell_state *const state, const unsigned index)
{
    const apl_tui_dialog_field *const field = apl_tui_dialog_field_at(&state->dialog, index);
    return field != nullptr ? field->value : "";
}

static unsigned parts_filter_error_field(const apl_error *const error)
{
    switch (apl_error_field_id(error)) {
    case APL_FIELD_LIFECYCLE_ACTION:
        return 0;
    case APL_FIELD_CAR:
        return 1;
    case APL_FIELD_POSITION:
        return 2;
    case APL_FIELD_DATE:
        return 3;
    case APL_FIELD_CATEGORY:
        return 6;
    default:
        return 5;
    }
}

static void begin_lifecycle_review(shell_state *const state)
{
    state->pending_lifecycle_action = APL_LIFECYCLE_INSTALL;
    if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_REMOVE) {
        state->pending_lifecycle_action = APL_LIFECYCLE_REMOVE;
    } else if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_REPAIR) {
        state->pending_lifecycle_action = APL_LIFECYCLE_REPAIR;
    } else if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_DISPOSE) {
        state->pending_lifecycle_action = APL_LIFECYCLE_DISPOSE;
    }
    (void)snprintf(state->pending_lifecycle_unit, sizeof(state->pending_lifecycle_unit), "%s",
                   dialog_value(state, 0));
    (void)snprintf(state->pending_lifecycle_car, sizeof(state->pending_lifecycle_car), "%s",
                   dialog_value(state, 1));
    (void)snprintf(state->pending_lifecycle_position, sizeof(state->pending_lifecycle_position),
                   "%s", dialog_value(state, 2));
    (void)snprintf(state->pending_lifecycle_date, sizeof(state->pending_lifecycle_date), "%s",
                   dialog_value(state, 3));
    (void)snprintf(state->pending_lifecycle_event, sizeof(state->pending_lifecycle_event), "%s",
                   dialog_value(state, 4));
    (void)snprintf(state->pending_lifecycle_reason, sizeof(state->pending_lifecycle_reason), "%s",
                   dialog_value(state, 5));
    (void)snprintf(state->pending_lifecycle_usage, sizeof(state->pending_lifecycle_usage), "%s",
                   dialog_value(state, 6));
    (void)snprintf(state->pending_lifecycle_notes, sizeof(state->pending_lifecycle_notes), "%s",
                   dialog_value(state, 7));

    const char *effect = "record the lifecycle event";
    switch (state->pending_lifecycle_action) {
    case APL_LIFECYCLE_INSTALL:
        effect = "record this unit as fitted at the selected car/position";
        break;
    case APL_LIFECYCLE_REMOVE:
        effect = "record that no unit remains fitted at the selected car/position";
        break;
    case APL_LIFECYCLE_REPAIR:
        effect = "record work performed without changing current fitment";
        break;
    case APL_LIFECYCLE_DISPOSE:
        effect = "record that the unit leaves service; a fitted unit must be removed first";
        break;
    default:
        break;
    }
    char message[APL_TUI_DIALOG_MESSAGE_MAX];
    (void)snprintf(
        message, sizeof(message),
        "%s unit %s on %s%s%s%s%s. Confirm to write the lifecycle and audit event; "
        "Cancel makes no change. Expected effect: %s.",
        apl_lifecycle_action_label(state->pending_lifecycle_action), state->pending_lifecycle_unit,
        state->pending_lifecycle_date[0] != '\0' ? state->pending_lifecycle_date
                                                 : "(date not entered)",
        state->pending_lifecycle_car[0] != '\0' ? " at " : "", state->pending_lifecycle_car,
        state->pending_lifecycle_position[0] != '\0' ? " / " : "",
        state->pending_lifecycle_position, effect);
    close_shell_dialog(state);
    state->pending = SHELL_PENDING_APPLY_LIFECYCLE;
    apl_tui_dialog_open_confirm(&state->dialog, "Review lifecycle action", message);
    apl_tui_focus_push(&state->focus, APL_TUI_FOCUS_DIALOG);
}

static void restore_lifecycle_form(shell_state *const state, const apl_error *const error)
{
    open_lifecycle_dialog(state, state->pending_lifecycle_action);
    apl_tui_dialog_set_field_value(&state->dialog, 0, state->pending_lifecycle_unit);
    apl_tui_dialog_set_field_value(&state->dialog, 1, state->pending_lifecycle_car);
    apl_tui_dialog_set_field_value(&state->dialog, 2, state->pending_lifecycle_position);
    apl_tui_dialog_set_field_value(&state->dialog, 3, state->pending_lifecycle_date);
    apl_tui_dialog_set_field_value(&state->dialog, 4, state->pending_lifecycle_event);
    apl_tui_dialog_set_field_value(&state->dialog, 5, state->pending_lifecycle_reason);
    apl_tui_dialog_set_field_value(&state->dialog, 6, state->pending_lifecycle_usage);
    apl_tui_dialog_set_field_value(&state->dialog, 7, state->pending_lifecycle_notes);
    const unsigned field = lifecycle_form_error_field(error);
    state->dialog.focus = field;
    apl_tui_dialog_set_field_error(&state->dialog, field, apl_error_message(error));
}

static unsigned replace_form_error_field(const apl_error *const error)
{
    switch (apl_error_field_id(error)) {
    case APL_FIELD_OLD_UNIT:
        return 0;
    case APL_FIELD_NEW_UNIT:
        return 1;
    case APL_FIELD_CAR:
        return 2;
    case APL_FIELD_POSITION:
        return 3;
    case APL_FIELD_DATE:
        return 4;
    case APL_FIELD_EVENT_LABEL:
        return 5;
    case APL_FIELD_REASON:
        return 6;
    case APL_FIELD_USAGE:
        return 7;
    case APL_FIELD_NOTES:
        return 8;
    case APL_FIELD_TRANSACTION:
        return 9;
    default:
        return 4;
    }
}

static void restore_replace_form(shell_state *const state, const apl_error *const error)
{
    open_replace_dialog_direct(state);
    apl_tui_dialog_set_field_value(&state->dialog, 0, state->replace_old_unit);
    apl_tui_dialog_set_field_value(&state->dialog, 1, state->replace_new_unit);
    apl_tui_dialog_set_field_value(&state->dialog, 2, state->replace_car);
    apl_tui_dialog_set_field_value(&state->dialog, 3, state->replace_position);
    apl_tui_dialog_set_field_value(&state->dialog, 4, state->replace_date);
    apl_tui_dialog_set_field_value(&state->dialog, 5, state->replace_event);
    apl_tui_dialog_set_field_value(&state->dialog, 6, state->replace_reason);
    apl_tui_dialog_set_field_value(&state->dialog, 7, state->replace_usage);
    apl_tui_dialog_set_field_value(&state->dialog, 8, state->replace_notes);
    apl_tui_dialog_set_field_value(&state->dialog, 9, state->replace_transaction);
    const unsigned field = replace_form_error_field(error);
    state->dialog.focus = field;
    apl_tui_dialog_set_field_error(&state->dialog, field, apl_error_message(error));
}

static void begin_replace_review(shell_state *const state)
{
    state->pending = SHELL_PENDING_APPLY_REPLACE;
    char message[APL_TUI_DIALOG_MESSAGE_MAX];
    char cost_summary[128];
    if (state->replace_transaction[0] != '\0') {
        (void)snprintf(cost_summary, sizeof(cost_summary),
                       " Expense transaction #%s will be linked.", state->replace_transaction);
    } else {
        (void)snprintf(cost_summary, sizeof(cost_summary), " No cost link will be added.");
    }
    (void)snprintf(message, sizeof(message),
                   "Replace old unit %s with new unit %s%s%s on %s%s%s.%s Confirm to save "
                   "atomically; the old unit's history and the new unit remain inspectable.",
                   state->replace_old_unit, state->replace_new_unit,
                   state->replace_car[0] != '\0' ? " at car " : "",
                   state->replace_car[0] != '\0' ? state->replace_car : "", state->replace_date,
                   state->replace_position[0] != '\0' ? " position " : "",
                   state->replace_position[0] != '\0' ? state->replace_position : "", cost_summary);
    apl_tui_dialog_open_confirm(&state->dialog, "Confirm replacement", message);
    apl_tui_focus_push(&state->focus, APL_TUI_FOCUS_DIALOG);
}

void handle_dialog_input(shell_state *const state, const ncinput *const input)
{
    const uint32_t id = input->id;
    if (state->dialog.kind == APL_TUI_DIALOG_FORM && state->dialog.form.validation[0] != '\0' &&
        (id == NCKEY_PGUP || id == NCKEY_PGDOWN)) {
        apl_tui_dialog_scroll_message(&state->dialog, id == NCKEY_PGUP ? -1 : 1);
        return;
    }
    if (state->dialog.kind == APL_TUI_DIALOG_CONFIRM && (id == NCKEY_PGUP || id == NCKEY_PGDOWN)) {
        apl_tui_dialog_scroll_message(&state->dialog, id == NCKEY_PGUP ? -6 : 6);
        return;
    }
    if (state->dialog.kind == APL_TUI_DIALOG_ERROR) {
        const int page = state->dialog.message_rows > 0 ? (int)state->dialog.message_rows : 6;
        switch (id) {
        case NCKEY_UP:
        case NCKEY_SCROLL_UP:
            apl_tui_dialog_scroll_message(&state->dialog, -1);
            return;
        case NCKEY_DOWN:
        case NCKEY_SCROLL_DOWN:
            apl_tui_dialog_scroll_message(&state->dialog, 1);
            return;
        case NCKEY_PGUP:
            apl_tui_dialog_scroll_message(&state->dialog, -page);
            return;
        case NCKEY_PGDOWN:
            apl_tui_dialog_scroll_message(&state->dialog, page);
            return;
        case NCKEY_HOME:
        case NCKEY_END:
            if (state->dialog.message_wrap != APL_TUI_MESSAGE_LOGICAL) {
                state->dialog.message_offset =
                    id == NCKEY_HOME ? 0 : state->dialog.message_max_offset;
                return;
            }
            break;
        default:
            break;
        }
    }
    if ((id == 'o' || id == 'O') && state->screen == SHELL_SCREEN_HISTORY_LIST &&
        state->dialog_context == SHELL_DIALOG_CONTEXT_ACTIVITY_DETAIL &&
        strcmp(state->dialog.title, "Activity detail") == 0) {
        close_shell_dialog(state);
        handle_history_input(state, 'o');
        return;
    }
    if (id == NCKEY_LEFT || id == NCKEY_UP) {
        apl_tui_dialog_move_focus(&state->dialog, -1);
        return;
    }
    if (id == NCKEY_RIGHT || id == NCKEY_DOWN) {
        apl_tui_dialog_move_focus(&state->dialog, 1);
        return;
    }
    if (id == NCKEY_TAB) {
        apl_tui_dialog_move_focus(&state->dialog, ncinput_shift_p(input) ? -1 : 1);
        return;
    }
    if (id == NCKEY_BACKSPACE || id == 127) {
        apl_tui_dialog_backspace(&state->dialog);
        return;
    }
    if (id >= 0x20 && id < PRETERUNICODEBASE && input->utf8[0] != '\0') {
        apl_tui_dialog_insert_text(&state->dialog, input->utf8);
        return;
    }

    apl_tui_dialog_result result = APL_TUI_DIALOG_PENDING;
    if (is_enter_key(id)) {
        result = apl_tui_dialog_activate(&state->dialog);
    } else if (id == NCKEY_ESC) {
        result = apl_tui_dialog_dismiss(&state->dialog);
    }
    if (result == APL_TUI_DIALOG_PENDING) {
        return;
    }

    apl_error error;
    apl_error_init(&error);

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_TEAM_PICKER) {
        finish_team_picker(state, result);
        return;
    }
    if (state->dialog_context == SHELL_DIALOG_CONTEXT_DRIVER_PICKER) {
        finish_driver_picker(state, result);
        return;
    }
    if (state->dialog_context == SHELL_DIALOG_CONTEXT_SEASON_PICKER) {
        finish_season_picker(state, result);
        return;
    }
    if (state->dialog_context == SHELL_DIALOG_CONTEXT_EVENT_FILTER) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            return;
        }
        const apl_tui_dialog_field *const search = apl_tui_dialog_field_at(&state->dialog, 0);
        const apl_tui_dialog_field *const from = apl_tui_dialog_field_at(&state->dialog, 1);
        const apl_tui_dialog_field *const to = apl_tui_dialog_field_at(&state->dialog, 2);
        const apl_tui_dialog_field *const season = apl_tui_dialog_field_at(&state->dialog, 3);
        apl_event_filter filter = {};
        if (strlen(search->value) >= sizeof(filter.search)) {
            apl_tui_dialog_set_field_error(&state->dialog, 0, "Search text is too long.");
            return;
        }
        if (apl_reference_date_normalize(from->value, "From", filter.from_date,
                                         sizeof(filter.from_date), &error) != APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 1, apl_error_message(&error));
            return;
        }
        if (apl_reference_date_normalize(to->value, "To", filter.to_date, sizeof(filter.to_date),
                                         &error) != APL_OK ||
            apl_reference_date_range_validate(filter.from_date, filter.to_date, "Events", &error) !=
                APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 2, apl_error_message(&error));
            return;
        }
        if (project_resolve_season(state, season->value, &filter.season_id, &error) != APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 3, apl_error_message(&error));
            return;
        }
        (void)memcpy(filter.search, search->value, strlen(search->value) + 1);
        const apl_event_filter previous = state->event_filter;
        state->event_filter = filter;
        if (load_race_events(state, &error) != APL_OK) {
            state->event_filter = previous;
            apl_tui_dialog_set_field_error(&state->dialog, 0, apl_error_message(&error));
        } else {
            close_shell_dialog(state);
            set_status(state, "Event filters applied.");
        }
        return;
    }
    if (state->dialog_context == SHELL_DIALOG_CONTEXT_ACTIVITY_DETAIL) {
        close_shell_dialog(state);
        return;
    }
    if (state->dialog_context == SHELL_DIALOG_CONTEXT_SECTION_SEARCH) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            return;
        }
        const apl_tui_dialog_field *const field = apl_tui_dialog_field_at(&state->dialog, 0);
        if (state->screen == SHELL_SCREEN_HISTORY_LIST) {
            char previous[sizeof(state->history_search)];
            memcpy(previous, state->history_search, sizeof(previous));
            (void)snprintf(state->history_search, sizeof(state->history_search), "%s",
                           field->value);
            if (load_history(state, &error) != APL_OK) {
                memcpy(state->history_search, previous, sizeof(previous));
                apl_tui_dialog_set_field_error(&state->dialog, 0, apl_error_message(&error));
                return;
            }
            close_shell_dialog(state);
            set_status(state, "History search applied.");
            return;
        }
        const bool people = state->screen == SHELL_SCREEN_PEOPLE_LIST;
        char *const search = people ? state->people_search : state->team_search;
        (void)snprintf(search, APL_TUI_COMMAND_WORD_MAX, "%s", field->value);
        close_shell_dialog(state);
        const apl_status status =
            people ? load_people(state, 0, &error) : refresh_teams(state, 0, &error);
        if (status != APL_OK) {
            show_error_dialog(state, &error);
        } else {
            set_status(state, "Search applied; press C to clear.");
        }
        return;
    }
    if (state->dialog_context == SHELL_DIALOG_CONTEXT_HISTORY_DATES) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            return;
        }
        const apl_tui_dialog_field *const from = apl_tui_dialog_field_at(&state->dialog, 0);
        const apl_tui_dialog_field *const to = apl_tui_dialog_field_at(&state->dialog, 1);
        char start[APL_REFERENCE_DATE_MAX] = "";
        char end[APL_REFERENCE_DATE_MAX] = "";
        if (apl_reference_date_normalize(from->value, "From", start, sizeof(start), &error) !=
            APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 0, apl_error_message(&error));
            return;
        }
        if (apl_reference_date_normalize(to->value, "To", end, sizeof(end), &error) != APL_OK ||
            apl_reference_date_range_validate(start, end, "History", &error) != APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 1, apl_error_message(&error));
            return;
        }
        (void)snprintf(state->history_from_date, sizeof(state->history_from_date), "%s", start);
        (void)snprintf(state->history_to_date, sizeof(state->history_to_date), "%s", end);
        state->history_date_preset = 0;
        close_shell_dialog(state);
        reload_history_with_status(state, "History date range applied.");
        return;
    }

    if (state->dialog_context >= SHELL_DIALOG_CONTEXT_SEASON_CREATE &&
        state->dialog_context <= SHELL_DIALOG_CONTEXT_MEMBERSHIP_END) {
        const shell_dialog_context context = state->dialog_context;
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Cancelled without writing.");
            return;
        }
        bool saved = false;
        if (context == SHELL_DIALOG_CONTEXT_SEASON_CREATE ||
            context == SHELL_DIALOG_CONTEXT_SEASON_EDIT) {
            const apl_tui_dialog_field *const label = apl_tui_dialog_field_at(&state->dialog, 0);
            const apl_tui_dialog_field *const start = apl_tui_dialog_field_at(&state->dialog, 1);
            const apl_tui_dialog_field *const end = apl_tui_dialog_field_at(&state->dialog, 2);
            const apl_tui_dialog_field *const notes = apl_tui_dialog_field_at(&state->dialog, 3);
            saved = (context == SHELL_DIALOG_CONTEXT_SEASON_CREATE)
                        ? perform_season_create(state, label ? label->value : "",
                                                start ? start->value : "", end ? end->value : "",
                                                notes ? notes->value : "", &error)
                        : perform_season_update(state, label ? label->value : "",
                                                start ? start->value : "", end ? end->value : "",
                                                notes ? notes->value : "", &error);
        } else if (context == SHELL_DIALOG_CONTEXT_CAR_CREATE ||
                   context == SHELL_DIALOG_CONTEXT_CAR_EDIT) {
            const apl_tui_dialog_field *const label = apl_tui_dialog_field_at(&state->dialog, 0);
            const apl_tui_dialog_field *const chassis = apl_tui_dialog_field_at(&state->dialog, 1);
            const apl_tui_dialog_field *const notes = apl_tui_dialog_field_at(&state->dialog, 2);
            saved = (context == SHELL_DIALOG_CONTEXT_CAR_CREATE)
                        ? perform_car_create(state, label ? label->value : "",
                                             chassis ? chassis->value : "",
                                             notes ? notes->value : "", &error)
                        : perform_car_update(state, label ? label->value : "",
                                             chassis ? chassis->value : "",
                                             notes ? notes->value : "", &error);
        } else if (context == SHELL_DIALOG_CONTEXT_DRIVER_CREATE ||
                   context == SHELL_DIALOG_CONTEXT_DRIVER_EDIT) {
            const apl_tui_dialog_field *const name = apl_tui_dialog_field_at(&state->dialog, 0);
            const apl_tui_dialog_field *const short_name =
                apl_tui_dialog_field_at(&state->dialog, 1);
            const apl_tui_dialog_field *const notes = apl_tui_dialog_field_at(&state->dialog, 2);
            saved = (context == SHELL_DIALOG_CONTEXT_DRIVER_CREATE)
                        ? perform_driver_create(state, name ? name->value : "",
                                                short_name ? short_name->value : "",
                                                notes ? notes->value : "", &error)
                        : perform_driver_update(state, name ? name->value : "",
                                                short_name ? short_name->value : "",
                                                notes ? notes->value : "", &error);
        } else if (context == SHELL_DIALOG_CONTEXT_MEMBERSHIP_ADD) {
            const apl_tui_dialog_field *const start = apl_tui_dialog_field_at(&state->dialog, 0);
            const apl_tui_dialog_field *const end = apl_tui_dialog_field_at(&state->dialog, 1);
            const apl_tui_dialog_field *const role = apl_tui_dialog_field_at(&state->dialog, 2);
            const apl_tui_dialog_field *const notes = apl_tui_dialog_field_at(&state->dialog, 3);
            saved =
                perform_membership_add(state, start ? start->value : "", end ? end->value : "",
                                       role ? role->value : "", notes ? notes->value : "", &error);
        } else if (context == SHELL_DIALOG_CONTEXT_MEMBERSHIP_END) {
            const apl_tui_dialog_field *const end = apl_tui_dialog_field_at(&state->dialog, 1);
            saved = perform_membership_end(state, end ? end->value : "", &error);
        }
        if (saved) {
            close_shell_dialog(state);
        } else if (state->dialog_context == context) {
            apl_tui_dialog_set_field_error(&state->dialog,
                                           reference_form_error_field(context, &error),
                                           apl_error_message(&error));
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_OUTCOME_CONFLICT) {
        finish_outcome_conflict(state, result);
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_OUTCOME_SUMMARY) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Summary cancelled.");
        } else {
            (void)show_outcome_summary(state, &error);
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_OUTCOME_FORM) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Outcome entry cancelled without writing.");
        } else if (save_outcome_form(state, &error)) {
            close_shell_dialog(state);
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_OUTCOME_REVIEW) {
        finish_outcome_review(state, result);
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_EVENT_CREATE ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_EVENT_EDIT ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_SESSION_CREATE ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_SESSION_EDIT) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Cancelled without writing.");
            return;
        }
        if (save_event_form(state, &error)) {
            close_shell_dialog(state);
        } else {
            unsigned field = 0;
            if (apl_error_field_id(&error) == APL_FIELD_DATE)
                field = 1;
            if (apl_error_field_id(&error) == APL_FIELD_SEASON)
                field = 2;
            apl_tui_dialog_set_field_error(&state->dialog, field, apl_error_message(&error));
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_PROJECT_CREATE ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_PROJECT_EDIT) {
        const shell_dialog_context context = state->dialog_context;
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Project cancelled without writing.");
            return;
        }
        const bool saved =
            (context == SHELL_DIALOG_CONTEXT_PROJECT_CREATE)
                ? perform_project_create(state, dialog_value(state, 0), dialog_value(state, 1),
                                         dialog_value(state, 2), dialog_value(state, 3),
                                         dialog_value(state, 4), dialog_value(state, 5),
                                         dialog_value(state, 6), dialog_value(state, 7),
                                         dialog_value(state, 8), &error)
                : perform_project_update(state, dialog_value(state, 0), dialog_value(state, 1),
                                         dialog_value(state, 2), dialog_value(state, 3),
                                         dialog_value(state, 4), dialog_value(state, 5),
                                         dialog_value(state, 6), dialog_value(state, 7),
                                         dialog_value(state, 8), &error);
        if (saved) {
            close_shell_dialog(state);
        } else if (state->dialog_context == context) {
            apl_tui_dialog_set_field_error(&state->dialog, project_form_error_field(&error),
                                           apl_error_message(&error));
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_PROJECT_UPDATE) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Project update cancelled without writing.");
            return;
        }
        const bool saved =
            perform_project_log_update(state, dialog_value(state, 0), dialog_value(state, 1),
                                       dialog_value(state, 2), dialog_value(state, 3), &error);
        if (saved) {
            close_shell_dialog(state);
        } else if (state->dialog_context == SHELL_DIALOG_CONTEXT_PROJECT_UPDATE) {
            apl_tui_dialog_set_field_error(&state->dialog, project_update_form_error_field(&error),
                                           apl_error_message(&error));
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_PROJECT_FILTER) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Project filters unchanged.");
            return;
        }
        char status_display[APL_PROJECT_STATUS_MAX];
        char status_key[APL_PROJECT_STATUS_MAX];
        apl_status filter_status = apl_project_label_normalize(
            dialog_value(state, 0), "status filter", status_display, sizeof(status_display),
            status_key, sizeof(status_key), &error);
        if (filter_status != APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 0, apl_error_message(&error));
            return;
        }
        int64_t season = 0;
        filter_status = project_resolve_season(state, dialog_value(state, 1), &season, &error);
        if (filter_status != APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 1, apl_error_message(&error));
            return;
        }
        char category_display[APL_PROJECT_CATEGORY_MAX];
        char category_key[APL_PROJECT_CATEGORY_MAX];
        filter_status = apl_project_label_normalize(dialog_value(state, 2), "category filter",
                                                    category_display, sizeof(category_display),
                                                    category_key, sizeof(category_key), &error);
        if (filter_status != APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 2, apl_error_message(&error));
            return;
        }
        const char *const search = dialog_value(state, 3);
        if (strlen(search) >= sizeof(state->project_search)) {
            apl_tui_dialog_set_field_error(&state->dialog, 3, "Search text is too long.");
            return;
        }
        (void)snprintf(state->project_status_filter, sizeof(state->project_status_filter), "%s",
                       status_key);
        state->project_season_filter = season;
        (void)snprintf(state->project_category_filter, sizeof(state->project_category_filter), "%s",
                       category_key);
        (void)memcpy(state->project_search, search, strlen(search) + 1);
        close_shell_dialog(state);
        if (load_projects(state, 0, &error) != APL_OK) {
            show_error_dialog(state, &error);
            return;
        }
        set_status(state, "Project filters applied.");
        return;
    }

    /* Parts dialogs (Phase 6). */
    if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_TYPE_CREATE ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_PART_TYPE_EDIT) {
        const shell_dialog_context context = state->dialog_context;
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Part type cancelled without writing.");
            return;
        }
        const bool saved =
            (context == SHELL_DIALOG_CONTEXT_PART_TYPE_CREATE)
                ? perform_part_type_create(state, dialog_value(state, 0), dialog_value(state, 1),
                                           dialog_value(state, 2), dialog_value(state, 3), &error)
                : perform_part_type_update(state, dialog_value(state, 0), dialog_value(state, 1),
                                           dialog_value(state, 2), dialog_value(state, 3), &error);
        if (saved) {
            close_shell_dialog(state);
        } else if (state->dialog_context == context) {
            apl_tui_dialog_set_field_error(&state->dialog, part_type_form_error_field(&error),
                                           apl_error_message(&error));
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_UNIT_CREATE ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_PART_UNIT_EDIT) {
        const shell_dialog_context context = state->dialog_context;
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            if (state->replacement_create_pending) {
                state->replacement_create_pending = false;
                set_status(state, "Inline unit creation cancelled; no replacement was recorded.");
            } else {
                set_status(state, "Part unit cancelled without writing.");
            }
            return;
        }
        if (context == SHELL_DIALOG_CONTEXT_PART_UNIT_CREATE) {
            int64_t type_id = 0;
            const apl_status resolve_status =
                part_resolve_type_id_for_dialog(state, dialog_value(state, 0), &type_id, &error);
            if (resolve_status != APL_OK) {
                apl_tui_dialog_set_field_error(&state->dialog, 0, apl_error_message(&error));
                return;
            }
            const bool saved = perform_part_unit_create(
                state, dialog_value(state, 0), dialog_value(state, 1), dialog_value(state, 2),
                dialog_value(state, 3), dialog_value(state, 4), &error);
            if (saved) {
                close_shell_dialog(state);
                if (state->replacement_create_pending) {
                    (void)snprintf(state->replace_new_unit, sizeof(state->replace_new_unit), "%lld",
                                   (long long)state->part_unit_detail.id);
                    state->replacement_create_pending = false;
                    state->replacement_unit_created_inline = true;
                    begin_replace_review(state);
                }
            } else if (state->dialog_context == context) {
                apl_tui_dialog_set_field_error(&state->dialog, part_unit_form_error_field(&error),
                                               apl_error_message(&error));
            }
        } else {
            int64_t type_id = 0;
            if (part_resolve_type_id_for_dialog(state, dialog_value(state, 0), &type_id, &error) !=
                APL_OK) {
                apl_tui_dialog_set_field_error(&state->dialog, 0, apl_error_message(&error));
                return;
            }
            const bool saved = perform_part_unit_update(
                state, type_id, dialog_value(state, 1), dialog_value(state, 2),
                dialog_value(state, 3), dialog_value(state, 4), &error);
            if (saved) {
                close_shell_dialog(state);
            } else if (state->dialog_context == context) {
                apl_tui_dialog_set_field_error(&state->dialog, part_unit_form_error_field(&error),
                                               apl_error_message(&error));
            }
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_FILTER) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Parts filters unchanged.");
            return;
        }
        if (!apply_parts_filter(state, dialog_value(state, 0), dialog_value(state, 1),
                                dialog_value(state, 2), dialog_value(state, 3),
                                dialog_value(state, 4), dialog_value(state, 5),
                                dialog_value(state, 6), &error)) {
            apl_tui_dialog_set_field_error(&state->dialog, parts_filter_error_field(&error),
                                           apl_error_message(&error));
            return;
        }
        close_shell_dialog(state);
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_INSTALL ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_PART_REMOVE ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_PART_REPAIR ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_PART_DISPOSE) {
        apl_lifecycle_action action = APL_LIFECYCLE_INSTALL;
        if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_REMOVE) {
            action = APL_LIFECYCLE_REMOVE;
        } else if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_REPAIR) {
            action = APL_LIFECYCLE_REPAIR;
        } else if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_DISPOSE) {
            action = APL_LIFECYCLE_DISPOSE;
        }
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Lifecycle action cancelled; nothing was written.");
            return;
        }
        (void)action;
        begin_lifecycle_review(state);
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_PART_REPLACE) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            if (state->replacement_unit_created_inline) {
                set_status(
                    state,
                    "Replacement cancelled; the new unit remains registered, but fitment and "
                    "cost were unchanged.");
                state->replacement_unit_created_inline = false;
            } else {
                set_status(state, "Replacement cancelled; no change was saved.");
            }
            return;
        }
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            /* Store entered values and open an explicit review before the
             * atomic save. Cancelling the review writes nothing. */
            (void)snprintf(state->replace_old_unit, sizeof(state->replace_old_unit), "%s",
                           dialog_value(state, 0));
            (void)snprintf(state->replace_new_unit, sizeof(state->replace_new_unit), "%s",
                           dialog_value(state, 1));
            (void)snprintf(state->replace_car, sizeof(state->replace_car), "%s",
                           dialog_value(state, 2));
            (void)snprintf(state->replace_position, sizeof(state->replace_position), "%s",
                           dialog_value(state, 3));
            (void)snprintf(state->replace_date, sizeof(state->replace_date), "%s",
                           dialog_value(state, 4));
            (void)snprintf(state->replace_event, sizeof(state->replace_event), "%s",
                           dialog_value(state, 5));
            (void)snprintf(state->replace_reason, sizeof(state->replace_reason), "%s",
                           dialog_value(state, 6));
            (void)snprintf(state->replace_usage, sizeof(state->replace_usage), "%s",
                           dialog_value(state, 7));
            (void)snprintf(state->replace_notes, sizeof(state->replace_notes), "%s",
                           dialog_value(state, 8));
            (void)snprintf(state->replace_transaction, sizeof(state->replace_transaction), "%s",
                           dialog_value(state, 9));
            close_shell_dialog(state);
            if (apl_tui_text_equal_ci(state->replace_new_unit, "new")) {
                state->replacement_create_pending = true;
                state->part_unit_type_filter = state->part_unit_detail.type_id;
                open_part_unit_dialog(state, false);
                set_status(
                    state,
                    "Create the replacement unit first. It will be reviewed before fitment changes.");
            } else {
                begin_replace_review(state);
            }
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_MONEY_CURRENCY) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Currency change cancelled.");
            return;
        }
        const apl_tui_dialog_field *const field = apl_tui_dialog_field_at(&state->dialog, 0);
        apl_team updated = {};
        const apl_status status =
            apl_team_service_set_currency(state->app, state->dialog_team_id,
                                          field != nullptr ? field->value : "", &updated, &error);
        if (status != APL_OK) {
            set_status_from_error(state, "Cannot set currency", &error);
            apl_tui_dialog_set_field_error(&state->dialog, 0, apl_error_message(&error));
            return;
        }
        if (state->detail.id == updated.id) {
            state->detail = updated;
        }
        close_shell_dialog(state);
        if (refresh_active(state, &error) != APL_OK ||
            refresh_teams(state, updated.id, &error) != APL_OK) {
            show_error_dialog(state, &error);
            return;
        }
        if (state->section == APL_TUI_SECTION_MONEY) {
            const apl_status reload = (state->screen == SHELL_SCREEN_BUDGET_LIST)
                                          ? load_budget_report(state, &error)
                                          : load_ledger(state, 0, &error);
            if (reload != APL_OK) {
                show_error_dialog(state, &error);
                return;
            }
        }
        set_status_success(state, "Reporting currency is now %s.", updated.currency);
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_MONEY_ENTRY) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Cancelled without writing.");
            return;
        }
        store_money_entry_values(state);
        open_money_review_dialog(state);
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_MONEY_CORRECT) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Correction cancelled.");
            return;
        }
        store_money_correction_values(state);
        open_money_correction_review(state);
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_MONEY_SEARCH) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            return;
        }
        const apl_tui_dialog_field *const description = apl_tui_dialog_field_at(&state->dialog, 0);
        const apl_tui_dialog_field *const from = apl_tui_dialog_field_at(&state->dialog, 1);
        const apl_tui_dialog_field *const to = apl_tui_dialog_field_at(&state->dialog, 2);
        char start[APL_REFERENCE_DATE_MAX] = "";
        char end[APL_REFERENCE_DATE_MAX] = "";
        if (apl_reference_date_normalize(from->value, "From", start, sizeof(start), &error) !=
            APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 1, apl_error_message(&error));
            return;
        }
        if (apl_reference_date_normalize(to->value, "To", end, sizeof(end), &error) != APL_OK ||
            apl_reference_date_range_validate(start, end, "Money", &error) != APL_OK) {
            apl_tui_dialog_set_field_error(&state->dialog, 2, apl_error_message(&error));
            return;
        }
        (void)snprintf(state->money_description_search, sizeof(state->money_description_search),
                       "%s", description->value);
        (void)snprintf(state->money_from_date, sizeof(state->money_from_date), "%s", start);
        (void)snprintf(state->money_to_date, sizeof(state->money_to_date), "%s", end);
        if (start[0] || end[0]) {
            state->money_date_preset = 0;
        }
        close_shell_dialog(state);
        if (load_ledger(state, 0, &error) != APL_OK) {
            show_error_dialog(state, &error);
        } else {
            set_status(state, "Money search and dates applied.");
        }
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_MONEY_FILTER) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Filter unchanged.");
            return;
        }
        const apl_tui_dialog_field *const field = apl_tui_dialog_field_at(&state->dialog, 0);
        char key[APL_LEDGER_CATEGORY_MAX] = "";
        if (field != nullptr && field->value[0] != '\0') {
            char label[APL_LEDGER_CATEGORY_MAX];
            if (apl_ledger_category_normalize(field->value, label, sizeof(label), key, sizeof(key),
                                              &error) != APL_OK) {
                apl_tui_dialog_set_field_error(&state->dialog, 0, apl_error_message(&error));
                return;
            }
        }
        const bool budgets = state->screen == SHELL_SCREEN_BUDGET_LIST;
        if (budgets) {
            (void)snprintf(state->budget_category_filter, sizeof(state->budget_category_filter),
                           "%s", key);
        } else {
            (void)snprintf(state->money_category_filter, sizeof(state->money_category_filter), "%s",
                           key);
        }
        close_shell_dialog(state);
        const apl_status reload =
            budgets ? load_budget_report(state, &error) : load_ledger(state, 0, &error);
        if (reload != APL_OK) {
            show_error_dialog(state, &error);
            return;
        }
        set_status(state, key[0] != '\0' ? "Category filter: %s." : "Category filter cleared.",
                   key);
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_BUDGET_FORM) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Budget plan unchanged.");
            return;
        }
        store_budget_values(state);
        open_budget_review_dialog(state);
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_MONEY_REVIEW) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Cancelled without writing.");
            return;
        }
        const bool saved = perform_money_post(state, &error);
        if (saved) {
            close_shell_dialog(state);
            return;
        }
        const unsigned field = money_form_error_field(&error);
        close_shell_dialog(state);
        open_money_entry_dialog(state, state->pending_ledger_kind);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 0, state->pending_amount);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 1, state->pending_date);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 2, state->pending_category);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 3, state->pending_description);
        if (state->pending_ledger_kind != APL_LEDGER_KIND_OPENING_BALANCE) {
            (void)apl_tui_dialog_set_field_value(&state->dialog, 4, state->pending_project);
        }
        apl_tui_dialog_set_field_error(&state->dialog, field, apl_error_message(&error));
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_MONEY_CORRECT_REVIEW) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Correction cancelled.");
            return;
        }
        const bool saved = perform_money_correction(state, &error);
        if (saved) {
            close_shell_dialog(state);
            return;
        }
        const unsigned field = money_form_error_field(&error);
        const size_t index = find_ledger_index(state, state->dialog_record_id);
        const apl_ledger_entry *const original =
            (index != SIZE_MAX) ? &state->entries[index] : &state->entry_detail;
        if (original->id == 0) {
            close_shell_dialog(state);
            show_error_dialog(state, &error);
            return;
        }
        close_shell_dialog(state);
        open_money_correct_dialog(state, original, state->pending_amount, state->pending_date,
                                  state->pending_category, state->pending_description);
        apl_tui_dialog_set_field_error(&state->dialog, field, apl_error_message(&error));
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_BUDGET_REVIEW) {
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, "Budget plan cancelled.");
            return;
        }
        const bool saved = perform_budget_save(state, &error);
        if (saved) {
            close_shell_dialog(state);
            return;
        }
        const unsigned field = budget_form_error_field(&error);
        const bool edit = state->dialog_record_id > 0;
        close_shell_dialog(state);
        open_budget_form(state, edit);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 0, state->pending_start);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 1, state->pending_end);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 2, state->pending_category);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 3, state->pending_amount);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 4, state->pending_budget_project);
        (void)apl_tui_dialog_set_field_value(&state->dialog, 5, state->pending_notes);
        apl_tui_dialog_set_field_error(&state->dialog, field, apl_error_message(&error));
        return;
    }

    if (state->dialog_context == SHELL_DIALOG_CONTEXT_TEAM_CREATE ||
        state->dialog_context == SHELL_DIALOG_CONTEXT_TEAM_EDIT) {
        const shell_dialog_context context = state->dialog_context;
        if (result == APL_TUI_DIALOG_DISMISSED) {
            close_shell_dialog(state);
            set_status(state, context == SHELL_DIALOG_CONTEXT_TEAM_CREATE
                                  ? "Team creation cancelled."
                                  : "Team edit cancelled.");
            return;
        }
        const apl_tui_dialog_field *const name_field = apl_tui_dialog_field_at(&state->dialog, 0);
        const apl_tui_dialog_field *const notes_field = apl_tui_dialog_field_at(&state->dialog, 1);
        const char *const name = (name_field != nullptr) ? name_field->value : "";
        const char *const notes = (notes_field != nullptr) ? notes_field->value : "";
        bool saved = false;
        if (context == SHELL_DIALOG_CONTEXT_TEAM_CREATE) {
            saved = perform_create(state, name, notes, &error);
        } else {
            saved = perform_update(state, state->dialog_team_id, name, notes, &error);
        }
        if (saved) {
            close_shell_dialog(state);
        } else if (state->dialog_context == context) {
            apl_tui_dialog_set_field_error(&state->dialog, form_error_field(&error),
                                           apl_error_message(&error));
        }
        return;
    }

    const shell_pending_action pending = state->pending;
    const int64_t pending_team = state->pending_team_id;
    const int64_t pending_record = state->pending_record_id;
    state->pending = SHELL_PENDING_NONE;
    state->pending_team_id = 0;
    state->pending_record_id = 0;
    close_shell_dialog(state);

    if (pending == SHELL_PENDING_ARCHIVE_TEAM) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            perform_archive(state, pending_team, &error);
        } else {
            set_status(state, "Archive cancelled.");
        }
    } else if (pending == SHELL_PENDING_ARCHIVE_SEASON) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            perform_season_archive(state, pending_record, &error);
        } else {
            set_status(state, "Archive cancelled.");
        }
    } else if (pending == SHELL_PENDING_ARCHIVE_CAR) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            perform_car_archive(state, pending_record, &error);
        } else {
            set_status(state, "Archive cancelled.");
        }
    } else if (pending == SHELL_PENDING_ARCHIVE_DRIVER) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            perform_driver_archive(state, pending_record, &error);
        } else {
            set_status(state, "Archive cancelled.");
        }
    } else if (pending == SHELL_PENDING_ARCHIVE_PROJECT) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            perform_project_archive(state, pending_record, &error);
        } else {
            set_status(state, "Archive cancelled.");
        }
    } else if (pending == SHELL_PENDING_ARCHIVE_BUDGET) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            perform_budget_archive(state, pending_record, &error);
        } else {
            set_status(state, "Archive cancelled.");
        }
    } else if (pending == SHELL_PENDING_ARCHIVE_PART_TYPE) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            perform_part_type_archive(state, pending_record, &error);
        } else {
            set_status(state, "Part type archive cancelled.");
        }
    } else if (pending == SHELL_PENDING_ARCHIVE_PART_UNIT) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            perform_part_unit_archive(state, pending_record, &error);
        } else {
            set_status(state, "Part unit archive cancelled.");
        }
    } else if (pending == SHELL_PENDING_APPLY_LIFECYCLE) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            if (!perform_lifecycle_action(
                    state, state->pending_lifecycle_action, state->pending_lifecycle_unit,
                    state->pending_lifecycle_car, state->pending_lifecycle_position,
                    state->pending_lifecycle_date, state->pending_lifecycle_event,
                    state->pending_lifecycle_reason, state->pending_lifecycle_usage,
                    state->pending_lifecycle_notes, &error)) {
                restore_lifecycle_form(state, &error);
            }
        } else {
            set_status(state, "Lifecycle action cancelled; nothing was written.");
        }
    } else if (pending == SHELL_PENDING_APPLY_REPLACE) {
        if (result == APL_TUI_DIALOG_ACCEPTED) {
            if (!perform_replace(state, state->replace_old_unit, state->replace_new_unit,
                                 state->replace_car, state->replace_position, state->replace_date,
                                 state->replace_event, state->replace_reason, state->replace_usage,
                                 state->replace_notes, state->replace_transaction, &error)) {
                restore_replace_form(state, &error);
            } else {
                state->replacement_unit_created_inline = false;
            }
        } else {
            if (state->replacement_unit_created_inline) {
                set_status(
                    state,
                    "Replacement cancelled; the new unit remains registered, but fitment and "
                    "cost were unchanged.");
                state->replacement_unit_created_inline = false;
            } else {
                set_status(state, "Replacement cancelled; no change was saved.");
            }
        }
    } else if (result == APL_TUI_DIALOG_DISMISSED) {
        set_status(state, "Cancelled.");
    }
}
