# pack_payload.ps1 — appends the game data to setup.exe, producing one self-contained installer.
#   CS16PAY1 | uint32 count | {uint16 nameBytes, UTF-16 name, uint64 size}... | raw data...
#   trailer: uint64 payloadStart | "CS16OCP1"
param(
    [Parameter(Mandatory = $true)][string]$SetupExe,
    [Parameter(Mandatory = $true)][string]$SourceDir,
    [Parameter(Mandatory = $true)][string]$OutFile
)
$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $SetupExe)) { throw "no setup.exe: $SetupExe" }
if (-not (Test-Path -LiteralPath $SourceDir)) { throw "no source dir: $SourceDir" }

$root = (Resolve-Path -LiteralPath $SourceDir).Path.TrimEnd('\')
$files = @(Get-ChildItem -LiteralPath $root -Recurse -File -Force)
if ($files.Count -eq 0) { throw "source dir is empty: $root" }

$outDir = Split-Path -Parent $OutFile
if ($outDir -and -not (Test-Path -LiteralPath $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }
$partial = "$OutFile.partial"
if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial -Force }

try {
    $in = [IO.File]::OpenRead($SetupExe)
    try {
        $out = [IO.File]::Open($partial, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
        try {
            $in.CopyTo($out)
            $payloadStart = [uint64]$out.Position

            $out.Write([Text.Encoding]::ASCII.GetBytes('CS16PAY1'), 0, 8)
            $out.Write([BitConverter]::GetBytes([uint32]$files.Count), 0, 4)
            foreach ($f in $files) {
                $rel = $f.FullName.Substring($root.Length).TrimStart('\')
                $nb = [Text.Encoding]::Unicode.GetBytes($rel)
                $out.Write([BitConverter]::GetBytes([uint16]$nb.Length), 0, 2)
                $out.Write($nb, 0, $nb.Length)
                $out.Write([BitConverter]::GetBytes([uint64]$f.Length), 0, 8)
            }
            foreach ($f in $files) {
                $fs = [IO.File]::OpenRead($f.FullName)
                try { $fs.CopyTo($out) } finally { $fs.Close() }
            }
            $out.Write([BitConverter]::GetBytes([uint64]$payloadStart), 0, 8)
            $out.Write([Text.Encoding]::ASCII.GetBytes('CS16OCP1'), 0, 8)
        }
        finally {
            $out.Dispose()
        }
    }
    finally {
        $in.Dispose()
    }
    Move-Item -LiteralPath $partial -Destination $OutFile -Force
}
finally {
    if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial -Force }
}

$size = (Get-Item -LiteralPath $OutFile).Length
Write-Output ("packed: {0} files, {1:N1} MB -> {2}" -f $files.Count, ($size / 1MB), $OutFile)
