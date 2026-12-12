[CmdletBinding(DefaultParameterSetName='Csv')]
param(
    [Parameter(Mandatory, ParameterSetName='Csv')][string[]]$MessagesCsvPath,
    [Parameter(Mandatory, ParameterSetName='Archive')][string]$HistoryDbPath,
    [Parameter(Mandatory)][string]$OutputPath,
    [string[]]$ReferenceCsvPath = @(),
    [string[]]$ReferenceRssPath = @(),
    [switch]$UrgmsgPublicTable,
    [switch]$UrgmsgPublicTableOwnerAuthorized,
    [string[]]$UrgmsgPublicTablePath = @(),
    [ValidateSet('CfsMfs','Bomber','Ses')][string[]]$UrgmsgFeed = @(),
    [string]$ReferenceTimeZone,
    [ValidateSet('FLEX','POCSAG')][string]$DefaultProtocol,
    [ValidateRange(0,600)][int]$MatchWindowSeconds = 60,
    [ValidateRange(0,120)][int]$MaxFeedDelayMinutes = 30,
    [ValidateRange(80,100)][int]$MinimumMatchPercent = 80,
    [ValidateRange(1,100)][int]$MinimumObservations,
    [ValidateRange(5,1440)][int]$RefreshMinutes,
    [switch]$ReplaceOutput
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'filter-reference-match.ps1')
. (Join-Path $PSScriptRoot 'read-filter-reference-rss.ps1')
Add-Type -AssemblyName Microsoft.VisualBasic

function Get-PdwTextKey([string]$Message) {
    $bytes = $sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($Message))
    return [Convert]::ToBase64String($bytes)
}

function Get-PdwInputPath([string]$Path) {
    $file = Get-Item -LiteralPath $Path -ErrorAction Stop
    if ($file -isnot [IO.FileInfo]) { throw 'Expected an existing input file.' }
    return $file.FullName
}

function Read-PdwObservationCsv([string]$Path, [bool]$IsReference, [switch]$KeysOnly) {
    if ((Get-Item -LiteralPath $Path).Length -gt 64MB) { throw 'CSV exceeds 64 MiB; export a shorter time range.' }
    $parser = [Microsoft.VisualBasic.FileIO.TextFieldParser]::new($Path, [Text.UTF8Encoding]::new($false,$true), $true)
    try {
        $parser.SetDelimiters(',')
        $parser.TrimWhiteSpace = $false
        if ($parser.EndOfData) { throw 'Missing header.' }
        $header = $parser.ReadFields()
        $aliases = @{
            Received=@('Received','received_utc','timestamp','datetime','pubDate')
            Protocol=@('Protocol','Mode'); Capcode=@('Capcode','Address','RIC')
            Name=@('Name','Display_Name','Filter_Name','Title_Name','Title')
            Agency=@('Agency','Service'); Message=@('Message','Text','Description')
        }
        if ($IsReference) { $aliases.Name += 'Filter','Filter Name','FilterName','Label' }
        if ($KeysOnly) { $aliases = @{ Protocol=$aliases.Protocol; Capcode=$aliases.Capcode } }
        $columns = @{}
        foreach ($field in $aliases.Keys) {
            for ($index=0; $index -lt $header.Length; $index++) {
                if ($aliases[$field] -notcontains $header[$index].Trim()) { continue }
                if ($columns.ContainsKey($field)) { throw 'Ambiguous column.' }
                $columns[$field] = $index
            }
        }
        $required = @()
        if (-not $KeysOnly) { $required += 'Message' }
        if ($IsReference) {
            $required += 'Name'
            if (-not $ReferenceTimeZone) { $required += 'Received' }
        }
        else {
            $required += 'Capcode'
            if (-not $DefaultProtocol) { $required += 'Protocol' }
            if (-not $KeysOnly) {
                if ($crossMatch) { $required += 'Received' } else { $required += 'Name' }
            }
        }
        foreach ($field in $required) {
            if (-not $columns.ContainsKey($field)) { throw 'Missing required column.' }
        }
        while (-not $parser.EndOfData) {
            $fields = $parser.ReadFields()
            if ($fields.Length -ne $header.Length) { throw 'Unexpected column count.' }
            $values = @{ Received=''; Protocol=''; Capcode=''; Name=''; Agency=''; Message='' }
            foreach ($field in $columns.Keys) { $values[$field] = $fields[$columns[$field]] }
            [pscustomobject]$values
        }
    } catch {
        throw 'Invalid observation CSV. Check its UTF-8 encoding, header, quoting and record widths.'
    } finally { $parser.Dispose() }
}

function Test-PdwLabel([string]$Value) {
    return ($Value.Length -le 100 -and $Value -notmatch '[\p{C}<>|"%`$\\]' -and
        $Value -notmatch '^\s*[=+@\-]' -and $Value -notmatch '[;&]')
}

function Add-PdwReference($Row) {
    $counts.ReferenceRows++
    if ($counts.ReferenceRows -gt 100000) { throw 'Too many reference rows; narrow the time range.' }
    $name = ([string]$Row.Name).Trim()
    $agency = ([string]$Row.Agency).Trim()
    $message = ConvertTo-PdwNormalizedText ([string]$Row.Message)
    if (-not $name -or -not $message -or $message.Length -gt 4096 -or
        (ConvertTo-PdwNormalizedText $name) -ceq $message -or
        -not (Test-PdwLabel $name) -or -not (Test-PdwLabel $agency)) { $counts.InvalidReference++; return }
    $details = Get-PdwDispatchDetails $message
    $stamp = ([string]$Row.Received).Trim()
    $bodyAnchor = -not $stamp
    if ($bodyAnchor -and $ReferenceTimeZone -and $details.Valid -and $details.Date -and $details.Minute -ge 0) {
        $clock = [TimeSpan]::FromSeconds($details.Minute * 60 + [Math]::Max(0,$details.Second))
        $stamp = $details.Date + ' ' + $clock.ToString('hh\:mm\:ss')
    }
    $time = ConvertTo-PdwFeedUtc -Value $stamp -SourceTimeZone $ReferenceTimeZone
    if ($null -eq $time) { $counts.InvalidReference++; return }
    $references.Add([pscustomobject]@{ReceivedUtc=$time; Name=$name; Agency=$agency; Message=$message;
        Details=$details; BodyAnchor=$bodyAnchor})
}

function Add-PdwEvidence($Observation, [switch]$ByProtocol) {
    $address = $Observation.Capcode
    $key = if ($ByProtocol) { $address + '/' + $Observation.Protocol } else { $address }
    if (-not $groups.ContainsKey($key)) {
        if ($groups.Count -ge 100000) { throw 'Candidate limit reached. Start a new review window.' }
        $groups[$key] = @{ Protocol=$Observation.Protocol; Address=$address; Name=''; Agency=''; Conflict=$false
            Keys=[Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal) }
    }
    $group = $groups[$key]
    if ($Observation.Protocol -ne $group.Protocol) { $group.Conflict = $true }
    foreach ($field in 'Name','Agency') {
        $value = ([string]$Observation.$field).Trim()
        if (-not $value) { continue }
        if (-not (Test-PdwLabel $value) -or ($group[$field] -and $group[$field] -ne $value)) {
            $group.Conflict = $true
        } elseif (-not $group[$field] -or [string]::CompareOrdinal($value,$group[$field]) -lt 0) {
            $group[$field] = $value
        }
    }
    if ($group.Keys.Count -lt $MinimumObservations) { [void]$group.Keys.Add($Observation.MessageKey) }
}

function Get-PdwPagerProtocol([string]$Mode) {
    if ($Mode.Trim() -match '^(FLEX|POCSAG)(?:[- /][0-9A-D-]+)?$') { return $Matches[1].ToUpperInvariant() }
    return ''
}

function Test-PdwPagerAddress([string]$Address,[string]$Protocol) {
    return ($Address -cmatch '^[0-9]{7}$' -or ($Protocol -eq 'FLEX' -and $Address -cmatch '^[0-9]{9}$'))
}

function Add-PdwLocalCapcode($Row) {
    $counts.HistoryRows++
    if ($counts.HistoryRows -gt 100000) { throw 'Too many local rows; use a shorter export or the history database.' }
    $mode = ([string]$Row.Protocol).Trim()
    if (-not $mode) { $mode = $DefaultProtocol }
    $protocol = Get-PdwPagerProtocol $mode
    $address = ([string]$Row.Capcode).Trim()
    if (-not $protocol -or -not (Test-PdwPagerAddress $address $protocol)) { $counts.InvalidHistory++; return }
    if (-not $localProtocols.ContainsKey($address)) {
        $localProtocols[$address] = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    }
    [void]$localProtocols[$address].Add($protocol)
}

function Join-PdwPublicTable {
    $tableRows = [Collections.Generic.List[object]]::new()
    if ($UrgmsgPublicTable) {
        Read-PdwUrgmsgPublicFeed -OwnerAuthorized:$UrgmsgPublicTableOwnerAuthorized | ForEach-Object { $tableRows.Add($_) }
    } else {
        foreach ($path in $UrgmsgPublicTablePath) {
            Read-PdwUrgmsgPublicTable -Path (Get-PdwInputPath $path) | ForEach-Object {
                if ($tableRows.Count -ge 100000) { throw 'Too many reference rows; use a smaller set of table files.' }
                $tableRows.Add($_)
            }
        }
    }
    if (-not $tableRows.Count) { throw 'No labelled capcodes from the URGMSG public table; no output written.' }
    $counts.ReferenceRows = $tableRows.Count
    $localProtocols = @{}
    if ($HistoryDbPath) {
        Read-PdwFilterHistoryCapcodes -Path (Get-PdwInputPath $HistoryDbPath) | ForEach-Object { Add-PdwLocalCapcode $_ }
    } else {
        foreach ($path in $MessagesCsvPath) {
            Read-PdwObservationCsv (Get-PdwInputPath $path) $false -KeysOnly | ForEach-Object { Add-PdwLocalCapcode $_ }
        }
    }
    foreach ($row in $tableRows) {
        $address = ([string]$row.Capcode).Trim()
        $protocol = ([string]$row.Protocol).Trim()
        if (($protocol -and -not (Get-PdwPagerProtocol $protocol)) -or
            $address -cnotmatch '^(?:[0-9]{7}|[0-9]{9})$') { $counts.InvalidReference++; continue }
        if (-not $localProtocols.ContainsKey($address)) { $counts.NoLocalCapcode++; continue }
        $observed = $localProtocols[$address]
        if ($protocol) {
            $protocol = Get-PdwPagerProtocol $protocol
            if (-not $observed.Contains($protocol)) { $counts.NoLocalCapcode++; continue }
        } else {
            if ($observed.Count -ne 1) { $counts.AmbiguousProtocolRows++; continue }
            $protocol = @($observed)[0]
        }
        Add-PdwEvidence ([pscustomobject]@{Protocol=$protocol; Capcode=$address; Name=$row.Name;
            Agency=$row.Agency; MessageKey=$address}) -ByProtocol
        $counts.MatchedObservations++
    }
}

function Add-PdwLocal($Row) {
    $counts.HistoryRows++
    if ($counts.HistoryRows -gt 100000) { throw 'Too many local rows; export a shorter time range.' }
    $protocol = ([string]$Row.Protocol).Trim()
    if (-not $protocol) { $protocol = $DefaultProtocol }
    $protocol = Get-PdwPagerProtocol $protocol
    if (-not $protocol) { $counts.InvalidHistory++; return }
    $address = ([string]$Row.Capcode).Trim()
    $message = ConvertTo-PdwNormalizedText ([string]$Row.Message)
    if (-not (Test-PdwPagerAddress $address $protocol) -or
        -not $message -or $message.Length -gt 4096) { $counts.InvalidHistory++; return }
    if ($crossMatch) {
        $time = if ($Row.Received -is [DateTimeOffset]) { $Row.Received.ToUniversalTime() }
            else { ConvertTo-PdwFeedUtc -Value ([string]$Row.Received) -IsPdwUtc }
        if ($null -eq $time) { $counts.InvalidHistory++; return }
        if ($references.Count -and $time -ge $fromUtc -and $time -le $toUtc) {
            $history.Add([pscustomobject]@{ReceivedUtc=$time; Protocol=$protocol; Capcode=$address; Message=$message})
        }
    } elseif ((ConvertTo-PdwNormalizedText ([string]$Row.Name)) -cne $message) {
        Add-PdwEvidence ([pscustomobject]@{Protocol=$protocol; Capcode=$address; Name=$Row.Name;
            Agency=$Row.Agency; MessageKey=(Get-PdwTextKey $message)})
    }
}

$crossMatch = ($ReferenceCsvPath.Count + $ReferenceRssPath.Count + $UrgmsgFeed.Count) -gt 0
$exactTable = $UrgmsgPublicTable -or $UrgmsgPublicTablePath.Count -gt 0
if ($UrgmsgPublicTableOwnerAuthorized -and -not $UrgmsgPublicTable) { throw 'Owner authorization applies only to the live URGMSG public table.' }
if ($UrgmsgPublicTable -and $UrgmsgPublicTablePath.Count) { throw 'Choose the live public table or saved table files, not both.' }
if ($exactTable -and ($crossMatch -or $RefreshMinutes -or $MinimumObservations -gt 1 -or
    $PSBoundParameters.ContainsKey('MinimumMatchPercent') -or $PSBoundParameters.ContainsKey('MatchWindowSeconds') -or
    $PSBoundParameters.ContainsKey('MaxFeedDelayMinutes') -or $ReferenceTimeZone)) {
    throw 'Exact public-table matching is a one-shot source; omit RSS, message references, refresh and fuzzy matching options.'
}
if ($HistoryDbPath -and -not ($crossMatch -or $exactTable)) { throw 'A reference source is required when reading the PDW database.' }
if ($RefreshMinutes -and -not $crossMatch) { throw 'Choose a reference source for automatic refresh.' }
if (-not $PSBoundParameters.ContainsKey('MinimumObservations')) { $MinimumObservations = if ($crossMatch -or $exactTable) { 1 } else { 2 } }
if ($ReferenceTimeZone) { [void][TimeZoneInfo]::FindSystemTimeZoneById($ReferenceTimeZone) }
$destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputPath)
if ([IO.Path]::GetExtension($destination) -ne '.csv' -or -not [IO.Directory]::Exists([IO.Path]::GetDirectoryName($destination))) {
    throw 'Choose a .csv output in an existing private directory.'
}
$inputs = @($MessagesCsvPath) + @($ReferenceCsvPath) + @($ReferenceRssPath) + @($UrgmsgPublicTablePath) + @($HistoryDbPath)
foreach ($inputPath in $inputs) {
    if ($inputPath -and (Get-PdwInputPath $inputPath) -eq $destination) { throw 'Output must not be an input file.' }
}
$columns = 'protocol,address,display_name,agency,color,notes,enabled,filter_type,match_text,filter_label,reject,match_exact,show_label,command_enabled,monitor_only,email_enabled,separate_file_enabled,separate_file_1,separate_file_2,separate_file_3,wave_number,label_color,hit_counter,last_hit_date,last_hit_time,filter_enabled,output_routing_configured,output_routes,agency_label_position'
function Assert-PdwCandidateFormat {
    $reader = [IO.File]::OpenText($destination)
    try {
        if ($reader.ReadLine() -cne $columns) { throw 'Not a candidate-format CSV; refusing to replace the existing file.' }
    } finally { $reader.Dispose() }
}

if ([IO.File]::Exists($destination)) {
    if (-not $ReplaceOutput) { throw 'Output already exists. Choose a new path or explicitly use -ReplaceOutput.' }
    Assert-PdwCandidateFormat
}

function Replace-PdwCandidates([string]$TempPath) {
    for ($attempt = 0; ; $attempt++) {
        try {
            Assert-PdwCandidateFormat
            [IO.File]::Replace($TempPath,$destination,[NullString]::Value)
            return
        } catch [IO.IOException] {
            $code = $_.Exception.GetBaseException().HResult -band 65535
            if ($attempt -ge 4 -or $code -notin 32,33,1175 -or
                ![IO.File]::Exists($TempPath) -or ![IO.File]::Exists($destination)) { throw }
            Start-Sleep -Milliseconds (50 * ($attempt + 1))
        }
    }
}

function Join-PdwMessages {
    $history = [Collections.Generic.List[object]]::new()
    $references = [Collections.Generic.List[object]]::new()
    foreach ($path in $ReferenceCsvPath) {
        Read-PdwObservationCsv (Get-PdwInputPath $path) $true | ForEach-Object { Add-PdwReference $_ }
    }
    foreach ($path in $ReferenceRssPath) {
        Read-PdwReferenceRss -Path (Get-PdwInputPath $path) | ForEach-Object { Add-PdwReference $_ }
    }
    foreach ($feed in ($UrgmsgFeed | Sort-Object -Unique)) {
        Read-PdwReferenceRss -UrgmsgFeed $feed | ForEach-Object { Add-PdwReference $_ }
    }
    if ($counts.ReferenceRows -gt 0 -and -not $references.Count) {
        throw 'No usable reference rows. Check full timestamps, timezone, filter names and messages.'
    }
    if ($references.Count) {
        $fromUtc = [DateTimeOffset]::MaxValue
        $toUtc = [DateTimeOffset]::MinValue
        foreach ($reference in $references) {
            $window = if ($reference.Details.Valid -and $reference.Details.Minute -ge 0) {
                [Math]::Max($MatchWindowSeconds, 60 * $MaxFeedDelayMinutes)
            } else { $MatchWindowSeconds }
            $start = $reference.ReceivedUtc.AddSeconds(-$window)
            $end = $reference.ReceivedUtc.AddSeconds($window)
            if ($start -lt $fromUtc) { $fromUtc = $start }
            if ($end -gt $toUtc) { $toUtc = $end }
        }
    }
    foreach ($path in $MessagesCsvPath) {
        Read-PdwObservationCsv (Get-PdwInputPath $path) $false | ForEach-Object { Add-PdwLocal $_ }
    }
    if ($HistoryDbPath -and $references.Count) {
        Read-PdwFilterHistory -Path (Get-PdwInputPath $HistoryDbPath) -FromUtc $fromUtc -ToUtc $toUtc |
            ForEach-Object { Add-PdwLocal $_ }
    }
    if ($references.Count -and $history.Count) {
        Find-PdwReferenceMatches -LocalEvents $history.ToArray() -ReferenceEvents $references.ToArray() -MatchWindowSeconds $MatchWindowSeconds -MaxFeedDelayMinutes $MaxFeedDelayMinutes -MinimumMatchPercent $MinimumMatchPercent |
            ForEach-Object {
                Add-PdwEvidence $_
                $counts.MatchedObservations++
                if ($_.EmbeddedClock) { $counts.EmbeddedClockMatches++ }
                if ($_.IncMatched) { $counts.IncMatches++ }
                if ($_.D0Matched) { $counts.D0Matches++ }
            }
    }
}

function Update-PdwCandidates([bool]$MayReplace) {
    $counts = [ordered]@{ HistoryRows=0; ReferenceRows=0; InvalidHistory=0; InvalidReference=0; MatchedObservations=0;
        EmbeddedClockMatches=0; IncMatches=0; D0Matches=0; WithheldGroups=0; Candidates=0 }
    if ($exactTable) {
        $counts.NoLocalCapcode = 0
        $counts.AmbiguousProtocolRows = 0
        Join-PdwPublicTable
    } else { Join-PdwMessages }
    $tempPath = Join-Path ([IO.Path]::GetDirectoryName($destination)) ([Guid]::NewGuid().ToString('N') + '.tmp')
    try {
        $writer = [IO.StreamWriter]::new($tempPath,$false,[Text.UTF8Encoding]::new($false))
        try {
            $writer.WriteLine($columns)
            foreach ($key in ($groups.Keys | Sort-Object)) {
                $group = $groups[$key]
                if ($group.Conflict -or -not $group.Name -or $group.Keys.Count -lt $MinimumObservations) { $counts.WithheldGroups++; continue }
                $row = @($group.Protocol,$group.Address,$group.Name,$group.Agency,0,'',1,0,'',$group.Name,0,0,1,0,0,0,0,'','','',0,0,0,'','',1,1,0,0)
                $writer.WriteLine((($row | ForEach-Object { '"' + ([string]$_).Replace('"','""') + '"' }) -join ','))
                $counts.Candidates++
            }
        } finally { $writer.Dispose() }
        if ($MayReplace -and [IO.File]::Exists($destination)) {
            Replace-PdwCandidates $tempPath
        } else { [IO.File]::Move($tempPath,$destination) }
    } finally {
        if ([IO.File]::Exists($tempPath)) { [IO.File]::Delete($tempPath) }
    }
    [pscustomobject]$counts
}

if ($exactTable) { . (Join-Path $PSScriptRoot 'read-urgmsg-public-table.ps1') }
if ($UrgmsgPublicTable) { . (Join-Path $PSScriptRoot 'read-urgmsg-public-feed.ps1') }
if ($HistoryDbPath) { . (Join-Path $PSScriptRoot 'read-filter-history.ps1') }
$sha = [Security.Cryptography.SHA256]::Create()
$groups = @{}
try {
    Update-PdwCandidates $ReplaceOutput.IsPresent
    while ($RefreshMinutes) {
        Start-Sleep -Seconds ($RefreshMinutes * 60)
        Update-PdwCandidates $true
    }
} finally { $sha.Dispose() }
