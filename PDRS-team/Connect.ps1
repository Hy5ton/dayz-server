$ErrorActionPreference='Stop'
if (!$env:DAYZ_CLIENT){$env:DAYZ_CLIENT='C:\Program Files (x86)\Steam\steamapps\common\DayZ'}
$exe=Join-Path $env:DAYZ_CLIENT 'DayZ_BE.exe'
if (!(Test-Path $exe)){throw 'Set DAYZ_CLIENT to your DayZ directory'}
$pdrs=Join-Path $PSScriptRoot '@PDRS-team'
if (!(Test-Path "$pdrs\Addons\PDRS-team.pbo") -or !(Test-Path "$pdrs\Addons\PDRS-team.pbo.PDRSTeam06.bisign")){throw 'Missing signed PDRS-team mod'}
$tf=Join-Path $PSScriptRoot '2646817942'
if (!(Test-Path "$tf\meta.cpp")){$tf=[IO.Path]::GetFullPath("$env:DAYZ_CLIENT\..\..\workshop\content\221100\2646817942")}
if (!(Test-Path "$tf\meta.cpp") -or (Get-Content "$tf\meta.cpp" -Raw) -notmatch 'publishedid\s*=\s*2646817942;'){throw 'Subscribe to Tactical Flava (Steam Workshop 2646817942) and wait for download'}
foreach ($file in 'armor_a','clothing_a','grenades_a','optic_a','script_a','weapon_a','weapon_b','weapon_c'){
    if (!(Test-Path "$tf\addons\$file.pbo") -or !(Test-Path "$tf\addons\$file.pbo.Wayward.bisign")){throw "Missing Tactical Flava file: $file"}
}
$addr=(Read-Host 'Server IPv4 or hostname without ports').Trim()
if ($addr -notmatch '^[a-zA-Z0-9.-]{1,253}$'){throw 'Use only IP address or DNS name'}
$nick=(Read-Host 'Player name').Trim()
if (!$nick -or $nick.Length -gt 32 -or $nick -match '["\r\n]'){throw 'Invalid player name'}
$secret=Read-Host 'Game password' -AsSecureString
$plain=([Net.NetworkCredential]::new('',$secret)).Password
if ($plain -notmatch '^[A-Za-z0-9_-]{1,64}$'){throw 'Check game password'}
Push-Location $env:DAYZ_CLIENT
try {
    & $exe 0 1 1 -exe DayZ_x64.exe "-name=$nick" "-mod=$tf;$pdrs" "-connect=$($addr):2302:2305" "-password=$plain"
}finally{Pop-Location; $plain=$null; $secret.Dispose()}
