<#
.SYNOPSIS
    Update, clean-build, test, and launch Harpoon MP on Windows 11.
.DESCRIPTION
    Windows counterpart of build_and_run.sh. Run build_and_run.cmd, or:
        powershell -ExecutionPolicy Bypass -File .\build_and_run.ps1
    It stops before launch if the update, configure, build, or tests fail.
    The WEB_GATEWAY_* and SIM_SERVER_BIND environment variables work as
    described in docs/RUNNING.md.
.PARAMETER QtPath
    Qt MSVC kit, for example C:\Qt\6.8.3\msvc2022_64. Found automatically below
    C:\Qt when omitted.
.PARAMETER Side
    Side to play: blue, red, neutral (watch) or all (one window for each side and
    no computer opponent). Asked when omitted.
#>
# Keep this file ASCII: Windows PowerShell 5.1 misreads UTF-8 without a BOM.
param([string]$QtPath = "", [ValidateSet("", "blue", "red", "neutral", "all")][string]$Side = "")

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$Branch = "version-2.5"
$Root = $PSScriptRoot
$BuildDir = Join-Path $Root "build"
$WebBuildDir = Join-Path $Root "build-web-gateway"

function Fail([string]$Message) {
    Write-Host "ERROR: $Message" -ForegroundColor Red
    exit 1
}
function Section([string]$Title) { Write-Host "`n== $Title ==" }
function Setting([string]$Name, [string]$Default) {
    $value = [Environment]::GetEnvironmentVariable($Name)
    if ($value) { $value } else { $Default }
}
# Native programs do not raise PowerShell errors, so check every exit code.
function Invoke-Checked([string]$What, [string]$Program, [string[]]$Arguments) {
    & $Program @Arguments | Out-Host
    if ($LASTEXITCODE -ne 0) { Fail "$What failed (exit code $LASTEXITCODE)." }
}
function Get-GitText([string[]]$Arguments) {
    $text = & git @Arguments
    if ($LASTEXITCODE -ne 0) { Fail "git $($Arguments -join ' ') failed." }
    ($text -join "`n").Trim()
}
# Start-Process joins its arguments with spaces and does not quote them.
function Start-Logged([string]$Program, [string[]]$Arguments, [string]$Log) {
    $quoted = $Arguments | ForEach-Object { if ($_ -match '[\s"]') { '"' + $_ + '"' } else { $_ } }
    Start-Process -FilePath $Program -ArgumentList $quoted -WorkingDirectory $Root -NoNewWindow -PassThru `
        -RedirectStandardOutput "$Log.log" -RedirectStandardError "$Log.err.log"
}

$GatewayServer = Setting "WEB_GATEWAY_SERVER" "127.0.0.1"
$GatewayBind = Setting "WEB_GATEWAY_BIND" "127.0.0.1"
$GatewayPort = Setting "WEB_GATEWAY_PORT" "8088"
$GatewayUdpPort = Setting "WEB_GATEWAY_UDP_PORT" "7777"
$GatewayAllowedHosts = Setting "WEB_GATEWAY_ALLOWED_HOSTS" ""
$ServerBind = Setting "SIM_SERVER_BIND" "0.0.0.0"

Set-Location $Root
Write-Host "== Harpoon MP 2.5 update/clean-build/run (Windows) =="
Write-Host "Repository: $Root"

# Ask before the build, so that it can run unattended. The computer commands
# every side without a player.
if (-not $Side) {
    Write-Host "`nWhich side do you want to play?"
    Write-Host "  1) BLUE     the computer commands RED"
    Write-Host "  2) RED      the computer commands BLUE"
    Write-Host "  3) NEUTRAL  watch the computer command both"
    Write-Host "  4) All      one window for each side, no computer opponent"
    if ([Console]::IsInputRedirected) {
        $Side = "blue"
        Write-Host "No terminal to ask: using BLUE. Choose with -Side."
    }
    while (-not $Side) {
        switch -Regex ((Read-Host "Choose 1-4 [1]").Trim()) {
            '^(|1|b|blue)$' { $Side = "blue" }
            '^(2|r|red)$' { $Side = "red" }
            '^(3|n|neutral)$' { $Side = "neutral" }
            '^(4|a|all)$' { $Side = "all" }
            default { Write-Host "Please type 1, 2, 3 or 4." }
        }
    }
}

# --- Tools -------------------------------------------------------------------
if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    Fail "git is not installed or not in PATH. Try: winget install Git.Git"
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$VisualStudio = $null
if (Test-Path $vswhere) {
    $VisualStudio = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath |
        Select-Object -First 1
}
if (-not $VisualStudio) {
    Fail "Visual Studio 2022 or newer with 'Desktop development with C++' is required. See docs/BUILDING.md."
}
$CMake = Get-Command cmake -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if ($CMake) { $CMake = $CMake.Source }
else { $CMake = Join-Path $VisualStudio "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" }
if (-not (Test-Path $CMake)) { Fail "cmake was not found. Try: winget install Kitware.CMake" }
$CTest = Join-Path (Split-Path $CMake) ([IO.Path]::GetFileName($CMake) -replace '^cmake', 'ctest')

if (-not $QtPath) { $QtPath = Setting "QT_ROOT_DIR" "" }
if (-not $QtPath -and (Test-Path "C:\Qt")) {
    # Newest Qt 6 version first. Only MSVC x64 kits match this build.
    $QtPath = Get-ChildItem "C:\Qt" -Directory |
        Where-Object { $_.Name -match '^6\.\d+\.\d+$' } |
        Sort-Object { [version]$_.Name } -Descending |
        ForEach-Object { Get-ChildItem $_.FullName -Directory -Filter "msvc*_64" } |
        Where-Object { $_.Name -match '^msvc\d+_64$' } |
        Select-Object -First 1 -ExpandProperty FullName
}
if (-not $QtPath -or -not (Test-Path (Join-Path $QtPath "lib/cmake/Qt6/Qt6Config.cmake"))) {
    Fail "No Qt 6 MSVC 64-bit kit found. Install one below C:\Qt or pass -QtPath C:\Qt\6.8.3\msvc2022_64."
}
Write-Host "Visual Studio: $VisualStudio"
Write-Host "Qt: $QtPath"

# --- Update ------------------------------------------------------------------
# Protect local work. The fast-forward update should never overwrite it.
$changes = Get-GitText @("status", "--porcelain")
if ($changes) {
    Write-Host $changes
    Fail "The checkout has local changes. Commit, stash or review them before updating."
}
$current = Get-GitText @("branch", "--show-current")
if ($current -ne $Branch) {
    Fail "Harpoon MP 2.5 builds must run from $Branch; current branch is '$current'. Switch with: git switch $Branch"
}
Section "Updating current branch: $Branch"
$before = Get-GitText @("hash-object", $PSCommandPath)
Invoke-Checked "git fetch" "git" @("fetch", "origin")
Invoke-Checked "git pull" "git" @("pull", "--ff-only", "origin", $Branch)
if ((Get-GitText @("rev-parse", "HEAD")) -ne (Get-GitText @("rev-parse", "origin/$Branch"))) {
    Fail "Local HEAD differs from origin/$Branch; review local commits before rebuilding."
}
if ($before -ne (Get-GitText @("hash-object", $PSCommandPath))) {
    Write-Host "Launcher updated; restarting with latest version."
    & $PSCommandPath -QtPath $QtPath -Side $Side
    exit $LASTEXITCODE
}
Invoke-Checked "git log" "git" @("log", "-1", "--oneline")

# --- Build and test ----------------------------------------------------------
Section "Stopping previous Harpoon MP instances before build"
# Windows also refuses to replace a program that is still running.
Get-Process -Name sim_server, sim_client, harpoon_web_gateway -ErrorAction SilentlyContinue |
    Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 1

Section "Removing existing local build"
foreach ($directory in $BuildDir, $WebBuildDir) {
    if (Test-Path $directory) { Remove-Item -LiteralPath $directory -Recurse -Force }
}

Section "Configuring, building and testing server and desktop client"
Invoke-Checked "Configure" $CMake @("-S", $Root, "-B", $BuildDir, "-A", "x64",
    "-DCMAKE_PREFIX_PATH=$($QtPath -replace '\\', '/')", "-DBUILD_TESTING=ON")
Invoke-Checked "Build" $CMake @("--build", $BuildDir, "--config", "Release", "--parallel")
Invoke-Checked "Regression tests" $CTest @("--test-dir", $BuildDir, "-C", "Release", "--output-on-failure")

Section "Configuring and building browser gateway"
Invoke-Checked "Gateway configure" $CMake @("-S", (Join-Path $Root "web-gateway"), "-B", $WebBuildDir, "-A", "x64")
Invoke-Checked "Gateway build" $CMake @("--build", $WebBuildDir, "--config", "Release", "--parallel")

$ServerExe = Join-Path $BuildDir "sim_server.exe"
$ClientExe = Join-Path $BuildDir "sim_client.exe"
$GatewayExe = Join-Path $WebBuildDir "harpoon_web_gateway.exe"
foreach ($program in $ServerExe, $ClientExe, $GatewayExe) {
    if (-not (Test-Path $program)) { Fail "Expected program was not produced: $program" }
}

# --- Launch ------------------------------------------------------------------
$logs = Join-Path $Root "logs"
New-Item -ItemType Directory -Force $logs | Out-Null
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$children = @()
$serverExit = 1
try {
    Section "Starting browser gateway"
    $gatewayArguments = @("--server", $GatewayServer, "--udp-port", $GatewayUdpPort, "--bind", $GatewayBind,
        "--http-port", $GatewayPort, "--web-root", (Join-Path $Root "web-ui"))
    if ($GatewayAllowedHosts) { $gatewayArguments += @("--allowed-host", $GatewayAllowedHosts) }
    $gateway = Start-Logged $GatewayExe $gatewayArguments (Join-Path $logs "web-gateway-$stamp")
    $children += $gateway
    $healthHost = if ($GatewayBind -eq "0.0.0.0") { "127.0.0.1" } else { $GatewayBind }
    $ready = $false
    for ($attempt = 0; $attempt -lt 10 -and -not $ready -and -not $gateway.HasExited; ++$attempt) {
        try {
            $reply = Invoke-WebRequest -UseBasicParsing -TimeoutSec 2 "http://${healthHost}:$GatewayPort/health"
            $ready = $reply.StatusCode -eq 200
        } catch { Start-Sleep -Seconds 1 }
    }
    if (-not $ready) { Fail "Browser gateway did not become healthy. See logs\web-gateway-$stamp.err.log" }
    Write-Host "Browser gateway: http://${healthHost}:$GatewayPort/"

    # PowerShell ignores case in names, so the loop needs another one than $Side.
    $clientSides = if ($Side -eq "all") { @("blue", "red", "neutral") } else { @($Side) }
    foreach ($clientSide in $clientSides) {
        Write-Host "Starting $clientSide client"
        $env:HARPOON_CLIENT_LOG = Join-Path $logs "client-$clientSide-$stamp.log"
        $children += Start-Logged $ClientExe @($clientSide, "127.0.0.1") (Join-Path $logs "client-$clientSide-$stamp")
    }
    if ($Side -eq "all") { Write-Host "All sides have a player: no computer opponent." }
    else { Write-Host "The computer commands BLUE or RED after 20 seconds while it has no player." }

    Section "Starting live server console"
    Write-Host "Press Ctrl-C to stop the session. Press Ctrl+Shift+G in a client to toggle server truth."
    & $ServerExe "--bind=$ServerBind" "--debug-view" (Join-Path $Root "scenarios/default.json")
    $serverExit = $LASTEXITCODE
} finally {
    # Also runs after Ctrl-C.
    Write-Host "`nStopping browser gateway and desktop clients..."
    $children | Where-Object { $_ -and -not $_.HasExited } | Stop-Process -Force -ErrorAction SilentlyContinue
}
exit $serverExit
