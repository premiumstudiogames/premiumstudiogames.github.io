# التسجيل الأخير · THE LAST RECORDING (C++) on Premium Engine: built with the engine (native/CMakeLists.txt adds this folder)
add_executable(LastRecording WIN32 src/main.cpp src/mall.cpp src/tex.cpp src/sound.cpp src/devmap.cpp src/weapons.cpp src/enemies.cpp)
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/VERSION TLR_VER)
string(STRIP "${TLR_VER}" TLR_VER)
target_compile_definitions(LastRecording PRIVATE TLR_VERSION="${TLR_VER}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/VERSION)
target_link_libraries(LastRecording PRIVATE pgcore SDL2::SDL2main)
add_custom_command(TARGET LastRecording POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/data $<TARGET_FILE_DIR:LastRecording>/data
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:LastRecording>/assets)
