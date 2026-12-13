const NEGATIVE: f32 = -0.5;
const MIX: f32[2] = [0.0, 0.125];

fn app() {
    put_pixel(0, 0, color(MIX[0]));
    put_pixel(0, 1, color(1.0));
    put_pixel(0, 2, color(NEGATIVE));
    put_pixel(0, 3, color(MIX[1]));
    put_pixel(0, 4, u32(2.5 * (3.0 - 1.0)));
}

fn color(value: f32) -> u32 {
    let t: f32 = clamp01(value * 3.0);
    let r: u32 = u32(t * t * 255.0);
    let g: u32 = u32(t * 255.0);
    let b: u32 = u32(t * (2.0 - t) * 255.0);
    return 0xFF000000 | r << 16 | g << 8 | b;
}
