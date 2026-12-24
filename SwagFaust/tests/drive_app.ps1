# Runs the standalone app, types and clicks in it by posting messages to its window, and saves screenshots.
# It doesn't use the real keyboard and mouse. powershell -File drive_app.ps1 <exe> <folder for the screenshots>
param([string]$Exe, [string]$Out)

Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Collections.Generic; using System.Drawing; using System.Runtime.InteropServices; using System.Text;
public static class Win {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h, EnumProc p, IntPtr l);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int hh, bool r);
  public struct RECT { public int L, T, R, B; }
  public static string ClassOf(IntPtr h) { var s = new StringBuilder(256); GetClassName(h, s, 256); return s.ToString(); }
  public static List<IntPtr> Top(int pid) { var l = new List<IntPtr>(); EnumWindows((h, x) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid && IsWindowVisible(h)) l.Add(h); return true; }, IntPtr.Zero); return l; }
  public static IntPtr Child(IntPtr top, string cls) { IntPtr f = IntPtr.Zero; EnumChildWindows(top, (h, x) => { if (ClassOf(h).StartsWith(cls)) { f = h; return false; } return true; }, IntPtr.Zero); return f; }
  public static string Children(IntPtr top) { var s = ""; EnumChildWindows(top, (h, x) => { RECT r; GetWindowRect(h, out r); s += ClassOf(h) + " " + (r.R - r.L) + "x" + (r.B - r.T) + "; "; return true; }, IntPtr.Zero); return s; }
  public static RECT Rect(IntPtr h) { RECT r; GetWindowRect(h, out r); return r; }
  public static void Shot(IntPtr h, string file) { RECT r; GetWindowRect(h, out r); using (var b = new Bitmap(r.R - r.L, r.B - r.T)) { using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); PrintWindow(h, dc, 2); g.ReleaseHdc(dc); } b.Save(file); } }
  public static void Key(IntPtr h, int vk) { PostMessage(h, 0x100, (IntPtr) vk, (IntPtr) 1); PostMessage(h, 0x101, (IntPtr) vk, unchecked((IntPtr) (long) 0xC0000001)); System.Threading.Thread.Sleep(60); }
  public static void Click(IntPtr h, int x, int y) { var p = (IntPtr) ((y << 16) | x); PostMessage(h, 0x200, IntPtr.Zero, p); PostMessage(h, 0x201, (IntPtr) 1, p); PostMessage(h, 0x202, IntPtr.Zero, p); }
}
'@
[Win]::SetProcessDPIAware() | Out-Null

$process = Start-Process $Exe -ArgumentList '--no-io' -PassThru
Start-Sleep 3
$top = [Win]::Top($process.Id) | Where-Object { [Win]::Child($_, 'Scintilla') -ne [IntPtr]::Zero } | Select-Object -First 1

if (-not $top) {
  'No editor window found'
  [Win]::Top($process.Id) | ForEach-Object { [Win]::ClassOf($_) + ': ' + [Win]::Children($_) }
  Stop-Process -Id $process.Id
  exit 1
}

$sci = [Win]::Child($top, 'Scintilla')
$plug = [Win]::Child($top, 'IPlugWndClass')
'windows: ' + [Win]::Children($top)

function Send([int]$msg, $w = 0, $l = 0) { [Win]::SendMessage($sci, $msg, [IntPtr]$w, [IntPtr]$l).ToInt64() }
function Compile-Code { $r = [Win]::Rect($plug); [Win]::Click($plug, ($r.R - $r.L) - 60, [int](($r.B - $r.T) * 22 / 680)); Start-Sleep -Milliseconds 1500 }

[Win]::Shot($top, "$Out\1-start.png")

# Type at the end of the code, through the message queue, like a keyboard
Send 2318 | Out-Null # SCI_DOCUMENTEND
$before = Send 2006  # SCI_GETLENGTH
foreach ($vk in 0x58, 0x20, 0x31, 0x08, 0x0D) { [Win]::Key($sci, $vk) } # x, space, 1, backspace, enter
Start-Sleep -Milliseconds 500
"typed: length $before -> $(Send 2006)"

# Autocomplete of a library
foreach ($vk in 0x46, 0x49, 0xBE, 0x4C, 0x4F) { [Win]::Key($sci, $vk) } # fi.lo
Start-Sleep -Milliseconds 700
"autocomplete is shown: $(Send 2102)"
$popup = [Win]::Top($process.Id) | Where-Object { [Win]::ClassOf($_) -like 'ListBoxX*' } | Select-Object -First 1
if ($popup) { [Win]::Shot($popup, "$Out\2-autocomplete.png") }
[Win]::Key($sci, 0x1B)
Start-Sleep -Milliseconds 200

# What was typed is an error
Compile-Code
[Win]::Shot($top, "$Out\3-error.png")

# Undo it all, which is also possible after compiling
for ($i = 0; $i -lt 20 -and (Send 2174); $i++) { Send 2176 | Out-Null }
"after undo: length $(Send 2006)"
Compile-Code
[Win]::Shot($top, "$Out\4-fixed.png")

$process.Refresh()
"still running: $(-not $process.HasExited), $([int]($process.WorkingSet64 / 1MB)) MB"
[Win]::PostMessage($top, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
$closed = $process.WaitForExit(5000)
"closed: $closed, exit code $($process.ExitCode)"
if (-not $closed) { Stop-Process -Id $process.Id }
