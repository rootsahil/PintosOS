//
// Created by sahil on 12/10/2024 (Based on the rules
// Based on rules defined on Page 90: B.6 Fixed Point Real Arithmetic
//

#ifndef FIXED_POINT_H
#define FIXED_POINT_H

#define F (1 << 14)

//Convert integer to fixed point

int int_to_fp(int n);

int fp_to_int_round_to_zero(int x);

int fp_to_int_nearest(int x);

int fp_add(int x, int y);

int fp_sub(int x, int y);

int fp_add_int(int x, int n);

int fp_sub_int(int x, int n);

int fp_mul(int x, int y);

int fp_mul_int(int x, int n);

int fp_div(int x, int y);

int fp_div_int(int x, int n);


#endif //FIXED_POINT_H
