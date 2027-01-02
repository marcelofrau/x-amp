# Build — X-Amp v2

The native C++20 scaffold builds with Visual Studio 2022 Community, CMake 3.25+, MSVC v143 with the UWP C++ tools, and Windows SDK 10.0.26100.0. Use PowerShell 7 to run the scripts. The app currently targets x64 with minimum Windows version 10.0.19041.0.

## Local workflow

```powershell
pwsh ./scripts/open-vs.ps1             # Generate and open build/app-x64/X-Amp.sln
pwsh ./scripts/open-vs.ps1 -NoOpen     # Generate the solution only
pwsh ./scripts/build.ps1               # Build Debug x64 and run the existing tests
pwsh ./scripts/build.ps1 -Configuration Release
pwsh ./scripts/package.ps1             # Build and sign the Release x64 MSIX
pwsh ./scripts/run.ps1                 # Build, register and launch Debug locally
```

Open `build/app-x64/X-Amp.sln` in Visual Studio 2022. CMake generates this solution with machine-specific paths; the legacy C# solution in `legacy-csharp-scaffold/` is separate. The tests build independently under `build/tests-x64/`. When using only the Visual Studio IDE, select the **X-Amp** startup project and **Debug | x64**.

`package.ps1` uses or creates a local code-signing certificate whose subject matches the manifest publisher. It puts the MSIX, public certificate and dependencies under `AppPackages/<configuration>/`, and creates the distributable ZIP under `AppPackages/`. Package version currently comes from `X-Amp/Package.appxmanifest`. See [Xbox deployment](DEPLOY-XBOX.md) for installing the result.

`run.ps1` builds the app and tests, stages the build's development layout, registers it with Windows and launches it. Windows Developer Mode must be enabled; no signing certificate is needed. Use `-SkipBuild` to reuse an existing build or `-Configuration Release` for Release. Close X-Amp before running the script.

The development layout lives under `%LOCALAPPDATA%\X-Amp-Dev\layout`, rather than the repository, so Windows can register it even when the repository is reached through a symbolic link.

If a regular MSIX installation is present, the script asks before removing it for the current user. It backs up and restores the files in LocalState, but Windows-managed settings and credentials may be lost. If registration fails after removal, the backup path printed by the script remains available. `package.ps1` remains the separate signed-package workflow.

After an interrupted migration, while X-Amp is not installed, pass the printed `LocalState` backup directory to restore it during registration:

```powershell
pwsh ./scripts/run.ps1 -SkipBuild -RestoreLocalState "C:\path\to\backup\LocalState"
```

To try the first-run experience again, close X-Amp and run:

```powershell
pwsh ./scripts/run.ps1 -Reset
# Or reuse an existing package:
pwsh ./scripts/run.ps1 -SkipBuild -Reset
```

`-Reset` moves `config.ini`, `playlist.m3u8`, and the local welcome MP3 into a timestamped backup under `%LOCALAPPDATA%\X-Amp-Backups` before launch. The app creates fresh settings and a new welcome playlist; restore those files from the printed backup path while the app is closed to recover the previous state. Other app data, including skins, imported files, X-Files connections and credentials, is left intact, so this is not a full factory reset.

## Planned toolchain additions

- Visual Studio 2022 with Desktop development with C++ and Universal Windows Platform development workloads + MSVC v143 x64/x64 UWP tools + Windows SDK 10.0.26100.
- MSBuild from VS2022 instance (resolve via `vswhere`; existing commands used `C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe`).
- x64 only. C++20 (`/std:c++20`). UWP target UAP 10.0.19041.0 / min 10.0.17763 per manifest decision.
- NuGet (VS bundled `nuget.exe` or `msbuild -t:Restore` if PackageReference proves on UWP C++; choose pattern proven by sibling in M0 notes). Pin `FFmpegInteropX.UWP.FFmpeg` 8.1.2 (M1).
- ImGui vendored source under `third_party/imgui` pinned release; built as part of app (x64 Release/Debug).
- Node/PowerShell 7 `pwsh` for scripts; scripts use `$ErrorActionPreference='Stop'` and clear failures.

## Planned repository layout

```text
build/app-x64/X-Amp.sln     Generated Visual Studio solution
X-Amp/                      Native UWP source (C++ files + manifest + assets)
  App/ Platform/ Core/ Audio/ Navigation/ UI/ Assets/
third_party/imgui/          Pinned MIT ImGui source (D3D12 backend used)
tests/X-Amp.Tests/          Console test exe (pure Core tests)
scripts/build.ps1
scripts/package.ps1
scripts/clean.ps1
docs/
```

Existing `Core/`, `UI/Visualizers` etc. C# tree removed or replaced as documented M0.

## Build Requirements Details

- App project output `.exe` + assets copied into AppX layout; C++ runtime DLLs app-local for UWP (static `/MT` vs dynamic app-local—follow sibling proven pattern; ensure Xbox install has needed runtime).
- FFmpeg DLLs x64 copied from NuGet package to app output/package; do not reference managed `FFmpegInteropX` assembly unless ADR changes (plan: raw libs).
- Fonts under `Assets/fonts` with license text; included in package.
- Signing: development test signing certificate matching manifest publisher; CI uses cert/secret or unsigned build artifact documented; do not commit private keys.
- Versioning: inspect existing `version.txt`, `build_counter.txt`, `Directory.Build.props` / project scripts before changing; preserve scheme `Major.Minor.Patch.BuildCounter`. PreBuild counter increment deterministic and no double-increment on solution builds for multiple projects; implement in script/M0 and test. Tags `v*` trigger CI release per existing workflow intent.

## CI

Update `.github/workflows/ci.yml` for native UWP build on `windows-latest` (VS2022 + UWP/SDK components may need setup; if hosted image lacks UWP C++ tools, document and pin runner image or install workload step). Steps: checkout, restore NuGet, build x64 Release, run unit tests, package layout/zip artifact, optional release on tag. Build logs capture full MSBuild output for diagnosis; CI failure must surface exact error not truncated status.

## Verification Matrix

| Check | Command/local | Evidence |
|---|---|---|
| Core unit tests | test exe | pass output |
| Debug/Release x64 build | scripts/build.ps1 | clean build no errors; warning log reviewed |
| Package + manifest/assets | scripts/package.ps1 | AppPackages zip contents |
| Fresh-ish restore | clean outputs + restore/build | reproducible |
| Xbox install | [DEPLOY-XBOX.md](DEPLOY-XBOX.md) | device log/observations |
