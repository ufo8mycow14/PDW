param(
    [Parameter(Mandatory = $true)][Diagnostics.Process]$Application,
    [Parameter(Mandatory = $true)][int]$Port,
    [string]$FirstRun,
    [switch]$ReviewOnly,
    [switch]$BeginCheck,
    [switch]$CheckStarted,
    [int]$SignatureRepairs = 0,
    [int]$PairRepairs = 0,
    [int]$ReusedPairs = 0,
    [switch]$FilteredRepeat,
    [switch]$Delivered,
    [switch]$MixedPages,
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
    [DllImport("oleacc.dll")] static extern int AccessibleObjectFromWindow(IntPtr handle, uint id, ref Guid iid, [MarshalAs(UnmanagedType.Interface)] out object result);
    public static object Accessible(IntPtr handle) {
        Guid iid = new Guid("618736E0-3C3D-11CF-810C-00AA00389B71");
        object result;
        Marshal.ThrowExceptionForHR(AccessibleObjectFromWindow(handle, 0xFFFFFFFC, ref iid, out result));
        return result;
    }
    private delegate bool Callback(IntPtr window, IntPtr state);
    [DllImport("user32.dll")] static extern bool EnumWindows(Callback callback, IntPtr state);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out int process);
    [DllImport("user32.dll")] static extern int GetClassName(IntPtr window, StringBuilder name, int size);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr parent, int control);
    [DllImport("user32.dll")] static extern IntPtr GetMenu(IntPtr window);
    [DllImport("user32.dll")] static extern uint GetMenuState(IntPtr menu, uint item, uint flags);
    public static bool Warnings(IntPtr window) {
        uint state = GetMenuState(GetMenu(window),313,0);
        if (state == uint.MaxValue) throw new Exception("Missing View warning command");
        return (state & 8) != 0;
    }
    [DllImport("user32.dll")] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr previous, string type, string title);
    [DllImport("user32.dll")] static extern int GetWindowLong(IntPtr window, int index);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window, out Bounds rect);
    [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr window, IntPtr after, int left, int top, int width, int height, int flags);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr window, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool RedrawWindow(IntPtr window, IntPtr rect, IntPtr region, uint flags);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageW(IntPtr window, uint message, IntPtr param, string text);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageW(IntPtr window, uint message, IntPtr param, IntPtr data);
    [StructLayout(LayoutKind.Sequential)] public struct Bounds { public int left, top, right, bottom; }
    [StructLayout(LayoutKind.Sequential)] struct GuiInfo {
        public int size, flags;
        public IntPtr active, focus, capture, menuOwner, moveSize, caret;
        public Bounds caretBounds;
    }
    [DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint thread, ref GuiInfo info);
    public static bool HasFocus(IntPtr dialog, int control) {
        int owner;
        uint thread = GetWindowThreadProcessId(dialog, out owner);
        GuiInfo info = new GuiInfo();
        info.size = Marshal.SizeOf(typeof(GuiInfo));
        return thread != 0 && GetGUIThreadInfo(thread, ref info) && info.focus != IntPtr.Zero &&
            info.focus == GetDlgItem(dialog,control);
    }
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
    public static void RestorePosition(IntPtr window, Bounds bounds) {
        if (!SetWindowPos(window, IntPtr.Zero, bounds.left, bounds.top, 0, 0, 21)) throw new Exception("Fixture position failed");
    }
    public static void Query(IntPtr dialog, string text) {
        SendMessageW(GetDlgItem(dialog, 2220), 12, IntPtr.Zero, text);
    }
    public static int DetailLines(IntPtr dialog) {
        return SendMessageW(GetDlgItem(dialog,2225),0xBA,IntPtr.Zero,IntPtr.Zero).ToInt32();
    }
    [DllImport("user32.dll")] public static extern uint GetGuiResources(IntPtr process, uint type);
    public static void ExerciseReader(IntPtr dialog) {
        for (int count = 0; count < 40; ++count) {
            SendMessageW(dialog,0x111,new IntPtr(2239),IntPtr.Zero);
            SendMessageW(dialog,0x111,new IntPtr(2240),IntPtr.Zero);
        }
    }
    public static void SetFrequency(IntPtr dialog, string text) {
        SendMessageW(GetDlgItem(dialog, 1373), 12, IntPtr.Zero, text);
    }
    public static void SetLogName(IntPtr dialog, string text) {
        SendMessageW(GetDlgItem(dialog, 611), 12, IntPtr.Zero, text);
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
    [DllImport("user32.dll")] static extern IntPtr GetNextDlgTabItem(IntPtr dialog, IntPtr control, bool previous);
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
        StringBuilder text = new StringBuilder(control == 2232 ? 4096 : 512);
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

    public static void CheckTabOrder(IntPtr dialog, IntPtr from, IntPtr to, bool backwards, bool useKey) {
        if (from == IntPtr.Zero || to == IntPtr.Zero || GetNextDlgTabItem(dialog,from,backwards) != to ||
            GetNextDlgTabItem(dialog,to,!backwards) != from) throw new Exception("Unexpected Settings tab order");
        if (useKey && !backwards) Press(from,9);
        else if (!PostMessage(dialog,0x28,backwards ? new IntPtr(1) : IntPtr.Zero,IntPtr.Zero))
            throw new Exception("Settings dialog navigation failed");
    }

    [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr window, int command);
    public static IntPtr Popup(IntPtr owner) {
        IntPtr popup = GetWindow(owner,6);
        return popup != owner && GetWindow(popup,4) == owner ? popup : IntPtr.Zero;
    }
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr window, out Bounds rect);
    [DllImport("user32.dll")] static extern int MapWindowPoints(IntPtr from, IntPtr to, ref Bounds rect, int count);
    [DllImport("user32.dll")] static extern IntPtr MonitorFromWindow(IntPtr window, int flags);
    [StructLayout(LayoutKind.Sequential)] struct Monitor {
        public int size;
        public Bounds display, work;
        public int flags;
    }
    [DllImport("user32.dll")] static extern bool GetMonitorInfo(IntPtr monitor, ref Monitor info);
    static Bounds Client(IntPtr window) {
        Bounds bounds;
        if (!GetClientRect(window, out bounds)) throw new Exception("Missing client area");
        MapWindowPoints(window,IntPtr.Zero,ref bounds,2);
        return bounds;
    }
    static bool Inside(Bounds area, Bounds item) {
        return item.left >= area.left && item.right <= area.right && item.top >= area.top && item.bottom <= area.bottom &&
            item.right > item.left && item.bottom > item.top;
    }
    public static bool Modal(IntPtr owner, IntPtr dialog) {
        StringBuilder name = new StringBuilder(64);
        GetClassName(dialog, name, name.Capacity);
        Monitor info = new Monitor();
        info.size = Marshal.SizeOf(typeof(Monitor));
        return name.ToString() == "#32770" && GetWindow(dialog,4) == owner && !IsWindowEnabled(owner) &&
            IsWindowEnabled(dialog) && (GetWindowLong(dialog,-20) & 0x40000) == 0 &&
            GetMonitorInfo(MonitorFromWindow(owner,2),ref info) && Inside(info.work,Rect(dialog));
    }
    public static bool SettingsLayout(IntPtr settings, int actions) {
        Bounds client = Client(settings);
        IntPtr tabs = GetDlgItem(settings,2100), body = GetDlgItem(settings,2111);
        if (body == IntPtr.Zero || GetDlgItem(body,2200+actions-1) == IntPtr.Zero) return false;
        StringBuilder name = new StringBuilder(64);
        GetClassName(tabs,name,name.Capacity);
        if (name.ToString() != "SysTabControl32" || SendMessageW(tabs,0x1304,IntPtr.Zero,IntPtr.Zero).ToInt32() != 9) return false;
        foreach (int control in new int[]{2100,2101,2102,2103,2104,2105,2111,2})
            if (!Inside(client,Rect(GetDlgItem(settings,control)))) return false;
        Bounds page = Client(body);
        if (Rect(tabs).bottom > page.top || page.bottom > Rect(GetDlgItem(settings,2)).top) return false;
        int previous = page.top;
        for (int index=0; index<actions; ++index) {
            Bounds row = Rect(GetDlgItem(body,2200+index));
            if (row.left < page.left || row.right > page.right || row.top < previous || row.bottom - row.top < 44) return false;
            previous = row.bottom;
        }
        bool scrollable = (GetWindowLong(body,-16) & 0x200000) != 0;
        return GetDlgItem(body,2200+actions) == IntPtr.Zero && (scrollable ? previous > page.bottom : Math.Abs(page.bottom-previous) <= 2);
    }
    public static void SettingsQuery(IntPtr settings, string query) {
        SendMessageW(GetDlgItem(settings,2103),12,IntPtr.Zero,query);
    }
    public static bool Within(IntPtr parent, int control) {
        return Inside(Client(parent),Rect(GetDlgItem(parent,control)));
    }
    public static void SetHistoryField(IntPtr dialog, int control, string text) {
        if (control != 1542 && control != 1543) throw new ArgumentOutOfRangeException("control");
        SendMessageW(GetDlgItem(dialog,control),12,IntPtr.Zero,text);
    }
    public static void CheckHistoryScroll(IntPtr dialog) {
        IntPtr detail = GetDlgItem(dialog,2227);
        if (Text(dialog,2227).Length != 0) throw new Exception("Expected empty synthetic detail");
        try {
            SendMessageW(detail,12,IntPtr.Zero,new string('A',4095));
            if ((GetWindowLong(detail,-16) & 0x200000) == 0) throw new Exception("Missing vertical history scrollbar");
            SendMessageW(detail,0xB6,IntPtr.Zero,new IntPtr(10));
            if (SendMessageW(detail,0xCE,IntPtr.Zero,IntPtr.Zero).ToInt32() <= 0)
                throw new Exception("Long history detail cannot be scrolled");
        } finally { SendMessageW(detail,12,IntPtr.Zero,String.Empty); }
    }
    public static void CheckHistory(IntPtr dialog, bool storage) {
        int[] fields = storage ? new int[]{1540,1541,1542,1543,1544,1545,1554,2} :
            new int[]{1546,1547,1548,1549,1550,1551,1552,1556,1557,1558,1559,2227,2228,2229,2243,1};
        int[] labels = storage ? new int[]{1555} : new int[]{1553,1555,2230,2244,2245,2246,2247};
        var placed = new System.Collections.Generic.Dictionary<int,Bounds>();
        foreach (int[] group in new int[][] {fields,labels}) {
            foreach (int control in group) {
                Bounds area = Rect(GetDlgItem(dialog,control));
                if (!Within(dialog,control) || !VisibleStyle(dialog,control)) throw new Exception("Outside history: " + control);
                if (group == fields && (area.bottom - area.top < 44 || area.right - area.left < 44))
                    throw new Exception("Small history target: " + control + " size " + (area.right-area.left) + " x " + (area.bottom-area.top));
                foreach (var prior in placed) {
                    if (prior.Value.right > area.left && area.right > prior.Value.left && prior.Value.bottom > area.top && area.bottom > prior.Value.top)
                        throw new Exception("History intersection: " + control + " and " + prior.Key);
                }
                placed.Add(control,area);
            }
        }
    }
    public static bool VisibleStyle(IntPtr dialog, int control) {
        return (GetWindowLong(GetDlgItem(dialog,control),-16) & 0x10000000) != 0;
    }
    [DllImport("user32.dll")] public static extern int GetDpiForWindow(IntPtr window);
    public static bool ReviewLayout(IntPtr dialog, bool reading) {
        int[] search = {2241,2220,2221,2222,2242,2224};
        int[] reader = {2237,2238,2239,2240};
        foreach (int control in search) if (VisibleStyle(dialog,control) == reading) return false;
        foreach (int control in reader) if (VisibleStyle(dialog,control) != reading) return false;
        int[] shared = {2223,2231,2225,2226,2236,2};
        foreach (int control in shared) if (!VisibleStyle(dialog,control)) return false;
        var placed = new System.Collections.Generic.List<Bounds>();
        foreach (int[] group in new int[][] {shared,reading ? reader : search}) {
            foreach (int control in group) {
                Bounds area = Rect(GetDlgItem(dialog,control));
                if (!Within(dialog,control)) return false;
                if (control != 2226 && control != 2231 && control != 2241 && control != 2242 &&
                    (area.bottom - area.top < 44 || area.right - area.left < 44)) return false;
                foreach (Bounds prior in placed) {
                    if (prior.right > area.left && area.right > prior.left && prior.bottom > area.top && area.bottom > prior.top) return false;
                }
                placed.Add(area);
            }
        }
        return !reading || Rect(GetDlgItem(dialog,2225)).bottom - Rect(GetDlgItem(dialog,2225)).top > 200;
    }
    public static bool DirectoryPage(IntPtr directory, int page) {
        int[] fields = {1523,1599,910};
        for (int index=0;index<fields.Length;++index) {
            bool visible = (GetWindowLong(GetDlgItem(directory,fields[index]),-16) & 0x10000000) != 0;
            if (visible != (page == index)) return false;
        }
        bool apply = (GetWindowLong(GetDlgItem(directory,977),-16) & 0x10000000) != 0;
        bool save = (GetWindowLong(GetDlgItem(directory,1529),-16) & 0x10000000) != 0;
        return apply == (page == 2) && apply != save;
    }
    public static bool OutputPage(IntPtr dialog, int page) {
        int[] sections = {1430,1443,1452,1464,1483};
        Bounds tabs = Rect(GetDlgItem(dialog,1427));
        for (int index=0; index<sections.Length; ++index) {
            IntPtr section = GetDlgItem(dialog,sections[index]);
            if (tabs.bottom > Rect(section).top || ((GetWindowLong(section,-16) & 0x10000000) != 0) != (index == page)) return false;
        }
        return true;
    }
    public static void Focus(IntPtr dialog, IntPtr child) {
        SendMessageW(dialog,0x28,child,new IntPtr(1));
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

function Wait-SettingsDraft([IntPtr]$Dialog, [bool]$Dirty) {
    $null = Wait-For "Apply and Revert enabled=$Dirty" {
        [DashboardFixture]::GetDlgItem($Dialog,2105) -ne [IntPtr]::Zero -and
        [DashboardFixture]::GetDlgItem($Dialog,2104) -ne [IntPtr]::Zero -and
        [DashboardFixture]::Enabled($Dialog,2105) -eq $Dirty -and
        [DashboardFixture]::Enabled($Dialog,2104) -eq $Dirty
    }
}

function Test-SettingsTab([IntPtr]$From, [IntPtr]$Parent, [int]$Control, [string]$Label, [switch]$Backwards) {
    $destination = [DashboardFixture]::GetDlgItem($Parent,$Control)
    [DashboardFixture]::CheckTabOrder($settings,$From,$destination,$Backwards.IsPresent,(!$env:PDW_TEST_UI_EVIDENCE))
    $null = Wait-For "$Label keyboard focus" { [DashboardFixture]::HasFocus($Parent,$Control) }
}

function Assert-AccessibleControl([IntPtr]$Parent, [int]$Control, [string]$Role, [string]$Name) {
    $handle = [DashboardFixture]::GetDlgItem($Parent,$Control)
    $roles = @{ List = 33; Edit = 42; Button = 43; CheckBox = 44 }
    $accessible = [DashboardFixture]::Accessible($handle)
    $state = $accessible.accState(0)
    $nameMatches = $accessible.accName(0) -like $Name
    if ($accessible.accRole(0) -ne $roles[$Role] -or !$nameMatches -or ($state -band 1) -or !($state -band 0x100000)) {
        throw "Control $Control must be a keyboard-accessible $Role named '$Name'. MSAA role $($accessible.accRole(0)); state $state; name matched: $nameMatches."
    }
}

function Check-SettingsEditor([int]$Action, [int]$Control, [string]$Label) {
    [DashboardFixture]::Click($body,$Action)
    $editor = Wait-For $Label { Find-Window $Control }
    $null = Wait-For "$Label modal" { [DashboardFixture]::Modal($settings,$editor) }
    Save-SyntheticWindow $editor "settings-$Label"
    [DashboardFixture]::Command($editor,2)
    $null = Wait-For "$Label closed" { -not (Find-Window $Control) -and [DashboardFixture]::HasFocus($body,$Action) }
}

function Save-SyntheticWindow([IntPtr]$Window, [string]$Name) {
    if (!$env:PDW_TEST_UI_EVIDENCE) { return }
    if (!$env:PDW_TEST_RTL_READY_FILE -or (Split-Path $Application.StartInfo.FileName) -ne (Split-Path $env:PDW_TEST_RTL_READY_FILE)) { throw 'Not a synthetic fixture' }
    $origin = [DashboardFixture]::Rect($Window)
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
        if ($theme -eq 'dark' -and $Name -in 'settings-general','settings-outputs-0','settings-publishing') {
            $radioIds = switch ($Name) {
                'settings-general' { 701,702 }
                'settings-outputs-0' { 1422,1423 }
                'settings-publishing' { 1402,1403 }
            }
            foreach ($control in $radioIds) {
                $radio = [DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($Window,$control))
                $bright = 0
                for ($row = $radio.top; $row -lt $radio.bottom; $row++) {
                    for ($column = $radio.left + ($radio.bottom - $radio.top) + 4; $column -lt $radio.right; $column++) {
                        if ($frame.GetPixel($column - $bounds.left,$row - $bounds.top).GetBrightness() -gt 0.65) { $bright++ }
                    }
                }
                if ($bright -lt 20) { throw "Dark radio label unreadable in $Name ($control)" }
            }
        }
    } finally {
        $frame.Dispose()
        if ($Name -like 'settings-*' -or $Name -like 'history*') { [DashboardFixture]::RestorePosition($Window,$origin) }
    }
}

$main = Wait-For 'main window' { Find-Window 0 }
if ($BeginCheck) {
    [DashboardFixture]::Command($main,311)
    $reception = Wait-For 'empty reception window' { Find-Window 2232 }
    $null = Wait-For 'empty session' { [DashboardFixture]::Text($reception,2232).Contains('No FLEX alpha fragments checked yet.') }
    [DashboardFixture]::Click($reception,2234)
    $null = Wait-For 'check begins at zero' { [DashboardFixture]::Text($reception,2232).Contains('New rows: 0') }
    [DashboardFixture]::Click($reception,2)
    $null = Wait-For 'check continues with dialog closed' { -not (Find-Window 2232) }
    [DashboardFixture]::Command($main,312)
    $reader = Wait-For 'reader before mock traffic' { Find-Window 2220 }
    $null = Wait-For 'empty reader focuses Refresh' {
        [DashboardFixture]::HasFocus($reader,2223) -and [DashboardFixture]::Text($reader,2226).Contains('No messages') -and
        ![DashboardFixture]::Enabled($reader,2237) -and ![DashboardFixture]::Enabled($reader,2238)
    }
    return
}
if ($CheckStarted) {
    $reader = Wait-For 'same reader after replay' { Find-Window 2220 }
    if (![DashboardFixture]::Text($reader,2226).Contains('No messages') -or [DashboardFixture]::Text($reader,2225)) {
        throw 'New arrivals replaced the active snapshot.'
    }
    [DashboardFixture]::Click($reader,2223)
    $null = Wait-For 'explicit refresh selects latest and keeps the result list hidden' {
        [DashboardFixture]::Text($reader,2226).Contains('Message 1 of 3') -and [DashboardFixture]::Text($reader,2225).Contains('PDW SYNTHETIC TEST') -and
        [DashboardFixture]::HasFocus($reader,2225) -and [DashboardFixture]::ReviewLayout($reader,$true)
    }
    [DashboardFixture]::Press([DashboardFixture]::GetDlgItem($reader,2225),0x1B)
    $null = Wait-For 'Escape closes the reader' { -not (Find-Window 2220) }
}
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
if ($Delivered) {
    if (![DashboardFixture]::Warnings($main)) { throw 'Warnings must be on by default' }
    [DashboardFixture]::Command($main,313)
    $null = Wait-For 'hide generated warnings' { ![DashboardFixture]::Warnings($main) }
}
if ($MixedPages) {
    $null = Wait-For 'three previous pagers plus two new, excluding the orphan' {
        [DashboardFixture]::Text($bar,0) -match 'Pagers in last 24 hours: 5 in [1-9][0-9]* min\.'
    }
    foreach ($visible in $false,$true,$false) {
        if ($visible -ne [DashboardFixture]::Warnings($main)) { throw 'Warning preference lost' }
        [DashboardFixture]::Command($main,307)
        $find = Wait-For 'review mixed pages' { Find-Window 2220 }
        [DashboardFixture]::Query($find,'WAITING')
        $null = Wait-For 'hide only missing-end annotation' {
            $detail = [DashboardFixture]::Text($find,2225)
            [DashboardFixture]::Text($find,2226).StartsWith('1 of 3 messages') -and $detail.Contains('WAITING') -and
                $detail.Contains('[Missing end]') -eq $visible
        }
        [DashboardFixture]::Query($find,'SYNTHETIC TEXT COMPLETE')
        $null = Wait-For 'mixed transport and page markers removed after delivery' {
            $detail = [DashboardFixture]::Text($find,2225)
            $detail.Contains('SYNTHETIC TEXT COMPLETE') -and $detail -notmatch 'Missing|Continuation|Incomplete|of 2 parts'
        }
        [DashboardFixture]::Click($find,2)
        $null = Wait-For 'closed synthetic review' { -not (Find-Window 2220) }
        [DashboardFixture]::Command($main,313)
        $null = Wait-For 'toggle existing warnings' { [DashboardFixture]::Warnings($main) -ne $visible }
    }
    return
}
if ($SplitMessages) {
    $null = Wait-For 'three complete pagers counted once across both panes' {
        [DashboardFixture]::Text($bar,0) -match 'Pagers in last 24 hours: 3 in [1-9][0-9]* min\. Yesterday: (No data|[0-3] in [1-9][0-9]* min)\. Yesterday vs day before: No data\.'
    }
}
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
    if ($width -eq 480) {
        [DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,304),0x28)
        $null = Wait-For 'compact Down reaches Find' { [DashboardFixture]::HasFocus($bar,307) }
        [DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,307),0x26)
        $null = Wait-For 'compact Up returns to Split' { [DashboardFixture]::HasFocus($bar,304) }
        [DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,304),0x1B)
    }
}
Assert-AccessibleControl $bar 304 'Button' 'Split, selected'
Assert-AccessibleControl $bar 307 'Button' 'Find'
[DashboardFixture]::Press($main,0x75)
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,304),0x27)
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,305),0x0D)
$null = Wait-For 'keyboard activation of monitor' {
    [DashboardFixture]::Layout($main,305) -and [DashboardFixture]::Text($bar,304) -ceq 'Split'
}
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,305),0x1B)
[DashboardFixture]::Press($main,0x7A)
$null = Wait-For 'F11 switches single panes' { [DashboardFixture]::Layout($main,306) }
if ($WithFilters) {
    [DashboardFixture]::Command($main,312)
    $reader = Wait-For 'filtered reader' { Find-Window 2220 }
    $null = Wait-For 'only the two matching complete messages, newest first' {
        [DashboardFixture]::Text($reader,2226).StartsWith('Filtered   /   Message 1 of 2') -and
        [DashboardFixture]::Text($reader,2225).Contains('SYNTHETIC TEXT COMPLETE')
    }
    [DashboardFixture]::Click($reader,2238)
    $null = Wait-For 'older filtered message' {
        [DashboardFixture]::Text($reader,2225).Contains('SYNTHETIC FLEX COMPLETE') -and ![DashboardFixture]::Enabled($reader,2238)
    }
    [DashboardFixture]::Click($reader,2)
    $null = Wait-For 'closed filtered reader' { -not (Find-Window 2220) }
}
[DashboardFixture]::Command($main,304)
$null = Wait-For 'back to split' { [DashboardFixture]::Layout($main,304) }
[DashboardFixture]::Click($bar,308)
$null = Wait-For 'covered panes' { [DashboardFixture]::Layout($main,308) -and [DashboardFixture]::Text($main,0).Contains('hidden') }
if ([DashboardFixture]::Enabled($bar,307) -or [DashboardFixture]::Enabled($bar,299)) { throw 'Review remained accessible under the cover' }
Assert-AccessibleControl $bar 308 'Button' 'Show text'
Save-SyntheticWindow $main 'covered'
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,308),0x24)
$null = Wait-For 'covered workspace keyboard focus' { [DashboardFixture]::HasFocus($bar,304) }
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,304),0x27)
$null = Wait-For 'covered monitor keyboard focus' { [DashboardFixture]::HasFocus($bar,305) }
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,305),0x27)
$null = Wait-For 'covered filtered keyboard focus' { [DashboardFixture]::HasFocus($bar,306) }
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,306),0x27)
$null = Wait-For 'covered review actions skipped' { [DashboardFixture]::HasFocus($bar,308) }
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,308),0x24)
$null = Wait-For 'Home focuses first action' { [DashboardFixture]::HasFocus($bar,304) }
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($bar,304),0x23)
$null = Wait-For 'End focuses last action' { [DashboardFixture]::HasFocus($bar,308) }
[DashboardFixture]::Command($main,311)
$reception = Wait-For 'reception details while covered' { Find-Window 2232 }
$null = Wait-For 'readable receiver summary' { [DashboardFixture]::HasFocus($reception,2232) -and [DashboardFixture]::Text($reception,2232).Contains('FLEX reception') }
[DashboardFixture]::Resize($reception,752,616)
[DashboardFixture]::Click($reception,2233)
$null = Wait-For 'refresh returns to summary' { [DashboardFixture]::HasFocus($reception,2232) }
$summary = [DashboardFixture]::Text($reception,2232)
Assert-AccessibleControl $reception 2232 'Edit' 'Session snapshot*'
$expectedJoins = 2 + [int][bool]$FilteredRepeat
$newPane = [int][bool]$FilteredRepeat
if ($SplitMessages -and !$summary.Contains("Repeated joins: $newPane already shown, $newPane first complete copy in a pane")) { throw 'Repeated join counts are missing or incorrect.' }
$expectedPartial = if ($Delivered) { 2 } else { 0 }
if ($summary -match 'SYNTHETIC|123456' -or ($SplitMessages -and !$summary.Contains("$expectedJoins joined   /   $expectedPartial incomplete"))) { throw 'Reception details exposed data or miscounted joins' }
$expectedAlpha = 4 + 3 * $ReusedPairs + 4 * [int][bool]$FilteredRepeat
if ($SplitMessages -and (!$summary.Contains("FLEX alpha checks: $expectedAlpha of $expectedAlpha passed (100.0%)") -or !$summary.Contains('not missed transmissions'))) {
    throw 'Reception details must distinguish verified fragments from all transmissions.'
}
if (!$summary.Contains('not a count of lost messages.') -or !$summary.Contains('Message pointers:') -or
    !$summary.Contains("Reused numbers: $ReusedPairs changed starts, $ReusedPairs rechecked, $ReusedPairs pairs verified") -or
    !$summary.Contains('Expired: 0 prefixes, 0 lone tails, 0 chains with gaps') -or
    !$summary.Contains('Other incomplete rows: 0') -or !$summary.Contains("Two-word repairs using both checks: $PairRepairs") -or
    !$summary.Contains("Final words repaired using both checks: $([int][bool]$SignatureRepairs)") -or
    !$summary.Contains("(layout only: $([int][bool]$SignatureRepairs))") -or
    ($SplitMessages -and (!$summary.Contains('First parts: 1   /   Later parts: 1   /   Sets completed: 1') -or
        !$summary.Contains("Whole-message check: $SignatureRepairs repairs, 0 conflicts") -or !$summary.Contains('0 blocks dropped')))) {
    throw 'Incomplete reception details or incorrect numbered-message totals.'
}
Save-SyntheticWindow $reception 'reception'
$buttonRow = [DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($reception,2234))
$priorRight = [int]::MinValue
foreach ($control in 2234,2235,2233,2) {
    $bounds = [DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($reception,$control))
    if (![DashboardFixture]::Within($reception,$control) -or $bounds.left -le $priorRight -or $bounds.top -ne $buttonRow.top -or
        $bounds.bottom -ne $buttonRow.bottom -or $bounds.bottom - $bounds.top -lt 44 -or
        [Math]::Abs(($bounds.right - $bounds.left) - ($buttonRow.right - $buttonRow.left)) -gt 1) {
        throw 'Reception commands must be aligned, evenly sized and at least 44 pixels high.'
    }
    $priorRight = $bounds.right
}
if ($CheckStarted) {
    if (!$summary.StartsWith('Running check') -or !$summary.Contains('New rows: 3   /   Joined: 2   /   Incomplete: 0') -or
        !$summary.Contains('FLEX fragments: 1 matched, 3 repaired, 0 failed') -or !$summary.Contains('Audio blocks: 0 dropped, 0 discarded')) {
        throw 'The timed check missed synthetic activity while the dialog was closed.'
    }
} else {
    if ([DashboardFixture]::Enabled($reception,2235)) { throw 'Clear check enabled with no check' }
    Assert-AccessibleControl $reception 2234 'Button' 'Start check'
    [DashboardFixture]::Click($reception,2234)
    $null = Wait-For 'zero baseline for new check' {
        [DashboardFixture]::Text($reception,2232).Contains('New rows: 0   /   Joined: 0   /   Incomplete: 0')
    }
}
Assert-AccessibleControl $reception 2234 'Button' 'Finish check'
Assert-AccessibleControl $reception 2235 'Button' 'Clear check'
[DashboardFixture]::Click($reception,2234)
$null = Wait-For 'finish reception check' { [DashboardFixture]::Text($reception,2232).StartsWith('Finished check') }
Assert-AccessibleControl $reception 2234 'Button' 'New check'
Save-SyntheticWindow $reception 'reception-check'
[DashboardFixture]::Click($reception,2234)
$null = Wait-For 'new check excludes old rows' { [DashboardFixture]::Text($reception,2232).Contains('New rows: 0') -and [DashboardFixture]::Text($reception,2232).StartsWith('Running check') }
[DashboardFixture]::Click($reception,2235)
$null = Wait-For 'clear keeps session results and focus' {
    $cleared = [DashboardFixture]::Text($reception,2232)
    $cleared.StartsWith('Message feed') -and ![DashboardFixture]::Enabled($reception,2235) -and [DashboardFixture]::HasFocus($reception,2232) -and
        (!$SplitMessages -or $cleared.Contains("$expectedJoins joined   /   $expectedPartial incomplete"))
}
[DashboardFixture]::Click($reception,2)
$null = Wait-For 'return to privacy action' { -not (Find-Window 2232) -and [DashboardFixture]::HasFocus($bar,308) }
[DashboardFixture]::Command($main,307)
[DashboardFixture]::Command($main,312)
[DashboardFixture]::Command($main,299)
[DashboardFixture]::Command($main,300)
[DashboardFixture]::Command($main,308)
$null = Wait-For 'restored panes' { [DashboardFixture]::Layout($main,304) -and [DashboardFixture]::Enabled($bar,307) }
if (Find-Window 2220) { throw 'Privacy cover allowed access to a message snapshot' }
[DashboardFixture]::Click($bar,307)
$find = Wait-For 'scrollback search' { Find-Window 2220 }
foreach ($size in @(@(510,525),@(660,580),@(920,580))) {
    $scale = [DashboardFixture]::GetDpiForWindow($find) / 96.0
    $desired = [int]($size[0] * $scale)
    [DashboardFixture]::Resize($find,$desired,[int]($size[1] * $scale))
    $outer = [DashboardFixture]::Rect($find)
    $refresh = [DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($find,2223))
    if ($outer.right - $outer.left -gt $desired) {
        throw "Find requested $desired px, got $($outer.right-$outer.left) px. Refresh height: $($refresh.bottom-$refresh.top) px."
    }
    $null = Wait-For "find layout at $($size[0])" { [DashboardFixture]::ReviewLayout($find,$false) }
    if ($size[0] -eq 510) { Save-SyntheticWindow $find 'find-compact' }
}
Assert-AccessibleControl $find 2220 'Edit' 'Find in recent messages'
Assert-AccessibleControl $find 2224 'List' 'Results, newest first'
Assert-AccessibleControl $find 2225 'Edit' 'Message detail'
[DashboardFixture]::Query($find,'test string that is not in this fixture')
$null = Wait-For 'no search results' { [DashboardFixture]::Text($find,2226).StartsWith('0 of ') -and ![DashboardFixture]::Enabled($find,2236) }
if ($ReviewOnly) {
    if ($SplitMessages) {
        [DashboardFixture]::Query($find,'synthetic')
        $null = Wait-For 'monitor starts with the newest control, then both joined messages' {
            [DashboardFixture]::Text($find,2226).StartsWith('3 of 3 messages') -and [DashboardFixture]::Text($find,2225).Contains('PDW SYNTHETIC TEST')
        }
        Assert-AccessibleControl $find 2236 'Button' 'Read message'
        [DashboardFixture]::Focus($find,[DashboardFixture]::GetDlgItem($find,2224))
        [DashboardFixture]::Press([DashboardFixture]::GetDlgItem($find,2224),0x0D)
        $null = Wait-For 'Enter reads the selected message' {
            [DashboardFixture]::HasFocus($find,2225) -and [DashboardFixture]::Text($find,2226).Contains('Message 1 of 3   /   Text 150%') -and
            ![DashboardFixture]::Enabled($find,2237) -and [DashboardFixture]::ReviewLayout($find,$true)
        }
        Assert-AccessibleControl $find 2225 'Edit' 'Message detail'
        Assert-AccessibleControl $find 2238 'Button' 'Older'
        Assert-AccessibleControl $find 2236 'Button' 'Results'
        Assert-AccessibleControl $find 2239 'Button' 'Smaller'
        Assert-AccessibleControl $find 2240 'Button' 'Larger'
        [DashboardFixture]::Click($find,2238)
        $null = Wait-For 'older joined text' { [DashboardFixture]::Text($find,2225).Contains('SYNTHETIC TEXT COMPLETE') }
        Assert-AccessibleControl $find 2237 'Button' 'Newer'
        [DashboardFixture]::Click($find,2238)
        $null = Wait-For 'oldest result does not wrap' {
            [DashboardFixture]::Text($find,2225).Contains('SYNTHETIC FLEX COMPLETE') -and ![DashboardFixture]::Enabled($find,2238)
        }
        [DashboardFixture]::Resize($find,[int](510*$scale),[int](525*$scale))
        $null = Wait-For 'compact reader' { [DashboardFixture]::ReviewLayout($find,$true) }
        $original = [DashboardFixture]::Text($find,2225)
        $lines = [DashboardFixture]::DetailLines($find)
        foreach ($zoom in 175,200,225,250) {
            [DashboardFixture]::Click($find,2240)
            $null = Wait-For "larger $zoom%" { [DashboardFixture]::Text($find,2226).EndsWith("Text $zoom%") }
        }
        if ([DashboardFixture]::Enabled($find,2240) -or [DashboardFixture]::DetailLines($find) -le $lines -or
            [DashboardFixture]::Text($find,2225) -cne $original) { throw 'Zoom did not reflow the same complete message' }
        $accessible = [DashboardFixture]::Accessible([DashboardFixture]::GetDlgItem($find,2225))
        if (!($accessible.accState(0) -band 0x40) -or $accessible.accValue(0) -cne $original) {
            throw 'The read-only accessible value must match the displayed synthetic message'
        }
        if ($CheckStarted) {
            $baseline = [DashboardFixture]::GetGuiResources($Application.Handle,0)
            [DashboardFixture]::ExerciseReader($find)
            $after = [DashboardFixture]::GetGuiResources($Application.Handle,0)
            if (!$baseline -or !$after -or $after -gt $baseline + 3 -or ![DashboardFixture]::Text($find,2226).EndsWith('Text 250%')) {
                throw "Check reader font lifetime after 80 resizes: $baseline to $after GDI objects"
            }
            Write-Output "80 reader text size changes: $baseline to $after GDI objects"
        }
        Save-SyntheticWindow $find 'reader-large'
        foreach ($zoom in 225,200,175,150,125,100) {
            [DashboardFixture]::Click($find,2239)
            $null = Wait-For "smaller $zoom%" { [DashboardFixture]::Text($find,2226).EndsWith("Text $zoom%") }
        }
        if ([DashboardFixture]::Enabled($find,2239)) { throw 'Reader below minimum size' }
        [DashboardFixture]::Click($find,2237)
        $null = Wait-For 'newer result keeps text size' { [DashboardFixture]::Text($find,2226).Contains('Message 2 of 3   /   Text 100%') }
        [DashboardFixture]::Click($find,2236)
        $null = Wait-For 'results retain the same selection, focus and query' {
            [DashboardFixture]::HasFocus($find,2224) -and [DashboardFixture]::Text($find,2225).Contains('SYNTHETIC TEXT COMPLETE') -and
            [DashboardFixture]::Text($find,2220) -ceq 'synthetic' -and [DashboardFixture]::ReviewLayout($find,$false)
        }
        if ($CheckStarted) {
            [DashboardFixture]::Query($find,'synthetic flex')
            [DashboardFixture]::Click($find,2236)
            $null = Wait-For 'Read uses the new query without a debounce wait' {
                [DashboardFixture]::Text($find,2226).Contains('Message 1 of 1') -and [DashboardFixture]::Text($find,2225).Contains('SYNTHETIC FLEX COMPLETE') -and
                ![DashboardFixture]::Enabled($find,2237) -and ![DashboardFixture]::Enabled($find,2238)
            }
            [DashboardFixture]::Click($find,2236)
            $null = Wait-For 'one selected result' { [DashboardFixture]::HasFocus($find,2224) }
            [DashboardFixture]::Query($find,'synthetic')
            $null = Wait-For 'search restored after debounce' { [DashboardFixture]::Text($find,2226).StartsWith('3 of 3 messages') }
        }
        [DashboardFixture]::Resize($find,[int](920*$scale),[int](580*$scale))
        if ($FilteredRepeat) {
            [DashboardFixture]::Query($find,'synthetic flex')
            $null = Wait-For 'monitor retains the first unfiltered join only' {
                [DashboardFixture]::Text($find,2226).StartsWith('1 of 3 messages') -and [DashboardFixture]::Text($find,2225).Contains('0123458')
            }
            [DashboardFixture]::Query($find,'synthetic')
        }
        [DashboardFixture]::Click($find,2221)
        if ($WithFilters) {
            $null = Wait-For 'lower pane starts with the newer join and excludes the control' {
                [DashboardFixture]::Text($find,2226).StartsWith('2 of 2 messages') -and [DashboardFixture]::Text($find,2225).Contains('SYNTHETIC TEXT COMPLETE')
            }
            [DashboardFixture]::Query($find,'synthetic flex')
            $null = Wait-For 'lower pane retains the older join exactly once' {
                [DashboardFixture]::Text($find,2226).StartsWith('1 of 2 messages') -and [DashboardFixture]::Text($find,2225).Contains('SYNTHETIC FLEX COMPLETE')
            }
            if ($FilteredRepeat -and ![DashboardFixture]::Text($find,2225).Contains('0123456')) { throw 'Filtered pane must retain the first eligible recipient, not the unfiltered or repeated copy.' }
        } else {
            $null = Wait-For 'lower pane stays empty without filters' { [DashboardFixture]::Text($find,2226).StartsWith('0 of 0 messages') }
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
$null = Wait-For 'owned Settings dialog with initial controls and keyboard focus' {
    [DashboardFixture]::HasFocus($settings,2100) -and [DashboardFixture]::Modal($main,$settings) -and
        [DashboardFixture]::SettingsLayout($settings,3) -and
        [DashboardFixture]::Enabled([DashboardFixture]::GetDlgItem($settings,2111),2106)
}
$tabs = [DashboardFixture]::GetDlgItem($settings,2100)
$body = [DashboardFixture]::GetDlgItem($settings,2111)
Assert-AccessibleControl $settings 2103 'Edit' 'Search (Ctrl+F)'
Assert-AccessibleControl $body 2106 'CheckBox' 'Start PDW with Windows'
Assert-AccessibleControl $body 2200 'Button' 'General behaviour*'
$pages = 'General','Appearance','Display','Decoder','Signal & radio','Filters','Data outputs','Health & diagnostics','About me'
$counts = 3,2,4,1,5,1,7,4,3
$heights = @()
foreach ($page in 0..8) {
    if ($page) { [DashboardFixture]::Press($tabs,39) }
    $null = Wait-For "Page layout: $($pages[$page])" {
        [DashboardFixture]::Text($settings,2101) -ceq $pages[$page] -and
            [DashboardFixture]::Modal($main,$settings) -and [DashboardFixture]::SettingsLayout($settings,$counts[$page])
    }
    $bounds = [DashboardFixture]::Rect($settings)
    $heights += $bounds.bottom - $bounds.top
    Save-SyntheticWindow $settings "settings-$page"
    if (!$page) {
        [DashboardFixture]::Click($body,2106)
        Wait-SettingsDraft $settings $true
        [DashboardFixture]::Click($settings,2104)
        Wait-SettingsDraft $settings $false
        $null = Wait-For 'tabs focused after Revert' { [DashboardFixture]::HasFocus($settings,2100) }
        $searchBox = [DashboardFixture]::GetDlgItem($settings,2103)
        Test-SettingsTab $tabs $settings 2103 'search'
        Test-SettingsTab $searchBox $settings 2100 'return to tabs' -Backwards
        Test-SettingsTab $tabs $settings 2103 'return to search'
        Test-SettingsTab $searchBox $body 2106 'startup'
        Test-SettingsTab ([DashboardFixture]::GetDlgItem($body,2106)) $body 2200 'first action'
        [DashboardFixture]::Press([DashboardFixture]::GetDlgItem($body,2200),13)
        $editor = Wait-For 'general options' { Find-Window 650 }
        $null = Wait-For 'general editor owned by Settings with Cancel ready' {
            [DashboardFixture]::Modal($settings,$editor) -and [DashboardFixture]::Enabled($editor,2) -and
                [DashboardFixture]::GetDlgItem($editor,684) -ne [IntPtr]::Zero
        }
        if (([DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($editor,684))).right -
            ([DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($editor,684))).left -lt 28) { throw 'Duplicate timer too narrow' }
        Save-SyntheticWindow $editor 'settings-general'
        [DashboardFixture]::Click($editor,2)
        $null = Wait-For 'general action focus restored' { [DashboardFixture]::HasFocus($body,2200) }
        [DashboardFixture]::Click($body,2201)
        $logging = Wait-For 'monitor log editor' { Find-Window 610 }
        $null = Wait-For 'log editor ready' { [DashboardFixture]::Modal($settings,$logging) -and [DashboardFixture]::Enabled($logging,611) }
        if ([DashboardFixture]::Text($logging,611) -cne 'fixture-existing.log') { throw 'Monitor log editor lost the saved name.' }
        Save-SyntheticWindow $logging 'settings-logging'
        [DashboardFixture]::SetLogName($logging,('a' * 257))
        [DashboardFixture]::Click($logging,1)
        $warning = Wait-For 'oversized log name rejected' {
            $popup = [DashboardFixture]::Popup($logging)
            if ($popup -ne [IntPtr]::Zero -and [DashboardFixture]::Text($popup,0) -ceq 'PDW Logging') { $popup }
        }
        $dismiss = Wait-For 'log warning button' {
            if ([DashboardFixture]::Enabled($warning,2)) { 2 } elseif ([DashboardFixture]::Enabled($warning,1)) { 1 }
        }
        [DashboardFixture]::Click($warning,$dismiss)
        $null = Wait-For 'log validation returns to the editor' { [DashboardFixture]::Modal($settings,$logging) }
        [DashboardFixture]::SetLogName($logging,'fixture-existing.log')
        [DashboardFixture]::Click($logging,1)
        $null = Wait-For 'log destination accepted' { -not (Find-Window 610) -and [DashboardFixture]::HasFocus($body,2201) }
        [DashboardFixture]::Click($body,2201)
        $logging = Wait-For 'saved log editor' { Find-Window 610 }
        $null = Wait-For 'saved log name restored' { [DashboardFixture]::Text($logging,611) -ceq 'fixture-existing.log' }
        [DashboardFixture]::Click($logging,610)
        $null = Wait-For 'log field disabled' { ![DashboardFixture]::Enabled($logging,611) }
        [DashboardFixture]::Click($logging,1)
        $null = Wait-For 'logging disabled without opening a file' { -not (Find-Window 610) -and [DashboardFixture]::HasFocus($body,2201) }
    }
    if ($page -eq 1) {
        [DashboardFixture]::Select($body,2108,0)
        Wait-SettingsDraft $settings $true
    }
    if ($page -eq 2) {
        if (![DashboardFixture]::Enabled($settings,2104)) { throw 'Draft lost changing pages' }
        [DashboardFixture]::Click($settings,2104)
        Wait-SettingsDraft $settings $false
        Check-SettingsEditor 2201 814 'columns'
        Check-SettingsEditor 2202 890 'scrollback'
        Check-SettingsEditor 2203 1000 'tray'
    }
    if ($page -eq 3) { Check-SettingsEditor 2200 651 'decoder' }
    if ($page -eq 5) {
        [DashboardFixture]::Click($body,2200)
        $directory = Wait-For 'directory editor' { Find-Window 1520 }
        $null = Wait-For 'directory within work area with its dynamic tabs ready' {
            [DashboardFixture]::Modal($settings,$directory) -and [DashboardFixture]::Within($directory,2114) -and
                [DashboardFixture]::DirectoryPage($directory,0)
        }
        $directoryTabs = [DashboardFixture]::GetDlgItem($directory,2114)
        [DashboardFixture]::Focus($directory,$directoryTabs)
        foreach ($section in 0..2) {
            if ($section) { [DashboardFixture]::Press($directoryTabs,39) }
            $null = Wait-For "directory page $section" { [DashboardFixture]::DirectoryPage($directory,$section) }
            Save-SyntheticWindow $directory "settings-directory-$section"
        }
        [DashboardFixture]::Focus($directory,[DashboardFixture]::GetDlgItem($directory,1))
        $null = Wait-For 'directory Close control visible on keyboard focus' { [DashboardFixture]::Within($directory,1) }
        [DashboardFixture]::Command($directory,2)
        $null = Wait-For 'directory dismissed' { -not (Find-Window 1520) }
    }
    if ($page -eq 6) {
        Check-SettingsEditor 2200 1221 'email'
        Check-SettingsEditor 2201 1340 'notifications'
        Check-SettingsEditor 2202 1320 'transfer'
        Check-SettingsEditor 2203 1400 'publishing'
        Check-SettingsEditor 2205 1560 'dashboard'
        Check-SettingsEditor 2206 1620 'gateway'
        [DashboardFixture]::Click($body,2204)
        $outputs = Wait-For 'data outputs editor' { Find-Window 1427 }
        $null = Wait-For 'output editor modal' { [DashboardFixture]::Modal($settings,$outputs) }
        $outputTabs = [DashboardFixture]::GetDlgItem($outputs,1427)
        [DashboardFixture]::Focus($outputs,$outputTabs)
        foreach ($section in 0..4) {
            if ($section) { [DashboardFixture]::Press($outputTabs,39) }
            $null = Wait-For "output page $section without overlapping controls" { [DashboardFixture]::OutputPage($outputs,$section) }
            Save-SyntheticWindow $outputs "settings-outputs-$section"
        }
        [DashboardFixture]::Click($outputs,1509)
        $health = Wait-For 'delivery health' { Find-Window 1500 }
        $null = Wait-For 'health owned by outputs' { [DashboardFixture]::Modal($outputs,$health) }
        Save-SyntheticWindow $health 'settings-health'
        [DashboardFixture]::Command($health,2)
        $null = Wait-For 'output editor active' { -not (Find-Window 1500) -and [DashboardFixture]::Modal($settings,$outputs) }
        [DashboardFixture]::Command($outputs,2)
        $null = Wait-For 'output editor dismissed' { -not (Find-Window 1427) }
    }
}
if ($heights[3] -ge $heights[6]) { throw 'Single-action and seven-action pages have the same oversized frame' }
if ([DashboardFixture]::Text($settings,2102) -cne "$version  /  $platform") { throw 'Settings build identity mismatch' }
[DashboardFixture]::SettingsQuery($settings,'e')
$null = Wait-For 'many results' { [DashboardFixture]::GetDlgItem($body,2215) -ne [IntPtr]::Zero }
[DashboardFixture]::Focus($settings,[DashboardFixture]::GetDlgItem($body,2200))
[DashboardFixture]::Press([DashboardFixture]::GetDlgItem($body,2200),35)
$null = Wait-For 'last result scrolls into view' { [DashboardFixture]::Within($body,2215) -or ![DashboardFixture]::Within($body,2200) }
[DashboardFixture]::Focus($settings,[DashboardFixture]::GetDlgItem($body,2200))
$null = Wait-For 'keyboard returns to first result' { [DashboardFixture]::Within($body,2200) }
[DashboardFixture]::SettingsQuery($settings,'not-a-setting-1234')
$null = Wait-For 'empty search state' { [DashboardFixture]::Text($settings,2102).StartsWith('No matching') }
[DashboardFixture]::SettingsQuery($settings,'backup')
$null = Wait-For 'backup result' { [DashboardFixture]::Text($body,2200).Contains('Backup') }
[DashboardFixture]::Click($body,2200)
$backup = Wait-For 'backup settings' { Find-Window 1512 }
$null = Wait-For 'backup modal' { [DashboardFixture]::Modal($settings,$backup) }
Save-SyntheticWindow $backup 'settings-backup'
[DashboardFixture]::Command($backup,2)
$null = Wait-For 'backup dismissed' { -not (Find-Window 1512) }
[DashboardFixture]::SettingsQuery($settings,'GitHub')
$null = Wait-For 'updates result' { [DashboardFixture]::Text($body,2200).Contains('Updates and versions') }
[DashboardFixture]::Click($body,2200)
$updates = Wait-For 'updates module' { Find-Window 1801 }
$null = Wait-For 'updates module initialization' {
    [DashboardFixture]::Modal($settings,$updates) -and [DashboardFixture]::Text($updates,1807).Length -gt 0
}
if ([DashboardFixture]::Enabled($updates,1805) -or [DashboardFixture]::Enabled($updates,1806) -or
    ![DashboardFixture]::Text($updates,1807).Contains('Portable') -or ![DashboardFixture]::Text($updates,1800).Contains($version)) {
    throw 'A portable test copy must not check GitHub or update the registered installation.'
}
foreach ($control in 1800,1801,1802,1803,1804,1805,1806,1807,1) {
    if (![DashboardFixture]::Within($updates,$control)) { throw "Updates control $control is clipped" }
}
Save-SyntheticWindow $updates 'settings-updates'
[DashboardFixture]::Command($updates,2)
$null = Wait-For 'updates dismissed' { -not (Find-Window 1801) }
[DashboardFixture]::SettingsQuery($settings,'')
$null = Wait-For 'search restores tab' { [DashboardFixture]::Text($settings,2101) -ceq 'About me' }
[DashboardFixture]::Press($tabs,27)
$null = Wait-For 'Settings closed' { -not (Find-Window 2100) }
[DashboardFixture]::Command($main,282)
$settings = Wait-For 'radio shortcut' { Find-Window 2100 }
$null = Wait-For 'radio shortcut selected' {
    [DashboardFixture]::HasFocus($settings,2100) -and [DashboardFixture]::Text($settings,2101) -ceq 'Signal & radio' -and
        [DashboardFixture]::SettingsLayout($settings,5)
}
[DashboardFixture]::Click([DashboardFixture]::GetDlgItem($settings,2111),2200)
$radio = Wait-For 'radio editor' { Find-Window 1370 }
$null = Wait-For 'radio modal' { [DashboardFixture]::Modal($settings,$radio) }
Save-SyntheticWindow $radio 'settings-radio'
[DashboardFixture]::Command($radio,2)
$null = Wait-For 'radio dismissed and Settings Close ready' {
    -not (Find-Window 1370) -and [DashboardFixture]::Modal($main,$settings) -and [DashboardFixture]::Enabled($settings,2)
}
[DashboardFixture]::Click($settings,2)
$null = Wait-For 'radio settings closed' { -not (Find-Window 2100) }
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
$null = Wait-For 'history initial view' { [DashboardFixture]::HasFocus($history,1546) -and [DashboardFixture]::Modal($dashboard,$history) }
[DashboardFixture]::CheckHistory($history,$false)
[DashboardFixture]::Resize($history,590,590)
[DashboardFixture]::CheckHistory($history,$false)
$narrow = [DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($history,1547))
if ($narrow.top -le [DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($history,1546)).bottom) { throw 'Compact history filters must wrap.' }
[DashboardFixture]::CheckHistoryScroll($history)
Save-SyntheticWindow $history 'history-compact'
[DashboardFixture]::Resize($history,1040,748)
[DashboardFixture]::CheckHistory($history,$false)
if ([DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($history,1547)).top -ne [DashboardFixture]::Rect([DashboardFixture]::GetDlgItem($history,1546)).top) { throw 'Wide history filters should share one row.' }
[DashboardFixture]::Select($history,2228,2)
[DashboardFixture]::Select($history,2229,1)
$null = Wait-For 'empty filtered history' { [DashboardFixture]::Text($history,1553).Contains('0 matching messages') }
Assert-AccessibleControl $history 1549 Button 'Refresh'
Save-SyntheticWindow $history 'history'
function Open-HistoryStorage {
    [DashboardFixture]::Click($history,2243)
    $editor = Wait-For 'history storage' { Find-Window 1545 }
    $null = Wait-For 'modal history storage' { [DashboardFixture]::Modal($history,$editor) -and [DashboardFixture]::HasFocus($editor,1540) }
    return $editor
}
function Close-HistoryStorage([int]$Action) {
    [DashboardFixture]::Click($storage,$Action)
    $null = Wait-For 'return to history storage action' { -not (Find-Window 1545) -and [DashboardFixture]::HasFocus($history,2243) }
}
$storage = Open-HistoryStorage
[DashboardFixture]::CheckHistory($storage,$true)
Assert-AccessibleControl $storage 1540 CheckBox 'Enable local history'
Assert-AccessibleControl $storage 1545 Button 'Apply'
$originalPath = [DashboardFixture]::Text($storage,1543)
if ($originalPath -cne 'pdw-history.sqlite3' -or [DashboardFixture]::Text($storage,1542) -cne '30') { throw 'Unexpected isolated storage defaults.' }
Save-SyntheticWindow $storage 'history-storage'
[DashboardFixture]::SetHistoryField($storage,1542,'0')
[DashboardFixture]::Click($storage,1545)
$null = Wait-For 'invalid retention focus' { [DashboardFixture]::Text($storage,1555).Contains('1 to 3650') -and [DashboardFixture]::HasFocus($storage,1542) }
[DashboardFixture]::SetHistoryField($storage,1542,'31')
[DashboardFixture]::SetHistoryField($storage,1543,'   ')
[DashboardFixture]::Click($storage,1545)
$null = Wait-For 'blank path validation' { [DashboardFixture]::Text($storage,1555).Contains('Enter a database path') -and [DashboardFixture]::HasFocus($storage,1543) }
[DashboardFixture]::SetHistoryField($storage,1543,('a' * 512))
[DashboardFixture]::Click($storage,1545)
$null = Wait-For 'overlong path not silently clipped' { [DashboardFixture]::Text($storage,1555).Contains('too long') -and [DashboardFixture]::HasFocus($storage,1543) }
[DashboardFixture]::SetHistoryField($storage,1543,'alternate-fixture.sqlite3')
[DashboardFixture]::Click($storage,1554)
$null = Wait-For 'purge refuses the wrong database' { [DashboardFixture]::Text($storage,1555).Contains('before purging') }
Close-HistoryStorage 2
$storage = Open-HistoryStorage
if ([DashboardFixture]::Text($storage,1543) -cne $originalPath -or [DashboardFixture]::Text($storage,1542) -cne '30') { throw 'Cancel retained storage drafts.' }
[DashboardFixture]::SetHistoryField($storage,1542,'31')
Close-HistoryStorage 1545
$storage = Open-HistoryStorage
if ([DashboardFixture]::Text($storage,1543) -cne $originalPath -or [DashboardFixture]::Text($storage,1542) -cne '31') { throw 'Retention change did not persist.' }
Close-HistoryStorage 2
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
if ($page.PSObject.Properties['review']) { throw 'Legacy API unexpectedly opted into a review.' }
$pinned = Invoke-RestMethod -Uri "$base/api/v1/messages?review=start&hours=24" -TimeoutSec 5 -MaximumRedirection 0
if ($pinned.review -notmatch '^0\.0\.\d+$' -or $pinned.total -ne 0) { throw 'Unexpected empty review marker.' }
$resumed = Invoke-RestMethod -Uri "$base/api/v1/messages?review=$($pinned.review)&hours=24" -TimeoutSec 5 -MaximumRedirection 0
if ($resumed.review -cne $pinned.review -or $resumed.total -ne 0) { throw 'Review changed between requests.' }
[DashboardFixture]::Click($dashboard, 1560)
$null = Wait-For 'unsaved change disables launch' { -not [DashboardFixture]::Enabled($dashboard, 1563) }
[DashboardFixture]::Click($dashboard, 1562)
[DashboardFixture]::Click($dashboard, 1)
$null = Wait-For 'dashboard closed' { -not (Find-Window 1565) }
