file(GLOB prediction_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c
)

if(DEFINED XVIDCORE_SOURCES)
    list(APPEND prediction_sources ${XVIDCORE_SOURCES})
endif()