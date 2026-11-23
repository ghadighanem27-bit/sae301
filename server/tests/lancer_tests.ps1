param(
    [ValidateSet('Tous', 'Simulation', 'Legitimations', 'Battles', 'Valeurs')]
    [string]$Cible = 'Tous',
    [switch]$Scenarios,
    [switch]$Threads
)
$ErrorActionPreference = 'Stop'
$compilateur = Get-Command gcc -ErrorAction SilentlyContinue
if ($compilateur) {
    $cheminGcc = $compilateur.Source
} elseif (Test-Path -LiteralPath 'C:/Program Files/CodeBlocks/MinGW/bin/gcc.exe') {
    $cheminGcc = 'C:/Program Files/CodeBlocks/MinGW/bin/gcc.exe'
} else {
    throw 'GCC introuvable. Installer GCC ou ajouter son dossier au PATH.'
}

$sourcesCommunes = @(
    'tests/support/dependances.c',
    'src/controleur/carte.c',
    'src/controleur/recommandation.c'
)
$programmes = @{
    Valeurs = @('tests/test_valeurs.c', 'src/controleur/valeur.c')
    Battles = @('tests/test_battles.c', 'src/controleur/battle.c')
    Legitimations = @('tests/test_legitimations.c', 'src/controleur/valeur.c', 'src/controleur/legitimation.c')
    Simulation = @(
        'tests/simulation_battles.c', 'tests/support/simulation.c',
        'tests/scenarios.c', 'tests/scenarios_cartes.c',
        'tests/scenarios_battles.c', 'tests/scenarios_legitimations.c',
        'tests/support/crypto_simulation.c', 'src/sha256.c',
        'src/controleur/compte.c', 'src/controleur/valeur.c',
        'src/controleur/battle.c', 'src/controleur/legitimation.c'
    )
}
$cibles = if ($Cible -eq 'Tous') { @('Valeurs', 'Battles', 'Legitimations', 'Simulation') } else { @($Cible) }

Push-Location (Join-Path $PSScriptRoot '..')
try {
    foreach ($nomTest in $cibles) {
        $executableTest = Join-Path ([System.IO.Path]::GetTempPath()) ('sae301-test-' + [guid]::NewGuid().ToString('N') + '.exe')
        try {
            $options = @('-std=c11', '-Wall', '-Wextra', '-Werror', '-pedantic', '-Itests/support', '-Iinclude')
            if ($nomTest -eq 'Simulation') { $options += '-DSIMULATION_COMPTES' }
            if ($nomTest -eq 'Battles' -and $Threads) { $options += '-DTEST_THREADS' }
            $sources = $sourcesCommunes + $programmes[$nomTest]
            Write-Host "Tests : $nomTest"
            & $cheminGcc @options @sources -o $executableTest
            if ($LASTEXITCODE -ne 0) { throw "Compilation echouee : $nomTest" }
            if ($nomTest -eq 'Simulation' -and ($Scenarios -or $Cible -eq 'Tous')) {
                & $executableTest --scenarios
            } else {
                & $executableTest
            }
            if ($LASTEXITCODE -ne 0) { throw "Tests echoues : $nomTest" }
        } finally {
            if (Test-Path -LiteralPath $executableTest) { Remove-Item -LiteralPath $executableTest }
        }
    }
} finally {
    Pop-Location
}
