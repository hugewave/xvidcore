file(GLOB EXAMPLE_SOURCES "*.c")

include_directories("C:/opensource/ref/xvidcore/src")
link_directories("C:/opensource/ref/xvidcore/build/lib/Debug")

foreach(src ${EXAMPLE_SOURCES})
    get_filename_component(exe_name ${src} NAME_WE)
    add_executable(${exe_name} ${src})
    target_link_libraries(${exe_name} PRIVATE xvidcore)
endforeach()
