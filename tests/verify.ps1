param(
    [switch]$Live,
    [string]$OutputDir
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/..").Path
$qa = Join-Path ([IO.Path]::GetTempPath()) ('ModHub-test-' + [guid]::NewGuid().ToString('N'))
$runtime = Join-Path $qa 'runtime'
function CheckExit([string]$task) { if ($LASTEXITCODE -ne 0) { throw "$task 失败，退出码 $LASTEXITCODE" } }
try {
    & "$root/build.cmd" -DMODHUB_TESTS=ON
    CheckExit '构建'
    if (!$OutputDir) { $OutputDir = Join-Path $qa '发布' }
    & "$root/package.ps1" -OutputDir $OutputDir
    $release = Join-Path $OutputDir '原生版'
    $version = (Get-Item -LiteralPath "$release/风灵月影聚合器.exe").VersionInfo.ProductVersion
    $setup = Join-Path $OutputDir "风灵月影聚合器_$version.exe"
    if (!(Test-Path -LiteralPath $setup -PathType Leaf)) { throw '缺少以版本号命名的安装包' }
    if ((Get-Item -LiteralPath $setup).VersionInfo.ProductVersion -ne $version) {
        throw '安装包与主程序的版本号不一致'
    }
    New-Item -ItemType Directory -Path $runtime -Force | Out-Null
    Get-ChildItem -LiteralPath "$PSScriptRoot/fixtures" -File | Copy-Item -Destination $qa
    foreach ($relative in Get-Content -LiteralPath "$release/payload.lst" -Encoding utf8) {
        $dest = Join-Path $runtime $relative
        New-Item -ItemType Directory -Path (Split-Path $dest) -Force | Out-Null
        Copy-Item -LiteralPath (Join-Path $release $relative) -Destination $dest
    }
    foreach ($name in 'verify.exe','setup_verify.exe','harmless.exe') {
        Copy-Item -LiteralPath "$root/build/release/$name" -Destination $runtime
    }
    $qtConfig = Select-String -LiteralPath "$root/build/release/CMakeCache.txt" -Pattern '^Qt6_DIR:PATH=(.+)$'
    if (!$qtConfig) { throw '构建结果中缺少界面开发包路径' }
    $qtDir = (Resolve-Path -LiteralPath (Join-Path $qtConfig.Matches[0].Groups[1].Value '../../..')).Path
    Copy-Item -LiteralPath "$qtDir/plugins/platforms/qoffscreen.dll" -Destination "$runtime/platforms"
    $previousFontDir = $env:QT_QPA_FONTDIR
    $previousPlatform = $env:QT_QPA_PLATFORM
    try {
        $env:QT_QPA_PLATFORM = 'offscreen'
        $env:QT_QPA_FONTDIR = Join-Path $env:WINDIR 'Fonts'
        & "$runtime/verify.exe" $qa
        CheckExit '原生流程'
        & "$runtime/setup_verify.exe" $qa $setup
        CheckExit '安装卸载'
        if ((Get-ChildItem -LiteralPath $qa -Filter '原生-*.png' -File).Count -ne 16) { throw '界面采样不完整' }
        if ($Live) {
            & "$runtime/verify.exe" --live
            CheckExit '官网单条下载'
        }
    } finally {
        $env:QT_QPA_FONTDIR = $previousFontDir
        $env:QT_QPA_PLATFORM = $previousPlatform
    }
    $report = Join-Path $root 'build/verification'
    New-Item -ItemType Directory -Path $report -Force | Out-Null
    Get-ChildItem -LiteralPath $qa -Filter '原生-*.png' -File | Copy-Item -Destination $report -Force
    Write-Output "离屏采样保存在 $report"
} finally {
    if (Test-Path -LiteralPath $qa -PathType Container) {
        $resolved = (Resolve-Path -LiteralPath $qa).Path
        if ((Split-Path -Parent $resolved) -eq (Resolve-Path -LiteralPath ([IO.Path]::GetTempPath())).Path.TrimEnd('\') -and
            (Split-Path -Leaf $resolved) -match '^ModHub-test-[0-9a-f]{32}$') {
            Remove-Item -LiteralPath $resolved -Recurse -Force
        }
    }
}
