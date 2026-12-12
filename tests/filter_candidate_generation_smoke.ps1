[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$TestRoot
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$sourceRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$generator = Join-Path $sourceRoot 'scripts\New-PdwFilterCandidates.ps1'
if (-not (Test-Path -LiteralPath $generator -PathType Leaf)) {
    throw "Filter candidate generator is missing: $generator"
}

$root = [System.IO.Path]::GetFullPath($TestRoot)
if (Test-Path -LiteralPath $root) {
    throw "Filter candidate smoke target already exists: $root"
}
New-Item -ItemType Directory -Path $root | Out-Null

function Write-HistoryCsv([string]$Path, [object[]]$Rows) {
    $content = $Rows | ConvertTo-Csv -NoTypeInformation
    [System.IO.File]::WriteAllText($Path, (($content -join "`r`n") + "`r`n"),
        [System.Text.UTF8Encoding]::new($false))
}

function Invoke-CandidateGenerator([string[]]$Inputs, [string]$Output,
    [string]$DefaultProtocol = '', [string[]]$References = @(),
    [string[]]$ReferenceRss = @()) {
    $arguments = @{ MessagesCsvPath = $Inputs; OutputPath = $Output }
    if ($DefaultProtocol) { $arguments.DefaultProtocol = $DefaultProtocol }
    if ($References.Count -gt 0) { $arguments.ReferenceCsvPath = $References }
    if ($ReferenceRss.Count -gt 0) { $arguments.ReferenceRssPath = $ReferenceRss }
    & $generator @arguments
}

function Assert-Throws([scriptblock]$Action, [string]$Message) {
    $threw = $false
    try { & $Action }
    catch { $threw = $true }
    if (-not $threw) { throw $Message }
}

$feedOne = Join-Path $root 'feed-one.csv'
$feedTwo = Join-Path $root 'feed-two.csv'
$rowsOne = @(
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0012345'; Name = 'North Base'; Agency = 'CFS'; Message = 'North Base turnout alpha' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0012345'; Name = 'North Base'; Agency = 'CFS'; Message = 'North Base turnout bravo' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0007654'; Name = 'South Base'; Agency = 'CFS'; Message = 'South Base same text' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0002222'; Name = 'Shared Unit'; Agency = 'CFS'; Message = 'POCSAG observation one' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0003333'; Name = 'First Name'; Agency = 'CFS'; Message = 'Name conflict one' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0003333'; Name = 'Second Name'; Agency = 'CFS'; Message = 'Name conflict two' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '12345?7'; Name = 'Pattern'; Agency = 'CFS'; Message = 'Pattern observation one' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = ''; Name = ''; Agency = ''; Message = 'An unrelated page refers to 1234567' },
    [pscustomobject]@{ Protocol = 'ERMES'; Capcode = '0004444'; Name = 'Unsupported'; Agency = 'Other'; Message = 'Unsupported observation one' }
)
$rowsTwo = @(
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0012345'; Name = 'North Base'; Agency = 'CFS'; Message = 'North Base turnout alpha' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0012345'; Name = 'North Base'; Agency = 'CFS'; Message = 'North Base turnout charlie' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0007654'; Name = 'South Base'; Agency = 'CFS'; Message = 'South Base same text' },
    [pscustomobject]@{ Protocol = 'FLEX'; Capcode = '0002222'; Name = 'Shared Unit'; Agency = 'CFS'; Message = 'FLEX observation two' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '12345?7'; Name = 'Pattern'; Agency = 'CFS'; Message = 'Pattern observation two' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0004444'; Name = 'Unsupported'; Agency = 'Other'; Message = 'Unsupported observation two' }
)
Write-HistoryCsv $feedOne $rowsOne
Write-HistoryCsv $feedTwo $rowsTwo

$aliasFeed = Join-Path $root 'alias-feed.csv'
Write-HistoryCsv $aliasFeed @(
    [pscustomobject]@{ Mode = ''; Address = '0001122'; Display_Name = 'Alias Unit'; Service = 'SES'; Text = 'Alias observation one' },
    [pscustomobject]@{ Mode = ''; Address = '0001122'; Display_Name = 'Alias Unit'; Service = 'SES'; Text = 'Alias observation two' }
)

$output = Join-Path $root 'candidates.csv'
$defaulted = Join-Path $root 'defaulted-candidates.csv'
Invoke-CandidateGenerator @($feedOne, $feedTwo) $output
Invoke-CandidateGenerator @($aliasFeed) $defaulted -DefaultProtocol 'POCSAG'

$expectedHeader = @(
    'protocol', 'address', 'display_name', 'agency', 'color', 'notes', 'enabled',
    'filter_type', 'match_text', 'filter_label', 'reject', 'match_exact', 'show_label',
    'command_enabled', 'monitor_only', 'email_enabled', 'separate_file_enabled',
    'separate_file_1', 'separate_file_2', 'separate_file_3', 'wave_number', 'label_color',
    'hit_counter', 'last_hit_date', 'last_hit_time', 'filter_enabled',
    'output_routing_configured', 'output_routes', 'agency_label_position'
)
$candidateRows = @(Import-Csv -LiteralPath $output)
$actualHeader = @((Get-Content -LiteralPath $output -TotalCount 1).TrimStart([char]0xFEFF).Split(','))
if ($actualHeader.Count -ne 29 -or [string]::Join(',', $actualHeader) -cne
    [string]::Join(',', $expectedHeader)) {
    throw 'Candidate output does not use the complete native 29-column Capcode Directory schema.'
}
if ($candidateRows.Count -ne 1 -or $candidateRows[0].address -cne '0012345') {
    throw 'Only the well-supported, unambiguous numeric address should become a candidate.'
}
if ($candidateRows[0].protocol -cne 'POCSAG' -or
    $candidateRows[0].display_name -cne 'North Base' -or $candidateRows[0].agency -cne 'CFS') {
    throw 'Candidate protocol, address label, or agency was not preserved.'
}
if ($candidateRows[0].filter_enabled -ne '1' -or
    $candidateRows[0].output_routes -ne '0' -or
    $candidateRows[0].reject -ne '0' -or
    $candidateRows[0].monitor_only -ne '0' -or
    $candidateRows[0].match_exact -ne '0' -or
    $candidateRows[0].output_routing_configured -ne '1') {
    throw 'A candidate must use local filtering without reject, monitor, or output routing.'
}
$candidateText = [System.IO.File]::ReadAllText($output)
foreach ($rawMessage in @('North Base turnout alpha', 'North Base turnout bravo',
    'North Base turnout charlie')) {
    if ($candidateText.Contains($rawMessage)) { throw 'Raw message text leaked into candidate output.' }
}
foreach ($withheldAddress in @('0007654', '0002222', '0003333', '12345?7', '0004444')) {
    if (@($candidateRows | Where-Object { $_.address -ceq $withheldAddress }).Count -ne 0) {
        throw "Ambiguous, unsupported, wildcard, or under-observed address became a candidate: $withheldAddress"
    }
}

$defaultRows = @(Import-Csv -LiteralPath $defaulted)
if ($defaultRows.Count -ne 1 -or $defaultRows[0].address -cne '0001122' -or
    $defaultRows[0].protocol -cne 'POCSAG') {
    throw 'The explicit default protocol was not applied to a source row with a missing protocol.'
}

$rerun = Join-Path $root 'rerun.csv'
Invoke-CandidateGenerator @($feedOne, $feedTwo) $rerun
$firstBytes = [System.IO.File]::ReadAllBytes($output)
$secondBytes = [System.IO.File]::ReadAllBytes($rerun)
if ([Convert]::ToBase64String($firstBytes) -cne [Convert]::ToBase64String($secondBytes)) {
    throw 'Repeated generation from the same inputs was not byte-for-byte deterministic.'
}

$schemaFailure = Join-Path $root 'missing-schema.csv'
Write-HistoryCsv $schemaFailure @([pscustomobject]@{ Body = 'synthetic input without required address fields' })
$schemaOutput = Join-Path $root 'schema-output.csv'
Assert-Throws { Invoke-CandidateGenerator @($schemaFailure) $schemaOutput } `
    'Generator accepted an input without a supported history CSV schema.'
if (Test-Path -LiteralPath $schemaOutput) {
    throw 'Failed schema validation left a candidate file behind.'
}
Assert-Throws { Invoke-CandidateGenerator @((Join-Path $root 'absent-input.csv')) $schemaOutput } `
    'Generator accepted a missing input file.'

$aliasInput = Join-Path $root 'alias-safety.csv'
Write-HistoryCsv $aliasInput @(
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0098765'; Name = 'Safety'; Agency = 'CFS'; Message = 'Safety observation one' },
    [pscustomobject]@{ Protocol = 'POCSAG'; Capcode = '0098765'; Name = 'Safety'; Agency = 'CFS'; Message = 'Safety observation two' }
)
$preservedBytes = [System.IO.File]::ReadAllBytes($aliasInput)
Assert-Throws { Invoke-CandidateGenerator @($aliasInput) $aliasInput } `
    'Generator accepted an output path that aliases one of its inputs.'
$afterRejectedAlias = [System.IO.File]::ReadAllBytes($aliasInput)
if ([Convert]::ToBase64String($preservedBytes) -cne
    [Convert]::ToBase64String($afterRejectedAlias)) {
    throw 'Generator changed an input file when output aliased input.'
}

$localReferenceFeed = Join-Path $root 'reference-local.csv'
Write-HistoryCsv $localReferenceFeed @(
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Protocol = 'POCSAG'; Capcode = '0070001'; Message = 'abcdefghijklmnopqrst' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Protocol = 'POCSAG'; Capcode = '0070002'; Message = 'qrstuvwxyzabcdefghij' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Protocol = 'POCSAG'; Capcode = '0070003'; Message = 'Observed local alert' },
    [pscustomobject]@{ Received = '2026-11-27T08:01:01Z'; Protocol = 'POCSAG'; Capcode = '0070004'; Message = 'same observation outside window' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Protocol = 'POCSAG'; Capcode = '0070005'; Message = 'shared observation text' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:45Z'; Protocol = 'POCSAG'; Capcode = '0070006'; Message = 'shared observation text' }
)
$referenceFeed = Join-Path $root 'provider-reference.csv'
Write-HistoryCsv $referenceFeed @(
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Name = 'Boundary Tag'; Message = 'abcdefghijklmnop' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Name = 'Below Threshold'; Message = 'qrstuvwxyzabcde' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Name = 'Wrong Text'; Message = 'A different alert' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Name = 'Too Late'; Message = 'same observation outside window' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Name = 'Ambiguous Tag'; Message = 'shared observation text' }
)
$referenceOutput = Join-Path $root 'reference-candidates.csv'
Invoke-CandidateGenerator @($localReferenceFeed) $referenceOutput '' @($referenceFeed)
$referenceRows = @(Import-Csv -LiteralPath $referenceOutput)
if ($referenceRows.Count -ne 1 -or $referenceRows[0].address -cne '0070001' -or
    $referenceRows[0].display_name -cne 'Boundary Tag') {
    throw 'Timestamped, unambiguous reference correlation or inclusive 80 percent similarity failed.'
}
if ([System.IO.File]::ReadAllText($referenceOutput).Contains('abcdefghijklmnopqrst')) {
    throw 'Raw local or provider message text leaked into reference-based candidate output.'
}
foreach ($withheldReferenceAddress in @('0070002', '0070003', '0070004', '0070005', '0070006')) {
    if (@($referenceRows | Where-Object { $_.address -ceq $withheldReferenceAddress }).Count -ne 0) {
        throw "Below-threshold, unmatched, out-of-window, or multiply addressed reference became a candidate: $withheldReferenceAddress"
    }
}

$rssLocalFeed = Join-Path $root 'rss-local.csv'
Write-HistoryCsv $rssLocalFeed @(
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Protocol = 'POCSAG'; Capcode = '0080001'; Message = 'Synthetic RSS reference dispatch' }
)
$referenceRss = Join-Path $root 'provider-reference.rss'
$rssXml = @'
<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0"><channel><title>Synthetic reference feed</title>
<item><title>Synthetic RSS tag</title><description>Synthetic RSS reference dispatch</description><pubDate>Fri, 27 Nov 2026 08:00:00 +0000</pubDate></item>
</channel></rss>
'@
[System.IO.File]::WriteAllText($referenceRss, $rssXml, [System.Text.UTF8Encoding]::new($false))
$rssOutput = Join-Path $root 'rss-candidates.csv'
Invoke-CandidateGenerator @($rssLocalFeed) $rssOutput '' @() @($referenceRss)
$rssRows = @(Import-Csv -LiteralPath $rssOutput)
if ($rssRows.Count -ne 1 -or $rssRows[0].address -cne '0080001' -or
    $rssRows[0].display_name -cne 'Synthetic RSS tag') {
    throw 'RSS title, description, and publication time were not correlated to the local history row.'
}
if ([System.IO.File]::ReadAllText($rssOutput).Contains('Synthetic RSS reference dispatch')) {
    throw 'Raw RSS or local message text leaked into candidate output.'
}

$dtdRss = Join-Path $root 'dtd-reference.rss'
$dtdXml = @'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE rss [<!ENTITY blocked "synthetic forbidden entity">]>
<rss version="2.0"><channel><title>Synthetic reference feed</title>
<item><title>Blocked DTD</title><description>&blocked;</description><pubDate>Fri, 27 Nov 2026 08:00:00 +0000</pubDate></item>
</channel></rss>
'@
[System.IO.File]::WriteAllText($dtdRss, $dtdXml, [System.Text.UTF8Encoding]::new($false))
$dtdOutput = Join-Path $root 'dtd-output.csv'
[System.IO.File]::Copy($rssOutput, $dtdOutput)
$beforeDtdFailure = [System.IO.File]::ReadAllBytes($dtdOutput)
try {
    & $generator -MessagesCsvPath $rssLocalFeed -ReferenceRssPath $dtdRss -OutputPath $dtdOutput -ReplaceOutput
    throw 'Generator accepted RSS containing a DTD.'
} catch {
    if ($_.Exception.Message -notmatch 'prohibited declaration') { throw }
}
$afterDtdFailure = [System.IO.File]::ReadAllBytes($dtdOutput)
if ([Convert]::ToBase64String($beforeDtdFailure) -cne [Convert]::ToBase64String($afterDtdFailure)) {
    throw 'Rejected DTD input changed or removed an existing candidate output.'
}
& $generator -MessagesCsvPath $localReferenceFeed -ReferenceCsvPath $referenceFeed -OutputPath $dtdOutput -ReplaceOutput
if ([Convert]::ToBase64String([System.IO.File]::ReadAllBytes($dtdOutput)) -cne
    [Convert]::ToBase64String([System.IO.File]::ReadAllBytes($referenceOutput))) {
    throw 'Explicit replacement did not publish the new candidate CSV.'
}

foreach ($scenario in 'temporary','persistent','changed') {
    $protectedOutput = Join-Path $root "$scenario.csv"
    [IO.File]::Copy($rssOutput,$protectedOutput)
    $original = [IO.File]::ReadAllText($protectedOutput)
    $lock = [IO.File]::Open($protectedOutput,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    $state = [pscustomobject]@{ Waits = 0; Failed = $false }
    & {
        function Start-Sleep([int]$Milliseconds) {
            if ($Milliseconds -le 0 -or ++$state.Waits -gt 4) { throw 'Unexpected candidate retry delay.' }
            if ($scenario -ne 'persistent') { $lock.Dispose() }
            if ($scenario -eq 'changed') { [IO.File]::WriteAllText($protectedOutput,'Not a candidate') }
        }
        try {
            $null = & $generator -MessagesCsvPath $localReferenceFeed -ReferenceCsvPath $referenceFeed `
                -OutputPath $protectedOutput -ReplaceOutput
        } catch {
            $cause = $_.Exception.GetBaseException()
            if ($scenario -eq 'temporary') { throw }
            if ($scenario -eq 'persistent' -and ($cause -isnot [IO.IOException] -or ($cause.HResult -band 65535) -notin 32,33,1175)) { throw }
            if ($scenario -eq 'changed' -and $cause.Message -notmatch 'Not a candidate-format CSV') { throw }
            $state.Failed = $true
        } finally { $lock.Dispose() }
    }
    $expectedOutput = switch ($scenario) {
        'temporary' { [IO.File]::ReadAllText($referenceOutput) }
        'persistent' { $original }
        'changed' { 'Not a candidate' }
    }
    if (!$state.Waits -or $state.Failed -ne ($scenario -ne 'temporary') -or
        [IO.File]::ReadAllText($protectedOutput) -cne $expectedOutput -or [IO.Directory]::GetFiles($root,'*.tmp').Length) {
        throw "Unsafe handling of $scenario candidate file lock."
    }
}

$refreshLocal = Join-Path $root 'refresh-local.csv'
Write-HistoryCsv $refreshLocal @(
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Protocol = 'POCSAG'; Capcode = '0090001'; Message = 'First batch stable text' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Protocol = 'POCSAG'; Capcode = '0090002'; Message = 'First batch conflicting text' },
    [pscustomobject]@{ Received = '2026-11-27T09:00:00Z'; Protocol = 'POCSAG'; Capcode = '0090002'; Message = 'Second batch conflicting text' },
    [pscustomobject]@{ Received = '2026-11-27T09:00:00Z'; Protocol = 'POCSAG'; Capcode = '0090003'; Message = 'Second batch stable text' }
)
$refreshReference = Join-Path $root 'refresh-reference.csv'
Write-HistoryCsv $refreshReference @(
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Name = 'Earlier Stable Tag'; Message = 'First batch stable text' },
    [pscustomobject]@{ Received = '2026-11-27T08:00:00Z'; Name = 'Earlier Conflict Tag'; Message = 'First batch conflicting text' }
)
$refreshOutput = Join-Path $root 'refresh-candidates.csv'
$refreshState = [pscustomobject]@{ Pass = 0; Stopped = $false }
& {
    function Start-Sleep {
        param([int]$Seconds,[int]$Milliseconds)
        if ($Milliseconds) { Microsoft.PowerShell.Utility\Start-Sleep -Milliseconds $Milliseconds; return }
        $refreshState.Pass++
        if ($refreshState.Pass -eq 1) {
            Write-HistoryCsv $refreshReference @(
                [pscustomobject]@{ Received = '2026-11-27T09:00:00Z'; Name = 'Later Conflict Tag'; Message = 'Second batch conflicting text' },
                [pscustomobject]@{ Received = '2026-11-27T09:00:00Z'; Name = 'Later Stable Tag'; Message = 'Second batch stable text' }
            )
            return
        }
        throw 'Synthetic refresh stopped after the second pass.'
    }
    try {
        & $generator -MessagesCsvPath $refreshLocal -ReferenceCsvPath $refreshReference `
            -OutputPath $refreshOutput -RefreshMinutes 10
        throw 'Refresh did not reach the mocked second wait.'
    } catch {
        if ($_.Exception.Message -notmatch 'Synthetic refresh stopped after the second pass') { throw }
        $refreshState.Stopped = $true
    } finally {
        Remove-Item Function:\Start-Sleep -ErrorAction SilentlyContinue
    }
}
if (-not $refreshState.Stopped -or $refreshState.Pass -ne 2) {
    throw 'Synthetic refresh did not stop after exactly two passes.'
}
$refreshRows = @(Import-Csv -LiteralPath $refreshOutput)
$retainedRow = @($refreshRows | Where-Object { $_.address -ceq '0090001' })
$newRow = @($refreshRows | Where-Object { $_.address -ceq '0090003' })
$conflictedRow = @($refreshRows | Where-Object { $_.address -ceq '0090002' })
if ($retainedRow.Count -ne 1 -or $retainedRow[0].display_name -cne 'Earlier Stable Tag') {
    throw 'A previously matched name was not retained after its evidence aged out of the refresh window.'
}
if ($newRow.Count -ne 1 -or $newRow[0].display_name -cne 'Later Stable Tag') {
    throw 'The second refresh batch did not add its new unambiguous candidate.'
}
if ($conflictedRow.Count -ne 0) {
    throw 'A later conflicting name did not withdraw its previously exported candidate.'
}

$typedLocalFeed = Join-Path $root 'typed-identities-local.csv'
$typedReferenceFeed = Join-Path $root 'typed-identities-reference.csv'
$typedCases = @(
    [pscustomobject]@{ Address='0010001'; LocalReceived='2026-11-27T10:30:00Z'; ReferenceReceived='2026-11-27T10:00:00Z'; Local='INC 0012345 Team responded 27/11/26 14:05 Disp: 14:05 at north station'; Reference='INC 0012345 Team responded 27/11/26 14:05 Disp: 14:05 at north station'; Name='INC Boundary Tag'; Expected=$true },
    [pscustomobject]@{ Address='0010002'; LocalReceived='2026-11-27T12:00:00Z'; ReferenceReceived='2026-11-27T12:30:00Z'; Local='Case D01234 Team responded 27/11/26 Disp: 12:00 at east station'; Reference='Case D01234 Team responded 27/11/26 Disp: 12:00 at east station'; Name='D0 Reverse Boundary'; Expected=$true },
    [pscustomobject]@{ Address='0010003'; LocalReceived='2026-11-27T13:31:00Z'; ReferenceReceived='2026-11-27T13:00:00Z'; Local='INC 003333 Team responded 27/11/26 Disp: 13:00 at south station'; Reference='INC 003333 Team responded 27/11/26 Disp: 13:00 at south station'; Name='Beyond Delay'; Expected=$false },
    [pscustomobject]@{ Address='0010004'; LocalReceived='2026-11-27T14:00:00Z'; ReferenceReceived='2026-11-27T14:00:00Z'; Local='INC 004444 Team responded 27/11/26 Disp: 14:01 at west station'; Reference='INC 004444 Team responded 27/11/26 Disp: 14:00 at west station'; Name='Clock Conflict'; Expected=$false },
    [pscustomobject]@{ Address='0010005'; LocalReceived='2026-11-27T14:30:00Z'; ReferenceReceived='2026-11-27T14:30:00Z'; Local='INC 005555 Team responded 28/11/26 Disp: 14:30 at north station'; Reference='INC 005555 Team responded 27/11/26 Disp: 14:30 at north station'; Name='Date Conflict'; Expected=$false },
    [pscustomobject]@{ Address='0010006'; LocalReceived='2026-11-27T15:00:00Z'; ReferenceReceived='2026-11-27T15:00:00Z'; Local='INC 006666 Team responded 27/11/26 Disp: 15:00 at central station'; Reference='INC 009999 Team responded 27/11/26 Disp: 15:00 at central station'; Name='INC Conflict'; Expected=$false },
    [pscustomobject]@{ Address='0010007'; LocalReceived='2026-11-27T15:30:00Z'; ReferenceReceived='2026-11-27T15:30:00Z'; Local='Team responded 27/11/26 Disp: 15:30 to the report at north sector'; Reference='INC 001111 Team responded 27/11/26 Disp: 15:30 to the report at north sector'; Name='One Sided ID'; Expected=$false },
    [pscustomobject]@{ Address='0010008'; LocalReceived='2026-11-27T16:00:00Z'; ReferenceReceived='2026-11-27T16:00:00Z'; Local='INC 008888 Team responded 27/11/26 Disp: 16:00 at west station'; Reference='INC 008888 and INC 008889 Team responded 27/11/26 Disp: 16:00 at west station'; Name='Multiple INCs'; Expected=$false },
    [pscustomobject]@{ Address='0010009'; LocalReceived='2026-11-27T16:30:00Z'; ReferenceReceived='2026-11-27T16:30:00Z'; Local='D0 Number: 001234 Team responded 27/11/26 Disp: 16:30 at north station'; Reference='D0 Number: 001234 Team responded 27/11/26 Disp: 16:30 at north station'; Name='Zero Padded D0'; Expected=$true },
    [pscustomobject]@{ Address='0010010'; LocalReceived='2026-11-27T17:00:00Z'; ReferenceReceived='2026-11-27T17:00:00Z'; Local='Case D01234 Team responded 27/11/26 Disp: 17:00 at south station'; Reference='Case D01234 Team responded 27/11/26 Disp: 17:00 at south station'; Name='D0 Case Number'; Expected=$true },
    [pscustomobject]@{ Address='0010011'; LocalReceived='2026-11-27T17:30:00Z'; ReferenceReceived='2026-11-27T17:30:00Z'; Local='INC 001111 weather report and routine status no crew assigned today'; Reference='INC 001111 ambulance response and a very different urgent job requiring several teams'; Name='ID Alone'; Expected=$false },
    [pscustomobject]@{ Address='0010012'; LocalReceived='2026-11-27T18:00:00Z'; ReferenceReceived='2026-11-27T18:00:00Z'; Local='Team responded 27/11/26 Disp: 18:00 to the report at north sector'; Reference='Team responded 27/11/26 Disp: 18:00 to the report at north sector'; Name='Multiple Capcodes'; Expected=$false },
    [pscustomobject]@{ Address='0010020'; LocalReceived='2026-11-27T19:00:00Z'; ReferenceReceived='2026-11-27T19:01:00Z'; Local='Plain synthetic message without embedded date or clock'; Reference='Plain synthetic message without embedded date or clock'; Name='Fallback Minute'; Expected=$true },
    [pscustomobject]@{ Address='0010014'; LocalReceived='2026-11-27T19:30:00Z'; ReferenceReceived='2026-11-27T19:30:00Z'; Local='INC 001414 and INC 001415 Team responded 27/11/26 Disp: 19:30 at east station'; Reference='INC 001414 Team responded 27/11/26 Disp: 19:30 at east station'; Name='Multiple Distinct IDs'; Expected=$false },
    [pscustomobject]@{ Address='0010015'; LocalReceived='2026-11-27T20:10:00Z'; ReferenceReceived='2026-11-27T20:00:00Z'; Local='INC 001515 Team responded 27/11/26 Disp: 20:00 at west station'; Reference='INC 001515 Team responded Disp: 20:00 at west station'; Name='One Sided Date'; Expected=$true },
    [pscustomobject]@{ Address='0010016'; LocalReceived='2026-11-27T20:30:00Z'; ReferenceReceived='2026-11-27T20:30:00Z'; Local='Case D01234 Team responded 27/11/26 Disp: 20:30 at east station'; Reference='D0 Number: 001234 Team responded 27/11/26 Disp: 20:30 at east station'; Name='D0 Leading Zero Difference'; Expected=$false },
    [pscustomobject]@{ Address='0010019'; LocalReceived='2026-11-27T21:00:00Z'; ReferenceReceived='2026-11-27T21:00:00Z'; Local='Case D01234 response team dispatched 27/11/26 21:00 to the east side of the town'; Reference='D0 Number: 1234 response team dispatched 27/11/26 21:00 to the east side of the town'; Name='Equivalent D0 Forms'; Expected=$true }
)
$typedLocalRows = [System.Collections.Generic.List[object]]::new()
$typedReferenceRows = [System.Collections.Generic.List[object]]::new()
foreach ($case in $typedCases) {
    $typedLocalRows.Add([pscustomobject]@{
        Received=$case.LocalReceived; Protocol='POCSAG'; Capcode=$case.Address; Message=$case.Local
    })
    $typedReferenceRows.Add([pscustomobject]@{
        Received=$case.ReferenceReceived; Name=$case.Name; Message=$case.Reference
    })
}
$typedLocalRows.Add([pscustomobject]@{
    Received='2026-11-27T18:00:20Z'; Protocol='POCSAG'; Capcode='0010017';
    Message='Team responded 27/11/26 Disp: 18:00 to the report at north sector'
})
$typedLocalRows.Add([pscustomobject]@{
    Received='2026-11-27T18:00:20Z'; Protocol='POCSAG'; Capcode='0010018';
    Message='Team responded 27/11/26 Disp: 18:00 to the report at north sector'
})
$typedReferenceRows.Add([pscustomobject]@{
    Received='2026-11-27T18:00:00Z'; Name='One Identity Many Codes';
    Message='Team responded 27/11/26 Disp: 18:00 to the report at north sector'
})
Write-HistoryCsv $typedLocalFeed $typedLocalRows.ToArray()
Write-HistoryCsv $typedReferenceFeed $typedReferenceRows.ToArray()
$typedOutput = Join-Path $root 'typed-identity-candidates.csv'
$typedStats = & $generator -MessagesCsvPath $typedLocalFeed -ReferenceCsvPath $typedReferenceFeed `
    -OutputPath $typedOutput
$typedRows = @(Import-Csv -LiteralPath $typedOutput)
foreach ($case in $typedCases) {
    $matches = @($typedRows | Where-Object { $_.address -ceq $case.Address })
    if ($case.Expected -and ($matches.Count -ne 1 -or $matches[0].display_name -cne $case.Name)) {
        throw "Expected typed identifier/time candidate was not generated for $($case.Address)."
    }
    if (-not $case.Expected -and $matches.Count -ne 0) {
        throw "Conflicting or insufficient typed identifiers generated a candidate for $($case.Address)."
    }
}
if (@($typedRows | Where-Object { $_.address -ceq '0010020' -and $_.display_name -ceq 'Fallback Minute' }).Count -ne 1) {
    throw 'Matching plain messages within the default receive-time window did not use the fallback.'
}
if (@($typedRows | Where-Object { $_.address -ceq '0010020' }).Count -gt 1) {
    throw 'The fallback-address entry was duplicated.'
}
foreach ($ambiguousAddress in @('0010017', '0010018')) {
    if (@($typedRows | Where-Object { $_.address -ceq $ambiguousAddress }).Count -ne 0) {
        throw 'Multiple capcodes matching one reference were not rejected as ambiguous.'
    }
}
$typedOutputText = [System.IO.File]::ReadAllText($typedOutput)
foreach ($privateIdentifier in @('INC 0012345', 'INC 009999', 'D0 Number', 'Case D01234')) {
    if ($typedOutputText.Contains($privateIdentifier)) {
        throw 'A typed incident identifier leaked into the generated Capcode Directory CSV.'
    }
}
if ($typedStats.MatchedObservations -ne 7 -or $typedStats.EmbeddedClockMatches -ne 6 -or
    $typedStats.IncMatches -ne 2 -or $typedStats.D0Matches -ne 4) {
    throw 'Typed identifier and embedded clock summary counts did not match the synthetic accepted observations.'
}

$zonedLocalFeed = Join-Path $root 'zoned-reference-local.csv'
Write-HistoryCsv $zonedLocalFeed @(
    [pscustomobject]@{ Received='2026-11-26T23:30:00Z'; Protocol='POCSAG'; Capcode='0020001'; Message='INC 0020001 incident 27/11/26 10:00 location west' },
    [pscustomobject]@{ Received='2026-11-26T23:30:00Z'; Protocol='POCSAG'; Capcode='0020002'; Message='INC 0020002 response 27/11/26 10:00 at site north' }
)
$undatedReferenceFeed = Join-Path $root 'undated-reference.csv'
Write-HistoryCsv $undatedReferenceFeed @(
    [pscustomobject]@{ Name='Zone Derived Date'; Message='INC 0020001 incident 27/11/26 10:00 location west' },
    [pscustomobject]@{ Name='Date Required'; Message='INC 0020002 response Disp: 10:00 at site north' }
)
$zonedOutput = Join-Path $root 'zoned-reference-candidates.csv'
& $generator -MessagesCsvPath $zonedLocalFeed -ReferenceCsvPath $undatedReferenceFeed `
    -ReferenceTimeZone 'Cen. Australia Standard Time' -OutputPath $zonedOutput
$zonedRows = @(Import-Csv -LiteralPath $zonedOutput)
if ($zonedRows.Count -ne 1 -or $zonedRows[0].address -cne '0020001' -or
    $zonedRows[0].display_name -cne 'Zone Derived Date') {
    throw 'A complete body date and clock with explicit timezone did not derive the reference instant.'
}

$unspecifiedZoneOutput = Join-Path $root 'unspecified-zone-candidates.csv'
Assert-Throws {
    & $generator -MessagesCsvPath $zonedLocalFeed -ReferenceCsvPath $undatedReferenceFeed `
        -OutputPath $unspecifiedZoneOutput
} 'Generator derived an instant from a date and clock without an explicit source timezone.'
if (Test-Path -LiteralPath $unspecifiedZoneOutput) {
    throw 'A reference file with no receive time and no timezone left a candidate output behind.'
}

$publicLocalFeed = Join-Path $root 'public-table-local.csv'
Write-HistoryCsv $publicLocalFeed @(
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030001' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030002' },
    [pscustomobject]@{ Protocol='FLEX'; Capcode='0030002' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030004' },
    [pscustomobject]@{ Protocol='FLEX'; Capcode='0030006' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0000123' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030008' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030020' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='00300??' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='' }
)
$publicHtml = Join-Path $root 'urgmsg-public-table.html'
$htmlRows = @(
    '<tr><td class="COL1">0030001</td><td class="COL2">10:00</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Synthetic HTML message with no matching local body<br/><span class="F">HTML Brigade</span></td></tr>',
    '<tr><td class="COL1">0030002</td><td class="COL2">10:01</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Protocol ambiguous<br/><span class="F">Unqualified label</span></td></tr>',
    '<tr><td class="COL1">0030003</td><td class="COL2">10:02</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Public-only row<br/><span class="F">Public Only</span></td></tr>',
    '<tr><td class="COL1">0030004</td><td class="COL2">10:03</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Different message proves exact code match<br/><span class="F">Exact Code Label</span></td></tr>',
    '<tr><td class="COL1">0030006</td><td class="COL2">10:04</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Unambiguous FLEX only<br/><span class="F">FLEX Only Label</span></td></tr>',
    '<tr><td class="COL1">0000123</td><td class="COL2">10:05</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Leading zero code<br/><span class="F">Zero Code Label</span></td></tr>',
    '<tr><td class="COL1">0030008</td><td class="COL2">10:06</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Name conflict A<br/><span class="F">First Conflicting Name</span></td></tr>',
    '<tr><td class="COL1">0030008</td><td class="COL2">10:07</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Name conflict B<br/><span class="F">Second Conflicting Name</span></td></tr>',
    '<tr><td class="COL1">0030021</td><td class="COL2">10:08</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Near code, exact code required<br/><span class="F">Near Code Label</span></td></tr>',
    '<tr><td class="COL1"></td><td class="COL2">10:09</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Blank capcode<br/><span class="F">Blank Label</span></td></tr>',
    '<tr><td class="COL1">00300??</td><td class="COL2">10:10</td><td class="COL3">27/11/26</td><td class="COL4"></td><td class="COL5"></td><td class="COL6"></td><td class="COL7">Wildcard capcode<br/><span class="F">Wildcard Label</span></td></tr>'
)
$htmlContent = '<html><body><table>' + [string]::Join("`r`n", $htmlRows) + '</table></body></html>'
[System.IO.File]::WriteAllText($publicHtml, $htmlContent, [System.Text.UTF8Encoding]::new($false))
$publicHtmlOutput = Join-Path $root 'public-html-candidates.csv'
& $generator -MessagesCsvPath $publicLocalFeed -UrgmsgPublicTablePath $publicHtml `
    -OutputPath $publicHtmlOutput
$publicHtmlRows = @(Import-Csv -LiteralPath $publicHtmlOutput)
foreach ($expected in @(
    @{ Address='0030001'; Protocol='POCSAG'; Name='HTML Brigade' },
    @{ Address='0030004'; Protocol='POCSAG'; Name='Exact Code Label' },
    @{ Address='0030006'; Protocol='FLEX'; Name='FLEX Only Label' },
    @{ Address='0000123'; Protocol='POCSAG'; Name='Zero Code Label' }
)) {
    $actual = @($publicHtmlRows | Where-Object { $_.address -ceq $expected.Address })
    if ($actual.Count -ne 1 -or $actual[0].protocol -cne $expected.Protocol -or
        $actual[0].display_name -cne $expected.Name) {
        throw "Direct HTML table candidate mismatch for $($expected.Address)."
    }
}
foreach ($withheldAddress in @('0030002', '0030003', '0030008', '0030020', '0030021', '00300??', '')) {
    if (@($publicHtmlRows | Where-Object { $_.address -ceq $withheldAddress }).Count -ne 0) {
        throw "Direct HTML source emitted an ambiguous, public-only, fuzzy, blank, or wildcard code: $withheldAddress"
    }
}
foreach ($row in $publicHtmlRows) {
    if ($row.filter_enabled -ne '1' -or $row.output_routes -ne '0' -or
        $row.reject -ne '0' -or $row.monitor_only -ne '0') {
        throw 'Direct HTML table rules must be local filter-only entries.'
    }
}
$publicHtmlText = [System.IO.File]::ReadAllText($publicHtmlOutput)
foreach ($message in @('Synthetic HTML message with no matching local body',
    'Different message proves exact code match', 'Near code, exact code required')) {
    if ($publicHtmlText.Contains($message)) { throw 'Public table messages leaked into candidate CSV.' }
}

$publicCsv = Join-Path $root 'urgmsg-public-table.csv'
Write-HistoryCsv $publicCsv @(
    [pscustomobject]@{ Capcode='0030002'; Name='Qualified POCSAG'; Protocol='POCSAG'; Agency='CFS'; source_url='http://www.urgmsg.net/public.php' },
    [pscustomobject]@{ Capcode='0030002'; Name='Qualified FLEX'; Protocol='FLEX'; Agency='CFS'; source_url='http://www.urgmsg.net/public.php' },
    [pscustomobject]@{ Capcode='0030010'; Name='Valid Scoped Source'; Protocol='POCSAG'; Agency='CFS'; source_url='http://www.urgmsg.net/public.php' },
    [pscustomobject]@{ Capcode='0030011'; Name='First Conflict'; Protocol='POCSAG'; Agency='CFS'; source_url='http://www.urgmsg.net/public.php' },
    [pscustomobject]@{ Capcode='0030011'; Name='Second Conflict'; Protocol='POCSAG'; Agency='CFS'; source_url='http://www.urgmsg.net/public.php' },
    [pscustomobject]@{ Capcode='0030012'; Name='Spoofed Host'; Protocol='POCSAG'; Agency='CFS'; source_url='http://www.urgmsg.net.attacker/public.php' },
    [pscustomobject]@{ Capcode='0030013'; Name='Foreign Host'; Protocol='POCSAG'; Agency='CFS'; source_url='https://example.invalid/public.php' },
    [pscustomobject]@{ Capcode='0030014'; Name='Unqualified Code'; Protocol=''; Agency='CFS'; source_url='http://www.urgmsg.net/public.php' },
    [pscustomobject]@{ Capcode=''; Name='Blank Code'; Protocol='POCSAG'; Agency='CFS'; source_url='http://www.urgmsg.net/public.php' },
    [pscustomobject]@{ Capcode='00300??'; Name='Wildcard Code'; Protocol='POCSAG'; Agency='CFS'; source_url='http://www.urgmsg.net/public.php' },
    [pscustomobject]@{ Capcode='0030015'; Name='Public Only'; Protocol='POCSAG'; Agency='CFS'; source_url='http://www.urgmsg.net/public.php' }
)
$publicCsvLocal = Join-Path $root 'public-csv-local.csv'
Write-HistoryCsv $publicCsvLocal @(
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030002' },
    [pscustomobject]@{ Protocol='FLEX'; Capcode='0030002' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030010' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030011' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030012' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030013' },
    [pscustomobject]@{ Protocol='FLEX'; Capcode='0030014' },
    [pscustomobject]@{ Protocol='POCSAG'; Capcode='0030014' }
)
$publicCsvOutput = Join-Path $root 'public-csv-candidates.csv'
& $generator -MessagesCsvPath $publicCsvLocal -UrgmsgPublicTablePath $publicCsv `
    -OutputPath $publicCsvOutput
$publicCsvRows = @(Import-Csv -LiteralPath $publicCsvOutput)
if (@($publicCsvRows | Where-Object { $_.address -ceq '0030002' -and
    $_.protocol -ceq 'POCSAG' -and $_.display_name -ceq 'Qualified POCSAG' }).Count -ne 1) {
    throw 'A protocol-qualified POCSAG row did not select the matching local protocol.'
}
if (@($publicCsvRows | Where-Object { $_.address -ceq '0030002' -and
    $_.protocol -ceq 'FLEX' -and $_.display_name -ceq 'Qualified FLEX' }).Count -ne 1) {
    throw 'A protocol-qualified FLEX row did not select the matching local protocol.'
}
if (@($publicCsvRows | Where-Object { $_.address -ceq '0030010' -and
    $_.protocol -ceq 'POCSAG' -and $_.display_name -ceq 'Valid Scoped Source' }).Count -ne 1) {
    throw 'A verified source_url row did not produce its exact local candidate.'
}
foreach ($withheldAddress in @('0030011', '0030012', '0030013', '0030014', '0030015')) {
    if (@($publicCsvRows | Where-Object { $_.address -ceq $withheldAddress }).Count -ne 0) {
        throw "Direct public CSV emitted a conflicting, spoofed, unqualified, or public-only code: $withheldAddress"
    }
}

$publicAliasBytes = [System.IO.File]::ReadAllBytes($publicCsv)
Assert-Throws {
    & $generator -MessagesCsvPath $publicCsvLocal -UrgmsgPublicTablePath $publicCsv `
        -OutputPath $publicCsv
} 'Generator accepted a public-source/output path alias.'
if ([Convert]::ToBase64String($publicAliasBytes) -cne
    [Convert]::ToBase64String([System.IO.File]::ReadAllBytes($publicCsv))) {
    throw 'Public input was changed when output aliased the source CSV.'
}

foreach ($incompatible in @(
    @{ Name='RSS matching'; Args=@('-ReferenceRssPath', $referenceRss) },
    @{ Name='Fuzzy CSV matching'; Args=@('-ReferenceCsvPath', $referenceFeed) },
    @{ Name='Foreground refresh'; Args=@('-RefreshMinutes', '5') },
    @{ Name='Minimum observations'; Args=@('-MinimumObservations', '2') }
)) {
    $parameters = @{
        MessagesCsvPath = $publicCsvLocal
        UrgmsgPublicTablePath = $publicCsv
        OutputPath = Join-Path $root ('invalid-' + ($incompatible.Name -replace '\s+', '-') + '.csv')
    }
    switch ($incompatible.Name) {
        'RSS matching' { $parameters.ReferenceRssPath = $referenceRss }
        'Fuzzy CSV matching' { $parameters.ReferenceCsvPath = $referenceFeed }
        'Foreground refresh' { $parameters.RefreshMinutes = 5 }
        'Minimum observations' { $parameters.MinimumObservations = 2 }
    }
    Assert-Throws { & $generator @parameters } `
        "Direct public source incorrectly allowed $($incompatible.Name)."
}

[pscustomobject]@{
    DistinctObservationThreshold = 'Passed'
    AmbiguityWithheld = 'Passed'
    NativeCsvAndLocalOnly = 'Passed'
    NoRawMessages = 'Passed'
    ExplicitDefaultProtocol = 'Passed'
    Deterministic = 'Passed'
    InvalidInputFailClosed = 'Passed'
    InputOutputAliasPreserved = 'Passed'
    TimestampedReferenceCorrelation = 'Passed'
    SimilarityThresholdAndAmbiguity = 'Passed'
    RssReferenceCorrelation = 'Passed'
    DtdRejectedWithoutOutputLoss = 'Passed'
    ForegroundRefreshRetentionAndConflict = 'Passed'
    TypedIdentifierDateClockAndDelayCorrelation = 'Passed'
    ExplicitTimezoneBodyTimestamp = 'Passed'
    DirectPublicHtmlIntersection = 'Passed'
    DirectPublicCsvQualificationAndScoping = 'Passed'
    DirectPublicModeBoundaries = 'Passed'
}
