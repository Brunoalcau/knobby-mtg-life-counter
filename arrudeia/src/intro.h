#ifndef _INTRO_H
#define _INTRO_H

#include "types.h"

extern lv_obj_t *screen_intro;

void build_intro_screen(void);
void refresh_intro_ui(void);
void knob_intro_init(void);
void knob_intro_skip(void);

#endif // _INTRO_H
