/* Optional statically typed scalar SSA front end/evaluator.
 * SPDX-License-Identifier: MIT. Depends on Radix and Mathbits complex_ops.
 * No heap allocation; original reckon.h API and IR remain unchanged. */
#ifndef RECKON_TYPED_H
#define RECKON_TYPED_H
#include "reckon.h"
#include "radix.h"
#include "mathbits/complex_ops.h"
#include <math.h>
#include <string.h>
typedef enum rk_t_op {
    RK_T_CONST,RK_T_PARAM,RK_T_PROMOTE,RK_T_NEG,RK_T_ADD,RK_T_SUB,RK_T_MUL,
    RK_T_DIV,RK_T_POW,RK_T_ABS,RK_T_ARG,RK_T_RE,RK_T_IM,RK_T_CONJ,
    RK_T_SQRT,RK_T_EXP,RK_T_LOG,RK_T_SIN,RK_T_COS,RK_T_MAKE
} rk_t_op;
typedef struct rk_t_param {const char *name;mb_dtype dtype;size_t slot;} rk_t_param;
typedef union rk_t_value {double f64;mb_complex64 c64;} rk_t_value;
typedef struct rk_t_instruction {
    rk_t_op op;mb_dtype dtype;
    size_t slot,a,b; /* SSA references to prior instructions; slot in typed arena */
    rk_t_value constant;
} rk_t_instruction;
typedef struct rk_t_program {
    rk_t_instruction *code;
    size_t capacity,count,root,real_work,complex_work,real_params,complex_params;
    unsigned ready;
} rk_t_program;
typedef struct rk_t_parser_ {
    const char *s;size_t len,pos;
    const rk_t_param *params;size_t nparams;
    rk_t_program *p;rk_error error;
} rk_t_parser_;

static inline size_t rk_t_fail_(rk_t_parser_ *s,rk_status status)
{
    if(s->error.status==RK_OK) {s->error.status=status;s->error.offset=s->pos;}
    return SIZE_MAX;
}
static inline char rk_t_peek_(const rk_t_parser_ *s){return s->pos<s->len?s->s[s->pos]:'\0';}
static inline int rk_t_digit_(char c){return c>='0' && c<='9';}
static inline int rk_t_alpha_(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';}
static inline void rk_t_space_(rk_t_parser_ *s)
{
    while(s->pos<s->len) {
        char c=rk_t_peek_(s);
        if(c!=' '&&c!='\t'&&c!='\r'&&c!='\n')break;
        ++s->pos;
    }
}
static inline int rk_t_name_(const char *a,const char *b,size_t n)
{return a && strlen(a)==n && memcmp(a,b,n)==0;}
static inline size_t rk_t_emit_(rk_t_parser_ *s,rk_t_op op,mb_dtype dtype,
                               size_t a,size_t b,rk_t_value v)
{
    rk_t_program *p=s->p; rk_t_instruction *i;
    if(s->error.status!=RK_OK) return SIZE_MAX;
    if(p->count==p->capacity) return rk_t_fail_(s,RK_ERR_CAPACITY);
    i=&p->code[p->count];
    i->op=op;i->dtype=dtype;i->a=a;i->b=b;i->constant=v;
    i->slot=dtype==MB_DTYPE_F64?p->real_work++:p->complex_work++;
    return p->count++;
}
static inline size_t rk_t_promote_(rk_t_parser_ *s,size_t a)
{
    rk_t_value v={0};
    if(a==SIZE_MAX) return a;
    if(s->p->code[a].dtype==MB_DTYPE_COMPLEX_F64)return a;
    return rk_t_emit_(s,RK_T_PROMOTE,MB_DTYPE_COMPLEX_F64,a,0,v);
}
static inline size_t rk_t_binary_(rk_t_parser_ *s,rk_t_op op,size_t a,size_t b)
{
    rk_t_value v={0};mb_dtype dtype;
    if(a==SIZE_MAX || b==SIZE_MAX)return SIZE_MAX;
    dtype=MB_DTYPE_F64;
    if(s->p->code[a].dtype==MB_DTYPE_COMPLEX_F64 || s->p->code[b].dtype==MB_DTYPE_COMPLEX_F64) {
        a=rk_t_promote_(s,a);b=rk_t_promote_(s,b);dtype=MB_DTYPE_COMPLEX_F64;
    }
    return rk_t_emit_(s,op,dtype,a,b,v);
}
static inline size_t rk_t_expr_(rk_t_parser_ *s,unsigned min,unsigned depth);
static inline size_t rk_t_atom_(rk_t_parser_ *s,unsigned depth)
{
    rk_t_value v={0};size_t a,b,start,n,k;
    char c;mb_dtype type;
    if(depth>=RK_MAX_PARSE_DEPTH)return rk_t_fail_(s,RK_ERR_DEPTH);
    rk_t_space_(s);c=rk_t_peek_(s);start=s->pos;
    if(c=='+'||c=='-') {
        ++s->pos;a=rk_t_expr_(s,30,depth+1);
        if(a==SIZE_MAX || c=='+')return a;
        return rk_t_emit_(s,RK_T_NEG,s->p->code[a].dtype,a,0,v);
    }
    if(c=='(') {
        ++s->pos;a=rk_t_expr_(s,0,depth+1);rk_t_space_(s);
        if(rk_t_peek_(s)!=')')return rk_t_fail_(s,RK_ERR_SYNTAX);
        ++s->pos;return a;
    }
    if(rk_t_digit_(c)||c=='.') {
        radix_decimal d;radix_status rs;double x;
        rs=radix_scan(s->s+s->pos,s->len-s->pos,&d);
        if(rs!=RADIX_OK)return rk_t_fail_(s,rs==RADIX_LIMIT?RK_ERR_RANGE:RK_ERR_SYNTAX);
        rs=radix_decimal_f64(&d,&x);
        if(rs!=RADIX_OK)return rk_t_fail_(s,RK_ERR_RANGE);
        s->pos+=d.length;
        if(rk_t_peek_(s)=='i') {
            ++s->pos;v.c64.re=0.0;v.c64.im=x;type=MB_DTYPE_COMPLEX_F64;
        } else {v.f64=x;type=MB_DTYPE_F64;}
        return rk_t_emit_(s,RK_T_CONST,type,0,0,v);
    }
    if(!rk_t_alpha_(c))return rk_t_fail_(s,RK_ERR_SYNTAX);
    do{++s->pos;c=rk_t_peek_(s);}while(rk_t_alpha_(c)||rk_t_digit_(c));
    n=s->pos-start;rk_t_space_(s);
    if(rk_t_peek_(s)=='(') {
        static const struct {const char *name;rk_t_op op;unsigned real_result;} funcs[]={
            {"abs",RK_T_ABS,1},{"arg",RK_T_ARG,1},{"re",RK_T_RE,1},{"im",RK_T_IM,1},
            {"conj",RK_T_CONJ,0},{"sqrt",RK_T_SQRT,0},{"exp",RK_T_EXP,0},
            {"log",RK_T_LOG,0},{"sin",RK_T_SIN,0},{"cos",RK_T_COS,0}};
        ++s->pos;a=rk_t_expr_(s,0,depth+1);if(a==SIZE_MAX)return a;
        rk_t_space_(s);
        if(rk_t_name_("complex",s->s+start,n)) {
            if(rk_t_peek_(s)!=',')return rk_t_fail_(s,RK_ERR_ARITY);
            ++s->pos;b=rk_t_expr_(s,0,depth+1);if(b==SIZE_MAX)return b;
            if(s->p->code[a].dtype!=MB_DTYPE_F64 || s->p->code[b].dtype!=MB_DTYPE_F64)
                return rk_t_fail_(s,RK_ERR_ARGUMENT);
            rk_t_space_(s);if(rk_t_peek_(s)!=')')return rk_t_fail_(s,RK_ERR_SYNTAX);
            ++s->pos;return rk_t_emit_(s,RK_T_MAKE,MB_DTYPE_COMPLEX_F64,a,b,v);
        }
        if(rk_t_peek_(s)!=')')return rk_t_fail_(s,RK_ERR_ARITY);
        ++s->pos;
        for(k=0;k<sizeof(funcs)/sizeof(funcs[0]);k++)
            if(rk_t_name_(funcs[k].name,s->s+start,n))
                return rk_t_emit_(s,funcs[k].op,funcs[k].real_result?MB_DTYPE_F64:s->p->code[a].dtype,a,0,v);
        return rk_t_fail_(s,RK_ERR_NAME);
    }
    for(k=0;k<s->nparams;k++)if(rk_t_name_(s->params[k].name,s->s+start,n))
        return rk_t_emit_(s,RK_T_PARAM,s->params[k].dtype,s->params[k].slot,0,v);
    if(rk_t_name_("i",s->s+start,n)) {v.c64.re=0.0;v.c64.im=1.0;type=MB_DTYPE_COMPLEX_F64;}
    else if(rk_t_name_("pi",s->s+start,n)) {v.f64=3.14159265358979323846;type=MB_DTYPE_F64;}
    else if(rk_t_name_("e",s->s+start,n)) {v.f64=2.71828182845904523536;type=MB_DTYPE_F64;}
    else return rk_t_fail_(s,RK_ERR_NAME);
    return rk_t_emit_(s,RK_T_CONST,type,0,0,v);
}
static inline size_t rk_t_expr_(rk_t_parser_ *s,unsigned min,unsigned depth)
{
    size_t a,b;unsigned left,right;rk_t_op op;
    if(depth>=RK_MAX_PARSE_DEPTH)return rk_t_fail_(s,RK_ERR_DEPTH);
    a=rk_t_atom_(s,depth);if(a==SIZE_MAX)return a;
    for(;;) {
        rk_t_space_(s);
        switch(rk_t_peek_(s)) {
        case '+':op=RK_T_ADD;left=10;right=11;break;
        case '-':op=RK_T_SUB;left=10;right=11;break;
        case '*':op=RK_T_MUL;left=20;right=21;break;
        case '/':op=RK_T_DIV;left=20;right=21;break;
        case '^':op=RK_T_POW;left=40;right=40;break;
        default:return a;
        }
        if(left<min)return a;
        ++s->pos;b=rk_t_expr_(s,right,depth+1);if(b==SIZE_MAX)return b;
        a=rk_t_binary_(s,op,a,b);if(a==SIZE_MAX)return a;
    }
}
/* Compile byte-counted input into caller-owned normally aligned disjoint
 * storage. Source and parameter names borrowed only during compilation.
 * F64 and C64 parameter slots index separate caller value arrays.
 * On failure p is non-executable; error optional. Immutable after success.
 * Grammar: decimal, adjacent i suffix, pi/e/i, named parameters,
 * + - * / ^, parentheses, listed unary functions and complex(re,im).
 * F64 sqrt/log/pow remain real even for negative inputs: promote explicitly.
 * No callbacks, folding, JIT, or specialized kernels yet. */
static inline rk_status rk_t_compile_n(rk_t_program *p,rk_t_instruction *code,
                                        size_t cap,const char *src,size_t len,
                                        const rk_t_param *params,size_t nparams,
                                        rk_error *err)
{
    rk_t_parser_ s;size_t i,root;
    if(p) memset(p,0,sizeof(*p));
    if(!p||!code||!cap||cap>SIZE_MAX/sizeof(*code)||!src||(nparams&&!params)) {
        if(err){err->status=RK_ERR_ARGUMENT;err->offset=0;}return RK_ERR_ARGUMENT;
    }
    p->code=code;p->capacity=cap;
    s.s=src;s.len=len;s.pos=0;s.params=params;s.nparams=nparams;s.p=p;
    s.error.status=RK_OK;s.error.offset=0;
    for(i=0;i<nparams;i++) {
        size_t *count;
        if(!params[i].name || params[i].slot==SIZE_MAX ||
           (params[i].dtype!=MB_DTYPE_F64&&params[i].dtype!=MB_DTYPE_COMPLEX_F64)) {
            (void)rk_t_fail_(&s,RK_ERR_ARGUMENT);goto done;
        }
        count=params[i].dtype==MB_DTYPE_F64?&p->real_params:&p->complex_params;
        if(*count<=params[i].slot)*count=params[i].slot+1;
    }
    root=rk_t_expr_(&s,0,0);rk_t_space_(&s);
    if(root!=SIZE_MAX && s.pos!=len)(void)rk_t_fail_(&s,RK_ERR_SYNTAX);
    if(s.error.status==RK_OK && root!=SIZE_MAX){p->root=root;p->ready=1;s.error.offset=len;}
done:
    if(err)*err=s.error;
    return s.error.status;
}
static inline double rk_t_real_(rk_t_op op,double a,double b)
{
    switch(op) {
    case RK_T_NEG:return -a;case RK_T_ADD:return a+b;case RK_T_SUB:return a-b;
    case RK_T_MUL:return a*b;case RK_T_DIV:return a/b;case RK_T_POW:return pow(a,b);
    case RK_T_ABS:return fabs(a);case RK_T_ARG:return atan2(0.0,a);
    case RK_T_RE:case RK_T_CONJ:return a;case RK_T_IM:return 0.0;
    case RK_T_SQRT:return sqrt(a);case RK_T_EXP:return exp(a);case RK_T_LOG:return log(a);
    case RK_T_SIN:return sin(a);case RK_T_COS:return cos(a);default:return NAN;
    }
}
static inline mb_complex64 rk_t_complex_(rk_t_op op,mb_complex64 a,mb_complex64 b)
{
    switch(op) {
    case RK_T_NEG:a.re=-a.re;a.im=-a.im;return a;
    case RK_T_ADD:return mb_c64_add(a,b);case RK_T_SUB:return mb_c64_sub(a,b);
    case RK_T_MUL:return mb_c64_mul(a,b);case RK_T_DIV:return mb_c64_div(a,b);
    case RK_T_POW:return mb_c64_pow(a,b);case RK_T_CONJ:return mb_c64_conj(a);
    case RK_T_SQRT:return mb_c64_sqrt(a);case RK_T_EXP:return mb_c64_exp(a);
    case RK_T_LOG:return mb_c64_log(a);case RK_T_SIN:return mb_c64_sin(a);
    case RK_T_COS:return mb_c64_cos(a);default:a.re=NAN;a.im=NAN;return a;
    }
}
/* Execute trusted immutable compiled program. Parameters and two typed
 * workspace arrays are disjoint, normally aligned, caller-owned. Output
 * union selected by root dtype, unchanged on error. IEEE/libm behavior.
 * No heap allocation; concurrent evaluation uses distinct workspace. */
static inline rk_status rk_t_eval(const rk_t_program *p,const double *rp,size_t nrp,
                                   const mb_complex64 *cp,size_t ncp,double *rw,size_t nrw,
                                   mb_complex64 *cw,size_t ncw,rk_t_value *out)
{
    size_t j;
    if(!p||!p->ready||!out)return RK_ERR_ARGUMENT;
    if(nrp<p->real_params||ncp<p->complex_params||nrw<p->real_work||ncw<p->complex_work)
        return RK_ERR_CAPACITY;
    if((p->real_params&&!rp)||(p->complex_params&&!cp)||(p->real_work&&!rw)||(p->complex_work&&!cw))
        return RK_ERR_ARGUMENT;
    for(j=0;j<p->count;j++) {
        const rk_t_instruction *i=&p->code[j],*a,*b;double x=0.0,y=0.0;
        mb_complex64 z={0.0,0.0},w={0.0,0.0};
        if(i->op==RK_T_CONST) {
            if(i->dtype==MB_DTYPE_F64)rw[i->slot]=i->constant.f64;
            else cw[i->slot]=i->constant.c64;
            continue;
        }
        if(i->op==RK_T_PARAM) {
            if(i->dtype==MB_DTYPE_F64)rw[i->slot]=rp[i->a];
            else cw[i->slot]=cp[i->a];
            continue;
        }
        a=&p->code[i->a];
        if(i->op==RK_T_PROMOTE) {z.re=rw[a->slot];cw[i->slot]=z;continue;}
        if(i->op==RK_T_MAKE) {z.re=rw[a->slot];z.im=rw[p->code[i->b].slot];cw[i->slot]=z;continue;}
        if(a->dtype==MB_DTYPE_F64)x=rw[a->slot];else z=cw[a->slot];
        if(i->op>=RK_T_ADD && i->op<=RK_T_POW) {
            b=&p->code[i->b];
            if(b->dtype==MB_DTYPE_F64)y=rw[b->slot];else w=cw[b->slot];
        }
        if(i->dtype==MB_DTYPE_COMPLEX_F64)cw[i->slot]=rk_t_complex_(i->op,z,w);
        else if(a->dtype==MB_DTYPE_F64)rw[i->slot]=rk_t_real_(i->op,x,y);
        else {
            switch(i->op) {
            case RK_T_ABS:x=mb_c64_abs(z);break;case RK_T_ARG:x=mb_c64_arg(z);break;
            case RK_T_RE:x=z.re;break;case RK_T_IM:x=z.im;break;default:return RK_ERR_STATE;
            }
            rw[i->slot]=x;
        }
    }
    if(p->code[p->root].dtype==MB_DTYPE_F64)out->f64=rw[p->code[p->root].slot];
    else out->c64=cw[p->code[p->root].slot];
    return RK_OK;
}
#endif
