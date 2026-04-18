project(Net)

include_directories(${CMAKE_SOURCE_DIR}/Net)

aux_source_directory(. NET_SRC)

add_library(
    Net
    ${NET_SRC}
)