const H: u32 = 2;
const W: u32 = 3;
field A: u32[H, W];
field B: bool[1, 1];

fn app() {
    B[0, 0] = A[0, 1] == 0;
    for (y, x) in cells(A) {
        A[y, x] = y * 10 + x;
    }
    for (y, x) in cells(A) {
        put_pixel(y, x, A[y, x]);
    }
    put_pixel(2, 0, A[next(1, H), prev(0, W)]);
    put_pixel(2, 1, A[prev(0, H), next(2, W)]);
    if B[0, 0] {
        flush();
    }
}
