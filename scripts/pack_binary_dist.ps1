#Requires -Version 7.0
<#
.SYNOPSIS
    HsBaSlicer 二进制分发包组装脚本（由 CMake "dist" 目标调用，也可手动运行）。
.DESCRIPTION
    分发包定位：可直接运行的二进制产物，不承诺 find_package 消费。
    组成 = cmake --install 产物（自带 DLL/导入库/头/proto/lua/restapi.ini）
         + 构建期由 vcpkg applocal 部署在 bin/<Config> 的第三方运行时库（动态三元组时）
         + 主程序 HsBaSlicer.exe 与 logcfg.ini（install 规则不覆盖，从构建树补入）。
    三元组相关：静态三元组（BUILD_SHARED_LIBS=OFF，如 x64-windows-static/x64-linux/android）
    没有第三方动态库需要携带，脚本自动跳过该步骤。
.EXAMPLE
    cmake --build out/build/x64-release --target dist
    pwsh scripts/pack_binary_dist.ps1 -BuildDir out/build/x64-release -Zip
#>
[CmdletBinding()]
param(
    # 构建目录（含 CMakeCache.txt），必填
    [Parameter(Mandatory = $true)][string]$BuildDir,
    # 构建配置（Debug/Release...）；缺省时取缓存 CMAKE_BUILD_TYPE，multi-config 由 $<CONFIG> 传入
    [string]$Config = '',
    # 分发包输出目录，缺省 <BuildDir>/dist/<Config>
    [string]$OutDir = '',
    # 附带 vcpkg 三元组信息写入 manifest（缺省取缓存 VCPKG_TARGET_TRIPLET）
    [string]$Triplet = '',
    # 打包完成后压缩为 <BuildDir>/dist/<Config>-<Triplet>.zip
    [switch]$Zip,
    # 附带测试/示例可执行文件（默认只带主分发产物）
    [switch]$IncludeTests
)

$ErrorActionPreference = 'Stop'

# ---------- 读取构建缓存，解析分发所需的全部路径与三元组性质 ----------
$BuildDir = (Resolve-Path $BuildDir).Path
$cacheFile = Join-Path $BuildDir 'CMakeCache.txt'
if (-not (Test-Path $cacheFile)) { throw "CMakeCache.txt not found in $BuildDir (configure first)" }
$cache = @{}
foreach ($line in Get-Content $cacheFile) {
    if ($line -match '^([A-Za-z0-9_\-]+):[A-Z]+=(.*)$') { $cache[$Matches[1]] = $Matches[2] }
}
if (-not $Config) { $Config = $cache['CMAKE_BUILD_TYPE'] }
if (-not $Config) { throw 'Cannot determine build config: pass -Config or set CMAKE_BUILD_TYPE' }
if (-not $Triplet) { $Triplet = $cache['VCPKG_TARGET_TRIPLET'] }
# 三元组决定链接方式：根 CMakeLists 依 triplet 写入 BUILD_SHARED_LIBS，以此判断是否携带第三方动态库
$isShared = $cache['BUILD_SHARED_LIBS'] -match '^(ON|TRUE|1|Y)'
$cmakeExe = if ($cache['CMAKE_COMMAND']) { $cache['CMAKE_COMMAND'] } else { 'cmake' }
$binDir = Join-Path $BuildDir "bin/$Config"
if (-not (Test-Path $binDir)) { throw "Build output dir not found: $binDir (build first)" }
if (-not $OutDir) { $OutDir = Join-Path $BuildDir "dist/$Config" }

Write-Host "== HsBaSlicer binary distribution pack =="
Write-Host "  BuildDir : $BuildDir"
Write-Host "  Config   : $Config   Triplet: $Triplet   SharedLibs: $isShared"
Write-Host "  OutDir   : $OutDir"

# ---------- 1) 干净的重置安装树 ----------
if (Test-Path $OutDir) { Remove-Item $OutDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
& $cmakeExe --install $BuildDir --prefix $OutDir
if ($LASTEXITCODE -ne 0) { throw "cmake --install failed ($LASTEXITCODE)" }

# ---------- 2) 第三方运行时库（仅动态三元组；同名文件为自带产物，跳过） ----------
$stagingBin = Join-Path $OutDir 'bin'
$installed = @{}
if (Test-Path $stagingBin) {
    foreach ($f in Get-ChildItem $stagingBin) { $installed[$f.Name.ToLowerInvariant()] = $true }
}
$rtExt = if ($IsWindows) { '*.dll' } elseif ($IsMacOS) { '*.dylib' } else { '*.so*' }
$copiedRt = 0
if ($isShared) {
    foreach ($dll in Get-ChildItem $binDir -Filter $rtExt) {
        if ($installed.ContainsKey($dll.Name.ToLowerInvariant())) { continue }
        Copy-Item $dll.FullName $stagingBin -Force
        $copiedRt++
    }
}

# ---------- 3) 主程序与运行配置（install 规则不含 CLI exe / logcfg.ini） ----------
$exePattern = if ($IsWindows) { 'HsBaSlicer.exe' } else { 'HsBaSlicer' }
$copiedExe = @()
foreach ($name in @($exePattern)) {
    $src = Join-Path $binDir $name
    if (Test-Path $src) { Copy-Item $src $stagingBin -Force; $copiedExe += $name }
}
foreach ($cfg in 'logcfg.ini') {
    $src = Join-Path $binDir $cfg
    if (Test-Path $src) { Copy-Item $src $stagingBin -Force }
}
# 调试符号：构建期 deploy_dlls 已把 PDB 放到 exe 旁，随分发包补入缺失项
if ($Config -like '*Debug*') {
    foreach ($pdb in Get-ChildItem $binDir -Filter '*.pdb') {
        $dst = Join-Path $stagingBin $pdb.Name
        if (-not (Test-Path $dst)) { Copy-Item $pdb.FullName $dst }
    }
}
if ($IncludeTests) {
    $testExes = Get-ChildItem $binDir -Filter '*.exe' | Where-Object {
        $_.Name -match '(_test|_sample)\.exe$' -or $_.Name -like 'lib_sample*'
    }
    foreach ($t in $testExes) { Copy-Item $t.FullName $stagingBin -Force }
    Write-Host "  tests included: $($testExes.Count) executables"
}

# ---------- 4) 分发清单 ----------
$manifest = [ordered]@{
    product       = 'HsBaSlicer'
    generatedUtc  = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
    config        = $Config
    triplet       = $Triplet
    sharedLibs    = [bool]$isShared
    thirdPartyRt  = $copiedRt
    extraExecs    = $copiedExe
    fileCount     = (Get-ChildItem $OutDir -Recurse -File).Count
    totalBytes    = (Get-ChildItem $OutDir -Recurse -File | Measure-Object Length -Sum).Sum
}
$manifest | ConvertTo-Json | Set-Content (Join-Path $OutDir 'dist-manifest.json') -Encoding utf8

# ---------- 5) 可选压缩 ----------
if ($Zip) {
    New-Item -ItemType Directory -Force -Path (Split-Path $OutDir) | Out-Null
    $zipPath = "$($OutDir.TrimEnd('\','/'))-$(($Triplet -replace '[^A-Za-z0-9._-]','_')).zip"
    Compress-Archive -Path (Join-Path $OutDir '*') -DestinationPath $zipPath -Force
    Write-Host "  zip: $zipPath"
}

Write-Host "== DONE: $($manifest.fileCount) files, $([math]::Round($manifest.totalBytes/1MB,1)) MB -> $OutDir =="
