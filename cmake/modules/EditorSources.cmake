# Keep recursive discovery inside explicitly selected directories.
function(editor_collect_sources group)
  set(headers)
  set(sources)
  foreach(directory IN LISTS ARGN)
    set(root "${CMAKE_CURRENT_SOURCE_DIR}/${directory}")
    file(GLOB_RECURSE group_headers CONFIGURE_DEPENDS "${root}/*.h" "${root}/*.hpp")
    file(GLOB_RECURSE group_sources CONFIGURE_DEPENDS "${root}/*.cpp" "${root}/*.c")
    list(APPEND headers ${group_headers})
    list(APPEND sources ${group_sources})
  endforeach()
  set(${group}_HEADERS ${headers} PARENT_SCOPE)
  set(${group}_SOURCES ${sources} PARENT_SCOPE)
endfunction()

editor_collect_sources(EDITOR_FOUNDATION Source/foundation)
editor_collect_sources(EDITOR_FRAMEWORK Source/framework)
editor_collect_sources(EDITOR_INFRASTRUCTURE Source/infrastructure)
editor_collect_sources(EDITOR_RUNTIME Source/runtime)
editor_collect_sources(EDITOR_FEATURES Source/features)
editor_collect_sources(EDITOR_WORKSPACE Source/3rd/vfs Source/workspace)
# Axmol disables char8_t globally. Native VFS paths require C++20 UTF-8 strings.
if(MSVC)
  set_source_files_properties(${EDITOR_WORKSPACE_SOURCES} PROPERTIES COMPILE_OPTIONS "/Zc:char8_t")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  set_source_files_properties(${EDITOR_WORKSPACE_SOURCES} PROPERTIES COMPILE_OPTIONS "-fchar8_t")
endif()
# WorkspaceFileUtils subclasses the Apple native FileUtils from plain C++. Hiding the
# non-virtual Objective-C setBundle declaration keeps NSBundle out of this file.
if(APPLE)
  set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/Source/runtime/axmol/WorkspaceFileUtils.cpp"
                              PROPERTIES COMPILE_DEFINITIONS "AX_FILEUTILS_APPLE_ENABLE_OBJC=0")
endif()
editor_collect_sources(EDITOR_REMAINING
  Source/animation
  Source/app
  Source/asset_browser
  Source/behavior_tree
  Source/core
  Source/document_editors
  Source/documents
  Source/editor_properties
  Source/layer
  Source/modules
  Source/motion
  Source/npk
  Source/scene
  Source/spine
  Source/tools
  Source/ui
)

# Spine 3.4 must compile as C even on MSVC.
set(SPINE34_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Source/3rd/spine/spine_3_4")
file(GLOB SPINE34_HEADERS CONFIGURE_DEPENDS "${SPINE34_DIR}/*.h")
file(GLOB SPINE34_C_SOURCES CONFIGURE_DEPENDS "${SPINE34_DIR}/*.c")
file(GLOB SPINE34_CPP_SOURCES CONFIGURE_DEPENDS "${SPINE34_DIR}/*.cpp")
set_source_files_properties(${SPINE34_C_SOURCES} PROPERTIES LANGUAGE C)

# AXGameSourceSetup appends platform entry points and resources to these lists.
set(GAME_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/Source/AppDelegate.h" ${SPINE34_HEADERS})
set(GAME_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/Source/AppDelegate.cpp" ${SPINE34_C_SOURCES} ${SPINE34_CPP_SOURCES})
foreach(group IN ITEMS FOUNDATION FRAMEWORK INFRASTRUCTURE RUNTIME FEATURES WORKSPACE REMAINING)
  list(APPEND GAME_HEADER ${EDITOR_${group}_HEADERS})
  list(APPEND GAME_SOURCE ${EDITOR_${group}_SOURCES})
endforeach()

get_filename_component(EDITOR_WORKSPACE "${CMAKE_CURRENT_SOURCE_DIR}" DIRECTORY)
set(EDITOR_CLIENT_SOURCE "${EDITOR_WORKSPACE}/AxmolFighter-Client/Source")
set(EDITOR_CONVERTER_DIR "${EDITOR_WORKSPACE}/AxmolFighter-Tools/config_converter")
set(EDITOR_AITREE_SOURCES
  "${EDITOR_CLIENT_SOURCE}/mugen/conf/validation/AiTreeValidation.cpp"
  "${EDITOR_CONVERTER_DIR}/AiTreeCompile.cpp"
)
