Set-StrictMode -Version Latest

function Get-PdwUrgmsgPublicResource {
	[CmdletBinding()]
	param([Parameter(Mandatory = $true)][Uri]$Uri, [int]$MaximumBytes = 32768)
	$request = [System.Net.HttpWebRequest]::Create($Uri)
	$request.Method = 'GET'
	$request.UserAgent = 'PDWCapcodeReader/1.0'
	$request.Accept = 'text/plain, text/html'
	$request.AllowAutoRedirect = $false
	$request.UseDefaultCredentials = $false
	$request.Credentials = $null
	$request.CookieContainer = $null
	$request.KeepAlive = $false
	$request.Timeout = 8000
	$request.ReadWriteTimeout = 8000
	$response = $null
	$stream = $null
	$memory = $null
	try {
		$response = [System.Net.HttpWebResponse]$request.GetResponse()
		if ($response.StatusCode -ne [System.Net.HttpStatusCode]::OK) {
			throw 'The URGMSG policy or feed returned an unexpected status.'
		}
		if ($response.ContentLength -gt $MaximumBytes) { throw 'The URGMSG response exceeds the size limit.' }
		$stream = $response.GetResponseStream()
		$memory = New-Object System.IO.MemoryStream
		$buffer = New-Object byte[] 8192
		$watch = [Diagnostics.Stopwatch]::StartNew()
		$total = 0
		while (($read = $stream.Read($buffer, 0, $buffer.Length)) -gt 0) {
			$total += $read
			if ($total -gt $MaximumBytes -or $watch.Elapsed.TotalSeconds -gt 15) {
				$request.Abort()
				throw 'The URGMSG response exceeded its size or time limit.'
			}
			$memory.Write($buffer, 0, $read)
		}
		return ,$memory.ToArray()
	} catch {
		if ($_.Exception.Message -match '^The URGMSG response') { throw }
		throw 'The URGMSG policy or feed could not be retrieved safely.'
	} finally {
		if ($null -ne $stream) { $stream.Dispose() }
		if ($null -ne $memory) { $memory.Dispose() }
		if ($null -ne $response) { $response.Dispose() }
	}
}

function Test-PdwUrgmsgPublicRobots {
	[CmdletBinding()]
	param([Parameter(Mandatory = $true)][byte[]]$Bytes)
	try { $text = [Text.UTF8Encoding]::new($false, $true).GetString($Bytes) }
	catch { throw 'URGMSG robots.txt is not valid UTF-8; automatic access is blocked.' }
	$groups = New-Object 'System.Collections.Generic.List[object]'
	$current = $null
	foreach ($line in ($text -split '\r?\n')) {
		$line = ($line -split '#', 2)[0].Trim()
		if (-not $line) { continue }
		$separator = $line.IndexOf(':')
		if ($separator -lt 1) { throw 'URGMSG robots.txt has an unsupported rule; automatic access is blocked.' }
		$name = $line.Substring(0, $separator).Trim()
		$value = $line.Substring($separator + 1).Trim()
		if ($name -ieq 'User-agent') {
			if ($current -and $current.HasRules) { $current = $null }
			if (-not $current) {
				$current = [pscustomobject]@{ Agents=(New-Object 'System.Collections.Generic.List[string]'); Rules=(New-Object 'System.Collections.Generic.List[object]'); HasRules=$false }
				$groups.Add($current)
			}
			if (-not $value -or ($value -ne '*' -and $value -notmatch '^[A-Za-z0-9_-]+$')) {
				throw 'URGMSG robots.txt has an unsupported user-agent rule; automatic access is blocked.'
			}
			$current.Agents.Add($value)
			continue
		}
		if ($name -match '^(Allow|Disallow)$') {
			if (-not $current) { throw 'URGMSG robots.txt has a rule outside a user-agent group; automatic access is blocked.' }
			$current.HasRules = $true
			$current.Rules.Add([pscustomobject]@{ Name=$name; Path=$value })
			continue
		}
		if ($current) {
			$current.HasRules = $true
			$current.Rules.Add([pscustomobject]@{ Name=$name; Path=$value })
		}
	}
	$productSpecific = @($groups | Where-Object {
		@($_.Agents.ToArray() | Where-Object { $_ -ieq 'PDWCapcodeReader' }).Count -gt 0
	})
	if ($productSpecific.Count -gt 1) { throw 'URGMSG robots.txt has ambiguous product policies; automatic access is blocked.' }
	$matching = $productSpecific
	if ($matching.Count -eq 0) {
		$matching = @($groups | Where-Object { @($_.Agents.ToArray() | Where-Object { $_ -eq '*' }).Count -gt 0 })
	}
	if ($matching.Count -ne 1) { throw 'URGMSG robots.txt does not provide one applicable crawler policy; automatic access is blocked.' }
	$rules = $matching[0].Rules.ToArray()
	if (@($rules | Where-Object { $_.Name -notmatch '^(?i:Allow|Disallow)$' }).Count -gt 0) {
		throw 'URGMSG robots.txt contains an unsupported dedicated rule; automatic access is blocked.'
	}
	$allowed = @($rules | Where-Object { $_.Name -ieq 'Allow' -and $_.Path -match '^/public\.php\$?$' })
	if ($allowed.Count -ne 1) { throw 'URGMSG robots.txt does not explicitly allow the public capcode table; automatic access is blocked.' }
	foreach ($rule in $rules) {
		if ($rule.Name -ieq 'Allow') {
			if ($rule.Path.Contains('*') -or $rule.Path.Contains([char]92) -or
				($rule.Path -ne '/public.php' -and $rule.Path -ne '/public.php$')) {
				throw 'URGMSG robots.txt contains an ambiguous allow rule; automatic access is blocked.'
			}
			continue
		}
		if (-not $rule.Path) { continue }
		if ($rule.Path.Contains('*') -or $rule.Path.Contains('$') -or $rule.Path.Contains([char]92) -or
			'/public.php'.StartsWith($rule.Path, [StringComparison]::Ordinal)) {
			throw 'URGMSG robots.txt contains an applicable disallow rule; automatic access is blocked.'
		}
	}
	return $true
}

function Read-PdwUrgmsgPublicFeed {
	[CmdletBinding()]
	param([switch]$OwnerAuthorized)
	$origin = 'http://www.urgmsg.net'
	if (-not $OwnerAuthorized) {
		$policyBytes = Get-PdwUrgmsgPublicResource -Uri ([Uri]($origin + '/robots.txt')) -MaximumBytes 32768
		[void](Test-PdwUrgmsgPublicRobots -Bytes $policyBytes)
	}
	$tableBytes = Get-PdwUrgmsgPublicResource -Uri ([Uri]($origin + '/public.php')) -MaximumBytes 2097152
	$parser = Get-Command -Name ConvertFrom-PdwUrgmsgPublicTableHtml -ErrorAction SilentlyContinue
	if (-not $parser) { throw 'The URGMSG table parser is unavailable; no table data was processed.' }
	return ConvertFrom-PdwUrgmsgPublicTableHtml -Bytes $tableBytes
}
