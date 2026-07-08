#pragma once

#include <vector>
#include <nvjpeg2k.h>
#include <streams.h>
#include "convert.h"

class __declspec(uuid("0196cfc2-c0bf-4214-b6e4-81f25fcf2d47")) CJ2KVideoFilter : public CTransformFilter {
public:
  CJ2KVideoFilter(LPUNKNOWN lp_unk);
  virtual ~CJ2KVideoFilter();

  static CUnknown *WINAPI CreateInstance(LPUNKNOWN lp_unk, HRESULT *p_hr);
  
  HRESULT Transform(IMediaSample *p_in, IMediaSample *p_out);
  HRESULT CheckInputType(const CMediaType *mt_in);
  HRESULT CheckTransform(const CMediaType *mt_in, const CMediaType *mt_out);
  HRESULT DecideBufferSize(IMemAllocator *p_alloc, ALLOCATOR_PROPERTIES *p_properties);
  HRESULT GetMediaType(int i_position, CMediaType *p_media_type);

private:
  HRESULT first_frame(int32_t out_buffer_size, int32_t in_buffer_size);

  nvjpeg2kHandle_t nvjpeg2k_handle_ = nullptr;
  nvjpeg2kDecodeState_t nvjpeg2k_decode_state_ = nullptr;
  nvjpeg2kStream_t nvjpeg2k_stream_ = nullptr;

  bool is_first_ = true;

  int32_t in_channels_ = 3;
  int32_t out_channels_ = 4;
  int32_t in_bytes_per_sample_ = 2;
  int32_t out_bytes_per_sample_ = 1;

  int w_ = 0;
  int h_ = 0;

  std::vector<void *> decode_output_planes_;
  std::vector<size_t> decode_output_strides_;

  nvjpeg2kImage_t output_image_{};
  ImageInfo cvt_image_info_{};
  ImageInfo dec_image_info_{};

  void *dec_buffer_ = nullptr;
  size_t dec_buffer_stride_ = 0;
  void *cvt_buffer_ = nullptr;
  size_t cvt_buffer_stride_ = 0;
  size_t out_buffer_width_ = 0;
  size_t out_buffer_stride_ = 0;
};
