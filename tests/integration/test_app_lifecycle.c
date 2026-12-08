#define _POSIX_C_SOURCE 200809L

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <criterion/criterion.h>

#include "app/app.h"
#include "db/migrations.h"
#include "db/path.h"
#include "test_support.h"

/* Application lifecycle tests (1.10): startup/shutdown exercised with a
 * temporary SQLite database and no terminal input. The TUI lifecycle is
 * tested separately in tests/tui and smoke-checked in the 1.9 work item. */

/** Open a fresh temporary database, returning the directory and file path. */
static apl_status make_temp_database(char *dir, const size_t dir_size, char *path,
                                     const size_t path_size)
{
    apl_error err;
    apl_error_init(&err);

    if (apl_test_temp_dir(dir, dir_size, &err) != APL_OK) {
        return APL_ERR_IO;
    }
    const int written = snprintf(path, path_size, "%s/data.sqlite3", dir);
    if (written < 0 || (size_t)written >= path_size) {
        return APL_ERR_IO;
    }
    return APL_OK;
}

Test(app_lifecycle, start_and_stop_with_temporary_database)
{
    char dir[APL_TEST_DIR_MAX];
    char path[APL_TEST_PATH_MAX];
    apl_error err;
    apl_error_init(&err);

    cr_assert_eq(make_temp_database(dir, sizeof(dir), path, sizeof(path)), APL_OK);

    const apl_app_config config = {.database_path = path};

    apl_app app = {};
    cr_assert_eq(apl_app_start(&app, &config, &err), APL_OK);
    cr_assert(apl_error_is_success(&err));
    cr_assert_not_null(apl_db_handle(&app.db));

    /* Initialization reaches the expected schema version (the 1.6 initial
     * migration) and cleanup closes the database. */
    int version = -1;
    cr_assert_eq(apl_db_current_version(&app.db, &version, &err), APL_OK);
    cr_assert_eq(version, 27);

    apl_app_database_info info = {};
    cr_assert_eq(apl_app_database_information(&app, &info, &err), APL_OK);
    cr_assert(info.open);
    cr_assert_str_eq(info.path, path);
    cr_assert_eq(info.schema_version, version);
    cr_assert_eq(info.expected_schema_version, (size_t)version);
    cr_assert_str_eq(info.runtime_version, sqlite3_libversion());

    cr_assert_eq(
        sqlite3_exec(app.db.handle, "DROP TABLE apl_schema_migrations", nullptr, nullptr, nullptr),
        SQLITE_OK);
    /* A missing version table reports an unmigrated schema, not a closed connection. */
    cr_assert_eq(apl_app_database_information(&app, &info, &err), APL_OK);
    cr_assert(info.open);
    cr_assert_eq(info.schema_version, 0);

    apl_app_stop(&app);
    cr_assert_null(apl_db_handle(&app.db));
    cr_assert_eq(apl_app_database_information(&app, &info, &err), APL_OK);
    cr_assert_not(info.open);
    cr_assert_null(info.path);
    cr_assert_eq(info.schema_version, 0);
    cr_assert_eq(info.expected_schema_version, (size_t)version);

    /* The database file survives cleanup; it is user data, not test state. */
    cr_assert_eq(access(path, F_OK), 0);

    apl_error_init(&err);
    cr_assert_eq(apl_test_remove_temp_dir(dir, &err), APL_OK);
}

Test(app_lifecycle, database_information_validates_arguments_and_preserves_metadata_on_error)
{
    apl_error error;
    apl_error_init(&error);
    apl_app app = {};
    apl_app_database_info info = {};
    cr_assert_eq(apl_app_database_information(nullptr, &info, &error), APL_ERR_INVALID_ARGUMENT);
    cr_assert_eq(apl_app_database_information(&app, nullptr, &error), APL_ERR_INVALID_ARGUMENT);
    cr_assert_eq(apl_db_open(&app.db, ":memory:", &error), APL_OK);
    cr_assert_eq(sqlite3_exec(app.db.handle, "CREATE TABLE apl_schema_migrations (wrong INTEGER)",
                              nullptr, nullptr, nullptr),
                 SQLITE_OK);
    cr_assert_eq(apl_app_database_information(&app, &info, &error), APL_ERR_DB_QUERY);
    cr_assert(info.open);
    cr_assert_gt(info.expected_schema_version, 0);
    apl_app_stop(&app);
}

Test(app_lifecycle, explicit_path_without_parent_directory_fails_without_leak)
{
    char dir[APL_TEST_DIR_MAX];
    char path[APL_TEST_PATH_MAX];
    apl_error err;
    apl_error_init(&err);

    cr_assert_eq(apl_test_temp_dir(dir, sizeof(dir), &err), APL_OK);
    const int written = snprintf(path, sizeof(path), "%s/no-such-dir/data.sqlite3", dir);
    cr_assert(written > 0 && (size_t)written < sizeof(path));

    const apl_app_config config = {.database_path = path};

    apl_app app = {};
    cr_assert_eq(apl_app_start(&app, &config, &err), APL_ERR_DB_OPEN);
    cr_assert_not(apl_error_is_success(&err));
    cr_assert_null(apl_db_handle(&app.db)); /* nothing leaked */
    cr_assert_not_null(strstr(apl_error_message(&err), "Check the path and directory permissions"));
    cr_assert_neq(access(path, F_OK), 0);

    apl_app_stop(&app); /* safe after a failed start */
    cr_assert_eq(apl_test_remove_temp_dir(dir, &err), APL_OK);
}

Test(app_lifecycle, corrupt_file_is_reported_without_replacing_it)
{
    char dir[APL_TEST_DIR_MAX];
    char path[APL_TEST_PATH_MAX];
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(make_temp_database(dir, sizeof(dir), path, sizeof(path)), APL_OK);

    const char contents[] = "This is not a SQLite database.";
    FILE *file = fopen(path, "wb");
    cr_assert_not_null(file);
    cr_assert_eq(fwrite(contents, 1, sizeof(contents), file), sizeof(contents));
    cr_assert_eq(fclose(file), 0);

    apl_app app = {};
    const apl_app_config config = {.database_path = path};
    cr_assert_eq(apl_app_start(&app, &config, &error), APL_ERR_DB_OPEN);
    cr_assert_not_null(strstr(apl_error_message(&error), "known-good backup"));
    cr_assert_null(apl_db_handle(&app.db));

    char actual[sizeof(contents)];
    file = fopen(path, "rb");
    cr_assert_not_null(file);
    cr_assert_eq(fread(actual, 1, sizeof(actual), file), sizeof(actual));
    cr_assert_eq(fgetc(file), EOF);
    cr_assert_eq(memcmp(actual, contents, sizeof(actual)), 0);
    cr_assert_eq(fclose(file), 0);
    cr_assert_eq(apl_test_remove_temp_dir(dir, &error), APL_OK);
}

Test(app_lifecycle, reports_the_open_default_database_path)
{
    char dir[APL_TEST_DIR_MAX];
    char path[APL_DB_PATH_MAX];
    apl_error error;
    apl_error_init(&error);
    cr_assert_eq(apl_test_temp_dir(dir, sizeof(dir), &error), APL_OK);
    cr_assert_eq(setenv("XDG_DATA_HOME", dir, 1), 0);
    cr_assert_eq(apl_db_resolve_path(nullptr, path, sizeof(path), &error), APL_OK);

    apl_app app = {};
    const apl_app_config config = {};
    cr_assert_eq(apl_app_start(&app, &config, &error), APL_OK);
    cr_assert_str_eq(apl_db_filename(&app.db), path);
    cr_assert_eq(access(path, F_OK), 0);
    apl_app_stop(&app);
    cr_assert_null(apl_db_filename(&app.db));
    cr_assert_eq(apl_test_remove_temp_dir(dir, &error), APL_OK);
}

Test(app_lifecycle, schema_too_new_database_fails_without_leak)
{
    char dir[APL_TEST_DIR_MAX];
    char path[APL_TEST_PATH_MAX];
    apl_error err;
    apl_error_init(&err);

    cr_assert_eq(make_temp_database(dir, sizeof(dir), path, sizeof(path)), APL_OK);

    /* Write a database produced by a newer application: schema version 99. */
    sqlite3 *raw = nullptr;
    cr_assert_eq(sqlite3_open(path, &raw), SQLITE_OK);
    char *errmsg = nullptr;
    cr_assert_eq(sqlite3_exec(raw,
                              "CREATE TABLE apl_schema_migrations ("
                              "version INTEGER PRIMARY KEY);"
                              "INSERT INTO apl_schema_migrations (version) VALUES (99);",
                              nullptr, nullptr, &errmsg),
                 SQLITE_OK);
    sqlite3_free(errmsg);
    cr_assert_eq(sqlite3_close(raw), SQLITE_OK);

    const apl_app_config config = {.database_path = path};

    apl_app app = {};
    cr_assert_eq(apl_app_start(&app, &config, &err), APL_ERR_DB_SCHEMA_TOO_NEW);
    cr_assert_not(apl_error_is_success(&err));
    cr_assert_null(apl_db_handle(&app.db)); /* the connection was closed on failure */

    apl_error_init(&err);
    cr_assert_eq(apl_test_remove_temp_dir(dir, &err), APL_OK);
}

Test(app_lifecycle, stop_on_uninitialized_and_null_app_is_safe)
{
    apl_app app = {};
    apl_app_stop(&app); /* must not crash */
    apl_app_stop(nullptr);
    cr_assert(true);
}
