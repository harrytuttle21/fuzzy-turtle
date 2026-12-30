#!/bin/sh
# Fuzzy VJing Player — fabrique un petit FFmpeg (lecture de videos seulement), range dans le dossier de compilation : rien n'est installe
# sur l'ordinateur, et l'appli le contient.   get_ffmpeg.sh DOSSIER      (lance par CMakeLists.txt, une seule fois, quelques minutes)
# FFmpeg est sous licence LGPL 2.1+ dans cette configuration. Licence de ce fichier : GPLv3.
set -e
version=8.0.1
sum=05ee0b03119b45c0bdb4df654b96802e909e0a752f72e4fe3794f487229e5a41
[ -n "$1" ] || { echo "get_ffmpeg.sh FOLDER"; exit 1; }
mkdir -p "$1"
out=$(cd "$1" && pwd)
[ -f "$out/ready-$version" ] && exit 0
cd "$out"
sha() { if command -v sha256sum > /dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
file=ffmpeg-$version.tar.xz
for url in "https://ffmpeg.org/releases/$file" "http://archive.ubuntu.com/ubuntu/pool/universe/f/ffmpeg/ffmpeg_$version.orig.tar.xz"; do
    [ -f "$file" ] && [ "$(sha "$file")" = "$sum" ] && break
    echo "FFmpeg $version: $url"
    curl -fsSL --retry 3 -o "$file" "$url" || true
done
[ -f "$file" ] && [ "$(sha "$file")" = "$sum" ] || { echo "ERROR: FFmpeg $version could not be downloaded (or the file is not the right one)"; exit 1; }
rm -rf "ffmpeg-$version"
tar xf "$file"
cd "ffmpeg-$version"
set -- --prefix="$out" --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network --disable-avdevice \
    --disable-avfilter --disable-swresample --disable-debug --enable-static --disable-shared --enable-pic --enable-pthreads --enable-zlib \
    --enable-protocol=file \
    --enable-demuxer=mov,matroska,avi,mpegts,mpegps,image2,gif,png_pipe,image_jpeg_pipe,image_png_pipe \
    --enable-decoder=h264,hevc,prores,mpeg4,mpeg2video,mpeg1video,mjpeg,hap,dxv,vp8,vp9,png,gif,qtrle,rawvideo,cfhd,dnxhd \
    --enable-parser=h264,hevc,mpeg4video,mpegvideo,mjpeg,vp8,vp9,png,gif,dnxhd
if [ "$(uname)" = Darwin ]; then
    set -- "$@" --enable-videotoolbox --enable-hwaccel=h264_videotoolbox,hevc_videotoolbox,prores_videotoolbox,vp9_videotoolbox --cc=clang
fi
case "$(uname -m)" in x86_64|i?86) command -v nasm > /dev/null || set -- "$@" --disable-x86asm ;; esac
./configure "$@" > "$out/configure.log" 2>&1 || { tail -20 "$out/configure.log"; exit 1; }
make -j"$(getconf _NPROCESSORS_ONLN)" > "$out/make.log" 2>&1 || { tail -30 "$out/make.log"; exit 1; }
make install >> "$out/make.log" 2>&1
cd "$out"
rm -rf "ffmpeg-$version" "$file"
touch "ready-$version"
echo "FFmpeg $version is ready"
