cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
 set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "Vita toolchain")
endif()
project(VitaFlux C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
set(CMAKE_C_STANDARD 11)
set(BASE "${CMAKE_SOURCE_DIR}/upstream")
add_executable(vitaflux src/main.c src/fluxer.c src/fluxer_model.c src/compat.c
 ${BASE}/src/net_common.c ${BASE}/src/tls/https_get.c ${BASE}/src/tls/ca_bundle.c ${BASE}/src/tls/vita_mbedtls_port.c
 ${BASE}/src/ui/ui.c ${BASE}/src/ui/theme.c ${BASE}/src/ui/inlinekbd.c ${BASE}/src/model/i18n.c)
target_include_directories(vitaflux PRIVATE src ${BASE}/src ${BASE}/third_party/mbedtls/include "$ENV{VITASDK}/arm-vita-eabi/include/freetype2")
target_compile_definitions(vitaflux PRIVATE APP_TITLEID="VFLX00001")
target_compile_options(vitaflux PRIVATE -O2 -Wall -fno-pic -fno-pie)
target_link_options(vitaflux PRIVATE "-Wl,--defsym=__sce_headroom=0x4000")
target_link_libraries(vitaflux PRIVATE jansson ${BASE}/third_party/mbedtls/lib/libmbedtls.a ${BASE}/third_party/mbedtls/lib/libmbedx509.a ${BASE}/third_party/mbedtls/lib/libmbedcrypto.a vita2d freetype png jpeg z pthread bz2 SceNet_stub SceNetCtl_stub SceLibKernel_stub SceKernelThreadMgr_stub SceKernelModulemgr_stub SceSysmodule_stub SceProcessmgr_stub SceIofilemgr_stub SceRtc_stub SceCommonDialog_stub SceIme_stub SceDisplay_stub SceGxm_stub SceCtrl_stub ScePgf_stub ScePvf_stub SceAppMgr_stub SceAppUtil_stub SceSysmem_stub m)
vita_create_self(eboot.bin vitaflux)
vita_create_vpk(VitaFlux.vpk VFLX00001 eboot.bin VERSION "01.01" NAME "VitaFlux"
 FILE sce_sys/icon0.png sce_sys/icon0.png
 FILE ${BASE}/assets/cacert.pem data/cacert.pem
 FILE ${BASE}/assets/fonts/Inter-Regular.ttf data/fonts/Inter-Regular.ttf
 FILE ${BASE}/assets/fonts/Inter-SemiBold.ttf data/fonts/Inter-SemiBold.ttf
 FILE ${BASE}/assets/emoji_atlas.png data/emoji_atlas.png
 FILE ${BASE}/LICENSE data/upstream-license.txt)
