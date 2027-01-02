# الوردية 13 · SHIFT 13 (C++) on Premium Engine: built with the engine (native/CMakeLists.txt adds this folder)
add_executable(Shift13 WIN32 src/main.cpp src/store.cpp src/people.cpp src/tex.cpp src/sound.cpp src/netutil.cpp)
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/VERSION S13_VER)
string(STRIP "${S13_VER}" S13_VER)
target_compile_definitions(Shift13 PRIVATE S13_VERSION="${S13_VER}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/VERSION)
target_link_libraries(Shift13 PRIVATE pgcore SDL2::SDL2main)
add_custom_command(TARGET Shift13 POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/data $<TARGET_FILE_DIR:Shift13>/data
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:Shift13>/assets)
