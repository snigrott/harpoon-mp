# Harpoon MP on Windows

## Just play

**[Download HarpoonMP-2.7-Setup.exe](https://github.com/snigrott/harpoon-mp/releases/download/R2.7/HarpoonMP-2.7-Setup.exe)** and run it. [What is new](https://github.com/snigrott/harpoon-mp/releases/tag/R2.7) is on the release page. It needs 64-bit Windows 10 version 1903 or newer, no administrator rights and no other software.

Windows may warn about an unknown publisher, because the file is not signed: choose **More info**, then **Run anyway**. **Play Harpoon MP** in the Start menu opens the [start window](RUNNING.md#start-window): choose a scenario and a side, then **Start Game**. Logs are in `logs` in the game's folder, `%LOCALAPPDATA%\Programs\Harpoon MP`. A newer installer replaces the game and keeps [your own files](RUNNING.md#your-own-files) in the folder `player`; so does uninstalling.

To play with others, one player leaves **Players on other computers can join** ticked when starting the game. The others choose **Join a Game** and enter that PC's address, which its start window shows, or a name such as `game.example.org`. [Step 6](#6-play-with-other-computers) explains the firewall. Everybody needs the same version.

The rest of this guide is for building the game yourself. [Step 8](#8-make-the-installer) makes the installer.

# Compile and run on Windows 11

This guide takes a Windows 11 x64 PC from nothing installed to a running game. Windows 10 version 1903 or newer uses the same steps. Everything runs natively; WSL is not needed.

Use **PowerShell** for every command. Commands after step 2 run from the `harpoon-mp` folder.

## 1. Install the tools (once)

You need about 15 GB of free disk space and an internet connection.

```powershell
winget install --id Git.Git -e
winget install --id Kitware.CMake -e
winget install --id Python.Python.3.13 -e
winget install --id Microsoft.VisualStudio.2022.Community -e --override "--wait --passive --add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended"
```

If Visual Studio is already installed, open the Visual Studio Installer and make sure **Desktop development with C++** is selected.

**Close PowerShell and open a new window** so that it finds the new programs. Then install Qt:

```powershell
py -m pip install aqtinstall
py -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 --outputdir C:\Qt
```

The Qt online installer also works; choose the **MSVC 2022 64-bit** kit. A MinGW kit does not work with this build.

## 2. Get the source (once)

```powershell
git clone --branch version-2.7 https://github.com/snigrott/harpoon-mp.git
cd harpoon-mp
```

## 3. Build and play

```powershell
.\build_and_run.cmd
```

Double-clicking `build_and_run.cmd` does the same. The launcher:

1. updates `version-2.7` from GitHub;
2. closes any running copy of the game;
3. builds the server and desktop client in `build\`;
4. opens the [start window](RUNNING.md#start-window), where you choose scenario and side.

The first build takes several minutes. Later ones compile only what changed; after an update of Visual Studio, CMake or Qt it starts afresh by itself. Close the game to end the session; the server closes with it.

| Option | What it does |
|---|---|
| `-Side blue` | Plays the default scenario at once as `blue`, `red`, `neutral` (watch) or `all` (no computer opponent), with the server console. Press **Ctrl-C** there to end the session |
| `-Tests` | Builds and runs the tests too, which takes much longer |
| `-Clean` | Deletes `build\` first and compiles everything again |
| `-BuildOnly` | Builds the folder as it is, without updating or starting. It also works with changed files and on other branches |

The launcher stops if you have uncommitted changes or are on another branch. In that case use `-BuildOnly` or the manual steps below. If Qt is not below `C:\Qt`, pass its location:

```powershell
.\build_and_run.cmd -QtPath D:\Qt\6.8.3\msvc2022_64
```

## 4. Build by hand

Server and desktop client:

```powershell
cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64" -DBUILD_TESTING=OFF
cmake --build build --config Release --parallel
```

For the tests, use `-DBUILD_TESTING=ON` in the first command and then run `ctest --test-dir build -C Release --output-on-failure`.

The programs are written directly to `build\`, not to a `Release` subfolder. Debug and Release builds therefore replace each other; use a second build folder to keep both. The build copies the Qt files beside `sim_client.exe`.

After `git pull`, run the build commands again. The server and every desktop client must be built from the same version.

## 5. Run by hand

`.\build\sim_client.exe` opens the start window, which starts the server for you. To run them separately:

Start the server in one window:

```powershell
.\build\sim_server.exe --scenario scenarios\default.json
```

Start each client in its own window (`blue`, `red` or `neutral`):

```powershell
.\build\sim_client.exe blue 127.0.0.1
```

Press Ctrl-C to stop the server. To close everything at once:

```powershell
Stop-Process -Name sim_server, sim_client -ErrorAction SilentlyContinue
```

All options are listed in [RUNNING.md](RUNNING.md).

## 6. Play with other computers

On the server PC, find its address with `ipconfig` (the IPv4 address, for example `192.168.1.20`). Players then run:

```powershell
.\build\sim_client.exe red 192.168.1.20
```

Windows, macOS and Linux players can join the same game if everyone uses the same version.

The server PC must accept UDP port 28150. Allow it for **private networks** when Windows asks. If Windows does not ask, run this once in PowerShell **as administrator**:

```powershell
New-NetFirewallRule -DisplayName "Harpoon MP server" -Direction Inbound -Protocol UDP -LocalPort 28150 -Profile Private -Action Allow
```

Anyone who can reach that port can join either side, and traffic is not encrypted. Play only on a network or VPN you trust. Read [Security limitations](RUNNING.md#security-limitations) before opening the port to other computers.

To change launcher settings, set the variable first. This limits the server to your own PC when you start with `-Side`:

```powershell
$env:SIM_SERVER_BIND = "127.0.0.1"
.\build_and_run.cmd -Side blue
```

## 7. Troubleshooting

| Problem | What to do |
|---|---|
| `git`, `cmake` or `py` is not recognized | Open a new PowerShell window after installing. |
| "running scripts is disabled on this system" | Run `build_and_run.cmd`, not `build_and_run.ps1`. |
| "Visual Studio 2022 or newer ... is required" | Add **Desktop development with C++** in the Visual Studio Installer. |
| "No Qt 6 MSVC 64-bit kit found" or `Could not find Qt6` | Check that `C:\Qt\6.8.3\msvc2022_64` exists, or pass the correct path. |
| "Could not create named generator Visual Studio 18 2026" or a similar message | Update CMake: `winget upgrade --id Kitware.CMake -e`. |
| "The checkout has local changes" | Run `git status`. Commit or stash your changes, or build by hand. |
| CMake cannot download ENet, nlohmann/json, miniaudio or libwebp | Check access to github.com, delete `build\` and try again. |
| Linking fails because `sim_server.exe` or `sim_client.exe` cannot be opened | The game is still running. Close it with the `Stop-Process` command above. |
| `sim_client.exe` reports a missing Qt DLL or platform plugin | Rebuild, or run `C:\Qt\6.8.3\msvc2022_64\bin\windeployqt.exe build\sim_client.exe`. |
| "Failed to create ENet server on UDP port 28150" | Another server is running. Close it first. |
| A client stays on "Connecting" | Check that the server is running, then the address and the firewall rule in step 6. |
| A client reports a version mismatch | Update and rebuild both computers. |
| Errors after changing Visual Studio or Qt | `.\build_and_run.cmd -Clean`, or delete `build\` and build again. |

Server logs are in `logs\`. If the server crashes, details are in `logs\harpoon-crash.log`.

A build you made yourself reads scenarios, maps and data from the `harpoon-mp` folder, so run it from there.

## 8. Make the installer

GitHub does this when asked: open the [Windows installer workflow](https://github.com/snigrott/harpoon-mp/actions/workflows/windows-installer.yml), choose **Run workflow** on `version-2.7` and tick **Replace the installer of the R2.7 release**. It builds the installer, installs it on a clean Windows computer, starts a game, and only then replaces the file in the [R2.6 release](https://github.com/snigrott/harpoon-mp/releases/tag/R2.7). The last line there says which commit it was built from. The rest of that text is yours to edit. The steps below make an installer yourself.

The installer is built on macOS or Linux; a Windows PC is not needed. Commit your changes first: the game data comes from the last commit.

1. Get the tools. Any folder will do; `~/hw` is used here. You also need CMake, Ninja and Python 3.

   ```sh
   mkdir -p ~/hw && cd ~/hw
   python3 -m venv py && py/bin/pip install aqtinstall
   py/bin/aqt install-qt windows desktop 6.8.3 win64_llvm_mingw --outputdir qt
   py/bin/aqt install-qt mac desktop 6.8.3 clang_64 --outputdir qt      # Linux: linux desktop 6.8.3 linux_gcc_64
   ```

   Download [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases) for your computer (the `ucrt` file; 20261215 was used for R2.5) and unpack it in the same folder.

2. Build the game and collect its files in `out/stage`. The output folder must be new.

   ```sh
   cd harpoon-mp
   packaging/windows/build.sh ~/hw/llvm-mingw-*-ucrt-* ~/hw/qt/6.8.3/llvm-mingw_64 ~/hw/qt/6.8.3/macos ~/hw/out
   ```

   `out/stage` already is the complete game: copied to a Windows PC, it runs from `Play Harpoon MP.exe`.

3. Make the installer with [Inno Setup 6](https://jrsoftware.org/isinfo.php), on Windows or in [Wine](https://www.winehq.org/):

   ```sh
   wine "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" "/DStage=$(winepath -w ~/hw/out/stage)" "/O$(winepath -w ~/hw/out)" "$(winepath -w packaging/windows/harpoon-mp.iss)"
   ```

4. Install `HarpoonMP-2.7-Setup.exe`, on Windows if you can, and start a game before you give it to others.
