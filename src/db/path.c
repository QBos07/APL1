#define _POSIX_C_SOURCE 200809L

#include "db/path.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#endif

/** Absolute-directory check used for XDG/HOME candidates. */
static bool is_absolute_path(const char *const value)
{
    if (value == nullptr || value[0] == '\0') {
        return false;
    }
#ifdef _WIN32
    return value[0] == '/' || value[0] == '\\' ||
           (((value[0] >= 'A' && value[0] <= 'Z') || (value[0] >= 'a' && value[0] <= 'z')) &&
            value[1] == ':' && (value[2] == '/' || value[2] == '\\'));
#else
    return value[0] == '/';
#endif
}

/** Build a path in `out`; fails with APL_ERR_INVALID_ARGUMENT when it does
 *  not fit instead of silently truncating. */
static apl_status join_path(char *const out, const size_t out_size, const char *const fmt,
                            const char *const base, apl_error *const error)
{
    if (out == nullptr || out_size < 2) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT, "database path buffer is not usable");
        return APL_ERR_INVALID_ARGUMENT;
    }
    const int written = snprintf(out, out_size, fmt, base);
    if (written < 0 || (size_t)written >= out_size) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT, "database path does not fit in %zu bytes",
                      out_size);
        return APL_ERR_INVALID_ARGUMENT;
    }
    return APL_OK;
}

apl_status apl_db_resolve_path_ex(const char *const explicit_path, const char *const xdg_data_home,
                                  const char *const home, char *const out, const size_t out_size,
                                  apl_error *const error)
{
    if (out == nullptr || out_size < 2) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT, "database path buffer is not usable");
        return APL_ERR_INVALID_ARGUMENT;
    }

    if (explicit_path != nullptr && explicit_path[0] != '\0') {
        return join_path(out, out_size, "%s", explicit_path, error);
    }

    if (is_absolute_path(xdg_data_home)) {
        return join_path(out, out_size, "%s/apl1/apl1.sqlite3", xdg_data_home, error);
    }

    if (is_absolute_path(home)) {
        return join_path(out, out_size, "%s/.local/share/apl1/apl1.sqlite3", home, error);
    }

    apl_error_set(error, APL_ERR_NOT_FOUND,
                  "no database location available: set XDG_DATA_HOME or HOME to an absolute "
                  "path, or configure an explicit database path; the application refuses to "
                  "create a database in the current working directory");
    return APL_ERR_NOT_FOUND;
}

apl_status apl_db_resolve_path(const char *const explicit_path, char *const out,
                               const size_t out_size, apl_error *const error)
{
    const char *const xdg = getenv("XDG_DATA_HOME");
    const char *const home = getenv("HOME");
#ifdef _WIN32
    if ((explicit_path == nullptr || explicit_path[0] == '\0') && !is_absolute_path(xdg)) {
        const char *const local_app_data = getenv("LOCALAPPDATA");
        if (is_absolute_path(local_app_data)) {
            return join_path(out, out_size, "%s/apl1/apl1.sqlite3", local_app_data, error);
        }
    }
#endif
    return apl_db_resolve_path_ex(explicit_path, xdg, home, out, out_size, error);
}

/** Create one directory component unless it already exists as a directory. */
static apl_status ensure_directory(const char *const directory, apl_error *const error)
{
    struct stat existing;
    if (stat(directory, &existing) == 0) {
        if (S_ISDIR(existing.st_mode)) {
            return APL_OK;
        }
        apl_error_set(error, APL_ERR_IO, "'%s' exists and is not a directory", directory);
        return APL_ERR_IO;
    }
#ifdef _WIN32
    const int result = _mkdir(directory);
#else
    constexpr mode_t directory_mode = 0777;
    const int result = mkdir(directory, directory_mode);
#endif
    if (result != 0) {
        apl_error_set(error, APL_ERR_IO, "cannot create directory '%s': %s", directory,
                      strerror(errno));
        return APL_ERR_IO;
    }
    return APL_OK;
}

apl_status apl_db_ensure_parent_directory(const char *const path, apl_error *const error)
{
    if (path == nullptr || path[0] == '\0') {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT, "database path is empty");
        return APL_ERR_INVALID_ARGUMENT;
    }

    char buffer[APL_DB_PATH_MAX];
    const int written = snprintf(buffer, sizeof(buffer), "%s", path);
    if (written < 0 || (size_t)written >= sizeof(buffer)) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT, "database path does not fit in %zu bytes",
                      sizeof(buffer));
        return APL_ERR_INVALID_ARGUMENT;
    }

    /* Create every prefix before the final component; the final component is
     * the database file itself and is left to SQLite. */
#ifdef _WIN32
    for (char *cursor = buffer; *cursor != '\0'; ++cursor) {
        if (*cursor == '\\') {
            *cursor = '/';
        }
    }
    char *start = buffer + 1;
    if (buffer[0] == '/' && buffer[1] == '/') {
        /* A UNC server/share is a root, not a directory we can create. */
        char *const server_end = strchr(buffer + 2, '/');
        char *const share_end = server_end != nullptr ? strchr(server_end + 1, '/') : nullptr;
        if (share_end == nullptr) {
            return APL_OK;
        }
        start = share_end + 1;
    }
#else
    char *const start = buffer + 1;
#endif
    for (char *cursor = start; *cursor != '\0'; ++cursor) {
        if (*cursor != '/') {
            continue;
        }
#ifdef _WIN32
        if (cursor[-1] == ':') {
            continue;
        }
#endif
        const char separator = *cursor;
        *cursor = '\0';
        const apl_status status = ensure_directory(buffer, error);
        if (status != APL_OK) {
            return status;
        }
        *cursor = separator;
    }
    return APL_OK;
}
