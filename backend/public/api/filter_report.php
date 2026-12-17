<?php
// Called by Unit E every 2 seconds — API key auth, no session required.
// Stores the unit's status and valve events, and replies with the desired flush cycles,
// Pond Drain target, Pond Fill run and Storage Tank Drain run.
require_once __DIR__ . '/../../config/config.php';
require_once __DIR__ . '/../../src/Database.php';
require_once __DIR__ . '/../../src/Auth.php';
require_once __DIR__ . '/../../src/FilterFlush.php';
require_once __DIR__ . '/../../src/PondDrain.php';
require_once __DIR__ . '/../../src/PondFill.php';
require_once __DIR__ . '/../../src/TankDrain.php';
require_once __DIR__ . '/../../src/TimedRuns.php';

header('Content-Type: application/json');

if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
     echo json_encode(['error' => 'Method not allowed']); exit;
}

$device = Auth::apiDevice();
if (!$device || $device['unit_id'] !== FilterFlush::UNIT_ID) {
     echo json_encode(['error' => 'Unauthorized']); exit;
}

$body = json_decode(file_get_contents('php://input'), true) ?? [];
$db   = Database::get();

// Use IP from payload (REMOTE_ADDR is Cloudflare's proxy)
$ip = filter_var($body['ip'] ?? '', FILTER_VALIDATE_IP) ?: null;
$db->prepare("UPDATE units SET last_seen = NOW(), ip_address = COALESCE(?, ip_address) WHERE id = ?")
   ->execute([$ip, FilterFlush::UNIT_ID]);

// Latest status per filter, and keep zones.valve_state in step with the hardware
$filters    = [];
$stateStmt  = $db->prepare("
    UPDATE zones SET valve_state = ?, last_state_change = IF(valve_state = ?, last_state_change, NOW())
    WHERE id = ?
");
foreach (FilterFlush::ZONE_IDS as $n => $zoneId) {
    $f = $body['filters'][$n - 1] ?? null;
    if (!is_array($f)) { $filters[] = null; continue; }

    $valve = ($f['valve'] ?? '') === 'open' ? 'open' : 'closed';
    $filters[] = [
        'valve'             => $valve,
        'flush_remaining_s' => (int)($f['flush_remaining_s'] ?? 0),
        'cycle_enabled'     => (bool)($f['cycle_enabled'] ?? false),
        'flush_sec'         => (int)($f['flush_sec'] ?? 0),
        'wait_min'          => (int)($f['wait_min'] ?? 0),
        'next_flush_in_s'   => isset($f['next_flush_in_s']) ? (int)$f['next_flush_in_s'] : null,
        'waiting'           => (bool)($f['waiting'] ?? false),   // due, but the other valve is flushing
    ];
    $stateStmt->execute([$valve, $valve, $zoneId]);
}

// Pond Drain status
$drain = null;
if (is_array($body['drain'] ?? null)) {
    $d     = $body['drain'];
    $drain = [
        'position_pct' => max(0, min(100, (int)($d['position_pct'] ?? 0))),
        'target_pct'   => max(0, min(100, (int)($d['target_pct'] ?? 0))),
        'moving'       => (bool)($d['moving'] ?? false),
        'seq'          => (int)($d['seq'] ?? 0),
        'user_pct'     => max(0, min(100, (int)($d['user_pct'] ?? 0))),
        'tank'         => is_array($d['tank'] ?? null) ? [
            'top_wet'    => (bool)($d['tank']['top_wet'] ?? false),
            'refill_wet' => (bool)($d['tank']['refill_wet'] ?? false),
        ] + (array_key_exists('low_wet', $d['tank']) ? [   // low level + tank empty sensors, once fitted
            'low_wet'    => (bool)$d['tank']['low_wet'],
            'empty_wet'  => (bool)($d['tank']['empty_wet'] ?? false),
        ] : []) + [
            'full'       => (bool)($d['tank']['full'] ?? false),
            'fault'      => (bool)($d['tank']['fault'] ?? false),
        ] : null,
    ];
    $drainState = $drain['position_pct'] > 0 || $drain['moving'] ? 'open' : 'closed';
    $stateStmt->execute([$drainState, $drainState, PondDrain::ZONE_ID]);
}

// Pond Fill status (normally open)
$fill = null;
if (is_array($body['fill'] ?? null)) {
    $p    = $body['fill'];
    $fill = [
        'valve'       => ($p['valve'] ?? '') === 'closed' ? 'closed' : 'open',
        'moving'      => (bool)($p['moving'] ?? false),
        'active'      => (bool)($p['active'] ?? false),
        'hours'       => (int)($p['hours'] ?? 0),
        'remaining_s' => max(0, (int)($p['remaining_s'] ?? 0)),
        'seq'         => (int)($p['seq'] ?? 0),
    ];
    $stateStmt->execute([$fill['valve'], $fill['valve'], PondFill::ZONE_ID]);
    PondFill::runEnded($fill);
}

// Storage Tank Drain status (normally closed)
$tankDrain = null;
if (is_array($body['tank_drain'] ?? null)) {
    $t         = $body['tank_drain'];
    $tankDrain = [
        'valve'       => ($t['valve'] ?? '') === 'open' ? 'open' : 'closed',
        'moving'      => (bool)($t['moving'] ?? false),
        'active'      => (bool)($t['active'] ?? false),
        'minutes'     => (int)($t['minutes'] ?? 0),
        'remaining_s' => max(0, (int)($t['remaining_s'] ?? 0)),
        'seq'         => (int)($t['seq'] ?? 0),
    ];
    $stateStmt->execute([$tankDrain['valve'], $tankDrain['valve'], TankDrain::ZONE_ID]);
    TankDrain::runEnded($tankDrain);
}

$db->prepare("
    INSERT INTO settings (key_name, value) VALUES ('filter_last_report', ?)
    ON DUPLICATE KEY UPDATE value = VALUES(value)
")->execute([json_encode(['filters' => $filters, 'drain' => $drain, 'fill' => $fill, 'tank_drain' => $tankDrain, 'uptime_s' => (int)($body['uptime_s'] ?? 0),
    'restart' => isset($body['restart']) ? substr((string)$body['restart'], 0, 20) : null,   // why it last started 'rssi' => isset($body['rssi']) ? (int)$body['rssi'] : null,
    'bssid' => isset($body['bssid']) ? substr((string)$body['bssid'], 0, 17) : null])]);

// A logging failure must never block the reply — the unit needs it to get Start/Stop
if (!empty($body['events']) && is_array($body['events'])) {
    try {
        FilterFlush::logEvents($body['events'], (string)($body['boot_id'] ?? ''));
    } catch (Throwable $e) {
        error_log('Unit E event logging failed: ' . $e->getMessage());
    }
}

// Timed runs use the check-ins as their clock (at most one check every 20 s). Before
// the reply, so a Pond Fill they start or stop goes out with it.
try {
    TimedRuns::tick();
} catch (Throwable $e) {
    error_log('Timed runs failed: ' . $e->getMessage());
}

echo json_encode([
    'filters' => array_values(FilterFlush::desiredAll()),
    'drain'   => PondDrain::desired(),
    'fill'    => PondFill::desired(),
    'tank_drain' => TankDrain::desired(),
]);
