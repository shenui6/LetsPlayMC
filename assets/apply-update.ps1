param([long]$WaitFor, [string]$Archive, [string]$Target, [string]$Log)
$ErrorActionPreference = 'Stop'
$Target = [IO.Path]::GetFullPath($Target)
$parent = [IO.Path]::GetDirectoryName($Target)
if (-not $parent -or -not (Test-Path -LiteralPath (Join-Path $Target 'LetsPlayMC.exe') -PathType Leaf)) { throw 'Invalid application directory' }
$original = Get-Item -LiteralPath $Target -Force
if ($original.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'The application directory cannot be a link' }
$Target = $original.FullName
$parent = [IO.Path]::GetDirectoryName($Target)
$stage = Join-Path $parent ('.letsplaymc-update-' + [guid]::NewGuid().ToString('N'))
$stage = [IO.Path]::GetFullPath($stage)
if ([IO.Path]::GetDirectoryName($stage) -ne $parent -or (Test-Path -LiteralPath $stage)) { throw 'Invalid update staging directory' }
$backup = Join-Path $stage 'previous'
$next = Join-Path $stage 'next'
$oldMoved = $false
$newMoved = $false
$complete = $false
try {
    Wait-Process -Id $WaitFor -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Path $stage | Out-Null
    $unpacked = Join-Path $stage 'archive'
    Expand-Archive -LiteralPath $Archive -DestinationPath $unpacked
    $roots = @(Get-ChildItem -LiteralPath $unpacked -Force)
    if ($roots.Count -ne 1 -or -not $roots[0].PSIsContainer -or -not (Test-Path -LiteralPath (Join-Path $roots[0].FullName 'LetsPlayMC.exe') -PathType Leaf)) { throw 'Invalid update package layout' }
    Copy-Item -LiteralPath $Target -Destination $next -Recurse
    Get-ChildItem -LiteralPath $roots[0].FullName -Force | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $next -Recurse -Force }
    $preview = Join-Path $stage 'preview.png'
    $test = Start-Process -FilePath (Join-Path $next 'LetsPlayMC.exe') -WorkingDirectory $next -ArgumentList ('--screenshot "' + $preview + '"') -PassThru -WindowStyle Hidden
    if (-not $test.WaitForExit(20000)) { $test.Kill(); $test.WaitForExit(); throw 'New application did not exit the startup test' }
    if ($test.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $preview)) { throw 'New application failed its startup test' }
    Move-Item -LiteralPath $Target -Destination $backup
    $oldMoved = $true
    Move-Item -LiteralPath $next -Destination $Target
    $newMoved = $true
    Start-Process -FilePath (Join-Path $Target 'LetsPlayMC.exe') -WorkingDirectory $Target
    $complete = $true
} catch {
    $_ | Out-String | Set-Content -LiteralPath $Log
    try {
        if ($newMoved) { Move-Item -LiteralPath $Target -Destination $next }
        if ($oldMoved) { Move-Item -LiteralPath $backup -Destination $Target }
        Start-Process -FilePath (Join-Path $Target 'LetsPlayMC.exe') -WorkingDirectory $Target
    } catch { $_ | Out-String | Add-Content -LiteralPath $Log }
} finally {
    if (($complete -or -not (Test-Path -LiteralPath $backup)) -and (Test-Path -LiteralPath $stage)) {
        $resolved = Get-Item -LiteralPath $stage -Force -ErrorAction SilentlyContinue
        if ($resolved -and $resolved.FullName -eq $stage -and -not ($resolved.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}
