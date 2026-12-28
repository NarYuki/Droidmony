plugins { id("com.android.application"); kotlin("plugin.compose") }
val out = rootDir.resolve("build")
android {
    namespace = "moe.n4tsu.ash"
    compileSdk { version = release(37) { minorApiLevel = 1 } }
    defaultConfig { applicationId = "moe.n4tsu.ash"; minSdk = 31; targetSdk = 36; versionCode = 1; versionName = "1.0.0"; ndk { abiFilters += "arm64-v8a" } }
    // the key the app on the phone was signed with: with another one Android would want it removed first, and HarmonyOS' data with it
    signingConfigs { create("msh") { storeFile = System.getenv("DROIDMONY_KEY")?.let { file(it) } ?: out.resolve("debug.jks"); storePassword = "android"; keyAlias = "msh"; keyPassword = "android" } }
    buildTypes { debug { signingConfig = signingConfigs["msh"]; isMinifyEnabled = true; proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "keep.pro") } }
    sourceSets["main"].apply { jniLibs.directories.add(out.resolve("jni").path); assets.directories.add(out.resolve("assets").path) }
    packaging { jniLibs { useLegacyPackaging = true; keepDebugSymbols += "**/*.so" } } // libmsh.so is a program: it has to lie in the file system
    compileOptions { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
    buildFeatures { compose = true }
    lint { checkReleaseBuilds = false }
}
dependencies {
    implementation(project(":shared"))
    implementation("androidx.activity:activity-compose:1.13.1")
    implementation("androidx.compose.foundation:foundation:1.13.1")
    implementation("androidx.compose.material3:material3:1.5.0")
}
kotlin { compilerOptions { optIn.addAll("androidx.compose.material3.ExperimentalMaterial3Api", "androidx.compose.material3.ExperimentalMaterial3ExpressiveApi", "androidx.compose.foundation.ExperimentalFoundationApi", "androidx.compose.foundation.layout.ExperimentalLayoutApi") } }
