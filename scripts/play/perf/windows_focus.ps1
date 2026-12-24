# Is the game "Not Responding" to Windows? Run the game and log IsHungAppWindow each second, with steps at given seconds:
#   copy this to the rig (<test install>/../diagtest) beside run_now.cmd (windows_rig.sh writes one), there: powershell.exe -ExecutionPolicy Bypass -File windows_focus.ps1 -plan "7:esc,9:alttab,20:close"
# Steps: min, restore, alttab, esc, close, end. It sends the window nothing between steps: any message (a SendMessageTimeout probe too) resets the timer and hides the fault.
param([string]$plan)
Add-Type @"
using System;using System.Text;using System.Runtime.InteropServices;
public class W{
[DllImport("user32.dll")]public static extern bool IsHungAppWindow(IntPtr h);
[DllImport("user32.dll")]public static extern bool IsIconic(IntPtr h);
[DllImport("user32.dll")]public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")]public static extern bool PostMessageA(IntPtr h,uint m,IntPtr w,IntPtr l);
[DllImport("user32.dll")]public static extern IntPtr SendMessageTimeoutA(IntPtr h,uint m,IntPtr w,IntPtr l,uint f,uint t,out IntPtr r);
[DllImport("user32.dll")]public static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
[DllImport("user32.dll")]public static extern void keybd_event(byte k,byte c,uint f,UIntPtr e);
public delegate bool P(IntPtr h,IntPtr l);
[DllImport("user32.dll")]public static extern bool EnumWindows(P p,IntPtr l);
[DllImport("user32.dll")]public static extern int GetClassNameA(IntPtr h,StringBuilder s,int n);
public static IntPtr Find(uint pid){IntPtr r=IntPtr.Zero;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);if(p==pid&&IsWindowVisible(h)){var s=new StringBuilder(99);GetClassNameA(h,s,99);if(s.ToString().StartsWith("SDL"))r=h;}return true;},IntPtr.Zero);return r;}}
"@
$steps=@{}; foreach($s in $plan.Split(',')){$a=$s.Split(':');$steps[[int]$a[0]]=$a[1]}
Start-Process cmd.exe -ArgumentList '/c run_now.cmd' -WorkingDirectory $PSScriptRoot -WindowStyle Hidden
$h=[IntPtr]::Zero
for($i=0;$i -lt 60 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -m 500;$p=Get-Process opentony_spike -ea 0;if($p){$h=[W]::Find($p.Id)}}
$z=[IntPtr]::Zero
"window $h"
for($t=0;$t -lt 45;$t++){
 if(!(Get-Process -Id $p.Id -ea 0)){"$t gone";break}
 if($steps[$t]){"$t -> "+$steps[$t]
  switch($steps[$t]){
  'min'{[void][W]::PostMessageA($h,0x112,[IntPtr]0xF020,$z)}
  'restore'{[void][W]::PostMessageA($h,0x112,[IntPtr]0xF120,$z)}
  'alttab'{if([W]::GetForegroundWindow() -eq $h -or $env:ALWAYS){$u=[UIntPtr]::Zero;[W]::keybd_event(0x12,0x38,0,$u);Start-Sleep -m 60;[W]::keybd_event(9,0xF,0,$u);Start-Sleep -m 60;[W]::keybd_event(9,0xF,2,$u);Start-Sleep -m 60;[W]::keybd_event(0x12,0x38,2,$u)}}
  'close'{[void][W]::PostMessageA($h,0x10,$z,$z)}
  'esc'{[void][W]::PostMessageA($h,0x100,[IntPtr]0x1B,[IntPtr]0x10001);Start-Sleep -m 120;[void][W]::PostMessageA($h,0x101,[IntPtr]0x1B,[IntPtr]0xC0010001L)}
  'end'{taskkill /F /T /PID $p.Id|Out-Null}}}
 "$t hung=$([W]::IsHungAppWindow($h)) iconic=$([W]::IsIconic($h)) front=$([W]::GetForegroundWindow() -eq $h)"
 Start-Sleep -m 900}
if(Get-Process -Id $p.Id -ea 0){taskkill /F /T /PID $p.Id|Out-Null;"ended by script"}
