[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$TestRoot
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$sourceRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))
. (Join-Path $sourceRoot "scripts\release-provenance.ps1")

foreach ($privateName in @(
    "PDW.INI.pre-adelaide-flex-20260811.bak",
    "PDW.INI.pre-adelaide-flex-20260811.bak.2",
    "PDW.INI.pre-adelaide-flex-unverified-retained",
    "PAP1234.tmp",
    "PDS5678.tmp",
    "PDW.INI.operator-swap",
    "PDW.INI.operator-swap.test",
    "PDW.INI.operator-swap-2"
)) {
    if (-not (Test-PdwPrivateTransactionArtifactName $privateName)) {
        throw "Private transaction-artifact predicate failed to reject $privateName."
    }
}
foreach ($publicName in @(
    "PDW-Adelaide-FLEX.INI",
    "PDW.INI.example",
    "operator-swap.txt",
    "PAX1234.tmp"
)) {
    if (Test-PdwPrivateTransactionArtifactName $publicName) {
        throw "Private transaction-artifact predicate rejected $publicName."
    }
}
foreach ($sensitiveLine in @(
    "Password=synthetic-only",
    "Token=synthetic-only",
    "DeviceEndpointId=utf8-hex:73796e746865746963"
)) {
    if (-not (Get-PdwSensitiveIniFieldName $sensitiveLine)) {
        throw "Sensitive INI-field predicate failed to reject $sensitiveLine."
    }
}
foreach ($safeLine in @(
    "Password=",
    "DeviceEndpointId=",
    "DeviceFriendlyName=CABLE Output (VB-Audio Virtual Cable)"
)) {
    if (Get-PdwSensitiveIniFieldName $safeLine) {
        throw "Sensitive INI-field predicate rejected $safeLine."
    }
}

$root = [System.IO.Path]::GetFullPath($TestRoot)
if (Test-Path -LiteralPath $root) {
    throw "Release-provenance smoke target already exists: $root"
}
New-Item -ItemType Directory -Path $root | Out-Null
$neutralFixture = Join-Path $root 'neutral.ini'
[IO.File]::WriteAllText($neutralFixture, "[PDW]`r`n")
Assert-PdwNeutralProfile $neutralFixture
foreach ($setting in 'AudioEnabled=1','RtlFrequencyHz=1000000','[InputProfile]','[SMTP]','[MultiChannel1]') {
    [IO.File]::WriteAllText($neutralFixture, "[PDW]`r`n$setting`r`n")
    $rejected = $false
    try { Assert-PdwNeutralProfile $neutralFixture } catch { $rejected = $true }
    if (-not $rejected) { throw 'A configured profile passed the release gate.' }
}

# Synthetic negative and positive privacy-guard checks for Test-PdwForbiddenPackageArtifact
$privacyRoot = Join-Path $root 'privacy-guard-fixture'
New-Item -ItemType Directory -Path $privacyRoot | Out-Null
foreach ($forbiddenRel in @(
    'filters.ini',
    'nested/sample.filters.ini',
    'nested/SAMPLE.FILTERS.INI',
    'nested/sample.filters.csv',
    'nested/Sample.Filters.Csv',
    'nested/user_filters.json',
    'nested/my filter export.txt',
    'nested/capcodes.csv',
    'nested/capcode_list.json',
    'nested/sample.sqlite',
    'nested/sample.sqlite-wal',
    'nested/sample.sqlite-shm',
    'nested/sample.sqlite-journal',
    'nested/SAMPLE.SQLITE3-WAL',
    'nested/sample.sqlite3-shm',
    'nested/sample.sqlite3-journal',
    'nested/sample.sqlite.bak',
    'nested/sample.db',
    'nested/sample.db-wal',
    'nested/sample.db-shm',
    'nested/sample.db-journal',
    'nested/sample.db3-wal',
    'nested/pdw-history.sqlite3',
    'nested/pdw-gateway-outbox.sqlite3',
    'nested/pdw-messages.sqlite3',
    'nested/custom.df',
    'nested/extra.ini',
    'nested/PDW-Adelaide-FLEX.INI',
    'nested/data.csv',
    'nested/data.tsv',
    'nested/capture.iq',
    'nested/capture.sigmf-data',
    'nested/app.log',
    'nested/old.bak',
    'nested/job.pdwjob.tmp',
    'Logfiles/today.txt',
    'LOGFILES/capture.log',
    'backups/settings.ini',
    'Backups/note.txt',
    'Published/index.html',
    'PublishQueue/item.txt',
    'DeadLetter/item.txt',
    'Generated/driver.inf',
    'Source/nested/sample.filters.ini',
    'Source/nested/sample.sqlite-wal',
    'Application/nested/sample.filters.csv',
    'Application/tests/fixtures/installer/PDW-upgrade-preserve.INI'
)) {
    $fp = Join-Path $privacyRoot ($forbiddenRel.Replace('/', [IO.Path]::DirectorySeparatorChar))
    New-Item -ItemType Directory -Path (Split-Path -Parent $fp) -Force | Out-Null
    [IO.File]::WriteAllText($fp, 'synthetic-only', [Text.UTF8Encoding]::new($false))
    $fi = Get-Item -LiteralPath $fp -Force
    if (-not (Test-PdwForbiddenPackageArtifact $fi $privacyRoot)) {
        throw "Test-PdwForbiddenPackageArtifact failed to reject forbidden synthetic path: $forbiddenRel"
    }
    if (-not (Test-PdwForbiddenPackageArtifact $fi $privacyRoot -AllowSourceFixtures)) {
        throw "Test-PdwForbiddenPackageArtifact -AllowSourceFixtures failed to reject forbidden synthetic path: $forbiddenRel"
    }
}
foreach ($allowedRel in @(
    'PDW.INI',
    'Application/PDW.INI',
    'Source/packaging/PDW.INI',
    'Receivers/RTL-SDR/receiver.ini',
    'Application/Receivers/RTL-SDR/receiver.ini',
    'Source/Receivers/RTL-SDR/receiver.ini',
    'Source/tests/fixtures/installer/PDW-upgrade-preserve.INI',
    'language.df',
    'Application/language.df',
    'Source/packaging/Legacy/language.df',
    'base-ids.txt',
    'Source/docs/CAPCODE_DIRECTORY_FILTERS.md',
    'Source/utils/filter_match_core.cpp',
    'Source/tests/filter_match_core_tests.cpp',
    'Source/utils/sqlite_output.cpp',
    'Source/docs/screenshots/legacy-filters/legacy-filter-20.png',
    'Source/scripts/filter-reference-match.ps1'
)) {
    $fp = Join-Path $privacyRoot ($allowedRel.Replace('/', [IO.Path]::DirectorySeparatorChar))
    New-Item -ItemType Directory -Path (Split-Path -Parent $fp) -Force | Out-Null
    [IO.File]::WriteAllText($fp, 'synthetic-only', [Text.UTF8Encoding]::new($false))
    $fi = Get-Item -LiteralPath $fp -Force
    if (Test-PdwForbiddenPackageArtifact $fi $privacyRoot) {
        throw "Test-PdwForbiddenPackageArtifact falsely rejected allowed synthetic path: $allowedRel"
    }
}
$sourceFixtureFp = Join-Path $privacyRoot 'tests\fixtures\installer\PDW-upgrade-preserve.INI'
New-Item -ItemType Directory -Path (Split-Path -Parent $sourceFixtureFp) -Force | Out-Null
[IO.File]::WriteAllText($sourceFixtureFp, 'synthetic-only', [Text.UTF8Encoding]::new($false))
$sourceFixtureFi = Get-Item -LiteralPath $sourceFixtureFp -Force
if (-not (Test-PdwForbiddenPackageArtifact $sourceFixtureFi $privacyRoot)) {
    throw "Test-PdwForbiddenPackageArtifact must reject root tests/fixtures/installer/PDW-upgrade-preserve.INI without -AllowSourceFixtures."
}
if (Test-PdwForbiddenPackageArtifact $sourceFixtureFi $privacyRoot -AllowSourceFixtures) {
    throw "Test-PdwForbiddenPackageArtifact -AllowSourceFixtures falsely rejected tests/fixtures/installer/PDW-upgrade-preserve.INI."
}
$repository = Join-Path $root "repository"
$snapshot = Join-Path $root "snapshot"
$installerInput = Join-Path $root "installer-input"
$hashFixture = Join-Path $root "hash-fixture"
$hashArchive = Join-Path $root "hash-fixture.zip"
$hashExpanded = Join-Path $root "hash-expanded"
$directoryMoveCandidate = Join-Path $root "directory-move-candidate"
$directoryMoveOccupied = Join-Path $root "directory-move-occupied"
$fileMoveCandidate = Join-Path $root "file-move-candidate.zip"
$fileMoveOccupied = Join-Path $root "file-move-occupied.zip"
New-Item -ItemType Directory -Path $repository | Out-Null

New-Item -ItemType Directory -Path $hashFixture | Out-Null
[System.IO.File]::WriteAllText((Join-Path $hashFixture "payload.txt"),
    "synthetic package payload`n", [System.Text.UTF8Encoding]::new($false))
Write-PdwDirectoryHashManifest $hashFixture
Assert-PdwDirectoryHashManifest $hashFixture
Compress-Archive -LiteralPath $hashFixture -DestinationPath $hashArchive
Expand-Archive -LiteralPath $hashArchive -DestinationPath $hashExpanded
$expandedHashFixture = Join-Path $hashExpanded "hash-fixture"
Assert-PdwDirectoryHashManifest $expandedHashFixture

[System.IO.File]::AppendAllText((Join-Path $hashFixture "payload.txt"),
    "tampered`n", [System.Text.UTF8Encoding]::new($false))
$directoryManifestTamperRejected = $false
try {
    Assert-PdwDirectoryHashManifest $hashFixture
}
catch {
    $directoryManifestTamperRejected = $true
}
if (-not $directoryManifestTamperRejected) {
    throw "The directory hash manifest accepted a modified package file."
}

[System.IO.File]::WriteAllText((Join-Path $expandedHashFixture "unlisted.txt"),
    "extra`n", [System.Text.UTF8Encoding]::new($false))
$expandedZipExtraRejected = $false
try {
    Assert-PdwDirectoryHashManifest $expandedHashFixture
}
catch {
    $expandedZipExtraRejected = $true
}
if (-not $expandedZipExtraRejected) {
    throw "Expanded ZIP validation accepted an unlisted package file."
}

# A destination created after the package preflight must never be merged into,
# overwritten, or deleted. The private candidates must remain available for a
# later safe retry.
New-Item -ItemType Directory -Path $directoryMoveCandidate | Out-Null
[System.IO.File]::WriteAllText((Join-Path $directoryMoveCandidate "candidate.txt"),
    "candidate`n", [System.Text.UTF8Encoding]::new($false))
New-Item -ItemType Directory -Path $directoryMoveOccupied | Out-Null
$operatorDirectoryFile = Join-Path $directoryMoveOccupied "operator.txt"
[System.IO.File]::WriteAllText($operatorDirectoryFile,
    "operator-owned`n", [System.Text.UTF8Encoding]::new($false))
$directoryOccupancyRejected = $false
try {
    Move-PdwDirectoryNoReplace $directoryMoveCandidate $directoryMoveOccupied
}
catch {
    $directoryOccupancyRejected = $true
}
if (-not $directoryOccupancyRejected -or
    -not (Test-Path -LiteralPath $directoryMoveCandidate -PathType Container) -or
    [System.IO.File]::ReadAllText($operatorDirectoryFile) -cne "operator-owned`n" -or
    (Test-Path -LiteralPath (Join-Path $directoryMoveOccupied "candidate.txt"))) {
    throw "No-replace directory publication altered or merged into an occupied destination."
}

[System.IO.File]::WriteAllText($fileMoveCandidate,
    "candidate zip`n", [System.Text.UTF8Encoding]::new($false))
[System.IO.File]::WriteAllText($fileMoveOccupied,
    "operator zip`n", [System.Text.UTF8Encoding]::new($false))
$fileOccupancyRejected = $false
try {
    Move-PdwFileNoReplace $fileMoveCandidate $fileMoveOccupied
}
catch {
    $fileOccupancyRejected = $true
}
if (-not $fileOccupancyRejected -or
    [System.IO.File]::ReadAllText($fileMoveCandidate) -cne "candidate zip`n" -or
    [System.IO.File]::ReadAllText($fileMoveOccupied) -cne "operator zip`n") {
    throw "No-replace ZIP publication overwrote or removed an occupied destination."
}

& git -C $repository init --quiet
if ($LASTEXITCODE -ne 0) { throw "Unable to initialize provenance smoke repository." }
& git -C $repository config user.name "PDW provenance smoke"
& git -C $repository config user.email "pdw-provenance-smoke@example.invalid"
& git -C $repository config core.autocrlf false
$committedText = "committed release input`n"
[System.IO.File]::WriteAllText((Join-Path $repository "release-input.txt"),
    $committedText, [System.Text.UTF8Encoding]::new($false))
& git -C $repository add -- release-input.txt
& git -C $repository commit --quiet -m "provenance smoke fixture"
if ($LASTEXITCODE -ne 0) { throw "Unable to commit provenance smoke fixture." }

$commit = Get-PdwExactCleanGitHead $repository "provenance smoke preflight"
New-PdwGitCommitSnapshot $repository $commit $snapshot
$snapshottedText = [System.IO.File]::ReadAllText(
    (Join-Path $snapshot "release-input.txt"))
if ($snapshottedText -cne $committedText) {
    throw "The immutable Git snapshot does not contain the committed bytes."
}

# Deterministically inject a post-preflight working-tree mutation. The snapshot
# must remain the committed input and the final clean-HEAD gate must reject it.
[System.IO.File]::WriteAllText((Join-Path $repository "release-input.txt"),
    "injected after preflight`n", [System.Text.UTF8Encoding]::new($false))
if ([System.IO.File]::ReadAllText((Join-Path $snapshot "release-input.txt")) -cne
    $committedText) {
    throw "A post-preflight working-tree change altered the immutable snapshot."
}
$mutationRejected = $false
try {
    Assert-PdwExactCleanGitHead $repository $commit "mutation regression"
}
catch {
    $mutationRejected = $true
}
if (-not $mutationRejected) {
    throw "The final clean-HEAD gate accepted a post-preflight source mutation."
}
[System.IO.File]::WriteAllText((Join-Path $repository "release-input.txt"),
    $committedText, [System.Text.UTF8Encoding]::new($false))
Assert-PdwExactCleanGitHead $repository $commit "restored mutation regression"

New-Item -ItemType Directory -Path (Join-Path $installerInput "docs") -Force |
    Out-Null
[System.IO.File]::WriteAllText((Join-Path $installerInput "PDW_BUILD_COMMIT.txt"),
    "commit=$commit`nstate=clean`n", [System.Text.UTF8Encoding]::new($false))
[System.IO.File]::WriteAllBytes((Join-Path $installerInput "PDW.exe"),
    [byte[]](0x50, 0x44, 0x57, 0x00))
[System.IO.File]::WriteAllText((Join-Path $installerInput "docs\Readme"),
    "installer input`n", [System.Text.UTF8Encoding]::new($false))
Write-PdwInstallerInputManifest $installerInput "x64" $commit
Assert-PdwInstallerInputManifest $installerInput "x64" $commit

[System.IO.File]::AppendAllText((Join-Path $installerInput "docs\Readme"),
    "tampered`n", [System.Text.UTF8Encoding]::new($false))
$tamperRejected = $false
try {
    Assert-PdwInstallerInputManifest $installerInput "x64" $commit
}
catch {
    $tamperRejected = $true
}
if (-not $tamperRejected) {
    throw "The installer-input manifest accepted a modified staged file."
}

[System.IO.File]::WriteAllText((Join-Path $installerInput "docs\Readme"),
    "installer input`n", [System.Text.UTF8Encoding]::new($false))
[System.IO.File]::WriteAllText((Join-Path $installerInput "unlisted.tmp"),
    "unlisted`n", [System.Text.UTF8Encoding]::new($false))
$extraRejected = $false
try {
    Assert-PdwInstallerInputManifest $installerInput "x64" $commit
}
catch {
    $extraRejected = $true
}
if (-not $extraRejected) {
    throw "The installer-input manifest accepted an unlisted staged file."
}

[pscustomobject]@{
    Commit = $commit
    ImmutableSnapshot = "Passed"
    PostPreflightMutationRejected = "Passed"
    ManifestTamperRejected = "Passed"
    ManifestExtraRejected = "Passed"
    PrivateTransactionArtifactNames = "Passed"
    ForbiddenPackageArtifacts = "Passed"
    SensitiveIniFields = "Passed"
    DirectoryManifestTamperRejected = "Passed"
    ExpandedZipExtraRejected = "Passed"
    DirectoryDestinationOccupancyRejected = "Passed"
    ZipDestinationOccupancyRejected = "Passed"
}
