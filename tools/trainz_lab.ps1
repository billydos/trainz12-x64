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
    [Parameter(ParameterSetName='Start')][switch]$Manager,
    [Parameter(ParameterSetName='Start')][switch]$ProbeDaemon,
    [Parameter(ParameterSetName='Start')][switch]$Portable,
    [Parameter(ParameterSetName='Start')][ValidatePattern('^[a-zA-Z0-9_-]{1,60}$')][string]$JoinRun,
    [Parameter(ParameterSetName='Start')][ValidatePattern('^[0-9a-fA-F]{64}$')][string]$DaemonHash,
    [Parameter(Mandatory, ParameterSetName='Frame')]
    [ValidatePattern('^[a-zA-Z0-9_-]{1,60}$')][string]$Frame,
    [Parameter(ParameterSetName='Frame')][ValidateRange(1,120)][int]$Frames = 1,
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
    if ($record.manager) { $exe = "$bin\ContentManager.exe"; Assert-Local $exe }
    $target = Get-Process -Id $record.pid
    if ($target.Path -ne $exe -or $target.StartTime.ToFileTimeUtc().ToString() -ne $record.created) {
        throw 'Not the recorded lab process'
    }
    if ($Frame) {
        Assert-Local "$lab\trainz_frame.exe"
        Push-Location $root
        try {
            if ($Frames -eq 1) {
                & "$lab\trainz_frame.exe" $target.Id "$out\frame-$Frame.bmp"
            } else {
                $dir = New-Item -ItemType Directory -Path "$out\frames-$Frame"
                & "$lab\trainz_frame.exe" $target.Id $dir.FullName $Frames |
                    Set-Content -LiteralPath "$dir\times.csv" -Encoding ascii
            }
            if ($LASTEXITCODE) { throw "Window capture failed: $LASTEXITCODE" }
            if ($Frames -gt 1) {
                $times = @(Import-Csv -LiteralPath "$dir\times.csv")
                if ($times.Count -ne $Frames) { throw 'Incomplete capture series' }
                $seconds = ([long]$times[-1].compositor_100ns - [long]$times[0].compositor_100ns) / 1e7
                if ($seconds -le 0) { throw 'Invalid capture timestamps' }
                '{0} frames over {1:F3} s ({2:F1} samples/s): {3}' -f $Frames,$seconds,(($Frames - 1) / $seconds),$dir
            }
        } finally { Pop-Location }
    } elseif ($CloseMenu -and !$target.CloseMainWindow()) { throw 'No closable game window' }
    return
}

if ($Portable -and !$DaemonHash) { throw 'Portable checks require -DaemonHash' }
if ($ProbeDaemon -and (!$DaemonHash -or $Manager -or $JoinRun -or $PresentMon)) {
    throw 'ProbeDaemon requires Run and DaemonHash without Manager, JoinRun or PresentMon'
}

function Get-DaemonLog($Process) {
    return "$bin\tad-$($Process.Id)-$($Process.StartTime.ToFileTimeUtc()).log"
}

function Assert-Idle {
    $running = @(Get-Process trainz,TADDaemon,Launcher,CMP,ContentManager,TrainzUtil,XCrashReport -ErrorAction SilentlyContinue)
    if ($JoinRun) {
        if (!$Manager -or !$DaemonHash) { throw 'JoinRun requires Manager and DaemonHash' }
        Assert-Local "$lab\run-$JoinRun"
        $other = Get-Content -LiteralPath "$lab\run-$JoinRun\start.json" -Raw | ConvertFrom-Json
        if ($other.portable -ne [bool]$Portable) { throw 'JoinRun requires the same daemon mode' }
        $client = Get-Process -Id $other.pid
        $db = Get-Process TADDaemon
        if ($running.Count -ne 2 -or $client.Path -ne "$bin\trainz.exe" -or
            $client.StartTime.ToFileTimeUtc().ToString() -ne $other.created -or $db.Path -ne "$bin\TADDaemon.exe" -or
            $db.Parent.Id -ne $client.Id -or $other.sha256.'TADDaemon.exe' -ne $DaemonHash) { throw 'Not the recorded lab pair' }
    } elseif ($running.Count) {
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
if ($Manager) {
    if (!$DaemonHash -or $PresentMon) { throw 'Manager requires DaemonHash and no PresentMon' }
    $exe = "$bin\ContentManager.exe"
    Assert-Local $exe
}
$renderer = "Render${Backend}_7c.dll"
$sharedModules = @('RenderSystem_7c.dll','Render3DCore_7c.dll','Render3DFoundation_7c.dll','trainznativeinterface.dll')
$requiredModules = $sharedModules + @('Render2DCore_7c.dll','WaterSystem_7c.dll',$renderer)
if ($DaemonHash) {
    $sharedModules = @('KernelStandard_7c.dll')
    if ($Manager) { $requiredModules = $sharedModules }
}
$hashes = [ordered]@{}
foreach ($file in @((Split-Path -Leaf $exe),'TADDaemon.exe') + $requiredModules) {
    Assert-Local "$bin\$file"
    $hashes[$file] = (Get-FileHash -LiteralPath "$bin\$file" -Algorithm SHA256).Hash
}
if ($DaemonHash -and $hashes.'TADDaemon.exe' -ne $DaemonHash) { throw 'Unexpected lab daemon' }
if ($DaemonHash) {
    Assert-Local "$bin\TrainzUtil.exe"
    $hashes.'TrainzUtil.exe' = (Get-FileHash -LiteralPath "$bin\TrainzUtil.exe").Hash
    if ($hashes.'TrainzUtil.exe' -ne '6545ECB8C4ACE9472104F43A8362EC913EE57E02F48C222B05F57BC3A146DAFE') {
        throw 'Unexpected TrainzUtil for build 61388'
    }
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

function Save-GameException($Path, $ProcessId, $Since, $Destination) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { return $false }
    if ((Get-Item -LiteralPath $Path).LastWriteTimeUtc -lt $Since) { return $false }
    Assert-Local $Path
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($Path))
    try {
        if ($reader.BaseStream.Length -lt 4 -or $reader.ReadUInt32() -ne 0x504d444d) { return $false }
        if ($reader.BaseStream.Length -lt 32) { throw 'Truncated minidump header' }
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
            if ([long]$offset + $size -gt $reader.BaseStream.Length) { throw 'Truncated minidump stream' }
            if ($kind -eq 6 -and $size -ge 168) { $exception = $true }
            if ($kind -eq 15 -and $size -ge 12) {
                $reader.BaseStream.Position = $offset + 4
                $matching = ($reader.ReadUInt32() -band 1) -and ($reader.ReadUInt32() -eq $ProcessId)
            }
        }
        if (!$exception -or !$matching) { return $false }
        # Copy the same file we checked. Never replace an earlier capture or modify TEMP.
        $reader.BaseStream.Position = 0
        $file = [IO.File]::Open("$Destination.part", 'CreateNew', 'Write', 'None')
        try {
            try { $reader.BaseStream.CopyTo($file) } finally { $file.Dispose() }
            [IO.File]::Move("$Destination.part", $Destination)
        } finally {
            [IO.File]::Delete("$Destination.part")
        }
        return $true
    } finally { $reader.Dispose() }
}

function Close-GameReport($GameProcess, $ReporterPath) {
    $reporters = @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($GameProcess.Id) AND Name='XCrashReport.exe'" |
        Where-Object ExecutablePath -eq $ReporterPath)
    if (!$reporters.Count) { return 'absent' }
    if ($reporters.Count -ne 1) { return 'ambiguous' }
    $child = $reporters[0]
    $process = Get-Process -Id $child.ProcessId -ErrorAction SilentlyContinue
    if (!$process) { return 'exited' }
    try {
        [void]$process.Handle
        # WMI timestamps have microsecond resolution. Reject stale or reused PIDs.
        if ($process.Path -ne $ReporterPath -or $process.StartTime -lt $GameProcess.StartTime -or
            $process.StartTime -gt $GameProcess.ExitTime -or
            [Math]::Abs(($process.StartTime - $child.CreationDate).Ticks) -ge 10) { return 'unverified' }
        Assert-Local $ReporterPath
        if (!('TrainzLab.Report' -as [type])) {
            Add-Type -Namespace TrainzLab -Name Report -MemberDefinition @'
[DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w, out uint pid);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string name);
[DllImport("user32.dll")] static extern bool IsWindowEnabled(IntPtr w);
[DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr w);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr w, uint msg, IntPtr n, System.Text.StringBuilder text, uint flags, uint ms, out IntPtr result);
[DllImport("user32.dll")] static extern bool PostMessageW(IntPtr w, uint msg, IntPtr wp, IntPtr lp);

public static bool Decline(System.Diagnostics.Process p) {
    IntPtr dialog = p.MainWindowHandle;
    uint pid;
    if (dialog == IntPtr.Zero || p.MainWindowTitle != "Trainz" ||
        GetWindowThreadProcessId(dialog, out pid) == 0 || pid != p.Id) return false;
    // GetWindowText cannot read another process's controls. Never use the default button.
    IntPtr button = IntPtr.Zero;
    while ((button = FindWindowEx(dialog, button, "Button", null)) != IntPtr.Zero) {
        var text = new System.Text.StringBuilder(64);
        IntPtr length;
        if (GetWindowThreadProcessId(button, out pid) != 0 && pid == p.Id &&
            SendMessageTimeout(button, 0x000d, (IntPtr)text.Capacity, text, 2, 500, out length) != IntPtr.Zero &&
            text.ToString() == "Don't Send" && IsWindowVisible(button) && IsWindowEnabled(button) &&
            !p.HasExited && GetWindowThreadProcessId(button, out pid) != 0 && pid == p.Id)
            return PostMessageW(button, 0x00f5, IntPtr.Zero, IntPtr.Zero); // BM_CLICK
    }
    return false;
}
'@
        }
        if (!$process.WaitForInputIdle(5000) -or ![TrainzLab.Report]::Decline($process)) { return 'unverified' }
        if (!$process.WaitForExit(5000)) { return 'still-open' }
        return 'declined'
    } finally { $process.Dispose() }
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
Assert-Idle
New-Item -ItemType Directory -Path $out | Out-Null
$started = [DateTime]::UtcNow
if ($Portable) {
    $env:TRAINZ_TAD_LAB = $null
} elseif ($DaemonHash) {
    $env:TRAINZ_TAD_LAB = $game
}
if ($ProbeDaemon) {
    $service = "$bin\TADDaemon.exe"
    $daemon = Start-Process $service -WorkingDirectory $bin -PassThru
    $log = Get-DaemonLog $daemon
    try {
        "TADDaemon PID=$($daemon.Id)"
        $modules = Save-Modules $daemon $sharedModules
        $daemon.WaitForExit()
        Assert-Local $log
        Copy-Item $log "$out\TADDaemon.log"
        if (!$modules -or $daemon.ExitCode -ne 0 -or (Get-Content $log -Tail 1) -ne 'database closed') {
            throw "Daemon probe failed: $($daemon.ExitCode)"
        }
        "TADDaemon PID=$($daemon.Id) exited cleanly"
    } finally { $daemon.Dispose() }
    return
}
if ($Manager) {
    $arguments = @()
    $trainz = Start-Process $exe -WorkingDirectory $game -PassThru
} else {
    $trainz = Start-Process $exe -WorkingDirectory $game -ArgumentList $arguments -PassThru
}
$record = [ordered]@{
    pid = $trainz.Id; created = $trainz.StartTime.ToFileTimeUtc().ToString()
    manager = [bool]$Manager
    portable = [bool]$Portable
    startedUtc = $started.ToString('o'); arguments = $arguments; expectedBackend = $Backend
    presentMon = $PresentMon; sha256 = $hashes
}
$record | ConvertTo-Json | Set-Content "$out\start.json" -Encoding UTF8
"$($trainz.ProcessName) PID=$($trainz.Id) report=$out"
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
                if ($DaemonHash) { $log = Get-DaemonLog $daemon }
                "TADDaemon PID=$($daemon.Id)"
            }
        }
        if ($daemon -and !$dbModules) { $dbModules = Save-Modules $daemon $sharedModules }
        if (!$gameModules) {
            $gameModules = Save-Modules $trainz $requiredModules
            if ($gameModules) { "Observed required modules in PID $($trainz.Id)" }
        }
    } until ($trainz.WaitForExit(1000))
    $report = $null
    try { $gameException = Save-GameException "$env:TEMP\CRASH.DMP" $trainz.Id $started "$out\primary.dmp" }
    catch {
        $gameException = $null
        $report = 'dump-error'
        Write-Warning "Could not verify or save CRASH.DMP: $_"
    }
    if ($gameException) {
        Write-Warning "Trainz PID=$($trainz.Id) exception saved in $out\primary.dmp"
        try { $report = Close-GameReport $trainz "$bin\XCrashReport.exe" }
        catch { $report = 'error'; Write-Warning $_ }
        if ($report -notin 'declined','absent','exited') { Write-Warning "Crash reporter: $report" }
    }
} finally {
    if ($monitor -and !$monitor.WaitForExit(5000)) {
        Start-Process $PresentMon -ArgumentList "--session_name $session --terminate_existing_session" -WindowStyle Hidden -Wait
        [void]$monitor.WaitForExit(5000)
    }
}
$result = [ordered]@{
    trainzExit = $trainz.ExitCode; gameModules = $gameModules
    gameException = $gameException; crashReport = $report
    gameEnd = if ($Manager) { $trainz.HasExited -and $trainz.ExitCode -eq 0 } else { Save-Log "$game\JetLog.txt" trainz '^End\.$' }
    daemonPid = $daemon.Id; daemonExit = $null; daemonModules = $dbModules; daemonEnd = $false
}
if ($daemon) {
    $daemon.WaitForExit()
    $result.daemonExit = $daemon.ExitCode
    if ($DaemonHash) {
        Assert-Local $log
        Copy-Item -LiteralPath $log -Destination "$out\TADDaemon.log"
        $result.daemonEnd = [bool](Select-String -Path $log -Pattern '^ready port=\d+ records=[1-9]\d*$' -Quiet) -and
            (Get-Content $log -Tail 1) -eq 'database closed' -and
            [bool](Select-String -Path $log -Pattern '^rpc ' -Quiet) -and
            !(Select-String -Path $log -Pattern 'failed \(commandID=|unknown commandID=' -Quiet)
    } else {
        $result.daemonEnd = Save-Log "$bin\JetLog.txt" TADDaemon 'Terminating\.\.\.'
    }
}
$result.cleanShutdown = $false -eq $result.gameException -and $null -ne $result.trainzExit -and $result.trainzExit -eq 0 -and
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
