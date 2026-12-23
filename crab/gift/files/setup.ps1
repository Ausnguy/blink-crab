param([switch]$Remove, [switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
$src = Split-Path -Parent $MyInvocation.MyCommand.Path
$dir = Join-Path $env:USERPROFILE '.claude-crab'
$run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$name = 'Claude crab live usage'
$claude = Join-Path $env:USERPROFILE '.local\bin\claude.exe'
$blink = Join-Path $env:USERPROFILE '.blink\bin\blink.exe'
# The crab's own build of Blink 1.5.2. The standard one leaves the crab's local
# models page empty, so that one is replaced.
$zipUrl = 'https://github.com/Ausnguy/blink-crab/releases/download/crab-app-3/blink-windows-x86_64.zip'
$zipSha = '5383eb05145961af6d602ae5d87b0ea61fa1f9e1e9712ac1969312315ca19981'

function Get-ClaudePath {
    if (Test-Path $claude) { return $claude }
    $c = Get-Command claude.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($c) { return $c.Source }
}
function Test-CrabBlink {
    if (-not (Test-Path $blink)) { return $false }
    try { return [bool]((& $blink --version | Out-String) -match 'crab') } catch { return $false }
}
function Test-SignedIn($exe) {
    try { return [bool]((& $exe auth status | Out-String | ConvertFrom-Json).loggedIn) } catch { return $false }
}
function Stop-Helper {
    Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" |
        Where-Object { $_.CommandLine -like "*$dir\live-usage.ps1*" } |
        ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
}
function Confirm-Step($q) { return ((Read-Host "$q [Y/n]") -notmatch '^\s*n') }

if ($CheckOnly) {
    $c = Get-ClaudePath
    "Claude Code installed: $([bool]$c)"
    if ($c) { "Signed in: $(Test-SignedIn $c)" }
    "Blink installed: $(Test-Path $blink), the crab's own: $(Test-CrabBlink)"
    "Live updates installed: $(Test-Path (Join-Path $dir 'live-usage.ps1'))"
    exit 0
}
if ($Remove) {
    Stop-Helper
    Remove-ItemProperty -Path $run -Name $name -ErrorAction SilentlyContinue
    foreach ($f in 'live-usage.ps1', 'start.vbs', 'live-usage.log', 'turned-off.txt') {
        Remove-Item (Join-Path $dir $f) -ErrorAction SilentlyContinue
    }
    Write-Host 'Live updates removed. Blink still works, with slower usage updates.'
    exit 0
}

Write-Host ''
Write-Host '  Merry Christmas! Let''s wake up your Claude crab.' -ForegroundColor Green
Write-Host ''
try {
    Write-Host '1 of 4  Claude Code' -ForegroundColor Yellow
    $c = Get-ClaudePath
    if (-not $c) {
        if (-not (Confirm-Step '  The crab needs Claude Code, from Anthropic. Install it now?')) { throw 'Claude Code is needed. Run Setup for Windows again when you are ready.' }
        $tmp = Join-Path $env:TEMP 'claude-code-install.ps1'
        Invoke-WebRequest 'https://claude.ai/install.ps1' -OutFile $tmp -UseBasicParsing
        & powershell -NoProfile -ExecutionPolicy Bypass -File $tmp
        Remove-Item $tmp -ErrorAction SilentlyContinue
        $c = Get-ClaudePath
        if (-not $c) { throw 'Claude Code did not install. Check the internet connection and run Setup for Windows again.' }
    }
    Write-Host '  Ready.'

    Write-Host '2 of 4  Your Claude account' -ForegroundColor Yellow
    if (-not (Test-SignedIn $c)) {
        Write-Host '  Your browser will open. Sign in with YOUR Claude account.'
        & $c auth login
        if (-not (Test-SignedIn $c)) { throw 'Not signed in yet. Run Setup for Windows again to retry.' }
    }
    Write-Host '  Signed in.'

    Write-Host '3 of 4  Blink, the app that talks to the crab' -ForegroundColor Yellow
    if (-not (Test-CrabBlink)) {
        $had = Test-Path $blink
        [void](Read-Host '  Plug the crab into this PC with its USB cable, then press Enter')
        $t = Join-Path $env:TEMP ('blink-setup-' + [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory $t | Out-Null
        $zip = Join-Path $t 'blink.zip'
        Write-Host '  Downloading...'
        Invoke-WebRequest $zipUrl -OutFile $zip -UseBasicParsing
        if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $zipSha) { throw 'The Blink download was damaged. Run Setup for Windows again.' }
        Expand-Archive $zip -DestinationPath $t
        Write-Host '  Say yes to its questions. Windows may ask permission for the USB driver.'
        & (Join-Path $t 'blink\blink.exe')
        if (-not (Test-CrabBlink)) { throw 'Blink did not finish installing. Run Setup for Windows again.' }
        if (-not $had -and (Confirm-Step '  Show an alert on the crab when Claude is having an outage? (checks the public status page)')) {
            & $blink config status-page on
        }
    }
    & $blink config usage-refresh on
    Write-Host '  Ready.'

    Write-Host '4 of 4  Live usage updates' -ForegroundColor Yellow
    New-Item -ItemType Directory -Force $dir | Out-Null
    Stop-Helper
    Copy-Item (Join-Path $src 'live-usage.ps1') $dir -Force
    Remove-Item (Join-Path $dir 'turned-off.txt') -ErrorAction SilentlyContinue
    $vbs = Join-Path $dir 'start.vbs'
    # The script finds its own folder, so no user name is written into it.
    Set-Content $vbs -Encoding ASCII -Value @(
        'Set f = CreateObject("Scripting.FileSystemObject")'
        'p = f.GetParentFolderName(WScript.ScriptFullName) & "\live-usage.ps1"'
        'CreateObject("WScript.Shell").Run "powershell.exe -NoProfile -ExecutionPolicy Bypass -File """ & p & """", 0, False')
    Set-ItemProperty -Path $run -Name $name -Value ('wscript.exe //B //Nologo "' + $vbs + '"')
    Start-Process wscript.exe -ArgumentList ('//B //Nologo "' + $vbs + '"')
    Write-Host '  On.'
    Write-Host ''
    Write-Host '  All done! The dials should show your own usage within about two minutes.' -ForegroundColor Green
} catch {
    Write-Host ''
    Write-Host ('  ' + $_.Exception.Message) -ForegroundColor Red
    exit 1
}
