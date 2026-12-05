############### 引擎 Shader 目标 ###############

file(GLOB_RECURSE SE_SHADER_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.slangh"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.shader"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.slang"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.material"
)

# SEShader 仅用于 IDE 文件组织和资源复制，Shader 文件不参与构建系统编译。
set_source_files_properties(${SE_SHADER_FILES}
    PROPERTIES HEADER_FILE_ONLY TRUE
)

# Visual Studio 中将 Shader 文件显式设为展示项。
if(CMAKE_GENERATOR MATCHES "^Visual Studio")
    set_source_files_properties(${SE_SHADER_FILES}
        PROPERTIES
            VS_TOOL_OVERRIDE "None"
            VS_SETTINGS "ExcludedFromBuild=true"
    )
endif()

# 将 CMake 配置、构建规则和目标占位文件统一归入 CMake 分组。
source_group("CMake" REGULAR_EXPRESSION "(^|/)(CMakeLists[.]txt$|CMakeFiles/)|[.]rule$")

# 在 Visual Studio 中按 Engine/Shaders 目录结构展示所有 Shader 文件。
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Shaders" FILES ${SE_SHADER_FILES})

add_custom_target(SEShader ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${EngineAssetsDir}"
        "${ProjectBuildDir}/Assets"
    COMMAND ${CMAKE_COMMAND} -E rm -rf --
        "${ProjectBuildDir}/Shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${EngineShadersDir}"
        "${ProjectBuildDir}/Shaders"
    SOURCES ${SE_SHADER_FILES}
)
