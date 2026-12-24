//
// Created by gust on 2017/9/1.
//

#include "jvm.h"
#include "garbage.h"
#include "jvm_util.h"
#include "heapdump_hprof.h"


#ifdef __cplusplus
extern "C" {



#endif

static c8 *JDWP_CLASS_REFERENCE = "org/mini/reflect/ReflectClass";
static c8 *JDWP_CLASS_FIELD = "org/mini/reflect/ReflectField";
static c8 *JDWP_CLASS_METHOD = "org/mini/reflect/ReflectMethod";
static c8 *JDWP_CLASS_ARRAY = "org/mini/reflect/ReflectArray";
static c8 *JDWP_CLASS_RUNTIME = "org/mini/reflect/StackFrame";
static c8 *JDWP_CLASS_LOCALVARTABLE = "org/mini/reflect/LocalVarTable";
static c8 *JDWP_CLASS_VALUETYPE = "org/mini/vm/ValueType";

//========  native============================================================================

s32 org_mini_vm_RefNative_refIdSize(Runtime *runtime, JClass *clazz) {
    push_int(runtime->stack, sizeof(__refer));

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_refIdSize\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_obj2id(Runtime *runtime, JClass *clazz) {
    Instance *ins = (Instance *) localvar_getRefer(runtime->localvar, 0);
    Long2Double l2d;
    gc_expose_address(runtime, ins);
    l2d.l = (u64) (intptr_t) ins;
    push_long(runtime->stack, l2d.l);

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_obj2id\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_id2obj(Runtime *runtime, JClass *clazz) {
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, 0);
    __refer r = (__refer) (intptr_t) l2d.l; //这里不能直接转化，可能在外部发生了数据精度丢失，只能从低位强转
    push_ref(runtime->stack, r);

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_jdwp_RefNative_id2obj\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getClasses(Runtime *runtime, JClass *clazz) {
    Utf8String *ustr = utf8_create_c(STR_CLASS_JAVA_LANG_CLASS);
    Instance *jarr = NULL;

    MiniJVM *jvm = runtime->jvm;
    s32 i, count;
    vm_share_lock(jvm);
    {
        spin_lock(&jvm->lock_cloader);
        {
            count = classes_loaded_count_unsafe(jvm);
        }
        spin_unlock(&jvm->lock_cloader);
        jarr = jarray_create_by_type_name(runtime, count, ustr, NULL);
        utf8_destroy(ustr);
        if (!jarr) {
            vm_share_unlock(jvm);
            return exception_throw_out_of_memory(runtime);
        }
        for (i = 0; i < jvm->classloaders->length; i++) {
            PeerClassLoader *pcl = arraylist_get_value_unsafe(jvm->classloaders, i);
            HashtableIterator hti;
            hashtable_iterate(pcl->classes, &hti);
            for (; hashtable_iter_has_more(&hti);) {
                Utf8String *k = hashtable_iter_next_key(&hti);
                JClass *cl = hashtable_get(pcl->classes, k);
                jarray_set_field(jarr, i, (intptr_t) insOfJavaLangClass_create_get(runtime, cl));
            }
        }
    }
    vm_share_unlock(jvm);
    push_ref(runtime->stack, jarr); //Put it into the stack first, then associate it with the collector to prevent multithreaded recycling

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_getClasses\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getBootstrapClassByName(Runtime *runtime, JClass *clazz) {
    Instance *jstr = (Instance *) localvar_getRefer(runtime->localvar, 0);
    Utf8String *ustr = utf8_create();
    jstring_2_utf8(jstr, ustr, runtime);
    utf8_replace_c(ustr, ".", "/");
    JClass *cl = classes_load_get_with_resolve(NULL, ustr, runtime);
    utf8_destroy(ustr);
    s32 ret = 0;
    if (cl) {
        ret = class_clinit(cl, runtime);
        if (ret) return ret;
        push_ref(runtime->stack, insOfJavaLangClass_create_get(runtime, cl));
    } else {
        Instance *exception = exception_create(JVM_EXCEPTION_CLASSNOTFOUND, runtime);
        push_ref(runtime->stack, (__refer) exception);
        ret = RUNTIME_STATUS_EXCEPTION;
    }
    return ret;
}


s32 org_mini_vm_RefNative_newWithoutInit(Runtime *runtime, JClass *clazz) {
    RuntimeStack *stack = runtime->stack;
    JClass *cl = insOfJavaLangClass_get_classHandle(runtime, (Instance *) localvar_getRefer(runtime->localvar, 0));
    Instance *ins = NULL;
    s32 ret = 0;
    if (cl && !cl->mb.arr_type_index) {
        //class exists and not array class
        ins = instance_create(runtime, cl);
    }
    if (ins) {
        push_ref(stack, (__refer) ins);
    } else {
        Instance *exception = exception_create(JVM_EXCEPTION_INSTANTIATION, runtime);
        push_ref(stack, (__refer) exception);
        ret = RUNTIME_STATUS_EXCEPTION;
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    invoke_deepth(runtime);
    jvm_printf("org_mini_vm_RefNative_newWithoutInit  class:[%llx] ins:[%llx]\n", (s64) (intptr_t) cl, (s64) (intptr_t) ins);
#endif
    return ret;
}


s32 org_mini_vm_RefNative_setLocalVal(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Long2Double l2d;
    l2d.l = l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    Runtime *r = (__refer) (intptr_t) l2d.l;
    s32 slot = localvar_getInt(runtime->localvar, pos++);
    u8 type = (u8) localvar_getInt(runtime->localvar, pos++);

    l2d.l = l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;

    s32 bytes = localvar_getInt(runtime->localvar, pos++);
    if (slot < r->localvar_slots) {
        switch (bytes) {
            case 'R':
                localvar_setRefer(r->localvar, slot, (__refer) (intptr_t) l2d.l);
                break;
            case '8':
                localvar_setLong(r->localvar, slot, l2d.l);
                break;
            case '4':
            case '2':
            case '1':
                localvar_setInt(r->localvar, slot, (s32) l2d.l);
                break;
        }
        push_int(runtime->stack, 0);
    } else {
        push_int(runtime->stack, 1);
    }
    return 0;
}

s32 org_mini_vm_RefNative_getLocalVal(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Long2Double l2d;
    l2d.l = l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    Runtime *r = (__refer) (intptr_t) l2d.l;
    s32 slot = localvar_getInt(runtime->localvar, pos++);
    Instance *valuetype = localvar_getRefer(runtime->localvar, pos++);

    c8 *ptr = getFieldPtr_byName_c(valuetype, JDWP_CLASS_VALUETYPE, "bytes", "C", runtime);
    u16 bytes = (u16) getFieldShort(ptr);
    ptr = getFieldPtr_byName_c(valuetype, JDWP_CLASS_VALUETYPE, "value", "J", runtime);
    if (slot < r->localvar_slots) {
        switch (bytes) {
            case 'R':
                l2d.l = (s64) (intptr_t) localvar_getRefer(r->localvar, slot);
                gc_expose_address(runtime, (Instance *) (intptr_t) l2d.l);
                break;
            case '8':
                l2d.l = localvar_getLong(runtime->localvar, slot);
                //                l2d.i2l.i1 = localvar_getInt(r->localvar, slot);
                //                l2d.i2l.i0 = localvar_getInt(r->localvar, slot + 1);
                break;
            case '4':
            case '2':
            case '1':
                l2d.l = localvar_getInt(r->localvar, slot);
                break;
        }
        setFieldLong(ptr, l2d.l);
        push_int(runtime->stack, 0);
    } else {
        push_int(runtime->stack, 1);
    }
    return 0;
}

// Use a reference descriptor in both directions. No raw Java long crosses a safepoint.
static s32 reflect_field_ref(Runtime *runtime, s32 write) {
    FieldInfo *fi = (FieldInfo *) (intptr_t) localvar_getLong(runtime->localvar, 1);
    c8 *slot;
    if (!fi || !fi->isrefer) {
        push_ref(runtime->stack, exception_create(JVM_EXCEPTION_ILLEGALARGUMENT, runtime));
        return RUNTIME_STATUS_EXCEPTION;
    }
    if (fi->access_flags & ACC_STATIC) {
        s32 status = class_clinit(fi->_this_class, runtime);
        if (status) return status;
        slot = getStaticFieldPtr(fi);
    } else {
        Instance *ins = localvar_getRefer(runtime->localvar, 0);
        if (!ins) {
            push_ref(runtime->stack, exception_create(JVM_EXCEPTION_NULLPOINTER, runtime));
            return RUNTIME_STATUS_EXCEPTION;
        }
        slot = getInstanceFieldPtr(ins, fi);
    }
    if (write) {
        setFieldRefer(slot, localvar_getRefer(runtime->localvar, 3));
    } else {
        push_ref(runtime->stack, getFieldRefer(slot));
    }
    return 0;
}

static s32 reflect_get_ref(Runtime *runtime, JClass *clazz) {
    return reflect_field_ref(runtime, 0);
}

static s32 reflect_set_ref(Runtime *runtime, JClass *clazz) {
    return reflect_field_ref(runtime, 1);
}

s32 org_mini_reflect_ReflectField_getFieldVal(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Long2Double l2d;
    Instance *ins = localvar_getRefer(runtime->localvar, pos);
    pos++;
    l2d.l = l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    FieldInfo *fi = (__refer) (intptr_t) l2d.l;

    c8 *fptr;
    if (fi->access_flags & ACC_STATIC) {
        s32 status = class_clinit(fi->_this_class, runtime);
        if (status) return status;
        fptr = getStaticFieldPtr(fi);
    } else {
        fptr = getInstanceFieldPtr(ins, fi);
    }
    s64 val = 0;
    if (fi->isrefer) {
        val = (s64) (intptr_t) getFieldRefer(fptr);
        gc_expose_address(runtime, (Instance *) (intptr_t) val);
    } else {
        switch (fi->datatype_bytes) {
            case 8:
                val = getFieldLong(fptr);
                break;
            case 4:
                val = getFieldInt(fptr);
                break;
            case 2:
                if (fi->datatype_idx == DATATYPE_JCHAR) {
                    val = getFieldChar(fptr);
                } else {
                    val = getFieldShort(fptr);
                }
                break;
            case 1:
                val = getFieldByte(fptr);
                break;
        }
    }
    push_long(runtime->stack, val);

    return 0;
}

s32 org_mini_reflect_ReflectField_setFieldVal(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Long2Double l2d;
    Instance *ins = localvar_getRefer(runtime->localvar, pos);
    pos++;
    l2d.l = l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    FieldInfo *fi = (__refer) (intptr_t) l2d.l;
    s64 val = localvar_getLong(runtime->localvar, pos);

    c8 *fptr;
    if (fi->access_flags & ACC_STATIC) {
        s32 status = class_clinit(fi->_this_class, runtime);
        if (status) return status;
        fptr = getStaticFieldPtr(fi);
    } else {
        fptr = getInstanceFieldPtr(ins, fi);
    }
    if (fi->isrefer) {
        setFieldRefer(fptr, (__refer) (intptr_t) val);
    } else {
        switch (fi->datatype_bytes) {
            case 8:
                setFieldLong(fptr, (s64) val);
                break;
            case 4:
                setFieldInt(fptr, (s32) val);
                break;
            case 2:
                setFieldShort(fptr, (s16) val);
                break;
            case 1:
                setFieldByte(fptr, (s8) val);
                break;
        }
    }
    return 0;
}


s32 org_mini_reflect_ReflectArray_newArray(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    JClass *cl = insOfJavaLangClass_get_classHandle(runtime, (Instance *) localvar_getRefer(runtime->localvar, pos++));
    s32 count = localvar_getInt(runtime->localvar, pos++);
    if (!cl) {
        push_ref(runtime->stack, exception_create(JVM_EXCEPTION_NULLPOINTER, runtime));
        return RUNTIME_STATUS_EXCEPTION;
    }
    if (cl->is_primitive && getDataTypeTagByName(cl->name) == 'V') {
        push_ref(runtime->stack, exception_create(JVM_EXCEPTION_ILLEGALARGUMENT, runtime));
        return RUNTIME_STATUS_EXCEPTION;
    }
    if (count < 0) {
        push_ref(runtime->stack, exception_create(JVM_EXCEPTION_NEGATIVEARRAYSIZE, runtime));
        return RUNTIME_STATUS_EXCEPTION;
    }
    if (cl->is_primitive) {
        u8 t = getDataTypeTagByName(cl->name);
        s32 typeIndex = getDataTypeIndex(t);
        Instance *arr = jarray_create_by_type_index(runtime, count, typeIndex);
        if (!arr) return exception_throw_out_of_memory(runtime);
        push_ref(runtime->stack, arr);
    } else {
        Instance *arr = jarray_create_by_type_name(runtime, count, cl->name, cl->jloader);
        if (!arr) return exception_throw_out_of_memory(runtime);
        push_ref(runtime->stack, arr);
    }

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_reflect_ReflectArray_newArray\n");
#endif
    return 0;
}

s32 org_mini_reflect_ReflectArray_multiNewArray(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    JClass *cl = insOfJavaLangClass_get_classHandle(runtime, (Instance *) localvar_getRefer(runtime->localvar, pos++));
    Instance *dimarr = localvar_getRefer(runtime->localvar, pos++);
    if (!cl || !dimarr) {
        push_ref(runtime->stack, exception_create(JVM_EXCEPTION_NULLPOINTER, runtime));
        return RUNTIME_STATUS_EXCEPTION;
    }
    if (jarray_length(dimarr) <= 0 || jarray_length(dimarr) > 255) {
        push_ref(runtime->stack, exception_create(JVM_EXCEPTION_ILLEGALARGUMENT, runtime));
        return RUNTIME_STATUS_EXCEPTION;
    }

    if (cl->is_primitive && getDataTypeTagByName(cl->name) == 'V') {
        push_ref(runtime->stack, exception_create(JVM_EXCEPTION_ILLEGALARGUMENT, runtime));
        return RUNTIME_STATUS_EXCEPTION;
    }

    s32 component_dimensions = 0;
    while (cl->name && component_dimensions < cl->name->length
           && utf8_char_at(cl->name, component_dimensions) == '[') {
        component_dimensions++;
    }
    if (component_dimensions + jarray_length(dimarr) > 255) {
        push_ref(runtime->stack, exception_create(JVM_EXCEPTION_ILLEGALARGUMENT, runtime));
        return RUNTIME_STATUS_EXCEPTION;
    }

    s32 dimensions[255];
    s32 i;
    for (i = 0; i < jarray_length(dimarr); i++) {
        s32 dimension = ((s32 *) jarray_body(dimarr))[i];
        if (dimension < 0) {
            push_ref(runtime->stack, exception_create(JVM_EXCEPTION_NEGATIVEARRAYSIZE, runtime));
            return RUNTIME_STATUS_EXCEPTION;
        }
        dimensions[jarray_length(dimarr) - 1 - i] = dimension;
    }

    Utf8String *desc = utf8_create();
    if (cl->is_primitive) {
        utf8_insert(desc, 0, getDataTypeTagByName(cl->name));
    } else if (cl->mb.arr_type_index) {
        utf8_append(desc, cl->name);
    } else {
        utf8_append_c(desc, "L");
        utf8_append(desc, cl->name);
        utf8_append_c(desc, ";");
    }
    for (i = 0; i < jarray_length(dimarr); i++) {
        utf8_insert(desc, 0, '[');
    }

    Instance *arr = jarray_multi_create(runtime, dimensions, jarray_length(dimarr), desc, 0);
    utf8_destroy(desc);
    if (!arr) return exception_throw_out_of_memory(runtime);
    push_ref(runtime->stack, arr);
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_reflect_ReflectArray_multiNewArray\n");
#endif
    return 0;
}


struct _ListGetThreadPara {
    s32 i;
    Instance *jarr;
    s64 val;
};

void _list_iter_getthread(ArrayListValue value, void *para) {
    if (value) {
        Runtime *r = value;
        struct _ListGetThreadPara *p = para;
        p->val = (intptr_t) r->thrd_info->jthread;
        jarray_set_field(p->jarr, p->i, p->val);
		p->i++;
    }
}

s32 org_mini_vm_RefNative_getThreads(Runtime *runtime, JClass *clazz) {
    //    garbage_thread_lock();
    Utf8String *ustr = utf8_create_c(STR_CLASS_JAVA_LANG_THREAD);
    Instance *jarr = jarray_create_by_type_name(runtime, runtime->jvm->thread_list->length, ustr, NULL);
    utf8_destroy(ustr);
    if (!jarr) return exception_throw_out_of_memory(runtime);

    struct _ListGetThreadPara para;
    para.i = 0;
    para.jarr = jarr;
    arraylist_iter_safe(runtime->jvm->thread_list, _list_iter_getthread, &para);
    //    s32 i = 0;
    //    for (i = 0; i < thread_list->length; i++) {
    //        Runtime *r = threadlist_get(i);
    //        if(r) {
    //            l2d.r = r->threadInfo->jthread;
    //            jarray_set_field(jarr, i, &l2d);
    //        }
    //    }
    push_ref(runtime->stack, jarr); //Put it into the stack first, then associate it with the collector to prevent multi-threaded recycling
    //    garbage_thread_unlock();
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_getThreads\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getStatus(Runtime *runtime, JClass *clazz) {
    Instance *thread = (Instance *) localvar_getRefer(runtime->localvar, 0);
    //After the thread ends, the runtime will be cleared because it is a stack variable and cannot be used again.
    Runtime *trun = (Runtime *) jthread_get_stackframe_value(runtime->jvm, thread);
    if (trun)
        push_int(runtime->stack, trun->thrd_info->thread_status);
    else
        push_int(runtime->stack, THREAD_STATUS_ZOMBIE);
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("com_egls_jvm_RefNative_getStatus\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_suspendThread(Runtime *runtime, JClass *clazz) {
    Instance *thread = (Instance *) localvar_getRefer(runtime->localvar, 0);
    //After the thread ends, the runtime will be cleared because it is a stack variable and cannot be used again.
    Runtime *trun = (Runtime *) jthread_get_stackframe_value(runtime->jvm, thread);
    if (trun) {
        jthread_suspend(trun);
        push_int(runtime->stack, 0);
    } else
        push_int(runtime->stack, 1);
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("com_egls_jvm_RefNative_suspendThread\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_resumeThread(Runtime *runtime, JClass *clazz) {
    Instance *thread = (Instance *) localvar_getRefer(runtime->localvar, 0);
    //After the thread ends, the runtime will be cleared because it is a stack variable and cannot be used again.
    Runtime *trun = (Runtime *) jthread_get_stackframe_value(runtime->jvm, thread);
    if (trun) {
        jthread_resume(trun);
        push_int(runtime->stack, 0);
    } else
        push_int(runtime->stack, 1);
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("com_egls_jvm_RefNative_resumeThread\n");
#endif
    return 0;
}


s32 org_mini_vm_RefNative_getSuspendCount(Runtime *runtime, JClass *clazz) {
    Instance *thread = (Instance *) localvar_getRefer(runtime->localvar, 0);
    //After the thread ends, the runtime will be cleared because it is a stack variable and cannot be used again.
    Runtime *trun = (Runtime *) jthread_get_stackframe_value(runtime->jvm, thread);
    if (trun) {
        push_int(runtime->stack, trun->thrd_info->suspend_count);
    } else
        push_int(runtime->stack, 0);
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("com_egls_jvm_RefNative_getSuspendCount\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getFrameCount(Runtime *runtime, JClass *clazz) {
    Instance *thread = (Instance *) localvar_getRefer(runtime->localvar, 0);
    //After the thread ends, the runtime will be cleared because it is a stack variable and cannot be used again.
    Runtime *trun = (Runtime *) jthread_get_stackframe_value(runtime->jvm, thread);
    s32 i = 0;
    while (trun) {
        i++;
        trun = trun->son;
    }
    i--;
    push_int(runtime->stack, i);
    return 0;
}

s32 org_mini_vm_RefNative_getThreadTarget(Runtime *runtime, JClass *clazz) {
    RuntimeStack *stack = runtime->stack;
    Instance *ins_thread = (Instance *) localvar_getRefer(runtime->localvar, 0);
    if (!ins_thread) {
        push_ref(stack, NULL);
        return 0;
    }
    FieldInfo *fi = find_fieldInfo_by_name_c("java/lang/Thread", "target",
                                             "Ljava/lang/Runnable;", NULL, runtime);
    if (!fi) {
        push_ref(stack, NULL);
        return 0;
    }
    c8 *ptr = getInstanceFieldPtr(ins_thread, fi);
    push_ref(stack, ptr ? getFieldRefer(ptr) : NULL);
    return 0;
}

s32 org_mini_vm_RefNative_stopThread(Runtime *runtime, JClass *clazz) {
    Instance *thread = (Instance *) localvar_getRefer(runtime->localvar, 0);
    Instance *ins = localvar_getRefer(runtime->localvar, 1);
    //After the thread ends, the runtime will be cleared because it is a stack variable and cannot be used again.
    Runtime *trun = (Runtime *) jthread_get_stackframe_value(runtime->jvm, thread);
    if (trun) {
        trun->thrd_info->is_stop = 1;
        trun->thrd_info->is_interrupt = 1;
        /* Wake it now if parked in Object.wait(): is_stop alone is only
         * observed at method entry / park boundaries, and a thread stuck
         * on a monitor nobody notifies must not outlive its app. */
        jthread_wakeup(trun);
        push_int(runtime->stack, 0);

        //putin an exception to target thread
        //        JClass *vmstopEx = classes_load_get_with_clinit_c(runtime->clazz->jloader, STR_CLASS_ORG_MINI_VM_VMSTOPEXCEPTION, runtime);
        //        Instance *instance = exception_create(JVM_EXCEPTION_VMSTOP, runtime);
        //        push_ref(trun->stack, instance);
    } else
        push_int(runtime->stack, 1);
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("com_egls_jvm_RefNative_stopThread\n");
#endif
    return 0;
}


s32 org_mini_vm_RefNative_getStackFrame(Runtime *runtime, JClass *clazz) {
    Instance *thread = (Instance *) localvar_getRefer(runtime->localvar, 0);
    //After the thread ends, the runtime will be cleared because it is a stack variable and cannot be used again.
    Runtime *trun = (Runtime *) jthread_get_stackframe_value(runtime->jvm, thread);
    if (trun) {
        while (trun) {
            if (!trun->son)break;
            trun = trun->son;
        }
        push_long(runtime->stack, (u64) (intptr_t) trun->parent);
    } else
        push_long(runtime->stack, 0);
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_getStackFrame %llx\n", (u64) (intptr_t) trun);
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getGarbageMarkCounter(Runtime *runtime, JClass *clazz) {
    push_int(runtime->stack, runtime->jvm->collector->mark_cnt);

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_getGarbageMarkCounter \n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getGarbageStatus(Runtime *runtime, JClass *clazz) {
    //Put it into the stack first, then associate it with the collector to prevent multithreaded recycling
    push_int(runtime->stack, runtime->jvm->collector->_garbage_thread_status);

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_getGarbageStatus %d\n", runtime->jvm->collector->_garbage_thread_status);
#endif
    return 0;
}

s32 org_mini_vm_RefNative_dumpHeap(Runtime *runtime, JClass *clazz) {
    Instance *jpath = (Instance *) localvar_getRefer(runtime->localvar, 0);
    s32 flags = localvar_getInt(runtime->localvar, 1);
    Utf8String *path = utf8_create();
    if (jpath) {
        jstring_2_utf8(jpath, path, runtime);
    }
    s32 ret = hprof_dump_heap(runtime, utf8_cstr(path), flags);
    utf8_destroy(path);
    push_int(runtime->stack, ret);
    return 0;
}

s32 org_mini_vm_RefNative_defineClass(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *cloader = localvar_getRefer(runtime->localvar, pos++);
    Instance *namejstr = localvar_getRefer(runtime->localvar, pos++);
    Instance *bytesarr = localvar_getRefer(runtime->localvar, pos++);
    s32 offset = localvar_getInt(runtime->localvar, pos++);
    s32 len = localvar_getInt(runtime->localvar, pos++);

    ByteBuf *bytebuf = bytebuf_create(len);
    bytebuf_write_batch(bytebuf, jarray_body(bytesarr) + offset, len);
    JClass *cl = class_parse(cloader, bytebuf, runtime);
    bytebuf_destroy(bytebuf);

    Instance *clIns = insOfJavaLangClass_create_get(runtime, cl);

    setFieldRefer(getInstanceFieldPtr(clIns, runtime->jvm->shortcut.class_classLoader), cloader);

    push_ref(runtime->stack, clIns);
    //    push_ref(runtime->stack, NULL);

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_defineClass %d\n", runtime->jvm->collector->_garbage_thread_status);
#endif
    return 0;
}

s32 org_mini_vm_RefNative_findLoadedClass0(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *jloader = localvar_getRefer(runtime->localvar, pos++);
    Instance *namejstr = localvar_getRefer(runtime->localvar, pos++);

    Utf8String *ustr = utf8_create();
    jstring_2_utf8(namejstr, ustr, runtime);
    JClass *cl = classes_get(runtime->jvm, jloader, ustr);
    utf8_destroy(ustr);
    if (cl) {
        Instance *clIns = insOfJavaLangClass_create_get(runtime, cl);
        push_ref(runtime->stack, clIns);
    } else {
        push_ref(runtime->stack, NULL);
    }
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_findLoadedClass0 \n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_findResource0(Runtime *runtime, JClass *clazz) {
    push_ref(runtime->stack, NULL);

    return 0;
}

s32 org_mini_vm_RefNative_initNativeClassLoader(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *jloader = localvar_getRefer(runtime->localvar, pos++);
    Instance *parent = localvar_getRefer(runtime->localvar, pos++);

    MiniJVM *jvm = runtime->jvm;

    PeerClassLoader *cloader = classloader_create(jvm);
    cloader->jloader = jloader;
    cloader->parent = parent;

    classloaders_add(jvm, cloader);


#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_initNativeClassLoader \n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_destroyNativeClassLoader(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *jloader = localvar_getRefer(runtime->localvar, pos++);
    Instance *parent = localvar_getRefer(runtime->localvar, pos++);

    //do nothing ,all process processed by gc
    MiniJVM *jvm = runtime->jvm;
    PeerClassLoader *cloader = classLoaders_find_by_instance(jvm, jloader);

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_destroyNativeClassLoader \n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getCallerClass(Runtime *runtime, JClass *clazz) {
    s32 found = 0;
    if (runtime->parent) {
        if (runtime->parent->parent) {
            push_ref(runtime->stack, runtime->parent->parent->clazz->ins_class);
            found = 1;
        }
    }
    if (!found) {
        push_ref(runtime->stack, NULL);
    }

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_getCallerClass\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_resetProfile(Runtime *runtime, JClass *clazz) {
#if _JVM_DEBUG_METHOD_PROFILE
    profile_method_reset(runtime->jvm);
#endif
#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_resetProfile\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getProfileAll(Runtime *runtime, JClass *clazz) {
    Utf8String *result = utf8_create_c("");

#if _JVM_DEBUG_METHOD_PROFILE
    ArrayList *all = arraylist_create(1024);
    profile_method_get_all(runtime->jvm, all);

    s32 i;
    for (i = 0; i < 100 && i < all->length; i++) {
        MethodInfo *m = (MethodInfo *) arraylist_get_value(all, i);
        Utf8String *line = utf8_create();
        utf8_append_s64(line, m->profile_count, 10);
        utf8_append_c(line, "|");
        utf8_append_s64(line, m->profile_total_time / 1000000, 10);
        utf8_append_c(line, "|");
        utf8_append_s64(line, m->profile_max_time / 1000000, 10);
        utf8_append_c(line, "|");
        utf8_append_s64(line, (m->profile_count > 0) ? (m->profile_total_time / 1000000 / m->profile_count) : 0, 10);
        utf8_append_c(line, "|");
        utf8_append_s64(line, profile_slow_call_get_method_id(runtime->jvm, m), 10);
        utf8_append_c(line, "|");
        utf8_append(line, m->_this_class->name);
        utf8_append_c(line, ".");
        utf8_append(line, m->name);
        utf8_append(line, m->descriptor);
        utf8_append_c(line, "\n");

        utf8_append(result, line);
        utf8_destroy(line);
    }

    arraylist_destroy(all);
#endif

    Instance *jstr = jstring_create(result, runtime);
    push_ref(runtime->stack, jstr);
    utf8_destroy(result);

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_getProfileAll\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_watchSlowCallMethod(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    u32 method_id = (u32) localvar_getInt(runtime->localvar, pos++);
    s64 threshold_ns = localvar_getLong(runtime->localvar, pos);

#if _JVM_DEBUG_SLOW_CALL_PROFILE
    MethodInfo *method = profile_slow_call_get_method_by_id(runtime->jvm, method_id);

    if (is_valid_method_info(runtime->jvm, method)) {
        profile_slow_call_watch_method(runtime->jvm, method, threshold_ns);
    }
#endif

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_watchSlowCallMethod\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_unwatchSlowCallMethod(Runtime *runtime, JClass *clazz) {
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    s32 pos = 0;
    u32 method_id = (u32) localvar_getInt(runtime->localvar, pos++);
    MethodInfo *method = profile_slow_call_get_method_by_id(runtime->jvm, method_id);

    if (is_valid_method_info(runtime->jvm, method)) {
        profile_slow_call_unwatch_method(runtime->jvm, method);
    }
#endif

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_unwatchSlowCallMethod\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_clearSlowCallWatch(Runtime *runtime, JClass *clazz) {
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    profile_slow_call_clear_watch(runtime->jvm);
#endif

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_clearSlowCallWatch\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_clearSlowCallCache(Runtime *runtime, JClass *clazz) {
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    profile_slow_call_clear_cache(runtime->jvm);
#endif

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_clearSlowCallCache\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getSlowCallSnapshotList(Runtime *runtime, JClass *clazz) {
    ArrayList *cache = NULL;
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    cache = runtime->jvm->slow_call_profile.stack_cache;

    if (!cache) {
        push_ref(runtime->stack, NULL);
        return 0;
    }

    Utf8String *type_str = utf8_create_c(STR_INS_JAVA_LANG_STRING);
    Instance *jarr = jarray_create_by_type_name(runtime, cache->length, type_str, NULL);
    utf8_destroy(type_str);
    if (!jarr) return exception_throw_out_of_memory(runtime);
    spin_lock(&runtime->jvm->slow_call_profile.lock);
    s32 i;
    for (i = 0; i < cache->length; i++) {
        SlowCallSnapshot *item = (SlowCallSnapshot *) arraylist_get_value(cache, i);
        if (item) {
            Utf8String *line = utf8_create();
            utf8_append_s64(line, i, 10);
            utf8_append_c(line, "|");
            utf8_append_s64(line, item->ts_ms, 10);
            utf8_append_c(line, "|");
            utf8_append_s64(line, item->spent_ns, 10);
            utf8_append_c(line, "|");
            utf8_append_s64(line, item->root_method_id, 10);
            utf8_append_c(line, "|");
            utf8_append_s64(line, item->node_count, 10);
            Instance *jstr = jstring_create(line, runtime);
            jarray_set_field(jarr, i, (s64) (intptr_t) jstr);
            utf8_destroy(line);
        }
    }
    spin_unlock(&runtime->jvm->slow_call_profile.lock);
#else
    Utf8String *type_str = utf8_create_c(STR_INS_JAVA_LANG_STRING);
    Instance *jarr = jarray_create_by_type_name(runtime, 0, type_str, NULL);
    utf8_destroy(type_str);
    if (!jarr) return exception_throw_out_of_memory(runtime);
#endif

    push_ref(runtime->stack, jarr);

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_getSlowCallSnapshotList\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getSlowCallStackSnapshot(Runtime *runtime, JClass *clazz) {
    s32 idx = localvar_getInt(runtime->localvar, 0);
    ArrayList *cache = NULL;
    Instance *jbyte_arr = NULL;
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    cache = runtime->jvm->slow_call_profile.stack_cache;
    if (!cache || idx < 0 || idx >= cache->length) {
        push_ref(runtime->stack, NULL);
        return 0;
    }
    spin_lock(&runtime->jvm->slow_call_profile.lock);
    SlowCallSnapshot *item = (SlowCallSnapshot *) arraylist_get_value(cache, idx);
    if (item && item->payload && item->payload->wp > 0) {
        jbyte_arr = jarray_create_by_type_index(runtime, item->payload->wp, DATATYPE_BYTE);
        if (!jbyte_arr) {
            spin_unlock(&runtime->jvm->slow_call_profile.lock);
            return exception_throw_out_of_memory(runtime);
        }
        memcpy(jarray_body(jbyte_arr), item->payload->buf, item->payload->wp);
    }
    spin_unlock(&runtime->jvm->slow_call_profile.lock);
#endif
    push_ref(runtime->stack, jbyte_arr);
    return 0;
}

s32 org_mini_vm_RefNative_getMethodByUniId(Runtime *runtime, JClass *clazz) {
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    u32 method_id = (u32) localvar_getInt(runtime->localvar, 0);
    MethodInfo *m = profile_slow_call_get_method_by_id(runtime->jvm, method_id);
    if (!m) {
        push_ref(runtime->stack, NULL);
        return 0;
    }
    Utf8String *line = utf8_create();
    utf8_append(line, m->_this_class->name);
    utf8_append_c(line, ".");
    utf8_append(line, m->name);
    utf8_append(line, m->descriptor);
    Instance *jstr = jstring_create(line, runtime);
    utf8_destroy(line);
    push_ref(runtime->stack, jstr);
#else
    push_ref(runtime->stack, NULL);
#endif
    return 0;
}

s32 org_mini_vm_RefNative_getSlowCallWatchMethods(Runtime *runtime, JClass *clazz) {
    MiniJVM *jvm = runtime->jvm;
    if (!jvm || !jvm->classloaders) {
        push_ref(runtime->stack, NULL);
        return 0;
    }

    Utf8String *result = utf8_create_c("");
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    s32 i, j;

    for (i = 0; i < jvm->classloaders->length; i++) {
        PeerClassLoader *pcl = (PeerClassLoader *) arraylist_get_value(jvm->classloaders, i);
        HashtableIterator hti;
        hashtable_iterate(pcl->classes, &hti);

        while (hashtable_iter_has_more(&hti)) {
            JClass *clazz_obj = (JClass *) hashtable_iter_next_value(&hti);
            if (clazz_obj->status >= CLASS_STATUS_PREPARED) {
                MethodPool *p = &(clazz_obj->methodPool);
                for (j = 0; j < p->method_used; j++) {
                    MethodInfo *m = &(p->method[j]);
                    if (m->slow_profile_threshold_ns > 0) {
                        Utf8String *line = utf8_create();
                        utf8_append_s64(line, profile_slow_call_get_method_id(runtime->jvm, m), 10);
                        utf8_append_c(line, "|");
                        utf8_append_s64(line, m->slow_profile_threshold_ns / 1000000, 10);
                        utf8_append_c(line, "|");
                        utf8_append(line, clazz_obj->name);
                        utf8_append_c(line, ".");
                        utf8_append(line, m->name);
                        utf8_append(line, m->descriptor);
                        utf8_append_c(line, "\n");

                        utf8_append(result, line);
                        utf8_destroy(line);
                    }
                }
            }
        }
    }
#endif

    Instance *jstr = jstring_create(result, runtime);
    push_ref(runtime->stack, jstr);
    utf8_destroy(result);

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_vm_RefNative_getSlowCallWatchMethods\n");
#endif
    return 0;
}

s32 org_mini_vm_RefNative_addJarToClasspath(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *jstr = localvar_getRefer(runtime->localvar, pos++);
    Utf8String *ustr = utf8_create();

    jstring_2_utf8(jstr, ustr, runtime);

    classloader_add_jar_path(runtime->jvm->boot_classloader, ustr);
    utf8_destroy(ustr);

    return 0;
}

s32 org_mini_vm_RefNative_stringFromUtf8Bytes(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *target = localvar_getRefer(runtime->localvar, pos++);
    Instance *utf8Bytes = localvar_getRefer(runtime->localvar, pos++);
    s32 offset = localvar_getInt(runtime->localvar, pos++);
    s32 length = localvar_getInt(runtime->localvar, pos++);

    if (!target || !utf8Bytes) {
        return 0;
    }

    if (offset < 0 || length < 0 || offset + length > jarray_length(utf8Bytes)) {
        return 0;
    }

    Instance *arr = jstring_get_value_array(target, runtime);
    if (length == 0) {
        if (!arr) {
            Instance *new_arr = jarray_create_by_type_index(runtime, 0, DATATYPE_JCHAR);
            if (!new_arr) {
                return exception_throw_out_of_memory(runtime);
            }
            c8 *ptr = jstring_get_value_ptr(target, runtime);
            setFieldRefer(ptr, (__refer) new_arr);
        }
        jstring_set_offset(target, 0, runtime);
        jstring_set_count(target, 0, runtime);
        return 0;
    }

    c8 *bytes = (c8 *) jarray_body(utf8Bytes) + offset;
    Utf8String *ustr = utf8_create_part_c(bytes, 0, length);
    if (!ustr) {
        return 0;
    }

    /* Two-pass conversion avoids the native UTF-16 staging buffer. */
    s32 unicode_len = utf8_2_unicode(ustr, NULL, 0);
    if (unicode_len < 0) {
        utf8_destroy(ustr);
        return 0;
    }

    if (!arr || jarray_length(arr) != unicode_len) {
        Instance *new_arr = jarray_create_by_type_index(runtime, unicode_len, DATATYPE_JCHAR);
        if (!new_arr) {
            utf8_destroy(ustr);
            return exception_throw_out_of_memory(runtime);
        }
        c8 *ptr = jstring_get_value_ptr(target, runtime);
        setFieldRefer(ptr, (__refer) new_arr);
        arr = new_arr;
    }
    if (utf8_2_unicode(ustr, (u16 *) jarray_body(arr), unicode_len) != unicode_len) {
        utf8_destroy(ustr);
        return 0;
    }
    jstring_set_offset(target, 0, runtime);
    jstring_set_count(target, unicode_len, runtime);

    utf8_destroy(ustr);

    return 0;
}

s32 org_mini_vm_RefNative_stringToUtf8Bytes(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *source = localvar_getRefer(runtime->localvar, pos++);

    if (!source) {
        push_ref(runtime->stack, NULL);
        return 0;
    }

    Utf8String *ustr = utf8_create();
    jstring_2_utf8(source, ustr, runtime);

    s32 len = ustr->length;
    Instance *jarr = jarray_create_by_type_index(runtime, len, DATATYPE_BYTE);

    if (!jarr) {
        utf8_destroy(ustr);
        return exception_throw_out_of_memory(runtime);
    }

    if (jarray_length(jarr) > 0) {
        c8 *bytes = (c8 *) jarray_body(jarr);
        memcpy(bytes, ustr->data, len);
    }

    utf8_destroy(ustr);

    push_ref(runtime->stack, jarr);
    return 0;
}

s32 org_mini_vm_RefNative_toCstyleBytes(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *source = localvar_getRefer(runtime->localvar, pos++);

    if (!source) {
        push_ref(runtime->stack, NULL);
        return 0;
    }

    Utf8String *ustr = utf8_create();
    jstring_2_utf8(source, ustr, runtime);

    s32 need_zero_tail = 1;
    if (ustr->length > 0 && ((u8 *) ustr->data)[ustr->length - 1] == 0) {
        need_zero_tail = 0;
    }
    s32 len = ustr->length + (need_zero_tail ? 1 : 0);
    Instance *jarr = jarray_create_by_type_index(runtime, len, DATATYPE_BYTE);
    if (!jarr) {
        utf8_destroy(ustr);
        return exception_throw_out_of_memory(runtime);
    }
    if (jarray_length(jarr) > 0) {
        c8 *bytes = (c8 *) jarray_body(jarr);
        if (ustr->length > 0) {
            memcpy(bytes, ustr->data, ustr->length);
        }
        if (need_zero_tail) {
            bytes[len - 1] = 0;
        }
    }

    utf8_destroy(ustr);
    push_ref(runtime->stack, jarr);
    return 0;
}


/**
 * 通用的注解转换为字符串函数
 * 代码的核心逻辑完全相同，只是在格式上略有差异：
 *类注解格式：{注解类型名(参数=值)}
 *字段/方法注解格式：{[L注解类型名;(参数=值)}
 * @param annotationsAttr
 * @param clazz
 * @param use_class_format
 * @return
 */
Utf8String *_annotations_to_string(RuntimeVisibleAnnotationsAttr *annotationsAttr, JClass *clazz, s32 use_class_format) {
    Utf8String *annotationStr = utf8_create_c("{");

    if (annotationsAttr && annotationsAttr->num_annotations > 0) {
        s32 i;
        for (i = 0; i < annotationsAttr->num_annotations; i++) {
            Annotation *ann = &annotationsAttr->annotations[i];
            Utf8String *typeName = class_get_utf8_string(clazz, ann->type_index);

            if (use_class_format) {
                // 类注解格式：直接使用类型名，去掉L和;
                if (typeName && utf8_char_at(typeName, 0) == 'L' && utf8_char_at(typeName, typeName->length - 1) == ';') {
                    // 去掉L前缀和;后缀
                    Utf8String *cleanTypeName = utf8_create();
                    utf8_append(cleanTypeName, typeName);
                    utf8_substring(cleanTypeName, 1, typeName->length - 1);
                    utf8_append(annotationStr, cleanTypeName);
                    utf8_destroy(cleanTypeName);
                } else {
                    utf8_append(annotationStr, typeName);
                }
            } else {
                // 字段/方法注解格式：[L类型名;
                if (typeName && utf8_char_at(typeName, 0) == 'L' && utf8_char_at(typeName, typeName->length - 1) == ';') {
                    // 已经是L...;格式，直接添加[前缀
                    utf8_append_c(annotationStr, "[");
                    utf8_append(annotationStr, typeName);
                } else {
                    // 不是L...;格式，添加[L前缀和;后缀
                    utf8_append_c(annotationStr, "[L");
                    utf8_append(annotationStr, typeName);
                    utf8_append_c(annotationStr, ";");
                }
            }

            // 处理注解参数
            if (ann->num_element_value_pairs > 0) {
                utf8_append_c(annotationStr, "(");
                s32 j;
                for (j = 0; j < ann->num_element_value_pairs; j++) {
                    ElementValuePair *pair = &ann->element_value_pairs[j];
                    Utf8String *elementName = class_get_utf8_string(clazz, pair->element_name_index);
                    utf8_append(annotationStr, elementName);
                    utf8_append_c(annotationStr, "=");

                    // 根据元素值类型格式化
                    switch (pair->value.tag) {
                        case ELEMENT_VALUE_STRING: {
                            utf8_append_c(annotationStr, "\"");
                            Utf8String *strValue = class_get_utf8_string(clazz, pair->value.value.const_value_index);
                            utf8_append(annotationStr, strValue);
                            utf8_append_c(annotationStr, "\"");
                            break;
                        }
                        case ELEMENT_VALUE_INT: {
                            s32 intValue = class_get_constant_integer(clazz, pair->value.value.const_value_index);
                            c8 intStr[32];
                            sprintf(intStr, "%d", intValue);
                            utf8_append_c(annotationStr, intStr);
                            break;
                        }
                        case ELEMENT_VALUE_BOOLEAN: {
                            s32 boolValue = class_get_constant_integer(clazz, pair->value.value.const_value_index);
                            utf8_append_c(annotationStr, boolValue ? "true" : "false");
                            break;
                        }
                        default:
                            // 对于未知类型，添加占位符
                            utf8_append_c(annotationStr, "?");
                            break;
                    }

                    if (j < ann->num_element_value_pairs - 1) {
                        utf8_append_c(annotationStr, ",");
                    }
                }
                utf8_append_c(annotationStr, ")");
            }

            if (i < annotationsAttr->num_annotations - 1) {
                utf8_append_c(annotationStr, ",");
            }
        }
    }

    utf8_append_c(annotationStr, "}");
    return annotationStr;
}


s32 org_mini_reflect_ReflectClass_mapClass(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *ins = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Long2Double l2d;
    l2d.l = l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    JClass *target = (__refer) (intptr_t) l2d.l;
    if (target) {
        c8 *ptr;
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "classObj", STR_INS_JAVA_LANG_CLASS, runtime);
        if (ptr) {
            setFieldRefer(ptr, insOfJavaLangClass_create_get(runtime, target));
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "className", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *clsName = jstring_create(target->name, runtime);
            setFieldRefer(ptr, clsName);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "superclass", "J", runtime);
        if (ptr)
            setFieldLong(ptr, (s64) (intptr_t) getSuperClass(target));
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "accessFlags", "S", runtime);
        if (ptr)setFieldShort(ptr, target->cff.access_flags);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "status", "I", runtime);
        //VERIFIED = 1;PREPARED = 2;INITIALIZED = 4;ERROR = 8;
        if (ptr)
            setFieldInt(ptr, target->status >= CLASS_STATUS_CLINITED ? 7 : (target->status >= CLASS_STATUS_PREPARED ? 3 : 1));
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "source", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *source = jstring_create(target->source ? target->source : target->name, runtime);
            setFieldRefer(ptr, source);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "signature", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *signature = jstring_create(target->signature, runtime);
            setFieldRefer(ptr, signature);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "annotations", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            // Convert annotations to a more detailed string representation
            Utf8String *annotationStr = _annotations_to_string(target->annotationsAttr, target, 1);
            Instance *annotations = jstring_create(annotationStr, runtime);
            setFieldRefer(ptr, annotations);
            utf8_destroy(annotationStr);
        }
        //
        s32 i;
        {
            ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "fieldIds", "[J", runtime);
            if (ptr) {
                Instance *jarr = jarray_create_by_type_index(runtime, target->fieldPool.field_used, DATATYPE_LONG);
                if (!jarr) return exception_throw_out_of_memory(runtime);
                setFieldRefer(ptr, jarr);
                for (i = 0; i < target->fieldPool.field_used; i++) {
                    s64 val = (u64) (intptr_t) &target->fieldPool.field[i];
                    jarray_set_field(jarr, i, val);
                }
            }
        }
        //
        {
            ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "methodIds", "[J", runtime);
            if (ptr) {
                Instance *jarr = jarray_create_by_type_index(runtime, target->methodPool.method_used, DATATYPE_LONG);
                if (!jarr) return exception_throw_out_of_memory(runtime);
                setFieldRefer(ptr, jarr);
                for (i = 0; i < target->methodPool.method_used; i++) {
                    s64 val = (u64) (intptr_t) &target->methodPool.method[i];
                    jarray_set_field(jarr, i, val);
                }
            }
        }
        //
        {
            ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_REFERENCE, "interfaces", "[J", runtime);
            if (ptr) {
                Instance *jarr = jarray_create_by_type_index(runtime, target->interfacePool.clasz_used, DATATYPE_LONG);
                if (!jarr) return exception_throw_out_of_memory(runtime);
                setFieldRefer(ptr, jarr);
                for (i = 0; i < target->interfacePool.clasz_used; i++) {
                    JClass *cl = classes_load_get_with_clinit(ins->mb.clazz->jloader, target->interfacePool.clasz[i].name, runtime);
                    s64 val = (u64) (intptr_t) cl;
                    jarray_set_field(jarr, i, val);
                }
            }
        }
    }
    return 0;
}

s32 org_mini_reflect_ReflectField_mapField(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *ins = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Long2Double l2d;
    l2d.l = l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    FieldInfo *fieldInfo = (__refer) (intptr_t) l2d.l;
    if (ins && fieldInfo) {
        c8 *ptr;
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_FIELD, "fieldName", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *fieldName = jstring_create(fieldInfo->name, runtime);
            setFieldRefer(ptr, fieldName);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_FIELD, "accessFlags", "S", runtime);
        if (ptr)setFieldShort(ptr, fieldInfo->access_flags);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_FIELD, "descriptor", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *descriptor = jstring_create(fieldInfo->descriptor, runtime);
            setFieldRefer(ptr, descriptor);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_FIELD, "signature", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *signature = jstring_create(fieldInfo->signature, runtime);
            setFieldRefer(ptr, signature);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_FIELD, "type", "B", runtime);
        if (ptr)setFieldByte(ptr, (s8) utf8_char_at(fieldInfo->descriptor, 0));
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_FIELD, "fieldOffset", "J", runtime);
        if (ptr) {
            gc_expose_address(runtime, ins);
            setFieldLong(ptr, (s64) (intptr_t) ptr);
        }

        // Add field annotations
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_FIELD, "annotations", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr && fieldInfo->annotationsAttr && fieldInfo->annotationsAttr->num_annotations > 0) {
            Utf8String *annotationStr = _annotations_to_string(fieldInfo->annotationsAttr, fieldInfo->_this_class, 0);
            Instance *annotations = jstring_create(annotationStr, runtime);
            setFieldRefer(ptr, annotations);
            utf8_destroy(annotationStr);
        }
    }
    return 0;
}

Instance *localVarTable2java(JClass *clazz, LocalVarTable *lvt, Runtime *runtime) {
    JClass *cl = classes_load_get_with_clinit_c(NULL, JDWP_CLASS_LOCALVARTABLE, runtime);
    Instance *ins = instance_create(runtime, cl);
    if (!ins || instance_hold_to_thread(ins, runtime) != 0) return NULL; // hold by manual
    instance_init(ins, runtime);

    if (ins && lvt) {
        c8 *ptr;
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_LOCALVARTABLE, "name", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *name = jstring_create(class_get_utf8_string(clazz, lvt->name_index), runtime);
            setFieldRefer(ptr, name);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_LOCALVARTABLE, "signature", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *signature = jstring_create(class_get_utf8_string(clazz, lvt->descriptor_index), runtime);
            setFieldRefer(ptr, signature);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_LOCALVARTABLE, "codeIndex", "J", runtime);
        if (ptr)setFieldLong(ptr, lvt->start_pc);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_LOCALVARTABLE, "length", "I", runtime);
        if (ptr)setFieldInt(ptr, lvt->length);
    }
    instance_release_from_thread(ins, runtime); //release by manual
    return ins;
}

s32 org_mini_reflect_ReflectMethod_mapMethod(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *ins = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Long2Double l2d;
    l2d.l = l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    MethodInfo *methodInfo = (__refer) (intptr_t) l2d.l;
    if (ins && methodInfo) {
        c8 *ptr;

        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "methodName", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *methodName = jstring_create(methodInfo->name, runtime);
            setFieldRefer(ptr, methodName);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "descriptor", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *descriptor = jstring_create(methodInfo->descriptor, runtime);
            setFieldRefer(ptr, descriptor);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "signature", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr) {
            Instance *signature = jstring_create(methodInfo->signature, runtime);
            setFieldRefer(ptr, signature);
        }
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "accessFlags", "S", runtime);
        if (ptr)setFieldShort(ptr, methodInfo->access_flags);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "argCnt", "I", runtime);
        if (ptr)setFieldInt(ptr, methodInfo->para_slots);
        //
        s32 i;

        CodeAttribute *ca = methodInfo->converted_code;
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "codeStart", "J", runtime);
        if (ptr)setFieldLong(ptr, ca ? 0 : -1);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "codeEnd", "J", runtime);
        if (ptr)setFieldLong(ptr, ca ? ca->attribute_length : -1);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "lines", "I", runtime);
        if (ptr)setFieldInt(ptr, ca ? ca->line_number_table_length : 0);
        //
        if (ca) {
            {
                ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "lineNum", "[S", runtime);
                if (ptr) {
                    Instance *jarr = jarray_create_by_type_index(runtime, ca->line_number_table_length * 2, DATATYPE_SHORT);
                    if (!jarr) return exception_throw_out_of_memory(runtime);
                    setFieldRefer(ptr, jarr);
                    memcpy(jarray_body(jarr), ca->line_number_table,
                           ca->line_number_table_length * 4);
                }
            }
            {
                //
                c8 *table_type = "org/mini/reflect/LocalVarTable";
                ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "localVarTable", table_type, runtime);
                if (ptr) {
                    Utf8String *ustr = utf8_create_c(table_type);
                    utf8_substring(ustr, 1, ustr->length);
                    Instance *jarr = jarray_create_by_type_name(runtime, ca->local_var_table_length, ustr, NULL);
                    utf8_destroy(ustr);
                    if (!jarr) return exception_throw_out_of_memory(runtime);
                    setFieldRefer(ptr, jarr);
                    for (i = 0; i < ca->local_var_table_length; i++) {
                        LocalVarTable *lvt = &ca->local_var_table[i];
                        s64 val = (intptr_t) localVarTable2java(methodInfo->_this_class, lvt, runtime);
                        jarray_set_field(jarr, i, val);
                    }
                }
            }
        }

        // Add method annotations
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_METHOD, "annotations", STR_INS_JAVA_LANG_STRING, runtime);
        if (ptr && methodInfo->annotationsAttr && methodInfo->annotationsAttr->num_annotations > 0) {
            Utf8String *annotationStr = _annotations_to_string(methodInfo->annotationsAttr, methodInfo->_this_class, 0);
            Instance *annotations = jstring_create(annotationStr, runtime);
            setFieldRefer(ptr, annotations);
            utf8_destroy(annotationStr);
        }
    }
    return 0;
}


s32 org_mini_reflect_ReflectMethod_invokeMethod(Runtime *runtime, JClass *clazz) {
    ShortCut *shortcut = &runtime->jvm->shortcut;
    s32 pos = 0;
    Instance *reflect_ins = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    MethodInfo *methodInfo = (__refer) (intptr_t) getFieldLong(getInstanceFieldPtr(reflect_ins, shortcut->reflm_methodId));
    Instance *ins = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Instance *argsArr = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    s32 ret = 0;
    if (methodInfo) {
        /* Reflection invokes ordinary instance methods virtually; private methods and constructors are exact. */
        if (!methodInfo->is_static && !(methodInfo->access_flags & ACC_PRIVATE)
            && utf8_char_at(methodInfo->name, 0) != '<') {
            ConstantMethodRef reference = {0};
            Runtime linker = *runtime;
            MethodInfo *target = NULL;
            linker.clazz = methodInfo->_this_class;
            reference.methodInfo = methodInfo;
            reference.clsName = methodInfo->_this_class->name;
            reference.name = methodInfo->name;
            reference.descriptor = methodInfo->descriptor;
            u8 opcode = (methodInfo->_this_class->cff.access_flags & ACC_INTERFACE) ? op_invokeinterface : op_invokevirtual;
            s32 error = select_dispatch_target(&linker, &reference, ins, opcode, &target);
            if (error) { exception_throw(error, runtime, "reflection method dispatch"); return RUNTIME_STATUS_EXCEPTION; }
            methodInfo = target;
        }
        s32 i;
        s32 argsLen = argsArr ? jarray_length(argsArr) : 0;
        //validate before anything is pushed: null cannot be unboxed into a primitive parameter
        for (i = 0; i < argsLen; i++) {
            utf8_char tag = utf8_char_at(methodInfo->paraType, i);
            if (tag == '4' || tag == '8') {
                Instance *p = (__refer) (intptr_t) jarray_get_field(argsArr, i);
                if (p == NULL) {
                    exception_throw(JVM_EXCEPTION_ILLEGALARGUMENT, runtime,
                                    "argument type mismatch: null for primitive parameter");
                    return RUNTIME_STATUS_EXCEPTION;
                }
            }
        }
        if (!(methodInfo->is_static)) {
            push_ref(runtime->stack, ins);
        }
        for (i = 0; i < argsLen; i++) {
            Instance *p = (__refer) (intptr_t) jarray_get_field(argsArr, i);
            switch (utf8_char_at(methodInfo->paraType, i)) {
                case '4': {
                    s32 val = 0;
                    if (p->mb.clazz == shortcut->booleanclass) {
                        c8 *ptr = getInstanceFieldPtr(p, shortcut->boolean_value);
                        val = getFieldByte(ptr);
                    } else if (p->mb.clazz == shortcut->byteclass) {
                        c8 *ptr = getInstanceFieldPtr(p, shortcut->byte_value);
                        val = getFieldByte(ptr);
                    } else if (p->mb.clazz == shortcut->shortclass) {
                        c8 *ptr = getInstanceFieldPtr(p, shortcut->short_value);
                        val = getFieldShort(ptr);
                    } else if (p->mb.clazz == shortcut->characterclass) {
                        c8 *ptr = getInstanceFieldPtr(p, shortcut->character_value);
                        val = getFieldChar(ptr);
                    } else if (p->mb.clazz == shortcut->intclass) {
                        c8 *ptr = getInstanceFieldPtr(p, shortcut->int_value);
                        val = getFieldInt(ptr);
                    } else if (p->mb.clazz == shortcut->floatclass) {
                        c8 *ptr = getInstanceFieldPtr(p, shortcut->float_value);
                        val = getFieldInt(ptr);
                    }
                    push_int(runtime->stack, (s32) val);
                    break;
                }
                case '8': {
                    s64 val = 0;
                    if (p->mb.clazz == shortcut->longclass) {
                        c8 *ptr = getInstanceFieldPtr(p, shortcut->long_value);
                        val = getFieldLong(ptr);
                    } else if (p->mb.clazz == shortcut->doubleclass) {
                        c8 *ptr = getInstanceFieldPtr(p, shortcut->double_value);
                        val = getFieldLong(ptr);
                    }
                    push_long(runtime->stack, val);
                    break;
                }
                case 'R': {
                    push_ref(runtime->stack, p);
                    break;
                }
            }
        }
        ret = execute_method_impl(methodInfo, runtime);
        if (ret == RUNTIME_STATUS_NORMAL) {
            utf8_char ch = utf8_char_at(methodInfo->returnType, 0);
            switch (ch) {
                case 'I': {
                    execute_method(shortcut->int_valueOf, runtime); //boxing double to Double
                    break;
                }
                case 'J': {
                    execute_method(shortcut->long_valueOf, runtime); //boxing double to Double
                    break;
                }
                case 'B': {
                    execute_method(shortcut->byte_valueOf, runtime); //boxing double to Double
                    break;
                }
                case 'S': {
                    execute_method(shortcut->short_valueOf, runtime); //boxing double to Double
                    break;
                }
                case 'C': {
                    execute_method(shortcut->character_valueOf, runtime); //boxing double to Double
                    break;
                }
                case 'F': {
                    execute_method(shortcut->float_valueOf, runtime); //boxing double to Double
                    break;
                }
                case 'D': {
                    execute_method(shortcut->double_valueOf, runtime); //boxing double to Double
                    break;
                }
                case 'Z': {
                    execute_method(shortcut->boolean_valueOf, runtime); //boxing double to Double
                    break;
                }
                case 'V': {
                    push_ref(runtime->stack, NULL);
                    break;
                }
                default: {
                    // L   [
                    //do nothing
                }
            }
        }
    } else
        push_ref(runtime->stack, NULL);
    return ret;
}

s32 org_mini_reflect_StackFrame_mapRuntime(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *ins = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    Runtime *target = (__refer) (intptr_t) l2d.l;
    if (ins && target) {
        c8 *ptr;
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_RUNTIME, "classId", "J", runtime);
        if (ptr)setFieldLong(ptr, (u64) (intptr_t) target->clazz);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_RUNTIME, "parentId", "J", runtime);
        if (ptr)
            if ((target->parent) && (target->parent->parent))
                setFieldLong(ptr, (u64) (intptr_t) target->parent);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_RUNTIME, "pc", "J", runtime);
        if (ptr)setFieldLong(ptr, (u64) (intptr_t) target->pc);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_RUNTIME, "byteCode", "J", runtime);
        if (ptr)setFieldLong(ptr, target->method->converted_code ? (u64) (intptr_t) target->method->converted_code->code : 0);
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_RUNTIME, "methodId", "J", runtime);
        if (ptr)setFieldLong(ptr, (u64) (intptr_t) target->method);
        //
        if (target->method && !(target->method->is_static)) {
            //top runtime method is null
            ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_RUNTIME, "localThis", "J", runtime);
            if (ptr) {
                Instance *receiver = localvar_getRefer(target->localvar, 0);
                gc_expose_address(runtime, receiver);
                setFieldLong(ptr, (s64) (intptr_t) receiver);
            }
        }
    }
    return 0;
}

s32 org_mini_reflect_ReflectMethod_findMethod0(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *jloader = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Instance *jstr_clsName = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Instance *jstr_methodName = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Instance *jstr_methodDesc = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Utf8String *ustr_clsName = utf8_create();
    Utf8String *ustr_methodName = utf8_create();
    Utf8String *ustr_methodDesc = utf8_create();

    jstring_2_utf8(jstr_clsName, ustr_clsName, runtime);
    jstring_2_utf8(jstr_methodName, ustr_methodName, runtime);
    jstring_2_utf8(jstr_methodDesc, ustr_methodDesc, runtime);

    MethodInfo *mi = find_methodInfo_by_name(ustr_clsName, ustr_methodName, ustr_methodDesc, jloader, runtime);

    utf8_destroy(ustr_clsName);
    utf8_destroy(ustr_methodName);
    utf8_destroy(ustr_methodDesc);
    push_long(runtime->stack, (s64) (intptr_t) mi);
    return 0;
}

s32 org_mini_reflect_ReflectMethod_getExceptionTypes0(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *ins = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Long2Double l2d;
    l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    MethodInfo *m = l2d.r;
    JClass *cl = m->_this_class;

    // Check if method has exceptions table
    if (m->exceptions_index_in_attributes == -1 || m->exceptions_index_in_attributes >= m->attributes_count) {
        // No exceptions table, return empty array
        Utf8String *ustr = utf8_create_c(STR_INS_JAVA_LANG_CLASS);
        Instance *jarr = jarray_create_by_type_name(runtime, 0, ustr, cl->jloader);
        utf8_destroy(ustr);
        if (!jarr) return exception_throw_out_of_memory(runtime);
        push_ref(runtime->stack, jarr);
        return 0;
    }

    u16 *info = (u16 *) m->attributes[m->exceptions_index_in_attributes].info;
    s32 len = info[0];
    Utf8String *ustr = utf8_create_c(STR_INS_JAVA_LANG_CLASS);
    Instance *jarr = jarray_create_by_type_name(runtime, len, ustr, cl->jloader);
    utf8_destroy(ustr);
    if (!jarr) return exception_throw_out_of_memory(runtime);

    s32 i;
    for (i = 0; i < len; i++) {
        ConstantClassRef *ccr = class_get_constant_classref(cl, info[i + 1]);
        JClass *other = classes_load_get_with_clinit(cl->jloader, class_get_constant_utf8(cl, ccr->stringIndex)->utfstr, runtime);
        if (other) {
            Instance *cins = insOfJavaLangClass_create_get(runtime, other);
            jarray_set_field(jarr, i, (s64) (intptr_t) cins);
        }
    }
    push_ref(runtime->stack, jarr);
    return 0;
}

s32 org_mini_reflect_ReflectArray_mapArray(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *ins = (Instance *) localvar_getRefer(runtime->localvar, pos++);
    Long2Double l2d;
    l2d.l = l2d.l = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    Instance *target = (__refer) (intptr_t) l2d.l;
    if (ins && target) {
        c8 *ptr;
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_ARRAY, "length", "I", runtime);
        if (ptr)setFieldInt(ptr, jarray_length(target));
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_ARRAY, "body_addr", "J", runtime);
        gc_expose_address(runtime, target);
        if (ptr)setFieldLong(ptr, (u64) (intptr_t) jarray_body(target));
        //
        ptr = getFieldPtr_byName_c(ins, JDWP_CLASS_ARRAY, "typeTag", "B", runtime);
        if (ptr)setFieldByte(ptr, (s8) utf8_char_at(target->mb.clazz->name, 1));
        //
    }
    return 0;
}

s32 org_mini_reflect_ReflectArray_getLength(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *jarr = (__refer) (intptr_t) localvar_getRefer(runtime->localvar, pos);

    push_int(runtime->stack, (jarr == NULL || jarr->mb.type != MEM_TYPE_ARR) ? 0 : jarray_length(jarr));

    return 0;
}

s32 org_mini_reflect_ReflectArray_getTypeTag(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *jarr = (__refer) (intptr_t) localvar_getRefer(runtime->localvar, pos);

    push_int(runtime->stack, (jarr == NULL || jarr->mb.type != MEM_TYPE_ARR) ? 0 : (s8) utf8_char_at(jarr->mb.clazz->name, 1));

    return 0;
}

s32 org_mini_reflect_ReflectArray_getArrayBodyPtr(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *jarr = (__refer) (intptr_t) localvar_getRefer(runtime->localvar, pos);

    if (jarr && jarr->mb.type == MEM_TYPE_ARR) gc_expose_address(runtime, jarr);
    push_long(runtime->stack, (jarr == NULL || jarr->mb.type != MEM_TYPE_ARR) ? 0 : (s64) (intptr_t) jarray_body(jarr));

    return 0;
}


s32 org_mini_reflect_DirectMemObj_setVal(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *dmo = (__refer) (intptr_t) localvar_getRefer(runtime->localvar, pos++);
    s32 index = localvar_getInt(runtime->localvar, pos++);
    s64 val = localvar_getLong(runtime->localvar, pos);

    ShortCut *jvm_runtime_cache = &runtime->jvm->shortcut;
    __refer memAddr = (__refer) (intptr_t) getFieldLong(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_memAddr));
    s32 len = getFieldInt(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_length));
    c8 desc = (c8) getFieldChar(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_desc));

    s32 ret = 0;
    if (memAddr && index >= 0 && index < len) {
        switch (desc) {
            case '1': {
                setFieldByte((c8 *) ((c8 *) memAddr + index), (c8) val);
                break;
            }
            case '2': {
                setFieldShort((c8 *) ((s16 *) memAddr + index), (s16) val);
                break;
            }
            case '4': {
                setFieldInt((c8 *) ((s32 *) memAddr + index), (s32) val);
                break;
            }
            case '8': {
                setFieldLong((c8 *) ((s64 *) memAddr + index), (s64) val);
                break;
            }
            case 'R': {
                gc_disable_moving(runtime->jvm);
                setFieldRefer((c8 *) ((__refer *) memAddr + index), (__refer) (intptr_t) val);
                break;
            }
        }
    } else {
        Instance *exception = exception_create(JVM_EXCEPTION_ILLEGALARGUMENT, runtime);
        push_ref(runtime->stack, (__refer) exception);
        ret = RUNTIME_STATUS_EXCEPTION;
    }

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_reflect_DirectMemObj_setVal\n");
#endif
    return ret;
}

s32 org_mini_reflect_DirectMemObj_getVal(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *dmo = (__refer) (intptr_t) localvar_getRefer(runtime->localvar, pos++);
    s32 index = localvar_getInt(runtime->localvar, pos++);

    ShortCut *jvm_runtime_cache = &runtime->jvm->shortcut;
    __refer memAddr = (__refer) (intptr_t) getFieldLong(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_memAddr));
    s32 len = getFieldInt(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_length));
    c8 desc = (c8) getFieldChar(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_desc));

    s32 ret = 0;
    if (memAddr && index >= 0 && index < len) {
        s64 val;
        switch (desc) {
            case '1': {
                val = getFieldByte((c8 *) ((c8 *) memAddr + index));
                break;
            }
            case '2': {
                val = getFieldShort((c8 *) ((s16 *) memAddr + index));
                break;
            }
            case '4': {
                val = getFieldInt((c8 *) ((s32 *) memAddr + index));
                break;
            }
            case '8': {
                val = getFieldLong((c8 *) ((s64 *) memAddr + index));
                break;
            }
            case 'R': {
                gc_disable_moving(runtime->jvm); /* external R slots have no owner map */
                val = (s64) (intptr_t) getFieldRefer((c8 *) ((__refer *) memAddr + index));
                break;
            }
        }
        push_long(runtime->stack, val);
    } else {
        Instance *exception = exception_create(JVM_EXCEPTION_ILLEGALARGUMENT, runtime);
        push_ref(runtime->stack, (__refer) exception);
        ret = RUNTIME_STATUS_EXCEPTION;
    }

#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_reflect_DirectMemObj_getVal\n");
#endif
    return ret;
}

s32 org_mini_reflect_DirectMemObj_copyTo0(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *dmo = localvar_getRefer(runtime->localvar, pos++);
    s32 src_off = localvar_getInt(runtime->localvar, pos++);
    Instance *tgt = localvar_getRefer(runtime->localvar, pos++);
    s32 tgt_off = localvar_getInt(runtime->localvar, pos++);
    s32 copy_len = localvar_getInt(runtime->localvar, pos++);

    ShortCut *jvm_runtime_cache = &runtime->jvm->shortcut;
    __refer memAddr = (__refer) (intptr_t) getFieldLong(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_memAddr));
    s32 dmo_len = getFieldInt(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_length));

    s32 ret = 0;
    if (!memAddr || copy_len < 0 || src_off < 0 || tgt_off < 0
        || (s64) src_off + copy_len > dmo_len
        || (s64) tgt_off + copy_len > jarray_length(tgt)) {
        Instance *exception = exception_create(JVM_EXCEPTION_ARRAYINDEXOUTOFBOUNDS, runtime);
        push_ref(runtime->stack, (__refer) exception);
        ret = RUNTIME_STATUS_EXCEPTION;
    } else {
        size_t bytes = DATA_TYPE_BYTES[tgt->mb.arr_type_index];
        memmove((c8 *) jarray_body(tgt) + (bytes * tgt_off), (c8 *) memAddr + (bytes * src_off), copy_len * (bytes));
    }


#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_reflect_DirectMemObj_copyTo0\n");
#endif
    return ret;
}

s32 org_mini_reflect_DirectMemObj_copyFrom0(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *dmo = localvar_getRefer(runtime->localvar, pos++);
    s32 src_off = localvar_getInt(runtime->localvar, pos++);
    Instance *src = localvar_getRefer(runtime->localvar, pos++);
    s32 tgt_off = localvar_getInt(runtime->localvar, pos++);
    s32 copy_len = localvar_getInt(runtime->localvar, pos++);

    ShortCut *jvm_runtime_cache = &runtime->jvm->shortcut;
    __refer memAddr = (__refer) (intptr_t) getFieldLong(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_memAddr));
    s32 dmo_len = getFieldInt(getInstanceFieldPtr(dmo, jvm_runtime_cache->dmo_length));

    s32 ret = 0;
    if (!memAddr || copy_len < 0 || src_off < 0 || tgt_off < 0
        || (s64) src_off + copy_len > jarray_length(src)
        || (s64) tgt_off + copy_len > dmo_len) {
        Instance *exception = exception_create(JVM_EXCEPTION_ARRAYINDEXOUTOFBOUNDS, runtime);
        push_ref(runtime->stack, (__refer) exception);
        ret = RUNTIME_STATUS_EXCEPTION;
    } else {
        if (isDataReferByIndex(src->mb.arr_type_index)) gc_disable_moving(runtime->jvm);
        size_t bytes = DATA_TYPE_BYTES[src->mb.arr_type_index];
        memmove((c8 *) memAddr + (bytes * tgt_off), (c8 *) jarray_body(src) + (bytes * src_off), copy_len * (bytes));
    }


#if _JVM_DEBUG_LOG_LEVEL > 5
    jvm_printf("org_mini_reflect_DirectMemObj_copyFrom0\n");
#endif
    return ret;
}

s32 org_mini_vm_RefNative_heap_calloc(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    s32 size = localvar_getInt(runtime->localvar, pos++);

    __refer ptr = jvm_calloc(size);

    push_long(runtime->stack, (s64) (intptr_t) ptr);

    return 0;
}

s32 org_mini_vm_RefNative_heap_free(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;

    jvm_free(ptr);

    return 0;
}

s32 org_mini_vm_RefNative_heap_put_byte(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    pos++;
    s32 val = localvar_getInt(runtime->localvar, pos);

    *((s8 *) ptr + index) = val;
    return 0;
}

s32 org_mini_vm_RefNative_heap_get_byte(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    s32 val = *((s8 *) ptr + index);
    push_int(runtime->stack, val);
    return 0;
}

s32 org_mini_vm_RefNative_heap_put_short(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    pos++;
    s32 val = localvar_getInt(runtime->localvar, pos);

    *((s16 *) ((s8 *) ptr + index)) = val;
    return 0;
}

s32 org_mini_vm_RefNative_heap_get_short(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    s32 val = *((s16 *) ((s8 *) ptr + index));
    push_int(runtime->stack, val);
    return 0;
}

s32 org_mini_vm_RefNative_heap_put_int(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    pos++;
    s32 val = localvar_getInt(runtime->localvar, pos);

    *((s32 *) ((s8 *) ptr + index)) = val;
    return 0;
}

s32 org_mini_vm_RefNative_heap_get_int(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    s32 val = *((s32 *) ((s8 *) ptr + index));
    push_int(runtime->stack, val);
    return 0;
}

s32 org_mini_vm_RefNative_heap_put_long(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    pos++;
    s64 val = localvar_getLong(runtime->localvar, pos);

    *((s64 *) ((s8 *) ptr + index)) = val;
    return 0;
}

s32 org_mini_vm_RefNative_heap_get_long(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    s64 val = *((s64 *) ((s8 *) ptr + index));
    push_long(runtime->stack, val);
    return 0;
}

s32 org_mini_vm_RefNative_heap_put_ref(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    pos++;
    __refer val = (__refer) (intptr_t) localvar_getRefer(runtime->localvar, pos);

    gc_expose_address(runtime, val); /* destination may be off heap */
    *((__refer *) ((s8 *) ptr + index)) = val;
    return 0;
}

s32 org_mini_vm_RefNative_heap_get_ref(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer ptr = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 index = localvar_getInt(runtime->localvar, pos);
    __refer val = *((__refer *) ((s8 *) ptr + index));
    push_ref(runtime->stack, val);
    return 0;
}

s32 org_mini_vm_RefNative_heap_copy(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    __refer src = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 srcPos = localvar_getInt(runtime->localvar, pos);
    pos++;
    __refer dest = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 destPos = localvar_getInt(runtime->localvar, pos);
    pos++;
    s32 len = localvar_getInt(runtime->localvar, pos);
    pos++;

    memmove((s8 *) dest + destPos, (s8 *) src + srcPos, len);
    return 0;
}

s32 org_mini_vm_RefNative_heap_bin_search(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    c8 *src = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 srclen = localvar_getInt(runtime->localvar, pos);
    pos++;
    c8 *key = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 keylen = localvar_getInt(runtime->localvar, pos);
    pos++;

    if (src == NULL || key == NULL || srclen <= 0 || keylen <= 0) {
        //
    } else {
        s32 keyLastPos = keylen - 1;
        s32 i, iLen, j;
        for (i = 0, iLen = srclen - keylen; i <= iLen; i++) {
            if (src[i] == key[0] && src[i + keyLastPos] == key[keyLastPos]) {
                s32 march = 1;
                for (j = 1; j < keyLastPos; j++) {
                    if (src[i + j] != key[j]) {
                        march = 0;
                        break;
                    }
                }
                if (march) {
                    push_int(runtime->stack, i);
                    return 0;
                }
            }
        }
    }
    push_int(runtime->stack, -1);
    return 0;
}

s32 org_mini_vm_RefNative_heap_fill(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    c8 *src = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 srclen = localvar_getInt(runtime->localvar, pos);
    pos++;
    c8 *val = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 vallen = localvar_getInt(runtime->localvar, pos);
    pos++;

    if (src == NULL || val == NULL || srclen <= 0 || vallen <= 0) {
        //
    } else {
        s32 i, j;
        for (i = 0; i < srclen;) {
            for (j = 0; j < vallen; j++) {
                *(src + i) = *(val + j);
                i++;
            }
        }
    }
    return 0;
}

s32 org_mini_vm_RefNative_heap_little_endian(Runtime *runtime, JClass *clazz) {
    push_int(runtime->stack, __JVM_LITTLE_ENDIAN__);
    return 0;
}

s32 com_misc_Unsafe_objectFieldOffset(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    FieldInfo *fi = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    // static fields have no instance offset; caller must use staticFieldOffset
    push_long(runtime->stack, !fi || (fi->access_flags & ACC_STATIC)
                                  ? -1
                                  : (s64) (intptr_t)
                                  fi->offset_instance);
    return 0;
}

s32 com_misc_Unsafe_staticFieldOffset(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    FieldInfo *fi = (__refer) (intptr_t) localvar_getLong(runtime->localvar, pos);
    // statics live in JClass.field_static, unreachable from any object base:
    // return the ABSOLUTE address of the slot so get/putLong(null, addr) works.
    push_long(runtime->stack, !fi || !(fi->access_flags & ACC_STATIC)
                                  ? -1
                                  : (s64) (intptr_t) getStaticFieldPtr(fi));
    return 0;
}

// Resolve a base only inside the leaf access. Never return a movable data address to Java.
// A null base denotes an absolute native address (including miniJVM static slots).
static c8 *unsafe_region(Runtime *rt, s32 arg, s32 width, s32 refs) {
    Instance *obj = localvar_getRefer(rt->localvar, arg);
    s64 off = localvar_getLong(rt->localvar, arg + 1);
    if (width < 0) goto invalid;
    if (!obj) {
        if (off) return (c8 *) (intptr_t) off;
        push_ref(rt->stack, exception_create(JVM_EXCEPTION_NULLPOINTER, rt));
        return NULL;
    }
    s64 size;
    if (obj->mb.type == MEM_TYPE_ARR) {
        if (!!isDataReferByIndex(obj->mb.arr_type_index) != refs) goto invalid;
        size = (s64) jarray_length(obj) * DATA_TYPE_BYTES[obj->mb.arr_type_index];
    } else {
        size = obj->mb.clazz->field_instance_len;
    }
    if (off < 0 || off > size - width || (refs && off % sizeof(__refer))) goto invalid;
    return instance_data_base(obj) + off;
invalid:
    push_ref(rt->stack, exception_create(JVM_EXCEPTION_ILLEGALARGUMENT, rt));
    return NULL;
}

static s32 unsafe_read_bits(Runtime *rt, JClass *clazz) {
    s32 width = localvar_getInt(rt->localvar, 4);
    c8 *p = unsafe_region(rt, 1, width, 0);
    if (!p) return RUNTIME_STATUS_EXCEPTION;
    s64 value = 0;
    // Narrow temporaries handle both byte orders, memcpy permits unaligned access.
    switch (width) {
        case 1: value = ATOMIC_LOAD_ACQUIRE8(p); break;
        case 2: { s16 x; memcpy(&x, p, sizeof(x)); value = x; break; }
        case 4: { s32 x; memcpy(&x, p, sizeof(x)); value = x; break; }
        case 8:
#if defined(_MSC_VER) && defined(_M_IX86)
            if (!((uintptr_t) p & 7)) value = InterlockedCompareExchange64((volatile LONG64 *) p, 0, 0);
            else
#endif
            memcpy(&value, p, sizeof(value));
            break;
    }
    MEMORY_BARRIER();
    push_long(rt->stack, value);
    return 0;
}

static s32 unsafe_write_bits(Runtime *rt, JClass *clazz) {
    s32 width = localvar_getInt(rt->localvar, 4);
    c8 *p = unsafe_region(rt, 1, width, 0);
    if (!p) return RUNTIME_STATUS_EXCEPTION;
    s64 value = localvar_getLong(rt->localvar, 5);
    MEMORY_BARRIER();
    switch (width) {
        case 1: ATOMIC_STORE_RELEASE8(p, (u8) value); break;
        case 2: { s16 x = (s16) value; memcpy(p, &x, sizeof(x)); break; }
        case 4: { s32 x = (s32) value; memcpy(p, &x, sizeof(x)); break; }
        case 8:
#if defined(_MSC_VER) && defined(_M_IX86)
            if (!((uintptr_t) p & 7)) InterlockedExchange64((volatile LONG64 *) p, value);
            else
#endif
            memcpy(p, &value, sizeof(value));
            break;
    }
    MEMORY_BARRIER();
    return 0;
}

static s32 unsafe_read_object(Runtime *rt, JClass *clazz) {
    c8 *p = unsafe_region(rt, 1, sizeof(__refer), 1);
    if (!p) return RUNTIME_STATUS_EXCEPTION;
    push_ref(rt->stack, ATOMIC_LOAD_ACQUIRE_PTR((__refer *) p));
    return 0;
}

static s32 unsafe_write_object(Runtime *rt, JClass *clazz) {
    c8 *p = unsafe_region(rt, 1, sizeof(__refer), 1);
    if (!p) return RUNTIME_STATUS_EXCEPTION;
    Instance *base = localvar_getRefer(rt->localvar, 1);
    Instance *value = localvar_getRefer(rt->localvar, 4);
    if (base && base->mb.type == MEM_TYPE_ARR && !jarray_reference_store_check(base, value)) {
        push_ref(rt->stack, exception_create(JVM_EXCEPTION_ARRAYSTORE, rt));
        return RUNTIME_STATUS_EXCEPTION;
    }
    if (!base) gc_expose_address(rt, value);
    ATOMIC_STORE_RELEASE_PTR((__refer *) p, value);
    MEMORY_BARRIER();
    return 0;
}

static s32 unsafe_fill_bytes(Runtime *rt, JClass *clazz) {
    s32 n = localvar_getInt(rt->localvar, 4);
    c8 *dst = unsafe_region(rt, 1, n, 0);
    if (!dst) return RUNTIME_STATUS_EXCEPTION;
    memset(dst, localvar_getInt(rt->localvar, 5), n);
    return 0;
}

static s32 unsafe_copy_bytes(Runtime *rt, JClass *clazz) {
    s32 n = localvar_getInt(rt->localvar, 7);
    c8 *src = unsafe_region(rt, 1, n, 0);
    if (!src) return RUNTIME_STATUS_EXCEPTION;
    c8 *dst = unsafe_region(rt, 4, n, 0);
    if (!dst) return RUNTIME_STATUS_EXCEPTION;
    memmove(dst, src, n);
    return 0;
}

s32 com_misc_Unsafe_objectFieldBase(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    Instance *ins = localvar_getRefer(runtime->localvar, pos);
    // Generic base: arrays expose the element area, plain objects the field area.
    // JDK convention: a null base means offsets are absolute addresses (base 0).
    gc_expose_address(runtime, ins);
    push_long(runtime->stack, ins ? (s64) (intptr_t) instance_data_base(ins) : 0);
    return 0;
}

s32 com_misc_Unsafe_compareAndSwapInt(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    Instance *ins = localvar_getRefer(runtime->localvar, pos);
    pos++;
    s64 offset = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s32 oldv = localvar_getInt(runtime->localvar, pos);
    pos++;
    s32 newv = localvar_getInt(runtime->localvar, pos);
    if (offset < 0 || (!ins && offset == 0)) {
        Instance *ex = exception_create(JVM_EXCEPTION_NULLPOINTER, runtime);
        push_ref(runtime->stack, ex);
        return RUNTIME_STATUS_EXCEPTION;
    } else {
        c8 *src = ins ? instance_data_base(ins) + offset : (c8 *) (intptr_t) offset;
        s32 *src32 = (s32 *) src;
        s32 ret = ATOMIC_CAS(src32, oldv, newv);
        push_int(runtime->stack, ret);
        return 0;
    }
}

s32 com_misc_Unsafe_compareAndSwapLong(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    Instance *ins = localvar_getRefer(runtime->localvar, pos);
    pos++;
    s64 offset = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s64 oldv = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s64 newv = localvar_getLong(runtime->localvar, pos);
    if (offset < 0 || (!ins && offset == 0)) {
        Instance *ex = exception_create(JVM_EXCEPTION_NULLPOINTER, runtime);
        push_ref(runtime->stack, ex);
        return RUNTIME_STATUS_EXCEPTION;
    } else {
        c8 *src = ins ? instance_data_base(ins) + offset : (c8 *) (intptr_t) offset;
        // ATOMIC_CAS is 32-bit on MSVC (InterlockedCompareExchange/LONG);
        // an 8-byte slot must use the 64-bit variant.
        s32 ret = (s32) ATOMIC_CAS64((s64 *) src, oldv, newv);
        push_int(runtime->stack, ret);
        return 0;
    }
}

s32 com_misc_Unsafe_compareAndSwapObject(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    Instance *ins = localvar_getRefer(runtime->localvar, pos);
    pos++;
    s64 offset = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    __refer oldv = localvar_getRefer(runtime->localvar, pos);
    pos++;
    __refer newv = localvar_getRefer(runtime->localvar, pos);
    if (offset < 0 || (!ins && offset == 0)) {
        Instance *ex = exception_create(JVM_EXCEPTION_NULLPOINTER, runtime);
        push_ref(runtime->stack, ex);
        return RUNTIME_STATUS_EXCEPTION;
    } else {
        c8 *src = ins ? instance_data_base(ins) + offset : (c8 *) (intptr_t) offset;
        if (!ins) gc_expose_address(runtime, newv);
        s32 ret = 0;
        if (sizeof(__refer) == 8) {
            ret = (s32) ATOMIC_CAS64((s64 *) src, (s64) (intptr_t) oldv, (s64) (intptr_t) newv);
        } else {
            ret = ATOMIC_CAS((s32 *) src, (s32) (intptr_t) oldv, (s32) (intptr_t) newv);
        }
        push_int(runtime->stack, ret);
        return 0;
    }
}

s32 com_misc_Unsafe_pack(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    s32 absolute = localvar_getInt(runtime->localvar, pos);
    pos++;
    s64 time = localvar_getLong(runtime->localvar, pos);
    pos += 2;

    // JDK: park(false, 0) blocks until unpark/interrupt (no timeout).
    s64 waitmills;
    if (!absolute && time == 0) {
        waitmills = -1; // infinite, applied as chunked waits below
    } else {
        if (!absolute && time > 0 && time < NANO_2_MILLS_SCALE)time = NANO_2_MILLS_SCALE; // sub-ms -> 1ms
        waitmills = absolute ? (time - currentTimeMillis()) : time / NANO_2_MILLS_SCALE;
        if (waitmills < 0)waitmills = 0; // deadline already passed
    }

    Runtime *rt = runtime; // current thread
    if (jthread_lock(&rt->thrd_info->pack, rt) != RUNTIME_STATUS_NORMAL) {
        return 0;
    }
    for (;;) {
        if (rt->thrd_info->is_unparked) {
            rt->thrd_info->is_unparked = 0;
            break;
        }
        if (rt->thrd_info->is_interrupt) {
            break; // interrupted: return without clearing the flag (JDK)
        }
        if (waitmills == 0) {
            break; // deadline reached
        }
        // Chunk the wait: jthread_wakeup notifies thrd_info->curThreadLock which
        // may point elsewhere when the thread holds other monitors, so an
        // interrupt-driven notify can be missed; the chunk timeout bounds the loss.
        s64 chunk = waitmills < 0 || waitmills > 100 ? 100 : waitmills;
        s32 ret = jthread_waitTime(&rt->thrd_info->pack, rt, chunk);
        if (ret != RUNTIME_STATUS_NORMAL) {
            // JDK: park never throws. Drop the InterruptedException pushed by
            // jthread_waitTime and restore the interrupt flag for the caller.
            pop_ref(runtime->stack);
            rt->thrd_info->is_interrupt = 1;
            break;
        }
        if (waitmills > 0) {
            waitmills -= chunk;
        }
    }
    jthread_unlock(&rt->thrd_info->pack, rt);
    return 0;
}

s32 com_misc_Unsafe_unpack(Runtime *runtime, JClass *clazz) {
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    Instance *thrd = localvar_getRefer(runtime->localvar, pos);
    pos++;

    if (!thrd) return 0; // unpark(null): no-op
    Runtime *rt = jthread_get_stackframe_value(runtime->jvm, thrd);
    if (!rt) return 0; // not started or already reaped: nothing to signal

    //The caller OS thread owns this mutex. Attribute monitor ownership to the
    //caller runtime, not to the target thread being unparked.
    if (jthread_lock(&rt->thrd_info->pack, runtime) != RUNTIME_STATUS_NORMAL) {
        return 0;
    }
    if (rt->thrd_info->thread_status != THREAD_STATUS_ZOMBIE) {
        rt->thrd_info->is_unparked = 1;
        jthread_notify(&rt->thrd_info->pack, runtime);
    }
    jthread_unlock(&rt->thrd_info->pack, runtime);
    return 0;
}

s32 com_misc_Unsafe_getAddress(Runtime *runtime, JClass *clazz) {
    gc_disable_moving(runtime->jvm); /* untyped pointer, ownership unknown */
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    s64 address = localvar_getLong(runtime->localvar, pos);

    uintptr_t value;
    memcpy(&value, (void *) (intptr_t) address, sizeof(value));
    push_long(runtime->stack, (s64) value);
    return 0;
}

s32 com_misc_Unsafe_putAddress(Runtime *runtime, JClass *clazz) {
    gc_disable_moving(runtime->jvm);
    s32 pos = 0;
    Instance *unsafe = localvar_getRefer(runtime->localvar, pos);
    pos++;
    s64 address = localvar_getLong(runtime->localvar, pos);
    pos += 2;
    s64 x = localvar_getLong(runtime->localvar, pos);

    uintptr_t value = (uintptr_t) x;
    memcpy((void *) (intptr_t) address, &value, sizeof(value));
    return 0;
}


static java_native_method METHODS_REFLECT_TABLE[] = {
    {"org/mini/vm/RefNative", "refIdSize", "()I", org_mini_vm_RefNative_refIdSize},
    {"org/mini/vm/RefNative", "obj2id", "(Ljava/lang/Object;)J", org_mini_vm_RefNative_obj2id},
    {"org/mini/vm/RefNative", "id2obj", "(J)Ljava/lang/Object;", org_mini_vm_RefNative_id2obj},
    {"org/mini/vm/RefNative", "getClasses", "()[Ljava/lang/Class;", org_mini_vm_RefNative_getClasses},
    {"org/mini/vm/RefNative", "getBootstrapClassByName", "(Ljava/lang/String;)Ljava/lang/Class;", org_mini_vm_RefNative_getBootstrapClassByName},
    {"org/mini/vm/RefNative", "newWithoutInit", "(Ljava/lang/Class;)Ljava/lang/Object;", org_mini_vm_RefNative_newWithoutInit},
    {"org/mini/vm/RefNative", "setLocalVal", "(JIBJI)I", org_mini_vm_RefNative_setLocalVal},
    {"org/mini/vm/RefNative", "getLocalVal", "(JILorg/mini/jdwp/type/ValueType;)I", org_mini_vm_RefNative_getLocalVal},
    {"org/mini/vm/RefNative", "getThreads", "()[Ljava/lang/Thread;", org_mini_vm_RefNative_getThreads},
    {"org/mini/vm/RefNative", "getStatus", "(Ljava/lang/Thread;)I", org_mini_vm_RefNative_getStatus},
    {"org/mini/vm/RefNative", "suspendThread", "(Ljava/lang/Thread;)I", org_mini_vm_RefNative_suspendThread},
    {"org/mini/vm/RefNative", "resumeThread", "(Ljava/lang/Thread;)I", org_mini_vm_RefNative_resumeThread},
    {"org/mini/vm/RefNative", "getSuspendCount", "(Ljava/lang/Thread;)I", org_mini_vm_RefNative_getSuspendCount},
    {"org/mini/vm/RefNative", "getFrameCount", "(Ljava/lang/Thread;)I", org_mini_vm_RefNative_getFrameCount},
    {"org/mini/vm/RefNative", "stopThread", "(Ljava/lang/Thread;Ljava/lang/Object;)I", org_mini_vm_RefNative_stopThread},
    {"org/mini/vm/RefNative", "getThreadTarget", "(Ljava/lang/Thread;)Ljava/lang/Runnable;", org_mini_vm_RefNative_getThreadTarget},
    {"org/mini/vm/RefNative", "getStackFrame", "(Ljava/lang/Thread;)J", org_mini_vm_RefNative_getStackFrame},
    {"org/mini/vm/RefNative", "getGarbageMarkCounter", "()I", org_mini_vm_RefNative_getGarbageMarkCounter},
    {"org/mini/vm/RefNative", "getGarbageStatus", "()I", org_mini_vm_RefNative_getGarbageStatus},
    {"org/mini/vm/RefNative", "dumpHeap", "(Ljava/lang/String;I)I", org_mini_vm_RefNative_dumpHeap},
    {"org/mini/vm/RefNative", "getCallerClass", "()Ljava/lang/Class;", org_mini_vm_RefNative_getCallerClass},
    {"org/mini/vm/RefNative", "defineClass", "(Ljava/lang/ClassLoader;Ljava/lang/String;[BII)Ljava/lang/Class;", org_mini_vm_RefNative_defineClass},
    {"org/mini/vm/RefNative", "findLoadedClass0", "(Ljava/lang/ClassLoader;Ljava/lang/String;)Ljava/lang/Class;", org_mini_vm_RefNative_findLoadedClass0},
    {"org/mini/vm/RefNative", "findResource0", "(Ljava/lang/ClassLoader;Ljava/lang/String;)Ljava/net/URL;", org_mini_vm_RefNative_findResource0},
    {"org/mini/vm/RefNative", "initNativeClassLoader", "(Ljava/lang/ClassLoader;Ljava/lang/ClassLoader;)V", org_mini_vm_RefNative_initNativeClassLoader},
    {"org/mini/vm/RefNative", "destroyNativeClassLoader", "(Ljava/lang/ClassLoader;)V", org_mini_vm_RefNative_destroyNativeClassLoader},
    {"org/mini/vm/RefNative", "addJarToClasspath", "(Ljava/lang/String;)V", org_mini_vm_RefNative_addJarToClasspath},
    {"org/mini/vm/RefNative", "stringFromUtf8Bytes", "(Ljava/lang/String;[BII)V", org_mini_vm_RefNative_stringFromUtf8Bytes},
    {"org/mini/vm/RefNative", "stringToUtf8Bytes", "(Ljava/lang/String;)[B", org_mini_vm_RefNative_stringToUtf8Bytes},
    {"org/mini/vm/RefNative", "toCstyleBytes", "(Ljava/lang/String;)[B", org_mini_vm_RefNative_toCstyleBytes},
    {"org/mini/vm/RefNative", "resetProfile", "()V", org_mini_vm_RefNative_resetProfile},
    {"org/mini/vm/RefNative", "getProfileAll", "()Ljava/lang/String;", org_mini_vm_RefNative_getProfileAll},
    {"org/mini/vm/RefNative", "watchSlowCallMethod", "(IJ)V", org_mini_vm_RefNative_watchSlowCallMethod},
    {"org/mini/vm/RefNative", "unwatchSlowCallMethod", "(I)V", org_mini_vm_RefNative_unwatchSlowCallMethod},
    {"org/mini/vm/RefNative", "clearSlowCallWatch", "()V", org_mini_vm_RefNative_clearSlowCallWatch},
    {"org/mini/vm/RefNative", "clearSlowCallCache", "()V", org_mini_vm_RefNative_clearSlowCallCache},
    {"org/mini/vm/RefNative", "getSlowCallSnapshotList", "()[Ljava/lang/String;", org_mini_vm_RefNative_getSlowCallSnapshotList},
    {"org/mini/vm/RefNative", "getSlowCallStackSnapshot", "(I)[B", org_mini_vm_RefNative_getSlowCallStackSnapshot},
    {"org/mini/vm/RefNative", "getMethodByUniId", "(I)Ljava/lang/String;", org_mini_vm_RefNative_getMethodByUniId},
    {"org/mini/vm/RefNative", "getSlowCallWatchMethods", "()Ljava/lang/String;", org_mini_vm_RefNative_getSlowCallWatchMethods},
    {"org/mini/vm/RefNative", "heap_calloc", "(I)J", org_mini_vm_RefNative_heap_calloc},
    {"org/mini/vm/RefNative", "heap_free", "(J)V", org_mini_vm_RefNative_heap_free},
    {"org/mini/vm/RefNative", "heap_put_byte", "(JIB)V", org_mini_vm_RefNative_heap_put_byte},
    {"org/mini/vm/RefNative", "heap_get_byte", "(JI)B", org_mini_vm_RefNative_heap_get_byte},
    {"org/mini/vm/RefNative", "heap_put_short", "(JIS)V", org_mini_vm_RefNative_heap_put_short},
    {"org/mini/vm/RefNative", "heap_get_short", "(JI)S", org_mini_vm_RefNative_heap_get_short},
    {"org/mini/vm/RefNative", "heap_put_int", "(JII)V", org_mini_vm_RefNative_heap_put_int},
    {"org/mini/vm/RefNative", "heap_get_int", "(JI)I", org_mini_vm_RefNative_heap_get_int},
    {"org/mini/vm/RefNative", "heap_put_long", "(JIJ)V", org_mini_vm_RefNative_heap_put_long},
    {"org/mini/vm/RefNative", "heap_get_long", "(JI)J", org_mini_vm_RefNative_heap_get_long},
    {"org/mini/vm/RefNative", "heap_put_float", "(JIF)V", org_mini_vm_RefNative_heap_put_int},
    {"org/mini/vm/RefNative", "heap_get_float", "(JI)F", org_mini_vm_RefNative_heap_get_int},
    {"org/mini/vm/RefNative", "heap_put_double", "(JID)V", org_mini_vm_RefNative_heap_put_long},
    {"org/mini/vm/RefNative", "heap_get_double", "(JI)D", org_mini_vm_RefNative_heap_get_long},
    {"org/mini/vm/RefNative", "heap_put_ref", "(JILjava/lang/Object;)V", org_mini_vm_RefNative_heap_put_ref},
    {"org/mini/vm/RefNative", "heap_get_ref", "(JI)Ljava/lang/Object;", org_mini_vm_RefNative_heap_get_ref},
    {"org/mini/vm/RefNative", "heap_copy", "(JIJII)V", org_mini_vm_RefNative_heap_copy},
    {"org/mini/vm/RefNative", "heap_bin_search", "(JIJI)I", org_mini_vm_RefNative_heap_bin_search},
    {"org/mini/vm/RefNative", "heap_fill", "(JIJI)V", org_mini_vm_RefNative_heap_fill},
    {"org/mini/vm/RefNative", "heap_endian", "()I", org_mini_vm_RefNative_heap_little_endian},
    {"org/mini/reflect/ReflectClass", "mapClass", "(J)V", org_mini_reflect_ReflectClass_mapClass},
    {"org/mini/reflect/ReflectField", "mapField", "(J)V", org_mini_reflect_ReflectField_mapField},
    {"org/mini/reflect/ReflectField", "getFieldRef", "(Ljava/lang/Object;J)Ljava/lang/Object;", reflect_get_ref},
    {"org/mini/reflect/ReflectField", "setFieldRef", "(Ljava/lang/Object;JLjava/lang/Object;)V", reflect_set_ref},
    {"org/mini/reflect/ReflectField", "getFieldVal", "(Ljava/lang/Object;J)J", org_mini_reflect_ReflectField_getFieldVal},
    {"org/mini/reflect/ReflectField", "setFieldVal", "(Ljava/lang/Object;JJ)V", org_mini_reflect_ReflectField_setFieldVal},
    {"org/mini/reflect/ReflectMethod", "mapMethod", "(J)V", org_mini_reflect_ReflectMethod_mapMethod},
    {"org/mini/reflect/ReflectMethod", "invokeMethod", "(Ljava/lang/Object;[Ljava/lang/Object;)Ljava/lang/Object;", org_mini_reflect_ReflectMethod_invokeMethod},
    {"org/mini/reflect/ReflectMethod", "getExceptionTypes0", "(J)[Ljava/lang/Class;", org_mini_reflect_ReflectMethod_getExceptionTypes0},
    {"org/mini/reflect/ReflectMethod", "findMethod0", "(Ljava/lang/ClassLoader;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)J", org_mini_reflect_ReflectMethod_findMethod0},
    {"org/mini/reflect/StackFrame", "mapRuntime", "(J)V", org_mini_reflect_StackFrame_mapRuntime},
    {"org/mini/reflect/ReflectArray", "mapArray", "(Ljava/lang/Object;)V", org_mini_reflect_ReflectArray_mapArray},
    {"org/mini/reflect/ReflectArray", "getLength", "(Ljava/lang/Object;)I", org_mini_reflect_ReflectArray_getLength},
    {"org/mini/reflect/ReflectArray", "getTypeTag", "(Ljava/lang/Object;)B", org_mini_reflect_ReflectArray_getTypeTag},
    {"org/mini/reflect/ReflectArray", "getBodyPtr", "(Ljava/lang/Object;)J", org_mini_reflect_ReflectArray_getArrayBodyPtr},
    {"org/mini/reflect/ReflectArray", "newArray", "(Ljava/lang/Class;I)Ljava/lang/Object;", org_mini_reflect_ReflectArray_newArray},
    {"org/mini/reflect/ReflectArray", "multiNewArray", "(Ljava/lang/Class;[I)Ljava/lang/Object;", org_mini_reflect_ReflectArray_multiNewArray},
    {"org/mini/reflect/DirectMemObj", "setVal", "(IJ)V", org_mini_reflect_DirectMemObj_setVal},
    {"org/mini/reflect/DirectMemObj", "getVal", "(I)J", org_mini_reflect_DirectMemObj_getVal},
    {"org/mini/reflect/DirectMemObj", "copyTo0", "(ILjava/lang/Object;II)V", org_mini_reflect_DirectMemObj_copyTo0},
    {"org/mini/reflect/DirectMemObj", "copyFrom0", "(ILjava/lang/Object;II)V", org_mini_reflect_DirectMemObj_copyFrom0},
    {"sun/misc/Unsafe", "objectFieldOffset", "(J)J", com_misc_Unsafe_objectFieldOffset},
    {"sun/misc/Unsafe", "readBits", "(Ljava/lang/Object;JI)J", unsafe_read_bits},
    {"sun/misc/Unsafe", "writeBits", "(Ljava/lang/Object;JIJ)V", unsafe_write_bits},
    {"sun/misc/Unsafe", "getObjectVolatile", "(Ljava/lang/Object;J)Ljava/lang/Object;", unsafe_read_object},
    {"sun/misc/Unsafe", "putObjectVolatile", "(Ljava/lang/Object;JLjava/lang/Object;)V", unsafe_write_object},
    {"sun/misc/Unsafe", "fillBytes", "(Ljava/lang/Object;JIB)V", unsafe_fill_bytes},
    {"sun/misc/Unsafe", "copyBytes", "(Ljava/lang/Object;JLjava/lang/Object;JI)V", unsafe_copy_bytes},
    {"sun/misc/Unsafe", "objectFieldBase", "(Ljava/lang/Object;)J", com_misc_Unsafe_objectFieldBase},
    {"sun/misc/Unsafe", "staticFieldOffset", "(J)J", com_misc_Unsafe_staticFieldOffset},
    {"sun/misc/Unsafe", "compareAndSwapInt", "(Ljava/lang/Object;JII)Z", com_misc_Unsafe_compareAndSwapInt},
    {"sun/misc/Unsafe", "compareAndSwapLong", "(Ljava/lang/Object;JJJ)Z", com_misc_Unsafe_compareAndSwapLong},
    {"sun/misc/Unsafe", "compareAndSwapObject", "(Ljava/lang/Object;JLjava/lang/Object;Ljava/lang/Object;)Z", com_misc_Unsafe_compareAndSwapObject},
    {"sun/misc/Unsafe", "park", "(ZJ)V", com_misc_Unsafe_pack},
    {"sun/misc/Unsafe", "unpark", "(Ljava/lang/Object;)V", com_misc_Unsafe_unpack},
    {"sun/misc/Unsafe", "getAddress", "(J)J", com_misc_Unsafe_getAddress},
    {"sun/misc/Unsafe", "putAddress", "(JJ)V", com_misc_Unsafe_putAddress},
    {"org/mini/vm/RefNative", "resetProfile", "()V", org_mini_vm_RefNative_resetProfile},
    {"org/mini/vm/RefNative", "getProfileAll", "()Ljava/lang/String;", org_mini_vm_RefNative_getProfileAll},

};


void reg_reflect_native_lib(MiniJVM *jvm) {
    native_reg_lib(jvm, &(METHODS_REFLECT_TABLE[0]), sizeof(METHODS_REFLECT_TABLE) / sizeof(java_native_method));
}

#ifdef __cplusplus
}
#endif
