/* A sim.h backend that exposes each result of the small language tests. */
#include "sim.h"

#include <inttypes.h>
#include <stdio.h>

void put_pixel(uint32_t y, uint32_t x, uint32_t argb) {
    printf("%" PRIu32 " %" PRIu32 " %08" PRIx32 "\n", y, x, argb);
}

void flush(void) { puts("flush"); }

bool should_quit(void) { return false; }

bool is_key_pressed(uint32_t key) { return key == KEY_R; }
