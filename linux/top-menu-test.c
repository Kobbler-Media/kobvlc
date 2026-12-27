// Plays bodyjar's test discs with their menus and checks what libvlc says of calling the top menu:
// title 0 is interactive while selecting it takes the disc there.
//
//   top-menu-test <folder with the discs>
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

static bool reaches(int wanted, bool can_call) {
    for (int waited = 0; waited < PATIENCE_MS; waited += 20) {
        if (title() == wanted && callable() == can_call) return true;
        sleep_ms(20);
    }
    return false;
}

static bool stays(int wanted, bool can_call, int ms) {
    for (int waited = 0; waited < ms; waited += 20) {
        if (title() != wanted || callable() != can_call) return false;
        sleep_ms(20);
    }
    return true;
}

static bool ever_callable(int ms) {
    for (int waited = 0; waited < ms; waited += 20) {
        if (callable()) return true;
        sleep_ms(20);
    }
    return false;
}

static void play(const char *name, const char *option) {
    char path[4096];
    disc = name;
    snprintf(path, sizeof(path), "%s/%s.iso", discs, name);
    libvlc_media_t *media = libvlc_media_new_path(path);
    libvlc_media_add_option(media, option);
    player = libvlc_media_player_new_from_media(vlc, media, NULL, NULL);
    libvlc_media_release(media);
    check(libvlc_media_player_play(player) == 0);
}

static void stop(void) {
    libvlc_media_player_stop_async(player);
    while (libvlc_media_player_get_state(player) != libvlc_Stopped) sleep_ms(20);
    libvlc_media_player_release(player);
    printf("%s: ok\n", disc);
}

static void call(void) { libvlc_media_player_set_title(player, TOP_MENU); }

static void hdmv_opening_menu_and_film(void) {
    const int first_play = 3;
    play("hdmv-pages", ":bluray-menu");
    check(reaches(first_play, false));
    call();
    check(reaches(first_play, true));
    check(stays(first_play, true, 1500));
    libvlc_media_player_navigate(player, libvlc_navigate_activate);
    check(reaches(1, true));
    call();
    check(reaches(TOP_MENU, true));
    stop();
}

static void hdmv_without_a_top_menu(void) {
    play("hdmv-logic", ":bluray-menu");
    check(!ever_callable(8000));
    check(title() == 1);
    stop();
}

static void bdj_titles_with_and_without_the_mask(void) {
    play("bdj-titles", ":bluray-menu");
    check(reaches(1, true));
    sleep_ms(1500);
    libvlc_media_player_navigate(player, libvlc_navigate_right);
    check(reaches(2, false));
    call();
    check(stays(2, false, 1500));
    libvlc_media_player_navigate(player, libvlc_navigate_right);
    check(reaches(3, true));
    sleep_ms(1500);
    call();
    check(reaches(TOP_MENU, true));
    stop();
}

static void a_playlist_without_menus(void) {
    play("hdmv-popup", ":no-bluray-menu");
    check(!ever_callable(3000));
    stop();
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    discs = argv[1];
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *options[] = {"--vout=vdummy", "--aout=adummy", "--no-hw-dec"};
    vlc = libvlc_new(sizeof(options) / sizeof(*options), options);
    if (!vlc) return 1;
    hdmv_opening_menu_and_film();
    hdmv_without_a_top_menu();
    bdj_titles_with_and_without_the_mask();
    a_playlist_without_menus();
    libvlc_release(vlc);
}
