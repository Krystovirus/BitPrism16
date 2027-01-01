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
    $DotnetExe = (Get-Command dotnet -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source)
}
if (-not $DotnetExe -or -not (Test-Path $DotnetExe)) {
    throw "dotnet SDK (net11.0) not found. Pass -DotnetExe <path>."
}

Set-Location -LiteralPath $repoRoot # Ensure the release global.json applies.
Write-Host "Using dotnet: $DotnetExe ($(& $DotnetExe --version))"

if ($Rid -eq "linux-bionic-arm64") {
    if (-not $AndroidNdkRoot) {
        $sdkRoot = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { Join-Path $env:LOCALAPPDATA "Android\Sdk" }
        $AndroidNdkRoot = Join-Path $sdkRoot "ndk/29.0.14206865"
    }
    if (-not $AndroidNdkRoot -or -not (Test-Path $AndroidNdkRoot)) {
        throw "Android NDK not found. Set ANDROID_HOME or pass -AndroidNdkRoot."
    }

    if (-not (Select-String -Quiet -Path (Join-Path $AndroidNdkRoot "source.properties") -Pattern '^Pkg.Revision = 29\.0\.14206865\s*$')) { throw "Expected Android NDK 29.0.14206865" }
    $ndkBin  = Join-Path $AndroidNdkRoot "toolchains\llvm\prebuilt\windows-x86_64\bin"
    $sysroot = Join-Path $AndroidNdkRoot "toolchains\llvm\prebuilt\windows-x86_64\sysroot"
    $nugetRoot = if ($env:NUGET_PACKAGES) { $env:NUGET_PACKAGES } else { Join-Path $env:USERPROFILE ".nuget\packages" }

    $bionicPkg = Get-Item -ErrorAction SilentlyContinue (Join-Path $nugetRoot "microsoft.netcore.app.runtime.nativeaot.linux-bionic-arm64/11.0.1")
    $winIlcPkg = Get-Item -ErrorAction SilentlyContinue (Join-Path $nugetRoot "runtime.win-x64.microsoft.dotnet.ilcompiler/11.0.1")

    if (-not $bionicPkg -or -not $winIlcPkg) {
        Write-Host "Restoring linux-bionic-arm64 NativeAOT packs..."
        & $DotnetExe restore $projPath -r linux-bionic-arm64
        if ($LASTEXITCODE -ne 0) { throw "Failed to restore exact NativeAOT packs" }
        $bionicPkg = Get-Item -ErrorAction SilentlyContinue (Join-Path $nugetRoot "microsoft.netcore.app.runtime.nativeaot.linux-bionic-arm64/11.0.1")
        $winIlcPkg = Get-Item -ErrorAction SilentlyContinue (Join-Path $nugetRoot "runtime.win-x64.microsoft.dotnet.ilcompiler/11.0.1")
    }

    if (-not $bionicPkg -or -not $winIlcPkg) { throw "Expected NativeAOT packs 11.0.1" }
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
