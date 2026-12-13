@echo off
setlocal EnableExtensions DisableDelayedExpansion

set "BUILD_EXIT_CODE=1"
pushd "%~dp0"
if errorlevel 1 (
    echo Error: could not open the plugin directory.
    goto finish
)

rem Resolve one compatible Rider installation without changing local configuration.
set "RIDER_PATH="
for /f "usebackq delims=" %%I in (`powershell.exe -NoProfile -Command ^
    "$ErrorActionPreference = 'Stop';" ^
    "try {" ^
    "    $configuredPath = $null;" ^
    "    if (Test-Path -LiteralPath 'local.properties') {" ^
    "        foreach ($line in Get-Content -LiteralPath 'local.properties') {" ^
    "            if ($line -match '^\s*riderPath\s*=(.*)$') {" ^
    "                $configuredPath = $Matches[1].Trim();" ^
    "                if (-not $configuredPath) { throw 'riderPath in local.properties is empty.'; }" ^
    "            }" ^
    "        }" ^
    "    }" ^
    "    $candidatePaths = @();" ^
    "    if ($configuredPath) {" ^
    "        $candidatePaths = @($configuredPath);" ^
    "    } else {" ^
    "        $shortcutShell = New-Object -ComObject WScript.Shell;" ^
    "        $startMenus = @((Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs'), (Join-Path $env:ProgramData 'Microsoft\Windows\Start Menu\Programs'));" ^
    "        foreach ($shortcut in Get-ChildItem -LiteralPath $startMenus -Filter '*Rider*.lnk' -Recurse -ErrorAction SilentlyContinue) {" ^
    "            $target = $shortcutShell.CreateShortcut($shortcut.FullName).TargetPath;" ^
    "            if ($target -and (Split-Path $target -Leaf) -ieq 'rider64.exe') {" ^
    "                $candidatePaths += Split-Path (Split-Path $target -Parent) -Parent;" ^
    "            }" ^
    "        }" ^
    "    }" ^
    "    $riderPaths = @();" ^
    "    foreach ($candidatePath in ($candidatePaths | Sort-Object -Unique)) {" ^
    "        $infoPath = Join-Path $candidatePath 'product-info.json';" ^
    "        $jdkPath = Join-Path $candidatePath 'jbr';" ^
    "        $releasePath = Join-Path $jdkPath 'release';" ^
    "        if (-not (Test-Path -LiteralPath $infoPath) -or -not (Test-Path -LiteralPath $releasePath)) { continue; }" ^
    "        $info = Get-Content -LiteralPath $infoPath -Raw | ConvertFrom-Json;" ^
    "        if ($info.productCode -ne 'RD' -or $info.buildNumber -notmatch '^263\.') { continue; }" ^
    "        if (-not (Select-String -LiteralPath $releasePath -Pattern '^JAVA_VERSION=\x2225[.\x22]' -Quiet)) { continue; }" ^
    "        if (-not (Test-Path -LiteralPath (Join-Path $jdkPath 'bin\java.exe')) -or -not (Test-Path -LiteralPath (Join-Path $jdkPath 'bin\javac.exe'))) { continue; }" ^
    "        $riderPaths += (Resolve-Path -LiteralPath $candidatePath).ProviderPath;" ^
    "    }" ^
    "    $riderPaths = @($riderPaths | Sort-Object -Unique);" ^
    "    if ($riderPaths.Count -eq 0) {" ^
    "        if ($configuredPath) { throw ('Configured Rider is not a 263 build with JDK 25: ' + $configuredPath); }" ^
    "        throw 'No Rider 2026.3 with JDK 25 was found in Start menu shortcuts. Set riderPath in local.properties.';" ^
    "    }" ^
    "    if ($riderPaths.Count -gt 1) {" ^
    "        throw ('Multiple compatible Rider installations found. Set riderPath in local.properties:' + [Environment]::NewLine + ($riderPaths -join [Environment]::NewLine));" ^
    "    }" ^
    "    if ($env:JAVA_HOME) {" ^
    "        $javaHome = $env:JAVA_HOME.Replace([string][char]34, '');" ^
    "        $releasePath = Join-Path $javaHome 'release';" ^
    "        if (-not (Test-Path -LiteralPath $releasePath) -or -not (Select-String -LiteralPath $releasePath -Pattern '^JAVA_VERSION=\x2225[.\x22]' -Quiet)) {" ^
    "            throw ('JAVA_HOME must point to JDK 25: ' + $javaHome);" ^
    "        }" ^
    "    }" ^
    "    $riderPaths[0];" ^
    "} catch {" ^
    "    [Console]::Error.WriteLine('Error: ' + $_.Exception.Message);" ^
    "    exit 1;" ^
    "}"`) do set "RIDER_PATH=%%I"
if not defined RIDER_PATH goto complete

if not defined JAVA_HOME set "JAVA_HOME=%RIDER_PATH%\jbr"
set "JAVA_HOME=%JAVA_HOME:"=%"
if not exist "%JAVA_HOME%\bin\java.exe" goto missing_java
if not exist "%JAVA_HOME%\bin\javac.exe" goto missing_java

set "GRADLE_USER_HOME=%CD%\.tools\gradle-home"
echo Using Rider: "%RIDER_PATH%"
echo Using JDK: "%JAVA_HOME%"
echo Building SolarShaderLanager...
call "%~dp0gradlew.bat" buildPlugin --no-daemon "-PriderPath=%RIDER_PATH%"
set "BUILD_EXIT_CODE=%ERRORLEVEL%"
if not "%BUILD_EXIT_CODE%"=="0" (
    echo Error: plugin build failed with exit code %BUILD_EXIT_CODE%.
    goto complete
)

echo.
echo Build succeeded. Plugin ZIP output directory:
echo   "%CD%\build\distributions"
goto complete

:missing_java
echo Error: JDK 25 with java.exe and javac.exe is required.
echo JAVA_HOME: "%JAVA_HOME%"
echo Set JAVA_HOME to a JDK 25 directory, or unset it to use the selected Rider's jbr directory.

:complete
popd

:finish
echo.
pause
exit /b %BUILD_EXIT_CODE%
