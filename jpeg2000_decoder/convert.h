#pragma once

#include <cuda_runtime_api.h>

struct ImageInfo {
  void *buffer;
  int stride;
};

cudaError_t launch_convert_kernel(const ImageInfo &out_info, const ImageInfo &in_info, int w, int h);
