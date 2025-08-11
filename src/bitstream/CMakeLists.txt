file(GLOB bitstream_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c
)

if(DEFINED XVIDCORE_SOURCES)
    list(APPEND bitstream_sources ${XVIDCORE_SOURCES})
endif()