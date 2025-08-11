file(GLOB motion_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c
)

if(DEFINED XVIDCORE_SOURCES)
    list(APPEND motion_sources ${XVIDCORE_SOURCES})
endif()