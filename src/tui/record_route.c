#include "tui/record_route.h"

apl_tui_section apl_tui_record_section(const apl_record_kind kind)
{
    switch (kind) {
    case APL_RECORD_TEAM:
        return APL_TUI_SECTION_TEAMS;
    case APL_RECORD_DRIVER:
    case APL_RECORD_MEMBERSHIP:
        return APL_TUI_SECTION_PEOPLE;
    case APL_RECORD_SEASON:
    case APL_RECORD_CAR:
        return APL_TUI_SECTION_TEAMS;
    case APL_RECORD_LEDGER_ENTRY:
    case APL_RECORD_BUDGET_PLAN:
        return APL_TUI_SECTION_MONEY;
    case APL_RECORD_PROJECT:
    case APL_RECORD_PROJECT_UPDATE:
        return APL_TUI_SECTION_DEVELOPMENT;
    case APL_RECORD_PART_TYPE:
    case APL_RECORD_PART_UNIT:
    case APL_RECORD_LIFECYCLE_EVENT:
        return APL_TUI_SECTION_PARTS;
    case APL_RECORD_EVENT:
    case APL_RECORD_SESSION:
    case APL_RECORD_DRIVER_OUTCOME:
        return APL_TUI_SECTION_EVENTS;
    case APL_RECORD_ACTIVITY:
    case APL_RECORD_NONE:
        return APL_TUI_SECTION_HISTORY;
    }
    return APL_TUI_SECTION_SETTINGS;
}
