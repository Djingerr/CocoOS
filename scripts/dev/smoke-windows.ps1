# Essai de CocoOS sur Windows : lance l'exe, attend, capture sa fenêtre, la ferme, relit son journal.
#   pwsh scripts/dev/smoke-windows.ps1 <CocoOS.exe> [secondes]
# Résultats dans smoke\ : journal.txt et les captures. Équivalent Linux : smoke.sh.
param([Parameter(Mandatory)][string]$Exe, [int]$Seconds = 25)
$ErrorActionPreference = 'Stop'
$exePath = (Resolve-Path $Exe).Path
$out = (New-Item -ItemType Directory -Force smoke).FullName
$log = Join-Path $out 'journal.txt'
$slash = $out -replace '\\', '/'
$env:COCOOS_BOOT_SPEED = '4'
$env:COCOOS_SHOT = "8000:$slash/accueil-8s.png,16000:$slash/accueil-16s.png"

# (la sortie d'erreur redirigée : sinon le journal part dans le dossier temporaire)
$app = Start-Process $exePath -WorkingDirectory (Split-Path $exePath) -PassThru -RedirectStandardError $log
$null = $app.Handle     # sans quoi ExitCode reste vide
$stopped = $app.WaitForExit($Seconds * 1000)
# On ferme la fenêtre comme un utilisateur : CocoOS doit s'arrêter tout seul.
$closed = $stopped -or ($app.CloseMainWindow() -and $app.WaitForExit(10000))
if (-not $closed) { $app.Kill(); $app.WaitForExit() }

$text = if (Test-Path $log) { Get-Content $log -Encoding utf8 } else { @() }
$text | Select-Object -Last 60
if ($stopped) { throw "CocoOS s'est arrêté seul (code $($app.ExitCode))" }
if (-not $closed) { throw 'La fenêtre fermée, CocoOS tourne encore après 10 s' }
if ($app.ExitCode -ne 0) { throw "CocoOS s'est mal fermé (code $($app.ExitCode))" }
$errors = $text | Select-String -Pattern '\.qml:\d+.*(Error|is not defined|Cannot assign|not installed|Non-existent)'
if ($errors) { $errors | Select-Object -First 25; throw 'Erreurs QML' }
if (-not ($text | Select-String -SimpleMatch '[console-ui]')) { throw "Aucune trace de l'interface console dans le journal" }
if (-not (Get-ChildItem $out -Filter *.png)) { throw 'Aucune capture : la fenêtre ne s''est pas affichée' }
"SMOKE OK ($Seconds s, fermé proprement, captures dans $out)"
