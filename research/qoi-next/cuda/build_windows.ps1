# Build the QOI Next CUDA prototype and smoke test on Windows native.
#
# CUDA 13.3 nvcc crashes in cudafe++ with the installed VS 18 (MSVC 14.52);
# LLVM clang++ 22 in native CUDA mode is the working host/driver toolchain.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
$cuda = 'C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3'
$clang = 'C:\Program Files\LLVM\bin\clang++.exe'
$vcvars = 'C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat'
$build = Join-Path $root 'bin\qoi-next-research\cuda\windows'
$linbuild = Join-Path $root 'bin\qoi-next-research\cuda\linux'
New-Item -ItemType Directory -Force -Path $build | Out-Null
New-Item -ItemType Directory -Force -Path $linbuild | Out-Null
$ptx = Join-Path $linbuild 'wsl_smoke.ptx'
$wslSrc = Join-Path $PSScriptRoot 'wsl_smoke_kernel.cu'
$fastpath = Join-Path $root 'research\qoi-next\fastpath'
$benchSrc = Join-Path $PSScriptRoot 'qn_cuda_bench.cu'
$smokeSrc = Join-Path $PSScriptRoot 'smoke_kernel.cu'
$benchExe = Join-Path $build 'qn_cuda_bench.exe'
$smokeExe = Join-Path $build 'smoke_kernel.exe'
$benchLog = Join-Path $build 'build_qn_cuda_bench.log'
$smokeLog = Join-Path $build 'build_smoke_clang.log'
$ptxLog = Join-Path $build 'build_wsl_ptx.log'
$bat = Join-Path $build 'build_all.bat'
$lines = @(
  '@echo off',
  "call `"$vcvars`" >nul 2>&1",
  "`"$clang`" -std=c++17 -O2 -DNDEBUG -x cuda --cuda-path=`"$cuda`" --cuda-gpu-arch=sm_75 -I`"$fastpath`" `"$benchSrc`" -L`"$cuda\lib\x64`" -lcudart -o `"$benchExe`" > `"$benchLog`" 2>&1",
  'echo BENCH_BUILD_EXIT=%ERRORLEVEL%',
  "`"$clang`" -std=c++14 -O2 -DNDEBUG -x cuda --cuda-path=`"$cuda`" --cuda-gpu-arch=sm_75 `"$smokeSrc`" -L`"$cuda\lib\x64`" -lcudart -o `"$smokeExe`" > `"$smokeLog`" 2>&1",
  'echo SMOKE_BUILD_EXIT=%ERRORLEVEL%',
  "`"$clang`" -x cuda --cuda-device-only --cuda-gpu-arch=sm_75 --cuda-path=`"$cuda`" -O2 -S `"$wslSrc`" -o `"$ptx`" > `"$ptxLog`" 2>&1",
  'echo PTX_BUILD_EXIT=%ERRORLEVEL%'
)
Set-Content -Path $bat -Value $lines -Encoding ASCII
cmd /c $bat
Write-Output '--- bench build log'; Get-Content -Encoding UTF8 $benchLog -Tail 5
Write-Output '--- smoke build log'; Get-Content -Encoding UTF8 $smokeLog -Tail 5