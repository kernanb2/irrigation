<?php
// Logs: every valve that moved, by hand or automatically
require_once __DIR__ . '/../src/page.php';
pageTop('logs');
?>
    <!-- Event log -->
    <section class="panel">
      <button type="button" class="help-btn" onclick="showHelp('events', this)" title="What this card shows" aria-label="What this card shows">?</button>
      <div class="panel-header"><h2>Valve Events</h2></div>
      <div class="log-filters">
        <label>Period
          <select id="logDays" onchange="logFiltersChanged()">
            <option value="2">Last 48 hours</option>
            <option value="7">Last 7 days</option>
            <option value="30">Last 30 days</option>
            <option value="90">Last 90 days</option>
            <option value="0">All history</option>
          </select></label>
        <label>Zone or valve
          <select id="logZone" onchange="logFiltersChanged()"><option value="">All zones and valves</option></select></label>
        <label>By
          <select id="logBy" onchange="logFiltersChanged()"><option value="">Anyone</option></select></label>
        <button type="button" id="logClear" class="btn-link" onclick="clearLogFilters()" hidden>Clear filters</button>
      </div>
      <p id="logCount" class="auto-muted log-count" aria-live="polite">Loading…</p>
      <table id="eventsTable">
        <thead>
          <tr><th>Time</th><th>Zone</th><th>Action</th><th>Trigger</th><th>By</th></tr>
        </thead>
        <tbody></tbody>
      </table>
      <button type="button" id="logMore" class="btn-primary log-more" onclick="showMoreEvents()" hidden>Show more</button>
    </section>
<?php pageBottom();
