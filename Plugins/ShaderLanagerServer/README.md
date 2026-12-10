# SolarShaderLanager

Rider 2026.3 plugin providing SolarShader language support, powered by the [Slang shading language](https://shader-slang.org/).
The plugin uses JetBrains' native LSP client and automatically manages the official `slangd` executable.
Slang is fixed to **2026.18**, matching Solar's current compiler dependency; projects cannot override the version.

## Build requirements

- JDK 25. Rider 2026.3's bundled JetBrains Runtime can be used if it contains `bin/javac.exe`.
- Internet access on the first build to download Gradle and build dependencies.
- Rider 2026.3, either an existing local installation or the distribution resolved by Gradle.

Gradle Wrapper and the Kotlin compiler dependency are included/configured by the project.
There is no separate Kotlin, Gradle, IntelliJ IDEA, C++, or .NET SDK installation requirement.

JetBrains documents the Java requirement in its [platform version table](https://plugins.jetbrains.com/docs/intellij/build-number-ranges.html#platform-versions).

To compile against an existing Rider installation, create an untracked `local.properties`:

```properties
riderPath=F:/SoftWare/JetBrains Rider 2025.1.4
```

The actual installed version must be 2026.3; the folder name may differ.
Alternatively, pass `-PriderPath=...` to Gradle. Without a local path, Gradle resolves Rider 2026.3.

Build in PowerShell:

```powershell
$env:JAVA_HOME = 'F:\SoftWare\JetBrains Rider 2025.1.4\jbr'
$env:GRADLE_USER_HOME = "$PWD\.tools\gradle-home"
.\gradlew.bat buildPlugin --no-daemon
```

The installable ZIP is written to `build/distributions/`.
To launch an isolated development Rider instance with the plugin, run `./gradlew.bat runIde`.
Its settings, system files, logs, and plugins are kept in the Gradle development sandbox.

The single settings page ships a static search index in `src/main/resources/search/`.
Automatic settings-index generation is disabled because Rider's headless indexer starts its
.NET backend and timed out in this environment. Compiling and packaging this frontend plugin
does not require starting that backend.

## Installation and settings

1. In Rider, open **Settings | Plugins | gear icon | Install Plugin from Disk** and select the plugin ZIP.
2. Open the project. Language services remain disabled until a valid project-root `SolarShaderLanagerConfig.xml` exists.
3. Open **Settings | Languages & Frameworks | SolarShader** to see the complete configuration file path and click **Generate configuration file** to create an empty template. Existing files are not overwritten.
4. Edit the XML file directly. Add include/import directories as `<path>` entries and predefined macros as `<macro>` entries.
5. Save the XML file, then open a `.slang`, `.slangh`, or `.material` file. The plugin downloads its fixed Slang version if it is not cached, then starts language services.

Automatic installation currently supports Windows x64. The plugin downloads
[`slang-2026.18-windows-x86_64.zip`](https://github.com/shader-slang/slang/releases/tag/v2026.18)
from the official Slang release, preserving the server and all its distribution libraries.
Downloads and extraction run in the background and can be cancelled.
Progress appears in the triggering project's Rider status bar; click the background task to expand its details.
The task shows connection, download, extraction, and installation stages. When the server supplies the total size,
download details include a percentage and downloaded/total sizes; otherwise only the downloaded size is shown.
Failures produce a notification with a **Retry** action; another server or version is never substituted.

The extracted distribution is stored under
`<Rider system directory>/SolarShaderLanager/slang/2026.18/`, shared by projects in the same Rider instance.
The development Rider uses its isolated system directory. An existing complete installation is reused without downloading again,
so cached installations also work offline. Incomplete downloads are not used as installed servers.
The ZIP is downloaded and extracted into a temporary directory before the completed package is moved into place.

The only configuration source is `SolarShaderLanagerConfig.xml` in the Rider project directory
(`Project.basePath`, normally the opened project/solution directory). Parent directories are not searched.
The settings page displays its location and a generation button. Configuration values are edited directly in the XML file;
the plugin does not use `.idea/solar-shader.xml`.

The button creates this empty template:

```xml
<SolarShaderLanagerConfig>
  <searchPaths />
  <predefinedMacros />
</SolarShaderLanagerConfig>
```

The empty template is valid and enables language services with default search paths and macros once the server is available.
Existing files are not overwritten,
including files with invalid contents. Files are never created automatically, including after deletion or renaming.
Use the settings-page button to generate a missing file again, or create it manually.

For populated values, see [SolarShaderLanagerConfig.example.xml](SolarShaderLanagerConfig.example.xml):

```xml
<SolarShaderLanagerConfig>
  <searchPaths>
    <path>Shaders</path>
    <path>Shaders/Include</path>
  </searchPaths>
  <predefinedMacros>
    <macro>USE_NORMAL_MAP</macro>
    <macro>QUALITY=2</macro>
  </predefinedMacros>
</SolarShaderLanagerConfig>
```

Both fields must be present. Use `<searchPaths />` for no additional paths and `<predefinedMacros />` for no predefined macros.
`serverPath` and `slangVersion` are not accepted: the server version and installation path are managed by the plugin.
For configurations from 0.1.6 or earlier, remove the `serverPath` element manually; old files are not rewritten or migrated.
Use XML escaping for special characters, such as `&amp;` for `&`.
Relative search paths are resolved against the directory containing the configuration file.

Saved changes detected by Rider's file system refresh automatically reload the configuration and restart
the language service when its settings change. This includes creating, deleting, and renaming the file.
Missing files, malformed XML, and invalid fields produce a notification
and disable language services until a valid configuration is saved. Errors appear in notifications, not in the settings page.
No previous configuration is used as a fallback.
Generation failures are reported in a dialog, and attempting generation when a file already exists leaves it untouched.
Basic syntax coloring continues to work without a language server.

The Rider **Language Services** status widget provides the server status and a shortcut to the SolarShader settings page.

The plugin ID is `com.solar.shaderlanager`. When replacing Slang Rider, uninstall the old plugin
before installing SolarShaderLanager. Configure the search paths and macros again
in the project-root XML file. Old plugin settings are not read or migrated automatically.

The IDE language and file type are named SolarShader. Recognized file extensions are `.slang`, `.slangh`,
and `.material`; the server executable and its protocol identifiers retain their official Slang names.

## Features

- `.slang`, `.slangh`, and `.material` file recognition with the SolarShader sun-and-code icon, basic syntax coloring, comments, and brace matching.
- Local folding of multiline brace blocks, including functions, structures, and nested blocks, initially expanded.
- Official-server completion, diagnostics, hover documentation, definition navigation,
  parameter information, and semantic highlighting through Rider's native LSP integration.
- Automatic download and shared caching of the fixed Slang 2026.18 distribution on Windows x64.
- Project-specific include/import paths and predefined macros.
- Unified definition navigation for symbols, include paths, imports, macros, and builtins whenever the active server returns a definition location.
- Project `_LanguageDefine` headers available without explicitly including them in each editor document.

Semantic highlighting is explicitly enabled for SolarShader PSI files. Types use the theme's class-name
attributes, enum members use static-field attributes, and macros use metadata attributes.
Other semantic tokens use Rider's standard LSP color mappings.

Brace folding is computed locally from lexer tokens, independent of the language server and semantic diagnostics.
Braces inside strings and comments are ignored. Single-line blocks and unmatched braces do not create fold regions.
The same behavior applies to `.slang`, `.slangh`, and `.material`, including while Rider is indexing.

For each configured Shader search path, the plugin recursively finds every `.slangh` file in its
`_LanguageDefine` subdirectory. Search path order is preserved; files within each directory are sorted
by relative path. Paths are resolved to actual files and duplicate paths are included only once.
Missing or empty `_LanguageDefine` directories simply add no declarations; normal language services continue.
No public header is bundled, copied into the plugin cache, or selected by a special filename.

The plugin prepends includes of these actual files only to the analysis copy sent to `slangd`, leaving
editor and disk contents unchanged. Document changes and request/response positions are translated
across all inserted lines, including diagnostic ranges, completion edits, definition targets, inlay hints,
document symbols, formatting edits, and semantic token deltas.
Selected definition files themselves keep their original analysis text to avoid mutually injected include cycles;
use ordinary includes for dependencies between these headers. Use include guards when a header is also explicitly included.
Definition navigation opens the actual editable project file. Saved header changes and header or directory
creation, deletion, renaming, and moves detected by Rider's file system refresh restart the language service.
External search paths are registered with Rider's file watcher as well.
The project XML and the settings page require no additional options.

Definition navigation is connected to Rider's declaration-navigation extension using the existing
SolarShader client's `textDocument/definition` response. Both `Location` and `LocationLink` results retain
their target positions; multiple definitions in the same file remain separate candidates.
Include/import resolution uses the server's current project configuration and macro state.
Builtin `slang-synth` targets open read-only source exported by the same managed `slangd`
using `--print-builtin-module`. Generated builtin files are not sent back to the server as editable documents.
No local symbol or path-resolution fallback is used when the server returns no definition.

The syntax lexer only supports editor coloring and a flat PSI file; semantic analysis comes from `slangd`.
Additional LSP features depend on what the selected server advertises and Rider supports.
Compile/run commands, reflection panels, and a ReSharper backend are outside this version's scope.

## Implementation references

- [JetBrains native LSP API](https://plugins.jetbrains.com/docs/intellij/language-server-protocol.html).
- [Official Slang language extension](https://github.com/shader-slang/slang-vscode-extension).
- [Slang language server implementation](https://github.com/shader-slang/slang/blob/master/source/slang/slang-language-server.cpp).

This version targets the Rider 263 branch only, and uses the `LspIntegrationProvider` API introduced in 2026.1.4.
