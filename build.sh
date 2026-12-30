#!/bin/bash
# build.sh -- fetch LLVM (the exact upstream commit), add Pisces, and build clang, lld and the tools
#   LLVM の本家から決まった版を取ってきて、src/ を重ね、llvm.patch を当てて組む。もう一度走らせると、変わった所だけ組み直す
set -e
cd "$(dirname "$0")"; BASE=3b63f045b9a994e275d8fd186f2de96939c38378
if [ ! -f llvm-project/.pisces-base ]; then
  mkdir -p llvm-project; git -C llvm-project init -q
  git -C llvm-project fetch --depth 1 https://github.com/llvm/llvm-project.git $BASE
  git -C llvm-project checkout -q --detach FETCH_HEAD; echo $BASE > llvm-project/.pisces-base
fi
if ! cmp -s llvm.patch llvm-project/.pisces-patch; then                # 前に当てた分を戻してから、今の分を当てる
  [ -f llvm-project/.pisces-patch ] && git -C llvm-project apply -R .pisces-patch
  git -C llvm-project apply ../llvm.patch; cp llvm.patch llvm-project/.pisces-patch
fi
(cd src && find . -type f) | while read -r f; do cmp -s "src/$f" "llvm-project/$f" || { mkdir -p "llvm-project/$(dirname "$f")"; cp "src/$f" "llvm-project/$f"; }; done
[ -f llvm-project/build/build.ninja ] || cmake -G Ninja -S llvm-project/llvm -B llvm-project/build -DCMAKE_BUILD_TYPE=Release -DLLVM_ENABLE_PROJECTS="clang;lld" \
  -DLLVM_TARGETS_TO_BUILD= -DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD=Pisces -DLLVM_DEFAULT_TARGET_TRIPLE=pisces-unknown-elf -DLLVM_PARALLEL_LINK_JOBS=4 \
  -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF $(command -v ld.lld > /dev/null && echo -DLLVM_USE_LINKER=lld) "$@"
ninja -C llvm-project/build clang lld llc opt llvm-mc llvm-ar llvm-objcopy llvm-objdump llvm-readelf llvm-nm
rm -rf runtime/build; ./cc.sh > /dev/null
echo "OK: ./cc.sh hello examples/hello.c"
