import java.util.Properties

plugins {
    kotlin("jvm") version "2.3.0"
    id("org.jetbrains.intellij.platform") version "2.20.1"
}

group = "com.solar.shaderlanager"
version = "0.1.14"

repositories {
    mavenCentral()
    intellijPlatform {
        defaultRepositories()
    }
}

val localProperties = Properties()
val localPropertiesFile = rootProject.file("local.properties")
if (localPropertiesFile.isFile) {
    localPropertiesFile.inputStream().use(localProperties::load)
}

dependencies {
    testImplementation(kotlin("test-junit"))
    intellijPlatform {
        val riderPath = providers.gradleProperty("riderPath").orNull
            ?: localProperties.getProperty("riderPath")
        if (riderPath != null) {
            local(riderPath)
        } else {
            rider("2026.3")
        }
        bundledModule("com.intellij.modules.lsp")
    }
}

kotlin {
    jvmToolchain(25)
}

intellijPlatform {
    // The single settings page has a static index; generating one launches Rider's .NET backend.
    buildSearchableOptions = false
    pluginConfiguration {
        name = "SolarShaderLanager"
        ideaVersion {
            sinceBuild = "263"
            untilBuild = "263.*"
        }
    }
}
