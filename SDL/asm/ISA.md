# RD ISA

## Машина

* Регистры: `x0..x31` — i32, `f0..f31` — float. Начальное значение 0.
* Память: `MEM[1920010]`, адресация по словам (32 бита). Float хранится как IEEE-754.
* PC — индекс инструкции. Старт с первой инструкции, остановка по `EXIT`.

### Раскладка памяти

| Адрес | Размер | Содержимое |
|---|---|---|
| 0 | 480000 | `U` [600][800] |
| 480000 | 480000 | `V` |
| 960000 | 480000 | `U_NEXT` |
| 1440000 | 480000 | `V_NEXT` |
| 1920000 | 5 | `PRESET_F` |
| 1920005 | 5 | `PRESET_K` |

### Формат инструкции

```
Op | R1 | R2 | R3 | Imm(32)
```

* Регистровые операнды → `R1, R2, R3` по порядку.
* Immediate / float immediate (биты IEEE-754) / метка (PC) → `Imm`.

## Синтаксис

```
label:
    MNEMONIC op1 op2 ...    # комментарий
```

| Операнд | Запись |
|---|---|
| целый регистр | `x5` |
| float регистр | `f3` |
| целый immediate | `800`, `-300`, `0xFF000000` |
| float immediate | `0.05`, `-1.0` |
| метка | `loop` |

## Инструкции

`xd, xa, xb, xc` — i32 регистры; `fd, fa, fb, fs` — float регистры; `imm` — целый immediate;
`fimm` — float immediate; `L` — метка. Целая арифметика беззнаковая, по модулю 2³².

### Вызовы sim.h

| Инструкция | Семантика |
|---|---|
| `SHOULD_QUIT xd` | `xd = should_quit()` |
| `KEY xd imm` | `xd = is_key_pressed(imm)` |
| `PUT_PIXEL xa xb xc` | `put_pixel(xa, xb, xc)` (y, x, argb) |
| `FLUSH` | `flush()` |
| `EXIT` | остановка |

### Управление

| Инструкция | Семантика |
|---|---|
| `B L` | `PC = L` |
| `BNZ xa L` | `if (xa != 0) PC = L` |
| `BZ xa L` | `if (xa == 0) PC = L` |
| `INC_NEi xd xa imm` | `xa = xa + 1; xd = (xa != imm)` |

### Целочисленные

| Инструкция | Семантика |
|---|---|
| `MOVi xd imm` | `xd = imm` |
| `MOV xd xa` | `xd = xa` |
| `ADD xd xa xb` | `xd = xa + xb` |
| `ADDi xd xa imm` | `xd = xa + imm` |
| `MUL xd xa xb` | `xd = xa * xb` |
| `MULi xd xa imm` | `xd = xa * imm` |
| `AND xd xa xb` | `xd = xa & xb` |
| `OR xd xa xb` | `xd = xa \| xb` |
| `ORi xd xa imm` | `xd = xa \| imm` |
| `XOR xd xa xb` | `xd = xa ^ xb` |
| `XORi xd xa imm` | `xd = xa ^ imm` |
| `SHLi xd xa imm` | `xd = xa << imm` |
| `SLTUi xd xa imm` | `xd = (xa < imm)` |
| `WRAP_INC xd xa imm` | `xd = (xa + 1) % imm` |
| `WRAP_DEC xd xa imm` | `xd = (xa + imm - 1) % imm` |

### Float

| Инструкция | Семантика |
|---|---|
| `FMOVi fd fimm` | `fd = fimm` |
| `FADD fd fa fb` | `fd = fa + fb` |
| `FSUB fd fa fb` | `fd = fa - fb` |
| `FMUL fd fa fb` | `fd = fa * fb` |
| `FMULi fd fa fimm` | `fd = fa * fimm` |
| `FRSUBi fd fa fimm` | `fd = fimm - fa` |
| `FMA fd fa fb` | `fd = fd + fa * fb` |
| `FCLAMP01 fd fa` | `fd = fa < 0 ? 0 : (fa > 1 ? 1 : fa)` |
| `FTOUI xd fa` | `xd = (uint32_t)fa` |

`FMA` и `LDFMA` округляют дважды: сначала произведение, затем сумму.

### Память

| Инструкция | Семантика |
|---|---|
| `LDF fd xa xb` | `fd = MEM[xa + xb]` |
| `STF fs xa xb` | `MEM[xa + xb] = fs` |
| `LDFMUL fd xa xb fimm` | `fd = MEM[xa + xb] * fimm` |
| `LDFMA fd xa xb fimm` | `fd = fd + MEM[xa + xb] * fimm` |

## Соответствие IR

| IR-паттерн ([trace/stats/O2](../trace/stats/O2/patterns.md)) | Инструкция |
|---|---|
| `getelementptr \| load \| llvm.fmuladd` | `LDFMA` |
| `getelementptr \| load \| fmul` | `LDFMUL` |
| `getelementptr \| load` | `LDF` |
| `getelementptr \| store` | `STF` |
| `trunc \| add \| urem \| zext` | `WRAP_INC`, `WRAP_DEC` |
| `add \| icmp` | `INC_NEi` |
| `fcmp \| br \| fcmp \| br \| phi` | `FCLAMP01` |
| `llvm.fmuladd` | `FMA` |
| `fptoui` | `FTOUI` |
| `call @should_quit`, `@is_key_pressed`, `@put_pixel`, `@flush` | `SHOULD_QUIT`, `KEY`, `PUT_PIXEL`, `FLUSH` |
