# Project Context — Paradise Pond Irrigation Controller

A solar-powered, WiFi-connected irrigation controller spanning 15 zones across 3 ESP32 units. A central PHP/MySQL web server coordinates all units, persists data, and serves a web UI for monitoring and control.

---

## Codebase Locations

| Component       | Path                                              |
|-----------------|---------------------------------------------------|
| Web backend     | `/usr/local/var/irrigation/` (this repo)          |
| Firmware        | `firmware/irrigation_controller/` (zone units), `firmware/filter_flush/` (Unit E) |
| Arduino libs    | `/Users/kernanb/Arduino/libraries/`               |

Arduino IDE sketchbook location must be set to `/Users/kernanb/Arduino` (File → Preferences).

---

## Firmware

- **Main sketch:** `firmware/irrigation_controller/irrigation_controller.ino` (same sketch for A, B and C)
- **Unit ID, WiFi and API key:** `firmware/irrigation_controller/secrets.h` (git-ignored, copy from `secrets.example.h`). Set `SECRET_UNIT_ID` (1/2/3) and that unit's key before flashing each board. The old NVS provisioning sketch is no longer used.
- **Libraries:** WiFi, WebServer, Preferences, OneWire, DallasTemperature, ArduinoJson 7, HTTPClient
- **Server polling:** the board POSTs `/api/unit_report.php` every 5 s with its valve states and queued valve events (boot_id + seq), plus moisture/temperature once a minute. The reply lists each zone's desired state and seconds left to run: `{"zones":[{"open":true,"run_s":1740}, …]}`.
- **Run timer on the board:** every open valve has an end time and the board closes it itself when it passes, even without WiFi. Web-page Open runs for up to `max_zone_duration_sec` (60 min) unless closed sooner; schedules run for their duration.
- **Power-up:** all valves are pulsed closed (latching solenoids keep their last state and the run timer is lost). If a run is still wanted, the first check-in reopens it for the remaining time.
- **Local REST API (port 80):** `GET /status` only — valve states, moisture, temperature, uptime. Valves are controlled from the web page.
- **API keys:** one per board, in `backend/config/device_keys.php` (git-ignored). A key is only accepted for its own `unit_id`. Unit A's key was rotated 2026-10-28.

---

## Hardware (per unit — identical across all 3)

### Power Chain
```
Solar Panel
  → Renogy Wanderer 10A Charge Controller
    → Redodo 12.8V 50Ah LiFePO4 Battery
      ├── LM2596 #1: 12V → 9V  (valve supply rail)
      └── LM2596 #2: 12V → 5V  (ESP32 VIN)

Common GND rail ties all components together.
```
> Set LM2596 voltages with a multimeter BEFORE connecting any loads.

### Valve Driver (DRV8871, one per zone)
```
DRV8871 VM   → 9V rail
DRV8871 GND  → Common GND
DRV8871 IN1  → ESP32 GPIO (see pin map)
DRV8871 IN2  → ESP32 GPIO (see pin map)
DRV8871 OUT1 → Solenoid wire 1
DRV8871 OUT2 → Solenoid wire 2
```
- **No flyback diode:** the solenoid is pulsed both ways, so a 1N4007 across OUT1–OUT2 shorts one direction (found 2026-10-28). The DRV8871 handles kickback internally; optional bidirectional TVS (P6KE15CA) across the solenoid
- **Decoupling cap:** 100µF electrolytic across VM and GND on each DRV8871

### Solenoids
Rainbird 9V latching solenoids. Pulse duration: 100ms. Both IN pins return LOW after pulse (latching = holds state without power).

| Action | IN1  | IN2  |
|--------|------|------|
| Open   | HIGH | LOW  |
| Close  | LOW  | HIGH |
| Idle   | LOW  | LOW  |

### ESP32 GPIO Assignments (same for all units)

| GPIO | Function                                          |
|------|---------------------------------------------------|
| 2    | Built-in LED (solid = online, fast blink = error) |
| 4    | Zone 1 IN1                                        |
| 5    | Zone 1 IN2                                        |
| 12   | Zone 2 IN1 (strapping pin — must be LOW at boot)  |
| 13   | Zone 2 IN2                                        |
| 14   | Zone 3 IN1                                        |
| 15   | Zone 3 IN2                                        |
| 16   | Zone 4 IN1                                        |
| 17   | Zone 4 IN2                                        |
| 18   | Zone 5 IN1                                        |
| 19   | Zone 5 IN2                                        |
| 21   | DS18B20 OneWire (4.7kΩ pull-up to 3.3V)           |
| 32   | Moisture Zone 1 (ADC1)                            |
| 33   | Moisture Zone 2 (ADC1)                            |
| 34   | Moisture Zone 3 (input only)                      |
| 35   | Moisture Zone 4 (input only)                      |
| 36   | Moisture Zone 5 (input only, VP)                  |

> GPIOs 34/35/36 are input-only (no pull-up/down). GPIOs 6–11 reserved for internal flash — do not use.

### DS18B20 Temperature Sensor
```
VDD  → 3.3V
GND  → GND
DATA → GPIO 21 + 4.7kΩ pull-up to 3.3V
```

### Capacitive Moisture Sensors
```
VCC  → 3.3V
GND  → GND
AOUT → ADC pin (32–36)
```
Dry soil = high reading, wet soil = low reading. Calibrated per zone in `sensor_calibration` DB table. **A zone with no `sensor_calibration` row has no moisture sensor** (Zone 1, Creek Source): its readings aren't stored and its card shows no moisture line. Readings below 1000 (`ZoneUnit::MIN_SENSOR_RAW`) mean no sensor is connected: the raw value is stored but no percentage, so the card shows "No sensor data".

---

## Zone Layout

| Zone | Unit | Local Index | Name                | Notes                          |
|------|------|-------------|---------------------|--------------------------------|
| 1    | A    | 0           | Creek Source        | Special — interlock applies. No moisture sensor |
| 2–5  | A    | 1–4         | Zones 2–5           |                                |
| 6    | B    | 0           | Zone 6              | Regular zone (was Pond to Pump Tank, special, until 2026-10-28) |
| 7–10 | B    | 1–4         | Zones 7–10          |                                |
| 11–15| C    | 0–4         | Zones 11–15         |                                |

| Unit | ID | Purpose |
|------|----|---------|
| D | 4 | Placeholder on the dashboard, no hardware yet |
| E | 5 | Pondwater pre-filter flush (2 valves) + Pond Drain + Pond Fill + Storage Tank Drain (filter flush board, 192.168.1.47). Zones rows 16–20 exist only for event logging |

**Interlock:** no two special zones may be open at once (enforced in `backend/public/api/valve.php`, setting `creek_pond_interlock`). It used to pair Creek Source (Zone 1) with Pond to Pump Tank (Zone 6); since 2026-10-28 Zone 6 is a regular zone, so Creek Source is the only special zone and the interlock has nothing to block.

---

## Web Backend

- **URL:** `https://paradisepond.tech/irrigation/`
- **Pages:** `backend/public/` — index.php (**Home**: the guide to how the system works), manual.php (**Manual Control**: zone and Unit E valve cards), automation.php (**Automated Control**: Auto Mode switch, rules, week schedule), pond.php (**Pond Graphics**: pond level graph and the live valve picture), logs.php (**Logs**: all valve events, filtered by period, zone and "By" through `api/events.php`; Unit E only reports why a valve moved, so `UnitECommand.php` remembers who sent the latest command (settings `unit_e_by_*`) and the log uses that; before 2026-12-16 its valves were always logged as by Unit E), login.php. The header, tabs and status bar are shared, in `backend/src/page.php`. All pages use css/style.css and js/app.js, which draws each part only if the page has its box. When a rule, limit or sensor changes, update the guide in index.php too.
- **API endpoints:** `backend/public/api/` — status.php, valve.php, unit_report.php, automation.php, schedules.php (no longer on the page), settings.php, events.php (plus Unit E: filter.php, filter_report.php, drain.php, fill.php)
- **PHP classes:** `backend/src/` — Auth.php, Database.php, ZoneUnit.php, PondLevel.php, PondAutomation.php (plus Unit E: FilterFlush.php, PondDrain.php, PondFill.php)
- **Config:** `backend/config/config.php` — DB connection, API key, timezone (America/Chicago), BASE_PATH=/irrigation
- **Cron:** `backend/cron/check_schedules.php` — evaluates the old cron-expression schedules. It isn't installed in a crontab, and the Schedules panel has been replaced by Automation.
- **DB:** MySQL, database name `irrigation`. Change the site's MySQL password with `php backend/db/rotate_db_password.php` (`--check` only tests that it would work)
- **Apache config:** `backend/apache/irrigation.conf`
- **Polling:** every page refreshes every 15s
- **Card help:** each card and panel has a "?" in its top-right corner that opens a box saying what the card shows. The text is in `CARD_HELP` in app.js (keyed by card); the box is `#helpModal` in page.php. Update the text when a card changes.

### DB Tables
`users`, `units`, `unit_status`, `zones`, `moisture_readings`, `temperature_readings`, `valve_events`, `schedules`, `automation_rules`, `pending_closes` (no longer used), `sensor_calibration`, `settings`

`zones.desired_state` / `desired_until` / `desired_trigger` / `desired_by` hold what the web page or a schedule wants; `zones.valve_state` is what the unit last reported. `unit_status` holds each zone unit's last check-in and event-log cursor.

### Automation panel
Rules are set up with dropdowns, radio buttons and switches; each change saves straight away (`api/automation.php`). One row per rule in `automation_rules` (`config` = the choices, `state` = what the rule started and its last action). Rules work only while **Auto Mode** is on.

**Pond level** (`PondAutomation.php`, run on each of Unit D's once-a-minute pond readings and on save):
- When the pond is *x* in below full (0.5–6 in), it fills from one source: Unit E **Pond Fill** (runs of 4 h, started again while still low), the **Creek** (Zone 1) or the **Pond Fountain** (Zone 21). Zone valves are opened for an hour and extended each minute. It stops when the pond is back to full. "Full" is the normal level set on the Pond Graphics page, and the level is the 3-hour average.
- **Low water mark** (2–24 in below full): the Pond Drain is closed so the tanks stop taking pond water. Its position is remembered and put back once the pond is 0.5 in above the mark, or when the override is turned on, the rule is turned off, or Auto Mode is turned off. It's never touched during a Pond Fill run.
- **Override** switch: allow the pond below the low water mark (the drain is left alone).
- It only stops what it started (zone runs carry `desired_by` = "Pond automation"). If Unit D goes quiet, the zone valves close within an hour on their own timers.

**Timed runs** (`TimedRuns.php`, all in one `automation_rules` row, kind `timed_runs`):
- Each run is one source (Pond Fill, Creek or Pond Fountain) for 20 min–6 h in 20-minute steps, with up to 12 start times and any days of the week. A run belongs to the day it starts, so it can carry on past midnight. Overlapping windows for the same source merge.
- There's no cron. `TimedRuns::tick()` runs on the units' check-ins (`unit_report.php`, `filter_report.php`) and does its work at most once every 20 s (gate: setting `automation_tick`). A start missed while the server was down still runs for the time left.
- Creek and Fountain valves get an end time of at most 1 h, pushed out on each tick. Pond Fill is started for the run rounded up to whole hours and stopped by the server at the end.
- A run leaves alone a valve that someone opened by hand, and doesn't restart one stopped by hand before the next start time. It takes over from the Pond level rule and hands back to it at the end; while a timed run has a source, the Pond level rule doesn't start or stop it.

**Zone watering** (the same timed-run engine and list; the page shows zone runs on their own card):
- Sources `zone22`–`zone24` (`TimedRuns::ZONE_SOURCES`; add more zones there). Same run lengths, start times and days as timed runs.
- **Skip if soil moisture is above** 20–90% (or never skip): checked once at each start against the zone's latest `moisture_readings` row from the last hour. A start that's skipped isn't retried later in that run; no recent reading = water anyway. The last skip shows on the run for a day.
- Zones 23/24 have no sensors yet: their unconnected inputs read random values (0–99%), so use "never skip" on those until the sensors are fitted.

### Key Settings Rows (settings table)
`auto_mode_enabled`, `moisture_trigger_threshold`, `creek_pond_interlock`, `max_zone_duration_sec`

---

## Build Status (2026-06-10)

- **Unit A:** IP 192.168.1.45. **2026-10-28:** switched to server polling (`/api/unit_report.php`) with a new key; reflashed with the repo sketch and online
- **Units B & C:** not yet built
- **First valve bench test in progress:**
  - Zone 1 (GPIO 4 IN1, GPIO 5 IN2) → DRV8871 → Rainbird latching solenoid
  - LM2596 #1 set to 9.0V → DRV8871 VM (9V valve rail) — replaced the temporary 9V battery 2026-10-30
  - LM2596 #2 set to 5.0V → ESP32 VIN
  - Common GND: both LM2596 IN−/OUT−, DRV8871 GND, ESP32 GND all tied together
  - 100µF cap across DRV8871 VM and GND (replaced the temporary 8µF, 2026-10-30)
  - 1N4007 diode across OUT1–OUT2 — **remove it** (2026-10-28): in either orientation it shorts one pulse direction. Facing one way it clamped the open pulse to ~1.1V; reversed, it clamps the close pulse instead
- **2026-10-28:** diode removed, loose ground reconnected to common GND (DRV8871 input-side GND). Zone 1 opens and closes from the web page within 2–4 s (5 s check-in interval); events logged under the user
- **2026-10-30:** 9V battery replaced by LM2596 #1 (12V → 9.0V) on the valve rail; Zone 1 opens and closes from the web page on it

## Unit E — Pre-filter Flush, Pond Drain, Pond Fill, Storage Tank Drain (ESP32 #2)

Separate ESP32 that flushes the two pre-filters on the storage-tank inlet and runs the Pond Drain, Pond Fill and Storage Tank Drain valves. Full details: `docs/filter-flush-unit.md`.

- **Valve:** U.S. Solid USS-MSV00202, 1/2" SS motorized ball valve, 9–24V, 3-wire: blue = common (−), red = constant +12V, yellow = +12V to open / off to close. Internal limit switches
- **Power:** 12V 3A supply → F1 3A → 12V rail; LM2596 → 5V (ESP32 VIN + relay JD-VCC)
- **Relay:** one Songle SRD-05VDC-SL-C 8-relay module, active LOW, wired through DIN rail terminal blocks (`docs/unit-e-wiring.html`). Relay 1 (GPIO 26) → filter 1 valve, relay 2 (GPIO 27) → filter 2 valve. Each: COM ← 12V via its own 1A fuse (F2 / F3, also feeds red), NO → yellow, NC unused. Fails closed on controller failure.
- **Firmware:** `firmware/filter_flush/filter_flush.ino`. Runs both automatic flush cycles itself (settings saved in NVS), queues valve events for the event log, and reports to `/api/filter_report.php` every 2 s (via paradisepond.tech); the reply carries the cycle settings from the web page. Local: `GET /status`, `POST /flush?seconds=N`, `POST /close`
- **Web page:** Unit E cards "Pondwater Pre-filter" and "Pondwater Pre-filter-2", each with Start/Stop flush cycle, flush period 10–120 s, wait between flushes 10–120 min. Every open/close appears in the dashboard's valve events list (last 48 hours).
- **Pond Drain:** BOKYWOX A150-T50-S2-CR2-01-DC12V (2", 2-wire reverse polarity, ≤1A, ≤11 s travel). Relays 3+4, GPIO 25 (red) / 33 (black), fuse F4 2A. Both relays off = close (fail-safe), both on = open, relay 3 only = hold. Partial open (10–90%) is timed from `DRAIN_OPEN_MS` / `DRAIN_CLOSE_MS` (9 s / 6.7 s). Closes after any restart; web commands use `drain_cmd_seq` so they're never replayed. Firmware never moves the drain while a filter valve moves (and vice versa) to stay inside the 3A supply. Docs: `docs/filter-flush-unit.md`.
- **Pond Fill:** second A150 2" valve, normally open (drained water goes on to the tanks). Relays 5+6, GPIO 32 (black) / 13 (red), wired so both relays off = open; fuse F5 2A. A 1–24 h run from the web page opens the drain fully, then closes Pond Fill (tank sensors ignored); at the end, or when any Pond Drain button is pressed, Pond Fill opens first, then the drain returns to its last setting. Restart ends a run. `fill_hours` / `fill_active` / `fill_cmd_seq` in settings; zones row 19.
- **Storage Tank Drain:** U.S. Solid USS-MSV00213 1" 3-wire valve on an outlet near the bottom of the storage tank, normally closed. Relay 7 (GPIO 21; GPIOs 22 and 23 on this board are damaged), wired like the filter valves (red constant +12V via F6 1A, yellow on relay NO, blue GND). **Drain Tank** (10–120 min) opens the Pond Drain fully and closes Pond Fill, then opens the tank drain; at the end the tank drain closes first, then Pond Fill opens and the drain returns. A Pond Drain button or restart ends it. `tank_drain_minutes` / `tank_drain_active` / `tank_drain_cmd_seq` in settings; zones row 20.
- **Status:** all five valves wired and tested on the DIN rail layout (2026-11-06). IP 192.168.1.47 (DHCP reservation, MAC e0:8c:fe:57:be:5c). Not wired yet: the tank level sensors (GPIO 34/35, `TANK_SENSORS` is 0; low level and tank empty on GPIO 36/39, `TANK_LOW_SENSORS` is 0) and the Orival filter signals (GPIO 18/19).

## Known Issues / Architecture Notes

- **Server cannot reach ESP32 directly** — Apache runs on this Mac (same LAN as the ESP32s), but **macOS Local Network privacy blocks httpd** from connecting to LAN devices ("No route to host"; the router at 192.168.1.1 is exempt). So every board polls the server: Unit E via `/api/filter_report.php`, Units A–C via `/api/unit_report.php`. (Allowing httpd under System Settings → Privacy & Security → Local Network may also work, but polling keeps working if the server moves.)
- **Apache access log skips ESP32 check-ins** — `/usr/local/etc/httpd/httpd.conf` (outside this repo), in the `<VirtualHost *:80>` block:
  ```
  SetEnvIf Request_URI "^/irrigation/api/(filter|unit)_report\.php$" esp32_checkin
  CustomLog "/usr/local/var/log/httpd/access_log_80" common env=!esp32_checkin
  ```
  Check-ins every 2 s would otherwise add ~4 MB/day per board. Valve events are in the DB, not this log. Add new check-in endpoints (e.g. for Units A–C) to the `SetEnvIf` pattern.
- **macOS firewall blocks LAN connections to Apache** — `http://192.168.1.128/irrigation` from another device gets an empty reply, so boards use `paradisepond.tech` (needs internet). Allowing httpd in System Settings → Network → Firewall → Options would let boards use the LAN address.
- **ESP32 core 3.x: `digitalWrite` before `pinMode` is ignored** — the pin then defaults LOW. With active-LOW relays that turned the relays on at power-up. Always call `pinMode(OUTPUT)` first, then `digitalWrite`.
- **Watchdog (both sketches, added 2026-12-16)** — restarts the board if `loop()` stops for 60 s (`WATCHDOG_SEC`). Added after Unit A got stuck when the server gave errors for about 2 s: it still answered pings but did nothing else until it was power-cycled. The cause in the library wasn't found. Each check-in carries `restart` (power, watchdog, crash, low voltage, other), stored in `unit_status.report` and `filter_last_report`. A board has it only once it's been flashed with this version; until then `restart` is null.
- **Do not connect LM2596 5V and USB simultaneously** — causes USB port to disappear from Mac. Disconnect LM2596 VIN wire before plugging in USB for flashing.
- **temp_c = -127** means DS18B20 not connected — expected for now, no sensor wired yet.
