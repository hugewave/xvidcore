file(GLOB quant_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c
)

if(DEFINED XVIDCORE_SOURCES)
    list(APPEND quant_sources ${XVIDCORE_SOURCES})
endif()