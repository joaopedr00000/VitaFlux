cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
 set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "Vita toolchain")
endif()
project(VitaFluxer C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
set(CMAKE_C_STANDARD 11)
set(VF_APP_VERSION "01.41")
set(VF_TITLEID "VFLX00141")
set(VF_BG_TITLEID "VFLX00142")
set(VF_PACKAGE_NAME "VitaFluxer BG Test")
include(cmake/instance-build.cmake OPTIONAL)
# The experimental background identity is reserved for the official client only.
if(NOT VF_TITLEID STREQUAL "VFLX00141")
 message(FATAL_ERROR "Integrated background voice requires the isolated diagnostic title identity")
endif()
file(WRITE "${CMAKE_BINARY_DIR}/vpk-client-identity.txt" "${VF_TITLEID}\n${VF_APP_VERSION}\n")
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
add_executable(vitaflux src/main.c src/update/updater.c ${BASE}/third_party/qrcodegen.c src/fluxer.c src/fluxer_model.c src/persistent_cache.c src/compat.c src/port.c src/port_pending.c src/native_voice.c src/native_video.c src/flux_expressions.c src/visual_meta.c src/vita_rtc_compat.c src/rtc_runtime.cpp ${BASE}/src/ui/photo.c ${BASE}/src/ui/camera.c ${BASE}/src/tls/ws_client.c ${BASE}/src/util/b64.c src/mic_test.c ${BASE}/src/media/sounds.c ${BASE}/src/media/record.c ${BASE}/src/ui/imagecache.c ${BASE}/third_party/stb_impl.c ${BASE}/src/media/audio_player.c src/media/video_player_port.c src/media/mp4.c ${BASE}/src/auth/tokenstore.c ${BASE}/src/auth/privatefile.c ${BASE}/src/storage.c
 ${BASE}/src/ui/browser.c ${BASE}/src/model/store.c ${BASE}/src/model/settings.c src/phosphor_cache.c ${BASE}/src/ui/ime.c ${BASE}/src/util/clipboard.c
 ${BASE}/src/net_common.c src/https_get.c ${BASE}/src/tls/ca_bundle.c ${BASE}/src/tls/vita_mbedtls_port.c
 ${BASE}/src/ui/ui.c ${BASE}/src/ui/theme.c ${BASE}/src/ui/inlinekbd.c ${BASE}/src/model/i18n.c)
if(NOT EXISTS "${CMAKE_SOURCE_DIR}/assets/icons/phosphor.bin" OR NOT EXISTS "${BASE}/src/ui/phosphor_data.h")
  message(FATAL_ERROR "Run scripts/prepare-icons.py after fetching Phosphor Core 2.1.1")
endif()
target_include_directories(vitaflux PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${BASE}/third_party src ${CMAKE_SOURCE_DIR}/deps/minih264 ${BASE}/src "$ENV{VITASDK}/arm-vita-eabi/include/freetype2")
target_compile_definitions(vitaflux PRIVATE APP_TITLEID="${VF_TITLEID}" VOICE_JOIN_ENABLE=1 VD_HAVE_AEC=1 VF_APP_VERSION="${VF_APP_VERSION}" VF_BUILD_ID="${VF_BUILD_ID}")
target_compile_options(vitaflux PRIVATE -O2 -Wall -fno-pic -fno-pie -mfpu=neon)
target_link_options(vitaflux PRIVATE "-Wl,--defsym=__sce_headroom=0x4000" "-Wl,--wrap=pthread_create" "-Wl,-u,pthread_cancel" "-Wl,-u,pthread_once")
set_target_properties(vitaflux PROPERTIES LINKER_LANGUAGE CXX)
target_link_libraries(vitaflux PRIVATE -Wl,--start-group jansson datachannel-static usrsctp juice-static srtp2 mbedtls mbedx509 mbedcrypto vita2d freetype png jpeg webpdemux webp opus speexdsp vpx z bz2 SceNet_stub SceNetCtl_stub SceLibKernel_stub SceKernelThreadMgr_stub SceKernelModulemgr_stub SceSysmodule_stub SceProcessmgr_stub SceIofilemgr_stub SceRtc_stub SceCommonDialog_stub SceIme_stub SceDisplay_stub SceGxm_stub SceCtrl_stub ScePgf_stub ScePvf_stub SceAppMgr_stub SceAppUtil_stub SceSysmem_stub SceTouch_stub SceClipboard_stub SceKernelDmacMgr_stub SceVideodec_stub SceCodecEngine_stub SceAudiodec_stub SceAudio_stub SceAudioIn_stub SceCamera_stub ScePower_stub m -Wl,--whole-archive pthread -Wl,--no-whole-archive -Wl,--end-group)
# VitaSDK's vita_create_vpk is a macro: its flags and resource list persist
# in the caller's scope. Give each package a clean function scope to avoid
# duplicate files and accumulated TITLE_ID / APP_VER arguments.
function(vf_create_vpk target titleid eboot)
 set(resources "")
 set(VITA_PACK_VPK_FLAGS "")
 set(VITA_MKSFOEX_FLAGS "")
 vita_create_vpk(${target} ${titleid} ${eboot} ${ARGN})
endfunction()
target_link_libraries(vitaflux PRIVATE SceBgAppUtil_stub)
# Integrated experimental utility: separate process, same normal client.
add_executable(vf_bg_service src/background_service.c src/background_stubs.c src/native_voice.c src/compat.c src/fluxer.c src/fluxer_model.c src/https_get.c src/rtc_runtime.cpp src/vita_rtc_compat.c ${BASE}/src/auth/tokenstore.c ${BASE}/src/model/settings.c ${BASE}/src/net_common.c ${BASE}/src/tls/ws_client.c ${BASE}/src/tls/ca_bundle.c ${BASE}/src/tls/vita_mbedtls_port.c ${BASE}/src/util/b64.c)
target_include_directories(vf_bg_service PRIVATE src ${BASE}/src ${BASE}/third_party)
target_compile_definitions(vf_bg_service PRIVATE VF_BG_SERVICE=1 APP_TITLEID="${VF_TITLEID}" VF_APP_VERSION="${VF_APP_VERSION}" VF_BUILD_ID="${VF_BUILD_ID}" VD_HAVE_AEC=1)
target_compile_options(vf_bg_service PRIVATE -O2 -Wall -fno-pic -fno-pie -mfpu=neon -ffunction-sections -fdata-sections)
target_link_options(vf_bg_service PRIVATE "-Wl,--gc-sections" "-Wl,--defsym=__sce_headroom=0x4000" "-Wl,--wrap=pthread_create" "-Wl,-u,pthread_cancel" "-Wl,-u,pthread_once")
target_link_libraries(vf_bg_service PRIVATE -Wl,--start-group jansson datachannel-static usrsctp juice-static srtp2 mbedtls mbedx509 mbedcrypto opus speexdsp z SceNet_stub SceNetCtl_stub SceLibKernel_stub SceKernelThreadMgr_stub SceKernelModulemgr_stub SceSysmodule_stub SceProcessmgr_stub SceIofilemgr_stub SceRtc_stub SceAppMgr_stub SceSysmem_stub SceAudio_stub SceAudioIn_stub ScePower_stub m -Wl,--whole-archive pthread -Wl,--no-whole-archive -Wl,--end-group)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_service.bin"
 COMMAND ${VITA_ELF_CREATE} $<TARGET_FILE:vf_bg_service> "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_service.velf"
 COMMAND ${VITA_MAKE_FSELF} -c -m 16384 -at 3 "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_service.velf" "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_service.bin"
 DEPENDS vf_bg_service VERBATIM)
add_custom_target(vf_bg_self ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_service.bin")
# Optional SceShell watchdog, delivered separately; never install taiHEN automatically.
add_executable(vf_bg_keeper plugins/background_voice/main.c)
target_include_directories(vf_bg_keeper PRIVATE src)
target_compile_options(vf_bg_keeper PRIVATE -Wall -Wextra -O2 -std=gnu11)
target_link_options(vf_bg_keeper PRIVATE -nostdlib -Wl,-q -Wl,--defsym=__sce_headroom=0x1000)
target_link_libraries(vf_bg_keeper PRIVATE taihen_stub SceLibKernel_stub SceKernelModulemgr_stub SceKernelThreadMgr_stub SceIofilemgr_stub SceAppMgr_stub gcc)
function(vf_create_keeper_self)
 set(VITA_ELF_CREATE_FLAGS "")
 set(VITA_MAKE_FSELF_FLAGS "")
 vita_create_self(VitaFluxerBackgroundVoice.suprx vf_bg_keeper CONFIG "${CMAKE_SOURCE_DIR}/plugins/background_voice/exports.yml")
endfunction()
vf_create_keeper_self()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_param2.sfo"
 COMMAND ${VITA_MKSFOEX} -s APP_VER=${VF_APP_VERSION} -d ATTRIBUTE=528384 -d ATTRIBUTE2=0 -d PARENTAL_LEVEL=1 -d REGION_DENY=0 -d SAVEDATA_MAX_SIZE=1048576 -s VERSION=01.00 -s CONTENT_ID=HB0000-${VF_BG_TITLEID}_00-VITAFLUXERVOICE0 -s CATEGORY=gdd -s INSTALL_DIR_ADDCONT=${VF_TITLEID} -s INSTALL_DIR_SAVEDATA=${VF_TITLEID} -s TITLE_ID=${VF_BG_TITLEID} -s STITLE=VitaFluxer -s TITLE=VitaFluxer-Voice VitaFluxer-Voice "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_param2.sfo" VERBATIM)
add_custom_target(vf_bg_sfo ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_param2.sfo")
function(vf_create_integrated_vpk target titleid eboot)
 set(resources "")
 set(VITA_PACK_VPK_FLAGS "")
 set(VITA_MKSFOEX_FLAGS "-d ATTRIBUTE=16814080 -d ATTRIBUTE_MINOR=17 -d ATTRIBUTE2=0 -d PARENTAL_LEVEL=1 -d REGION_DENY=0 -d SAVEDATA_MAX_SIZE=1048576 -s PSP2_DISP_VER=03.600 -d PSP2_SYSTEM_VER=56623104 -s CONTENT_ID=HB0000-${titleid}_00-VITAFLUXERVOICE0 -s CATEGORY=gdc -s PUBTOOLINFO=has_bg=1")
 vita_create_vpk(${target} ${titleid} ${eboot} ${ARGN})
endfunction()
vita_create_self(eboot.bin vitaflux UNSAFE)
vf_create_integrated_vpk(VitaFluxer.vpk ${VF_TITLEID} eboot.bin VERSION "${VF_APP_VERSION}" NAME "${VF_PACKAGE_NAME}"
 FILE "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_service.bin" eboot2.bin
 FILE "${CMAKE_CURRENT_BINARY_DIR}/vf_bg_param2.sfo" sce_sys/param2.sfo
 FILE sce_sys/icon0.png sce_sys/icon0.png
 FILE sce_sys/pic0.png sce_sys/pic0.png
 FILE sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
 FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
 FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
 FILE sce_sys/livearea/contents/bg137.png sce_sys/livearea/contents/bg137.png
 FILE sce_sys/livearea/contents/startup137.png sce_sys/livearea/contents/startup137.png
 FILE sce_sys/pic0.png data/brand/splash.png
 FILE sce_sys/icon0.png data/brand/home.png
 FILE assets/generated/loading.png data/brand/loading.png
 FILE assets/avatars/rounded/0.png data/avatars/0.png
 FILE assets/avatars/rounded/1.png data/avatars/1.png
 FILE assets/avatars/rounded/2.png data/avatars/2.png
 FILE assets/avatars/rounded/3.png data/avatars/3.png
 FILE assets/avatars/rounded/4.png data/avatars/4.png
 FILE assets/avatars/rounded/5.png data/avatars/5.png
 FILE ${BASE}/assets/cacert.pem data/cacert.pem
 FILE assets/icons/phosphor.bin data/icons/phosphor.bin
 FILE assets/icons/LICENSE data/licenses/Phosphor-Core.txt
 FILE assets/icons/manifest.json data/icons/manifest.json
 FILE assets/icons/Fluxer-LICENSE data/licenses/Fluxer-Icons.txt
 FILE assets/generated/sounds/mute.pcm data/sounds/mute.pcm
 FILE assets/generated/sounds/unmute.pcm data/sounds/unmute.pcm
 FILE assets/generated/sounds/message.pcm data/sounds/message.pcm
 FILE assets/generated/sounds/join.pcm data/sounds/join.pcm
 FILE assets/generated/sounds/leave.pcm data/sounds/leave.pcm
 FILE assets/generated/sounds/deaf.pcm data/sounds/deaf.pcm
 FILE assets/generated/sounds/undeaf.pcm data/sounds/undeaf.pcm
 FILE assets/generated/sounds/disconnect.pcm data/sounds/disconnect.pcm
 FILE assets/generated/sounds/camera-on.pcm data/sounds/camera-on.pcm
 FILE assets/generated/sounds/camera-off.pcm data/sounds/camera-off.pcm
 FILE assets/generated/sounds/ring.pcm data/sounds/ring.pcm
 FILE assets/generated/sounds/ringback.pcm data/sounds/ringback.pcm
 FILE assets/fluxer-sounds/NOTICE.md data/licenses/Fluxer-Sounds-NOTICE.md
 FILE assets/fluxer-sounds/LICENSE-AGPL.txt data/licenses/Fluxer-Sounds-AGPL.txt
 FILE assets/fluxer-sounds/LICENSE-Artwork.txt data/licenses/Fluxer-Sounds-Artwork.txt
 FILE assets/fluxer-sounds/manifest.json data/licenses/Fluxer-Sounds-manifest.json
 FILE ${BASE}/assets/fonts/Inter-Regular.ttf data/fonts/Inter-Regular.ttf
 FILE ${BASE}/assets/fonts/Inter-SemiBold.ttf data/fonts/Inter-SemiBold.ttf
 FILE ${BASE}/assets/emoji_atlas.png data/emoji_atlas.png
 FILE ${BASE}/LICENSE data/upstream-license.txt
 FILE assets/CREDITS.txt data/CREDITS.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/minih264/LICENSE data/licenses/minih264.txt
 FILE assets/licenses/SpeexDSP.txt data/licenses/SpeexDSP.txt
 FILE assets/licenses/VitaIPTV.txt data/licenses/VitaIPTV.txt
 FILE assets/licenses/libvpx-LICENSE.txt data/licenses/libvpx-LICENSE.txt
 FILE assets/licenses/libvpx-PATENTS.txt data/licenses/libvpx-PATENTS.txt
 FILE ${BASE}/third_party/licenses/Phosphor.txt data/licenses/Phosphor.txt
 FILE ${BASE}/third_party/licenses/NanoSVG.txt data/licenses/NanoSVG.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/libdatachannel/LICENSE data/licenses/libdatachannel.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/libdatachannel/deps/libjuice/LICENSE data/licenses/libjuice.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/libdatachannel/deps/libsrtp/LICENSE data/licenses/libsrtp.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/libdatachannel/deps/usrsctp/LICENSE.md data/licenses/usrsctp.txt
 FILE ${CMAKE_SOURCE_DIR}/deps/mbedtls/LICENSE data/licenses/mbedtls.txt)

if(TARGET VitaFluxer.vpk-vpk)
 add_dependencies(VitaFluxer.vpk-vpk vf_bg_self vf_bg_sfo eboot.bin-self)
else()
 add_dependencies(VitaFluxer.vpk vf_bg_self vf_bg_sfo eboot.bin-self)
endif()
# Offline publisher public key, DER SubjectPublicKeyInfo hex (never a private key).
if(FALSE) # Never allow signed public beta updates in an isolated diagnostic package.
 if(NOT "$ENV{VF_UPDATE_PUBKEY_HEX}" MATCHES "^[0-9a-fA-F]+$")
  message(FATAL_ERROR "Invalid update public key hex")
 endif()
 target_compile_definitions(vitaflux PRIVATE VF_UPDATE_PUBKEY_HEX="$ENV{VF_UPDATE_PUBKEY_HEX}")
endif()


# Standalone, offline VP9 benchmark. Separate TITLEID, no login or updater.
set(VP9_LAB_ASSETS "${CMAKE_SOURCE_DIR}/assets/generated/vp9-lab")
if(EXISTS "${VP9_LAB_ASSETS}/motion360.ivf" AND EXISTS "${VP9_LAB_ASSETS}/detail360.ivf" AND EXISTS "${VP9_LAB_ASSETS}/fallback240.ivf")
 add_executable(vp9_lab src/vp9_lab.c)
 target_include_directories(vp9_lab PRIVATE src)
 target_compile_definitions(vp9_lab PRIVATE VF_LAB_VITA=1 VF_BUILD_ID="${VF_BUILD_ID}")
 target_compile_options(vp9_lab PRIVATE -O2 -Wall -fno-pic -fno-pie -mfpu=neon)
 target_link_options(vp9_lab PRIVATE "-Wl,--defsym=__sce_headroom=0x4000")
 target_link_libraries(vp9_lab PRIVATE -Wl,--start-group vpx vita2d freetype png jpeg z m SceLibKernel_stub SceKernelThreadMgr_stub SceSysmem_stub SceIofilemgr_stub SceDisplay_stub SceCtrl_stub SceGxm_stub ScePgf_stub ScePvf_stub SceRtc_stub SceProcessmgr_stub ScePower_stub SceSysmodule_stub SceAppMgr_stub SceCommonDialog_stub -Wl,--whole-archive pthread -Wl,--no-whole-archive -Wl,--end-group)
 vita_create_self(vp9_lab_eboot.bin vp9_lab)
 vf_create_vpk(VitaFluxer-VP9-Lab.vpk VFLABVP03 vp9_lab_eboot.bin VERSION "00.03" NAME "VitaFluxer VP9 Lab 0.3"
  FILE ${VP9_LAB_ASSETS}/motion360.ivf data/lab/motion360.ivf
  FILE ${VP9_LAB_ASSETS}/detail360.ivf data/lab/detail360.ivf
  FILE ${VP9_LAB_ASSETS}/fallback240.ivf data/lab/fallback240.ivf
  FILE ${VP9_LAB_ASSETS}/SHA256SUMS data/lab/SHA256SUMS
  FILE assets/licenses/libvpx-LICENSE.txt data/licenses/libvpx-LICENSE.txt
  FILE assets/licenses/libvpx-PATENTS.txt data/licenses/libvpx-PATENTS.txt)
endif()

# Independent AVC + VPx latency laboratory. No client state or network dependencies.
set(VIDEO_LAB_ASSETS "${CMAKE_SOURCE_DIR}/assets/generated/video-lab")
if(EXISTS "${VIDEO_LAB_ASSETS}/SHA256SUMS")
 add_executable(video_lab src/video_lab.c)
 target_include_directories(video_lab PRIVATE src)
 target_compile_definitions(video_lab PRIVATE VF_BUILD_ID="${VF_BUILD_ID}")
 target_compile_options(video_lab PRIVATE -O2 -Wall -fno-pic -fno-pie -mfpu=neon)
 target_link_options(video_lab PRIVATE "-Wl,--defsym=__sce_headroom=0x4000")
 target_link_libraries(video_lab PRIVATE -Wl,--start-group vpx vita2d freetype png jpeg z m SceLibKernel_stub SceKernelThreadMgr_stub SceSysmem_stub SceIofilemgr_stub SceDisplay_stub SceCtrl_stub SceGxm_stub ScePgf_stub ScePvf_stub SceRtc_stub SceProcessmgr_stub ScePower_stub SceSysmodule_stub SceAppMgr_stub SceCommonDialog_stub SceVideodec_stub SceCodecEngine_stub -Wl,--whole-archive pthread -Wl,--no-whole-archive -Wl,--end-group)
 vita_create_self(video_lab_eboot.bin video_lab)
 file(GLOB clips "${VIDEO_LAB_ASSETS}/*.vfl")
 set(lab_resources "")
 foreach(clip IN LISTS clips)
  get_filename_component(name "${clip}" NAME)
  list(APPEND lab_resources FILE "${clip}" "data/video-lab/${name}")
 endforeach()
 vf_create_vpk(VitaFluxer-Video-Lab.vpk VFVIDLAB1 video_lab_eboot.bin VERSION "01.01" NAME "VitaFluxer Video Lab"
  ${lab_resources}
  FILE ${VIDEO_LAB_ASSETS}/SHA256SUMS data/video-lab/SHA256SUMS
  FILE assets/licenses/VitaIPTV.txt data/licenses/VitaIPTV.txt
  FILE assets/licenses/libvpx-LICENSE.txt data/licenses/libvpx-LICENSE.txt
  FILE assets/licenses/libvpx-PATENTS.txt data/licenses/libvpx-PATENTS.txt)
endif()

# Background voice remains in the separate experimental branch; not in beta 1.
