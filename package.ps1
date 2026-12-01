param(
    [string]$QtDir = $env:QTDIR,
    [string]$VsRoot = $env:VSROOT,
    [string]$OutputDir = (Join-Path $PSScriptRoot 'dist')
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (!$QtDir) {
    $qtConfig = Select-String -LiteralPath "$root/build/release/CMakeCache.txt" -Pattern '^Qt6_DIR:PATH=(.+)$'
    if (!$qtConfig) { throw '请先构建主程序，或通过 QTDIR 指定界面开发包目录。' }
    $QtDir = (Resolve-Path -LiteralPath (Join-Path $qtConfig.Matches[0].Groups[1].Value '../../..')).Path
}
if (!$VsRoot) { $VsRoot = $env:VSINSTALLDIR }
if (!$VsRoot) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $VsRoot = & $vswhere -latest -prerelease -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
    }
    if (!$VsRoot) { throw '请设置 VSROOT，或在微软开发者命令提示符中运行打包脚本。' }
}
$runtime = Get-ChildItem -Path "$VsRoot/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT" -Directory | Sort-Object FullName -Descending | Select-Object -First 1
if (!$runtime) { throw '未找到微软原生运行库' }
$stage = Join-Path $root ('build/stage-'+[guid]::NewGuid().ToString('N'))
$release = Join-Path $OutputDir '原生版'
$version = (Get-Item -LiteralPath "$root/build/release/风灵月影聚合器.exe").VersionInfo.ProductVersion
if ($version -notmatch '^\d+\.\d+\.\d+(?:\.\d+)?$') { throw '未能读取主程序的版本号' }
$setupName = "风灵月影聚合器_$version"
$setup = Join-Path $OutputDir "$setupName.exe"
foreach ($busy in Get-Process -Name '风灵月影聚合器',$setupName -ErrorAction SilentlyContinue) {
    if ($busy.Path -in @([IO.Path]::GetFullPath("$release/风灵月影聚合器.exe"), [IO.Path]::GetFullPath($setup))) {
        throw '发布目录里的程序正在使用，请先退出后再发布。'
    }
}
function Copy-ReleaseFile([string]$Source, [string]$RootDirectory, [string]$RelativePath) {
    $destination = Join-Path $RootDirectory $RelativePath
    New-Item -ItemType Directory -Force (Split-Path -Parent $destination) | Out-Null
    Copy-Item -LiteralPath $Source -Destination $destination -Force
}

New-Item -ItemType Directory -Force $stage,$release | Out-Null
try {
    Copy-ReleaseFile "$root/build/release/风灵月影聚合器.exe" $stage '风灵月影聚合器.exe'
    Copy-ReleaseFile "$root/resources/empty-library.json" $stage 'trainers.json'
    foreach ($name in 'logo.ico', 'DISCLAIMER.md', 'LICENSE') {
        Copy-ReleaseFile "$root/$name" $stage $name
    }
    foreach ($module in 'Core', 'Gui', 'Network', 'Widgets', 'Concurrent') {
        $name = "Qt6$module.dll"
        Copy-ReleaseFile "$QtDir/bin/$name" $stage $name
    }
    $plugins = @(
        'platforms/qwindows', 'styles/qmodernwindowsstyle',
        'imageformats/qjpeg', 'imageformats/qgif', 'imageformats/qico',
        'tls/qschannelbackend', 'networkinformation/qnetworklistmanager'
    )
    foreach ($plugin in $plugins) {
        Copy-ReleaseFile "$QtDir/plugins/$plugin.dll" $stage "$plugin.dll"
    }
    foreach ($dll in (Get-ChildItem -LiteralPath $runtime.FullName -Filter '*.dll' -File)) {
        Copy-ReleaseFile $dll.FullName $stage $dll.Name
    }
    foreach ($license in (Get-ChildItem -LiteralPath "$root/licenses" -File)) {
        Copy-ReleaseFile $license.FullName $stage "licenses/$($license.Name)"
    }
    Copy-ReleaseFile "$QtDir/sbom/qtbase-6.12.0.spdx" $stage 'licenses/qtbase-6.12.0.spdx'

    $utf8 = [Text.UTF8Encoding]::new($false)
    [IO.File]::WriteAllText("$stage/qt.conf", "[Paths]`nPrefix=.`nPlugins=.`n", $utf8)
    $files = @(Get-ChildItem -LiteralPath $stage -Recurse -File | ForEach-Object {
        $_.FullName.Substring($stage.Length + 1).Replace('\', '/')
    } | Sort-Object)
    $files += 'payload.lst'
    [IO.File]::WriteAllText("$stage/payload.lst", ($files -join "`n"), $utf8)

    $packed = "$stage.exe"
    $arguments = '--pack "{0}" "{1}"' -f $stage, $packed
    $packProcess = Start-Process -FilePath "$root/build/release/bundle.exe" -ArgumentList $arguments -WindowStyle Hidden -PassThru -Wait
    if ($packProcess.ExitCode -ne 0) { throw '打包失败' }

    foreach ($name in $files) {
        if ($name -eq 'trainers.json' -and (Test-Path -LiteralPath "$release/$name")) { continue }
        Copy-ReleaseFile "$stage/$name" $release $name
    }
    Copy-Item -LiteralPath $packed -Destination $setup -Force
    $oldLogo = Join-Path $release 'logo.png'
    if ((Test-Path -LiteralPath $oldLogo -PathType Leaf) -and
        (Get-FileHash -LiteralPath $oldLogo).Hash -eq '134acb1f33716997bb8f66f3c36d29f94e3d4615b1177746ccb3dc28b5fcc01b') {
        Remove-Item -LiteralPath $oldLogo -Force
    }
    Write-Output $release,$setup
} finally {
    $resolved = (Resolve-Path -LiteralPath $stage).Path
    if ((Split-Path -Parent $resolved) -eq (Resolve-Path -LiteralPath "$root/build").Path -and
        (Split-Path -Leaf $resolved) -match '^stage-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $resolved -Recurse -Force
        if (Test-Path -LiteralPath "$resolved.exe") { Remove-Item -LiteralPath "$resolved.exe" -Force }
    }
}
