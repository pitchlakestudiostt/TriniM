# Produce manifest.json — every file under <Root> with its SHA-256, relative path and size.
# Matches SixM's manifest.json schema (array of {file, sha256}) so Test-Package.ps1 can verify.
param(
    [string]$Root,
    [string]$Out,
    [string[]]$Exclude = @('build','out','.git','.vs')
)
$ErrorActionPreference = 'Stop'
if (-not $Root) { $Root = Resolve-Path (Join-Path $PSScriptRoot '..') }
if (-not $Out)  { $Out  = Join-Path $Root 'manifest.json' }

$rootFull = (Resolve-Path $Root).Path.TrimEnd('\','/')
$entries = Get-ChildItem -LiteralPath $rootFull -Recurse -File -ErrorAction SilentlyContinue |
    Where-Object {
        $rel = $_.FullName.Substring($rootFull.Length).TrimStart('\','/').Replace('\','/')
        $first = $rel.Split('/')[0]
        $first -notin $Exclude -and $rel -ne 'manifest.json'
    } |
    ForEach-Object {
        $rel = $_.FullName.Substring($rootFull.Length).TrimStart('\','/').Replace('\','/')
        [pscustomobject]@{
            file   = $rel
            size   = $_.Length
            sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToUpperInvariant()
        }
    } | Sort-Object file

$entries | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath $Out -Encoding utf8
Write-Host "wrote $Out ($($entries.Count) files)"
