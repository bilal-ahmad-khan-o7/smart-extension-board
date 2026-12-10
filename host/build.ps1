# Builds and runs the host-side unit tests (and the scenario simulator) with any g++.
#   powershell -ExecutionPolicy Bypass -File host\build.ps1
#   powershell -ExecutionPolicy Bypass -File host\build.ps1 -Scenario   # also runs the evening scenario (build/evening_scenario.csv)
param([switch]$Scenario)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$src  = Join-Path $here '..\firmware\SmartExtensionBoard\src'
$out  = Join-Path $here 'build'
New-Item -ItemType Directory -Force $out | Out-Null

$core  = Get-ChildItem (Join-Path $src 'core') -Filter *.cpp | ForEach-Object { $_.FullName }
$flags = @('-std=c++14', '-O1', '-Wall', '-Wextra', '-Wshadow', '-I', $src, '-I', $here)

$tests = Get-ChildItem (Join-Path $here 'tests') -Filter *.cpp | ForEach-Object { $_.FullName }
$exe   = Join-Path $out 'unit_tests.exe'
& g++ @flags @core (Join-Path $here 'BoardSim.cpp') @tests -o $exe
if ($LASTEXITCODE -ne 0) { throw 'test build failed' }
& $exe
if ($LASTEXITCODE -ne 0) { throw 'unit tests failed' }

if ($Scenario) {
  $sim = Join-Path $out 'evening_scenario.exe'
  & g++ @flags @core (Join-Path $here 'BoardSim.cpp') (Join-Path $here 'scenario\evening_scenario.cpp') -o $sim
  if ($LASTEXITCODE -ne 0) { throw 'scenario build failed' }
  & $sim (Join-Path $out 'evening_scenario.csv')
}
