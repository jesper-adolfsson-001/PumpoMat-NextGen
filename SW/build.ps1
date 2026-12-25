[CmdletBinding(DefaultParameterSetName='Test')]
param(
    [switch]$Release,
    [switch]$CloseSimulator,
    [Parameter(ParameterSetName='Gui')][switch]$Gui,
    [Parameter(ParameterSetName='Run')][switch]$Run,
    [Parameter(ParameterSetName='Test')][switch]$Test
)

$ErrorActionPreference = 'Stop'
$configuration = if ($Release) { 'Release' } else { 'Debug' }
$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
if ($cmake) {
    $compilerTools = Split-Path $cmake.Source
} else {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $installation = & $vswhere -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath
    if (!$installation) { throw 'Install CMake or Visual Studio 2022 C++ CMake tools.' }
    $compilerTools = Join-Path $installation 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
}

$rootBuild = Join-Path $PSScriptRoot 'build'
$build = $rootBuild
if ($CloseSimulator) {
    & (Join-Path $PSScriptRoot 'close-simulator.ps1') -Release:$Release
}
# Windows locks the executable while a controller session is open.
$inUse = @(Get-Process -Name PumpoMat -ErrorAction SilentlyContinue | ForEach-Object { $_.Path })
$index = 0
while ($inUse -contains (Join-Path $build "$configuration\PumpoMat.exe")) {
    $index++
    $build = Join-Path $rootBuild "alternate$index"
}
if ($index) { Write-Host "Keeping running simulator open. Building in $build" }
& "$compilerTools\cmake.exe" -S $PSScriptRoot -B $build -G 'Visual Studio 17 2022' -A x64 "-DREQUIRE_GUI:BOOL=$($Gui.IsPresent)"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& "$compilerTools\cmake.exe" --build $build --config $configuration
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& "$compilerTools\ctest.exe" --test-dir $build -C $configuration --output-on-failure
if ($LASTEXITCODE) { exit $LASTEXITCODE }
if ($Run) { & "$build\$configuration\pumpomat_sil.exe" }
if ($Gui) { Start-Process -FilePath "$build\$configuration\PumpoMat.exe" }
exit $LASTEXITCODE
