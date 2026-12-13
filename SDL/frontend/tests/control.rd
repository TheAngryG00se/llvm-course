fn app() {
    let limit: u32 = 8;
    let count: u32 = 0;
    for s in 0..limit {
        limit = 0;
        count = count + 1;
    }
    for s in 3..3 {
        count = 0;
    }
    for s in 4..3 {
        count = 0;
    }
    for s in 0xFFFFFFFE..0xFFFFFFFF {
        put_pixel(0, 0, s);
    }

    let inner: u32 = 1;
    while inner < 4 {
        let count: u32 = inner;
        inner = count + 1;
    }
    if false && mark(10) || true && mark(11) {
        put_pixel(0, 1, count);
    }
    if true || mark(12) {
        put_pixel(0, 2, select(2));
    }
    if !is_key_pressed(0) && is_key_pressed(1) && !should_quit() {
        put_pixel(0, 3, from_loop(2));
    }
    put_pixel(0, 4, from_loop(0));
    put_pixel(0, 5, -1 + 1);
    return;
}

fn select(value: u32) -> u32 {
    if value == 0 {
        return 21;
    } else if value != 2 {
        return 22;
    } else {
        return 23;
    }
}

fn from_loop(limit: u32) -> u32 {
    for s in 0..limit {
        return s;
    }
    return 99;
}

fn mark(value: u32) -> bool {
    put_pixel(1, 0, value);
    return true;
}
