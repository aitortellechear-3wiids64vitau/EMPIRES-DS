cmake_minimum_required(VERSION 3.5)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(empires-vita C)
include("${VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "Empires DS (Vita)")
set(VITA_TITLEID  "EMPD00001")
set(VITA_VERSION  "01.00")

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -Wall -Wextra -Wno-unused-parameter -D__VITA__")

find_path(MAD_INCLUDE_DIR mad.h)
find_library(MAD_LIBRARY NAMES mad)

include_directories(
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_executable(${PROJECT_NAME}
  source/main.c
  source/game.c
  source/render.c
  source/png_loader.c
  source/music.c
  source/net.c
)

if(MAD_INCLUDE_DIR AND MAD_LIBRARY)
  message(STATUS "Found libmad for Vita MP3 playback: ${MAD_LIBRARY}")
  target_compile_definitions(${PROJECT_NAME} PRIVATE HAVE_LIBMAD=1)
  target_include_directories(${PROJECT_NAME} PRIVATE ${MAD_INCLUDE_DIR})
  target_link_libraries(${PROJECT_NAME} ${MAD_LIBRARY})
else()
  message(WARNING "libmad not found; Vita build will support WAV music/SFX without MP3.")
endif()

target_link_libraries(${PROJECT_NAME}
  SceDisplay_stub
  SceCtrl_stub
  SceTouch_stub
  SceAudio_stub
  SceNet_stub
  SceNetCtl_stub
  SceSysmodule_stub
  ScePower_stub
  SceAppUtil_stub
  SceIofilemgr_stub
  SceKernelThreadMgr_stub
  SceRtc_stub
  m
)

vita_create_self(${PROJECT_NAME}.self ${PROJECT_NAME})
vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} ${PROJECT_NAME}.self
  VERSION ${VITA_VERSION}
  NAME "${VITA_APP_NAME}"
)
