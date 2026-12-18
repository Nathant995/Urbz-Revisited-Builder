#requires -Version 5.1
[CmdletBinding()]
param([string]$Log,[string]$Csv)
$ErrorActionPreference='Stop'
if (!$Log) {
    $item=Get-ChildItem -LiteralPath (Join-Path $env:LOCALAPPDATA 'Packages') -Directory -Filter 'S3RVStudios.XboxHost_*' |
        ForEach-Object { Get-Item -LiteralPath (Join-Path $_.FullName 'LocalState\logs\urbz.log') -ErrorAction SilentlyContinue } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (!$item) {throw 'Supply -Log with the path to an M95 urbz.log file.'}
    $Log=$item.FullName
}
$labels=@('Startup','Neon East','Cozmo Street','Diamond Heights','South Side Bridge','125th Street','Gasoline Row','Central Station','Kicktail Park','The Foundry','Lot 10','Lot 11','Lot 12')
$values=@{}
$prev=@{}
$data=@(foreach($line in Get-Content -LiteralPath $Log) {
    if($line -match 'M6 frame:'){ $values=@{time=$line.Split(']')[0].TrimStart('[').Trim()} }
    elseif($line -notmatch 'M95 (totals|cache):'){continue}
    foreach ($pair in [regex]::Matches($line,'([a-zA-Z0-9_]+)=([0-9.]+)')){
        $values[$pair.Groups[1].Value]=[double]::Parse($pair.Groups[2].Value,[cultureinfo]::InvariantCulture)
    }
    if ($line -notmatch 'M95 cache:'){continue}
    if ($values.ContainsKey('fps') -and $values.ContainsKey('lot')){
        [pscustomobject][ordered]@{
            Seconds=$values.time
            District=$labels[[int]$values.lot]
            FPS=$values.fps
            P99ms=$values.p99
            Stalls=$values.io_stalls
            ReadMs=$values.io_ms
            AheadUsed=$values.used-$prev.used
            PredictedUsed=$values.used_pred-$prev.used_pred
            ShaderHits=$values.shader_hits-$prev.shader_hits
            PipelineHits=$values.pso_hits-$prev.pso_hits
            TexNew=$values.tex_new-$prev.tex_new
            TexReused=$values.reused-$prev.reused
            PoolKiB=$values.pool_KiB
            ReadErrors=$values.io_errors-$prev.io_errors
            CacheRejected=$values.rejected-$prev.rejected
        }
    }
    $prev=$values
    $values=@{}
})
if(!$data.Count){throw 'No complete M95 reports found. Run with Performance overlay on and collect the log after entering a district.'}
if ($Csv){$data | Export-Csv -LiteralPath $Csv -NoTypeInformation -NoClobber -Encoding UTF8}
Write-Host "Read $($data.Count) intervals from $Log"
Write-Host 'Slowest reported intervals by mean FPS'
$data | Sort-Object FPS | Select-Object -First 12 Seconds,District,FPS,P99ms,Stalls,TexNew,TexReused | Format-Table -AutoSize | Out-Host
Write-Host 'Cache use and I/O totals'
$data | Group-Object District | ForEach-Object {
    $g=$_.Group
    $summary=[ordered]@{District=$_.Name;Intervals=$g.Count}
    foreach ($key in 'AheadUsed','PredictedUsed','ShaderHits','PipelineHits','TexReused','ReadErrors','CacheRejected'){
        $summary[$key]=($g | Measure-Object -Property $key -Sum).Sum
    }
    [pscustomobject]$summary
} | Format-List | Out-Host
