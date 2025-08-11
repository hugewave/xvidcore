file(GLOB dct_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c
)

if(DEFINED XVIDCORE_SOURCES)
    list(APPEND dct_sources ${XVIDCORE_SOURCES})
endif()