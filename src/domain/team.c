#include "domain/team.h"

#include "domain/reference.h"

apl_status apl_team_name_normalize(const char *const name, char *const out, const size_t out_size,
                                   apl_error *const error)
{
    const apl_status status =
        apl_reference_label_normalize(name, "team name", out, out_size, error);
    if (status != APL_OK) {
        apl_error_set_field(error, APL_FIELD_NAME);
    }
    return status;
}

apl_status apl_team_notes_normalize(const char *const notes, char *const out, const size_t out_size,
                                    apl_error *const error)
{
    const apl_status status =
        apl_reference_optional_normalize(notes, "team notes", out, out_size, error);
    if (status != APL_OK) {
        apl_error_set_field(error, APL_FIELD_NOTES);
    }
    return status;
}
