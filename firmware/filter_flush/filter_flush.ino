#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <esp_task_wdt.h>
#include "secrets.h"   // git-ignored — copy from secrets.example.h

// ── WiFi credentials ─────────────────────────────────────────────────────────
const char* WIFI_SSID     = SECRET_WIFI_SSID;
const char* WIFI_PASSWORD = SECRET_WIFI_PASSWORD;

// ── Central server ────────────────────────────────────────────────────────────
// This board is Unit E. It reports every REPORT_MS and the reply carries the
// flush cycles chosen on the web page. Key = 'filter-flush' in device_keys.php.
const char* SERVER_URL    = "http://paradisepond.tech/irrigation";
const char* API_KEY       = SECRET_API_KEY;
#define UNIT_ID           5
#define REPORT_MS         2000UL   // also how fast Start/Stop on the web page takes effect
#define HTTP_TIMEOUT_MS   2000     // a check-in normally takes 0.1–0.2 s

// ── Hardware pin assignments ──────────────────────────────────────────────────
#define LED_BUILTIN_PIN   2
#define NUM_FILTERS       2
// Filter 1 = "Pondwater Pre-filter"   → Relay 1 (GPIO 26), NO → valve 1 yellow
// Filter 2 = "Pondwater Pre-filter-2" → Relay 2 (GPIO 27), NO → valve 2 yellow
const uint8_t RELAY_PIN[NUM_FILTERS] = {26, 27};

// Relay module inputs are active LOW
#define RELAY_ON          LOW
#define RELAY_OFF         HIGH

// ── Flush limits ──────────────────────────────────────────────────────────────
#define DEFAULT_FLUSH_SEC 30
#define MAX_FLUSH_SEC     300   // manual /flush cap

// The ball valve takes ~7 s to swing open after the relay clicks (timed
// 2026-10-29). The relay stays on this much longer than the flush period, so the
// flush period is the time the valve is fully open. Raise it if the valve is slower.
#define VALVE_OPEN_TRAVEL_MS 8000

// Automatic cycle — both web page lists run 10–120 in steps of 10
#define CYCLE_MIN         10
#define CYCLE_MAX         120

// Filter valves count as "moving" (drawing motor current) this long after switching.
// The other pre-filter also waits this long after a close, so it must cover the
// full closing swing (~7 s) with a few seconds' margin.
#define FILTER_TRAVEL_MS  10000

// ── Pond Drain ────────────────────────────────────────────────────────────────
// BOKYWOX/Tonhe A150 2" valve, CR2-01 = 2-wire reverse polarity: red + / black −
// closes, black + / red − opens; it stops itself at each end. No position sensor,
// so partial positions are timed from DRAIN_OPEN_MS / DRAIN_CLOSE_MS.
//   Relay 3 (GPIO 25): COM → red,   NC → +12V, NO → GND
//   Relay 4 (GPIO 33): COM → black, NC → GND,  NO → +12V
//   both off = CLOSE (also the power-off / crash state), both on = OPEN,
//   relay 3 only = HOLD (both wires to GND, motor stopped)
#define DRAIN_RD_PIN      25
#define DRAIN_BK_PIN      33
#define DRAIN_OPEN_MS     9000    // full closed→open time, measured 2026-11-05
#define DRAIN_CLOSE_MS    6700    // open→closed; stopwatch said 8 s, but 100→50% overshot to ~40%
#define DRAIN_END_MARGIN_MS 2000  // extra drive at 0%/100% so it always reaches the end stop
#define DRAIN_INDEX       2       // device number 3 in events (filters are 0 and 1)

// ── Pond Fill ─────────────────────────────────────────────────────────────────
// Same A150 valve as the Pond Drain, but normally OPEN: it lets the drained water
// on to the tanks. Pond Fill mode (1–24 h from the web page) opens the drain fully,
// then closes this valve, so the water goes to the pond instead. When the time is
// up — or a Pond Drain button is pressed — this valve opens first, then the drain
// goes back to its last setting under the tank sensors.
// Wired like the drain with the colours swapped, so relays off = OPEN:
//   Relay 5 (GPIO 32): COM → black, NC → +12V, NO → GND
//   Relay 6 (GPIO 13): COM → red,   NC → GND,  NO → +12V
//   both off = OPEN (also the power-off / crash state), both on = CLOSE
#define FILL_A_PIN        32
#define FILL_B_PIN        13
#define FILL_TRAVEL_MS    13000   // measured 9 s open / 8 s close (2026-11-06) + margin to reach the end stop
#define FILL_INDEX        3       // device number 4 in events
#define FILL_MAX_HOURS    24

// ── Storage Tank Drain ────────────────────────────────────────────────────────
// U.S. Solid USS-MSV00213, 1" 3-wire — wired like the filter valves: blue → GND,
// red → +12V (constant, via F6), yellow → relay 7 NO. Relay off = CLOSED, which is
// also the crash / restart state. "Drain Tank" (10–120 min from the web page) opens
// the Pond Drain fully and closes Pond Fill, so no spring water reaches the tank, then
// opens this valve. When the time is up, Stop is pressed or a Pond Drain button is
// pressed, this valve closes first, then Pond Fill opens and the drain goes back.
#define TANK_DRAIN_PIN    21      // GPIOs 22 and 23 on this board are damaged (23 can't pull LOW, 22 can't drive HIGH)
#define TANK_DRAIN_TRAVEL_MS 15000 // counts as moving this long after switching (measured 12.5 s full swing)
#define TANK_DRAIN_INDEX  4       // device number 5 in events
#define TANK_DRAIN_MIN_MIN 10
#define TANK_DRAIN_MAX_MIN 120

// ── Tank level sensors ────────────────────────────────────────────────────────
// Two XKC-Y25 non-contact sensors on the tank the drain fills (the controller's own
// two sensors run the irrigation pump). Top sensor wet → drain closes; once the water
// drops below the second sensor, the drain goes back to the last web-page setting.
// Ignored while Pond Fill or Storage Tank Drain runs (no water reaches the tank then).
// Each sensor: brown → 5V, blue → GND, black (mode) set so yellow is HIGH when DRY,
// yellow → 10k → GPIO, with 15k from GPIO to GND (5 V → 3.0 V).
// A broken wire or dead sensor reads LOW = wet, so it can only keep the drain closed.
#define TANK_SENSORS      0       // 0 = sensors not wired, ignore them
#define TANK_TOP_PIN      34      // input-only pins — the 15k resistor is the pull-down
#define TANK_REFILL_PIN   35
#define TANK_DEBOUNCE_MS  5000    // a reading must hold this long (ripples, splashing)
// Two more of the same sensors below the refill one, wired the same way. They're only
// shown on the web page: no valve depends on them. A broken wire reads wet here too,
// so a dead "tank empty" sensor shows water — don't use it alone to protect a pump.
#define TANK_LOW_SENSORS  0       // 1 = low level + tank empty sensors wired (needs TANK_SENSORS 1)
#define TANK_LOW_PIN      36      // labelled VP or SP; input-only, same dividers
#define TANK_EMPTY_PIN    39      // labelled VN or SN; input-only, same dividers
#if TANK_LOW_SENSORS && !TANK_SENSORS
#error "TANK_LOW_SENSORS needs TANK_SENSORS 1"
#endif

// ── Global state ──────────────────────────────────────────────────────────────
// Why a valve moved (REASON_NAME below must match)
enum Reason : uint8_t { REASON_CYCLE, REASON_STOP, REASON_MANUAL, REASON_WEB, REASON_RESTART,
                       REASON_TANK_FULL, REASON_TANK_LOW, REASON_FILL, REASON_FILL_DONE,
                       REASON_TANK_DRAIN, REASON_TANK_DRAIN_DONE };

WebServer       server(80);
Preferences     prefs;

struct Filter {
    bool          valveOpen;
    unsigned long flushEndMs;
    unsigned long lastFlushMs;    // 0 = no flush since boot
    bool          cycleEnabled;
    uint16_t      flushSec;
    uint16_t      waitMin;
    unsigned long nextFlushMs;    // valid while cycleEnabled and valve closed
    unsigned long lastChangeMs;   // last open/close, for the power-sharing check
};
Filter filters[NUM_FILTERS];

enum DrainDrive : uint8_t { DRIVE_CLOSE, DRIVE_OPEN, DRIVE_HOLD };

struct Drain {
    float         posPct;         // estimated position, 0 = closed
    uint8_t       targetPct;
    bool          moving;
    bool          movePending;    // new target waiting for the filter valves to stop
    float         startPct;
    unsigned long moveStartMs;
    unsigned long moveEndMs;
    uint32_t      appliedSeq;     // last web command applied (kept across reboots)
    uint8_t       pendingReason;
    uint8_t       userPct;        // last web-page setting — where to return after the tank empties
} drain;

struct LevelSensor {
    uint8_t       pin;
    bool          wet;            // debounced
    bool          rawWet;
    unsigned long rawSinceMs;
};
struct Tank {
    LevelSensor   top    = {TANK_TOP_PIN,    false, false, 0};
    LevelSensor   refill = {TANK_REFILL_PIN, false, false, 0};
    LevelSensor   low    = {TANK_LOW_PIN,    false, false, 0};   // display only
    LevelSensor   empty  = {TANK_EMPTY_PIN,  false, false, 0};   // display only
    bool          full   = false;  // drain held closed until the water drops below the refill sensor
} tank;

struct FillValve {
    bool          open = true;    // where it is (or is heading)
    bool          moving;
    unsigned long moveEndMs;
    bool          pending;        // move waiting for the other valves
    bool          pendingOpen;
    Reason        pendingReason;
} fillValve;

struct PondFill {
    bool          active;
    uint8_t       hours;
    unsigned long endMs;
    bool          valveFirst;     // ending: Pond Fill opens before the drain moves
    uint32_t      appliedSeq;     // last web command applied (kept across reboots)
} fill;

struct TankDrain {
    bool          active;
    uint8_t       minutes;
    unsigned long endMs;
    bool          valveOpen;
    unsigned long lastChangeMs;   // 0 = not moved since boot
    uint32_t      appliedSeq;     // last web command applied (kept across reboots)
} tankDrain;

unsigned long   lastReportMs  = 0;

// ── Valve event queue ─────────────────────────────────────────────────────────
// Every open/close is queued and sent with the next report, so flushes shorter
// than the report interval still reach the event log. seq starts at 1 each boot;
// the server uses boot_id + seq to skip events it already stored.
const char* REASON_NAME[] = {"cycle", "stop", "manual", "web", "restart", "tank_full", "tank_low",
                             "fill", "fill_done", "tank_drain", "tank_drain_done"};

struct ValveEvent {
    uint32_t      seq;
    uint8_t       filter;        // 0-based; DRAIN_INDEX = Pond Drain, FILL_INDEX = Pond Fill, TANK_DRAIN_INDEX
    bool          open;
    uint8_t       pct;           // drain target position
    Reason        reason;
    unsigned long atMs;
};
#define EVENT_QUEUE_LEN   32
ValveEvent      eventQueue[EVENT_QUEUE_LEN];
uint8_t         eventCount    = 0;
uint32_t        nextEventSeq  = 1;
uint32_t        bootId        = 0;

void queueEvent(uint8_t f, bool open, Reason reason, uint8_t pct = 0) {
    if (eventCount == EVENT_QUEUE_LEN) {   // full (long WiFi outage) — drop the oldest
        memmove(eventQueue, eventQueue + 1, sizeof(ValveEvent) * (EVENT_QUEUE_LEN - 1));
        eventCount--;
    }
    eventQueue[eventCount++] = {nextEventSeq++, f, open, pct, reason, millis()};
}

void dropSentEvents(uint8_t sent) {
    memmove(eventQueue, eventQueue + sent, sizeof(ValveEvent) * (eventCount - sent));
    eventCount -= sent;
}

// ── Valve control ─────────────────────────────────────────────────────────────
// Valve red has constant +12V; the relay switches +12V onto yellow to open.
// Relay off = closed, which is the fail-safe state.
void setValve(uint8_t f, bool open, Reason reason) {
    Filter& fl = filters[f];
    // Always drive the pin, even if the state looks unchanged, so the relay can
    // never be left on while the sketch thinks the valve is closed
    digitalWrite(RELAY_PIN[f], open ? RELAY_ON : RELAY_OFF);
    if (fl.valveOpen == open) return;
    fl.valveOpen    = open;
    fl.lastChangeMs = millis();
    if (!open) fl.nextFlushMs = millis() + fl.waitMin * 60000UL;   // also covers a manual /close
    queueEvent(f, open, reason);
    Serial.printf("Filter %d valve %s (%s)\n", f + 1, open ? "OPEN" : "CLOSED", REASON_NAME[reason]);
}

// Only one pre-filter flushes at a time: a flush that comes due while the other
// valve is open or still swinging shut waits until that one is fully closed.
bool otherFilterBusy(uint8_t f) {
    for (uint8_t o = 0; o < NUM_FILTERS; o++) {
        if (o == f) continue;
        if (filters[o].valveOpen) return true;
        if (filters[o].lastChangeMs && millis() - filters[o].lastChangeMs < FILTER_TRAVEL_MS) return true;
    }
    return false;
}

void startFlush(uint8_t f, uint32_t seconds, Reason reason) {
    setValve(f, true, reason);
    filters[f].flushEndMs  = millis() + seconds * 1000UL + VALVE_OPEN_TRAVEL_MS;
    filters[f].lastFlushMs = millis();
}

// ── Power sharing ─────────────────────────────────────────────────────────────
// The 12V 3A supply can't comfortably run a 2" valve motor (~1A) together with
// both filter motors, so the Pond Drain and Pond Fill never start while a filter
// valve or the Storage Tank Drain is moving, never move together, and a flush never
// starts while any of them is moving. (Closing a filter valve or the tank drain is
// never delayed.)
bool tankDrainMoving() {
    return tankDrain.lastChangeMs && millis() - tankDrain.lastChangeMs < TANK_DRAIN_TRAVEL_MS;
}

bool pondValveMoving() { return drain.moving || fillValve.moving || tankDrainMoving(); }

bool filterMoving() {
    for (uint8_t f = 0; f < NUM_FILTERS; f++) {
        if (filters[f].lastChangeMs && millis() - filters[f].lastChangeMs < FILTER_TRAVEL_MS) return true;
    }
    return false;
}

// ── Pond Drain control ────────────────────────────────────────────────────────
void setDrainDrive(DrainDrive d) {
    digitalWrite(DRAIN_RD_PIN, d == DRIVE_CLOSE ? RELAY_OFF : RELAY_ON);
    digitalWrite(DRAIN_BK_PIN, d == DRIVE_OPEN  ? RELAY_ON  : RELAY_OFF);
}

// Resting drive for a position: the end stops hold 0% and 100%, HOLD keeps a partial
DrainDrive restingDrive(uint8_t pct) {
    return pct == 0 ? DRIVE_CLOSE : pct == 100 ? DRIVE_OPEN : DRIVE_HOLD;
}

void saveDrain() {
    prefs.begin("drain", false);
    prefs.putUChar("pos", (uint8_t)(drain.posPct + 0.5f));
    prefs.putULong("seq", drain.appliedSeq);
    prefs.end();
}

// The A150 closes a little faster than it opens
unsigned long drainTravelMs(bool opening) { return opening ? DRAIN_OPEN_MS : DRAIN_CLOSE_MS; }

void startDrainMove() {
    drain.movePending = false;
    float delta = drain.targetPct - drain.posPct;

    if (fabsf(delta) < 0.5f && drain.targetPct != 0 && drain.targetPct != 100) {
        setDrainDrive(restingDrive(drain.targetPct));
        return;
    }

    bool opening = drain.targetPct > drain.posPct;
    unsigned long ms = (unsigned long)(fabsf(delta) / 100.0f * drainTravelMs(opening));
    if (drain.targetPct == 0 || drain.targetPct == 100) ms += DRAIN_END_MARGIN_MS;

    setDrainDrive(opening ? DRIVE_OPEN : DRIVE_CLOSE);
    drain.moving      = true;
    drain.startPct    = drain.posPct;
    drain.moveStartMs = millis();
    drain.moveEndMs   = millis() + ms;
    queueEvent(DRAIN_INDEX, drain.targetPct > 0 && opening, (Reason)drain.pendingReason, drain.targetPct);
    Serial.printf("Drain %s to %d%% (%lu ms)\n", opening ? "opening" : "closing", drain.targetPct, ms);
}

// New target from the web page (or a restart). Starts once no filter valve is moving.
void setDrainTarget(uint8_t pct, Reason reason) {
    if (drain.moving) {                       // stop where it is and re-plan from there
        setDrainDrive(DRIVE_HOLD);
        drain.moving = false;
    }
    drain.targetPct     = pct;
    drain.pendingReason = reason;
    drain.movePending   = true;
}

void runDrain() {
    unsigned long now = millis();

    if (drain.moving) {
        bool opening = drain.targetPct > drain.startPct;
        float done = (float)(now - drain.moveStartMs) / drainTravelMs(opening) * 100.0f;
        drain.posPct = opening
                     ? min(drain.startPct + done, (float)drain.targetPct)
                     : max(drain.startPct - done, (float)drain.targetPct);
        if ((long)(now - drain.moveEndMs) >= 0) {
            drain.moving = false;
            drain.posPct = drain.targetPct;
            setDrainDrive(restingDrive(drain.targetPct));
            saveDrain();
            Serial.printf("Drain at %d%%\n", drain.targetPct);
        }
    }

    // Starting Pond Fill moves the drain first; ending it waits for Pond Fill to open
    if (drain.movePending && !drain.moving && !filterMoving() && !fillValve.moving && !tankDrainMoving()
        && !(fillValve.pending && fill.valveFirst)) {
        startDrainMove();
    }
}

// ── Pond Fill control ─────────────────────────────────────────────────────────
void setFillDrive(bool open) {
    digitalWrite(FILL_A_PIN, open ? RELAY_OFF : RELAY_ON);
    digitalWrite(FILL_B_PIN, open ? RELAY_OFF : RELAY_ON);
}

void saveFill() {
    prefs.begin("fill", false);
    prefs.putBool("open", fillValve.open);
    prefs.putULong("seq", fill.appliedSeq);
    prefs.end();
}

// Ask for the Pond Fill valve to open or close; runFill starts it when it's its turn
void setFillValve(bool open, Reason reason) {
    if (!fillValve.pending && fillValve.open == open) return;
    fillValve.pending       = true;
    fillValve.pendingOpen   = open;
    fillValve.pendingReason = reason;
}

// Pond Fill and Storage Tank Drain both need the drain fully open and Pond Fill
// closed (spring water back into the pond). The tank sensors are ignored meanwhile.
bool pondModeActive() { return fill.active || tankDrain.active; }

void enterPondMode(Reason reason) {
    fill.valveFirst = false;
    if (drain.targetPct != 100 || drain.movePending) setDrainTarget(100, reason);
    setFillValve(false, reason);
}

// Once neither needs it: Pond Fill opens, then the drain goes back to its last web
// setting (closed if the tank is full)
void leavePondMode(Reason reason) {
    if (pondModeActive()) return;
    fill.valveFirst = true;
    setFillValve(true, reason);
    uint8_t back = tank.full && drain.userPct > 0 ? 0 : drain.userPct;
    if (back != drain.targetPct) setDrainTarget(back, reason);
    Serial.printf("Drain back to %d%%\n", back);
}

void startFill(uint8_t hours, Reason reason) {
    fill.active = true;
    fill.hours  = hours;
    fill.endMs  = millis() + hours * 3600000UL;
    enterPondMode(reason);
    Serial.printf("Pond Fill started for %d h\n", hours);
}

void endFill(Reason reason) {
    if (!fill.active) return;
    fill.active = false;
    Serial.println("Pond Fill ended");
    leavePondMode(reason);
}

void runFill() {
    unsigned long now = millis();

    if (fill.active && (long)(now - fill.endMs) >= 0) endFill(REASON_FILL_DONE);

    if (fillValve.moving && (long)(now - fillValve.moveEndMs) >= 0) {
        fillValve.moving = false;
        saveFill();
        Serial.printf("Pond Fill %s\n", fillValve.open ? "open" : "closed");
    }

    if (fillValve.pending && !fillValve.moving && !drain.moving && !filterMoving() && !tankDrainMoving()
        && !(drain.movePending && !fill.valveFirst)) {
        fillValve.pending = false;
        if (fillValve.pendingOpen == fillValve.open) return;
        fillValve.open      = fillValve.pendingOpen;
        fillValve.moving    = true;
        fillValve.moveEndMs = now + FILL_TRAVEL_MS;
        setFillDrive(fillValve.open);
        queueEvent(FILL_INDEX, fillValve.open, fillValve.pendingReason);
        Serial.printf("Pond Fill %s\n", fillValve.open ? "opening" : "closing");
    }
}

// ── Storage Tank Drain control ────────────────────────────────────────────────
void saveTankDrain() {
    prefs.begin("tdrain", false);
    prefs.putBool("open", tankDrain.valveOpen);
    prefs.putULong("seq", tankDrain.appliedSeq);
    prefs.end();
}

// Relay on = +12V on yellow = open. Closing is never delayed.
void setTankDrainValve(bool open, Reason reason) {
    digitalWrite(TANK_DRAIN_PIN, open ? RELAY_ON : RELAY_OFF);
    if (tankDrain.valveOpen == open) return;
    tankDrain.valveOpen    = open;
    tankDrain.lastChangeMs = millis();
    saveTankDrain();
    queueEvent(TANK_DRAIN_INDEX, open, reason);
    Serial.printf("Storage Tank Drain %s\n", open ? "opening" : "closing");
}

// Drain fully open and Pond Fill closed first; runTankDrain then opens the valve
void startTankDrain(uint8_t minutes, Reason reason) {
    tankDrain.active  = true;
    tankDrain.minutes = minutes;
    tankDrain.endMs   = millis() + minutes * 60000UL;
    enterPondMode(reason);
    Serial.printf("Storage Tank Drain started for %d min\n", minutes);
}

// The tank drain closes first, then Pond Fill opens and the drain goes back
void endTankDrain(Reason reason) {
    if (!tankDrain.active) return;
    tankDrain.active = false;
    setTankDrainValve(false, reason);
    Serial.println("Storage Tank Drain ended");
    leavePondMode(reason);
}

void runTankDrain() {
    if (tankDrain.active && (long)(millis() - tankDrain.endMs) >= 0) endTankDrain(REASON_TANK_DRAIN_DONE);

    if (tankDrain.active && !tankDrain.valveOpen && drain.posPct >= 100 && !drain.moving && !drain.movePending
        && !fillValve.open && !fillValve.moving && !fillValve.pending && !filterMoving()) {
        setTankDrainValve(true, REASON_TANK_DRAIN);
    }
}

// New setting from the web page. While the tank is full it's remembered and
// applied once the water drops below the refill sensor.
void webDrainTarget(uint8_t pct) {
    drain.userPct = pct;
    if (pondModeActive()) {     // a Pond Drain button ends Pond Fill and Storage Tank Drain
        endFill(REASON_WEB);
        endTankDrain(REASON_WEB);
        return;
    }
    if (tank.full && pct > 0) {
        Serial.printf("Drain %d%% requested — waiting for the tank to drop\n", pct);
        return;
    }
    setDrainTarget(pct, REASON_WEB);
}

// ── Tank level ────────────────────────────────────────────────────────────────
void readLevel(LevelSensor& s, unsigned long now) {
    bool wet = digitalRead(s.pin) == LOW;    // HIGH = dry
    if (wet != s.rawWet) { s.rawWet = wet; s.rawSinceMs = now; }
    if (s.wet != s.rawWet && now - s.rawSinceMs >= TANK_DEBOUNCE_MS) {
        s.wet = s.rawWet;
        Serial.printf("Tank sensor GPIO %d: %s\n", s.pin, s.wet ? "water" : "dry");
    }
}

// Top wet but refill dry can't happen with working sensors — treat it as full
bool tankFault() { return tank.top.wet && !tank.refill.wet; }

void runTank() {
    if (!TANK_SENSORS) return;
    unsigned long now = millis();
    readLevel(tank.top, now);
    readLevel(tank.refill, now);
    if (TANK_LOW_SENSORS) {
        readLevel(tank.low, now);
        readLevel(tank.empty, now);
    }

    if (!tank.full && tank.top.wet) {
        tank.full = true;
        Serial.println(tankFault() ? "Tank sensor fault — drain held closed" : "Tank full — drain closing");
        if (drain.targetPct > 0 && !pondModeActive()) setDrainTarget(0, REASON_TANK_FULL);
    } else if (tank.full && !tank.top.wet && !tank.refill.wet) {
        tank.full = false;
        Serial.printf("Tank below refill sensor — drain back to %d%%\n", drain.userPct);
        if (drain.userPct > 0 && !pondModeActive()) setDrainTarget(drain.userPct, REASON_TANK_LOW);
    }
}

// ── Automatic flush cycle ─────────────────────────────────────────────────────
bool validCycleValue(int v) {
    return v >= CYCLE_MIN && v <= CYCLE_MAX && v % 10 == 0;
}

void saveCycle(uint8_t f) {
    char key[8];
    prefs.begin("flush", false);
    snprintf(key, sizeof(key), "en%d", f); prefs.putBool(key, filters[f].cycleEnabled);
    snprintf(key, sizeof(key), "fs%d", f); prefs.putUShort(key, filters[f].flushSec);
    snprintf(key, sizeof(key), "wm%d", f); prefs.putUShort(key, filters[f].waitMin);
    prefs.end();
}

void loadCycles() {
    char key[8];
    prefs.begin("flush", true);
    for (uint8_t f = 0; f < NUM_FILTERS; f++) {
        Filter& fl = filters[f];
        snprintf(key, sizeof(key), "en%d", f); fl.cycleEnabled = prefs.getBool(key, false);
        snprintf(key, sizeof(key), "fs%d", f); fl.flushSec     = prefs.getUShort(key, 30);
        snprintf(key, sizeof(key), "wm%d", f); fl.waitMin      = prefs.getUShort(key, 60);
        if (!validCycleValue(fl.flushSec)) fl.flushSec = 30;
        if (!validCycleValue(fl.waitMin))  fl.waitMin  = 60;
    }
    prefs.end();
}

// Apply settings from the server. Starting the cycle flushes right away;
// changing the wait time reschedules the next flush from the last one.
void applyCycle(uint8_t f, bool enabled, int flushSec, int waitMin) {
    Filter& fl = filters[f];
    if (!validCycleValue(flushSec) || !validCycleValue(waitMin)) return;
    if (enabled == fl.cycleEnabled && flushSec == fl.flushSec && waitMin == fl.waitMin) return;

    bool starting = enabled && !fl.cycleEnabled;
    unsigned long lastCloseMs = fl.nextFlushMs - fl.waitMin * 60000UL;
    fl.cycleEnabled = enabled;
    fl.flushSec     = flushSec;
    fl.waitMin      = waitMin;
    saveCycle(f);
    Serial.printf("Filter %d cycle %s: flush %ds every %dmin\n", f + 1, enabled ? "ON" : "OFF", flushSec, waitMin);

    if (!enabled) {
        setValve(f, false, REASON_STOP);
    } else if (starting) {
        fl.nextFlushMs = millis();   // flush now — runCycles starts it once the drain isn't moving
    } else if (!fl.valveOpen) {
        fl.nextFlushMs = lastCloseMs + fl.waitMin * 60000UL;
    }
}

void runCycles() {
    unsigned long now = millis();
    for (uint8_t f = 0; f < NUM_FILTERS; f++) {
        Filter& fl = filters[f];
        if (fl.valveOpen && (long)(now - fl.flushEndMs) >= 0) {
            setValve(f, false, fl.cycleEnabled ? REASON_CYCLE : REASON_MANUAL);
        }
        if (fl.cycleEnabled && !fl.valveOpen && !pondValveMoving() && !otherFilterBusy(f)
            && (long)(now - fl.nextFlushMs) >= 0) {
            startFlush(f, fl.flushSec, REASON_CYCLE);
        }
    }
}

// ── Status ────────────────────────────────────────────────────────────────────
// ── Watchdog ──────────────────────────────────────────────────────────────────
// Restarts the board if loop() stops running for WATCHDOG_SEC, for example stuck in a
// check-in (Unit A, 2026-12-16). A stuck board can't end a run on time; a restart
// puts every valve back to its resting position.
// Normal waits must stay well under it: WiFi at boot takes up to 20 s, and a check-in
// with the internet down can take nearly 30 s.
#define WATCHDOG_SEC      60

void startWatchdog() {
    esp_task_wdt_config_t cfg = {};
    cfg.timeout_ms     = WATCHDOG_SEC * 1000;
    cfg.idle_core_mask = 1 << 0;   // as the Arduino core sets it
    cfg.trigger_panic  = true;     // restart, not just a message
    // The Arduino core normally has it running already, with a shorter time
    if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
    esp_err_t err = esp_task_wdt_add(NULL);   // watch this task: setup() and loop()
    if (err != ESP_OK) Serial.printf("Watchdog did not start: %s\n", esp_err_to_name(err));
}

// Why the board last started, sent with each check-in
const char* restartReason() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON:  return "power";
        case ESP_RST_TASK_WDT:
        case ESP_RST_INT_WDT:
        case ESP_RST_WDT:      return "watchdog";
        case ESP_RST_PANIC:    return "crash";
        case ESP_RST_BROWNOUT: return "low voltage";
        default:               return "other";
    }
}

void fillStatus(JsonDocument& doc) {
    unsigned long now = millis();

    doc["unit_id"] = UNIT_ID;
    doc["restart"] = restartReason();
    JsonArray arr = doc["filters"].to<JsonArray>();
    for (uint8_t f = 0; f < NUM_FILTERS; f++) {
        Filter& fl     = filters[f];
        JsonObject o   = arr.add<JsonObject>();
        long remaining = fl.valveOpen ? (long)(fl.flushEndMs - now) / 1000 : 0;

        o["valve"]             = fl.valveOpen ? "open" : "closed";
        o["flush_remaining_s"] = remaining < 0 ? 0 : remaining;
        if (fl.lastFlushMs) o["last_flush_ago_s"] = (now - fl.lastFlushMs) / 1000;
        else                o["last_flush_ago_s"] = nullptr;
        o["cycle_enabled"]     = fl.cycleEnabled;
        o["flush_sec"]         = fl.flushSec;
        o["wait_min"]          = fl.waitMin;
        if (fl.cycleEnabled && !fl.valveOpen) {
            long next = (long)(fl.nextFlushMs - now) / 1000;
            o["next_flush_in_s"] = next < 0 ? 0 : next;
            o["waiting"]         = next <= 0 && otherFilterBusy(f);
        } else {
            o["next_flush_in_s"] = nullptr;
        }
    }
    JsonObject d = doc["drain"].to<JsonObject>();
    d["position_pct"] = (int)(drain.posPct + 0.5f);
    d["target_pct"]   = drain.targetPct;
    d["moving"]       = drain.moving || drain.movePending;
    d["seq"]          = drain.appliedSeq;
    d["user_pct"]     = drain.userPct;
    if (TANK_SENSORS) {
        JsonObject t = d["tank"].to<JsonObject>();
        t["top_wet"]    = tank.top.wet;
        t["refill_wet"] = tank.refill.wet;
        if (TANK_LOW_SENSORS) {
            t["low_wet"]   = tank.low.wet;
            t["empty_wet"] = tank.empty.wet;
        }
        t["full"]       = tank.full;
        t["fault"]      = tankFault();
    }

    JsonObject p = doc["fill"].to<JsonObject>();
    p["valve"]  = fillValve.open ? "open" : "closed";
    p["moving"] = fillValve.moving || fillValve.pending;
    p["active"] = fill.active;
    p["hours"]  = fill.hours;
    long left   = fill.active ? (long)(fill.endMs - now) / 1000 : 0;
    p["remaining_s"] = left < 0 ? 0 : left;
    p["seq"]    = fill.appliedSeq;

    JsonObject t2 = doc["tank_drain"].to<JsonObject>();
    t2["valve"]   = tankDrain.valveOpen ? "open" : "closed";
    t2["moving"]  = tankDrainMoving() || (tankDrain.active && !tankDrain.valveOpen);
    t2["active"]  = tankDrain.active;
    t2["minutes"] = tankDrain.minutes;
    long tleft    = tankDrain.active ? (long)(tankDrain.endMs - now) / 1000 : 0;
    t2["remaining_s"] = tleft < 0 ? 0 : tleft;
    t2["seq"]     = tankDrain.appliedSeq;

    doc["uptime_s"] = now / 1000;
    doc["ip"]       = WiFi.localIP().toString();
    doc["rssi"]     = WiFi.RSSI();   // dBm; worse than about -75 and check-ins start failing
    doc["bssid"]    = WiFi.BSSIDstr();   // which access point it's on
}

// ── Server report / poll ──────────────────────────────────────────────────────
void reportToServer() {
    JsonDocument doc;
    fillStatus(doc);

    unsigned long now = millis();
    uint8_t sent      = eventCount;
    doc["boot_id"]    = String(bootId, HEX);
    JsonArray events  = doc["events"].to<JsonArray>();
    for (uint8_t i = 0; i < sent; i++) {
        JsonObject e = events.add<JsonObject>();
        e["seq"]     = eventQueue[i].seq;
        e["filter"]  = eventQueue[i].filter + 1;
        e["action"]  = eventQueue[i].open ? "open" : "close";
        e["reason"]  = REASON_NAME[eventQueue[i].reason];
        if (eventQueue[i].filter == DRAIN_INDEX) e["pct"] = eventQueue[i].pct;
        e["ago_s"]   = (now - eventQueue[i].atMs) / 1000;
    }

    String body;
    serializeJson(doc, body);

    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    http.begin(String(SERVER_URL) + "/api/filter_report.php");
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Authorization", String("Bearer ") + API_KEY);
    int code = http.POST(body);

    if (code == 200) {
        JsonDocument reply;
        if (!deserializeJson(reply, http.getString()) && reply["filters"].is<JsonArray>()) {
            dropSentEvents(sent);   // server has them now (events queued during the POST stay)
            JsonArray want = reply["filters"];
            for (uint8_t f = 0; f < NUM_FILTERS && f < want.size(); f++) {
                applyCycle(f, want[f]["cycle_enabled"] | false,
                              want[f]["flush_sec"] | 0,
                              want[f]["wait_min"] | 0);
            }
            // Pond Fill and Storage Tank Drain before the drain: a drain command in the
            // same reply ends them.
            // Like the drain, only a new command (seq changed) is applied.
            uint32_t fseq = reply["fill"]["seq"] | fill.appliedSeq;
            if (fseq != fill.appliedSeq) {
                fill.appliedSeq = fseq;
                saveFill();
                int hours = reply["fill"]["hours"] | 0;
                if ((reply["fill"]["active"] | false) && hours >= 1 && hours <= FILL_MAX_HOURS) {
                    startFill(hours, REASON_FILL);
                } else {
                    endFill(REASON_WEB);
                }
            }
            uint32_t tseq = reply["tank_drain"]["seq"] | tankDrain.appliedSeq;
            if (tseq != tankDrain.appliedSeq) {
                tankDrain.appliedSeq = tseq;
                saveTankDrain();
                int minutes = reply["tank_drain"]["minutes"] | 0;
                if ((reply["tank_drain"]["active"] | false)
                    && minutes >= TANK_DRAIN_MIN_MIN && minutes <= TANK_DRAIN_MAX_MIN) {
                    startTankDrain(minutes, REASON_TANK_DRAIN);
                } else {
                    endTankDrain(REASON_WEB);
                }
            }
            // Drain: only a new command (seq changed) moves it, so a reboot never replays one
            uint32_t seq = reply["drain"]["seq"] | drain.appliedSeq;
            int pct      = reply["drain"]["target_pct"] | -1;
            if (seq != drain.appliedSeq && pct >= 0 && pct <= 100) {
                drain.appliedSeq = seq;
                saveDrain();
                webDrainTarget(pct);
            }
        } else {
            Serial.println("Server reply not understood");
        }
    } else {
        Serial.printf("Report failed: %d\n", code);
    }
    http.end();
}

// ── REST API handlers (LAN only, for testing) ─────────────────────────────────
// ?valve=1 or 2 selects the filter (default 1)
int valveArg() {
    int v = server.hasArg("valve") ? server.arg("valve").toInt() : 1;
    return (v >= 1 && v <= NUM_FILTERS) ? v - 1 : -1;
}

void handleStatus() {
    JsonDocument doc;
    fillStatus(doc);
    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
}

void handleFlush() {
    int f = valveArg();
    uint32_t seconds = server.hasArg("seconds") ? server.arg("seconds").toInt() : DEFAULT_FLUSH_SEC;
    if (f < 0 || seconds == 0 || seconds > MAX_FLUSH_SEC) {
        server.send(200, "application/json",
                    "{\"ok\":false,\"error\":\"valve must be 1-" + String(NUM_FILTERS) +
                    ", seconds 1-" + String(MAX_FLUSH_SEC) + "\"}");
        return;
    }
    if (pondValveMoving()) {
        server.send(200, "application/json", "{\"ok\":false,\"error\":\"Pond Drain, Pond Fill or Storage Tank Drain is moving — try again shortly\"}");
        return;
    }
    if (otherFilterBusy(f)) {
        server.send(200, "application/json", "{\"ok\":false,\"error\":\"The other pre-filter is flushing — try again when it closes\"}");
        return;
    }
    startFlush(f, seconds, REASON_MANUAL);
    server.send(200, "application/json",
                "{\"ok\":true,\"valve\":" + String(f + 1) + ",\"seconds\":" + String(seconds) + "}");
}

void handleClose() {
    int f = valveArg();
    if (f < 0) {
        server.send(200, "application/json", "{\"ok\":false,\"error\":\"valve must be 1-" + String(NUM_FILTERS) + "\"}");
        return;
    }
    setValve(f, false, REASON_MANUAL);
    server.send(200, "application/json", "{\"ok\":true,\"valve\":" + String(f + 1) + "}");
}

// ── WiFi ──────────────────────────────────────────────────────────────────────
// Waits up to 20 s at boot; after that the ESP32 reconnects on its own and the
// flush cycles keep running without WiFi.
void connectWiFi() {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Connecting to WiFi");
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
        digitalWrite(LED_BUILTIN_PIN, !digitalRead(LED_BUILTIN_PIN));
        delay(250);
        Serial.print(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("\nConnected, IP: %s\n", WiFi.localIP().toString().c_str());
    } else {
        Serial.println("\nWiFi not connected yet — continuing, will keep retrying");
    }
}

// ── Setup / loop ──────────────────────────────────────────────────────────────
void setup() {
    // Drive relays off before anything else so the filter valves and Storage Tank
    // Drain stay closed, the drain closes and Pond Fill opens.
    // pinMode first: on ESP32 core 3.x a digitalWrite before pinMode is ignored,
    // and the pin then defaults LOW (= relay ON, valve opens). The few µs of LOW
    // between these two calls is far too short for the relay to react.
    for (uint8_t f = 0; f < NUM_FILTERS; f++) {
        pinMode(RELAY_PIN[f], OUTPUT);
        digitalWrite(RELAY_PIN[f], RELAY_OFF);
    }
    pinMode(DRAIN_RD_PIN, OUTPUT);
    pinMode(DRAIN_BK_PIN, OUTPUT);
    setDrainDrive(DRIVE_CLOSE);   // both relays off — drain drives closed
    pinMode(FILL_A_PIN, OUTPUT);
    pinMode(FILL_B_PIN, OUTPUT);
    setFillDrive(true);           // both relays off — Pond Fill drives open
    pinMode(TANK_DRAIN_PIN, OUTPUT);
    digitalWrite(TANK_DRAIN_PIN, RELAY_OFF);   // relay off — tank drain closed
    pinMode(LED_BUILTIN_PIN, OUTPUT);
    pinMode(TANK_TOP_PIN, INPUT);
    pinMode(TANK_REFILL_PIN, INPUT);
    pinMode(TANK_LOW_PIN, INPUT);
    pinMode(TANK_EMPTY_PIN, INPUT);

    Serial.begin(115200);
    bootId = esp_random();
    startWatchdog();
    Serial.printf("Last restart: %s\n", restartReason());

    // Resume the saved cycles; first flush comes one wait period after boot
    loadCycles();
    for (uint8_t f = 0; f < NUM_FILTERS; f++) {
        filters[f].nextFlushMs = millis() + filters[f].waitMin * 60000UL;
        Serial.printf("Filter %d cycle %s: flush %ds every %dmin\n", f + 1,
                      filters[f].cycleEnabled ? "ON" : "OFF", filters[f].flushSec, filters[f].waitMin);
    }

    // Pond Drain always closes after a restart. If it was open, log it and time the
    // close so the position estimate is right; the last web command isn't replayed.
    prefs.begin("drain", true);
    uint8_t savedPos = prefs.getUChar("pos", 0);
    drain.appliedSeq = prefs.getULong("seq", 0);
    prefs.end();
    drain.posPct = savedPos > 100 ? 100 : savedPos;
    if (drain.posPct > 0) {
        setDrainTarget(0, REASON_RESTART);
        startDrainMove();
    }
    Serial.printf("Drain was at %d%% — closing\n", savedPos);

    // Pond Fill always opens after a restart (any fill run ends). If it was closed,
    // log it and count it as moving so a flush doesn't start alongside it.
    prefs.begin("fill", true);
    bool fillWasOpen = prefs.getBool("open", true);
    fill.appliedSeq  = prefs.getULong("seq", 0);
    prefs.end();
    if (!fillWasOpen) {
        fillValve.moving    = true;
        fillValve.moveEndMs = millis() + FILL_TRAVEL_MS;
        queueEvent(FILL_INDEX, true, REASON_RESTART);
        Serial.println("Pond Fill was closed — opening");
    }

    // Storage Tank Drain always closes after a restart (any run ends). If it was open,
    // log it and count it as moving so the other valves wait for it.
    prefs.begin("tdrain", true);
    bool tankDrainWasOpen = prefs.getBool("open", false);
    tankDrain.appliedSeq  = prefs.getULong("seq", 0);
    prefs.end();
    if (tankDrainWasOpen) {
        tankDrain.lastChangeMs = millis();
        saveTankDrain();
        queueEvent(TANK_DRAIN_INDEX, false, REASON_RESTART);
        Serial.println("Storage Tank Drain was open — closing");
    }

    // Start from the current tank readings rather than waiting out the debounce
    if (TANK_SENSORS) {
        for (LevelSensor* s : {&tank.top, &tank.refill, &tank.low, &tank.empty}) {
            s->wet = s->rawWet = digitalRead(s->pin) == LOW;
            s->rawSinceMs = millis();
        }
        tank.full = tank.top.wet;
        Serial.printf("Tank: top %s, refill %s\n", tank.top.wet ? "water" : "dry", tank.refill.wet ? "water" : "dry");
    }

    connectWiFi();

    server.on("/status", HTTP_GET,  handleStatus);
    server.on("/flush",  HTTP_POST, handleFlush);
    server.on("/close",  HTTP_POST, handleClose);
    server.begin();
}

void loop() {
    esp_task_wdt_reset();
    server.handleClient();
    runCycles();
    runTank();
    runDrain();
    runFill();
    runTankDrain();

    bool online = WiFi.status() == WL_CONNECTED;
    digitalWrite(LED_BUILTIN_PIN, online ? HIGH : (millis() / 250) % 2);   // solid = online, blink = no WiFi

    if (online && millis() - lastReportMs >= REPORT_MS) {
        lastReportMs = millis();
        reportToServer();
        runCycles();   // the report can take up to HTTP_TIMEOUT_MS — catch up on the timers
        runDrain();
        runFill();
        runTankDrain();
    }
}
