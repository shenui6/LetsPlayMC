param(
    [string]$BuildDir = 'build',
    [string]$OutputDir = 'dist/LetsPlayMC-Windows',
    [string]$QtBin = 'C:/msys64/ucrt64/bin'
)
$ErrorActionPreference = 'Stop'
$workspace = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$build = (Resolve-Path (Join-Path $workspace $BuildDir)).Path
$destination = [IO.Path]::GetFullPath((Join-Path $workspace $OutputDir))
if (-not $destination.StartsWith($workspace + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) { throw 'Output must be inside the project workspace.' }
New-Item -ItemType Directory -Force -Path $destination | Out-Null
Copy-Item -LiteralPath (Join-Path $build 'LetsPlayMC.exe') -Destination $destination
$frpc = Join-Path $build 'frpc/frpc.exe'
if (-not (Test-Path -LiteralPath $frpc)) { throw 'Verified bundled FRPC is missing from build/frpc/frpc.exe' }
Copy-Item -LiteralPath $frpc -Destination (Join-Path $destination 'frpc.exe')
& (Join-Path $QtBin 'windeployqt6.exe') --release --no-translations --no-system-d3d-compiler --no-opengl-sw (Join-Path $destination 'LetsPlayMC.exe')
if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed' }
# Walk PE imports to include libarchive, TOML, TLS and compression libraries.
$queue = [Collections.Generic.Queue[string]]::new()
Get-ChildItem -LiteralPath $destination -Recurse -File | Where-Object { $_.Extension -in '.exe','.dll' } | ForEach-Object { $queue.Enqueue($_.FullName) }
$visited = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
while ($queue.Count) {
    $binary = $queue.Dequeue()
    if (-not $visited.Add($binary)) { continue }
    $imports = & (Join-Path $QtBin 'objdump.exe') -p $binary
    if ($LASTEXITCODE -ne 0) { throw "Cannot inspect $binary" }
    foreach ($line in $imports) {
        if ($line -match 'DLL Name:\s*(\S+)') {
            $dependency = Join-Path $QtBin $Matches[1]
            $target = Join-Path $destination $Matches[1]
            if ((Test-Path -LiteralPath $dependency) -and -not (Test-Path -LiteralPath $target)) {
                Copy-Item -LiteralPath $dependency -Destination $target
                $queue.Enqueue($target)
            }
        }
    }
}
Copy-Item -LiteralPath (Join-Path $workspace 'LICENSE'),(Join-Path $workspace 'README.md'),(Join-Path $workspace 'THIRD_PARTY_NOTICES.md') -Destination $destination
$licenseDir = Join-Path $destination 'third-party-licenses'
New-Item -ItemType Directory -Force -Path $licenseDir | Out-Null
Copy-Item -LiteralPath (Join-Path $workspace 'assets/FRP-LICENSE') -Destination (Join-Path $licenseDir 'FRP-LICENSE.txt')
$buildLicenses = Join-Path $build 'third-party-licenses'
if (Test-Path -LiteralPath $buildLicenses) {
    Get-ChildItem -LiteralPath $buildLicenses -Directory | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $licenseDir -Recurse -Force
    }
}
Copy-Item -LiteralPath (Join-Path $workspace 'assets/fonts/OFL-NotoSans.txt'),(Join-Path $workspace 'assets/fonts/OFL-NotoSansSC.txt'),(Join-Path $workspace 'assets/fonts/OFL-SourceHanSans.txt') -Destination $licenseDir
$prefix = Split-Path $QtBin -Parent
$upstreamLicenses = Join-Path $prefix 'share/licenses'
if (Test-Path -LiteralPath $upstreamLicenses) {
    Get-ChildItem -LiteralPath $upstreamLicenses -Directory | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $licenseDir -Recurse -Force
    }
}
Write-Output "Portable application: $destination"
