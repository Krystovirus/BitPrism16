plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

android {
    namespace = "com.bitprism16"
    compileSdk = 35
    buildToolsVersion = "36.0.0"
    ndkVersion = System.getenv("NDK_VERSION")?.takeIf { it.isNotBlank() } ?: "29.0.14206865"

    defaultConfig {
        applicationId = "com.bitprism16.restored"
        minSdk = 28
        targetSdk = 35
        versionCode = 402
        versionName = "0.4.0-stage4"

        ndk {
            abiFilters += "arm64-v8a"
        }

        externalNativeBuild {
            cmake {
                cppFlags += listOf("-std=c++20", "-O2", "-fexceptions")
                arguments += listOf(
                    "-DANDROID_STL=c++_shared",
                    "-DBITPRISM_BUILD_TEST_PLUGIN=ON",
                    "-DBITPRISM_GRADLE_SHADERS=ON"
                )
            }
        }
    }

    buildTypes {
        debug {
            isMinifyEnabled = false
        }
        release {
            isMinifyEnabled = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
        // Test distribution only. Uses the local QA certificate, never a production key.
        create("prerelease") {
            initWith(getByName("release"))
            isDebuggable = false
            signingConfig = signingConfigs.getByName("debug")
            matchingFallbacks += "release"
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../native-engine/CMakeLists.txt")
            version = "3.31.6"
        }
    }

    buildFeatures {
        compose = true
        buildConfig = true
    }

    packaging {
        jniLibs {
            // Mandatory on Android 10+ (SELinux W^X) so dlopen() loads plugins from nativeLibraryDir
            useLegacyPackaging = true
            keepDebugSymbols += "**/*_stage3b.so"
            keepDebugSymbols += "**/libmdcompanion.so"
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }
}

// Assets must exist BEFORE Android merges them, including the first clean build.
// Use the exact NDK selected by AGP rather than any system glslc or stale cache.
val shaderSources = fileTree("../native-engine/render/shaders") {
    include("*.vert", "*.frag", "*.comp")
}
val shaderAssets = layout.projectDirectory.dir("src/main/assets/shaders")
val hostName = System.getProperty("os.name").lowercase()
val shaderHost = when {
    hostName.contains("win") -> "windows-x86_64"
    hostName.contains("mac") -> "darwin-x86_64"
    else -> "linux-x86_64"
}
val shaderCompiler = androidComponents.sdkComponents.ndkDirectory.map {
    it.file("shader-tools/$shaderHost/glslc" + if (shaderHost.startsWith("windows")) ".exe" else "")
}
val compilePrismShaders = tasks.register("compilePrismShaders") {
    group = "build"
    description = "Compile Prism Vulkan 1.1 shaders before merging app assets"
    inputs.files(shaderSources).withPathSensitivity(PathSensitivity.RELATIVE)
    inputs.file(shaderCompiler)
    outputs.dir(shaderAssets)
    doLast {
        val out = shaderAssets.asFile
        check(out.isDirectory || out.mkdirs()) { "Cannot create shader asset directory" }
        shaderSources.files.sortedBy { it.name }.forEach { source ->
            project.exec {
                commandLine(shaderCompiler.get().asFile.absolutePath, "-O", "--target-env=vulkan1.1",
                    source.absolutePath, "-o", out.resolve(source.name + ".spv").absolutePath)
            }
        }
        check(shaderSources.files.size == 12) { "Expected all 12 Prism shader sources" }
    }
}
tasks.configureEach {
    if ((name.startsWith("merge") && name.endsWith("Assets")) || name.contains("lint", ignoreCase = true)) {
        dependsOn(compilePrismShaders)
    }
}

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2025.01.01")
    implementation(composeBom)

    implementation("androidx.core:core-ktx:1.15.0")
    implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.7")
    implementation("androidx.activity:activity-compose:1.10.0")
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.ui:ui-graphics")
    implementation("androidx.compose.ui:ui-tooling-preview")
    implementation("androidx.compose.material3:material3")
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.9.0")
}
