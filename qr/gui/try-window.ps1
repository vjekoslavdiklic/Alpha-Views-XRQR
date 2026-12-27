# Opens Equipment Tracker on a Windows machine without a headset (GitHub's), presses its buttons and saves pictures of it.
# try-window.ps1 <kit folder> <folder for the pictures>. Needs an administrator, because it also switches the layer on and off.
param([string]$Kit, [string]$Out)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing, UIAutomationClient, UIAutomationTypes
Add-Type -Namespace W -Name U -MemberDefinition '[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);'
$Kit = (Resolve-Path $Kit).Path; New-Item -ItemType Directory -Force $Out | Out-Null
$exe = Join-Path $Kit 'Equipment Tracker.exe'; $data = "$env:LOCALAPPDATA\AlphaViewsXR"
New-Item -ItemType Directory -Force $data | Out-Null
$bad = 0; function Check($what, $ok) { if ($ok) { "OK    $what" } else { "WRONG $what"; $script:bad++ } }
Copy-Item "$PSScriptRoot\..\tests\panel.stl" "$env:TEMP\panel.stl"
$p = Start-Process $exe -ArgumentList '--import', "$env:TEMP\panel.stl", "$data\placed_1.eqp" -PassThru -Wait; Check 'reads an STL file' ($p.ExitCode -eq 0 -and (Test-Path "$data\placed_1.eqp"))
$app = Start-Process $exe -PassThru; Start-Sleep 6
$A = [System.Windows.Automation.AutomationElement]
function Win { $A::RootElement.FindFirst('Children', (New-Object System.Windows.Automation.PropertyCondition($A::ProcessIdProperty, $app.Id))) }
function Press($name) {
    $b = (Win).FindFirst('Descendants', (New-Object System.Windows.Automation.PropertyCondition($A::NameProperty, $name)))
    if (-not $b) { Check "button '$name'" $false; return }
    [void][W.U]::PostMessage([IntPtr]$b.Current.NativeWindowHandle, 0xF5, [IntPtr]::Zero, [IntPtr]::Zero); Start-Sleep 4 } # BM_CLICK
function Has($text) { [bool]((Win).FindAll('Descendants', [System.Windows.Automation.Condition]::TrueCondition) | Where-Object { $_.Current.Name -like "*$text*" }) }
function Shot($n) { $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds; $i = New-Object System.Drawing.Bitmap $b.Width, $b.Height; $g = [System.Drawing.Graphics]::FromImage($i); $g.CopyFromScreen(0, 0, 0, 0, $i.Size); $i.Save((Join-Path (Resolve-Path $Out) "$n.png")) }
Shot 1; $r = (Win).Current.BoundingRectangle; $w = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea; Check "opens inside the screen ($r)" ($r.X -ge -8 -and $r.Y -ge -8 -and $r.Right -le $w.Right + 8 -and $r.Bottom -le $w.Bottom + 8)
Check 'asks for the cutouts first' (Has 'Step 1 of 7')
Press 'Switch on'; Check 'cutouts are on' (Has "On. Don't move this folder.")
Check 'and Windows knows' ((Get-ItemProperty 'HKLM:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit').PSObject.Properties | Where-Object { $_.Name -like '*alpha_views_xr.json' -and $_.Value -eq 0 })
Press 'Start tracker'; Shot 2; Check 'tracker runs' ((Has 'Stop tracker') -and (Get-Process QRTracker -ErrorAction SilentlyContinue)); Check 'and asks for the headset' (Has 'Step 5 of 7')
Press 'Start VR test'; Start-Sleep 3; Shot 3; Check 'VR test says why it stops without a headset' ((Has 'No VR runtime') -or (Has "The headset isn't connected"))
Press 'Stop tracker'; Check 'tracker stops' (-not (Get-Process QRTracker -ErrorAction SilentlyContinue))
Press 'Start tracker'; $app.CloseMainWindow() | Out-Null; Start-Sleep 4; Check 'closing the window ends everything' ($app.HasExited -and -not (Get-Process QRTracker -ErrorAction SilentlyContinue))
$p = Start-Process $exe -ArgumentList '--layer-off' -PassThru -Wait; Check 'cutouts can be switched off' ($p.ExitCode -eq 0)
exit $bad
