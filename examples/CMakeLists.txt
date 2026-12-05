file(GLOB CRASHY_EXAMPLE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
)

foreach(example_src ${CRASHY_EXAMPLE_SOURCES})
    get_filename_component(example_name ${example_src} NAME_WE)
    add_executable(crashy_${example_name} ${example_src})

    target_link_libraries(crashy_${example_name} PRIVATE crashy asp fmt std23::nontype_functional)
    set_target_properties(crashy_${example_name} PROPERTIES FOLDER "examples")
endforeach()
