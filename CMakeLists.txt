cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
 set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "Vita toolchain")
endif()
project(VitaFlux C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
set(CMAKE_C_STANDARD 11)
set(VF_APP_VERSION "01.23")
set(VF_BUILD_ID "$ENV{VF_BUILD_ID}")
if(NOT VF_BUILD_ID MATCHES "^[0-9a-f]+$")
 execute_process(COMMAND git -c safe.directory=${CMAKE_SOURCE_DIR} rev-parse --short=12 HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR} OUTPUT_VARIABLE VF_BUILD_ID OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT VF_BUILD_ID MATCHES "^[0-9a-f]+$")
 set(VF_BUILD_ID "unknown")
else()
 string(SUBSTRING "${VF_BUILD_ID}" 0 12 VF_BUILD_ID)
endif()
set(BASE "${CMAKE_SOURCE_DIR}/upstream")
include(cmake/native-rtc.cmake)
add_executable(vitaflux src/main.c src/fluxer.c src/fluxer_model.c src/compat.c src/port.c src/port_pending.c src/native_voice.c src/vita_rtc_compat.c src/rtc_runtime.cpp ${BASE}/src/ui/photo.c ${BASE}/src/ui/camera.c ${BASE}/src/tls/ws_client.c ${BASE}/src/util/b64.c src/mic_test.c ${BASE}/src/media/sounds.c ${BASE}/src/media/record.c ${BASE}/src/ui/imagecache.c ${BASE}/third_party/stb_impl.c ${BASE}/src/media/audio_player.c ${BASE}/src/media/video_player.c ${BASE}/src/media/mp4.c ${BASE}/src/auth/tokenstore.c ${BASE}/src/auth/privatefile.c ${BASE}/src/storage.c
 ${BASE}/src/ui/browser.c ${BASE}/src/model/store.c ${BASE}/src/model/settings.c ${BASE}/src/ui/phosphor.c ${BASE}/src/ui/ime.c ${BASE}/src/util/clipboard.c
 ${BASE}/src/net_common.c src/https_get.c ${BASE}/src/tls/ca_bundle.c ${BASE}/src/tls/vita_mbedtls_port.c
 ${BASE}/src/ui/ui.c ${BASE}/src/ui/theme.c ${BASE}/src/ui/inlinekbd.c ${BASE}/src/model/i18n.c)
set(PI_NAMES chat-circle users compass notepad plus gear microphone microphone-slash phone phone-disconnect push-pin magnifying-glass caret-left caret-right hash user shield paint-brush monitor translate code sign-out smiley image at x list text-aa arrow-down speaker-slash speaker-high headphones headphones-slash star star-fill)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/phosphor_data.h" "static const char *const pi_svg[] = {\n")
foreach(PI IN LISTS PI_NAMES)
  file(READ "${BASE}/third_party/phosphor/${PI}.svg" SVG)
  string(REPLACE "currentColor" "#ffffff" SVG "${SVG}")
  string(REPLACE "\n" "" SVG "${SVG}")
  string(REPLACE "\r" "" SVG "${SVG}")
  string(REPLACE "\"" "\\\"" SVG "${SVG}")
  file(APPEND "${CMAKE_CURRENT_BINARY_DIR}/phosphor_data.h" "\"${SVG}\",\n")
endforeach()
file(APPEND "${CMAKE_CURRENT_BINARY_DIR}/phosphor_data.h" "};\n")
target_include_directories(vitaflux PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${BASE}/third_party src ${BASE}/src "$ENV{VITASDK}/arm-vita-eabi/include/freetype2")
target_compile_definitions(vitaflux PRIVATE APP_TITLEID="VFLX00001" VOICE_JOIN_ENABLE=1 VF_APP_VERSION="${VF_APP_VERSION}" VF_BUILD_ID="${VF_BUILD_ID}")
target_compile_options(vitaflux PRIVATE -O2 -Wall -fno-pic -fno-pie)
target_link_options(vitaflux PRIVATE "-Wl,--defsym=__sce_headroom=0x4000" "-Wl,--wrap=pthread_create" "-Wl,-u,pthread_cancel" "-Wl,-u,pthread_once")
set_target_properties(vitaflux PROPERTIES LINKER_LANGUAGE CXX)
target_link_libraries(vitaflux PRIVATE -Wl,--start-group jansson datachannel-static usrsctp juice-static srtp2 mbedtls mbedx509 mbedcrypto vita2d freetype png jpeg webpdemux webp opus z bz2 SceNet_stub SceNetCtl_stub SceLibKernel_stub SceKernelThreadMgr_stub SceKernelModulemgr_stub SceSysmodule_stub SceProcessmgr_stub SceIofilemgr_stub SceRtc_stub SceCommonDialog_stub SceIme_stub SceDisplay_stub SceGxm_stub SceCtrl_stub ScePgf_stub ScePvf_stub SceAppMgr_stub SceAppUtil_stub SceSysmem_stub SceTouch_stub SceClipboard_stub SceVideodec_stub SceCodecEngine_stub SceAudiodec_stub SceAudio_stub SceAudioIn_stub SceCamera_stub ScePower_stub m -Wl,--whole-archive pthread -Wl,--no-whole-archive -Wl,--end-group)
vita_create_self(eboot.bin vitaflux)
vita_create_vpk(VitaFlux.vpk VFLX00001 eboot.bin VERSION "${VF_APP_VERSION}" NAME "VitaFlux"
 FILE sce_sys/icon0.png sce_sys/icon0.png
 FILE ${BASE}/assets/cacert.pem data/cacert.pem
 FILE ${BASE}/assets/sounds/mute.pcm data/sounds/mute.pcm
 FILE ${BASE}/assets/sounds/unmute.pcm data/sounds/unmute.pcm
 FILE ${BASE}/assets/sounds/message.pcm data/sounds/message.pcm
 FILE ${BASE}/assets/sounds/join.pcm data/sounds/join.pcm
 FILE ${BASE}/assets/sounds/leave.pcm data/sounds/leave.pcm
 FILE ${BASE}/assets/sounds/ring.pcm data/sounds/ring.pcm
 FILE ${BASE}/assets/sounds/ringback.pcm data/sounds/ringback.pcm
 FILE ${BASE}/assets/fonts/Inter-Regular.ttf data/fonts/Inter-Regular.ttf
 FILE ${BASE}/assets/fonts/Inter-SemiBold.ttf data/fonts/Inter-SemiBold.ttf
 FILE ${BASE}/assets/emoji_atlas.png data/emoji_atlas.png
 FILE ${BASE}/LICENSE data/upstream-license.txt
 FILE ${BASE}/third_party/licenses/Phosphor.txt data/licenses/Phosphor.txt
 FILE ${BASE}/third_party/licenses/NanoSVG.txt data/licenses/NanoSVG.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/libdatachannel/LICENSE data/licenses/libdatachannel.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/libdatachannel/deps/libjuice/LICENSE data/licenses/libjuice.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/libdatachannel/deps/libsrtp/LICENSE data/licenses/libsrtp.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/libdatachannel/deps/usrsctp/LICENSE.md data/licenses/usrsctp.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/mbedtls/LICENSE data/licenses/mbedtls.txt)
