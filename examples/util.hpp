#pragma once

[[gnu::noinline]] inline void sideEffect() {
    volatile int x;
    x = 1;
}
