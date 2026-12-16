<?php
// Home: how the system works and what each page is for. Keep it in step with the
// rules in src/PondAutomation.php and src/TimedRuns.php and the Unit E firmware.
require_once __DIR__ . '/../src/page.php';
pageTop('home');
$manual = BASE_PATH . '/manual.php';
$auto   = BASE_PATH . '/automation.php';
$pond   = BASE_PATH . '/pond.php';
$logs   = BASE_PATH . '/logs.php';
?>
    <article class="guide">
      <h2>How the irrigation system works</h2>
      <p>This system waters the irrigation zones, keeps the pond full and looks after the storage tank. You can work every valve by hand, or let the automation do it on a schedule or by pond level.</p>

      <nav class="guide-links" aria-label="Pages">
        <a href="<?= $manual ?>"><b>Manual Control</b><span>Open and close valves, fill the pond, drain the tank</span></a>
        <a href="<?= $auto ?>"><b>Automated Control</b><span>Pond level rule, timed runs, zone watering, week schedule</span></a>
        <a href="<?= $pond ?>"><b>Pond Graphics</b><span>Pond level graph and a live picture of the pond valves</span></a>
        <a href="<?= $logs ?>"><b>Logs</b><span>Every valve that has moved, when and why</span></a>
      </nav>

      <section id="filling">
        <h3>Three ways to fill the pond</h3>
        <p>You can start any of these by hand, run it at set times, or have the pond level rule use it.</p>
        <div class="guide-table"><table>
          <thead><tr><th>Source</th><th>How the water gets in</th><th>By hand</th><th>Good to know</th></tr></thead>
          <tbody>
            <tr><td><b>Pond Fill</b></td><td>Into the <b>bottom of the pond</b>. Spring water is sent backwards through the open Pond Drain pipe.</td><td>1–24 hours</td><td>The storage tank gets no spring water while it runs.</td></tr>
            <tr><td><b>Creek</b></td><td>Through the Creek Source valve (Zone 1).</td><td>Up to 1 hour each time</td><td>Automation can run it for longer.</td></tr>
            <tr><td><b>Pond Fountain</b></td><td>Through the fountain valve (Zone 21).</td><td>Up to 1 hour each time</td><td>Automation can run it for longer.</td></tr>
          </tbody>
        </table></div>
        <p class="guide-note"><b>All three need water arriving from the spring.</b> Opening a valve doesn't make water. If the spring isn't flowing, the valve still opens and shows as open, but the pond won't rise. Nothing in the system measures the flow, so check the pond level graph to see whether a fill is working.</p>
      </section>

      <section id="manual">
        <h3>Manual control</h3>
        <p>The <a href="<?= $manual ?>">Manual Control</a> page has a card for each valve. It shows whether the valve is open and has the buttons to change it.</p>
        <ul>
          <li><b>Zones, Creek and Pond Fountain:</b> Open runs the valve for up to 1 hour, and Close stops it sooner.</li>
          <li><b>Pond Drain:</b> opens fully, closes, or opens partway (10–90%). Open, it lets pond water join the spring water on its way to the storage tank.</li>
          <li><b>Pond Fill:</b> pick 1–24 hours and press Start Pond Fill. It moves the Pond Drain for you and puts it back at the end.</li>
          <li><b>Storage Tank Drain:</b> pick 10–120 minutes and press Drain Tank. Spring water goes to the pond while the tank empties.</li>
          <li><b>Pre-filters:</b> start or stop each filter's flush cycle, and set how long it flushes and how long it waits in between. Once started, the cycle keeps repeating, even with Auto Mode off.</li>
        </ul>
        <p>Manual control works whether Auto Mode is on or off.</p>
      </section>

      <section id="automated">
        <h3>Automated control</h3>
        <p>The rules are on the <a href="<?= $auto ?>">Automated Control</a> page. <b>Auto Mode</b>, at the top of that page, is the main switch: with it off, none of these rules run. Each rule also has its own switch.</p>
        <ul>
          <li><b>Pond level:</b> fills the pond when it gets low. See <a href="#level">below</a>.</li>
          <li><b>Timed runs:</b> run Pond Fill, the Creek or the Pond Fountain at set times on the days you pick, for 20 minutes to 6 hours.</li>
          <li><b>Zone watering:</b> waters Zones 22–24 the same way. It can skip a start when the soil is already wet.</li>
        </ul>
        <p>The same page shows the <b>Week Schedule</b>, with every timed run over the next 7 days. To see what actually ran, look at the <a href="<?= $logs ?>">Logs</a> page: it lists every valve that has moved, by hand or automatically, and you can filter it by period, zone, or who asked for it.</p>
        <h4>When you step in by hand</h4>
        <ul>
          <li>If you stop a timed run, it stays stopped until its next start time.</li>
          <li>If you stop a fill that the pond level rule started, the rule starts it again within about a minute. To stop it for good, switch the rule off.</li>
        </ul>
      </section>

      <section id="level">
        <h3>Pond level: monitoring and automation</h3>
        <p>An ultrasonic sensor above the pond measures the distance down to the water once a minute. The graph on the <a href="<?= $pond ?>#pondLevel">Pond Graphics</a> page shows the last 24 hours, 7 days or 30 days, and the trend in inches per day, so you can see slow losses such as evaporation.</p>
        <p>Levels are measured from <b>normal</b>, which means full. When the pond is where you want it, press <b>Set current level as normal</b>. Do it again whenever the sensor is mounted or moved, because the rule below depends on it.</p>
        <p>With the <b>Pond level</b> rule on:</p>
        <ul>
          <li><b>Filling:</b> when the pond drops a set amount below full (0.5 to 6 inches), it starts the source you picked: Pond Fill, the Creek or the Pond Fountain. It stops when the pond is full again.</li>
          <li><b>Low water mark:</b> if the pond drops further (2 to 24 inches below full), it closes the Pond Drain so the storage tank stops taking pond water. The drain goes back to where it was once the pond is half an inch above the mark.</li>
          <li><b>Override:</b> lets the pond go below the low water mark. The rule then leaves the Pond Drain alone.</li>
        </ul>
        <p>The rule uses the average of the last 3 hours, so ripples can't start or stop a fill. That also means it reacts slowly to a real change.</p>
      </section>

      <section id="valves">
        <h3>How the pond valves work</h3>
        <p>The pipe from the bottom of the pond runs through the <b>Pond Drain</b> valve to a T, where the spring water joins. From there the <b>Pond Fill</b> valve leads to the pre-filters and the storage tank. Those two valves decide where the water goes:</p>
        <div class="guide-table"><table>
          <thead><tr><th>Pond Drain</th><th>Pond Fill</th><th>What happens</th></tr></thead>
          <tbody>
            <tr><td>Closed</td><td>Open</td><td><b>Normal.</b> Spring water goes to the storage tank.</td></tr>
            <tr><td>Open</td><td>Open</td><td><b>Using pond water.</b> Pond and spring water both go to the storage tank.</td></tr>
            <tr><td>Open</td><td>Closed</td><td><b>Filling the pond.</b> Spring water runs back up the drain pipe into the bottom of the pond.</td></tr>
          </tbody>
        </table></div>
        <p class="guide-note"><b>The name can be confusing:</b> the Pond Fill valve is <b>closed</b> while the pond fills. Closing it is what turns the spring water back toward the pond.</p>
        <p>The picture on the <a href="<?= $pond ?>#pondDiagram">Pond Graphics</a> page shows this live. Valves are green when open, red when closed and orange while moving. Moving blue lines show where the valves are sending water.</p>
      </section>

      <section id="offline">
        <h3>If the WiFi, the server or the power goes out</h3>
        <ul>
          <li><b>WiFi or server:</b> every run has an end time stored on its own control unit, so valves still close on time.</li>
          <li><b>A control unit restarts:</b> its run ends. Zone valves, the Pond Drain and the Storage Tank Drain close, and Pond Fill opens, which is its normal position.</li>
          <li><b>Valve power:</b> the pond and tank valves need power to move, so if it fails they stay where they are until it's back.</li>
        </ul>
        <p>The <b>Unit A–E</b> labels at the top of each page turn red when a unit hasn't checked in.</p>
      </section>

      <section id="not-yet">
        <h3>Not installed yet</h3>
        <ul>
          <li><b>Storage tank level sensors.</b> Until they're fitted, the Pond Drain does <b>not</b> close by itself when the tank is full.</li>
          <li><b>Soil sensors for Zones 2–5, 23 and 24.</b> Ignore the moisture shown for these zones, and set watering for 23 and 24 to "never skip".</li>
          <li><b>Units B and C</b> (Zones 6–15), so they show as offline.</li>
        </ul>
      </section>
    </article>
<?php pageBottom();
