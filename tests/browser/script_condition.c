/* Run with emcc -O2 -Isrc tests/browser/script_condition.c -o condition.js && node condition.js */
#include <assert.h>
#include <setjmp.h>
#include <stddef.h>

enum { VMOP_JumpOnFalse = 94, VMOP_JumpOnTrue, VMOP_JumpOnFalseExpr, VMOP_JumpOnTrueExpr };
enum { VAR_UNDEFINED, VAR_STRING, VAR_FLOAT, VAR_INTEGER };
typedef struct { int type; } VariableValue;
struct function_stack_t {
    const char *pos;
    unsigned int localId, localVarCount;
    VariableValue *top, *startTop;
};

static jmp_buf error;
static int evaluating;
static VariableValue stack[4];

static void Scr_CastBool(VariableValue *value)
{
    assert(value == stack + 3);
    value->type = VAR_UNDEFINED;
    if (!evaluating)
        longjmp(error, 1);
}

#include "web/seams/scr_vm/condition.inc"

static void check(unsigned int opcode, int type)
{
    /* A branch displacement must never become the next instruction. */
    const char code[] = {59, 0, 0x7f};
    const char *pos = code;
    VariableValue *top = stack + 3, *base = stack + 1;
    unsigned int local = 17, count = 4, threads = 2;
    volatile HostCondition saved = {0};

    top->type = type;
    assert(Host_InvalidCondition(opcode, top));
    if (setjmp(error) == 0) {
        Host_FailCondition(&saved, &pos, &top, base, local, count, threads);
        assert(evaluating);
    } else {
        assert(!evaluating && saved.frame.pos == code);
        Host_ResumeCondition(&saved, &pos, &top, &base, &local, &count, &threads);
    }
    assert(!saved.frame.pos && pos == code + 2 && top == stack + 2);
    assert(base == stack + 1 && local == 17 && count == 4 && threads == 2);
}

int main(void)
{
    for (unsigned int op = VMOP_JumpOnFalse; op <= VMOP_JumpOnTrueExpr; op++) {
        assert(!Host_InvalidCondition(op, &(VariableValue){VAR_INTEGER}));
        assert(!Host_InvalidCondition(op, &(VariableValue){VAR_FLOAT}));
        for (evaluating = 0; evaluating < 2; ++evaluating) {
            check(op, VAR_UNDEFINED);
            check(op, VAR_STRING);
        }
    }
    assert(!Host_InvalidCondition(VMOP_JumpOnFalse - 1, &(VariableValue){VAR_UNDEFINED}));
    assert(!Host_InvalidCondition(VMOP_JumpOnTrueExpr + 1, &(VariableValue){VAR_UNDEFINED}));
}
