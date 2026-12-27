#include "reckon.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>

void reckon_bench_native(const double *restrict input,double *restrict output,size_t n);
enum { N=262144, REPS=120, CP_REPS=150000, CAP=128 };
static double input[N], output[N];
static volatile double sink;
static double elapsed(clock_t start)
{
    return (double)(clock()-start)/(double)CLOCKS_PER_SEC;
}
static void report(const char *name,double seconds,size_t samples)
{
    printf("%-23s %10.3f ns/item %12.2f Mitem/s\n",
           name,seconds*1e9/(double)samples,(double)samples/seconds/1e6);
}
static int batch(const rk_program *p,rk_backend backend,const char *label)
{
    double scratch[CAP],seconds,sum=0.0;
    size_t i,j;
    clock_t t=clock();
    for(j=0;j<REPS;j++) {
        input[j]=(double)j*0.25;
        if(rk_eval_batch(p,backend,input,N,1,N,scratch,CAP,output,NULL)!=RK_OK) return 0;
        sum+=output[j];
    }
    seconds=elapsed(t);
    /* Compare all output values after timing; no claims without parity. */
    for(i=0;i<N;i++) if(output[i]!=input[i]*1.8+32.0) return 0;
    sink=sum;
    report(label,seconds,(size_t)N*REPS);
    return 1;
}
int main(void)
{
    const char *const variables[]={"x"};
    const rk_env env={variables,1,NULL,0};
    rk_instruction code[CAP];
    rk_program p;
    size_t i,j;
    double seconds,sum=0.0;
    clock_t start=clock();
    for(j=0;j<CP_REPS;j++) {
        if(rk_compile(&p,code,CAP,"x*(9/5)+32",&env,RK_FOLD_CONSTANTS,NULL)!=RK_OK)
            return 1;
        sum+=(double)p.count;
    }
    seconds=elapsed(start);
    sink=sum;
    printf("reckon %d.%d.%d | %d rows x %d repeats | process CPU time (clock)\n",
           RK_VERSION_MAJOR,RK_VERSION_MINOR,RK_VERSION_PATCH,N,REPS);
    report("compile affine",seconds,CP_REPS);
    for(i=0;i<N;i++) input[i]=(double)i*0.01-100.0;
    if(!batch(&p,RK_BACKEND_VM,"register VM") ||
       !batch(&p,RK_BACKEND_SPECIALIZED,"specialized affine")) return 1;
    start=clock();
    for(j=0;j<REPS;j++) {
        input[j]=(double)j*0.25;
        reckon_bench_native(input,output,N);
        sum+=output[j];
    }
    seconds=elapsed(start);
    for(i=0;i<N;i++) if(output[i]!=input[i]*1.8+32.0) return 1;
    sink=sum;
    report("direct C affine",seconds,(size_t)N*REPS);
    /* General expression throughput; verify against scalar libm. */
    if(rk_compile(&p,code,CAP,"sin(x)*exp(-abs(x)*0.01)",&env,0,NULL)!=RK_OK) return 1;
    {
        double scratch[CAP];
        start=clock();
        for(j=0;j<REPS;j++) {
            if(rk_eval_batch(&p,RK_BACKEND_AUTO,input,N,1,N,scratch,CAP,output,NULL)!=RK_OK)
                return 1;
            sum+=output[j];
        }
        seconds=elapsed(start);
        for(i=0;i<N;i++) {
            double expected=sin(input[i])*exp(-fabs(input[i])*0.01);
            if(fabs(output[i]-expected)>1e-14) return 1;
        }
        sink=sum;
        report("VM sin/exp",seconds,(size_t)N*REPS);
    }
    puts("correctness: OK");
    return 0;
}
