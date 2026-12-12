[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateRange(1,2147483647)][int]$ProcessId,
    [ValidateRange(2,240)][int]$Seconds = 30
)

$ErrorActionPreference = 'Stop'
$process = Get-Process -Id $ProcessId
$clock = [Diagnostics.Stopwatch]::StartNew()
$mapping = $null
$view = $null
try {
    $capacity = 2048
    $mapping = [IO.MemoryMappedFiles.MemoryMappedFile]::CreateNew("Local\PDW.ReceiverHealth.$ProcessId",$capacity)
    $view = $mapping.CreateViewAccessor(0,$capacity,[IO.MemoryMappedFiles.MemoryMappedFileAccess]::Read)
    $bytes = [byte[]]::new($capacity - 4)
    $lastStamp = 0
    while ($clock.Elapsed.TotalSeconds -lt $Seconds) {
        if ($process.HasExited) { throw 'The observed PDW instance exited.' }
        $stamp = $view.ReadInt32(0)
        if ($stamp -ne 0 -and $stamp -ne $lastStamp -and ($stamp -band 1) -eq 0) {
            [void]$view.ReadArray(4,$bytes,0,$bytes.Length)
            [Threading.Thread]::MemoryBarrier()
            if ($stamp -eq $view.ReadInt32(0)) {
                $end = [Array]::IndexOf($bytes,[byte]0)
                if ($end -gt 0) {
                    $health = [Text.Encoding]::ASCII.GetString($bytes,0,$end) | ConvertFrom-Json
                    if ($health.pid -ne $ProcessId) { throw 'Unexpected receiver health publisher.' }
                    $lastStamp = $stamp
                    $health | Add-Member -NotePropertyName observedUtc -NotePropertyValue ([DateTime]::UtcNow.ToString('o')) -PassThru
                }
            }
        }
        if (!$lastStamp -and $clock.Elapsed.TotalSeconds -ge 6) { throw 'No health response: check the receiver PID, build and UI timer.' }
        $remainingMs = [int]($Seconds * 1000 - $clock.Elapsed.TotalMilliseconds)
        if ($remainingMs -gt 0) { Start-Sleep -Milliseconds ([Math]::Min(200,$remainingMs)) }
    }
    if (!$lastStamp) { throw 'No receiver health snapshot arrived.' }
} finally {
    if ($view) { $view.Dispose() }
    if ($mapping) { $mapping.Dispose() }
    $process.Dispose()
}
