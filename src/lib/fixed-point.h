//
// Created by sahil on 12/10/2024 (Based on the rules
// Based on rules defined on Page 90: B.6 Fixed Point Real Arithmetic
//

#ifndef FIXED_POINT_H
#define FIXED_POINT_H

#define F (1 << 14)
typedef int fixed_point_t; // Used to represent fixed points
//Convert integer to fixed point

fixed_point_t int_to_fp(int n);

int fp_to_int_round_to_zero(fixed_point_t x);

int fp_to_int_nearest(fixed_point_t x);

fixed_point_t fp_add(fixed_point_t x, fixed_point_t y);

fixed_point_t fp_sub(fixed_point_t x, fixed_point_t y);

fixed_point_t fp_add_int(fixed_point_t x, int n);

fixed_point_t fp_sub_int(fixed_point_t x, int n);

fixed_point_t fp_mul(fixed_point_t x, fixed_point_t y);

fixed_point_t fp_mul_int(fixed_point_t x, int n);

fixed_point_t fp_div(fixed_point_t x, fixed_point_t y);

fixed_point_t fp_div_int(fixed_point_t x, int n);


#endif //FIXED_POINT_H
