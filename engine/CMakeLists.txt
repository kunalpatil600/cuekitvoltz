cmake_minimum_required(VERSION 3.24)
# CUDA 13 supports GCC <= 15 as the host compiler: configure with
#   cmake -S engine -B engine/build -G Ninja -DCMAKE_CXX_COMPILER=g++-15 -DCMAKE_CUDA_HOST_COMPILER=g++-15
project(neon LANGUAGES CXX CUDA)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CUDA_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(NOT DEFINED CMAKE_CUDA_ARCHITECTURES)
  set(CMAKE_CUDA_ARCHITECTURES 86)   # RTX 2050 (Ampere GA107); other GPUs: -DCMAKE_CUDA_ARCHITECTURES=75|89|...
endif()
set(CMAKE_CUDA_FLAGS "${CMAKE_CUDA_FLAGS} --use_fast_math -lineinfo --expt-relaxed-constexpr")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native")

# OptiX (RT cores + AI denoiser): headers from github.com/NVIDIA/optix-dev in third_party/optix (not redistributed),
# runtime = libnvoptix from the driver. Device programs -> PTX, loaded at runtime.
set(OPTIX_INC ${CMAKE_SOURCE_DIR}/third_party/optix/include)
set(NEON_PTX ${CMAKE_BINARY_DIR}/neon_programs.ptx)
list(GET CMAKE_CUDA_ARCHITECTURES 0 NEON_ARCH0)
string(REGEX REPLACE "[^0-9]" "" NEON_ARCH0 "${NEON_ARCH0}")   # e.g. 86, or 75 for Turing
if(NEON_ARCH0 STREQUAL "")
  set(NEON_ARCH0 86)
endif()
file(GLOB DEV_HEADERS ${CMAKE_SOURCE_DIR}/src/*.h ${CMAKE_SOURCE_DIR}/src/*.cuh)
add_custom_command(OUTPUT ${NEON_PTX}
  COMMAND ${CMAKE_CUDA_COMPILER} -ptx -arch=compute_${NEON_ARCH0} --use_fast_math --expt-relaxed-constexpr -std=c++17
          -ccbin ${CMAKE_CUDA_HOST_COMPILER} -I${CMAKE_SOURCE_DIR}/src -I${OPTIX_INC}
          ${CMAKE_SOURCE_DIR}/src/optix_programs.cu -o ${NEON_PTX}
  DEPENDS ${CMAKE_SOURCE_DIR}/src/optix_programs.cu ${DEV_HEADERS})
add_custom_target(neon_ptx ALL DEPENDS ${NEON_PTX})

# one executable per scene file: scenes/<name>.cpp -> neon-<name>
file(GLOB SCENES ${CMAKE_SOURCE_DIR}/scenes/*.cpp)
foreach(sc ${SCENES})
  get_filename_component(name ${sc} NAME_WE)
  add_executable(neon-${name} src/main.cpp src/render.cu ${sc})
  target_include_directories(neon-${name} PRIVATE src ${OPTIX_INC})
  target_compile_definitions(neon-${name} PRIVATE NEON_PTX="${NEON_PTX}")
  target_link_libraries(neon-${name} PRIVATE dl)
  add_dependencies(neon-${name} neon_ptx)
  set_target_properties(neon-${name} PROPERTIES CUDA_SEPARABLE_COMPILATION OFF)
endforeach()
