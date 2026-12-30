cmake_minimum_required(VERSION 3.22)
project(OpenGlassOwnedOptics LANGUAGES CXX)
if(NOT WIN32)
 message(FATAL_ERROR "Windows + D3D11 required")
endif()
add_executable(OwnedOpticsPreview main.cpp)
target_compile_features(OwnedOpticsPreview PRIVATE cxx_std_17)
target_compile_definitions(OwnedOpticsPreview PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(OwnedOpticsPreview PRIVATE d3d11 dxgi d3dcompiler user32)
if(MSVC)
 target_compile_options(OwnedOpticsPreview PRIVATE /W4 /EHsc)
endif()
set(UPSTREAM_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../OpenGlass")
add_custom_command(TARGET OwnedOpticsPreview POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:OwnedOpticsPreview>/shaders/upstream"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/shaders/OwnedPreview.hlsl" "$<TARGET_FILE_DIR:OwnedOpticsPreview>/shaders/"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "${UPSTREAM_SHADER_DIR}/Blur.Common.hlsli" "${UPSTREAM_SHADER_DIR}/Blur.PS_BlurV.hlsl" "${UPSTREAM_SHADER_DIR}/Common.hlsli" "$<TARGET_FILE_DIR:OwnedOpticsPreview>/shaders/upstream/"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE.txt" "$<TARGET_FILE_DIR:OwnedOpticsPreview>/LICENSE.txt"
 VERBATIM)
enable_testing()
add_test(NAME OwnedSceneOnly COMMAND OwnedOpticsPreview --self-test)
