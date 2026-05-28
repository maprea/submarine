#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>
#include <avr/sleep.h>

// ── Configurable ──────────────────────────────────────────────────────────────
const uint8_t  NUM_FAV              = 5;
const uint8_t  FAV_ROWS             = 5;        // press-count levels (1x..5x)
const uint32_t MULTI_PRESS_MS       = 2000UL;   // max gap between presses in one sequence
// rows = press count (row 0 = single press), columns = FAV1..FAV5
// 0 = not registered → falls back to row 0 for that button
const uint16_t FAV_SONGS[FAV_ROWS][NUM_FAV] = {
    { 1,  5, 10, 15, 20},   // 1x press
    { 2,  6, 11, 16, 21},   // 2x press (edit for your tracks)
    { 0,  0,  0,  0,  0},   // 3x press (0 = fallback to 1x)
    { 0,  0,  0,  0,  0},   // 4x press
    { 0,  0,  0,  0,  0},   // 5x press
};
const uint32_t NEXT_SILENCE         = 2000UL;   // ms gap between songs
const uint32_t INACTIVITY_TIMEOUT   = 300000UL; // ms inactive before sleep
const uint8_t  DEBOUNCE_MS          = 50;
const uint8_t  VOLUME_DEFAULT       = 20;       // DFPlayer volume 0–30
const uint32_t LONG_PRESS_VOL       = 1000UL;   // ms: enter volume mode above this
const uint32_t PREV_RESTART_MS      = 5000UL;   // ms: PREV after this into a song restarts it

// ── Pins ──────────────────────────────────────────────────────────────────────
// DFPlayer: SoftwareSerial — D10 (RX ← DFPlayer TX) / D11 (TX → DFPlayer RX, via voltage divider)
#define PIN_DFPLAYER_RX 10
#define PIN_DFPLAYER_TX 11
#define PIN_PREV      2
#define PIN_PLAYPAUSE 3
#define PIN_NEXT      4
#define PIN_FAV1      5
#define PIN_FAV2      6
#define PIN_FAV3      7
#define PIN_FAV4      8
#define PIN_FAV5      9

const uint8_t BTN_PINS[] = {
    PIN_PREV, PIN_PLAYPAUSE, PIN_NEXT,
    PIN_FAV1, PIN_FAV2, PIN_FAV3, PIN_FAV4, PIN_FAV5
};
const uint8_t NUM_BTNS = sizeof(BTN_PINS);

// ── State ─────────────────────────────────────────────────────────────────────
SoftwareSerial dfSerial(PIN_DFPLAYER_RX, PIN_DFPLAYER_TX);
DFRobotDFPlayerMini dfPlayer;

uint16_t      maxSong            = 9999; // self-calibrates on first out-of-bounds NEXT
uint16_t      currentSong        = 1;
bool          isPlaying          = false;
unsigned long songStartMillis    = 0;
unsigned long pauseStartMillis   = 0;
bool          waitingForNext     = false;
unsigned long songEndedMillis    = 0;

int8_t        currentVolume      = VOLUME_DEFAULT;
int8_t        lastNavDir         = 0; // +1 = forward (NEXT/auto-advance), 0 = other

// Per-button press tracking — 3-state debounce: IDLE → CANDIDATE → CONFIRMED
//   pressStartMillis[i] == 0                          → IDLE
//   pressStartMillis[i] != 0 && !pressConfirmed[i]   → CANDIDATE (settling)
//   pressStartMillis[i] != 0 &&  pressConfirmed[i]   → CONFIRMED (held)
unsigned long pressStartMillis[NUM_BTNS];
unsigned long lastReleaseMillis[NUM_BTNS];
bool          pressConfirmed[NUM_BTNS];
bool          btnLongPress[NUM_BTNS];
uint8_t       volStepCount[NUM_BTNS];

// Per-FAV multi-press tracking: presses within MULTI_PRESS_MS accumulate into a
// sequence; the count selects the song row (count N → row N-1, fallback to row 0).
uint8_t       favPressCount[NUM_FAV];
unsigned long favLastPressMillis[NUM_FAV];

// ── Helpers ───────────────────────────────────────────────────────────────────
uint16_t nextSong() { return currentSong + 1; }
uint16_t prevSong() { return currentSong - 1; }

void playTrack(uint16_t num) {
    currentSong     = num;
    dfPlayer.playMp3Folder(currentSong);
    isPlaying       = true;
    songStartMillis = millis();
    pauseStartMillis = 0;
    waitingForNext  = false;
}

// ── DFPlayer event polling ────────────────────────────────────────────────────
void handleDFPlayer() {
    if (waitingForNext && millis() - songEndedMillis >= NEXT_SILENCE) {
        waitingForNext = false;
        if (currentSong < maxSong) {
            lastNavDir = 1;
            playTrack(nextSong());
        } else {
            pauseStartMillis = millis(); // start inactivity timer for sleep
        }
        return;
    }
    if (dfPlayer.available()) {
        uint8_t type  = dfPlayer.readType();
        uint8_t value = dfPlayer.read();
        if (type == DFPlayerPlayFinished) {
            isPlaying       = false;
            waitingForNext  = true;
            songEndedMillis = millis();
        } else if (type == DFPlayerError &&
                   (value == FileIndexOut || value == FileMismatch)) {
            if (lastNavDir > 0) {
                // NEXT / auto-advance hit a non-existent track — calibrate and restart last valid song
                maxSong     = (currentSong > 1) ? currentSong - 1 : 1;
                currentSong = maxSong;
                lastNavDir  = 0;
                playTrack(currentSong);
            } else {
                lastNavDir = 0;
            }
        }
    }
}

// ── Button handling ───────────────────────────────────────────────────────────
void dispatchShortPress(uint8_t pin) {
    unsigned long now = millis();
    if (pin == PIN_PREV) {
        lastNavDir = 0;
        if (now - songStartMillis >= PREV_RESTART_MS) {
            playTrack(currentSong);          // past window → restart current song
        } else if (currentSong > 1) {
            playTrack(prevSong());           // within window → previous song
        } else {
            playTrack(currentSong);          // already first song → restart it
        }

    } else if (pin == PIN_PLAYPAUSE) {
        if (isPlaying) {
            dfPlayer.pause();
            isPlaying        = false;
            pauseStartMillis = now;
            waitingForNext   = false;
        } else {
            dfPlayer.start();
            songStartMillis  = now;
            isPlaying        = true;
            pauseStartMillis = 0;
        }

    } else if (pin == PIN_NEXT) {
        if (currentSong < maxSong) { lastNavDir = 1; playTrack(nextSong()); }

    } else {
        uint8_t idx = pin - PIN_FAV1;
        // Accumulate presses within the child-proof window; otherwise start fresh.
        if (now - favLastPressMillis[idx] <= MULTI_PRESS_MS && favPressCount[idx] < 255)
            favPressCount[idx]++;
        else
            favPressCount[idx] = 1;
        favLastPressMillis[idx] = now;

        uint8_t row = favPressCount[idx] - 1;
        if (row >= FAV_ROWS || FAV_SONGS[row][idx] == 0) row = 0; // fallback to primary

        lastNavDir = 0;
        playTrack(FAV_SONGS[row][idx]);
    }
}

void handleButtons() {
    unsigned long now = millis();
    for (uint8_t i = 0; i < NUM_BTNS; i++) {
        bool isDown = (digitalRead(BTN_PINS[i]) == LOW);
        uint8_t pin = BTN_PINS[i];

        if (!isDown) {
            if (pressStartMillis[i] != 0) {
                if (pressConfirmed[i] && !btnLongPress[i]) {
                    dispatchShortPress(pin);
                }
                lastReleaseMillis[i] = now;
                pressStartMillis[i]  = 0;
                pressConfirmed[i]    = false;
                btnLongPress[i]      = false;
                volStepCount[i]      = 0;
            }
            continue;
        }

        // Button is LOW
        if (pressStartMillis[i] == 0) {
            // Falling edge — start candidate if release debounce has cleared
            if (now - lastReleaseMillis[i] >= DEBOUNCE_MS) {
                pressStartMillis[i] = now;
                pressConfirmed[i]   = false;
                btnLongPress[i]     = false;
                volStepCount[i]     = 0;
            }
            continue;
        }

        if (!pressConfirmed[i]) {
            // Waiting for button to settle: confirm once it has been LOW for DEBOUNCE_MS
            if (now - pressStartMillis[i] >= DEBOUNCE_MS) {
                pressConfirmed[i] = true;
            }
            continue;
        }

        // Confirmed hold — apply duration-based behaviour
        unsigned long held = now - pressStartMillis[i];

        if (pin == PIN_PREV || pin == PIN_NEXT) {
            if (held >= LONG_PRESS_VOL) {
                uint8_t stepsExpected = (uint8_t)((held - LONG_PRESS_VOL) / 500UL) + 1;
                while (volStepCount[i] < stepsExpected) {
                    btnLongPress[i] = true;
                    if (pin == PIN_PREV) {
                        if (currentVolume > 0) dfPlayer.volume(--currentVolume);
                    } else {
                        if (currentVolume < 30) dfPlayer.volume(++currentVolume);
                    }
                    volStepCount[i]++;
                }
            }
        }
    }
}

// ── Sleep management ──────────────────────────────────────────────────────────
void wakeISR() {}  // INT1 fires on LOW; body is empty — waking the MCU is enough

void goToSleep() {
    // DFPlayer stays paused (already was before timeout) — calling dfPlayer.sleep()
    // puts it into deep standby that it cannot reliably exit from via serial command,
    // causing the play command after wake to be silently dropped and init to fail after reset.

    TIMSK0 &= ~(1 << TOIE0);                // disable millis ISR — pending tick causes instant spurious wake

    attachInterrupt(digitalPinToInterrupt(PIN_PLAYPAUSE), wakeISR, LOW);

    set_sleep_mode(SLEEP_MODE_PWR_DOWN);
    sleep_enable();
    sei();
    sleep_cpu();                             // MCU sleeps; wakes when play/pause held LOW

    sleep_disable();
    detachInterrupt(digitalPinToInterrupt(PIN_PLAYPAUSE));
    TIMSK0 |= (1 << TOIE0);                 // re-enable millis ISR

    delay(200);
    playTrack(currentSong);

    // Wait for the wake button to be physically released, then fence the debounce
    // window so handleButtons() doesn't dispatch a spurious pause on the same press.
    while (digitalRead(PIN_PLAYPAUSE) == LOW) {}
    lastReleaseMillis[1] = millis();         // index 1 = PIN_PLAYPAUSE in BTN_PINS[]
    pressStartMillis[1]  = 0;
    pressConfirmed[1]    = false;
}

void handleSleep() {
    if (!isPlaying && pauseStartMillis > 0 &&
        millis() - pauseStartMillis >= INACTIVITY_TIMEOUT) {
        goToSleep();
    }
}

// ── Arduino entry points ──────────────────────────────────────────────────────
void setup() {
    delay(500);

    for (uint8_t i = 0; i < NUM_BTNS; i++) {
        pinMode(BTN_PINS[i], INPUT_PULLUP);
        pressStartMillis[i]  = 0;
        lastReleaseMillis[i] = 0;
        pressConfirmed[i]    = false;
        btnLongPress[i]      = false;
        volStepCount[i]      = 0;
    }

    for (uint8_t i = 0; i < NUM_FAV; i++) {
        favPressCount[i]      = 0;
        favLastPressMillis[i] = 0;
    }

    dfSerial.begin(9600);

    bool ok = false;
    for (uint8_t attempt = 0; attempt < 3 && !ok; attempt++) {
        delay(2000);
        ok = dfPlayer.begin(dfSerial);
    }
    if (!ok) {
        // Rapid blink to signal init failure
        pinMode(LED_BUILTIN, OUTPUT);
        while (true) {
            digitalWrite(LED_BUILTIN, HIGH); delay(100);
            digitalWrite(LED_BUILTIN, LOW);  delay(100);
        }
    }

    dfPlayer.volume(VOLUME_DEFAULT);

    playTrack(1);
}

void loop() {
    handleButtons();
    handleDFPlayer();
    handleSleep();
}
