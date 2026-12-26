# Build bin/qoi-next-research/rate8-rice/refs.csv from the round6 screen.json reference streams.
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '../../../..')
$screen = Join-Path $repo 'research/qoi-next/realset/results/screen.json'
$rows = @((Get-Content -Raw $screen | ConvertFrom-Json).rows | Where-Object { $_.op -in 'qoi-enc','qoy-enc' } | ForEach-Object { [pscustomobject]@{ item = $_.item; layout = $_.layout; ref = [long]$_.stream_bytes } })
$outDir = Join-Path $repo 'bin/qoi-next-research/rate8-rice'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$rows | Export-Csv (Join-Path $outDir 'refs.csv') -NoTypeInformation
Write-Output ('refs=' + $rows.Count)
