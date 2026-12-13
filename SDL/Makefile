CC := clang
CSTD := -std=c11
WARN := -Wall -Wextra -Wpedantic

SDL_CFLAGS := $(shell pkg-config --cflags sdl2)
SDL_LIBS := $(shell pkg-config --libs sdl2) -lm

INCLUDES := -Isrc/app
CFLAGS := $(CSTD) $(WARN) $(INCLUDES) $(SDL_CFLAGS)

SRC := src/main.c src/app/app_sdl.c src/logic/logic.c
LOGIC_SRC := src/logic/logic.c

BUILD_DIR := build
IR_DIR := ir

.PHONY: all debug opt0 opt3 ir asm clean trace-pass trace-O2 trace-Os trace-stats

all: $(BUILD_DIR)/rd

$(BUILD_DIR)/rd: $(SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O2 $(SRC) -o $@ $(SDL_LIBS)

debug: $(BUILD_DIR)/rd-debug

$(BUILD_DIR)/rd-debug: $(SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O0 -g $(SRC) -o $@ $(SDL_LIBS)

opt0: $(BUILD_DIR)/rd-O0

$(BUILD_DIR)/rd-O0: $(SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O0 $(SRC) -o $@ $(SDL_LIBS)

opt3: $(BUILD_DIR)/rd-O3

$(BUILD_DIR)/rd-O3: $(SRC) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O3 -march=native $(SRC) -o $@ $(SDL_LIBS)

ir: $(IR_DIR)/sim_step-O0.ll $(IR_DIR)/sim_step-O3.ll

$(IR_DIR)/sim_step-O0.ll: $(LOGIC_SRC)
	mkdir -p $(IR_DIR)
	$(CC) $(CSTD) $(WARN) $(INCLUDES) -O0 -fno-inline-functions -S -emit-llvm $< -o $(IR_DIR)/.logic-O0.ll
	llvm-extract -S --func=sim_step $(IR_DIR)/.logic-O0.ll -o $@
	rm -f $(IR_DIR)/.logic-O0.ll

$(IR_DIR)/sim_step-O3.ll: $(LOGIC_SRC)
	mkdir -p $(IR_DIR)
	$(CC) $(CSTD) $(WARN) $(INCLUDES) -O3 -march=native -fno-inline-functions -S -emit-llvm $< -o $(IR_DIR)/.logic-O3.ll
	llvm-extract -S --func=sim_step $(IR_DIR)/.logic-O3.ll -o $@
	rm -f $(IR_DIR)/.logic-O3.ll

asm: $(BUILD_DIR)/logic-O0.s $(BUILD_DIR)/logic-O2.s $(BUILD_DIR)/logic-O3.s

$(BUILD_DIR)/logic-O0.s: $(LOGIC_SRC) | $(BUILD_DIR)
	$(CC) $(CSTD) $(WARN) $(INCLUDES) -O0 -S $< -o $@

$(BUILD_DIR)/logic-O2.s: $(LOGIC_SRC) | $(BUILD_DIR)
	$(CC) $(CSTD) $(WARN) $(INCLUDES) -O2 -S $< -o $@

$(BUILD_DIR)/logic-O3.s: $(LOGIC_SRC) | $(BUILD_DIR)
	$(CC) $(CSTD) $(WARN) $(INCLUDES) -O3 -march=native -S $< -o $@

TRACE_SRC := trace
TRACE_PASS := $(BUILD_DIR)/libIRTracePass.so
TRACE_FRAMES ?= 20
TRACE_HEAD ?= 5000

trace-pass: $(TRACE_PASS)

$(TRACE_PASS): $(TRACE_SRC)/IRTracePass.cpp | $(BUILD_DIR)
	clang++ $< -fPIC -shared $(shell llvm-config --cxxflags) -o $@

$(BUILD_DIR)/rd-trace-%: $(SRC) $(TRACE_SRC)/trace_rt.c $(TRACE_PASS) | $(BUILD_DIR)
	$(CC) $(CSTD) $(WARN) $(INCLUDES) -$* -fpass-plugin=$(TRACE_PASS) -c $(LOGIC_SRC) -o $(BUILD_DIR)/logic-trace-$*.o
	$(CC) $(CFLAGS) -O2 src/main.c src/app/app_sdl.c $(TRACE_SRC)/trace_rt.c $(BUILD_DIR)/logic-trace-$*.o -o $@ $(SDL_LIBS)

trace-O2 trace-Os: trace-%: $(BUILD_DIR)/rd-trace-%
	mkdir -p $(BUILD_DIR)/trace-$*
	IR_TRACE_DIR=$(BUILD_DIR)/trace-$* IR_TRACE_FRAMES=$(TRACE_FRAMES) IR_TRACE_HEAD=$(TRACE_HEAD) ./$<
	python3 $(TRACE_SRC)/analyze.py $(BUILD_DIR)/trace-$* $(TRACE_SRC)/stats/$* --opt=-$*

trace-stats: trace-O2 trace-Os

# IR generator: ir2cpp turns the logic IR into IRBuilder C++ code
# (irgen/app_ir_gen.cpp) that rebuilds it and runs app() in MCJIT.
IRGEN_SRC := irgen
IR2CPP := $(BUILD_DIR)/ir2cpp
# No vectorization/unrolling: keeps the generated code scalar and readable.
IRGEN_OPT ?= -O2 -fno-vectorize -fno-slp-vectorize -fno-unroll-loops
LLVM_CXXFLAGS := $(shell llvm-config --cxxflags)
LLVM_LIBS := $(shell llvm-config --ldflags --libs)

.PHONY: irgen jit

irgen: $(IRGEN_SRC)/app_ir_gen.cpp

jit: $(BUILD_DIR)/rd-jit

$(IR2CPP): $(IRGEN_SRC)/ir2cpp.cpp | $(BUILD_DIR)
	clang++ $(LLVM_CXXFLAGS) $< -o $@ $(LLVM_LIBS)

$(IR_DIR)/logic-gen.ll: $(LOGIC_SRC)
	mkdir -p $(IR_DIR)
	$(CC) $(CSTD) $(WARN) $(INCLUDES) $(IRGEN_OPT) -fno-discard-value-names -S -emit-llvm $< -o $@

$(IRGEN_SRC)/app_ir_gen.cpp: $(IR_DIR)/logic-gen.ll $(IR2CPP)
	$(IR2CPP) $< --entry=app --header=sim.h -o $@

$(BUILD_DIR)/app_sdl.o: src/app/app_sdl.c src/app/sim.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O2 -c $< -o $@

$(BUILD_DIR)/rd-jit: $(IRGEN_SRC)/app_ir_gen.cpp $(BUILD_DIR)/app_sdl.o
	clang++ $(LLVM_CXXFLAGS) $(INCLUDES) -O2 $^ -o $@ $(LLVM_LIBS) $(SDL_LIBS)

# Headless check: native logic and the JIT-run generator, both on a stub
# sim.h backend, must print the same pixel hash.
.PHONY: jit-check

$(BUILD_DIR)/sim_stub.o: $(IRGEN_SRC)/sim_stub.c src/app/sim.h | $(BUILD_DIR)
	$(CC) $(CSTD) $(WARN) $(INCLUDES) -O2 -c $< -o $@

$(BUILD_DIR)/rd-stub: src/main.c $(LOGIC_SRC) $(BUILD_DIR)/sim_stub.o
	$(CC) $(CSTD) $(WARN) $(INCLUDES) -O2 $^ -o $@

$(BUILD_DIR)/rd-jit-stub: $(IRGEN_SRC)/app_ir_gen.cpp $(BUILD_DIR)/sim_stub.o
	clang++ $(LLVM_CXXFLAGS) $(INCLUDES) -O2 $^ -o $@ $(LLVM_LIBS)

jit-check: $(BUILD_DIR)/rd-stub $(BUILD_DIR)/rd-jit-stub
	@native=$$(./$(BUILD_DIR)/rd-stub) && jit=$$(./$(BUILD_DIR)/rd-jit-stub | tail -n 1) && \
	echo "native: $$native" && echo "jit:    $$jit" && \
	if [ "$$native" = "$$jit" ]; then echo "jit-check: OK"; else echo "jit-check: MISMATCH"; exit 1; fi

# RD ISA (asm/ISA.md): app() rewritten in our own assembler (asm/app.s).
#   rd-asm            interpreter, every instruction is a do_<NAME> call
#   rd-asm2ir-ext     ASM2IR: do_<NAME> calls + IR control flow, run in MCJIT
#   rd-asm2ir-full    ASM2IR: IR for every instruction, run in MCJIT
#   rd-asm-native     the rd-asm2ir-full module compiled ahead of time by clang
# -ffp-contract=off: keeps a*b+c two roundings, bit-exact with native -O2.
.PHONY: asm-sim asm2ir asm-native asm-check asm-stats

ASM_DIR := asm
ASM_CXX := clang++ -std=c++17 -O2 -Wall -Wextra -ffp-contract=off $(INCLUDES)
# LLVM headers are built with -fno-exceptions; the parser uses exceptions,
# so the shared part is compiled separately.
ASM2IR_CXX := clang++ $(LLVM_CXXFLAGS) -std=c++17 -O2 -Wall $(INCLUDES)
ASM_HDRS := $(ASM_DIR)/isa.h $(ASM_DIR)/asm_parser.h $(ASM_DIR)/machine.h
ASM_OBJS := $(BUILD_DIR)/asm_parser.o $(BUILD_DIR)/machine.o
ASM2IR_DEPS := $(ASM_DIR)/asm2ir.cpp $(ASM_DIR)/asm2ir.h $(ASM_OBJS) $(ASM_HDRS)

asm-sim: $(BUILD_DIR)/rd-asm
asm2ir: $(BUILD_DIR)/rd-asm2ir-ext $(BUILD_DIR)/rd-asm2ir-full
asm-native: $(BUILD_DIR)/rd-asm-native

$(ASM_OBJS): $(BUILD_DIR)/%.o: $(ASM_DIR)/%.cpp $(ASM_HDRS) | $(BUILD_DIR)
	$(ASM_CXX) -c $< -o $@

# <tool> links the SDL backend, <tool>-stub the headless one.
$(BUILD_DIR)/rd-asm: $(ASM_DIR)/asm_sim.cpp $(ASM_OBJS) $(ASM_HDRS) $(BUILD_DIR)/app_sdl.o
	$(ASM_CXX) $< $(ASM_OBJS) $(BUILD_DIR)/app_sdl.o -o $@ $(SDL_LIBS)

$(BUILD_DIR)/rd-asm-stub: $(ASM_DIR)/asm_sim.cpp $(ASM_OBJS) $(ASM_HDRS) $(BUILD_DIR)/sim_stub.o
	$(ASM_CXX) $< $(ASM_OBJS) $(BUILD_DIR)/sim_stub.o -o $@

$(BUILD_DIR)/rd-asm2ir-ext $(BUILD_DIR)/rd-asm2ir-full: $(BUILD_DIR)/rd-asm2ir-%: $(ASM_DIR)/asm2ir_%.cpp $(ASM2IR_DEPS) $(BUILD_DIR)/app_sdl.o
	$(ASM2IR_CXX) $< $(ASM_DIR)/asm2ir.cpp $(ASM_OBJS) $(BUILD_DIR)/app_sdl.o -o $@ $(LLVM_LIBS) $(SDL_LIBS)

$(BUILD_DIR)/rd-asm2ir-ext-stub $(BUILD_DIR)/rd-asm2ir-full-stub: $(BUILD_DIR)/rd-asm2ir-%-stub: $(ASM_DIR)/asm2ir_%.cpp $(ASM2IR_DEPS) $(BUILD_DIR)/sim_stub.o
	$(ASM2IR_CXX) $< $(ASM_DIR)/asm2ir.cpp $(ASM_OBJS) $(BUILD_DIR)/sim_stub.o -o $@ $(LLVM_LIBS)

$(BUILD_DIR)/app-asm.ll: $(ASM_DIR)/app.s $(BUILD_DIR)/rd-asm2ir-full-stub
	./$(BUILD_DIR)/rd-asm2ir-full-stub $< --dump=$@ --no-run

$(BUILD_DIR)/rd-asm-native: $(BUILD_DIR)/app-asm.ll src/main.c $(BUILD_DIR)/app_sdl.o
	$(CC) -O2 $^ -o $@ $(SDL_LIBS)

$(BUILD_DIR)/rd-asm-native-stub: $(BUILD_DIR)/app-asm.ll src/main.c $(BUILD_DIR)/sim_stub.o
	$(CC) -O2 $^ -o $@

# Headless: native logic and every way of running asm/app.s on the stub
# backend must print the same pixel hash.
ASM_CHECK := rd-asm-stub rd-asm2ir-ext-stub rd-asm2ir-full-stub rd-asm-native-stub

asm-check: $(BUILD_DIR)/rd-stub $(addprefix $(BUILD_DIR)/,$(ASM_CHECK))
	@native=$$(./$(BUILD_DIR)/rd-stub); status=0; \
	printf '%-22s %s\n' "native:" "$$native"; \
	for tool in $(ASM_CHECK); do \
	  out=$$(./$(BUILD_DIR)/$$tool $(ASM_DIR)/app.s 2>/dev/null); \
	  printf '%-22s %s\n' "$$tool:" "$$out"; \
	  [ "$$out" = "$$native" ] || status=1; \
	done; \
	if [ $$status = 0 ]; then echo "asm-check: OK"; else echo "asm-check: MISMATCH"; exit 1; fi

asm-stats: $(BUILD_DIR)/rd-asm-stub
	./$(BUILD_DIR)/rd-asm-stub $(ASM_DIR)/app.s --stats

# RD source language: parser + LLVM IRBuilder, with a choice of sim.h backend.
.PHONY: frontend frontend-ir frontend-check

FRONTEND_DIR := frontend
FRONTEND_APP := $(FRONTEND_DIR)/gray_scott.rd
FRONTEND_OBJ := $(addprefix $(BUILD_DIR)/rdlang-,parser.o codegen.o main.o)
FRONTEND_CXX := clang++ $(filter-out -I%,$(LLVM_CXXFLAGS)) \
                $(patsubst -I%,-isystem %,$(filter -I%,$(LLVM_CXXFLAGS))) \
                -std=c++17 -fexceptions -O2 $(WARN) $(INCLUDES)

frontend: $(BUILD_DIR)/rd-lang
frontend-ir: $(BUILD_DIR)/gray_scott.ll

$(FRONTEND_OBJ): $(BUILD_DIR)/rdlang-%.o: $(FRONTEND_DIR)/%.cpp $(FRONTEND_DIR)/language.h src/app/sim.h | $(BUILD_DIR)
	$(FRONTEND_CXX) -c $< -o $@

$(BUILD_DIR)/rd-lang: $(FRONTEND_OBJ) $(BUILD_DIR)/app_sdl.o
	clang++ $^ -o $@ $(LLVM_LIBS) $(SDL_LIBS)

$(BUILD_DIR)/rd-lang-stub: $(FRONTEND_OBJ) $(BUILD_DIR)/sim_stub.o
	clang++ $^ -o $@ $(LLVM_LIBS)

$(BUILD_DIR)/gray_scott.ll: $(FRONTEND_APP) $(BUILD_DIR)/rd-lang-stub
	./$(BUILD_DIR)/rd-lang-stub --dump=$@ --no-run $<

$(BUILD_DIR)/lang_test_stub.o: $(FRONTEND_DIR)/tests/sim_test.c src/app/sim.h | $(BUILD_DIR)
	$(CC) $(CSTD) $(WARN) $(INCLUDES) -c $< -o $@

$(BUILD_DIR)/rd-lang-test: $(FRONTEND_OBJ) $(BUILD_DIR)/lang_test_stub.o
	clang++ $^ -o $@ $(LLVM_LIBS)

frontend-check: $(BUILD_DIR)/rd-lang-test $(BUILD_DIR)/rd-lang-stub $(BUILD_DIR)/rd-stub $(BUILD_DIR)/gray_scott.ll
	python3 $(FRONTEND_DIR)/tests/check.py $(BUILD_DIR)/rd-lang-test $(BUILD_DIR)/rd-lang-stub $(BUILD_DIR)/rd-stub $(FRONTEND_APP)
	llvm-as -o /dev/null $(BUILD_DIR)/gray_scott.ll

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR) $(IR_DIR)
