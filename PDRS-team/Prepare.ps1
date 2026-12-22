$ErrorActionPreference='Stop'
$from=Join-Path $env:DAYZ_SERVER 'mpmissions\dayzOffline.chernarusplus'
$dest=Join-Path $PSScriptRoot 'PDRS-team.chernarusplus'
if (!(Test-Path "$from\db\types.xml")) { throw "Missing vanilla mission: $from" }
foreach ($f in Get-ChildItem $from -File -Recurse) {
    $relative=$f.FullName.Substring($from.Length+1)
    if ($relative -like 'storage*' -or $relative -eq 'init.c' -or $relative -eq 'db\types.xml') {continue}
    $out=Join-Path $dest $relative
    if (Test-Path -LiteralPath $out) {continue}
    New-Item -ItemType Directory -Force (Split-Path $out) | Out-Null
    Copy-Item -LiteralPath $f.FullName -Destination $out
}
Copy-Item -LiteralPath "$from\db\types.xml" -Destination "$dest\db\types.xml"
