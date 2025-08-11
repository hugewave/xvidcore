file(GLOB EXAMPLE_SOURCES "*.c")

link_directories("${CMAKE_CURRENT_SOURCE_DIR}/../build/lib/Debug")

foreach(src ${EXAMPLE_SOURCES})
    get_filename_component(exe_name ${src} NAME_WE)
    add_executable(${exe_name} ${src})
    target_link_libraries(${exe_name} PRIVATE xvidcore)
endforeach()
