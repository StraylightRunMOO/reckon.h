/*
 * reckon.h -- a small numerical expression compiler for C.
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 StraylightRunMOO
 *
 * Define RECKON_IMPLEMENTATION in exactly one C99/C11 translation unit.
 * Link libm where required. No heap allocation, globals, or TLS.
 */
#ifndef RECKON_H_INCLUDED
#define RECKON_H_INCLUDED

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RK_VERSION_MAJOR 0
#define RK_VERSION_MINOR 1
#define RK_VERSION_PATCH 0
#define RK_MAX_ARITY 3
#define RK_MAX_PARSE_DEPTH 128
#define RK_NO_REF SIZE_MAX

typedef size_t rk_ref;

typedef enum rk_status {
    RK_OK = 0, RK_ERR_ARGUMENT, RK_ERR_CAPACITY, RK_ERR_SYNTAX,
    RK_ERR_NAME, RK_ERR_ARITY, RK_ERR_DEPTH, RK_ERR_RANGE,
    RK_ERR_STATE, RK_ERR_BACKEND, RK_ERR_CALLBACK
} rk_status;

typedef enum rk_op {
    RK_CONST, RK_PARAM, RK_NEG, RK_ADD, RK_SUB, RK_MUL, RK_DIV, RK_POW,
    RK_ABS, RK_SQRT, RK_EXP, RK_EXPM1, RK_LOG, RK_LOG1P, RK_LOG10,
    RK_SIN, RK_COS, RK_TAN, RK_ASIN, RK_ACOS, RK_ATAN, RK_ATAN2,
    RK_SINH, RK_COSH, RK_TANH, RK_FLOOR, RK_CEIL, RK_TRUNC, RK_ROUND,
    RK_MIN, RK_MAX, RK_HYPOT, RK_FMOD, RK_FMA, RK_CALL
} rk_op;

typedef enum rk_backend {
    RK_BACKEND_AUTO, RK_BACKEND_VM, RK_BACKEND_SPECIALIZED
} rk_backend;

typedef enum rk_kernel {
    RK_KERNEL_NONE, RK_KERNEL_CONSTANT, RK_KERNEL_PARAMETER,
    RK_KERNEL_SCALE, RK_KERNEL_OFFSET, RK_KERNEL_AFFINE
} rk_kernel;

/* Opt-in: evaluate builtin constant expressions when finalizing a program.
 * No callback folding, reassociation, approximate identities or implicit FMA.
 * Folding depends on the compilation floating-point environment. */
enum { RK_FOLD_CONSTANTS = 1u };

/* args points to argc contiguous doubles valid for the duration of this call.
 * Return RK_OK and write *out on success. ctx is borrowed, never freed by
 * reckon. Callbacks must be reentrant for concurrent evaluation. */
typedef rk_status (*rk_function_fn)(const double *args, size_t argc,
                                    double *out, void *ctx);

typedef struct rk_function {
    const char *name;
    unsigned arity;
    rk_function_fn fn;
    void *ctx;
} rk_function;

typedef struct rk_env {
    const char *const *variables; /* indexed parameter names, borrowed at compile */
    size_t variable_count;
    const rk_function *functions; /* borrowed at compile; fn/ctx copied into IR */
    size_t function_count;
} rk_env;

typedef struct rk_error {
    rk_status status;
    size_t offset; /* zero-based byte offset into source */
} rk_error;

/* Register SSA: instruction index is its output register. Operands precede
 * their consumer. After finish, inspect live instructions read-only. The ABI
 * is native, not a serialized bytecode format. */
typedef struct rk_instruction {
    rk_op op;
    unsigned argc;
    unsigned live;
    rk_ref arg[RK_MAX_ARITY];
    double constant;
    size_t parameter;
    rk_function_fn fn;
    void *ctx;
} rk_instruction;

typedef struct rk_program {
    rk_instruction *code;
    size_t count, capacity, parameter_count;
    rk_ref root;
    unsigned flags, ready;
    rk_kernel kernel;
    size_t kernel_param;
    double scale, offset;
    unsigned scale_left, offset_left;
} rk_program;

/* All program/storage/workspace pointers use ordinary C type alignment.
 * Storage is caller-owned, must outlive the program and must not overlap it,
 * arguments, workspaces, or outputs. Once finalized a program is immutable;
 * independent evaluations may share it with separate workspaces.
 * Builders mutate only non-finalized programs; rebuild via init. */
rk_status rk_program_init(rk_program *p, rk_instruction *storage,
                          size_t capacity, size_t parameter_count, unsigned flags);
rk_status rk_emit_constant(rk_program *p, double value, rk_ref *out);
rk_status rk_emit_parameter(rk_program *p, size_t slot, rk_ref *out);
/* Emit a builtin opcode (not CONST, PARAM or CALL). Args must contain exactly
 * argc valid, earlier register references. No retained args pointer. */
rk_status rk_emit(rk_program *p, rk_op op, const rk_ref *args, unsigned argc,
                  rk_ref *out);
rk_status rk_emit_call(rk_program *p, rk_function_fn fn, void *ctx,
                       const rk_ref *args, unsigned argc, rk_ref *out);
/* Optimize, mark reachable instructions and select a specialized backend.
 * Root must refer to an emitted register. Dead callbacks are not executed. */
rk_status rk_program_finish(rk_program *p, rk_ref root);

/* Compile an ASCII expression. Decimal literals use the C numeric locale unless RECKON_USE_RADIX is enabled in the implementation TU.
 * Source and env are borrowed only until return; callback contexts must
 * outlive evaluation. First matching name wins; user bindings override
 * builtin constants/functions in their respective namespaces. On failure
 * p is not executable. error may be NULL. No NUL terminator needed for _n. */
rk_status rk_compile_n(rk_program *p, rk_instruction *storage, size_t capacity,
                       const char *source, size_t length, const rk_env *env,
                       unsigned flags, rk_error *error);
rk_status rk_compile(rk_program *p, rk_instruction *storage, size_t capacity,
                     const char *source, const rk_env *env, unsigned flags,
                     rk_error *error);

/* Required number of doubles for the VM. Specialized execution needs none.
 * Returns zero for an unfinalized or NULL program. */
size_t rk_workspace_size(const rk_program *p);

/* Evaluate. params must contain at least parameter_count doubles, workspace
 * at least rk_workspace_size(p) doubles for VM execution. They and out must
 * not overlap. A zero-length array may be NULL. out is unchanged on error.
 * Domain / overflow behavior follows C floating point and libm (not statuses).
 * Explicit backend selection enables parity tests. AUTO prefers specialized
 * kernels, otherwise VM. SPECIALIZED returns RK_ERR_BACKEND if unavailable. */
rk_status rk_eval(const rk_program *p, rk_backend backend,
                  const double *params, size_t param_count,
                  double *workspace, size_t workspace_count, double *out);

/* Row-major batch evaluation. row_stride is in doubles, >= parameter_count.
 * input_count bounds input; output has rows doubles. All arrays disjoint.
 * A single workspace is reused. completed (optional) receives successfully
 * written rows, including a partial prefix on callback failure. For zero
 * parameters input may be NULL; for zero rows no buffers are dereferenced.
 * Allocation-free, no internal threads. */
rk_status rk_eval_batch(const rk_program *p, rk_backend backend,
                        const double *input, size_t input_count,
                        size_t row_stride, size_t rows,
                        double *workspace, size_t workspace_count,
                        double *output, size_t *completed);

/* Read-only diagnostic names, valid for static program lifetime. */
const char *rk_status_string(rk_status status);
const char *rk_op_name(rk_op op);
const char *rk_kernel_name(rk_kernel kernel);

#ifdef __cplusplus
}
#endif
#endif /* RECKON_H_INCLUDED */

#if defined(RECKON_IMPLEMENTATION) && !defined(RECKON_IMPLEMENTATION_INCLUDED)
#define RECKON_IMPLEMENTATION_INCLUDED
#ifdef RECKON_USE_RADIX
#include "radix.h"
#endif
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

static unsigned rk_arity_(rk_op op)
{
    switch (op) {
    case RK_NEG: case RK_ABS: case RK_SQRT: case RK_EXP: case RK_EXPM1:
    case RK_LOG: case RK_LOG1P: case RK_LOG10: case RK_SIN: case RK_COS:
    case RK_TAN: case RK_ASIN: case RK_ACOS: case RK_ATAN: case RK_SINH:
    case RK_COSH: case RK_TANH: case RK_FLOOR: case RK_CEIL: case RK_TRUNC:
    case RK_ROUND: return 1;
    case RK_ADD: case RK_SUB: case RK_MUL: case RK_DIV: case RK_POW:
    case RK_ATAN2: case RK_MIN: case RK_MAX: case RK_HYPOT: case RK_FMOD:
        return 2;
    case RK_FMA: return 3;
    default: return 0;
    }
}

static double rk_math_(rk_op op, double a, double b, double c)
{
    switch (op) {
    case RK_NEG: return -a;
    case RK_ADD: return a+b;
    case RK_SUB: return a-b;
    case RK_MUL: return a*b;
    case RK_DIV: return a/b;
    case RK_POW: return pow(a,b);
    case RK_ABS: return fabs(a);
    case RK_SQRT: return sqrt(a);
    case RK_EXP: return exp(a);
    case RK_EXPM1: return expm1(a);
    case RK_LOG: return log(a);
    case RK_LOG1P: return log1p(a);
    case RK_LOG10: return log10(a);
    case RK_SIN: return sin(a);
    case RK_COS: return cos(a);
    case RK_TAN: return tan(a);
    case RK_ASIN: return asin(a);
    case RK_ACOS: return acos(a);
    case RK_ATAN: return atan(a);
    case RK_ATAN2: return atan2(a,b);
    case RK_SINH: return sinh(a);
    case RK_COSH: return cosh(a);
    case RK_TANH: return tanh(a);
    case RK_FLOOR: return floor(a);
    case RK_CEIL: return ceil(a);
    case RK_TRUNC: return trunc(a);
    case RK_ROUND: return round(a);
    case RK_MIN: return fmin(a,b);
    case RK_MAX: return fmax(a,b);
    case RK_HYPOT: return hypot(a,b);
    case RK_FMOD: return fmod(a,b);
    case RK_FMA: return fma(a,b,c);
    default: return NAN;
    }
}

rk_status rk_program_init(rk_program *p, rk_instruction *storage,
                          size_t capacity, size_t parameter_count, unsigned flags)
{
    if (!p) return RK_ERR_ARGUMENT;
    *p=(rk_program){0};
    p->root = RK_NO_REF;
    if (!storage || !capacity || capacity > SIZE_MAX/sizeof(*storage) ||
        (flags & ~(unsigned)RK_FOLD_CONSTANTS)) return RK_ERR_ARGUMENT;
    p->code=storage; p->capacity=capacity;
    p->parameter_count=parameter_count; p->flags=flags;
    return RK_OK;
}

static rk_status rk_push_(rk_program *p, const rk_instruction *n, rk_ref *out)
{
    if (!p || !out || !p->code) return RK_ERR_ARGUMENT;
    if (p->ready) return RK_ERR_STATE;
    if (p->count >= p->capacity) return RK_ERR_CAPACITY;
    p->code[p->count]=*n;
    *out=p->count++;
    return RK_OK;
}

rk_status rk_emit_constant(rk_program *p, double value, rk_ref *out)
{
    rk_instruction n = {0};
    n.op=RK_CONST; n.constant=value;
    return rk_push_(p,&n,out);
}

rk_status rk_emit_parameter(rk_program *p, size_t slot, rk_ref *out)
{
    rk_instruction n = {0};
    if (!p || slot>=p->parameter_count) return RK_ERR_ARGUMENT;
    n.op=RK_PARAM; n.parameter=slot;
    return rk_push_(p,&n,out);
}

static rk_status rk_args_(rk_program *p, const rk_ref *args, unsigned argc,
                          rk_instruction *n)
{
    unsigned i;
    if (!p || (argc && !args) || argc>RK_MAX_ARITY) return RK_ERR_ARGUMENT;
    n->argc=argc;
    for (i=0;i<argc;i++) {
        if (args[i]>=p->count) return RK_ERR_ARGUMENT;
        n->arg[i]=args[i];
    }
    return RK_OK;
}

rk_status rk_emit(rk_program *p, rk_op op, const rk_ref *args,
                  unsigned argc, rk_ref *out)
{
    rk_instruction n = {0};
    rk_status s;
    unsigned arity=rk_arity_(op);
    if (!arity) return RK_ERR_ARGUMENT;
    if (arity!=argc) return RK_ERR_ARITY;
    n.op=op;
    s=rk_args_(p,args,argc,&n);
    return s==RK_OK ? rk_push_(p,&n,out) : s;
}

rk_status rk_emit_call(rk_program *p, rk_function_fn fn, void *ctx,
                       const rk_ref *args, unsigned argc, rk_ref *out)
{
    rk_instruction n = {0};
    rk_status s;
    if (!fn) return RK_ERR_ARGUMENT;
    if (argc>RK_MAX_ARITY) return RK_ERR_ARITY;
    n.op=RK_CALL; n.fn=fn; n.ctx=ctx;
    s=rk_args_(p,args,argc,&n);
    return s==RK_OK ? rk_push_(p,&n,out) : s;
}

/* Recognize literal + expression and expression + literal (and MUL).
 * Store operand orientation rather than silently commuting operations. */
static int rk_literal_pair_(const rk_program *p, const rk_instruction *n,
                             rk_ref *rest, double *constant, unsigned *left)
{
    const rk_instruction *a=&p->code[n->arg[0]];
    const rk_instruction *b=&p->code[n->arg[1]];
    if (a->op==RK_CONST) {
        *rest=n->arg[1]; *constant=a->constant; *left=1; return 1;
    }
    if (b->op==RK_CONST) {
        *rest=n->arg[0]; *constant=b->constant; *left=0; return 1;
    }
    return 0;
}

static void rk_select_(rk_program *p)
{
    const rk_instruction *r=&p->code[p->root];
    rk_ref rest;
    p->kernel=RK_KERNEL_NONE;
    if (r->op==RK_CONST) {
        p->kernel=RK_KERNEL_CONSTANT; p->offset=r->constant; return;
    }
    if (r->op==RK_PARAM) {
        p->kernel=RK_KERNEL_PARAMETER; p->kernel_param=r->parameter; return;
    }
    if (r->op==RK_ADD && rk_literal_pair_(p,r,&rest,&p->offset,&p->offset_left)) {
        r=&p->code[rest];
        if (r->op==RK_PARAM) {
            p->kernel=RK_KERNEL_OFFSET; p->kernel_param=r->parameter; return;
        }
        if (r->op==RK_MUL &&
            rk_literal_pair_(p,r,&rest,&p->scale,&p->scale_left) &&
            p->code[rest].op==RK_PARAM) {
            p->kernel=RK_KERNEL_AFFINE;
            p->kernel_param=p->code[rest].parameter; return;
        }
    }
    r=&p->code[p->root];
    if (r->op==RK_MUL &&
        rk_literal_pair_(p,r,&rest,&p->scale,&p->scale_left) &&
        p->code[rest].op==RK_PARAM) {
        p->kernel=RK_KERNEL_SCALE; p->kernel_param=p->code[rest].parameter;
    }
}

rk_status rk_program_finish(rk_program *p, rk_ref root)
{
    size_t i;
    if (!p || !p->code || root>=p->count) return RK_ERR_ARGUMENT;
    if (p->ready) return RK_ERR_STATE;
    p->root=root;
    /* Mark reachability before folding: never evaluate dead nodes/callbacks. */
    for (i=0;i<p->count;i++) p->code[i].live=0;
    p->code[root].live=1;
    for (i=p->count;i>0;i--) {
        rk_instruction *n=&p->code[i-1];
        unsigned j;
        if (n->live) for (j=0;j<n->argc;j++) p->code[n->arg[j]].live=1;
    }
    if (p->flags & RK_FOLD_CONSTANTS) {
        for (i=0;i<p->count;i++) {
            rk_instruction *n=&p->code[i];
            unsigned j;
            double a[RK_MAX_ARITY]={0.0,0.0,0.0};
            if (!n->live || !rk_arity_(n->op)) continue;
            for (j=0;j<n->argc;j++) {
                const rk_instruction *v=&p->code[n->arg[j]];
                if (v->op!=RK_CONST) break;
                a[j]=v->constant;
            }
            if (j==n->argc) {
                n->constant=rk_math_(n->op,a[0],a[1],a[2]);
                n->op=RK_CONST; n->argc=0;
            }
        }
        for (i=0;i<p->count;i++) p->code[i].live=0;
        p->code[root].live=1;
        for (i=p->count;i>0;i--) {
            rk_instruction *n=&p->code[i-1];
            unsigned j;
            if (n->live) for (j=0;j<n->argc;j++) p->code[n->arg[j]].live=1;
        }
    }
    rk_select_(p);
    p->ready=1;
    return RK_OK;
}

typedef struct rk_builtin_ { const char *name; rk_op op; } rk_builtin_;
static const rk_builtin_ rk_builtins_[] = {
    {"abs",RK_ABS},{"sqrt",RK_SQRT},{"exp",RK_EXP},{"expm1",RK_EXPM1},
    {"log",RK_LOG},{"ln",RK_LOG},{"log1p",RK_LOG1P},{"log10",RK_LOG10},
    {"sin",RK_SIN},{"cos",RK_COS},{"tan",RK_TAN},{"asin",RK_ASIN},
    {"acos",RK_ACOS},{"atan",RK_ATAN},{"atan2",RK_ATAN2},{"sinh",RK_SINH},
    {"cosh",RK_COSH},{"tanh",RK_TANH},{"floor",RK_FLOOR},{"ceil",RK_CEIL},
    {"trunc",RK_TRUNC},{"round",RK_ROUND},{"min",RK_MIN},{"max",RK_MAX},
    {"hypot",RK_HYPOT},{"fmod",RK_FMOD},{"pow",RK_POW},{"fma",RK_FMA}
};

typedef struct rk_parser_ {
    rk_program *p;
    const rk_env *env;
    const char *src;
    size_t len, pos, where;
    rk_status status;
} rk_parser_;

static int rk_digit_(char c) { return c>='0' && c<='9'; }
static int rk_alpha_(char c)
{
    return (c>='A' && c<='Z') || (c>='a' && c<='z') || c=='_';
}
static char rk_peek_(const rk_parser_ *s)
{
    return s->pos<s->len ? s->src[s->pos] : '\0';
}
static void rk_space_(rk_parser_ *s)
{
    while (s->pos<s->len) {
        char c=s->src[s->pos];
        if (c!=' ' && c!='\t' && c!='\r' && c!='\n' && c!='\v' && c!='\f') break;
        s->pos++;
    }
}
static rk_ref rk_fail_(rk_parser_ *s, rk_status status, size_t where)
{
    if (s->status==RK_OK) { s->status=status; s->where=where; }
    return RK_NO_REF;
}
static rk_ref rk_emit_result_(rk_parser_ *s, rk_status status, rk_ref r)
{
    return status==RK_OK ? r : rk_fail_(s,status,s->pos);
}
static int rk_name_(const char *str, const char *p, size_t len)
{
    return str && strlen(str)==len && memcmp(str,p,len)==0;
}
static rk_ref rk_expr_(rk_parser_ *s, unsigned min_bp, unsigned depth);

static rk_ref rk_number_(rk_parser_ *s)
{
    /* Keep lexical boundaries and diagnostic offsets identical in both modes. */
#ifndef RECKON_USE_RADIX
    char buf[128], *end=NULL;
#endif
    size_t start=s->pos, n, digits=0;
    double value;
    rk_ref r=RK_NO_REF;
    rk_status status;
    while (rk_digit_(rk_peek_(s))) { s->pos++; digits++; }
    if (rk_peek_(s)=='.') {
        s->pos++;
        while (rk_digit_(rk_peek_(s))) { s->pos++; digits++; }
    }
    if (!digits) return rk_fail_(s,RK_ERR_SYNTAX,start);
    if (rk_peek_(s)=='e' || rk_peek_(s)=='E') {
        s->pos++;
        if (rk_peek_(s)=='+' || rk_peek_(s)=='-') s->pos++;
        if (!rk_digit_(rk_peek_(s))) return rk_fail_(s,RK_ERR_SYNTAX,s->pos);
        while (rk_digit_(rk_peek_(s))) s->pos++;
    }
    n=s->pos-start;
#ifdef RECKON_USE_RADIX
    {
        radix_status rs;
        if (n>=128u) return rk_fail_(s,RK_ERR_RANGE,start);
        rs=radix_parse_f64(s->src+start,n,&value);
        if (rs!=RADIX_OK)
            return rk_fail_(s,rs==RADIX_OVERFLOW || rs==RADIX_UNDERFLOW ||
                            rs==RADIX_LIMIT ? RK_ERR_RANGE : RK_ERR_SYNTAX,start);
    }
#else
    if (n>=sizeof(buf)) return rk_fail_(s,RK_ERR_RANGE,start);
    memcpy(buf,s->src+start,n); buf[n]='\0';
    errno=0; value=strtod(buf,&end);
    if (end!=buf+n) return rk_fail_(s,RK_ERR_SYNTAX,start);
    if (!isfinite(value) || (errno==ERANGE && value==0.0))
        return rk_fail_(s,RK_ERR_RANGE,start);
#endif
    status=rk_emit_constant(s->p,value,&r);
    return rk_emit_result_(s,status,r);
}

static rk_ref rk_identifier_(rk_parser_ *s, unsigned depth)
{
    size_t start=s->pos, len, i;
    rk_ref r=RK_NO_REF;
    rk_status status;
    rk_op op=RK_CONST;
    const rk_function *fn=NULL;
    do { s->pos++; } while (rk_alpha_(rk_peek_(s)) || rk_digit_(rk_peek_(s)));
    len=s->pos-start;
    rk_space_(s);
    if (rk_peek_(s)=='(') {
        rk_ref args[RK_MAX_ARITY]={0,0,0};
        unsigned argc=0, expected=0;
        if (s->env) for (i=0;i<s->env->function_count;i++) {
            const rk_function *f=&s->env->functions[i];
            if (rk_name_(f->name,s->src+start,len)) { fn=f; break; }
        }
        if (fn) {
            if (!fn->fn || fn->arity>RK_MAX_ARITY)
                return rk_fail_(s,RK_ERR_ARGUMENT,start);
            expected=fn->arity;
        } else {
            for (i=0;i<sizeof(rk_builtins_)/sizeof(rk_builtins_[0]);i++)
                if (rk_name_(rk_builtins_[i].name,s->src+start,len)) {
                    op=rk_builtins_[i].op; break;
                }
            expected=rk_arity_(op);
            if (!expected) return rk_fail_(s,RK_ERR_NAME,start);
        }
        s->pos++; rk_space_(s);
        if (rk_peek_(s)!=')') for (;;) {
            if (argc>=RK_MAX_ARITY) return rk_fail_(s,RK_ERR_ARITY,s->pos);
            args[argc]=rk_expr_(s,0,depth+1);
            if (args[argc++]==RK_NO_REF) return RK_NO_REF;
            rk_space_(s);
            if (rk_peek_(s)!=',') break;
            s->pos++; rk_space_(s);
        }
        if (rk_peek_(s)!=')') return rk_fail_(s,RK_ERR_SYNTAX,s->pos);
        s->pos++;
        if (argc!=expected) return rk_fail_(s,RK_ERR_ARITY,start);
        status=fn ? rk_emit_call(s->p,fn->fn,fn->ctx,args,argc,&r)
                  : rk_emit(s->p,op,args,argc,&r);
        return rk_emit_result_(s,status,r);
    }
    if (s->env) for (i=0;i<s->env->variable_count;i++)
        if (rk_name_(s->env->variables[i],s->src+start,len)) {
            status=rk_emit_parameter(s->p,i,&r);
            return rk_emit_result_(s,status,r);
        }
    if (rk_name_("pi",s->src+start,len))
        status=rk_emit_constant(s->p,3.1415926535897932384626433832795,&r);
    else if (rk_name_("e",s->src+start,len))
        status=rk_emit_constant(s->p,2.7182818284590452353602874713527,&r);
    else return rk_fail_(s,RK_ERR_NAME,start);
    return rk_emit_result_(s,status,r);
}

/* Pratt/precedence-climbing parser. Power is right-associative and binds
 * tighter than unary sign: -2^2 == -(2^2); 2^-2 == 2^(-2). */
static rk_ref rk_expr_(rk_parser_ *s, unsigned min_bp, unsigned depth)
{
    rk_ref left, r=RK_NO_REF;
    rk_status status;
    char c;
    if (depth>=RK_MAX_PARSE_DEPTH) return rk_fail_(s,RK_ERR_DEPTH,s->pos);
    rk_space_(s); c=rk_peek_(s);
    if (c=='+' || c=='-') {
        s->pos++;
        left=rk_expr_(s,30u,depth+1);
        if (left==RK_NO_REF) return left;
        if (c=='-') {
            status=rk_emit(s->p,RK_NEG,&left,1,&r);
            left=rk_emit_result_(s,status,r);
        }
    } else if (c=='(') {
        s->pos++;
        left=rk_expr_(s,0,depth+1);
        if (left==RK_NO_REF) return left;
        rk_space_(s);
        if (rk_peek_(s)!=')') return rk_fail_(s,RK_ERR_SYNTAX,s->pos);
        s->pos++;
    } else if (rk_digit_(c) || c=='.') left=rk_number_(s);
    else if (rk_alpha_(c)) left=rk_identifier_(s,depth);
    else return rk_fail_(s,RK_ERR_SYNTAX,s->pos);
    if (left==RK_NO_REF) return left;
    for (;;) {
        unsigned lbp, rbp;
        rk_op op;
        rk_ref args[2];
        rk_space_(s); c=rk_peek_(s);
        switch(c) {
        case '+': op=RK_ADD; lbp=10; rbp=11; break;
        case '-': op=RK_SUB; lbp=10; rbp=11; break;
        case '*': op=RK_MUL; lbp=20; rbp=21; break;
        case '/': op=RK_DIV; lbp=20; rbp=21; break;
        case '%': op=RK_FMOD; lbp=20; rbp=21; break;
        case '^': op=RK_POW; lbp=40; rbp=40; break;
        default: return left;
        }
        if (lbp<min_bp) return left;
        s->pos++;
        args[0]=left; args[1]=rk_expr_(s,rbp,depth+1);
        if (args[1]==RK_NO_REF) return RK_NO_REF;
        status=rk_emit(s->p,op,args,2,&r);
        left=rk_emit_result_(s,status,r);
        if (left==RK_NO_REF) return left;
    }
}

rk_status rk_compile_n(rk_program *p, rk_instruction *storage, size_t capacity,
                       const char *source, size_t length, const rk_env *env,
                       unsigned flags, rk_error *error)
{
    rk_parser_ s = {0};
    rk_status status=rk_program_init(p,storage,capacity,env?env->variable_count:0,flags);
    rk_ref root;
    if (status!=RK_OK || !source ||
        (env && ((env->variable_count && !env->variables) ||
                 (env->function_count && !env->functions)))) {
        if (error) { error->status=RK_ERR_ARGUMENT; error->offset=0; }
        return RK_ERR_ARGUMENT;
    }
    s.p=p; s.env=env; s.src=source; s.len=length; s.status=RK_OK;
    root=rk_expr_(&s,0,0);
    rk_space_(&s);
    if (root!=RK_NO_REF && s.pos!=s.len) rk_fail_(&s,RK_ERR_SYNTAX,s.pos);
    status=s.status;
    if (status==RK_OK) status=rk_program_finish(p,root);
    if (error) { error->status=status; error->offset=status==RK_OK?length:s.where; }
    return status;
}

rk_status rk_compile(rk_program *p, rk_instruction *storage, size_t capacity,
                     const char *source, const rk_env *env, unsigned flags,
                     rk_error *error)
{
    return rk_compile_n(p,storage,capacity,source,source?strlen(source):0,
                        env,flags,error);
}

size_t rk_workspace_size(const rk_program *p)
{
    return p && p->ready ? p->count : 0;
}

static rk_status rk_choose_(const rk_program *p, rk_backend backend, int *special)
{
    if (!p || !p->ready || !p->code) return RK_ERR_STATE;
    if (backend!=RK_BACKEND_VM && backend!=RK_BACKEND_AUTO &&
        backend!=RK_BACKEND_SPECIALIZED) return RK_ERR_ARGUMENT;
    *special=backend!=RK_BACKEND_VM && p->kernel!=RK_KERNEL_NONE;
    return backend==RK_BACKEND_SPECIALIZED && !*special ? RK_ERR_BACKEND : RK_OK;
}

static rk_status rk_vm_(const rk_program *p, const double *params,
                        double *w, double *out)
{
    size_t i;
    for (i=0;i<p->count;i++) {
        const rk_instruction *n=&p->code[i];
        double a[RK_MAX_ARITY]={0.0,0.0,0.0};
        unsigned j;
        if (!n->live) continue;
        if (n->op==RK_CONST) { w[i]=n->constant; continue; }
        if (n->op==RK_PARAM) { w[i]=params[n->parameter]; continue; }
        for (j=0;j<n->argc;j++) a[j]=w[n->arg[j]];
        if (n->op==RK_CALL) {
            rk_status status=n->fn(a,n->argc,&w[i],n->ctx);
            if (status!=RK_OK) return status;
        } else w[i]=rk_math_(n->op,a[0],a[1],a[2]);
    }
    *out=w[p->root];
    return RK_OK;
}

static double rk_scale_(const rk_program *p,double x)
{
    return p->scale_left ? p->scale*x : x*p->scale;
}
static double rk_offset_(const rk_program *p,double x)
{
    return p->offset_left ? p->offset+x : x+p->offset;
}
static double rk_special_(const rk_program *p,const double *params)
{
    switch(p->kernel) {
    case RK_KERNEL_CONSTANT: return p->offset;
    case RK_KERNEL_PARAMETER: return params[p->kernel_param];
    case RK_KERNEL_SCALE: return rk_scale_(p,params[p->kernel_param]);
    case RK_KERNEL_OFFSET: return rk_offset_(p,params[p->kernel_param]);
    case RK_KERNEL_AFFINE: return rk_offset_(p,rk_scale_(p,params[p->kernel_param]));
    default: return NAN;
    }
}

rk_status rk_eval(const rk_program *p, rk_backend backend,
                  const double *params, size_t param_count,
                  double *workspace, size_t workspace_count, double *out)
{
    int special;
    rk_status s=rk_choose_(p,backend,&special);
    if (s!=RK_OK) return s;
    if (!out || param_count<p->parameter_count ||
        (p->parameter_count && !params)) return RK_ERR_ARGUMENT;
    if (special) { *out=rk_special_(p,params); return RK_OK; }
    if (!workspace || workspace_count<p->count) return RK_ERR_CAPACITY;
    return rk_vm_(p,params,workspace,out);
}

rk_status rk_eval_batch(const rk_program *p, rk_backend backend,
                        const double *input, size_t input_count,
                        size_t row_stride, size_t rows,
                        double *workspace, size_t workspace_count,
                        double *output, size_t *completed)
{
    size_t i, slot;
    int special;
    rk_status s;
    if (completed) *completed=0;
    s=rk_choose_(p,backend,&special);
    if (s!=RK_OK) return s;
    if (!rows) return RK_OK;
    if (!output || rows>SIZE_MAX/sizeof(double)) return RK_ERR_ARGUMENT;
    if (p->parameter_count) {
        size_t last;
        if (!input || row_stride<p->parameter_count) return RK_ERR_ARGUMENT;
        if (rows-1>(SIZE_MAX-p->parameter_count)/row_stride) return RK_ERR_RANGE;
        last=(rows-1)*row_stride+p->parameter_count;
        if (last>SIZE_MAX/sizeof(double)) return RK_ERR_RANGE;
        if (last>input_count) return RK_ERR_CAPACITY;
    }
    if (!special && (!workspace || workspace_count<p->count)) return RK_ERR_CAPACITY;
    if (special) {
        slot=p->kernel_param;
        /* Dispatch once per batch: compilers can vectorize the inner loops.
         * No FMA is implied; build with contraction disabled for VM parity. */
        switch(p->kernel) {
        case RK_KERNEL_CONSTANT:
            for (i=0;i<rows;i++) output[i]=p->offset;
            break;
        case RK_KERNEL_PARAMETER:
            for (i=0;i<rows;i++) output[i]=input[i*row_stride+slot];
            break;
        case RK_KERNEL_SCALE:
            for (i=0;i<rows;i++) output[i]=rk_scale_(p,input[i*row_stride+slot]);
            break;
        case RK_KERNEL_OFFSET:
            for (i=0;i<rows;i++) output[i]=rk_offset_(p,input[i*row_stride+slot]);
            break;
        case RK_KERNEL_AFFINE:
            for (i=0;i<rows;i++) output[i]=rk_offset_(p,rk_scale_(p,input[i*row_stride+slot]));
            break;
        default: return RK_ERR_BACKEND;
        }
    } else for (i=0;i<rows;i++) {
        const double *row=p->parameter_count?input+i*row_stride:NULL;
        s=rk_vm_(p,row,workspace,output+i);
        if (s!=RK_OK) { if (completed) *completed=i; return s; }
    }
    if (completed) *completed=rows;
    return RK_OK;
}

const char *rk_status_string(rk_status s)
{
    switch(s) {
    case RK_OK:return "ok"; case RK_ERR_ARGUMENT:return "invalid argument";
    case RK_ERR_CAPACITY:return "insufficient capacity";
    case RK_ERR_SYNTAX:return "syntax error"; case RK_ERR_NAME:return "unknown name";
    case RK_ERR_ARITY:return "wrong arity"; case RK_ERR_DEPTH:return "nesting limit";
    case RK_ERR_RANGE:return "range error"; case RK_ERR_STATE:return "invalid state";
    case RK_ERR_BACKEND:return "backend unavailable"; case RK_ERR_CALLBACK:return "callback failed";
    default:return "unknown status";
    }
}

const char *rk_op_name(rk_op op)
{
    static const char *const names[]={
        "const","param","neg","add","sub","mul","div","pow","abs","sqrt",
        "exp","expm1","log","log1p","log10","sin","cos","tan","asin","acos",
        "atan","atan2","sinh","cosh","tanh","floor","ceil","trunc","round",
        "min","max","hypot","fmod","fma","call"
    };
    return (unsigned)op<sizeof(names)/sizeof(names[0])?names[(unsigned)op]:"unknown";
}

const char *rk_kernel_name(rk_kernel k)
{
    switch(k) {
    case RK_KERNEL_NONE:return "vm"; case RK_KERNEL_CONSTANT:return "constant";
    case RK_KERNEL_PARAMETER:return "parameter"; case RK_KERNEL_SCALE:return "scale";
    case RK_KERNEL_OFFSET:return "offset"; case RK_KERNEL_AFFINE:return "affine";
    default:return "unknown";
    }
}

#ifdef __cplusplus
}
#endif
#endif /* RECKON_IMPLEMENTATION */
