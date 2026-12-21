[CmdletBinding()]
param([string]$RuntimeDir, [string]$CMake = "cmake")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
$version = [regex]::Match((Get-Content CMakeLists.txt -Raw),'project\(MountainFlightJolt VERSION ([\d.]+)').Groups[1].Value
if (!$version) { throw "Missing project version" }
if (!(Test-Path build/CMakeCache.txt)) {
    & $CMake -S . -B build -A x64
    if ($LASTEXITCODE) { throw "Configure failed" }
} elseif ($CMake -eq "cmake") {
    $CMake = (Select-String '^CMAKE_COMMAND:INTERNAL=' build/CMakeCache.txt).Line.Split('=')[1]
}
& $CMake --build build --config Release --target MountainFlight -- /m:1 /nr:false
if ($LASTEXITCODE) { throw "Release build failed" }
if (!$RuntimeDir) {
    $vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $RuntimeDir = (Get-ChildItem "$vs/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT" -Directory |
        Sort-Object { [version]$_.Parent.Parent.Name } -Descending | Select-Object -First 1).FullName
}
if (!$RuntimeDir) { throw "Supply -RuntimeDir pointing to the x64 Microsoft.VC*.CRT redistributables" }
$name = "MountainFlight-$version-windows-x64"
$out = Join-Path $root "out/itch"
$stage = Join-Path $root ("build/itch-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $out,"$stage/licenses" | Out-Null
Copy-Item build/Release/MountainFlight.exe $stage
Copy-Item assets $stage -Recurse
foreach ($dll in 'msvcp140','msvcp140_atomic_wait','vcruntime140','vcruntime140_1') {
    Copy-Item -LiteralPath "$RuntimeDir/$dll.dll" -Destination $stage
}
Copy-Item build/_deps/joltphysics-src/LICENSE "$stage/licenses/Jolt.txt"
Copy-Item build/_deps/raylib-src/LICENSE "$stage/licenses/raylib.txt"
Copy-Item build/_deps/raylib-src/src/external/glfw/LICENSE.md "$stage/licenses/GLFW.txt"
Copy-Item scripts/itch-readme.txt "$stage/README.txt"
$exe = [IO.File]::ReadAllBytes("$stage/MountainFlight.exe")
if ([BitConverter]::ToUInt16($exe,[BitConverter]::ToInt32($exe,60)+4) -ne 0x8664) { throw "Expected x64" }
$archive = Join-Path $out "$name.zip"
Add-Type -AssemblyName System.IO.Compression.FileSystem
$temp = "$stage.zip"
[IO.Compression.ZipFile]::CreateFromDirectory($stage,$temp)
$check = "$stage-check"
[IO.Compression.ZipFile]::ExtractToDirectory($temp,$check)
foreach ($file in Get-ChildItem $stage -File -Recurse) {
    $relative = $file.FullName.Substring($stage.Length + 1)
    if ((Get-FileHash $file.FullName).Hash -ne (Get-FileHash (Join-Path $check $relative)).Hash) { throw "Mismatch in $relative" }
}
Copy-Item $temp $archive -Force
Write-Output "Verified $archive"
Write-Output "Extracted test copy at $check"
Get-FileHash $archive
