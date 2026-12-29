# Run an existing compare executable on one logical processor in Windows.
# Paths in the input list remain relative to the working directory.
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$List,
    [Parameter(Mandatory)][ValidateRange(0, 63)][int]$Cpu,
    [ValidateRange(1, 101)][int]$Samples = 5
)

$ErrorActionPreference = 'Stop'
if ($Samples % 2 -eq 0) { throw 'Samples must be odd' }
$cases = [IO.File]::ReadAllText((Resolve-Path -LiteralPath $List).Path)
if (-not $cases.Trim()) { throw 'Empty benchmark list' }
$mask = [long]1 -shl $Cpu
$process = [Diagnostics.Process]::new()
$process.StartInfo.FileName = (Resolve-Path -LiteralPath $Program).Path
$process.StartInfo.WorkingDirectory = $PWD.Path
$process.StartInfo.Arguments = "$Samples"
$process.StartInfo.UseShellExecute = $false
$process.StartInfo.RedirectStandardInput = $true
$process.StartInfo.RedirectStandardOutput = $true
$process.StartInfo.CreateNoWindow = $true
try {
    [void]$process.Start()
    # compare.c waits for stdin. Set and verify both before feeding it any cases.
    $process.ProcessorAffinity = [IntPtr]$mask
    $process.PriorityClass = 'High'
    $process.Refresh()
    if ($process.ProcessorAffinity.ToInt64() -ne $mask -or $process.PriorityClass -ne 'High') {
        throw 'Failed to set benchmark affinity or priority'
    }
    $output = $process.StandardOutput.ReadToEndAsync()
    $process.StandardInput.Write($cases)
    $process.StandardInput.Close()
    $process.WaitForExit()
    if ($process.ExitCode) { throw "Benchmark failed with exit code $($process.ExitCode)" }
    $output.GetAwaiter().GetResult().TrimEnd()
} finally {
    $process.Dispose()
}
