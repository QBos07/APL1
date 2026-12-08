#include "app/app.h"

#include <stdio.h>

#include "db/migrations.h"
#include "db/path.h"

/** Start the database layer: resolve the path, open the connection, and
 *  migrate. Any failure is reported and leaves no open connection. */
static apl_status start_database(apl_db_connection *const db, const apl_app_config *const config,
                                 apl_error *const error)
{
    char path[APL_DB_PATH_MAX];

    if (config->database_path != nullptr && config->database_path[0] != '\0') {
        /* Explicit paths must already have a usable parent directory; no
         * implicit creation, so typos are not silently masked (1.3). */
        const int written = snprintf(path, sizeof(path), "%s", config->database_path);
        if (written < 0 || (size_t)written >= sizeof(path)) {
            apl_error_set(error, APL_ERR_INVALID_ARGUMENT,
                          "database path does not fit in %zu bytes", sizeof(path));
            return APL_ERR_INVALID_ARGUMENT;
        }
    } else {
        const apl_status path_status = apl_db_resolve_path(nullptr, path, sizeof(path), error);
        if (path_status != APL_OK) {
            return path_status;
        }
        const apl_status directory_status = apl_db_ensure_parent_directory(path, error);
        if (directory_status != APL_OK) {
            return directory_status;
        }
    }

    const apl_status status = apl_db_open(db, path, error);
    if (status != APL_OK) {
        return status;
    }

    const apl_status migration_status = apl_db_migrate(db, error);
    if (migration_status != APL_OK) {
        apl_db_close(db);
        return migration_status;
    }
    return APL_OK;
}

apl_status apl_app_start(apl_app *const app, const apl_app_config *const config,
                         apl_error *const error)
{
    if (app == nullptr || config == nullptr) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT, "app or config is nullptr");
        return APL_ERR_INVALID_ARGUMENT;
    }
    if (app->db_open) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT, "app is already started");
        return APL_ERR_INVALID_ARGUMENT;
    }

    const apl_status status = start_database(&app->db, config, error);
    app->db_open = status == APL_OK;
    return status;
}

void apl_app_stop(apl_app *const app)
{
    if (app == nullptr) {
        return;
    }
    apl_db_close(&app->db); /* documented no-op on a closed connection */
    app->db_open = false;
}

apl_status apl_app_database_information(const apl_app *const app, apl_app_database_info *const out,
                                        apl_error *const error)
{
    if (app == nullptr || out == nullptr) {
        apl_error_set(error, APL_ERR_INVALID_ARGUMENT,
                      "database information arguments are nullptr");
        return APL_ERR_INVALID_ARGUMENT;
    }
    *out = (apl_app_database_info){};
    (void)apl_db_migrations_list(&out->expected_schema_version);
    out->runtime_version = sqlite3_libversion();
    out->open = apl_db_handle(&app->db) != nullptr;
    out->path = apl_db_filename(&app->db);
    return out->open ? apl_db_current_version(&app->db, &out->schema_version, error) : APL_OK;
}
