# Collect environment, font and tool hashes for research/qoi-next/ui-control/results/env.txt.
Push-Location (Join-Path $PSScriptRoot '../../..')
try {
$ErrorActionPreference = 'Stop'
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add('generated_utc: ' + [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ'))
$lines.Add('host_os: ' + [System.Environment]::OSVersion.VersionString)
$lines.Add('cpu: ' + ((Get-CimInstance Win32_Processor | Select-Object -First 1).Name))
$lines.Add('logical_processors: ' + [Environment]::ProcessorCount)
$lines.Add('powershell: ' + $PSVersionTable.PSVersion.ToString())
$py = 'bin/qoi-next-research/ui-control-venv/Scripts/python.exe'
$lines.Add('python: ' + ((& $py --version 2>&1) -join ' '))
$lines.Add('pillow: ' + ((& $py -c 'import PIL; print(PIL.__version__)') -join ' '))
$lines.Add('numpy: ' + ((& $py -c 'import numpy; print(numpy.__version__)') -join ' '))
$lines.Add('gxx_wsl: ' + ((wsl bash -lc 'g++ --version | head -1') -join ' '))
$lines.Add('git_head: ' + ((git rev-parse HEAD) -join ''))
$base = 'bin/qoi-next-research/data/round7/build/holdout_baseline'
$lines.Add('baseline_binary: ' + $base + ' sha256=' + (Get-FileHash $base -Algorithm SHA256).Hash.ToLower())
foreach ($f in @('segoeui.ttf','seguisb.ttf','segoeuib.ttf','consola.ttf','segmdl2.ttf','msyh.ttc','msyhbd.ttc')) {
    $p = Join-Path 'C:/Windows/Fonts' $f
    $lines.Add('font: ' + $f + ' sha256=' + (Get-FileHash $p -Algorithm SHA256).Hash.ToLower())
}
foreach ($f in @('render_ui.py','UiMeasure.cs','measure.ps1','summarize.py','validate.py','make_baseline_tsv.py')) {
    $lines.Add('script_sha256: ' + $f + ' ' + (Get-FileHash (Join-Path 'research/qoi-next/ui-control' $f) -Algorithm SHA256).Hash.ToLower())
}
$lines | Set-Content 'research/qoi-next/ui-control/results/env.txt' -Encoding utf8
Write-Output 'env.txt written'
} finally { Pop-Location }
