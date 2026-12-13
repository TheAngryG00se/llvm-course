// Gray–Scott reaction-diffusion, using the same presets as logic.c and app.s.
const W: u32 = 800;
const H: u32 = 600;
const CENTER_X: u32 = 400;
const CENTER_Y: u32 = 300;
const RADIUS: u32 = 50;
const STEPS_PER_FRAME: u32 = 8;
const DU: f32 = 0.2097;
const DV: f32 = 0.1050;
const F: f32[5] = [0.0540, 0.0180, 0.0260, 0.029, 0.014];
const K: f32[5] = [0.0620, 0.0510, 0.0510, 0.057, 0.045];
const KEY_SPACE: u32 = 0;
const KEY_R: u32 = 1;
const KEY_1: u32 = 2;
const KEY_2: u32 = 3;
const KEY_3: u32 = 4;
const KEY_4: u32 = 5;
const KEY_5: u32 = 6;

field U: f32[H, W];
field V: f32[H, W];
field U_next: f32[H, W];
field V_next: f32[H, W];

fn app() {
    init_grid();
    let preset: u32 = 0;
    let paused: bool = false;
    let prev_space: bool = false;
    let prev_r: bool = false;

    while !should_quit() {
        let space: bool = is_key_pressed(KEY_SPACE);
        if space && !prev_space {
            paused = !paused;
        }
        prev_space = space;

        let reset: bool = is_key_pressed(KEY_R);
        if reset && !prev_r {
            init_grid();
        }
        prev_r = reset;

        if is_key_pressed(KEY_1) {
            preset = 0;
        } else if is_key_pressed(KEY_2) {
            preset = 1;
        } else if is_key_pressed(KEY_3) {
            preset = 2;
        } else if is_key_pressed(KEY_4) {
            preset = 3;
        } else if is_key_pressed(KEY_5) {
            preset = 4;
        }

        if !paused {
            for s in 0..STEPS_PER_FRAME {
                step(F[preset], K[preset]);
            }
        }
        render();
    }
}

fn init_grid() {
    for (y, x) in cells(U) {
        U[y, x] = 1.0;
        V[y, x] = 0.0;
    }
    for y in CENTER_Y - RADIUS..CENTER_Y + RADIUS {
        for x in CENTER_X - RADIUS..CENTER_X + RADIUS {
            // Squaring the wrapped u32 differences gives dx² and dy² modulo 2³².
            let dx: u32 = x - CENTER_X;
            let dy: u32 = y - CENTER_Y;
            if dx * dx + dy * dy <= RADIUS * RADIUS {
                U[y, x] = 0.50;
                V[y, x] = 0.25;
            }
        }
    }
}

fn step(feed: f32, kill: f32) {
    for (y, x) in cells(U) {
        let ys: u32 = prev(y, H);
        let yn: u32 = next(y, H);
        let xw: u32 = prev(x, W);
        let xe: u32 = next(x, W);

        let lap_u: f32 = U[ys, xw] * 0.05 + U[ys, x] * 0.2  + U[ys, xe] * 0.05
                       + U[y, xw]  * 0.2  + U[y, x]  * -1.0 + U[y, xe]  * 0.2
                       + U[yn, xw] * 0.05 + U[yn, x] * 0.2  + U[yn, xe] * 0.05;

        let lap_v: f32 = V[ys, xw] * 0.05 + V[ys, x] * 0.2  + V[ys, xe] * 0.05
                       + V[y, xw]  * 0.2  + V[y, x]  * -1.0 + V[y, xe]  * 0.2
                       + V[yn, xw] * 0.05 + V[yn, x] * 0.2  + V[yn, xe] * 0.05;

        let uu: f32 = U[y, x];
        let vv: f32 = V[y, x];
        let reaction: f32 = uu * vv * vv;
        U_next[y, x] = uu + (DU * lap_u - reaction + feed * (1.0 - uu));
        V_next[y, x] = vv + (DV * lap_v + reaction - (feed + kill) * vv);
    }

    // Complete the stencil for the whole grid before updating U and V.
    for (y, x) in cells(U) {
        U[y, x] = U_next[y, x];
        V[y, x] = V_next[y, x];
    }
}

fn color(value: f32) -> u32 {
    let t: f32 = clamp01(value * 3.0);
    let r: u32 = u32(t * t * 255.0);
    let g: u32 = u32(t * 255.0);
    let b: u32 = u32(t * (2.0 - t) * 255.0);
    return 0xFF000000 | (r << 16) | (g << 8) | b;
}

fn render() {
    for (y, x) in cells(V) {
        put_pixel(y, x, color(V[y, x]));
    }
    flush();
}
