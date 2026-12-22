$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$profile=Join-Path $root 'profiles'
$marker=Join-Path $profile 'tvt.ready'
$request=Join-Path $profile 'tvt.stop'
$pattern='(?i)-profiles='+[regex]::Escape($profile)+'(?:"|\s|$)'
$match=@(Get-CimInstance Win32_Process -Filter "Name='DayZServer_x64.exe'" | Where-Object { $_.CommandLine -match $pattern })
if ($match.Count -ne 1) {throw 'Expected one server running with this folder as its profiles path. No process was stopped.'}
$server=Get-Process -Id $match[0].ProcessId
$ready=Get-Item -LiteralPath $marker -ErrorAction SilentlyContinue
if (!$ready -or $ready.LastWriteTime -lt $server.StartTime) {throw 'Mission not confirmed for this process. Wait until ready, or check profiles logs.'}
Write-Host 'Requesting mission shutdown. Ask ALL players to log out. Do not close the server console.'
Set-Content -LiteralPath $request -Value 'stop' -Encoding ASCII
for ($i=0; $i -lt 180; $i++){
    if ($server.WaitForExit(1000)){
        $code=$server.ExitCode
        Write-Host ("DayZ exit code: {0} (0x{0:X8})" -f $code)
        if ($code -ne 0){throw 'Server stopped with an error. Check the latest RPT and crash logs.'}
        Write-Host 'Server stopped.'
        return
    }
}
Write-Warning 'Still waiting. Stop request remains active; check that every player disconnected and inspect script/RPT logs. No process was force-killed.'
