// What the tests of bodyjar's discs share: one disc at a time, played with libvlc.
#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <vlc/vlc.h>

#define PATIENCE_MS 20000
#define TOP_MENU 0

static libvlc_instance_t *vlc;
static const char *discs, *disc;
static libvlc_media_player_t *player;

#define check(what) do { if (!(what)) fail(#what, __LINE__); } while (0)

static void sleep_ms(int ms) { nanosleep(&(struct timespec){.tv_sec = ms / 1000, .tv_nsec = ms % 1000 * 1000000L}, NULL); }

static int title(void) { return libvlc_media_player_get_title(player); }

static bool callable(void) {
    libvlc_title_description_t **titles = NULL;
    int count = libvlc_media_player_get_full_title_descriptions(player, &titles);
    bool yes = count > TOP_MENU && titles[TOP_MENU]->i_flags & libvlc_title_interactive;
    if (count > 0) libvlc_title_descriptions_release(titles, (unsigned)count);
    return yes;
}

static void fail(const char *what, int line) {
    printf("%s, line %d: not %s; title %d, callable %d\n", disc, line, what, title(), callable());
    exit(1);
}

static inline bool reaches(int wanted, bool can_call) {
    for (int waited = 0; waited < PATIENCE_MS; waited += 20) {
        if (title() == wanted && callable() == can_call) return true;
        sleep_ms(20);
    }
    return false;
}

static inline void press(libvlc_navigate_mode_t key) {
    libvlc_media_player_navigate(player, key);
    sleep_ms(300);
}

static void load(const char *name, const char *option) {
    char path[4096];
    disc = name;
    snprintf(path, sizeof(path), "%s/%s.iso", discs, name);
    libvlc_media_t *media = libvlc_media_new_path(path);
    libvlc_media_add_option(media, option);
    player = libvlc_media_player_new_from_media(vlc, media, NULL, NULL);
    libvlc_media_release(media);
}

static void stop(void) {
    libvlc_media_player_stop_async(player);
    while (libvlc_media_player_get_state(player) != libvlc_Stopped) sleep_ms(20);
    libvlc_media_player_release(player);
    printf("%s: ok\n", disc);
}

static inline void call(void) { libvlc_media_player_set_title(player, TOP_MENU); }

static void open_vlc(int argc, char **argv) {
    if (argc != 2) exit(2);
    discs = argv[1];
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *options[] = {"--vout=vdummy", "--aout=adummy", "--no-hw-dec"};
    vlc = libvlc_new(sizeof(options) / sizeof(*options), options);
    if (!vlc) exit(1);
}
