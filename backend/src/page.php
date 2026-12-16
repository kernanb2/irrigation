<?php
// Shared top and bottom of every signed-in page: header with the tabs, status bar,
// "?" help box and scripts. A page calls pageTop('manual') … pageBottom().
require_once __DIR__ . '/../config/config.php';
require_once __DIR__ . '/Database.php';
require_once __DIR__ . '/Auth.php';

const PAGES = [   // key => [file, tab label]
    'home'       => ['',               'Home'],
    'manual'     => ['manual.php',     'Manual Control'],
    'automation' => ['automation.php', 'Automated Control'],
    'pond'       => ['pond.php',       'Pond Graphics'],
    'logs'       => ['logs.php',       'Logs'],
];

function pageTop(string $current): void {
    Auth::require();
    $pub = __DIR__ . '/../public';
    ?>
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title><?= ($current === 'home' ? '' : PAGES[$current][1] . ' — ') . APP_NAME ?></title>
  <link rel="stylesheet" href="<?= BASE_PATH ?>/css/style.css?v=<?= filemtime("$pub/css/style.css") ?>">
</head>
<body>
  <header>
    <div class="header-inner">
      <h1>Irrigation Controller</h1>
      <div class="header-right">
        <span class="user-label"><?= htmlspecialchars(Auth::user() ?? '') ?></span>
        <span id="clock"></span>
        <a href="<?= BASE_PATH ?>/logout.php" class="btn-logout">Sign Out</a>
      </div>
    </div>
    <nav class="tabs" aria-label="Pages">
<?php foreach (PAGES as $key => [$file, $label]): ?>
      <a href="<?= BASE_PATH ?>/<?= $file ?>"<?= $key === $current ? ' class="active" aria-current="page"' : '' ?>><?= $label ?></a>
<?php endforeach; ?>
    </nav>
  </header>

  <main>
    <div class="status-bar">
      <div class="status-item">
        <span class="label">Auto Mode</span>
<?php if ($current === 'automation'): ?>
        <label class="toggle">
          <input type="checkbox" id="autoToggle" aria-label="Auto Mode">
          <span class="slider"></span>
        </label>
<?php else: ?>
        <a id="autoState" href="<?= BASE_PATH ?>/automation.php" title="Change it on the Automated Control page">—</a>
<?php endif; ?>
      </div>
      <div class="status-item">
        <span class="label">Last Update</span>
        <span id="lastUpdate">—</span>
      </div>
      <div id="unitStatus" class="unit-pills"></div>
    </div>
<?php
}

function pageBottom(): void {
    $pub = __DIR__ . '/../public';
    ?>
  </main>

  <!-- "?" help box: one for the whole page, filled from CARD_HELP in app.js -->
  <div id="helpModal" class="modal hidden" onclick="if (event.target === this) closeHelp()">
    <div class="modal-box help-box" role="dialog" aria-modal="true" aria-labelledby="helpTitle">
      <h3 id="helpTitle"></h3>
      <div id="helpBody" class="help-body"></div>
      <div class="modal-actions"><button type="button" id="helpClose" onclick="closeHelp()">Close</button></div>
    </div>
  </div>

  <script>const BASE = '<?= BASE_PATH ?>';</script>
  <script src="<?= BASE_PATH ?>/js/app.js?v=<?= filemtime("$pub/js/app.js") ?>"></script>
</body>
</html>
<?php
}
