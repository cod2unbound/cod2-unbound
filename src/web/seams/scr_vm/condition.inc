/* Included by scr_vm.c for the 32-bit hosted interpreter. The desktop
 * interpreter keeps its frame volatile across script errors. Save the
 * equivalent state only when a conditional cast can raise an error. */
typedef struct {
    struct function_stack_t frame;
    unsigned int threads;
} HostCondition;

static inline int Host_InvalidCondition(unsigned int opcode, const VariableValue *value)
{
    return opcode >= VMOP_JumpOnFalse && opcode <= VMOP_JumpOnTrueExpr &&
           value->type != VAR_INTEGER && value->type != VAR_FLOAT;
}

static void Host_FailCondition(volatile HostCondition *saved, const char **pos,
                              VariableValue **top, VariableValue *startTop,
                              unsigned int localId, unsigned int localVarCount,
                              unsigned int threads)
{
    saved->frame = (struct function_stack_t){*pos, localId, localVarCount, *top, startTop};
    saved->threads = threads;
    Scr_CastBool(*top);
    /* Evaluation or script loading can report an error without jumping. */
    saved->frame.pos = NULL;
    *pos += 2;
    --*top;
}

static void Host_ResumeCondition(volatile HostCondition *saved, const char **pos,
                                 VariableValue **top, VariableValue **startTop,
                                 unsigned int *localId, unsigned int *localVarCount,
                                 unsigned int *threads)
{
    /* Match VM_Execute cases 94..97. The cast consumed the value's reference
     * but neither popped the stack nor read the two-byte branch operand. */
    *pos = saved->frame.pos + 2;
    *top = saved->frame.top - 1;
    *startTop = saved->frame.startTop;
    *localId = saved->frame.localId;
    *localVarCount = saved->frame.localVarCount;
    *threads = saved->threads;
    saved->frame.pos = NULL;
}
