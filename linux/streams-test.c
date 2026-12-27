// Plays bodyjar's test discs whose menus pick a sound track and subtitles, and checks that these are the
// ones that play, and that the subtitles are in the picture.
//
//   streams-test <folder with the discs>
#include "picture.h"

static _Atomic int lit; // white in the subtitles' right half, where the film is blue

static void drawn(void *opaque, void *id, void *const *planes) {
    (void)opaque; (void)id; (void)planes;
    int white = 0;
    for (int y = 900; y < 972; y++)
        for (int x = 960; x < 1088; x++) white += (picture[y * WIDTH + x] & 0xe0e0e000) == 0xe0e0e000;
    lit = white;
}

static bool selected(libvlc_track_type_t type, const char *pid) {
    libvlc_media_track_t *track = libvlc_media_player_get_selected_track(player, type);
    if (!track) return !pid;
    const char *last = strrchr(track->psz_id, '/');
    bool yes = pid && !strcmp(last ? last + 1 : track->psz_id, pid);
    libvlc_media_track_release(track);
    return yes;
}

static bool plays(libvlc_track_type_t type, const char *pid) {
    for (int waited = 0; waited < 5000; waited += 20) {
        if (selected(type, pid)) return true;
        sleep_ms(20);
    }
    return false;
}

static bool subtitled(bool wanted) {
    for (int waited = 0; waited < 8000; waited += 20) {
        if ((lit > 600) == wanted) return true;
        sleep_ms(20);
    }
    return false;
}

static void film(const char *name) {
    play_seen(name, drawn);
    check(plays(libvlc_track_audio, "4352"));
    sleep_ms(2500);
    check(selected(libvlc_track_text, NULL));
    check(subtitled(false));
}

static void pick(int item) {
    press(libvlc_navigate_popup);
    for (int i = 0; i < 3; i++) press(libvlc_navigate_left);
    for (int i = 0; i < item; i++) press(libvlc_navigate_right);
    press(libvlc_navigate_activate);
}

static void the_menu_picks_the_streams(const char *name) {
    film(name);
    pick(1);
    check(plays(libvlc_track_text, "4609"));
    check(subtitled(true));
    pick(2);
    check(plays(libvlc_track_audio, "4353"));
    check(plays(libvlc_track_text, "4609"));
    stop();
}

int main(int argc, char **argv) {
    open_vlc(argc, argv);
    the_menu_picks_the_streams("bdj-transport");
    the_menu_picks_the_streams("hdmv-popup");
    libvlc_release(vlc);
}
