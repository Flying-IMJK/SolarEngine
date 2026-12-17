cmake_minimum_required(VERSION 3.26)

get_filename_component(ProjectRootDir "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
if(NOT (ProjectBuildDir STREQUAL "${ProjectRootDir}/Debug" OR ProjectBuildDir STREQUAL "${ProjectRootDir}/Release")
    OR IS_SYMLINK "${ProjectBuildDir}")
    message(FATAL_ERROR "Invalid resource build directory: ${ProjectBuildDir}")
endif()

foreach(ResourceDir IN ITEMS Assets Shaders)
    set(SourceDir "${CMAKE_CURRENT_LIST_DIR}/${ResourceDir}")
    set(OutputDir "${ProjectBuildDir}/${ResourceDir}")
    if(NOT IS_DIRECTORY "${SourceDir}" OR IS_SYMLINK "${OutputDir}")
        message(FATAL_ERROR "Invalid resource sync path: ${SourceDir} -> ${OutputDir}")
    endif()

    file(GLOB_RECURSE SourceFiles RELATIVE "${SourceDir}" "${SourceDir}/*")
    list(FILTER SourceFiles EXCLUDE REGEX "(^|/)CMakeLists[.]txt$|[.]cmake$")

    # 按过滤后的相对路径清理旧副本，包括之前复制的 CMake 文件。
    file(GLOB_RECURSE OutputFiles RELATIVE "${OutputDir}" "${OutputDir}/*")
    foreach(Resource IN LISTS OutputFiles)
        if(IS_SYMLINK "${OutputDir}/${Resource}")
            message(FATAL_ERROR "Unexpected resource symlink: ${OutputDir}/${Resource}")
        endif()
        if(NOT Resource IN_LIST SourceFiles)
            file(REMOVE "${OutputDir}/${Resource}")
            if(EXISTS "${OutputDir}/${Resource}")
                message(FATAL_ERROR "Cannot remove stale resource: ${OutputDir}/${Resource}")
            endif()
        endif()
    endforeach()

    # 导入器根据副本的修改时间判断是否重新导入，内容相同时保留时间戳。
    foreach(Resource IN LISTS SourceFiles)
        get_filename_component(ParentDir "${OutputDir}/${Resource}" DIRECTORY)
        file(MAKE_DIRECTORY "${ParentDir}")
        file(COPY_FILE "${SourceDir}/${Resource}" "${OutputDir}/${Resource}" ONLY_IF_DIFFERENT)
    endforeach()
endforeach()
