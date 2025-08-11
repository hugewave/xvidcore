file(GLOB utils_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c
)

if(DEFINED XVIDCORE_SOURCES)
    list(APPEND utils_sources ${XVIDCORE_SOURCES})
endif()