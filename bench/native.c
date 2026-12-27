#include <stddef.h>
/* Separate translation unit, no LTO: direct C comparator. */
void reckon_bench_native(const double *restrict input,double *restrict output,size_t n)
{
    size_t i;
    for(i=0;i<n;i++) output[i]=input[i]*1.8+32.0;
}
