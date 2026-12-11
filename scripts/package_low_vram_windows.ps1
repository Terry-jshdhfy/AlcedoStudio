#requires -Version 5.1
# Build and package the fork, without enabling upstream auto-install updates.
param(
    [string]$QtPrefix = $env:ALCEDO_QT_PREFIX,
    [string]$VcpkgRoot = $env:VCPKG_ROOT,
    [string]$FilmPrintResourceDir = $env:ALCEDO_FILM_PRINT_RESOURCE_DIR,
    [int]$Jobs = 4,
    [string]$OutputDir = "build/low-vram-package"
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/..").Path
Set-Location -LiteralPath $root
function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed (exit $LASTEXITCODE): $Arguments" }
}
if (-not $QtPrefix -or -not $VcpkgRoot -or -not $FilmPrintResourceDir) {
    throw "Set ALCEDO_QT_PREFIX, VCPKG_ROOT and ALCEDO_FILM_PRINT_RESOURCE_DIR."
}
$QtPrefix = (Resolve-Path $QtPrefix).Path
$VcpkgRoot = (Resolve-Path $VcpkgRoot).Path
$FilmPrintResourceDir = (Resolve-Path $FilmPrintResourceDir).Path
$buildDir = Join-Path $root 'build/low-vram-release'
$installDir = Join-Path $root 'build/low-vram-install'
$OutputDir = [IO.Path]::GetFullPath($OutputDir)
$wrapper = Join-Path $root 'scripts/msvc_env.cmd'
$duck = Join-Path $root 'alcedo_studio/third_party/libduckdb-windows'
$extensions = Join-Path $duck 'extensions'
foreach ($file in @('duckdb.dll','duckdb.lib','duckdb.h','extensions/fts.duckdb_extension','extensions/vss.duckdb_extension')) {
    if (-not (Test-Path (Join-Path $duck $file))) { throw "Missing DuckDB dependency: $file" }
}
$installed = Join-Path $VcpkgRoot 'installed'
$tools = Join-Path $installed 'x64-windows/tools'
# Add tool directories, including the matching protoc, slangc, and spirv-val.
foreach ($name in @('shader-slang','spirv-tools','protobuf','grpc')) {
    $dir = Join-Path $tools $name
    if (Test-Path $dir) { $env:Path = "$dir;$env:Path" }
}
$protoc = Get-ChildItem $tools -Filter protoc.exe -Recurse -File | Select-Object -First 1
if (-not $protoc) { throw "protoc.exe not found in vcpkg tools." }
$env:PROTOC = $protoc.FullName
$env:Path = "$QtPrefix/bin;$duck;$env:Path"
Invoke-Checked $wrapper @('--preset','win_release','-B',$buildDir,
    "-DCMAKE_TOOLCHAIN_FILE=$VcpkgRoot/scripts/buildsystems/vcpkg.cmake",
    "-DVCPKG_INSTALLED_DIR=$installed",'-DVCPKG_TARGET_TRIPLET=x64-windows',
    "-DCMAKE_INSTALL_PREFIX=$installDir","-DALCEDO_QT_PREFIX=$QtPrefix",
    "-DCMAKE_PREFIX_PATH=$QtPrefix","-DALCEDO_FILM_PRINT_RESOURCE_DIR=$FilmPrintResourceDir",
    "-DALCEDO_DUCKDB_FTS_EXTENSION=$extensions/fts.duckdb_extension",
    "-DALCEDO_DUCKDB_VSS_EXTENSION=$extensions/vss.duckdb_extension",
    '-DALCEDO_UPDATE_ALLOW_INSTALL=OFF','-DALCEDO_UPDATE_CHANNEL=beta',
    '-DPUERHLAB_USE_SYSTEM_GRPC_PROTOBUF=ON',
    '-DALCEDO_BUILD_SEMANTIC_SIDECAR=ON',
    "-DALCEDO_SLANGC_EXECUTABLE=$env:ALCEDO_SLANGC_EXECUTABLE",
    '-DALCEDO_BUILD_TESTS=OFF')
Invoke-Checked $wrapper @('--build',$buildDir,'--parallel',"$Jobs")
if (Test-Path $installDir) { Remove-Item $installDir -Recurse -Force }
Invoke-Checked $wrapper @('--install',$buildDir,'--component','Unspecified')
# A hosted Windows runner may have the loader but no usable physical Vulkan GPU.
# Verify runtime assets without pretending a hardware test passed; check assets explicitly.
Invoke-Checked 'powershell.exe' @('-NoProfile','-ExecutionPolicy','Bypass','-File',
    (Join-Path $root 'scripts/verify_windows_install_tree.ps1'),'-InstallDir',$installDir,
    '-RequireFilmPrintResources','-SkipVulkanAssetCheck')
$bin = Join-Path $installDir 'bin'
foreach ($file in @('alcedo_main.exe','alcedo-gpu-check.exe','VulkanContext.dll','vulkan/runtime-assets.sha256')) {
    if (-not (Test-Path (Join-Path $bin $file) -PathType Leaf)) { throw "Missing Vulkan payload: $file" }
}
if (-not (Get-ChildItem "$bin/vulkan" -Filter '*.spv' -File)) { throw 'Missing SPIR-V kernels.' }
if (-not (Get-ChildItem "$bin/vulkan" -Filter '*.kernels' -File)) { throw 'Missing Vulkan kernel catalogs.' }
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
Invoke-Checked 'cpack' @('--config',"$buildDir/CPackConfig.cmake",'-G','NSIS','-B',$OutputDir,
    '-D','CPACK_PACKAGE_FILE_NAME=AlcedoStudio-0.3.8-LowVRAM-Alpha1-Windows-x64',
    '-D','CPACK_PACKAGE_INSTALL_DIRECTORY=Alcedo Studio LowVRAM',
    '-D','CPACK_NSIS_DISPLAY_NAME=Alcedo Studio LowVRAM Alpha1',
    '-D','CPACK_NSIS_PACKAGE_NAME=Alcedo Studio LowVRAM',
    '-D','CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL=OFF')
$exe = Join-Path $OutputDir 'AlcedoStudio-0.3.8-LowVRAM-Alpha1-Windows-x64.exe'
if (-not (Test-Path $exe -PathType Leaf)) { throw 'NSIS did not generate the expected EXE.' }
$staged = @(Get-ChildItem "$OutputDir/_CPack_Packages" -Filter alcedo_main.exe -Recurse -File)
if ($staged.Count -eq 0) { throw 'No application staging tree produced by NSIS.' }
foreach ($app in $staged) {
    Invoke-Checked 'powershell.exe' @('-NoProfile','-ExecutionPolicy','Bypass','-File',
        (Join-Path $root 'scripts/verify_windows_install_tree.ps1'),'-InstallDir',$app.Directory.Parent.FullName,
        '-RequireFilmPrintResources','-SkipVulkanAssetCheck')
    foreach ($file in @('alcedo-gpu-check.exe','VulkanContext.dll','vulkan/runtime-assets.sha256')) {
        if (-not (Test-Path (Join-Path $app.Directory.FullName $file))) { throw "Missing packaged Vulkan file: $file" }
    }
}
$hash = (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant()
Set-Content -Path "$exe.sha256" -Encoding ascii -Value "$hash  $([IO.Path]::GetFileName($exe))"
$commit = (& git rev-parse HEAD).Trim()
Set-Content -Path "$exe.commit" -Encoding ascii -Value $commit
Write-Host "Installer: $exe"
