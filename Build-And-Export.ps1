[CmdletBinding()]
param (
    [string] $Destination = 'C:\Program Files\Common Files\VST3\Test'
)

$ErrorActionPreference = 'Stop'

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
    throw 'Visual Studio Installer was not found. Install Visual Studio Build Tools with the C++ desktop workload.'
}

# The generated solution uses the Visual Studio 2026 (18.x) C++ toolset.
$vswhereArguments = @(
    '-latest', '-products', '*', '-version', '[18.0,19.0)',
    '-requires', 'Microsoft.Component.MSBuild', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
    '-find', 'MSBuild\Current\Bin\amd64\MSBuild.exe'
)
$msbuild = & $vswhere @vswhereArguments | Select-Object -First 1
if ($LASTEXITCODE -ne 0 -or -not $msbuild) {
    throw 'MSBuild and the Visual Studio 2026 C++ build tools are required.'
}

$buildDirectory = Join-Path $PSScriptRoot 'Afterimage\Builds\VisualStudio2026'
$solution = Join-Path $buildDirectory 'Afterimage.sln'
& $msbuild $solution /p:Configuration=Release /p:Platform=x64 /m /nr:false /v:minimal
if ($LASTEXITCODE -ne 0) {
    throw "Release build failed with exit code $LASTEXITCODE."
}

$bundle = Join-Path $buildDirectory 'x64\Release\VST3\Afterimage.vst3'
$pluginBinary = Join-Path $bundle 'Contents\x86_64-win\Afterimage.vst3'
if (-not (Test-Path -LiteralPath $pluginBinary -PathType Leaf)) {
    throw "The VST3 binary was not found at '$pluginBinary'."
}

$installedBundle = Join-Path $Destination 'Afterimage.vst3'
$installedContents = Join-Path $installedBundle 'Contents'
try {
    New-Item -ItemType Directory -Path $installedContents -Force | Out-Null
    Get-ChildItem -LiteralPath (Join-Path $bundle 'Contents') -Force |
        Copy-Item -Destination $installedContents -Recurse -Force
}
catch {
    throw "Could not export to '$installedBundle'. Close Ableton Live if it has the plugin loaded, and run PowerShell as Administrator if the destination requires it. $($_.Exception.Message)"
}

Write-Host "Exported $installedBundle"
