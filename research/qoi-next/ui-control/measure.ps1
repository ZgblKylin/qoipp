# Round-8 ui-control: parity against review-rate7 (rgb.ps1/i420.ps1 rules) and new-dataset metrics.
# Run with pwsh 7 from anywhere; the script resolves the worktree root from its own path.
param([string]$Mode = 'both')
Push-Location (Join-Path $PSScriptRoot '../../..')
try {
$ErrorActionPreference = 'Stop'
Add-Type -Path (Join-Path $PSScriptRoot 'UiMeasure.cs') -CompilerOptions '/optimize'
$resDir = Join-Path $PSScriptRoot 'results'
New-Item -ItemType Directory -Force -Path $resDir | Out-Null
$dataDir = 'bin/qoi-next-research/data/round8/ui_control'

if ($Mode -eq 'both' -or $Mode -eq 'parity') {
    $dims = @{}
    foreach ($f in @('research/qoi-next/rate8/results/streams.csv','research/qoi-next/rate8/results/holdout_actual.csv')) {
        foreach ($r in (Import-Csv $f)) {
            $id = if ($r.PSObject.Properties.Name -contains 'item') { $r.item } else { $r.id }
            $dims[$id] = @([int]$r.width, [int]$r.height)
        }
    }
    $rawRgb = @{}; $rawYuv = @{}
    Get-ChildItem 'bin/qoi-next-research/data/round6/raw','bin/qoi-next-research/data/round7/raw' -Recurse -File -Filter '*_rgb24.raw' | ForEach-Object { $rawRgb[$_.BaseName] = $_.FullName }
    Get-ChildItem 'bin/qoi-next-research/data/round6/raw','bin/qoi-next-research/data/round7/raw' -Recurse -File -Filter '*_i420.raw' | ForEach-Object { $rawYuv[$_.BaseName] = $_.FullName }

    $rgbCols = @('px','ref','gw','eq','long','near','up','idx','run','noidx','mask','c64','c2k','mix','flat','flatbits','sparse','spbits','dense','debits','mix64','mix256','mix512','noIdxCopy','maskUp','noRun')
    $rgbRows = 0; $rgbChecks = 0; $rgbBad = New-Object System.Collections.Generic.List[string]
    foreach ($row in (Import-Csv 'bin/qoi-next-research/review-rate7/rgb.csv')) {
        $id = $row.id; $wh = $dims[$id]; if ($null -eq $wh) { throw "no dims for $id" }
        $path = $rawRgb[$id + '_rgb24']; if ($null -eq $path) { throw "no raw for $id" }
        $z = [UiRule7]::ScanRgb([IO.File]::ReadAllBytes($path), $wh[0], $wh[1])
        for ($i = 0; $i -lt $rgbCols.Count; $i++) {
            $rgbChecks++
            if ($z[$i] -ne [long]$row.($rgbCols[$i])) { $rgbBad.Add("$id $($rgbCols[$i]) csv=$($row.($rgbCols[$i])) got=$($z[$i])") }
        }
        $q = [UiRule7]::QoiOps([IO.File]::ReadAllBytes($path), $wh[0], $wh[1])
        $opChecks = @(
            @('total=ref', $q[10], [long]$row.ref),
            @('runPx=eq', $q[0], [long]$row.eq),
            @('eqPxOver62=long', $q[19], [long]$row.long),
            @('nearPx=near', $q[20], [long]$row.near)
        )
        foreach ($c in $opChecks) { $rgbChecks++; if ($c[1] -ne $c[2]) { $rgbBad.Add("$id $($c[0]) got=$($c[1]) csv=$($c[2])") } }
        $rgbRows++
    }
    $yuvCols = @('gh16','run','up','copy','spanBits')
    $yuvRows = 0; $yuvChecks = 0; $yuvBad = New-Object System.Collections.Generic.List[string]
    foreach ($row in (Import-Csv 'bin/qoi-next-research/review-rate7/i420.csv')) {
        $id = $row.id; $wh = $dims[$id]; if ($null -eq $wh) { throw "no dims for $id" }
        $key = ($id -replace '^auto_', '') + '_i420'
        $path = $rawYuv[$key]; if ($null -eq $path) { throw "no raw for $id ($key)" }
        $z = [UiRule7]::ScanYuv([IO.File]::ReadAllBytes($path), $wh[0], $wh[1])
        for ($i = 0; $i -lt $yuvCols.Count; $i++) {
            $yuvChecks++
            if ($z[$i] -ne [long]$row.($yuvCols[$i])) { $yuvBad.Add("$id $($yuvCols[$i]) csv=$($row.($yuvCols[$i])) got=$($z[$i])") }
        }
        $yuvChecks++
        $span = 32 + [long][Math]::Ceiling($z[4] / 8.0)
        if ($span -ne [long]$row.span) { $yuvBad.Add("$id span csv=$($row.span) got=$span") }
        $yuvRows++
    }
    $parity = [ordered]@{
        rgb_rows = $rgbRows; rgb_numeric_checks = $rgbChecks; rgb_mismatches = $rgbBad.Count; rgb_detail = @($rgbBad);
        i420_rows = $yuvRows; i420_numeric_checks = $yuvChecks; i420_mismatches = $yuvBad.Count; i420_detail = @($yuvBad);
        rgb_columns = $rgbCols; i420_columns = @('gh16','run','up','copy','spanBits','span')
        source_rgb = 'bin/qoi-next-research/review-rate7/rgb.csv'; source_i420 = 'bin/qoi-next-research/review-rate7/i420.csv'
    }
    $json = $parity | ConvertTo-Json -Depth 5
    Set-Content -Path (Join-Path $resDir 'parity_rate7.json') -Value $json -Encoding utf8
    Write-Output "[parity] rgb rows=$rgbRows checks=$rgbChecks bad=$($rgbBad.Count); i420 rows=$yuvRows checks=$yuvChecks bad=$($yuvBad.Count)"
    if ($rgbBad.Count -gt 0) { $rgbBad | Select-Object -First 5 | ForEach-Object { Write-Output "  RGB $_" } }
    if ($yuvBad.Count -gt 0) { $yuvBad | Select-Object -First 5 | ForEach-Object { Write-Output "  I420 $_" } }
}

if ($Mode -eq 'both' -or $Mode -eq 'new') {
    $manifest = Import-Csv (Join-Path $dataDir 'manifest.csv')
    $sb = New-Object System.Text.StringBuilder
    $rgbHeader = 'id,layout,layout_name,aa,blur_px,shadow,backdrop,uniq_rgb,px,ref,gw,eq,long,near,up,idx,run,noidx,mask,c64,c2k,mix,flat,flatbits,sparse,spbits,dense,debits,mix64,mix256,mix512,noIdxCopy,maskUp,noRun,qoi_run_px,qoi_index_px,qoi_diff_px,qoi_luma_px,qoi_raw_px,qoi_run_bytes,qoi_index_bytes,qoi_diff_bytes,qoi_luma_bytes,qoi_raw_bytes,qoi_total_bytes,eq_runs,eq_run_max,near_runs,near_run_max,near_in_runs_ge4,near_in_runs_ge8,delta_le1,eq_runs_over62,eq_px_in_runs_over62,near_px,near_at_row_start,unique_colors,eq_px_in_runs_ge4'
    [void]$sb.AppendLine($rgbHeader)
    $opBad = 0
    foreach ($m in $manifest) {
        $p = Join-Path $dataDir ($m.id + '_rgb24.raw')
        $bytes = [IO.File]::ReadAllBytes((Join-Path (Join-Path $dataDir 'raw') ($m.id + '_rgb24.raw')))
        $w = [int]$m.width; $h = [int]$m.height
        $z = [UiRule7]::ScanRgb($bytes, $w, $h)
        $q = [UiRule7]::QoiOps($bytes, $w, $h)
        if ($q[10] -ne $z[1] -or $q[0] -ne $z[3] -or $q[19] -ne $z[4] -or $q[20] -ne $z[5]) { $opBad++; Write-Output "[op mismatch] $($m.id)" }
        $fields = @($m.id,$m.layout,$m.layout_name,$m.aa,$m.blur_px,$m.shadow,$m.backdrop,$m.uniq_rgb)
        foreach ($v in $z) { $fields += [string]$v }
        $fields += ($q[0..23] | ForEach-Object { [string]$_ })
        [void]$sb.AppendLine(($fields -join ','))
    }
    Set-Content -Path (Join-Path $resDir 'rgb_metrics.csv') -Value $sb.ToString().TrimEnd("`r","`n") -Encoding utf8
    Write-Output "[new] rgb rows=$($manifest.Count) op_mismatches=$opBad"

    $sb2 = New-Object System.Text.StringBuilder
    [void]$sb2.AppendLine('id,layout,layout_name,aa,blur_px,shadow,backdrop,i420_gh16,i420_gh16_run,i420_gh16_copy,i420_gh16_up,i420_gh16_span,span_bits')
    foreach ($m in $manifest) {
        $bytes = [IO.File]::ReadAllBytes((Join-Path (Join-Path $dataDir 'raw') ($m.id + '_i420.raw')))
        $z = [UiRule7]::ScanYuv($bytes, [int]$m.width, [int]$m.height)
        $span = 32 + [long][Math]::Ceiling($z[4] / 8.0)
        $fields = @($m.id,$m.layout,$m.layout_name,$m.aa,$m.blur_px,$m.shadow,$m.backdrop,[string]$z[0],[string]$z[1],[string]$z[3],[string]$z[2],[string]$span,[string]$z[4])
        [void]$sb2.AppendLine(($fields -join ','))
    }
    Set-Content -Path (Join-Path $resDir 'i420_metrics.csv') -Value $sb2.ToString().TrimEnd("`r","`n") -Encoding utf8
    Write-Output "[new] i420 rows=$($manifest.Count)"
}
} finally { Pop-Location }
