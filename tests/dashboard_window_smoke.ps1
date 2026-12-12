param(
    [Parameter(Mandatory = $true)][Diagnostics.Process]$Application,
    [Parameter(Mandatory = $true)][int]$Port
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if (-not ('DashboardFixture' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class DashboardFixture {
    private delegate bool Callback(IntPtr window, IntPtr state);
    [DllImport("user32.dll")] static extern bool EnumWindows(Callback callback, IntPtr state);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out int process);
    [DllImport("user32.dll")] static extern int GetClassName(IntPtr window, StringBuilder name, int size);
    [DllImport("user32.dll")] static extern IntPtr GetDlgItem(IntPtr parent, int control);
    [DllImport("user32.dll")] static extern bool IsWindowEnabled(IntPtr window);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr window, uint message, IntPtr param, IntPtr data);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr SendMessageTimeout(IntPtr window, uint message, IntPtr param, StringBuilder data,
        uint flags, uint timeout, out IntPtr result);

    public static IntPtr Find(int process, int control) {
        IntPtr found = IntPtr.Zero;
        EnumWindows(delegate(IntPtr window, IntPtr state) {
            int owner;
            GetWindowThreadProcessId(window, out owner);
            if (owner != process) return true;
            StringBuilder name = new StringBuilder(64);
            GetClassName(window, name, name.Capacity);
            if (control == 0 ? name.ToString() == "WinPDWWndClass" : GetDlgItem(window, control) != IntPtr.Zero) {
                found = window;
                return false;
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    public static bool Enabled(IntPtr dialog, int control) {
        return IsWindowEnabled(GetDlgItem(dialog, control));
    }

    public static string Text(IntPtr dialog, int control) {
        IntPtr target = control == 0 ? dialog : GetDlgItem(dialog, control);
        StringBuilder text = new StringBuilder(512);
        IntPtr result;
        if (target == IntPtr.Zero || SendMessageTimeout(target, 0xD, new IntPtr(text.Capacity), text,
                2, 1000, out result) == IntPtr.Zero) return String.Empty;
        return text.ToString();
    }

    public static void Command(IntPtr window, int command) {
        if (!PostMessage(window, 0x111, new IntPtr(command), IntPtr.Zero)) throw new Exception("Command failed: " + command);
    }

    public static void SelectAbout(IntPtr settings) {
        IntPtr list = GetDlgItem(settings, 2100);
        if (list == IntPtr.Zero || !PostMessage(list, 0x186, new IntPtr(8), IntPtr.Zero) ||
            !PostMessage(settings, 0x111, new IntPtr((1 << 16) | 2100), list))
            throw new Exception("About me navigation failed");
    }

    public static void Click(IntPtr dialog, int control) {
        IntPtr button = GetDlgItem(dialog, control);
        if (button == IntPtr.Zero || !IsWindowEnabled(button) || !PostMessage(button, 0xF5, IntPtr.Zero, IntPtr.Zero))
            throw new Exception("Button unavailable: " + control);
    }
}
'@
}

function Wait-For([string]$Step, [scriptblock]$Condition) {
    $deadline = [DateTime]::UtcNow.AddSeconds(8)
    do {
        if ($Application.HasExited) { throw "Fixture exited during $Step" }
        $result = & $Condition
        if ($result) { return $result }
        Start-Sleep -Milliseconds 75
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Timed out: $Step"
}

function Find-Window([int]$Control) {
    $window = [DashboardFixture]::Find($Application.Id, $Control)
    if ($window -ne [IntPtr]::Zero) { return $window }
}

$main = Wait-For 'main window' { Find-Window 0 }
$program = $Application.StartInfo.FileName
$version = [IO.Path]::GetFileNameWithoutExtension($program)
if ($version -cne "PDW v$([Diagnostics.FileVersionInfo]::GetVersionInfo($program).ProductVersion)") {
    throw 'Product version and filename disagree'
}
$image = [IO.File]::ReadAllBytes($program)
$machine = [BitConverter]::ToUInt16($image, [BitConverter]::ToInt32($image, 60) + 4)
$platform = switch ($machine) { 0x8664 { 'x64' } 0x014c { 'Win32/x86' } default { throw 'Wrong PE architecture' } }
$null = Wait-For 'version in main title' { [DashboardFixture]::Text($main, 0).Contains($version) }
[DashboardFixture]::Command($main, 235)
$settings = Wait-For 'Settings' { Find-Window 2100 }
[DashboardFixture]::SelectAbout($settings)
$null = Wait-For 'About me page' { [DashboardFixture]::Text($settings, 2101) -ceq 'About me' }
[DashboardFixture]::Command($settings, 2)
$null = Wait-For 'Settings closed' { -not (Find-Window 2100) }
[DashboardFixture]::Command($main, 281)
$about = Wait-For 'About PDW' { Find-Window 602 }
$null = Wait-For 'About version and architecture' {
    [DashboardFixture]::Text($about, 602) -ceq $version -and
        [DashboardFixture]::Text($about, 1592).StartsWith("Architecture: $platform ")
}
[DashboardFixture]::Click($about, 1)
$null = Wait-For 'About closed' { -not (Find-Window 602) }
Write-Output "Title, About version and architecture, Settings navigation passed ($platform)."
[DashboardFixture]::Command($main, 300)
$dashboard = Wait-For 'local dashboard' { Find-Window 1565 }
$null = Wait-For 'disabled destination' { -not [DashboardFixture]::Enabled($dashboard, 1563) }
[DashboardFixture]::Click($dashboard, 1565)
$history = Wait-For 'nested Message History' { Find-Window 1559 }
[DashboardFixture]::Click($history, 1559)
[DashboardFixture]::Click($history, 1)
$null = Wait-For 'return from history' { -not (Find-Window 1559) }
[DashboardFixture]::Click($dashboard, 1560)
[DashboardFixture]::Click($dashboard, 1562)
$null = Wait-For 'bound browser destination' { [DashboardFixture]::Enabled($dashboard, 1563) }
$base = "http://127.0.0.1:$Port"
$health = Invoke-RestMethod -Uri "$base/health" -TimeoutSec 5 -MaximumRedirection 0
$page = Invoke-RestMethod -Uri "$base/api/v1/messages?limit=25&offset=0" -TimeoutSec 5 -MaximumRedirection 0
if ($health.local_only -ne $true -or $page.version -ne 1 -or $page.offset -ne 0 -or
    $page.total -ne 0 -or $page.events.Count -ne 0) { throw 'Unexpected synthetic dashboard response' }
[DashboardFixture]::Click($dashboard, 1560)
$null = Wait-For 'unsaved change disables launch' { -not [DashboardFixture]::Enabled($dashboard, 1563) }
[DashboardFixture]::Click($dashboard, 1562)
[DashboardFixture]::Click($dashboard, 1)
$null = Wait-For 'dashboard closed' { -not (Find-Window 1565) }
