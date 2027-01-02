# kobvlc

LibVLC as kobbler's apps ship it, with a short series of patches on top and the modules
playback never touches left out:

All are built from one VLC, `VLC_COMMIT` in `versions.env`, with one patch series:

- **Android** — VideoLAN's [libvlcjni](https://code.videolan.org/videolan/libvlcjni) pinned
  to a known commit, built in their CI image against their prebuilt contribs. kobapp
  depends on it as `dev.kobbler.vlc:libvlc-all:<VERSION>`. The pin is
  [MR !246](https://code.videolan.org/videolan/libvlcjni/-/merge_requests/246), libvlcjni's
  port to the libvlc API as reworked in June 2026, until VideoLAN merges it.
- **Linux desktop** — VLC itself, built in an Arch container against Arch's own libraries,
  as a relocatable tree kobapp unpacks into its resources
  (`dev.kobbler.vlc:libvlc-linux-x64:<VERSION>`). It runs on Arch and its derivatives.
- **iOS** — VLC itself, built by its own `extras/package/apple/build.sh` for arm64 devices
  (against VideoLAN's prebuilt contribs) and the arm64 simulator (contribs from source), as a
  static `libvlc.xcframework` kobapp links through the libvlc C API
  (`dev.kobbler.vlc:libvlc-ios:<VERSION>`). The archive carries the SDK frameworks and
  libraries it needs as linker options, so whatever links it needs no flags of its own.

Everything VideoLAN publishes stays theirs. This repo only holds what differs.

## What differs

`patches/vlc/` — applied to VLC, after libvlcjni's own series on Android:

| Patch | Why |
|---|---|
| http: stop the old transfer before seeking | Over HTTP/2 the response to a seek queued behind the abandoned transfer's data; opening a Matroska file waited over a second on the jump to its cues. The old response's headers are kept, so the new request is still validated against its ETag. |
| mediacodec: find the decoder without probing every codec | Every stream open asked every codec on the device for capabilities it did not have, and threw for each. Several hundred ms per open on a Chromecast; now looked up once. |
| decoder device: let the user pick the device node | With more than one GPU, VA-API decoded on whichever render node it found first. `dec-dev-path` names the one to open. |
| libvlc: let the app choose the decoder device | A player drawing through video callbacks always decoded in software. `libvlc_video_set_decoder_device()` picks the module and node per player, and a reused vout reopens its device when the choice changes. |
| aaudio: open the stream at the source sample rate | Unspecified, AAudio offered the device's 96kHz on a Pixel 10 and VLC resampled every 48kHz track up for AudioFlinger to bring back down. |
| android display: pace release times to the vsync | Each picture asked SurfaceFlinger for the date its millisecond timestamp gave it. Held to 24Hz at 120Hz, a Pixel 6 Pro latched a request a fraction of a millisecond late a whole frame later, and every few seconds a burst of held and dropped frames went by. Release times are now fitted to the frame duration and moved onto the closest vsync, as Media3 does. |
| stream prefetch: read in bursts once the buffer is full | Once full, the buffer was topped up by every read that freed space in it, so a network stream trickled in at its bitrate for the whole title and the Wi-Fi or cellular radio never got to sleep. `prefetch-refill-level` leaves the source idle until the unread data has drained to that share of the buffer, then refills it in one burst, as ExoPlayer does. kobapp sets it, and the buffer size, per player. |
| http/2: refuse new streams once the connection has shut down | A server closing an idle connection left it cached, and the next request on it (the resume after a burst's idle stretch, or a seek) waited forever for a reply nothing was left to receive. Playback froze with no buffering shown. |
| http: do not resume reading for a reader being stopped | The resume after an interrupted read could wait out of the interrupt's reach on a dead connection, and the input never stopped. |
| http: notice connections whose peer stopped acknowledging | A connection lost without a word (NAT, Wi-Fi) was never noticed. TCP keep-alive (also running between read-ahead bursts) and an 8s limit on unacknowledged data fail it within about ten seconds, inside what the player has buffered, and the transfer resumes on a new connection. |
| android display: keep paced releases on one cadence | The pacing above still put about 100 frames a minute on the wrong vsync on a Pixel 6 Pro at 60Hz. Media3's hysteresis only suits one phase of cadence, and 25fps at 60Hz has five; the frame timelines are spaced at the nominal 16.667ms on a panel running at 16.58ms; and the clock's dates jitter. Vsyncs now come from a line fitted through the last eight seconds of samples, and the clock's distance from the frames is low-pass filtered. `android/test.sh` checks the cadence on simulated panels. |
| mediacodec: ask the image reader for what a SurfaceView asks | 10-bit HEVC played solid green on a Chromecast HD. The AImageReader whose images go straight to SurfaceFlinger asked for no usage, and Amlogic's decoders take a consumer without the composer bit for a SurfaceTexture: no compressed output, no attributes for the composer, and a 10-bit picture the video plane shows as green. It now asks for the composer and GPU usage a SurfaceView's queue gives a decoder (the GPU alone when VLC's OpenGL display samples the images). `android/test.sh` checks the usage. |
| aaudio: fade in each new stream | Every flush (each seek, and each "way too late" or discontinuity flush after a stall) opens a new stream, and AudioFlinger ramps a pause down but gives a new track no ramp: each one started at full level mid-waveform and clicked. The first 10ms of a new stream, and of audio coming back after an underrun, now ramp in. `android/test.sh` checks the ramp. |
| aaudio: wait for the pause without a dangling if | The wait for the paused state had lost its statement, leaving the next line to run only when the wait failed. |
| decoder: grow the picture pool when nothing would give one back | Skipping into an HEVC title froze it for good. Each of libavcodec's ten frame threads made up the references the seek left it without, until they held all 40 pictures of the decoder's pool. The next request waited on the pool, the decoder thread waited on that request, and the input waited on the decoder's first picture, so the stop that followed never returned. The made-up references stay held until the decoder has decoded well past them. The pool now grows by a picture when it is empty and nothing is queued for display, which keeps only the picture on screen, or while the decoder is flushed or deleted. Grown pictures stay in the pool, and an output with pictures still to show throttles the decoder as before. VLC's decoder tests cover a decoder holding every picture before its first output, past it, and through a flush. |
| input: let a resume cancel a pause waiting for the buffering to end | A pause asked for while the input buffers waits for the buffering to end, and the input reads as playing meanwhile. A resume in that window found nothing paused and left the pause to land afterwards, so a title held as it opened (a preload, or a pause straight after play) and resumed at once stayed paused with nothing to resume it. VLC's player tests cover it. |
| http: h2conn: ignore frames on streams we reset | A seek resets the stream it was reading, but the server has by then sent up to a receive window of DATA on it. VLC logged each such frame as an error and answered it with another RST_STREAM, a couple of hundred per seek. RFC 9113 §5.1 says to ignore them; frames on a stream VLC never opened are still errors. VLC's h2conn tests cover it. |
| input clock: measure a paced input's gaps against its last step | A file or HTTP input's PCR is only read when the last one is due, so on schedule its system date moves by the last PCR step. Whenever the input is behind (a new clock reference, a network stall) it reads on at once, and the gap check compared a PCR step with the few ms the demuxer took: with PCRs over 300ms apart, every late read took a new clock reference, each made the next read late too, and the position raced ahead of real time. A paced input's step is now measured against its last step, which is what upstream's check measures on schedule. The 300ms threshold is upstream's, unchanged; live inputs still compare system dates. VLC's input clock test covers PCRs 360ms to 3s apart, read on time and late, jumps both ways, and live sources. |
| mkv: do not take a discardable picture's PTS for its DTS | From a resume into an episode's credits, the position ran at nearly twice real time and 40s ahead of the picture within a minute, so Skip Credits came up over the last scene. Matroska stores no DTS, and VLC took a discardable picture's PTS for it. In that episode's B-pyramids, pictures decoded after a discardable one are shown before it, so its DTS, and the PCR with it, ran 240ms ahead of the video and then stalled: PCR bursts of up to 360ms, each taken for a gap by the input clock. It now gets the same DTS as any other picture that is not a keyframe, which for a plain B-frame is its PTS anyway. A Matroska demuxer test plays a 739-byte B-pyramid clip and checks the PCR never steps more than a frame. |
| nvdec: sleep while waiting on the GPU | VLC made its CUDA contexts with no scheduling flag, which spins a thread while it waits for the GPU whenever the machine has more cores than active contexts: every frame's copy out of NVDEC burnt a core until it finished. With the UI on NVIDIA, 1080p took 40% of a core; now 24%. |
| nvdec: show each field of an interlaced frame | NVDEC deinterlaces inside the decoder, out of reach of VLC's double-rate deinterlacers, and built each picture from one field: 50i played at 25 pictures a second. Both fields now come out as pictures half a frame apart, as from VA-API's deinterlacer. kobapp's desktop tests check the rate on a machine with an NVIDIA GPU. |
| bluray: let the user pick the playlist to play without menus | kobbler plays a Blu-ray image's titles by playlist number, which is not a title's index in VLC's list. `bluray-playlist` plays that playlist as the only title. Listing the titles first read every playlist on the disc and the clip info of each: about 300 range requests and 6-7s before the first frame of an image on the LAN. kobapp opens discs without menus for now. |
| http/2: start each stream's receive window small and grow it as it is read | Each stream was granted 1 MiB from its first byte, so a read that took a few KiB and seeked away left up to a megabyte on the wire for the next request to queue behind. libbluray makes about 30 such reads before a disc image's first frame: ~150ms each on a Chromecast, 5s in all, and every seek paid it again. A stream now starts at the protocol's 64 KiB and doubles its window each time it tops up its credit, up to the 1 MiB it had, reached within the first half MiB of a sequential read. VLC's h2conn tests cover both. |
| mkv: send the subtitles on screen where a seek lands | Resuming or seeking into the middle of a line showed no subtitle until the next one: its block comes before the keyframe's cluster, where reading starts. The index gives each subtitle block's place and, mostly, its duration, so the seek now reads the ones still on screen first, 16 at most; one without a duration lasts until its track's next. Tracks whose lines start together share an index entry, of which VLC kept only the last track: it now keeps them all. VLC's Matroska demuxer test covers fast and precise seeks, with and without durations. |
| es_out: keep the video decoder's references over a late PCR | A stream that stalled past its buffer played on as sound over a still picture until the next keyframe, up to 10s in a film, and black if it froze on a black opening. VLC buffered again as for a seek, flushing the decoder, though the stream carries on where it was. The video decoder is no longer flushed for that. VLC's es_out test covers it, and now asserts in a release build. |
| mediacodec: wait for a picture decoding can start from | Resuming or skipping in a Matroska film on the Google TV Streamer could leave a black or still picture that stopping could not clear. A fast seek reads from the start of the cluster, ahead of the keyframe it aims for, and those pictures went to a decoder with no references. MediaTek's takes them and stops for good, holding one of the 4 decoders the device has. H.264 and HEVC pictures are now dropped after a start or a flush until decoding can start. VLC's hxxx_helper test covers it, and now asserts in a release build. |
| demux: ts: drop a section libdvbpsi leaves behind | Playing a `.ts` with DTS audio could crash the app within seconds. FFmpeg tags that audio as a kind of subtitle table, and the libdvbpsi in VideoLAN's contribs mishandles a table longer than allowed: it keeps it, and every later packet writes 3 bytes further past its buffer. The TS demuxer now drops such a table. This is in VLC rather than in the contrib because VideoLAN's prebuilt contribs are picked by a hash of their recipes. `android/test.sh` covers it. |
| mediacodec: stop the codec before letting go of its AImageReader | Stopping a video before its first picture could crash. Closing the decoder freed the video context while the codec's output thread was still running, and that thread went on to open a video output with it. The thread and the codec now end first. |
| android: utils: keep the AImage and ASurfaceControl functions loaded | Stopping a video and starting another could crash the app. Android reports back on the last picture up to a second after the stop, and VLC then read the functions to call from the old window's freed memory. They are now loaded once for the whole process. |
| subpictures: keep subtitles inside the display | With the picture larger than the display (cropped to fill, or its black bars trimmed), bitmap subtitles, which are placed on the picture, went off the edge with it. They now move back inside. |
| contrib: bluray: take libbluray from a prefix | Puts bodyjar where the contribs keep libbluray. |
| bluray: flag the current title as a menu while one is on screen | libbluray's menu event stopped at the access, so a player could not tell whether the arrow keys were for the disc or for its own controls. The current title carries the menu flag exactly while a menu is up. |
| bluray: flag the top menu as interactive while it can be called | A player offered the top menu on discs that have none or forbid the call, and choosing it did nothing. Title 0 now carries `libvlc_title_interactive` exactly while `libvlc_media_player_set_title(mp, 0)` would be carried out, and `on_titles_changed` follows each change. In the top menu itself it is set where the disc allows the call, which goes back to the menu's beginning. Of other titles the flag says what the disc's index does, as before. `linux/test.sh` covers it. |
| bluray: read less at a time while menus run | Menus and their events are only noticed between reads, and a big read of a menu's quiet background took seconds to play out. |
| nvdec: keep the decoder's data while the decoder uses it | Going from a disc's menu to its film crashed: the new video format released the old picture pool, and the decoder's own data with it. The decoder and each pool now hold a reference. |
| android: display: draw a subpicture again when its pictures change | Disc menus froze on their first drawing: Android's display redrew the overlay only when its order or place changed, so a moved highlight never showed and an old page stayed over the next one. It now compares the pictures too. |
| es_out: take an overlay off the vout once its decoder is gone | Leaving a disc with its menu open and starting something else showed the old menu on top: the decoders go before the disc closes, so its overlay was never removed from the video output kept for the next item. |
| mediacodec: flush a drained codec before it decodes again | A disc page left on screen for about 20 s hung Android's player at the next choice: the still had ended the hardware decoder's stream, and it was then fed without a flush. |
| apple: samplebufferdisplay: draw a subpicture again when its pictures change | The same fault as Android's display, on iOS: a disc's menu stayed at its first drawing, which for a Java menu is an empty one. |
| android: display: take the video layer off the screen on close | A disc's menus took 20 s to come up on a Chromecast HD, and then stayed black. A closed display only released its layer, which Android leaves on screen with every buffer it was shown: no memory was left for the next decoder, and the software decoder VLC fell back to drew underneath. The layer is now removed. `android/test.sh` covers it. |
| bluray: do not read ahead of the parser while menus run | A menu could freeze halfway through its opening effect until its background came round again, 38 s later on one disc. VLC reads a quiet background to its end while the parser is still starting, and then waits for all of it to play before it looks at the menu again. |
| input: count the pictures shown since the last one was decoded | kobapp takes its loading page away once `displayed_pictures` is above 0, and for a disc menu without video it stayed 0: the count was only read from the video output when the next picture was decoded, and such a menu has one. It is now read whenever the statistics are. `linux/test.sh` covers it, and VLC's es_out test. |
| decoder: show the first picture after a flush while buffering | A flush before playback had started threw away the first picture without arming the decoder to show the next one early, so a stream that sends its picture once more waited forever. `linux/test.sh` covers it. |
| bluray: keep a picture under a menu that has no video | On a disc whose menus are all drawn by Java, the screen stayed at an old menu after a call for the top menu, also a refused one, or a seek, and was black once Android had taken the surface away and given it back. VLC draws such menus over one black picture, sent once: a flush or a new decoder lost it, and with no picture nothing is drawn. It is now sent again each time. `linux/test.sh` covers it. |
| bluray: pause and go on when the disc's menu does | A disc whose menu has PAUSE, as BD-J ones do, turned the label to RESUME and the film ran on: `BD_EVENT_STILL`, which says so, was ignored. The input now pauses and goes on with it, and state changes are told as for the player's own. A paused film also reads nothing, so while menus run the input asks the disc for its events 25 times a second: RESUME, a menu opened over the paused film, and a title left while paused all work. `linux/test.sh` covers it. |
| vout: subpictures: subtitles beside a disc's menu are no second ones | Subtitles chosen in a disc's menu were drawn 100 lines too high. The menu's overlay took the first place among the subtitles, and theirs became the secondary ones, which `--secondary-sub-margin` moves up. `linux/test.sh` covers it. |
| decoder: take back the call for data once the frame is there | After a pause of the disc's own menu that the menu ended too, the menu's next PAUSE changed the label at once and the film ran on, for as long as the first pause had lasted. A video decoder flushed while paused has the input read on until it has a picture to show. One that gives its pictures from another thread, as MediaCodec does, asked again while the picture was on its way, and nothing took that back: the paused input read on in real time, and once resumed slept off its lead before it heard the disc again. Only a resume of the user's cleared it. VLC's decoder tests cover it, and `linux/test.sh` a long pause in every order of the disc's and the player's. |
| vout: show the picture of a seek while paused | Back to a paused video on Android, the screen stayed black until it played. The clock stands still while paused and time does not, so the picture decoded for the returned surface was late by as long as the pause had lasted, and dropped; a seek while paused left the old picture up the same way. No picture is late while paused now. VLC's video output test covers it. |

`patches/libvlcjni/`:

| Patch | Why |
|---|---|
| MediaPlayer: select the video track again when the surface returns | A paused video came back black after backgrounding. |
| buildsystem: allow extra modules to be left out | Hooks `modules-blacklist` into the build. |
| AWindow: keep the window size when a vout unregisters | The size belongs to the surface, which outlives the vout. Forgotten on unregister, a vout that registered next had nothing to replay and placed the picture at its source size from the top-left corner: a 640x360 episode after a 1080p one played as a small picture in the corner of a green screen. |
| MediaPlayer: add resume() | `play()` only resumes a player that already reads as paused, so a pause still on its way (a preload held as it opened) landed after it and the title stayed paused. `resume()` queues behind the pause, as `libvlc_media_player_set_pause(mp, 0)`. |

`bodyjar/build.sh` — Blu-ray discs are read by bodyjar, not libbluray, on every platform.
It runs a disc's own menus, HDMV and BD-J, with no Java.

`modules-blacklist` — encoders, stream output, discs, network shares, scripting and the
like, left out of every build. See the file for the list and the reasoning.

## Building

Every build fetches [bodyjar](https://github.com/Kobbler-Media/bodyjar) at `BODYJAR_VERSION`;
`BODYJAR_SRC` takes a local tree of it instead. Linux and iOS build it, which needs Rust with the
platform's targets. Android links to the `libbodyjar.so` of bodyjar's own AAR, which ours depends on
(for a local tree, run its `android/build.sh` first).

Needs Docker (iOS: a Mac with Xcode instead, a Python 3.10+ for VLC's meson and a GNU make
4.3+, as `KOBVLC_PYTHON` and `KOBVLC_MAKE` when the first `python3` and `make` on the
`PATH` are macOS's own); Android also needs a JDK 21 (`KOBVLC_JAVA_HOME`, default
`/usr/lib/jvm/java-21-openjdk` as Arch installs it; Debian/Ubuntu:
`/usr/lib/jvm/java-21-openjdk-amd64`) and an Android SDK (`ANDROID_HOME`).

```bash
android/build.sh             # every ABI, into work/maven
android/build.sh arm64 arm   # just these, for trying a change on a device
linux/build.sh               # work/linux/libvlc-linux-x64-<VERSION>.tar.gz
ios/build.sh                 # work/ios/libvlc-ios-<VERSION>.tar.gz, on a Mac
android/test.sh              # host tests of the Android patches, on the tree a build patched
linux/test.sh <discs>        # plays bodyjar's test discs (its tools/test-discs) in the libvlc linux/build.sh built
```

The first build clones the sources into `work/` (and, for Android, downloads VideoLAN's
prebuilt contribs for `VLC_COMMIT`); later builds reset the trees to the pins, reapply the
patches and rebuild only what changed. kobapp builds against local output with `-Pkobvlc.linux=<this repo>/work/linux/pkg`
(desktop), `-Pkobvlc.maven=<this repo>/work/maven` (Android) and
`-Pkobvlc.ios=<this repo>/work/ios/libvlc.xcframework` (iOS).

## Publishing

Bump `VERSION` in `versions.env` for every change that ships (`4.0.0-<VLC short hash>-kob1`
for a new VLC, `-kob2` for our own change on the same one), then:

```bash
android/build.sh && android/publish.sh
linux/build.sh && linux/publish.sh
ios/build.sh && ios/publish.sh
```

iOS needs no Mac of ours: `.github/workflows/ios.yml` runs `ios/build.sh` on GitHub's macOS runners for each push to `main` that touches `versions.env`, the VLC patches or `ios/`, and publishes it when `ios-v<VERSION>` has no archive yet. The arm64-simulator contribs it builds from source are cached per contrib commit; a first run on new contribs can take most of the 6-hour job limit, and one cut short resumes from the cache.

`android/publish.sh` attaches the AAR and an Ivy descriptor to a GitHub release
`v<VERSION>`; `linux/publish.sh` attaches the tarball to `linux-v<VERSION>`, `ios/publish.sh` the
xcframework to `ios-v<VERSION>`. kobapp
resolves all three from the releases — anywhere, CI included. The scripts authenticate with
`GH_TOKEN`, falling back to `gh auth token` — for the account named by `KOBVLC_GH_USER` when
that's set, e.g. in an untracked `local.env` at the repo root.

## Following VideoLAN

VLC and libvlcjni move separately: `VLC_COMMIT` replaces libvlcjni's `VLC_TESTED_HASH`, so
Android builds the same VLC as desktop.

1. Pick a VLC master commit VideoLAN's CI has packaged Android contribs for: the commit
   `extras/ci/get-contrib-sha.sh android-arm64` names at it must have a
   `vlc-contrib-aarch64-linux-android-<sha>.tar.zst` under
   `https://artifacts.videolan.org/vlc/android-arm64/` (and likewise for the other ABIs).
   Building contribs from source takes hours per ABI.
2. Set `VLC_COMMIT` and `VERSION` in `versions.env`.
3. `android/build.sh arm64` — the quickest way to find out whether the patches still apply.
   A patch that upstream has taken is deleted here; one that conflicts is fixed in
   `work/libvlcjni/vlc` and exported again (see below). Then `android/test.sh`.
4. `linux/build.sh`, `linux/test.sh`, kobapp's desktop tests against it, and a device try of the Android build.
5. `android/build.sh && android/publish.sh`, `linux/publish.sh`, and bump `libvlc-android`
   and `libvlc-linux` in kobapp's `gradle/libs.versions.toml`.

libvlcjni moves by setting `LIBVLCJNI_COMMIT`, which is fetched by its hash. A vlcj release may
need a newer VLC than the one pinned; its natives say which libvlc API it binds.

Every patch here is written to be sent upstream; each one VideoLAN takes is one less to carry.

## Changing VLC

Work in `work/libvlcjni/vlc` (or `work/vlc-linux`, the same VLC), commit, then export with
`git format-patch --thread -o ../../../patches/vlc/` and give each patch a
`Message-Id:` header — libvlcjni's build checks the series is applied by it.

## Licence

LibVLC is LGPL-2.1-or-later, and several of its modules are GPL. The patches here are
under the same terms as the files they change; everything else in this repository is under
the LGPL-2.1 in [LICENSE](LICENSE), as libvlcjni is.
