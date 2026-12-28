#include "jvm.h"
#include "jvm_util.h"
#include "jit.h"
#include "garbage.h"
#include <limits.h>


/* ==================================opcode implementation =============================*/


void _op_notsupport(u8 *opCode, Runtime *runtime) {
    invoke_deepth(runtime);
    jvm_printf("not support instruct [%x]\n", opCode[0]);
    exit(2);
}

//----------------------------------  tool func  ------------------------------------------


s32 exception_handle(RuntimeStack *stack, Runtime *runtime) {
    // Resolving a catch type may load a class. Keep the exception rooted
    // until the handler or unwind path resets the operand stack.
    Instance *ins = stack->sp[-1].rvalue;
    CodeAttribute *ca = runtime->method->converted_code;

#if _JVM_DEBUG_LOG_LEVEL > 3
    JClass *clazz = runtime->clazz;
    s32 lineNum = getLineNumByIndex(runtime->method->converted_code, (s32) (runtime->pc - runtime->method->converted_code->code));
    jvm_printf("Exception   at %s.%s(%s.java:%d)\n",
               utf8_cstr(clazz->name), utf8_cstr(runtime->method->name),
               utf8_cstr(clazz->name),
               lineNum
    );
#endif
    s32 index = 0;
    ExceptionTable *et = NULL; // _find_exception_handler(runtime, ins, ca, (s32) (runtime->pc - ca->code), &index);
    s32 offset = (s32) (runtime->pc - ca->code);
    s32 i;
    ExceptionTable *e = ca->exception_table;
    for (i = 0; i < ca->exception_table_length; i++) {
        if (offset >= (e + i)->start_pc
            && offset < (e + i)->end_pc) {
            if (!(e + i)->catch_type) {
                et = e + i;
                index = i;
                break;
            }
            JClass *catchClass = getClassByConstantClassRef(runtime->clazz, e[i].catch_type, runtime);
            if (instance_of(ins, catchClass)) {
                et = e + i;
                index = i;
                break;
            }
        }
    }
    if (et == NULL) {
        localvar_dispose(runtime);
        push_ref(stack, ins);
        return 0;
    } else {
        /* JVM spec: entering a catch handler clears the operand stack and
         * pushes only the exception reference; locals survive.  The clear
         * must target the operand region (above the locals slots) - NOT
         * localvar_dispose, whose push would land on local 0 and clobber
         * `this`.  This also stops boundary-thrown invokes (NPE with no
         * callee frame to consume the args) from leaking the argument
         * slots once per caught iteration. */
        stack->sp = runtime->localvar + runtime->localvar_slots;
        push_ref(stack, ins);
#if _JVM_DEBUG_LOG_LEVEL > 3
        jvm_printf("Exception : %s\n", utf8_cstr(ins->mb.clazz->name));
#endif
        runtime->pc = (ca->code + et->handler_pc);
        jit_set_exception_jump_addr(runtime, ca, index);
        return 1;
    }
}

s32 _jarray_check_exception(Instance *arr, s32 index, Runtime *runtime) {
    if (!arr) {
        Instance *exception = exception_create(JVM_EXCEPTION_NULLPOINTER, runtime);
        push_ref(runtime->stack, (__refer) exception);
    } else if (index >= jarray_length(arr) || index < 0) {
        Instance *exception = exception_create(JVM_EXCEPTION_ARRAYINDEXOUTOFBOUNDS, runtime);
        push_ref(runtime->stack, (__refer) exception);
    } else {
        return RUNTIME_STATUS_NORMAL;
    }
    return RUNTIME_STATUS_EXCEPTION;
}

void _outofbounds_throw_exception(RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create(JVM_EXCEPTION_ARRAYINDEXOUTOFBOUNDS, runtime);
    push_ref(runtime->stack, (__refer) exception);
}

void _null_throw_exception(RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create(JVM_EXCEPTION_NULLPOINTER, runtime);
    push_ref(stack, (__refer) exception);
}

void _nosuchmethod_check_exception(c8 const *mn, RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create_str(JVM_EXCEPTION_NOSUCHMETHOD, runtime, mn);
    push_ref(stack, (__refer) exception);
}

void _nosuchfield_check_exception(c8 const *mn, RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create_str(JVM_EXCEPTION_NOSUCHFIELD, runtime, mn);
    push_ref(stack, (__refer) exception);
}

void _arrithmetic_throw_exception(RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create(JVM_EXCEPTION_ARRITHMETIC, runtime);
    push_ref(stack, (__refer) exception);
}

void _checkcast_throw_exception(RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create(JVM_EXCEPTION_CLASSCAST, runtime);
    push_ref(stack, (__refer) exception);
}


static s32 filterClassName(Utf8String *clsName) {
    if (utf8_indexof_c(clsName, "com/sun") < 0
        && utf8_indexof_c(clsName, "java/") < 0
        && utf8_indexof_c(clsName, "javax/") < 0) {
        return 1;
    }
    return 0;
}

static inline s32 poll_suspended_thread(Runtime *r, u8 *pc, StackEntry *sp) {
    r->pc = pc;
    r->stack->sp = sp;
    check_java_poll(r);
    return r->thrd_info->is_stop;
}

// Both interpreters poll on backedges. Only the normal interpreter can enter JIT code.
#define check_gc_pause(offset) do {\
    if ((offset) < 0 && r->thrd_info->suspend_count && poll_suspended_thread(r, pc, sp)) {\
        ret = RUNTIME_STATUS_INTERRUPT;\
        goto label_exit_while;\
    }\
    if ((offset) < 0 && INTERP_JIT\
        && ca->jit.interpreted_count++ > JIT_COMPILE_THRESHOLD(ca)) {\
        r->pc = pc;\
        if (osr_hot_backedge(r, ca, (s32)(offset), sp, &ret)) goto label_osr_exit;\
    }\
} while (0)

#if JIT_ENABLE
/*
 * On-stack replacement attempt, called at a backward branch once the
 * method's backedge/entry counter passed the compile threshold.  Returns
 * 1 when the live frame was transferred into the compiled body (the
 * trampoline call ran the method to completion): *retp then holds the
 * body's final RUNTIME_STATUS and the shared stack carries its result at
 * (sp - return_slots), so the caller must exit through label_osr_exit.
 * Only javac-shaped loops qualify: the backward target must see an empty
 * operand stack, because the compiled code models the operand region from
 * base+max_locals upward.
 */
static s32 osr_hot_backedge(Runtime *r, CodeAttribute *ca, s32 offset, StackEntry *sp, s32 *retp) {
    s32 ret;

    if (offset == -1 || !ca) {
        return 0;
    }
    if (ca->jit.state == JIT_GEN_ERROR) {
        return 0; /* gave up compiling: probe forever cheap */
    }
    /* empty operand stack at the loop header: all loop state in locals */
    if (sp != r->localvar + r->localvar_slots) {
        return 0;
    }
    /* the trampoline loads SP/locals from the shared state */
    r->stack->sp = sp;
    ret = jit_osr_execute(r, (s32) (r->pc - ca->code));
    if (ret < 0) {
        return 0;
    }
    *retp = ret;
    return 1;
}
#else
static s32 osr_hot_backedge(Runtime *r, CodeAttribute *ca, s32 offset, StackEntry *sp, s32 *retp) {
    return 0;
}
#endif

s32 invokedynamic_prepare(Runtime *runtime, BootstrapMethod *bootMethod, ConstantInvokeDynamic *cid) {
    // =====================================================================
    //         run bootstrap method java.lang.invoke.LambdaMetafactory
    //
    //         public static CallSite metafactory(
    //                   MethodHandles.Lookup caller,
    //                   String invokedName,
    //                   MethodType invokedType,
    //                   MethodType samMethodType,
    //                   MethodHandle implMethod,
    //                   MethodType instantiatedMethodType
    //                   )
    //          public static CallSite altMetafactory(
    //                   MethodHandles.Lookup caller,
    //                   String invokedName,
    //                   MethodType invokedType,
    //                   MethodType methodType,
    //                   MethodHandle methodImplementation,
    //                   MethodType instantiatedMethodType,
    //                   int flags,
    //                   int markerInterfaceCount,  // IF flags has MARKERS set
    //                   Class... markerInterfaces, // IF flags has MARKERS set
    //                   int bridgeCount,           // IF flags has BRIDGES set
    //                   MethodType... bridges      // IF flags has BRIDGES set
    //                 )
    //
    //          to generate Lambda Class implementation specify interface
    //          and new a callsite
    // =====================================================================
    JClass *clazz = runtime->clazz;
    RuntimeStack *stack = runtime->stack;

    //parper bootMethod parameter
    Instance *lookup = method_handles_lookup_create(runtime, clazz);
    push_ref(stack, lookup); //lookup

    Utf8String *ustr_invokeName = class_get_constant_utf8(clazz, class_get_constant_name_and_type(clazz, cid->nameAndTypeIndex)->nameIndex)->utfstr;
    Instance *jstr_invokeName = jstring_create(ustr_invokeName, runtime);
    push_ref(stack, jstr_invokeName); //invokeName

    Utf8String *ustr_invokeType = class_get_constant_utf8(clazz, class_get_constant_name_and_type(clazz, cid->nameAndTypeIndex)->typeIndex)->utfstr;
    Instance *mt_invokeType = method_type_create(runtime, clazz->jloader, ustr_invokeType);
    push_ref(stack, mt_invokeType); //invokeMethodType

    //other bootMethod parameter

    //if bootMethod->num_bootstrap_arguments <= 3 call metafactory, if >3 call altMetafactory.
    Instance *more_args = NULL;
    s32 args_cnt = bootMethod->num_bootstrap_arguments;
    static const s32 ALT_PARA = 3;
    if (args_cnt > ALT_PARA) {
        Utf8String *ustr = utf8_create_c(STR_INS_JAVA_LANG_OBJECT);
        more_args = jarray_create_by_type_name(runtime, args_cnt, ustr, clazz->jloader);
        utf8_destroy(ustr);

        if (!more_args) return exception_throw_out_of_memory(runtime);

        push_ref(stack, more_args);
    }
    s32 i;
    for (i = 0; i < args_cnt; i++) {
        ConstantItem *item = class_get_constant_item(clazz, bootMethod->bootstrap_arguments[i]);
        switch (item->tag) {
            case CONSTANT_METHOD_TYPE: {
                ConstantMethodType *cmt = (ConstantMethodType *) item;
                Utf8String *arg = class_get_constant_utf8(clazz, cmt->descriptor_index)->utfstr;
                Instance *mt = method_type_create(runtime, clazz->jloader, arg);
                if (args_cnt <= ALT_PARA) {
                    push_ref(stack, mt);
                } else {
                    jarray_set_field(more_args, i, (s64) (intptr_t) mt);
                }
                break;
            }
            case CONSTANT_STRING_REF: {
                ConstantStringRef *csr = (ConstantStringRef *) item;
                Utf8String *arg = class_get_constant_utf8(clazz, csr->stringIndex)->utfstr;
                Instance *spec = jstring_create(arg, runtime);
                if (args_cnt <= ALT_PARA) {
                    push_ref(stack, spec);
                } else {
                    jarray_set_field(more_args, i, (s64) (intptr_t) spec);
                }
                break;
            }
            case CONSTANT_METHOD_HANDLE: {
                ConstantMethodHandle *cmh = (ConstantMethodHandle *) item;
                MethodInfo *mip = find_methodInfo_by_methodref(clazz, cmh->reference_index, runtime);
                Instance *mh = method_handle_create(runtime, mip, cmh->reference_kind);
                if (args_cnt <= ALT_PARA) {
                    push_ref(stack, mh);
                } else {
                    jarray_set_field(more_args, i, (s64) (intptr_t) mh);
                }
                break;
            }
            case CONSTANT_INTEGER: {
                ConstantInteger *ci = (ConstantInteger *) item;
                push_int(stack, ci->value);
                s32 ret = execute_method_impl(runtime->jvm->shortcut.int_valueOf, runtime);
                if (ret != RUNTIME_STATUS_NORMAL) {
                    _null_throw_exception(stack, runtime);
                    return RUNTIME_STATUS_EXCEPTION;
                }
                if (args_cnt <= ALT_PARA) {
                } else {
                    Instance *ins = pop_ref(stack);
                    jarray_set_field(more_args, i, (s64) (intptr_t) ins);
                }
                break;
            }
            default: {
                jvm_printf("invokedynamic para parse error. para type: %d", item->tag);

                if (args_cnt <= ALT_PARA) {
                    StackEntry entry;
                    entry.lvalue = 0;
                    entry.rvalue = NULL;
                    push_entry(stack, &entry);
                } else {
                    jarray_set_field(more_args, i, 0);
                }
            }
        }
    }

    //get bootmethod
    MethodInfo *boot_m = find_methodInfo_by_methodref(clazz, class_get_method_handle(clazz, bootMethod->bootstrap_method_ref)->reference_index, runtime);
    if (!boot_m) {
        ConstantMethodRef *cmr = class_get_constant_method_ref(clazz, class_get_method_handle(clazz, bootMethod->bootstrap_method_ref)->reference_index);
        _nosuchmethod_check_exception(utf8_cstr(cmr->name), stack, runtime);
        return RUNTIME_STATUS_EXCEPTION;
    } else {
        s32 ret = execute_method_impl(boot_m, runtime);
        if (ret == RUNTIME_STATUS_NORMAL) {
            MethodInfo *finder = find_methodInfo_by_name_c("org/mini/vm/LambdaUtil",
                                                           "getMethodInfoHandle",
                                                           "(Ljava/lang/invoke/CallSite;)J", NULL,
                                                           runtime);
            if (!finder) {
                _nosuchmethod_check_exception("getMethodInfoHandle", stack, runtime);
                return RUNTIME_STATUS_EXCEPTION;
            } else {
                //run finder to convert calsite.target(MethodHandle) to MethodInfo * pointer
                ret = execute_method_impl(finder, runtime);
                if (ret == RUNTIME_STATUS_NORMAL) {
                    MethodInfo *make = (MethodInfo *) (intptr_t) pop_long(stack);
                    // Bootstrap runs Java code. Only serialize installation of the winner.
                    spin_lock(&runtime->jvm->lock_cloader);
                    if (make && !ATOMIC_LOAD_ACQUIRE_PTR(&cid->make)) {
                        ATOMIC_STORE_RELEASE_PTR(&cid->make, make);
                    }
                    spin_unlock(&runtime->jvm->lock_cloader);
                } else {
                    return ret;
                }
            }
        } else {
            return ret;
        }
    }
    return RUNTIME_STATUS_NORMAL;
}

s32 checkcast(Runtime *runtime, Instance *ins, s32 typeIdx) {
    JClass *clazz = runtime->clazz;
    if (ins != NULL) {
        if (ins->mb.type == MEM_TYPE_INS) {
            JClass *other = getClassByConstantClassRef(clazz, typeIdx, runtime);
            if (instance_of(ins, other)) {
                return 1;
            }
        } else if (ins->mb.type == MEM_TYPE_ARR) {
            JClass *other = getClassByConstantClassRef(clazz, typeIdx, runtime);
            if (other && instance_of(ins, other)) {
                return 1;
            }
        } else if (ins->mb.type == MEM_TYPE_CLASS) {
            Utf8String *utf = class_get_constant_classref(clazz, typeIdx)->name;
            if (utf8_equals_c(utf, STR_CLASS_JAVA_LANG_CLASS)) {
                return 1;
            }
        }
    } else {
        return 1;
    }
    return 0;
}

/**
 * Store the method call parameters from the stack into the method's local variables.
 * Before calling a method, the parent program pushes the function parameters onto the stack.
 * When the method is called, the parameters from the stack need to be stored in the local variables.
 * @param method  Method being called
 * @param father  Runtime of the parent
 * @param son     Runtime of the child
 */
static inline s32 _synchronized_lock_method(MethodInfo *method, Runtime *runtime, s32 ignore_sync) {
    //synchronized process
    runtime->lock = NULL;
    if (!ignore_sync) {
        if (method->is_static) {
            runtime->lock = (MemoryBlock *) runtime->clazz;
        } else {
            runtime->lock = (MemoryBlock *) localvar_getRefer(runtime->localvar, 0);
        }
        if (jthread_lock(runtime->lock, runtime) != 0) {
            runtime->lock = NULL;
            return RUNTIME_STATUS_ERROR;
        }
    }
    return RUNTIME_STATUS_NORMAL;
}

static inline void _synchronized_unlock_method(MethodInfo *method, Runtime *runtime) {
    //synchronized process
    if (runtime->lock) {
        jthread_unlock(runtime->lock, runtime);
        runtime->lock = NULL;
    }
}

/* A direct caller has already linked the child and reserved its locals.
 * Contended entry can reach a safepoint before the JIT prologue clears
 * non-argument roots. Clear them here as localvar_init would. */
s32 jit_synchronized_entry(Runtime *r, JClass *unused) {
    MethodInfo *method = r->method;
    s32 status;
    (void) unused;
    for (s32 i = method->para_slots; i < method->converted_code->max_locals; ++i) {
        r->localvar[i].rvalue = NULL;
    }
    if (_synchronized_lock_method(method, r, 0) != RUNTIME_STATUS_NORMAL) {
        return RUNTIME_STATUS_ERROR;
    }
    status = r->thrd_info->is_stop ? RUNTIME_STATUS_ERROR
                                    : method->converted_code->jit.func(r, r->clazz);
    _synchronized_unlock_method(method, r);
    return status;
}

/* Shared result handling for one compiled-code call.  Since the calling
 * convention unification, a compiled java body and a resolved JNI native
 * are the same callable shape (Runtime*, JClass*), so this tail is common:
 *  - EXCEPTION: normalize the reference to base+1.  A native leaves it at
 *    the call boundary; a compiled body already did this in its own
 *    exception path and the pop/dispose/push is idempotent for that state.
 *  - NORMAL: shape the result from (sp - return_slots), exactly like the
 *    interpreted return opcodes.
 *  - ERROR / INTERRUPT carry no reference and must not touch the stack. */
static s32 _finish_compiled_call(MethodInfo *method, Runtime *r, s32 ret) {
    if (ret == RUNTIME_STATUS_EXCEPTION) {
        r->ins = pop_ref(r->stack);
        localvar_dispose(r);
        push_ref(r->stack, r->ins);
    } else if (ret == RUNTIME_STATUS_NORMAL) {
        switch (method->return_slots) {
            case 0: {
                // V
                localvar_dispose(r);
                break;
            }
            case 1: {
                // F I R
                peek_entry(r->stack->sp - method->return_slots, &r->entry);
                localvar_dispose(r);
                push_entry(r->stack, &r->entry);
                break;
            }
            case 2: {
                //J D return type , 2slots
                r->lval1 = pop_long(r->stack);
                localvar_dispose(r);
                push_long(r->stack, r->lval1);
                break;
            }
            default: {
                break;
            }
        }
    }
    return ret;
}


// The world-stop diagnostic is per instruction in Debug and verbose builds.
#if _JVM_DEBUG_LOG_LEVEL > 2 || (_JVM_DEBUG_LOG_LEVEL > 1 && !defined(NDEBUG))
#define INTERP_CHECK_WORLD_STOP 1
#else
#define INTERP_CHECK_WORLD_STOP 0
#endif

/* is_getter/is_setter are shape hints computed from the original code.
 * Only replace a resolved, non-throwing instance field operation. On a miss
 * the normal call handles class initialization, resolution and exceptions.
 * A static compiler-generated accessor may also load a receiver in slot 0. */
static inline s32 try_inline_accessor(MethodInfo *target, StackEntry *args) {
    JClass *owner = target->_this_class;
    if (target->is_sync || target->is_native || !target->converted_code
        || target->converted_code->exception_table_length || !args->rvalue
        || !class_is_initialized(owner)) return 0;
    const u8 *code = target->converted_code->bytecode_for_jit;
    s32 get = target->is_getter;
    u16 index = bc_read_u16(code + (get ? 2 : 3));
    FieldInfo *fi = field_ref_load(class_get_constant_fieldref(owner, index));
    if (!fi || fi->isvolatile || (fi->access_flags & ACC_STATIC)) return 0;

    c8 *field = getInstanceFieldPtr(args->rvalue, fi);
    if (get) {
        if (target->para_slots != 1 || target->return_slots != 1) return 0;
        if (fi->isrefer && code[4] == op_areturn) {
            args->rvalue = getFieldRefer(field);
        } else if (!fi->isrefer && fi->datatype_bytes == 4
                   && code[4] == (fi->datatype_idx == DATATYPE_FLOAT ? op_freturn : op_ireturn)) {
            stack_store_i(args, getFieldInt(field));
        } else return 0;
    } else {
        if (target->para_slots != 2 || target->return_slots) return 0;
        if (fi->isrefer && code[1] == op_aload_1) {
            setFieldRefer(field, args[1].rvalue);
        } else if (!fi->isrefer && fi->datatype_bytes == 4
                   && code[1] == (fi->datatype_idx == DATATYPE_FLOAT ? op_fload_1 : op_iload_1)) {
            setFieldInt(field, args[1].ivalue);
        } else return 0;
    }
    return 1;
}

/* Slots are appended in order and never replaced. A live receiver with
 * the same ID keeps the target valid. Never read targets of unloaded IDs. */
static inline MethodInfo *interface_cache_lookup(ConstantInterfaceMethodRef *cache, s32 id) {
    for (s32 i = 0; i < INTERFACE_CACHE_SLOTS; ++i) {
        s32 key = ATOMIC_LOAD_ACQUIRE32(&cache->class_ids[i]);
        if (!key) break;
        if (key == id) return cache->targets[i];
    }
    return NULL;
}

static void interface_cache_add(MiniJVM *vm, ConstantInterfaceMethodRef *cache, s32 id, MethodInfo *target) {
    if (!id || ATOMIC_LOAD_ACQUIRE32(&cache->class_ids[INTERFACE_CACHE_SLOTS - 1])) return;
    spin_lock(&vm->lock_cloader);
    for (s32 i = 0; i < INTERFACE_CACHE_SLOTS; ++i) {
        s32 key = ATOMIC_LOAD_ACQUIRE32(&cache->class_ids[i]);
        if (key == id) break;
        if (!key) {
            cache->targets[i] = target;
            ATOMIC_STORE_RELEASE32(&cache->class_ids[i], id);
            break;
        }
    }
    spin_unlock(&vm->lock_cloader);
}

/* The VM selects a mode at startup. Include the same handlers in both
 * functions so a native debugger can step through the shared source.
 * Recursive Java calls keep the selected mode. VM callbacks enter below. */
#define INTERP_DEBUG 0
static s32 execute_normal(MethodInfo *method, Runtime *pruntime) {
#include "interpreter_body.inc"
}
#undef INTERP_DEBUG

#define INTERP_DEBUG 1
static s32 execute_debug(MethodInfo *method, Runtime *pruntime) {
#include "interpreter_body.inc"
}
#undef INTERP_DEBUG

s32 execute_method_impl(MethodInfo *method, Runtime *pruntime) {
    if (pruntime->jvm->jdwp_enable) {
        return execute_debug(method, pruntime);
    }
    return execute_normal(method, pruntime);
}
