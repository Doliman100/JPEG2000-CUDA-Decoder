add_library(strmbase STATIC
  amextra.cpp
  amfilter.cpp
  amvideo.cpp
  arithutil.cpp
  combase.cpp
  cprop.cpp
  ctlutil.cpp
  ddmm.cpp
  dllentry.cpp
  dllsetup.cpp
  mtype.cpp
  outputq.cpp
  perflog.cpp
  pstream.cpp
  pullpin.cpp
  refclock.cpp
  renbase.cpp
  schedule.cpp
  seekpt.cpp
  source.cpp
  strmctl.cpp
  sysclock.cpp
  transfrm.cpp
  transip.cpp
  videoctl.cpp
  vtrans.cpp
  winctrl.cpp
  winutil.cpp
  wxdebug.cpp
  wxlist.cpp
  wxutil.cpp
)

target_compile_definitions(strmbase PRIVATE UNICODE _UNICODE)
target_include_directories(strmbase PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(strmbase PRIVATE winmm)
