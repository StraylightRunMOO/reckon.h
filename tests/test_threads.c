#include "reckon.h"
#include <pthread.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { THREADS=4, RUNS=10000, CAP=64 };
typedef struct thread_job {
    const rk_program *program;
    unsigned id;
    int failed;
} thread_job;

static void *worker(void *arg)
{
    thread_job *job=arg;
    double workspace[CAP];
    unsigned i;
    for(i=0;i<RUNS;i++) {
        double x=(double)job->id+(double)i/10000.0, out;
        if(rk_eval(job->program,RK_BACKEND_VM,&x,1,workspace,CAP,&out)!=RK_OK ||
           fabs(out-(sin(x)+x*x))>1e-12) {
            job->failed=1;
            return NULL;
        }
    }
    return NULL;
}

int main(void)
{
    const char *const names[]={"x"};
    const rk_env env={names,1,NULL,0};
    rk_instruction code[CAP];
    rk_program program;
    pthread_t threads[THREADS];
    thread_job jobs[THREADS];
    unsigned i, launched=0;
    int failed=0;
    if(rk_compile(&program,code,CAP,"sin(x)+x*x",&env,0,NULL)!=RK_OK)
        return EXIT_FAILURE;
    for(i=0;i<THREADS;i++) {
        jobs[i].program=&program; jobs[i].id=i; jobs[i].failed=0;
        if(pthread_create(&threads[i],NULL,worker,&jobs[i])!=0) {
            failed=1; break;
        }
        launched++;
    }
    for(i=0;i<launched;i++) {
        if(pthread_join(threads[i],NULL)!=0) failed=1;
        else if(jobs[i].failed) failed=1;
    }
    if(failed) return EXIT_FAILURE;
    puts("reckon: concurrent immutable-plan evaluation OK");
    return EXIT_SUCCESS;
}
