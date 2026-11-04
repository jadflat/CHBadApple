// BAD APPLE!!: the shadow-art video played from the SD card at 60 frames a second, with a piezo tune.
//
// BADAPPLE.DAT (tools/make_dat.py) holds the frames raw: 128x96, 1 bit a pixel, 1536 B = 3 card blocks each.
// A frame is one multi-block read (sd::stream) between gfx_wait() and the flush; each block is unpacked into
// its 32 rows of the framebuffer while the next one arrives. Only the 128x96 band is flushed (12 bpp).
// The clock is millis(): the frame shown is the one the clock says (skipping or repeating, never drifting),
// and the music started at the same moment runs on the same clock.
#include <CHGame.h>
#include <Fat.h>
#include <SdSpi.h>
#include <chgame/Draw.h>
#if __has_include("Music.h")
#include "Music.h"      // BA_SCORE (tools/make_music.py)
#define BA_MUSIC 1
#endif

#define BA_VERSION "0.2"

enum { W = 128, H = 96, TOP = (128 - H) / 2, BPF = 3 };
enum State : uint8_t { NOCARD, TITLE, PLAY, PAUSED, ENDED };
enum Col : uint8_t { C_BLACK, C_WHITE, C_GREY, C_DIM };

alignas(4) static uint8_t blk[2][512];      // stream()'s two landing buffers (also fat::open's scratch)
static uint32_t LUT[256];                   // 8 pixels (1 bit) -> 4 framebuffer bytes (4 bit)
static fat::Run runs[8];
static uint8_t nRuns;
static uint16_t fps;
static uint32_t frames;
static State state;
static uint32_t t0;                          // millis() at video time 0
static uint32_t pausedAt;
static int32_t shown = -1;                   // the frame in the framebuffer
static uint8_t sel;
static bool startPrev, upPrev, downPrev, okPrev;
#if CHGAME_DEBUG
static uint32_t workMax, workSum, workN, skipped;
#endif

#if CHGAME_DEBUG
// `say G` in a script: the card read + unpack time (us) and the frames skipped since the last G.
static const char NL[2] = { 10, 0 };
static bool debugHook(char cmd, const char *) {
    if (cmd != 'G') return false;
    const char *k[5] = { "reads=", " avg_us=", " max_us=", " skipped=", " shown=" };
    uint32_t v[5] = { workN, workN ? workSum / workN : 0, workMax, skipped, (uint32_t)shown };
    for (int i = 0; i < 5; i++) {
        char d[12], *e = d + 11;
        *e = 0;
        uint32_t x = v[i];
        do { *--e = (char)('0' + x % 10); x /= 10; } while (x);
        dbg::print(k[i]);
        dbg::print(e);
    }
    dbg::print(audio::on() ? " piezo=on" : " piezo=OFF");
    dbg::print(audio::musicPlaying() ? " music=playing" : " music=stopped");
    dbg::print(NL);
    workN = workSum = workMax = skipped = 0;
    return true;
}
#endif

AUDIO_STEPS(ST_TICK) = { AUDIO_STEP(1000, 0, 2) };         // unused: audio::begin() only starts the piezo with a table
static const audio::Effect FX[] = { AUDIO_EFFECT(ST_TICK, 0) };

static void buildLut() {
    for (int b = 0; b < 256; b++) {
        uint32_t v = 0;
        for (int k = 0; k < 8; k++)                          // bit 7 is x = 0: the low nibble of byte 0
            if (b & (0x80 >> k)) v |= (uint32_t)C_WHITE << (4 * k);
        LUT[b] = v;
    }
}

// ---- the card
static uint8_t why;                          // the no-card screen's reason: 0 no file, 1 wrong data
static bool openCard() {
    why = 0;
    nRuns = fat::open("BADAPPLEDAT", runs, 8, blk[0]);
    if (!nRuns || !fat::read(runs, nRuns, 0, blk[0])) return false;
    why = 1;
    const uint8_t *h = blk[0];
    if (memcmp(h, "BADAPPLE", 8) || (h[8] | h[9] << 8) != 1) return false;
    fps = h[10] | h[11] << 8;
    memcpy(&frames, h + 12, 4);
    if ((h[16] | h[17] << 8) != W || (h[18] | h[19] << 8) != H || (h[20] | h[21] << 8) != BPF) return false;
    return fps && frames;
}

static uint32_t *dst;
static void unpack(const uint8_t *b, void *) {               // 512 B = 32 rows, while the next block arrives
    uint32_t *d = dst;
    for (int i = 0; i < 512; i += 4) {
        d[0] = LUT[b[i]]; d[1] = LUT[b[i + 1]]; d[2] = LUT[b[i + 2]]; d[3] = LUT[b[i + 3]];
        d += 4;
    }
    dst = d;
}

// Frame f into the band: one CMD18 (two if the frame crosses a FAT run).
static bool readFrame(uint32_t f) {
    uint32_t k = 1 + f * BPF, n = BPF;
    dst = (uint32_t *)(gfx_fb + TOP * GFX_FB_STRIDE);
    for (uint8_t i = 0; i < nRuns && n; i++) {
        if (k >= runs[i].blocks) { k -= runs[i].blocks; continue; }
        uint32_t m = runs[i].blocks - k;
        if (m > n) m = n;
        if (!sd::stream(runs[i].lba + k, m, blk[0], blk[1], unpack, nullptr)) return false;
        n -= m;
        k = 0;
    }
    return n == 0;
}

// ---- screens
static void centre(int y, const char *s, uint8_t c) { text35(64 - text35Width(s) / 2, y, s, c); }

static void drawTitle() {
    memset(gfx_fb, 0, GFX_FB_BYTES);
    text35x2(64 - text35Width("BAD APPLE!!"), 30, "BAD APPLE!!", C_WHITE);
    centre(52, "THE SHADOW-ART PV", C_GREY);
    centre(76, "PRESS A TO PLAY", C_WHITE);
    centre(100, "START: PAUSE", C_DIM);
    centre(108, "HOLD START 3 S: MENU", C_DIM);
    centre(120, "V" BA_VERSION, C_DIM);
}

static void drawNoCard() {
    memset(gfx_fb, 0, GFX_FB_BYTES);
    centre(44, "INSERT THE SD CARD", C_WHITE);
    centre(54, "WITH BADAPPLE.DAT", C_WHITE);
    centre(64, "IN ITS ROOT FOLDER", C_WHITE);
    if (why) centre(100, "(THE FILE IS NOT A V1 DAT)", C_GREY);
    centre(84, "HOLD START 3 S: MENU", C_DIM);
}

static const char *const MENU[3] = { "RESUME", "RESTART", "TITLE" };
static void drawPause() {
    gfx_fillRect(24, 36, 80, 56, C_BLACK);
    gfx_rect(24, 36, 80, 56, C_WHITE);
    centre(42, "PAUSED", C_WHITE);
    for (int k = 0; k < 3; k++) {
        text35(46, 56 + k * 10, MENU[k], k == sel ? C_WHITE : C_DIM);
        if (k == sel) text35(38, 56 + k * 10, ">", C_WHITE);
    }
}

// ---- playback
static void startPlay() {
    memset(gfx_fb, 0, GFX_FB_BYTES);
    shown = -1;
    state = PLAY;
    t0 = millis();
#ifdef BA_MUSIC
    audio::setMusic(audio::LEAD);
    audio::music(BA_SCORE, false);
#endif
}

static void toTitle() {
#ifdef BA_MUSIC
    audio::stopMusic();
#endif
    state = TITLE;
}

void setup() {
    chgame.boot();
#if CHGAME_DEBUG
    dbg::begin("BADAPPLE " BA_VERSION);
    dbg::hook = debugHook;
#endif
    gfx_begin(GFX_DIV2, GFX_12BPP);
    const uint16_t pal[4] = { gfx_rgb(0, 0, 0), gfx_rgb(255, 255, 255), gfx_rgb(170, 170, 170), gfx_rgb(90, 90, 90) };
    gfx_setPalette(pal, 4);
    buildLut();
    audio::begin(FX, 1);                                     // (a table is needed: with none, begin() leaves the piezo off)
    chgame.setFrameRate(60);
    state = openCard() ? TITLE : NOCARD;
}

#ifdef CHSIM
void sim_sync();
void sim_advance(uint32_t us);
void sim_waitInput();
#endif

static uint8_t retry;
void loop() {
    bool st = chgame.pressed(START_BUTTON), up = chgame.pressed(UP_BUTTON), down = chgame.pressed(DOWN_BUTTON);
    bool ok = chgame.pressed(A_BUTTON) || chgame.pressed(B_BUTTON);
    bool stP = st && !startPrev, okP = ok && !okPrev;
    if (state == PLAY && stP) {
        state = PAUSED; sel = 0; pausedAt = millis();
#ifdef BA_MUSIC
        audio::setMusic(audio::MUSIC_OFF);
#endif
    } else if (state == PAUSED) {
        if (up && !upPrev && sel > 0) sel--;
        if (down && !downPrev && sel < 2) sel++;
        if (stP || (okP && sel == 0)) {                          // resume: the clock skips the pause
            t0 += millis() - pausedAt;
            state = PLAY;
            shown = -1;
            memset(gfx_fb, 0, GFX_FB_BYTES);                    // (the box went outside the band)
#ifdef BA_MUSIC
            audio::setMusic(audio::LEAD);
#endif
        } else if (okP && sel == 1) startPlay();
        else if (okP && sel == 2) toTitle();
    } else if ((state == TITLE || state == ENDED) && okP) startPlay();
    startPrev = st; upPrev = up; downPrev = down; okPrev = ok;

    // The frame the clock asks for (before the bus is ours, so the read starts at once).
    int32_t want = -1;
    if (state == PLAY) {
        want = (int32_t)((uint64_t)(millis() - t0) * fps / 1000);
        if ((uint32_t)want >= frames) { toTitle(); state = ENDED; want = -1; }
    }

    dbg::markRenderStart();
    gfx_wait();
    bool band = false;
    if (state == NOCARD) {
        if (++retry >= 60) {                                     // once a second
            retry = 0;
            if (openCard()) state = TITLE;
        }
        drawNoCard();
    } else if (state == PLAY) {
        band = true;
        if (want != shown) {
#if CHGAME_DEBUG
            uint32_t w0 = micros();
            if (shown >= 0 && want > shown + 1) skipped += want - shown - 1;
#endif
            if (!readFrame(want) && !(openCard() && readFrame(want))) {
                state = NOCARD;
#ifdef BA_MUSIC
                audio::stopMusic();
#endif
                drawNoCard();
                band = false;
            } else shown = want;
#if CHGAME_DEBUG
            uint32_t w = micros() - w0;
            if (w > workMax) workMax = w;
            workSum += w; workN++;
#endif
        }
    } else if (state == PAUSED) {
        drawPause();
    } else {
        drawTitle();
        if (state == ENDED) centre(8, "THE END", C_GREY);
    }
    dbg::markRenderEnd();
    if (band) gfx_flushRectAsync(0, TOP, W, H);
    else gfx_flushAsync();
#ifdef CHSIM
    uint8_t idle = 0;
    for (dbg::poll(); !chgame.nextFrame(); dbg::poll()) {
        sim_sync();
        sim_advance(1000);
        if (++idle > 2) { sim_waitInput(); idle = 0; }
    }
#else
    do { dbg::poll(); } while (!chgame.nextFrame());
#endif
    chgame.pollButtons();
    audio::update();
    dbg::markUpdateStart();
    static uint32_t startDown;
    if (!chgame.pressed(START_BUTTON)) startDown = 0;
    else if (!startDown) startDown = millis() | 1;
    else if (millis() - startDown >= 3000) chgame.exitToMenu();
}
