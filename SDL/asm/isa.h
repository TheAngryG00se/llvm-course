// RD ISA table (description: ISA.md). Included with ISA_ defined by the user.
//
// ISA_(Name, Operands, Execute)
//   Operands: one char per operand, in assembler order:
//     x - i32 register, f - float register,
//     i - integer immediate, F - float immediate, L - label.
//   Registers fill the R1, R2, R3 fields in order, an immediate or a label
//   goes to Imm (a float immediate is stored as its IEEE-754 bits).
//   Execute: the semantics; sees R1, R2, R3, Imm and the machine state
//   from machine.h (X, F, MEM, NextPC, Running, ldF/stF/asF).

// External calls: the functions of sim.h
ISA_(SHOULD_QUIT, "x",    X[R1] = should_quit())
ISA_(KEY,         "xi",   X[R1] = is_key_pressed(Imm))
ISA_(PUT_PIXEL,   "xxx",  put_pixel(X[R1], X[R2], X[R3]))
ISA_(FLUSH,       "",     flush())
ISA_(EXIT,        "",     Running = false)

// Control flow
ISA_(B,           "L",    NextPC = Imm)
ISA_(BNZ,         "xL",   if (X[R1] != 0u) NextPC = Imm)
ISA_(BZ,          "xL",   if (X[R1] == 0u) NextPC = Imm)
ISA_(INC_NEi,     "xxi",  X[R2] += 1u; X[R1] = X[R2] != Imm)

// Integer
ISA_(MOVi,        "xi",   X[R1] = Imm)
ISA_(MOV,         "xx",   X[R1] = X[R2])
ISA_(ADD,         "xxx",  X[R1] = X[R2] + X[R3])
ISA_(ADDi,        "xxi",  X[R1] = X[R2] + Imm)
ISA_(MUL,         "xxx",  X[R1] = X[R2] * X[R3])
ISA_(MULi,        "xxi",  X[R1] = X[R2] * Imm)
ISA_(AND,         "xxx",  X[R1] = X[R2] & X[R3])
ISA_(OR,          "xxx",  X[R1] = X[R2] | X[R3])
ISA_(ORi,         "xxi",  X[R1] = X[R2] | Imm)
ISA_(XOR,         "xxx",  X[R1] = X[R2] ^ X[R3])
ISA_(XORi,        "xxi",  X[R1] = X[R2] ^ Imm)
ISA_(SHLi,        "xxi",  X[R1] = X[R2] << Imm)
ISA_(SLTUi,       "xxi",  X[R1] = X[R2] < Imm)
ISA_(WRAP_INC,    "xxi",  X[R1] = (X[R2] + 1u) % Imm)
ISA_(WRAP_DEC,    "xxi",  X[R1] = (X[R2] + Imm - 1u) % Imm)

// Float
ISA_(FMOVi,       "fF",   F[R1] = asF(Imm))
ISA_(FADD,        "fff",  F[R1] = F[R2] + F[R3])
ISA_(FSUB,        "fff",  F[R1] = F[R2] - F[R3])
ISA_(FMUL,        "fff",  F[R1] = F[R2] * F[R3])
ISA_(FMULi,       "ffF",  F[R1] = F[R2] * asF(Imm))
ISA_(FRSUBi,      "ffF",  F[R1] = asF(Imm) - F[R2])
ISA_(FMA,         "fff",  F[R1] = F[R1] + F[R2] * F[R3])
ISA_(FCLAMP01,    "ff",   F[R1] = F[R2] < 0.0f ? 0.0f : (F[R2] > 1.0f ? 1.0f : F[R2]))
ISA_(FTOUI,       "xf",   X[R1] = (uint32_t)F[R2])

// Memory: address = X[R2] + X[R3] (in words)
ISA_(LDF,         "fxx",  F[R1] = ldF(X[R2] + X[R3]))
ISA_(STF,         "fxx",  stF(X[R2] + X[R3], F[R1]))
ISA_(LDFMUL,      "fxxF", F[R1] = ldF(X[R2] + X[R3]) * asF(Imm))
ISA_(LDFMA,       "fxxF", F[R1] = F[R1] + ldF(X[R2] + X[R3]) * asF(Imm))
