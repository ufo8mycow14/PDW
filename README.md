# PDW 6.0.0 for Windows

**Source candidate, not a signed public release.** PDW decodes POCSAG, FLEX,
ACARS, MOBITEX and ERMES in a native Windows application. Both x64 and Win32
are supported build targets. Keep Win32 for 32-bit receiver libraries.

Use PDW only for traffic you are authorised to receive and process. Do not
attach messages, identifiers, recordings, credentials or operating profiles to
issues. See the [operator guide and release history](Readme),
[installation guide](docs/INSTALLATION.md) and [security policy](SECURITY.md).
The bundled F1 manual describes an earlier release. Use the instructions here
for the new History and dashboard controls.

## Review messages locally

1. In **View > Message History**, choose the retention period and enable history.
   Save settings. Text storage is a separate choice and starts off.
2. In **Outputs > Local live dashboard**, enable the local dashboard and save.
   **Open dashboard** is available only for a running listener with saved settings.
3. Use **Older** to pause live updates and review a page. **Resume live** returns
   to the latest matches. **Hide screen** clears the visible rows and suspends
   requests in that tab. It is not a lock or a way to stop reception.

The dashboard is a local, read-only view, not an Internet service. No Node.js,
browser extension, database server or cloud account is needed to run PDW.
[API reference and privacy limits](docs/MESSAGE_ARCHIVE_AND_DASHBOARD.md).

## Architecture

```mermaid
flowchart LR
    Input[Receiver, audio or replay] --> Decode[Native decoders]
    Decode --> Route[Filters and routing]
    Route --> Display[Win32 display]
    Route --> Outputs[Optional output workers]
    Route -->|History enabled| Queue[Bounded writer queue]
    Queue --> Store[(Windows SQLite)]
    Store --> History[History and directory queries]
    History --> Native[Message History and CSV]
    History -->|Retained fields only| Local[Loopback GET API]
    Assets[Embedded HTML, CSS and JS] --> Local
    Local --> Browser[Local browser]
```

## Build and test

Use [the Windows build instructions](docs/WINDOWS_ARCHITECTURES.md) and the
[release checklist](docs/PROJECT_RULES.md). From the repository root:

```powershell
.\scripts\audit-release.ps1
$generator = .\scripts\resolve-cmake-generator.ps1 -VisualStudioMajor 18
foreach ($arch in 'x64','x86') {
    $platform = if ($arch -eq 'x86') { 'Win32' } else { 'x64' }
    .\scripts\build-dependencies.ps1 -Architecture $arch -VisualStudioMajor 18
    cmake -S . -B "out/build-$arch" -G $generator -A $platform -T v145
    if ($LASTEXITCODE) { throw 'Configure failed' }
    cmake --build "out/build-$arch" --config Release --parallel
    if ($LASTEXITCODE) { throw 'Build failed' }
    cmake --build "out/build-$arch" --config Release --target PDWWinmmDeviceSmoke PDWWasapiDeviceSmoke
    if ($LASTEXITCODE) { throw 'Device smoke build failed' }
    ctest --test-dir "out/build-$arch" -C Release --output-on-failure
    if ($LASTEXITCODE) { throw 'CTest failed' }
}
```

The optional browser check uses Node.js with Playwright and Chromium on the
test machine. It starts the synthetic C++ fixture, never the operator archive.
The example environment is for this test only. Choose an installed browser or
omit the environment file to use Playwright's Chromium. With Node 24:

```powershell
node --env-file=.env.example tests/dashboard_browser.cjs out/build-x64/Release/PDWLocalDashboardCoreTests.exe
node --env-file=.env.example tests/dashboard_browser.cjs out/build-x86/Release/PDWLocalDashboardCoreTests.exe
```

See [change notes](CHANGELOG.md), [validation evidence](HANDOVER.md),
[audit scope](docs/REPOSITORY_AUDIT.md) and the [dependency review](docs/DEPENDENCY_SECURITY.md)
before deploying a build.
