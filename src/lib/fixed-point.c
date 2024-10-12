#include "fixed-point.h"
#include <stdint.h> // to allow us to use 64 bit signed ints

int int_to_fp(int n) {
    return n * F;
}

int fp_to_int_round_to_zero(int x) {
    return x / F;
}

int fp_to_int_nearest(int x) {
    if (x >= 0) {
        return (x + (F/2)) / F;
    }
    if (x <=0) {
        return (x - (F/2)) / F;
    }
}

int fp_add(int x, int y) {
    return (x+y);
}

int fp_sub(int x, int y) {
    return (x-y);
}

int fp_add_int(int x, int n) {
    return (x + (n*F));
}

int fp_sub_int(int x, int n) {
    return (x - (n*F));
}

int fp_mul(int x, int y) {
    return ((int64_t) x) * y / F;
}

int fp_mul_int(int x, int n) {
    return (x*n);
}

int fp_div(int x, int y) {
    return ((int64_t) x) * F / y;
}

int fp_div_int(int x, int n) {
    return x/n;
}