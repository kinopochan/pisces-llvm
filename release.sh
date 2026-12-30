#!/bin/bash
# release.sh VERSION -- make dist/pisces-llvm-VERSION-linux-x86_64.tar.xz: the compiler, already built, with the C library, cc.sh and the sample
#   配布物を作る。build.sh を一度走らせてから。余計な部品に頼らないように、別の場所 (llvm-project/build-release) で組み直す
set -e
cd "$(dirname "$0")"; V=${1:?version}; N=pisces-llvm-$V-linux-x86_64; P=llvm-project; B=$P/build-release; D=dist/$N
[ -f $B/build.ninja ] || cmake -G Ninja -S $P/llvm -B $B -DCMAKE_BUILD_TYPE=Release -DLLVM_ENABLE_PROJECTS="clang;lld" \
  -DLLVM_TARGETS_TO_BUILD= -DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD=Pisces -DLLVM_DEFAULT_TARGET_TRIPLE=pisces-unknown-elf -DLLVM_PARALLEL_LINK_JOBS=4 \
  -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF $(command -v ld.lld > /dev/null && echo -DLLVM_USE_LINKER=lld) \
  -DLLVM_ENABLE_LIBXML2=OFF -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_STATIC_LINK_CXX_STDLIB=ON -DCMAKE_EXE_LINKER_FLAGS=-static-libgcc \
  -DLLVM_VERSION_SUFFIX= -DLLVM_APPEND_VC_REV=OFF -DCLANG_VENDOR="Pisces $V"
ninja -C $B clang clang-resource-headers lld llvm-mc llvm-ar llvm-objcopy llvm-objdump llvm-readelf llvm-nm
rm -rf "$D"; mkdir -p "$D/bin" "$D/lib/clang"
for x in clang lld llvm-mc llvm-ar llvm-objcopy llvm-objdump llvm-readobj llvm-nm; do cp -L $B/bin/$x "$D/bin/$x"; strip "$D/bin/$x"; done
ln -s lld "$D/bin/ld.lld"; ln -s llvm-readobj "$D/bin/llvm-readelf"
cp -r $B/lib/clang/* "$D/lib/clang/"
cp -r README.md LICENSE LICENSE-0BSD cc.sh examples runtime "$D/"; rm -rf "$D/runtime/build"
rm -rf runtime/build; ./cc.sh; cp -r runtime/build "$D/runtime/build"
echo "$V, LLVM $(cat $P/.pisces-base), $(git rev-parse --short HEAD 2> /dev/null)" > "$D/VERSION"
tar -C dist --sort=name --owner=0 --group=0 --numeric-owner -I 'xz -T0 -9' -cf "dist/$N.tar.xz" "$N"
(cd dist; sha256sum "$N.tar.xz" > "$N.tar.xz.sha256"; ls -l "$N.tar.xz")
