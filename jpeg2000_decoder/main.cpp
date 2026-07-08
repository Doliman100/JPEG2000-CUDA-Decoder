#include <Windows.h>
#include <dshow.h>
#include "decoder.h"

#include <initguid.h>
#include "moreuuids.h"

// https://github.com/Nevcairiel/LAVFilters/blob/master/decoder/LAVVideo/dllmain.cpp
// https://github.com/Nevcairiel/LAVFilters/blob/master/decoder/LAVVideo/LAVVideo.cpp
// https://github.com/Aleksoid1978/MPC-BE/blob/master/src/filters/parser/AviSplitter/AviSplitter.cpp
// https://github.com/Aleksoid1978/MPC-BE/blob/master/src/filters/transform/DVDVideoDecoder/MpcDvdVideoDecoder.cpp
// https://github.com/Aleksoid1978/MPC-BE/blob/master/src/filters/transform/MPCVideoDec/MPCVideoDec.cpp
const AMOVIESETUP_MEDIATYPE sud_pin_types_in[]{
  { &MEDIATYPE_Video, &MEDIASUBTYPE_mjp2 }
};

const AMOVIESETUP_MEDIATYPE sud_pin_types_out[]{
  { &MEDIATYPE_Video, &MEDIASUBTYPE_RGB32 } // BGRA
};

const AMOVIESETUP_PIN sudp_pins[]{
  { const_cast<LPWSTR>(L"Input"), FALSE, FALSE, FALSE, FALSE, &CLSID_NULL, nullptr, std::size(sud_pin_types_in) , sud_pin_types_in },
  { const_cast<LPWSTR>(L"Output"), FALSE, TRUE, FALSE, FALSE, &CLSID_NULL, nullptr, std::size(sud_pin_types_out), sud_pin_types_out }
};

const AMOVIESETUP_FILTER sud_filter{ &__uuidof(CJ2KVideoFilter) , L"JPEG2000 CUDA Decoder", MERIT_NORMAL, std::size(sudp_pins), sudp_pins };

CFactoryTemplate g_Templates[]{
  { sud_filter.strName, sud_filter.clsID, CJ2KVideoFilter::CreateInstance, nullptr, &sud_filter }
};
int g_cTemplates = std::size(g_Templates);

//
extern "C" BOOL WINAPI DllEntryPoint(HINSTANCE, ULONG, LPVOID);

BOOL APIENTRY DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved) {
  return DllEntryPoint(hInstance, dwReason, lpReserved);
}

STDAPI DllRegisterServer() {
  return AMovieDllRegisterServer2(TRUE);
}

STDAPI DllUnregisterServer() {
  return AMovieDllRegisterServer2(FALSE);
}
