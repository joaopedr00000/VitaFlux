cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
 set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "Vita toolchain")
endif()
project(VitaFluxBackgroundProbe C)
set(CMAKE_C_STANDARD 11)
add_executable(VitaFluxPartyBridge_elf VitaFluxPartyBridge.c)
target_compile_definitions(VitaFluxPartyBridge_elf PRIVATE VF_BG_VERSION="01.00")
target_compile_options(VitaFluxPartyBridge_elf PRIVATE -O2 -Wall -fno-pic -fno-pie -ffunction-sections -fdata-sections)
target_link_options(VitaFluxPartyBridge_elf PRIVATE "-Wl,--defsym=__sce_headroom=0x4000" -Wl,-e,module_start -Wl,--undefined=module_stop -Wl,--gc-sections)
target_link_libraries(VitaFluxPartyBridge_elf PRIVATE SceLibKernel_stub SceKernelThreadMgr_stub SceKernelModulemgr_stub SceProcessmgr_stub SceIofilemgr_stub SceSysmem_stub SceAudio_stub SceAudioIn_stub taihen_stub gcc)
find_program(VF_ELF_CREATE vita-elf-create REQUIRED)
find_program(VF_MAKE_FSELF vita-make-fself REQUIRED)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/VitaFluxPartyBridge.suprx"
 COMMAND "${VF_ELF_CREATE}" -e "${CMAKE_CURRENT_SOURCE_DIR}/VitaFluxPartyBridge.yml" $<TARGET_FILE:VitaFluxPartyBridge_elf> "${CMAKE_CURRENT_BINARY_DIR}/VitaFluxPartyBridge.velf"
 COMMAND "${VF_MAKE_FSELF}" -c "${CMAKE_CURRENT_BINARY_DIR}/VitaFluxPartyBridge.velf" "${CMAKE_CURRENT_BINARY_DIR}/VitaFluxPartyBridge.suprx"
 DEPENDS VitaFluxPartyBridge_elf VitaFluxPartyBridge.yml VERBATIM)
add_custom_target(vf_bg_plugin ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/VitaFluxPartyBridge.suprx")
