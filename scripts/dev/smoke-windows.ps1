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

# L'accueil avec des jeux, dans le harnais (sans PC, l'application s'arrête à la première configuration) : la capture
# montre les jaquettes. Seulement là où Qt est installé, comme sur GitHub.
$drawn = $text
$qml = Get-ChildItem "$env:RUNNER_WORKSPACE\Qt\*\*\bin\qml.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
if ($qml) {
    $harness = Join-Path $PSScriptRoot '..\..\docs\ui\ambiant\harness' | Resolve-Path
    $homeLog = Join-Path $out 'journal-jeux.txt'
    $env:QT_FORCE_STDERR_LOGGING = '1'
    $view = Start-Process $qml.FullName -PassThru -RedirectStandardError $homeLog -ArgumentList '-I', "`"$harness\stubs`"",
        "`"$harness\Harness.qml`"", '--', 'view=HomeDemo', 'focus=2', 'drift=0', 'delay=6000', "out=$slash/accueil-jeux.png"
    if (-not $view.WaitForExit(60000)) { $view.Kill() }
    if (Test-Path $homeLog) { $drawn += Get-Content $homeLog -Encoding utf8 }
    if (-not (Test-Path (Join-Path $out 'accueil-jeux.png'))) { $drawn | Select-Object -Last 25; throw 'Accueil avec des jeux : aucune capture' }
}
# Un shader sans version Direct3D : jaquettes et fonds invisibles, sans autre erreur (jusqu'au 2026-12-29).
$shaders = $drawn | Select-String -Pattern 'No HLSL|shader compilation failed|Failed to build graphics pipeline'
if ($shaders) { $shaders | Select-Object -First 5; throw 'Des effets graphiques ne marchent pas sous Direct3D' }
"SMOKE OK ($Seconds s, fermé proprement, captures dans $out)"
