#include "reckon.h"
#include <stdio.h>

int main(int argc, char **argv)
{
    const char *const variables[]={"x","y"};
    const rk_env env={variables,2,NULL,0};
    const double params[]={3.0,4.0};
    rk_instruction code[256];
    double scratch[256], out;
    rk_program program;
    rk_error error;
    const char *expression=argc>1?argv[1]:"hypot(x,y) + sin(pi/2)";
    rk_status status=rk_compile(&program,code,256,expression,&env,
                                RK_FOLD_CONSTANTS,&error);
    size_t i;
    if (status!=RK_OK) {
        fprintf(stderr,"byte %zu: %s\n",error.offset,rk_status_string(status));
        return 1;
    }
    status=rk_eval(&program,RK_BACKEND_AUTO,params,2,scratch,256,&out);
    if (status!=RK_OK) {
        fprintf(stderr,"%s\n",rk_status_string(status)); return 1;
    }
    printf("%s = %.17g [x=3, y=4; %s]\n",expression,out,rk_kernel_name(program.kernel));
    for(i=0;i<program.count;i++) {
        const rk_instruction *n=&program.code[i];
        unsigned j;
        if(!n->live) continue;
        printf("r%zu = %s",i,rk_op_name(n->op));
        if(n->op==RK_CONST) printf(" %.17g",n->constant);
        else if(n->op==RK_PARAM) printf(" %zu",n->parameter);
        else for(j=0;j<n->argc;j++) printf(" r%zu",n->arg[j]);
        putchar('\n');
    }
    return 0;
}
