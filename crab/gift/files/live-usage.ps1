# Keeps the desk crab's usage dials current. Every 45 seconds, while someone is
# at the computer and Blink is running, it asks this PC's own Claude Code for
# /usage: a free command that sends no message. Blink reads the answer itself.
# If a check ever reports using the plan, this turns itself off for good.
param([int]$Rounds = 0)      # 0 = keep going; a number is for testing
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$off = Join-Path $here 'turned-off.txt'
$log = Join-Path $here 'live-usage.log'
$work = Join-Path $here 'work'
if (Test-Path $off) { exit 0 }
$mutex = New-Object System.Threading.Mutex($false, 'Local\ClaudeCrabLiveUsage')
try { if (-not $mutex.WaitOne(0)) { exit 0 } } catch [System.Threading.AbandonedMutexException] { }
New-Item -ItemType Directory -Force $work | Out-Null
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class CrabIdle {
  [StructLayout(LayoutKind.Sequential)] struct I { public uint s; public uint t; }
  [DllImport("user32.dll")] static extern bool GetLastInputInfo(ref I i);
  public static double Minutes() { I i = new I(); i.s = 8; GetLastInputInfo(ref i);
    return unchecked((uint)Environment.TickCount - i.t) / 60000.0; } }
'@
function Write-Note($m) {
    if ((Test-Path $log) -and (Get-Item $log).Length -gt 100KB) { Remove-Item $log }
    Add-Content -Path $log -Value ("{0:yyyy-MM-dd HH:mm:ss} {1}" -f (Get-Date), $m) -Encoding UTF8
}
function Find-Claude {
    $p = Join-Path $env:USERPROFILE '.local\bin\claude.exe'
    if (Test-Path $p) { return $p }
    $c = Get-Command claude.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($c) { return $c.Source }
}
# Returns ok, cost or failed. Figures are never written to the log.
function Invoke-Check($exe) {
    $s = New-Object System.Diagnostics.ProcessStartInfo
    $s.FileName = $exe
    $s.Arguments = '-p /usage --output-format json --no-session-persistence --strict-mcp-config --mcp-config "{\"mcpServers\":{}}" --settings "{\"disableAllHooks\":true}"'
    $s.WorkingDirectory = $work
    $s.UseShellExecute = $false; $s.CreateNoWindow = $true
    $s.RedirectStandardOutput = $true; $s.RedirectStandardInput = $true
    $s.EnvironmentVariables['BLINK_REFRESH'] = '1'
    $p = [System.Diagnostics.Process]::Start($s)
    $p.StandardInput.Close()
    $read = $p.StandardOutput.ReadToEndAsync()
    if (-not $p.WaitForExit(60000)) { $p.Kill(); return 'failed' }
    $p.WaitForExit()
    try { $d = $read.Result | ConvertFrom-Json } catch { return 'failed' }
    if ($d.num_turns -gt 0 -or $d.total_cost_usd -gt 0) { return 'cost' }
    if ($p.ExitCode -eq 0 -and $d.type -eq 'result' -and -not $d.is_error) { return 'ok' }
    return 'failed'
}
Write-Note 'started'
$fails = 0; $n = 0; $last = ''
while ($true) {
    $wait = 45
    try {
        $exe = Find-Claude
        if (-not $exe) { $r = 'no Claude Code found'; $wait = 300 }
        elseif (-not (Get-Process blink -ErrorAction SilentlyContinue)) { $r = 'Blink is not running' }
        elseif ([CrabIdle]::Minutes() -gt 30) { $r = 'nobody at the computer' }
        else { $r = Invoke-Check $exe }
    } catch { $r = 'failed' }
    if ($r -eq 'cost') {
        Set-Content $off 'A usage check used the plan, so live updates turned themselves off. Run Setup for Windows again to turn them back on.'
        Write-Note 'a check used the plan; turned off'
        exit 1
    }
    if ($r -eq 'failed') { $fails++ } else { $fails = 0 }
    if ($fails -ge 3) { $wait = 600 }
    if ($r -ne $last) { Write-Note $r; $last = $r }
    $n++
    if ($Rounds -gt 0 -and $n -ge $Rounds) { Write-Note 'test finished'; exit 0 }
    Start-Sleep -Seconds $wait
}
