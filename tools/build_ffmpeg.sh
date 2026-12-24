#!/bin/bash
# Small static ffmpeg.exe for tools/make_package.py: only what tools/convert_videos.py uses (MP4 H.264/AAC in, scale, x264 + AAC in MP4 out).
# Run in the MSYS2 UCRT64 terminal (gcc, nasm, make): bash tools/build_ffmpeg.sh <folder with the two archives> <work folder without spaces>
# The archives are the complete, unmodified sources: publish them together with the package (GPL 3, section 6).
set -e
FF=ffmpeg-9.1.tar.xz            # https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz
FF_SHA=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
X4=x264-b35605a.tar.bz2         # https://code.videolan.org/videolan/x264/-/archive/b35605a/x264-b35605a.tar.bz2
X4_SHA=f1649f2457c38ea3bffec6dfce0c5ee6c742411e872e33aa22222db659f3f648
export PATH=/ucrt64/bin:/usr/bin:$PATH   # the rest: windres needs cmd.exe
SRC=$(cd "$1" && pwd); mkdir -p "$2"; W=$(cd "$2" && pwd); J=${JOBS:-4}
mkdir -p "$W/tmp"; export TMP="$W/tmp" TEMP="$W/tmp" TMPDIR="$W/tmp"
echo "$FF_SHA  $SRC/$FF" | sha256sum -c -
echo "$X4_SHA  $SRC/$X4" | sha256sum -c -
rm -rf "$W/x264" "$W/ffmpeg" "$W/pre"; mkdir "$W/x264" "$W/ffmpeg"
tar -xf "$SRC/$X4" -C "$W/x264" --strip-components=1
tar -xf "$SRC/$FF" -C "$W/ffmpeg" --strip-components=1
cd "$W/x264"
./configure --prefix="$W/pre" --enable-static --disable-cli --disable-opencl --disable-avs --disable-swscale --disable-lavf --disable-ffms --disable-gpac --disable-lsmash
make -j"$J" && make install
cd "$W/ffmpeg"
export PKG_CONFIG_PATH="$W/pre/lib/pkgconfig"
./configure --prefix="$W/pre" --enable-gpl --enable-version3 --disable-everything --disable-autodetect --disable-doc --disable-debug --disable-network \
  --disable-ffplay --disable-ffprobe --disable-avdevice --enable-static --disable-shared --pkg-config=pkgconf --pkg-config-flags=--static \
  --enable-libx264 --enable-protocol=file --enable-demuxer=mov --enable-muxer=mp4 --enable-decoder=h264,aac --enable-encoder=libx264,aac \
  --enable-parser=h264,aac --enable-bsf=h264_mp4toannexb,aac_adtstoasc,extract_extradata --enable-filter=scale,format,aformat,aresample,null,anull \
  --extra-ldflags=-static
make -j"$J" ffmpeg.exe
strip ffmpeg.exe -o "$W/ffmpeg.exe"
cp LICENSE.md COPYING.GPLv2 COPYING.GPLv3 COPYING.LGPLv2.1 COPYING.LGPLv3 "$W/"
cp "$W/x264/COPYING" "$W/x264-COPYING"
"$W/ffmpeg.exe" -hide_banner -version
ls -la "$W/ffmpeg.exe"
