param(
    [Parameter(Mandatory = $true)][Diagnostics.Process]$Application,
    [Parameter(Mandatory = $true)][int]$Port,
    [string]$FirstRun,
    [switch]$ReviewOnly,
    [switch]$WithFilters,
    [switch]$SplitMessages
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
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr parent, int control);
    [DllImport("user32.dll")] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr previous, string type, string title);
    [DllImport("user32.dll")] static extern int GetWindowLong(IntPtr window, int index);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window, out Bounds rect);
    [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr window, IntPtr after, int left, int top, int width, int height, int flags);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr window, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool RedrawWindow(IntPtr window, IntPtr rect, IntPtr region, uint flags);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageW(IntPtr window, uint message, IntPtr param, string text);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageW(IntPtr window, uint message, IntPtr param, IntPtr data);
    [StructLayout(LayoutKind.Sequential)] public struct Bounds { public int left, top, right, bottom; }
    public static Bounds Rect(IntPtr window) {
        Bounds rect;
        if (!GetWindowRect(window, out rect)) throw new Exception("Missing fixture control");
        return rect;
    }
    public static void Resize(IntPtr window, int width, int height) {
        if (!SetWindowPos(window, IntPtr.Zero, 0, 0, width, height, 22)) throw new Exception("Fixture resize failed");
    }
    public static void PreparePaint(IntPtr window) {
        if (!SetWindowPos(window, IntPtr.Zero, -12000, 10, 0, 0, 85)) throw new Exception("Fixture paint failed");
    }
    public static void Query(IntPtr dialog, string text) {
        SendMessageW(GetDlgItem(dialog, 2220), 12, IntPtr.Zero, text);
    }
    public static void SetFrequency(IntPtr dialog, string text) {
        SendMessageW(GetDlgItem(dialog, 1373), 12, IntPtr.Zero, text);
    }
    public static void Select(IntPtr dialog, int control, int selection) {
        IntPtr combo = GetDlgItem(dialog, control);
        if (SendMessageW(combo, 0x14E, new IntPtr(selection), IntPtr.Zero).ToInt32() != selection)
            throw new Exception("Missing history filter choice");
        SendMessageW(dialog, 0x111, new IntPtr((1 << 16) | control), combo);
    }
    public static bool Layout(IntPtr main, int mode) {
        IntPtr first = FindWindowEx(main, IntPtr.Zero, "WinPDWPane1Class", null);
        IntPtr second = FindWindowEx(main, IntPtr.Zero, "WinPDWPane2Class", null);
        IntPtr bar = GetDlgItem(main, 2218), cover = GetDlgItem(main, 2219);
        if (first == IntPtr.Zero || second == IntPtr.Zero || bar == IntPtr.Zero || cover == IntPtr.Zero) return false;
        bool upper = (GetWindowLong(first,-16) & 0x10000000) != 0;
        bool lower = (GetWindowLong(second,-16) & 0x10000000) != 0;
        bool hidden = (GetWindowLong(cover,-16) & 0x10000000) != 0;
        if (upper != (mode == 304 || mode == 305) || lower != (mode == 304 || mode == 306) || hidden != (mode == 308)) return false;
        Bounds area = Rect(bar), status = Rect(GetDlgItem(main,1218));
        Bounds previous = new Bounds();
        foreach (int command in new int[]{304,305,306,307,299,308}) {
            Bounds child = Rect(GetDlgItem(bar,command));
            if (child.left < area.left || child.right > area.right || child.top < area.top || child.bottom > area.bottom ||
                child.right - child.left < 44 || child.bottom - child.top < 44 ||
                (previous.right > child.left && previous.bottom > child.top)) return false;
            previous = child;
        }
        if (hidden) return Rect(cover).top >= area.bottom && Rect(cover).bottom <= status.top;
        if (upper && (Rect(first).top < area.bottom || Rect(first).bottom > status.top)) return false;
        if (lower && (Rect(second).top < area.bottom || Rect(second).bottom > status.top)) return false;
        return !upper || !lower || Rect(first).bottom < Rect(second).top;
    }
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

    public static void Press(IntPtr window, int key) {
        if (window == IntPtr.Zero || !PostMessage(window, 0x100, new IntPtr(key), new IntPtr(1)) ||
            !PostMessage(window, 0x101, new IntPtr(key), new IntPtr(-1073741823)))
            throw new Exception("Key failed: " + key);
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

function Save-SyntheticWindow([IntPtr]$Window, [string]$Name) {
    if (!$env:PDW_TEST_UI_EVIDENCE) { return }
    if (!$env:PDW_TEST_RTL_READY_FILE -or (Split-Path $Application.StartInfo.FileName) -ne (Split-Path $env:PDW_TEST_RTL_READY_FILE)) { throw 'Not a synthetic fixture' }
    [DashboardFixture]::PreparePaint($Window)
    Start-Sleep -Milliseconds 220
    Add-Type -AssemblyName System.Drawing
    [void][DashboardFixture]::RedrawWindow($Window,[IntPtr]::Zero,[IntPtr]::Zero,0x185)
    $bounds = [DashboardFixture]::Rect($Window)
    $frame = [Drawing.Bitmap]::new(($bounds.right - $bounds.left),($bounds.bottom - $bounds.top))
    try {
        $graphics = [Drawing.Graphics]::FromImage($frame)
        try {
            $dc = $graphics.GetHdc()
            try { if (![DashboardFixture]::PrintWindow($Window,$dc,2)) { throw 'Synthetic window paint failed' } }
            finally { $graphics.ReleaseHdc($dc) }
        } finally { $graphics.Dispose() }
        $theme = Split-Path $Application.StartInfo.WorkingDirectory -Leaf
        $frame.Save((Join-Path $env:PDW_TEST_UI_EVIDENCE "$theme-$Name.png"),[Drawing.Imaging.ImageFormat]::Png)
    } finally { $frame.Dispose() }
}

$main = Wait-For 'main window' { Find-Window 0 }
if ($FirstRun) {
    [DashboardFixture]::Command($main,239)
    $radio = Wait-For 'signal source' { Find-Window 1370 }
    $null = Wait-For 'neutral Apply' { [DashboardFixture]::Text($radio,1704).Replace('&','') -ceq 'Apply' }
    if ([DashboardFixture]::Text($radio,1373) -or [DashboardFixture]::GetDlgItem($radio,1591) -ne [IntPtr]::Zero) { throw 'Preselected tuning or regional preset' }
    if ($FirstRun -ne 'invalid' -and [DashboardFixture]::Enabled($radio,1704)) { throw 'No input was chosen' }
    if (Test-Path -LiteralPath $env:PDW_TEST_RTL_CALLBACK_MARKER) { throw 'Unexpected first-run receiver activity' }
    Save-SyntheticWindow $radio 'source'
    if ($FirstRun -eq 'apply') {
        [DashboardFixture]::Select($radio,1370,2)
        [DashboardFixture]::SetFrequency($radio,'1000000')
        [DashboardFixture]::Click($radio,1704)
        $null = Wait-For 'generic Apply starts mock USB' { Test-Path -LiteralPath $env:PDW_TEST_RTL_CALLBACK_MARKER }
    }
    [DashboardFixture]::Click($radio,2)
    $null = Wait-For 'signal source closed' { -not (Find-Window 1370) }
    [DashboardFixture]::Command($main,202)
    return
}
$program = $Application.StartInfo.FileName
$version = [IO.Path]::GetFileNameWithoutExtension($program)
if ($version -cne "PDW v$([Diagnostics.FileVersionInfo]::GetVersionInfo($program).ProductVersion)") {
    throw 'Product version and filename disagree'
}
$image = [IO.File]::ReadAllBytes($program)
$machine = [BitConverter]::ToUInt16($image, [BitConverter]::ToInt32($image, 60) + 4)
$platform = switch ($machine) { 0x8664 { 'x64' } 0x014c { 'Win32/x86' } default { throw 'Wrong PE architecture' } }
$null = Wait-For 'version in main title' { [DashboardFixture]::Text($main, 0).Contains($version) }
$bar = [DashboardFixture]::GetDlgItem($main,2218)
if ($env:PDW_TEST_UI_EVIDENCE -and $env:PDW_TEST_RTL_READY_FILE -and (Split-Path $program) -eq (Split-Path $env:PDW_TEST_RTL_READY_FILE)) {
    [DashboardFixture]::PreparePaint($main)
}
foreach ($width in 1140,480,760,1040) {
    [DashboardFixture]::Resize($main,$width,690)
    foreach ($mode in 305,306,304) {
        [DashboardFixture]::Click($bar,$mode)
        $null = Wait-For "layout at $width with command $mode" {
            [DashboardFixture]::Layout($main,$mode) -and [DashboardFixture]::Text($bar,$mode).EndsWith(', selected')
        }
    }
    if ($width -eq 480 -or $width -eq 1040) { Save-SyntheticWindow $main "workspace-$width" }
}
[DashboardFixture]::Press($main,0x75)
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,304),0x27)
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,305),0x0D)
$null = Wait-For 'keyboard activation of monitor' {
    [DashboardFixture]::Layout($main,305) -and [DashboardFixture]::Text($bar,304) -ceq 'Split'
}
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,305),0x1B)
[DashboardFixture]::Press($main,0x7A)
$null = Wait-For 'F11 switches single panes' { [DashboardFixture]::Layout($main,306) }
[DashboardFixture]::Command($main,304)
$null = Wait-For 'back to split' { [DashboardFixture]::Layout($main,304) }
[DashboardFixture]::Click($bar,308)
$null = Wait-For 'covered panes' { [DashboardFixture]::Layout($main,308) -and [DashboardFixture]::Text($main,0).Contains('hidden') }
if ([DashboardFixture]::Enabled($bar,307) -or [DashboardFixture]::Enabled($bar,299)) { throw 'Review remained accessible under the cover' }
Save-SyntheticWindow $main 'covered'
[DashboardFixture]::Command($main,307)
[DashboardFixture]::Command($main,299)
[DashboardFixture]::Command($main,300)
[DashboardFixture]::Command($main,308)
$null = Wait-For 'restored panes' { [DashboardFixture]::Layout($main,304) -and [DashboardFixture]::Enabled($bar,307) }
[DashboardFixture]::Click($bar,307)
$find = Wait-For 'scrollback search' { Find-Window 2220 }
[DashboardFixture]::Resize($find,920,580)
[DashboardFixture]::Query($find,'test string that is not in this fixture')
$null = Wait-For 'no search results' { [DashboardFixture]::Text($find,2226).StartsWith('0 of ') }
if ($ReviewOnly) {
    if ($SplitMessages) {
        [DashboardFixture]::Query($find,'synthetic')
        $null = Wait-For 'monitor starts with the newest control, then both joined messages' {
            [DashboardFixture]::Text($find,2226).StartsWith('3 of 3 lines') -and [DashboardFixture]::Text($find,2225).Contains('PDW SYNTHETIC TEST')
        }
        [DashboardFixture]::Click($find,2221)
        if ($WithFilters) {
            $null = Wait-For 'lower pane starts with the newer join and excludes the control' {
                [DashboardFixture]::Text($find,2226).StartsWith('2 of 2 lines') -and [DashboardFixture]::Text($find,2225).Contains('SYNTHETIC TEXT COMPLETE')
            }
            [DashboardFixture]::Query($find,'synthetic flex')
            $null = Wait-For 'lower pane retains the older join exactly once' {
                [DashboardFixture]::Text($find,2226).StartsWith('1 of 2 lines') -and [DashboardFixture]::Text($find,2225).Contains('SYNTHETIC FLEX COMPLETE')
            }
        } else {
            $null = Wait-For 'lower pane stays empty without filters' { [DashboardFixture]::Text($find,2226).StartsWith('0 of 0 lines') }
        }
        [DashboardFixture]::Click($find,2221)
    }
    $searches = if ($SplitMessages) { 'SYNTHETIC FLEX COMPLETE', 'SYNTHETIC TEXT COMPLETE' } else { 'SYNTHETIC PAGER' }
    foreach ($search in $searches) {
        [DashboardFixture]::Query($find,$search.ToLowerInvariant())
        $null = Wait-For 'search restored synthetic lines without archive' { [DashboardFixture]::Text($find,2225).Contains($search) }
        if ([DashboardFixture]::Text($find,2225).IndexOf($search) -gt 60) { throw 'Decoder field offsets must use character cells before initial paint.' }
    }
    Save-SyntheticWindow $find 'find'
    [DashboardFixture]::Click($find,2222)
    $null = Wait-For 'match case' { [DashboardFixture]::Text($find,2226).StartsWith('0 of ') }
}
[DashboardFixture]::Click($find,2221)
[DashboardFixture]::Click($find,2223)
[DashboardFixture]::Click($find,2)
$null = Wait-For 'scrollback search closed' { -not (Find-Window 2220) }
Write-Output "Responsive views, privacy cover and local search passed ($platform)."
if ($ReviewOnly) { return }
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
[DashboardFixture]::Resize($history,1040,748)
[DashboardFixture]::Select($history,2228,2)
[DashboardFixture]::Select($history,2229,1)
$null = Wait-For 'empty filtered history' { [DashboardFixture]::Text($history,1553).Contains('0 matching messages') }
Save-SyntheticWindow $history 'history'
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
