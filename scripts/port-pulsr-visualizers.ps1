# Makes X-Amp/Assets/pulsr: pulsrweb's own looks, packed to run inside the player.
#
#   pwsh ./scripts/port-pulsr-visualizers.ps1 -Pulsrweb <checkout with npm install done> -Naga <naga.exe>
#
# The checkout also needs vite and puppeteer-core. naga is `cargo install naga-cli`. Which looks are
# packed is LOOKS in scripts/pulsr/build.mjs; each also needs its line in X-Amp/Visuals/Catalog.cpp.
param(
    [Parameter(Mandatory)][string]$Pulsrweb,
    [Parameter(Mandatory)][string]$Naga,
    [string]$Chrome = "$env:ProgramFiles\Google\Chrome\Application\chrome.exe"
)
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

$tools = Join-Path $PSScriptRoot "pulsr"
$out = Join-Path $PSScriptRoot "../X-Amp/Assets/pulsr"
$wgsl = Join-Path ([IO.Path]::GetTempPath()) "x-amp-wgsl"
New-Item -ItemType Directory -Force $out | Out-Null
$fxc = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\fxc.exe" | Select-Object -Last 1 -ExpandProperty FullName

node "$tools/build.mjs" $Pulsrweb "$out/pulsr.js"
$looks = (Select-String "$tools/build.mjs" -Pattern "^export const LOOKS = \[(.+)\]").Matches[0].Groups[1].Value -replace "[' ]" -split ","
node "$tools/files.mjs" $Pulsrweb $out
node "$tools/rehearse.mjs" "$out/pulsr.js" $wgsl $out @looks
python "$tools/shaders.py" $wgsl "$out/shaders.bin" $Naga $fxc
node "$tools/sheets.mjs" $Pulsrweb $out $Chrome
Remove-Item -Recurse -Force "$out/assets" -ErrorAction SilentlyContinue
Copy-Item "$Pulsrweb/LICENSE" "$out/pulsrweb-LICENSE.txt"
Copy-Item "$Pulsrweb/node_modules/three/LICENSE" "$out/three-LICENSE.txt"
