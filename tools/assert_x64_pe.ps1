param(
    [Parameter(Mandatory = $true)][string]$Root,
    [string]$Modules,
    [switch]$Scan
)

$ErrorActionPreference = 'Stop'

function Assert-X64PE([string]$Path) {
    $stream = [System.IO.File]::OpenRead($Path)
    $reader = [System.IO.BinaryReader]::new($stream)
    try {
        if ($stream.Length -lt 0x40 -or $reader.ReadUInt16() -ne 0x5A4D) {
            throw "Not a PE file: $Path"
        }
        $stream.Position = 0x3C
        $offset = $reader.ReadUInt32()
        if ($offset -gt $stream.Length - 26) {
            throw "Invalid PE header: $Path"
        }
        $stream.Position = $offset
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
            throw "Not an x64 executable: $Path"
        }
        $stream.Position = $offset + 24
        if ($reader.ReadUInt16() -ne 0x20B) {
            throw "Not a PE32+ executable: $Path"
        }
    }
    finally {
        $reader.Dispose()
    }
}

function Test-MZHeader([string]$Path) {
    $stream = [System.IO.File]::OpenRead($Path)
    try {
        return $stream.Length -ge 2 -and $stream.ReadByte() -eq 0x4D -and $stream.ReadByte() -eq 0x5A
    }
    finally {
        $stream.Dispose()
    }
}

if ($Scan) {
    $files = @(Get-ChildItem -LiteralPath $Root -Recurse -File -Force |
        Where-Object {
            $_.Extension -in '.dll', '.exe', '.asi', '.ocx', '.drv', '.cpl' -or
            ($_.Extension -eq '.scr' -and (Test-MZHeader $_.FullName))
        })
}
else {
    $names = @($Modules -split '\s+' | Where-Object { $_ })
    if ($names.Count -eq 0) { throw 'No modules to check.' }
    $files = @($names | ForEach-Object {
        $path = Join-Path $Root $_
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
            throw "Missing module: $path"
        }
        Get-Item -LiteralPath $path
    })
}

foreach ($file in $files) { Assert-X64PE $file.FullName }
Write-Host "Verified x64 PE files: $($files.Count)"
