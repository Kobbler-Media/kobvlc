// Plays bodyjar's test discs that pause: what a disc's own menu pauses, the player pauses, and the other
// way round, and the menu goes on under a paused film.
//
//   pause-test <folder with the discs>
#include "picture.h"

static const int64_t home_ms = 3003, film_ms = 30030;

static bool becomes(libvlc_state_t state) {
    for (int waited = 0; waited < 3000; waited += 20) {
        if (libvlc_media_player_get_state(player) == state) return true;
        sleep_ms(20);
    }
    return false;
}

/* The film counts its own time in its upper left corner. */
static bool moves(void) {
    static uint32_t before[36][104];
    sleep_ms(700);
    for (int y = 0; y < 36; y++) memcpy(before[y], picture + y * WIDTH, sizeof(before[y]));
    sleep_ms(1000);
    for (int y = 0; y < 36; y++)
        if (memcmp(before[y], picture + y * WIDTH, sizeof(before[y]))) return true;
    return false;
}

/* The first item of hdmv-popup's bar, in yellow while it is the selected one. */
static bool lit(void) {
    uint32_t xrgb = picture[950 * WIDTH + 150];
    return (xrgb >> 8 & 0xff) > 0xd0 && (xrgb >> 16 & 0xff) > 0x90 && xrgb >> 24 < 0x60;
}

static bool lasts(int64_t ms) {
    for (int waited = 0; waited < PATIENCE_MS; waited += 20) {
        if (llabs(libvlc_media_player_get_length(player) / 1000 - ms) < 50) return true;
        sleep_ms(20);
    }
    return false;
}

static bool menu_is(bool shown) {
    for (int waited = 0; waited < 3000; waited += 20) {
        libvlc_title_description_t **titles = NULL;
        int count = libvlc_media_player_get_full_title_descriptions(player, &titles), now = title();
        bool menu = now >= 0 && now < count && titles[now]->i_flags & libvlc_title_menu;
        if (count > 0) libvlc_title_descriptions_release(titles, (unsigned)count);
        if (menu == shown) return true;
        sleep_ms(20);
    }
    return false;
}

static void film(const char *name) {
    play_seen(name, NULL);
    check(becomes(libvlc_Playing));
    sleep_ms(3000);
    check(moves());
}

static void popup(void) {
    libvlc_media_player_navigate(player, libvlc_navigate_popup);
    check(menu_is(true));
    sleep_ms(300);
}

/* An input that read on while paused is ahead by as long, and hears of the disc's next pause that much later. */
static void a_long_pause_holds_nothing_back(void) {
    press(libvlc_navigate_activate);
    check(becomes(libvlc_Paused));
    sleep_ms(6000);
    press(libvlc_navigate_activate);
    check(becomes(libvlc_Playing));
    check(moves());
    press(libvlc_navigate_activate);
    check(becomes(libvlc_Paused));
    check(!moves());
}

static void the_menu_pauses_and_resumes(void) {
    film("bdj-transport");
    popup();
    for (int time = 0; time < 2; time++) {
        press(libvlc_navigate_activate);
        check(becomes(libvlc_Paused));
        check(!moves());
        press(libvlc_navigate_activate);
        check(becomes(libvlc_Playing));
        check(moves());
    }
    a_long_pause_holds_nothing_back();
    stop();
}

static void the_player_resumes_what_the_menu_paused(void) {
    film("bdj-transport");
    popup();
    press(libvlc_navigate_activate);
    check(becomes(libvlc_Paused));
    libvlc_media_player_set_pause(player, false);
    check(becomes(libvlc_Playing));
    check(moves());
    a_long_pause_holds_nothing_back();
    stop();
}

static void the_menu_resumes_what_the_player_paused(void) {
    film("bdj-transport");
    libvlc_media_player_set_pause(player, true);
    check(becomes(libvlc_Paused));
    popup();
    check(!moves());
    press(libvlc_navigate_activate);
    check(becomes(libvlc_Playing));
    check(moves());
    a_long_pause_holds_nothing_back();
    stop();
}

static void a_seek_leaves_the_film_paused(void) {
    film("bdj-transport");
    popup();
    press(libvlc_navigate_activate);
    check(becomes(libvlc_Paused));
    libvlc_media_player_set_time(player, 2000000, false);
    sleep_ms(500);
    check(!moves());
    check(libvlc_media_player_get_state(player) == libvlc_Paused);
    press(libvlc_navigate_activate);
    check(becomes(libvlc_Playing));
    check(moves());
    a_long_pause_holds_nothing_back();
    stop();
}

static void a_menu_opens_and_moves_over_a_paused_film(void) {
    film("hdmv-popup");
    libvlc_media_player_set_pause(player, true);
    check(becomes(libvlc_Paused));
    check(!lit());
    popup();
    check(lit());
    press(libvlc_navigate_right);
    check(!lit());
    check(libvlc_media_player_get_state(player) == libvlc_Paused);
    stop();
}

static void a_menu_closes_over_a_paused_film(void) {
    film("bdj-transport");
    popup();
    press(libvlc_navigate_activate);
    check(becomes(libvlc_Paused));
    libvlc_media_player_navigate(player, libvlc_navigate_popup);
    check(menu_is(false));
    check(!moves());
    check(libvlc_media_player_get_state(player) == libvlc_Paused);
    stop();
}

static void leaving_a_paused_film_plays(void) {
    film("bdj-transport");
    check(lasts(film_ms));
    popup();
    press(libvlc_navigate_activate);
    check(becomes(libvlc_Paused));
    for (int i = 0; i < 3; i++) press(libvlc_navigate_right);
    press(libvlc_navigate_activate);
    check(lasts(home_ms));
    check(becomes(libvlc_Playing));
    press(libvlc_navigate_activate);
    check(lasts(film_ms));
    check(moves());
    popup();
    a_long_pause_holds_nothing_back();
    stop();
}

int main(int argc, char **argv) {
    open_vlc(argc, argv);
    the_menu_pauses_and_resumes();
    the_player_resumes_what_the_menu_paused();
    the_menu_resumes_what_the_player_paused();
    a_seek_leaves_the_film_paused();
    a_menu_opens_and_moves_over_a_paused_film();
    a_menu_closes_over_a_paused_film();
    leaving_a_paused_film_plays();
    libvlc_release(vlc);
}
