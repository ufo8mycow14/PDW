Set-StrictMode -Version Latest

function Get-PdwRssElementsByName {
	param(
		[Parameter(Mandatory = $true)]
		[System.Xml.XmlNode]$Parent,
		[Parameter(Mandatory = $true)]
		[string]$Name
	)

	$result = New-Object 'System.Collections.Generic.List[System.Xml.XmlElement]'
	foreach ($child in $Parent.ChildNodes) {
		if ($child.NodeType -eq [System.Xml.XmlNodeType]::Element -and
			$child.LocalName -ceq $Name) {
			[void]$result.Add([System.Xml.XmlElement]$child)
		}
	}
	return $result.ToArray()
}

function ConvertFrom-PdwRssMarkup {
	param(
		[AllowEmptyString()]
		[string]$Value,
		[ValidateRange(1, 8192)]
		[int]$MaximumLength = 8192
	)

	if ([string]::IsNullOrWhiteSpace($Value)) { return '' }
	$options = [System.Text.RegularExpressions.RegexOptions]::Singleline
	$timeout = [TimeSpan]::FromMilliseconds(250)
	$text = [System.Text.RegularExpressions.Regex]::Replace(
		$Value, '<!\[CDATA\[(.*?)\]\]>', '$1', $options, $timeout)
	$text = [System.Net.WebUtility]::HtmlDecode($text)
	$text = [System.Text.RegularExpressions.Regex]::Replace(
		$text, '(?i)<(script|style)\b[^>]*>.*?</\1\s*>', ' ', $options, $timeout)
	$text = [System.Text.RegularExpressions.Regex]::Replace($text, '<!--.*?-->', ' ', $options, $timeout)
	$text = [System.Text.RegularExpressions.Regex]::Replace($text, '<[^>]*>', ' ', $options, $timeout)
	$text = [System.Text.RegularExpressions.Regex]::Replace($text, '\s+', ' ', [System.Text.RegularExpressions.RegexOptions]::None, $timeout).Trim()
	if ($text.Length -gt $MaximumLength) { return '' }
	return $text
}

function Read-PdwReferenceRss {
	[CmdletBinding(DefaultParameterSetName = 'Local')]
	param(
		[Parameter(Mandatory = $true, ParameterSetName = 'Local')]
		[ValidateNotNullOrEmpty()]
		[string]$Path,

		[Parameter(Mandatory = $true, ParameterSetName = 'Urgmsg')]
		[ValidateSet('CfsMfs', 'Bomber', 'Ses')]
		[string]$UrgmsgFeed
	)
	if ($PSCmdlet.ParameterSetName -eq 'Urgmsg') {
		throw 'Live URGMSG retrieval is disabled because the site disallows automated crawling. Use the authorised public-table workflow, or provide an authorised local RSS export with -Path.'
	}

	$maximumBytes = 1048576
	$stream = $null
	$reader = $null
	$document = New-Object System.Xml.XmlDocument
	$document.XmlResolver = $null
	$document.PreserveWhitespace = $false
	try {
		$file = [System.IO.FileInfo]::new([System.IO.Path]::GetFullPath($Path))
		if (-not $file.Exists) { throw 'The selected local RSS file does not exist.' }
		if ($file.Length -gt $maximumBytes) { throw 'The local RSS file exceeds the allowed size.' }
		$stream = [System.IO.File]::OpenRead($file.FullName)
	} catch {
		if ($_.Exception.Message -like 'The selected local RSS file*' -or
			$_.Exception.Message -like 'The local RSS file*') { throw }
		throw 'The selected local RSS file could not be read.'
	}

	try {
		$settings = New-Object System.Xml.XmlReaderSettings
		$settings.DtdProcessing = [System.Xml.DtdProcessing]::Prohibit
		$settings.XmlResolver = $null
		$settings.MaxCharactersInDocument = $maximumBytes
		$settings.MaxCharactersFromEntities = 0
		$settings.CloseInput = $false
		$reader = [System.Xml.XmlReader]::Create($stream, $settings)
		$document.Load($reader)
	} catch {
		throw 'The RSS document is malformed or contains a prohibited declaration.'
	} finally {
		if ($null -ne $reader) { $reader.Dispose() }
		if ($null -ne $stream) { $stream.Dispose() }
	}

	$root = $document.DocumentElement
	if ($null -eq $root -or $root.LocalName -cne 'rss') {
		throw 'The selected document is not an RSS 2.0 document.'
	}
	$channels = @(Get-PdwRssElementsByName -Parent $root -Name 'channel')
	if ($channels.Count -ne 1) { throw 'The RSS document must contain exactly one channel.' }
	$items = @(Get-PdwRssElementsByName -Parent $channels[0] -Name 'item')
	if ($items.Count -gt 500) { throw 'The RSS document exceeds the allowed item count.' }

	$results = New-Object 'System.Collections.Generic.List[object]'
	$culture = [System.Globalization.CultureInfo]::InvariantCulture
	foreach ($item in $items) {
		$titles = @(Get-PdwRssElementsByName -Parent $item -Name 'title')
		$descriptions = @(Get-PdwRssElementsByName -Parent $item -Name 'description')
		$dates = @(Get-PdwRssElementsByName -Parent $item -Name 'pubDate')
		if ($titles.Count -ne 1 -or $descriptions.Count -ne 1 -or $dates.Count -ne 1) { continue }
		$name = ConvertFrom-PdwRssMarkup -Value $titles[0].InnerXml -MaximumLength 256
		$message = ConvertFrom-PdwRssMarkup -Value $descriptions[0].InnerXml
		$dateText = $dates[0].InnerText.Trim()
		if ([string]::IsNullOrWhiteSpace($name) -or [string]::IsNullOrWhiteSpace($message) -or
			$dateText -notmatch '(?i)^(?:(?:Mon|Tue|Wed|Thu|Fri|Sat|Sun),\s*)?\d{1,2}\s+[A-Z]{3}\s+\d{4}\s+\d{2}:\d{2}:\d{2}(?:\.\d+)?\s*(?:Z|GMT|UTC|[+-]\d{4}|[+-]\d{2}:\d{2})$') { continue }
		$received = $null
		if (Get-Command -Name ConvertTo-PdwFeedUtc -ErrorAction SilentlyContinue) {
			$received = ConvertTo-PdwFeedUtc -Value $dateText
		} else {
			$normalizedDate = $dateText -replace '(?i)([+-])(\d{2})(\d{2})\s*$', '$1$2:$3'
			$normalizedDate = $normalizedDate -replace '(?i)\s+(?:GMT|UTC)\s*$', '+00:00'
			if ($normalizedDate -match '(?i)Z\s*$') {
				$normalizedDate = $normalizedDate -replace '(?i)Z\s*$', '+00:00'
			}
			$dateFormats = [string[]]@(
				'ddd, dd MMM yyyy HH:mm:ss zzz', 'ddd, d MMM yyyy HH:mm:ss zzz',
				'dd MMM yyyy HH:mm:ss zzz', 'd MMM yyyy HH:mm:ss zzz',
				'ddd, dd MMM yyyy HH:mm:ss.FFFFFFF zzz', 'ddd, d MMM yyyy HH:mm:ss.FFFFFFF zzz',
				'dd MMM yyyy HH:mm:ss.FFFFFFF zzz', 'd MMM yyyy HH:mm:ss.FFFFFFF zzz')
			$parsedDate = [System.DateTimeOffset]::MinValue
			if ([System.DateTimeOffset]::TryParseExact($normalizedDate, $dateFormats, $culture,
				[System.Globalization.DateTimeStyles]::AllowWhiteSpaces, [ref]$parsedDate)) {
				$received = $parsedDate.ToUniversalTime()
			}
		}
		if ($null -eq $received) { continue }
		[void]$results.Add([pscustomobject]@{
			Received = $received.ToUniversalTime().ToString('o', $culture)
			Name = $name
			Agency = ''
			Message = $message
		})
	}
	return $results.ToArray()
}
