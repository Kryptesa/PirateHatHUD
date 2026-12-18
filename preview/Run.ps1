param(
  [string]$Day,
  [string]$Cavern,
  [switch]$BuildOnly,
  [switch]$NoBuild
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'build/preview'
New-Item -ItemType Directory -Force -Path $out | Out-Null

# The upstream DX11 sample accepts uncompressed TGA. Keep local scene files out of the repo.
Add-Type -AssemblyName System.Drawing
function Write-PreviewTexture([string]$InputFile, [string]$OutputFile) {
  $image = [Drawing.Bitmap]::new((Resolve-Path -LiteralPath $InputFile).Path)
  try {
    if ($image.Width -gt 8192 -or $image.Height -gt 8192) { throw 'Preview image exceeds 8192 px.' }
    $rect = [Drawing.Rectangle]::new(0, 0, $image.Width, $image.Height)
    $pixels = $image.LockBits($rect, 'ReadOnly', 'Format32bppArgb')
    try {
      $buffer = [byte[]]::new(18 + $image.Width * $image.Height * 4)
      $buffer[2] = 2
      [BitConverter]::GetBytes([uint16]$image.Width).CopyTo($buffer, 12)
      [BitConverter]::GetBytes([uint16]$image.Height).CopyTo($buffer, 14)
      $buffer[16] = 32
      $buffer[17] = 40
      for ($y = 0; $y -lt $image.Height; $y++) {
        $row = [IntPtr]::Add($pixels.Scan0, $y * $pixels.Stride)
        [Runtime.InteropServices.Marshal]::Copy($row, $buffer, 18 + $y * $image.Width * 4, $image.Width * 4)
      }
      [IO.File]::WriteAllBytes((Join-Path $out $OutputFile), $buffer)
    } finally { $image.UnlockBits($pixels) }
  } finally { $image.Dispose() }
}
Write-PreviewTexture "$root/assets/icon.png" 'icon.tga'
if ($Day) { Write-PreviewTexture $Day 'day.tga' }
if ($Cavern) { Write-PreviewTexture $Cavern 'cavern.tga' }

if (-not $NoBuild) {
  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
  $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  if (-not $vs) { throw 'The Visual Studio x64 C++ toolchain is required.' }
  $tools = Join-Path $vs 'Common7/IDE/CommonExtensions/Microsoft/CMake'
  $cmake = Join-Path $tools 'CMake/bin/cmake.exe'
  $dev = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
  $original = @{}
  try {
    $vars = & $env:ComSpec /d /c "call `"$dev`" -no_logo -arch=x64 -host_arch=x64 >nul && set"
    if ($LASTEXITCODE) { throw 'Failed to initialize the compiler.' }
    foreach ($line in $vars) {
      if ($line -match '^([^=]+)=(.*)$') {
        $original[$Matches[1]] = [Environment]::GetEnvironmentVariable($Matches[1], 'Process')
        [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
      }
    }
    & $cmake -S $PSScriptRoot -B $out -G Ninja "-DCMAKE_MAKE_PROGRAM=$tools/Ninja/ninja.exe" -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_CXX_SCAN_FOR_MODULES=OFF
    if ($LASTEXITCODE) { throw 'Preview configuration failed.' }
    & $cmake --build $out --parallel 10
    if ($LASTEXITCODE) { throw 'Preview build failed.' }
    if ($BuildOnly) {
      & "$tools/CMake/bin/ctest.exe" --test-dir $out --output-on-failure
      if ($LASTEXITCODE) { throw 'Preview tests failed.' }
    }
  } finally {
    foreach ($entry in $original.GetEnumerator()) {
      [Environment]::SetEnvironmentVariable($entry.Key, $entry.Value, 'Process')
    }
  }
}
if (-not $BuildOnly) {
  Start-Process -FilePath "$out/PirateHatPreview.exe" -WorkingDirectory $root
}
