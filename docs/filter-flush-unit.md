# Unit E — Pre-filter Flush, Pond Drain, Pond Fill and Storage Tank Drain (ESP32 #2)

A second ESP32 that controls five motorized ball valves: two flush (clean) the pre-filters on the line feeding the irrigation storage tank, one drains the pond, one (Pond Fill, normally open) lets the water on to the tank, and one (Storage Tank Drain, normally closed) empties the tank through an outlet near its bottom.

| # | Web page name | Valve | Relay | GPIO |
|---|---------------|-------|-------|------|
| 1 | Pondwater Pre-filter   | U.S. Solid ½" | Relay 1 | 26 |
| 2 | Pondwater Pre-filter-2 | U.S. Solid ½" | Relay 2 | 27 |
| 3 | Pond Drain             | BOKYWOX 2"    | Relays 3 + 4 | 25 + 33 |
| 4 | Pond Fill              | BOKYWOX 2"    | Relays 5 + 6 | 32 + 13 |
| 5 | Storage Tank Drain     | U.S. Solid 1" | Relay 7 | 21 |

Each filter has its own independent flush cycle. The Pond Drain opens, closes, or opens partway (see **Pond Drain** below). Two level sensors on the tank the drain fills close it when the tank is full and reopen it when the level drops (see **Tank Level Sensors**). Pond Fill opens the drain fully and closes Pond Fill for 1–24 hours (see **Pond Fill**). Storage Tank Drain does the same, then opens the tank drain for 10–120 minutes (see **Storage Tank Drain**). This board is separate from the zone controllers (Units A/B/C) and has its own firmware.

---

## Parts

| Part | Notes |
|------|-------|
| ESP32 dev board | Arduino IDE board: **ESP32 Dev Module** |
| U.S. Solid **USS-MSV00202** ×2 (one per filter) | 1/2" stainless (SS304) motorized ball valve, full port, 9–24V AC/DC, **3-wire**, manual override. The actuator has internal limit switches, so it stops on its own at fully open / fully closed and draws almost nothing once in position. Travel time is about 5–8 s. |
| U.S. Solid **USS-MSV00213** (Storage Tank Drain) | 1" motorized ball valve, **3-wire** (blue, red, yellow). Confirmed 2026-11-04 to work like the ½" filter valves: blue GND, red constant +12V, yellow +12V = open. About 12.5 s to open fully. Yellow idles at about 0.6V from the valve's own electronics, which is normal. |
| 12V 3A power supply | Powers everything |
| BOKYWOX **A150-T50-S2-CR2-01-DC12V** (Pond Drain and Pond Fill, one each) | Tonhe A150 actuator (15 N·m) on a 2" SS304 2-way ball valve. **2-wire reverse polarity** (CR2-01): red + / black − closes, black + / red − opens. Stops itself at each end; if power is lost it stays where it is. ≤1A at 12V while moving, ≤11 s full travel, manual override. [Datasheet](http://www.motorized-valve.com/pdf/A150-motorized-valve.pdf) |
| 8-relay module, Songle **SRD-05VDC-SL-C** | Relays 1–7 drive the valves, relay 8 is spare. 5V coils, contacts rated 10A @ 30VDC, opto-isolated, **active LOW** (IN pulled LOW = relay on). |
| DIN rail terminal blocks + bridges | Colour-coded, see **Terminal Blocks** below |
| LM2596 buck converter (Amazon FNSKU X004ZQRESH) | 12V → 5V for the ESP32 and relay coils |
| Blade fuses + inline holders | See fusing below |
| 2 non-contact level sensors (Taidacent **XKC-Y25-V**, 4-wire) | The spare two of the four on the tank. The other two stay on the XKC-C352 controller, which runs the irrigation pump and powers its sensors at 12V. The sensor works on 5–24V, and Unit E powers its two from the 5V rail so the signal can never exceed 5V. Brown +, blue −, yellow signal, black output-mode select. Don't connect Unit E's sensors to the controller's terminals: its 0V isn't Unit E's GND. |
| Resistors: 2 × 10kΩ, 2 × 15kΩ | Voltage dividers for the sensor signals (5V → 3.0V). **Not fitted yet** |

---

## How the 3-Wire Valves Are Driven

The two filter valves and the Storage Tank Drain work the same way. Wire functions, confirmed by test (filter valve 2026-10-26, tank drain 2026-11-04):

| Wire | Function | Connects to |
|------|----------|-------------|
| **Blue**   | Common (−) | Common GND |
| **Red**    | Constant +12V (motor power) | 12V via its fuse (F2 / F3 / F6), always on |
| **Yellow** | Open signal | Its relay's **NO** (relay 1 / 2 / 7) |

| Red | Yellow | Valve |
|-----|--------|-------|
| +12V | +12V | Drives / stays **open** |
| +12V | off  | Drives / stays **closed** |

The internal limit switches stop the motor at the end of travel. Each relay just switches +12V onto its valve's yellow wire:

| Relay | Yellow | Valve |
|---------|--------|-------|
| Off | off  | **Closed** |
| On  | +12V | **Open** |

Why it's wired this way:
- **Fails closed when the controller fails.** If the ESP32 crashes, reboots, loses WiFi, or is unplugged, the relay drops out, yellow loses power, and the valve closes. A flush valve stuck open would dump water.
- **Caveat:** red needs power to drive the valve closed. If the **12V supply itself** dies, the valve stays wherever it was.
- One relay and one GPIO per valve.

---

## Wiring

Unit E is wired on colour-coded DIN rail terminal blocks, with one Songle 8-relay module (K1–K8 = relays 1–8). The full diagram, the block-by-block rail map and the stage-by-stage build and test order are in [unit-e-wiring.html](unit-e-wiring.html) (open it in a browser).

**Tested 2026-11-06: all 12 stages passed.** Power rails, ESP32 pins, the relay inputs, both filters, the Pond Drain (Open, 50% and Close), Pond Fill, and a full 10-minute Drain Tank run.

![Unit E wiring](unit-e-wiring.svg)

### Terminal Blocks

| Colour | Blocks | Carries | Bridged? |
|--------|--------|---------|----------|
| **Red**    | R1–R4   | +12V after F1 | Yes |
| **Grey**   | Gy1–Gy5 | Fused 12V, one block per fuse F2–F6 | **No** |
| **Green**  | Gn1–Gn5 | GND: every negative comes back here | Yes |
| **Black**  | Bk1–Bk3 | **5V** (not ground; label them) | Yes |
| **Yellow** | Y1–Y3   | Relay NO → yellow wire of a 3-wire valve | No |
| **Blue**   | Bu1–Bu4 | Relay COM → motor leads of the 2" valves | No |

### Power

```
12V 3A supply (+) ── F1 (3A) ── R1–R4 (12V rail)
                                  ├── LM2596 IN+ → OUT+ = 5.0V → Bk1–Bk3 (5V rail)
                                  ├── F2 (1A) ── Gy1 ── Filter 1 red + K1 COM
                                  ├── F3 (1A) ── Gy2 ── Filter 2 red + K2 COM
                                  ├── F4 (2A) ── Gy3 ── K3 NC + K4 NO   (Pond Drain)
                                  ├── F5 (2A) ── Gy4 ── K5 NC + K6 NO   (Pond Fill)
                                  └── F6 (1A) ── Gy5 ── Tank drain red + K7 COM

12V supply (−) ── Gn1–Gn5 (GND) ── LM2596 IN−, ESP32 GND, relay module GND,
                                   filter 1 + 2 and tank drain blue,
                                   K3 NO + K4 NC, K5 NO + K6 NC

5V rail (Bk1–Bk3) ── ESP32 VIN, relay module JD-VCC
```

> **Set the LM2596 to 5.0V with a multimeter BEFORE connecting the ESP32.**
> **Do not have the LM2596 5V and USB connected at the same time** (same issue as Unit A). Unplug the VIN wire before plugging in USB to flash.

### Relay Module → ESP32

The ESP32 drives 3.3V logic into a module built for 5V, so the coils and the inputs are powered separately:

| Relay module pin | Connects to |
|------------------|-------------|
| JD-VCC↔VCC jumper | **Removed** |
| JD-VCC | Bk2, 5V (relay coils) |
| GND (JD-VCC header) | Gn2 |
| VCC (IN header) | ESP32 **3V3** (inputs at logic level) |
| GND (IN header) | ESP32 GND |
| IN1–IN7 | GPIOs, see the next table |
| IN8 | Nothing (spare) |

> **Before connecting any IN pin to the ESP32, measure it to GND: it must read 3.3V or less.** IN1 on one of the earlier 2-relay modules read 9V, which is the likely cause of the two damaged pins on this ESP32. **Leave GPIO 22 and 23 unused on this board:** 23 can't pull LOW (1.8V with nothing connected, found 2026-11-01) and 22 can't drive HIGH (0V, found 2026-11-03).

### Relay Contacts

The terminals on this board run **NO, COM, NC** from left to right. To check, with the relay off: COM and NC show continuity.

| Relay | IN ← GPIO | Valve wire | NO | COM | NC |
|-------|-----------|------------|----|-----|----|
| K1 | 26 | Filter 1 yellow     | Y1       | Gy1 (F2) | empty |
| K2 | 27 | Filter 2 yellow     | Y2       | Gy2 (F3) | empty |
| K3 | 25 | Pond Drain red      | GND      | Bu1      | Gy3 (F4) |
| K4 | 33 | Pond Drain black    | Gy3 (F4) | Bu2      | GND |
| K5 | 32 | Pond Fill black     | GND      | Bu3      | Gy4 (F5) |
| K6 | 13 | Pond Fill red       | Gy4 (F5) | Bu4      | GND |
| K7 | 21 | Tank drain yellow   | Y3       | Gy5 (F6) | empty |
| K8 | —  | spare               | —        | —        | — |

> **Swapping NC and NO on K3–K6 breaks the fail-safe:** with the relays off, the valve goes the wrong way or doesn't move at all. Mark NC on K3–K6 by continuity before wiring them, and do the beep check in [unit-e-wiring.html](unit-e-wiring.html) before fitting F4 or F5.

### 3-Wire Valves: Filters 1 and 2, Storage Tank Drain (K1, K2, K7)

```
fused 12V (Gy) ──┬─────────────────── RED     (constant power)
                 └── COM   NO ─────── YELLOW  (open signal)
                           NC         empty
GND (Gn) ──────────────────────────── BLUE    (common)
```

Relay off = yellow unpowered = **closed**. If a valve moves the wrong way, its yellow wire is on NC instead of NO.

### 2-Wire Valves: Pond Drain (K3 + K4) and Pond Fill (K5 + K6)

These reverse by swapping which of the two wires gets +12V, so each needs two relays. Each relay connects one valve wire to either +12V or GND, so wired as in the table above, **no combination of relay states can short the supply**.

| K3 | K4 | Red | Black | Pond Drain |
|----|----|-----|-------|------------|
| off | off | +12V | GND  | **Closes** (power-up, crash and reboot state) |
| on  | on  | GND  | +12V | **Opens** |
| on  | off | GND  | GND  | **Holds** where it is (used for partial open) |
| off | on  | +12V | +12V | Holds (not used) |

Pond Fill is the same valve with **red and black swapped**, so that with both relays off it drives open, its normal position:

| K5 | K6 | Black | Red | Pond Fill |
|----|----|-------|-----|-----------|
| off | off | +12V | GND  | **Opens** (power-up, crash and reboot state) |
| on  | on  | GND  | +12V | **Closes** (only during a Pond Fill or Drain Tank run) |

**If you replace one of these valves, bench test it first:** +12V on red and GND on black should close it, and swapping them should open it. If it's the other way round, swap its two wires at the blue blocks.

All five valves need the 12V supply to move. If the supply itself dies, each one stays where it was.

### Troubleshooting a 3-Wire Valve

Start a run, put the meter's black probe on a green block, and check in order. The first wrong reading is where the fault is. The Storage Tank Drain is shown; for a filter, use its own GPIO, relay, fuse and blocks from the tables above.

| # | Where | Should read | If it doesn't |
|---|-------|-------------|---------------|
| 1 | ESP32 GPIO 21 | ≈0V draining, 3.3V idle | Firmware isn't driving it, or the wire is on the wrong pin. If it's still wrong with the IN7 wire removed, the pin is damaged (as 22 and 23 are) |
| 2 | Relay module VCC (IN header) | 3.3V; K7's LED lit while draining | VCC isn't on the ESP32's 3V3. LED lit but no click: check point 3 |
| 3 | Relay module JD-VCC | 5.0V; relay clicks | Jumper must be off, JD-VCC on Bk2, its GND on Gn2 |
| 4 | Gy5 (F6 output) | 12V | Fuse blown or not seated. If it blew, look for yellow or red shorted to blue |
| 5 | K7 COM | 12V always | Loose terminal, or the wire isn't on the middle terminal |
| 6 | Y3, then yellow at the valve | 12V draining, 0V idle | 12V idle and 0V draining: yellow is on NC, move it to NO. 0V both times: loose wire from NO. About 0.6V idle is normal (the valve's own electronics) |
| 7 | Valve red and blue | red 12V, blue 0Ω to GND | Check red at the valve end, and that blue is on a green block |

### Tank Level Sensors → ESP32 (not wired yet)

The tank the Pond Drain fills has four sensors. The XKC-C352 controller uses two of them to run the irrigation pump (on when full, off at its low mark). Unit E uses the **top** sensor and **the one below it**, so the tank starts refilling before the pump stops.

| Sensor wire | Connect to |
|-------------|------------|
| Brown (+) | 5V: Bk2 (sensor 1), Bk3 (sensor 2) |
| Blue (−) | GND: Gn5 |
| Black (mode) | Brown **or** blue, whichever makes yellow **HIGH when dry** (see test below) |
| Yellow (signal) | 10kΩ → GPIO (34 top, 35 refill), with 15kΩ from that GPIO to GND |

```
sensor yellow ──[10k]──┬── GPIO 34 (top) / GPIO 35 (refill)
                       └──[15k]── GND
```

Two more of the same sensors are planned lower on the tank, wired the same way with their own dividers (2 more 10kΩ and 2 more 15kΩ):

| Sensor | GPIO | Label on the board |
|--------|------|--------------------|
| Low level (below the refill sensor) | 36 | VP or SP |
| Tank empty (lowest) | 39 | VN or SN |

The divider turns the sensor's 5V into 3.0V for the ESP32. GPIO 34, 35, 36 and 39 are input-only and have no internal pull resistors, so the 15k is also the pull-down.

**Test each sensor before connecting it to the ESP32:** power it from the 5V rail and measure yellow to blue with the meter. With the sensor dry it should read about 5V; with water behind it (on the tank, or held against a full jug) about 0V. If it's the other way round, move the black wire from brown to blue (or blue to brown).

Why "HIGH = dry": a broken wire, unplugged sensor, or dead sensor reads LOW, which counts as **water present**. A failed top sensor then keeps the drain closed instead of letting the tank overflow.

Keep the sensor wires away from the controller's mains wiring. On a long run, a 0.1µF capacitor from each GPIO to GND helps against noise.

### ESP32 Power

```
Bk1 (5V)  → ESP32 VIN (5V pin)
Gn2 (GND) → ESP32 GND
```

---

## Fusing

| Fuse | Location | Rating | Reason |
|------|----------|--------|--------|
| F1 | Right after the 12V supply (+) | **3A** | Protects wiring and matches the 3A supply. Worst case is about 2.1A (all three valves moving, plus electronics); the firmware keeps it lower, see below. |
| F2 | 12V feed to valve 1 red + Relay 1 COM | **1A** | The valve motor draws roughly 0.2–0.5A at 12V (max ~5W). A jammed motor or shorted lead blows this fuse instead of overheating anything. |
| F3 | 12V feed to valve 2 red + Relay 2 COM | **1A** | Same as F2, for valve 2. A separate fuse means a fault on one valve doesn't take out the other. |
| F4 | 12V feed to Relay 3 NC + Relay 4 NO (Pond Drain) | **2A** | The A150 motor draws up to 1A while moving, with a short startup surge. A 1A fuse could blow on the surge. |
| F5 | 12V feed to Relay 5 NC + Relay 6 NO (Pond Fill) | **2A** | Same valve as the drain. |
| F6 | 12V feed to tank drain red + Relay 7 COM (Storage Tank Drain) | **1A** | Small U.S. Solid actuator like the filter valves. Held through the full Drain Tank test run on 2026-11-06. |

The seven relay coils (~70mA each at 5V) and the ESP32 (~250mA peak at 5V) together draw about 0.4A from the 12V side through the LM2596, which is covered by F1.

### Power budget (12V 3A supply)

| Load | Current at 12V |
|------|----------------|
| Filter valve 1 or 2, while moving | ~0.4A each |
| Pond Drain or Pond Fill, while moving | ≤1A each (surge maybe 1.5A) |
| Storage Tank Drain, while moving | ~0.4A (check its label) |
| ESP32 + 7 relay coils | ~0.4A |

To stay well inside 3A, the **firmware never moves the Pond Drain and Pond Fill at the same time, never starts either while a filter valve or the Storage Tank Drain is moving, and never starts a flush while any of them is moving**. The tank drain opens only once the drain and Pond Fill have stopped moving. The one exception is power-up: with all relays off the drain drives closed and Pond Fill drives open together (about 2.4A with the electronics, filter valves stay closed). A filter valve counts as moving for 10 s after it switches (`FILTER_TRAVEL_MS`). Closing a filter valve is never delayed. So the worst case in practice is about 1.8A. A flush or drain move may start a few seconds late because of this.

---

## GPIO Assignments

| GPIO | Function | Notes |
|------|----------|-------|
| 2  | Built-in LED | Solid = WiFi connected, blinking = connecting |
| 26 | Relay 1 IN (filter 1 valve) | Active LOW. LOW = OPEN, HIGH = CLOSED |
| 27 | Relay 2 IN (filter 2 valve) | Active LOW. LOW = OPEN, HIGH = CLOSED |
| 25 | Relay 3 IN (Pond Drain red) | Active LOW. See the relay table above |
| 33 | Relay 4 IN (Pond Drain black) | Active LOW. See the relay table above |
| 32 | Relay 5 IN (Pond Fill black) | Active LOW. See the relay table above |
| 13 | Relay 6 IN (Pond Fill red) | Active LOW. See the relay table above |
| 21 | Relay 7 IN (Storage Tank Drain) | Active LOW. LOW = OPEN, HIGH = CLOSED |
| 34 | Tank top sensor | Input only. HIGH = dry, LOW = water |
| 35 | Tank refill sensor (second from top) | Input only. HIGH = dry, LOW = water |
| 36 | Low level sensor (planned) | Input only. HIGH = dry, LOW = water |
| 39 | Tank empty sensor (planned) | Input only. HIGH = dry, LOW = water |

GPIOs 13/21/25/26/27/32/33 are not strapping pins and don't glitch during boot. While the ESP32 boots, the relay module's own pull-ups keep all relays off, so the filter valves and Storage Tank Drain stay closed, the drain drives closed and Pond Fill drives open.

---

## Network

| Setting | Value |
|---------|-------|
| IP address | **192.168.1.47** (DHCP reservation in the router at 192.168.1.1) |
| MAC address | `e0:8c:fe:57:be:5c` |

The sketch still uses DHCP. The router always hands this MAC the same address. If the ESP32 board is ever replaced, the new board has a different MAC, so update the reservation.

---

## Firmware

Sketch: `firmware/filter_flush/filter_flush.ino`. Needs the **ArduinoJson** library (v7), already installed for the zone sketch.

WiFi settings and this board's API key go in `firmware/filter_flush/secrets.h` (git-ignored; copy from `secrets.example.h`). The key is the `filter-flush` entry in `backend/config/device_keys.php`.

### Automatic Flush Cycle (Web Page)

On the dashboard, Unit E has two cards, **Pondwater Pre-filter** and **Pondwater Pre-filter-2**. Each has its own:
- **Start / Stop flush cycle** button
- **Flush period:** 10–120 seconds (steps of 10). How long the valve stays **fully open**. The valve takes about 7 s to swing open, so the relay stays on 8 s longer than the flush period (`VALVE_OPEN_TRAVEL_MS` in the sketch). A 10 s flush keeps the relay on for 18 s.
- **Wait time between flushes:** 10–120 minutes (steps of 10). How long it stays closed before the next flush.

How the cycle behaves:
- **Start:** flushes right away, then repeats: open for the flush period, wait, flush again.
- **Stop:** closes the valve immediately (even mid-flush) and stops the cycle.
- The two cycles have their own settings, but only one valve flushes at a time. If a flush comes due while the other valve is open (for example, Start pressed on both cards), it waits until the other valve has fully closed (`FILTER_TRAVEL_MS`, 10 s after the close command) and then starts; the card shows "Waiting — flushes when the other pre-filter closes". A manual `/flush` is refused while the other valve is open or still closing.
- **Changing the wait time while running:** the next flush is rescheduled from the end of the last one. If that time has already passed, it flushes right away.
- The **ESP32 runs the timer itself** and saves the settings in flash. The cycle keeps going if WiFi or the server goes down, and resumes after a reboot. After a reboot, the first flush comes one wait period later.

### Pond Drain (Web Page)

The **Pond Drain** card has:
- **Open:** opens fully.
- **Close:** closes fully.
- **Partial open:** 10%–90% in steps of 10.

Opening (fully or partly) asks for confirmation first. The card shows the position, and while the drain moves it shows "Moving to 30% open — now about 12%".

How partial open works: the valve has no position sensor, so the board **times** the motor. Full travel is `DRAIN_OPEN_MS` (9 s) when opening and `DRAIN_CLOSE_MS` (6.7 s) when closing, measured on 2026-11-05. A stopwatch close took 8 s, but timing 100% → 50% with 8 s overshot to about 40%, so the close time was lowered; full open and close still run 2 s past these times to reach the end stop. Opening to 30% from closed runs the motor for 30% of that, then switches to "hold" (relay 3 only). Moving from 30% to 60% runs it for another 30%, and so on. Fully open and fully closed run 2 s past the full travel time so the valve always reaches its end stop, which corrects any drift in the estimate.

Keep in mind that a ball valve's flow isn't proportional to how far it's open: 30% open passes much less than 30% of full flow.

**Already calibrated (2026-11-05).** To redo it after replacing the valve: from fully closed, press Open and time it until the valve's position indicator stops; then time Close the same way. Put the times in `DRAIN_OPEN_MS` and `DRAIN_CLOSE_MS` and reflash.

### Pond Fill (Web Page)

Pond Fill is **normally open**: drained water goes on to the tanks. The **Pond Fill** card has **Start Pond Fill** / **Stop Pond Fill** and a **Run time** of 1–24 hours (pick it before starting).

- **Start:** the Pond Drain opens **fully** first, then Pond Fill **closes**, so the water goes to the pond instead of the tanks. The tank sensors are ignored while it runs (no water reaches the tank). The card counts down the time left.
- **End** (run time up, Stop pressed, or any **Pond Drain** button pressed): Pond Fill **opens** first, then the Pond Drain goes back to its last web setting, under the tank sensors again (closed if the tank is full). Pressing a Pond Drain button sets that new drain setting.
- The board runs the timer itself, so a run ends on time even if WiFi or the server is down.
- **After a restart or power loss** any run ends: Pond Fill opens (logged "opened after restart" if it was closed) and the drain closes, as usual. Like the drain, a command is applied only once (`fill_cmd_seq`), so a reboot never restarts a run.
- Step-by-step diagram: [pond-fill-flow.md](pond-fill-flow.md).

### Storage Tank Drain (Web Page)

The **Storage Tank Drain** card has **Drain Tank** / **Stop draining** and a **Run time** of 10–120 minutes (pick it before starting).

- **Drain Tank:** the Pond Drain opens **fully**, then Pond Fill **closes**, so the spring water goes back into the pond instead of the tank. Once both have finished moving, the tank drain **opens**. The card counts down the time left.
- **End** (run time up, Stop pressed, or any **Pond Drain** button pressed): the tank drain **closes** first, then Pond Fill opens and the Pond Drain goes back to its last setting, as at the end of Pond Fill.
- Pond Fill and Storage Tank Drain can run together; Pond Fill only opens again once both have ended.
- **After a restart** the tank drain closes (logged "closed after restart" if it was open) and the run ends. Commands use `tank_drain_cmd_seq`, so a reboot never restarts a run.

### Tank Level Control

The board checks the two tank sensors itself, so this works even if WiFi or the server is down. Each reading must hold steady for 5 s before it counts (ripples and splashing).

- **Top sensor sees water** → the drain closes ("tank full" in the event log).
- **Water drops below the refill sensor** → the drain goes back to the **last setting from the web page** (Open, or 30%, etc.) and logs "tank below refill sensor". If the last setting was Close, it stays closed.
- **Between the two sensors** the drain stays as it is: closed if it was closed because the tank filled, otherwise open.
- **Pressing Open while the tank is full** doesn't open it now. The card shows "Closed — tank full, back to 30% open when it drops below the refill sensor", and it opens when the level drops.
- **Sensor fault:** top sensor wet but refill sensor dry can't happen with working sensors, so the drain is held closed and the card shows "tank sensor fault".

The card also shows the tank level: at top sensor / between sensors / below refill sensor.

**The sensors aren't wired yet, so `TANK_SENSORS` is `0` in the sketch and none of this section is active.** Without it the unconnected GPIO 34/35 would float and give random readings. Set it to `1` and reflash once both sensors are wired.

The low level and tank empty sensors have their own switch, `TANK_LOW_SENSORS`, which also needs `TANK_SENSORS` at `1`. They only show on the dashboard; no valve depends on them. Because a broken wire reads as water, a dead tank empty sensor would show the tank as not empty, so don't rely on it alone to protect the pump.

**After a restart or power loss the drain closes and stays closed**, even if it was open. A web command is applied only once: the server keeps a command counter (`drain_cmd_seq`), and the board saves the last one it applied in flash, so a reboot never replays an old "open". The board also saves its last position. If it was open when it restarted, it logs "closed after restart" in the event log.

### Talking to the Server

Unit E **reports to the server every 2 s** (`POST /api/filter_report.php`, Bearer key). The server's reply contains the cycle settings, the Pond Drain target and the Pond Fill run chosen on the web page, and the board applies them. So a change on the web page (like Start) reaches the board within about 2 s. Until then the card shows "Sending to Unit E…".

The board reaches the server through `paradisepond.tech` (Cloudflare), about 0.1–0.2 s per check-in. That means it depends on the internet connection. Using the Mac's LAN address (`http://192.168.1.128/irrigation`) instead would avoid that, but the macOS firewall currently blocks incoming LAN connections to Apache.

The server can't push to the board (see "Server cannot reach ESP32 directly" in `project-context.md`), so the board has to poll. The page shows Unit E as **offline** if it hasn't reported in 30 s.

| Server endpoint | Auth | Used by |
|-----------------|------|---------|
| `/api/filter_report.php` (POST) | `filter-flush` API key, only accepted for unit 5 | Unit E: sends status, gets settings |
| `/api/filter.php` (GET / POST) | Login session | Web page: reads status, changes flush settings |
| `/api/drain.php`, `/api/fill.php`, `/api/tank_drain.php` (POST) | Login session | Web page: Pond Drain, Pond Fill and Storage Tank Drain commands |

Settings are stored in the `settings` table as `filter1_cycle_enabled`, `filter1_flush_sec`, `filter1_wait_min` (and the same with `filter2_`). The last report is stored as `filter_last_report`.

### Event Log

Every valve open and close appears in **Valve Events — Last 48 Hours** on the dashboard, with the filter name, the action, and why it happened:

| Shown as | Meaning |
|----------|---------|
| flush cycle | The automatic cycle opened or closed the valve |
| cycle stopped | Stop flush cycle was pressed and closed the valve |
| local LAN command | `/flush` or `/close` was called directly on the board |
| web page — 30% open | Pond Drain moved from the web page (the % is shown for partial positions) |
| closed after restart | Pond Drain was open when the board restarted, so it closed |
| tank full | The tank's top sensor saw water, so the Pond Drain closed |
| tank below refill sensor | The tank dropped below the refill sensor, so the Pond Drain went back to its web-page setting |
| pond fill | A Pond Fill run started (drain opened fully, Pond Fill closed) |
| pond fill time ended | The run time ran out (Pond Fill opened, drain back to its setting) |
| storage tank drain | A Drain Tank run started (drain opened fully, Pond Fill closed, tank drain opened) |
| storage tank drain time ended | The run time ran out (tank drain closed, Pond Fill opened, drain back to its setting) |
| opened after restart | Pond Fill was closed when the board restarted, so it opened |

The board queues each open/close (up to 32) and sends them with its next report. Flushes are logged even if a check-in fails, and events from a WiFi outage are sent when it reconnects. The time shown is when the valve actually moved. Each event has a sequence number, so a report that's sent twice doesn't create duplicates.

Each valve has a row in the `zones` table (16 and 17 for the filters, 18 for the Pond Drain, 19 for Pond Fill, 20 for the Storage Tank Drain, all unit 5) so `valve_events` can refer to it. These ids are outside the 1–15 range, so they can't be opened from the zone controls or scheduled.

### Local Endpoints (LAN only, for testing)

| Endpoint | Method | Description |
|----------|--------|-------------|
| `/status` | GET | For each valve: state, flush time left, cycle settings, time to next flush. Plus uptime |
| `/flush?valve=V&seconds=N` | POST | Open valve V (1 or 2, default 1) fully for N seconds (plus the 8 s opening time), then close it automatically (default 30, max 300) |
| `/close?valve=V` | POST | Close valve V immediately (its cycle continues; next flush is one wait period later) |

Examples from a computer on the LAN:
```
curl http://192.168.1.47/status
curl -X POST "http://192.168.1.47/flush?valve=2&seconds=20"
curl -X POST "http://192.168.1.47/close?valve=2"
```

The valve **always** closes when the flush timer ends. `MAX_FLUSH_SEC` caps manual requests, and the cycle only accepts 10–120 s, so a bad command can't leave it open indefinitely.

---

## After Rewiring or Replacing a Part

Follow the build and test order in [unit-e-wiring.html](unit-e-wiring.html), one stage at a time. Afterwards, check the fail-safes:

1. Power on. The filter valves and the Storage Tank Drain stay closed, the Pond Drain drives closed and Pond Fill drives open.
2. `curl -X POST "http://192.168.1.47/flush?seconds=15"`. Relay 1 clicks and the valve opens, then closes after about 23 s (15 s plus the 8 s opening time).
3. Unplug the ESP32's VIN wire during a flush. The valve should close.

## Not Yet Done

- **Top and refill tank sensors:** test each sensor's output, wire the dividers to GPIO 34/35, set `TANK_SENSORS` to `1`, reflash, and check the card shows the right tank level.
- **Low level and tank empty sensors:** shown greyed out ("not fitted yet") on the dashboard diagram. Wire them to GPIO 36 and 39, set `TANK_LOW_SENSORS` to `1` and reflash. The firmware for them compiles but hasn't been tested on hardware. Still to choose: whether they should do anything beyond showing on the dashboard, such as protecting the pump.
- **Orival filter signals:** the Omnitrol 300's Mode (filtering / rinsing) and Alarm (pressure fault) dry contacts, planned for GPIO 18 and 19. Still to check: whether each contact is NO or NC, and the cable run.
- **Flushing when the pre-filter's pressure drop gets too high:** would need a pressure sensor.
