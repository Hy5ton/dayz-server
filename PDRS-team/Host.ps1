param([switch]$CheckOnly,[switch]$Local)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
if (!$env:DAYZ_SERVER){$env:DAYZ_SERVER='C:\Program Files (x86)\Steam\steamapps\common\DayZServer'}
$dir=$env:DAYZ_SERVER
$exe=Join-Path $dir 'DayZServer_x64.exe'
if (!(Test-Path -LiteralPath $exe)){throw "Set DAYZ_SERVER to your DayZ Server directory. Missing $exe"}
$cfg="$root\Host.cfg"
if ($Local) {$cfg="$root\serverDZ.cfg"}
if (!(Test-Path -LiteralPath $cfg)){Copy-Item "$root\serverDZ.cfg" $cfg}
$settings=Get-Content $cfg -Raw
if ($settings -notmatch '(?m)^\s*password\s*=\s*"[A-Za-z0-9_-]{1,64}"\s*;' -or ([regex]::Matches($settings,'(?im)^\s*password\s*=')).Count -ne 1){throw 'Use one 1-64 character password in Host.cfg (letters, digits, _ or -).'}
if ($settings -notmatch '(?m)^\s*verifySignatures\s*=\s*2\s*;'){throw 'Expected verifySignatures=2; in Host.cfg'}
if (!(Test-Path "$root\PDRS-team.chernarusplus\db\types.xml")){& "$root\Prepare.ps1"}
if (!(Test-Path "$root\profiles\BT_admins.json")){throw 'Missing profiles\BT_admins.json'}
$null=Get-Content "$root\profiles\BT_admins.json" -Raw -Encoding UTF8|ConvertFrom-Json
$null=Get-Content "$root\PDRS-team.chernarusplus\rules.json" -Raw -Encoding UTF8|ConvertFrom-Json
$null=Get-Content "$root\PDRS-team.chernarusplus\presets.json" -Raw -Encoding UTF8|ConvertFrom-Json
$key="$root\@PDRS-team\Keys\PDRSTeam06.bikey"
$dest="$dir\keys\PDRSTeam06.bikey"
if (!(Test-Path $key) -or !(Test-Path "$root\@PDRS-team\Addons\PDRS-team.pbo.PDRSTeam06.bisign")){throw 'Missing key or signed mod'}
if ((Test-Path $dest) -and (Get-FileHash $key).Hash -ne (Get-FileHash $dest).Hash){throw 'Different key already installed'}
$tf="$root\2646817942"
if(!(Test-Path "$tf\meta.cpp")){$tf=[IO.Path]::GetFullPath("$dir\..\..\workshop\content\221100\2646817942")}
if(!(Test-Path "$tf\meta.cpp") -or (Get-Content "$tf\meta.cpp" -Raw) -notmatch 'publishedid\s*=\s*2646817942;'){throw 'Copy original Tactical Flava folder 2646817942 next to START.cmd'}
$pub="$tf\keys\Wayward.bikey"
$installed="$dir\keys\Wayward.bikey"
if((Get-FileHash $pub).Hash -ne '6939CC2AA0151EA48FDC6774D3050A8BB39231027DA5CC90C9028594EFBFD10B'){throw 'Unexpected TF signing key. Verify Workshop version.'}
foreach($file in 'armor_a','clothing_a','grenades_a','optic_a','script_a','weapon_a','weapon_b','weapon_c'){
    if(!(Test-Path "$tf\addons\$file.pbo") -or !(Test-Path "$tf\addons\$file.pbo.Wayward.bisign")){throw "Missing TF file: $file"}
}
if((Test-Path $installed) -and (Get-FileHash $installed).Hash -ne (Get-FileHash $pub).Hash){throw 'Different Wayward key installed'}
if(!$CheckOnly -and !(Test-Path $installed)){Copy-Item $pub $installed}
if ($CheckOnly){Write-Host 'Preflight OK. Did not start server.';return}
if (!(Test-Path $dest)){Copy-Item $key $dest}
if(Get-Process DayZServer_x64 -ErrorAction SilentlyContinue){throw 'DayZ already running'}
$arguments='-port=2302 "-config={0}" "-profiles={1}\profiles" "-mission={1}\PDRS-team.chernarusplus" "-mod={2};{1}\@PDRS-team" -limitFPS=100 -noPause -dologs -adminlog' -f $cfg,$root,$tf
if ($Local) {$arguments='-ip=127.0.0.1 '+$arguments}
$restartMarker="$root\profiles\tvt.restart"
$readyMarker="$root\profiles\tvt.ready"
$stopMarker="$root\profiles\tvt.stop"
foreach ($marker in $restartMarker,$readyMarker,$stopMarker) {
    if (Test-Path -LiteralPath $marker) { Remove-Item -LiteralPath $marker -Force }
}
while ($true) {
    $since=Get-Date
    $server=Start-Process -FilePath $exe -WorkingDirectory $dir -ArgumentList $arguments -WindowStyle Hidden -PassThru
    Write-Host "DayZ started, PID $($server.Id). Checking mission..."
    $ready=$false
    for ($i=0; $i -lt 240; $i++) {
        if ($server.WaitForExit(1000)) { break }
        $marker=Get-Item -LiteralPath $readyMarker -ErrorAction SilentlyContinue
        if ($marker -and $marker.LastWriteTime -ge $since) {
            $ready=$true
            Write-Host "Mission ready. PID $($server.Id). Use Stop.cmd to stop after players disconnect." -ForegroundColor Green
            break
        }
    }
    if (!$ready -and !$server.HasExited) { Write-Warning 'Still running, mission not confirmed. Check profiles logs.' }
    $server.WaitForExit()
    $code=$server.ExitCode
    Write-Host ("DayZ exit code: {0} (0x{0:X8})" -f $code)
    if (Test-Path -LiteralPath $restartMarker) {
        Remove-Item -LiteralPath $restartMarker -Force
        if (Test-Path -LiteralPath $readyMarker) { Remove-Item -LiteralPath $readyMarker -Force }
        if (!(Test-Path -LiteralPath $stopMarker)) { continue }
        break
    }
    if (!$ready -or $code -ne 0) { throw 'Check the DayZ error dialog and profiles logs.' }
    break
}

