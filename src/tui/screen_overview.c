#include "tui/shell_internal.h"

void draw_overview(shell_state *const state)
{
    struct ncplane *const body = apl_tui_frame_plane(&state->frame, APL_TUI_REGION_BODY);
    if (body == nullptr) {
        return;
    }

    apl_tui_frame_draw_line(body, 0, "Overview");

    if (active_team_id(state) == 0) {
        apl_tui_frame_draw_line(body, 1, "No active team.");
        apl_tui_frame_draw_line(body, 2, "Use Teams to create");
        apl_tui_frame_draw_line(body, 3, "or select a team.");
        return;
    }

    char scope[sizeof(state->active_team.name) + sizeof("Active team: ")];
    (void)snprintf(scope, sizeof(scope), "Active team: %s", state->active_team.name);
    apl_tui_frame_draw_line(body, 1, scope);
}
