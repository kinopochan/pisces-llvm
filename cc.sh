#!/bin/bash
# cc.sh OUT SOURCE.c/.s... [-- clang options] -- compile and link for Pisces: OUT.elf, OUT.bin (from address 0), OUT.mem (for sim/tb_run.sv and emu)
#   Pisces 用に組む。何も書かなければ、起動コードと C ライブラリ (runtime/build) だけ作る。runtime/ を直したら runtime/build/libc.a を消す
set -e
D=$(cd "$(dirname "$0")" && pwd); L=${PISCES_LLVM:-$D/llvm-project}; R=$D/runtime; O=$R/build
B=$L/build/bin; [ -z "$PISCES_LLVM" ] && [ -x "$D/bin/clang" ] && B=$D/bin     # 組み済みの配布物なら bin/ に入っている
T=--target=pisces-unknown-elf
CF=($T -nostdlibinc -isystem "$R/include" -ffunction-sections -fdata-sections -fno-math-errno -Xclang -fdenormal-fp-math=preserve-sign -O2)
export TMPDIR=${TMPDIR:-/tmp}; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
lib() { # NAME SOURCES -- compile the files listed on stdin into runtime/build/NAME
  mkdir -p "$W/$1" "$O"
  xargs -P "$(nproc)" -I{} sh -c 'o=$1; shift; "$@" -ffreestanding -fno-builtin -w -c "{}" -o "$o/$(basename "{}").o"' sh "$W/$1" "$B/clang" "${CF[@]}" "${@:2}"
  "$B/llvm-ar" rcs "$W/$1.a" "$W/$1"/*.o; mv "$W/$1.a" "$O/$1"; }
if [ ! -f "$O/librt.a" ]; then rt=$L/compiler-rt/lib/builtins          # 命令のない計算 (__int128 の割り算など) は compiler-rt から
  ls "$rt"/*.c | grep -Ev '/(atomic|clear_cache|emutls|enable_execute|eprintf|gcc_personality|trampoline|crt|cpu_model|os_version|fuchsia|apple|[^/]*[tx]f|[^/]*xc3|[^/]*tc3|bf|[^/]*bf|[^/]*hf2|[^/]*hf|cfi|gen_probe|int_util_os)[^/]*$' | lib librt.a "-I$rt"
fi
if [ ! -f "$O/libc.a" ]; then
  "$B/clang" $T -c "$R/start.s" -o "$W/start.o"; "$B/clang" $T -c "$R/setjmp.s" -o "$W/setjmp.o"
  ls "$R"/*.c | lib libc.a; "$B/llvm-ar" rs "$O/libc.a" "$W/setjmp.o"; mv "$W/start.o" "$O/start.o"
fi
[ $# = 0 ] && exit
OUT=$1; shift; S=(); while [ $# -gt 0 ] && [ "$1" != -- ]; do S+=("$1"); shift; done; [ "$1" = -- ] && shift
i=0; for s in "${S[@]}"; do i=$((i+1)); case $s in *.s) "$B/clang" $T -c "$s" -o "$W/$i.o";; *) "$B/clang" "${CF[@]}" "$@" -c "$s" -o "$W/$i.o";; esac; done
"$B/ld.lld" -T "$R/pisces.ld" --gc-sections "$O/start.o" "$W"/[0-9]*.o "$O/libc.a" "$O/librt.a" -o "$OUT.elf"
"$B/llvm-objcopy" -O binary "$OUT.elf" "$OUT.bin"
python3 -c 'import sys; b = open(sys.argv[1], "rb").read(); b += bytes(-len(b) % 4); open(sys.argv[2], "w").write("".join("%08x\n" % int.from_bytes(b[i:i+4], "little") for i in range(0, len(b), 4)))' "$OUT.bin" "$OUT.mem"
