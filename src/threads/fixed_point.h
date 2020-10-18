

#ifndef PINTOS_42_FIXED_POINT_H
#define PINTOS_42_FIXED_POINT_H
#include<stdint.h>


typedef int32_t fixed_point; /* represents a 17.14 fixed point number */

#define INT_BITS 17
#define FRAC_BITS 14
#define BIT_FACTOR (1 << FRAC_BITS)


fixed_point int_to_fixed_point(int n);

int round_to_int(fixed_point fp);
int round_to_nearest_int(fixed_point fp);

fixed_point add_fp_fp(fixed_point fp1, fixed_point fp2);
fixed_point sub_fp_fp(fixed_point fp1, fixed_point fp2);
fixed_point add_fp_int(fixed_point fp, int n);
fixed_point sub_fp_int(fixed_point fp, int n);
fixed_point mul_fp_fp(fixed_point fp1, fixed_point fp2);
fixed_point mul_fp_int(fixed_point fp, int n);
fixed_point div_fp_fp(fixed_point fp1, fixed_point fp2);
fixed_point div_fp_int(fixed_point fp, int n);

#endif //PINTOS_42_FIXED_POINT_H
