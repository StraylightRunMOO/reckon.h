#include "reckon_typed.h"
#include <stdio.h>
#include <float.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    rk_t_instruction code[64];rk_t_program p;rk_t_value out;
    double rw[64],rp[]={3.0};sl_complex64 cw[64],cp[]={{4.0,-5.0}};
    const rk_t_param params[]={{"x",SL_DTYPE_F64,0},{"z",SL_DTYPE_COMPLEX_F64,0}};
    const char *expr="(x+2i)*z";
    CHECK(rk_t_compile_n(&p,code,64,expr,strlen(expr),params,2,NULL)==RK_OK);
    CHECK(p.code[p.root].dtype==SL_DTYPE_COMPLEX_F64);
    CHECK(rk_t_eval(&p,rp,1,cp,1,rw,64,cw,64,&out)==RK_OK);
    CHECK(out.c64.re==22.0 && out.c64.im==-7.0);
    expr="z/z";
    cp[0].re=DBL_MAX; cp[0].im=DBL_MAX;
    CHECK(rk_t_compile_n(&p,code,64,expr,strlen(expr),params,2,NULL)==RK_OK);
    CHECK(rk_t_eval(&p,rp,1,cp,1,rw,64,cw,64,&out)==RK_OK);
    CHECK(out.c64.re==1.0 && out.c64.im==0.0);
    cp[0].re=4.0; cp[0].im=-5.0;
    expr="abs(3+4i)+re(conj(z))+im(z)";
    CHECK(rk_t_compile_n(&p,code,64,expr,strlen(expr),params,2,NULL)==RK_OK);
    CHECK(rk_t_eval(&p,rp,1,cp,1,rw,64,cw,64,&out)==RK_OK && out.f64==4.0);
    expr="sqrt(complex(-4,-0.0))";
    CHECK(rk_t_compile_n(&p,code,64,expr,strlen(expr),NULL,0,NULL)==RK_OK);
    CHECK(rk_t_eval(&p,NULL,0,NULL,0,rw,64,cw,64,&out)==RK_OK && out.c64.im==-2.0);
    expr="-2^2+2^3^2";
    CHECK(rk_t_compile_n(&p,code,64,expr,strlen(expr),NULL,0,NULL)==RK_OK);
    CHECK(rk_t_eval(&p,NULL,0,NULL,0,rw,64,cw,64,&out)==RK_OK && out.f64==508.0);
    CHECK(rk_t_eval(&p,NULL,0,NULL,0,rw,0,cw,0,&out)==RK_ERR_CAPACITY);
    CHECK(rk_t_compile_n(&p,code,1,"3+2i",4,NULL,0,NULL)==RK_ERR_CAPACITY);
    CHECK(!p.ready);
    CHECK(rk_t_compile_n(&p,code,64,"3e+",3,NULL,0,NULL)==RK_ERR_SYNTAX);
    expr="exp(i*pi)";
    CHECK(rk_t_compile_n(&p,code,64,expr,strlen(expr),NULL,0,NULL)==RK_OK);
    CHECK(rk_t_eval(&p,NULL,0,NULL,0,rw,64,cw,64,&out)==RK_OK);
    CHECK(fabs(out.c64.re+1.0)<1e-14&&fabs(out.c64.im)<1e-14);
    expr="sqrt(-1)";
    CHECK(rk_t_compile_n(&p,code,64,expr,strlen(expr),NULL,0,NULL)==RK_OK);
    CHECK(rk_t_eval(&p,NULL,0,NULL,0,rw,64,cw,64,&out)==RK_OK&&isnan(out.f64));
    {
        unsigned k,j;uint32_t rng=1234567;char fuzz[48];
        const char alphabet[]="0123.ei+-*/^(),xz ";
        for(k=0;k<5000;k++) {
            size_t len=k%sizeof(fuzz);
            for(j=0;j<len;j++){rng=rng*1664525u+1013904223u;fuzz[j]=alphabet[rng%(sizeof(alphabet)-1)];}
            if(rk_t_compile_n(&p,code,64,fuzz,len,params,2,NULL)==RK_OK)
                CHECK(p.ready&&rk_t_eval(&p,rp,1,cp,1,rw,64,cw,64,&out)==RK_OK);
            else CHECK(!p.ready);
        }
    }
    puts("reckon typed SSA: complex arithmetic, promotion, precedence, capacity passed");return 0;
}

