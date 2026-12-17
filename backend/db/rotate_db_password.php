<?php
// Give the website's MySQL login (irrigation_user) a new random password and save it in
// config/db_secrets.php. Nothing is shown and no MySQL admin password is needed: the
// login is allowed to change its own password. Run from a terminal:
//   php backend/db/rotate_db_password.php --check   only checks that it would work
//   php backend/db/rotate_db_password.php           changes it
// The site can miss a check-in or two for a couple of seconds; the units just try again.
if (php_sapi_name() !== 'cli') { die("CLI only\n"); }
require_once __DIR__ . '/../config/config.php';

$file = realpath(__DIR__ . '/../config') . '/db_secrets.php';
$temp = $file . '.new';

function connect(string $pass): PDO {
    return new PDO('mysql:host=' . DB_HOST . ';dbname=' . DB_NAME, DB_USER, $pass,
                   [PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION]);
}
function stop(string $msg): never { fwrite(STDERR, $msg . "\n"); exit(1); }

try { $db = connect(DB_PASS); }
catch (PDOException) { stop('Could not sign in with the password in db_secrets.php. Nothing was changed.'); }

if (!is_file($file) || !is_writable($file) || !is_writable(dirname($file))) stop("Can't write $file. Nothing was changed.");
if (fileowner($file) !== posix_geteuid()) stop("$file belongs to another user. Run this as its owner. Nothing was changed.");
if (file_exists($temp)) stop("$temp is left over from an earlier run and may hold the current password. Look at it first. Nothing was changed.");

if (in_array('--check', $argv, true)) { echo "Ready: signed in, and db_secrets.php can be replaced. Nothing was changed.\n"; exit; }
if (count($argv) > 1) stop('Unknown option. Use --check, or nothing to change the password.');

$new = 'Ir1-' . bin2hex(random_bytes(24));   // capital, small, digit and symbol, for strict servers

// Write the new file first, so the password is on disk before MySQL starts using it
umask(0077);   // readable by its owner only
$php = "<?php\n// Database password — git-ignored. Change it with backend/db/rotate_db_password.php.\ndefine('DB_PASS', '$new');\n";
if (file_put_contents($temp, $php) !== strlen($php)) { @unlink($temp); stop('Could not write the new file. Nothing was changed.'); }

$set = fn(string $pass) => $db->exec('ALTER USER USER() IDENTIFIED BY ' . $db->quote($pass));
try {
    $set($new);
} catch (PDOException $e) {
    unlink($temp);
    stop('MySQL refused the change (error ' . $e->getCode() . '). Nothing was changed.');
}
try {
    connect($new);
    if (!rename($temp, $file)) throw new RuntimeException('could not replace db_secrets.php');
} catch (Throwable $e) {
    try { $set(DB_PASS); unlink($temp); }
    catch (Throwable) { stop("The change failed part way. The new password is in $temp: rename that file to db_secrets.php."); }
    stop('The new password did not work, so the old one was put back.');
}

try { connect(DB_PASS); echo "Warning: the old password still works.\n"; exit(1); }
catch (PDOException) { echo "Done. The new password is saved and works, and the old one no longer does.\n"; }
