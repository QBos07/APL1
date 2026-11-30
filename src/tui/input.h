#ifndef APL_TUI_INPUT_H
#define APL_TUI_INPUT_H

struct ncinput;

/** Prefer terminal-supplied text over an unshifted physical key identifier.
 *  Keep control shortcuts, special keys, and event types unchanged. */
void apl_tui_input_normalize(struct ncinput *input);

#endif
