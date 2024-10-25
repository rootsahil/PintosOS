#include "fixed-point.h"
#include <stdint.h> // to allow us to use 64 bit signed ints

fixed_point_t int_to_fp(int n) {
    return n * F;
}

int fp_to_int_round_to_zero(fixed_point_t x) {
    return x / F;
}

int fp_to_int_nearest(fixed_point_t x) {
    if (x >= 0) {
        return (x + (F/2)) / F;
    }
    else {
        return (x - (F/2)) / F;
    }
}

fixed_point_t fp_add(fixed_point_t x, fixed_point_t y){
    return (x+y);
}

fixed_point_t fp_sub(fixed_point_t x, fixed_point_t y) {
    return (x-y);
}

fixed_point_t fp_add_int(fixed_point_t x, int n){
    return (x + (n*F));
}

fixed_point_t fp_sub_int(fixed_point_t x, int n) {
    return (x - (n*F));
}

fixed_point_t fp_mul(fixed_point_t x, fixed_point_t y) {
    return ((int64_t) x) * y / F;
}

fixed_point_t fp_mul_int(fixed_point_t x, int n){
    return (x*n);
}

fixed_point_t fp_div(fixed_point_t x, fixed_point_t y) {
    return ((int64_t) x) * F / y;
}

fixed_point_t fp_div_int(fixed_point_t x, int n) {
    return x/n;
}