# Rebuild the round-8 ui-control experiment end to end.
# Requires: pwsh 7, uv (creates ignored bin/qoi-next-research/ui-control-venv),
# WSL Linux with the prebuilt round-7 upstream reference encoder at
# bin/qoi-next-research/data/round7/build/holdout_baseline.
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '../../..')
try {
    $root = (Get-Location).Path
    $py = 'bin/qoi-next-research/ui-control-venv/Scripts/python.exe'
    if (-not (Test-Path $py)) {
        uv venv bin/qoi-next-research/ui-control-venv --python 3.12
        uv pip install --python $py pillow numpy
    }
    & $py research/qoi-next/ui-control/render_ui.py
    if ($LASTEXITCODE -ne 0) { throw 'render failed' }
    & $py research/qoi-next/ui-control/make_baseline_tsv.py
    if ($LASTEXITCODE -ne 0) { throw 'tsv failed' }
    $wslRoot = '/mnt/' + $root.Substring(0, 1).ToLower() + ($root.Substring(2) -replace '\\', '/')
    wsl bash -lc "cd '$wslRoot' && ./bin/qoi-next-research/data/round7/build/holdout_baseline --tsv bin/qoi-next-research/data/round8/ui_control/baseline_streams.tsv --out bin/qoi-next-research/data/round8/ui_control/upstream_baseline.csv > bin/qoi-next-research/data/round8/ui_control/upstream_baseline.log 2>&1"
    if ($LASTEXITCODE -ne 0) { throw 'upstream baseline failed' }
    Copy-Item 'bin/qoi-next-research/data/round8/ui_control/upstream_baseline.csv' 'research/qoi-next/ui-control/results/upstream_baseline.csv' -Force
    Copy-Item 'bin/qoi-next-research/data/round8/ui_control/upstream_baseline.log' 'research/qoi-next/ui-control/results/upstream_baseline.log' -Force
    pwsh -NoProfile -File research/qoi-next/ui-control/measure.ps1 -Mode both
    if ($LASTEXITCODE -ne 0) { throw 'measure failed' }
    & $py research/qoi-next/ui-control/summarize.py
    if ($LASTEXITCODE -ne 0) { throw 'summarize failed' }
    & $py research/qoi-next/ui-control/validate.py
    if ($LASTEXITCODE -ne 0) { throw 'validate failed' }
    pwsh -NoProfile -File research/qoi-next/ui-control/collect_env.ps1
} finally { Pop-Location }
