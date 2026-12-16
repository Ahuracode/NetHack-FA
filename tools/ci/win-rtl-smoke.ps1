# NetHack-FA: headless-ish RTL rendering smoke test for NetHackW.exe (CI).
#
# Starts the NH_L10N build with the Persian test catalog
# (tools/l10n/testdata/rtl-fa.po) and NETHACKW_RTL_SELFTEST, which makes the
# game drive its own message/menu/text/yn/getlin windows and save BMP
# captures plus selftest.txt (see win/win32/mhselftest.c).  This script only
# supervises: it dismisses start-up message boxes (logging their text),
# enforces a timeout, converts the BMPs to PNG and fails if the selftest
# did not finish.
param(
    [string]$Bin = "binary",
    [string]$Out = "rtl-shots",
    [int]$TimeoutSec = 180
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

New-Item -ItemType Directory -Force $Out | Out-Null
$outAbs = (Resolve-Path $Out).Path
$binAbs = (Resolve-Path $Bin).Path

python tools/l10n/compile.py -o "$outAbs\selftest-fa.mo" tools/l10n/testdata/rtl-fa.po
if ($LASTEXITCODE -ne 0) { throw "catalog compile failed" }

Add-Type -ReferencedAssemblies System.Drawing, System.Windows.Forms -TypeDefinition @"
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;
public static class NhW {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc f, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    public static List<IntPtr> TopWindows(uint pid) {
        var res = new List<IntPtr>();
        EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid && IsWindowVisible(h)) res.Add(h); return true; }, IntPtr.Zero);
        return res;
    }
    public static string Cls(IntPtr h) { var s = new StringBuilder(256); GetClassNameW(h, s, 256); return s.ToString(); }
    public static string Txt(IntPtr h) { var s = new StringBuilder(1024); GetWindowTextW(h, s, 1024); return s.ToString(); }
    public static string AllText(IntPtr h) {
        var sb = new StringBuilder(Txt(h));
        EnumChildWindows(h, (c, l) => { sb.Append(" | ").Append(Txt(c)); return true; }, IntPtr.Zero);
        return sb.ToString();
    }
    public static void Screen(string path) {
        var b = System.Windows.Forms.Screen.PrimaryScreen.Bounds;
        using (var bmp = new Bitmap(b.Width, b.Height))
        using (var g = Graphics.FromImage(bmp)) { g.CopyFromScreen(b.Left, b.Top, 0, 0, b.Size); bmp.Save(path, ImageFormat.Png); }
    }
}
"@

$env:NETHACK_LANG = "fa"
$env:NETHACK_L10N_CATALOG = "$outAbs\selftest-fa.mo"
$env:NETHACKW_RTL_SELFTEST = $outAbs
# a complete config file (NETHACKOPTIONS=@file replaces the default
# .nethackrc); fonts as in upstream's sample nethackrc
$rc = "$outAbs\selftest.nethackrc"
@(
  "OPTIONS=name:Agent,role:Valkyrie,race:human,gender:female,align:neutral",
  "OPTIONS=!legacy,!splash_screen,!tips,!tutorial,pettype:none,!autopickup",
  "OPTIONS=hilite_status:hitpoints/100%/gray&normal",
  "OPTIONS=hilite_status:hitpoints/<100%/green&normal",
  "OPTIONS=time,showexp,hitpointbar,statushilites",
  "OPTIONS=map_mode:tiles,scroll_margin:10",
  "OPTIONS=font_message:Arial,font_size_message:14,align_message:top",
  "OPTIONS=font_menu:Arial,font_size_menu:14",
  "OPTIONS=font_text:Courier New,font_size_text:14",
  "OPTIONS=font_status:Courier New,font_size_status:14"
) | Set-Content -Encoding ASCII $rc
$env:NETHACKOPTIONS = "@$rc"
$env:NETHACKW_DW_LOG = "$outAbs\dwrite-trace.txt"

$p = Start-Process -FilePath "$binAbs\NetHackW.exe" -WorkingDirectory $binAbs -PassThru
Write-Host "started NetHackW.exe pid $($p.Id)"
$deadline = (Get-Date).AddSeconds($TimeoutSec)
$blk = 0
$tick = 0
while (-not $p.HasExited -and (Get-Date) -lt $deadline) {
    Start-Sleep -Milliseconds 1000
    $tick++
    if (Test-Path "$outAbs\selftest.done") { break }
    if (Test-Path "$outAbs\selftest.txt") { continue }  # selftest owns its dialogs
    $wins = [NhW]::TopWindows([uint32]$p.Id)
    if ($tick % 15 -eq 0 -and $tick -le 90) {
        # the game is not in its command loop yet: record what it shows
        # and press Escape in its main window (e.g. a --More-- or an
        # intro text window)
        try { [NhW]::Screen("$outAbs\waiting-$tick.png") } catch { }
        foreach ($h in $wins) {
            if ([NhW]::Cls($h) -ne "#32770") {
                Write-Host "waiting ($tick s): window '$([NhW]::Txt($h))' class $([NhW]::Cls($h)); sending Esc"
                [void][NhW]::SetForegroundWindow($h)
                Start-Sleep -Milliseconds 200
                [System.Windows.Forms.SendKeys]::SendWait("{ESC}")
            }
        }
    }
    foreach ($h in $wins) {
        if ([NhW]::Cls($h) -eq "#32770") {
            $blk++
            $t = [NhW]::AllText($h)
            Write-Host "start-up dialog #$($blk): $t"
            try { [NhW]::Screen("$outAbs\blocker-$blk.png") } catch { Write-Host "screen capture failed: $_" }
            # OK, then Yes (6) for yes/no boxes
            [void][NhW]::PostMessageW($h, 0x0111, [IntPtr]1, [IntPtr]::Zero)
            [void][NhW]::PostMessageW($h, 0x0111, [IntPtr]6, [IntPtr]::Zero)
        }
    }
}
if (-not $p.HasExited) {
    Start-Sleep -Seconds 3
}
if (-not $p.HasExited) {
    try { [NhW]::Screen("$outAbs\final-screen.png") } catch { Write-Host "screen capture failed: $_" }
    Write-Host "stopping NetHackW.exe"
    Stop-Process -Id $p.Id -Force
}

Add-Type -AssemblyName System.Drawing
Get-ChildItem "$outAbs\*.bmp" | ForEach-Object {
    $img = [System.Drawing.Image]::FromFile($_.FullName)
    $png = [System.IO.Path]::ChangeExtension($_.FullName, ".png")
    $img.Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
    $img.Dispose()
    Remove-Item $_.FullName
}
Get-ChildItem $outAbs | Format-Table Name, Length
if (Test-Path "$outAbs\selftest.txt") { Get-Content -Encoding UTF8 "$outAbs\selftest.txt" }
if (-not (Test-Path "$outAbs\selftest.done")) { throw "RTL selftest did not finish" }
# round 2 (2026-12-16): status spans must keep their attributes on GDI too
$spans = Select-String -Path "$outAbs\selftest.txt" -Pattern "^spans "
if (-not $spans) { throw "selftest wrote no spans results" }
if ($spans | Where-Object { $_.Line -match "FAIL" }) { throw "status spans test failed: $($spans.Line -join '; ')" }
if (-not ($spans | Where-Object { $_.Line -match "^spans gdi: .*PASS" })) { throw "GDI spans test missing" }
