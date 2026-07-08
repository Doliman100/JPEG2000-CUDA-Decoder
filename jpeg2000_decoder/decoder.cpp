#include <numeric>
#include <Windows.h>
#include <dshow.h>
#include <dvdmedia.h>
#include "moreuuids.h"
#include "decoder.h"

CJ2KVideoFilter::CJ2KVideoFilter(LPUNKNOWN lp_unk)
    : CTransformFilter(L"CJ2KVideoFilter", lp_unk, __uuidof(this)) {
  nvjpeg2kCreateSimple(&nvjpeg2k_handle_);
  nvjpeg2kDecodeStateCreate(nvjpeg2k_handle_, &nvjpeg2k_decode_state_);
  nvjpeg2kStreamCreate(&nvjpeg2k_stream_);
}

CJ2KVideoFilter::~CJ2KVideoFilter() {
  nvjpeg2kStreamDestroy(nvjpeg2k_stream_);
  nvjpeg2kDecodeStateDestroy(nvjpeg2k_decode_state_);
  nvjpeg2kDestroy(nvjpeg2k_handle_);

  if (dec_buffer_) {
    cudaFree(dec_buffer_);
  }
  if (cvt_buffer_) {
    cudaFree(cvt_buffer_);
  }
}

CUnknown *WINAPI CJ2KVideoFilter::CreateInstance(LPUNKNOWN lp_unk, HRESULT *p_hr) {
  *p_hr = S_OK;
  CUnknown *p_unk = new(std::nothrow) CJ2KVideoFilter(lp_unk);
  if (p_unk == nullptr) {
    *p_hr = E_OUTOFMEMORY;
  }
  return p_unk;
}

HRESULT CJ2KVideoFilter::first_frame(int32_t out_buffer_size, int32_t in_buffer_size) {
  is_first_ = false;

  nvjpeg2kStatus_t nvjpeg2k_status = NVJPEG2K_STATUS_SUCCESS;
  
  nvjpeg2kImageInfo_t image_info;
  nvjpeg2k_status = nvjpeg2kStreamGetImageInfo(nvjpeg2k_stream_, &image_info);
  if (nvjpeg2k_status != NVJPEG2K_STATUS_SUCCESS) {
    return E_FAIL;
  }

  if (image_info.num_components != 3) {
    return E_FAIL;
  }

  std::vector<nvjpeg2kImageComponentInfo_t> component_info(image_info.num_components);
  for (uint32_t i = 0; i < component_info.size(); i++) {
    nvjpeg2k_status = nvjpeg2kStreamGetImageComponentInfo(nvjpeg2k_stream_, &component_info[i], i);
    if (nvjpeg2k_status != NVJPEG2K_STATUS_SUCCESS) {
      return E_FAIL;
    }
  }

  if (component_info[0].precision != 12 || component_info[1].precision != 12 || component_info[2].precision != 12) {
    return E_FAIL;
  }

  if (component_info[0].sgn != 0 || component_info[1].sgn != 0 || component_info[2].sgn != 0) {
    return E_FAIL;
  }

  if (component_info[0].component_width != component_info[1].component_width ||
    component_info[0].component_width != component_info[2].component_width ||
    component_info[0].component_height != component_info[1].component_height ||
    component_info[0].component_height != component_info[2].component_height) {
    return E_FAIL;
  }

  w_ = component_info[0].component_width;
  h_ = component_info[0].component_height;

  cudaError_t cuda_status = cudaSuccess;

  cuda_status = cudaMallocPitch(&dec_buffer_, &dec_buffer_stride_, in_bytes_per_sample_ * w_, h_ * in_channels_);
  if (cuda_status != cudaSuccess) {
    return E_FAIL;
  }

  out_buffer_width_ = out_bytes_per_sample_ * out_channels_ * w_;
  cuda_status = cudaMallocPitch(&cvt_buffer_, &cvt_buffer_stride_, out_buffer_width_, h_);
  if (cuda_status != cudaSuccess) {
    return E_FAIL;
  }

  cvt_image_info_ = {
    .buffer = cvt_buffer_,
    .stride = static_cast<int>(cvt_buffer_stride_),
  };
  dec_image_info_ = {
    .buffer = dec_buffer_,
    .stride = static_cast<int>(dec_buffer_stride_),
  };

  //
  decode_output_planes_.resize(image_info.num_components);
  decode_output_strides_.resize(image_info.num_components);
  output_image_ = {
    .pixel_data = decode_output_planes_.data(),
    .pitch_in_bytes = decode_output_strides_.data(),
    .pixel_type = NVJPEG2K_UINT16,
    .num_components = image_info.num_components,
  };

  size_t dec_buffer_plane_size = dec_buffer_stride_ * h_;
  for (uint32_t i = 0; i < image_info.num_components; i++) {
    decode_output_planes_[i] = reinterpret_cast<uint8_t *>(dec_buffer_) + dec_buffer_plane_size * i;
    decode_output_strides_[i] = dec_buffer_stride_;
  }

  //
  out_buffer_stride_ = out_buffer_size / h_;

  return S_OK;
}

HRESULT CJ2KVideoFilter::Transform(IMediaSample *p_in, IMediaSample *p_out) {
  // https://github.com/Nevcairiel/LAVFilters/blob/ae35fb0e8fff71a4fb558ad35882a932e95680d3/decoder/LAVVideo/LAVVideo.cpp#L1705
  // https://github.com/Aleksoid1978/MPC-BE/blob/2a687c20ef63617604c25294bf1e892a851c18a6/src/filters/transform/BaseVideoFilter/BaseVideoFilter.cpp#L73

  // in - jpeg2000 input
  // dec - jpeg2000 decode
  // cvt - XYZ->sRGB convert
  // out - sRGB output

  uint8_t *in_buffer = nullptr;
  HRESULT hr = S_OK;
  hr = p_in->GetPointer(&in_buffer);
  if (FAILED(hr)) {
    return hr;
  }
  int32_t in_buffer_size = p_in->GetActualDataLength();

  uint8_t *out_buffer = nullptr;
  hr = p_out->GetPointer(&out_buffer);
  if (FAILED(hr)) {
    return hr;
  }
  int32_t out_buffer_size = p_out->GetActualDataLength();

  // decode
  nvjpeg2kStatus_t nvjpeg2k_status = NVJPEG2K_STATUS_SUCCESS;

  nvjpeg2k_status = nvjpeg2kStreamParse(nvjpeg2k_handle_, in_buffer, in_buffer_size, 0, 0, nvjpeg2k_stream_);
  if (nvjpeg2k_status != NVJPEG2K_STATUS_SUCCESS) {
    return E_FAIL;
  }

  if (is_first_) {
    hr = first_frame(out_buffer_size, in_buffer_size);
    if (FAILED(hr)) {
      return hr;
    }
  }
  
  nvjpeg2k_status = nvjpeg2kDecode(nvjpeg2k_handle_, nvjpeg2k_decode_state_, nvjpeg2k_stream_, &output_image_, 0);
  if (nvjpeg2k_status != NVJPEG2K_STATUS_SUCCESS) {
    return E_FAIL;
  }
  
  cudaError_t cuda_status = cudaSuccess;

  cuda_status = cudaDeviceSynchronize();
  if (cuda_status != cudaSuccess) {
    return E_FAIL;
  }

  // convert DIE XYZ -> sRGB
  cuda_status = launch_convert_kernel(cvt_image_info_, dec_image_info_, w_, h_);
  if (cuda_status != cudaSuccess) {
    return E_FAIL;
  }

  // copy
  cuda_status = cudaMemcpy2D(out_buffer, out_buffer_stride_, cvt_buffer_, cvt_buffer_stride_, out_buffer_width_, h_, cudaMemcpyDeviceToHost);
  if (cuda_status != cudaSuccess) {
    return E_FAIL;
  }

  return S_OK;
}

// Check if input type supported. Don't check the media type and subtype, because the user can add them manually.
HRESULT CJ2KVideoFilter::CheckInputType(const CMediaType *mt_in) {
  if (mt_in->formattype != FORMAT_VideoInfo && mt_in->formattype != FORMAT_VideoInfo2) {
    return VFW_E_TYPE_NOT_ACCEPTED;
  }
  return S_OK;
}

HRESULT CJ2KVideoFilter::CheckTransform(const CMediaType *mt_in, const CMediaType *mt_out) {
  return S_OK;
}

HRESULT CJ2KVideoFilter::DecideBufferSize(IMemAllocator *p_alloc, ALLOCATOR_PROPERTIES *p_properties) {
  if (m_pInput->IsConnected() == FALSE) {
    return E_UNEXPECTED;
  }

  const CMediaType &mt_out = m_pInput->CurrentMediaType();
  const VIDEOINFOHEADER2 &vih2_out = *reinterpret_cast<VIDEOINFOHEADER2 *>(mt_out.Format());
  const BITMAPINFOHEADER &bih_out = vih2_out.bmiHeader;

  p_properties->cBuffers = 1;
  p_properties->cbBuffer = bih_out.biSizeImage;
  p_properties->cbAlign = 1;
  p_properties->cbPrefix = 0;

  ALLOCATOR_PROPERTIES actual;
  HRESULT hr = p_alloc->SetProperties(p_properties, &actual);
  if (FAILED(hr)) {
    return hr;
  }

  if (actual.cBuffers < p_properties->cBuffers || actual.cbBuffer < p_properties->cbBuffer) {
    return E_FAIL;
  }

  return S_OK;
}

// Generate a list of all supported output types. The video player can select the most suitable one.
HRESULT CJ2KVideoFilter::GetMediaType(int i_position, CMediaType *p_mt_out) {
  if (m_pInput->IsConnected() == FALSE) {
    return E_UNEXPECTED;
  }
  if (i_position < 0) {
    return E_INVALIDARG;
  }
  if (i_position > 1) {
    return VFW_S_NO_MORE_ITEMS;
  }

  const CMediaType &mt_in = m_pInput->CurrentMediaType();
  RECT rect_source;
  RECT rect_target;
  DWORD bit_rate;
  DWORD bit_error_rate;
  REFERENCE_TIME avg_time;
  DWORD ratio_x = 0;
  DWORD ratio_y = 0;
  const BITMAPINFOHEADER *bih = nullptr;

  if (mt_in.formattype == FORMAT_VideoInfo2) { // .mkv
    const VIDEOINFOHEADER2 &vih2_in = *reinterpret_cast<VIDEOINFOHEADER2 *>(mt_in.Format());
    rect_source = vih2_in.rcSource;
    rect_target = vih2_in.rcTarget;
    bit_rate = vih2_in.dwBitRate;
    bit_error_rate = vih2_in.dwBitErrorRate;
    avg_time = vih2_in.AvgTimePerFrame;
    ratio_x = vih2_in.dwPictAspectRatioX;
    ratio_y = vih2_in.dwPictAspectRatioY;
    bih = &vih2_in.bmiHeader;
  } else { // .jp2
    const VIDEOINFOHEADER &vih_in = *reinterpret_cast<VIDEOINFOHEADER *>(mt_in.Format());
    rect_source = vih_in.rcSource;
    rect_target = vih_in.rcTarget;
    bit_rate = vih_in.dwBitRate;
    bit_error_rate = vih_in.dwBitErrorRate;
    avg_time = vih_in.AvgTimePerFrame;
    bih = &vih_in.bmiHeader;
  }

  LONG w = bih->biWidth;
  LONG h = bih->biHeight;

  BITMAPINFOHEADER bih_out{};
  bih_out.biSize = sizeof(bih_out);
  bih_out.biWidth = w;
  bih_out.biHeight = h;
  bih_out.biPlanes = 1;
  bih_out.biBitCount = 32;
  bih_out.biCompression = BI_RGB;
  bih_out.biSizeImage = DIBSIZE(bih_out);

  p_mt_out->SetType(&MEDIATYPE_Video);
  p_mt_out->SetSubtype(&MEDIASUBTYPE_RGB32);
  p_mt_out->SetSampleSize(bih_out.biSizeImage);
  p_mt_out->SetTemporalCompression(0);

  if (i_position == 0) {
    p_mt_out->SetFormatType(&FORMAT_VideoInfo2); // CLSID_KsDataTypeHandlerVideo2

    VIDEOINFOHEADER2 &vih2_out = *reinterpret_cast<VIDEOINFOHEADER2 *>(p_mt_out->ReallocFormatBuffer(sizeof(VIDEOINFOHEADER2)));
    memset(&vih2_out, 0, sizeof(VIDEOINFOHEADER2));

    if (ratio_x == 0 || ratio_y == 0) {
      int32_t resolution_gcd = std::gcd(w, h);
      ratio_x = w / resolution_gcd;
      ratio_y = h / resolution_gcd;
    }

    vih2_out.rcSource = rect_source;
    vih2_out.rcTarget = rect_target;
    vih2_out.dwBitRate = bit_rate;
    vih2_out.dwBitErrorRate = bit_error_rate;
    vih2_out.AvgTimePerFrame = avg_time;
    vih2_out.dwPictAspectRatioX = ratio_x;
    vih2_out.dwPictAspectRatioY = ratio_y;
    vih2_out.bmiHeader = bih_out;
  } else {
    p_mt_out->SetFormatType(&FORMAT_VideoInfo);

    VIDEOINFOHEADER &vih_out = *reinterpret_cast<VIDEOINFOHEADER *>(p_mt_out->ReallocFormatBuffer(sizeof(VIDEOINFOHEADER)));
    memset(&vih_out, 0, sizeof(VIDEOINFOHEADER));

    vih_out.rcSource = rect_source;
    vih_out.rcTarget = rect_target;
    vih_out.dwBitRate = bit_rate;
    vih_out.dwBitErrorRate = bit_error_rate;
    vih_out.AvgTimePerFrame = avg_time;
    vih_out.bmiHeader = bih_out;
  }

  return S_OK;
}
