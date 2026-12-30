<#
.SYNOPSIS
    Update, build, and launch Harpoon MP on Windows 11 or 10.
.DESCRIPTION
    Windows counterpart of build_and_run.sh. Run build_and_run.cmd, or:
        powershell -ExecutionPolicy Bypass -File .\build_and_run.ps1
    It stops before launch if the update, configure, build, or tests fail.
    The SIM_SERVER_BIND environment variable works as described in
    docs/RUNNING.md.
.PARAMETER QtPath
    Qt MSVC kit, for example C:\Qt\6.8.3\msvc2022_64. Found automatically below
    C:\Qt when omitted.
.PARAMETER Side
    Plays the default scenario at once as blue, red, neutral (watch) or all (one
    window for each side and no computer opponent). When omitted, the start window
    asks for scenario and side.
.PARAMETER Tests
    Builds and runs the regression tests too. They take longer to compile than
    the game.
.PARAMETER Clean
    Deletes build\ and compiles everything again. Otherwise only what changed is
    compiled.
.PARAMETER BuildOnly
    Builds this folder exactly as it is: no update, no launch.
#>
# Keep this file ASCII: Windows PowerShell 5.1 misreads UTF-8 without a BOM.
param([string]$QtPath = "", [ValidateSet("", "blue", "red", "neutral", "all")][string]$Side = "",
    [switch]$Tests, [switch]$Clean, [switch]$BuildOnly)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$Branch = "version-2.7"
$Root = $PSScriptRoot
$BuildDir = Join-Path $Root "build"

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

$ServerBind = Setting "SIM_SERVER_BIND" "0.0.0.0"

Set-Location $Root
Write-Host "== Harpoon MP 2.7 update/build/run (Windows) =="
Write-Host "Repository: $Root"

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
    Fail "Visual Studio 2022 or newer with 'Desktop development with C++' is required. See docs/WINDOWS.md."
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
if (-not $BuildOnly) {
# Protect local work. The fast-forward update should never overwrite it.
$changes = Get-GitText @("status", "--porcelain")
if ($changes) {
    Write-Host $changes
    Fail "The checkout has local changes. Commit, stash or review them before updating."
}
$current = Get-GitText @("branch", "--show-current")
if ($current -ne $Branch) {
    Fail "Harpoon MP 2.7 builds must run from $Branch; current branch is '$current'. Switch with: git switch $Branch"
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
    & $PSCommandPath -QtPath $QtPath -Side $Side -Tests:$Tests -Clean:$Clean
    exit $LASTEXITCODE
}
Invoke-Checked "git log" "git" @("log", "-1", "--oneline")
} # BuildOnly

# --- Build and test ----------------------------------------------------------
Section "Stopping previous Harpoon MP instances before build"
# Windows also refuses to replace a program that is still running.
Get-Process -Name sim_server, sim_client -ErrorAction SilentlyContinue |
    Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 1

# Keep what is already compiled, unless it was made with other tools.
$testing = if ($Tests) { "ON" } else { "OFF" }
$version = if (Test-Path $vswhere) { & $vswhere -latest -products * -property installationVersion | Select-Object -First 1 }
$setup = "$Root | $VisualStudio $version | $QtPath | $(& $CMake --version | Select-Object -First 1)"
$setupFile = Join-Path $BuildDir "harpoon-setup.txt"
$kept = $false
if (-not (Test-Path $BuildDir)) {
    Section "Configuring a new build (tests: $testing)"
} elseif ($Clean -or -not (Test-Path $setupFile) -or (Get-Content $setupFile -Raw).Trim() -ne $setup) {
    Section "Removing the old build and configuring a new one (tests: $testing)"
    Remove-Item -LiteralPath $BuildDir -Recurse -Force
} else {
    $kept = $true
    Section "Updating the existing build (tests: $testing)"
}
$configure = @("-S", $Root, "-B", $BuildDir, "-A", "x64",
    "-DCMAKE_PREFIX_PATH=$($QtPath -replace '\\', '/')", "-DBUILD_TESTING=$testing")
& $CMake @configure | Out-Host
if ($LASTEXITCODE -ne 0) {
    if (-not $kept) { Fail "Configure failed (exit code $LASTEXITCODE)." }
    Write-Host "That did not work with the existing build. Starting again with a new one."
    Remove-Item -LiteralPath $BuildDir -Recurse -Force
    $kept = $false
    Invoke-Checked "Configure" $CMake $configure
}
Set-Content -LiteralPath $setupFile -Value $setup

Section "Building"
# One pool of compilers for all programs that are built at the same time.
$env:UseMultiToolTask = "true"
$env:EnforceProcessCountAcrossBuilds = "true"
& $CMake --build $BuildDir --config Release --parallel | Out-Host
if ($LASTEXITCODE -ne 0) {
    if ($kept) { Write-Host "If the reason is not clear, compile everything again: .\build_and_run.cmd -Clean" }
    Fail "The build failed (exit code $LASTEXITCODE)."
}
if ($Tests) {
    Section "Running regression tests"
    Invoke-Checked "Regression tests" $CTest @("--test-dir", $BuildDir, "-C", "Release", "--output-on-failure")
}

$ServerExe = Join-Path $BuildDir "sim_server.exe"
$ClientExe = Join-Path $BuildDir "sim_client.exe"
foreach ($program in $ServerExe, $ClientExe) {
    if (-not (Test-Path $program)) { Fail "Expected program was not produced: $program" }
}

if ($BuildOnly) {
    if ($Tests) { Write-Host "`nBuild and tests succeeded." }
    else { Write-Host "`nBuild succeeded. The tests were left out; -Tests builds and runs them." }
    exit 0
}

# --- Launch ------------------------------------------------------------------
$logs = Join-Path $Root "logs"
New-Item -ItemType Directory -Force $logs | Out-Null
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$children = @()
$serverExit = 1
try {
    # The start window asks for scenario and side and starts the server itself.
    if (-not $Side) {
        Section "Opening the start window"
        Write-Host "Choose a scenario and a side there. Closing the game ends this session."
        & $ClientExe --start | Out-Host
        $serverExit = $LASTEXITCODE
        exit $serverExit
    }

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
    Write-Host "`nStopping desktop clients..."
    $children | Where-Object { $_ -and -not $_.HasExited } | Stop-Process -Force -ErrorAction SilentlyContinue
}
exit $serverExit
