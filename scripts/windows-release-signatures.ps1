[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('ListUnsigned','Verify')][string]$Action,
    [Parameter(Mandatory)][string]$Path
)
$ErrorActionPreference = 'Stop'
$item = Get-Item -LiteralPath $Path
$signable = @('.exe', '.dll', '.msi')
$files = @(if ($item.PSIsContainer) {
    Get-ChildItem -LiteralPath $item.FullName -Recurse -File | Where-Object Extension -in $signable
} elseif ($item.Extension -in $signable) { $item })
if (!$files) { throw "No Windows executables or installers found in $Path" }
$unsigned = @(foreach ($file in $files) {
    $signature = Get-AuthenticodeSignature -LiteralPath $file.FullName
    if ($signature.Status -eq 'Valid') { continue }
    if ($Action -eq 'ListUnsigned' -and $signature.Status -eq 'NotSigned') { $file.FullName }
    else { throw "Invalid or missing Authenticode signature on $($file.Name): $($signature.Status)" }
})
if ($Action -eq 'ListUnsigned' -and $unsigned) {
    $delimiter = [guid]::NewGuid().ToString()
    @("files<<$delimiter") + $unsigned + @($delimiter) | Add-Content -LiteralPath $env:GITHUB_OUTPUT -Encoding utf8
}
Write-Host "Checked $($files.Count) Windows files. Unsigned: $($unsigned.Count)"
