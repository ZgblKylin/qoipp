# Collect Windows/WSL environment facts for the CUDA round-3 report.
$ErrorActionPreference = 'Continue'
$clang = 'C:\Program Files\LLVM\bin\clang++.exe'
$cuda = 'C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3'
Write-Output '== date =='
Get-Date -Format o
Write-Output '== OS =='
Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber,OSArchitecture | Format-List | Out-String
Write-Output '== CPU =='
Get-CimInstance Win32_Processor | Select-Object Name,NumberOfCores,NumberOfLogicalProcessors,MaxClockSpeed | Format-List | Out-String
Write-Output '== memory =='
$os = Get-CimInstance Win32_OperatingSystem; "total_kb=$($os.TotalVisibleMemorySize) free_kb=$($os.FreePhysicalMemory)"
Write-Output '== nvidia-smi =='
nvidia-smi --query-gpu=name,memory.total,memory.used,driver_version,compute_cap,clocks.sm,clocks.max.sm,clocks.mem,pstate,power.draw --format=csv 2>&1
Write-Output '== clang++ =='
& $clang --version 2>&1
Write-Output '== CUDA 13.3 nvcc (known broken with VS18; recorded for reference) =='
if (Test-Path "$cuda\bin\nvcc.exe") { & "$cuda\bin\nvcc.exe" --version 2>&1 | Select-Object -First 8 }
Write-Output '== python =='
python --version 2>&1
Write-Output '== WSL =='
wsl.exe -- bash -lc 'uname -a; echo nproc=$(nproc); g++ --version | head -1; gcc --version | head -1; python3 --version; uptime' 2>&1
Write-Output '== working tree commit =='
git rev-parse --short HEAD 2>&1
git status --short -- research/qoi-next/cuda-round3 bin/qoi-next-research/cuda-round3 2>&1 | Select-Object -First 20
Write-Output '== end =='
