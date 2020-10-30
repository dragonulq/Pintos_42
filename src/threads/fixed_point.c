#include "threads/fixed_point.h"

/* Methods for fixed-point arithmetic */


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


fixed_point
int_to_fixed_point(int n)
{
    return n * BIT_FACTOR;
}

int
round_to_int(fixed_point fp)
{
    return fp / BIT_FACTOR;
}

int
round_to_nearest_int(fixed_point fp)
{
    if(fp >= 0)
        return (fp + BIT_FACTOR / 2) / BIT_FACTOR;
    return (fp - BIT_FACTOR / 2) / BIT_FACTOR;
}

fixed_point
add_fp_fp(fixed_point fp1, fixed_point fp2)
{
    return fp1 + fp2;
}

fixed_point
sub_fp_fp(fixed_point fp1, fixed_point fp2)
{
    return fp1 - fp2;
}

fixed_point
add_fp_int(fixed_point fp, int n)
{
    return fp + int_to_fixed_point(n);
}

fixed_point
sub_fp_int(fixed_point fp, int n)
{
    return fp - int_to_fixed_point(n);
}

fixed_point
mul_fp_fp(fixed_point fp1, fixed_point fp2)
{
    return (((int64_t) fp1) * fp2) / BIT_FACTOR;
}

fixed_point
mul_fp_int(fixed_point fp, int n)
{
    return fp * n;
}

fixed_point
div_fp_fp(fixed_point fp1, fixed_point fp2)
{
    return (((int64_t) fp1) * BIT_FACTOR) / fp2;
}

fixed_point
div_fp_int(fixed_point fp, int n)
{
    return fp / n;
}
