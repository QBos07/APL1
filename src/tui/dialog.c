#include "tui/dialog.h"

#include <string.h>

#include <limits.h>

#include "core/text.h"
#include "core/util.h"
#include "tui/text.h"

void apl_tui_dialog_init(apl_tui_dialog *const dialog)
{
    if (dialog == nullptr) {
        return;
    }
    *dialog = (apl_tui_dialog){};
}

void apl_tui_dialog_open_confirm(apl_tui_dialog *const dialog, const char *const title,
                                 const char *const message)
{
    if (dialog == nullptr) {
        return;
    }
    *dialog = (apl_tui_dialog){.kind = APL_TUI_DIALOG_CONFIRM, .focus = 0};
    apl_text_copy(dialog->title, sizeof(dialog->title), title);
    apl_text_copy(dialog->message, sizeof(dialog->message), message);
}

void apl_tui_dialog_open_error(apl_tui_dialog *const dialog, const char *const title,
                               const char *const message)
{
    if (dialog == nullptr) {
        return;
    }
    *dialog = (apl_tui_dialog){.kind = APL_TUI_DIALOG_ERROR, .focus = 0};
    apl_text_copy(dialog->title, sizeof(dialog->title), title);
    apl_text_copy(dialog->message, sizeof(dialog->message), message);
}

void apl_tui_dialog_open_form(apl_tui_dialog *const dialog, const char *const title,
                              const char *const message)
{
    if (dialog == nullptr) {
        return;
    }
    *dialog = (apl_tui_dialog){
        .kind = APL_TUI_DIALOG_FORM,
        .form = {},
    };
    apl_text_copy(dialog->title, sizeof(dialog->title), title);
    apl_text_copy(dialog->message, sizeof(dialog->message), message);
}

unsigned apl_tui_dialog_add_field(apl_tui_dialog *const dialog, const char *const label,
                                  const char *const value, const bool required)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_FORM ||
        dialog->form.field_count >= APL_TUI_DIALOG_FIELDS_MAX) {
        return UINT_MAX;
    }
    const unsigned index = dialog->form.field_count++;
    apl_tui_dialog_field *const field = &dialog->form.fields[index];
    apl_text_copy(field->label, sizeof(field->label), label);
    apl_text_copy(field->value, sizeof(field->value), value);
    field->required = required;
    return index;
}

void apl_tui_dialog_set_field_value(apl_tui_dialog *const dialog, const unsigned index,
                                    const char *const value)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_FORM ||
        index >= dialog->form.field_count) {
        return;
    }
    apl_text_copy(dialog->form.fields[index].value, sizeof(dialog->form.fields[index].value),
                  value);
}

void apl_tui_dialog_open_choice(apl_tui_dialog *const dialog, const char *const title,
                                const char *const message)
{
    if (dialog == nullptr) {
        return;
    }
    *dialog = (apl_tui_dialog){
        .kind = APL_TUI_DIALOG_CHOICE,
        .choice = {.viewport_rows = 6},
    };
    apl_text_copy(dialog->title, sizeof(dialog->title), title);
    apl_text_copy(dialog->message, sizeof(dialog->message), message);
}

static void keep_option_visible(apl_tui_dialog *const dialog)
{
    const unsigned visible = (dialog->choice.viewport_rows > 0) ? dialog->choice.viewport_rows : 1;
    if (dialog->focus < dialog->choice.option_offset) {
        dialog->choice.option_offset = dialog->focus;
    } else if (dialog->focus >= dialog->choice.option_offset + visible) {
        dialog->choice.option_offset = dialog->focus - visible + 1;
    }
    const unsigned max_offset =
        (dialog->choice.option_count > visible) ? dialog->choice.option_count - visible : 0;
    dialog->choice.option_offset = apl_min_unsigned(dialog->choice.option_offset, max_offset);
}

unsigned apl_tui_dialog_add_option(apl_tui_dialog *const dialog, const char *const label,
                                   const bool enabled, const bool active)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_CHOICE ||
        dialog->choice.option_count >= APL_TUI_DIALOG_OPTIONS_MAX) {
        return UINT_MAX;
    }
    const unsigned index = dialog->choice.option_count++;
    apl_tui_dialog_option *const option = &dialog->choice.options[index];
    apl_text_copy(option->label, sizeof(option->label), label);
    option->enabled = enabled;
    option->active = active;
    keep_option_visible(dialog);
    return index;
}

void apl_tui_dialog_select_option(apl_tui_dialog *const dialog, const unsigned index)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_CHOICE ||
        index >= dialog->choice.option_count) {
        return;
    }
    dialog->focus = index;
    keep_option_visible(dialog);
}

void apl_tui_dialog_set_viewport_rows(apl_tui_dialog *const dialog, const unsigned rows)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_CHOICE) {
        return;
    }
    dialog->choice.viewport_rows = (rows > 0) ? rows : 1;
    keep_option_visible(dialog);
}

bool apl_tui_dialog_active(const apl_tui_dialog *const dialog)
{
    return dialog != nullptr && dialog->kind != APL_TUI_DIALOG_NONE;
}

static unsigned option_count_enabled(const apl_tui_dialog *const dialog)
{
    unsigned count = 0;
    for (unsigned index = 0; index < dialog->choice.option_count; ++index) {
        if (dialog->choice.options[index].enabled) {
            ++count;
        }
    }
    return count;
}

static void move_choice_focus(apl_tui_dialog *const dialog, const int delta)
{
    if (dialog->choice.option_count == 0 || option_count_enabled(dialog) == 0) {
        return;
    }
    const int count = (int)dialog->choice.option_count;
    int index = (int)dialog->focus;
    for (int step = 0; step < count; ++step) {
        index = (index + ((delta > 0) ? 1 : -1) + count) % count;
        if (dialog->choice.options[index].enabled) {
            dialog->focus = (unsigned)index;
            keep_option_visible(dialog);
            return;
        }
    }
}

const char *apl_tui_dialog_message_row(const apl_tui_dialog *const dialog, const char *const text,
                                       size_t *const length)
{
    const unsigned width = dialog->message_width;
    size_t bytes = 0;
    size_t space = 0;
    while ((width == 0 || bytes < width) && text[bytes] != '\n' && text[bytes] != '\0') {
        if (text[bytes] == ' ') {
            space = bytes;
        }
        ++bytes;
    }
    if (text[bytes] == '\n' || text[bytes] == '\0') {
        *length = bytes;
        return text + bytes + (text[bytes] == '\n' ? 1 : 0);
    }
    if (dialog->kind == APL_TUI_DIALOG_FORM || dialog->message_wrap == APL_TUI_MESSAGE_WORDS) {
        if (text[bytes] == ' ') {
            space = bytes;
        }
        if (space > 0) {
            *length = space;
            return text + space + 1;
        }
    }
    const size_t limit = bytes;
    while (bytes > 0 && ((unsigned char)text[bytes] & 0xc0U) == 0x80U) {
        --bytes;
    }
    *length = bytes > 0 ? bytes : limit;
    return text + *length;
}

static const char *next_message_row(const apl_tui_dialog *const dialog, const char *const line)
{
    size_t length = 0;
    return apl_tui_dialog_message_row(dialog, line, &length);
}

static const char *scroll_text(const apl_tui_dialog *const dialog)
{
    return dialog->kind == APL_TUI_DIALOG_FORM ? dialog->form.validation : dialog->message;
}

void apl_tui_dialog_set_message_viewport(apl_tui_dialog *const dialog, const unsigned width,
                                         const unsigned rows)
{
    if (dialog->message_width == width && dialog->message_rows == rows) {
        return;
    }
    if (dialog->message_width != width) {
        dialog->message_offset = 0;
    }
    dialog->message_width = width;
    dialog->message_rows = rows;
    unsigned count = 0;
    for (const char *cursor = scroll_text(dialog); *cursor != '\0';
         cursor = next_message_row(dialog, cursor)) {
        ++count;
    }
    dialog->message_max_offset = count > rows ? count - rows : 0;
    if (dialog->message_offset > dialog->message_max_offset) {
        dialog->message_offset = dialog->message_max_offset;
    }
}

const char *apl_tui_dialog_visible_message(const apl_tui_dialog *const dialog)
{
    const char *line = scroll_text(dialog);
    for (unsigned offset = 0; offset < dialog->message_offset; ++offset) {
        const char *const next = next_message_row(dialog, line);
        if (*next == '\0') {
            break;
        }
        line = next;
    }
    return line;
}

void apl_tui_dialog_scroll_message(apl_tui_dialog *const dialog, const int delta)
{
    if (dialog == nullptr ||
        (dialog->kind != APL_TUI_DIALOG_ERROR && dialog->kind != APL_TUI_DIALOG_CONFIRM &&
         dialog->kind != APL_TUI_DIALOG_FORM)) {
        return;
    }
    if (delta < 0) {
        const unsigned distance = 0U - (unsigned)delta;
        dialog->message_offset =
            distance < dialog->message_offset ? dialog->message_offset - distance : 0;
        return;
    }
    const char *line = apl_tui_dialog_visible_message(dialog);
    for (int step = 0; step < delta; ++step) {
        if (dialog->message_width > 0 && dialog->message_offset >= dialog->message_max_offset) {
            break;
        }
        const char *const next = next_message_row(dialog, line);
        if (*next == '\0') {
            break;
        }
        line = next;
        ++dialog->message_offset;
    }
}

void apl_tui_dialog_move_focus(apl_tui_dialog *const dialog, const int delta)
{
    if (dialog == nullptr || delta == 0) {
        return;
    }
    if (dialog->kind == APL_TUI_DIALOG_CONFIRM) {
        dialog->focus = (delta < 0) ? 0 : 1;
        return;
    }
    if (dialog->kind == APL_TUI_DIALOG_FORM) {
        const int controls = (int)dialog->form.field_count + 2; /* fields + Save + Cancel */
        int index = (int)dialog->focus + delta;
        while (index < 0) {
            index += controls;
        }
        index %= controls;
        dialog->focus = (unsigned)index;
        return;
    }
    if (dialog->kind == APL_TUI_DIALOG_CHOICE) {
        move_choice_focus(dialog, delta);
    }
}

static void set_validation_message(apl_tui_dialog *const dialog, const char *const message)
{
    apl_text_copy(dialog->form.validation, sizeof(dialog->form.validation), message);
    dialog->message_offset = 0;
    dialog->message_width = 0; /* Recalculate wrapping for the new error. */
}

static bool validate_fields(apl_tui_dialog *const dialog)
{
    bool valid = true;
    unsigned first_invalid = UINT_MAX;
    for (unsigned index = 0; index < dialog->form.field_count; ++index) {
        apl_tui_dialog_field *const field = &dialog->form.fields[index];
        if (field->required && field->value[0] == '\0') {
            field->invalid = true;
            apl_text_copy(field->error, sizeof(field->error), "Required value.");
            if (first_invalid == UINT_MAX) {
                first_invalid = index;
            }
            valid = false;
        }
    }
    if (!valid) {
        set_validation_message(dialog, "Fill in the required field marked above.");
        dialog->focus = first_invalid;
    }
    return valid;
}

apl_tui_dialog_result apl_tui_dialog_activate(apl_tui_dialog *const dialog)
{
    if (dialog == nullptr || dialog->kind == APL_TUI_DIALOG_NONE) {
        return APL_TUI_DIALOG_PENDING;
    }
    switch (dialog->kind) {
    case APL_TUI_DIALOG_CONFIRM:
        return (dialog->focus == 1) ? APL_TUI_DIALOG_ACCEPTED : APL_TUI_DIALOG_DISMISSED;
    case APL_TUI_DIALOG_ERROR:
        return APL_TUI_DIALOG_DISMISSED;
    case APL_TUI_DIALOG_FORM:
        if (dialog->focus == dialog->form.field_count + 1) {
            return APL_TUI_DIALOG_DISMISSED;
        }
        return validate_fields(dialog) ? APL_TUI_DIALOG_ACCEPTED : APL_TUI_DIALOG_PENDING;
    case APL_TUI_DIALOG_CHOICE:
        if (dialog->choice.option_count == 0 || dialog->focus >= dialog->choice.option_count ||
            !dialog->choice.options[dialog->focus].enabled) {
            return APL_TUI_DIALOG_PENDING;
        }
        return APL_TUI_DIALOG_ACCEPTED;
    case APL_TUI_DIALOG_NONE:
        break;
    }
    return APL_TUI_DIALOG_PENDING;
}

apl_tui_dialog_result apl_tui_dialog_dismiss(apl_tui_dialog *const dialog)
{
    if (dialog == nullptr || dialog->kind == APL_TUI_DIALOG_NONE) {
        return APL_TUI_DIALOG_PENDING;
    }
    return APL_TUI_DIALOG_DISMISSED;
}

bool apl_tui_dialog_focus_is_field(const apl_tui_dialog *const dialog)
{
    return dialog != nullptr && dialog->kind == APL_TUI_DIALOG_FORM &&
           dialog->focus < dialog->form.field_count;
}

void apl_tui_dialog_insert_text(apl_tui_dialog *const dialog, const char *const text)
{
    if (!apl_tui_dialog_focus_is_field(dialog) || text == nullptr) {
        return;
    }
    apl_tui_dialog_field *const field = &dialog->form.fields[dialog->focus];
    (void)apl_tui_text_append(field->value, sizeof(field->value), text);
    field->invalid = false;
    field->error[0] = '\0';
    dialog->form.validation[0] = '\0';
}

void apl_tui_dialog_backspace(apl_tui_dialog *const dialog)
{
    if (!apl_tui_dialog_focus_is_field(dialog)) {
        return;
    }
    apl_tui_dialog_field *const field = &dialog->form.fields[dialog->focus];
    (void)apl_tui_text_backspace(field->value);
    field->invalid = false;
    field->error[0] = '\0';
    dialog->form.validation[0] = '\0';
}

void apl_tui_dialog_set_field_error(apl_tui_dialog *const dialog, const unsigned index,
                                    const char *const message)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_FORM ||
        index >= dialog->form.field_count) {
        return;
    }
    apl_tui_dialog_field *const field = &dialog->form.fields[index];
    field->invalid = true;
    apl_text_copy(field->error, sizeof(field->error), message);
    set_validation_message(dialog, message);
    dialog->focus = index;
}

void apl_tui_dialog_clear_errors(apl_tui_dialog *const dialog)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_FORM) {
        return;
    }
    dialog->form.validation[0] = '\0';
    for (unsigned index = 0; index < dialog->form.field_count; ++index) {
        dialog->form.fields[index].invalid = false;
        dialog->form.fields[index].error[0] = '\0';
    }
}

unsigned apl_tui_dialog_focused_field(const apl_tui_dialog *const dialog)
{
    return apl_tui_dialog_focus_is_field(dialog) ? dialog->focus : UINT_MAX;
}

unsigned apl_tui_dialog_selected_option(const apl_tui_dialog *const dialog)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_CHOICE ||
        dialog->choice.option_count == 0 || dialog->focus >= dialog->choice.option_count) {
        return UINT_MAX;
    }
    return dialog->focus;
}

const apl_tui_dialog_option *apl_tui_dialog_option_at(const apl_tui_dialog *const dialog,
                                                      const unsigned index)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_CHOICE ||
        index >= dialog->choice.option_count) {
        return nullptr;
    }
    return &dialog->choice.options[index];
}

const apl_tui_dialog_field *apl_tui_dialog_field_at(const apl_tui_dialog *const dialog,
                                                    const unsigned index)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_FORM ||
        index >= dialog->form.field_count) {
        return nullptr;
    }
    return &dialog->form.fields[index];
}

unsigned apl_tui_dialog_visible_options(const apl_tui_dialog *const dialog, const unsigned rows)
{
    (void)dialog;
    if (rows <= 5) {
        return 0;
    }
    return rows - 5;
}

apl_tui_dialog_field_range apl_tui_dialog_form_viewport(const apl_tui_dialog *const dialog,
                                                        const unsigned rows)
{
    if (dialog == nullptr || dialog->kind != APL_TUI_DIALOG_FORM) {
        return (apl_tui_dialog_field_range){};
    }
    /* Leave room for the header, buttons, border, and any validation line. */
    const unsigned reserved = APL_TUI_DIALOG_CONTENT_ROW + 2 + (dialog->form.validation[0] != '\0');
    const unsigned capacity =
        rows > reserved ? apl_min_unsigned(rows - reserved, dialog->form.field_count) : 0;
    const unsigned end =
        apl_max_unsigned(capacity, apl_min_unsigned(dialog->focus + 1, dialog->form.field_count));
    return (apl_tui_dialog_field_range){.first = end - capacity, .end = end};
}

unsigned apl_tui_dialog_control_at(const apl_tui_dialog *const dialog, const unsigned rows,
                                   const unsigned cols, const unsigned local_row,
                                   const unsigned local_column)
{
    if (dialog == nullptr || rows < 4 || cols < 4) {
        return UINT_MAX;
    }
    const unsigned button_row = rows - 2;
    const bool compact = cols < APL_TUI_DIALOG_STANDARD_BUTTON_COLS;
    switch (dialog->kind) {
    case APL_TUI_DIALOG_CONFIRM:
        if (local_row != button_row) {
            return UINT_MAX;
        }
        if (local_column >= 2 && local_column < (compact ? 10U : 12U)) {
            return 0;
        }
        const unsigned confirm = compact ? APL_TUI_DIALOG_COMPACT_BUTTON_COLUMN : 15;
        if (local_column >= confirm && local_column < confirm + (compact ? 9U : 11U)) {
            return 1;
        }
        return UINT_MAX;
    case APL_TUI_DIALOG_ERROR:
        if (local_row == button_row && local_column >= 2 && local_column < 8) {
            return 0;
        }
        return UINT_MAX;
    case APL_TUI_DIALOG_FORM: {
        if (local_row == button_row) {
            if (local_column >= 2 && local_column < (compact ? 10U : 12U)) {
                return dialog->form.field_count;
            }
            const unsigned cancel = compact ? APL_TUI_DIALOG_COMPACT_BUTTON_COLUMN : 14;
            if (local_column >= cancel && local_column < cancel + 10) {
                return dialog->form.field_count + 1;
            }
        }
        if (local_row >= APL_TUI_DIALOG_CONTENT_ROW && local_row < button_row) {
            const apl_tui_dialog_field_range visible = apl_tui_dialog_form_viewport(dialog, rows);
            const unsigned field = visible.first + local_row - APL_TUI_DIALOG_CONTENT_ROW;
            if (field < visible.end) {
                return field;
            }
        }
        return UINT_MAX;
    }
    case APL_TUI_DIALOG_CHOICE: {
        if (local_row < APL_TUI_DIALOG_CONTENT_ROW) {
            return UINT_MAX;
        }
        const unsigned visible = apl_tui_dialog_visible_options(dialog, rows);
        const unsigned row = local_row - APL_TUI_DIALOG_CONTENT_ROW;
        if (row < visible) {
            const unsigned index = dialog->choice.option_offset + row;
            return (index < dialog->choice.option_count) ? index : UINT_MAX;
        }
        return UINT_MAX;
    }
    case APL_TUI_DIALOG_NONE:
        break;
    }
    return UINT_MAX;
}
