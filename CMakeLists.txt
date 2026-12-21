# Cobaltium: Chromium (Cobalt 27 / Starboard 18) web browser for PS Vita.
# Build with scripts/build.sh (VitaSDK in Docker) after scripts/prepare_runtime.py.
cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
 set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "VitaSDK")
endif()
project(Cobaltium LANGUAGES C ASM)
add_link_options(-Wl,-z,max-page-size=0x10000)
add_link_options(-Wl,--wrap=sceKernelCreateSema,--wrap=sceKernelDeleteSema)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
add_executable(cobaltium
 src/cobaltium/probe.c src/cobaltium/sb_audio35.c src/cobaltium/sb_mic35.c src/cobaltium/sb_player35.c src/cobaltium/sb_graphics35.c src/cobaltium/vb_gltime35.c 
 src/cobaltium/vb_kobj35.c src/cobaltium/sb_storage35.c src/cobaltium/sb_media35.c src/cobaltium/sb_gl_tables35.c src/cobaltium/sb_gl_count35.S src/cobaltium/neon64_probe35.S 
 src/cobaltium/sb_neon64_patch35.S src/cobaltium/sb_neon64_sites35.c src/cobaltium/sb_vraddhn_patch35.S src/cobaltium/sb_vraddhn_sites35.c src/cobaltium/sb_textinput_hook35.S src/cobaltium/sb_ui_hooks35.S 
 src/compat/ctor_observe_stage31/stage31_traps.S src/cobaltium/stage32_trace.S src/cobaltium/musl_fs34.c src/cobaltium/musl_vm33.c src/cobaltium/musl_io34.c src/compat/starboard_core_stage30/starboard_core.c 
 src/compat/signals_sched_stage29/musl_signal_abi.c src/compat/signals_sched_stage29/musl_sched_abi.c src/compat/proc_vm_stage28/musl_proc_abi.c src/cobaltium/musl_pthread34.c src/compat/posix_threads_stage27/musl_alloc_abi.c src/compat/errno_dns_stage26/musl_errno_abi.c 
 src/cobaltium/musl_net35.c src/compat/errno_dns_stage26/musl_dns.c src/compat/errno_dns_stage26/abi_thunks26.c src/compat/posix_stage3/musl_time_abi.c src/compat/posix_stage3/musl_thread_abi.c src/cobaltium/eventfd_epoll35.c 
 src/compat/socketopts_imports_stage25/fd_dispatch_net.c src/compat/fcntl_stage22/fcntl_abi.c)
set_source_files_properties(src/cobaltium/probe.c src/cobaltium/eventfd_epoll35.c src/cobaltium/musl_fs34.c src/cobaltium/musl_vm33.c src/cobaltium/musl_net35.c src/cobaltium/musl_pthread34.c src/compat/starboard_core_stage30/starboard_core.c src/compat/signals_sched_stage29/musl_signal_abi.c src/compat/signals_sched_stage29/musl_sched_abi.c PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/src/cobaltium/vb_np.h")
# vitaGL 788c61d, built by scripts/build.sh with NO_SPLASHSCREEN=1 HAVE_VITA3K_SUPPORT=1 HAVE_SHADER_CACHE=1 (see third_party/vitaGL/UPSTREAM_COMMIT.txt)
target_include_directories(cobaltium BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/vitaGL/source ${CMAKE_CURRENT_SOURCE_DIR}/src/compat/errno_dns_stage26)
target_compile_options(cobaltium PRIVATE -O2 -Wall -Wextra -std=gnu11 -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -fno-short-enums -funwind-tables)
target_link_libraries(cobaltium PRIVATE curl ssl crypto z zstd SceIofilemgr_stub SceLibKernel_stub SceSysmem_stub kubridge_stub pthread SceNet_stub SceNetCtl_stub SceSysmodule_stub SceKernelModulemgr_stub SceKernelThreadMgr_stub SceProcessmgr_stub SceAppUtil_stub ScePower_stub SceRtc_stub SceHttp_stub SceSsl_stub
 ${CMAKE_CURRENT_SOURCE_DIR}/third_party/vitaGL/libvitaGL.a vitashark SceShaccCgExt taihen_stub mathneon SceShaccCg_stub SceKernelDmacMgr_stub SceGxm_stub SceDisplay_stub SceAppMgr_stub SceCommonDialog_stub SceCtrl_stub SceTouch_stub SceAudio_stub SceAudioIn_stub SceVideodec_stub SceAudiodec_stub stdc++ m)
# Vita3K R25 calls the kubridge DABT handler for an event inside constructor 7
# that is not a real fault (without the handler the constructor completes and
# Vita3K logs no invalid access), and the context pointer it passes is not a
# filled KuKernelExceptionContext. Keep the handler off for emulator runs;
# turn it on for a physical Vita.
option(VB_KUBRIDGE_EXC "register kubridge exception handlers around constructors" OFF)
if(NOT VB_KUBRIDGE_EXC)
 target_compile_definitions(cobaltium PRIVATE VB_NO_EXC_HANDLER)
endif()
vita_create_self(eboot.bin cobaltium UNSAFE)
vita_create_vpk(Cobaltium.vpk VTBR00001 eboot.bin NAME "Cobaltium" VERSION "00.14"
 FILE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/libcobalt.so" libcobalt.so
 FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/livearea/icon0.png" sce_sys/icon0.png
 FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/livearea/bg0.png" sce_sys/livearea/contents/bg0.png
 FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/livearea/startup.png" sce_sys/livearea/contents/startup.png
 FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/livearea/template.xml" sce_sys/livearea/contents/template.xml
 FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/fd_stage12/fd-fixture.txt" fd-fixture.txt
 FILE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/content" content
 FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/content/fonts" content/fonts)
# Test-only overrides: cmake -DVB_START_URL=... -DVB_TEST_TAPS="150:466,252" -DVB_TEST_IME_INIT=vita
foreach(v VB_START_URL VB_TEST_TAPS VB_TEST_IME_INIT VB_TEST_UI VB_JS_FLAGS VB_EXTRA_ARG VB_EXTRA_ARG2 VB_EXTRA_ARG3 VB_RASTER_ARG VB_MSAA_ARG VB_GPU_MEM_ARG)
  if(DEFINED ${v} AND NOT "${${v}}" STREQUAL "")
    target_compile_definitions(cobaltium PRIVATE "${v}=\"${${v}}\"")
    if(v STREQUAL "VB_START_URL")
      target_compile_definitions(cobaltium PRIVATE VB_START_URL_SET)
    endif()
  endif()
endforeach()
# Test-only: browser menu GL diagnostics (bits: 2 no idle frames, 4 no texture upload, 8 glReadPixels snapshot)
if(DEFINED VB_UI_DIAG AND NOT "${VB_UI_DIAG}" STREQUAL "")
  target_compile_definitions(cobaltium PRIVATE "VB_UI_DIAG=${VB_UI_DIAG}")
endif()
# Starboard 18 headers (reference27) for the media player, through a shim folder
set_source_files_properties(src/cobaltium/sb_player35.c PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src/cobaltium/sbinc")
