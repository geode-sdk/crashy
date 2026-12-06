#pragma once
#include <cstddef>
#include <algorithm>

[[gnu::noinline]] inline void sideEffect() {
    volatile int x;
    x = 1;
}

template <typename T, size_t N>
[[gnu::noinline]] inline void sideEffect(volatile T (&array)[N]) {
    size_t randIndex = (size_t)array[0] * 256;
    randIndex = randIndex % N;
    array[randIndex] = (T)randIndex;
}