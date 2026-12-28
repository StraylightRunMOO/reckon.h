#define RECKON_IMPLEMENTATION
#include "reckon.h"
#include <stdio.h>
#include <stdlib.h>
#include <float.h>
#include <string.h>
#include <math.h>
#include <locale.h>

#define CAP 512
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
static int close_enough(double a, double b)
{
    return fabs(a-b)<=1e-12*fmax(1.0,fabs(b));
}
static int parity(double a, double b)
{
    if (isnan(a)) return isnan(b);
    return a==b && (a!=0.0 || (!!signbit(a)==!!signbit(b)));
}
static rk_instruction ir[CAP];
static double scratch[CAP];
static rk_program p;
static const char *const names[]={"x","y","z"};
static const rk_env env={names,3,NULL,0};

static double calc(const char *s, const rk_env *e, const double *params,
                   size_t n, unsigned flags)
{
    rk_error err;
    double out=-999.0, other=0.0;
    CHECK(rk_compile(&p,ir,CAP,s,e,flags,&err)==RK_OK);
    CHECK(err.status==RK_OK && err.offset==strlen(s));
    CHECK(rk_eval(&p,RK_BACKEND_VM,params,n,scratch,CAP,&out)==RK_OK);
    CHECK(rk_eval(&p,RK_BACKEND_AUTO,params,n,scratch,CAP,&other)==RK_OK);
    CHECK(parity(out,other));
    return out;
}
static void bad(const char *s, rk_status expected)
{
    rk_error err;
    CHECK(rk_compile(&p,ir,CAP,s,&env,RK_FOLD_CONSTANTS,&err)==expected);
    CHECK(err.status==expected && err.offset<=strlen(s));
    CHECK(!p.ready);
}
static rk_status callback(const double *a,size_t n,double *out,void *ctx)
{
    unsigned *count=ctx;
    (*count)++;
    if(n!=2 || a[0]<0.0) return RK_ERR_CALLBACK;
    *out=a[0]*a[1]+10.0;
    return RK_OK;
}
static rk_status zero(const double *a,size_t n,double *out,void *ctx)
{
    (void)a; (void)ctx;
    if(n!=0) return RK_ERR_CALLBACK;
    *out=42.0;
    return RK_OK;
}
static void parser_tests(void)
{
    const double x[]={2.0,3.0,4.0};
    CHECK(calc("1 + 2 * (10 * 20)",NULL,NULL,0,0)==401.0);
    CHECK(calc("8/4/2",NULL,NULL,0,0)==1.0);
    CHECK(calc("2^3^2",NULL,NULL,0,0)==512.0);
    CHECK(calc("-2^2+2^-2",NULL,NULL,0,0)==-3.75);
    CHECK(calc("(-2)^2",NULL,NULL,0,0)==4.0);
    CHECK(calc(" \n\t +.25 + 2. + 1e-2 ",NULL,NULL,0,0)==2.26);
    CHECK(calc("x*y+z",&env,x,3,0)==10.0);
    CHECK(close_enough(calc("sin(pi/2)+cos(0)+log(e)",NULL,NULL,0,RK_FOLD_CONSTANTS),3.0));
    CHECK(calc("fma(2,3,4)+sqrt(4)+pow(2,3)+abs(-1)",NULL,NULL,0,0)==21.0);
    CHECK(calc("max(2,3)+min(2,3)+hypot(3,4)+7%3",NULL,NULL,0,0)==11.0);
    CHECK(close_enough(calc("expm1(1)+log1p(1)+log10(100)",NULL,NULL,0,0),
                       expm1(1.0)+log1p(1.0)+2.0));
    CHECK(close_enough(calc("atan2(1,1)+atan(1)+asin(1)+acos(0)",NULL,NULL,0,0),
                       1.5*3.14159265358979323846));
    CHECK(calc("ceil(1.2)+floor(1.9)+trunc(-1.5)+round(-1.5)",NULL,NULL,0,0)==0.0);
    CHECK(close_enough(calc("sinh(1)+cosh(1)+tanh(1)+tan(1)",NULL,NULL,0,0),
                       sinh(1.0)+cosh(1.0)+tanh(1.0)+tan(1.0)));
    CHECK(isnan(calc("sqrt(-1)",NULL,NULL,0,0)));
    CHECK(isinf(calc("1/0",NULL,NULL,0,0)));
    CHECK(signbit(calc("-0",NULL,NULL,0,0)));
    CHECK(calc("2+3*4",NULL,NULL,0,RK_FOLD_CONSTANTS)==14.0);
    CHECK(p.kernel==RK_KERNEL_CONSTANT);
    {
        size_t i,live=0;
        for(i=0;i<p.count;i++) live+=p.code[i].live;
        CHECK(live==1);
    }
    CHECK(calc("1e-310",NULL,NULL,0,0)>0.0);
    {
        const double delta=ldexp(1.0,-27);
        const double v[]={1.0+delta,0.,0.};
        CHECK(calc("x*(1-2^-27)-1",&env,v,3,RK_FOLD_CONSTANTS)==0.0);
        CHECK(calc("fma(x,1-2^-27,-1)",&env,v,3,RK_FOLD_CONSTANTS)==-delta*delta);
    }

    bad("",RK_ERR_SYNTAX); bad("1 2",RK_ERR_SYNTAX);
    bad("sin()",RK_ERR_ARITY); bad("pow(2,)",RK_ERR_SYNTAX);
    bad("pow(2)",RK_ERR_ARITY); bad("fma(1,2,3,4)",RK_ERR_ARITY);
    bad("unknown",RK_ERR_NAME); bad("tanx(1)",RK_ERR_NAME);
    bad("(1+2",RK_ERR_SYNTAX); bad("1+",RK_ERR_SYNTAX);
    bad(".",RK_ERR_SYNTAX); bad("1e+",RK_ERR_SYNTAX);
    bad("1e999",RK_ERR_RANGE); bad("1e-999",RK_ERR_RANGE);
    bad("x=2",RK_ERR_SYNTAX); bad("2x",RK_ERR_SYNTAX);
    {
        char deep[2*RK_MAX_PARSE_DEPTH+4];
        size_t i;
        for(i=0;i<RK_MAX_PARSE_DEPTH+1;i++) deep[i]='(';
        deep[i++]='1';
        for(;i<sizeof(deep)-1;i++) deep[i]=')';
        deep[i]='\0'; bad(deep,RK_ERR_DEPTH);
    }
    {
        const char raw[]={'1','+','2'};
        const char nul[]={'1','\0','2'};
        rk_error err;
        CHECK(rk_compile_n(&p,ir,CAP,raw,sizeof(raw),NULL,0,&err)==RK_OK);
        CHECK(rk_compile_n(&p,ir,CAP,nul,sizeof(nul),NULL,0,&err)==RK_ERR_SYNTAX);
        CHECK(rk_compile(&p,ir,1,"1+2",NULL,0,&err)==RK_ERR_CAPACITY);
        CHECK(!p.ready);
        CHECK(rk_compile(&p,ir,CAP,NULL,NULL,0,&err)==RK_ERR_ARGUMENT);
    }
}
static void builder_tests(void)
{
    rk_ref a,b,c,r,unused,args[2];
    unsigned calls=0;
    double x=42.0,out=-1.0;
    CHECK(rk_program_init(&p,ir,CAP,1,RK_FOLD_CONSTANTS)==RK_OK);
    CHECK(rk_emit_parameter(&p,0,&a)==RK_OK);
    CHECK(rk_emit_parameter(&p,1,&b)==RK_ERR_ARGUMENT);
    CHECK(rk_emit_constant(&p,67.0,&b)==RK_OK);
    CHECK(rk_emit_constant(&p,12.0,&c)==RK_OK);
    args[0]=b; args[1]=c;
    CHECK(rk_emit(&p,RK_DIV,args,2,&b)==RK_OK);
    args[0]=a; args[1]=b;
    CHECK(rk_emit_call(&p,callback,&calls,args,2,&unused)==RK_OK);
    CHECK(rk_emit(&p,RK_MUL,args,2,&r)==RK_OK);
    CHECK(rk_emit(&p,RK_MUL,args,1,&unused)==RK_ERR_ARITY);
    args[1]=RK_NO_REF;
    CHECK(rk_emit(&p,RK_ADD,args,2,&unused)==RK_ERR_ARGUMENT);
    CHECK(rk_program_finish(&p,r)==RK_OK);
    CHECK(p.kernel==RK_KERNEL_SCALE);
    CHECK(rk_emit_constant(&p,0.0,&unused)==RK_ERR_STATE);
    CHECK(rk_eval(&p,RK_BACKEND_SPECIALIZED,&x,1,NULL,0,&out)==RK_OK);
    CHECK(out==x*(67.0/12.0));
    CHECK(rk_eval(&p,RK_BACKEND_VM,&x,1,scratch,CAP,&out)==RK_OK);
    CHECK(calls==0);
    CHECK(rk_eval(&p,RK_BACKEND_VM,&x,1,NULL,0,&out)==RK_ERR_CAPACITY);
    CHECK(rk_eval(&p,RK_BACKEND_VM,&x,0,scratch,CAP,&out)==RK_ERR_ARGUMENT);
    CHECK(rk_eval(&p,RK_BACKEND_AUTO,&x,1,NULL,0,NULL)==RK_ERR_ARGUMENT);
}
static void callback_tests(void)
{
    const char *const n[]={"x","y"};
    unsigned calls=0;
    const rk_function f[]={{"myfun",2,callback,&calls},{"zero",0,zero,NULL}};
    const rk_env e={n,2,f,2};
    const double rows[]={2,3,4,5,-1,2,8,9};
    double result[4]={-1,-1,-1,-1};
    size_t completed;
    CHECK(rk_compile(&p,ir,CAP,"myfun(x,y)+zero()",&e,RK_FOLD_CONSTANTS,NULL)==RK_OK);
    CHECK(p.kernel==RK_KERNEL_NONE && calls==0);
    CHECK(rk_eval_batch(&p,RK_BACKEND_SPECIALIZED,rows,8,2,4,scratch,CAP,result,&completed)==RK_ERR_BACKEND);
    CHECK(rk_eval_batch(&p,RK_BACKEND_VM,rows,8,2,4,scratch,CAP,result,&completed)==RK_ERR_CALLBACK);
    CHECK(completed==2 && calls==3 && result[0]==58 && result[1]==72 && result[2]==-1);
    CHECK(rk_compile(&p,ir,CAP,"myfun(2,3)",&e,RK_FOLD_CONSTANTS,NULL)==RK_OK);
    CHECK(calls==3);
    CHECK(rk_eval(&p,RK_BACKEND_AUTO,rows,2,scratch,CAP,result)==RK_OK && calls==4);
}
static uint32_t rng=UINT32_C(0x5eedabba);
static uint32_t random_u32(void)
{
    rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; return rng;
}
static void parity_tests(void)
{
    const char *expr[]={"x","x*2.25","2.25*x","x+0","-0+x",
                        "3.5*x+4.25","4.25+x*3.5","42","x*x+y",
                        "sin(x)+atan2(y,z)","fma(x,y,z)"};
    double input[256*4], vm[256], fast[256];
    size_t e,i,j,done;
    for(i=0;i<256*4;i++) input[i]=((double)random_u32()/4294967296.0-0.5)*1000.0;
    input[0]=-0.0; input[4]=0.; input[8]=NAN; input[12]=INFINITY; input[16]=-INFINITY;
    input[20]=DBL_MAX; input[24]=DBL_MIN;
    for(e=0;e<sizeof(expr)/sizeof(expr[0]);e++) {
        for(j=0;j<2;j++) {
            CHECK(rk_compile(&p,ir,CAP,expr[e],&env,j?RK_FOLD_CONSTANTS:0,NULL)==RK_OK);
            CHECK(rk_eval_batch(&p,RK_BACKEND_VM,input,256*4,4,256,scratch,CAP,vm,&done)==RK_OK && done==256);
            CHECK(rk_eval_batch(&p,RK_BACKEND_AUTO,input,256*4,4,256,scratch,CAP,fast,&done)==RK_OK && done==256);
            for(i=0;i<256;i++) CHECK(parity(vm[i],fast[i]));
        }
    }
    CHECK(rk_eval_batch(&p,RK_BACKEND_AUTO,input,3,3,2,scratch,CAP,fast,&done)==RK_ERR_CAPACITY);
    CHECK(rk_eval_batch(&p,RK_BACKEND_AUTO,input,256*4,2,2,scratch,CAP,fast,&done)==RK_ERR_ARGUMENT);
    CHECK(rk_eval_batch(&p,RK_BACKEND_AUTO,input,SIZE_MAX,SIZE_MAX,2,scratch,CAP,fast,&done)==RK_ERR_RANGE);
    CHECK(rk_eval_batch(&p,RK_BACKEND_AUTO,NULL,0,0,0,NULL,0,NULL,&done)==RK_OK && done==0);
    CHECK(rk_compile(&p,ir,CAP,"7",NULL,0,NULL)==RK_OK);
    CHECK(rk_eval_batch(&p,RK_BACKEND_AUTO,NULL,0,0,256,NULL,0,fast,&done)==RK_OK);
    for(i=0;i<256;i++) CHECK(fast[i]==7.0);
}
/* Deterministic malformed input stress; no random inputs depend on locale. */
static void fuzz_smoke(void)
{
    const char alphabet[]="0123xyz+-*/^%(),. eE_!\t";
    unsigned i,j;
    char s[48];
    for(i=0;i<20000;i++) {
        unsigned n=random_u32()%(unsigned)sizeof(s);
        for(j=0;j<n;j++) s[j]=alphabet[random_u32()%(sizeof(alphabet)-1)];
        if(rk_compile_n(&p,ir,CAP,s,n,&env,0,NULL)==RK_OK) {
            double x[]={1.,2.,3.},o;
            CHECK(rk_eval(&p,RK_BACKEND_AUTO,x,3,scratch,CAP,&o)==RK_OK);
        }
    }
}
int main(void)
{
#ifdef RECKON_USE_RADIX
    CHECK(calc("2.5e-3 + .25",NULL,NULL,0,RK_FOLD_CONSTANTS)==0.2525);
    if(setlocale(LC_NUMERIC,"de_DE.UTF-8") || setlocale(LC_NUMERIC,"de_DE.utf8")) {
        CHECK(calc("1.25 + 2.5",NULL,NULL,0,RK_FOLD_CONSTANTS)==3.75);
        CHECK(setlocale(LC_NUMERIC,"C")!=NULL);
        puts("reckon: Radix decimal-comma locale test passed");
    }
#endif
    parser_tests(); builder_tests(); callback_tests(); parity_tests(); fuzz_smoke();
    puts("reckon: parser, IR, optimizer, VM, specialization, callbacks, fuzz smoke OK");
    return 0;
}
