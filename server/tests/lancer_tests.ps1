param([switch]$Threads)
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
$programmes = [ordered]@{
    Valeurs = @('tests/test_valeurs.c', 'src/controleur/valeur.c')
    Battles = @('tests/test_battles.c', 'src/controleur/battle.c')
    Legitimations = @('tests/test_legitimations.c', 'src/controleur/valeur.c', 'src/controleur/legitimation.c')
    Erreurs = @('tests/test_erreurs.c', 'src/controleur/erreur.c')
    Controleur = @(
        'tests/test_controleur.c', 'src/controleur/controleur.c',
        'src/controleur/valeur.c', 'src/controleur/battle.c',
        'src/controleur/legitimation.c', 'src/controleur/inactivation.c'
    )
    Scenarios = @(
        'tests/support/simulation.c',
        'tests/scenarios.c', 'tests/scenarios_cartes.c',
        'tests/scenarios_battles.c', 'tests/scenarios_legitimations.c',
        'tests/scenarios_inactivation.c',
        'tests/support/crypto_simulation.c', 'src/sha256.c',
        'src/controleur/compte.c', 'src/controleur/valeur.c',
        'src/controleur/battle.c', 'src/controleur/legitimation.c',
        'src/controleur/inactivation.c'
    )
}

Push-Location (Join-Path $PSScriptRoot '..')
try {
    foreach ($nomTest in $programmes.Keys) {
        $executableTest = Join-Path ([System.IO.Path]::GetTempPath()) ('sae301-test-' + [guid]::NewGuid().ToString('N') + '.exe')
        try {
            $options = @('-std=c11', '-Wall', '-Wextra', '-Werror', '-pedantic', '-Itests/support', '-Iinclude')
            if ($nomTest -eq 'Scenarios') { $options += '-DSIMULATION_COMPTES' }
            if ($nomTest -eq 'Controleur' -or ($nomTest -eq 'Battles' -and $Threads)) { $options += '-DTEST_THREADS' }
            $sources = $sourcesCommunes + $programmes[$nomTest]
            Write-Host "Tests : $nomTest"
            & $cheminGcc @options @sources -o $executableTest
            if ($LASTEXITCODE -ne 0) { throw "Compilation echouee : $nomTest" }
            & $executableTest
            if ($LASTEXITCODE -ne 0) { throw "Tests echoues : $nomTest" }
        } finally {
            if (Test-Path -LiteralPath $executableTest) { Remove-Item -LiteralPath $executableTest }
        }
    }
} finally {
    Pop-Location
}
