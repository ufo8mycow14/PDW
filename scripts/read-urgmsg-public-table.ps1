Set-StrictMode -Version Latest

function Get-PdwUrgmsgPlainText {
	param(
		[AllowEmptyString()]
		[string]$Markup,
		[ValidateRange(1, 4096)]
		[int]$MaximumLength = 4096
	)

	if ([string]::IsNullOrWhiteSpace($Markup)) { return '' }
	$timeout = [TimeSpan]::FromMilliseconds(250)
	$options = [System.Text.RegularExpressions.RegexOptions]::Singleline
	$text = [System.Text.RegularExpressions.Regex]::Replace($Markup,
		'<!\[CDATA\[(.*?)\]\]>', '$1', $options, $timeout)
	$text = [System.Net.WebUtility]::HtmlDecode($text)
	$text = [System.Text.RegularExpressions.Regex]::Replace($text,
		'(?i)<(script|style)\b[^>]*>.*?</\1\s*>', ' ', $options, $timeout)
	$text = [System.Text.RegularExpressions.Regex]::Replace($text, '<!--.*?-->', ' ', $options, $timeout)
	$text = [System.Text.RegularExpressions.Regex]::Replace($text, '<[^>]*>', ' ', $options, $timeout)
	$text = [System.Text.RegularExpressions.Regex]::Replace($text, '\s+', ' ',
		[System.Text.RegularExpressions.RegexOptions]::None, $timeout).Trim()
	if ($text.Length -gt $MaximumLength) { return '' }
	return $text
}

function Get-PdwUrgmsgHtmlEncoding {
	param([byte[]]$Bytes)
	if ($Bytes.Length -ge 3 -and $Bytes[0] -eq 0xEF -and $Bytes[1] -eq 0xBB -and $Bytes[2] -eq 0xBF) {
		return [System.Text.UTF8Encoding]::new($true, $true)
	}
	if ($Bytes.Length -ge 2 -and (($Bytes[0] -eq 0xFF -and $Bytes[1] -eq 0xFE) -or
		($Bytes[0] -eq 0xFE -and $Bytes[1] -eq 0xFF))) {
		throw 'The local HTML snapshot uses an unsupported encoding.'
	}

	$headLength = [Math]::Min($Bytes.Length, 8192)
	$head = [System.Text.Encoding]::ASCII.GetString($Bytes, 0, $headLength)
	$charset = [System.Text.RegularExpressions.Regex]::Match($head,
		'(?i)<meta\b[^>]*\bcharset\s*=\s*["'']?\s*(?<name>[a-z0-9._-]+)')
	if ($charset.Success) {
		if ($charset.Groups['name'].Value -match '^(?i:utf-8|utf8)$') {
			return [System.Text.UTF8Encoding]::new($false, $true)
		}
		if ($charset.Groups['name'].Value -match '^(?i:windows-1252|cp1252|iso-8859-1|latin1)$') {
			return [System.Text.Encoding]::GetEncoding(1252)
		}
		throw 'The local HTML snapshot declares an unsupported encoding.'
	}
	try { $null = ([System.Text.UTF8Encoding]::new($false, $true)).GetString($Bytes) }
	catch { return [System.Text.Encoding]::GetEncoding(1252) }
	return [System.Text.UTF8Encoding]::new($false, $true)
}

function Get-PdwUrgmsgClassValue {
	param([string]$Attributes)
	$match = [System.Text.RegularExpressions.Regex]::Match($Attributes,
		'(?is)(?:^|\s)class\s*=\s*(?:"(?<value>[^"]*)"|''(?<value>[^'']*)''|(?<value>[^\s>]+))')
	if ($match.Success) { return $match.Groups['value'].Value }
	return ''
}

function Get-PdwUrgmsgTableRows {
	param([string]$Html)
	$timeout = [TimeSpan]::FromMilliseconds(250)
	$options = [System.Text.RegularExpressions.RegexOptions]::IgnoreCase -bor
		[System.Text.RegularExpressions.RegexOptions]::Singleline
	$scriptOpenCount = [System.Text.RegularExpressions.Regex]::Matches($Html, '<script\b', $options, $timeout).Count
	$scriptCloseCount = [System.Text.RegularExpressions.Regex]::Matches($Html, '</script\s*>', $options, $timeout).Count
	if ($scriptOpenCount -ne $scriptCloseCount) { throw 'The local HTML snapshot contains malformed script markup.' }
	$Html = [System.Text.RegularExpressions.Regex]::Replace($Html,
		'<script\b[^>]*>.*?</script\s*>', ' ', $options, $timeout)
	$Html = [System.Text.RegularExpressions.Regex]::Replace($Html,
		'<style\b[^>]*>.*?</style\s*>', ' ', $options, $timeout)
	$Html = [System.Text.RegularExpressions.Regex]::Replace($Html,
		'<!--.*?-->', ' ', $options, $timeout)
	$rows = [System.Text.RegularExpressions.Regex]::Matches($Html,
		'<tr\b[^>]*>(?<row>.*?)</tr\s*>', $options, $timeout)
	if ($rows.Count -eq 0) { throw 'The local HTML snapshot does not contain the expected public message table.' }

	$results = New-Object 'System.Collections.Generic.List[object]'
	foreach ($row in $rows) {
		$columnMap = @{}
		$cells = [System.Text.RegularExpressions.Regex]::Matches($row.Groups['row'].Value,
			'<td\b(?<attributes>[^>]*)>(?<contents>.*?)</td\s*>', $options, $timeout)
		foreach ($cell in $cells) {
			$classValue = Get-PdwUrgmsgClassValue -Attributes $cell.Groups['attributes'].Value
			foreach ($className in @('COL1', 'COL2', 'COL3', 'COL7')) {
				if ($classValue -cmatch ('(?:^|\s)' + $className + '(?:\s|$)')) {
					if ($columnMap.ContainsKey($className)) {
						throw 'The local HTML snapshot contains duplicate message-table columns.'
					}
					$columnMap[$className] = $cell.Groups['contents'].Value
				}
			}
		}
		if ($columnMap.Count -ne 4) { continue }
		$address = Get-PdwUrgmsgPlainText -Markup $columnMap['COL1'] -MaximumLength 18
		$time = Get-PdwUrgmsgPlainText -Markup $columnMap['COL2'] -MaximumLength 64
		$date = Get-PdwUrgmsgPlainText -Markup $columnMap['COL3'] -MaximumLength 64
		if ($address -notmatch '^\d{1,18}$' -or [string]::IsNullOrWhiteSpace($time) -or
			[string]::IsNullOrWhiteSpace($date)) { continue }
		$labelMatches = [System.Text.RegularExpressions.Regex]::Matches($columnMap['COL7'],
			'<span\b(?<attributes>[^>]*)>(?<label>.*?)</span\s*>', $options, $timeout)
		$labels = New-Object 'System.Collections.Generic.List[string]'
		foreach ($label in $labelMatches) {
			$classValue = Get-PdwUrgmsgClassValue -Attributes $label.Groups['attributes'].Value
			if ($classValue -cmatch '(?:^|\s)F(?:\s|$)') {
				$labelValue = Get-PdwUrgmsgPlainText -Markup $label.Groups['label'].Value -MaximumLength 256
				if (-not [string]::IsNullOrWhiteSpace($labelValue)) { [void]$labels.Add($labelValue) }
			}
		}
		if ($labels.Count -ne 1) { continue }
		[void]$results.Add([pscustomobject]@{
			Capcode = $address
			Name = $labels[0]
			Agency = ''
			Protocol = ''
		})
	}
	if ($results.Count -eq 0) { throw 'The local HTML snapshot contains no valid rows in the expected public table format.' }
	return $results.ToArray()
}

function ConvertFrom-PdwUrgmsgPublicTableHtml {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory = $true)]
		[ValidateNotNull()]
		[byte[]]$Bytes
	)
	$maximumBytes = 2097152
	if ($Bytes.Length -eq 0 -or $Bytes.Length -gt $maximumBytes) {
		throw 'The local HTML snapshot is empty or exceeds the allowed size.'
	}
	$encoding = Get-PdwUrgmsgHtmlEncoding -Bytes $Bytes
	try { $html = $encoding.GetString($Bytes) }
	catch { throw 'The local HTML snapshot could not be decoded safely.' }
	return Get-PdwUrgmsgTableRows -Html $html
}

function Test-PdwUrgmsgProvenance {
	param([string]$Value)
	if ([string]::IsNullOrWhiteSpace($Value)) {
		throw 'A source_url value in the local CSV is malformed.'
	}
	$uri = $null
	if (-not [Uri]::TryCreate($Value, [UriKind]::Absolute, [ref]$uri) -or
		$uri.Scheme -notin @('http', 'https')) {
		throw 'A source_url value in the local CSV is malformed.'
	}
	if ($uri.Host -in @('urgmsg.net', 'www.urgmsg.net')) {
		if ($uri.UserInfo -or -not $uri.IsDefaultPort) {
			throw 'A source_url value in the local CSV is malformed.'
		}
		if ($uri.AbsolutePath -cne '/public.php') { return $false }
		if ($Value -cnotmatch '^(?i:https?)://(?i:(?:www\.)?urgmsg\.net)/public\.php$' -or
			$uri.Query -or $uri.Fragment) { throw 'A source_url value in the local CSV is malformed.' }
		return $true
	}
	return $false
}

function Read-PdwUrgmsgPublicTable {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory = $true)]
		[ValidateNotNullOrEmpty()]
		[string]$Path
	)

	$maximumBytes = 2097152
	try {
		$file = [System.IO.FileInfo]::new([System.IO.Path]::GetFullPath($Path))
		if (-not $file.Exists) { throw 'The local source file does not exist.' }
		if ($file.Length -le 0 -or $file.Length -gt $maximumBytes) { throw 'The local source file is empty or exceeds the allowed size.' }
		$bytes = [System.IO.File]::ReadAllBytes($file.FullName)
	} catch {
		if ($_.Exception.Message -like 'The local source file*') { throw }
		throw 'The local source file could not be read safely.'
	}

	if ([System.IO.Path]::GetExtension($file.Name) -ieq '.csv') {
		$encoding = [System.Text.UTF8Encoding]::new($false, $true)
		try { $content = $encoding.GetString($bytes) }
		catch { throw 'The local CSV file must use valid UTF-8 encoding.' }
		if ($content.Length -gt 0 -and $content[0] -eq [char]0xFEFF) { $content = $content.Substring(1) }
		$csvParser = $null
		$results = New-Object 'System.Collections.Generic.List[object]'
		$failureMessage = 'The local CSV header is malformed.'
		try {
			$csvParser = [Microsoft.VisualBasic.FileIO.TextFieldParser]::new(
				[System.IO.StringReader]::new($content))
			$csvParser.TextFieldType = [Microsoft.VisualBasic.FileIO.FieldType]::Delimited
			$csvParser.SetDelimiters([string[]]@(','))
			$csvParser.HasFieldsEnclosedInQuotes = $true
			$csvParser.TrimWhiteSpace = $false
			$headers = @($csvParser.ReadFields())
			if ($headers.Count -eq 0) { throw 'The local CSV header is missing.' }
			$headerIndexes = @{}
			for ($index = 0; $index -lt $headers.Count; $index++) {
				$key = $headers[$index].Trim().ToLowerInvariant()
				if ([string]::IsNullOrWhiteSpace($key) -or $headerIndexes.ContainsKey($key)) {
					throw 'The local CSV header is missing or contains duplicate fields.'
				}
				$headerIndexes[$key] = $index
			}
			$capcodeAliases = @('capcode', 'address', 'ric')
			$nameAliases = @('name', 'filter_name', 'title_name', 'display_name')
			$capcodeFields = @($capcodeAliases | Where-Object { $headerIndexes.ContainsKey($_) })
			$nameFields = @($nameAliases | Where-Object { $headerIndexes.ContainsKey($_) })
			if ($capcodeFields.Count -ne 1 -or $nameFields.Count -ne 1) {
				throw 'The local CSV does not have one supported address column and one filter-name column.'
			}
			$capcodeIndex = $headerIndexes[$capcodeFields[0]]
			$nameIndex = $headerIndexes[$nameFields[0]]
			$agencyIndex = if ($headerIndexes.ContainsKey('agency')) { $headerIndexes['agency'] } else { -1 }
			$protocolIndex = if ($headerIndexes.ContainsKey('protocol')) { $headerIndexes['protocol'] } else { -1 }
			$sourceIndex = if ($headerIndexes.ContainsKey('source_url')) { $headerIndexes['source_url'] } else { -1 }
			$rowCount = 0
			$failureMessage = 'The local CSV contains a malformed or shifted row.'
			while (-not $csvParser.EndOfData) {
				$fields = $csvParser.ReadFields()
				if ($fields.Count -ne $headers.Count) { throw 'The local CSV row has an unexpected field count.' }
				$rowCount++
				if ($rowCount -gt 100000) { throw 'The local CSV exceeds the allowed row count.' }
				if ($sourceIndex -ge 0) {
					$isUrgmsg = Test-PdwUrgmsgProvenance -Value $fields[$sourceIndex]
					if (-not $isUrgmsg) { continue }
				}
				$capcode = $fields[$capcodeIndex].Trim()
				$name = $fields[$nameIndex]
				if ($capcode -notmatch '^\d{1,18}$' -or [string]::IsNullOrWhiteSpace($name) -or $name.Length -gt 256) { continue }
				$agency = if ($agencyIndex -ge 0) { $fields[$agencyIndex] } else { '' }
				$protocol = if ($protocolIndex -ge 0) { $fields[$protocolIndex] } else { '' }
				if ($agency.Length -gt 128 -or $protocol.Length -gt 32) { continue }
				[void]$results.Add([pscustomobject]@{
					Capcode = $capcode
					Name = $name
					Agency = $agency
					Protocol = $protocol
				})
			}
		} catch {
			if ($_.Exception.Message -like 'The local CSV does not have*' -or
				$_.Exception.Message -like 'The local CSV header*') { throw }
			throw $failureMessage
		} finally {
			if ($null -ne $csvParser) { $csvParser.Close() }
		}
		return $results.ToArray()
	}

	return ConvertFrom-PdwUrgmsgPublicTableHtml -Bytes $bytes
}
