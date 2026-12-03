[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '..\scripts\read-urgmsg-public-feed.ps1')

$script:requests = New-Object 'System.Collections.Generic.List[string]'
$script:robotsBody = ''
$script:tableBody = [Text.Encoding]::UTF8.GetBytes('<synthetic />')

function Get-PdwUrgmsgPublicResource {
	param([Uri]$Uri, [int]$MaximumBytes = 32768)
	$script:requests.Add($Uri.AbsolutePath)
	if ($Uri.AbsolutePath -eq '/robots.txt') { return ,([Text.Encoding]::UTF8.GetBytes($script:robotsBody)) }
	if ($Uri.AbsolutePath -eq '/public.php') { return ,$script:tableBody }
	throw 'Unexpected synthetic request target.'
}

function ConvertFrom-PdwUrgmsgPublicTableHtml {
	param([byte[]]$Bytes)
	if ([Convert]::ToBase64String($Bytes) -cne [Convert]::ToBase64String($script:tableBody)) {
		throw 'Unexpected synthetic table bytes.'
	}
	return ,@([pscustomobject]@{ Capcode='0000123'; Name='Synthetic Unit'; Agency='CFS'; Protocol='' })
}

function Assert-Blocked([string]$Name, [string]$Robots) {
	$script:requests.Clear()
	$script:robotsBody = $Robots
	$blocked = $false
	try { [void](Read-PdwUrgmsgPublicFeed) }
	catch { $blocked = $_.Exception.Message -match '(?i)robots.txt|automatic access' }
	if (-not $blocked) { throw "$Name policy was not blocked." }
	if (@($script:requests | Where-Object { $_ -eq '/public.php' }).Count -ne 0) {
		throw "$Name attempted a table request before authorization."
	}
}

Assert-Blocked 'Blanket wildcard disallow' @'
User-agent: *
Disallow: /
'@
Assert-Blocked 'Generic permission without exact allow' @'
User-agent: *
Allow: /public
'@
Assert-Blocked 'Product disallow' @'
User-agent: PDWCapcodeReader
Allow: /public.php
Disallow: /public.php$
'@
Assert-Blocked 'Ambiguous product policy' @'
User-agent: PDWCapcodeReader
Allow: /public.php
User-agent: PDWCapcodeReader
Allow: /public.php
'@
Assert-Blocked 'Wildcard in product policy' @'
User-agent: PDWCapcodeReader
Allow: /public.php
Disallow: /*
'@

$script:requests.Clear()
$script:robotsBody = @'
# dedicated policy
User-agent: *
Disallow: /

User-agent: PDWCapcodeReader
Allow: /public.php$
'@
$result = @(Read-PdwUrgmsgPublicFeed)
if ($result.Count -ne 1 -or $result[0].Capcode -cne '0000123' -or
	$result[0].Name -cne 'Synthetic Unit' -or
	($script:requests -join ',') -cne '/robots.txt,/public.php') {
	throw 'A single explicitly allowed synthetic feed read was not accepted.'
}

$script:requests.Clear()
$script:robotsBody = @'
User-agent: *
Disallow: /
User-agent: PDWCapcodeReader
Allow: /public.php
'@
$result = @(Read-PdwUrgmsgPublicFeed)
if ($result.Count -ne 1 -or ($script:requests -join ',') -cne '/robots.txt,/public.php') {
	throw 'A single exact product policy did not take precedence over the wildcard group.'
}

$script:requests.Clear()
$script:robotsBody = @'
User-agent: *
Allow: /public.php
'@
$result = @(Read-PdwUrgmsgPublicFeed)
if ($result.Count -ne 1 -or ($script:requests -join ',') -cne '/robots.txt,/public.php') {
	throw 'A single exact generic policy did not authorize the fixed table path.'
}

[pscustomobject]@{
	BlanketDisallowStopsBeforeTable = 'Passed'
	GenericPermissionIsInsufficient = 'Passed'
	ApplicableDisallowIsBlocked = 'Passed'
	AmbiguousAndWildcardPoliciesFailClosed = 'Passed'
	ApprovedPolicyRequestsOneFixedTable = 'Passed'
	SpecificAndGenericPoliciesApplyCorrectly = 'Passed'
}
