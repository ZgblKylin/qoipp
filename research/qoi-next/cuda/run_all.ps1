# Rebuild and rerun the QOI Next CUDA workflow.
# Usage: pwsh -NoProfile -File research/qoi-next/cuda/run_all.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
Set-Location $root
& (Join-Path $PSScriptRoot 'build_windows.ps1')
if (-not (Test-Path 'bin\qoi-next-research\cuda\windows\smoke_kernel.log')) {
  & 'bin\qoi-next-research\cuda\windows\smoke_kernel.exe' > 'bin\qoi-next-research\cuda\windows\smoke_kernel.log' 2>&1
}
& (Join-Path $PSScriptRoot 'collect_env.ps1')
# WSL driver-API probe (device query + PTX kernel execution).
wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && python3 research/qoi-next/cuda/wsl_cuda_probe.py bin/qoi-next-research/cuda/linux/wsl_smoke.ptx' 2>&1 | Tee-Object -FilePath 'research\qoi-next\cuda\results\env_wsl.txt' | Out-Null
# WSL: regenerate data via the frozen prototype encoder and its manifest.
wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && bash research/qoi-next/cuda/build_data.sh' 2>&1 | Out-Null
Copy-Item 'bin\qoi-next-research\cuda\data\manifest.json' 'research\qoi-next\cuda\results\manifest.json' -Force
# Main benchmark run.
& '.\bin\qoi-next-research\cuda\windows\qn_cuda_bench.exe' --samples 25 --warmup 3 --out 'research\qoi-next\cuda\results\cuda_bench.json' > 'research\qoi-next\cuda\results\cuda_bench_run.log' 2>&1
if ($LASTEXITCODE -ne 0) { throw 'qn_cuda_bench failed' }
wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && python3 research/qoi-next/cuda/make_tables.py' 2>&1
Write-Output 'run_all complete'
