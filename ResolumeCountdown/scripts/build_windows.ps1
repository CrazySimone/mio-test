# Build locale su Windows (richiede Visual Studio 2022 con "Sviluppo di applicazioni desktop con C++", CMake e git).
# Uso (PowerShell, dalla radice del progetto):  .\scripts\build_windows.ps1
$ErrorActionPreference = 'Stop'

$vcpkgRoot = Join-Path $PSScriptRoot '..\vcpkg'
if (-not (Test-Path $vcpkgRoot)) {
    git clone https://github.com/microsoft/vcpkg.git $vcpkgRoot
    & "$vcpkgRoot\bootstrap-vcpkg.bat" -disableMetrics
}
& "$vcpkgRoot\vcpkg.exe" install glew:x64-windows-static

cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
    -DCMAKE_TOOLCHAIN_FILE="$vcpkgRoot\scripts\buildsystems\vcpkg.cmake" `
    -DVCPKG_TARGET_TRIPLET=x64-windows-static -DVCPKG_MANIFEST_MODE=OFF
cmake --build build --config Release

$dll = Resolve-Path 'build\Release\CountdownTimer.dll'
Write-Host "DLL pronta: $dll"

$dest = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Resolume Arena\Extra Effects'
if (Test-Path $dest) { Copy-Item $dll $dest -Force; Write-Host "Copiata in $dest. Riavvia Resolume." }
else { Write-Host "Copia manualmente la DLL in: $dest" }
