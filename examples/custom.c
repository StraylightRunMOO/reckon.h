#include "reckon.h"
#include <stdio.h>

typedef struct sensor { double gain, offset; } sensor;
static rk_status calibrate(const double *args,size_t argc,double *out,void *ctx)
{
    const sensor *s=ctx;
    if(argc!=1 || args[0]<0.0) return RK_ERR_CALLBACK;
    *out=args[0]*s->gain+s->offset;
    return RK_OK;
}
int main(void)
{
    sensor s={2.0,10.0};
    const rk_function functions[]={{"calibrate",1,calibrate,&s}};
    const char *const names[]={"x"};
    const rk_env env={names,1,functions,1};
    rk_instruction code[32];
    rk_program program;
    double scratch[32], out, x=21.0;
    if(rk_compile(&program,code,32,"sqrt(calibrate(x))",&env,0,NULL)!=RK_OK ||
       rk_eval(&program,RK_BACKEND_AUTO,&x,1,scratch,32,&out)!=RK_OK) return 1;
    printf("calibrated: %.12g\n",out);
    return 0;
}
