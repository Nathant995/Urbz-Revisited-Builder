#requires -Version 5.1
[CmdletBinding()]
param(
    [string]$ISO, [switch]$Scan, [switch]$ScanJson, [switch]$WholeDisc,
    [string]$Upstream, [switch]$Offline, [string]$Thumbprint, [string]$Framework,
    [version]$Version, [switch]$FromGUI
)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$drop=Join-Path $root 'GameDisc'
$work=Join-Path $root '.local'
$output=Join-Path $root 'Output'
if ($FromGUI -or $ScanJson) { [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false) }
function Assert-PlainDirectory($path) {
    $dir=Get-Item -LiteralPath $path -Force
    if (!$dir.PSIsContainer -or ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint)) {throw "Use a regular local folder for $path"}
}
Assert-PlainDirectory $drop
$images=@(Get-ChildItem -LiteralPath $drop -File | Where-Object {
    $_.Extension -in '.iso','.xiso' -and !($_.Attributes -band [IO.FileAttributes]::ReparsePoint)
} | Sort-Object Name)
if ($Scan -or $ScanJson) {
    $results=@(foreach ($file in $images) {
        $status=''; $layout='-'; $ok=$false
        try {
            $disc=& "$root\Test-Disc.ps1" -ISO $file.FullName
            $layout=if($disc.Partition -eq '0x0'){'XISO'}else{'Whole disc'}
            $status="USA XBE match | $($disc.DataFiles) data, $($disc.MovieFiles) movies"
            $ok=$true
        } catch {$status=$_.Exception.Message}
        [pscustomobject]@{Name=$file.Name;Bytes=$file.Length;Layout=$layout;Compatible=$ok;Status=$status}
    })
    if ($ScanJson) {ConvertTo-Json -InputObject $results -Compress}
    elseif (!$results.Count) {Write-Host "Put an ISO or XISO in $drop"}
    else {$results | Format-Table -AutoSize -Wrap}
    return
}
if ($FromGUI) {$ISO=$env:URBZ_SELECTED_DISC}
if ($ISO) {
    $images=@($images | Where-Object {$_.Name -ceq $ISO -or $_.FullName -ceq $ISO})
}
if ($images.Count -ne 1) {throw 'Select one local image by its exact name in GameDisc. Run Build.ps1 -Scan first.'}
$ISO=$images[0].FullName
if($Upstream){$Upstream=(Get-Item -LiteralPath $Upstream).FullName}
if($Framework){$Framework=(Get-Item -LiteralPath $Framework).FullName}
if($env:OS -ne 'Windows_NT' -or ![Environment]::Is64BitProcess){throw 'Build on 64-bit Windows using 64-bit Windows PowerShell.'}
foreach ($dir in $work,$output) {
    [IO.Directory]::CreateDirectory($dir)|Out-Null
    Assert-PlainDirectory $dir
}
function Invoke-BuildStep([string]$Tool,[string[]]$Parameters) {
    & $Tool @Parameters
    if($LASTEXITCODE -ne 0){throw "Build stopped at $Tool (exit $LASTEXITCODE). See the messages above."}
}
$guard=$null; $lock=$null; $temp=$null
Push-Location -LiteralPath $root
try {
    $guard=[IO.File]::Open((Join-Path $work 'build.lock'),'OpenOrCreate','ReadWrite','None')
    $lock=[IO.File]::OpenRead($ISO)
    Write-Host '[1/6] Checking the disc and reading the local executable'
    $disc=& "$root\Test-Disc.ps1" -ISO $ISO -ExtractTo (Join-Path $work 'default.xbe')
    Write-Host "$($disc.Status). SHA-256 $($disc.XbeSHA256)"
    if(!$Version){
        $rev=0
        foreach($d in Get-ChildItem -Directory -LiteralPath $output){
            if($d.Name -match '^Release-0\.9\.6\.(\d+)$'){$rev=[math]::Max($rev,1+[int]$Matches[1])}
        }
        $Version=[version]"0.9.6.$rev"
    }
    if($Version.Revision -lt 0 -or 65535 -lt ($Version.ToString().Split('.') | ForEach-Object {[int]$_} | Measure-Object -Maximum).Maximum){throw 'Supply four version numbers between 0 and 65535.'}
    if(Test-Path -LiteralPath "$output\Release-$Version"){throw 'Release already exists. Select a higher -Version.'}
    $cmake=(Get-Command cmake.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    $go=(Get-Command go.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    . "$root\Dependencies.ps1"
    $dep=Find-FrameworkPackage "$root\Package\AppxManifest.xml" $Framework
    $pack=Join-Path $work 'UwpPack.exe'
    Write-Host '[2/6] Building the local packer and desktop recompiler'
    Push-Location -LiteralPath "$root\Tools"
    $old=@{}
    try{
        foreach($key in 'GOTOOLCHAIN','GOWORK','GOPROXY','GOFLAGS','CGO_ENABLED'){$old[$key]=[Environment]::GetEnvironmentVariable($key)}
        $env:GOTOOLCHAIN='local';$env:GOWORK='off';$env:GOPROXY='off';$env:GOFLAGS='';$env:CGO_ENABLED='0'
        Invoke-BuildStep $go @('build','-buildvcs=false','-trimpath','-o',$pack,'.')
    }finally{
        foreach($key in $old.Keys){[Environment]::SetEnvironmentVariable($key,$old[$key])}
        Pop-Location
    }
    $packHash=(Get-FileHash -LiteralPath $pack).Hash
    $vs=@('-G','Visual Studio 17 2022','-A','x64','-T','v143')
    $hostOut=Join-Path $work 'host'
    Invoke-BuildStep $cmake (@('-S','Recompiler','-B',$hostOut)+$vs)
    Invoke-BuildStep $cmake @('--build',$hostOut,'--config','Release','--target','xbe_recomp','--parallel','4')
    Write-Host '[3/6] Verifying pinned sources and generating the local game code'
    $prep=@('-prepare','-compiler',(Join-Path $hostOut 'Release\xbe_recomp.exe'))
    if($Upstream){$prep+=@('-upstream',$Upstream)}
    elseif(!$Offline){Write-Host 'Missing source files will be fetched from the pinned GitHub revision.';$prep+='-fetch'}
    Invoke-BuildStep $pack $prep
    Write-Host '[4/6] Compiling the x64 UWP runtime, graphics and game'
    $appOut=Join-Path $work 'app'
    Invoke-BuildStep $cmake (@('-S',$root,'-B',$appOut)+$vs+@('-DCMAKE_SYSTEM_NAME=WindowsStore','-DCMAKE_SYSTEM_VERSION=10.0'))
    Invoke-BuildStep $cmake @('--build',$appOut,'--config','Release','--target','XboxHost','--parallel','4','--','/p:AppxPackage=false','/p:AppxPackageSigningEnabled=false','/p:GenerateAppxPackageOnBuild=false')
    $opts=@{Executable=(Join-Path $appOut 'Release\XboxHost.exe');ISO=$ISO;Version=$Version;Framework=$dep.Path;PackerHash=$packHash}
    Write-Host '[5/6] Preparing media'
    if (!$WholeDisc) {
        $temp=Join-Path $work ("compact-"+[guid]::NewGuid().ToString()+".iso")
        Invoke-BuildStep $pack @('-iso',$ISO,'-compact-out',$temp)
        $check=& "$root\Test-Disc.ps1" -ISO $temp
        if($check.Files -ne $disc.Files){throw 'Compact disc entry count mismatch'}
        $opts.ISO=$temp
    }
    Write-Host "[6/6] Packaging and signing version $Version"
    if (!$Thumbprint) {
        $previous=Get-ChildItem Cert:\CurrentUser\My | Where-Object {
            $_.FriendlyName -eq 'Urbz Revisited local signing' -and $_.Subject -match '^CN=Urbz Local [a-f0-9]{32}$' -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) -and $_.NotBefore -le (Get-Date)
        } | Sort-Object NotAfter -Descending | Select-Object -First 1
        if ($previous) {$Thumbprint=$previous.Thumbprint}
    }
    if ($Thumbprint) {$opts.Thumbprint=$Thumbprint} else {$opts.NewDevCertificate=$true}
    & "$root\Package-Xbox.ps1" @opts
} finally {
    if ($lock){$lock.Dispose()}
    if ($guard){$guard.Dispose()}
    Pop-Location
    if ($temp -and (Test-Path -LiteralPath $temp)){Remove-Item -LiteralPath $temp -Force}
}
