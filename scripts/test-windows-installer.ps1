[CmdletBinding()]
param([Parameter(Mandatory)][string]$Installer)
$ErrorActionPreference = 'Stop'
$msi = (Get-Item -LiteralPath $Installer).FullName
$id = [guid]::NewGuid().ToString('N')
$temp = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { [IO.Path]::GetTempPath() }
$work = Join-Path $temp "lpmc-msi-$id"
$destination = Join-Path $work 'Custom install directory'
New-Item -ItemType Directory -Path $work | Out-Null

function Invoke-Installer([string]$Mode, [string]$Options) {
    $log = Join-Path $work "msi-$Mode.log"
    $args = "/$Mode `"$msi`" /qn /norestart /l*v `"$log`" $Options"
    $p = Start-Process -FilePath "$env:SystemRoot/System32/msiexec.exe" -ArgumentList $args -WindowStyle Hidden -Wait -PassThru
    if ($p.ExitCode -ne 0) {
        Get-Content -LiteralPath $log -Tail 100
        throw "MSI action $Mode returned $($p.ExitCode)"
    }
}

Invoke-Installer i "INSTALLFOLDER=`"$destination`" LPMC_DESKTOP=0 LPMC_ALIAS=$id"
try {
    $exe = Get-Item -LiteralPath (Join-Path $destination 'LetsPlayMC.exe')
    $registry = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths'
    $aliasPath = Get-ChildItem -LiteralPath $registry | Where-Object PSChildName -like "LetsPlayMC-*-$id.exe"
    if (!$aliasPath -or $aliasPath.GetValue('') -ne $exe.FullName) { throw 'MSI did not register the custom launch alias' }
    $shortcut = if ($aliasPath.PSChildName -match '^LetsPlayMC-(Dev-)?(amd64|arm64)-') {
        $product = if ($Matches[1]) { 'LetsPlayMC Dev' } else { 'LetsPlayMC' }
        Join-Path ([Environment]::GetFolderPath('CommonDesktopDirectory')) "$product ($($Matches[2])).lnk"
    } else { throw 'MSI registered an unexpected alias name' }
    if (Test-Path -LiteralPath $shortcut) { throw 'MSI created a desktop shortcut despite opting out' }
    $png = Join-Path $work 'installed.png'
    $previousPath = $env:PATH
    try {
        $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
        $p = Start-Process -FilePath $exe.FullName -ArgumentList "--offline --screenshot `"$png`"" -Wait -PassThru
    } finally { $env:PATH = $previousPath }
    if ($p.ExitCode -ne 0 -or !(Test-Path -LiteralPath $png -PathType Leaf)) {
        throw 'Installed LetsPlayMC failed to launch'
    }
} finally {
    Invoke-Installer x ''
}
if (Test-Path -LiteralPath $exe.FullName) { throw 'MSI did not uninstall its executable' }
if (Test-Path -LiteralPath $aliasPath.PSPath) { throw 'MSI left its Windows launch alias behind' }

Invoke-Installer i "INSTALLFOLDER=`"$destination`" LPMC_ALIAS=$id"
try {
    if (!(Test-Path -LiteralPath $shortcut -PathType Leaf)) { throw 'MSI did not create its default desktop shortcut' }
} finally {
    Invoke-Installer x ''
}
if (Test-Path -LiteralPath $shortcut) { throw 'MSI left its desktop shortcut behind' }
