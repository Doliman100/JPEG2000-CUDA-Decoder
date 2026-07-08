cmake_minimum_required(VERSION 3.12)

# Enable Hot Reload for MSVC compilers if supported.
if (POLICY CMP0141)
  cmake_policy(SET CMP0141 NEW)
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()

set(CMAKE_CUDA_COMPILER "C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA/v12.9/bin/nvcc.exe")
set(NVJPEG2K_PATH "D:/home/dev/projects/jpeg2000/deps/libnvjpeg_2k")

project("jpeg2000_decoder" LANGUAGES C CXX CUDA)

find_package(CUDAToolkit REQUIRED)

find_library(NVJPEG2K_LIB
  NAMES nvjpeg2k
  HINTS ${NVJPEG2K_PATH}/lib
  REQUIRED
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(baseclasses)

add_library(jpeg2000_decoder SHARED
  main.cpp
  decoder.h
  decoder.cpp
  decoder.def
  moreuuids.h
  convert.h
  convert.cu
)

set_target_properties(jpeg2000_decoder PROPERTIES
  CUDA_STANDARD 20
  CUDA_STANDARD_REQUIRED ON
  CUDA_ARCHITECTURES "52-real;60-real;61-real;70-real;75-real;80-real;90-real;100-real;120" # from nvjpeg2k_0.dll
)

target_compile_definitions(jpeg2000_decoder PRIVATE UNICODE _UNICODE)
target_include_directories(jpeg2000_decoder PRIVATE
  ${NVJPEG2K_PATH}/include
)
target_link_libraries(jpeg2000_decoder PRIVATE strmiids strmbase CUDA::cudart_static ${NVJPEG2K_LIB})

add_custom_command(TARGET jpeg2000_decoder POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${NVJPEG2K_PATH}/bin/nvjpeg2k_0.dll
    $<TARGET_FILE_DIR:jpeg2000_decoder>
)
