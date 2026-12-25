param(
    [string]$Keys = "",          # comma separated steps, e.g. "DOWN,DOWN,Z,WAIT2500,SHOT:gameplay"
    [int]$BootWait = 7,
    [string]$TargetIso = "",
    [string]$Prefix = "psp"
)
$src    = 'C:\Users\iz2rp\.gemini\antigravity\scratch\micropolis-xbox360\dist\psp\PSP\GAME\MICROPOLIS360\EBOOT.PBP'
$msdir  = 'C:\Users\iz2rp\.gemini\antigravity\scratch\ppsspp\memstick\PSP\GAME\MICROPOLIS360'
$eboot  = "$msdir\EBOOT.PBP"
$ppsspp = 'C:\Users\iz2rp\.gemini\antigravity\scratch\ppsspp\PPSSPPWindows64.exe'
$prev   = 'C:\Users\iz2rp\.gemini\antigravity\scratch\micropolis-xbox360\build_preview'
$log    = "$prev\ppsspp_${Prefix}.log"
New-Item -ItemType Directory -Force -Path $msdir, $prev | Out-Null
if ($TargetIso -ne "") {
    $launch = $TargetIso
} else {
    Copy-Item -Path $src -Destination $eboot -Force
    $launch = $eboot
}
if (Test-Path $log) { Remove-Item $log -Force }

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class PspDrv {
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hWnd, out RECT lpRect);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT lpPoint);
    [DllImport("user32.dll")] public static extern void keybd_event(byte bVk, byte bScan, uint dwFlags, UIntPtr dwExtraInfo);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    public static void Focus(IntPtr h) {
        // Standard ALT-tap so Windows allows the foreground switch for automation
        keybd_event(0x12, 0, 0, UIntPtr.Zero);
        keybd_event(0x12, 0, 2, UIntPtr.Zero);
        ShowWindow(h, 9);
        BringWindowToTop(h);
        SetForegroundWindow(h);
        System.Threading.Thread.Sleep(150);
    }
    public static void Tap(IntPtr h, byte vk, int holdMs) {
        Focus(h);
        keybd_event(vk, 0, 0, UIntPtr.Zero);
        System.Threading.Thread.Sleep(holdMs);
        keybd_event(vk, 0, 2, UIntPtr.Zero);
        System.Threading.Thread.Sleep(400);
    }
}
"@
[PspDrv]::SetProcessDPIAware() | Out-Null

$proc = Start-Process -FilePath $ppsspp -ArgumentList "--windowed --log=`"$log`" `"$launch`"" -PassThru
Start-Sleep -Seconds $BootWait
if ($proc.HasExited) { Write-Output "ERROR: PPSSPP exited early ($($proc.ExitCode))"; exit 1 }
$proc.Refresh(); $hwnd = $proc.MainWindowHandle
[PspDrv]::Focus($hwnd)

function Shot([string]$name) {
    [PspDrv]::Focus($hwnd)
    Start-Sleep -Milliseconds 250
    $r = New-Object PspDrv+RECT; [PspDrv]::GetClientRect($hwnd, [ref]$r) | Out-Null
    $p = New-Object PspDrv+POINT; [PspDrv]::ClientToScreen($hwnd, [ref]$p) | Out-Null
    $w = [Math]::Max(1, $r.Right); $h = [Math]::Max(1, $r.Bottom)
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($p.X, $p.Y, 0, 0, $bmp.Size)
    $g.Dispose()
    $out = "$prev\${Prefix}_$name.png"
    $bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
    $fg = ([PspDrv]::GetForegroundWindow() -eq $hwnd)
    Write-Output "SHOT $out (${w}x$h, foreground=$fg)"
}

$vk = @{ UP=0x26; DOWN=0x28; LEFT=0x25; RIGHT=0x27; Z=0x5A; X=0x58; A=0x41; S=0x53; Q=0x51; W=0x57; SPACE=0x20; V=0x56; ENTER=0x0D }
Shot "title"
foreach ($step in ($Keys -split ',')) {
    $s = $step.Trim(); if (-not $s) { continue }
    if ($s -like 'WAIT*') { Start-Sleep -Milliseconds ([int]$s.Substring(4)); continue }
    if ($s -like 'SHOT:*') { Shot $s.Substring(5); continue }
    if ($s -like 'HOLD*:*') { $parts = $s.Substring(4) -split ':'; [PspDrv]::Tap($hwnd, [byte]$vk[$parts[1]], [int]$parts[0]); continue }
    if ($vk.ContainsKey($s)) { [PspDrv]::Tap($hwnd, [byte]$vk[$s], 120) } else { Write-Output "unknown key $s" }
}
Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
Write-Output "=== LOG (errors/warnings) ==="
if (Test-Path $log) { Get-Content $log | Select-String -Pattern ' E\[| W\[|Boot' | Select-Object -Last 40 }
