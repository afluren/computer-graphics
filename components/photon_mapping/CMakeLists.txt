cmake_minimum_required(VERSION 3.18)

# 新组件名称，会在"/components”文件夹下生成 <name>.dll
set(MY_COMPONENT_NAME "PhotonMapping")

file(GLOB_RECURSE COMP_HEADER_FILES "./include/*.h" "./include/*.hpp")
source_group("Header Files" FILES ${COMP_HEADER_FILES})
file(GLOB_RECURSE COMP_SOURCE_FILES "./src/*.cpp")
add_library(${MY_COMPONENT_NAME} SHARED "${COMP_SOURCE_FILES}" "${COMP_HEADER_FILES}")
target_sources(${MY_COMPONENT_NAME} PRIVATE
    "../simple_path_tracing/src/acceleration/KDTree.cpp"
    "../simple_path_tracing/src/intersections/intersections.cpp"
    "../simple_path_tracing/src/VertexTransformer.cpp"
)
target_link_libraries(${MY_COMPONENT_NAME} NRServer)

# 复用 simple_path_tracing 提供的几何、采样等头文件
include_directories("./include" "../simple_path_tracing/include")
