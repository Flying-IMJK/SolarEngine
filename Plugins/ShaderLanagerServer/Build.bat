@echo off
setlocal EnableExtensions DisableDelayedExpansion

set "BUILD_EXIT_CODE=1"
pushd "%~dp0"
if errorlevel 1 (
    echo Error: could not open the plugin directory.
    goto finish
)

if defined JAVA_HOME goto check_java
if not exist "local.properties" goto missing_java

rem Use the same local Rider installation as the Gradle project.
for /f "usebackq tokens=1,* delims==" %%A in ("local.properties") do (
    if "%%A"=="riderPath" set "JAVA_HOME=%%B\jbr"
)

:check_java
if not defined JAVA_HOME goto missing_java
set "JAVA_HOME=%JAVA_HOME:"=%"
if not exist "%JAVA_HOME%\bin\java.exe" goto missing_java
if not exist "%JAVA_HOME%\bin\javac.exe" goto missing_java

set "GRADLE_USER_HOME=%CD%\.tools\gradle-home"
echo Building SolarShaderLanager...
call "%~dp0gradlew.bat" buildPlugin --no-daemon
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
echo Set JAVA_HOME to a JDK 25 directory, or configure riderPath in local.properties
echo to use the Rider installation's jbr directory.

:complete
popd

:finish
echo.
pause
exit /b %BUILD_EXIT_CODE%
