$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)

$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$game = Join-Path $root 'game'
$bin = Join-Path $root 'bin\x64\Release'
$objects = Join-Path $root 'bin\obj'
$setup = Join-Path $objects 'setup\x64\Release\bootstrap\setup.exe'
$output = Join-Path $root 'dist\CS OpenClient 1.6 Setup.exe'
$modules = [ordered]@{
    'hl.exe'                           = 'launcher\launcher.vcxproj'
    'steam_api.dll'                    = 'steam_backend\steam_api.vcxproj'
    'mss32.dll'                        = 'external\miles\mss32_x64.vcxproj'
    'valve\cl_dlls\GameUI.dll'          = 'projects\vs2026\GameUI.vcxproj'
    'cstrike\cl_dlls\client.dll'        = 'projects\vs2026\cstrike_cdll.vcxproj'
    'hw.dll'                           = 'projects\vs2026\hw_engine.vcxproj'
    'vgui2.dll'                        = 'vgui2\vgui2.vcxproj'
    'tier0.dll'                        = 'tier0\tier0.vcxproj'
    'vgui.dll'                         = 'utils\vgui\vgui.vcxproj'
    'FileSystem_Stdio.dll'              = $null
    'valve\cl_dlls\particleman.dll'     = 'projects\vs2026\particleman.vcxproj'
    'a3dapi.dll'                       = 'projects\vs2026\a3dapi.vcxproj'
    'proxy.dll'                        = 'projects\vs2026\Proxy.vcxproj'
    'DemoPlayer.dll'                   = 'HLTV\DemoPlayer\demoplayer.vcxproj'
    'Core.dll'                         = 'HLTV\Core\Core.vcxproj'
    'cstrike\dlls\mp.dll'               = 'projects\vs2026\cstrikedll.vcxproj'
    'hlds.exe'                         = 'projects\vs2026\hlds.vcxproj'
    'hltv.exe'                         = 'projects\vs2026\HLTV.vcxproj'
    'swds.dll'                         = 'swds\swds.vcxproj'
}
$msbuildOptions = @('/t:Build', '/m', '/p:Configuration=Release', '/p:Platform=x64',
    '/p:PlatformToolset=v143', '/p:WindowsTargetPlatformVersion=10.0.26100.0', '/v:minimal')

function Invoke-BuildStep($program, $arguments) {
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "Failed: $program (exit code $LASTEXITCODE)" }
}

function Copy-FileToStage($source, $relative) {
    $destination = Join-Path $stage $relative
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination) | Out-Null
    Copy-Item -LiteralPath $source -Destination $destination -Force
}

$lock = $null
$stage = $null
try {
    foreach ($asset in @('cstrike\liblist.gam', 'valve\halflife.wad')) {
        if (!(Test-Path -LiteralPath (Join-Path $game $asset) -PathType Leaf)) {
            throw "Missing game\$asset. Put your game data in game\ as described in README.md."
        }
    }
    if (!(Get-ChildItem -Path (Join-Path $game 'cstrike\maps\*.bsp') -File)) {
        throw 'Missing maps in game\cstrike\maps.'
    }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $msbuild = if (Test-Path -LiteralPath $vswhere) {
        & $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\Current\Bin\MSBuild.exe' |
            Select-Object -First 1
    }
    if (!$msbuild) { throw 'MSBuild not found. Install Visual Studio Build Tools with Desktop development with C++.' }
    $cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source
    if (!$cmake) { throw 'CMake not found in PATH. Install CMake 3.20 or newer.' }

    New-Item -ItemType Directory -Force -Path $objects | Out-Null
    try {
        $lock = [IO.File]::Open((Join-Path $objects 'setup-build.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
    } catch [IO.IOException] {
        throw 'Another setup build is running, or the build lock could not be opened.'
    }

    $installed = Join-Path $root 'external\installed\x64-windows-static-md'
    $bundled = Join-Path $root 'external\deps\x64-windows-static-md'
    $dependencyCheck = 'lib\SDL2-static.lib'
    if (!(Get-Item -LiteralPath $installed -Force -ErrorAction SilentlyContinue) -and
        (Test-Path -LiteralPath (Join-Path $bundled $dependencyCheck) -PathType Leaf)) {
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $installed) | Out-Null
        New-Item -ItemType Junction -Path $installed -Target $bundled | Out-Null
    }
    if (!(Test-Path -LiteralPath (Join-Path $installed $dependencyCheck) -PathType Leaf)) {
        throw "Missing x64 dependencies in '$installed'. See README.md."
    }

    $step = 0
    $total = $modules.Count + 2
    foreach ($module in $modules.Keys) {
        Write-Output "@@progress $step $total $module"
        Write-Output "Building $module"
        if ($modules[$module]) {
            Invoke-BuildStep $msbuild (@((Join-Path $root $modules[$module])) + $msbuildOptions)
        } else {
            $source = Join-Path $root 'filesystem_recon'
            $build = Join-Path $objects 'filesystem_recon-x64'
            Invoke-BuildStep $cmake @('-S', $source, '-B', $build, '-A', 'x64')
            Invoke-BuildStep $cmake @('--build', $build, '--config', 'Release')
            Copy-Item -LiteralPath (Join-Path $build 'Release\FileSystem_Stdio.dll') -Destination $bin -Force
        }
        ++$step
    }
    Write-Output "@@progress $step $total Setup"
    Invoke-BuildStep $msbuild (@((Join-Path $root 'installer\setup.vcxproj')) + $msbuildOptions)
    & (Join-Path $PSScriptRoot 'assert_x64_pe.ps1') -Root (Split-Path -Parent $setup) -Modules 'setup.exe'
    ++$step

    Write-Output "@@progress $step $total Packaging"
    $stage = Join-Path $objects ('setup-stage-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $stage | Out-Null
    $ignoredFiles = @('*.exe', '*.dll', '*.so', '*.asi', '*.ocx', '*.drv', '*.cpl', '*.pdb',
        '*.log', '*.dmp', '*.dem', '*.hpk', '*.hp2',
        '*.bak', '*.bak-*', '*.original_backup', '*.tmp', 'cs16-perf-*.csv', 'config.cfg', 'userconfig.cfg',
        'autoexec.cfg', 'listip.cfg', 'banned.cfg', 'sound_quality.txt', 'cs16_friends.ini', 'cs16_avatars.ini',
        'cs16_steam_mode.txt', 'steam_appid.txt', 'serverbrowser_servers.txt', 'ServerBrowser.vdf',
        'GameServerConfig.vdf', 'InGameDialogConfig.vdf', 'voice_ban.dt', 'tempdecal.wad', 'motd_temp.html')
    $ignoredDirs = @('cstrike_downloads', 'steam_user_data', 'htmlcache', 'avatars_cache', 'screenshots', 'save',
        (Join-Path $game 'servers'), (Join-Path $game 'cstrike\servers'))
    $robocopyArgs = @($game, $stage, '/E', '/COPY:DT', '/XJ', '/R:1', '/W:1',
        '/NFL', '/NDL', '/NJH', '/NJS', '/NP', '/XF') + $ignoredFiles + @('/XD') + $ignoredDirs
    & robocopy.exe @robocopyArgs
    if ($LASTEXITCODE -ge 8) { throw "Game data copy failed (robocopy exit code $LASTEXITCODE)." }

    foreach ($module in $modules.Keys) {
        Copy-FileToStage (Join-Path $bin $module) $module
    }
    foreach ($name in @('BotProfile.db', 'BotPackList.db', 'BotChatter.db', 'bot.cfg')) {
        Copy-FileToStage (Join-Path $root "cstrike\$name") "cstrike\$name"
    }
    Copy-FileToStage (Join-Path $root 'LICENSE') 'OPENCLIENT-LICENSE.txt'
    Copy-FileToStage (Join-Path $root 'README.md') 'OPENCLIENT-README.md'
    $bindings = Get-Content -LiteralPath (Join-Path $game 'cstrike\gfx\shell\kb_def.lst') | ForEach-Object {
        if ($_ -match '^\s*"([^"\\]+)"\s+"([+a-zA-Z0-9_ ]+)"\s*$') {
            'bind "{0}" "{1}"' -f $Matches[1], $Matches[2]
        }
    }
    Set-Content -LiteralPath (Join-Path $stage 'cstrike\config.cfg') -Value (@('unbindall') + $bindings + @('+mlook')) -Encoding Ascii
    & (Join-Path $PSScriptRoot 'assert_x64_pe.ps1') -Root $stage -Scan
    & (Join-Path $PSScriptRoot 'pack_payload.ps1') -SetupExe $setup -SourceDir $stage -OutFile $output
    Write-Output "@@progress $total $total Done"
    Write-Output "Setup ready: $output"
} catch {
    Write-Error -ErrorAction Continue $_
    exit 1
} finally {
    if ($stage -and (Test-Path -LiteralPath $stage)) { Remove-Item -LiteralPath $stage -Recurse -Force }
    if ($lock) { $lock.Dispose() }
}
