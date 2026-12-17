<?php
// Who asked Unit E to do something, for the "By" column of the valve log. The unit only
// reports why a valve moved (a pond fill started, a web command…), not who asked, so the
// server remembers the latest person or rule for each kind of command and logEvents()
// in FilterFlush.php looks it up when the move is reported a few seconds later.
class UnitECommand {
    // Event reason from the unit => the kind of command behind it. Reasons not listed
    // (flush cycle, tank full, time ended, restart) are the unit's own doing.
    //   web = a Pond Drain move, or stopping a Pond Fill or Drain Tank run
    const REASONS = ['fill' => 'fill', 'tank_drain' => 'tank_drain', 'web' => 'web', 'stop' => 'stop'];

    // $kind: fill, tank_drain, web, stop1 or stop2 (flush cycle stopped, by filter)
    public static function record(string $kind, string $by): void {
        Database::get()->prepare("
            INSERT INTO settings (key_name, value) VALUES (?, ?)
            ON DUPLICATE KEY UPDATE value = VALUES(value)
        ")->execute(["unit_e_by_$kind", $by]);
    }

    // Who was behind an event, or null if the unit did it by itself or nobody is recorded.
    // $n is the device number in the event (1 and 2 are the pre-filters)
    public static function who(string $reason, int $n): ?string {
        $kind = self::REASONS[$reason] ?? null;
        if ($kind === null) return null;
        $stmt = Database::get()->prepare("SELECT value FROM settings WHERE key_name = ?");
        $stmt->execute(['unit_e_by_' . $kind . ($kind === 'stop' ? $n : '')]);
        return $stmt->fetchColumn() ?: null;
    }
}
