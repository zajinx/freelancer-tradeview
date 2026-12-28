# Shallow-clones the small reference repositories into .\reference (git-ignored).
# Study material only: nothing here is built or linked into TradeView.
# FLUF is AGPL-3.0 - read it, do not copy from it.
# The main FLHDE repository (about 9 GB) is deliberately not included.

$root = Join-Path (Split-Path -Parent $PSScriptRoot) 'reference'
New-Item -ItemType Directory -Force -Path $root | Out-Null

$repos = @(
    'FLHDE/VersionText',
    'FLHDE/VC6-FL-Plugin',
    'FLHDE/DelayDisplay',
    'FLHDE/HudShift',
    'FLHDE/flplusplus',
    'FLHDE/freelancer-hd-edition-installer',
    'BC46/FLSharp',
    'TheStarport/FLUF'
)

foreach ($repo in $repos) {
    $dest = Join-Path $root ($repo -replace '/', '__')

    if (Test-Path $dest) {
        Write-Host "skip   $repo (already in reference\)"
        continue
    }

    Write-Host "clone  $repo"
    git clone --depth 1 --quiet "https://github.com/$repo.git" $dest

    if ($LASTEXITCODE -ne 0) {
        Write-Warning "clone failed: $repo"
    }
}

Write-Host "Done. Reference sources are in $root"
