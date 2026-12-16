<?php
// Web UI — Logs page. GET, all optional:
//   days   2, 7, 30, 90 or 0 (= everything stored); default 2
//   zone   a zone id
//   by     an exact "By" value (sign-in name, Timed run, Pond automation, Unit A…)
//   limit  how many of the newest matches to return (default 200)
// Returns the events, how many match in all, and the choices for the two filters.
require_once __DIR__ . '/../../config/config.php';
require_once __DIR__ . '/../../src/Database.php';
require_once __DIR__ . '/../../src/Auth.php';

Auth::require();
header('Content-Type: application/json');

$text  = fn(string $k) => is_string($_GET[$k] ?? null) ? $_GET[$k] : '';
$days  = in_array($text('days'), ['0', '2', '7', '30', '90'], true) ? (int)$text('days') : 2;
$limit = max(1, min(5000, (int)($text('limit') ?: 200)));

$where = ['1 = 1'];
$args  = [];
if ($days)                 { $where[] = "e.executed_at >= NOW() - INTERVAL $days DAY"; }
if ($text('zone') !== '')  { $where[] = 'e.zone_id = ?';      $args[] = (int)$text('zone'); }
if ($text('by') !== '')    { $where[] = 'e.initiated_by = ?'; $args[] = $text('by'); }
$where = implode(' AND ', $where);

$db    = Database::get();
$count = $db->prepare("SELECT COUNT(*) FROM valve_events e WHERE $where");
$count->execute($args);

$rows = $db->prepare("
    SELECT e.*, z.name AS zone_name
    FROM valve_events e JOIN zones z ON z.id = e.zone_id
    WHERE $where
    ORDER BY e.executed_at DESC, e.id DESC
    LIMIT $limit
");
$rows->execute($args);

// Filter choices come from the whole log, so they don't change with the period
echo json_encode([
    'events' => $rows->fetchAll(),
    'total'  => (int)$count->fetchColumn(),
    'since'  => $db->query('SELECT MIN(executed_at) FROM valve_events')->fetchColumn() ?: null,
    'zones'  => $db->query('SELECT id, name FROM zones WHERE id IN (SELECT zone_id FROM valve_events) ORDER BY id')->fetchAll(),
    'by'     => $db->query("SELECT DISTINCT initiated_by FROM valve_events WHERE initiated_by <> '' ORDER BY initiated_by")->fetchAll(PDO::FETCH_COLUMN),
]);
