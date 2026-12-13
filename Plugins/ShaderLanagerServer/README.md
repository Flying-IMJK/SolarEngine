# SolarShaderLanager

SolarShader language support for **Rider 2026.3** on **Windows x64**.
The plugin automatically downloads and caches the official `slangd`, fixed to **Slang 2026.18** to match Solar.

## Features

- Recognizes `.slang`, `.slangh`, and `.material` files.
- Syntax and semantic highlighting, brace matching, and code folding.
- Completion, diagnostics, hover documentation, parameter hints, and definition navigation supported by the server.
- Project search paths, predefined macros, and implicit public headers.

## Installation and configuration

1. Install the ZIP through **Settings | Plugins | gear icon | Install Plugin from Disk**.
2. Open **Settings | Languages & Frameworks | SolarShader** and click **Generate configuration file**.
3. Edit `SolarShaderLanagerConfig.xml` in the project root, then save it and open a supported file.

The settings page shows the configuration path. Files are generated only by the button and are never overwritten.
The first language-service startup downloads Slang; progress appears in Rider's background tasks, with **Retry** on failure.

```xml
<SolarShaderLanagerConfig>
  <searchPaths>
    <path>Src/Engine</path>
  </searchPaths>
  <predefinedMacros>
    <macro>QUALITY=2</macro>
  </predefinedMacros>
</SolarShaderLanagerConfig>
```

Paths may be absolute or relative to the project root. Both fields are required; use `<searchPaths />`
or `<predefinedMacros />` for empty values. The server path and version are managed by the plugin.
Saved configuration changes detected by Rider reload the service. Missing or invalid configuration prevents language-service startup;
basic syntax coloring remains available.

## Implicit public headers

For each search path, the plugin loads only the `.slangh` files directly inside **`Shaders/_LanguageDefine`**.
For example, `Src/Engine` loads `Src/Engine/Shaders/_LanguageDefine/*.slangh`; subdirectories are ignored.
Search-path order is preserved, files are sorted by filename, and duplicate files are removed.
Missing or empty directories do not affect normal language services.

Headers are added only to the language-service analysis copy; source files remain unchanged and navigation opens the real files.
Selected public headers themselves receive no implicit includes; use ordinary includes for dependencies and include guards to avoid duplicate declarations.
Header additions, removals, renames, and saves detected by Rider reload the service.

## Build and development

Requires **JDK 25**, **Rider 2026.3**, and internet access for the first build. Gradle Wrapper is included.
Double-click [Build.bat](Build.bat). It uses Windows PowerShell to find Rider through the current user's and
the public Start menu shortcuts. It checks `product-info.json` for a Rider build in the **263** series and
the bundled `jbr/release` for JDK 25, including both `java.exe` and `javac.exe`; the installation folder name
does not determine the version. Shortcuts pointing to the same installation are deduplicated.

To select an installation explicitly, create `local.properties` (this takes priority over shortcut discovery):

```properties
riderPath=F:/SoftWare/JetBrains Rider 2026.3
```

If no compatible installation is found, or several are found, the script stops and asks for `riderPath`.
Portable installations without Start menu shortcuts also require this setting. The script does not write
`local.properties` automatically.

The selected installation is passed to Gradle as `riderPath`. The script uses `JAVA_HOME` when set, or the
selected Rider's `jbr` directory otherwise. An explicit `JAVA_HOME` must also contain JDK 25 with both
`java.exe` and `javac.exe`; an invalid value stops the build and is not replaced automatically.

- Build from the command line: `.\gradlew.bat buildPlugin --no-daemon` (set `JAVA_HOME` first).
  Calling Gradle directly does not perform shortcut discovery; without `riderPath`, it downloads Rider 2026.3.
- Plugin ZIP output: `build/distributions/`.
- Launch an isolated development Rider: `.\gradlew.bat runIde`.
