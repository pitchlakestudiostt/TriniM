# Verify a built TriniM package against manifest.json (same job as SixM's Test-FreeroamPackage.ps1).
# Produces a non-zero exit if any file is missing or its SHA-256 differs.
param(
    [string]$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')),
    [string]$Manifest = $(Join-Path $Root 'manifest.json')
)
$ErrorActionPreference = 'Stop'

if (-not (Test-Path $Manifest)) { throw "manifest not found: $Manifest" }
$entries = Get-Content -LiteralPath $Manifest -Raw | ConvertFrom-Json

$bad = 0
foreach ($entry in $entries) {
    $path = Join-Path $Root $entry.file
    if (-not (Test-Path $path)) {
        Write-Host "missing: $($entry.file)" -ForegroundColor Red
        $bad++
        continue
    }
    $h = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToUpperInvariant()
    $expected = ([string]$entry.sha256).ToUpperInvariant()
    if ($h -ne $expected) {
        Write-Host "corrupt: $($entry.file) expected=$expected got=$h" -ForegroundColor Red
        $bad++
    }
}

if ($bad -gt 0) {
    Write-Host "`n$bad file(s) failed verification" -ForegroundColor Red
    exit 1
}
Write-Host "`nall files OK ($($entries.Count) checked)" -ForegroundColor Green
