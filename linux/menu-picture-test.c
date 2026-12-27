// Plays bodyjar's test discs whose menus have no video of their own, and checks the one black picture
// VLC draws them on: libvlc counts it, and goes on drawing it whatever a player asks of the menu.
//
//   menu-picture-test <folder with the discs>
#include <stdint.h>
#include "discs.h"

static uint64_t displayed(void) {
    libvlc_media_t *media = libvlc_media_player_get_media(player);
    libvlc_media_stats_t stats = {0};
    libvlc_media_get_stats(media, &stats);
    libvlc_media_release(media);
    return stats.i_displayed_pictures;
}

/* A menu changes on a picture that is drawn again and again. */
static bool drawn(void) {
    uint64_t before = displayed();
    for (int waited = 0; waited < 3000; waited += 20) {
        if (displayed() > before + 5) return true;
        sleep_ms(20);
    }
    return false;
}

static void start(const char *name) {
    load(name, ":bluray-menu");
    check(libvlc_media_player_play(player) == 0);
}

static void a_still_menu_counts_as_a_picture(void) {
    start("bdj-awt");
    check(drawn());
    stop();
}

static void a_call_for_another_title_keeps_the_picture(void) {
    start("bdj-titles");
    check(reaches(1, true));
    check(drawn());
    call();
    check(reaches(TOP_MENU, true));
    sleep_ms(1000);
    check(drawn());
    stop();
}

static void a_refused_call_keeps_the_picture(void) {
    start("bdj-titles");
    check(reaches(1, true));
    sleep_ms(1500);
    libvlc_media_player_navigate(player, libvlc_navigate_right);
    check(reaches(2, false));
    call();
    sleep_ms(1000);
    check(drawn());
    stop();
}

static void a_seek_in_a_menu_keeps_the_picture(void) {
    start("bdj-titles");
    check(reaches(1, true));
    check(drawn());
    libvlc_media_player_set_time(player, 1000000, true);
    sleep_ms(1000);
    check(drawn());
    libvlc_media_player_set_position(player, 0.5, true);
    sleep_ms(1000);
    check(drawn());
    stop();
}

static void turn_video(bool on) {
    if (!on) return libvlc_media_player_unselect_track_type(player, libvlc_track_video);
    libvlc_media_tracklist_t *tracks = libvlc_media_player_get_tracklist(player, libvlc_track_video, false);
    check(libvlc_media_tracklist_count(tracks) == 1);
    libvlc_media_player_select_track(player, libvlc_media_tracklist_at(tracks, 0));
    libvlc_media_tracklist_delete(tracks);
}

/* As libvlcjni does when Android takes the surface away and gives it back. */
static void video_turned_off_and_on_brings_the_picture_back(void) {
    start("bdj-titles");
    check(reaches(1, true));
    check(drawn());
    turn_video(false);
    sleep_ms(2000);
    check(!drawn());
    turn_video(true);
    check(drawn());
    turn_video(false);
    sleep_ms(2000);
    call();
    check(reaches(TOP_MENU, true));
    check(!drawn());
    turn_video(true);
    check(drawn());
    libvlc_media_player_navigate(player, libvlc_navigate_right);
    check(reaches(1, true));
    check(drawn());
    stop();
}

int main(int argc, char **argv) {
    open_vlc(argc, argv);
    a_still_menu_counts_as_a_picture();
    a_call_for_another_title_keeps_the_picture();
    a_refused_call_keeps_the_picture();
    a_seek_in_a_menu_keeps_the_picture();
    video_turned_off_and_on_brings_the_picture_back();
    libvlc_release(vlc);
}
