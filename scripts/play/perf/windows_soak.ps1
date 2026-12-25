# Runs soak_now.cmd (written by windows_soak.py, which copies this beside it into the rig) and samples the game each second into samples.csv: started by windows_soak.py only.
# -plan "7:min,9:restore,12:size1000x700,20:alttab": steps by second since the window came. At -seconds the window is asked to close (WM_CLOSE); a game still there 15 s later is
# ended by PID (only one whose exe is in the rig) and events.txt says so.
param([string]$out, [int]$seconds, [string]$plan = "")
Add-Type @"
using System;using System.Text;using System.Runtime.InteropServices;
public class W{
[DllImport("user32.dll")]public static extern bool IsHungAppWindow(IntPtr h);
[DllImport("user32.dll")]public static extern bool IsIconic(IntPtr h);
[DllImport("user32.dll")]public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")]public static extern bool PostMessageA(IntPtr h,uint m,IntPtr w,IntPtr l);
[DllImport("user32.dll")]public static extern bool SetWindowPos(IntPtr h,IntPtr a,int x,int y,int w,int t,uint f);
[DllImport("user32.dll")]public static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
[DllImport("user32.dll")]public static extern uint GetGuiResources(IntPtr p,uint k);
[DllImport("user32.dll")]public static extern void keybd_event(byte k,byte c,uint f,UIntPtr e);
public delegate bool P(IntPtr h,IntPtr l);
[DllImport("user32.dll")]public static extern bool EnumWindows(P p,IntPtr l);
[DllImport("user32.dll")]public static extern int GetClassNameA(IntPtr h,StringBuilder s,int n);
public static IntPtr Find(uint pid){IntPtr r=IntPtr.Zero;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);if(p==pid&&IsWindowVisible(h)){var s=new StringBuilder(99);GetClassNameA(h,s,99);if(s.ToString().StartsWith("SDL"))r=h;}return true;},IntPtr.Zero);return r;}}
"@
$z = [IntPtr]::Zero
$events = Join-Path $out 'events.txt'
$csv = Join-Path $out 'samples.csv'
Set-Content $csv 'second,private_mb,working_mb,handles,gdi,user,threads,cpu_s,video_mb,shared_mb,hung,iconic,front'
function Say($text) { Add-Content $events $text }
function Mine($name) { Get-Process $name -ea 0 | Where-Object { $_.Path -and $_.Path.StartsWith($PSScriptRoot, 'OrdinalIgnoreCase') } }
$steps = @{}
if ($plan) { foreach ($s in $plan.Split(',')) { $a = $s.Split(':'); $steps[[int]$a[0]] = $a[1] } }
Start-Process cmd.exe -ArgumentList '/c soak_now.cmd' -WorkingDirectory $PSScriptRoot -WindowStyle Hidden
$h = $z
$p = $null
for ($i = 0; $i -lt 240 -and $h -eq $z; $i++) {
    Start-Sleep -m 250
    $p = Mine 'opentony_spike' | Select-Object -First 1
    if ($p) { $h = [W]::Find($p.Id) }
}
if ($h -eq $z) { Say 'no window after 60 s' }
$clock = [Diagnostics.Stopwatch]::StartNew()
$video = 0; $shared = 0; $last = -1
while ($p -and !$p.HasExited -and $clock.Elapsed.TotalSeconds -lt $seconds) {
    $t = [int][Math]::Floor($clock.Elapsed.TotalSeconds)
    if ($t -eq $last) { Start-Sleep -m 50; continue }
    for ($k = $last + 1; $k -le $t; $k++) {
        $step = $steps[$k]
        if (!$step) { continue }
        Say "$k $step"
        if ($step -eq 'min') { [void][W]::PostMessageA($h, 0x112, [IntPtr]0xF020, $z) }
        elseif ($step -eq 'restore') { [void][W]::PostMessageA($h, 0x112, [IntPtr]0xF120, $z) }
        elseif ($step -match '^size(\d+)x(\d+)$') { [void][W]::SetWindowPos($h, $z, 40, 40, [int]$Matches[1], [int]$Matches[2], 0x4014) }
        elseif ($step -eq 'alttab') {
            if ([W]::GetForegroundWindow() -eq $h) {
                $u = [UIntPtr]::Zero
                [W]::keybd_event(0x12, 0x38, 0, $u); Start-Sleep -m 60; [W]::keybd_event(9, 0xF, 0, $u); Start-Sleep -m 60
                [W]::keybd_event(9, 0xF, 2, $u); Start-Sleep -m 60; [W]::keybd_event(0x12, 0x38, 2, $u)
            } else { Say "$k alttab skipped: the window is not in front" }
        }
    }
    $last = $t
    $p.Refresh()
    if ($p.HasExited) { break }
    if ($t % 5 -eq 0) {   # Windows' own count of the process's video memory
        try {
            $rows = (New-Object Diagnostics.PerformanceCounterCategory 'GPU Process Memory').ReadCategory()
            $video = 0; $shared = 0
            foreach ($r in $rows['dedicated usage'].Values) { if ($r.InstanceName -like "pid_$($p.Id)_*") { $video += $r.RawValue / 1MB } }
            foreach ($r in $rows['shared usage'].Values) { if ($r.InstanceName -like "pid_$($p.Id)_*") { $shared += $r.RawValue / 1MB } }
        } catch { $video = -1 }
    }
    $row = @($t, [int]($p.PrivateMemorySize64 / 1MB), [int]($p.WorkingSet64 / 1MB), $p.HandleCount, [W]::GetGuiResources($p.Handle, 0), [W]::GetGuiResources($p.Handle, 1), $p.Threads.Count,
        [Math]::Round($p.TotalProcessorTime.TotalSeconds, 1).ToString([Globalization.CultureInfo]::InvariantCulture), [int]$video, [int]$shared,
        [int][W]::IsHungAppWindow($h), [int][W]::IsIconic($h), [int]([W]::GetForegroundWindow() -eq $h))
    Add-Content $csv ($row -join ',')
}
if ($p -and !$p.HasExited) {
    [void][W]::PostMessageA($h, 0x10, $z, $z)
    $asked = [Diagnostics.Stopwatch]::StartNew()
    while (!$p.HasExited -and $asked.Elapsed.TotalSeconds -lt 15) { Start-Sleep -m 100 }
    if ($p.HasExited) { Say ("closed in {0:0.0} s" -f $asked.Elapsed.TotalSeconds) } else { Say 'did not close in 15 s' }
} else { Say 'ended by itself' }
for ($i = 0; $i -lt 60 -and (Mine 'opentony'); $i++) { Start-Sleep -m 250 }   # opentony.exe files the run's folder
foreach ($name in 'opentony_spike', 'opentony') { foreach ($q in Mine $name) { Say "ended by PID: $name"; taskkill.exe /F /T /PID $q.Id | Out-Null } }
