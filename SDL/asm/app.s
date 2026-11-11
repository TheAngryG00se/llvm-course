# Gray-Scott reaction-diffusion (src/logic/logic.c) in the RD ISA, see ISA.md.
# app(), init_grid(), sim_step() and colormap() are flattened into one
# program; the sim.h functions are the SHOULD_QUIT/KEY/PUT_PIXEL/FLUSH
# instructions.
#
# Memory (words): U 0, V 480000, U_NEXT 960000, V_NEXT 1440000,
#                 PRESET_F 1920000 (5 words), PRESET_K 1920005 (5 words).
#
# Registers:
#   x1        branch condition
#   x2  x3    PRESET_F, PRESET_K base
#   x4..x7    U, V, U_NEXT, V_NEXT base
#   x8        preset_index       x9   paused
#   x10       prev_space         x11  prev_r
#   x12       reset pending (init_grid has to run)
#   x13 x14   temporaries        x15  sim step counter
#   x16 x17   y, x
#   x18 x19   ys, yn             x20 x21  xw, xe
#   x22..x24  U rows ys, y, yn   x25..x27 V rows ys, y, yn
#   x28 x29   U_NEXT row y, V_NEXT row y
#   f1        feed               f2   -(feed + kill)
#   f3 f4     lap_u, lap_v       f5 f6  uu, vv
#   f7        reaction           f8 f9  temporaries
#   f10 f11   init values

entry:
    MOVi x2 1920000
    MOVi x3 1920005
    MOVi x4 0
    MOVi x5 480000
    MOVi x6 960000
    MOVi x7 1440000

# PRESET_F / PRESET_K: Coral, Spots and loops, Chaos, Stripes, Waves
    MOVi x13 0
    FMOVi f8 0.0540
    STF f8 x2 x13
    FMOVi f8 0.0620
    STF f8 x3 x13
    MOVi x13 1
    FMOVi f8 0.0180
    STF f8 x2 x13
    FMOVi f8 0.0510
    STF f8 x3 x13
    MOVi x13 2
    FMOVi f8 0.0260
    STF f8 x2 x13
    FMOVi f8 0.0510
    STF f8 x3 x13
    MOVi x13 3
    FMOVi f8 0.029
    STF f8 x2 x13
    FMOVi f8 0.057
    STF f8 x3 x13
    MOVi x13 4
    FMOVi f8 0.014
    STF f8 x2 x13
    FMOVi f8 0.045
    STF f8 x3 x13

    MOVi x8 0
    MOVi x9 0
    MOVi x10 0
    MOVi x11 0
# No CALL/RET: init_grid lives once inside the main loop and runs when x12
# is set - on the first frame and on an R press. Nothing is drawn before
# that point, so this matches calling it before the loop in C.
    MOVi x12 1

main_loop:
    SHOULD_QUIT x1
    BNZ x1 exit

# Space: toggle pause on the press edge (space && !prev_space)
    KEY x13 0
    XORi x14 x10 1
    AND x14 x14 x13
    XOR x9 x9 x14
    MOV x10 x13

# R: reset on the press edge
    KEY x13 1
    XORi x14 x11 1
    AND x14 x14 x13
    OR x12 x12 x14
    MOV x11 x13
    BZ x12 init_done

# ---- init_grid: U = 1, V = 0, then a seeded blob of radius 50 ----
    FMOVi f10 1.0
    FMOVi f11 0.0
    MOVi x13 0
init_fill:
    STF f10 x4 x13
    STF f11 x5 x13
    INC_NEi x1 x13 480000
    BNZ x1 init_fill

    FMOVi f10 0.50
    FMOVi f11 0.25
    MOVi x16 250
init_blob_row:
    ADDi x18 x16 -300
    MUL x18 x18 x18              # dy * dy
    MULi x13 x16 800             # row offset
    MOVi x17 350
init_blob_cell:
    ADDi x19 x17 -400
    MUL x19 x19 x19
    ADD x19 x19 x18              # dx * dx + dy * dy
    SLTUi x14 x19 2501           # <= radius * radius
    BZ x14 init_blob_skip
    ADD x20 x13 x17
    STF f10 x4 x20
    STF f11 x5 x20
init_blob_skip:
    INC_NEi x1 x17 450
    BNZ x1 init_blob_cell
    INC_NEi x1 x16 350
    BNZ x1 init_blob_row
    MOVi x12 0
init_done:

# ---- preset selection, if/else chain over keys 1..5 ----
    KEY x13 2
    BZ x13 preset_k2
    MOVi x8 0
    B preset_done
preset_k2:
    KEY x13 3
    BZ x13 preset_k3
    MOVi x8 1
    B preset_done
preset_k3:
    KEY x13 4
    BZ x13 preset_k4
    MOVi x8 2
    B preset_done
preset_k4:
    KEY x13 5
    BZ x13 preset_k5
    MOVi x8 3
    B preset_done
preset_k5:
    KEY x13 6
    BZ x13 preset_done
    MOVi x8 4
preset_done:
    BNZ x9 render

    LDF f1 x2 x8                 # feed = PRESET_F[preset_index]
    LDF f2 x3 x8                 # kill
    FADD f2 f1 f2
    FMULi f2 f2 -1.0             # -(feed + kill)

# ---- STEPS_PER_FRAME x sim_step ----
    MOVi x15 0
step_loop:
    MOVi x16 0
step_row:
    WRAP_DEC x18 x16 600         # ys = (y + H - 1) % H
    WRAP_INC x19 x16 600         # yn = (y + 1) % H
    MULi x13 x18 800
    ADD x22 x4 x13
    ADD x25 x5 x13
    MULi x13 x16 800
    ADD x23 x4 x13
    ADD x26 x5 x13
    ADD x28 x6 x13
    ADD x29 x7 x13
    MULi x13 x19 800
    ADD x24 x4 x13
    ADD x27 x5 x13
    MOVi x17 0
step_cell:
    WRAP_DEC x20 x17 800         # xw
    WRAP_INC x21 x17 800         # xe

# lap(U): 3x3 stencil, summed in the same order as the C expression
    LDFMUL f3 x22 x20 0.05
    LDFMA f3 x22 x17 0.2
    LDFMA f3 x22 x21 0.05
    LDFMA f3 x23 x20 0.2
    LDFMA f3 x23 x17 -1.0
    LDFMA f3 x23 x21 0.2
    LDFMA f3 x24 x20 0.05
    LDFMA f3 x24 x17 0.2
    LDFMA f3 x24 x21 0.05

# lap(V)
    LDFMUL f4 x25 x20 0.05
    LDFMA f4 x25 x17 0.2
    LDFMA f4 x25 x21 0.05
    LDFMA f4 x26 x20 0.2
    LDFMA f4 x26 x17 -1.0
    LDFMA f4 x26 x21 0.2
    LDFMA f4 x27 x20 0.05
    LDFMA f4 x27 x17 0.2
    LDFMA f4 x27 x21 0.05

    LDF f5 x23 x17               # uu
    LDF f6 x26 x17               # vv
    FMUL f7 f5 f6
    FMUL f7 f7 f6                # reaction = uu * vv * vv

# u_next = uu + Du * lap_u - reaction + feed * (1 - uu)   (dt = 1)
    FMULi f8 f3 0.2097
    FSUB f8 f8 f7
    FRSUBi f9 f5 1.0
    FMA f8 f1 f9
    FADD f8 f8 f5
    STF f8 x28 x17

# v_next = vv + Dv * lap_v + reaction - (feed + kill) * vv
    FMULi f8 f4 0.1050
    FADD f8 f8 f7
    FMA f8 f2 f6
    FADD f8 f8 f6
    STF f8 x29 x17

    INC_NEi x1 x17 800
    BNZ x1 step_cell
    INC_NEi x1 x16 600
    BNZ x1 step_row

# u = u_next, v = v_next
    MOVi x13 0
copy_loop:
    LDF f8 x6 x13
    STF f8 x4 x13
    LDF f8 x7 x13
    STF f8 x5 x13
    INC_NEi x1 x13 480000
    BNZ x1 copy_loop

    INC_NEi x1 x15 8
    BNZ x1 step_loop

# ---- render: put_pixel(y, x, colormap(v[y][x])) ----
render:
    MOVi x16 0
render_row:
    MULi x13 x16 800
    ADD x13 x5 x13
    MOVi x17 0
render_cell:
    LDF f8 x13 x17
    FMULi f8 f8 3.0
    FCLAMP01 f8 f8               # t
    FMUL f9 f8 f8
    FMULi f9 f9 255.0
    FTOUI x18 f9                 # r = t * t * 255
    FMULi f9 f8 255.0
    FTOUI x19 f9                 # g = t * 255
    FRSUBi f9 f8 2.0
    FMUL f9 f8 f9
    FMULi f9 f9 255.0
    FTOUI x20 f9                 # b = t * (2 - t) * 255
    SHLi x18 x18 16
    SHLi x19 x19 8
    OR x18 x18 x19
    OR x18 x18 x20
    ORi x18 x18 0xFF000000
    PUT_PIXEL x16 x17 x18
    INC_NEi x1 x17 800
    BNZ x1 render_cell
    INC_NEi x1 x16 600
    BNZ x1 render_row

    FLUSH
    B main_loop

exit:
    EXIT
