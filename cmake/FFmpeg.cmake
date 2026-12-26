include(ExternalProject)
include(GNUInstallDirs)
find_program(GNU_MAKE NAMES gmake make REQUIRED)

set(JULY_FFMPEG_ARCHIVE "https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz" CACHE STRING "FFmpeg source archive or local path")
set(ffroot "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg")
set(fflibs)
foreach(lib avformat avcodec swresample avutil)
    list(APPEND fflibs "${ffroot}/lib/lib${lib}-july.so")
endforeach()
ExternalProject_Add(
    july_ffmpeg
    URL "${JULY_FFMPEG_ARCHIVE}"
    URL_HASH SHA256=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
    PREFIX "${ffroot}"
    CONFIGURE_COMMAND
        sh <SOURCE_DIR>/configure --prefix=<INSTALL_DIR> --cc=${CMAKE_C_COMPILER}
        --build-suffix=-july --enable-shared --disable-static --enable-small
        --disable-autodetect --disable-programs --disable-doc --disable-debug
        --disable-network --disable-avdevice --disable-avfilter --disable-swscale
        --disable-x86asm --disable-everything --enable-demuxer=mov --enable-decoder=aac
    BUILD_COMMAND ${GNU_MAKE} -j4
    INSTALL_COMMAND ${GNU_MAKE} install-libs install-headers
    INSTALL_BYPRODUCTS ${fflibs}
)
install(DIRECTORY "${ffroot}/lib/" DESTINATION "${CMAKE_INSTALL_LIBDIR}/july" FILES_MATCHING PATTERN "*.so.*" PATTERN "pkgconfig" EXCLUDE)
install(FILES "${ffroot}/src/july_ffmpeg/COPYING.LGPLv2.1" "${CMAKE_CURRENT_LIST_FILE}" "${CMAKE_SOURCE_DIR}/docs/ffmpeg.md"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/july/ffmpeg")
