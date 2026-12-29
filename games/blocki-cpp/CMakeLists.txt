# BLOCK I (C++) on Premium Engine: built with the engine (native/CMakeLists.txt adds this folder)
add_library(blocki_core STATIC src/world.cpp src/mesher.cpp src/skin.cpp)
target_include_directories(blocki_core PUBLIC src)
# the world must come out bit for bit like the original's JavaScript: no fused multiply-add
if(MSVC)
  target_compile_options(blocki_core PRIVATE /fp:precise)
else()
  target_compile_options(blocki_core PRIVATE -ffp-contract=off)
endif()
add_executable(BlockI WIN32 src/main.cpp src/play.cpp src/chunks.cpp src/lod.cpp src/craft.cpp src/inv_ui.cpp src/save.cpp src/models.cpp src/menu.cpp src/worldmap.cpp src/life.cpp src/net.cpp src/pms.cpp src/cartoon.cpp)
target_link_libraries(BlockI PRIVATE blocki_core pgcore pgvk SDL2::SDL2main)
add_custom_command(TARGET BlockI POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/data $<TARGET_FILE_DIR:BlockI>/data
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:BlockI>/assets)
# the tests: the same blocks and triangles as the original (reference files made by tests/ref-*.js)
add_executable(BlockIWorldTest tests/world_test.cpp)
target_link_libraries(BlockIWorldTest PRIVATE blocki_core)
add_executable(BlockIMeshTest tests/mesh_test.cpp)
target_link_libraries(BlockIMeshTest PRIVATE blocki_core)
