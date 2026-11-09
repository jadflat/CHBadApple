// BAD APPLE!!: the shadow-art video played from the SD card at 60 frames a second, with a piezo tune.
//
// BADAPPLE.DAT (tools/make_dat.py) holds the frames raw: 128x96, 1 bit a pixel, 1536 B = 3 card blocks each
// (header version 1), or 2 bits a pixel (4 greys), 3072 B = 6 blocks each (version 2, --gray).
// A frame is one multi-block read (sd::stream) between gfx_wait() and the flush; each block is unpacked into
// its rows of the framebuffer while the next one arrives. Only the 128x96 band is flushed (12 bpp).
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

#define BA_VERSION "0.5.1"

enum { W = 128, H = 96, TOP = (128 - H) / 2 };
enum State : uint8_t { NOCARD, TITLE, PLAY, PAUSED, ENDED };
enum Col : uint8_t { C_BLACK, C_WHITE, C_GREY, C_DIM };

alignas(4) static uint8_t blk[2][512];      // stream()'s two landing buffers (also fat::open's scratch)
static uint32_t LUT[256];                   // 8 pixels (1 bit) -> 4 framebuffer bytes, or 4 (2 bit) -> 2
static uint8_t bpf;                          // card blocks a frame: 3 (1 bit) or 6 (2 bit)
static fat::Run runs[8];
static uint8_t nRuns;
static uint16_t fps;
static uint32_t frames;
static State state;
static uint32_t t0;                          // millis() at video time 0
static uint32_t pausedAt;
static int32_t shown = -1;                   // the frame in the framebuffer
static uint8_t sel;
static bool musicOn = true;                  // the pause menu's MUSIC ON/OFF (kept until power-off)
static bool startPrev, upPrev, downPrev, okPrev, leftPrev, rightPrev;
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

static void buildLut(bool gray) {
    static const uint8_t LEVEL[4] = { C_BLACK, C_DIM, C_GREY, C_WHITE };
    for (int b = 0; b < 256; b++) {
        uint32_t v = 0;
        if (gray)
            for (int k = 0; k < 4; k++)                      // bits 7-6 are x = 0: the low nibble of byte 0
                v |= (uint32_t)LEVEL[(b >> (6 - 2 * k)) & 3] << (4 * k);
        else
            for (int k = 0; k < 8; k++)                      // bit 7 is x = 0: the low nibble of byte 0
                if (b & (0x80 >> k)) v |= (uint32_t)C_WHITE << (4 * k);
        LUT[b] = v;
    }
}

// ---- the card
static uint8_t why;                          // the no-card screen's reason: 0 no file, 1 wrong data
// The videos the title lets you pick (LEFT / RIGHT): any of these in the card's root that is a good DAT.
#define NVID 2                               // only the videos that exist: the CHGame Player asks for every DAT name it finds
static const char *const FILES[NVID] = { "BADAPPLEDAT", "BADAPPL1DAT" };
static const char *const NAMES[NVID] = { "BADAPPLE.DAT", "BADAPPL1.DAT" };
static uint8_t cur;                          // the video in use (index into FILES)
static uint8_t nGood;                        // how many of FILES are good DATs (the title shows the picker if > 1)
static bool openCard(uint8_t i) {
    why = 0;
    nRuns = fat::open(FILES[i], runs, 8, blk[0]);
    if (!nRuns || !fat::read(runs, nRuns, 0, blk[0])) return false;
    why = 1;
    const uint8_t *h = blk[0];
    uint16_t ver = h[8] | h[9] << 8;
    if (memcmp(h, "BADAPPLE", 8) || ver < 1 || ver > 2) return false;
    fps = h[10] | h[11] << 8;
    memcpy(&frames, h + 12, 4);
    bpf = (uint8_t)(3 * ver);
    if ((h[16] | h[17] << 8) != W || (h[18] | h[19] << 8) != H || (h[20] | h[21] << 8) != bpf) return false;
    buildLut(ver == 2);
    return fps && frames;
}
// Count the good DATs and open the current one (or the first good one if it is gone).
static bool openCurrent() {
    nGood = 0;
    int8_t first = -1;
    for (uint8_t i = 0; i < NVID; i++)
        if (openCard(i)) { nGood++; if (first < 0) first = i; }
    if (first < 0) { openCard(cur); return false; }          // (leaves why for the no-card screen)
    if (!openCard(cur)) cur = first, openCard(cur);
    return true;
}
// LEFT / RIGHT on the title: the next good DAT in that direction.
static void pickVideo(int d) {
    uint8_t keep = cur;
    for (uint8_t n = 1; n < NVID; n++) {
        uint8_t j = (uint8_t)((cur + (d > 0 ? n : NVID - n)) % NVID);
        if (openCard(j)) { cur = j; return; }
    }
    openCard(keep);
}

static uint32_t *dst;
static void unpack2(const uint8_t *b, void *) {              // 2 bit: 512 B = 16 rows
    uint32_t *d = dst;
    for (int i = 0; i < 512; i += 4) {
        d[0] = LUT[b[i]] | LUT[b[i + 1]] << 16; d[1] = LUT[b[i + 2]] | LUT[b[i + 3]] << 16;
        d += 2;
    }
    dst = d;
}
static void unpack(const uint8_t *b, void *) {               // 1 bit: 512 B = 32 rows, while the next block arrives
    uint32_t *d = dst;
    for (int i = 0; i < 512; i += 4) {
        d[0] = LUT[b[i]]; d[1] = LUT[b[i + 1]]; d[2] = LUT[b[i + 2]]; d[3] = LUT[b[i + 3]];
        d += 4;
    }
    dst = d;
}

// Frame f into the band: one CMD18 (two if the frame crosses a FAT run).
static bool readFrame(uint32_t f) {
    uint32_t k = 1 + f * bpf, n = bpf;
    dst = (uint32_t *)(gfx_fb + TOP * GFX_FB_STRIDE);
    for (uint8_t i = 0; i < nRuns && n; i++) {
        if (k >= runs[i].blocks) { k -= runs[i].blocks; continue; }
        uint32_t m = runs[i].blocks - k;
        if (m > n) m = n;
        if (!sd::stream(runs[i].lba + k, m, blk[0], blk[1], bpf == 6 ? unpack2 : unpack, nullptr)) return false;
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
    {
        char buf[24];
        const char *n = NAMES[cur];
        int k = 0;
        if (nGood > 1) buf[k++] = '<', buf[k++] = ' ';
        while (*n) buf[k++] = *n++;
        const char *g = bpf == 6 ? " 4G" : " 1B";
        while (*g) buf[k++] = *g++;
        if (nGood > 1) buf[k++] = ' ', buf[k++] = '>';
        buf[k] = 0;
        centre(88, buf, C_GREY);
    }
    centre(104, "START: PAUSE", C_DIM);
    centre(112, "HOLD START 3 S: MENU", C_DIM);
    centre(120, "V" BA_VERSION, C_DIM);
}

static void drawNoCard() {
    memset(gfx_fb, 0, GFX_FB_BYTES);
    centre(44, "INSERT THE SD CARD", C_WHITE);
    centre(54, "WITH BADAPPLE.DAT", C_WHITE);
    centre(64, "IN ITS ROOT FOLDER", C_WHITE);
    if (why) centre(94, "(NOT A V1 OR V2 DAT)", C_GREY);
    centre(84, "HOLD START 3 S: MENU", C_DIM);
}

static const char *const MENU[4] = { "RESUME", "RESTART", "TITLE", "MUSIC: ON" };
static void drawPause() {
    gfx_fillRect(24, 32, 80, 66, C_BLACK);
    gfx_rect(24, 32, 80, 66, C_WHITE);
    centre(38, "PAUSED", C_WHITE);
    for (int k = 0; k < 4; k++) {
        const char *s = k == 3 && !musicOn ? "MUSIC: OFF" : MENU[k];
        text35(40, 52 + k * 10, s, k == sel ? C_WHITE : C_DIM);
        if (k == sel) text35(32, 52 + k * 10, ">", C_WHITE);
    }
}

// ---- the tune on the video clock
// The score only moves while it sounds (MUSIC_OFF holds it), so a pause holds it with the video. Music turned off
// and the video played on: when it comes back, the score restarts at its first event at or after the video's time.
#ifdef BA_MUSIC
static bool tuneHeld;                        // the score is held in step with the video (a pause, not MUSIC OFF)
static const uint8_t *seekAt;                // the event to start the score at, at video time seekMs
static uint32_t seekMs;
static void seekTune(uint32_t ms) {
    const uint8_t *p = BA_SCORE;
    uint32_t t = 0;
    for (;;) {
        uint8_t b = *p;
        if (b < 0x80) {
            uint32_t w = (uint32_t)(b << 8 | p[1]);
            if (t + w > ms) break;
            t += w; p += 2;
        } else if ((b & 0xF0) == 0x90) p += 2;
        else if ((b & 0xF0) == 0x80) p += 1;
        else { seekAt = nullptr; return; }           // past the end: nothing left to play
    }
    while (p[0] < 0x80 && t < ms) { t += (uint32_t)(p[0] << 8 | p[1]); p += 2; }   // to the next event
    seekAt = p; seekMs = t;
}
static void tuneOn() {
    if (tuneHeld) { audio::setMusic(audio::LEAD); return; }
    audio::setMusic(audio::MUSIC_OFF);
    seekTune(millis() - t0);
}
// Every frame: start the sought score within half a frame of its time.
static void tuneDue() {
    if (seekAt && millis() - t0 + 8 >= seekMs) {
        audio::music(seekAt, false);
        audio::setMusic(audio::LEAD);
        seekAt = nullptr;
        tuneHeld = true;
    }
}
#endif

// ---- playback
// The clock and the tune start after frame 0 is on the screen (see loop): a slow first read after the file was
// written (the card's own housekeeping, once measured at 33 ms) delays the start instead of skipping a frame.
static bool priming;
static bool clr;                             // clear the framebuffer once the previous flush is done
static bool wipe;                            // the first video frame goes out whole: it clears the title / THE END text outside the band
static void startPlay() {
    shown = -1;
    state = PLAY;
    priming = true;
    wipe = true;
#ifdef BA_MUSIC
    audio::stopMusic();
    seekAt = nullptr;
#endif
}
static void clockStart() {
    priming = false;
    t0 = millis();
#ifdef BA_MUSIC
    tuneHeld = musicOn;
    if (musicOn) {
        audio::setMusic(audio::LEAD);
        audio::music(BA_SCORE, false);
    }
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
    const uint16_t pal[4] = { gfx_rgb(0, 0, 0), gfx_rgb(255, 255, 255), gfx_rgb(170, 170, 170), gfx_rgb(85, 85, 85) };
    gfx_setPalette(pal, 4);
    audio::begin(FX, 1);                                     // (a table is needed: with none, begin() leaves the piezo off)
    chgame.setFrameRate(60);
    state = openCurrent() ? TITLE : NOCARD;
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
        if (down && !downPrev && sel < 3) sel++;
        if (stP || (okP && sel == 0)) {                          // resume: the clock skips the pause
            if (!priming) t0 += millis() - pausedAt;
            state = PLAY;
            shown = -1;
            clr = true;                                          // (the box went outside the band: cleared after gfx_wait)
#ifdef BA_MUSIC
            if (musicOn && !priming) tuneOn();
            else tuneHeld = tuneHeld && musicOn;                 // off: the video runs on without the score
#endif
        } else if (okP && sel == 3) musicOn = !musicOn;
        else if (okP && sel == 1) startPlay();
        else if (okP && sel == 2) toTitle();
    } else if ((state == TITLE || state == ENDED) && okP) startPlay();
    else if ((state == TITLE || state == ENDED) && nGood > 1) {
        bool l = chgame.pressed(LEFT_BUTTON), r = chgame.pressed(RIGHT_BUTTON);
        if (r && !rightPrev) pickVideo(1);
        else if (l && !leftPrev) pickVideo(-1);
    }
    leftPrev = chgame.pressed(LEFT_BUTTON); rightPrev = chgame.pressed(RIGHT_BUTTON);
    startPrev = st; upPrev = up; downPrev = down; okPrev = ok;

    // The frame the clock asks for (before the bus is ours, so the read starts at once).
    int32_t want = -1;
    if (state == PLAY && priming) want = 0;
    else if (state == PLAY) {
#ifdef BA_MUSIC
        tuneDue();
#endif
        want = (int32_t)((uint64_t)(millis() - t0) * fps / 1000);
        if ((uint32_t)want >= frames) { toTitle(); state = ENDED; want = -1; }
    }

    dbg::markRenderStart();
    gfx_wait();
    bool band = false;
    if (state == NOCARD) {
        if (++retry >= 60) {                                     // once a second
            retry = 0;
            if (openCurrent()) state = TITLE;
        }
        drawNoCard();
    } else if (state == PLAY) {
        band = true;
        if (clr || wipe) { memset(gfx_fb, 0, GFX_FB_BYTES); clr = false; }
        if (want != shown) {
#if CHGAME_DEBUG
            uint32_t w0 = micros();
            if (shown >= 0 && want > shown + 1) skipped += want - shown - 1;
#endif
            if (!readFrame(want) && !(openCard(cur) && readFrame(want))) {
                state = NOCARD;
#ifdef BA_MUSIC
                audio::stopMusic();
#endif
                drawNoCard();
                band = false;
            } else {
                shown = want;
                if (wipe) { wipe = false; band = false; }
                if (priming) clockStart();
            }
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
