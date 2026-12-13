[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Executable,
    [Parameter(Mandatory = $true)][string]$MockReceiver,
    [Parameter(Mandatory = $true)][string]$TestRoot,
    [string]$FlexFixture,
    [string]$PocsagFixture,
    [string]$DefaultCheck,
    [string]$RoutingFixture,
    [switch]$Dashboard,
    [switch]$SplitMessages,
    [switch]$Delivered,
    [switch]$AdjacentFrames,
    [switch]$SignatureFrames,
    [switch]$PairedEnding,
    [switch]$ReusedFrames,
    [switch]$FilteredRepeat,
    [switch]$RecoveryCycle
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$executablePath = (Resolve-Path -LiteralPath $Executable).Path
$mockPath = (Resolve-Path -LiteralPath $MockReceiver).Path
$sourceRoot = Split-Path -Parent $PSScriptRoot
$root = Join-Path ([IO.Path]::GetFullPath($TestRoot)) ([guid]::NewGuid().ToString('N'))
$previousReady = [Environment]::GetEnvironmentVariable('PDW_TEST_RTL_READY_FILE', 'Process')
$previousMarker = [Environment]::GetEnvironmentVariable('PDW_TEST_RTL_CALLBACK_MARKER', 'Process')
$previousFixture = [Environment]::GetEnvironmentVariable('PDW_TEST_RTL_SYNTHETIC_IQ', 'Process')
$previousTiming = [Environment]::GetEnvironmentVariable('PDW_TEST_RTL_CADENCE', 'Process')
$controlVariables = 'PDW_TEST_RTL_CLOSE_REQUEST','PDW_TEST_RTL_CRASH_REQUEST','PDW_TEST_RTL_STALL_ONCE','PDW_TEST_RTL_STALL_AFTER_IQ','PDW_TEST_RTL_PLAY_REQUEST'
$previousControls = @{}
foreach ($name in $controlVariables) {
    $previousControls[$name] = [Environment]::GetEnvironmentVariable($name,'Process')
    [Environment]::SetEnvironmentVariable($name,$null,'Process')
}

function Read-FixtureCallbackId([string]$MarkerPath) {
    $stream = [IO.File]::Open($MarkerPath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
    try {
        $reader = [IO.StreamReader]::new($stream)
        try {
            $observedId = 0
            [void][int]::TryParse($reader.ReadToEnd(), [ref]$observedId)
            return $observedId
        } finally { $reader.Dispose() }
    } finally { $stream.Dispose() }
}

function Wait-FixtureRows($MarkerPath, $LogPath, $ExpectedRows, [int]$PreviousId) {
    $deadline = [DateTime]::UtcNow.AddSeconds(25)
    do {
        Start-Sleep -Milliseconds 150
        $observedId = 0
        $rows = @()
        if ((Test-Path -LiteralPath $MarkerPath) -and (Test-Path -LiteralPath $LogPath)) {
            $observedId = Read-FixtureCallbackId $MarkerPath
            $rows = @(Get-Content -LiteralPath $LogPath | Where-Object { $_.Length -ne 0 })
        }
        if ($observedId -gt 0 -and $observedId -ne $PreviousId -and ($ExpectedRows -join "`n") -ceq ($rows -join "`n")) { return $observedId }
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Relaunch did not produce the expected $($ExpectedRows.Count) exact synthetic rows (observed $($rows.Count))."
}

function Start-FixtureApplication([string]$FilePath, [string]$WorkingDirectory, [string]$Arguments = '') {
    $psi = [Diagnostics.ProcessStartInfo]::new()
    $psi.FileName = $FilePath
    $psi.WorkingDirectory = $WorkingDirectory
    if ($Arguments) { $psi.Arguments = $Arguments }
    # Direct CreateProcessW avoids ShellExecuteEx UNC Attachment Manager modal
    # prompts when running CTest inside an SMB/UNC workspace checkout.
    $psi.UseShellExecute = $false
    $psi.WindowStyle = [Diagnostics.ProcessWindowStyle]::Hidden
    return [Diagnostics.Process]::Start($psi)
}

function Close-Fixture($Application, $ClosePath) {
    $null = $Application.Handle
    [IO.File]::WriteAllText($ClosePath,'close synthetic receiver normally')
    if (!$Application.WaitForExit(10000)) { throw 'The synthetic receiver did not release its process within ten seconds.' }
    if ($Application.ExitCode -ne 0) { throw "The synthetic receiver did not report a clean exit (code=$($Application.ExitCode))." }
}

function Get-FixtureProcessIds([string]$ImagePath) {
    $imageName = [IO.Path]::GetFileName($ImagePath).Replace("'", "\'")
    Get-CimInstance -ClassName Win32_Process -Filter "Name = '$imageName'" -Property ProcessId,ExecutablePath |
        Where-Object { $_.ExecutablePath -eq $ImagePath } | Select-Object -ExpandProperty ProcessId
}

function Assert-FixtureIdleHealth($Application, [int]$ExpectedRows) {
    $capacity = 2048
    $mapping = [IO.MemoryMappedFiles.MemoryMappedFile]::CreateNew("Local\PDW.ReceiverHealth.$($Application.Id)", $capacity)
    $view = $null
    try {
        $view = $mapping.CreateViewAccessor(0, $capacity, [IO.MemoryMappedFiles.MemoryMappedFileAccess]::Read)
        $bytes = [byte[]]::new($capacity - 4)
        $first = $last = $null
        $lastStamp = 0
        $clock = [Diagnostics.Stopwatch]::StartNew()
        while ($clock.Elapsed.TotalSeconds -lt 10) {
            Start-Sleep -Milliseconds 200
            if ($Application.HasExited) { throw 'The synthetic receiver exited during idle IQ.' }
            $stamp = $view.ReadInt32(0)
            if (!$stamp -or $stamp -eq $lastStamp -or ($stamp -band 1)) { continue }
            [void]$view.ReadArray(4, $bytes, 0, $bytes.Length)
            [Threading.Thread]::MemoryBarrier()
            if ($view.ReadInt32(0) -ne $stamp) { continue }
            $length = [Array]::IndexOf($bytes, [byte]0)
            if ($length -le 0) { throw 'Invalid synthetic receiver health frame.' }
            $last = [Text.Encoding]::ASCII.GetString($bytes, 0, $length) | ConvertFrom-Json
            if ($last.pid -ne $Application.Id) { throw 'Unexpected synthetic receiver health publisher.' }
            if ($null -eq $first) { $first = $last }
            $lastStamp = $stamp
        }
        if ($null -eq $first -or $last.samples -le $first.samples -or $last.rows -ne $ExpectedRows -or
            $last.worker -ne 1 -or $last.iqSeen -ne 1 -or $last.quarantined -ne 0 -or $last.drops -ne 0) {
            throw 'Idle synthetic IQ must advance samples without losing the worker, dropping blocks, or adding rows.'
        }
    } finally {
        if ($null -ne $view) { $view.Dispose() }
        $mapping.Dispose()
    }
}

try {
    [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_SYNTHETIC_IQ', $null, 'Process')
    $scenarios = if ($DefaultCheck) { 'blank','invalid','apply' } elseif ($Dashboard) { 'light', 'dark' } elseif ($RecoveryCycle -or $SplitMessages) { 'nominal' } elseif ($FlexFixture) { 'fast', 'nominal', 'delayed' } else { 'delayed-device', 'delayed-library' }
    foreach ($scenario in $scenarios) {
        $directory = Join-Path $root $scenario
        $receiverDirectory = Join-Path $directory 'Receivers\RTL-SDR'
        New-Item -ItemType Directory -Path $receiverDirectory -Force | Out-Null
        $program = Join-Path $directory ([IO.Path]::GetFileName($executablePath))
        Copy-Item -LiteralPath $executablePath -Destination $program
        Get-ChildItem -LiteralPath (Split-Path -Parent $executablePath) -File -Filter '*.dll' |
            Where-Object { $_.Name -match '^(concrt|msvcp|vcruntime)' } |
            Copy-Item -Destination $directory
        Copy-Item -LiteralPath (Join-Path $sourceRoot 'Receivers\RTL-SDR\receiver.ini') -Destination $receiverDirectory
        $packaged = Join-Path $sourceRoot 'packaging\PDW.INI'
        $settings = (Get-Content -LiteralPath $packaged -Raw).TrimEnd() + "`r`nConfirmExit=0`r`n"
        if ($scenario -eq 'invalid') { $settings += "AudioEnabled=1`r`nAudioSource=2`r`nRtlFrequencyHz=4295067296`r`n" }
        if (!$DefaultCheck) { $settings += "Maximize=0`r`nxSize=960`r`nAudioEnabled=1`r`nAudioSource=2`r`nRtlFrequencyHz=1000000`r`n" }
        if ($Dashboard) {
            $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
            $listener.Start()
            try { $port = $listener.LocalEndpoint.Port } finally { $listener.Stop() }
            $theme = if ($scenario -eq 'light') { 1 } else { 2 }
            $settings += "LogFileEnabled=1`r`nLogFileUseDate=0`r`nLogFile=fixture-existing.log`r`nLogfilePath=$directory`r`n"
            $existing = Join-Path $directory 'fixture-existing.log'
            [IO.File]::WriteAllText($existing, 'synthetic sentinel')
            $settings += "Theme=$theme`r`n[MessageArchive]`r`nEnableHistory=1`r`n[LiveDashboard]`r`nPort=$port`r`n"
        }
        if ($FlexFixture) {
            [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_CADENCE', $scenario, 'Process')
            $fixture = Join-Path $directory 'generated-synthetic.iq'
            if ($SignatureFrames -and (!$SplitMessages -or $AdjacentFrames)) { throw 'Select only the signed split fixture.' }
            if ($ReusedFrames -and (!$SplitMessages -or $AdjacentFrames -or $SignatureFrames)) { throw 'Select only the reused-number fixture.' }
            if ($FilteredRepeat -and (!$RoutingFixture -or $ReusedFrames -or $SignatureFrames -or $AdjacentFrames)) { throw 'The repeat fixture requires isolated filtering only.' }
            if ($PairedEnding -and !$SignatureFrames) { throw 'Paired ending needs the signed fixture.' }
            if ($PairedEnding) {
                $play = Join-Path $directory 'request-play'
                [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_PLAY_REQUEST',$play,'Process')
            }
            $flexMode = if ($FilteredRepeat) { '--write-filtered-repeat-iq' } elseif ($ReusedFrames) { '--write-reused-iq' } elseif ($PairedEnding) { '--write-paired-ending-iq' } elseif ($SignatureFrames) { '--write-signature-iq' } elseif ($AdjacentFrames) { '--write-continuity-iq' } elseif ($SplitMessages) { '--write-split-iq' } else { '--write-native-iq' }
            if ($Delivered) { $flexMode = '--write-delivered-iq' }
            & $FlexFixture $flexMode $fixture
            if ($SplitMessages -and !$Delivered) { $settings += "FlexFragmentReassembly=1`r`n" }
            if ($LASTEXITCODE -ne 0) { throw 'Failed to generate synthetic FLEX' }
            if ($RoutingFixture) {
                if (!$SplitMessages) { throw 'Routing requires the split fixture.' }
                & $RoutingFixture --create-filter-fixture (Join-Path $directory 'pdw-history.sqlite3')
                if ($LASTEXITCODE -ne 0) { throw 'Failed to create the isolated filter directory' }
                $settings += "FilterWindowOnly=0`r`n"
            }
            $pocsagMode = if ($RecoveryCycle) { '--append-truncated-iq' } else { '--append-native-iq' }
            & $PocsagFixture $pocsagMode (Join-Path $sourceRoot 'tests\fixtures\pocsag') $fixture
            if ($LASTEXITCODE -ne 0) { throw 'Failed to append synthetic POCSAG' }
            [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_SYNTHETIC_IQ', $fixture, 'Process')
            $settings += "RtlSignalConditioner=1`r`nInvertData=1`r`nColLogfile=7`r`nLogFileEnabled=1`r`nLogFileUseDate=0`r`nLogFile=fixture-rows.log`r`nLogfilePath=$directory`r`n"
            if ($FilteredRepeat) { $settings += "[MessageArchive]`r`nEnableHistory=1`r`nIncludeMessage=0`r`n" }
            if ($RecoveryCycle -or $SplitMessages) {
                $closePath = Join-Path $directory 'request-close'
                $crashPath = Join-Path $directory 'request-crash'
                [Environment]::SetEnvironmentVariable($controlVariables[0],$closePath,'Process')
                [Environment]::SetEnvironmentVariable($controlVariables[1],$crashPath,'Process')
            }
            if ($RecoveryCycle) {
                $stallPath = Join-Path $directory 'stalled-first-open'
                $lateStall = Join-Path $directory 'stall-after-one-callback'
                [Environment]::SetEnvironmentVariable($controlVariables[2],$stallPath,'Process')
                [Environment]::SetEnvironmentVariable($controlVariables[3],$lateStall,'Process')
            }
        }
        [IO.File]::WriteAllText((Join-Path $directory 'PDW.INI'), $settings, [Text.UTF8Encoding]::new($false))
        $ready = Join-Path $directory 'device-ready.txt'
        $marker = Join-Path $directory 'callback-observed.txt'
        $library = Join-Path $receiverDirectory 'rtlsdr.dll'
        [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_READY_FILE', $ready, 'Process')
        [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_CALLBACK_MARKER', $marker, 'Process')
        if ($FlexFixture -or $Dashboard -or $DefaultCheck) {
            Copy-Item -LiteralPath $mockPath -Destination $library
            [IO.File]::WriteAllText($ready, 'synthetic device ready')
        } elseif ($scenario -eq 'delayed-device') {
            Copy-Item -LiteralPath $mockPath -Destination $library
        } else {
            [IO.File]::WriteAllText($ready, 'synthetic device ready')
        }
        $startupArgs = if ($scenario -eq 'delayed-device') { '/startup' } else { '' }
        $process = Start-FixtureApplication -FilePath $program -WorkingDirectory $directory -Arguments $startupArgs
        try {
            if ($PairedEnding) {
                $before = & (Join-Path $sourceRoot 'scripts\observe-receiver-health.ps1') -ProcessId $process.Id -Seconds 4 | Select-Object -Last 1
                if (!$before.worker -or !$before.iqSeen -or $before.rows -or $before.flexFrames) { throw 'Expected silent mock input before the check.' }
                & (Join-Path $PSScriptRoot 'dashboard_window_smoke.ps1') -Application $process -Port 0 -BeginCheck
                [IO.File]::WriteAllText($play,'start synthetic fixture')
            }
            if ($DefaultCheck) {
                $ini = Join-Path $directory 'PDW.INI'
                & (Join-Path $PSScriptRoot 'dashboard_window_smoke.ps1') -Application $process -Port 0 -FirstRun $scenario
                if (!$process.WaitForExit(10000) -or $process.ExitCode -ne 0) { throw "First-run shutdown failed: $scenario" }
                if ($scenario -eq 'apply') {
                    $saved = Get-Content -LiteralPath $ini -Raw
                    foreach ($entry in 'AudioEnabled=1','AudioSource=2','RtlFrequencyHz=1000000','PresetId=','DeviceEndpointId=') {
                        if ($saved -notmatch ('(?m)^' + [regex]::Escape($entry) + '\r?$')) { throw "Apply did not save the chosen source: $entry" }
                    }
                } else {
                    if (Test-Path -LiteralPath $marker) { throw 'An untuned receiver started.' }
                    & $DefaultCheck $packaged $ini
                    if ($LASTEXITCODE) { throw "Unsafe first-run state: $scenario" }
                }
                continue
            }
            if ($Dashboard) {
                & (Join-Path $PSScriptRoot 'dashboard_window_smoke.ps1') -Application $process -Port $port
                if ([IO.File]::ReadAllText($existing) -cne 'synthetic sentinel') { throw 'Log validation changed an existing file.' }
                Write-Output "Dashboard window and API passed ($scenario)"
                continue
            }
            if ($FlexFixture) {
                $expected = @(' SYNTHETIC PAGER A: 12345',' SYNTHETIC PAGER B: 12345',' SYNTHETIC PAGER C: 12345',' SYNTHETIC PAGER D: 12345',' PDW SYNTHETIC TEST')
                if ($SplitMessages) { $expected = @(' SYNTHETIC FLEX COMPLETE',' SYNTHETIC TEXT COMPLETE',' PDW SYNTHETIC TEST') }
                if ($Delivered) { $expected = @(' SYNTHETIC FLEX ',' COMPLETE',' SYNTHETIC TEXT COMPLETE',' PDW SYNTHETIC TEST') }
                $log = Join-Path $directory 'fixture-rows.log'
                $callbackTimeout = if ($ReusedFrames -or $FilteredRepeat) { 45 } else { 25 }
                $deadline = [DateTime]::UtcNow.AddSeconds($callbackTimeout)
                do {
                    Start-Sleep -Milliseconds 200
                    $process.Refresh()
                    if ($process.HasExited) { throw 'Application exited before native fixture verification' }
                    $rows = @()
                    if (Test-Path -LiteralPath $log) {
                        $rows = @(Get-Content -LiteralPath $log | Where-Object { $_.Length -ne 0 })
                    }
                    $finished = (Test-Path -LiteralPath $marker) -and $rows.Count -ge $expected.Count
                } until ($finished -or [DateTime]::UtcNow -ge $deadline)
                if (-not $finished -or ($rows -join "`n") -cne ($expected -join "`n")) {
                    throw "Native $scenario mock receiver: expected $($expected.Count) exact synthetic rows; saw $($rows.Count), callback complete: $(Test-Path -LiteralPath $marker)"
                }
                if ($SplitMessages) {
                    $health = & (Join-Path $sourceRoot 'scripts\observe-receiver-health.ps1') -ProcessId $process.Id -Seconds 4 | Select-Object -Last 1
                    if ($Delivered) {
                        if ($health.flexCompleted -or $health.flexPending -or $health.textPending -or $health.rows -ne 5 -or
                            $health.incompleteRows -ne 2 -or $health.joinedRows -ne 2 -or $health.kMatched -ne 4) {
                            throw "Expected two delivered parts, two joins and one control. Rows=$($health.rows) joins=$($health.joinedRows) partial=$($health.incompleteRows) matched=$($health.kMatched)"
                        }
                        & (Join-Path $PSScriptRoot 'dashboard_window_smoke.ps1') -Application $process -Port 0 -ReviewOnly -SplitMessages -Delivered
                        Close-Fixture $process $closePath
                        $firstId = $process.Id
                        $process.Dispose()
                        & $FlexFixture --write-mixed-iq $fixture
                        if ($LASTEXITCODE) { throw 'Failed to generate mixed pages' }
                        & $PocsagFixture --append-native-iq (Join-Path $sourceRoot 'tests\fixtures\pocsag') $fixture
                        if ($LASTEXITCODE) { throw 'Failed to append synthetic control' }
                        $mixed = @(' [1 of 2 parts] SYNTHETIC ',' TEXT',' [2 of 2 parts] COMPLETE',' WAITING',' PDW SYNTHETIC TEST')
                        $process = Start-FixtureApplication -FilePath $program -WorkingDirectory $directory
                        $secondId = Wait-FixtureRows $marker $log ($expected + $mixed) $firstId
                        if ($secondId -ne $process.Id) { throw 'Unexpected synthetic receiver after restart' }
                        & (Join-Path $PSScriptRoot 'dashboard_window_smoke.ps1') -Application $process -Port 0 -MixedPages
                        Close-Fixture $process $closePath
                        Write-Output 'Verified display-only joins, raw outputs, persisted pager counts and reversible warnings.'
                        continue
                    }
                    $extraPane = [int][bool]$FilteredRepeat
                    $transmitted = if ($ReusedFrames -or $FilteredRepeat) { 3 } else { 1 }
                    $reused = [int][bool]$ReusedFrames
                    if ($health.changedStarts -ne $reused -or $health.reuseCandidates -ne $reused -or $health.reusedPairs -ne $reused -or
                        $health.expiredPrefixes -or $health.expiredTails -or $health.expiredGaps -or $health.resetParts -or
                        ($ReusedFrames -and ($health.flexDuplicates -ne 2 -or $health.frameGaps -or $health.flexFrames -ne 7))) {
                        throw 'FLEX number reuse, replays or incomplete release counters do not match the fixture.'
                    }
                    if ($health.flexStarts -ne $transmitted -or $health.flexTails -ne $transmitted -or $health.flexCompleted -ne (1 + $reused + 2 * $extraPane) -or
                        $health.flexPending -ne 0 -or $health.textPending -ne 0 -or $health.flexConflicts -ne 0) {
                        throw 'FLEX and numbered-text diagnostics do not match the generated radio frames.'
                    }
                    if ($AdjacentFrames -and ($health.flexFrames -ne 4 -or $health.recoveredSync -ne 1 -or $health.frameGaps -ne 0 -or
                        $health.recoveredBurst -ne 1 -or $health.weakSync -ne 2 -or $health.correctedAdjacent -ne 1 -or
                        $health.badBlocks -ne 1 -or $health.recoveredBlocks -ne 1 -or
                        $health.badVectors -ne 1 -or $health.recoveredVectors -ne 1)) {
                        throw 'FLEX 1600 did not recover both syncs, frame information, block header and message pointer.'
                    }
                    $fourBitRepairs = if ($PairedEnding) { 1 } elseif ($SignatureFrames) { 2 } else { 0 }
                    if ($health.layoutOnlyBlocks -ne [int][bool]$SignatureFrames -or
                        ($SignatureFrames -and ($health.badBlocks -ne 1 -or $health.recoveredBlocks -ne 1))) {
                        throw 'Block layout-only recovery must be counted once and only for the damaged header.'
                    }
                    $signedRepairs = if ($SignatureFrames) { 3 } else { 0 }
                    $pairRepairs = if ($PairedEnding) { 2 } elseif ($SignatureFrames) { 1 } else { 0 }
                    if ($health.textStarts -ne 1 -or $health.textTails -ne 1 -or $health.textCompleted -ne 1 -or
                        $health.textDuplicates -ne 0 -or $health.expiredFirst -ne 0 -or $health.expiredLater -ne 0 -or
                        $health.textConflicts -ne 0 -or $health.textCapacity -ne 0 -or $health.textResets -ne 0 -or
                        $health.kFourBit -ne $fourBitRepairs -or $health.kSuspect -ne 0 -or
                        $health.signatureRepairs -ne $signedRepairs -or $health.signaturePairs -ne $pairRepairs -or
                        $health.signatureEndings -ne [int][bool]$SignatureFrames -or $health.signatureConflicts -ne 0) {
                        throw 'Numbered-message and correction diagnostics did not match the synthetic input.'
                    }
                    $repairs = if ($AdjacentFrames) { 2 } else { $signedRepairs }
                    if ($health.kRepaired -ne $repairs -or $health.kMatched -ne (4 + 3 * $reused + 4 * $extraPane - $repairs) -or $health.kFailed -ne 0) {
                        throw 'FLEX fragment integrity and repair counts did not match the synthetic input.'
                    }
                    if ($health.joinedRows -ne (2 + $extraPane) -or $health.incompleteRows -ne 0 -or $health.rows -ne (3 + $extraPane)) {
                        throw "Native routing: $($health.flexCompleted) completed FLEX chains, $($health.textCompleted) numbered sets, $($health.joinedRows) joins displayed, $($health.rows) rows, $($health.incompleteRows) incomplete; expected $(2 + $extraPane) visible joins."
                    }
                    if ($health.joinedSuppressed -ne $extraPane -or $health.joinedNewPane -ne $extraPane) { throw 'Incorrect repeated join counters.' }
                    & (Join-Path $PSScriptRoot 'dashboard_window_smoke.ps1') -Application $process -Port 0 -ReviewOnly -SplitMessages -WithFilters:([bool]$RoutingFixture) -SignatureRepairs $signedRepairs -PairRepairs $pairRepairs -ReusedPairs $reused -FilteredRepeat:$FilteredRepeat -CheckStarted:$PairedEnding
                    Close-Fixture $process $closePath
                    if ($FilteredRepeat) {
                        & $RoutingFixture --verify-repeat-history (Join-Path $directory 'pdw-history.sqlite3')
                        if ($LASTEXITCODE -ne 0) { throw 'Display-only repeat changed synthetic History' }
                        Write-Output 'The completed repeat filled only the missing pane without duplicating the log or History.'
                    } else {
                        Write-Output 'Native FLEX and reversed numbered halves joined exactly once in log, health counters and scrollback.'
                    }
                    continue
                }
                Write-Output "Native $scenario callbacks: four FLEX phase rows and the two-bit-repaired POCSAG row matched exactly at 12500 Hz."
                if ($scenario -eq 'nominal' -and !$RecoveryCycle) {
                    & (Join-Path $PSScriptRoot 'dashboard_window_smoke.ps1') -Application $process -Port 0 -ReviewOnly
                }
                if ($RecoveryCycle) {
                    if (!(Test-Path -LiteralPath $stallPath)) { throw 'Missing first-open USB stall reproduction.' }
                    Assert-FixtureIdleHealth $process $expected.Count
                    Close-Fixture $process $closePath
                    $firstId = $process.Id
                    $process.Dispose()
                    [IO.File]::WriteAllText($lateStall,'simulate stalled transfer after first nonempty callback')
                    $process = Start-FixtureApplication -FilePath $program -WorkingDirectory $root -Arguments $startupArgs
                    $secondId = Wait-FixtureRows $marker $log ($expected * 2) $firstId
                    if ($secondId -ne $process.Id) { throw 'A clean exit unexpectedly relaunched a competing receiver.' }
                    [IO.File]::WriteAllText($crashPath,'terminate only this synthetic receiver with a crash status')
                    if (!$process.WaitForExit(8000) -or $process.ExitCode -ne -1073741819) { throw 'Synthetic abnormal exit was not observed.' }
                    $thirdId = Wait-FixtureRows $marker $log ($expected * 3) $secondId
                    if (@(Get-FixtureProcessIds $program) -notcontains $thirdId) { throw 'Unexpected recovery image.' }
                    $process.Dispose()
                    $process = [Diagnostics.Process]::GetProcessById($thirdId)
                    Close-Fixture $process $closePath
                    Start-Sleep -Seconds 3
                    $survivors = @(Get-FixtureProcessIds $program)
                    if ($survivors.Count) { throw 'A synthetic receiver or recovery watcher survived an intentional exit.' }
                    Write-Output 'Stalled USB recovered; silent IQ stayed live; clean reopen and automatic crash relaunch each produced all five exact rows with the saved 12500 Hz profile.'
                }
                continue
            }
            $initialWait = if ($scenario -eq 'delayed-device') { 10 } else { 5 }
            Start-Sleep -Seconds $initialWait
            $process.Refresh()
            if ($process.HasExited) { throw "$scenario exited before receiver availability" }
            if (Test-Path -LiteralPath $marker) { throw "$scenario captured before receiver availability" }
            if ($scenario -eq 'delayed-device') {
                [IO.File]::WriteAllText($ready, 'synthetic device ready')
            } else {
                Copy-Item -LiteralPath $mockPath -Destination $library
            }
            $deadline = [DateTime]::UtcNow.AddSeconds(12)
            while (-not (Test-Path -LiteralPath $marker) -and [DateTime]::UtcNow -lt $deadline) {
                Start-Sleep -Milliseconds 100
                $process.Refresh()
                if ($process.HasExited) { throw "$scenario exited during receiver recovery" }
            }
            if (-not (Test-Path -LiteralPath $marker)) {
                throw "$scenario did not recover automatically at zero PPM; startup may be blocked by a modal error"
            }
            Write-Output "$scenario recovered automatically at zero PPM"
        } finally {
            if ($RecoveryCycle -and $FlexFixture -and @(Get-FixtureProcessIds $program).Count) {
                [IO.File]::WriteAllText($closePath,'close synthetic receiver normally')
                $closeDeadline = [DateTime]::UtcNow.AddSeconds(6)
                while ([DateTime]::UtcNow -lt $closeDeadline -and @(Get-FixtureProcessIds $program).Count) {
                    Start-Sleep -Milliseconds 200
                }
            }
            $process.Refresh()
            if (-not $process.HasExited) { Stop-Process -Id $process.Id -ErrorAction Stop }
            $process.Dispose()
        }
    }
} finally {
    foreach ($name in $controlVariables) { [Environment]::SetEnvironmentVariable($name,$previousControls[$name],'Process') }
    [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_CADENCE', $previousTiming, 'Process')
    [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_SYNTHETIC_IQ', $previousFixture, 'Process')
    [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_READY_FILE', $previousReady, 'Process')
    [Environment]::SetEnvironmentVariable('PDW_TEST_RTL_CALLBACK_MARKER', $previousMarker, 'Process')
}
