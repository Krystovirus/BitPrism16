param(
    [string]$Rid = "linux-bionic-arm64",
    [string]$Configuration = "Release",
    [string]$DotnetExe = "",
    [string]$AndroidNdkRoot = ""
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$projPath = Join-Path $repoRoot "triforge-aot\Triforge.BitPrismAot.csproj"

if (-not $DotnetExe) {
    $candidates = @(
        "C:\Users\Krystovirus\Documents\Codex\2026-12-16\zhuk-3-18-0-26-4-5\triwork\dotnet\dotnet.exe",
        (Get-Command dotnet -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source)
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) {
            $DotnetExe = $c
            break
        }
    }
}
if (-not $DotnetExe -or -not (Test-Path $DotnetExe)) {
    throw "dotnet SDK (net11.0) not found. Pass -DotnetExe <path>."
}

Write-Host "Using dotnet: $DotnetExe ($(& $DotnetExe --version))"

if ($Rid -eq "linux-bionic-arm64") {
    if (-not $AndroidNdkRoot) {
        $sdkRoot = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { Join-Path $env:LOCALAPPDATA "Android\Sdk" }
        $ndkDirs = Get-ChildItem (Join-Path $sdkRoot "ndk") -Directory -ErrorAction SilentlyContinue | Sort-Object Name -Descending
        if ($ndkDirs.Count -gt 0) { $AndroidNdkRoot = $ndkDirs[0].FullName }
    }
    if (-not $AndroidNdkRoot -or -not (Test-Path $AndroidNdkRoot)) {
        throw "Android NDK not found. Set ANDROID_HOME or pass -AndroidNdkRoot."
    }

    $ndkBin  = Join-Path $AndroidNdkRoot "toolchains\llvm\prebuilt\windows-x86_64\bin"
    $sysroot = Join-Path $AndroidNdkRoot "toolchains\llvm\prebuilt\windows-x86_64\sysroot"
    $nugetRoot = if ($env:NUGET_PACKAGES) { $env:NUGET_PACKAGES } else { Join-Path $env:USERPROFILE ".nuget\packages" }

    $bionicPkg = Get-ChildItem (Join-Path $nugetRoot "microsoft.netcore.app.runtime.nativeaot.linux-bionic-arm64") -Directory -ErrorAction SilentlyContinue | Sort-Object Name -Descending | Select-Object -First 1
    $winIlcPkg = Get-ChildItem (Join-Path $nugetRoot "runtime.win-x64.microsoft.dotnet.ilcompiler") -Directory -ErrorAction SilentlyContinue | Sort-Object Name -Descending | Select-Object -First 1

    if (-not $bionicPkg -or -not $winIlcPkg) {
        Write-Host "Restoring linux-bionic-arm64 NativeAOT packs..."
        & $DotnetExe restore $projPath -r linux-bionic-arm64
        $bionicPkg = Get-ChildItem (Join-Path $nugetRoot "microsoft.netcore.app.runtime.nativeaot.linux-bionic-arm64") -Directory | Sort-Object Name -Descending | Select-Object -First 1
        $winIlcPkg = Get-ChildItem (Join-Path $nugetRoot "runtime.win-x64.microsoft.dotnet.ilcompiler") -Directory | Sort-Object Name -Descending | Select-Object -First 1
    }

    $bionicPath = $bionicPkg.FullName
    $winIlcPath = $winIlcPkg.FullName

    # Prepend NDK llvm bin to PATH and pass bare 'clang' so Microsoft.NETCore.Native.Unix.targets where.exe check succeeds
    $env:PATH = "$ndkBin;$env:PATH"

    $pubDir = Join-Path $repoRoot "triforge-aot\bin\publish-android-arm64"
    & $DotnetExe publish $projPath -c $Configuration -r linux-bionic-arm64 `
        -p:PublishAotUsingRuntimePack=false `
        "-p:IlcFrameworkPath=$bionicPath\runtimes\linux-bionic-arm64\lib\net11.0\" `
        "-p:IlcFrameworkNativePath=$bionicPath\runtimes\linux-bionic-arm64\native\" `
        "-p:IlcSdkPath=$bionicPath\runtimes\linux-bionic-arm64\native\" `
        "-p:IlcToolsPath=$winIlcPath\tools\" `
        "-p:IlcHostPackagePath=$winIlcPath" `
        -p:DisableUnsupportedError=true `
        -p:CppCompilerAndLinker=clang `
        "-p:SysRoot=$sysroot" `
        -o $pubDir

    if ($LASTEXITCODE -ne 0) {
        throw "NativeAOT publish for linux-bionic-arm64 failed with exit code $LASTEXITCODE"
    }

    $builtSo = Join-Path $pubDir "triforge_aot_core.so"
    if (-not (Test-Path $builtSo)) {
        $builtSo = Join-Path $pubDir "libtriforge_aot_core.so"
    }
    if (-not (Test-Path $builtSo)) {
        throw "Expected NativeAOT shared library not found in $pubDir"
    }

    $jniDir = Join-Path $repoRoot "app\src\main\jniLibs\arm64-v8a"
    New-Item -ItemType Directory -Force -Path $jniDir | Out-Null
    $dstSo = Join-Path $jniDir "libtriforge_aot_core.so"
    Copy-Item $builtSo $dstSo -Force
    Write-Host "Installed Android arm64-v8a NativeAOT core: $dstSo ($([math]::Round((Get-Item $dstSo).Length / 1MB, 2)) MB)"
} else {
    $pubDir = Join-Path $repoRoot "triforge-aot\bin\publish-$Rid"
    & $DotnetExe publish $projPath -c $Configuration -r $Rid -o $pubDir
    if ($LASTEXITCODE -ne 0) {
        throw "NativeAOT publish for $Rid failed with exit code $LASTEXITCODE"
    }
    Write-Host "Published host NativeAOT core to $pubDir"
}
