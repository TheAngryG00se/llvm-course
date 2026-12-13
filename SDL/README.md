# Reaction-Diffusion Visualizer

A real-time Gray-Scott reaction-diffusion simulation in C, rendered with
SDL2

## Build & run

Requires `clang` and SDL2.

```
make          # build build/rd
./build/rd
```

Other targets: `make debug`, `make opt0`, `make opt3` (`-O3 -march=native`),
`make ir` / `make asm` (LLVM IR / assembly dumps of the logic core),
`make clean`.

`make trace-stats` — IR use-trace of the logic module at `-O2`/`-Os` via an
instrumenting LLVM pass, plus pattern statistics; see [trace/](trace/README.md).

### IR generator (LLVM ExecutionEngine)

```
make jit          # build build/rd-jit
./build/rd-jit    # optional arg: path to dump the rebuilt module (.ll)
make jit-check    # headless: native vs JIT pixel hash must match
```

`build/ir2cpp` ([irgen/ir2cpp.cpp](irgen/ir2cpp.cpp)) reads the logic IR
(`ir/logic-gen.ll`, `-O2` without vectorization/unrolling) and writes
[irgen/app_ir_gen.cpp](irgen/app_ir_gen.cpp): IRBuilder code that rebuilds
`app()` and everything it calls (each call is preceded by the IR line it
produces), verifies the module and runs it in MCJIT. `put_pixel`, `flush`,
`should_quit` and `is_key_pressed` are forwarded to the real SDL backend
through `InstallLazyFunctionCreator`. `make irgen` regenerates the file;
`make -B irgen IRGEN_OPT=-O0` uses another opt level. Attributes, metadata and
lifetime/noalias hint intrinsics are not rebuilt.

### Own ISA (RD)

[asm/ISA.md](asm/ISA.md) describes an instruction set derived from the trace
statistics; [asm/app.s](asm/app.s) is the logic module rewritten in it.

| Tool | How `app.s` runs |
|---|---|
| `build/rd-asm` | interpreter: every instruction is a call to its `do_<NAME>` ([asm_sim.cpp](asm/asm_sim.cpp)) |
| `build/rd-asm2ir-ext` | ASM2IR: `do_<NAME>` calls, control flow as IR, MCJIT ([asm2ir_ext.cpp](asm/asm2ir_ext.cpp)) |
| `build/rd-asm2ir-full` | ASM2IR: IR for every instruction, MCJIT ([asm2ir_full.cpp](asm/asm2ir_full.cpp)) |
| `build/rd-asm-native` | the `rd-asm2ir-full` module compiled by clang and linked with the SDL backend |

```
make asm-sim && ./build/rd-asm asm/app.s           # optional --stats: opcode counts
make asm2ir && ./build/rd-asm2ir-full asm/app.s    # also: --dump=out.ll, --no-run
make asm-native && ./build/rd-asm-native
make asm-check     # headless: native logic and all four must print the same pixel hash
```

### RD source language

The [language example](frontend/gray_scott.rd) implements Gray–Scott with
typed scalars, fixed-size fields and a row-major `cells` loop. The C++
frontend parses the program, checks types and emits LLVM IR using IRBuilder.
MCJIT runs `fn app()` with the existing `sim.h` backend.

```sh
make frontend
./build/rd-lang frontend/gray_scott.rd
make frontend-ir      # writes build/gray_scott.ll
make frontend-check   # language tests and headless comparison with C
```

See the [RD grammar and language reference](frontend/README.md) for the full
syntax, the mapping to the ISA and the test examples.

## Controls

| Key     | Action              |
|---------|---------------------|
| Space   | Pause / resume      |
| R       | Reset the grid      |
| 1 – 5   | Switch preset       |

## Layout

```
src/
├── main.c        # calls app()
├── app/          # SDL2 backend (sim.h is the only header logic includes)
└── logic/        # Gray-Scott simulation
trace/            # IR use-trace pass, runtime, analysis and collected stats
irgen/            # ir2cpp (IR -> IRBuilder C++), generated app_ir_gen.cpp, stub backend
asm/              # RD ISA: description, app.s, assembler, interpreter, ASM2IR
frontend/         # RD source language: compiler, Gray–Scott program and tests
```
