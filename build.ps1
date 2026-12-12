# Builds both apps into .\build and copies the Qt DLLs next to FillHelper.exe.
# Usage:  .\build.ps1         then run  .\build\FillHelper.exe
$ErrorActionPreference = 'Stop'
$qt = 'C:\Qt\6.10.3\mingw_64'
$mingw = 'C:\Qt\Tools\mingw1310_64'   # the compiler Qt was built with; don't mix with C:\mingw64

$env:PATH = "$qt\bin;$mingw\bin;$env:PATH"
cmake -S $PSScriptRoot -B "$PSScriptRoot\build" -G 'MinGW Makefiles' `
      -DCMAKE_PREFIX_PATH="$qt" -DCMAKE_CXX_COMPILER="$mingw\bin\g++.exe" -DCMAKE_BUILD_TYPE=Debug
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build "$PSScriptRoot\build" -j
if ($LASTEXITCODE) { exit $LASTEXITCODE }
windeployqt --no-translations --verbose 0 "$PSScriptRoot\build\FillHelper.exe"
