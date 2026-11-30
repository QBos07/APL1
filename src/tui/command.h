#ifndef APL_TUI_COMMAND_H
#define APL_TUI_COMMAND_H

#include <stddef.h>

/*
 * Ex-style command registry and parser (work item 2.26).
 *
 * The parser turns one command line into a typed request. It never executes a
 * shell, SQL, or Notcurses operation: command text is only tokenized and matched
 * against the registered Phase 2 vocabulary. Incomplete and invalid commands
 * are distinguishable so the shell can open a form or show usage help.
 */

static constexpr size_t APL_TUI_COMMAND_MAX_POSITIONALS = 4;
static constexpr size_t APL_TUI_COMMAND_MAX_OPTIONS = 12;
static constexpr size_t APL_TUI_COMMAND_WORD_MAX = 256;
static constexpr size_t APL_TUI_COMMAND_NAME_MAX = 64;
static constexpr size_t APL_TUI_COMMAND_OPTION_MAX = 32;
static constexpr size_t APL_TUI_COMMAND_ERROR_MAX = 256;
static constexpr size_t APL_TUI_COMMAND_SUGGESTION_MAX = 256;
[[maybe_unused]] static constexpr size_t APL_TUI_COMMAND_HELP_MAX = 4096;

typedef enum apl_tui_command_id {
    APL_TUI_COMMAND_NONE = 0,
    APL_TUI_COMMAND_VIEW,
    APL_TUI_COMMAND_OVERVIEW,
    APL_TUI_COMMAND_TEAM_LIST,
    APL_TUI_COMMAND_TEAM_SWITCH,
    APL_TUI_COMMAND_TEAM_CREATE,
    APL_TUI_COMMAND_DRIVER_LIST,
    APL_TUI_COMMAND_DRIVER_NEW,
    APL_TUI_COMMAND_DRIVER_SHOW,
    APL_TUI_COMMAND_MEMBERSHIP_ADD,
    APL_TUI_COMMAND_MEMBERSHIP_END,
    APL_TUI_COMMAND_SEASON_LIST,
    APL_TUI_COMMAND_SEASON_NEW,
    APL_TUI_COMMAND_SEASON_SELECT,
    APL_TUI_COMMAND_CAR_LIST,
    APL_TUI_COMMAND_CAR_NEW,
    APL_TUI_COMMAND_CAR_SHOW,
    APL_TUI_COMMAND_PROJECT_LIST,
    APL_TUI_COMMAND_PROJECT_NEW,
    APL_TUI_COMMAND_PROJECT_SHOW,
    APL_TUI_COMMAND_PROJECT_EDIT,
    APL_TUI_COMMAND_PROJECT_ARCHIVE,
    APL_TUI_COMMAND_PROJECT_LOG,
    APL_TUI_COMMAND_BUDGET_LIST,
    APL_TUI_COMMAND_BUDGET_NEW,
    APL_TUI_COMMAND_BUDGET_ARCHIVE,
    APL_TUI_COMMAND_HELP,
    APL_TUI_COMMAND_ABOUT,
    APL_TUI_COMMAND_VERSION,
    APL_TUI_COMMAND_QUIT,
    APL_TUI_COMMAND_SELECT_ROW,
#define WINDOW(id, ...) APL_TUI_COMMAND_##id,
#define MENU(id, ...) APL_TUI_COMMAND_##id,
#define ALIAS_WINDOW(...)
#include "tui/command_routes.def"
#undef ALIAS_WINDOW
#undef MENU
#undef WINDOW
    APL_TUI_COMMAND_ID_COUNT,
} apl_tui_command_id;

typedef enum apl_tui_command_status {
    APL_TUI_COMMAND_OK = 0,
    APL_TUI_COMMAND_EMPTY,
    APL_TUI_COMMAND_INCOMPLETE,
    APL_TUI_COMMAND_INVALID,
    APL_TUI_COMMAND_UNKNOWN,
} apl_tui_command_status;

typedef struct apl_tui_command_spec {
    const char *name;
    const char *alias;
    const char *usage;
    const char *summary;
    const char *const *choices;
    const char *const *option_names;
    apl_tui_command_id id;
    unsigned min_positionals;
    unsigned max_positionals;
    unsigned choice_count;
    unsigned option_count;
} apl_tui_command_spec;

typedef struct apl_tui_command_option {
    char name[APL_TUI_COMMAND_OPTION_MAX];
    char value[APL_TUI_COMMAND_WORD_MAX];
} apl_tui_command_option;

typedef struct apl_tui_command_request {
    apl_tui_command_id id;
    char command[APL_TUI_COMMAND_NAME_MAX];
    unsigned positional_count;
    char positionals[APL_TUI_COMMAND_MAX_POSITIONALS][APL_TUI_COMMAND_WORD_MAX];
    unsigned option_count;
    apl_tui_command_option options[APL_TUI_COMMAND_MAX_OPTIONS];
} apl_tui_command_request;

typedef struct apl_tui_command_parse_result {
    apl_tui_command_status status;
    apl_tui_command_request request;
    const apl_tui_command_spec *spec;
    char error[APL_TUI_COMMAND_ERROR_MAX];
    char suggestion[APL_TUI_COMMAND_SUGGESTION_MAX];
} apl_tui_command_parse_result;

/** Number of registered commands. */
size_t apl_tui_command_count(void);

/** Registered command at `index`, or nullptr. */
const apl_tui_command_spec *apl_tui_command_at(size_t index);

/** Registered command with a stable id, or nullptr. */
const apl_tui_command_spec *apl_tui_command_by_id(apl_tui_command_id id);

/** Find a command whose canonical name or alias exactly matches `words`
 *  (whitespace-separated, case-insensitive). */
const apl_tui_command_spec *apl_tui_command_lookup(const char *words);

/** Parse one command line (optional leading colon and whitespace accepted). */
apl_tui_command_parse_result apl_tui_command_parse(const char *line);

/** Stable status name for tests/logs. */
const char *apl_tui_command_status_name(apl_tui_command_status status);

/** Find an option value in a parsed request (nullptr when absent). */
const char *apl_tui_command_option_value(const apl_tui_command_request *request, const char *name);

/** Write command-specific help or registry-wide help into `out`. */
void apl_tui_command_help(const apl_tui_command_spec *spec, char *out, size_t out_size);
void apl_tui_command_registry_help(char *out, size_t out_size);

/** Write help for every command whose name starts with `prefix`, or the full
 *  registry when prefix is blank. */
void apl_tui_command_match_help(const char *prefix, char *out, size_t out_size);

/** Write a short usage/completion suggestion for `prefix`, or an empty string. */
void apl_tui_command_complete(const char *prefix, char *out, size_t out_size);

#endif /* APL_TUI_COMMAND_H */
