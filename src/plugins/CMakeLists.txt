file(GLOB plugins_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c
)
list(APPEND plugins_sources ${XVIDCORE_SOURCES})