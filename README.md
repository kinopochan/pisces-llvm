# pisces-llvm

A C compiler for [Pisces](https://github.com/kinopochan/pisces), a 64-bit hobby CPU with its own instruction set:
an LLVM backend, plus the changes to clang and lld that go with it.

自作 CPU [Pisces](https://github.com/kinopochan/pisces) の C コンパイラです。LLVM のバックエンドと、clang、lld に手を入れた分が入っています。([日本語の説明](#日本語))

This repository holds only what we added. `build.sh` fetches the exact upstream LLVM commit and puts it together.

| | |
|---|---|
| `src/` | New files, laid out as in the LLVM tree. The backend is `src/llvm/lib/Target/Pisces/` |
| `llvm.patch` | Changes to existing LLVM files |
| `runtime/` | Startup code and a small C library, enough to run programs on the emulator and the RTL test bench |
| `test/` | Random test programs, checked against the answers of your PC |
| `cc.sh` | Compiles and links one program |
| `release.sh` | Makes the archive for Releases |

Base: LLVM 23 development, commit `3b63f045b9a994e275d8fd186f2de96939c38378` (2026-06-12).

## Get the built compiler

For x86-64 Linux with glibc 2.38 or later (Ubuntu 24.04 and WSL2 with it are fine), take the archive from
[Releases](https://github.com/kinopochan/pisces-llvm/releases). It needs only Python 3. Nothing is installed; delete the directory to remove it.

    tar xf pisces-llvm-*-linux-x86_64.tar.xz
    cd pisces-llvm-*-linux-x86_64
    ./cc.sh hello examples/hello.c

`hello.mem` runs on the emulator of [pisces](https://github.com/kinopochan/pisces): `emu/build.sh`, then `emu/emu hello.mem`.

## Build and try

You need git, CMake, Ninja, Python 3 and a C++ compiler. Tested on x86-64 Linux with clang and lld as the host tools.
The build takes about 4GB of disk space, and about 25 minutes on our 44-thread machine.

    git clone https://github.com/kinopochan/pisces
    git clone https://github.com/kinopochan/pisces-llvm
    cd pisces-llvm
    ./build.sh
    ./cc.sh hello examples/hello.c
    ../pisces/emu/build.sh
    ../pisces/emu/emu hello.mem

`hello.mem` also runs on the RTL. In `../pisces`, `sim/run.sh prog ../pisces-llvm/hello.mem` does that.

## What it does

- `-O2` turns ordinary loops into 16-byte instructions. This loop becomes three of them:

  ```c
  for (int i = 0; i < 16; i++) if (s[i]) d[i] = s[i];
  ```
  ```
  ld.q     r5, 0(r5)
  cmpgtu.b r6, r5, r0
  stm      r5, 0(r4), r6
  ```
- Unaligned streams are read and written one line at a time, and joined with `shuf2`
- `float` and `double` use the FPU. `long double` is the same as `double`
- Calls further than 2MB go through thunks made by the linker
- The scheduler knows the cycles of the current RTL

C only. C++ has not been tried, there is no debugger support, and the ELF machine number is unofficial.
Pass `-Xclang -fdenormal-fp-math=preserve-sign`, as `cc.sh` does: the CPU treats denormals as zero.

## Tests

`test/run.sh` compares the encoding of every instruction with the table in the `pisces` repository,
then compiles random programs at five optimization levels and runs them on the emulator.

In our own setup, with a larger C library, the GCC torture tests that can be built also pass, apart from a short list of
tests that cannot pass by design (such as those that need denormals).

## License

- `src/` and `llvm.patch`: Apache License 2.0 with LLVM Exceptions, the same as LLVM ([LICENSE](LICENSE))
- everything else (`runtime/`, `test/`, `examples/`, the scripts): [0BSD](LICENSE-0BSD)

---

## 日本語

組み済みのコンパイラが [Releases](https://github.com/kinopochan/pisces-llvm/releases) にあります (Ubuntu 24.04 くらい新しい Linux 用。WSL2 でも使えます)。広げて `./cc.sh hello examples/hello.c` とすれば、すぐ使えます。

このリポジトリには、足した分だけを置いています。`build.sh` が LLVM の本家から決まった版を取ってきて、重ねて組みます。使い方は上のとおりです。

- ふつうの `for` ループが、`-O2` で 16 バイトずつの命令になります。`if (s[i]) d[i] = s[i];` は 3 命令です
- 番地がそろっていなくても、コンパイラが前後の行をつなぎ合わせます
- C だけです。C++ は試していません
- `runtime/` の C ライブラリは小さな物で、ファイルは使えません。文字を出して、計算して、終わるだけの機械に合わせてあります

ライセンスは、LLVM に足した分が LLVM と同じ (Apache 2.0 + LLVM 例外)、ほかは 0BSD です。

きのぽと Claude (Anthropic の AI) が一緒に作りました。
Made by kinopochan together with Claude, an AI by Anthropic.
