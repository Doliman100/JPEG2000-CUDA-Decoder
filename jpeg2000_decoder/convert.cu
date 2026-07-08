#include <cuda_runtime.h>
#include "convert.h"

template<class T>
struct Surface {
  T *data;
  int size_x;
  int size_y;
  int channels;
  int stride_x;
  int stride_y;
  int channel_stride;
};

__global__ void convert_kernel(Surface<uint8_t> output, const Surface<uint16_t> input) {
  const int x = blockIdx.x * blockDim.x + threadIdx.x;
  const int y = blockIdx.y * blockDim.y + threadIdx.y;
  if (x >= output.size_x || y >= output.size_y) {
    return;
  }
  int out_offset = output.stride_y * y + output.stride_x * x;
  int in_offset = input.stride_y * y + input.stride_x * x;

  float x_val = input.data[in_offset];
  float y_val = input.data[in_offset + input.channel_stride];
  float z_val = input.data[in_offset + input.channel_stride * 2];

  // DCI XYZ -> CIE XYZ
  x_val = pow(x_val / 4095.0f, 2.6f);
  y_val = pow(y_val / 4095.0f, 2.6f);
  z_val = pow(z_val / 4095.0f, 2.6f);

  // CIE XYZ -> linear sRGB (REC709)
  // https://en.wikipedia.org/wiki/SRGB#Primaries
  // https://github.com/microsoft/DirectX-Graphics-Samples/blob/master/Samples/Desktop/D3D12HDR/src/color.hlsli
  float r_val = 3.2406253f * x_val - 1.537208f * y_val - 0.4986286f * z_val;
  float g_val = -0.9689307f * x_val + 1.875756f * y_val + 0.041517522f * z_val;
  float b_val = 0.055710121f * x_val - 0.20402105f * y_val + 1.056996f * z_val;

  // linear sRGB -> sRGB
  r_val = (r_val <= 0.0031308f) ? (12.92f * r_val) : (1.055f * pow(r_val, static_cast<float>(1.0 / 2.4)) - 0.055f);
  g_val = (g_val <= 0.0031308f) ? (12.92f * g_val) : (1.055f * pow(g_val, static_cast<float>(1.0 / 2.4)) - 0.055f);
  b_val = (b_val <= 0.0031308f) ? (12.92f * b_val) : (1.055f * pow(b_val, static_cast<float>(1.0 / 2.4)) - 0.055f);

  // clip values beyond sRGB
  r_val = min(max(rint(r_val * 255.0f), 0.0f), 255.0f);
  g_val = min(max(rint(g_val * 255.0f), 0.0f), 255.0f);
  b_val = min(max(rint(b_val * 255.0f), 0.0f), 255.0f);

  output.data[out_offset] = b_val;
  output.data[out_offset + output.channel_stride] = g_val;
  output.data[out_offset + output.channel_stride * 2] = r_val;
  output.data[out_offset + output.channel_stride * 3] = 0xFF;
}

// https://github.com/NVIDIA/nvImageCodec/blob/main/src/imgproc/convert_kernel_gpu.cu
cudaError_t launch_convert_kernel(const ImageInfo &out_info, const ImageInfo &in_info, int w, int h) {
  const int in_channels = 3;
  const int out_channels = 4;
  const int in_bytes_per_sample = 2;
  const int out_bytes_per_sample = 1;
  const dim3 block(32, 32, 1);
  const dim3 grid((w + 31) / 32, (h + 31) / 32, 1);

  Surface<uint16_t> in{
    .data = reinterpret_cast<uint16_t *>(in_info.buffer),
    .size_x = w,
    .size_y = h,
    .channels = in_channels,
    .stride_x = 1,
    .stride_y = in_info.stride / in_bytes_per_sample,
    .channel_stride = in_info.stride * h / in_bytes_per_sample,
  };

  Surface<uint8_t> out{
    .data = reinterpret_cast<uint8_t *>(out_info.buffer),
    .size_x = w,
    .size_y = h,
    .channels = out_channels,
    .stride_x = out_channels,
    .stride_y = out_info.stride / out_bytes_per_sample,
    .channel_stride = 1,
  };

  convert_kernel<<<grid, block>>>(out, in);

  return cudaGetLastError();
}
