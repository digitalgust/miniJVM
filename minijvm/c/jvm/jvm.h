#ifndef G_JVM_H
#define G_JVM_H


#ifdef __cplusplus
extern "C" {



#endif


//
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

#include "../utils/tinycthread.h"

#include "../utils/d_type.h"
#include "../utils/hashtable.h"
#include "../utils/utf8_string.h"
#include "../utils/arraylist.h"
#include "../utils/pairlist.h"
#include "../utils/bytebuf.h"
#include "../utils/hashset.h"

//=======================  micro define  =============================
//_JVM_DEBUG  01=thread info, 02=garage  , 03=class_load & jit info, 04=method call,  06=all bytecode
#define _JVM_DEBUG_LOG_LEVEL 02
//_JVM_DEBUG_GARBAGE_DUMP 01=count instance , 02=print every object create/destroy
#define _JVM_DEBUG_GARBAGE_DUMP 0
#define _JVM_DEBUG_METHOD_PROFILE 0
#define _JVM_DEBUG_BYTECODE_PROFILE 0
#define _JVM_DEBUG_SLOW_CALL_PROFILE _JVM_DEBUG_METHOD_PROFILE
#define _JVM_DEBUG_GARBAGE 0

#define GARBAGE_OVERLOAD_DEFAULT 80  // overload of max heap size ,will active garbage collection
#define GARBAGE_PERIOD_MS_DEFAULT 10 * 1000
#define MAX_HEAP_SIZE_DEFAULT  256 * 1024 * 1024
#define MAX_STACK_SIZE_DEFAULT 4096


//#pragma GCC diagnostic error "-Wframe-larger-than="

#if __JVM_OS_VS__ || __JVM_OS_MINGW__ || __JVM_OS_CYGWIN__
#define PATHSEPARATOR ";"
#else
#define PATHSEPARATOR ":"
#endif


enum {
    /* 0x00 */ op_nop,
    /* 0x01 */ op_aconst_null,
    /* 0x02 */ op_iconst_m1,
    /* 0x03 */ op_iconst_0,
    /* 0x04 */ op_iconst_1,
    /* 0x05 */ op_iconst_2,
    /* 0x06 */ op_iconst_3,
    /* 0x07 */ op_iconst_4,
    /* 0x08 */ op_iconst_5,
    /* 0x09 */ op_lconst_0,
    /* 0x0A */ op_lconst_1,
    /* 0x0B */ op_fconst_0,
    /* 0x0C */ op_fconst_1,
    /* 0x0D */ op_fconst_2,
    /* 0x0E */ op_dconst_0,
    /* 0x0F */ op_dconst_1,
    /* 0x10 */ op_bipush,
    /* 0x11 */ op_sipush,
    /* 0x12 */ op_ldc,
    /* 0x13 */ op_ldc_w,
    /* 0x14 */ op_ldc2_w,
    /* 0x15 */ op_iload,
    /* 0x16 */ op_lload,
    /* 0x17 */ op_fload,
    /* 0x18 */ op_dload,
    /* 0x19 */ op_aload,
    /* 0x1A */ op_iload_0,
    /* 0x1B */ op_iload_1,
    /* 0x1C */ op_iload_2,
    /* 0x1D */ op_iload_3,
    /* 0x1E */ op_lload_0,
    /* 0x1F */ op_lload_1,
    /* 0x20 */ op_lload_2,
    /* 0x21 */ op_lload_3,
    /* 0x22 */ op_fload_0,
    /* 0x23 */ op_fload_1,
    /* 0x24 */ op_fload_2,
    /* 0x25 */ op_fload_3,
    /* 0x26 */ op_dload_0,
    /* 0x27 */ op_dload_1,
    /* 0x28 */ op_dload_2,
    /* 0x29 */ op_dload_3,
    /* 0x2A */ op_aload_0,
    /* 0x2B */ op_aload_1,
    /* 0x2C */ op_aload_2,
    /* 0x2D */ op_aload_3,
    /* 0x2E */ op_iaload,
    /* 0x2F */ op_laload,
    /* 0x30 */ op_faload,
    /* 0x31 */ op_daload,
    /* 0x32 */ op_aaload,
    /* 0x33 */ op_baload,
    /* 0x34 */ op_caload,
    /* 0x35 */ op_saload,
    /* 0x36 */ op_istore,
    /* 0x37 */ op_lstore,
    /* 0x38 */ op_fstore,
    /* 0x39 */ op_dstore,
    /* 0x3A */ op_astore,
    /* 0x3B */ op_istore_0,
    /* 0x3C */ op_istore_1,
    /* 0x3D */ op_istore_2,
    /* 0x3E */ op_istore_3,
    /* 0x3F */ op_lstore_0,
    /* 0x40 */ op_lstore_1,
    /* 0x41 */ op_lstore_2,
    /* 0x42 */ op_lstore_3,
    /* 0x43 */ op_fstore_0,
    /* 0x44 */ op_fstore_1,
    /* 0x45 */ op_fstore_2,
    /* 0x46 */ op_fstore_3,
    /* 0x47 */ op_dstore_0,
    /* 0x48 */ op_dstore_1,
    /* 0x49 */ op_dstore_2,
    /* 0x4A */ op_dstore_3,
    /* 0x4B */ op_astore_0,
    /* 0x4C */ op_astore_1,
    /* 0x4D */ op_astore_2,
    /* 0x4E */ op_astore_3,
    /* 0x4F */ op_iastore,
    /* 0x50 */ op_lastore,
    /* 0x51 */ op_fastore,
    /* 0x52 */ op_dastore,
    /* 0x53 */ op_aastore,
    /* 0x54 */ op_bastore,
    /* 0x55 */ op_castore,
    /* 0x56 */ op_sastore,
    /* 0x57 */ op_pop,
    /* 0x58 */ op_pop2,
    /* 0x59 */ op_dup,
    /* 0x5A */ op_dup_x1,
    /* 0x5B */ op_dup_x2,
    /* 0x5C */ op_dup2,
    /* 0x5D */ op_dup2_x1,
    /* 0x5E */ op_dup2_x2,
    /* 0x5F */ op_swap,
    /* 0x60 */ op_iadd,
    /* 0x61 */ op_ladd,
    /* 0x62 */ op_fadd,
    /* 0x63 */ op_dadd,
    /* 0x64 */ op_isub,
    /* 0x65 */ op_lsub,
    /* 0x66 */ op_fsub,
    /* 0x67 */ op_dsub,
    /* 0x68 */ op_imul,
    /* 0x69 */ op_lmul,
    /* 0x6A */ op_fmul,
    /* 0x6B */ op_dmul,
    /* 0x6C */ op_idiv,
    /* 0x6D */ op_ldiv,
    /* 0x6E */ op_fdiv,
    /* 0x6F */ op_ddiv,
    /* 0x70 */ op_irem,
    /* 0x71 */ op_lrem,
    /* 0x72 */ op_frem,
    /* 0x73 */ op_drem,
    /* 0x74 */ op_ineg,
    /* 0x75 */ op_lneg,
    /* 0x76 */ op_fneg,
    /* 0x77 */ op_dneg,
    /* 0x78 */ op_ishl,
    /* 0x79 */ op_lshl,
    /* 0x7A */ op_ishr,
    /* 0x7B */ op_lshr,
    /* 0x7C */ op_iushr,
    /* 0x7D */ op_lushr,
    /* 0x7E */ op_iand,
    /* 0x7F */ op_land,
    /* 0x80 */ op_ior,
    /* 0x81 */ op_lor,
    /* 0x82 */ op_ixor,
    /* 0x83 */ op_lxor,
    /* 0x84 */ op_iinc,
    /* 0x85 */ op_i2l,
    /* 0x86 */ op_i2f,
    /* 0x87 */ op_i2d,
    /* 0x88 */ op_l2i,
    /* 0x89 */ op_l2f,
    /* 0x8A */ op_l2d,
    /* 0x8B */ op_f2i,
    /* 0x8C */ op_f2l,
    /* 0x8D */ op_f2d,
    /* 0x8E */ op_d2i,
    /* 0x8F */ op_d2l,
    /* 0x90 */ op_d2f,
    /* 0x91 */ op_i2b,
    /* 0x92 */ op_i2c,
    /* 0x93 */ op_i2s,
    /* 0x94 */ op_lcmp,
    /* 0x95 */ op_fcmpl,
    /* 0x96 */ op_fcmpg,
    /* 0x97 */ op_dcmpl,
    /* 0x98 */ op_dcmpg,
    /* 0x99 */ op_ifeq,
    /* 0x9A */ op_ifne,
    /* 0x9B */ op_iflt,
    /* 0x9C */ op_ifge,
    /* 0x9D */ op_ifgt,
    /* 0x9E */ op_ifle,
    /* 0x9F */ op_if_icmpeq,
    /* 0xA0 */ op_if_icmpne,
    /* 0xA1 */ op_if_icmplt,
    /* 0xA2 */ op_if_icmpge,
    /* 0xA3 */ op_if_icmpgt,
    /* 0xA4 */ op_if_icmple,
    /* 0xA5 */ op_if_acmpeq,
    /* 0xA6 */ op_if_acmpne,
    /* 0xA7 */ op_goto,
    /* 0xA8 */ op_jsr,
    /* 0xA9 */ op_ret,
    /* 0xAA */ op_tableswitch,
    /* 0xAB */ op_lookupswitch,
    /* 0xAC */ op_ireturn,
    /* 0xAD */ op_lreturn,
    /* 0xAE */ op_freturn,
    /* 0xAF */ op_dreturn,
    /* 0xB0 */ op_areturn,
    /* 0xB1 */ op_return,
    /* 0xB2 */ op_getstatic,
    /* 0xB3 */ op_putstatic,
    /* 0xB4 */ op_getfield,
    /* 0xB5 */ op_putfield,
    /* 0xB6 */ op_invokevirtual,
    /* 0xB7 */ op_invokespecial,
    /* 0xB8 */ op_invokestatic,
    /* 0xB9 */ op_invokeinterface,
    /* 0xBA */ op_invokedynamic,
    /* 0xBB */ op_new,
    /* 0xBC */ op_newarray,
    /* 0xBD */ op_anewarray,
    /* 0xBE */ op_arraylength,
    /* 0xBF */ op_athrow,
    /* 0xC0 */ op_checkcast,
    /* 0xC1 */ op_instanceof,
    /* 0xC2 */ op_monitorenter,
    /* 0xC3 */ op_monitorexit,
    /* 0xC4 */ op_wide,
    /* 0xC5 */ op_multianewarray,
    /* 0xC6 */ op_ifnull,
    /* 0xC7 */ op_ifnonnull,
    /* 0xC8 */ op_goto_w,
    /* 0xC9 */ op_jsr_w,
    /* 0xCA */ op_breakpoint,
    /* 0xCB */ op_getstatic_ref, //
    /* 0xCC */ op_getstatic_long,
    /* 0xCD */ op_getstatic_int,
    /* 0xCE */ op_getstatic_short,
    /* 0xCF */ op_getstatic_jchar,
    /* 0xD0 */ op_getstatic_byte,
    /* 0xD1 */ op_putstatic_ref,
    /* 0xD2 */ op_putstatic_long,
    /* 0xD3 */ op_putstatic_int,
    /* 0xD4 */ op_putstatic_short,
    /* 0xD5 */ op_putstatic_byte,
    /* 0xD6 */ op_getfield_ref,
    /* 0xD7 */ op_getfield_long,
    /* 0xD8 */ op_getfield_int,
    /* 0xD9 */ op_getfield_short,
    /* 0xDA */ op_getfield_jchar,
    /* 0xDB */ op_getfield_byte,
    /* 0xDC */ op_putfield_ref,
    /* 0xDD */ op_putfield_long,
    /* 0xDE */ op_putfield_int,
    /* 0xDF */ op_putfield_short,
    /* 0xE0 */ op_putfield_byte,
    /* 0xE1 */ op_invokevirtual_fast,
    /* 0xE2 */ op_invokespecial_fast,
    /* 0xE3 */ op_invokestatic_fast,
    /* 0xE4 */ op_invokeinterface_fast,
    /* 0xE5 */ op_invokedynamic_fast,
    /* 0xE6 */ op_0xF6,
    /* 0xE7 */ op_0xF,
    /* 0xE8 */ op_0xF7,
    /* 0xE9 */ op_0xF8,
    /* 0xEA */ op_0xF9,
    /* 0xEB */ op_0xFA,
    /* 0xEC */ op_0xFB,
    /* 0xED */ op_0xFC,
    /* 0xEE */ op_0xFD,
    /* 0xEF */ op_0xFE,
};


/*
 *  TAG
 *  1 UTF-8 String
 *  3 Integer
 *  4 Float
 *  5 Long
 *  6 Double
 *  7 Class reference
 *  8 String reference
 *  9 Field reference
 *  10 Method reference
 *  11 Interface methodRef garbage_refer
 *  12 Name and type descriptor
 * */
enum {
    CONSTANT_UTF8 = 1,
    CONSTANT_INTEGER = 3,
    CONSTANT_FLOAT = 4,
    CONSTANT_LONG = 5,
    CONSTANT_DOUBLE = 6,
    CONSTANT_CLASS = 7,
    CONSTANT_STRING_REF = 8,
    CONSTANT_FIELD_REF = 9,
    CONSTANT_METHOD_REF = 10,
    CONSTANT_INTERFACE_METHOD_REF = 11,
    CONSTANT_NAME_AND_TYPE = 12,
    CONSTANT_METHOD_HANDLE = 15,
    CONSTANT_METHOD_TYPE = 16,
    CONSTANT_INVOKE_DYNAMIC = 18,
};

// Class loading converts operands to host byte order. A bytecode operand
// can start at any byte, even on targets requiring aligned integer access.
static inline u16 bc_read_u16(const u8 *p) {
    u16 value;
    memcpy(&value, p, sizeof(value));
    return value;
}

static inline s16 bc_read_s16(const u8 *p) {
    s16 value;
    memcpy(&value, p, sizeof(value));
    return value;
}

static inline s32 bc_read_s32(const u8 *p) {
    s32 value;
    memcpy(&value, p, sizeof(value));
    return value;
}

static inline void bc_write_u16(u8 *p, u16 value) {
    memcpy(p, &value, sizeof(value));
}

static inline void bc_write_s32(u8 *p, s32 value) {
    memcpy(p, &value, sizeof(value));
}

//=======================  typedef  =============================

#if __JVM_LITTLE_ENDIAN__
typedef union _Short2Char {
    union {
        s16 s;
        u16 us;
    };

    struct {
        c8 c0;
        c8 c1;
    };
} Short2Char;

typedef union _Int2Float {
    s32 i;
    f32 f;

    struct {
        c8 c0;
        c8 c1;
        c8 c2;
        c8 c3;
    };
} Int2Float;

typedef union _Long2Double {
    f64 d;
    __refer r;

    union {
        s64 l;

        struct {
            s32 i0;
            s32 i1;
        } i2l;
    };

    struct {
        c8 c0;
        c8 c1;
        c8 c2;
        c8 c3;
        c8 c4;
        c8 c5;
        c8 c6;
        c8 c7;
    };
} Long2Double;
#elif __JVM_BIG_ENDIAN__
typedef union _Short2Char {
    s16 s;
    u16 us;

    struct {
        c8 c1;
        c8 c0;
    };
} Short2Char;

typedef union _Int2Float {
    s32 i;
    f32 f;

    struct {
        c8 c3;
        c8 c2;
        c8 c1;
        c8 c0;
    };
} Int2Float;

typedef union _Long2Double {
    f64 d;
    __refer r;

    union {
        s64 l;

        struct {
            s32 i1;
            s32 i0;
        } i2l;
    };

    struct {
        c8 c7;
        c8 c6;
        c8 c5;
        c8 c4;
        c8 c3;
        c8 c2;
        c8 c1;
        c8 c0;
    };
} Long2Double;
#endif

//#define HARD_LIMIT


typedef struct _PeerClassLoader PeerClassLoader;
typedef struct _ClassType JClass;
typedef struct _InstanceType Instance;
typedef struct _FieldInfo FieldInfo;
typedef struct _MethodInfo MethodInfo;
typedef struct _Instruction Instruction;
typedef struct _ThreadLock ThreadLock;
typedef struct _JavaThreadInfo JavaThreadInfo;
typedef struct _Runtime Runtime;
typedef struct _CodeAttribute CodeAttribute;
typedef struct _JNIENV JniEnv;
typedef struct _ReferArr CStringArr;
typedef struct _ReferArr ReferArr;
typedef struct _StackFrame RuntimeStack;
typedef struct _Jit Jit;
typedef struct _GcCollectorType GcCollector;
typedef struct _MiniJVM MiniJVM;
typedef struct _JdwpServer JdwpServer;
typedef struct _JdwpStep JdwpStep;
typedef struct _JdwpClient JdwpClient;

typedef s32 (*java_native_fun)(Runtime *runtime, JClass *p);

typedef void (*jni_fun)(MiniJVM *jvm);

enum {
    JVM_ERROR_OUTOFMEMORY,
    JVM_ERROR_VIRTUALMACHINE,
    JVM_ERROR_NOCLASSDEFFOUND,
    JVM_EXCEPTION_EOF,
    JVM_EXCEPTION_IO,
    JVM_EXCEPTION_FILENOTFOUND,
    JVM_EXCEPTION_ARRITHMETIC,
    JVM_EXCEPTION_CLASSNOTFOUND,
    JVM_EXCEPTION_NULLPOINTER,
    JVM_EXCEPTION_NOSUCHMETHOD,
    JVM_EXCEPTION_NOSUCHFIELD,
    JVM_EXCEPTION_ILLEGALARGUMENT,
    JVM_EXCEPTION_CLASSCAST,
    JVM_EXCEPTION_ARRAYINDEXOUTOFBOUNDS,
    JVM_EXCEPTION_INSTANTIATION,
    JVM_EXCEPTION_INTERRUPTED,
    JVM_EXCEPTION_VMSTOP,
    JVM_EXCEPTION_ILLEGALTHREADSTATE,
    JVM_EXCEPTION_ILLEGALMONITORSTATE,
    JVM_EXCEPTION_NEGATIVEARRAYSIZE,
    JVM_EXCEPTION_ARRAYSTORE,
    JVM_EXCEPTION_ABSTRACTMETHOD,
    JVM_EXCEPTION_ILLEGALACCESS,
    JVM_EXCEPTION_INCOMPATIBLECLASSCHANGE,
    JVM_EXCEPTION_UNSATISFIEDLINK,
};

enum {
    THREAD_TYPE_NONE,
    THREAD_TYPE_NORMAL,
    THREAD_TYPE_GC,
    THREAD_TYPE_JDWP,
};

extern const c8 *STRS_CLASS_EXCEPTION[];

extern const c8 STR_CLASS_JAVA_LANG_STRING[];
extern const c8 STR_CLASS_JAVA_LANG_STRINGBUILDER[];
extern const c8 STR_CLASS_JAVA_LANG_BOOLEAN[];
extern const c8 STR_CLASS_JAVA_LANG_BYTE[];
extern const c8 STR_CLASS_JAVA_LANG_CHARACTER[];
extern const c8 STR_CLASS_JAVA_LANG_SHORT[];
extern const c8 STR_CLASS_JAVA_LANG_INTEGER[];
extern const c8 STR_CLASS_JAVA_LANG_LONG[];
extern const c8 STR_CLASS_JAVA_LANG_DOUBLE[];
extern const c8 STR_CLASS_JAVA_LANG_FLOAT[];
extern const c8 STR_CLASS_JAVA_LANG_OBJECT[];
extern const c8 STR_CLASS_JAVA_LANG_THREAD[];
extern const c8 STR_CLASS_JAVA_LANG_THREAD_GROUP[];
extern const c8 STR_CLASS_JAVA_LANG_INTERRUPTED[];
extern const c8 STR_CLASS_JAVA_LANG_CLASS[];
extern const c8 STR_CLASS_JAVA_LANG_CLASSLOADER[];
extern const c8 STR_CLASS_JAVA_LANG_REF_REFERENCE[];
extern const c8 STR_CLASS_JAVA_LANG_REF_WEAKREFERENCE[];
extern const c8 STR_CLASS_JAVA_LANG_STACKTRACE[];
extern const c8 STR_CLASS_JAVA_LANG_THROWABLE[];
extern const c8 STR_CLASS_JAVA_LANG_INVOKE_METHODTYPE[];
extern const c8 STR_CLASS_JAVA_LANG_INVOKE_METHODHANDLE[];
extern const c8 STR_CLASS_JAVA_LANG_INVOKE_METHODHANDLES_LOOKUP[];
extern const c8 STR_CLASS_ORG_MINI_REFLECT_DIRECTMEMOBJ[];
extern const c8 STR_CLASS_SUN_MISC_LAUNCHER[];
extern const c8 STR_CLASS_ORG_MINI_REFLECT_REFLECTMETHOD[];
extern const c8 STR_CLASS_ORG_MINI_VM_VMSTOPEXCEPTION[];
extern const c8 STR_CLASS_JAVA_LANG_NEGATIVEARRAYSIZE[];
extern const c8 STR_CLASS_JAVA_LANG_ARRAYSTORE[];
extern const c8 STR_CLASS_JAVA_LANG_ABSTRACTMETHODERROR[];
extern const c8 STR_CLASS_JAVA_LANG_ILLEGALACCESSERROR[];
extern const c8 STR_CLASS_JAVA_LANG_INCOMPATIBLECLASSCHANGEERROR[];

extern const c8 STR_FIELD_STACKFRAME[];
extern const c8 STR_FIELD_NAME[];
extern const c8 STR_FIELD_VALUE[];
extern const c8 STR_FIELD_COUNT[];
extern const c8 STR_FIELD_OFFSET[];
extern const c8 STR_FIELD_HASH[];
extern const c8 STR_FIELD_CLASSHANDLE[];
extern const c8 STR_FIELD_CLASSLOADER[];
extern const c8 STR_METHOD_CLINIT[];
extern const c8 STR_METHOD_FINALIZE[];
extern const c8 STR_INS_JAVA_LANG_STRING[];
extern const c8 STR_INS_JAVA_LANG_THREAD[];
extern const c8 STR_INS_JAVA_LANG_CLASS[];
extern const c8 STR_INS_JAVA_LANG_OBJECT[];
extern const c8 STR_INS_JAVA_LANG_STACKTRACEELEMENT[];
extern const c8 STR_VM_JAVA_LIBRARY_PATH[];
extern const c8 STR_VM_SUN_BOOT_CLASS_PATH[];
extern const c8 STR_VM_JAVA_CLASS_VERSION[]; //"java.class.version"
extern const c8 STR_VM_USER_LANGUAGE[]; //"user.language"
extern const c8 STR_VM_UUID[]; //"uuid"
extern const c8 STR_VM_JAVA_CLASS_PATH[];
extern const c8 STR_JNI_LIB_NOT_FOUND[];
extern const c8 STR_JNI_ONLOAD_NOT_FOUND[];
extern const c8 STR_JNI_ON_LOAD[];

enum {
    METHOD_INVOKE_DYNAMIC,
    METHOD_INVOKE_INTERFACE,
    METHOD_INVOKE_STATIC,
    METHOD_INVOKE_VIRTUAL,
    METHOD_INVOKE_SPECIAL
};

/**
 * 内存中几个主要对象的类型，他们是不同的数据结构，但是每种类型的第一个字节都是用来标识此内存对象的类型
 */
enum {
    MEM_TYPE_NODEF = 0, //0
    MEM_TYPE_CLASS = 1, //1
    MEM_TYPE_INS = 2, //2
    MEM_TYPE_ARR = 4 //3
};


/*
boolean   4
char  5
float  6
double 7
byte 8
short   9
int  10
long  11
  reference 12
 */


enum {
    DATATYPE_BOOLEAN = 4,
    DATATYPE_JCHAR = 5,
    DATATYPE_FLOAT = 6,
    DATATYPE_DOUBLE = 7,
    DATATYPE_BYTE = 8,
    DATATYPE_SHORT = 9,
    DATATYPE_INT = 10,
    DATATYPE_LONG = 11,
    DATATYPE_REFERENCE = 12,
    DATATYPE_ARRAY = 13,
    DATATYPE_RETURNADDRESS = 14,
    DATATYPE_COUNT,
};

extern s32 DATA_TYPE_BYTES[DATATYPE_COUNT];
extern c8 *DATA_TYPE_STR;

//access flag
enum {
    ACC_PUBLIC = 0x0001,
    ACC_PRIVATE = 0x0002,
    ACC_PROTECTED = 0x0004,
    ACC_STATIC = 0x0008,
    ACC_FINAL = 0x0010,
    ACC_SYNCHRONIZED = 0x0020,
    ACC_VOLATILE = 0x0040,
    ACC_TRANSIENT = 0x0080,
    ACC_NATIVE = 0x0100,
    ACC_INTERFACE = 0x0200,
    ACC_ABSTRACT = 0x0400,
    ACC_STRICT = 0x0800,
};

//class status
enum {
    CLASS_STATUS_RAW,
    CLASS_STATUS_LOADED,
    CLASS_STATUS_PREPARING,
    CLASS_STATUS_PREPARED,
    CLASS_STATUS_CLINIT_FAILED,
    CLASS_STATUS_CLINITING,
    CLASS_STATUS_CLINITED,
};

//thread status
enum {
    THREAD_STATUS_NEW,
    THREAD_STATUS_RUNNING,
    THREAD_STATUS_SLEEPING,
    THREAD_STATUS_MONITOR,
    THREAD_STATUS_WAIT,
    THREAD_STATUS_ZOMBIE,
};

//method execute status
enum {
    RUNTIME_STATUS_NORMAL,
    RUNTIME_STATUS_EXCEPTION,
    RUNTIME_STATUS_ERROR,
    RUNTIME_STATUS_INTERRUPT,
};

//jvm status
enum {
    JVM_STATUS_UNKNOW,
    JVM_STATUS_INITING,
    JVM_STATUS_RUNNING,
    JVM_STATUS_STOPED,
};

//======================= global var =============================

extern c8 *INST_NAME[];

extern JniEnv jnienv;

//==============profile============
#if _JVM_DEBUG_BYTECODE_PROFILE

#define INST_COUNT 0xEF
typedef struct _ProfileDetail {
    s64 cost;
    s32 count;
} ProfileDetail;

extern ProfileDetail profile_instructs[];
extern spinlock_t pro_lock;

void profile_init();

void profile_put(u8 instruct_code, s64 cost_add, s64 count_add);

void profile_print();

#endif

#if _JVM_DEBUG_METHOD_PROFILE

void profile_method_print(MiniJVM *jvm);

void profile_method_reset(MiniJVM *jvm);

void profile_method_get_all(MiniJVM *jvm, ArrayList *all);

#endif

#if _JVM_DEBUG_SLOW_CALL_PROFILE

s32 is_valid_method_info(MiniJVM *jvm, MethodInfo *method);

void profile_slow_call_watch_method(MiniJVM *jvm, MethodInfo *method, s64 threshold_ns);

void profile_slow_call_unwatch_method(MiniJVM *jvm, MethodInfo *method);

void profile_slow_call_clear_watch(MiniJVM *jvm);

void profile_slow_call_clear_cache(MiniJVM *jvm);

void profile_slow_call_enter(Runtime *runtime, MethodInfo *method, s64 start_ns);

void profile_slow_call_record(Runtime *runtime, MethodInfo *method, s64 spent_ns);

void profile_slow_call_remove_class_cache(MiniJVM *jvm, Utf8String *class_name);

u32 profile_slow_call_get_method_id(MiniJVM *jvm, MethodInfo *method);

MethodInfo *profile_slow_call_get_method_by_id(MiniJVM *jvm, u32 method_id);

void profile_slow_call_unregister_class(MiniJVM *jvm, JClass *clazz);

#endif

//======================= MEM_OBJ =============================

/* An externally observable address must remain stable for this object's
 * lifetime. This bit is neither a strong root nor inherited by clone. */
#define GCFLAG_ADDRESS_EXPOSED 0x04
/* Low two bits describe mark_word. No pointer bits are borrowed, so a
 * 32-bit build can carry all 32 hash bits. Zero is an unassigned hash. */
#define GCFLAG_WORD_MASK       0x03
#define GCWORD_HASH            0x00
#define GCWORD_MONITOR         0x01
#define GCWORD_FORWARDED       0x02
#define GCWORD_RESERVED        0x03
#define GCFLAG_REG_SET(reg_v) (reg_v = (0x80 | reg_v))
#define GCFLAG_REG_GET(reg_v) (0x80 & reg_v)
#define GCFLAG_REG_CLEAR(reg_v) (reg_v = (0x7F & reg_v))
#define GCFLAG_FINALIZED_SET(reg_v) (reg_v = (0x40 | reg_v))
#define GCFLAG_FINALIZED_GET(reg_v) (0x40 & reg_v)
#define GCFLAG_FINALIZED_CLEAR(reg_v) (reg_v = (0xBF & reg_v))
#define GCFLAG_WEAKREFERENCE_SET(reg_v) (reg_v = (0x20 | reg_v))
#define GCFLAG_WEAKREFERENCE_GET(reg_v) (0x20 & reg_v)
#define GCFLAG_WEAKREFERENCE_CLEAR(reg_v) (reg_v = (0xDF & reg_v))
#define GCFLAG_JLOADER_SET(reg_v) (reg_v = (0x10 | reg_v))
#define GCFLAG_JLOADER_GET(reg_v) (0x10 & reg_v)
#define GCFLAG_JLOADER_CLEAR(reg_v) (reg_v = ((~0x10) & reg_v))
#define GCFLAG_JTHREAD 0x08
#define GCFLAG_JTHREAD_SET(reg_v) (reg_v = (GCFLAG_JTHREAD | reg_v))
#define GCFLAG_JTHREAD_GET(reg_v) (GCFLAG_JTHREAD & reg_v)
#define GCFLAG_JTHREAD_CLEAR(reg_v) (reg_v = ((~0x08) & reg_v))

/* Object header: the three GC links live in external structures
 * (registration ArrayLists / GcTempRootTable / classic_pending), the body
 * pointer slot is gone — fields and elements are inline storage. */
typedef struct _MemoryBlock {
    JClass *clazz; //x64:  0..7
    volatile uintptr_t mark_word; //x64: 8..15, tagged by gcflag & GCFLAG_WORD_MASK
    s32 heap_size; //x64: 16..19
    u8 type; //x64: 20
    u8 garbage_mark; //x64: 21
    u8 gcflag; //x64: 22
    u8 arr_type_index; //x64: 23
} MemoryBlock;

/* GC registration, thread temp roots and finalize pending state live in
 * external structures rather than consuming per-object header space. */

/* Per-thread temporary root entry (replaces MemoryBlock.hold_next).
 * Repeated holds of the same object bump ref_count; the object is only
 * unrooted when the count drops to zero. */
typedef struct _GcTempRootEntry {
    Instance *object;
    u32 ref_count;
} GcTempRootEntry;

#define GC_TEMP_ROOT_INLINE_CAPACITY 16

typedef struct _GcTempRootTable {
    GcTempRootEntry *entries;
    s32 count;
    s32 capacity;
    /* JNI helpers normally hold only a handful of values.  Keeping the
     * common case inline removes an allocation and leaves a reserve that is
     * available even while native memory is tight. */
    GcTempRootEntry inline_entries[GC_TEMP_ROOT_INLINE_CAPACITY];
} GcTempRootTable;

void memoryblock_destroy(__refer ref);

//======================= classloader =============================

struct _PeerClassLoader {
    MiniJVM *jvm;
    Instance *jloader;
    Instance *parent;
    ArrayList *classpath;
    Hashtable *classes;
    //
    u8 in_pending_destroy; //immix gc: capture flag, destroy deferred to post-resume
};

PeerClassLoader *classloader_create(MiniJVM *jvm);

PeerClassLoader *classloader_create_with_path(MiniJVM *jvm, c8 *path);

void classloaders_clear_all_static(MiniJVM *jvm);

void classloaders_destroy_all(MiniJVM *jvm);

void classloader_release_class_static_field(PeerClassLoader *class_loader);

void classloader_destroy(PeerClassLoader *class_loader);

void classloader_add_jar_path(PeerClassLoader *class_loader, Utf8String *jar_path);

void classloader_remove_all_class(PeerClassLoader *class_loader);

void classloaders_remove(MiniJVM *jvm, PeerClassLoader *pcl);

void classloaders_add(MiniJVM *jvm, PeerClassLoader *pcl);

PeerClassLoader *classLoaders_find_by_instance(MiniJVM *jvm, Instance *jloader);

//======================= class file =============================


/* Java Class File */
typedef struct _ClassFileFormat {
    u8 magic_number[4];
    u16 minor_version;
    u16 major_version;
    u16 constant_pool_count;
    /* constant pool */
    u16 access_flags;
    u16 this_class;
    u16 super_class;

    u16 interface_count;
    /* interfaceRef pool */
    u16 fields_count;
    /* obj_fields pool */
    u16 methods_count;
    /* methodRef pool */
    u16 attributes_count;
    /* attributes pool */
} ClassFileFormat;


typedef struct _ConstantType {
    s16 index;
    s16 tag;
} ConstantItem;

//====
typedef struct _ConstantNameAndType {
    ConstantItem item;
    u16 nameIndex;
    u16 typeIndex;
} ConstantNameAndType;

//====

typedef struct _ConstantUTF8 {
    ConstantItem item;
    u16 string_size;
    //
    Utf8String *utfstr;
    Instance *jstr;
} ConstantUTF8;

typedef struct _ConstantInteger {
    ConstantItem item;
    s32 value;
} ConstantInteger;

typedef struct _ConstantFloat {
    ConstantItem item;
    f32 value;
} ConstantFloat;

typedef struct _ConstantLong {
    ConstantItem item;
    s64 value;
} ConstantLong;

typedef struct _ConstantDouble {
    ConstantItem item;
    f64 value;
} ConstantDouble;

typedef struct _ConstantClassRef {
    ConstantItem item;
    u16 stringIndex;

    //
    Utf8String *name;
    JClass *clazz;
    JClass *array_class; // Cached anewarray result for this component type
} ConstantClassRef;

typedef struct _ConstantStringRef {
    ConstantItem item;
    u16 stringIndex;
} ConstantStringRef;

typedef struct _ConstantFieldRef {
    ConstantItem item;
    u16 classIndex;
    u16 nameAndTypeIndex;
    //
    FieldInfo *fieldInfo;
    ConstantNameAndType *nameAndType;
    Utf8String *name;
    Utf8String *descriptor;
    Utf8String *clsName;
} ConstantFieldRef;

static inline FieldInfo *field_ref_load(ConstantFieldRef *ref) {
    return (FieldInfo *) ATOMIC_LOAD_ACQUIRE_PTR(&ref->fieldInfo);
}

static inline void field_ref_publish(ConstantFieldRef *ref, FieldInfo *fi) {
    // A failed concurrent resolution must not clear an already linked field.
    if (fi) ATOMIC_STORE_RELEASE_PTR(&ref->fieldInfo, fi);
}

/* dynamic dispatch plan for virtual/interface call sites: resolved once
 * (cold path, under lock_cloader) and immutable afterwards, so the
 * steady state is a lock-free read of publish-time tables */
enum {
    DISP_UNRESOLVED = 0,
    DISP_VTABLE, //slot indexes receiver_class->vtable
    DISP_ITABLE, //slot indexes the row of disp_owner inside receiver_class->itable
    DISP_LINK_ERROR, //resolution failed: every call takes the throwing slow path
};

typedef struct _ConstantMethodRef {
    ConstantItem item;
    u16 classIndex;
    u16 nameAndTypeIndex;
    //
    MethodInfo *methodInfo;
    s32 para_slots;
    ConstantNameAndType *nameAndType;
    Utf8String *name;
    Utf8String *descriptor;
    Utf8String *clsName;
    /* Immutable after release-publication of kind. All accesses to kind
     * use dispatch_kind_load/store, including readers under the link lock. */
    volatile s32 disp_kind;
    s32 disp_slot;
    JClass *disp_owner;
    JClass *symbolic_owner;
} ConstantMethodRef;

/* Only InterfaceMethodref constants carry a PIC. Separate arrays avoid
 * padding after each 32-bit key (4 entries on 64-bit, 8 on 32-bit). */
enum { INTERFACE_CACHE_SLOTS = 32 / sizeof(MethodInfo *) };
typedef struct _ConstantInterfaceMethodRef {
    ConstantMethodRef ref;
    s32 class_ids[INTERFACE_CACHE_SLOTS];
    MethodInfo *targets[INTERFACE_CACHE_SLOTS];
} ConstantInterfaceMethodRef;

#if defined(_MSC_VER) || defined(__GNUC__)
static inline s32 dispatch_kind_load(ConstantMethodRef *cmr) {
    return ATOMIC_LOAD_ACQUIRE32(&cmr->disp_kind);
}

static inline void dispatch_kind_store(ConstantMethodRef *cmr, s32 kind) {
    ATOMIC_STORE_RELEASE32(&cmr->disp_kind, kind);
}
#else
/* One shared mutex, not a separate header-local lock per translation unit. */
static pthread_mutex_t dispatch_publish_mutex = PTHREAD_MUTEX_INITIALIZER;
s32 dispatch_kind_load(ConstantMethodRef *cmr) {
    s32 kind;
    pthread_mutex_lock(&dispatch_publish_mutex);
    kind = cmr->disp_kind;
    pthread_mutex_unlock(&dispatch_publish_mutex);
    return kind;
}
void dispatch_kind_store(ConstantMethodRef *cmr, s32 kind) {
    pthread_mutex_lock(&dispatch_publish_mutex);
    cmr->disp_kind = kind;
    pthread_mutex_unlock(&dispatch_publish_mutex);
}
#endif

typedef struct _ConstantMethodHandle {
    ConstantItem item;
    u8 reference_kind;
    u16 reference_index;
} ConstantMethodHandle;

typedef struct _ConstantMethodType {
    ConstantItem item;
    u16 descriptor_index;
} ConstantMethodType;

typedef struct _ConstantInvokeDynamic {
    ConstantItem item;
    u16 bootstrap_method_attr_index;
    u16 nameAndTypeIndex;
    MethodInfo *make; // Different dynamic constants may share a bootstrap entry.
} ConstantInvokeDynamic;


//============================================

typedef struct _ConstantPool {
    ArrayList *utf8CP;
    ArrayList *classRef;
    ArrayList *stringRef;
    ArrayList *fieldRef;
    ArrayList *methodRef;
    ArrayList *interfaceMethodRef;
} ConstantPool;

//============================================

typedef struct _InterfacePool {
    ConstantClassRef *clasz;
    s32 clasz_used;
} InterfacePool;

//============================================

typedef struct _AttributeInfo {
    u16 attribute_name_index;
    s32 attribute_length;
    u8 *info;
} AttributeInfo;

//============================================

typedef struct _LineNumberTable {
    u16 start_pc;
    u16 line_number;
} LineNumberTable;

typedef struct _ExceptionTable {
    u16 start_pc;
    u16 end_pc;
    u16 handler_pc;
    u16 catch_type;
} ExceptionTable;

typedef struct _LocalVarTable {
    u16 start_pc;
    u16 length;
    u16 name_index;
    u16 descriptor_index;
    u16 index;
} LocalVarTable;

typedef struct _SwitchTable SwitchTable;

/* compiled java method entry: deliberately the same shape as
 * java_native_fun below, so a JIT body and a JNI native are one callable
 * kind (runtime first, clazz second) and call sites share one sequence.
 * The method identity is read from runtime->method inside the body. */
typedef s32 (*jit_func)(Runtime *runtime, JClass *clazz);

struct _CodeAttribute {
    u16 attribute_name_index;
    s32 attribute_length;
    u16 max_stack;
    u16 max_locals;
    s32 code_length;
    u8 *code; // [code_length];
    u8 *bytecode_for_jit; // [code_length]; pristine classfile bytecode: runtime rewrites hit `code`, jit (and JDWP Bytecodes) read this
    spinlock_t compile_lock;

    struct _Jit {
        jit_func func;
        /* released machine-code entry for JIT->JIT direct calls: published
         * (MEMORY_BARRIER + plain store) only after func/len/metadata are all
         * initialized; callers read it with acquire ordering.  NULL while
         * compiling / for targets that must keep the generic entry. */
        __refer direct_entry;
        s32 len;
        volatile s32 state;
        volatile s32 interpreted_count;
        /* Up to two integer locals cached in saved registers. */
        s16 hot_local[2];
        /* bc_pos -> OSR trampoline machine code (see jit_osr_execute) */
        Pairlist *osr_entry_list;
        SwitchTable *switchtable; //a table that compile switch ,fill in jump address
        struct _ExceptionJumpTable {
            __refer exception_handle_jump_ptr; //a ptr list for exception jump, size= exceptiontable.length
            s32 bc_pos;
        } *ex_jump_table;

        __refer interrupt_handle_jump_ptr;
    } jit;

    u16 exception_table_length;
    ExceptionTable *exception_table; //[exception_table_length];
    u16 line_number_table_length;
    LineNumberTable *line_number_table;
    u16 local_var_table_length;
    LocalVarTable *local_var_table;
};

//============================================

typedef struct _BootstrapMethod {
    u16 bootstrap_method_ref;
    u16 num_bootstrap_arguments;
    u16 *bootstrap_arguments;
} BootstrapMethod;

typedef struct _BootstrapMethodsAttribute {
    u16 num_bootstrap_methods;
    BootstrapMethod *bootstrap_methods;
} BootstrapMethodsAttr;

//=================================  Annotation related  ======================================

// Element value types for annotations
typedef enum {
    ELEMENT_VALUE_BYTE = 'B',
    ELEMENT_VALUE_CHAR = 'C',
    ELEMENT_VALUE_DOUBLE = 'D',
    ELEMENT_VALUE_FLOAT = 'F',
    ELEMENT_VALUE_INT = 'I',
    ELEMENT_VALUE_LONG = 'J',
    ELEMENT_VALUE_SHORT = 'S',
    ELEMENT_VALUE_BOOLEAN = 'Z',
    ELEMENT_VALUE_STRING = 's',
    ELEMENT_VALUE_ENUM = 'e',
    ELEMENT_VALUE_CLASS = 'c',
    ELEMENT_VALUE_ANNOTATION = '@',
    ELEMENT_VALUE_ARRAY = '['
} ElementValueTag;

// Forward declaration
typedef struct _ElementValue ElementValue;

// Element value structure for annotation elements
struct _ElementValue {
    u8 tag;

    union {
        u16 const_value_index; // For primitive types and strings
        struct {
            u16 type_name_index;
            u16 const_name_index;
        } enum_const_value;

        u16 class_info_index; // For class types
        struct _Annotation *annotation_value; // For annotation types
        struct {
            u16 num_values;
            ElementValue *values;
        } array_value;
    } value;
};

// Element value pair for annotations
typedef struct _ElementValuePair {
    u16 element_name_index;
    ElementValue value;
} ElementValuePair;

// Annotation structure
typedef struct _Annotation {
    u16 type_index;
    u16 num_element_value_pairs;
    ElementValuePair *element_value_pairs;
} Annotation;

// Runtime visible annotations attribute
typedef struct _RuntimeVisibleAnnotationsAttr {
    u16 num_annotations;
    Annotation *annotations;
} RuntimeVisibleAnnotationsAttr;

//============================================

struct _FieldInfo {
    u16 access_flags;
    u16 name_index;
    u16 descriptor_index;
    u16 attributes_count;
    AttributeInfo *attributes;
    //link
    ConstantItem *const_value_item;
    Utf8String *name;
    Utf8String *descriptor;
    Utf8String *signature;
    RuntimeVisibleAnnotationsAttr *annotationsAttr;
    JClass *_this_class;
    u16 offset; //字段的偏移地址，静态字段存放在class中
    u16 offset_instance;
    //
    u8 datatype_idx;
    u8 isrefer;
    u8 datatype_bytes;
    u8 isvolatile;
    u8 is_ref_target;
};

typedef struct _FieldPool {
    FieldInfo *field;
    s32 field_used;
} FieldPool;

//============================================

struct _MethodInfo {
    AttributeInfo *attributes;
    //
    CodeAttribute *converted_code;
    //link
    Utf8String *name;
    Utf8String *descriptor;
    Utf8String *signature;
    Utf8String *paraType;
    Utf8String *returnType;
    RuntimeVisibleAnnotationsAttr *annotationsAttr;
    JClass *_this_class;
    java_native_fun native_func;
    Pairlist *breakpoint;
    Pairlist *pos_2_label; //for jit
    Pairlist *jump_2_pos; //for jit
    s16 para_slots;
    s16 para_count_with_this;
    s16 return_slots;
    s16 exceptions_index_in_attributes;
    //
    u16 access_flags;
    u16 name_index;
    u16 descriptor_index;
    u16 attributes_count;
    //
    s16 _vtable_index;
    s16 _itable_index;
    //
    u8 is_native;
    u8 is_jit;
    u8 is_sync;
    u8 is_static;
    u8 is_getter;
    u8 is_setter;
    u8 is_empty_return;
#if _JVM_DEBUG_METHOD_PROFILE
    s64 profile_total_time;
    s64 profile_count;
    s64 profile_max_time;
#endif
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    s64 slow_profile_threshold_ns;
    u8 slow_profile_excluded;
    u16 slow_profile_method_id;
    u32 slow_profile_uni_method_id;
#endif
};

/* ---------------- interface dispatch tables ----------------
 *
 * Each interface owns a read-only signature layout (built once at its
 * preparation, never modified): inherited signatures first (keeping the
 * superinterface slot numbers stable), then own declarations.  A class
 * that implements interfaces gets one itable row per interface of its
 * closure, filled with the method the receiver dispatches to for each
 * signature (unified selector), or a slot status when there is no
 * executable target.  Everything is immutable after the class reaches
 * CLASS_STATUS_PREPARED, so dispatch reads need no locks. */

enum {
    ISLOT_OK = 0, //methods[slot] is the target
    ISLOT_ABSTRACT, //no concrete implementation
    ISLOT_CONFLICT, //multiple maximally-specific defaults
    ISLOT_ACCESS_ERROR, //selected class method is not public
};

typedef struct _IfaceSlot {
    Utf8String *name;
    Utf8String *descriptor;
} IfaceSlot;

typedef struct _IfaceLayout {
    s32 slot_count;
    IfaceSlot *slots; //[slot_count]
} IfaceLayout;

typedef struct _ItableEntry {
    MethodInfo **methods; //[iface layout slot_count]
    u8 *status; //[iface layout slot_count] ISLOT_*
    s32 slot_count;
} ItableEntry;

typedef struct _ItableRow {
    JClass *interface_class;
    ItableEntry entry;
} ItableRow;

typedef struct _Itable {
    ItableRow *rows; //[itable_length], interface identity beside its dispatch data
} Itable;

//============================================

typedef struct _MethodPool {
    MethodInfo *method;
    s32 method_used;
} MethodPool;

//============================================

typedef struct _AttributePool {
    AttributeInfo *attribute;
    s32 attribute_used;
} AttributePool;


//======================= class =============================

/*
 Gust 20170719 add Class define
 */
struct _ClassType {
    MemoryBlock mb;
    JClass *superclass;
    JClass *component_class; // immediate component type for array classes
    __refer *constant_item_ptr; //存放常量池项目地址
    s32 constant_item_count; //总数

    //类变量及实例变量的参数
    s32 field_instance_start; //实例变量模板起始起址，继承自父类的变量放在前面
    s32 field_instance_len; //非静态变量长度
    s32 field_static_len; //静态变量内存长度
    c8 *field_static; //静态变量内存地址

    //
    Instance *ins_class; //object of java.lang.Class
    Instance *jloader; // java classloader

    //public:
    s32 (*_load_class_from_bytes)(struct _ClassType *_this, ByteBuf *buf);

    //
    Utf8String *source;
    Utf8String *signature;
    BootstrapMethodsAttr *bootstrapMethodAttr;
    RuntimeVisibleAnnotationsAttr *annotationsAttr;

    //
    Utf8String *name;
    MethodInfo *finalizeMethod;
    ClassFileFormat cff;
    ConstantPool constantPool;
    InterfacePool interfacePool;
    FieldPool fieldPool;
    MethodPool methodPool;
    AttributePool attributePool;

    u16 *gc_ref_offsets; //instance body offsets, including inherited references
    ArrayList *staticFieldPtrIndex; //save static field index
    ArrayList *supers; //cache superclass and interfaces , for checkcast and instanceof

    //
    s32 status; // aligned for release publication and JIT acquire loads
    s32 gc_ref_count; //-1 until a complete GC layout is available, 0 for no references
    JavaThreadInfo *preparing_owner; //guarded by jvm->threadlock
    JavaThreadInfo *clinit_owner; //published under jvm->threadlock; NULL when no thread owns initialization
    u8 is_primitive; //primitive data type int/long/short/char/short/byte/float/double
    u8 is_jcloader; //is java classoader
    u8 is_weakref; //
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    u16 slow_profile_class_id;
#endif
    s32 dispatch_id; // VM-unique, zero disables caching
    MethodInfo **vtable;
    s32 vtable_length;
    struct _Itable *itable;
    s32 itable_length;
    IfaceLayout *iface_layout; //interfaces only: own slot->signature layout
};


s32 _DESTROY_CLASS(JClass *clazz);

JClass *class_create(Runtime *runtime);

JClass *getSuperClass(JClass *clazz);

void constant_list_create(JClass *clazz);

void constant_list_destroy(JClass *clazz);

s32 class_destroy(JClass *clazz);

JClass *class_parse(Instance *loader, ByteBuf *bytebuf, Runtime *runtime);

JClass *load_class(Instance *jloader, Utf8String *pClassName, Runtime *runtime);

s32 _LOAD_CLASS_FROM_BYTES(JClass *_this, ByteBuf *buf);

void find_supers(JClass *clazz, Runtime *runtime);

s32 class_prepar(Instance *loader, JClass *clazz, Runtime *runtime);

/* unified dynamic-dispatch entry points (class.c).  resolve_dispatch_plan
 * is the cold/link path (lock_cloader held by the caller on first
 * execution); select_dispatch_target acquires that lock only while
 * unresolved. Its steady state reads immutable tables without locking.
 * Both return 0 with *target set (select only), or a JVM_EXCEPTION_*
 * that the caller must raise at the call site. */
s32 resolve_dispatch_plan(Runtime *caller, ConstantMethodRef *cmr, u8 opcode);

s32 select_dispatch_target(Runtime *caller, ConstantMethodRef *cmr, Instance *receiver,
                           u8 opcode, MethodInfo **target);

/* Steady-state variant for callers that already acquired disp_kind. */
s32 select_dispatch_target_resolved(ConstantMethodRef *cmr, Instance *receiver,
                                    u8 opcode, s32 kind, MethodInfo **target);

void _class_optimize(JClass *clazz);

static inline s32 class_is_initialized(JClass *clazz) {
    return ATOMIC_LOAD_ACQUIRE32(&clazz->status) == CLASS_STATUS_CLINITED;
}

/* On EXCEPTION the only new stack entry is the throwable. */
s32 class_clinit(JClass *clazz, Runtime *runtime);

void class_build_vtable(JClass *clazz);

void printClassFileFormat(

    ClassFileFormat *cff
);

s32 _class_method_info_destroy(JClass *clazz);

s32 _class_attribute_info_destroy(JClass *clazz);

s32 _class_interface_pool_destroy(JClass *clazz);

s32 _class_constant_pool_destroy(JClass *clazz);

s32 _class_field_info_destroy(JClass *clazz);

u8 instance_of(Instance *ins, JClass *other);

u8 isSonOfInterface(JClass *clazz, JClass *son, Runtime *runtime);

u8 assignable_from(JClass *clazzParent, JClass *clazzSon);

void class_clear_refer(PeerClassLoader *cloader, JClass *clazz);


//======================= instance =============================


struct _InstanceType {
    MemoryBlock mb;
    /* Java instance fields follow inline at JVM_OBJECT_BODY_OFFSET */
};

/* Array layout: shared 24B MemoryBlock + length + reserved (must stay 0,
 * never holds a Java reference) so the element area is 8-byte aligned. */
typedef struct _JArrayHeader {
    MemoryBlock mb; //x64:  0..23
    s32 length; //x64: 24..27
    u32 reserved; //x64: 28..31, zeroed on creation
    /* array elements follow inline at JVM_ARRAY_BODY_OFFSET */
} JArrayHeader;

/* ================ object layout access layer ================
 * Single place that knows where instance fields, array length and
 * array elements live. All runtime code must use these accessors
 * (JIT emitters use the central JVM_*_OFFSET description instead),
 * never the obj_fields / arr_body / arr_length members directly.
 * Fields/elements are inline storage behind a fixed header
 * (24B object / 32B array on x64).
 * ============================================================ */

#define JVM_OBJECT_BODY_OFFSET  ((s32) sizeof(Instance))
#define JVM_ARRAY_LENGTH_OFFSET ((s32) offsetof(JArrayHeader, length))
#define JVM_ARRAY_BODY_OFFSET   ((s32) sizeof(JArrayHeader))

static inline c8 *instance_fields(Instance *ins) {
    return ins ? (c8 *) ins + JVM_OBJECT_BODY_OFFSET : NULL;
}

static inline const c8 *instance_fields_const(const Instance *ins) {
    return ins ? (const c8 *) ins + JVM_OBJECT_BODY_OFFSET : NULL;
}

static inline s32 jarray_length(Instance *arr) {
    return arr ? ((JArrayHeader *) (void *) arr)->length : 0;
}

static inline void jarray_set_length(Instance *arr, s32 length) {
    ((JArrayHeader *) (void *) arr)->length = length;
}

static inline c8 *jarray_body(Instance *arr) {
    return arr ? (c8 *) arr + JVM_ARRAY_BODY_OFFSET : NULL;
}

static inline const c8 *jarray_body_const(const Instance *arr) {
    return arr ? (const c8 *) arr + JVM_ARRAY_BODY_OFFSET : NULL;
}

/* generic data base for Unsafe-style access: arrays return the element
 * area, plain objects the field area */
static inline c8 *instance_data_base(Instance *ins) {
    if (!ins) return NULL;
    return ins->mb.type == MEM_TYPE_ARR ? jarray_body(ins) : instance_fields(ins);
}

#define JVM_INSTANCE_HEADER_SIZE ((s32) sizeof(Instance))
#define JVM_ARRAY_HEADER_SIZE    ((s32) sizeof(JArrayHeader))

/* Total requested size of a plain object (header + inline fields),
 * -1 on overflow. */
static inline s32 jvm_instance_alloc_size(JClass *clazz) {
    if (!clazz || clazz->field_instance_len < 0) return -1;
    s64 total = (s64) JVM_INSTANCE_HEADER_SIZE + (s64) clazz->field_instance_len;
    return total > INT32_MAX ? -1 : (s32) total;
}

/* Total requested size of an array (header + inline elements), -1 on
 * negative count / invalid width / overflow. */
static inline s32 jvm_array_alloc_size(s32 arr_type_index, s32 count) {
    if (count < 0 || arr_type_index < 0 || arr_type_index >= DATATYPE_COUNT) return -1;
    if (DATA_TYPE_BYTES[arr_type_index] <= 0) return -1;
    s64 total = (s64) JVM_ARRAY_HEADER_SIZE + (s64) DATA_TYPE_BYTES[arr_type_index] * count;
    return total > INT32_MAX ? -1 : (s32) total;
}

/* Compile-time layout checks (C99 negative-array form). The 24/32B
 * acceptance values are enforced on 64-bit builds; 32-bit builds keep
 * their natural 16/24B layout. */
typedef char jvm_static_assert_mb_x64[(sizeof(void *) != 8 || sizeof(MemoryBlock) == 24) ? 1 : -1];
typedef char jvm_static_assert_ins_x64[(sizeof(void *) != 8 || sizeof(Instance) == 24) ? 1 : -1];
typedef char jvm_static_assert_arrhdr_x64[(sizeof(void *) != 8 || sizeof(JArrayHeader) == 32) ? 1 : -1];
typedef char jvm_static_assert_arrlen_off[(offsetof(JArrayHeader, length) == sizeof(Instance)) ? 1 : -1];
typedef char jvm_static_assert_body_align[(JVM_OBJECT_BODY_OFFSET % 8 == 0 && JVM_ARRAY_BODY_OFFSET % 8 == 0) ? 1 : -1];


Instance *instance_create(Runtime *runtime, JClass *clazz);

void instance_init(Instance *ins, Runtime *runtime);

s32 instance_init_with_para(Instance *ins, Runtime *runtime, c8 *methodtype, RuntimeStack *para);

void instance_finalize(Instance *ins, Runtime *runtime);

void instance_of_reference_enqueue(Instance *ins, Runtime *runtime);

s32 instance_destroy(Instance *ins);

Instance *instance_copy(Runtime *runtime, Instance *src, s32 deep_copy);

//======================= bytecode =============================


/* find UTF8 */
static inline ConstantUTF8 *class_get_constant_utf8(JClass *clazz, s32 index) {
    return (ConstantUTF8 *) (clazz->constant_item_ptr[index]);
}

/* Find Class Reference */
static inline ConstantStringRef *class_get_constant_stringref(JClass *clazz, s32 index) {
    return (ConstantStringRef *) (clazz->constant_item_ptr[index]);
}


/* Find Class Reference */
static inline ConstantClassRef *class_get_constant_classref(JClass *clazz, s32 index) {
    return (ConstantClassRef *) (clazz->constant_item_ptr[index]);
}

static inline ConstantFieldRef *class_get_constant_fieldref(JClass *clazz, s32 index) {
    return (ConstantFieldRef *) (clazz->constant_item_ptr[index]);
}

static inline ConstantItem *class_get_constant_item(JClass *clazz, s32 index) {
    return (ConstantItem *) (clazz->constant_item_ptr[index]);
}

/* Find Method Reference */
static inline ConstantMethodRef *class_get_constant_method_ref(JClass *clazz, s32 index) {
    return (ConstantMethodRef *) (clazz->constant_item_ptr[index]);
}

static inline ConstantInterfaceMethodRef *
class_get_constant_interface_method_ref(JClass *clazz, s32 index) {
    return (ConstantInterfaceMethodRef *) (clazz->constant_item_ptr[index]);
}

/* Find Name and Type Reference */
static inline ConstantNameAndType *class_get_constant_name_and_type(JClass *clazz, s32 index) {
    return (ConstantNameAndType *) (clazz->constant_item_ptr[index]);
}

/* get integer from constant pool */
static inline s32 class_get_constant_integer(JClass *clazz, s32 index) {
    return ((ConstantInteger *) (clazz->constant_item_ptr[index]))->value;
}

/* get long from constant pool */
static inline s64 class_get_constant_long(JClass *clazz, s32 index) {
    return ((ConstantLong *) (clazz->constant_item_ptr[index]))->value;
}

/* get f32 from constant pool */
static inline f32 class_get_constant_float(JClass *clazz, s32 index) {
    return ((ConstantFloat *) (clazz->constant_item_ptr[index]))->value;
}

/* get f64 from constant pool */
static inline f64 class_get_double_from_constant_pool(JClass *clazz, s32 index) {
    return ((ConstantDouble *) (clazz->constant_item_ptr[index]))->value;
}

static inline Utf8String *class_get_utf8_string(JClass *clazz, s32 index) {
    return ((ConstantUTF8 *) (clazz->constant_item_ptr[index]))->utfstr;
}

static inline ConstantMethodHandle *class_get_method_handle(JClass *clazz, s32 index) {
    return (ConstantMethodHandle *) (clazz->constant_item_ptr[index]);
}

static inline ConstantMethodType *class_get_method_type(JClass *clazz, s32 index) {
    return (ConstantMethodType *) (clazz->constant_item_ptr[index]);
}

static inline ConstantInvokeDynamic *class_get_invoke_dynamic(JClass *clazz, s32 index) {
    return (ConstantInvokeDynamic *) (clazz->constant_item_ptr[index]);
}

MethodInfo *find_instance_methodInfo_by_name(Instance *ins, Utf8String *methodName, Utf8String *methodType, Runtime *runtime);

MethodInfo *find_methodInfo_by_methodref(JClass *clazz, s32 method_ref, Runtime *runtime);

MethodInfo *find_methodInfo_by_name(Utf8String *clsName, Utf8String *methodName, Utf8String *methodType, Instance *jloader, Runtime *runtime);

MethodInfo *find_methodInfo_by_name_c(c8 const *pclsName, c8 const *pmethodName, c8 const *pmethodType, Instance *jloader, Runtime *runtime);

FieldInfo *find_fieldInfo_by_fieldref(JClass *clazz, s32 field_ref, Runtime *runtime);

FieldInfo *find_fieldInfo_by_name_c(c8 const *pclsName, c8 const *pfieldName, c8 const *pfieldType, Instance *jloader, Runtime *runtime);

FieldInfo *find_fieldInfo_by_name(Utf8String *clsName, Utf8String *fieldName, Utf8String *fieldType, Instance *jloader, Runtime *runtime);

//


JClass *getArrayClassByConstantClassRef(JClass *clazz, s32 index, Runtime *runtime);
JClass *getClassByConstantClassRef(JClass *clazz, s32 index, Runtime *runtime);

//======================= runtime =============================

#if _JVM_DEBUG_SLOW_CALL_PROFILE
typedef struct _SlowCallTraceCtx SlowCallTraceCtx;
#endif

struct _JavaThreadInfo {
    //    MiniJVM *jvm;
    Instance *jthread;
    Instance *context_classloader;
    Runtime *top_runtime;
    Runtime *runtime_pool_head;
    MemoryBlock pack;
    GcTempRootTable temp_roots; //jni temp roots for this thread, refcounted
    ArrayList *objs_array; //thread's registered objects, spliced to the GC at pause
    ThreadLock *owned_lock_head; //monitors this thread currently owns (intrusive chain)
    ThreadLock *waiting_lock; //monitor parked in Object.wait()
    ThreadLock *entering_lock; //monitor blocked in monitorenter
    MemoryBlock *curThreadLock; //if thread is locked ,the filed save the lock
    ArrayList *held_locks; //list of locks held by this thread for precise debugging (JDWP only)
    MemoryBlock *pending_release_lock; //lock that needs to be released for suspension (JDWP only)
    struct ImmixMutator *immix_mutator; //per-thread Immix allocation context (block backend)

    ArrayList *stacktrack; //save methodrawindex, the pos 0 is the throw point
    ArrayList *lineNo; //save methodrawindex, the pos 0 is the throw point

    s64 objs_heap_of_thread; // heap use for objs_array, cleared when spliced to the GC
    spinlock_t lock;
    u16 volatile suspend_count; //for jdwp suspend ,>0 suspend, ==0 resume
    u16 volatile no_pause; //suppress suspension during VM shutdown
    u8 volatile thread_status;
    u8 volatile is_suspend;
    u8 volatile is_unparked;
    u8 volatile is_blocking; // some of native method will enter blocking state
    u8 volatile is_stop; //thread is marked as stop status, need set is_interrupt=1 also
    u8 volatile is_interrupt; //thread is marked as interrupt, set by Thread.interrupt();
    u8 type; // gc /jdwp /normal

    thrd_t pthread;
    //调试器相关字段
    JdwpStep *jdwp_step;
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    SlowCallTraceCtx *slow_call_ctx;
#endif
    u8 at_java_poll; /* published under vm_share while parked for GC */
    u8 callback_idle; /* explicitly parked cooperative callback runtime */
    u32 callback_depth;
};


/* Stack Frame */
#define STACK_ENTRY_NONE        0
#define STACK_ENTRY_INT         1
#define STACK_ENTRY_FLOAT       2
#define STACK_ENTRY_LONG        4
#define STACK_ENTRY_DOUBLE      8
#define STACK_ENTRY_REF         16
#define STACK_ENTRY_RETURNADDRESS         32

typedef struct _StackEntry {
    union {
        s64 lvalue;
        u64 ulvalue;
        f64 dvalue;
        f32 fvalue;
        s32 ivalue;
        u32 uivalue;
    };

    union {
        __refer rvalue;
        Instance *ins;
    };
} StackEntry, LocalVarItem;

struct _StackFrame {
    StackEntry *store;
    StackEntry *sp;
    StackEntry *gc_clean;
    s32 max_size;
    StackEntry *store_end;
};


struct _Runtime {
    MiniJVM *jvm;
    MethodInfo *method;
    JClass *clazz;
    u8 *pc;
    JavaThreadInfo *thrd_info;
    MemoryBlock *lock;
    Runtime *son; //sub method's runtime
    Runtime *parent; //father method's runtime
    RuntimeStack *stack;
    LocalVarItem *localvar;
    __refer jit_exception_jump_ptr;
    s32 jit_exception_bc_pos;
    s16 localvar_slots;

    //
    Runtime *next; //for runtime pools linklist

    JniEnv *jnienv;

    //shared local var for opcode , this usually in cache 1
    StackEntry entry;
    FieldInfo *fi;
    MethodInfo *m;
    Instance *ins;
    ConstantMethodRef *cmr;
    ConstantFieldRef *cfr;
    JClass *other;
    Utf8String *ustr;
    ConstantInvokeDynamic *cid;
    BootstrapMethod *bootMethod;
    c8 const *err_msg;
    c8 *ptr;
    __refer rval1, rval2;
    s32 ival1, ival2;
    f64 dval1, dval2;
    f32 fval1, fval2;
    s64 lval1, lval2;
    s32 idx;
    s32 offset;
    s32 count;
    u8 in_pending_destroy; //immix gc: runtime destruction deferred to post-resume
    u8 *jdwp_bp_skip_pc; //jdwp: pc of last reported breakpoint, suppress re-report until pc moves
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    s64 slow_profile_start_at;
    s64 slow_profile_child_spent;
    s64 slow_profile_gc_pause_at_enter;
    u32 slow_profile_node_id;
    u8 slow_profile_in_trace;
#endif
};

//======================= stack =============================
RuntimeStack *stack_create(s32 entry_size);

void stack_destroy(RuntimeStack *stack);

s32 stack_expand(RuntimeStack *stack);

void push_entry_jni(RuntimeStack *stack, StackEntry *entry);

void push_int_jni(RuntimeStack *stack, s32 value);

void push_long_jni(RuntimeStack *stack, s64 value);

void push_double_jni(RuntimeStack *stack, f64 value);

void push_float_jni(RuntimeStack *stack, f32 value);

void push_ref_jni(RuntimeStack *stack, __refer value);

__refer pop_ref_jni(RuntimeStack *stack);

s32 pop_int_jni(RuntimeStack *stack);

s64 pop_long_jni(RuntimeStack *stack);

f64 pop_double_jni(RuntimeStack *stack);

f32 pop_float_jni(RuntimeStack *stack);

void pop_entry_jni(RuntimeStack *stack, StackEntry *entry);

void pop_empty_jni(RuntimeStack *stack);

s32 entry_2_int_jni(StackEntry *entry);

void peek_entry_jni(StackEntry *src, StackEntry *dst);

s64 entry_2_long_jni(StackEntry *entry);

__refer entry_2_refer_jni(StackEntry *entry);

static inline s32 stack_size(RuntimeStack *stack) {
    return (s32) (stack->sp - stack->store);
}

/* Numeric values and references occupy separate fields. A reused slot
 * must stop being a conservative GC root when it becomes numeric. */
static inline void stack_store_i(StackEntry *slot, s32 value) {
    slot->ivalue = value;
    slot->rvalue = NULL;
}

static inline void stack_store_l(StackEntry *slot, s64 value) {
    slot->lvalue = value;
    slot->rvalue = NULL;
    slot[1].rvalue = NULL;
}

static inline void stack_store_f(StackEntry *slot, f32 value) {
    slot->fvalue = value;
    slot->rvalue = NULL;
}

static inline void stack_store_d(StackEntry *slot, f64 value) {
    slot->dvalue = value;
    slot->rvalue = NULL;
    slot[1].rvalue = NULL;
}

/* push Integer */
static inline void push_int(RuntimeStack *stack, s32 value) {
    stack_store_i(stack->sp, value);
    ++stack->sp;
}


/* pop Integer */
static inline s32 pop_int(RuntimeStack *stack) {
    return (--stack->sp)->ivalue;
}

/* push Double */
static inline void push_double(RuntimeStack *stack, f64 value) {
    stack_store_d(stack->sp, value);
    ++stack->sp;
    ++stack->sp;
}

/* pop Double */
static inline f64 pop_double(RuntimeStack *stack) {
    --stack->sp;
    --stack->sp;
    return stack->sp->dvalue;
}

/* push Float */
static inline void push_float(RuntimeStack *stack, f32 value) {
    stack_store_f(stack->sp, value);
    ++stack->sp;
}

/* pop Float */
static inline f32 pop_float(RuntimeStack *stack) {
    return (--stack->sp)->fvalue;
}


/* push Long */
static inline void push_long(RuntimeStack *stack, s64 value) {
    stack_store_l(stack->sp, value);
    ++stack->sp;
    ++stack->sp;
}

/* pop Long */
static inline s64 pop_long(RuntimeStack *stack) {
    stack->sp -= 2;
    return stack->sp->lvalue;
}

/* push Ref */
static inline void push_ref(RuntimeStack *stack, __refer value) {
    stack->sp->rvalue = value;
    ++stack->sp;
}

static inline __refer pop_ref(RuntimeStack *stack) {
    return (--stack->sp)->rvalue;
}


/* push ReturnAddress */
static inline void push_ra(RuntimeStack *stack, __refer value) {
    stack->sp->rvalue = value;
    ++stack->sp;
}

static inline __refer pop_ra(RuntimeStack *stack) {
    return (--stack->sp)->rvalue;
}


static inline void push_entry(RuntimeStack *stack, StackEntry *entry) {
    *stack->sp = *entry;
    ++stack->sp;
}

/* Pop Stack Entry */
static inline void pop_entry(RuntimeStack *stack, StackEntry *entry) {
    stack->sp--;
    *entry = *stack->sp;
}

static inline void pop_empty(RuntimeStack *stack) {
    stack->sp--;
}


static inline void peek_entry(StackEntry *src, StackEntry *dst) {
    *dst = *src;
}


/* Entry to Int */
static inline s32 entry_2_int(StackEntry *entry) {
    return entry->ivalue;
}

static inline s64 entry_2_long(StackEntry *entry) {
    return entry->lvalue;
}

static inline __refer entry_2_refer(StackEntry *entry) {
    return entry->rvalue;
}


s32 is_ref(StackEntry *entry);


//======================= localvar =============================

Runtime *runtime_create(MiniJVM *jvm);

void runtime_detach_mutator(Runtime *runtime);

void runtime_destroy(Runtime *runtime);

Runtime *getLastSon(Runtime *top);

Runtime *getTopRuntime(Runtime *runtime);

s64 getInstructPointer(Runtime *runtime);

void getRuntimeStack(Runtime *runtime, Utf8String *ustr);

void getRuntimeStackWithOutReturn(Runtime *runtime, Utf8String *ustr);

void getExceptionStack(Runtime *runtime, Utf8String *ustr);

void print_runtime_stack(Runtime *r);

s32 getRuntimeDepth(Runtime *top);

static inline void localvar_init(Runtime *runtime, s32 var_slots, s32 para_slots) {
    s32 max_slots = var_slots > para_slots ? var_slots : para_slots;
    RuntimeStack *stack = runtime->stack;
    runtime->localvar = stack->sp - para_slots;
    runtime->localvar_slots = max_slots;
    s32 reserve_slots = max_slots - para_slots;
    if (reserve_slots) {
        for (s32 i = 0; i < reserve_slots; ++i) stack->sp[i].rvalue = NULL;
        stack->sp += reserve_slots;
    }
}

static inline void localvar_dispose(Runtime *runtime) {
    //memset(runtime->localvar, 0, sizeof(StackEntry) * (runtime->stack->sp - runtime->localvar));
    runtime->stack->sp = runtime->localvar;
}


static inline void localvar_setInt(LocalVarItem *localvar, s32 index, s32 val) {
    stack_store_i(localvar + index, val);
}

static inline s32 localvar_getInt(LocalVarItem *localvar, s32 index) {
    return localvar[index].ivalue;
}

static inline void localvar_setLong(LocalVarItem *localvar, s32 index, s64 val) {
    /* Debugger callers may expose only this one physical slot. */
    localvar[index].lvalue = val;
    localvar[index].rvalue = NULL;
}

static inline s64 localvar_getLong(LocalVarItem *localvar, s32 index) {
    return localvar[index].lvalue;
}

static inline void localvar_setRefer(LocalVarItem *localvar, s32 index, __refer val) {
    localvar[index].rvalue = val;
}

static inline __refer localvar_getRefer(LocalVarItem *localvar, s32 index) {
    return localvar[index].rvalue;
}


void localvar_setInt_jni(LocalVarItem *localvar, s32 index, s32 val);

void localvar_setRefer_jni(LocalVarItem *localvar, s32 index, __refer val);

s32 localvar_getInt_jni(LocalVarItem *localvar, s32 index);

__refer localvar_getRefer_jni(LocalVarItem *localvar, s32 index);

s64 localvar_getLong_2slot_jni(LocalVarItem *localvar, s32 index);

void localvar_setLong_2slot_jni(LocalVarItem *localvar, s32 index, s64 val);

//======================= execute =============================
//
/**
* 从栈中取得实例对象，中间穿插着调用参数
* @param cmr cmr
* @param stack stack
* @return ins
*/
static inline Instance *getInstanceInStack(ConstantMethodRef *cmr, RuntimeStack *stack) {
    return (Instance *) ((stack->sp - 1 - cmr->para_slots)->rvalue);
}

s32 exception_handle(RuntimeStack *stack, Runtime *runtime);

s32 _jarray_check_exception(Instance *arr, s32 index, Runtime *runtime);

void _null_throw_exception(RuntimeStack *stack, Runtime *runtime);

void _nosuchmethod_check_exception(c8 const *mn, RuntimeStack *stack, Runtime *runtime);

void _nosuchfield_check_exception(c8 const *mn, RuntimeStack *stack, Runtime *runtime);

void _arrithmetic_throw_exception(RuntimeStack *stack, Runtime *runtime);

void _checkcast_throw_exception(RuntimeStack *stack, Runtime *runtime);

s32 invokedynamic_prepare(Runtime *runtime, BootstrapMethod *bootMethod, ConstantInvokeDynamic *cid);

s32 checkcast(Runtime *runtime, Instance *ins, s32 typeIdx);

//======================= jni =============================
typedef struct _JavaNativeMethod {
    c8 *clzname;
    c8 *methodname;
    c8 *methodtype;
    java_native_fun func_pointer;
} java_native_method;

/* Optional native library ABI. Export a descriptor in addition to JNI_OnLoad.
 * Register through this API. Raw Java addresses may be borrowed for a native
 * call only. Before retaining one, expose its owner and keep a strong root
 * for the whole borrow. Exposure alone never changes reachability. */
typedef struct MiniJVMNativeGC {
    s32 (*register_methods)(MiniJVM *, java_native_method *, s32);
    void (*expose_address)(Runtime *, Instance *);
} MiniJVMNativeGC;

#define MINI_JVM_NATIVE_GC_SYMBOL "MiniJVM_NativeGC_v1"
typedef struct MiniJVMNativeEntry {
    jni_fun legacy;
    void (*load)(MiniJVM *, const MiniJVMNativeGC *);
} MiniJVMNativeEntry;

/* V2 keeps the V1 descriptor and table layouts intact. Each successful
 * pin is a counted strong root until unpin. Use group 0 for simple pairs,
 * or a nonzero native resource key for bulk release on destruction.
 * Pin from a running VM native frame with a live owner, before publishing
 * the address. Stop all access before releasing the last reference. */
typedef struct MiniJVMNativeGC2 {
    MiniJVMNativeGC v1;
    s32 (*pin)(Runtime *runtime, Instance *owner, uintptr_t group);
    s32 (*unpin)(MiniJVM *jvm, Instance *owner, uintptr_t group);
    void (*unpin_group)(MiniJVM *jvm, uintptr_t group);
    /* Dedicated native callback runtimes only. Enter before touching the
     * Java stack, leave after consuming the result and dropping all borrows. */
    void (*callback_scope)(Runtime *runtime, s32 enter);
} MiniJVMNativeGC2;

#define MINI_JVM_NATIVE_GC_SYMBOL_V2 "MiniJVM_NativeGC_v2"
typedef struct MiniJVMNativeEntry2 {
    jni_fun legacy;
    void (*load)(MiniJVM *, const MiniJVMNativeGC2 *);
} MiniJVMNativeEntry2;

const MiniJVMNativeGC2 *native_gc_api_v2(void);
s32 native_init_library(MiniJVM *jvm, jni_fun legacy, const MiniJVMNativeEntry *entry,
                        const MiniJVMNativeEntry2 *entry2);

java_native_method *find_native_method(MiniJVM *jvm, c8 const *cls_name, c8 const *method_name, c8 const *method_type);

s32 invoke_native_method(MiniJVM *jvm, Runtime *runtime, JClass *p, c8 const *cls_name, c8 const *method_name, c8 const *type);


typedef struct _JavaNativeLib {
    java_native_method *methods;
    s32 methods_count;
} JavaNativeLib;


struct _ReferArr {
    __refer *arr_body;
    s32 arr_length;
};

s32 native_reg_lib(MiniJVM *jvm, java_native_method *methods, s32 method_size);

s32 native_remove_lib(MiniJVM *jvm, JavaNativeLib *lib);

s32 native_lib_destroy(MiniJVM *jvm);

void reg_std_native_lib(MiniJVM *jvm);

void reg_net_native_lib(MiniJVM *jvm);

void reg_reflect_native_lib(MiniJVM *jvm);

void init_jni_func_table(MiniJVM *jvm);

struct _JNIENV {
    s32 *data_type_bytes;

    s32 (*native_reg_lib)(MiniJVM *jvm, java_native_method *methods, s32 method_size);

    s32 (*native_remove_lib)(MiniJVM *jvm, JavaNativeLib *lib);

    void (*push_entry)(RuntimeStack *stack, StackEntry *entry);

    void (*push_int)(RuntimeStack *stack, s32 value);

    void (*push_long)(RuntimeStack *stack, s64 value);

    void (*push_double)(RuntimeStack *stack, f64 value);

    void (*push_float)(RuntimeStack *stack, f32 value);

    void (*push_ref)(RuntimeStack *stack, __refer value);

    __refer (*pop_ref)(RuntimeStack *stack);

    s32 (*pop_int)(RuntimeStack *stack);

    s64 (*pop_long)(RuntimeStack *stack);

    f64 (*pop_double)(RuntimeStack *stack);

    f32 (*pop_float)(RuntimeStack *stack);

    void (*pop_entry)(RuntimeStack *stack, StackEntry *entry);

    void (*pop_empty)(RuntimeStack *stack);

    s32 (*entry_2_int)(StackEntry *entry);

    void (*peek_entry)(StackEntry *src, StackEntry *dst);

    s64 (*entry_2_long)(StackEntry *entry);

    __refer (*entry_2_refer)(StackEntry *entry);

    void (*localvar_setRefer)(LocalVarItem *localvar, s32 index, __refer val);

    void (*localvar_setInt)(LocalVarItem *localvar, s32 index, s32 val);

    __refer (*localvar_getRefer)(LocalVarItem *localvar, s32 index);

    s32 (*localvar_getInt)(LocalVarItem *localvar, s32 index);

    s64 (*localvar_getLong_2slot)(LocalVarItem *localvar, s32 index);

    void (*localvar_setLong_2slot)(LocalVarItem *localvar, s32 index, s64 val);

    void (*jthread_block_enter)(Runtime *runtime);

    void (*jthread_block_exit)(Runtime *runtime);

    Utf8String *(*utf8_create)();

    Utf8String *(*utf8_create_part_c)(c8 const *str, s32 start, s32 len);

    c8 const *(*utf8_cstr)(Utf8String *a1);

    void (*utf8_destory)(Utf8String *);

    Instance *(*jstring_create)(Utf8String *src, Runtime *runtime);

    Instance *(*jstring_create_cstr)(c8 const *cstr, Runtime *runtime);

    s32 (*jstring_2_utf8)(Instance *jstr, Utf8String *utf8, Runtime *runtime);

    CStringArr *(*cstringarr_create)(Instance *jstr_arr);

    void (*cstringarr_destory)(CStringArr *cstr_arr);

    ReferArr *(*referarr_create)(Instance *jobj_arr);

    void (*referarr_destory)(CStringArr *ref_arr);

    void (*referarr_2_jlongarr)(ReferArr *ref_arr, Instance *jlong_arr);

    Instance *(*jarray_create_by_type_name)(Runtime *runtime, s32 count, Utf8String *type, Instance *jloader);

    Instance *(*jarray_create_by_type_index)(Runtime *runtime, s32 count, s32 typeIdx);

    void (*jarray_set_field)(Instance *arr, s32 index, s64 val);

    s64 (*jarray_get_field)(Instance *arr, s32 index);

    void *(*jvm_calloc)(u32 size);

    void *(*jvm_malloc)(u32 size);

    void (*jvm_free)(void *ptr);

    void *(*jvm_realloc)(void *pPtr, u32 size);

    void (*instance_release_from_thread)(Instance *ref, Runtime *runtime);

    s32 (*instance_hold_to_thread)(Instance *ref, Runtime *runtime);

    s32 (*execute_method)(MethodInfo *method, Runtime *runtime);

    MethodInfo *(*find_methodInfo_by_name)(Utf8String *clsName, Utf8String *methodName, Utf8String *methodType, Instance *jloader, Runtime *runtime);

    void (*print_exception)(Runtime *runtime);

    void (*garbage_refer_hold)(GcCollector *collector, __refer ref);

    void (*garbage_refer_release)(GcCollector *collector, __refer ref);

    Runtime *(*runtime_create)(MiniJVM *jvm);

    void (*runtime_destory)(Runtime *runtime);

    Runtime *(*getLastSon)(Runtime *top);

    void (*thread_boundle)(Runtime *runtime);

    void (*thread_unboundle)(Runtime *runtime);

    thrd_t (*thrd_current)(void);

    Pairlist *(*pairlist_create)(s32 len);

    __refer (*pairlist_get)(Pairlist *list, __refer left);

    s32 (*pairlist_put)(Pairlist *list, __refer left, __refer right);

    s32 (*jthread_get_daemon_value)(Instance *ins, Runtime *runtime);

    void (*jthread_set_daemon_value)(Instance *ins, Runtime *runtime, s32 daemon);

    s32 (*get_jvm_state)(MiniJVM *jvm);
};

typedef struct _ShortCut {
    //java.lang.String
    FieldInfo *string_offset;
    FieldInfo *string_count;
    FieldInfo *string_value;
    FieldInfo *string_hash;
    //java.lang.StringBuilder
    FieldInfo *stringbuilder_value;
    FieldInfo *stringbuilder_count;
    //java.lang.Thread
    FieldInfo *thread_name;
    FieldInfo *thread_stackFrame;
    //java.lang.Class
    FieldInfo *class_classHandle;
    FieldInfo *class_classLoader;

    //
    FieldInfo *stacktrace_declaringClass;
    FieldInfo *stacktrace_methodName;
    FieldInfo *stacktrace_fileName;
    FieldInfo *stacktrace_lineNumber;
    FieldInfo *stacktrace_parent;
    FieldInfo *stacktrace_declaringClazz;

    //
    FieldInfo *throwable_detailMessage;

    //
    FieldInfo *dmo_memAddr;
    FieldInfo *dmo_length;
    FieldInfo *dmo_desc;

    FieldInfo *reflm_methodId;

    //for boxing and unboxing
    FieldInfo *boolean_value;
    FieldInfo *byte_value;
    FieldInfo *short_value;
    FieldInfo *character_value;
    FieldInfo *int_value;
    FieldInfo *long_value;
    FieldInfo *float_value;
    FieldInfo *double_value;
    JClass *booleanclass;
    JClass *byteclass;
    JClass *shortclass;
    JClass *characterclass;
    JClass *intclass;
    JClass *longclass;
    JClass *floatclass;
    JClass *doubleclass;
    MethodInfo *boolean_valueOf;
    MethodInfo *byte_valueOf;
    MethodInfo *short_valueOf;
    MethodInfo *character_valueOf;
    MethodInfo *int_valueOf;
    MethodInfo *long_valueOf;
    MethodInfo *float_valueOf;
    MethodInfo *double_valueOf;

    //
    MethodInfo *launcher_loadClass;
    //
    MethodInfo *launcher_getSystemClassLoader;
    //
    MethodInfo *reference_vmEnqueneReference;
    FieldInfo *reference_target;
    JClass *weakreference;
    //
    //
    JClass *array_classes[DATATYPE_COUNT];
} ShortCut;


/* Java object monitor state (design: ai/object-header-threadlock-owned-chain-design.md).
 * Flat OS mutex held ONCE across the whole synchronized region; java
 * re-entry is recursion_count only. The owner chain is an intrusive
 * doubly-linked list on JavaThreadInfo so a force-stopped thread can
 * release every monitor it still owns. The owner pointer is atomic.
 * metadata_lock protects waiter counts and JDWP snapshots. */
struct _ThreadLock {
    cnd_t thread_cond;
    mtx_t mutex_lock; //held once per synchronized region (non-recursive)
    u8 cond_ready; //object monitors create their condition on first wait

    JavaThreadInfo *owner_thread; //current owner (NULL when free/waiting)
    u32 recursion_count; //java re-entry depth
    u32 identity_hash; //immutable after the monitor is published

    MemoryBlock *object; //reverse pointer: held/waiting/entering GC root

    ThreadLock *owner_prev; //intrusive owner chain
    ThreadLock *owner_next;

    u32 enter_waiter_count; //threads blocked in monitorenter
    u32 wait_waiter_count; //threads parked in Object.wait()
    spinlock_t metadata_lock; //never block on mutex_lock while holding it
};

typedef struct _SlowCallProfile {
    ArrayList *stack_cache;
    spinlock_t lock;
    s32 cache_limit;
    Hashtable *class_by_id;
    Hashtable *method_by_id;
    u16 next_class_id;
} SlowCallProfile;

typedef struct _SlowCallNodeRec {
    u32 node_id;
    u32 parent_node_id;
    u32 method_id;
    u32 flags;
    s64 total_ns;
    s64 self_ns;
} SlowCallNodeRec;

typedef struct _SlowCallSnapshot {
    ByteBuf *payload;
    u64 ts_ms;
    s64 spent_ns;
    u32 root_method_id;
    u32 node_count;
} SlowCallSnapshot;

struct _SlowCallTraceCtx {
    Runtime *root_runtime;
    MethodInfo *root_method;
    s64 threshold_ns;
    s64 start_ns;
    u32 next_node_id;
    u32 node_used;
    u32 node_cap;
    SlowCallNodeRec *nodes;
};

//======================= Jvm =============================
struct _MiniJVM {
    PeerClassLoader *boot_classloader;
    ArrayList *classloaders;
    spinlock_t lock_cloader;
    s32 last_dispatch_id; // protected by lock_cloader

    Hashtable *table_jstring_const; //for cache same string

    ThreadLock threadlock;
    u32 vm_share_depth; //recursive acquisition count; guarded by threadlock.mutex_lock
    u8 gc_class_gate; //guarded by threadlock.mutex_lock; blocks class load/init while GC owns the world
    spinlock_t monitor_create_lock; //guards lazy ThreadLock creation (objects)

    Utf8String *startup_dir;

    ArrayList *native_libs;
    ArrayList *thread_list; //all thread
    Hashtable *sys_prop;

    GcCollector *collector;
    Instance *out_of_memory_error; //preallocated: allocation failure cannot allocate its exception
    ArrayList *shutdown_hook; //shutdown hook ,it contains thread instance
    c8 *gc_backend; //NULL defaults to immix. Only immix-move enables relocation

    ShortCut shortcut;

    JdwpServer *jdwpserver;
    s32 jdwp_enable; // 0:disable java debug , 1:enable java debug and disable jit
    s32 jdwp_suspend_on_start;
    s32 jdwp_port;
    s64 max_heap_size; //current adaptive soft limit for Java objects
    s64 max_vm_memory; //final safety ceiling (0 derives as 4 * Xmx)
    s32 heap_overload_percent;
    s64 garbage_collect_period_ms;

    JniEnv *env;

    s32 jvm_state;
#if _JVM_DEBUG_SLOW_CALL_PROFILE
    SlowCallProfile slow_call_profile;
#endif
    s32 jdwp_clients; // Atomic snapshot of the JDWP server's client count.
    const c8 *jdwp_host; // optional bind address, read during jvm_init
};


c8 *getMajorVersionString(u16 major_number);

MiniJVM *jvm_create();

s32 jvm_init(MiniJVM *jvm, c8 *p_bootclasspath, c8 *p_classpath);

void jvm_destroy(MiniJVM *jvm);

void thread_boundle(Runtime *runtime);

void thread_unboundle(Runtime *runtime);

void print_exception(Runtime *runtime);

s32 call_main(MiniJVM *jvm, c8 *p_mainclass, ArrayList *java_para);

s32 call_method(MiniJVM *jvm, c8 *p_classname, c8 *p_methodname, c8 *p_methoddesc, Runtime *p_runtime);

s32 execute_method_impl(MethodInfo *method, Runtime *runtime);
s32 jit_synchronized_entry(Runtime *runtime, JClass *unused);

s32 execute_method(MethodInfo *method, Runtime *runtime);

s32 get_jvm_state(MiniJVM *jvm);

void set_jvm_state(MiniJVM *jvm, s32 state);

//=======================   =============================

void _class_bootstrap_methods_destroy(JClass *clazz);

void _convert_2_runtime_visible_annotations(AttributeInfo *attr, JClass *clazz);

void _class_annotations_destroy(JClass *clazz);

#ifdef __cplusplus
}
#endif


#endif
