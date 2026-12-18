[CmdletBinding()]
param([Parameter(Mandatory)][string]$Executable,[Parameter(Mandatory)][string]$ISO,[string]$Thumbprint,[switch]$NewDevCertificate,[version]$Version='0.9.6.0',[string]$Framework,[Parameter(Mandatory)][string]$PackerHash,[switch]$CheckOnly)
$ErrorActionPreference='Stop'
if ($Version.Revision -lt 0) {throw 'Use a four-part package version.'}
if ($NewDevCertificate -and $Thumbprint){throw 'Select only one certificate option.'}
$tools=Join-Path $PSScriptRoot '.local'
$pack=Join-Path $tools 'UwpPack.exe'
if ((Get-FileHash -LiteralPath $pack).Hash -ne $PackerHash){throw 'Unexpected packer hash'}
$dest=Join-Path $PSScriptRoot "Output\Release-$Version"
if(!$CheckOnly -and (Test-Path -LiteralPath $dest)){throw "Output already exists. Choose another -Version or move $dest"}
$stage=Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
. "$PSScriptRoot\Dependencies.ps1"
$dep=Find-FrameworkPackage "$PSScriptRoot\Package\AppxManifest.xml" $Framework
$oldPath=$env:PATH
$final=$null
try{
    $bin=Join-Path (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots').KitsRoot10 'bin'
    $sdk=Get-ChildItem -LiteralPath $bin -Directory | Where-Object { $_.Name -match '^10\.0\.\d+\.\d+$' -and (Test-Path "$($_.FullName)\x64\makeappx.exe") -and (Test-Path "$($_.FullName)\x64\signtool.exe") } | Sort-Object {[version]$_.Name} -Descending | Select-Object -First 1
    if(!$sdk){throw 'Windows SDK MakeAppx.exe and SignTool.exe required.'}
    $env:PATH="$($sdk.FullName)\x64;$oldPath"
    New-Item -ItemType Directory -Path $stage | Out-Null
    [IO.Directory]::CreateDirectory("$stage\Brand")|Out-Null
    foreach ($asset in 'BootSplash.bgra','Splash.png','Store.png','Large.png','Small.png','Tile.png','Tiny.png','Wide.png') {
        Copy-Item -LiteralPath "$PSScriptRoot\Package\Brand\$asset" -Destination "$stage\Brand\$asset"
    }
    foreach ($notice in 'THIRD_PARTY.txt','SDK-LICENSE.txt','LICENSE.md','SMAA-LICENSE.txt') {
        Copy-Item -LiteralPath "$PSScriptRoot\$notice" -Destination $stage
    }
    Copy-Item -LiteralPath $Executable -Destination "$stage\XboxHost.exe"
    [xml]$manifest=Get-Content -Raw -LiteralPath "$PSScriptRoot\Package\AppxManifest.xml"
    $manifest.Package.Identity.Version=$Version.ToString()
    $manifest.Save("$stage\AppxManifest.xml")
    & $pack -layout $stage -iso $ISO -check
    if($LASTEXITCODE){throw 'Structural checks failed before signing.'}
    if($CheckOnly){return}
    $signTool=Join-Path $sdk.FullName 'x64\signtool.exe'
    & $signTool verify /pa $dep.Path
    if($LASTEXITCODE){throw 'Microsoft framework signature could not be verified.'}
    $verified=(Get-FileHash -LiteralPath $dep.Path).Hash
    if($NewDevCertificate){
        $cert=New-SelfSignedCertificate -Type Custom -Subject ("CN=Urbz Local "+[guid]::NewGuid().ToString('N')) -KeyUsage DigitalSignature -KeyExportPolicy NonExportable -FriendlyName 'Urbz Revisited local signing' -CertStoreLocation 'Cert:\CurrentUser\My' -HashAlgorithm SHA256 -KeyAlgorithm RSA -KeyLength 2048 -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3','2.5.29.19={text}')
        $Thumbprint=$cert.Thumbprint
        Write-Host "New developer certificate $Thumbprint"
    }
    if($Thumbprint -notmatch '^[0-9a-fA-F]{40}$'){throw 'Specify -Thumbprint or -NewDevCertificate.'}
    $cert=Get-Item -LiteralPath "Cert:\CurrentUser\My\$Thumbprint"
    if(!$cert.HasPrivateKey -or $cert.NotAfter -le (Get-Date)){throw 'Current signing key required.'}
    Write-Host "Local signer thumbprint  $($cert.Thumbprint)"
    $manifest.Package.Identity.Publisher=$cert.Subject
    $manifest.Save("$stage\AppxManifest.xml")
    $final=Join-Path $PSScriptRoot ('Output\.build-'+[guid]::NewGuid().ToString())
    New-Item -ItemType Directory -Path $final|Out-Null
    & $pack -layout $stage -iso $ISO -thumbprint $Thumbprint -out "$final\XboxHost.appx"
    if($LASTEXITCODE){throw 'Packaging failed'}
    Export-Certificate -Cert $cert -FilePath "$final\Publisher.cer"|Out-Null
    $deps=Join-Path $final 'Dependencies'
    New-Item -ItemType Directory -Path $deps|Out-Null
    $copy=Join-Path $deps 'Microsoft.VCLibs.x64.14.00.appx'
    [IO.File]::Copy($dep.Path,$copy,$false)
    if((Get-FileHash -LiteralPath $copy).Hash -ne $verified){throw 'Framework hash mismatch'}
    $lines=foreach($file in Get-ChildItem -LiteralPath $final -File -Recurse){
        (Get-FileHash -LiteralPath $file.FullName).Hash+'  '+$file.FullName.Substring($final.Length+1)
    }
    $lines|Set-Content -LiteralPath "$final\SHA256SUMS.txt" -Encoding ASCII
    [IO.Directory]::Move($final,$dest)
    Write-Host "Signed package saved in $dest"
}finally{
    $env:PATH=$oldPath
    if($final -and (Test-Path -LiteralPath $final)){Remove-Item -LiteralPath $final -Recurse -Force}
    if(Test-Path -LiteralPath $stage){Remove-Item -LiteralPath $stage -Recurse -Force}
}
