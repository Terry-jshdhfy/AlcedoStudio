
# Alcedo isolated host bridge probe (not linked into the application).
add_executable(alcedo_spectral_bridge_probe "${CMAKE_CURRENT_LIST_DIR}/../../spectral/bridge_test.cpp")
target_compile_features(alcedo_spectral_bridge_probe PRIVATE cxx_std_20)
target_include_directories(alcedo_spectral_bridge_probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(alcedo_spectral_bridge_probe PRIVATE spektralab_engine_shared)
add_dependencies(alcedo_spectral_bridge_probe spektralab_vulkan_resources)
add_test(NAME alcedo_spectral_bridge_probe COMMAND alcedo_spectral_bridge_probe "${vulkan_resource_dir}")
