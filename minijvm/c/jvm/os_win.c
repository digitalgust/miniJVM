//
// Created by Admin on 2024/5/11.
//
#include "jvm.h"
#include "jvm_util.h"

#if defined(__JVM_OS_MINGW__) || defined(__JVM_OS_CYGWIN__) || defined(__JVM_OS_VS__)

#include <WinSock2.h>
#include <Ws2tcpip.h>
#include <wspiapi.h>
#include <io.h>

#if __JVM_OS_VS__
#include "../utils/dirent_win.h"
#include "../utils/tinycthread.h"
#include <direct.h>
#include <io.h>
#endif

#include <windows.h>
#include <wchar.h>
#include <direct.h>
#include <io.h>

#if defined(__JVM_OS_MINGW__) || defined(__JVM_OS_VS__)
s32 os_socket_available(s32 fd) {
    u_long bytes_available = 0;
    if (fd >= 0 && ioctlsocket(fd, FIONREAD, &bytes_available) == 0) {
        return (s32) bytes_available;
    }
    return 0;
}
#endif

static inline wchar_t *mini_utf8_to_wide(const char *text) {
    int count;
    wchar_t *wide;
    if (!text) { errno = EINVAL; return NULL; }
    count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
    if (!count) { errno = EINVAL; return NULL; }
    wide = (wchar_t *) malloc((size_t) count * sizeof(wchar_t));
    if (!wide) { errno = ENOMEM; return NULL; }
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, count)) {
        free(wide); errno = EINVAL; return NULL;
    }
    return wide;
}

static inline char *mini_wide_to_utf8(const wchar_t *wide) {
    int count = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
    char *text = count ? (char *) malloc((size_t) count) : NULL;
    if (text && !WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, count, NULL, NULL)) {
        free(text); text = NULL;
    }
    return text;
}

/* Resolve relative paths and dot segments before adding the extended-path prefix.
 * Short paths retain normal Win32 semantics; explicit device/extended paths are preserved. */
static inline wchar_t *mini_win_path(const char *utf8) {
    wchar_t *input = mini_utf8_to_wide(utf8), *absolute, *extended;
    DWORD count, length;
    size_t i, size;
    if (!input) return NULL;
    if (!input[0]) { free(input); errno = ENOENT; return NULL; }
    for (i = 0; input[i]; i++) if (input[i] == L'/') input[i] = L'\\';
    if (!wcsncmp(input, L"\\\\?\\", 4) || !wcsncmp(input, L"\\\\.\\", 4)) return input;
    count = GetFullPathNameW(input, 0, NULL, NULL);
    absolute = count ? (wchar_t *) malloc((size_t) count * sizeof(wchar_t)) : NULL;
    length = absolute ? GetFullPathNameW(input, count, absolute, NULL) : 0;
    free(input);
    if (!length || length >= count) { free(absolute); errno = EINVAL; return NULL; }
    /* Directory creation traditionally hits MAX_PATH before file creation does. */
    if (length < 248) return absolute;
    size = (size_t) length + 9;
    extended = (wchar_t *) malloc(size * sizeof(wchar_t));
    if (!extended) { free(absolute); errno = ENOMEM; return NULL; }
    if (!wcsncmp(absolute, L"\\\\", 2)) {
        wcscpy(extended, L"\\\\?\\UNC\\");
        wcscat(extended, absolute + 2);
    } else {
        wcscpy(extended, L"\\\\?\\");
        wcscat(extended, absolute);
    }
    free(absolute);
    return extended;
}

FILE *mini_fs_fopen(const char *path, const char *mode) {
    wchar_t *p = mini_win_path(path), *m = mini_utf8_to_wide(mode);
    FILE *file = p && m ? _wfopen(p, m) : NULL;
    free(p); free(m); return file;
}
int mini_fs_stat(const char *path, MiniFileStat *info) {
    wchar_t *p = mini_win_path(path);
    int result = p ? _wstat64(p, info) : -1;
    free(p); return result;
}
int mini_fs_mkdir(const char *path) {
    wchar_t *p = mini_win_path(path);
    int result = p ? _wmkdir(p) : -1;
    free(p); return result;
}
int mini_fs_chmod(const char *path, int mode) {
    wchar_t *p = mini_win_path(path);
    int result = p ? _wchmod(p, mode) : -1;
    free(p); return result;
}
int mini_fs_rename(const char *old_path, const char *new_path) {
    wchar_t *a = mini_win_path(old_path), *b = mini_win_path(new_path);
    int result = a && b ? _wrename(a, b) : -1;
    free(a); free(b); return result;
}
int mini_fs_remove(const char *path) {
    wchar_t *p = mini_win_path(path);
    int result = -1;
    if (p) {
        DWORD attributes = GetFileAttributesW(p);
        if (attributes != INVALID_FILE_ATTRIBUTES)
            result = attributes & FILE_ATTRIBUTE_DIRECTORY ? _wrmdir(p) : _wremove(p);
    }
    free(p); return result;
}
char *mini_fs_getcwd(void) {
    DWORD count = GetCurrentDirectoryW(0, NULL);
    wchar_t *wide = count ? (wchar_t *) malloc((size_t) count * sizeof(wchar_t)) : NULL;
    DWORD length = wide ? GetCurrentDirectoryW(count, wide) : 0;
    char *text = length && length < count ? mini_wide_to_utf8(wide) : NULL;
    free(wide); return text;
}
char *mini_fs_realpath(const char *path) {
    wchar_t *p = mini_win_path(path), *wide;
    HANDLE handle;
    DWORD count, length;
    char *text = NULL;
    if (!p) return NULL;
    handle = CreateFileW(p, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    free(p);
    if (handle == INVALID_HANDLE_VALUE) return NULL;
    count = GetFinalPathNameByHandleW(handle, NULL, 0, FILE_NAME_NORMALIZED);
    wide = count ? (wchar_t *) malloc(((size_t) count + 1) * sizeof(wchar_t)) : NULL;
    length = wide ? GetFinalPathNameByHandleW(handle, wide, count + 1, FILE_NAME_NORMALIZED) : 0;
    CloseHandle(handle);
    if (length && length <= count) {
        if (!wcsncmp(wide, L"\\\\?\\UNC\\", 8)) {
            memmove(wide + 2, wide + 8, (wcslen(wide + 8) + 1) * sizeof(wchar_t));
            wide[0] = wide[1] = L'\\';
        } else if (!wcsncmp(wide, L"\\\\?\\", 4)) {
            memmove(wide, wide + 4, (wcslen(wide + 4) + 1) * sizeof(wchar_t));
        }
        text = mini_wide_to_utf8(wide);
    }
    free(wide); return text;
}

struct MiniDirectory {
    HANDLE handle;
    WIN32_FIND_DATAW entry;
    int first;
};
MiniDirectory *mini_fs_opendir(const char *path) {
    wchar_t *p = mini_win_path(path), *pattern;
    MiniDirectory *dir;
    size_t size;
    if (!p) return NULL;
    size = wcslen(p);
    pattern = (wchar_t *) malloc((size + 3) * sizeof(wchar_t));
    dir = (MiniDirectory *) malloc(sizeof(MiniDirectory));
    if (!pattern || !dir) { free(pattern); free(dir); free(p); return NULL; }
    wcscpy(pattern, p); free(p);
    if (size && pattern[size - 1] != L'\\') pattern[size++] = L'\\';
    pattern[size++] = L'*'; pattern[size] = 0;
    dir->handle = FindFirstFileW(pattern, &dir->entry);
    free(pattern);
    if (dir->handle == INVALID_HANDLE_VALUE) { free(dir); return NULL; }
    dir->first = 1; return dir;
}
/* Caller frees each returned UTF-8 name. */
char *mini_fs_readdir(MiniDirectory *dir) {
    if (!dir->first && !FindNextFileW(dir->handle, &dir->entry)) return NULL;
    dir->first = 0;
    return mini_wide_to_utf8(dir->entry.cFileName);
}
void mini_fs_closedir(MiniDirectory *dir) {
    FindClose(dir->handle); free(dir);
}

#pragma comment(lib, "Ws2_32.lib")

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <dbghelp.h>

#pragma comment(lib, "Dbghelp.lib")

#include <rpc.h>
#include <rpcdce.h>

extern void _on_jvm_sig_print(s32 no);

typedef DWORD(WINAPI *PFN_SymSetOptions)(DWORD SymOptions);
typedef BOOL(WINAPI *PFN_SymInitialize)(HANDLE hProcess, PCSTR UserSearchPath, BOOL fInvadeProcess);
typedef BOOL(WINAPI *PFN_SymFromAddr)(HANDLE hProcess, DWORD64 Address, PDWORD64 Displacement, PSYMBOL_INFO Symbol);
typedef BOOL(WINAPI *PFN_MiniDumpWriteDump)(HANDLE hProcess, DWORD ProcessId, HANDLE hFile, MINIDUMP_TYPE DumpType,
                                            PMINIDUMP_EXCEPTION_INFORMATION ExceptionParam,
                                            PMINIDUMP_USER_STREAM_INFORMATION UserStreamParam,
                                            PMINIDUMP_CALLBACK_INFORMATION CallbackParam);

static HMODULE g_dbghelp_module = NULL;

static HMODULE _load_dbghelp_module() {
    if (!g_dbghelp_module) {
        g_dbghelp_module = LoadLibraryA("Dbghelp.dll");
    }
    return g_dbghelp_module;
}

static void _print_native_stack_win() {
    HMODULE dbghelp = _load_dbghelp_module();
    PFN_SymSetOptions pSymSetOptions = dbghelp ? (PFN_SymSetOptions) GetProcAddress(dbghelp, "SymSetOptions") : NULL;
    PFN_SymInitialize pSymInitialize = dbghelp ? (PFN_SymInitialize) GetProcAddress(dbghelp, "SymInitialize") : NULL;
    PFN_SymFromAddr pSymFromAddr = dbghelp ? (PFN_SymFromAddr) GetProcAddress(dbghelp, "SymFromAddr") : NULL;
    HANDLE process = GetCurrentProcess();
    if (pSymSetOptions) pSymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
    if (pSymInitialize) pSymInitialize(process, NULL, TRUE);

    void *frames[64] = {0};
    USHORT frame_count = CaptureStackBackTrace(0, 64, frames, NULL);
    jvm_printf("[NATIVE]stack frame count=%u\n", (unsigned) frame_count);

    SYMBOL_INFO *symbol = (SYMBOL_INFO *) calloc(1, sizeof(SYMBOL_INFO) + 256);
    if (!symbol) {
        jvm_printf("[NATIVE]alloc SYMBOL_INFO failed\n");
        return;
    }
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 255;

    for (USHORT i = 0; i < frame_count; i++) {
        DWORD64 address = (DWORD64) (uintptr_t) frames[i];
        DWORD64 displacement = 0;
        if (pSymFromAddr && pSymFromAddr(process, address, &displacement, symbol)) {
            jvm_printf("[NATIVE][%02u] %s + 0x%llx (0x%llx)\n",
                       (unsigned) i, symbol->Name, (unsigned long long) displacement, (unsigned long long) address);
        } else {
            jvm_printf("[NATIVE][%02u] 0x%llx\n", (unsigned) i, (unsigned long long) address);
        }
    }
    free(symbol);
}

static void _write_minidump_win(EXCEPTION_POINTERS *ep) {
    HMODULE dbghelp = _load_dbghelp_module();
    PFN_MiniDumpWriteDump pMiniDumpWriteDump = dbghelp ? (PFN_MiniDumpWriteDump) GetProcAddress(dbghelp, "MiniDumpWriteDump") : NULL;
    if (!pMiniDumpWriteDump) {
        jvm_printf("[NATIVE]MiniDumpWriteDump not available in Dbghelp.dll\n");
        return;
    }

    HANDLE process = GetCurrentProcess();
    DWORD pid = GetCurrentProcessId();
    SYSTEMTIME st;
    GetLocalTime(&st);
    char dump_path[MAX_PATH] = {0};
    snprintf(dump_path, sizeof(dump_path), "jvm_crash_%04d%02d%02d_%02d%02d%02d.dmp",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    HANDLE file = CreateFileA(dump_path, GENERIC_WRITE, FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        jvm_printf("[NATIVE]create minidump file failed err=%lu\n", GetLastError());
        return;
    }

    MINIDUMP_EXCEPTION_INFORMATION mei;
    mei.ThreadId = GetCurrentThreadId();
    mei.ExceptionPointers = ep;
    mei.ClientPointers = FALSE;
    BOOL ok = pMiniDumpWriteDump(process, pid, file, MiniDumpWithIndirectlyReferencedMemory, &mei, NULL, NULL);
    CloseHandle(file);
    if (ok) {
        jvm_printf("[NATIVE]minidump written: %s\n", dump_path);
    } else {
        jvm_printf("[NATIVE]MiniDumpWriteDump failed err=%lu\n", GetLastError());
    }
}

static LONG WINAPI _on_jvm_unhandled_exception(EXCEPTION_POINTERS *ep) {
    if (ep && ep->ExceptionRecord) {
        jvm_printf("[NATIVE]Unhandled exception code=0x%08lx addr=%p flags=0x%08lx\n",
                   ep->ExceptionRecord->ExceptionCode,
                   ep->ExceptionRecord->ExceptionAddress,
                   ep->ExceptionRecord->ExceptionFlags);
    } else {
        jvm_printf("[NATIVE]Unhandled exception (no exception record)\n");
    }
    _print_native_stack_win();
    _write_minidump_win(ep);
    _on_jvm_sig_print(SIGSEGV);
    fflush(stderr);
    fflush(stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}

void os_setup_crash_handler() {
    SetUnhandledExceptionFilter(_on_jvm_unhandled_exception);
}

#if __JVM_OS_MINGW__

#ifndef AI_ALL
#define    AI_ALL        0x00000100
#endif

s32 conv_utf8_2_platform_encoding(ByteBuf *dst, Utf8String *src);

s32 conv_platform_encoding_2_utf8(Utf8String *dst, const c8 *src);

/*--------------------------------------------------------------------------------------

    By Marco Ladino - mladinox.. jan/2016


    MinGW 3.45 thru 4.5 versions, don't have the socket functions:

    --> inet_ntop(..)
    --> inet_pton(..)

    But with this adapted code using the original functions from FreeBSD,
    one can to use it in the C/C++ Applications, without problem..!

    This implementation, include tests for IPV4 and IPV6 addresses,
    and is full C/C++ compatible..

--------------------------------------------------------------------------------------*/


/*
 * Copy src to string dst of size siz.  At most siz-1 characters
 * will be copied.  Always NUL terminates (unless siz == 0).
 * Returns strlen(src); if retval >= siz, truncation occurred.
 */
size_t strlcpy(c8 *dst, const c8 *src, size_t siz) {
    c8 *d = dst;
    const c8 *s = src;
    size_t n = siz;

    /* Copy as many bytes as will fit */
    if (n != 0) {
        while (--n != 0) {
            if ((*d++ = *s++) == '\0')
                break;
        }
    }

    /* Not enough room in dst, add NUL and traverse rest of src */
    if (n == 0) {
        if (siz != 0)
            *d = '\0'; /* NUL-terminate dst */
        while (*s++);
    }

    return (s - src - 1); /* count does not include NUL */
}


#include <Ws2tcpip.h>
#include <stdio.h>


//------------------------------------------------------------------------------------
//                              Network
//------------------------------------------------------------------------------------

#ifndef InetNtopA

/*%
 * WARNING: Don't even consider trying to compile this on a system where
 * sizeof(int) < 4.  sizeof(int) > 4 is fine; all the world's not a VAX.
 */

static c8 *inet_ntop4(const u8 *src, c8 *dst, socklen_t size);

static c8 *inet_ntop6(const u8 *src, c8 *dst, socklen_t size);

/* char *
 * inet_ntop(af, src, dst, size)
 *	convert a network format address to presentation format.
 * return:
 *	pointer to presentation format address (`dst'), or NULL (see errno).
 * author:
 *	Paul Vixie, 1996.
 */
c8 *inet_ntop(s32 af, const void *src, c8 *dst, socklen_t size) {
    switch (af) {
        case AF_INET:
            return (inet_ntop4((const u8 *) src, dst, size));
        case AF_INET6:
            return (inet_ntop6((const u8 *) src, dst, size));
        default:
            return (NULL);
    }
    /* NOTREACHED */
}

/* const char *
 * inet_ntop4(src, dst, size)
 *	format an IPv4 address
 * return:
 *	`dst' (as a const)
 * notes:
 *	(1) uses no statics
 *	(2) takes a u_char* not an in_addr as input
 * author:
 *	Paul Vixie, 1996.
 */
static c8 *inet_ntop4(const u8 *src, c8 *dst, socklen_t size) {
    static const c8 fmt[] = "%u.%u.%u.%u";
    c8 tmp[sizeof "255.255.255.255"];
    s32 l;

    l = snprintf(tmp, sizeof(tmp), fmt, src[0], src[1], src[2], src[3]);
    if (l <= 0 || (socklen_t) l >= size) {
        return (NULL);
    }
    strlcpy(dst, tmp, size);
    return (dst);
}

/* const char *
 * inet_ntop6(src, dst, size)
 *	convert IPv6 binary address into presentation (printable) format
 * author:
 *	Paul Vixie, 1996.
 */
static c8 *inet_ntop6(const u8 *src, c8 *dst, socklen_t size) {
    /*
     * Note that int32_t and int16_t need only be "at least" large enough
     * to contain a value of the specified size.  On some systems, like
     * Crays, there is no such thing as an integer variable with 16 bits.
     * Keep this in mind if you think this function should have been coded
     * to use pointer overlays.  All the world's not a VAX.
     */
    c8 tmp[sizeof "ffff:ffff:ffff:ffff:ffff:ffff:255.255.255.255"], *tp;
    struct {
        s32 base, len;
    } best, cur;
#define NS_IN6ADDRSZ    16
#define NS_INT16SZ    2
    u_int words[NS_IN6ADDRSZ / NS_INT16SZ];
    s32 i;

    /*
     * Preprocess:
     *	Copy the input (bytewise) array into a wordwise array.
     *	Find the longest run of 0x00's in src[] for :: shorthanding.
     */
    memset(words, '\0', sizeof words);
    for (i = 0; i < NS_IN6ADDRSZ; i++)
        words[i / 2] |= (src[i] << ((1 - (i % 2)) << 3));
    best.base = -1;
    best.len = 0;
    cur.base = -1;
    cur.len = 0;
    for (i = 0; i < (NS_IN6ADDRSZ / NS_INT16SZ); i++) {
        if (words[i] == 0) {
            if (cur.base == -1)
                cur.base = i, cur.len = 1;
            else
                cur.len++;
        } else {
            if (cur.base != -1) {
                if (best.base == -1 || cur.len > best.len)
                    best = cur;
                cur.base = -1;
            }
        }
    }
    if (cur.base != -1) {
        if (best.base == -1 || cur.len > best.len)
            best = cur;
    }
    if (best.base != -1 && best.len < 2)
        best.base = -1;

    /*
     * Format the result.
     */
    tp = tmp;
    for (i = 0; i < (NS_IN6ADDRSZ / NS_INT16SZ); i++) {
        /* Are we inside the best run of 0x00's? */
        if (best.base != -1 && i >= best.base &&
            i < (best.base + best.len)) {
            if (i == best.base)
                *tp++ = ':';
            continue;
        }
        /* Are we following an initial run of 0x00's or any real hex? */
        if (i != 0)
            *tp++ = ':';
        /* Is this address an encapsulated IPv4? */
        if (i == 6 && best.base == 0 && (best.len == 6 ||
                                         (best.len == 7 && words[7] != 0x0001) ||
                                         (best.len == 5 && words[5] == 0xffff))) {
            if (!inet_ntop4(src + 12, tp, sizeof tmp - (tp - tmp)))
                return (NULL);
            tp += strlen(tp);
            break;
        }
        tp += sprintf(tp, "%x", words[i]);
    }
    /* Was it a trailing run of 0x00's? */
    if (best.base != -1 && (best.base + best.len) ==
        (NS_IN6ADDRSZ / NS_INT16SZ))
        *tp++ = ':';
    *tp++ = '\0';

    /*
     * Check for overflow, copy, and we're done.
     */
    if ((socklen_t) (tp - tmp) > size) {
        return (NULL);
    }
    strcpy(dst, tmp);
    return (dst);
}

#endif  //#ifndef InetNtopA

#ifndef InetPtonA

/*%
 * WARNING: Don't even consider trying to compile this on a system where
 * sizeof(int) < 4.  sizeof(int) > 4 is fine; all the world's not a VAX.
 */

static s32 inet_pton4(const c8 *src, u_char *dst);

static s32 inet_pton6(const c8 *src, u_char *dst);

/* int
 * inet_pton(af, src, dst)
 *	convert from presentation format (which usually means ASCII printable)
 *	to network format (which is usually some kind of binary format).
 * return:
 *	1 if the address was valid for the specified address family
 *	0 if the address wasn't valid (`dst' is untouched in this case)
 *	-1 if some other error occurred (`dst' is untouched in this case, too)
 * author:
 *	Paul Vixie, 1996.
 */
s32 inet_pton(s32 af, const c8 *src, void *dst) {
    switch (af) {
        case AF_INET:
            return (inet_pton4(src, (u8 *) dst));
        case AF_INET6:
            return (inet_pton6(src, (u8 *) dst));
        default:
            return (-1);
    }
    /* NOTREACHED */
}

/* int
 * inet_pton4(src, dst)
 *	like inet_aton() but without all the hexadecimal and shorthand.
 * return:
 *	1 if `src' is a valid dotted quad, else 0.
 * notice:
 *	does not touch `dst' unless it's returning 1.
 * author:
 *	Paul Vixie, 1996.
 */
static s32 inet_pton4(const c8 *src, u_char *dst) {
    static const c8 digits[] = "0123456789";
    s32 saw_digit, octets, ch;
#define NS_INADDRSZ    4
    u_char tmp[NS_INADDRSZ], *tp;

    saw_digit = 0;
    octets = 0;
    *(tp = tmp) = 0;
    while ((ch = *src++) != '\0') {
        const c8 *pch;

        if ((pch = strchr(digits, ch)) != NULL) {
            u_int uiNew = *tp * 10 + (pch - digits);

            if (saw_digit && *tp == 0)
                return (0);
            if (uiNew > 255)
                return (0);
            *tp = uiNew;
            if (!saw_digit) {
                if (++octets > 4)
                    return (0);
                saw_digit = 1;
            }
        } else if (ch == '.' && saw_digit) {
            if (octets == 4)
                return (0);
            *++tp = 0;
            saw_digit = 0;
        } else
            return (0);
    }
    if (octets < 4)
        return (0);
    memcpy(dst, tmp, NS_INADDRSZ);
    return (1);
}

/* int
 * inet_pton6(src, dst)
 *	convert presentation level address to network order binary form.
 * return:
 *	1 if `src' is a valid [RFC1884 2.2] address, else 0.
 * notice:
 *	(1) does not touch `dst' unless it's returning 1.
 *	(2) :: in a full address is silently ignored.
 * credit:
 *	inspired by Mark Andrews.
 * author:
 *	Paul Vixie, 1996.
 */
static s32 inet_pton6(const c8 *src, u_char *dst) {
    static const c8 xdigits_l[] = "0123456789abcdef",
            xdigits_u[] = "0123456789ABCDEF";
#define NS_IN6ADDRSZ    16
#define NS_INT16SZ    2
    u_char tmp[NS_IN6ADDRSZ], *tp, *endp, *colonp;
    const c8 *xdigits, *curtok;
    s32 ch, seen_xdigits;
    u_int val;

    memset((tp = tmp), '\0', NS_IN6ADDRSZ);
    endp = tp + NS_IN6ADDRSZ;
    colonp = NULL;
    /* Leading :: requires some special handling. */
    if (*src == ':')
        if (*++src != ':')
            return (0);
    curtok = src;
    seen_xdigits = 0;
    val = 0;
    while ((ch = *src++) != '\0') {
        const c8 *pch;

        if ((pch = strchr((xdigits = xdigits_l), ch)) == NULL)
            pch = strchr((xdigits = xdigits_u), ch);
        if (pch != NULL) {
            val <<= 4;
            val |= (pch - xdigits);
            if (++seen_xdigits > 4)
                return (0);
            continue;
        }
        if (ch == ':') {
            curtok = src;
            if (!seen_xdigits) {
                if (colonp)
                    return (0);
                colonp = tp;
                continue;
            } else if (*src == '\0') {
                return (0);
            }
            if (tp + NS_INT16SZ > endp)
                return (0);
            *tp++ = (u_char) (val >> 8) & 0xff;
            *tp++ = (u_char) val & 0xff;
            seen_xdigits = 0;
            val = 0;
            continue;
        }
        if (ch == '.' && ((tp + NS_INADDRSZ) <= endp) &&
            inet_pton4(curtok, tp) > 0) {
            tp += NS_INADDRSZ;
            seen_xdigits = 0;
            break; /*%< '\\0' was seen by inet_pton4(). */
        }
        return (0);
    }
    if (seen_xdigits) {
        if (tp + NS_INT16SZ > endp)
            return (0);
        *tp++ = (u_char) (val >> 8) & 0xff;
        *tp++ = (u_char) val & 0xff;
    }
    if (colonp != NULL) {
        /*
         * Since some memmove()'s erroneously fail to handle
         * overlapping regions, we'll do the shift by hand.
         */
        const s32 n = tp - colonp;
        s32 i;

        if (tp == endp)
            return (0);
        for (i = 1; i <= n; i++) {
            endp[-i] = colonp[n - i];
            colonp[n - i] = 0;
        }
        tp = endp;
    }
    if (tp != endp)
        return (0);
    memcpy(dst, tmp, NS_IN6ADDRSZ);
    return (1);
}

#endif  //#ifndef InetPtonA

/*------------------------------------------
    MAIN  -  tester
--------------------------------------------
    by Marco Ladino - mladinox
------------------------------------------*/
//int main()
//{
//    in_addr ipv4_address;
//    in_addr6 ipv6_address;
//    char strIP[128];
//    char *pBytes=0;
//    int i=0;
//
//    //ipv4 addresses..
//    pBytes = (char *)&ipv4_address;
//    inet_pton_2( AF_INET, "127.0.0.1", &ipv4_address); //31.175.162.251
//    printf("inet_pton=(ipv4) -> %02x, %02x, %02x, %02x\n", pBytes[0],pBytes[1],pBytes[2],pBytes[3]);
//    inet_ntop_2(AF_INET,&ipv4_address, strIP, INET_ADDRSTRLEN);
//    printf("inet_ntop=(ipv4) -> %s\n", strIP);
//
//    //ipv6 addresses..
//    pBytes = (char *)&ipv6_address;
//    inet_pton_2( AF_INET6, "2001:DB8:CAFE:0:beef:800:200C:417A", &ipv6_address); //2001:DB8:0:0:8:800:200C:417A  fe80:cafe:250:8dff:fecb:e3dc:beef
//    printf("inet_pton=(ipv6) -> ");
//    for (i=0;i<16;i++)
//    {
//        printf("%02x ",pBytes[i]);
//    }
//    printf("\n");
//    inet_ntop_2(AF_INET6,&ipv6_address, strIP, INET6_ADDRSTRLEN);
//    printf("inet_ntop=(ipv6) -> %s\n", strIP);
//
//
//
//    return 0;
//
//}

#endif  //#if __JVM_OS_MINGW__


void get_last_error(Utf8String *error_msg) {
    DWORD errorCode = GetLastError(); // 假设之前调用了某个API并发生了错误
    LPSTR errorMessage = NULL;
    DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER |
                  FORMAT_MESSAGE_FROM_SYSTEM |
                  FORMAT_MESSAGE_IGNORE_INSERTS;

    if (FormatMessageA(flags, NULL, errorCode, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                       (LPSTR) &errorMessage, 0, NULL) != 0) {
        printf("Error code %d: %s\n", (int) errorCode, errorMessage);
        if (error_msg)utf8_append_c(error_msg, errorMessage);
        LocalFree(errorMessage); // 使用完毕后释放由FormatMessage分配的内存
    } else {
        printf("Failed to get error message for error code %d\n", (int) errorCode);
    }
}

/**
 * implement clock_gettime windows version same as linux
 * @param tv
 * @return
 */
//s32 clock_gettime(s32, struct timespec *tv) {
//    static int initialized = 0;
//    static LARGE_INTEGER freq, startCount;
//    static struct timespec tv_start;
//    LARGE_INTEGER curCount;
//    time_t sec_part;
//    s64 nsec_part;
//
//    if (!initialized) {
//        QueryPerformanceFrequency(&freq);
//        QueryPerformanceCounter(&startCount);
//        timespec_get(&tv_start, TIME_UTC);
//        initialized = 1;
//    }
//
//    QueryPerformanceCounter(&curCount);
//
//    curCount.QuadPart -= startCount.QuadPart;
//    sec_part = curCount.QuadPart / freq.QuadPart;
//    nsec_part = (s64) ((curCount.QuadPart - (sec_part * freq.QuadPart))
//                        * 1000000000UL / freq.QuadPart);
//
//    tv->tv_sec = tv_start.tv_sec + sec_part;
//    tv->tv_nsec = tv_start.tv_nsec + nsec_part;
//    if (tv->tv_nsec >= 1000000000UL) {
//        tv->tv_sec += 1;
//        tv->tv_nsec -= 1000000000UL;
//    }
//    return 0;
//}

void makePipe(HANDLE p[2], Runtime *runtime) {
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = 1;
    sa.lpSecurityDescriptor = 0;

    s32 success = CreatePipe(p, p + 1, &sa, 0);
    if (!success) {
        exception_throw(JVM_EXCEPTION_IO, runtime, NULL);
    }
}

s32 descriptor(HANDLE h, Runtime *runtime) {
    s32 fd = _open_osfhandle((intptr_t) (h), 0);

    return fd;
}


s32 os_execute(Runtime *runtime, Instance *jstrArr, Instance *jlongArr, ArrayList *cstrList, const c8 *cmd) {
    HANDLE in[] = {0, 0};
    HANDLE out[] = {0, 0};
    HANDLE err[] = {0, 0};

    makePipe(in, runtime);
    SetHandleInformation(in[0], HANDLE_FLAG_INHERIT, 0);
    s32 inDescriptor = descriptor(in[0], runtime);
    if (inDescriptor < 0) {
        exception_throw(JVM_EXCEPTION_IO, runtime, NULL);
        return RUNTIME_STATUS_EXCEPTION;
    }
    jarray_set_field(jlongArr, 2, inDescriptor);
    makePipe(out, runtime);
    SetHandleInformation(out[1], HANDLE_FLAG_INHERIT, 0);
    s32 outDescriptor = descriptor(out[1], runtime);
    if (outDescriptor < 0) {
        exception_throw(JVM_EXCEPTION_IO, runtime, NULL);
        return RUNTIME_STATUS_EXCEPTION;
    }
    jarray_set_field(jlongArr, 3, outDescriptor);
    makePipe(err, runtime);
    SetHandleInformation(err[0], HANDLE_FLAG_INHERIT, 0);
    s32 errDescriptor = descriptor(err[0], runtime);
    if (errDescriptor < 0) {
        exception_throw(JVM_EXCEPTION_IO, runtime, NULL);
        return RUNTIME_STATUS_EXCEPTION;
    }
    jarray_set_field(jlongArr, 4, errDescriptor);

    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));

    STARTUPINFOA si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = in[1];
    si.hStdInput = out[0];
    si.hStdError = err[1];

    c8 *app = cstrList && cstrList->length > 0 ? arraylist_get_value(cstrList, 0) : NULL;
    BOOL success = CreateProcessA(app,
                                  (LPSTR) (cmd),
                                  0,
                                  0,
                                  1,
                                  CREATE_NO_WINDOW,
                                  0,
                                  0,
                                  &si,
                                  &pi);


    CloseHandle(in[1]);
    CloseHandle(out[0]);
    CloseHandle(err[1]);

    if (!success) {
        Utf8String *cstr = utf8_create();
        utf8_append_c(cstr, "cmd=");
        utf8_append_c(cstr, cmd ? cmd : "");
        utf8_append_c(cstr, " ");
        get_last_error(cstr);
        exception_throw(JVM_EXCEPTION_IO, runtime, utf8_cstr(cstr));
        utf8_destroy(cstr);
        return RUNTIME_STATUS_EXCEPTION;
    }

    s64 pid = (s64) (intptr_t) (pi.hProcess);
    jarray_set_field(jlongArr, 0, pid);
    s64 tid = (s64) (intptr_t) (pi.hThread);
    jarray_set_field(jlongArr, 1, tid);
    return 0;
}

s32 os_kill_process(s64 pid) {
    TerminateProcess((HANDLE) (intptr_t) pid, 1);
    return 0;
}

s32 os_waitfor_process(Runtime *runtime, s64 pid, s64 tid, s32 *pExitCode) {
    DWORD exitCode;
    WaitForSingleObject((__refer) (intptr_t) (pid), INFINITE);
    BOOL success = GetExitCodeProcess((HANDLE) (intptr_t) (pid), &exitCode);
    if (!success) {
        exception_throw(JVM_EXCEPTION_ILLEGALARGUMENT, runtime, NULL);
        return RUNTIME_STATUS_EXCEPTION;
    }

    CloseHandle((HANDLE) (intptr_t) (pid));
    CloseHandle((HANDLE) (intptr_t) (tid));

    *pExitCode = exitCode;
    return 0;
}

Utf8String *os_get_tmp_dir() {
    Utf8String *tmps = utf8_create();
    c8 buf[1024] = {0};
    DWORD len = GetTempPathA((DWORD) sizeof(buf), buf);
    if (len > 0 && len < (DWORD) sizeof(buf)) {
        conv_platform_encoding_2_utf8(tmps, buf);
    } else {
        utf8_append_c(tmps, "./");
    }
    return tmps;
}


void os_set_file_length(FILE *file, s64 len) {
    long current_pos = ftell(file);
    fseek(file, 0, SEEK_SET);
    _chsize_s(_fileno(file), len);
    fseek(file, current_pos, SEEK_SET);
}

s32 os_mkdir(const c8 *path) {
    return mkdir(path);
}

s32 os_iswin() {
    return 1;
}

s32 os_fileno(FILE *fd) {
    return _fileno(fd);
}

s32 os_append_libname(Utf8String *libname, const c8 *lib) {
    utf8_append_c(libname, "/lib");
    utf8_append_c(libname, lib);
    utf8_append_c(libname, ".dll");
    utf8_replace_c(libname, "//", "/");
    return 0;
}

s32 os_load_lib_and_init(const c8 *libname, Runtime *runtime) {
    //jvm_printf("lib path:%s",libname);
    Utf8String *ulibname = utf8_create_c(libname);
    ByteBuf *platformPath = bytebuf_create(0);
    conv_utf8_2_platform_encoding(platformPath, ulibname);
    HINSTANCE hInstLibrary = LoadLibraryA(platformPath->buf);
    utf8_destroy(ulibname);
    bytebuf_destroy(platformPath);
    if (!hInstLibrary) {
        jvm_printf(STR_JNI_LIB_NOT_FOUND, libname);
    } else {
        jni_fun legacy = (jni_fun) GetProcAddress(hInstLibrary, STR_JNI_ON_LOAD);
        const MiniJVMNativeEntry *entry = (const MiniJVMNativeEntry *)
                GetProcAddress(hInstLibrary, MINI_JVM_NATIVE_GC_SYMBOL);
        const MiniJVMNativeEntry2 *entry2 = (const MiniJVMNativeEntry2 *)
                GetProcAddress(hInstLibrary, MINI_JVM_NATIVE_GC_SYMBOL_V2);
        return native_init_library(runtime->jvm, legacy, entry, entry2);
    }
    return 0;
}



void os_get_lang(Utf8String *buf) {
    const int size = MAX_PATH;
    wchar_t localeName[MAX_PATH];

    if (GetUserDefaultLocaleName(localeName, MAX_PATH)) {
        //使用windows api 把 wchar_t 转 char
        char str[MAX_PATH];
        int result = WideCharToMultiByte(CP_UTF8, 0, localeName, -1, str, size, NULL, NULL);
        if (result == 0) {
            // Handle error
            //printf("WideCharToMultiByte failed with error %d\n", GetLastError());
            return;
        }

        utf8_append_c(buf, str);
        utf8_replace_c(buf, "-", "_");
        s32 i = utf8_indexof_c(buf, "_");
        if (i > 0) {
            utf8_substring(buf, 0, i);
        }
        //printf("language: %s\n", utf8_cstr(buf));
    } else {
        //printf("GetUserDefaultLocaleName failed with error %d\n", GetLastError());
    }
}

/**
 * for windows convert utf8 path string to platform supported encoding ,and save to dst ByteBuf
 */
s32 conv_utf8_2_platform_encoding(ByteBuf *dst, Utf8String *src) {
    // 首先检查输入参数
    if (!dst || !src) {
        return -1;
    }

    // 获取 UTF-8 字符串的长度
    s32 utf8_len = src->length;
    if (utf8_len == 0) {
        bytebuf_expand(dst, 1); // 为 null 终止符分配空间
        dst->buf[0] = 0;
        return 0;
    }

    // 第一步：将 UTF-8 转换为 UTF-16
    s32 utf16_len = MultiByteToWideChar(CP_UTF8, 0, src->data, utf8_len, NULL, 0);
    if (utf16_len == 0) {
        return -1;
    }

    // 分配临时 UTF-16 缓冲区
    wchar_t *utf16_buf = (wchar_t *) jvm_malloc((utf16_len + 1) * sizeof(wchar_t));
    if (!utf16_buf) {
        return -1;
    }

    // 执行 UTF-8 到 UTF-16 的转换
    s32 result = MultiByteToWideChar(CP_UTF8, 0, src->data, utf8_len, utf16_buf, utf16_len);
    if (result == 0) {
        jvm_free(utf16_buf);
        return -1;
    }
    utf16_buf[utf16_len] = 0; // 确保 null 终止

    // 第二步：将 UTF-16 转换为 ANSI/ACP 编码
    s32 ansi_len = WideCharToMultiByte(CP_ACP, 0, utf16_buf, utf16_len, NULL, 0, NULL, NULL);
    if (ansi_len == 0) {
        jvm_free(utf16_buf);
        return -1;
    }

    // 分配目标缓冲区空间
    bytebuf_expand(dst, ansi_len + 1);

    // 执行 UTF-16 到 ANSI/ACP 的转换
    result = WideCharToMultiByte(CP_ACP, 0, utf16_buf, utf16_len, dst->buf, ansi_len, NULL, NULL);
    if (result == 0) {
        jvm_free(utf16_buf);
        return -1;
    }

    // 清理并确保 null 终止
    jvm_free(utf16_buf);
    dst->buf[ansi_len] = 0;

    return ansi_len;
}

s32 conv_platform_encoding_2_utf8(Utf8String *dst, const c8 *src) {
    // Check input parameters
    if (!dst || !src) {
        return -1;
    }

    // Get source string length
    s32 src_len = strlen(src);
    if (src_len == 0) {
        utf8_clear(dst);
        return 0;
    }

    // First convert from platform encoding (ANSI) to UTF-16
    s32 utf16_len = MultiByteToWideChar(CP_ACP, 0, src, src_len, NULL, 0);
    if (utf16_len == 0) {
        return -1;
    }

    // Allocate temporary buffer for UTF-16 string
    wchar_t *utf16_buf = (wchar_t *) jvm_malloc((utf16_len + 1) * sizeof(wchar_t));
    if (!utf16_buf) {
        return -1;
    }

    // Convert to UTF-16
    s32 result = MultiByteToWideChar(CP_ACP, 0, src, src_len, utf16_buf, utf16_len);
    if (result == 0) {
        jvm_free(utf16_buf);
        return -1;
    }
    utf16_buf[utf16_len] = 0; // Ensure null termination

    // Convert from UTF-16 to UTF-8
    s32 utf8_len = WideCharToMultiByte(CP_UTF8, 0, utf16_buf, utf16_len, NULL, 0, NULL, NULL);
    if (utf8_len == 0) {
        jvm_free(utf16_buf);
        return -1;
    }

    // Expand destination buffer and perform conversion
    utf8_expand(dst, utf8_len + 1);
    result = WideCharToMultiByte(CP_UTF8, 0, utf16_buf, utf16_len, dst->data, utf8_len, NULL, NULL);
    if (result == 0) {
        jvm_free(utf16_buf);
        return -1;
    }

    // Clean up and set length
    jvm_free(utf16_buf);
    dst->length = utf8_len;
    dst->data[utf8_len] = 0; // Ensure null termination

    return utf8_len;
}


void os_get_uuid(MiniJVM *jvm, Utf8String *buf) {
    utf8_clear(buf);

    // Get computer name using Windows API
    char deviceId[MAX_COMPUTERNAME_LENGTH + 1] = {0};
    DWORD size = sizeof(deviceId);
    if (!GetComputerNameA(deviceId, &size)) {
        // If GetComputerName fails, use a default value
        strcpy(deviceId, "UNKNOWN");
    }

    // Get system info
    OSVERSIONINFOEXA osvi;
    ZeroMemory(&osvi, sizeof(OSVERSIONINFOEXA));
    osvi.dwOSVersionInfoSize = sizeof(OSVERSIONINFOEXA);
    GetVersionExA((LPOSVERSIONINFOA) &osvi);

    // Get memory info
    MEMORYSTATUSEX memInfo;
    memInfo.dwLength = sizeof(MEMORYSTATUSEX);
    GlobalMemoryStatusEx(&memInfo);

    // Combine all system information
    char sysInfo[512] = {0};
    snprintf(sysInfo, sizeof(sysInfo), "%s|%d.%d|%llu",
             deviceId,
             osvi.dwMajorVersion, osvi.dwMinorVersion,
             memInfo.ullTotalPhys);
    u64 hash0 = 0;
    for (int i = 0; sysInfo[i] != '\0'; i++) {
        hash0 = 31 * hash0 + sysInfo[i];
    }

    // Get absolute path of startup directory
    char absPath[MAX_PATH] = {0};
    if (GetFullPathNameA(utf8_cstr(jvm->startup_dir), MAX_PATH, absPath, NULL) == 0) {
        // If GetFullPathName fails, use the original path
        strcpy(absPath, utf8_cstr(jvm->startup_dir));
    }

    // Combine with startup directory
    char combined[512] = {0};
    snprintf(combined, sizeof(combined), "%s", absPath);

    // Generate hash1 using custom hash1 function
    u64 hash1 = 0;
    for (int i = 0; combined[i] != '\0'; i++) {
        hash1 = 31 * hash1 + combined[i];
    }

    // Format as UUID using the hash1 value
    char uuid[37] = {0};
    snprintf(uuid, sizeof(uuid),
             "%08lx-%04lx-%04lx-%04lx-%012llx",
             hash0 & 0xFFFFFFFF,
             (hash1 >> 48) & 0xFFFF,
             (hash1 >> 32) & 0xFFFF,
             (hash1 >> 16) & 0xFFFF,
             hash0 ^ hash1);

    utf8_append_c(buf, uuid);
}

#endif   //#if defined(__JVM_OS_MINGW__) || defined(__JVM_OS_CYGWIN__) || defined(__JVM_OS_VS__)
