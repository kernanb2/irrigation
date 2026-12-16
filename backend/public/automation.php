<?php
// Automated Control: the rules and the week they add up to
require_once __DIR__ . '/../src/page.php';
pageTop('automation');
?>
    <!-- Rules are built once; polling only updates their status -->
    <section class="panel" id="automationPanel">
      <div class="panel-header"><h2>Automation</h2></div>
      <div id="automationNote" class="auto-note hidden"></div>
      <div id="automationRules" class="auto-rules"><div class="loading">Loading…</div></div>
    </section>

    <!-- Week schedule: the timed runs and zone watering laid out over the next 7 days -->
    <section class="panel" id="schedulePanel">
      <button type="button" class="help-btn" onclick="showHelp('schedule', this)" title="What this card shows" aria-label="What this card shows">?</button>
      <div class="panel-header"><h2>Week Schedule</h2></div>
      <div id="weekSchedule"><div class="loading">Loading…</div></div>
    </section>
<?php pageBottom();
