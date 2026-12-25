# Rebuild and rerun the QOI Next CUDA round-3 workflow (data, build, 3 rounds, tables).
# Usage: pwsh -NoProfile -File research/qoi-next/cuda-round3/run_all.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
Set-Location $root

# 1. Regenerate raw frames and dict=none/direct/fifo streams in WSL with the frozen prototype.
$wslRoot = (& wsl.exe wslpath -a -u ($root -replace '\\', '/')).Trim()
wsl.exe -- bash -lc "cd '$wslRoot' && bash research/qoi-next/cuda-round3/build_data.sh"
if ($LASTEXITCODE -ne 0) { throw 'round3 data generation failed' }
Copy-Item 'bin\qoi-next-research\cuda-round3\data\manifest.json' 'research\qoi-next\cuda-round3\results\manifest.json' -Force
Copy-Item 'bin\qoi-next-research\cuda-round3\linux\gen_data_round3.json' 'research\qoi-next\cuda-round3\results\gen_data.json' -Force

# 2. Build the single Windows binary (clang++ CUDA mode) that contains both CPU decoders and the GPU pipeline.
& (Join-Path $PSScriptRoot 'build_windows.ps1')
Copy-Item 'bin\qoi-next-research\cuda-round3\windows\build_qn_cuda_round3.log' 'research\qoi-next\cuda-round3\results\build.log' -Force

# 3. Environment + inference-stack evidence.
& (Join-Path $PSScriptRoot 'collect_env.ps1') *> 'research\qoi-next\cuda-round3\results\env_windows.txt'
python research\qoi-next\cuda-round3\inference_probe.py > 'research\qoi-next\cuda-round3\results\inference_env_windows.txt' 2>&1
if ($LASTEXITCODE -ne 0) { throw 'inference probe failed' }

# 4. Three rounds of 25 samples (main, repeat1, repeat2); CPU main thread pinned to logical CPU 14.
$exe = '.\bin\qoi-next-research\cuda-round3\windows\qn_cuda_round3.exe'
foreach ($rnd in @('main', 'repeat1', 'repeat2')) {
    & $exe --samples 25 --warmup 3 --cpu 14 --out "research\qoi-next\cuda-round3\results\cuda_round3_$rnd.json" *> "research\qoi-next\cuda-round3\results\cuda_round3_$rnd.log"
    if ($LASTEXITCODE -ne 0) { throw "round3 benchmark failed: $rnd" }
}

# 5. Aggregate CSV + Markdown tables from the three JSON runs.
python research\qoi-next\cuda-round3\make_tables.py
if ($LASTEXITCODE -ne 0) { throw 'make_tables failed' }
Write-Output 'cuda-round3 run_all complete'
