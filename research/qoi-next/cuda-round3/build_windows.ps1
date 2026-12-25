# Build the QOI Next CUDA round-3 benchmark on Windows native.
# Toolchain: LLVM clang++ 22.1.8 CUDA mode + CUDA 13.3 headers/libs, sm_75.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
$cuda = 'C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3'
$clang = 'C:\Program Files\LLVM\bin\clang++.exe'
$vcvars = 'C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat'
$build = Join-Path $root 'bin\qoi-next-research\cuda-round3\windows'
New-Item -ItemType Directory -Force -Path $build | Out-Null
$src = Join-Path $PSScriptRoot 'qn_cuda_round3.cu'
$fastpath = Join-Path $root 'research\qoi-next\fastpath'
$hotpath = Join-Path $root 'research\qoi-next\hotpath'
$exe = Join-Path $build 'qn_cuda_round3.exe'
$log = Join-Path $build 'build_qn_cuda_round3.log'
$bat = Join-Path $build 'build.bat'
$lines = @(
  '@echo off',
  "call `"$vcvars`" >nul 2>&1",
  "`"$clang`" -std=c++17 -O2 -DNDEBUG -x cuda --cuda-path=`"$cuda`" --cuda-gpu-arch=sm_75 -I`"$fastpath`" -I`"$hotpath`" `"$src`" -L`"$cuda\lib\x64`" -lcudart -o `"$exe`" > `"$log`" 2>&1",
  'echo BUILD_EXIT=%ERRORLEVEL%'
)
Set-Content -Path $bat -Value $lines -Encoding ASCII
cmd /c $bat | Out-Host
Write-Output '--- build log tail'; if (Test-Path $log) { Get-Content -Encoding UTF8 $log -Tail 30 }
if (-not (Test-Path $exe)) { throw 'round3 benchmark exe was not produced' }
