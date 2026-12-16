<?php
// Pond Graphics: the pond level graph and the live picture of the pond valves
require_once __DIR__ . '/../src/page.php';
pageTop('pond');
?>
    <!-- Unit D pond level (built once; polling only updates its text and graph) -->
    <div id="pondLevel" class="zone-grid"></div>

    <!-- Live plumbing picture (Unit E valves) -->
    <div id="pondDiagram" class="zone-grid"><div class="loading">Loading…</div></div>

    <script src="https://cdnjs.cloudflare.com/ajax/libs/Chart.js/4.4.1/chart.umd.min.js"></script>
<?php pageBottom();
