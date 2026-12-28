import java.util.Properties

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// Builds everything that is missing: the libraries (tools/android/build_dependencies.sh) and the game data
// (tools/pack_game_data.py). Needs bash, perl, make, git and python3, and in android/local.properties or
// ANDROID_HOME the Android SDK with this NDK and CMake.
//
// Can be set in android/local.properties or with -Pname=value:
//   legacyclonk.content    folder with a copy of https://github.com/legacyclonk/content
//   legacyclonk.abis       for quicker builds only some of arm64-v8a,x86_64

// Read by build_dependencies.sh, too
val NDK_VERSION = "30.0.16248370"
val CMAKE_VERSION = "3.31.6"

val repository: File = rootProject.projectDir.parentFile
val prefix = File(repository, "build/android/prefix")
val generatedLibraries = File(repository, "build/android/jniLibs")

val localProperties = Properties().apply {
    rootProject.file("local.properties").takeIf { it.isFile }?.inputStream()?.use { load(it) }
}

fun setting(name: String): String? =
    providers.gradleProperty(name).orNull ?: localProperties.getProperty(name)?.takeIf { it.isNotBlank() }

val abis = (setting("legacyclonk.abis") ?: "arm64-v8a,x86_64").split(",").map { it.trim() }
val appVersion = File(repository, "AppVersion.txt").readText().trim()
val versionParts = appVersion.split(".").map { it.toInt() }

android {
    namespace = "io.github.mugglewue.legacyclonk"
    compileSdk = 36
    ndkVersion = NDK_VERSION

    defaultConfig {
        applicationId = "io.github.mugglewue.legacyclonk"
        minSdk = 28
        targetSdk = 36
        // The same as tools/release/version.sh --code
        versionCode = versionParts[0] * 10000 + versionParts[1] * 100 + versionParts[2]
        versionName = appVersion
        manifestPlaceholders["appName"] = "LegacyClonk"

        externalNativeBuild {
            cmake {
                targets += "clonk"
                arguments += listOf(
                    "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
                    "-DANDROID_STL=c++_shared",
                    "-DUSE_LTO=OFF",
                    "-DLC_ANDROID_PREFIX=$prefix"
                )
                abiFilters += abis
            }
        }
        ndk {
            abiFilters += abis
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
        }
        // For trying out what is not released yet: an app of its own next to the released one, with its own
        // players and saved games. Signed with a key that anybody can have, so it cannot replace the released app.
        create("preview") {
            initWith(getByName("release"))
            matchingFallbacks += "release"
            applicationIdSuffix = ".test"
            signingConfig = signingConfigs.getByName("debug")
            manifestPlaceholders["appName"] = "LegacyClonk Test"
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }

    sourceSets.named("main") {
        // The classes that belong to the SDL library
        java.srcDir(File(prefix, "sdl-java"))
        jniLibs.srcDir(generatedLibraries)
    }

    externalNativeBuild {
        cmake {
            path = File(repository, "CMakeLists.txt")
            version = CMAKE_VERSION
        }
    }

    androidResources {
        // Its content is compressed already
        noCompress += "zip"
    }
}

// ---------------------------------------------------------------------------

fun runProcess(vararg command: String, environment: Map<String, String> = emptyMap()) {
    val builder = ProcessBuilder(*command).directory(repository).redirectErrorStream(true)
    builder.environment().putAll(environment)
    val process = builder.start()
    process.inputStream.bufferedReader().forEachLine { logger.lifecycle(it) }
    val result = process.waitFor()
    if (result != 0) throw GradleException("Failed with exit code $result: ${command.joinToString(" ")}")
}

val buildLibraries by tasks.registering {
    group = "legacyclonk"
    description = "Builds the libraries of the app with the NDK, once for each version of the scripts."
    val scripts = listOf(File(repository, "tools/dependencies.sh"), File(repository, "tools/android/build_dependencies.sh"))
    val built = File(prefix, "dependencies.txt")
    inputs.files(scripts)
    outputs.upToDateWhen {
        built.isFile && built.readText() == scripts.joinToString("") { it.readText() } &&
            abis.all { File(prefix, "$it/lib/libSDL2_mixer.a").isFile }
    }
    doLast {
        runProcess(
            "bash", scripts[1].path, environment = mapOf(
                "ANDROID_NDK_ROOT" to android.ndkDirectory.path,
                "LC_ANDROID_ABIS" to abis.joinToString(" ")
            )
        )
    }
}

val copyLibraries by tasks.registering(Sync::class) {
    dependsOn(buildLibraries)
    into(generatedLibraries)
    abis.forEach { abi -> from(File(prefix, "$abi/lib/libSDL2.so")) { into(abi) } }
}

val packGameData by tasks.registering {
    group = "legacyclonk"
    description = "Packs the game data into the assets."
    val content = setting("legacyclonk.content")
    inputs.dir(File(repository, "planet"))
    inputs.files(File(repository, "tools/pack_game_data.py"), File(repository, "src/C4Components.h"), File(repository, "src/C4Group.cpp"))
    inputs.dir(File(repository, "tools/music"))
    inputs.dir(File(repository, "highres"))
    inputs.property("content", content ?: "")
    val assets = file("src/main/assets")
    outputs.dir(assets)
    doLast {
        val options = if (content != null) arrayOf("--content", content) else emptyArray()
        runProcess("python3", File(repository, "tools/pack_game_data.py").path, "--android", assets.path, *options)
    }
}

tasks.named("preBuild") {
    dependsOn(buildLibraries, copyLibraries, packGameData)
}
tasks.matching { it.name.startsWith("configureCMake") || it.name.startsWith("buildCMake") }.configureEach {
    dependsOn(buildLibraries)
}
