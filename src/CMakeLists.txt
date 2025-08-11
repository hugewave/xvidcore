# Source files
list(APPEND XVIDCORE_SOURCES
    decoder.c
    encoder.c
    xvid.c
)
# Add bitstream folder to Visual Studio project
file(GLOB BITSTREAM_SOURCES bitstream/*.c bitstream/*.h)
source_group("bitstream" FILES ${BITSTREAM_SOURCES})
list(APPEND XVIDCORE_SOURCES ${BITSTREAM_SOURCES})

file(GLOB DCT_SOURCES dct/*.c dct/*.h)
source_group("dct" FILES ${DCT_SOURCES})
list(APPEND XVIDCORE_SOURCES ${DCT_SOURCES})

file(GLOB IMAGE_SOURCES image/*.c image/*.h)
source_group("image" FILES ${IMAGE_SOURCES})
list(APPEND XVIDCORE_SOURCES ${IMAGE_SOURCES})

file(GLOB MOTION_SOURCES motion/*.c motion/*.h)
source_group("motion" FILES ${MOTION_SOURCES})
list(APPEND XVIDCORE_SOURCES ${MOTION_SOURCES})

file(GLOB PLUGINS_SOURCES plugins/*.c plugins/*.h)
source_group("plugins" FILES ${PLUGINS_SOURCES})
list(APPEND XVIDCORE_SOURCES ${PLUGINS_SOURCES})

file(GLOB PREDICTION_SOURCES prediction/*.c prediction/*.h)
source_group("prediction" FILES ${PREDICTION_SOURCES})
list(APPEND XVIDCORE_SOURCES ${PREDICTION_SOURCES})

file(GLOB QUANT_SOURCES quant/*.c quant/*.h)
source_group("quant" FILES ${QUANT_SOURCES})
list(APPEND XVIDCORE_SOURCES ${QUANT_SOURCES})

file(GLOB UTILS_SOURCES utils/*.c utils/*.h)
source_group("utils" FILES ${UTILS_SOURCES})
list(APPEND XVIDCORE_SOURCES ${UTILS_SOURCES})

#add_subdirectory(bitstream)
#add_subdirectory(dct)
#add_subdirectory(image)
#add_subdirectory(motion)
#add_subdirectory(plugins)
#add_subdirectory(prediction)
#add_subdirectory(quant)
#add_subdirectory(utils)

# Add .def file for Windows exports
if(WIN32)
    set(XVIDCORE_DEF "${CMAKE_CURRENT_SOURCE_DIR}/../build/generic/libxvidcore.def")
    if(EXISTS "${XVIDCORE_DEF}")
        set_property(SOURCE ${XVIDCORE_DEF} PROPERTY HEADER_FILE_ONLY FALSE)
        list(APPEND XVIDCORE_SOURCES ${XVIDCORE_DEF})
    endif()
endif()

# Add library
add_library(xvidcore STATIC ${XVIDCORE_SOURCES})

if(WIN32)
    if(EXISTS "${XVIDCORE_DEF}")
        set_target_properties(xvidcore PROPERTIES LINK_FLAGS "/DEF:${XVIDCORE_DEF}")
    endif()
endif()

# Set C standard
#set_target_properties(xvidcore PROPERTIES
#    C_STANDARD 99
#    C_STANDARD_REQUIRED ON
#)

# Optionally install the library
install(TARGETS xvidcore
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)
install(FILES
    xvid.h
    DESTINATION include
)
