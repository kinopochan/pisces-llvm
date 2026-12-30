#!/bin/bash
# cc.sh OUT SOURCE.c/.s... [-- clang options] -- compile and link for Pisces: OUT.elf, OUT.bin (from address 0), OUT.mem (for sim/tb_run.sv and emu)
#   Pisces 用に組む。何も書かなければ、起動コードと C ライブラリ (runtime/build) だけ作る
set -e
D=$(cd "$(dirname "$0")" && pwd); L=${PISCES_LLVM:-$D/llvm-project}; B=$L/build/bin; R=$D/runtime; O=$R/build
CF=(--target=pisces-unknown-elf -nostdlibinc -isystem "$R/include" -ffunction-sections -fdata-sections -fno-math-errno -Xclang -fdenormal-fp-math=preserve-sign -O2)
if [ ! -f "$O/libc.a" ]; then
  mkdir -p "$O/o"; rt=$L/compiler-rt/lib/builtins                      # 命令のない計算 (__int128 の割り算など) は compiler-rt から
  { ls "$R"/*.c "$R"/setjmp.s; ls "$rt"/*.c | grep -Ev '/(atomic|clear_cache|emutls|enable_execute|eprintf|gcc_personality|trampoline|crt|cpu_model|os_version|fuchsia|apple|[^/]*[tx]f|[^/]*xc3|[^/]*tc3|bf|[^/]*bf|[^/]*hf2|[^/]*hf|cfi|gen_probe|int_util_os)[^/]*$'; } |
    xargs -P "$(nproc)" -I{} sh -c 'c=$1; shift; "$@" -ffreestanding -fno-builtin -w -c "{}" -o "$c/$(basename "{}").o"' sh "$O/o" "$B/clang" "${CF[@]}" "-I$rt"
  "$B/clang" "${CF[@]}" -c "$R/start.s" -o "$O/start.o"; "$B/llvm-ar" rcs "$O/libc.tmp" "$O"/o/*.o; mv "$O/libc.tmp" "$O/libc.a"
fi
[ $# = 0 ] && exit
OUT=$1; shift; S=(); while [ $# -gt 0 ] && [ "$1" != -- ]; do S+=("$1"); shift; done; [ "$1" = -- ] && shift
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
i=0; for s in "${S[@]}"; do i=$((i+1)); "$B/clang" "${CF[@]}" "$@" -c "$s" -o "$W/$i.o"; done
"$B/ld.lld" -T "$R/pisces.ld" --gc-sections "$O/start.o" "$W"/*.o "$O/libc.a" -o "$OUT.elf"
"$B/llvm-objcopy" -O binary "$OUT.elf" "$OUT.bin"
python3 -c 'import sys; b = open(sys.argv[1], "rb").read(); b += bytes(-len(b) % 4); open(sys.argv[2], "w").write("".join(f"{int.from_bytes(b[i:i+4], "little"):08x}\n" for i in range(0, len(b), 4)))' "$OUT.bin" "$OUT.mem"
