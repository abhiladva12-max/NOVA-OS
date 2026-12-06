/* Damage tracking: which parts of the screen must be redrawn. */
#pragma once
#include "gfx.h"

#define DAMAGE_MAX 16

void damage_init(int screen_w, int screen_h);
void damage_add(struct rect r);
void damage_all(void);
/* Move the pending rectangles into out[DAMAGE_MAX]; returns their number. */
int damage_take(struct rect *out);
