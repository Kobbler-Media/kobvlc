// What the tests that look at the picture share: VLC draws it, menu and subtitles included, into memory.
#pragma once
#include <stdint.h>
#include <string.h>
#include "discs.h"

enum { WIDTH = 1920, HEIGHT = 1080 };
static uint32_t picture[WIDTH * HEIGHT];

static void *lock(void *opaque, void **planes) {
    (void)opaque;
    planes[0] = picture;
    return NULL;
}

static void play_seen(const char *name, libvlc_video_unlock_cb drawn) {
    load(name, ":bluray-menu");
    libvlc_video_set_callbacks(player, lock, drawn, NULL, NULL);
    libvlc_video_set_format(player, "RV32", WIDTH, HEIGHT, WIDTH * 4);
    check(libvlc_media_player_play(player) == 0);
}
