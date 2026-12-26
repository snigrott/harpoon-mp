# Compile and run Harpoon MP on Windows 11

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

The Qt online installer also works; choose the **MSVC 2022 64-bit** kit. A MinGW kit does not work with this build. OpenSSL is not needed on Windows.

## 2. Get the source (once)

```powershell
git clone --branch version-2.5 https://github.com/snigrott/harpoon-mp.git
cd harpoon-mp
```

## 3. Build and play

```powershell
.\build_and_run.cmd
```

Double-clicking `build_and_run.cmd` does the same. The launcher first asks which side you want to play; the computer commands the others. To skip the question, add `-Side blue`, `red`, `neutral` (watch) or `all` (no computer opponent). It then:

1. updates `version-2.5` from GitHub;
2. closes any running copy of the game and deletes `build\` and `build-web-gateway\`;
3. builds the server, desktop client and browser gateway, and runs the tests;
4. opens the client for your side, starts the browser gateway, and shows the server console in the same window.

The first build takes several minutes. Press **Ctrl-C** in the server window to end the session; the clients and gateway close with it.

The launcher stops if you have uncommitted changes or are on another branch. In that case use the manual steps below. If Qt is not below `C:\Qt`, pass its location:

```powershell
.\build_and_run.cmd -QtPath D:\Qt\6.8.3\msvc2022_64
```

## 4. Build by hand

Server, desktop client and tests:

```powershell
cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64" -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Browser gateway (optional):

```powershell
cmake -S web-gateway -B build-web-gateway -A x64
cmake --build build-web-gateway --config Release --parallel
```

The programs are written directly to `build\` and `build-web-gateway\`, not to a `Release` subfolder. Debug and Release builds therefore replace each other; use a second build folder to keep both. The build copies the Qt files beside `sim_client.exe`.

After `git pull`, run the build commands again. The server and every desktop client must be built from the same version.

## 5. Run by hand

Start the server in one window:

```powershell
.\build\sim_server.exe --scenario scenarios\default.json
```

Start each client in its own window (`blue`, `red` or `neutral`):

```powershell
.\build\sim_client.exe blue 127.0.0.1
```

To play in a browser, start the gateway and open <http://127.0.0.1:8088/>:

```powershell
.\build-web-gateway\harpoon_web_gateway.exe
```

Press Ctrl-C to stop the server or gateway. To close everything at once:

```powershell
Stop-Process -Name sim_server, sim_client, harpoon_web_gateway -ErrorAction SilentlyContinue
```

All options are listed in [RUNNING.md](RUNNING.md).

## 6. Play with other computers

On the server PC, find its address with `ipconfig` (the IPv4 address, for example `192.168.1.20`). Players then run:

```powershell
.\build\sim_client.exe red 192.168.1.20
```

Windows, macOS and Linux players can join the same game if everyone uses the same version.

The server PC must accept UDP port 7777. Allow it for **private networks** when Windows asks. If Windows does not ask, run this once in PowerShell **as administrator**:

```powershell
New-NetFirewallRule -DisplayName "Harpoon MP server" -Direction Inbound -Protocol UDP -LocalPort 7777 -Profile Private -Action Allow
```

Anyone who can reach that port can join either side, and traffic is not encrypted. Play only on a network or VPN you trust. Read [Security limitations](RUNNING.md#security-limitations) before opening the browser gateway to other computers.

To change launcher settings, set the variable first. This limits the server to your own PC:

```powershell
$env:SIM_SERVER_BIND = "127.0.0.1"
.\build_and_run.cmd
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
| CMake cannot download ENet or nlohmann/json | Check access to github.com, delete `build\` and try again. |
| Linking fails because `sim_server.exe` or `sim_client.exe` cannot be opened | The game is still running. Close it with the `Stop-Process` command above. |
| `sim_client.exe` reports a missing Qt DLL or platform plugin | Rebuild, or run `C:\Qt\6.8.3\msvc2022_64\bin\windeployqt.exe build\sim_client.exe`. |
| "Failed to create ENet server on UDP port 7777" | Another server is running. Close it first. |
| A client stays on "Connecting" | Check that the server is running, then the address and the firewall rule in step 6. |
| A client reports a version mismatch | Update and rebuild both computers. |
| Errors after changing Visual Studio or Qt | Delete `build\` and `build-web-gateway\`, then build again. |

Server logs are in `logs\`. If the server crashes, details are in `logs\harpoon-crash.log`.

There is no installer or standalone package yet: the programs read scenarios, maps and data from the `harpoon-mp` folder, so run them from there.
