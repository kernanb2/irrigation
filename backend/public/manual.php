<?php
// Manual Control: every valve that can be worked by hand
require_once __DIR__ . '/../src/page.php';
pageTop('manual');
?>
    <!-- Units A–D zones -->
    <div id="zoneGrid" class="zone-grid">
      <div class="loading">Loading zones…</div>
    </div>

    <!-- Unit E (rendered separately so polling doesn't reset an open dropdown) -->
    <div id="extraUnits" class="zone-grid"></div>
<?php pageBottom();
