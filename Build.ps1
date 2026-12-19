#requires -Version 5.1
[CmdletBinding()]
param(
    [string]$ISO, [switch]$Scan, [switch]$ScanJson, [switch]$WholeDisc,
    [string]$Upstream, [switch]$Offline, [string]$Thumbprint, [string]$Framework,
    [version]$Version, [switch]$FromGUI,
    [switch]$BuildPackerFromSource, [switch]$CheckPacker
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
if (!$CheckPacker -and $images.Count -ne 1) {throw 'Select one local image by its exact name in GameDisc. Run Build.ps1 -Scan first.'}
if (!$CheckPacker) {$ISO=$images[0].FullName}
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
$pack=Join-Path $work 'UwpPack.exe'
function Find-GoCompiler {
    $paths=@(Get-Command go.exe -CommandType Application -ErrorAction SilentlyContinue | ForEach-Object {$_.Source})
    if ($env:GOROOT) {$paths+=Join-Path $env:GOROOT 'bin\go.exe'}
    if ($env:ProgramFiles) {$paths+=Join-Path $env:ProgramFiles 'Go\bin\go.exe'}
    if ($env:LOCALAPPDATA) {$paths+=Join-Path $env:LOCALAPPDATA 'Programs\Go\bin\go.exe'}
    if ($env:SystemDrive) {$paths+=Join-Path "$($env:SystemDrive)\" 'Go\bin\go.exe'}
    foreach ($candidate in ($paths | Select-Object -Unique)) {
        if (!(Test-Path -LiteralPath $candidate -PathType Leaf)) {continue}
        try {
            $versionText = & $candidate version
            if ($LASTEXITCODE -eq 0 -and "$versionText" -match '^go version go(\d+\.\d+\.\d+)\s' -and [version]$Matches[1] -ge [version]'1.24.2') {
                return $candidate
            }
        } catch {Write-Verbose "Cannot use $candidate"}
    }
    throw 'Go 1.24.2 or newer is required for source builds. Install the Windows x64 MSI from https://go.dev/dl/ and reopen the launcher, or extract the complete 0.9.6 packer hotfix including Tools\Prebuilt.'
}
function Initialize-Packer {
    $bundle=Join-Path $root 'Tools\Prebuilt\UwpPack.exe'
    $expected='10298b944dc595cf6a021e62f2352538916b15b36ab409039df15292ca564936'
    if (!$BuildPackerFromSource -and (Test-Path -LiteralPath $bundle -PathType Leaf)) {
        if ((Get-FileHash -LiteralPath $bundle -Algorithm SHA256).Hash -ne $expected) {
            throw 'UwpPack.exe failed SHA-256 verification. Replace the entire hotfix or use -BuildPackerFromSource with Go installed.'
        }
        [IO.File]::Copy($bundle,$pack,$true)
        if ((Get-FileHash -LiteralPath $pack -Algorithm SHA256).Hash -ne $expected) {
            throw 'The local copy of UwpPack.exe failed SHA-256 verification.'
        }
        Write-Host 'Verified bundled Windows x64 packer. Go is not required.'
        return $expected
    }
    Push-Location -LiteralPath "$root\Tools"
    $old=@{}
    try{
        foreach($key in 'GOTOOLCHAIN','GOWORK','GOPROXY','GOFLAGS','CGO_ENABLED'){$old[$key]=[Environment]::GetEnvironmentVariable($key)}
        $env:GOTOOLCHAIN='local';$env:GOWORK='off';$env:GOPROXY='off';$env:GOFLAGS='';$env:CGO_ENABLED='0'
        $go=Find-GoCompiler
        Write-Host "Building the helper from source with $go"
        Invoke-BuildStep $go @('build','-buildvcs=false','-trimpath','-o',$pack,'.')
    }finally{
        foreach($key in $old.Keys){[Environment]::SetEnvironmentVariable($key,$old[$key])}
        Pop-Location
    }
    return (Get-FileHash -LiteralPath $pack -Algorithm SHA256).Hash
}
$guard=$null; $lock=$null; $temp=$null
Push-Location -LiteralPath $root
try {
    $guard=[IO.File]::Open((Join-Path $work 'build.lock'),'OpenOrCreate','ReadWrite','None')
    if ($CheckPacker) {
        $packHash=Initialize-Packer
        Write-Host "Packer SHA-256 $packHash"
        return
    }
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
    $cmake=(Get-Command cmake.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1).Source
    if (!$cmake){throw 'CMake 3.25 or newer is required. Add its bin directory to PATH and reopen the launcher.'}
    . "$root\Dependencies.ps1"
    $dep=Find-FrameworkPackage "$root\Package\AppxManifest.xml" $Framework
    Write-Host '[2/6] Preparing the local packer and building the desktop recompiler'
    $packHash=Initialize-Packer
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
