# Builds the mod into dist\<game version>: Emulator, Recomp and Luma3DS.
param([string]$DevkitARM='C:\devkitPro\devkitARM')
$ErrorActionPreference='Stop'
$modProfile = [IO.File]::ReadAllText((Join-Path $PSScriptRoot '..\mod.json')) | ConvertFrom-Json
$dist = Join-Path $PSScriptRoot "dist\$($modProfile.gameVersion)"
# Each build starts from an empty folder.
if (Test-Path -LiteralPath $dist) { Remove-Item -LiteralPath $dist -Recurse -Force }
foreach ($platform in 'citra', 'luma') {
    python (Join-Path $PSScriptRoot 'tools\build.py') --devkitarm $DevkitARM --platform $platform --dist $dist `
        --build (Join-Path $PSScriptRoot 'build')
    if ($LASTEXITCODE -ne 0) { throw 'Compilation du mod MM echouee.' }
}
