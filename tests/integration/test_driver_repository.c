
#include <criterion/criterion.h>

#include "db/driver_repository.h"
#include "db/membership_repository.h"
#include "db/team_repository.h"
#include "db_fixture.h"

Test(driver_repository, search_composes_team_scope_archived_and_membership_role)
{
    apl_test_db db = {};
    apl_error err;
    apl_error_init(&err);
    cr_assert_eq(apl_test_db_open(&db, &err), APL_OK);
    apl_team team = {}, other = {};
    cr_assert_eq(apl_team_repository_create(&db.connection, "First", "", &team, &err), APL_OK);
    cr_assert_eq(apl_team_repository_create(&db.connection, "Second", "", &other, &err), APL_OK);
    apl_driver driver = {}, other_driver = {};
    cr_assert_eq(
        apl_driver_repository_create(&db.connection, "Alex Racer", "AR", "secret", &driver, &err),
        APL_OK);
    cr_assert_eq(apl_driver_repository_create(&db.connection, "Sam", "SR", "", &other_driver, &err),
                 APL_OK);
    apl_membership membership = {};
    cr_assert_eq(apl_membership_repository_create(&db.connection, team.id, driver.id, "2020-01-01",
                                                  "", "Reserve", "", &membership, &err),
                 APL_OK);
    cr_assert_eq(apl_membership_repository_create(&db.connection, other.id, driver.id, "2020-01-01",
                                                  "", "Champion", "", &membership, &err),
                 APL_OK);
    cr_assert_eq(apl_membership_repository_create(&db.connection, other.id, other_driver.id,
                                                  "2020-01-01", "", "Reserve", "", &membership,
                                                  &err),
                 APL_OK);
    apl_driver *drivers = nullptr;
    size_t count = 0;
    cr_assert_eq(apl_driver_repository_search(&db.connection, team.id, false, "reserve", &drivers,
                                              &count, &err),
                 APL_OK);
    cr_assert_eq(count, 1);
    cr_assert_eq(drivers[0].id, driver.id);
    apl_driver_repository_free_list(drivers);
    cr_assert_eq(apl_driver_repository_search(&db.connection, team.id, false, "champion", &drivers,
                                              &count, &err),
                 APL_OK);
    cr_assert_eq(count, 0);
    apl_driver_repository_free_list(drivers);
    cr_assert_eq(
        apl_driver_repository_search(&db.connection, 0, false, "reserve", &drivers, &count, &err),
        APL_OK);
    cr_assert_eq(count, 2);
    apl_driver_repository_free_list(drivers);
    cr_assert_eq(apl_driver_repository_search(&db.connection, team.id, false, "secret", &drivers,
                                              &count, &err),
                 APL_OK);
    cr_assert_eq(count, 0);
    apl_driver_repository_free_list(drivers);
    cr_assert_eq(apl_driver_repository_archive(&db.connection, driver.id, &driver, &err), APL_OK);
    cr_assert_eq(
        apl_driver_repository_search(&db.connection, team.id, false, "ar", &drivers, &count, &err),
        APL_OK);
    cr_assert_eq(count, 0);
    apl_driver_repository_free_list(drivers);
    cr_assert_eq(
        apl_driver_repository_search(&db.connection, team.id, true, "ar", &drivers, &count, &err),
        APL_OK);
    cr_assert_eq(count, 1);
    apl_driver_repository_free_list(drivers);
    cr_assert_eq(apl_test_db_close(&db, &err), APL_OK);
}

Test(driver_repository, create_get_update_archive_and_duplicate_names)
{
    apl_test_db db = {};
    apl_error err;
    apl_error_init(&err);
    cr_assert_eq(apl_test_db_open(&db, &err), APL_OK);

    apl_driver first = {};
    cr_assert_eq(
        apl_driver_repository_create(&db.connection, "Alex Driver", "AD", "notes", &first, &err),
        APL_OK);
    apl_driver second = {};
    cr_assert_eq(apl_driver_repository_create(&db.connection, "Alex Driver", "", "", &second, &err),
                 APL_OK);
    cr_assert_neq(first.id, second.id);

    apl_driver fetched = {};
    cr_assert_eq(apl_driver_repository_get(&db.connection, first.id, &fetched, &err), APL_OK);
    cr_assert_str_eq(fetched.name, "Alex Driver");
    cr_assert_str_eq(fetched.short_name, "AD");

    apl_driver updated = {};
    cr_assert_eq(apl_driver_repository_update(&db.connection, first.id, "Alex Driver Jr", "", "",
                                              &updated, &err),
                 APL_OK);
    cr_assert_eq(updated.id, first.id);
    cr_assert_str_eq(updated.name, "Alex Driver Jr");
    cr_assert_str_eq(updated.meta.created_at, fetched.meta.created_at);

    apl_driver archived = {};
    cr_assert_eq(apl_driver_repository_archive(&db.connection, second.id, &archived, &err), APL_OK);
    cr_assert(archived.meta.archived);

    size_t count = 1;
    apl_driver *drivers = nullptr;
    cr_assert_eq(apl_driver_repository_list(&db.connection, false, &drivers, &count, &err), APL_OK);
    cr_assert_eq(count, 1);
    cr_assert_eq(drivers[0].id, first.id);
    apl_driver_repository_free_list(drivers);

    cr_assert_eq(apl_driver_repository_get(&db.connection, 999999, &fetched, &err),
                 APL_ERR_NOT_FOUND);

    cr_assert_eq(apl_test_db_close(&db, &err), APL_OK);
}
