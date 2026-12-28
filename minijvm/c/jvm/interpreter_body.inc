/* Included twice by interpreter.c. Deliberately no include guard.
 * INTERP_DEBUG is fixed for the call tree, but a client may attach or
 * detach at any time while the debug interpreter is executing. */
#if INTERP_DEBUG
#define INTERP_EXECUTE execute_debug
#define INTERP_HAS_CLIENTS() ATOMIC_LOAD_ACQUIRE32(&vm->jdwp_clients)
#define INTERP_IGNORE_SYNC() jdwp_is_ignore_sync(vm->jdwpserver, r)
#else
#define INTERP_EXECUTE execute_normal
#define INTERP_HAS_CLIENTS() 0
#define INTERP_IGNORE_SYNC() 0
#endif

// A debugger or bytecode profiler must see each instruction individually.
#if !INTERP_DEBUG && !_JVM_DEBUG_BYTECODE_PROFILE && !defined(__JVM_DEBUG__) && !INTERP_CHECK_WORLD_STOP
#define INTERP_FUSE 1
#define FUSED_TARGET(label) label:
#else
#define INTERP_FUSE 0
#define FUSED_TARGET(label)
#endif

// Profiling needs a C invocation for each method. Only the interpreter can
// use the linked Java frames as the continuation for a chained call.
#define INTERP_FAST_CALLS (INTERP_FUSE && !_JVM_DEBUG_METHOD_PROFILE && !_JVM_DEBUG_SLOW_CALL_PROFILE)
#define INTERP_CHAIN_CALLS (INTERP_FAST_CALLS && !JIT_ENABLE)
#define INTERP_JIT (JIT_ENABLE && !INTERP_DEBUG)

#if _JVM_DEBUG_METHOD_PROFILE || _JVM_DEBUG_SLOW_CALL_PROFILE
    s64 start_time = nanoTime();
#endif
    s32 ret;
    Runtime *r;
    RuntimeStack *const stack = pruntime->stack;
    LocalVarItem *localvar;
    JClass *clazz;
    u8 *pc;
    StackEntry *sp = stack->sp;

    CodeAttribute *ca;
    MiniJVM *const vm = pruntime->jvm;
#if INTERP_CHAIN_CALLS
    // Limit depth independently of SP: static void recursion may use zero slots.
    s32 call_depth = 0;
label_method_entry:
#endif
    ret = RUNTIME_STATUS_NORMAL;
    /* Class initialization also resolves the declaring class's method
     * references, including those needed by instance methods.
     * An initialization failure consumes the call arguments and leaves one
     * exception at the caller's invocation site, without entering the method. */
    clazz = method->_this_class;
    if (!class_is_initialized(clazz)) {
        ret = class_clinit(clazz, pruntime);
        sp = stack->sp;
        if (ret == RUNTIME_STATUS_EXCEPTION) {
            Instance *error = pop_ref(pruntime->stack);
            pruntime->stack->sp -= method->para_slots;
            push_ref(pruntime->stack, error);
        }
#if INTERP_CHAIN_CALLS
        if (ret) goto label_call_done;
#else
        if (ret) return ret;
#endif
    }
    r = runtime_create_child_inl(pruntime);
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    r->slow_profile_start_at = start_time;
    r->slow_profile_child_spent = 0;
    if (r->jvm && r->jvm->collector) {
        r->slow_profile_gc_pause_at_enter = ATOMIC_ADD64(&r->jvm->collector->stw_total_ns, 0);
    } else {
        r->slow_profile_gc_pause_at_enter = 0;
    }
#endif

    r->clazz = clazz;
    r->method = method;
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    profile_slow_call_enter(r, method, start_time);
#endif

    ca = method->converted_code;
#if INTERP_JIT
    /* A method can cross the JIT threshold while its class is still in
     * <clinit>. Such entries are deliberately withheld so JIT-to-JIT calls
     * cannot bypass the class-initialization protocol. Publish once a later
     * invocation observes the completed state. This is a cold path: the
     * acquire load avoids locking after the entry is already visible. */
    if (ca && !method->is_native
        && class_is_initialized(clazz)
        && ca->jit.state == JIT_GEN_SUCCESS
        && !ATOMIC_LOAD_ACQUIRE_PTR(&ca->jit.direct_entry)) {
        spin_lock(&ca->compile_lock);
        if (ca->jit.state == JIT_GEN_SUCCESS
            && class_is_initialized(clazz)
            && !ATOMIC_LOAD_ACQUIRE_PTR(&ca->jit.direct_entry)) {
            jit_publish_direct_entry(method);
        }
        spin_unlock(&ca->compile_lock);
    }
#endif
#if _JVM_DEBUG_LOG_LEVEL > 3
    invoke_deepth(pruntime);
    jvm_printf("%s.%s%s { //\n", utf8_cstr(method->_this_class->name),
               utf8_cstr(method->name), utf8_cstr(method->descriptor));
#endif

    if (!method->is_native) {
        if (ca) {
            {
                // Reserve locals beyond the arguments and check the full operand stack.
                const s32 args = method->para_slots;
                s32 extra = (s32) ca->max_locals - args;
                if (extra < 0) extra = 0;
                if (stack->store_end - sp < extra + ca->max_stack
#if INTERP_CHAIN_CALLS
                    || call_depth >= stack->max_size
#endif
                ) {
                    jvm_printf("Stack overflow :\n");
                    print_runtime_stack(r);
                    exit(1);
                }
                r->pc = ca->code;
                localvar = sp - args;
                r->localvar = localvar;
                r->localvar_slots = args + extra;
                if (extra) {
                    for (s32 i = 0; i < extra; ++i) sp[i].rvalue = NULL;
                    sp += extra;
                    stack->sp = sp;
                }
            }
            if (method->is_sync && _synchronized_lock_method(method, r, INTERP_IGNORE_SYNC()) != RUNTIME_STATUS_NORMAL) {
                ret = RUNTIME_STATUS_ERROR;
                goto label_method_exit;
            }

            if (r->thrd_info->is_stop) {
                ret = RUNTIME_STATUS_ERROR;
                goto label_method_exit;
            }

#if INTERP_JIT
            if (ca->jit.state == JIT_GEN_SUCCESS) {
                // compiled java body: same callable shape as a native
                ret = ca->jit.func(r, clazz);
                if (ret != RUNTIME_STATUS_ERROR) {
                    ret = _finish_compiled_call(method, r, ret);
                }
                goto label_method_exit;
            }
            if (ca->jit.state == JIT_GEN_UNKNOW && ca->jit.interpreted_count++ > JIT_COMPILE_THRESHOLD(ca)) {
                spin_lock(&ca->compile_lock);
                if (ca->jit.state == JIT_GEN_UNKNOW) {
                    construct_jit(method, r);
                }
                spin_unlock(&ca->compile_lock);
            }
#endif
            {
                pc = r->pc;
                u8 opcode;
                // In a chained call r is the current frame. Use r->method for
                // metadata inside the loop, including after a direct return.
                MethodInfo *callee;
                ConstantMethodRef *method_ref;
                Instance *receiver;
#if INTERP_FUSE
                // Predict a common first instruction without a second opcode fetch.
                opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                if (opcode == op_aload_0) goto label_aload_0;
                goto dispatch_opcode;
#endif

                do {
#if INTERP_DEBUG
                    // A client may attach or detach while this method is running.
                    if (INTERP_HAS_CLIENTS()) {
                        r->pc = pc;
                        stack->sp = sp;

                        if (!r->thrd_info->no_pause) {
                            if (ATOMIC_LOAD_ACQUIRE_PTR(&r->method->breakpoint) ||
                                ATOMIC_LOAD_ACQUIRE32(&r->thrd_info->jdwp_step->active)) {
                                jdwp_check_location_events(r, 0);
                            }
                        }
                        sp = stack->sp;
                        if (r->thrd_info->suspend_count && poll_suspended_thread(r, pc, sp)) {
                            ret = RUNTIME_STATUS_INTERRUPT;
                            goto label_method_exit;
                        }
                    }
#endif
#if INTERP_CHECK_WORLD_STOP
                    if (r->jvm->collector->isworldstoped && r->thrd_info->top_runtime != r->jvm->collector->runtime) {
                        jvm_printf("[ERROR] world stopped, but thread is running: %llx\n", (s64) (intptr_t) r->thrd_info->jthread);
                    }
#endif


#if _JVM_DEBUG_BYTECODE_PROFILE
                    u8 cur_inst = ATOMIC_LOAD_ACQUIRE8(pc);
                    s64 spent = 0;
                    s64 start_at = nanoTime();
#endif

                    /* ======================================================opcode start=================================================*/
#ifdef __JVM_DEBUG__
                    s64 inst_pc = pc - ca->code;
#endif
                    opcode = ATOMIC_LOAD_ACQUIRE8(pc);
#if INTERP_FUSE
                    if (opcode == op_aload_0) goto label_aload_0;
#endif
                dispatch_opcode:
                    // Handlers that bypass this dispatch must also publish the PC
                    // before throwing, calling out or reaching a safepoint.
                    r->pc = pc;
                    switch (opcode) {
                        case op_nop: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("nop\n");
#endif
                            pc++;

                            break;
                        }

                        case op_aconst_null: {
                            (sp++)->rvalue = NULL;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("aconst_null: push %d into stack\n", 0);
#endif
                            pc++;

                            break;
                        }

                        case op_iconst_m1: {
                            stack_store_i(sp++, -1);
                            pc++;
                            break;
                        }


                        case op_iconst_0: {
                            stack_store_i(sp++, 0);
                            pc++;
                            break;
                        }


                        case op_iconst_1: {
#if INTERP_FUSE
                            opcode = ATOMIC_LOAD_ACQUIRE8(pc + 1);
                            if (opcode == op_iadd || opcode == op_isub) {
                                sp[-1].uivalue += (opcode == op_iadd ? 1u : (u32) -1);
                                pc += 2;
                                break;
                            }
#endif
                            stack_store_i(sp++, 1);
                            pc++;
                            break;
                        }


                        case op_iconst_2: {
                            stack_store_i(sp++, 2);
                            pc++;
                            break;
                        }


                        case op_iconst_3: {
                            stack_store_i(sp++, 3);
                            pc++;
                            break;
                        }


                        case op_iconst_4: {
                            stack_store_i(sp++, 4);
                            pc++;
                            break;
                        }


                        case op_iconst_5: {
                            stack_store_i(sp++, 5);
                            pc++;
                            break;
                        }


                        case op_lconst_0: {
                            stack_store_l(sp++, 0);
                            sp++;
                            pc++;
                            break;
                        }


                        case op_lconst_1: {
                            stack_store_l(sp++, 1);
                            sp++;
                            pc++;
                            break;
                        }


                        case op_fconst_0: {
                            stack_store_f(sp++, 0);
                            pc++;
                            break;
                        }


                        case op_fconst_1: {
                            stack_store_f(sp++, 1);
                            pc++;
                            break;
                        }


                        case op_fconst_2: {
                            stack_store_f(sp++, 2);
                            pc++;
                            break;
                        }


                        case op_dconst_0: {
                            stack_store_d(sp++, 0);
                            sp++;
                            pc++;
                            break;
                        }


                        case op_dconst_1: {
                            stack_store_d(sp++, 1);
                            sp++;
                            pc++;
                            break;
                        }


                        case op_bipush:
                        FUSED_TARGET(label_bipush) {
#if INTERP_FUSE
                            const u8 next = ATOMIC_LOAD_ACQUIRE8(pc + 2);
                            if (next == op_imul) {
                                sp[-1].uivalue *= (u32) (s8) pc[1];
                                pc += 3;
                                opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                                if ((u32) (opcode - op_iload_0) <= 3 && ATOMIC_LOAD_ACQUIRE8(pc + 1) == op_iadd) {
                                    sp[-1].uivalue += localvar[opcode - op_iload_0].uivalue;
                                    pc += 2;
                                }
                                break;
                            }
                            if (next == op_iushr || next == op_ishl) {
                                u32 distance = pc[1] & 31u;
                                u32 value = sp[-1].uivalue;
                                sp[-1].uivalue = next == op_ishl ? value << distance : value >> distance;
                                pc += 3;
                                if (ATOMIC_LOAD_ACQUIRE8(pc) == op_ixor) {
                                    --sp;
                                    sp[-1].uivalue ^= sp->uivalue;
                                    ++pc;
                                }
                                break;
                            }
#endif
                            stack_store_i(sp++, (s8) pc[1]);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("bipush a byte %d onto the stack \n", (sp - 1)->ivalue);
#endif
                            pc += 2;

                            break;
                        }


                        case op_sipush: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("sipush value %d\n", bc_read_s16(pc + 1));
#endif
                            stack_store_i(sp++, bc_read_s16(pc + 1));
                            pc += 3;

                            break;
                        }

                        case op_ldc:
                        case op_ldc_w: {
                            u16 index = opcode == op_ldc ? pc[1] : bc_read_u16(pc + 1);
                            ConstantItem *item = class_get_constant_item(clazz, index);
                            switch (item->tag) {
                                case CONSTANT_INTEGER:
                                case CONSTANT_FLOAT: {
                                    s32 value = class_get_constant_integer(clazz, index);
                                    stack_store_i(sp++, value);
#if _JVM_DEBUG_LOG_LEVEL > 5
                                    invoke_deepth(r);
                                    jvm_printf("ldc: [%x] \n", value);
#endif
                                    break;
                                }
                                case CONSTANT_STRING_REF: {
                                    ConstantUTF8 *cutf = class_get_constant_utf8(clazz, class_get_constant_stringref(clazz, index)->stringIndex);
                                    (sp++)->rvalue = cutf->jstr;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                    invoke_deepth(r);
                                    jvm_printf("ldc: [%llx] =\"%s\"\n", (s64) (intptr_t) cutf->jstr, utf8_cstr(cutf->utfstr));
#endif
                                    break;
                                }
                                case CONSTANT_CLASS: {
                                    stack->sp = sp;
                                    // A class literal resolves its type without running <clinit>.
                                    JClass *target = getClassByConstantClassRef(clazz, index, r);
                                    if (!target) {
                                        if (stack->sp == sp) {
                                            Instance *error = exception_create_str(JVM_ERROR_NOCLASSDEFFOUND, r,
                                                utf8_cstr(class_get_constant_classref(clazz, index)->name));
                                            if (!error) goto label_outofmemory_throw;
                                            push_ref(stack, error);
                                        }
                                        goto label_exception_handle;
                                    }
                                    Instance *mirror = target->ins_class;
                                    if (!mirror) mirror = insOfJavaLangClass_create_get(r, target);
                                    sp = stack->sp;
                                    if (!mirror) goto label_outofmemory_throw;
                                    (sp++)->rvalue = mirror;
                                    break;
                                }
                                default: {
                                    jvm_printf("ldc: something not implemention \n");
                                }
                            }
                            pc += opcode == op_ldc ? 2 : 3;
                            break;
                        }


                        case op_ldc2_w: {
                            r->lval1 = class_get_constant_long(clazz, bc_read_u16(pc + 1)); //long or double
                            stack_store_l(sp++, r->lval1);
                            sp++;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ldc2_w: push a constant(%d) [%llx] onto the stack \n", bc_read_u16(pc + 1), (sp - 2)->lvalue);
#endif
                            pc += 3;

                            break;
                        }


                        case op_iload:
                        case op_fload:
                        FUSED_TARGET(label_iload) {
                            stack_store_i(sp++, localvar[pc[1]].ivalue);
                            pc += 2;
#if INTERP_FUSE
                        label_after_iload:
                            opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                            if ((u32) (opcode - op_iload_0) <= 3) {
                                stack_store_i(sp++, localvar[opcode - op_iload_0].ivalue);
                                ++pc;
                                opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                            } else if (opcode == op_iload) {
                                stack_store_i(sp++, localvar[pc[1]].ivalue);
                                pc += 2;
                                opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                            }
                            if (opcode == op_if_icmpge) goto label_icmpge;
                            if (opcode == op_if_icmplt) goto label_icmplt;
                            if (opcode == op_if_icmpne) goto label_icmpne;
                            if (opcode == op_iflt) goto label_iflt;
                            if (opcode == op_bipush) goto label_bipush;
                            if (opcode == op_castore) {
                                r->pc = pc;
                                goto label_castore;
                            }
                            goto dispatch_opcode;
#else
                            break;
#endif
                        }

                        case op_aload:
                        FUSED_TARGET(label_aload) {
                            (sp++)->rvalue = localvar[pc[1]].rvalue;
                            pc += 2;
                        label_after_aload:
#if INTERP_FUSE
                            if (ATOMIC_LOAD_ACQUIRE8(pc) == op_iload) {
                                // Array index expressions often include a base or post-increment.
                                stack_store_i(sp++, localvar[pc[1]].ivalue);
                                pc += 2;
                                opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                                if (opcode == op_iload && ATOMIC_LOAD_ACQUIRE8(pc + 2) == op_iadd) {
                                    sp[-1].uivalue += localvar[pc[1]].uivalue;
                                    pc += 3;
                                    opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                                } else if (opcode == op_iinc) {
                                    localvar[pc[1]].uivalue += (u32)(s8)pc[2];
                                    pc += 3;
                                    opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                                }

                                if (opcode == op_aload) goto label_aload;
                                if (opcode == op_caload) {
                                    r->pc = pc;
                                    goto label_caload;
                                }
                                goto dispatch_opcode;
                            }
#endif
                            break;
                        }


                        case op_lload:
                        case op_dload: {
                            stack_store_l(sp++, localvar[(u8) pc[1]].lvalue);
                            sp++;
                            pc += 2;
                            break;
                        }

                        case op_fload_0:
                        case op_iload_0: {
                            stack_store_i(sp++, localvar[0].ivalue);
                            pc++;
                            break;
                        }

                        case op_fload_1:
                        case op_iload_1: {
                            stack_store_i(sp++, localvar[1].ivalue);
                            pc++;
                            break;
                        }

                        case op_fload_2:
                        case op_iload_2: {
                            stack_store_i(sp++, localvar[2].ivalue);
                            pc++;
                            break;
                        }

                        case op_fload_3:
                        case op_iload_3: {
                            stack_store_i(sp++, localvar[3].ivalue);
                            pc++;
                            break;
                        }

                        case op_dload_0:
                        case op_lload_0: {
                            stack_store_l(sp++, localvar[0].lvalue);
                            (sp++);
                            pc++;
                            break;
                        }

                        case op_dload_1:
                        case op_lload_1: {
                            stack_store_l(sp++, localvar[1].lvalue);
                            (sp++);
                            pc++;
                            break;
                        }

                        case op_dload_2:
                        case op_lload_2: {
                            stack_store_l(sp++, localvar[2].lvalue);
                            (sp++);
                            pc++;
                            break;
                        }

                        case op_dload_3:
                        case op_lload_3: {
                            stack_store_l(sp++, localvar[3].lvalue);
                            (sp++);
                            pc++;
                            break;
                        }

                        case op_aload_0:
                        FUSED_TARGET(label_aload_0) {
                            receiver = localvar[0].rvalue;
                            pc++;
#if INTERP_FUSE
                            // Acquire the quickened opcode before reading its published offset.
                            // This leaves the PC on getfield if the receiver is null.
                            opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                            if (opcode == op_getfield_ref || opcode == op_getfield_int) {
                                if (!receiver) {
                                    r->pc = pc;
                                    goto label_null_throw;
                                }
                                c8 *field = getInstanceFieldPtrByOffset(receiver, bc_read_u16(pc + 1));
                                if (opcode == op_getfield_ref) {
                                    (sp++)->rvalue = getFieldRefer(field);
                                    if (ATOMIC_LOAD_ACQUIRE8(pc + 3) == op_areturn) {
                                        pc += 3;
                                        goto label_areturn;
                                    }
                                } else {
                                    stack_store_i(sp++, getFieldInt(field));
                                }
                                pc += 3;
                                break;
                            }
                            // An empty no-argument instance call still checks its receiver.
                            if (opcode == op_invokespecial_fast) {
                                if (!receiver) {
                                    r->pc = pc;
                                    goto label_null_throw;
                                }
                                pc += 3;
                                break;
                            }
                            (sp++)->rvalue = receiver;
                            if ((u32) (opcode - op_aload_0) <= 3
                                    && ATOMIC_LOAD_ACQUIRE8(pc + 1) == op_putfield_ref) {
                                (sp++)->rvalue = localvar[opcode - op_aload_0].rvalue;
                                r->pc = ++pc;
                                goto label_putfield_ref;
                            }
                            if ((u32) (opcode - op_iload_0) <= 3
                                    && ATOMIC_LOAD_ACQUIRE8(pc + 1) == op_putfield_int) {
                                stack_store_i(sp++, localvar[opcode - op_iload_0].ivalue);
                                r->pc = ++pc;
                                goto label_putfield_int;
                            }
                            // Constructors commonly start with aload_0; invokespecial.
                            if (opcode == op_invokespecial) {
                                r->pc = pc;
                                goto label_direct_call;
                            }
                            if (opcode == op_areturn) goto label_areturn;
                            goto dispatch_opcode;
#else
                            (sp++)->rvalue = receiver;
                            break;
#endif
                        }


                        case op_aload_1: {
                            (sp++)->rvalue = localvar[1].rvalue;
                            pc++;
                            break;
                        }


                        case op_aload_2: {
                            (sp++)->rvalue = localvar[2].rvalue;
                            pc++;
                            break;
                        }


                        case op_aload_3: {
                            (sp++)->rvalue = localvar[3].rvalue;
                            pc++;
                            goto label_after_aload;
                        }


                        case op_iaload:
                        case op_faload: {
                            // Array lengths are nonnegative, so one unsigned check also rejects negative indices.
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                s32 value = ((s32 *) jarray_body(arr))[idx];
                                stack_store_i(sp++, value);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("if_aload push arr[%llx].(%d)=%x:%d:%lf into stack\n", (u64) (intptr_t) arr, idx, value, value, sp[-1].fvalue);
#endif
                                pc++;
                            }
                            break;
                        }


                        case op_laload:
                        case op_daload: {
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                s64 value = ((s64 *) jarray_body(arr))[idx];
                                stack_store_l(sp++, value);
                                (sp++);
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("ld_aload push arr[%llx].(%d)=%llx:%lld:%lf into stack\n", (u64) (intptr_t) arr, idx, value, value, sp[-2].dvalue);
#endif

                                pc++;
                            }
                            break;
                        }


                        case op_aaload: {
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                __refer value = ((__refer *) jarray_body(arr))[idx];
                                (sp++)->rvalue = value;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("aaload push arr[%llx].(%d)=%llx:%lld into stack\n", (u64) (intptr_t) arr, idx, (s64) (intptr_t) value, (s64) (intptr_t) value);
#endif

                                pc++;
                            }
                            break;
                        }


                        case op_baload: {
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                s32 value = ((s8 *) jarray_body(arr))[idx];
                                stack_store_i(sp++, value);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("iaload push arr[%llx].(%d)=%x:%d:%lf into stack\n", (u64) (intptr_t) arr, idx, value, value, sp[-1].fvalue);
#endif

                                pc++;
                            }
                            break;
                        }


                        case op_caload:
                        FUSED_TARGET(label_caload) {
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                s32 value = ((u16 *) jarray_body(arr))[idx];
                                stack_store_i(sp++, value);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("iaload push arr[%llx].(%d)=%x:%d:%lf into stack\n", (u64) (intptr_t) arr, idx, value, value, sp[-1].fvalue);
#endif

                                pc++;
                            }
#if INTERP_FUSE
                            opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                            if (opcode == op_castore) {
                                r->pc = pc;
                                goto label_castore;
                            }
                            if (opcode == op_istore) {
                                stack_store_i(localvar + pc[1], (--sp)->ivalue);
                                pc += 2;
                                opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                            } else if ((u32) (opcode - op_iload_0) <= 3) {
                                stack_store_i(sp++, localvar[opcode - op_iload_0].ivalue);
                                ++pc;
                                opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                            }
                            if (opcode == op_aload) goto label_aload;
                            if (opcode == op_if_icmpeq) goto label_icmpeq;
                            if (opcode == op_if_icmpne) goto label_icmpne;
                            goto dispatch_opcode;
#else
                            break;
#endif
                        }


                        case op_saload: {
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                s32 value = ((s16 *) jarray_body(arr))[idx];
                                stack_store_i(sp++, value);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("iaload push arr[%llx].(%d)=%x:%d:%lf into stack\n", (u64) (intptr_t) arr, idx, value, value, sp[-1].fvalue);
#endif

                                pc++;
                            }
                            break;
                        }


                        case op_istore:
                        case op_fstore: {
                            stack_store_i(&localvar[(u8) pc[1]], (--sp)->ivalue);
                            pc += 2;
                            break;
                        }

                        case op_astore: {
                            localvar[(u8) pc[1]].rvalue = (--sp)->rvalue;
                            pc += 2;
#if INTERP_FUSE
                            if (ATOMIC_LOAD_ACQUIRE8(pc) == op_aload) {
                                (sp++)->rvalue = localvar[pc[1]].rvalue;
                                pc += 2;
                                goto label_after_aload;
                            }
#endif
                            break;
                        }


                        case op_lstore:
                        case op_dstore: {
                            --sp;
                            --sp;
                            stack_store_l(&localvar[(u8) pc[1]], (sp)->lvalue);
                            pc += 2;

                            break;
                        }

                        case op_fstore_0:
                        case op_fstore_1:
                        case op_fstore_2:
                        case op_fstore_3:
                        case op_istore_0:
                        case op_istore_1:
                        case op_istore_2:
                        case op_istore_3: {
                            // Both opcode groups contain four consecutive local indices.
                            const u8 n = (opcode - op_istore_0) & 3;
                            stack_store_i(localvar + n, sp[-1].ivalue);
                            ++pc;
#if INTERP_FUSE
                            opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                            if (opcode == op_iload_0 + n) {
                                ++pc;
                                opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                                if (opcode == op_iload_0 + n) {
                                    // Keep a second copy of the value still on the stack.
                                    const s32 value = sp[-1].ivalue;
                                    stack_store_i(sp++, value);
                                    ++pc;
                                    break;
                                }
                            } else {
                                --sp;
                                if (opcode == op_iinc) goto label_iinc;
                            }
                            goto dispatch_opcode;
#else
                            --sp;
                            break;
#endif
                        }

                        case op_dstore_0:
                        case op_lstore_0: {
                            --sp;
                            stack_store_l(&localvar[0], (--sp)->lvalue);
                            pc++;
                            break;
                        }

                        case op_dstore_1:
                        case op_lstore_1: {
                            --sp;
                            stack_store_l(&localvar[1], (--sp)->lvalue);
                            pc++;
                            break;
                        }

                        case op_dstore_2:
                        case op_lstore_2: {
                            --sp;
                            stack_store_l(&localvar[2], (--sp)->lvalue);
                            pc++;
                            break;
                        }

                        case op_dstore_3:
                        case op_lstore_3: {
                            --sp;
                            stack_store_l(&localvar[3], (--sp)->lvalue);
                            pc++;
                            break;
                        }

                        case op_astore_0:
                        case op_astore_1:
                        case op_astore_2:
                        case op_astore_3: {
                            const u8 n = opcode - op_astore_0;
                            localvar[n].rvalue = sp[-1].rvalue;
                            ++pc;
#if INTERP_FUSE
                            if (ATOMIC_LOAD_ACQUIRE8(pc) == op_aload_0 + n) {
                                ++pc;
                                break;
                            }
#endif
                            --sp;
                            break;
                        }

                        case op_fastore:
                        case op_iastore: {
                            s32 value = (--sp)->ivalue;
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                ((s32 *) jarray_body(arr))[idx] = value;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("iastore: save array[%llx].(%d)=%d)\n", (s64) (intptr_t) arr, idx, value);
#endif

                                pc++;
                            }
                            break;
                        }


                        case op_dastore:
                        case op_lastore: {
                            --sp;
                            s64 value = (--sp)->lvalue;
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                ((s64 *) jarray_body(arr))[idx] = value;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("iastore: save array[%llx].(%d)=%lld)\n", (s64) (intptr_t) arr, idx, value);
#endif

                                pc++;
                            }
                            break;
                        }


                        case op_aastore: {
                            __refer value = (--sp)->rvalue;
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else if (!jarray_reference_store_check(arr, value)) {
                                goto label_arraystore_throw;
                            } else {
                                ((__refer *) jarray_body(arr))[idx] = value;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("iastore: save array[%llx].(%d)=%llx)\n", (s64) (intptr_t) arr, idx, (s64) (intptr_t) value);
#endif

                                pc++;
                            }
                            break;
                        }


                        case op_bastore: {
                            s32 value = (--sp)->ivalue;
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                ((s8 *) jarray_body(arr))[idx] = (s8) value;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("iastore: save array[%llx].(%d)=%d)\n", (s64) (intptr_t) arr, idx, value);
#endif

                                pc++;
                            }
                            break;
                        }


                        case op_castore:
                        FUSED_TARGET(label_castore) {
                            s32 value = (--sp)->ivalue;
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                ((u16 *) jarray_body(arr))[idx] = (u16) value;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("iastore: save array[%llx].(%d)=%d)\n", (s64) (intptr_t) arr, idx, value);
#endif

                                pc++;
                            }
#if INTERP_FUSE
                            if (ATOMIC_LOAD_ACQUIRE8(pc) == op_iinc) goto label_iinc;
#endif
                            break;
                        }


                        case op_sastore: {
                            s32 value = (--sp)->ivalue;
                            s32 idx = (--sp)->ivalue;
                            Instance *arr = (--sp)->rvalue;
                            if (!arr) {
                                goto label_null_throw;
                            } else if ((u32) idx >= (u32) jarray_length(arr)) {
                                goto label_outofbounds_throw;
                            } else {
                                ((s16 *) jarray_body(arr))[idx] = (s16) value;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("iastore: save array[%llx].(%d)=%d)\n", (s64) (intptr_t) arr, idx, value);
#endif

                                pc++;
                            }
                            break;
                        }


                        case op_pop: {
                            --sp;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("pop\n");
#endif
                            pc++;

                            break;
                        }


                        case op_pop2: {
                            --sp;
                            --sp;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("pop2\n");
#endif
                            pc++;

                            break;
                        }


                        case op_dup: {
#if INTERP_FUSE
                            // A resolved int field increment leaves the previous value on the stack.
                            if (ATOMIC_LOAD_ACQUIRE8(pc + 1) == op_getfield_int
                                    && ATOMIC_LOAD_ACQUIRE8(pc + 4) == op_dup_x1
                                    && ATOMIC_LOAD_ACQUIRE8(pc + 5) == op_iconst_1) {
                                const u8 op = ATOMIC_LOAD_ACQUIRE8(pc + 6);
                                if ((op == op_iadd || op == op_isub)
                                        && ATOMIC_LOAD_ACQUIRE8(pc + 7) == op_putfield_int) {
                                    Instance *obj = sp[-1].rvalue;
                                    if (!obj) {
                                        r->pc = ++pc;
                                        goto label_null_throw;
                                    }
                                    const s32 value = getFieldInt(getInstanceFieldPtrByOffset(obj, bc_read_u16(pc + 2)));
                                    c8 *dst = getInstanceFieldPtrByOffset(obj, bc_read_u16(pc + 8));
                                    setFieldInt(dst, (s32) ((u32) value + (op == op_iadd ? 1u : (u32) -1)));
                                    stack_store_i(sp - 1, value);
                                    pc += 10;
                                    break;
                                }
                            }
#endif
                            *(sp - 0) = *(sp - 1);
                            sp++;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dup\n");
#endif
                            pc++;

                            break;
                        }


                        case op_dup_x1: {
                            *(sp - 0) = *(sp - 1);
                            *(sp - 1) = *(sp - 2);
                            *(sp - 2) = *(sp - 0);
                            sp++;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dup_x1\n");
#endif
                            pc++;

                            break;
                        }


                        case op_dup_x2: {
                            *(sp - 0) = *(sp - 1);
                            *(sp - 1) = *(sp - 2);
                            *(sp - 2) = *(sp - 3);
                            *(sp - 3) = *(sp - 0);
                            sp++;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dup_x2 \n");
#endif
                            pc++;

                            break;
                        }


                        case op_dup2: {
                            *(sp - 0) = *(sp - 2);
                            *(sp + 1) = *(sp - 1);
                            sp++;
                            sp++;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dup2\n");
#endif
                            pc++;

                            break;
                        }


                        case op_dup2_x1: {
                            sp++;
                            sp++;
                            *(sp - 1) = *(sp - 3);
                            *(sp - 2) = *(sp - 4);
                            *(sp - 3) = *(sp - 5);
                            *(sp - 5) = *(sp - 2);
                            *(sp - 4) = *(sp - 1);


#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dup2_x1\n");
#endif
                            pc++;

                            break;
                        }


                        case op_dup2_x2: {
                            sp++;
                            sp++;
                            *(sp - 1) = *(sp - 3);
                            *(sp - 2) = *(sp - 4);
                            *(sp - 3) = *(sp - 5);
                            *(sp - 4) = *(sp - 6);
                            *(sp - 6) = *(sp - 2);
                            *(sp - 5) = *(sp - 1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dup2_x2\n");
#endif
                            pc++;

                            break;
                        }


                        case op_swap: {
                            *(sp - 0) = *(sp - 2);
                            *(sp - 2) = *(sp - 1);
                            *(sp - 1) = *(sp - 0);


#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("swap\n");
#endif
                            pc++;

                            break;
                        }


                        case op_iadd: {
                            --sp;
                            (sp - 1)->ivalue += (sp - 0)->ivalue;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("iadd:  %d\n", (sp - 1)->ivalue);
#endif
                            pc++;

                            break;
                        }


                        case op_ladd: {
                            --sp;
                            --sp;
                            (sp - 2)->lvalue += (sp - 0)->lvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ladd:  %lld\n", (sp - 2)->lvalue);
#endif
                            pc++;

                            break;
                        }


                        case op_fadd: {
                            --sp;
                            (sp - 1)->fvalue += (sp - 0)->fvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("fadd:  %f\n", (sp - 1)->fvalue);
#endif
                            pc++;

                            break;
                        }


                        case op_dadd: {
                            --sp;
                            --sp;
                            (sp - 2)->dvalue += (sp - 0)->dvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dadd:  %lf\n", (sp - 2)->dvalue);
#endif
                            pc++;

                            break;
                        }


                        case op_isub: {
                            --sp;
                            (sp - 1)->ivalue -= (sp - 0)->ivalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("isub :  %d\n", (sp - 1)->ivalue);
#endif
                            pc++;

                            break;
                        }


                        case op_lsub: {
                            --sp;
                            --sp;
                            (sp - 2)->lvalue -= (sp - 0)->lvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lsub:  %lld\n", (sp - 2)->lvalue);
#endif
                            pc++;

                            break;
                        }


                        case op_fsub: {
                            --sp;
                            (sp - 1)->fvalue -= (sp - 0)->fvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("fsub:  %f\n", (sp - 1)->fvalue);
#endif
                            pc++;

                            break;
                        }


                        case op_dsub: {
                            --sp;
                            --sp;
                            (sp - 2)->dvalue -= (sp - 0)->dvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dsub:  %lf\n", (sp - 2)->dvalue);
#endif

                            pc++;

                            break;
                        }


                        case op_imul: {
                            --sp;
                            (sp - 1)->ivalue *= (sp - 0)->ivalue;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("imul:  %d\n", (sp - 1)->ivalue);
#endif
                            pc++;

                            break;
                        }


                        case op_lmul: {
                            --sp;
                            --sp;
                            (sp - 2)->lvalue *= (sp - 0)->lvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lmul:  %lld\n", (sp - 2)->lvalue);
#endif
                            pc++;

                            break;
                        }


                        case op_fmul: {
                            --sp;
                            (sp - 1)->fvalue *= (sp - 0)->fvalue;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("fmul:  %f\n", (sp - 1)->fvalue);
#endif
                            pc++;

                            break;
                        }


                        case op_dmul: {
                            --sp;
                            --sp;
                            (sp - 2)->dvalue *= (sp - 0)->dvalue;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dmul:  %lf\n", (sp - 2)->dvalue);
#endif
                            pc++;

                            break;
                        }


                        case op_idiv: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("idiv:  %d\n", (sp - 1)->ivalue);
#endif
                            if (!(sp - 1)->ivalue) {
                                goto label_arrithmetic_throw;
                            } else {
                                --sp;
                                if ((sp - 1)->ivalue == INT_MIN && (sp - 0)->ivalue == -1) {
                                    (sp - 1)->ivalue = INT_MIN;
                                } else {
                                    (sp - 1)->ivalue /= (sp - 0)->ivalue;
                                }
                                pc++;
                            }

                            break;
                        }


                        case op_ldiv: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ldiv:  %lld\n", (sp - 2)->lvalue);
#endif
                            if (!(sp - 2)->lvalue) {
                                goto label_arrithmetic_throw;
                            } else {
                                --sp;
                                --sp;
                                if ((sp - 2)->lvalue == LLONG_MIN && (sp - 0)->lvalue == -1) {
                                    (sp - 2)->lvalue = LLONG_MIN;
                                } else {
                                    (sp - 2)->lvalue /= (sp - 0)->lvalue;
                                }
                                pc++;
                            }

                            break;
                        }


                        case op_fdiv: {
                            // there isn't r exception throw
                            // https://github.com/digitalgust/miniJVM/issues/30
                            --sp;
                            (sp - 1)->fvalue /= (sp - 0)->fvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("fdiv:  %f\n", (sp - 1)->fvalue);
#endif
                            pc++;
                            break;
                        }

                        case op_ddiv: {
                            // there isn't r exception throw
                            // https://github.com/digitalgust/miniJVM/issues/30
                            --sp;
                            --sp;
                            (sp - 2)->dvalue /= (sp - 0)->dvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ddiv:  %lf\n", (sp - 2)->dvalue);
#endif
                            pc++;
                            break;
                        }


                        case op_irem: {
                            if (!(sp - 1)->ivalue) {
                                goto label_arrithmetic_throw;
                            } else {
                                --sp;
                                if ((sp - 1)->ivalue == INT_MIN && (sp - 0)->ivalue == -1) {
                                    (sp - 1)->ivalue = 0;
                                } else {
                                    (sp - 1)->ivalue %= (sp - 0)->ivalue;
                                }
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("irem:  %d\n", (sp - 1)->ivalue);
#endif
                                pc++;
                            }
                            break;
                        }


                        case op_lrem: {
                            if (!(sp - 2)->lvalue) {
                                goto label_arrithmetic_throw;
                            } else {
                                --sp;
                                --sp;
                                if ((sp - 2)->lvalue == LLONG_MIN && (sp - 0)->lvalue == -1) {
                                    (sp - 2)->lvalue = 0;
                                } else {
                                    (sp - 2)->lvalue %= (sp - 0)->lvalue;
                                }

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("lrem:  %lld\n", (sp - 2)->lvalue);
#endif
                                pc++;
                            }
                            break;
                        }


                        case op_frem: {
                            // there isn't r exception throw
                            // https://github.com/digitalgust/miniJVM/issues/30
                            --sp;
                            r->fval1 = (sp - 0)->fvalue;
                            r->fval2 = (sp - 1)->fvalue;
                            f32 v = r->fval2 - ((s32) (r->fval2 / r->fval1) * r->fval1);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("frem:  %f\n", (sp - 1)->fvalue);
#endif
                            (sp - 1)->fvalue = v;
                            pc++;
                            break;
                        }


                        case op_drem: {
                            // there isn't r exception throw
                            // https://github.com/digitalgust/miniJVM/issues/30
                            --sp;
                            --sp;
                            r->dval1 = (sp - 0)->dvalue;
                            r->dval2 = (sp - 2)->dvalue;
                            f64 v = r->dval2 - ((s64) (r->dval2 / r->dval1) * r->dval1);;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("drem:  %lf\n", (sp - 2)->dvalue);
#endif
                            (sp - 2)->dvalue = v;
                            pc++;
                            break;
                        }


                        case op_ineg: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ineg:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->ivalue = -(sp - 1)->ivalue;
                            pc++;

                            break;
                        }


                        case op_lneg: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lneg:  %lld\n", (sp - 2)->lvalue);
#endif
                            (sp - 2)->lvalue = -(sp - 2)->lvalue;
                            pc++;

                            break;
                        }


                        case op_fneg: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("fneg:  %f\n", (sp - 1)->fvalue);
#endif
                            (sp - 1)->fvalue = -(sp - 1)->fvalue;
                            pc++;

                            break;
                        }


                        case op_dneg: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("dneg:  %lf\n", (sp - 2)->dvalue);
#endif
                            (sp - 2)->dvalue = -(sp - 2)->dvalue;
                            pc++;

                            break;
                        }


                        case op_ishl: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ishl: %x << %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue <<= (sp - 0)->ivalue;
                            pc++;

                            break;
                        }


                        case op_lshl: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lshl: %llx << %x  \n", (sp - 3)->lvalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 2)->lvalue <<= (sp - 0)->ivalue;
                            pc++;

                            break;
                        }


                        case op_ishr: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ishr: %x >> %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue >>= (sp - 0)->ivalue;
                            pc++;

                            break;
                        }


                        case op_lshr: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lshr: %llx >> %x  \n", (sp - 3)->lvalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 2)->lvalue >>= (sp - 0)->ivalue;
                            pc++;

                            break;
                        }


                        case op_iushr: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("iushr: %x >>> %x  \n", (sp - 2)->uivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->uivalue >>= (sp - 0)->ivalue;
                            pc++;

                            break;
                        }


                        case op_lushr: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lushr: %llx >>> %x   \n", (sp - 3)->ulvalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 2)->ulvalue >>= (sp - 0)->ivalue;
                            pc++;

                            break;
                        }


                        case op_iand: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("iand: %x & %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue &= (sp - 0)->ivalue;
                            pc++;

                            break;
                        }


                        case op_land: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("land: %llx  &  %llx  \n", (sp - 4)->lvalue, (sp - 2)->lvalue);
#endif
                            --sp;
                            --sp;
                            (sp - 2)->lvalue &= (sp - 0)->lvalue;
                            pc++;

                            break;
                        }


                        case op_ior: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ior: %x & %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue |= (sp - 0)->ivalue;
                            pc++;

                            break;
                        }


                        case op_lor: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lor: %llx  |  %llx   \n", (sp - 4)->lvalue, (sp - 2)->lvalue);
#endif
                            --sp;
                            --sp;
                            (sp - 2)->lvalue |= (sp - 0)->lvalue;
                            pc++;

                            break;
                        }


                        case op_ixor: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ixor: %x ^ %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue ^= (sp - 0)->ivalue;
                            pc++;

                            break;
                        }


                        case op_lxor: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lxor: %llx  ^  %llx  \n", (sp - 4)->lvalue, (sp - 2)->lvalue);
#endif
                            --sp;
                            --sp;
                            (sp - 2)->lvalue ^= (sp - 0)->lvalue;
                            pc++;

                            break;
                        }


                        case op_iinc:
                        FUSED_TARGET(label_iinc) {
                            u8 index = pc[1];
                            s8 delta = (s8) pc[2];
                            localvar[index].uivalue += (u32) delta;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("iinc: localvar(%d) = %d, inc %d\n", index, localvar[index].ivalue, delta);
#endif
                            pc += 3;
#if !_JVM_DEBUG_BYTECODE_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 5
                            // A javac for-loop commonly ends with iinc followed by goto.
                            // Use the normal branch handler so GC and OSR still see the backedge.
                            if (!INTERP_HAS_CLIENTS() && ATOMIC_LOAD_ACQUIRE8(pc) == op_goto) {
                                goto label_goto;
                            }
#if INTERP_FUSE
                            if (ATOMIC_LOAD_ACQUIRE8(pc) == op_iload) {
                                goto label_iload;
                            }
#endif
#endif
                            break;
                        }


                        case op_i2l: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("i2l:  %d\n", (sp - 1)->ivalue);
#endif
                            ++sp;
                            stack_store_l(sp - 2, (s64) (sp - 2)->ivalue);
                            pc++;

                            break;
                        }


                        case op_i2f: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("i2f:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->fvalue = (f32) (sp - 1)->ivalue;
                            pc++;

                            break;
                        }


                        case op_i2d: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("i2d:  %d\n", (sp - 1)->ivalue);
#endif
                            ++sp;
                            stack_store_d(sp - 2, (f64) (sp - 2)->ivalue);
                            pc++;

                            break;
                        }


                        case op_l2i: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("l2i:  %lld\n", (sp - 2)->lvalue);
#endif
                            --sp;
                            (sp - 1)->ivalue = (s32) (sp - 1)->lvalue;
                            pc++;

                            break;
                        }


                        case op_l2f: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("l2f:  %lld\n", (sp - 2)->lvalue);
#endif
                            --sp;
                            (sp - 1)->fvalue = (f32) (sp - 1)->lvalue;
                            pc++;

                            break;
                        }


                        case op_l2d: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("l2d:  %lld\n", (sp - 2)->lvalue);
#endif
                            (sp - 2)->dvalue = (f64) (sp - 2)->lvalue;
                            pc++;

                            break;
                        }


                        case op_f2i: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("f2i: %f\n", (sp - 1)->fvalue);
#endif
                            (sp - 1)->ivalue = jvm_float_to_int((sp - 1)->fvalue);
                            pc++;

                            break;
                        }


                        case op_f2l: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("f2l: %f\n", (sp - 1)->fvalue);
#endif
                            ++sp;
                            stack_store_l(sp - 2, jvm_float_to_long((sp - 2)->fvalue));
                            pc++;

                            break;
                        }


                        case op_f2d: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("f2d: %f\n", (sp - 1)->fvalue);
#endif
                            ++sp;
                            stack_store_d(sp - 2, (f64) (sp - 2)->fvalue);
                            pc++;

                            break;
                        }


                        case op_d2i: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("d2i: %lf\n", (sp - 2)->dvalue);
#endif
                            --sp;
                            (sp - 1)->ivalue = jvm_double_to_int((sp - 1)->dvalue);
                            pc++;

                            break;
                        }


                        case op_d2l: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("d2l: %lf\n", (sp - 2)->dvalue);
#endif
                            (sp - 2)->lvalue = jvm_double_to_long((sp - 2)->dvalue);
                            pc++;

                            break;
                        }


                        case op_d2f: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("d2f: %lf\n", (sp - 2)->dvalue);
#endif
                            --sp;
                            (sp - 1)->fvalue = (f32) (sp - 1)->dvalue;
                            pc++;

                            break;
                        }


                        case op_i2b: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("i2b:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->ivalue = (s8) (sp - 1)->ivalue;
                            pc++;

                            break;
                        }


                        case op_i2c: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("i2c:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->ivalue = (u16) (sp - 1)->ivalue;
                            pc++;

                            break;
                        }

                        case op_i2s: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("i2s:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->ivalue = (s16) (sp - 1)->ivalue;
                            pc++;

                            break;
                        }


                        case op_lcmp: {
                            --sp;
                            r->lval1 = (--sp)->lvalue;
                            --sp;
                            r->lval2 = (--sp)->lvalue;
                            s32 result = r->lval2 == r->lval1 ? 0 : (r->lval2 > r->lval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lcmp: %llx cmp %llx = %d\n", r->lval2, r->lval1, result);
#endif
                            stack_store_i(sp++, result);

                            pc++;

                            break;
                        }


                        case op_fcmpl: {
                            r->fval1 = (--sp)->fvalue;
                            r->fval2 = (--sp)->fvalue;
                            if ((sp + 0)->uivalue == 0x7fc00000 || (sp + 1)->uivalue == 0x7fc00000) {
                                stack_store_i(sp++, -1);
                            } else {
                                s32 result = r->fval2 == r->fval1 ? 0 : (r->fval2 > r->fval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("fcmpl: %f < %f = %d\n", r->fval2, r->fval1, result);
#endif
                                stack_store_i(sp++, result);
                            }
                            pc++;

                            break;
                        }


                        case op_fcmpg: {
                            r->fval1 = (--sp)->fvalue;
                            r->fval2 = (--sp)->fvalue;
                            if ((sp + 0)->uivalue == 0x7fc00000 || (sp + 1)->uivalue == 0x7fc00000) {
                                stack_store_i(sp++, 1);
                            } else {
                                s32 result = r->fval2 == r->fval1 ? 0 : (r->fval2 > r->fval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("fcmpg: %f > %f = %d\n", r->fval2, r->fval1, result);
#endif
                                stack_store_i(sp++, result);
                            }
                            pc++;

                            break;
                        }


                        case op_dcmpl: {
                            --sp;
                            r->dval1 = (--sp)->dvalue;
                            --sp;
                            r->dval2 = (--sp)->dvalue;
                            if ((sp + 0)->ulvalue == 0x7ff8000000000000L || (sp + 2)->ulvalue == 0x7ff8000000000000L) {
                                stack_store_i(sp++, -1);
                            } else {
                                s32 result = r->dval2 == r->dval1 ? 0 : (r->dval2 > r->dval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("dcmpl: %lf < %lf = %d\n", r->lval2, r->dval1, result);
#endif
                                stack_store_i(sp++, result);
                            }
                            pc++;

                            break;
                        }


                        case op_dcmpg: {
                            --sp;
                            r->dval1 = (--sp)->dvalue;
                            --sp;
                            r->dval2 = (--sp)->dvalue;
                            if ((sp + 0)->ulvalue == 0x7ff8000000000000L || (sp + 2)->ulvalue == 0x7ff8000000000000L) {
                                stack_store_i(sp++, 1);
                            } else {
                                s32 result = r->dval2 == r->dval1 ? 0 : (r->dval2 > r->dval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("dcmpg: %lf > %lf = %d\n", r->lval2, r->dval1, result);
#endif
                                stack_store_i(sp++, result);
                            }
                            pc++;

                            break;
                        }


                        case op_ifeq:
                        FUSED_TARGET(label_ifeq) {
                            s32 value = (--sp)->ivalue;
                            if (value == 0) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ifeq: %d == 0  then jump \n", value);
#endif


                            break;
                        }


                        case op_ifne: {
                            s32 value = (--sp)->ivalue;
                            if (value != 0) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ifne: %d != 0  then jump\n", value);
#endif


                            break;
                        }


                        case op_iflt:
                        FUSED_TARGET(label_iflt) {
                            s32 value = (--sp)->ivalue;
                            if (value < 0) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("iflt: %d < 0  then jump  \n", value);
#endif


                            break;
                        }


                        case op_ifge: {
                            s32 value = (--sp)->ivalue;
                            if (value >= 0) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ifge: %d >= 0  then jump \n", value);
#endif


                            break;
                        }


                        case op_ifgt: {
                            s32 value = (--sp)->ivalue;
                            if (value > 0) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ifgt: %d > 0  then jump \n", value);
#endif


                            break;
                        }


                        case op_ifle: {
                            s32 value = (--sp)->ivalue;
                            if (value <= 0) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ifle: %d <= 0  then jump \n", value);
#endif


                            break;
                        }


                        case op_if_icmpeq:
                        FUSED_TARGET(label_icmpeq) {
                            s32 rhs = (--sp)->ivalue;
                            s32 lhs = (--sp)->ivalue;
                            if (lhs == rhs) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("if_icmpeq: %d == %d \n", lhs, rhs);
#endif

                            break;
                        }


                        case op_if_icmpne:
                        FUSED_TARGET(label_icmpne) {
                            s32 rhs = (--sp)->ivalue;
                            s32 lhs = (--sp)->ivalue;
                            if (lhs != rhs) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("if_icmpne: %d != %d \n", lhs, rhs);
#endif

                            break;
                        }


                        case op_if_icmplt:
                        FUSED_TARGET(label_icmplt) {
                            s32 rhs = (--sp)->ivalue;
                            s32 lhs = (--sp)->ivalue;
                            if (lhs < rhs) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("if_icmplt: %d < %d \n", lhs, rhs);
#endif

                            break;
                        }


                        case op_if_icmpge:
                        FUSED_TARGET(label_icmpge) {
                            s32 rhs = (--sp)->ivalue;
                            s32 lhs = (--sp)->ivalue;
                            if (lhs >= rhs) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("if_icmpge: %d >= %d \n", lhs, rhs);
#endif

#if INTERP_FUSE
                            goto label_loop_target;
#else
                            break;
#endif
                        }


                        case op_if_icmpgt: {
                            s32 rhs = (--sp)->ivalue;
                            s32 lhs = (--sp)->ivalue;
                            if (lhs > rhs) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("if_icmpgt: %d > %d \n", lhs, rhs);
#endif

                            break;
                        }


                        case op_if_icmple: {
                            s32 rhs = (--sp)->ivalue;
                            s32 lhs = (--sp)->ivalue;
                            if (lhs <= rhs) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("if_icmple: %d <= %d \n", lhs, rhs);
#endif

                            break;
                        }


                        case op_if_acmpeq: {
                            __refer rhs = (--sp)->rvalue;
                            __refer lhs = (--sp)->rvalue;
                            if (lhs == rhs) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("if_acmpeq: %lld == %lld \n", (s64) (intptr_t) lhs, (s64) (intptr_t) rhs);
#endif

                            break;
                        }


                        case op_if_acmpne: {
                            __refer rhs = (--sp)->rvalue;
                            __refer lhs = (--sp)->rvalue;
                            if (lhs != rhs) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("if_acmpne: %lld != %lld \n", (s64) (intptr_t) lhs, (s64) (intptr_t) rhs);
#endif

                            break;
                        }


                        case op_goto:
#if !_JVM_DEBUG_BYTECODE_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 5
                        label_goto:
#endif
                        {
                            s32 offset = bc_read_s16(pc + 1);
                            pc += offset;
                            check_gc_pause(offset);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("goto: %d\n", offset);
#endif
#if INTERP_FUSE
                            // Common loop tests and loop bodies start by loading a local.
                        label_loop_target:
                            opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                            if (opcode == op_aload) goto label_aload;
                            if (opcode == op_iload) goto label_iload;
                            if ((u32) (opcode - op_iload_0) <= 3) {
                                stack_store_i(sp++, localvar[opcode - op_iload_0].ivalue);
                                ++pc;
                                goto label_after_iload;
                            }
                            goto dispatch_opcode;
#else
                            break;
#endif
                        }


                        case op_jsr: {
                            r->offset = bc_read_s16(pc + 1);
                            (sp++)->rvalue = (pc + 3);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("jsr: %d\n", r->offset);
#endif
                            pc += r->offset;
                            break;
                        }


                        case op_ret: {
                            __returnaddress addr = (__refer) (intptr_t) localvar[(u8) pc[1]].rvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ret: %x\n", (s64) (intptr_t) addr);
#endif
                            pc = (u8 *) addr;
                            break;
                        }


                        case op_tableswitch: {
                            // Switch padding is relative to the start of the method.
                            const u8 *table = pc + (4 - ((pc - r->method->converted_code->code) & 3));
                            s32 low = bc_read_s32(table + 4);
                            s32 high = bc_read_s32(table + 8);
                            s32 key = (--sp)->ivalue;
                            s32 offset = key < low || key > high
                                ? bc_read_s32(table)
                                : bc_read_s32(table + 12 + (key - low) * 4);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("tableswitch: key=%d, offset=%d\n", key, offset);
#endif
                            pc += offset;
                            check_gc_pause(offset);
                            break;
                        }

                        case op_lookupswitch: {
                            const u8 *table = pc + (4 - ((pc - r->method->converted_code->code) & 3));
                            const u8 *pairs = table + 8;
                            s32 count = bc_read_s32(table + 4);
                            s32 key = (--sp)->ivalue;
                            s32 offset = bc_read_s32(table);
                            // Keys are sorted as signed ints. Scan short lists directly.
                            if (count < 16) {
                                for (s32 i = 0; i < count; ++i) {
                                    if (bc_read_s32(pairs + 8 * i) == key) {
                                        offset = bc_read_s32(pairs + 8 * i + 4);
                                        break;
                                    }
                                }
                            } else {
                                s32 lo = 0, hi = count;
                                while (lo < hi) {
                                    s32 mid = lo + (hi - lo) / 2;
                                    const u8 *pair = pairs + 8 * mid;
                                    s32 match = bc_read_s32(pair);
                                    if (match < key) {
                                        lo = mid + 1;
                                    } else if (match > key) {
                                        hi = mid;
                                    } else {
                                        offset = bc_read_s32(pair + 4);
                                        break;
                                    }
                                }
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("lookupswitch: key=%d, offset=%d\n", key, offset);
#endif
                            pc += offset;
                            check_gc_pause(offset);
                            break;
                        }


                        // The caller's result replaces the arguments at this frame's base.
                        // Numeric stores also clear any references in the reused slots.
                        case op_lreturn:
                        case op_dreturn: {
                            stack_store_l(localvar, sp[-2].lvalue);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ld_return=%lld/[%llx]\n", localvar->lvalue, localvar->lvalue);
#endif
                            sp = localvar + 2;
                            goto label_return_result;
                        }


                        case op_ireturn:
                        case op_freturn: {
                            stack_store_i(localvar, sp[-1].ivalue);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("if_return=%d/%f\n", localvar->ivalue, localvar->fvalue);
#endif
                            sp = localvar + 1;
                            goto label_return_result;
                        }
                        case op_areturn:
                        FUSED_TARGET(label_areturn) {
                            r->pc = pc;
                            localvar->rvalue = sp[-1].rvalue;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("a_return=[%llx]\n", (s64) (intptr_t) localvar->rvalue);
#endif
                            sp = localvar + 1;
                            goto label_return_result;
                        }


                        case op_return: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("return: \n");
#endif
                            sp = localvar;
                            goto label_return_result;
                        }


                        label_return_result:
#if INTERP_CHAIN_CALLS
                            // No safepoint intervenes on an ordinary return, so SP stays local.
                            // The linked frame owns the caller metadata. Restore method and
                            // pruntime on slow exits, when synchronized cleanup needs them.
                            if (call_depth && !r->method->is_sync) {
                                --call_depth;
                                runtime_recycle_child_inl(r);
                                r = r->parent;
                                r->son = NULL;
                                clazz = r->clazz;
                                localvar = r->localvar;
                                pc = r->pc + 3;
                                opcode = ATOMIC_LOAD_ACQUIRE8(pc);
                                if (opcode == op_aload_0) goto label_aload_0;
                                if (opcode == op_areturn) goto label_areturn;
                                goto dispatch_opcode;
                            }
#endif
                            stack->sp = sp;
                            goto label_exit_while;

                        case op_getstatic: {
                            stack->sp = sp;
                            r->idx = bc_read_u16(pc + 1);
                            r->fi = field_ref_load(class_get_constant_fieldref(clazz, r->idx));
                            if (!r->fi) {
                                r->cfr = class_get_constant_fieldref(clazz, r->idx);
                                stack->sp = sp;
                                r->fi = find_fieldInfo_by_fieldref(clazz, r->cfr->item.index, r);
                                sp = stack->sp;
                                field_ref_publish(r->cfr, r->fi);
                                if (!r->fi) {
                                    r->err_msg = utf8_cstr(r->cfr->name);
                                    goto label_nosuchfield_throw;
                                }
                            }
                            if (!class_is_initialized(r->fi->_this_class)) {
                                stack->sp = sp;
                                ret = class_clinit(r->fi->_this_class, r);
                                if (ret) goto label_exception_handle;
                                sp = stack->sp;
                            }
                            if (r->fi->isrefer) {
                                opcode = op_getstatic_ref;
                            } else {
                                // check variable type to determine s64/s32/f64/f32
                                switch (r->fi->datatype_bytes) {
                                    case 4: {
                                        opcode = op_getstatic_int;
                                        break;
                                    }
                                    case 1: {
                                        opcode = op_getstatic_byte;
                                        break;
                                    }
                                    case 8: {
                                        opcode = op_getstatic_long;
                                        break;
                                    }
                                    case 2: {
                                        if (r->fi->datatype_idx == DATATYPE_JCHAR) {
                                            opcode = op_getstatic_jchar;
                                        } else {
                                            opcode = op_getstatic_short;
                                        }
                                        break;
                                    }
                                    default: {
                                        break;
                                    }
                                }
                            }
                            /* Recursive use during <clinit> is legal, but a failed
                             * initializer must not leave a quickened field site. */
                            if (class_is_initialized(r->fi->_this_class)) ATOMIC_STORE_RELEASE8(pc, opcode);
                            goto dispatch_opcode;
                        }


                        case op_putstatic: {
                            r->idx = bc_read_u16(pc + 1);

                            r->fi = field_ref_load(class_get_constant_fieldref(clazz, r->idx));
                            if (!r->fi) {
                                r->cfr = class_get_constant_fieldref(clazz, r->idx);
                                stack->sp = sp;
                                r->fi = find_fieldInfo_by_fieldref(clazz, r->cfr->item.index, r);
                                sp = stack->sp;

                                field_ref_publish(r->cfr, r->fi);
                                if (!r->fi) {
                                    r->err_msg = utf8_cstr(r->cfr->name);
                                    goto label_nosuchfield_throw;
                                }
                            }
                            if (!class_is_initialized(r->fi->_this_class)) {
                                stack->sp = sp;
                                ret = class_clinit(r->fi->_this_class, r);
                                if (ret) goto label_exception_handle;
                                sp = stack->sp;
                            }
                            if (r->fi->isrefer) {
                                // garbage collection mark
                                opcode = op_putstatic_ref;
                            } else {
                                // check variable type to determain long/s32/f64/f32
                                // non-reference type
                                switch (r->fi->datatype_bytes) {
                                    case 4: {
                                        opcode = op_putstatic_int;
                                        break;
                                    }
                                    case 1: {
                                        opcode = op_putstatic_byte;
                                        break;
                                    }
                                    case 8: {
                                        opcode = op_putstatic_long;
                                        break;
                                    }
                                    case 2: {
                                        opcode = op_putstatic_short;
                                        break;
                                    }
                                    default: {
                                        break;
                                    }
                                }
                            }
                            /* Recursive use during <clinit> is legal, but a failed
                             * initializer must not leave a quickened field site. */
                            if (class_is_initialized(r->fi->_this_class)) ATOMIC_STORE_RELEASE8(pc, opcode);
                            goto dispatch_opcode;
                        }


                        case op_getfield:
                        case op_putfield: {
                            // Another thread may already have replaced the live operand
                            // with an offset. Resolve from the immutable bytecode instead.
                            CodeAttribute *code = r->method->converted_code;
                            u16 index = bc_read_u16(code->bytecode_for_jit + (pc - code->code) + 1);
                            r->cfr = class_get_constant_fieldref(clazz, index);
                            r->fi = field_ref_load(r->cfr);
                            if (!r->fi) {
                                stack->sp = sp;
                                r->fi = find_fieldInfo_by_fieldref(clazz, index, r);
                                sp = stack->sp;
                                if (!r->fi) {
                                    r->err_msg = utf8_cstr(r->cfr->name);
                                    goto label_nosuchfield_throw;
                                }
                                field_ref_publish(r->cfr, r->fi);
                            }

                            u8 fast;
                            int get = opcode == op_getfield;
                            if (r->fi->isrefer) {
                                fast = get ? op_getfield_ref : op_putfield_ref;
                            } else {
                                switch (r->fi->datatype_bytes) {
                                    case 1: fast = get ? op_getfield_byte : op_putfield_byte; break;
                                    case 2:
                                        fast = get ? op_getfield_short : op_putfield_short;
                                        if (get && r->fi->datatype_idx == DATATYPE_JCHAR) fast = op_getfield_jchar;
                                        break;
                                    case 4: fast = get ? op_getfield_int : op_putfield_int; break;
                                    case 8: fast = get ? op_getfield_long : op_putfield_long; break;
                                    default:
                                        r->err_msg = utf8_cstr(r->cfr->name);
                                        goto label_nosuchfield_throw;
                                }
                            }

                            // Only the first resolver writes the operand. Once the fast
                            // opcode is visible, lock-free readers must see a stable offset.
                            spin_lock(&r->jvm->lock_cloader);
                            if (ATOMIC_LOAD_ACQUIRE8(pc) == opcode) {
                                bc_write_u16(pc + 1, r->fi->offset_instance);
                                ATOMIC_STORE_RELEASE8(pc, fast);
                            }
                            spin_unlock(&r->jvm->lock_cloader);
                            break;
                        }

                        case op_invokeinterface:
                        case op_invokevirtual: {
                            // Resolve from the immutable copy. Another thread may already
                            // be replacing the two live operands with the argument and slot indices.
                            CodeAttribute *body = r->method->converted_code;
                            u16 index = bc_read_u16(body->bytecode_for_jit + (pc - body->code) + 1);
                            method_ref = class_get_constant_method_ref(clazz, index);
                            receiver = (sp - 1 - method_ref->para_slots)->ins;
                            if (!receiver) goto label_null_throw;

                            stack->sp = sp;
                            s32 kind = dispatch_kind_load(method_ref);
                            if (kind == DISP_UNRESOLVED) {
                                s32 err = resolve_dispatch_plan(r, method_ref, opcode);
                                sp = stack->sp;
                                if (err) {
                                    push_ref(stack, exception_create_dispatch(err, r));
                                    goto label_exception_handle;
                                }
                                // Resolution may have paused for a moving collection.
                                receiver = (sp - 1 - method_ref->para_slots)->ins;
                                kind = dispatch_kind_load(method_ref);
                            }
                            MethodInfo *selected;
                            s32 err = select_dispatch_target_resolved(method_ref, receiver, opcode, kind, &selected);
                            if (err) {
                                push_ref(stack, exception_create_dispatch(err, r));
                                goto label_exception_handle;
                            }
                            callee = selected;
                            if (opcode == op_invokeinterface) {
                                // Only an InterfaceMethodref has space for the cache.
                                if (method_ref->item.tag != CONSTANT_INTERFACE_METHOD_REF) goto label_invoke_5;
                                interface_cache_add(vm, (ConstantInterfaceMethodRef *) method_ref,
                                                    receiver->mb.clazz->dispatch_id, selected);
                                // Use the reserved byte only as a hint. The receiver may change.
                                if (kind == DISP_ITABLE) {
                                    JClass *rc = receiver->mb.clazz;
                                    for (s32 i = 0; i < rc->itable_length && i < 256; ++i) {
                                        if (rc->itable->rows[i].interface_class == method_ref->disp_owner) {
                                            ATOMIC_STORE_RELEASE8(pc + 4, (u8) i);
                                            break;
                                        }
                                    }
                                }
                                ATOMIC_STORE_RELEASE8(pc, op_invokeinterface_fast);
                                goto label_invoke_5;
                            }
                            if (kind == DISP_VTABLE && (u32) method_ref->disp_slot <= 255
                                && (u32) method_ref->para_slots <= 255) {
                                // Publish once, just like getfield. A slot preserves dynamic
                                // dispatch on overriding methods. Wider operands stay unmodified.
                                spin_lock(&vm->lock_cloader);
                                if (ATOMIC_LOAD_ACQUIRE8(pc) == op_invokevirtual) {
                                    pc[1] = (u8) method_ref->para_slots;
                                    pc[2] = (u8) method_ref->disp_slot;
                                    ATOMIC_STORE_RELEASE8(pc, op_invokevirtual_fast);
                                }
                                spin_unlock(&vm->lock_cloader);
                            }
                            goto label_invoke_3;
                        }

                        // Only initialized, empty instance methods with one receiver slot.
                        case op_invokespecial_fast: {
                            if (!(--sp)->rvalue) goto label_null_throw;
                            pc += 3;
                            break;
                        }
                        case op_invokespecial:
                        case op_invokestatic:
                        case op_invokestatic_fast:
                        FUSED_TARGET(label_direct_call) {
                            method_ref = class_get_constant_method_ref(clazz, bc_read_u16(pc + 1));
                            callee = method_ref->methodInfo;
                            if (!callee) {
                                r->err_msg = utf8_cstr(method_ref->name);
                                goto label_nosuchmethod_throw;
                            }
                            // Direct calls keep their original pool index. The callee's slot
                            // count includes the receiver and both slots of long/double.
                            // A private method can run without ever reading this.
                            if (!callee->is_static && !(sp - callee->para_slots)->rvalue) {
                                sp -= callee->para_slots;
                                goto label_null_throw;
                            }
                            if (callee->is_empty_return && class_is_initialized(callee->_this_class)
                                && !INTERP_HAS_CLIENTS()) {
#if INTERP_FUSE
                                if (opcode == op_invokespecial
                                    && !callee->is_static && callee->para_slots == 1) {
                                    ATOMIC_STORE_RELEASE8(pc, op_invokespecial_fast);
                                }
#endif
                                sp -= callee->para_slots;
                                pc += 3;
                                break;
                            }
                            /* Run the selected target once, keeping the invoking PC until success. */
                        label_invoke_3:
#if INTERP_FAST_CALLS
                            if ((callee->is_getter || callee->is_setter)
                                && !r->thrd_info->is_stop
                                && try_inline_accessor(callee, sp - callee->para_slots)) {
                                sp += callee->return_slots - callee->para_slots;
                                pc += 3;
                                break;
                            }
#endif
#if _JVM_DEBUG_BYTECODE_PROFILE
                            spent = nanoTime() - start_at;
#endif
                            stack->sp = sp;
#if INTERP_CHAIN_CALLS
                            // Keep the Java frame linked, but avoid another C stack frame.
                            ++call_depth;
                            pruntime = r;
                            method = callee;
                            goto label_method_entry;
                        label_resume_invoke_3:
                            pc = r->pc;
#else
                            ret = INTERP_EXECUTE(callee, r);
#endif
                            sp = stack->sp;
                            if (ret) {
                                goto label_exception_handle;
                            }
                            pc += 3;
                            break;
                        }


                        case op_invokedynamic: {
                            r->cid = class_get_invoke_dynamic(clazz, bc_read_u16(pc + 1));
                            callee = ATOMIC_LOAD_ACQUIRE_PTR(&r->cid->make);
                            if (!callee) {
                                r->bootMethod = &clazz->bootstrapMethodAttr->bootstrap_methods[r->cid->bootstrap_method_attr_index];
                                stack->sp = sp;
                                ret = invokedynamic_prepare(r, r->bootMethod, r->cid);
                                sp = stack->sp;
                                if (ret) {
                                    goto label_exception_handle;
                                }
                                callee = ATOMIC_LOAD_ACQUIRE_PTR(&r->cid->make);
                            }
                            if (!callee) {
                                r->err_msg = "Lambda generated method err";
                                goto label_nosuchmethod_throw;
                            }
                            ATOMIC_STORE_RELEASE8(pc, op_invokedynamic_fast);
                            goto label_invoke_5;
                        }


                        case op_new: {
                            r->idx = bc_read_u16(pc + 1);

                            stack->sp = sp;
                            r->other = getClassByConstantClassRef(clazz, r->idx, r);
                            r->ins = NULL;
                            if (r->other) {
                                if (!class_is_initialized(r->other)) {
                                    ret = class_clinit(r->other, r);
                                    if (ret) goto label_exception_handle;
                                }
                                r->ins = instance_create_at_safepoint(r, r->other);
                            }
                            sp = stack->sp;

                            if (!r->ins) {
                                /* Surface WHICH class failed: "new" on an unresolvable class
                                 * must not degrade into a stackless OOM without a trace. */
                                ConstantClassRef *ccf_ = class_get_constant_classref(clazz, r->idx);
                                Utf8String *cname_ = ccf_ ? class_get_utf8_string(clazz, ccf_->stringIndex) : NULL;
                                jvm_printf("[WARN] op_new failed in %s.%s : want=%s resolved=%s\n",
                                           utf8_cstr(r->clazz->name), utf8_cstr(r->method->name),
                                           cname_ ? utf8_cstr(cname_) : "?",
                                           r->other ? utf8_cstr(r->other->name) : "NULL");
                                goto label_outofmemory_throw;
                            }

                            (sp++)->rvalue = r->ins;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("new %s [%llx]\n", utf8_cstr(r->other->name), (s64) (intptr_t) r->ins);
#endif
                            pc += 3;
#if INTERP_FUSE
                            if (ATOMIC_LOAD_ACQUIRE8(pc) == op_dup) {
                                sp->rvalue = sp[-1].rvalue;
                                ++sp;
                                ++pc;
                            }
#endif
                            break;
                        }


                        case op_newarray: {
                            r->idx = pc[1];

                            r->count = (--sp)->ivalue;

                            if (r->count < 0) {
                                goto label_negativearraysize_throw;
                            }

                            stack->sp = sp;
                            r->ins = jarray_create_by_type_index_at_safepoint(r, r->count, r->idx);
                            sp = stack->sp;
                            if (!r->ins) {
                                goto label_outofmemory_throw;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("(a)newarray  [%llx] type:%c , r->count:%d  \n", (s64) (intptr_t) r->ins, getDataTypeTag(r->idx), r->count);
#endif
                            (sp++)->rvalue = r->ins;
                            pc += 2;
                            break;
                        }


                        case op_anewarray: {
                            r->idx = bc_read_u16(pc + 1);

                            r->count = (--sp)->ivalue;
                            if (r->count < 0) {
                                goto label_negativearraysize_throw;
                            }
                            stack->sp = sp;
                            r->other = getArrayClassByConstantClassRef(clazz, r->idx, r);
                            r->ins = r->other ? jarray_create_by_class_at_safepoint(r, r->count, r->other) : NULL;
                            sp = stack->sp;

                            if (!r->ins) {
                                goto label_outofmemory_throw;
                            }

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("(a)newarray  [%llx] type:%d , r->count:%d  \n", (s64) (intptr_t) r->ins, r->other->mb.type, r->count);
#endif
                            (sp++)->rvalue = r->ins;
                            pc += 3;
                            break;
                        }


                        case op_arraylength: {
                            Instance *arr = (--sp)->rvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("arraylength  [%llx].arr_body[%llx] len:%d  \n", (s64) (intptr_t) arr, (s64) (intptr_t) jarray_body(arr), jarray_length(arr));
#endif
                            if (!arr) {
                                goto label_null_throw;
                            } else {
                                stack_store_i(sp++, jarray_length(arr));
                                pc++;
                            }
                            break;
                        }


                        case op_athrow: {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            r->ins = (Instance *) pop_ref(stack);
                            push_ref(stack, (__refer) r->ins);
                            invoke_deepth(r);
                            jvm_printf("athrow  [%llx].exception throws  \n", (s64) (intptr_t) r->ins);
#endif
                            stack->sp = sp;
                            goto label_exception_handle;
                        }


                        case op_checkcast:
                        case op_instanceof: {
                            u16 index = bc_read_u16(pc + 1);
                            Instance *obj = sp[-1].ins;
                            s32 matches = 0;
                            if (obj && (obj->mb.type & (MEM_TYPE_INS | MEM_TYPE_ARR))) {
                                ConstantClassRef *ref = class_get_constant_classref(clazz, index);
                                JClass *target = ATOMIC_LOAD_ACQUIRE_PTR(&ref->clazz);
                                if (!target) {
                                    // Resolution may pause for moving GC. Publish the live
                                    // operand, then reload it from the relocated stack root.
                                    stack->sp = sp;
                                    target = getClassByConstantClassRef(clazz, index, r);
                                    if (!target && stack->sp != sp) goto label_exception_handle;
                                    sp = stack->sp;
                                    obj = sp[-1].ins;
                                }
                                matches = obj && target && (obj->mb.clazz == target || instance_of(obj, target));
                            } else if (obj && opcode == op_checkcast) {
                                // Preserve the VM's special handling of class metadata.
                                matches = checkcast(r, obj, index);
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s %p -> %s\n", opcode == op_checkcast ? "checkcast" : "instanceof",
                                       (void *) obj, utf8_cstr(class_get_constant_classref(clazz, index)->name));
#endif
                            if (opcode == op_checkcast) {
                                if (obj && !matches) {
                                    --sp;
                                    goto label_checkcast_throw;
                                }
                            } else {
                                stack_store_i(sp - 1, matches);
#if INTERP_FUSE
                                if (ATOMIC_LOAD_ACQUIRE8(pc + 3) == op_ifeq) {
                                    pc += 3;
                                    goto label_ifeq;
                                }
#endif
                            }
                            pc += 3;
                            break;
                        }


                        case op_monitorenter: {
                            r->ins = (--sp)->rvalue;
                            stack->sp = sp;
                            if (!r->ins)goto label_null_throw;
                            //jdwp invoke: all java threads are frozen, the jdwp
                            //dispatcher is the only executor - locking is
                            //skipped (a real lock could be owned by a frozen
                            //thread and deadlock the dispatcher)
                            if (!INTERP_IGNORE_SYNC()) {
                                if (jthread_lock(&r->ins->mb, r) != RUNTIME_STATUS_NORMAL) {
                                    ret = RUNTIME_STATUS_ERROR;
                                    goto label_exit_while;
                                }
                            }
                            sp = stack->sp;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("monitorenter  [%llx] %s  \n", (s64) (intptr_t) r->ins, r->ins ? utf8_cstr(r->ins->mb.clazz->name) : "null");
#endif
                            pc++;
                            break;
                        }


                        case op_monitorexit: {
                            r->ins = (--sp)->rvalue;
                            stack->sp = sp;
                            if (!r->ins)goto label_null_throw;
                            //symmetric with op_monitorenter: never unlock a
                            //monitor that was acquired with locking skipped
                            if (!INTERP_IGNORE_SYNC()) {
                                int ret = jthread_unlock(&r->ins->mb, r);
                                if (ret < 0) {
                                    s32 debug = 1;
                                }
                            }
                            sp = stack->sp;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("monitorexit  [%llx] %s  \n", (s64) (intptr_t) r->ins, r->ins ? utf8_cstr(r->ins->mb.clazz->name) : "null");
#endif
                            pc++;
                            break;
                        }


                        case op_wide: {
#if _JVM_DEBUG_LOG_LEVEL > 5

                            invoke_deepth(r);
                            jvm_printf("wide  \n");
#endif
                            pc++;
                            switch (*pc) {
                                case op_iload:
                                case op_fload: {
                                    stack_store_i(sp++, localvar[bc_read_u16(pc + 1)].ivalue);
                                    pc += 3;
                                    break;
                                }
                                case op_aload: {
                                    (sp++)->rvalue = localvar[bc_read_u16(pc + 1)].rvalue;
                                    pc += 3;
                                    break;
                                }
                                case op_lload:
                                case op_dload: {
                                    stack_store_l(sp++, localvar[bc_read_u16(pc + 1)].lvalue);
                                    sp++;
                                    pc += 3;
                                    break;
                                }
                                case op_istore:
                                case op_fstore: {
                                    stack_store_i(&localvar[bc_read_u16(pc + 1)], (--sp)->ivalue);
                                    pc += 3;
                                    break;
                                }
                                case op_astore: {
                                    localvar[bc_read_u16(pc + 1)].rvalue = (--sp)->rvalue;
                                    pc += 3;
                                    break;
                                }
                                case op_lstore:
                                case op_dstore: {
                                    --sp;
                                    stack_store_l(&localvar[bc_read_u16(pc + 1)], (--sp)->lvalue);
                                    pc += 3;
                                    break;
                                }
                                case op_ret: {
                                    __refer addr = (__refer) (intptr_t) localvar[bc_read_u16(pc + 1)].lvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                    invoke_deepth(r);
                                    jvm_printf("wide ret: %x\n", (s64) (intptr_t) addr);
#endif
                                    pc = (u8 *) addr;
                                    break;
                                }
                                case op_iinc: {
                                    u16 index = bc_read_u16(pc + 1);
                                    s16 delta = bc_read_s16(pc + 3);
                                    localvar[index].uivalue += (u32) delta;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                    invoke_deepth(r);
                                    jvm_printf("wide iinc: localvar(%d) = %d, inc %d\n", index, localvar[index].ivalue, delta);
#endif
                                    pc += 5;
                                    break;
                                }
                                default:
                                    r->pc = pc;
                                    _op_notsupport(pc, r);
                            }
                            break;
                        }


                        case op_multianewarray: {
                            //data type index

                            r->ustr = class_get_utf8_string(clazz, bc_read_u16(pc + 1));
                            //array dim
                            r->count = (u8) pc[3];
#ifdef __JVM_OS_VS__
                            s32 dim[32];
#else
                            s32 dim[r->count];
#endif
                            s32 has_negative_dimension = 0;
                            for (r->idx = 0; r->idx < r->count; r->idx++) {
                                dim[r->idx] = (--sp)->ivalue;
                                if (dim[r->idx] < 0) has_negative_dimension = 1;
                            }

                            if (has_negative_dimension) {
                                goto label_negativearraysize_throw;
                            }

                            stack->sp = sp;
                            r->ins = jarray_multi_create(r, dim, r->count, r->ustr, 0);
                            sp = stack->sp;
                            if (!r->ins) {
                                goto label_outofmemory_throw;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("multianewarray  [%llx] type:%s , r->count:%d  \n", (s64) (intptr_t) r->ins, utf8_cstr(r->ustr), r->count);
#endif
                            (sp++)->rvalue = r->ins;
                            pc += 4;
                            break;
                        }


                        case op_ifnull: {
                            __refer ref = (--sp)->rvalue;
                            if (!ref) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ifnull: %p == NULL then jump\n", ref);
#endif


                            break;
                        }


                        case op_ifnonnull: {
                            __refer ref = (--sp)->rvalue;
                            if (ref) {
                                s32 offset = bc_read_s16(pc + 1);
                                pc += offset;
                                check_gc_pause(offset);
                            } else {
                                pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("ifnonnull: %p != NULL then jump\n", ref);
#endif
                            break;
                        }


                        case op_goto_w: {
                            s32 offset = bc_read_s32(pc + 1);
                            pc += offset;
                            check_gc_pause(offset);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("goto: %d\n", offset);
#endif
                            break;
                        }


                        case op_jsr_w: {
                            r->offset = bc_read_s32(pc + 1);
                            (sp++)->rvalue = (pc + 5);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("jsr_w: %d\n", r->offset);
#endif
                            pc += r->offset;
                            break;
                        }


                        case op_breakpoint: {
#if _JVM_DEBUG_LOG_LEVEL > 5

                            invoke_deepth(r);
                            jvm_printf("breakpoint \n");
#endif
                            break;
                        }


                        case op_getstatic_ref: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);

                            (sp++)->rvalue = *((__refer *) ptr);
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: ref  %d = %s.%s \n", "getstatic", (s64) (intptr_t) getFieldRefer(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_long: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            stack_store_l(sp++, *((s64 *) ptr));
                            sp++;
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: long  %d = %s.%s \n", "getstatic", getFieldLong(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_int: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            stack_store_i(sp++, *((s32 *) ptr));
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: int  %d = %s.%s \n", "getstatic", (s32) getFieldInt(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_short: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            stack_store_i(sp++, *((s16 *) ptr));
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: short  %d = %s.%s \n", "getstatic", (s32) getFieldShort(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_jchar: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            stack_store_i(sp++, *((u16 *) ptr));
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: char  %d = %s.%s \n", "getstatic", (s32) (u16) getFieldChar(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_byte: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            stack_store_i(sp++, *((s8 *) ptr));
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: byte  %d = %s.%s \n", "getstatic", (s32) getFieldByte(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }


                        case op_putstatic_ref: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            *((__refer *) ptr) = (--sp)->rvalue;
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: ref  %s.%s = %llx \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), (s64) (intptr_t) getFieldRefer(ptr));
#endif
                            break;
                        }


                        case op_putstatic_long: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            --sp;
                            *((s64 *) ptr) = (--sp)->lvalue;
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: long  %s.%s = %lld \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_putstatic_int: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            *((s32 *) ptr) = (--sp)->ivalue;
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: int  %s.%s = %d \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), (s32) getFieldInt(ptr));
#endif
                            break;
                        }

                        case op_putstatic_short: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            *((s16 *) ptr) = (s16) (--sp)->ivalue;
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: short  %s.%s = %d \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), (s32) getFieldShort(ptr));
#endif
                            break;
                        }

                        case op_putstatic_byte: {
                            u16 index = bc_read_u16(pc + 1);
                            FieldInfo *fi = field_ref_load(class_get_constant_fieldref(clazz, index));
                            c8 *ptr = getStaticFieldPtr(fi);
                            *((s8 *) ptr) = (s8) (--sp)->ivalue;
                            pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(r);
                            jvm_printf("%s: byte  %s.%s = %d \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), (s32) getFieldByte(ptr));
#endif
                            break;
                        }


                        case op_getfield_ref: {
                            u16 offset = bc_read_u16(pc + 1);
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;

                                (sp++)->rvalue = *((__refer *) ptr);
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: ref %llx = %s. \n", "getfield", getFieldRefer(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_long: {
                            u16 offset = bc_read_u16(pc + 1);
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;

                                stack_store_l(sp++, *((s64 *) ptr));
                                sp++;
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: long %lld = %s. \n", "getfield", getFieldLong(ptr), utf8_cstr(ins->mb.clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_int: {
                            u16 offset = bc_read_u16(pc + 1);
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;

                                stack_store_i(sp++, *((s32 *) ptr));
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: int %d = %s  \n", "getfield", (s32) getFieldInt(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_short: {
                            u16 offset = bc_read_u16(pc + 1);
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;

                                stack_store_i(sp++, *((s16 *) ptr));
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: short %d = %s \n", "getfield", (s32) getFieldShort(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_jchar: {
                            u16 offset = bc_read_u16(pc + 1);
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;

                                stack_store_i(sp++, *((u16 *) ptr));
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: char %d = %s \n", "getfield", (s32) (u16) getFieldChar(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_byte: {
                            u16 offset = bc_read_u16(pc + 1);
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;

                                stack_store_i(sp++, *((s8 *) ptr));
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: byte %d = %s \n", "getfield", (s32) getFieldByte(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_putfield_ref:
                        FUSED_TARGET(label_putfield_ref) {
                            u16 offset = bc_read_u16(pc + 1);
                            __refer value = (--sp)->rvalue;
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                // check variable type to determain long/s32/f64/f32
                                c8 *ptr = instance_fields(ins) + offset;
                                *((__refer *) ptr) = value;
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: ref %s\n", "putfield", utf8_cstr(clazz->name));
#endif
                            }
#if INTERP_FUSE
                            if (ATOMIC_LOAD_ACQUIRE8(pc) == op_aload_0) goto label_aload_0;
#endif
                            break;
                        }


                        case op_putfield_long: {
                            u16 offset = bc_read_u16(pc + 1);
                            --sp;
                            s64 value = (--sp)->lvalue;
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;
                                *((s64 *) ptr) = value;
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: long %s\n", "putfield", utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_putfield_int:
                        FUSED_TARGET(label_putfield_int) {
                            u16 offset = bc_read_u16(pc + 1);
                            s32 value = (--sp)->ivalue;
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;
                                *((s32 *) ptr) = value;
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: int %s.= %d\n", "putfield", utf8_cstr(clazz->name), value);
#endif
                            }
#if INTERP_FUSE
                            if (ATOMIC_LOAD_ACQUIRE8(pc) == op_aload_0) goto label_aload_0;
#endif
                            break;
                        }


                        case op_putfield_short: {
                            u16 offset = bc_read_u16(pc + 1);
                            s32 value = (--sp)->ivalue;
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;
                                *((s16 *) ptr) = (s16) value;
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: short %s. = %d\n", "putfield", utf8_cstr(clazz->name), value);
#endif
                            }
                            break;
                        }


                        case op_putfield_byte: {
                            u16 offset = bc_read_u16(pc + 1);
                            s32 value = (--sp)->ivalue;
                            Instance *ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                c8 *ptr = instance_fields(ins) + offset;
                                *((s8 *) ptr) = (s8) value;
                                pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(r);
                                jvm_printf("%s: byte %s. = %d\n", "putfield", utf8_cstr(clazz->name), value);
#endif
                            }
                            break;
                        }


                        // Operands are the number of slots above the receiver, then its vtable slot.
                        case op_invokevirtual_fast: {
                            receiver = (sp - 1 - pc[1])->ins;
                            if (!receiver) goto label_null_throw;
                            JClass *rc = receiver->mb.clazz;
                            u8 slot = pc[2];
                            if (!rc->vtable || slot >= rc->vtable_length) {
                                stack->sp = sp;
                                push_ref(stack, exception_create_dispatch(JVM_EXCEPTION_INCOMPATIBLECLASSCHANGE, r));
                                goto label_exception_handle;
                            }
                            callee = rc->vtable[slot];
                            if (!callee || (!callee->converted_code && !callee->is_native)) {
                                stack->sp = sp;
                                push_ref(stack, exception_create_dispatch(JVM_EXCEPTION_ABSTRACTMETHOD, r));
                                goto label_exception_handle;
                            }
                            goto label_invoke_3;
                        }

                        case op_invokeinterface_fast: {
                            ConstantInterfaceMethodRef *cache = class_get_constant_interface_method_ref(clazz, bc_read_u16(pc + 1));
                            method_ref = &cache->ref;

                            receiver = (sp - 1 - method_ref->para_slots)->rvalue;
                            if (!receiver) {
                                goto label_null_throw;
                            } else {
                                JClass *rc = receiver->mb.clazz;
                                callee = interface_cache_lookup(cache, rc->dispatch_id);
                                if (callee) goto label_invoke_5;

                                MethodInfo *m = NULL;
                                s32 kind = dispatch_kind_load(method_ref);
                                if (kind == DISP_UNRESOLVED) {
                                    opcode = op_invokeinterface;
                                    goto dispatch_opcode;
                                }
                                /* This site has already passed symbolic interface validation.
                                 * A different receiver or a racing resolver can change the row
                                 * index. Check identity and status on the current class only. */
                                if (kind == DISP_ITABLE) {
                                    u8 i = ATOMIC_LOAD_ACQUIRE8(pc + 4);
                                    if (i < rc->itable_length) {
                                        ItableRow *row = &rc->itable->rows[i];
                                        s32 slot = method_ref->disp_slot;
                                        if (row->interface_class == method_ref->disp_owner
                                            && (u32) slot < (u32) row->entry.slot_count
                                            && row->entry.status[slot] == ISLOT_OK) {
                                            m = row->entry.methods[slot];
                                        }
                                    }
                                }
                                s32 derr = m ? 0 : select_dispatch_target_resolved(method_ref, receiver, op_invokeinterface, kind, &m);
                                if (derr) {
                                    stack->sp = sp;
                                    push_ref(stack, exception_create_dispatch(derr, r));
                                    goto label_exception_handle;
                                }
                                interface_cache_add(vm, cache, rc->dispatch_id, m);
                                callee = m;
                                goto label_invoke_5;
                            }
                        }


                        case op_invokedynamic_fast: {
                            r->cid = class_get_invoke_dynamic(clazz, bc_read_u16(pc + 1));
                            callee = ATOMIC_LOAD_ACQUIRE_PTR(&r->cid->make);

                        label_invoke_5:
#if INTERP_FAST_CALLS
                            if ((callee->is_getter || callee->is_setter)
                                && !r->thrd_info->is_stop
                                && try_inline_accessor(callee, sp - callee->para_slots)) {
                                sp += callee->return_slots - callee->para_slots;
                                pc += 5;
                                break;
                            }
#endif
#if _JVM_DEBUG_BYTECODE_PROFILE
                            spent = nanoTime() - start_at;
#endif
                            stack->sp = sp;
                            ret = INTERP_EXECUTE(callee, r);
                            sp = stack->sp;
                            if (ret) {
                                goto label_exception_handle;
                            }

                            pc += 5;
                            break;
                        }

                        default:
                            r->pc = pc;
                            _op_notsupport(pc, r);
                    }

                    /* ================================== opcode end =============================*/

#if _JVM_DEBUG_BYTECODE_PROFILE
                    //time
                    if (!spent) spent = nanoTime() - start_at;
                    profile_put(cur_inst, spent, 1);
#endif
                    continue;
                label_outofbounds_throw: {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_ARRAYINDEXOUTOFBOUNDS, r));
                        goto label_exception_handle;
                    }

                label_outofmemory_throw: {
                        stack->sp = sp;
                        exception_throw_out_of_memory(r);
                        goto label_exception_handle;
                    }

                label_null_throw: {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_NULLPOINTER, r));
                        goto label_exception_handle;
                    }

                label_nosuchmethod_throw: {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create_str(JVM_EXCEPTION_NOSUCHMETHOD, r, r->err_msg));
                        goto label_exception_handle;
                    }

                label_nosuchfield_throw: {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create_str(JVM_EXCEPTION_NOSUCHFIELD, r, r->err_msg));
                        goto label_exception_handle;
                    }

                label_arrithmetic_throw: {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_ARRITHMETIC, r));
                        goto label_exception_handle;
                    }

                label_checkcast_throw: {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_CLASSCAST, r));
                        goto label_exception_handle;
                    }

                label_negativearraysize_throw: {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_NEGATIVEARRAYSIZE, r));
                        goto label_exception_handle;
                    }

                label_arraystore_throw: {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_ARRAYSTORE, r));
                        goto label_exception_handle;
                    }

                label_exception_handle:
                    if (ret == RUNTIME_STATUS_ERROR || ret == RUNTIME_STATUS_INTERRUPT) {
                        /* ERROR / INTERRUPT carry no exception reference on
                         * the stack and no catch block may observe them: exit
                         * this frame and propagate the status unchanged.  A
                         * JIT'd callee stopped at a safepoint returns
                         * INTERRUPT to the caller. */
                        goto label_exit_while;
                    }
                    // there is exception handle, but not error handle

                    ret = RUNTIME_STATUS_EXCEPTION;
#if INTERP_DEBUG
                    // Only the first frame of an unwind has an empty trace.
                    // Stop before exception_handle changes the PC or discards locals.
                    if (INTERP_HAS_CLIENTS() &&
                        !r->thrd_info->stacktrack->length && !r->thrd_info->no_pause) {
                        jdwp_on_exception(r, r->stack->sp[-1].rvalue);
                    }
#endif
                    if (exception_handle(r->stack, r)) {
                        pc = r->pc;
                        ret = RUNTIME_STATUS_NORMAL;

                        runtime_clear_stacktrack(r);
                    } else {
                        arraylist_push_back(r->thrd_info->stacktrack, r->method);
                        arraylist_push_back(r->thrd_info->lineNo, (__refer) (intptr_t) getLineNumByIndex(r->method->converted_code, (s32) (pc - r->method->converted_code->code)));
                        break;
                    }
                    sp = stack->sp;
#if _JVM_DEBUG_BYTECODE_PROFILE
                    //time
                    if (!spent) spent = nanoTime() - start_at;
                    profile_put(cur_inst, spent, 1);
#endif
                    continue;

                label_osr_exit:
                    /* the compiled body ran this frame to completion through
                     * the OSR trampoline; same result contract as an entry
                     * compiled call */
                    if (ret != RUNTIME_STATUS_ERROR) {
                        ret = _finish_compiled_call(method, r, ret);
                    }
                    goto label_exit_while;

                label_exit_while:
#if _JVM_DEBUG_BYTECODE_PROFILE
                    //time
                    if (!spent) spent = nanoTime() - start_at;
                    profile_put(cur_inst, spent, 1);
#endif
                    break;
                } while (1); //end while
            }

            // Entry and JDWP can stop before bytecode profiling starts.
        label_method_exit:
#if INTERP_CHAIN_CALLS
            // Chained callers keep their frame metadata in the linked Runtime.
            method = r->method;
            pruntime = r->parent;
#endif
            //sync end
            if (method->is_sync)_synchronized_unlock_method(method, r);
        } else {
            jvm_printf("method code attribute is null.");
        }
    } else {
        // native method: a resolved JNI function is the same callable
        // shape as a compiled java body, so it shares the call tail
        localvar_init(r, method->para_slots, method->para_slots);
        // cache native method calls
        if (!method->native_func) {
            // find and cache the native method
            java_native_method *native = find_native_method(r->jvm, utf8_cstr(clazz->name), utf8_cstr(method->name), utf8_cstr(method->descriptor));
            if (!native) {
                push_ref(stack, (__refer) exception_create_str(JVM_EXCEPTION_UNSATISFIEDLINK, r, utf8_cstr(method->name)));
                ret = RUNTIME_STATUS_EXCEPTION;
            } else {
                method->native_func = native->func_pointer;
            }
        }

        if (r->thrd_info->is_stop) {
            //if stop=1 then exit thread
            ret = RUNTIME_STATUS_ERROR;
        } else if (method->native_func) {
            if (method->is_sync && _synchronized_lock_method(method, r, INTERP_IGNORE_SYNC()) != RUNTIME_STATUS_NORMAL) {
                ret = RUNTIME_STATUS_ERROR;
            } else {
                ret = method->native_func(r, clazz);
                if (method->is_sync)_synchronized_unlock_method(method, r);
            }
            if (ret != RUNTIME_STATUS_ERROR) {
                ret = _finish_compiled_call(method, r, ret);
            }
        }
    }


#if _JVM_DEBUG_LOG_LEVEL > 3
    if (ret != RUNTIME_STATUS_EXCEPTION) {
        if (stack->sp != r->localvar + method->return_slots) {
            invoke_deepth(r);
            jvm_printf("Thread.stop = %d | Stack size  %s.%s%s in:%d out:%d  \n", r->thrd_info->is_stop, utf8_cstr(clazz->name), utf8_cstr(method->name), utf8_cstr(method->descriptor), (r->localvar - r->stack->store), stack_size(stack));
            if (!r->thrd_info->is_stop)exit(1); //if is_stop , the stack will confuse
        }
    }
#endif
#if _JVM_DEBUG_METHOD_PROFILE || _JVM_DEBUG_SLOW_CALL_PROFILE
    s64 spent = nanoTime() - start_time;
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    s64 slow_spent = spent;
    if (r->jvm && r->jvm->collector) {
        s64 gc_pause_now = ATOMIC_ADD64(&r->jvm->collector->stw_total_ns, 0);
        s64 gc_pause_spent = gc_pause_now - r->slow_profile_gc_pause_at_enter;
        if (gc_pause_spent > 0) {
            slow_spent -= gc_pause_spent;
            if (slow_spent < 0) {
                slow_spent = 0;
            }
        }
    }
    if (r->parent) {
        r->parent->slow_profile_child_spent += slow_spent;
    }
    profile_slow_call_record(r, method, slow_spent);
#endif
#if _JVM_DEBUG_METHOD_PROFILE
    ATOMIC_ADD64(&method->profile_total_time, spent);
    ATOMIC_ADD64(&method->profile_count, 1);
    // update max time
    s64 max = method->profile_max_time;
    while (spent > max) {
        if (ATOMIC_CAS64(&method->profile_max_time, max, spent)) break;
        max = method->profile_max_time;
    }
    //profile_method_print(pruntime->jvm);
#endif
#endif
#if INTERP_DEBUG
    //jdwp: stepping out of the outermost java frame (parent is the thread
    //root runtime, e.g. a native GLFW/JNI callback or main itself) never
    //reaches another interpreter instruction, so the pending step would be
    //lost and the debugger would wait forever. Complete it here instead.
    if (pruntime && pruntime->method == NULL && INTERP_HAS_CLIENTS()) {
        if (ATOMIC_LOAD_ACQUIRE32(&r->thrd_info->jdwp_step->active)) {
            jdwp_check_location_events(r, 1);
            check_suspend_and_pause(r);
        }
    }
#endif
    runtime_recycle_child_inl(r);
    pruntime->son = NULL; //must clear , required for getLastSon()

#if _JVM_DEBUG_LOG_LEVEL > 3
    invoke_deepth(pruntime);
    jvm_printf("} // %s.%s%s\n", utf8_cstr(method->_this_class->name),
               utf8_cstr(method->name), utf8_cstr(method->descriptor));
#endif
#if INTERP_CHAIN_CALLS
label_call_done:
    /* The caller must stay at the invoke PC until the callee succeeds.
     * Only 3-byte invokes chain; 5-byte invokes and VM callbacks recurse. */
    if (call_depth) {
        --call_depth;
        r = pruntime;
        clazz = r->clazz;
        localvar = r->localvar;
        goto label_resume_invoke_3;
    }
#endif
    return ret;

#undef INTERP_JIT
#undef INTERP_CHAIN_CALLS
#undef INTERP_FAST_CALLS
#undef FUSED_TARGET
#undef INTERP_FUSE
#undef INTERP_IGNORE_SYNC
#undef INTERP_HAS_CLIENTS
#undef INTERP_EXECUTE
