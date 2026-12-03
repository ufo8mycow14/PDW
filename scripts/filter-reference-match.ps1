Set-StrictMode -Version Latest

function ConvertTo-PdwFeedUtc {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory = $true, ValueFromPipeline = $true)]
		[AllowEmptyString()]
		[string]$Value,
		[switch]$IsPdwUtc,
		[string]$SourceTimeZone = ''
	)
	process {
		if ([string]::IsNullOrWhiteSpace($Value)) { return $null }
		$culture = [System.Globalization.CultureInfo]::InvariantCulture
		$offsetStyles = [System.Globalization.DateTimeStyles]::AllowWhiteSpaces
		$wallStyles = [System.Globalization.DateTimeStyles]::AllowWhiteSpaces -bor
			[System.Globalization.DateTimeStyles]::NoCurrentDateDefault
		$parsedOffset = [System.DateTimeOffset]::MinValue
		$dateTimeFormats = [string[]]@(
			'yyyy-MM-dd HH:mm:ss', 'yyyy-MM-dd HH:mm:ss.FFFFFFF',
			'yyyy-MM-ddTHH:mm:ss', 'yyyy-MM-ddTHH:mm:ss.FFFFFFF',
			'yyyy-MM-dd HH:mm:ssK', 'yyyy-MM-dd HH:mm:ss.FFFFFFFK',
			'yyyy-MM-ddTHH:mm:ssK', 'yyyy-MM-ddTHH:mm:ss.FFFFFFFK',
			'yyyy-MM-dd HH:mm:ss zzz', 'yyyy-MM-dd HH:mm:ss.FFFFFFF zzz',
			'yyyy-MM-ddTHH:mm:sszzz', 'yyyy-MM-ddTHH:mm:ss.FFFFFFFzzz',
			'ddd, dd MMM yyyy HH:mm:ss zzz', 'ddd, d MMM yyyy HH:mm:ss zzz',
			'ddd, dd MMM yyyy HH:mm:ss zz', 'ddd, d MMM yyyy HH:mm:ss zz'
		)
		$normalizedValue = $Value.Trim()
		if ($normalizedValue -match '(?i)([+-])(\d{2})(\d{2})\s*$') {
			$normalizedValue = [System.Text.RegularExpressions.Regex]::Replace(
				$normalizedValue, '(?i)([+-])(\d{2})(\d{2})\s*$', '$1$2:$3')
		} elseif ($normalizedValue -match '(?i)\s+(?:GMT|UTC)\s*$') {
			$normalizedValue = [System.Text.RegularExpressions.Regex]::Replace(
				$normalizedValue, '(?i)\s+(?:GMT|UTC)\s*$', '+00:00')
		}
		$hasExplicitZone = $normalizedValue -match '(?i)(?:Z|[+-]\d{2}:\d{2})\s*$'
		if ($hasExplicitZone -or $IsPdwUtc) {
			if ($IsPdwUtc -and -not $hasExplicitZone) { $normalizedValue += 'Z' }
			if ([System.DateTimeOffset]::TryParseExact($normalizedValue, $dateTimeFormats,
				$culture, $offsetStyles, [ref]$parsedOffset)) {
				return $parsedOffset.ToUniversalTime()
			}
			return $null
		}
		if ([string]::IsNullOrWhiteSpace($SourceTimeZone)) { return $null }
		$wallTimeFormats = [string[]]@(
			'yyyy-MM-dd HH:mm:ss', 'yyyy-MM-dd HH:mm:ss.FFFFFFF',
			'yyyy-MM-ddTHH:mm:ss', 'yyyy-MM-ddTHH:mm:ss.FFFFFFF',
			'ddd, dd MMM yyyy HH:mm:ss', 'ddd, d MMM yyyy HH:mm:ss'
		)
		$parsedWallTime = [System.DateTime]::MinValue
		if (-not [System.DateTime]::TryParseExact($normalizedValue, $wallTimeFormats,
			$culture, $wallStyles, [ref]$parsedWallTime)) { return $null }
		try { $zone = [System.TimeZoneInfo]::FindSystemTimeZoneById($SourceTimeZone) }
		catch { return $null }
		$parsedWallTime = [System.DateTime]::SpecifyKind($parsedWallTime, [System.DateTimeKind]::Unspecified)
		if ($zone.IsInvalidTime($parsedWallTime) -or $zone.IsAmbiguousTime($parsedWallTime)) { return $null }
		try {
			$utcTime = [System.TimeZoneInfo]::ConvertTimeToUtc($parsedWallTime, $zone)
			return [System.DateTimeOffset]::new($utcTime)
		} catch { return $null }
	}
}

function ConvertTo-PdwNormalizedText {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory = $true, ValueFromPipeline = $true)]
		[AllowEmptyString()]
		[string]$Message
	)
	process {
		if ($null -eq $Message) { return '' }
		return [System.Text.RegularExpressions.Regex]::Replace($Message, '\s+', ' ').Trim().ToUpperInvariant()
	}
}

function ConvertFrom-PdwDispatchTimeToken {
	param([string]$Value)
	$invalid = [pscustomobject]@{ Valid = $false; Minute = -1; Second = -1 }
	$parts = $Value.Split(':')
	if ($parts.Count -lt 2 -or $parts.Count -gt 3 -or
		$parts[0] -notmatch '^[0-9]{1,2}$' -or $parts[1] -notmatch '^[0-9]{2}$' -or
		($parts.Count -eq 3 -and $parts[2] -notmatch '^[0-9]{2}$')) { return $invalid }
	$hour = 0; $minute = 0; $second = -1
	$culture = [Globalization.CultureInfo]::InvariantCulture
	$styles = [Globalization.NumberStyles]::None
	if (-not [int]::TryParse($parts[0], $styles, $culture, [ref]$hour) -or
		-not [int]::TryParse($parts[1], $styles, $culture, [ref]$minute) -or
		($parts.Count -eq 3 -and -not [int]::TryParse($parts[2], $styles, $culture, [ref]$second)) -or
		$hour -gt 23 -or $minute -gt 59 -or $second -gt 59) { return $invalid }
	return [pscustomobject]@{ Valid = $true; Minute = ($hour * 60 + $minute); Second = $second }
}

function Get-PdwDispatchDetails {
	[CmdletBinding()]
	param([AllowEmptyString()][string]$Message)
	$invalid = [pscustomobject]@{ Valid = $false; Inc = ''; D0 = ''; Minute = -1; Second = -1; Date = '' }
	if ([string]::IsNullOrWhiteSpace($Message)) { return $invalid }
	$Message = $Message.ToUpperInvariant()
	$incValues = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
	$d0Values = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
	$incPattern = '\b(?:INC|INCIDENT)\s*(?:NUMBER\s*)?[:#]?\s*([A-Z]?[0-9]{3,})\b'
	$incMatches = [System.Text.RegularExpressions.Regex]::Matches($Message, $incPattern)
	foreach ($match in $incMatches) { [void]$incValues.Add(('INC' + $match.Groups[1].Value.ToUpperInvariant())) }
	$d0ScanCharacters = $Message.ToCharArray()
	foreach ($incMatch in $incMatches) {
		for ($index = $incMatch.Index; $index -lt ($incMatch.Index + $incMatch.Length); $index++) {
			$d0ScanCharacters[$index] = ' '
		}
	}
	$d0ScanMessage = -join $d0ScanCharacters
	foreach ($match in [System.Text.RegularExpressions.Regex]::Matches($d0ScanMessage, '\b(D0[0-9]{3,})\b')) {
		[void]$d0Values.Add($match.Groups[1].Value)
	}
	$d0NumberPattern = '\bD0\s+NUMBER\s*[:#]?\s*([0-9]+)\b|\bD0\s*[:#]\s*([0-9]+)\b'
	foreach ($match in [System.Text.RegularExpressions.Regex]::Matches($d0ScanMessage, $d0NumberPattern)) {
		$number = if ($match.Groups[1].Success) { $match.Groups[1].Value } else { $match.Groups[2].Value }
		[void]$d0Values.Add(('D0' + $number))
	}
	if ($incValues.Count -gt 1 -or $d0Values.Count -gt 1) { return $invalid }
	$timeValues = New-Object 'System.Collections.Generic.List[object]'
	foreach ($match in [System.Text.RegularExpressions.Regex]::Matches($Message,
		'\b(?:DISP|DISPATCHED|DISPATCH\s+TIME)\s*:\s*([^\s,;]+)')) {
		$token = $match.Groups[1].Value.TrimEnd([char[]]@('.', ')', ']'))
		$parsedTime = ConvertFrom-PdwDispatchTimeToken $token
		if (-not $parsedTime.Valid) { return $invalid }
		$timeValues.Add([pscustomobject]@{ Minute = $parsedTime.Minute; Second = $parsedTime.Second; Date = '' })
	}
	$datedTimePattern = '\b([0-9]{1,2})/([0-9]{1,2})/([0-9]{1,4})\s+(?:(?:DISP|DISPATCHED|DISPATCH\s+TIME)\s*:\s*)?([^\s,;]+)'
	foreach ($match in [System.Text.RegularExpressions.Regex]::Matches($Message, $datedTimePattern)) {
		if ($match.Groups[4].Value -notmatch '^[0-9]{1,2}:') { continue }
		$yearText = $match.Groups[3].Value
		if ($yearText.Length -ne 2 -and $yearText.Length -ne 4) { return $invalid }
		$day = 0; $month = 0; $year = 0
		$culture = [Globalization.CultureInfo]::InvariantCulture
		$styles = [Globalization.NumberStyles]::None
		if (-not [int]::TryParse($match.Groups[1].Value, $styles, $culture, [ref]$day) -or
			-not [int]::TryParse($match.Groups[2].Value, $styles, $culture, [ref]$month) -or
			-not [int]::TryParse($yearText, $styles, $culture, [ref]$year)) { return $invalid }
		if ($yearText.Length -eq 2) { $year += 2000 }
		try { $dateValue = [datetime]::new($year, $month, $day) }
		catch { return $invalid }
		$parsedTime = ConvertFrom-PdwDispatchTimeToken $match.Groups[4].Value.TrimEnd([char[]]@('.', ')', ']'))
		if (-not $parsedTime.Valid) { return $invalid }
		$timeValues.Add([pscustomobject]@{
			Minute = $parsedTime.Minute; Second = $parsedTime.Second
			Date = $dateValue.ToString('yyyy-MM-dd', [Globalization.CultureInfo]::InvariantCulture)
		})
	}
	$minute = -1; $second = -1; $date = ''
	$minuteSet = New-Object 'System.Collections.Generic.HashSet[int]'
	$secondSet = New-Object 'System.Collections.Generic.HashSet[int]'
	$dateSet = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::Ordinal)
	foreach ($timeValue in $timeValues) {
		[void]$minuteSet.Add([int]$timeValue.Minute)
		if ($timeValue.Second -ge 0) { [void]$secondSet.Add([int]$timeValue.Second) }
		if ($timeValue.Date) { [void]$dateSet.Add([string]$timeValue.Date) }
	}
	if ($minuteSet.Count -gt 1 -or $secondSet.Count -gt 1 -or $dateSet.Count -gt 1) { return $invalid }
	if ($minuteSet.Count -eq 1) { $minute = @($minuteSet)[0] }
	if ($secondSet.Count -eq 1) { $second = @($secondSet)[0] }
	if ($dateSet.Count -eq 1) { $date = @($dateSet)[0] }
	return [pscustomobject]@{
		Valid = $true
		Inc = if ($incValues.Count -eq 1) { @($incValues)[0] } else { '' }
		D0 = if ($d0Values.Count -eq 1) { @($d0Values)[0] } else { '' }
		Minute = $minute; Second = $second; Date = $date
	}
}

function Get-PdwMatcherInstant {
	param([object]$Value)
	if ($Value -is [System.DateTimeOffset]) { return $Value.ToUniversalTime() }
	if ($Value -is [System.DateTime]) {
		if ($Value.Kind -eq [System.DateTimeKind]::Unspecified) { return $null }
		return ([System.DateTimeOffset]$Value).ToUniversalTime()
	}
	return ConvertTo-PdwFeedUtc -Value ([string]$Value)
}

function Get-PdwMatcherIdentity {
	param([object]$Event)
	return ([string]$Event.Protocol).Trim().ToUpperInvariant() + [char]0 + ([string]$Event.Capcode).Trim()
}

if (-not ('Pdw.Reference.MatchDistanceV1' -as [type])) {
	Add-Type -TypeDefinition @'
using System;

namespace Pdw.Reference
{
	public static class MatchDistanceV1
	{
		public static int Banded(string left, string right, int maximumDistance)
		{
			if (String.Equals(left, right, StringComparison.Ordinal)) return 0;
			if (Math.Abs(left.Length - right.Length) > maximumDistance) return maximumDistance + 1;
			if (left.Length > right.Length)
			{
				string temporary = left;
				left = right;
				right = temporary;
			}
			int leftLength = left.Length;
			int rightLength = right.Length;
			int infinity = maximumDistance + leftLength + rightLength + 1;
			int[] previous = new int[rightLength + 1];
			int[] current = new int[rightLength + 1];
			for (int column = 0; column <= rightLength; column++) previous[column] = infinity;
			for (int column = 0; column <= Math.Min(rightLength, maximumDistance); column++) previous[column] = column;
			for (int row = 1; row <= leftLength; row++)
			{
				int firstColumn = Math.Max(1, row - maximumDistance);
				int lastColumn = Math.Min(rightLength, row + maximumDistance);
				current[firstColumn - 1] = infinity;
				if (lastColumn < rightLength) current[lastColumn + 1] = infinity;
				if (row <= maximumDistance) current[0] = row;
				int rowMinimum = infinity;
				for (int column = firstColumn; column <= lastColumn; column++)
				{
					int substitution = previous[column - 1] + (left[row - 1] == right[column - 1] ? 0 : 1);
					int value = Math.Min(substitution, Math.Min(previous[column] + 1, current[column - 1] + 1));
					current[column] = value;
					if (value < rowMinimum) rowMinimum = value;
				}
				if (rowMinimum > maximumDistance) return maximumDistance + 1;
				int[] temporaryRow = previous;
				previous = current;
				current = temporaryRow;
			}
			return previous[rightLength];
		}
	}
}
'@ -Language CSharp -ErrorAction Stop
}

function Get-PdwBandedDistance {
	param([string]$Left, [string]$Right, [int]$MaximumDistance)
	return [Pdw.Reference.MatchDistanceV1]::Banded($Left, $Right, $MaximumDistance)
}

function Find-PdwReferenceMatches {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory = $true)]
		[object[]]$LocalEvents,
		[Parameter(Mandatory = $true)]
		[object[]]$ReferenceEvents,
		[ValidateRange(0, 86400)]
		[int]$MatchWindowSeconds = 60,
		[ValidateRange(0, 120)]
		[int]$MaxFeedDelayMinutes = 30,
		[ValidateRange(1, 100)]
		[int]$MinimumMatchPercent = 80
	)
	$bucketSeconds = 60L
	$dispatchWindow = [Math]::Max($MatchWindowSeconds, 60 * $MaxFeedDelayMinutes)
	$localIndex = @{}
	$genericTextIdentities = @{}
	foreach ($localEvent in $LocalEvents) {
		$instant = Get-PdwMatcherInstant $localEvent.ReceivedUtc
		if ($null -eq $instant -or [string]::IsNullOrEmpty([string]$localEvent.Protocol) -or
			[string]::IsNullOrEmpty([string]$localEvent.Capcode) -or [string]::IsNullOrEmpty([string]$localEvent.Message)) { continue }
		$message = [string]$localEvent.Message
		if ([string]::IsNullOrEmpty($message)) { continue }
		$details = Get-PdwDispatchDetails $message
		if (-not $details.Valid) { continue }
		$bucket = [long][Math]::Floor($instant.ToUnixTimeSeconds() / $bucketSeconds)
		if (-not $localIndex.ContainsKey($bucket)) { $localIndex[$bucket] = New-Object 'System.Collections.Generic.List[object]' }
		$localIndex[$bucket].Add([pscustomobject]@{
			Instant = $instant; Protocol = ([string]$localEvent.Protocol).Trim(); Capcode = ([string]$localEvent.Capcode).Trim();
			Message = $message; MessageKey = Get-PdwTextKey -Message $message; Details = $details
		})
		if ($message.Length -le 8) {
			if (-not $genericTextIdentities.ContainsKey($message)) { $genericTextIdentities[$message] = New-Object 'System.Collections.Generic.HashSet[string]' }
			[void]$genericTextIdentities[$message].Add((Get-PdwMatcherIdentity $localEvent))
		}
	}
	$maximumMessageLength = 4096
	$matchIndex = @{}
	foreach ($referenceEvent in $ReferenceEvents) {
		$referenceInstant = Get-PdwMatcherInstant $referenceEvent.ReceivedUtc
		if ($null -eq $referenceInstant) { continue }
		$referenceMessage = [string]$referenceEvent.Message
		if ([string]::IsNullOrEmpty($referenceMessage) -or $referenceMessage.Length -gt $maximumMessageLength) { continue }
		$referenceDetails = if ($referenceEvent.PSObject.Properties['Details']) {
			$referenceEvent.Details
		} else { Get-PdwDispatchDetails $referenceMessage }
		$bodyAnchor = $referenceEvent.PSObject.Properties['BodyAnchor'] -and $referenceEvent.BodyAnchor
		if (-not $referenceDetails.Valid) { continue }
		$window = if ($referenceDetails.Minute -ge 0) { $dispatchWindow } else { $MatchWindowSeconds }
		$firstBucket = [long][Math]::Floor(($referenceInstant.ToUnixTimeSeconds() - $window) / $bucketSeconds)
		$lastBucket = [long][Math]::Floor(($referenceInstant.ToUnixTimeSeconds() + $window) / $bucketSeconds)
		$bestByIdentity = @{}
		for ($bucket = $firstBucket; $bucket -le $lastBucket; $bucket++) {
			if (-not $localIndex.ContainsKey($bucket)) { continue }
			foreach ($candidate in $localIndex[$bucket]) {
				$delta = [Math]::Abs(($candidate.Instant - $referenceInstant).TotalSeconds)
				if ($delta -gt $window -or $candidate.Message.Length -gt $maximumMessageLength) { continue }
				$details = $candidate.Details
				if ($details.Inc -cne $referenceDetails.Inc -or $details.D0 -cne $referenceDetails.D0) { continue }
				$sharedClock = ($details.Minute -ge 0 -and $referenceDetails.Minute -ge 0)
				if ($sharedClock) {
					if ($details.Minute -ne $referenceDetails.Minute -or
						($details.Second -ge 0 -and $referenceDetails.Second -ge 0 -and $details.Second -ne $referenceDetails.Second) -or
						($details.Date -and $referenceDetails.Date -and $details.Date -cne $referenceDetails.Date)) { continue }
				} elseif ($bodyAnchor -or $delta -gt $MatchWindowSeconds) { continue }
				$maximumLength = [Math]::Max($candidate.Message.Length, $referenceMessage.Length)
				if ($maximumLength -eq 0) { continue }
				$maximumDistance = [int][Math]::Floor($maximumLength * (100 - $MinimumMatchPercent) / 100.0)
				$distance = Get-PdwBandedDistance -Left $candidate.Message -Right $referenceMessage -MaximumDistance $maximumDistance
				if ($distance -gt $maximumDistance) { continue }
				$identity = (Get-PdwMatcherIdentity $candidate)
				$messageKey = $candidate.MessageKey
				if (-not $bestByIdentity.ContainsKey($identity) -or $distance -lt $bestByIdentity[$identity].Distance -or
					($distance -eq $bestByIdentity[$identity].Distance -and $delta -lt $bestByIdentity[$identity].Delta)) {
					$bestByIdentity[$identity] = [pscustomobject]@{
						Candidate = $candidate; Distance = $distance; Delta = $delta
						MessageKey = $messageKey; Ambiguous = $false; SharedClock = $sharedClock
					}
				} elseif ($distance -eq $bestByIdentity[$identity].Distance -and
					$delta -eq $bestByIdentity[$identity].Delta -and $messageKey -ne $bestByIdentity[$identity].MessageKey) {
					$bestByIdentity[$identity].Ambiguous = $true
				}
			}
		}
		if ($bestByIdentity.Count -ne 1) { continue }
		$best = @($bestByIdentity.Values)[0]
		if ($best.Ambiguous) { continue }
		if ($referenceMessage.Length -le 8 -and $genericTextIdentities.ContainsKey($referenceMessage) -and
			$genericTextIdentities[$referenceMessage].Count -gt 1) { continue }
		$candidate = $best.Candidate
		if ($null -ne $referenceEvent.PSObject.Properties['AddressHint'] -and
			-not [string]::IsNullOrEmpty([string]$referenceEvent.AddressHint) -and
			[string]$referenceEvent.AddressHint -ne $candidate.Capcode) { continue }
		$messageKey = $best.MessageKey
		$key = $messageKey + [char]0 + (Get-PdwMatcherIdentity $candidate) + [char]0 +
			([string]$referenceEvent.Name).Trim().ToUpperInvariant() + [char]0 +
			([string]$referenceEvent.Agency).Trim().ToUpperInvariant()
		if (-not $matchIndex.ContainsKey($key)) {
			$matchIndex[$key] = [pscustomobject]@{
				Protocol = $candidate.Protocol
				Capcode = $candidate.Capcode
				Name = ([string]$referenceEvent.Name).Trim()
				Agency = ([string]$referenceEvent.Agency).Trim()
				MessageKey = $messageKey
				EmbeddedClock = $best.SharedClock
				IncMatched = [bool]$referenceDetails.Inc
				D0Matched = [bool]$referenceDetails.D0
			}
		} elseif ($best.SharedClock) { $matchIndex[$key].EmbeddedClock = $true }
	}
	foreach ($key in @($matchIndex.Keys | Sort-Object)) { Write-Output $matchIndex[$key] }
}
