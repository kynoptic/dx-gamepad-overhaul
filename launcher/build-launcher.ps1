<#
.SYNOPSIS
Builds the launcher, the haptics probe and Setup without installing anything.

.DESCRIPTION
Fetches the SDL3 developer package the launcher pins, builds launcher.sln, the
haptics probe and Setup (without its payload) in this folder, and runs the
launcher's unit tests, which cover Setup's pure units too. Unlike
build.ps1 at the repository root, it writes nothing to a game folder: the
outputs stay under launcher\ and their paths and hashes are printed.

Needs Visual Studio Build Tools with the "Desktop development with C++"
workload, and network access to github.com for the SDL3 package.

.EXAMPLE
powershell -NoProfile -ExecutionPolicy Bypass -File launcher\build-launcher.ps1
#>
$ErrorActionPreference = 'Stop'
$launcher = Split-Path -Parent $MyInvocation.MyCommand.Path

function Invoke-Checked {
    param([string]$What, [scriptblock]$Command)
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "$What failed with exit code $LASTEXITCODE" }
}

Invoke-Checked 'fetch-sdl3' {
    & "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File (Join-Path $launcher 'fetch-sdl3.ps1')
}

$msbuild = $env:MSBUILD
if (-not $msbuild) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        $found = @(& $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe')
        if ($found.Count -gt 0) { $msbuild = $found[0].Trim() }
    }
}
if (-not $msbuild -or -not (Test-Path $msbuild)) { throw 'MSBuild not found; set $env:MSBUILD or install Visual Studio Build Tools' }

Invoke-Checked 'launcher build' {
    & $msbuild (Join-Path $launcher 'launcher.sln') -p:Configuration=Release -p:Platform=Win32 -m -verbosity:minimal -nologo
}
Invoke-Checked 'unit tests' { & (Join-Path $launcher 'tests\Release\tests.exe') }
Invoke-Checked 'probe build' {
    & $msbuild (Join-Path $launcher 'probe\hapticsprobe.vcxproj') -p:Configuration=Release -p:Platform=Win32 -m -verbosity:minimal -nologo
}
# Without a payload, so it only runs with /payload <file>; merge\release.py builds the release Setup.
Invoke-Checked 'Setup build' {
    & $msbuild (Join-Path $launcher 'setup\setup.vcxproj') -p:Configuration=Release -p:Platform=Win32 -m -verbosity:minimal -nologo
}

$outputs = @(
    (Join-Path $launcher 'Release\DeusEx.exe'),
    (Join-Path $launcher 'probe\Release\hapticsprobe.exe'),
    (Join-Path $launcher 'setup\Release\Setup.exe')
)
foreach ($file in $outputs) {
    if (-not (Test-Path $file)) { throw "expected output missing: $file" }
    $hash = (Get-FileHash -Algorithm SHA256 -Path $file).Hash
    Write-Host ("{0}  {1} bytes  {2}" -f $hash, (Get-Item $file).Length, $file)
}
Write-Host 'Built. merge\release.py packs these into the player Setup; docs\building.md has the installed layout.'
