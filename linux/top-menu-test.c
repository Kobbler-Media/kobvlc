// Plays bodyjar's test discs with their menus and checks what libvlc says of calling the top menu:
// title 0 is interactive while selecting it takes the disc there.
//
//   top-menu-test <folder with the discs>
#include "discs.h"

static void play(const char *name, const char *option) {
    load(name, option);
    check(libvlc_media_player_play(player) == 0);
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
    open_vlc(argc, argv);
    hdmv_opening_menu_and_film();
    hdmv_without_a_top_menu();
    bdj_titles_with_and_without_the_mask();
    a_playlist_without_menus();
    libvlc_release(vlc);
}
