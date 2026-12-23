#requires -Version 5.1
# Build and package the fork, without enabling upstream auto-install updates.
param(
    [string]$QtPrefix = $env:ALCEDO_QT_PREFIX,
    [string]$VcpkgRoot = $env:VCPKG_ROOT,
    [string]$FilmPrintResourceDir = $env:ALCEDO_FILM_PRINT_RESOURCE_DIR,
    [int]$Jobs = 4,
    [string]$OutputDir = "build/low-vram-package",
    [switch]$BuildOnly,
    [switch]$CompileOnly,
    [switch]$EnableSpectral,
    [switch]$PackageOnly,
    [switch]$StaticPackageOnly
)
$ErrorActionPreference = 'Stop'
if ($BuildOnly -and $PackageOnly) { throw 'BuildOnly and PackageOnly are mutually exclusive.' }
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
$spectralArgs = @('-DALCEDO_ENABLE_SPECTRAL_DRT=OFF')
if ($EnableSpectral) {
    if (-not $CompileOnly) { throw 'Spectral builds are compile-only pending distribution review.' }
    if (-not (Test-Path "$env:ALCEDO_SPECTRAL_INCLUDE_DIR/spektralab/spk_engine.h") -or
        -not (Test-Path $env:ALCEDO_SPECTRAL_LIBRARY)) { throw 'Missing spectral SDK' }
    $spectralArgs = @('-DALCEDO_ENABLE_SPECTRAL_DRT=ON',
        "-DALCEDO_SPECTRAL_INCLUDE_DIR=$env:ALCEDO_SPECTRAL_INCLUDE_DIR",
        "-DALCEDO_SPECTRAL_LIBRARY=$env:ALCEDO_SPECTRAL_LIBRARY")
}
if (-not $PackageOnly) {
Invoke-Checked $wrapper (@('--preset','win_release','-B',$buildDir,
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
    '-DALCEDO_BUILD_TESTS=OFF') + $spectralArgs)
$canonicalDirectML = Join-Path $buildDir 'onnxruntime-directml-download/microsoft.ai.directml.1.15.4/bin/x64-win/DirectML.dll'
if (-not (Test-Path $canonicalDirectML -PathType Leaf)) { throw 'Missing verified NuGet DirectML runtime.' }
# Use CMake's alternative PE dependency scanner, but first verify it can actually
# parse DirectML. Do not accept a tool that silently returns no import entries.
$candidates = @()
if ($env:ALCEDO_PE_OBJDUMP) { $candidates += $env:ALCEDO_PE_OBJDUMP }
foreach ($name in @('llvm-objdump.exe','objdump.exe')) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += $cmd.Source }
}
$candidates += @("$env:ProgramFiles/LLVM/bin/llvm-objdump.exe",
    'C:/msys64/mingw64/bin/objdump.exe','C:/msys64/usr/bin/objdump.exe')
$selectedScanner = $null
foreach ($candidate in ($candidates | Select-Object -Unique)) {
    if (-not (Test-Path $candidate -PathType Leaf)) { continue }
    $peOutput = & $candidate -p $canonicalDirectML
    if ($LASTEXITCODE -eq 0 -and ($peOutput | Select-String '^\s*DLL Name: .*\.dll\s*$')) {
        $selectedScanner = $candidate
        $peOutput | Select-String '^\s*DLL Name:' | ForEach-Object { Write-Host $_.Line }
        break
    }
}
if (-not $selectedScanner) { throw 'No PE scanner could read the canonical DirectML import table.' }
$env:ALCEDO_PE_OBJDUMP = $selectedScanner
Write-Host "PE dependency scanner: $env:ALCEDO_PE_OBJDUMP"
if ($env:GITHUB_ENV) {
    "ALCEDO_PE_OBJDUMP=$env:ALCEDO_PE_OBJDUMP" | Out-File -FilePath $env:GITHUB_ENV -Encoding utf8 -Append
}
Write-Host "Canonical DirectML SHA256: $((Get-FileHash $canonicalDirectML -Algorithm SHA256).Hash)"
# Do the sidecar build and DirectML identity check before the long C++ build.
Invoke-Checked $wrapper @('--build',$buildDir,'--target','alcedo_prepare_directml_runtime','--parallel',"$Jobs")
Invoke-Checked $wrapper @('--build',$buildDir,'--parallel',"$Jobs")
if ($CompileOnly) { Write-Host 'Full application compile completed'; return }
if (Test-Path $installDir) { Remove-Item $installDir -Recurse -Force }
Invoke-Checked $wrapper @('--install',$buildDir,'--component','Unspecified')
}
function Invoke-TreeVerification([string]$Directory) {
    $verifyArgs = @('-NoProfile','-ExecutionPolicy','Bypass','-File',
        (Join-Path $root 'scripts/verify_windows_install_tree.ps1'),'-InstallDir',$Directory,
        '-RequireFilmPrintResources')
    if ($StaticPackageOnly) { $verifyArgs += '-StaticPackageOnly' }
    Invoke-Checked 'powershell.exe' $verifyArgs
}
Invoke-TreeVerification $installDir
$bin = Join-Path $installDir 'bin'
foreach ($file in @('alcedo_main.exe','alcedo-gpu-check.exe','VulkanContext.dll','vulkan/runtime-assets.sha256')) {
    if (-not (Test-Path (Join-Path $bin $file) -PathType Leaf)) { throw "Missing Vulkan payload: $file" }
}
if (-not (Get-ChildItem "$bin/vulkan" -Filter '*.spv' -File)) { throw 'Missing SPIR-V kernels.' }
if (-not (Get-ChildItem "$bin/vulkan" -Filter '*.kernels' -File)) { throw 'Missing Vulkan kernel catalogs.' }
if ($BuildOnly) {
    Write-Host "Verified application tree: $installDir"
    return
}
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
# Run CPack under the same MSVC environment as install and dependency scanning.
Invoke-Checked $wrapper @('-E','env','cpack','--config',"$buildDir/CPackConfig.cmake",'-G','NSIS','-B',$OutputDir,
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
    Invoke-TreeVerification $app.Directory.Parent.FullName
    foreach ($file in @('alcedo-gpu-check.exe','VulkanContext.dll','vulkan/runtime-assets.sha256')) {
        if (-not (Test-Path (Join-Path $app.Directory.FullName $file))) { throw "Missing packaged Vulkan file: $file" }
    }
}
$hash = (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant()
Set-Content -Path "$exe.sha256" -Encoding ascii -Value "$hash  $([IO.Path]::GetFileName($exe))"
$commit = (& git rev-parse HEAD).Trim()
Set-Content -Path "$exe.commit" -Encoding ascii -Value $commit
Write-Host "Installer: $exe"
