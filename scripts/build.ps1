# Builds the manager app (.NET 8) and the shell extension (C++/CMake) into .\dist
# Prerequisites: .NET 8 SDK, Visual Studio 2022 Build Tools ("Desktop development with C++" + Windows 11 SDK), CMake.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$dist = Join-Path $root 'dist'

if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }

Write-Host '== Manager app ==' -ForegroundColor Cyan
dotnet publish "$root\src\MovieTagger.App\MovieTagger.App.csproj" -c Release -r win-x64 --self-contained -o $dist
if ($LASTEXITCODE -ne 0) { throw 'dotnet publish failed' }

Write-Host '== Shell extension ==' -ForegroundColor Cyan
cmake -S "$root\src\shell" -B "$root\build\shell" -A x64
if ($LASTEXITCODE -ne 0) { throw 'cmake configure failed' }
cmake --build "$root\build\shell" --config Release
if ($LASTEXITCODE -ne 0) { throw 'cmake build failed' }
Copy-Item "$root\build\shell\Release\MovieTagger.Shell.dll" $dist

Copy-Item "$root\package" "$dist\package" -Recurse
Write-Host "Done. Output: $dist  -> now run scripts\install.ps1 as Administrator" -ForegroundColor Green
