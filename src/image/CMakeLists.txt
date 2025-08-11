file(GLOB image_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c
)

list(APPEND image_sources ${XVIDCORE_SOURCES})