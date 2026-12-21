param(
    [string]$QtRoot = (Join-Path $env:LOCALAPPDATA 'ActionPanelBuild\Qt\6.8.3\msvc2022_64'),
    [switch]$Package
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (!(Test-Path -LiteralPath (Join-Path $QtRoot 'lib\cmake\Qt6\Qt6Config.cmake'))) {
    throw "Qt 6 SDK not found at $QtRoot. Pass -QtRoot with the installed msvc2022_64 path."
}
& cmake -S $projectRoot -B (Join-Path $projectRoot 'build') -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$QtRoot"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
& cmake --build (Join-Path $projectRoot 'build') --config Release --parallel 1
if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }
$env:PATH = (Join-Path $QtRoot 'bin') + ';' + $env:PATH
$env:QT_PLUGIN_PATH = Join-Path $QtRoot 'plugins'
& ctest --test-dir (Join-Path $projectRoot 'build') -C Release --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed.' }
if ($Package) {
    $destination = Join-Path $projectRoot 'dist\ActionPanel'
    & cmake --install (Join-Path $projectRoot 'build') --config Release --prefix $destination
    if ($LASTEXITCODE -ne 0) { throw 'Install failed.' }
    & (Join-Path $QtRoot 'bin\windeployqt.exe') --release --no-translations --no-opengl-sw --no-system-d3d-compiler --no-compiler-runtime $destination
    if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed.' }
    Copy-Item -LiteralPath (Join-Path $projectRoot 'src\qt.conf') -Destination $destination -Force
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -products '*' -property installationPath
    $crtBase = Join-Path $vs 'VC\Redist\MSVC'
    $crt = Get-ChildItem -LiteralPath $crtBase -Directory | Where-Object { $_.Name -match '^\d+\.' } | Sort-Object Name -Descending | Select-Object -First 1
    $crtPath = Join-Path $crt.FullName 'x64\Microsoft.VC143.CRT'
    Copy-Item -Path (Join-Path $crtPath '*.dll') -Destination $destination -Force
    Copy-Item -LiteralPath (Join-Path $projectRoot 'README.md') -Destination $destination
    Copy-Item -LiteralPath (Join-Path $projectRoot 'THIRD_PARTY.md') -Destination $destination
    $licenseSource = Join-Path $projectRoot 'licenses'
    if (Test-Path -LiteralPath $licenseSource) { Copy-Item -LiteralPath $licenseSource -Destination $destination -Recurse -Force }
    Copy-Item -LiteralPath (Join-Path $projectRoot 'ALIGNMENT.md') -Destination $destination -Force
    Copy-Item -LiteralPath (Join-Path $projectRoot 'examples') -Destination $destination -Recurse -Force
    Compress-Archive -Path (Join-Path $destination '*') -DestinationPath (Join-Path $projectRoot 'dist\ActionPanel-0.60.0-win-x64.zip') -Force
    Write-Output "Package: $destination"
}
