cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK environment variable.")
  endif()
endif()

project(pukey_vita C CXX)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "PUKEY GODDESS SHOT TRICK")
set(VITA_TITLEID  "PUKE00001")
set(VITA_VERSION  "01.10")
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -Wall -Wextra -Werror=implicit-function-declaration -fno-pic -fno-pie")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -Wall -fno-pic -fno-pie")
# mensagens de log (__FILE__) sem a pasta de quem compilou
add_compile_options("-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}/=")

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

file(GLOB CORE_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.c")
file(GLOB GFX_SRCS  "${CMAKE_CURRENT_SOURCE_DIR}/src/gfx/*.c")
file(GLOB GAME_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/game/*.c")
file(GLOB AUDIO_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/audio/*.c")
# Oodle (ooz, GPL-3): kraken_port.cpp e gerado por tools/ooz_port.py
file(GLOB OOZ_SRCS  "${CMAKE_CURRENT_SOURCE_DIR}/src/ooz/*.cpp")
set_source_files_properties(${OOZ_SRCS} PROPERTIES COMPILE_OPTIONS "-O3;-fno-exceptions;-fno-rtti")

add_executable(${PROJECT_NAME}
  src/main.c
  ${CORE_SRCS}
  ${GFX_SRCS}
  ${GAME_SRCS}
  ${AUDIO_SRCS}
  ${OOZ_SRCS}
)
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/ooz)
# folga entre o segmento de texto e o de dados para as tabelas que o vita-elf-create anexa ao texto; sem ela,
# quando o texto termina perto do limite de 64 KiB, o vita-elf-create crasha (0xc0000374, heap corrompido)
target_link_options(${PROJECT_NAME} PRIVATE -Wl,--defsym,__sce_headroom=0x8000)

target_link_libraries(${PROJECT_NAME}
  vitaGL
  vitashark
  SceShaccCgExt
  SceShaccCg_stub
  taihen_stub
  SceDisplay_stub
  SceGxm_stub
  SceSysmodule_stub
  SceCtrl_stub
  SceTouch_stub
  SceAudio_stub
  SceAvPlayer_stub
  SceVideodec_stub
  ScePower_stub
  SceCommonDialog_stub
  SceAppMgr_stub
  SceAppUtil_stub
  SceNpTrophy_stub
  SceRtc_stub
  SceKernelDmacMgr_stub
  mathneon
  stdc++
  m
  c
)

vita_create_self(eboot.bin ${PROJECT_NAME} UNSAFE)
# Icone, LiveArea e fundo da tela de abertura: entram no VPK so se o arquivo existir (tools/make_sce_sys.py gera todos a partir de
# uma imagem). Os tres da LiveArea so valem juntos.
# Vao por caminho RELATIVO a build/ em VITA_PACK_VPK_FLAGS: o "FILE" do vita_create_vpk separa os argumentos por espaco e, com espaco no
# nome da pasta do projeto, o vita-pack-vpk ignora os arquivos sem acusar erro.
set(LA livearea/contents)
set(VPK_FILES)
set(VPK_FLAGS "")
# trophy/... e trophy.bin: conquistas (tools/make_trophies.py)
foreach(f icon0.png pic0.png ${LA}/bg.png ${LA}/startup.png ${LA}/template.xml trophy/${VITA_TITLEID}_00/TROPHY.TRP trophy.bin)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/${f}")
    list(APPEND VPK_FILES "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/${f}")
    file(RELATIVE_PATH VPK_REL "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/${f}")
    if(f STREQUAL "trophy.bin")
      string(APPEND VPK_FLAGS " -a ${VPK_REL}=${f}")   # lido pelo jogo em app0:trophy.bin
    else()
      string(APPEND VPK_FLAGS " -a ${VPK_REL}=sce_sys/${f}")
    endif()
  else()
    message(STATUS "sce_sys/${f} nao existe: VPK sem ele")
  endif()
endforeach()
set(VITA_PACK_VPK_FLAGS "${VPK_FLAGS}" CACHE STRING "vita-pack-vpk flags" FORCE)
vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
)
if(VPK_FILES)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.vpk.out APPEND DEPENDS ${VPK_FILES})
endif()
