#include <criterion/criterion.h>
#include <notcurses/notcurses.h>

#include "tui/input.h"

Test(tui_input, shifted_german_punctuation_uses_translated_text)
{
    ncinput input = {
        .id = '.',
        .utf8 = ".",
        .modifiers = NCKEY_MOD_SHIFT,
        .evtype = NCTYPE_PRESS,
        .eff_text = {':'},
    };
    apl_tui_input_normalize(&input);
    cr_assert_eq(input.id, ':');
    cr_assert_str_eq(input.utf8, ":");
    cr_assert_eq(input.evtype, NCTYPE_PRESS);
    cr_assert_eq(input.modifiers, NCKEY_MOD_SHIFT);
}

Test(tui_input, translated_unicode_is_encoded_as_utf8)
{
    ncinput input = {.id = 'a', .eff_text = {0xC4}};
    apl_tui_input_normalize(&input);
    cr_assert_eq(input.id, 0xC4);
    cr_assert_str_eq(input.utf8, "\xC3\x84");
}

Test(tui_input, control_shortcuts_and_special_keys_are_preserved)
{
    ncinput shortcut = {.id = 'C', .modifiers = NCKEY_MOD_CTRL, .eff_text = {'c'}};
    apl_tui_input_normalize(&shortcut);
    cr_assert_eq(shortcut.id, 'C');
    ncinput special = {.id = NCKEY_LEFT, .eff_text = {'x'}};
    apl_tui_input_normalize(&special);
    cr_assert_eq(special.id, NCKEY_LEFT);
    ncinput plain = {.id = 'q', .utf8 = "q"};
    apl_tui_input_normalize(&plain);
    cr_assert_eq(plain.id, 'q');
    cr_assert_str_eq(plain.utf8, "q");
    apl_tui_input_normalize(nullptr);
}
