#include "reckon.h"
#include <stdio.h>

/* A future unit library can build exactly the same IR without parsing
 * mathematical source. The factor below uses the 67-inch smoot definition. */
int main(void)
{
    rk_instruction code[8];
    rk_program program;
    rk_ref x,factor,root,args[2];
    const double smoots[]={1.0,2.0,42.0};
    double feet[3];
    size_t i;
    if(rk_program_init(&program,code,8,1,0)!=RK_OK ||
       rk_emit_parameter(&program,0,&x)!=RK_OK ||
       rk_emit_constant(&program,67.0/12.0,&factor)!=RK_OK) return 1;
    args[0]=x; args[1]=factor;
    if(rk_emit(&program,RK_MUL,args,2,&root)!=RK_OK ||
       rk_program_finish(&program,root)!=RK_OK ||
       rk_eval_batch(&program,RK_BACKEND_AUTO,smoots,3,1,3,NULL,0,feet,NULL)!=RK_OK)
        return 1;
    for(i=0;i<3;i++) printf("%g smoots = %.12g feet\n",smoots[i],feet[i]);
    printf("backend: %s\n",rk_kernel_name(program.kernel));
    return 0;
}
