#requires -Version 7.2
[CmdletBinding(DefaultParameterSetName='Check')]
param(
    [Parameter(Mandatory, ParameterSetName='Start')]
    [Parameter(Mandatory, ParameterSetName='Frame')]
    [Parameter(Mandatory, ParameterSetName='Close')]
    [ValidatePattern('^[a-zA-Z0-9_-]{1,60}$')][string]$Run,
    [Parameter(ParameterSetName='Start')]
    [Parameter(ParameterSetName='Check')]
    [ValidateSet('DirectX9','OpenGL')][string]$Backend = 'DirectX9',
    [Parameter(ParameterSetName='Start')][string]$PresentMon,
    [Parameter(Mandatory, ParameterSetName='Frame')]
    [ValidatePattern('^[a-zA-Z0-9_-]{1,60}$')][string]$Frame,
    [Parameter(Mandatory, ParameterSetName='Close')][switch]$CloseMenu
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = Split-Path $PSScriptRoot
$lab = "$root\.scratch\game61388"
$game = "$lab\game"
$bin = "$game\bin"
$exe = "$bin\trainz.exe"
$out = "$lab\run-$Run"

function Assert-Local([string]$Path) {
    if ((Get-Item -LiteralPath $Path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "Refusing linked path: $Path"
    }
}

foreach ($path in "$root\.scratch", $lab, $game, $bin, $exe) { Assert-Local $path }
if ($PSCmdlet.ParameterSetName -in 'Frame','Close') {
    Assert-Local $out
    $record = Get-Content -LiteralPath "$out\start.json" -Raw | ConvertFrom-Json
    $target = Get-Process -Id $record.pid
    if ($target.Path -ne $exe -or $target.StartTime.ToFileTimeUtc().ToString() -ne $record.created) {
        throw 'Not the recorded lab process'
    }
    if ($Frame) {
        Assert-Local "$lab\trainz_frame.exe"
        Push-Location $root
        try {
            & "$lab\trainz_frame.exe" $target.Id "$out\frame-$Frame.bmp"
            if ($LASTEXITCODE) { throw "Window capture failed: $LASTEXITCODE" }
        } finally { Pop-Location }
    } elseif ($CloseMenu -and !$target.CloseMainWindow()) { throw 'No closable game window' }
    return
}

function Assert-Idle {
    if (Get-Process trainz,TADDaemon,Launcher,CMP -ErrorAction SilentlyContinue) {
        throw 'Trainz or its database is already running'
    }
}

Assert-Idle
if (!(Test-Path "$game\UserData" -PathType Container) -or !(Test-Path "$game\Builtin" -PathType Container)) {
    throw 'Expected a full game and UserData copy'
}
if (Get-ChildItem $game -Force -Recurse -Attributes ReparsePoint | Select-Object -First 1) {
    throw 'Refusing a game tree with reparse points'
}
if (Get-ChildItem $bin -Force -Filter '*_orig*.dll') { throw 'Renamed original in game bin' }
$version = (Get-Item $exe).VersionInfo
if ($version.FilePrivatePart -ne 61388) { throw "Unexpected build: $($version.FileVersion)" }
$renderer = "Render${Backend}_7c.dll"
$sharedModules = @('RenderSystem_7c.dll','Render3DCore_7c.dll','Render3DFoundation_7c.dll','trainznativeinterface.dll')
$requiredModules = $sharedModules + @('Render2DCore_7c.dll','WaterSystem_7c.dll',$renderer)
$hashes = [ordered]@{}
foreach ($file in @('trainz.exe','TADDaemon.exe') + $requiredModules) {
    Assert-Local "$bin\$file"
    $hashes[$file] = (Get-FileHash -LiteralPath "$bin\$file" -Algorithm SHA256).Hash
}
function Save-Modules($Process, [string[]]$Required) {
    if ($Process.HasExited) { return $false }
    $files = @(& $ps32 -NoProfile -Command "[Console]::OutputEncoding=[Text.Encoding]::UTF8; (Get-Process -Id $($Process.Id)).Modules | ForEach-Object FileName" 2>$null)
    if (!$files.Count -or $Process.HasExited) { return $false }
    $files | Set-Content "$out\$($Process.Id)-modules.txt" -Encoding UTF8
    if ($files -match '\\[^\\]*_orig[^\\]*\.dll$') { return $false }
    foreach ($file in $Required) {
        if ($files -notcontains "$bin\$file") { return $false }
    }
    return $true
}

function Save-Log($Path, $Name, $Marker) {
    if (!(Test-Path $Path) -or (Get-Item $Path).LastWriteTimeUtc -lt $started) { return $false }
    Copy-Item -LiteralPath $Path -Destination "$out\$Name.log"
    return [bool](Get-Content "$out\$Name.log" -Tail 10 | Select-String $Marker)
}

function Test-GameException($Path, $ProcessId, $Since) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { return $false }
    if ((Get-Item -LiteralPath $Path).LastWriteTimeUtc -lt $Since) { return $false }
    Assert-Local $Path
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($Path))
    try {
        if ($reader.ReadUInt32() -ne 0x504d444d) { return $false }
        $reader.BaseStream.Position = 8
        $count = $reader.ReadUInt32()
        $directory = $reader.ReadUInt32()
        if ($directory + 12L * $count -gt $reader.BaseStream.Length) { throw 'Invalid minidump directory' }
        $exception = $false
        $matching = $false
        for ($index = 0; $index -lt $count; $index++) {
            $reader.BaseStream.Position = $directory + 12L * $index
            $kind = $reader.ReadUInt32()
            $size = $reader.ReadUInt32()
            $offset = $reader.ReadUInt32()
            if ($kind -eq 6 -and $size -ge 168) { $exception = $true }
            if ($kind -eq 15 -and $size -ge 12) {
                $reader.BaseStream.Position = $offset + 4
                $matching = ($reader.ReadUInt32() -band 1) -and ($reader.ReadUInt32() -eq $ProcessId)
            }
        }
        return $exception -and $matching
    } finally { $reader.Dispose() }
}

function Read-Frames($Path, $ProcessId) {
    $runtimes = @{}
    if (Test-Path -LiteralPath $Path) {
        Import-Csv -LiteralPath $Path | Where-Object ProcessID -eq $ProcessId | ForEach-Object {
            if ($_.PresentRuntime) { $runtimes[$_.PresentRuntime]++ }
        }
    }
    return $runtimes
}

$hashes.GetEnumerator() | ForEach-Object { "$($_.Key) $($_.Value)" }
if (!$Run) { return }
$ps32 = "$env:WINDIR\SysWOW64\WindowsPowerShell\v1.0\powershell.exe"
if (!(Test-Path $ps32)) { throw 'Expected Win32 PowerShell for module inspection' }
if ($PresentMon) { $PresentMon = (Get-Item -LiteralPath $PresentMon).FullName }
$arguments = @('-windowed','-Width=1280','-Height=800')
if ($Backend -eq 'DirectX9') { $arguments += '-Render=DirectX9' }
New-Item -ItemType Directory -Path $out | Out-Null
Assert-Idle
$started = [DateTime]::UtcNow
$trainz = Start-Process $exe -WorkingDirectory $game -ArgumentList $arguments -PassThru
$record = [ordered]@{
    pid = $trainz.Id; created = $trainz.StartTime.ToFileTimeUtc().ToString()
    startedUtc = $started.ToString('o'); arguments = $arguments; expectedBackend = $Backend
    presentMon = $PresentMon; sha256 = $hashes
}
$record | ConvertTo-Json | Set-Content "$out\start.json" -Encoding UTF8
"Trainz PID=$($trainz.Id) report=$out"
$monitor = $null
$daemon = $null
$gameModules = $dbModules = $false
try {
    if ($PresentMon) {
        $session = "TrainzLab$($trainz.Id)"
        $capture = "--process_id $($trainz.Id) --session_name $session --output_file frames.csv --date_time --no_console_stats --terminate_on_proc_exit --timed 1200 --terminate_after_timed"
        try {
            $monitor = Start-Process $PresentMon -WorkingDirectory $out -ArgumentList $capture -WindowStyle Hidden -PassThru -RedirectStandardError "$out\presentmon.err"
        } catch { Write-Warning $_ }
    }
    do {
        if (!$daemon) {
            $daemon = Get-Process TADDaemon -ErrorAction SilentlyContinue | Where-Object Path -eq "$bin\TADDaemon.exe" | Select-Object -First 1
            if ($daemon) {
                [void]$daemon.Handle
                "TADDaemon PID=$($daemon.Id)"
            }
        }
        if ($daemon -and !$dbModules) { $dbModules = Save-Modules $daemon $sharedModules }
        if (!$gameModules) {
            $gameModules = Save-Modules $trainz $requiredModules
            if ($gameModules) { "Observed $renderer in PID $($trainz.Id)" }
        }
    } until ($trainz.WaitForExit(1000))
} finally {
    if ($monitor -and !$monitor.WaitForExit(5000)) {
        Start-Process $PresentMon -ArgumentList "--session_name $session --terminate_existing_session" -WindowStyle Hidden -Wait
        [void]$monitor.WaitForExit(5000)
    }
}
$result = [ordered]@{
    trainzExit = $trainz.ExitCode; gameModules = $gameModules
    gameException = Test-GameException "$env:TEMP\CRASH.DMP" $trainz.Id $started
    gameEnd = Save-Log "$game\JetLog.txt" trainz '^End\.$'
    daemonPid = $daemon.Id; daemonExit = $null; daemonModules = $dbModules; daemonEnd = $false
}
if ($daemon) {
    $daemon.WaitForExit()
    $result.daemonExit = $daemon.ExitCode
    $result.daemonEnd = Save-Log "$bin\JetLog.txt" TADDaemon 'Terminating\.\.\.'
}
$result.cleanShutdown = !$result.gameException -and $null -ne $result.trainzExit -and $result.trainzExit -eq 0 -and
    $null -ne $result.daemonExit -and $result.daemonExit -eq 0 -and $result.gameEnd -and $result.daemonEnd
$verified = $gameModules -and $dbModules -and $result.cleanShutdown
if ($PresentMon) {
    $result.presentMonExit = $monitor.ExitCode
    $result.frames = Read-Frames "$out\frames.csv" $trainz.Id
    $result.presentationVerified = $result.presentMonExit -eq 0 -and $result.frames.Count -gt 0 -and
        ($Backend -ne 'DirectX9' -or $result.frames.D3D9 -gt 0)
    if (!$result.presentationVerified) {
        Write-Warning "Missing or failed PresentMon evidence. See $out\presentmon.err"
    }
    $verified = $verified -and $result.presentationVerified
}
$result.verified = $verified
$result | ConvertTo-Json | Tee-Object -FilePath "$out\result.json" -Encoding UTF8
if (!$verified) { throw 'Check module lists, logs, exit codes and requested frame evidence' }
