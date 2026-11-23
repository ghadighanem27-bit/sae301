param([switch]$Scenarios)
& (Join-Path $PSScriptRoot 'lancer_tests.ps1') -Cible Simulation -Scenarios:$Scenarios
