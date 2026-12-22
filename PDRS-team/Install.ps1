param([switch]$CheckOnly)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$base=Join-Path $env:SystemDrive 'PDRS-DayZ'
$dir=Join-Path $base 'Server'
if ($env:DAYZ_SERVER){$dir=$env:DAYZ_SERVER}
elseif (!(Test-Path "$dir\DayZServer_x64.exe")){
    foreach ($candidate in @('C:\Program Files (x86)\Steam\steamapps\common\DayZServer',"$env:SystemDrive\DayZServer")){
        if(Test-Path "$candidate\DayZServer_x64.exe"){$dir=$candidate;break}
    }
}
if (!$CheckOnly){
    if (!([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)){throw 'Run START.cmd as administrator.'}
    $running=Get-Process DayZServer_x64 -ErrorAction SilentlyContinue
    if($running){
        foreach($proc in $running){
            Write-Host "DayZ already running, PID $($proc.Id). No second instance started."
            $marker=Get-Item "$root\profiles\tvt.ready" -ErrorAction SilentlyContinue
            if($marker -and $marker.LastWriteTime -ge $proc.StartTime){Write-Host 'Fresh mission ready marker found.' -ForegroundColor Green}
            else{Write-Warning 'No fresh ready marker. Check profiles logs.'}
            Get-NetUDPEndpoint -OwningProcess $proc.Id -ErrorAction SilentlyContinue | Format-Table LocalAddress,LocalPort
        }
        return
    }
    if(Get-NetUDPEndpoint -LocalPort 2302,2303,2304,2305 -ErrorAction SilentlyContinue){throw 'UDP port in use. Check ports 2302-2305.'}
    if (!(Test-Path "$dir\DayZServer_x64.exe")){
        $path=Read-Host 'Existing DayZ Server directory (Enter for new SteamCMD install)'
        if($path){
            $dir=$path.Trim('"')
            if(!(Test-Path "$dir\DayZServer_x64.exe")){throw 'Invalid server directory'}
        }else{
            $tool=Join-Path $base 'SteamCMD'
            New-Item -ItemType Directory -Force -Path $tool,$dir|Out-Null
            [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
            if(!(Test-Path "$tool\steamcmd.exe")){
                Invoke-WebRequest 'https://steamcdn-a.akamaihd.net/client/installer/steamcmd.zip' -OutFile "$tool\steamcmd.zip" -UseBasicParsing
                Expand-Archive "$tool\steamcmd.zip" $tool -Force
            }
            $login=Read-Host 'Steam account name (password and Steam Guard only in SteamCMD)'
            if($login -notmatch '^[a-zA-Z0-9_]+$'){throw 'Invalid Steam login'}
            Push-Location $tool
            try{
                & "$tool\steamcmd.exe" '+force_install_dir' $dir '+login' $login '+app_update' '223350' 'validate' '+quit'
                if ($LASTEXITCODE -ne 0 -or !(Test-Path "$dir\DayZServer_x64.exe")){throw 'SteamCMD installation failed. Check login and Steam Guard.'}
            }finally{Pop-Location}
        }
    }
}
$env:DAYZ_SERVER=$dir
& "$root\Host.ps1" -CheckOnly
if($CheckOnly){return}
$rule='PDRS-Team-TvT-2302'
if(!(Get-NetFirewallRule -Name $rule -ErrorAction SilentlyContinue)){
    New-NetFirewallRule -Name $rule -DisplayName 'PDRS-team DayZ UDP' -Direction Inbound -Action Allow -Protocol UDP -LocalPort '2302-2305' -Program "$dir\DayZServer_x64.exe" |Out-Null
}
Write-Host 'Starting PDRS-team | TvT | TEST. Leave this window open. Disconnect RDP without signing out.'
& "$root\Host.ps1"

