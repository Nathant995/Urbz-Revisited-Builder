[CmdletBinding()]
param([Parameter(Mandatory)][string]$ISO,[string]$ExtractTo,[switch]$FullHash)
$ErrorActionPreference='Stop'
$item=Get-Item -LiteralPath $ISO
if ($item.PSIsContainer -or $item.Extension -notin '.iso','.xiso' -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Choose a regular ISO or XISO file.' }
if ($item.Length -gt 9GB) {throw 'Image exceeds the supported single-disc size.'}
$f=[IO.File]::OpenRead((Get-Item -LiteralPath $ISO).FullName)
$br=[IO.BinaryReader]::new($f)
$r=[ordered]@{Status='Scanning';ImageBytes=$f.Length;Files=0;Directories=0;DataFiles=0;MovieFiles=0;XbeSHA1=$null;ExpectedSHA1='5712b6a3e2eaaacfcae228cf6154ade499a0033c';ExactMatch=$false}
function Read-Range([long]$Offset,[int]$Count) {
    if ($Offset -lt 0 -or $Count -lt 0 -or $Offset+$Count -gt $f.Length) {throw "Invalid extent at $Offset"}
    $f.Position=$Offset
    $b=$br.ReadBytes($Count)
    if ($b.Length -ne $Count) {throw 'Short read'}
    return ,$b
}
try {
    $base=$null
    foreach($candidate in @(0L,0x18300000L)){
        if($f.Length -lt ($candidate+67584)){continue}
        $v=Read-Range ($candidate+65536) 2048
        $sig='MICROSOFT*XBOX*MEDIA'
        if([Text.Encoding]::ASCII.GetString($v,0,20) -ceq $sig -and [Text.Encoding]::ASCII.GetString($v,2028,20) -ceq $sig){$base=$candidate;break}
    }
    if ($null -eq $base){throw 'No supported Xbox partition detected'}
    $r.Partition='0x{0:X}' -f $base
    $dirs=[Collections.Stack]::new()
    $dirs.Push(@(($base+2048L*[BitConverter]::ToUInt32($v,20)),[BitConverter]::ToUInt32($v,24),0,''))
    $visited=@{}
    $entries=0
    while($dirs.Count){
        $offset,$length,$depth,$group=$dirs.Pop()
        if(!$length){continue}
        if($visited.Count -ge 128 -or $depth -gt 12 -or $length -gt 16777216 -or $visited.ContainsKey($offset)){throw 'Invalid directory structure'}
        $visited[$offset]=$true
        $r.Directories++
        $table=Read-Range $offset $length
        $todo=[Collections.Stack]::new()
        $todo.Push(0)
        $seen=@{}
        while($todo.Count){
            $i=$todo.Pop()
            if($seen.ContainsKey($i) -or $i+14 -gt $length){throw "Invalid directory link at $offset"}
            $seen[$i]=$true
            if (++$entries -gt 4096) { throw 'Too many directory entries' }
            $left=[BitConverter]::ToUInt16($table,$i)
            if($left -eq 65535){continue}
            $right=[BitConverter]::ToUInt16($table,($i+2))
            if($left){$todo.Push((4*$left))}
            if($right){$todo.Push((4*$right))}
            $at=$base+2048L*[BitConverter]::ToUInt32($table,($i+4))
            $sz=[long][BitConverter]::ToUInt32($table,($i+8))
            $n=$table[$i+13]
            if(!$n -or $i+14+$n -gt $length -or ($sz -and $at+$sz -gt $f.Length)){throw "Invalid entry at $offset + $i"}
            $name=[Text.Encoding]::ASCII.GetString($table,($i+14),$n)
            if($table[$i+12] -band 16){
                $category=$group
                if(!$depth){$category=$name}
                $dirs.Push(@($at,$sz,($depth+1),$category))
                continue
            }
            $r.Files++
            if($sz -and $group -eq 'DATA'){$r.DataFiles++}
            if($sz -and $group -eq 'movies'){$r.MovieFiles++}
            if(!$depth -and $name -eq 'default.xbe'){
                if($r.XbeSHA1 -or $sz -lt 4 -or $sz -gt 67108864){throw 'Unexpected executable size or duplicate entry'}
                $bytes=Read-Range $at $sz
                if([Text.Encoding]::ASCII.GetString($bytes,0,4) -cne 'XBEH'){throw 'Bad XBE header'}
                $r.XbeBytes=$sz
                $sha=[Security.Cryptography.SHA1]::Create()
                try{$r.XbeSHA1=[BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-','').ToLowerInvariant()}finally{$sha.Dispose()}
                $sha256=[Security.Cryptography.SHA256]::Create()
                try{$r.XbeSHA256=[BitConverter]::ToString($sha256.ComputeHash($bytes)).Replace('-','').ToLowerInvariant()}finally{$sha256.Dispose()}
                $r.ExactMatch=($r.XbeSHA256 -eq '366a440742e21b833fe8e1a5a782b58bee23c5c982797f23773d9c244fbb88b4' -and $r.XbeSHA1 -eq $r.ExpectedSHA1 -and $sz -eq 3035136)
            }
        }
    }
    if ($FullHash){$f.Position=0;$r.ImageSHA256=(Get-FileHash -InputStream $f -Algorithm SHA256).Hash}
    if(!$r.XbeSHA1){throw 'No default.xbe at Xbox root'}
    if(!$r.DataFiles -or !$r.MovieFiles){throw 'Missing or empty DATA or movies directory'}
    if(!$r.ExactMatch){throw 'Executable differs from the reference revision'}
    $r.Status='Reference XBE matches and directory ranges are valid'
    if($ExtractTo){[IO.File]::WriteAllBytes($ExtractTo,$bytes)}
    [pscustomobject]$r
} finally {
    $br.Dispose()
}
