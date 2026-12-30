cmake_minimum_required(VERSION 3.22)
project(OpenGlassOwnedOptics LANGUAGES CXX)
if(NOT WIN32)
 message(FATAL_ERROR "Windows + D3D11 required")
endif()
add_executable(OwnedOpticsPreview main.cpp)
target_compile_features(OwnedOpticsPreview PRIVATE cxx_std_17)
target_compile_definitions(OwnedOpticsPreview PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(OwnedOpticsPreview PRIVATE d3d11 dxgi user32)
if(MSVC)
 target_compile_options(OwnedOpticsPreview PRIVATE /W4 /EHsc)
endif()
set(UPSTREAM_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../OpenGlass")
set(OWNED_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
# Use the explicitly supplied, installed Windows SDK FXC (CI passes -DOWNED_FXC);
# local VS Native Tools environment usually puts fxc on PATH.
find_program(OWNED_FXC NAMES fxc.exe
 HINTS "$ENV{WindowsSdkDir}/bin/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/x64")
if(NOT OWNED_FXC OR NOT EXISTS "${OWNED_FXC}")
 message(FATAL_ERROR "Windows SDK fxc.exe not found; specify -DOWNED_FXC=C:/path/to/fxc.exe")
endif()
set(SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/owned-shaders")
# One write per shader, with all source/include dependencies. No runtime compile or stale copies.
function(owned_shader name source entry profile)
 add_custom_command(OUTPUT "${SHADER_OUTPUT_DIR}/${name}.cso"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${SHADER_OUTPUT_DIR}"
  COMMAND "${OWNED_FXC}" /nologo /Ges /O1 /T "${profile}" /E "${entry}" /Fo "${SHADER_OUTPUT_DIR}/${name}.cso" "${source}"
  DEPENDS "${source}" "${OWNED_FXC}" ${ARGN}
  VERBATIM)
endfunction()
owned_shader(owned-vs "${OWNED_SHADER_DIR}/OwnedPreview.hlsl" VSMain vs_5_0)
owned_shader(owned-copy "${OWNED_SHADER_DIR}/OwnedPreview.hlsl" CopyPS ps_5_0)
owned_shader(owned-glass "${UPSTREAM_SHADER_DIR}/Blur.PS_BlurV.hlsl" main ps_5_0
 "${UPSTREAM_SHADER_DIR}/Blur.Common.hlsli" "${UPSTREAM_SHADER_DIR}/Common.hlsli")
set(OWNED_CSO
 "${SHADER_OUTPUT_DIR}/owned-vs.cso"
 "${SHADER_OUTPUT_DIR}/owned-copy.cso"
 "${SHADER_OUTPUT_DIR}/owned-glass.cso")
add_custom_target(OwnedOpticsShaders DEPENDS ${OWNED_CSO})
# Stage on every build so a HLSL-only change refreshes files beside an unchanged exe.
# Also keep the original sources and GPL license in the artifact for provenance.
add_custom_target(OwnedOpticsPackage ALL
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:OwnedOpticsPreview>/shaders/upstream"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different ${OWNED_CSO} "$<TARGET_FILE_DIR:OwnedOpticsPreview>/"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "${OWNED_SHADER_DIR}/OwnedPreview.hlsl" "$<TARGET_FILE_DIR:OwnedOpticsPreview>/shaders/"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "${UPSTREAM_SHADER_DIR}/Blur.Common.hlsli" "${UPSTREAM_SHADER_DIR}/Blur.PS_BlurV.hlsl" "${UPSTREAM_SHADER_DIR}/Common.hlsli" "$<TARGET_FILE_DIR:OwnedOpticsPreview>/shaders/upstream/"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE.txt" "$<TARGET_FILE_DIR:OwnedOpticsPreview>/LICENSE.txt"
 VERBATIM)
add_dependencies(OwnedOpticsPackage OwnedOpticsPreview OwnedOpticsShaders)
enable_testing()
add_test(NAME OwnedSceneOnly COMMAND OwnedOpticsPreview --self-test)
