# Collect Windows/WSL CUDA environment evidence into research/qoi-next/cuda/results/.
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
$res = Join-Path $PSScriptRoot 'results'
$win = Join-Path $root 'bin\qoi-next-research\cuda\windows'
New-Item -ItemType Directory -Force -Path $res | Out-Null
$o = New-Object System.Collections.Generic.List[string]
$o.Add('# Windows native CUDA environment')
$o.Add('date: ' + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz'))
$o.Add('os: ' + (Get-CimInstance Win32_OperatingSystem | ForEach-Object { $_.Caption + ' ' + $_.Version }))
$o.Add('cpu: ' + (Get-CimInstance Win32_Processor | ForEach-Object { $_.Name + ' (' + $_.NumberOfCores + 'C/' + $_.NumberOfLogicalProcessors + 'T)' }))
$o.Add('')
$o.Add('## nvidia-smi'); $o.Add(( & nvidia-smi --query-gpu=name,driver_version,memory.total,compute_cap --format=csv | Out-String).Trim())
$o.Add(( & nvidia-smi --query-gpu=clocks.sm,clocks.max.sm,clocks.mem,power.draw,pstate --format=csv | Out-String).Trim())
$o.Add('')
$o.Add('## nvcc --version'); $o.Add(( & 'C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3\bin\nvcc.exe' --version | Out-String).Trim())
$o.Add('')
$o.Add('## clang++ --version'); $o.Add(( & 'C:\Program Files\LLVM\bin\clang++.exe' --version | Out-String).Trim())
$o.Add('')
$o.Add('## MSVC cl (via vcvars64)')
$o.Add((cmd /c '"C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1 && cl 2>&1 | findstr /C:"Version"' | Out-String).Trim())
$o.Add('')
$o.Add('## nvcc 13.3 attempt on smoke_kernel.cu (cudafe++ ACCESS_VIOLATION, expected failure)')
$vlog = Join-Path $win 'nvcc_verbose.log'
if (Test-Path $vlog) { $o.Add(((Select-String -Path $vlog -Pattern 'cudafe|nvcc error|error 0xc0000005' | Select-Object -Last 4 | ForEach-Object { $_.Line.Trim() }) | Out-String).Trim()) }
$o.Add('')
$o.Add('## nvcc 13.1 attempt (unsupported MSVC 1952)')
$tlog = Join-Path $win 'try_13.1.log'
if (Test-Path $tlog) { $o.Add(((Select-String -Path $tlog -Pattern 'fatal error|unsupported' | Select-Object -First 1 | ForEach-Object { $_.Line.Trim() }) | Out-String).Trim()) }
$o.Add('')
$o.Add('## smoke kernel run (clang++ CUDA, sm_75, cudart 13.5)')
$slog = Join-Path $win 'smoke_kernel.log'
if (Test-Path $slog) { $o.Add(((Get-Content -Encoding UTF8 $slog) | Out-String).Trim()) }
Set-Content -Path (Join-Path $res 'env_windows.txt') -Value $o -Encoding UTF8
Write-Output 'wrote results/env_windows.txt'