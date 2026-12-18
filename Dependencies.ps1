function Read-FrameworkPackage([string]$Path) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip=[IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $entry=$zip.GetEntry('AppxManifest.xml')
        if(!$entry -or $entry.Length -gt 1MB -or !$zip.GetEntry('AppxSignature.p7x')) {return}
        $reader=[IO.StreamReader]::new($entry.Open())
        try {
            $xml=[xml]::new()
            $xml.XmlResolver=$null
            $xml.LoadXml($reader.ReadToEnd())
        }finally{$reader.Dispose()}
        $id=$xml.Package.Identity
        if($xml.Package.Properties.Framework -ne 'true' -or $id.ProcessorArchitecture -ne 'x64'){return}
        [pscustomobject]@{Path=$Path;Name=$id.Name;Publisher=$id.Publisher;Version=[version]$id.Version}
    }finally{$zip.Dispose()}
}
function Find-FrameworkPackage([string]$Manifest,[string]$Framework) {
    [xml]$doc=Get-Content -Raw -LiteralPath $Manifest
    $need=$doc.Package.Dependencies.PackageDependency
    if(@($need).Count -ne 1 -or $need.Name -ne 'Microsoft.VCLibs.140.00'){throw 'Unexpected framework list.'}
    $paths=@()
    if($Framework){$paths+= (Get-Item -LiteralPath $Framework).FullName}
    else {
        $roots=@()
        foreach($dir in @(${env:ProgramFiles(x86)},$env:ProgramFiles)){
            if($dir){
                $roots+=Join-Path $dir 'Microsoft SDKs\Windows Kits\10\ExtensionSDKs\Microsoft.VCLibs'
                $roots+=Join-Path $dir 'Windows Kits\10\ExtensionSDKs\Microsoft.VCLibs'
            }
        }
        $kits=Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots' -ErrorAction SilentlyContinue
        if($kits.KitsRoot10){$roots+=Join-Path $kits.KitsRoot10 'ExtensionSDKs\Microsoft.VCLibs'}
        foreach($root in $roots|Sort-Object -Unique){
            if(Test-Path -LiteralPath $root){
                $paths+=@(Get-ChildItem -LiteralPath $root -Filter '*.appx' -File -Recurse |Where-Object {$_.FullName -notmatch '[\\/]Debug[\\/]'}|ForEach-Object {$_.FullName})
            }
        }
    }
    $matchesFound=foreach($path in $paths){
        try{$meta=Read-FrameworkPackage $path}catch{Write-Warning "Could not read $path";continue}
        if($meta -and $meta.Name -ceq $need.Name -and $meta.Publisher -eq $need.Publisher -and $meta.Version -ge [version]$need.MinVersion){$meta}
    }
    $match=$matchesFound|Sort-Object Version -Descending|Select-Object -First 1
    if(!$match){throw 'No matching x64 UWP Microsoft.VCLibs.140.00 framework found. Use -Framework with the path to the retail x64 APPX from your Windows SDK.'}
    return $match
}
