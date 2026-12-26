# Run from the repository root in the x64 MSVC environment.
param(
    [Parameter(Mandatory)][string]$BuildDir,
    [Parameter(Mandatory)][string]$Name
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
New-Item -ItemType Directory -Path $Name | Out-Null
Copy-Item "$BuildDir/src/app/cines.exe", 'LICENSE', 'NOTICE' -Destination $Name
windeployqt --release --no-compiler-runtime --no-translations --no-system-d3d-compiler "$Name/cines.exe"

# Ship the redistributable runtime alongside the executable. Users should
# be able to run the extracted ZIP without installing anything as admin.
$crt = @(Get-Item "$env:VCToolsRedistDir/x64/Microsoft.VC*.CRT" -ErrorAction Stop)
if ($crt.Count -ne 1) { throw "Expected one x64 redistributable CRT directory, found $($crt.Count)" }
Copy-Item "$($crt[0].FullName)/*.dll" -Destination $Name
7z a "$Name.zip" "$Name"

# Verify the archive with Qt off PATH. The runner also has a machine-wide
# VC runtime, so check where the process actually loaded each library.
$testDir = Join-Path $env:RUNNER_TEMP 'cines-portable'
Expand-Archive "$Name.zip" -DestinationPath $testDir
$root = Join-Path $testDir $Name
foreach ($file in 'platforms/qwindows.dll','Qt6Svg.dll','imageformats/qsvg.dll') {
    if (!(Test-Path "$root/$file")) { throw "Missing $file" }
}
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
Remove-Item Env:QT_PLUGIN_PATH -ErrorAction SilentlyContinue
$game = Start-Process "$root/cines.exe" -WorkingDirectory $testDir -PassThru
try {
    if (!$game.WaitForInputIdle(30000)) { throw 'CINES did not start' }
    for ($i = 0; $i -lt 40; $i++) {
        $game.Refresh()
        if ($game.HasExited) { throw "CINES exited with $($game.ExitCode)" }
        if ($game.MainWindowTitle -eq 'CINES') { break }
        Start-Sleep -Milliseconds 250
    }
    if ($game.MainWindowTitle -ne 'CINES') { throw 'No CINES board window' }
    foreach ($dll in 'msvcp140.dll','vcruntime140.dll','vcruntime140_1.dll','Qt6Core.dll') {
        $module = $game.Modules | Where-Object ModuleName -eq $dll
        if ($module.FileName -ne (Join-Path $root $dll)) { throw "$dll did not load from $root" }
    }
} finally {
    if (!$game.HasExited) { $game.Kill() }
}
