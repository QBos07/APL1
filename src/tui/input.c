#include "tui/input.h"

#include <notcurses/notcurses.h>
#include <string.h>

void apl_tui_input_normalize(struct ncinput *const input)
{
    if (input == nullptr || nckey_synthesized_p(input->id) ||
        (input->modifiers & (NCKEY_MOD_CTRL | NCKEY_MOD_ALT)) != 0) {
        return;
    }
    const uint32_t text = input->eff_text[0];
    if (text < 0x20 || text == 0x7F || text > 0x10FFFF || (text >= 0xD800 && text <= 0xDFFF)) {
        return;
    }
    unsigned char utf8[5] = {};
    if (notcurses_ucs32_to_utf8(&text, 1, utf8, sizeof(utf8) - 1) < 0) {
        return;
    }
    input->id = text;
    memcpy(input->utf8, utf8, sizeof(input->utf8));
}
