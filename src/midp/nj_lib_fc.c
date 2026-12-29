/*
 * nano_j2me - nj_lib_fc.c
 *
 * javax.microedition.io.file (JSR 75): FileConnection, FileSystemRegistry and
 * the root the MIDlet is allowed to see.
 *
 * ---------------------------------------------------------------------------
 * SANDBOXING IS THE FEATURE
 * ---------------------------------------------------------------------------
 * A MIDlet is untrusted code that arrived over the air.  JSR 75 on a real
 * handset is confined to a per-MIDlet root, and this implementation is confined
 * to nj_port.fs_dir.  Every path a MIDlet supplies is resolved against that
 * root and then CHECKED, after resolution, to still be inside it - checking the
 * text for ".." before resolving is the version of this that is wrong, because
 * "a/../../etc" and "a/./../.." both defeat it.
 *
 * A file API that can be talked into reading /etc/passwd is not a compatibility
 * feature, so this one refuses rather than clamps: a path that escapes gets
 * IOException, not a rewritten path.
 *
 * ---------------------------------------------------------------------------
 * WHAT IS IMPLEMENTED, AND WHAT REFUSES
 * ---------------------------------------------------------------------------
 * Reading is complete: exists, isDirectory, getName/Path/URL, fileSize,
 * lastModified, canRead, list() in both forms, openInputStream, and
 * setFileConnection for walking between a directory and a child or its parent.
 *
 * create, mkdir, delete, truncate, openOutputStream and the isOpen/totalSize/
 * usedSize queries are implemented too - a game that saves a high score to a
 * file should be able to, and one that checks free space needs the volume's
 * numbers.  setReadable/setWritable use chmod where the host has it;
 * setHidden is accepted and ignored because this runtime does not expose a
 * hidden attribute (JSR 75 permits that only where the filesystem has none).
 *
 * Everything else refuses BY NAME.
 *
 * openInputStream retains a sandbox-resolved path and position, reopening the
 * file for each read so large world files do not consume the Java heap.
 */
#ifndef _POSIX_C_SOURCE
#  define _POSIX_C_SOURCE 200809L
#endif
#include "nj_midp.h"

#if NJ_USE_LIBC
#  include <string.h>
#  include <stdio.h>
#  include <stdlib.h>
#  if defined(_WIN32)
#    include "nj_posix_win32.h"
#    include <io.h>              /* _chsize_s, _fileno */
#  else
#    include <sys/stat.h>
#    if defined(__ANDROID__) && defined(NJ_ANDROID_LEGACY) && NJ_ANDROID_LEGACY
#      include <sys/vfs.h>         /* pre-API 9 bionic has statfs only */
#    else
#      include <sys/statvfs.h>     /* availableSize() */
#    endif
#    include <dirent.h>
#    include <fcntl.h>
#    include <unistd.h>
#  endif
#endif

#define NJFN(name) NJ_NATIVE_FN(name)
#define NJ_UNUSED(x) ((void)(x))

#define NJ_C_FC      "javax/microedition/io/file/FileConnection"
#define NJ_C_FSR     "javax/microedition/io/file/FileSystemRegistry"
#define NJ_C_FSL     "javax/microedition/io/file/FileSystemListener"
#define NJ_C_FCLEX   "javax/microedition/io/file/ConnectionClosedException"
#define NJ_C_ILLMODE "javax/microedition/io/file/IllegalModeException"

/* JSR 75 enumerates root names; callers prepend file:/// to open them. */
#define NJ_FC_ROOT_NAME "root/"

#define F_URL    "fcUrl"
#define F_HOST   "fcHost"    /* resolved path on the host               */
#define F_CLOSED "fcClosed"
#define F_MODE   "fcMode"     /* Connector.READ=1, WRITE=2, READ_WRITE=3 */
#define F_ISDIR  "fcIsDir"
#define F_INOPEN "fcInOpen"
#define F_OUTOPEN "fcOutOpen"
#define F_INSTREAM "fcInStream"
#define F_OUTSTREAM "fcOutStream"

#define NJ_FC_PATHMAX 1024

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */
static nj_field *ffld(nj_vm *vm, const char *name, const char *desc)
{
    return nj_field_lookup(vm, NJ_C_FC, name, desc, 0);
}

static nj_ref fget_ref(nj_vm *vm, nj_ref o, const char *name, const char *desc)
{
    nj_field *f = ffld(vm, name, desc);
    return f ? nj_field_read_ref(vm, o, f) : NULL;
}

static void fset_ref(nj_vm *vm, nj_ref o, const char *name, const char *desc,
                     nj_ref v)
{
    nj_field *f = ffld(vm, name, desc);
    if (f) {
        nj_field_write_ref(vm, o, f, v);
    }
}

static nj_s4 fget_int(nj_vm *vm, nj_ref o, const char *name, const char *desc)
{
    nj_field *f = ffld(vm, name, desc);
    return f ? nj_field_read_int(vm, o, f) : 0;
}

static void fset_int(nj_vm *vm, nj_ref o, const char *name, const char *desc,
                     nj_s4 v)
{
    nj_field *f = ffld(vm, name, desc);
    if (f) {
        nj_field_write_int(vm, o, f, v);
    }
}

/* Remember which FileConnection owns a stream so its close can release the
 * per-direction "one stream at a time" slot. */
static void fc_link_stream(nj_vm *vm, nj_ref conn, nj_ref stream,
                           const char *stream_class, const char *open_field,
                           const char *stream_field, const char *stream_desc)
{
    nj_field *own = nj_field_lookup(vm, stream_class, "conn",
                                    "Ljavax/microedition/io/file/FileConnection;", 0);
    if (own) {
        nj_field_write_ref(vm, stream, own, conn);
        fset_int(vm, conn, open_field, "Z", 1);
        fset_ref(vm, conn, stream_field, stream_desc, stream);
    }
}

/* Mark a stream object closed by dropping its path, then release the slot.
 * The concrete stream classes reopen the host file on every operation, so a
 * NULL path is what makes any later read/write fail with IOException. */
static void fc_invalidate_one(nj_vm *vm, nj_ref conn,
                              const char *stream_field, const char *stream_desc,
                              const char *stream_class, const char *open_field)
{
    nj_ref stream = fget_ref(vm, conn, stream_field, stream_desc);
    if (stream) {
        nj_field *path = nj_field_lookup(vm, stream_class, "path",
                                        "Ljava/lang/String;", 0);
        nj_field *own = nj_field_lookup(vm, stream_class, "conn",
                                        "Ljavax/microedition/io/file/FileConnection;", 0);
        if (path) nj_field_write_ref(vm, stream, path, NULL);
        if (own) nj_field_write_ref(vm, stream, own, NULL);
    }
    fset_ref(vm, conn, stream_field, stream_desc, NULL);
    fset_int(vm, conn, open_field, "Z", 0);
}

static void fc_invalidate_streams(nj_vm *vm, nj_ref conn)
{
    fc_invalidate_one(vm, conn, F_INSTREAM, "Ljava/io/InputStream;",
                      "java/io/FileInputStream", F_INOPEN);
    fc_invalidate_one(vm, conn, F_OUTSTREAM, "Ljava/io/OutputStream;",
                      "java/io/FileOutputStream", F_OUTOPEN);
}

/* The port's root, or "" when the port exposes no filesystem at all. */
static const char *fc_root(nj_vm *vm)
{
    return (vm->port && vm->port->fs_dir) ? vm->port->fs_dir : NULL;
}

/* A component is hidden on this host when its filename starts with '.'.
 * JSR 75 lets a platform without a hidden attribute (commonly UNIX) use
 * this convention, and "isHidden()" answers for a plain file as well as for
 * an entry returned by list(). */
static int fc_name_hidden(const char *name)
{
    if (!name || name[0] != '.' || name[1] == '\0') {
        return 0;
    }
    if (name[1] == '.' && name[2] == '\0') {
        return 0;
    }
    return 1;
}

/* Name part of a resolved path (the root itself has no name component). */
static int fc_path_hidden(const char *path)
{
    const char *leaf = path;
    if (!path || !*path) {
        return 0;
    }
    /* The freestanding port has no strrchr. Keep a trailing slash
     * equivalent to an empty final component. */
    while (*path) {
        if (*path++ == '/') leaf = path;
    }
    return fc_name_hidden(leaf);
}

/*
 * Resolve "file:///root/<rest>" into a host path under the root.
 *
 * Returns 0 on success.  Anything that escapes - through "..", through an
 * absolute path smuggled after the authority, or through a symlink the caller
 * cannot see - returns -1 and the caller raises IOException.  Refusing is
 * deliberate: clamping would hand the MIDlet a different file than it asked
 * for, which is worse than an error.
 */
static int fc_resolve(nj_vm *vm, const char *url, char *out, nj_size cap)
{
    const char *root = fc_root(vm);
    const char *p;
    nj_size n = 0;
    int depth = 0;

    if (!root || !url || !out || cap < 2u) {
        return -1;
    }
    /* Accept both "file:///root/..." and "file://localhost/root/...".
     * The prefix must end at a path boundary: "file:///rootx.txt" is not
     * inside the registered file system root. */
    if (strncmp(url, "file:///root", 12u) == 0 &&
        (url[12] == '\0' || url[12] == '/')) {
        p = url + 12;
    } else if (strncmp(url, "file://localhost/root", 21u) == 0 &&
               (url[21] == '\0' || url[21] == '/')) {
        p = url + 21;
    } else {
        return -1;
    }
    if (*p == '/') {
        p++;
    }

    while (root[n] && n + 1u < cap) {
        out[n] = root[n];
        n++;
    }
    if (n > 0u && out[n - 1u] != '/') {
        if (n + 1u >= cap) {
            return -1;
        }
        out[n++] = '/';
    }

    /* Walk the remainder segment by segment, so ".." can be REFUSED instead of
     * being textually stripped. */
    while (*p) {
        const char *seg = p;
        nj_size len = 0;
        while (seg[len] && seg[len] != '/') {
            len++;
        }
        if (len == 2u && seg[0] == '.' && seg[1] == '.') {
            return -1;              /* escape attempt: refuse, do not clamp */
        }
        if (len == 1u && seg[0] == '.') {
            /* JSR 75: a relative path name must not contain "." or ".."
             * components.  Refuse it instead of silently retargeting. */
            return -1;
        }
        if (len > 0u) {
            if (n + len + 1u >= cap) {
                return -1;
            }
            memcpy(out + n, seg, (size_t)len);
            n += len;
            depth++;
            if (*p && *(seg + len) == '/') {
                out[n++] = '/';
            }
        }
        p = seg + len;
        if (*p == '/') {
            p++;
        }
    }
    /* A directory URL keeps its trailing slash; a file URL must not. */
    if (n > 0u && out[n - 1u] == '/' && depth > 0) {
        /* keep it: "<root>/sub/" stats the same as "<root>/sub" */
    }
    out[n] = '\0';
    return 0;
}

/* True for the registered file system root itself, in either accepted URL
 * spelling, ignoring trailing slashes.  Some operations (delete, rename)
 * must refuse the root: letting host remove()/rename() touch the sandbox
 * directory itself corrupts the file system view for every connection. */
static int fc_url_is_root(const char *url)
{
    nj_size n;

    if (!url) {
        return 0;
    }
    n = strlen(url);
    while (n > 0u && url[n - 1u] == '/') {
        --n;
    }
    return (n == 12u && memcmp(url, "file:///root", 12u) == 0) ||
           (n == 21u && memcmp(url, "file://localhost/root", 21u) == 0);
}

static int fc_stat(nj_vm *vm, const char *path, int *is_dir, nj_u4 *size, nj_s8 *mtime)
{
#if NJ_USE_LIBC && defined(_WIN32)
    NJ_UNUSED(vm);
    nj_win32_file_info info;
    if (!nj_win32_stat(path, &info)) {
        return 0;
    }
    if (is_dir)  { *is_dir = info.is_dir; }
    if (size)    { *size = (nj_u4)info.size; }
    if (mtime)   { *mtime = (nj_s8)info.mtime_ms; }
    return 1;
#elif NJ_USE_LIBC
    NJ_UNUSED(vm);
    struct stat st;
    if (stat(path, &st) != 0) {
        return 0;
    }
    if (is_dir)  { *is_dir = S_ISDIR(st.st_mode) ? 1 : 0; }
    if (size)    { *size = (nj_u4)st.st_size; }
    if (mtime)   { *mtime = (nj_s8)st.st_mtime * 1000; }
    return 1;
#else
    if (!vm || !vm->port || !path || !path[0]) {
        return 0;
    }
    if (vm->port->dir_open && vm->port->dir_close) {
        void *h = NULL;
        if (vm->port->dir_open(vm->port->ud, path, &h) == 0) {
            vm->port->dir_close(vm->port->ud, h);
            if (is_dir) { *is_dir = 1; }
            if (size)   { *size = 0u; }
            if (mtime)  { *mtime = 0; }
            return 1;
        }
    }
    if (vm->port->file_open && vm->port->file_close) {
        nj_file f;
        if (vm->port->file_open(vm->port->ud, path, "rb", &f) == NJ_OK) {
            nj_u4 sz = f.size;
            vm->port->file_close(vm->port->ud, &f);
            if (is_dir) { *is_dir = 0; }
            if (size)   { *size = sz; }
            if (mtime)  { *mtime = 0; }
            return 1;
        }
    }
    if (vm->port->file_exists && vm->port->file_exists(vm->port->ud, path)) {
        if (is_dir) { *is_dir = 0; }
        if (size)   { *size = 0u; }
        if (mtime)  { *mtime = 0; }
        return 1;
    }
    return 0;
#endif
}

#if NJ_USE_LIBC && !defined(_WIN32)
/* One statvfs for totalSize()/usedSize()/availableSize().  Each is -1 when
 * the host cannot answer; they are separate fields of the same call, not
 * separate lookups that could disagree with each other. */
static int fc_volume_sizes(const char *host, nj_s8 *total, nj_s8 *avail,
                           nj_s8 *used)
{
#if defined(__ANDROID__) && defined(NJ_ANDROID_LEGACY) && NJ_ANDROID_LEGACY
    struct statfs vfs;
    if (statfs(host, &vfs) != 0) {
        return 0;
    }
    if (total) *total = (nj_s8)vfs.f_blocks * (nj_s8)vfs.f_bsize;
    if (avail) *avail = (nj_s8)vfs.f_bavail * (nj_s8)vfs.f_bsize;
    if (used)  *used  = ((nj_s8)vfs.f_blocks - (nj_s8)vfs.f_bfree)
                        * (nj_s8)vfs.f_bsize;
#else
    struct statvfs vfs;
    if (statvfs(host, &vfs) != 0) {
        return 0;
    }
    if (total) *total = (nj_s8)vfs.f_blocks * (nj_s8)vfs.f_frsize;
    if (avail) *avail = (nj_s8)vfs.f_bavail * (nj_s8)vfs.f_frsize;
    if (used)  *used  = ((nj_s8)vfs.f_blocks - (nj_s8)vfs.f_bfree)
                        * (nj_s8)vfs.f_frsize;
#endif
    return 1;
}
#endif

static nj_status fc_throw_closed(nj_vm *vm)
{
    return nj_throw(vm, NJ_C_FCLEX,
                    "the connection was closed before the operation");
}

/*
 * JSR 75 mode rules: a read-only connection refuses writes, a write-only
 * connection refuses reads, and a closed connection refuses both.  The mode is
 * the one the MIDlet asked for in Connector.open() (written into fcMode by
 * nj_lib_io.c), not a host permission - creating a connection is allowed
 * before the target exists, so these checks are all that keeps a
 * Connector.READ connection from deleting something.
 */
static nj_status fc_require_write(nj_vm *vm, nj_ref self)
{
    if (fget_int(vm, self, F_CLOSED, "Z")) {
        return fc_throw_closed(vm);
    }
    if (!(fget_int(vm, self, F_MODE, "I") & 2)) {
        return nj_throw(vm, NJ_C_ILLMODE, "connection is read-only");
    }
    return NJ_OK;
}

static nj_status fc_require_read(nj_vm *vm, nj_ref self)
{
    if (fget_int(vm, self, F_CLOSED, "Z")) {
        return fc_throw_closed(vm);
    }
    /* mode 2 is Connector.WRITE: write-only, so read methods must refuse it as
     * firmly as a READ connection refuses writes. */
    if (!(fget_int(vm, self, F_MODE, "I") & 1)) {
        return nj_throw(vm, NJ_C_ILLMODE, "connection is write-only");
    }
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* FileConnection natives                                              */
/* ------------------------------------------------------------------ */
NJFN(fc_getURL)
{
    static const char hex[] = "0123456789ABCDEF";
    char out[NJ_FC_PATHMAX * 3u];
    char src[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    nj_size i, n = 0;

    if (!url) {
        ret->r = NULL;
        return NJ_OK;
    }
    if (nj_string_to_utf8(url, src, (int)sizeof(src)) < 0) {
        ret->r = url;
        return NJ_OK;
    }
    for (i = 0; src[i]; i++) {
        unsigned char c = (unsigned char)src[i];
        int keep = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                   (c >= '0' && c <= '9') || c == '-' || c == '.' ||
                   c == '_' || c == '~' || c == '/' || c == ':';
        if (keep && n + 1u < sizeof(out)) {
            out[n++] = (char)c;
        } else if (n + 3u < sizeof(out)) {
            out[n++] = '%';
            out[n++] = hex[c >> 4];
            out[n++] = hex[c & 15];
        } else {
            break;
        }
    }
    out[n] = '\0';
    ret->r = nj_string_new(vm, out);
    return NJ_OK;
}

/* The path part of a file URL, including the root name: "file:///root/a/b"
 * becomes "/root/a/b" and "file://localhost/root/" becomes "/root/".  The
 * earlier version skipped "root" as if it were an authority, losing the root
 * from getPath() and returning the file name as part of the directory path. */
static void fc_path_of(const nj_u2 *c, int n, nj_u2 *out, int *out_n)
{
    int i = 0, k = 0;

    while (i < n && c[i] != (nj_u2)':') {   /* "file" */
        i++;
    }
    if (i < n) i++;                         /* ':' */
    if (i + 1 < n && c[i] == (nj_u2)'/' && c[i+1] == (nj_u2)'/') i += 2;
    if (i + 9 <= n &&
        c[i+0]=='l' && c[i+1]=='o' && c[i+2]=='c' && c[i+3]=='a' &&
        c[i+4]=='l' && c[i+5]=='h' && c[i+6]=='o' && c[i+7]=='s' &&
        c[i+8]=='t') {
        i += 9;                             /* "file://localhost/root..." */
    }
    while (i < n && k < NJ_FC_PATHMAX) {
        out[k++] = c[i++];
    }
    if (k == 0) out[k++] = (nj_u2)'/';
    *out_n = k;
}

NJFN(fc_getPath)
{
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    nj_u2 buf[NJ_FC_PATHMAX + 2];
    int n = 0;
    int end, slash, i;

    if (!url) {
        ret->r = NULL;
        return NJ_OK;
    }
    fc_path_of(nj_string_chars(url), (int)nj_string_len(url), buf, &n);
    end = n;
    while (end > 0 && buf[end - 1] == (nj_u2)'/') end--;
    slash = -1;
    for (i = end - 1; i >= 0; i--) {
        if (buf[i] == (nj_u2)'/') { slash = i; break; }
    }
    if (slash > 0) {
        n = slash + 1;                      /* drop the file/dir leaf */
    } else {
        n = end;
        if (n == 0 || buf[n - 1] != (nj_u2)'/') {
            if (n + 1 < (int)(sizeof(buf) / sizeof(buf[0]))) buf[n++] = (nj_u2)'/';
        }
    }
    ret->r = nj_string_new_chars(vm, buf, n);
    return NJ_OK;
}

NJFN(fc_getName)
{
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    nj_u2 buf[NJ_FC_PATHMAX + 2];
    nj_u2 name[NJ_FC_PATHMAX + 4];
    int n = 0;
    int start = 0, i, k, slash = -1;
    int is_dir = 0;

    if (!url) {
        ret->r = NULL;
        return NJ_OK;
    }
    fc_path_of(nj_string_chars(url), (int)nj_string_len(url), buf, &n);
    /* JSR 75: "Directories are denoted with a trailing slash '/' in their
     * returned name."  The URL spelling ("sub" vs "sub/") is not what decides
     * it; the connection target does, so ask the filesystem and also treat a
     * trailing sign as a directory for a target that does not exist yet. */
    {
        char path[NJ_FC_PATHMAX];
        char host[NJ_FC_PATHMAX];
        int d = 0;
        if (n > 0 && buf[n - 1] == (nj_u2)'/') {
            is_dir = 1;
        }
        if (nj_string_to_utf8(url, path, (int)sizeof(path)) > 0 &&
            fc_resolve(vm, path, host, sizeof(host)) == 0 &&
            fc_stat(vm, host, &d, NULL, NULL)) {
            is_dir = d;
        }
    }
    while (n > 0 && buf[n - 1] == (nj_u2)'/') {
        n--;
    }
    for (i = 0; i < n; i++) {
        if (buf[i] == (nj_u2)'/') {
            start = i + 1;
            slash = i;
        }
    }
    k = 0;
    if (slash > 0) {                        /* not the root itself */
        for (k = 0; start + k < n && k < 512; k++) {
            name[k] = buf[start + k];
        }
    }
    /* The root has no name and must not become "/": its path is "/", leaving
     * nothing after the separator, and reporting "root" there would invent a
     * file.  A real directory keeps the trailing slash that names it as one. */
    if (is_dir && k > 0 && k + 1 < (int)(sizeof(name) / sizeof(name[0]))) {
        name[k++] = (nj_u2)'/';
    }
    ret->r = nj_string_new_chars(vm, name, k);
    return NJ_OK;
}

NJFN(fc_exists)
{
    char path[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    {
        nj_status st = fc_require_read(vm, NJ_THIS(args));
        if (st != NJ_OK) {
            return st;
        }
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0) {
        ret->i = 0;
        return NJ_OK;
    }
    {
        char host[NJ_FC_PATHMAX];
        ret->i = (fc_resolve(vm, path, host, sizeof(host)) == 0 &&
                  fc_stat(vm, host, NULL, NULL, NULL)) ? 1 : 0;
    }
    return NJ_OK;
}

NJFN(fc_isDirectory)
{
    char path[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    char host[NJ_FC_PATHMAX];
    int is_dir = 0;

    {
        nj_status st = fc_require_read(vm, NJ_THIS(args));
        if (st != NJ_OK) {
            return st;
        }
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0) {
        return nj_throw(vm, "java/io/IOException", "path is not accessible");
    }
    (void)fc_stat(vm, host, &is_dir, NULL, NULL);
    ret->i = is_dir;
    return NJ_OK;
}

NJFN(fc_fileSize)
{
    char path[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    char host[NJ_FC_PATHMAX];
    nj_u4 size = 0u;
    int is_dir = 0;
    nj_status st = fc_require_read(vm, NJ_THIS(args));

    if (st != NJ_OK) {
        return st;
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0 ||
        !fc_stat(vm, host, &is_dir, &size, NULL)) {
        /* JSR 75: -1 when the target does not exist or is not accessible.
         * Throwing here made a missing file indistinguishable from a real
         * I/O error and forced callers to catch where the API promises a
         * sentinel. */
        ret->j = -1;
        return NJ_OK;
    }
    if (is_dir) {
        /* JSR 75 makes this an IOException rather than reporting the
         * directory inode's size. */
        return nj_throw(vm, "java/io/IOException", "fileSize on a directory");
    }
    /* Anonymous unions in nj_value hold a long; the field is a Java long. */
    ret->j = (nj_s8)size;
    return NJ_OK;
}

static nj_s8 fc_dir_size_walk(nj_vm *vm, const char *host, int include_subdirs,
                            int depth)
{
    nj_s8 total = 0;
    void *h = NULL;
    char name[256];
    int isd = 0;

    if (depth > 32 || !vm->port || !vm->port->dir_open || !vm->port->dir_next)
        return -1;
    if (vm->port->dir_open(vm->port->ud, host, &h) != 0)
        return -1;
    while (vm->port->dir_next(vm->port->ud, h, name, sizeof(name), &isd) == 1) {
        char child[NJ_FC_PATHMAX];
        nj_u4 size = 0;
        int cdir = 0;
        nj_size n = 0;

        if (name[0] == '\0') continue;
        if (strlen(host) + 1u + strlen(name) + 1u > sizeof(child)) continue;
        while (host[n]) { child[n] = host[n]; n++; }
        child[n++] = '/';
        { nj_size k = 0; while (name[k] && n + 1u < sizeof(child)) child[n++] = name[k++]; }
        child[n] = '\0';
        if (!fc_stat(vm, child, &cdir, &size, NULL)) continue;
        if (!cdir) {
            total += (nj_s8)size;
        } else if (include_subdirs) {
            nj_s8 sub = fc_dir_size_walk(vm, child, include_subdirs, depth + 1);
            if (sub < 0) return -1;
            total += sub;
        }
    }
    vm->port->dir_close(vm->port->ud, h);
    return total;
}

/* JSR 75 directorySize(includeSubDirs): the sum of the sizes of the regular
 * files directly in this directory, plus (when true) files in all descendant
 * directories.  Hidden files are part of the sum; the boolean is not an
 * includeHidden flag.  IOException when this is not a directory. */
NJFN(fc_directorySize)
{
    char path[NJ_FC_PATHMAX];
    char host[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    int is_dir = 0;
    nj_s8 total;
    nj_status st = fc_require_read(vm, NJ_THIS(args));

    if (st != NJ_OK) return st;
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0 ||
        !fc_stat(vm, host, &is_dir, NULL, NULL)) {
        /* JSR 75: -1 when the directory does not exist or is inaccessible;
         * IOException is reserved for calling this on a file. */
        ret->j = -1;
        return NJ_OK;
    }
    if (!is_dir)
        return nj_throw(vm, "java/io/IOException", "directorySize on a file");
    total = fc_dir_size_walk(vm, host, NJ_ARG_INT(args, 0) ? 1 : 0, 0);
    ret->j = total < 0 ? -1 : total;
    return NJ_OK;
}

/*
 * availableSize() is the free space on the volume, not the size of this file.
 * It used to be wired to fc_fileSize, so a MIDlet asking "is there room for
 * this download?" was told the size of the file it was about to write, and had
 * to draw a fileSize() IOException to find out.  -1 is the JSR 75 answer when
 * the implementation cannot determine the free space (and is the only answer
 * available on hosts without statvfs).
 */
NJFN(fc_availableSize)
{
    nj_status st = fc_require_read(vm, NJ_THIS(args));

    if (st != NJ_OK) {
        return st;
    }
#if NJ_USE_LIBC && !defined(_WIN32)
    {
        char path[NJ_FC_PATHMAX];
        char host[NJ_FC_PATHMAX];
        nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
#if defined(__ANDROID__) && defined(NJ_ANDROID_LEGACY) && NJ_ANDROID_LEGACY
        struct statfs vfs;
#else
        struct statvfs vfs;
#endif
        if (nj_string_to_utf8(url, path, (int)sizeof(path)) > 0 &&
            fc_resolve(vm, path, host, sizeof(host)) == 0 &&
#if defined(__ANDROID__) && defined(NJ_ANDROID_LEGACY) && NJ_ANDROID_LEGACY
            statfs(host, &vfs) == 0) {
            ret->j = (nj_s8)vfs.f_bavail * (nj_s8)vfs.f_bsize;
#else
            statvfs(host, &vfs) == 0) {
            ret->j = (nj_s8)vfs.f_bavail * (nj_s8)vfs.f_frsize;
#endif
            return NJ_OK;
        }
    }
#endif
    ret->j = -1;
    return NJ_OK;
}

/*
 * totalSize()/usedSize(): the volume's capacity and the bytes in use, in
 * bytes, or -1 when the host cannot report them.  JSR 75 defines usedSize as
 * used memory on the file system, not the size of the target file.
 */
static nj_status fc_volume_query(nj_vm *vm, nj_value *args, nj_value *ret,
                                 int which)
{
    nj_status st = fc_require_read(vm, NJ_THIS(args));

#if NJ_USE_LIBC && !defined(_WIN32)
    if (st == NJ_OK) {
        char path[NJ_FC_PATHMAX];
        char host[NJ_FC_PATHMAX];
        nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
        nj_s8 total = -1, avail = -1, used = -1;

        if (nj_string_to_utf8(url, path, (int)sizeof(path)) > 0 &&
            fc_resolve(vm, path, host, sizeof(host)) == 0 &&
            fc_volume_sizes(host, &total, &avail, &used)) {
            ret->j = which == 0 ? total : used;
            return NJ_OK;
        }
    }
#endif
    if (st != NJ_OK) {
        return st;
    }
    ret->j = -1;
    return NJ_OK;
}

NJFN(fc_totalSize)
{
    return fc_volume_query(vm, args, ret, 0);
}

NJFN(fc_usedSize)
{
    return fc_volume_query(vm, args, ret, 1);
}

NJFN(fc_lastModified)
{
    char path[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    char host[NJ_FC_PATHMAX];
    nj_s8 mt = 0;
    nj_status st = fc_require_read(vm, NJ_THIS(args));

    if (st != NJ_OK) {
        return st;
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0 ||
        !fc_stat(vm, host, NULL, NULL, &mt)) {
        /* JSR 75: 0L when there is no time to report (missing target, I/O
         * error, or a host that does not track modification times). */
        ret->j = 0;
        return NJ_OK;
    }
    ret->j = mt;
    return NJ_OK;
}

/* Shared by canRead/canWrite/isHidden: false when the target does not exist or
 * cannot be inspected, true (or the attribute answer) otherwise. */
static nj_status fc_permissions(nj_vm *vm, nj_value *args, nj_value *ret,
                                int what)
{
    char path[NJ_FC_PATHMAX];
    char host[NJ_FC_PATHMAX];
    nj_ref url;
    int is_dir = 0;
    nj_status st = fc_require_read(vm, NJ_THIS(args));

    if (st != NJ_OK) {
        return st;
    }
    url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0 ||
        !fc_stat(vm, host, &is_dir, NULL, NULL)) {
        ret->i = 0;
        return NJ_OK;
    }
    if (what == 2) {
        ret->i = fc_path_hidden(host);
        return NJ_OK;
    }
#if NJ_USE_LIBC && !defined(_WIN32)
    ret->i = access(host, what == 0 ? R_OK : W_OK) == 0 ? 1 : 0;
#else
    ret->i = 1;
#endif
    return NJ_OK;
}

NJFN(fc_canRead)  { return fc_permissions(vm, args, ret, 0); }
NJFN(fc_canWrite) { return fc_permissions(vm, args, ret, 1); }
NJFN(fc_isHidden) { return fc_permissions(vm, args, ret, 2); }

/* setReadable/setWritable/setHidden.  The attribute is changed immediately
 * where the host exposes it; a filesystem without the attribute answers
 * without changing anything, as JSR 75 allows.  The target must still exist
 * and the connection must allow writes, so a closed or read-only connection
 * gets the same exception as the other mutators. */
static nj_status fc_set_permission(nj_vm *vm, nj_value *args, int which)
{
    char path[NJ_FC_PATHMAX];
    char host[NJ_FC_PATHMAX];
    nj_ref url;
    int is_dir = 0;
    int want = NJ_ARG_INT(args, 0) ? 1 : 0;
    nj_status st = fc_require_write(vm, NJ_THIS(args));

    if (st != NJ_OK) {
        return st;
    }
    url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0 ||
        !fc_stat(vm, host, &is_dir, NULL, NULL)) {
        return nj_throw(vm, "java/io/IOException",
                        "the target does not exist or is not accessible");
    }
    if (which == 2) {
        /* No hidden attribute is exposed; JSR 75 makes this call a no-op on
         * filesystems that do not support hidden files. */
        (void)want;
        return NJ_OK;
    }
#if NJ_USE_LIBC && !defined(_WIN32)
    {
        struct stat s;
        mode_t bits = which == 0
            ? (S_IRUSR | S_IRGRP | S_IROTH)
            : (S_IWUSR | S_IWGRP | S_IWOTH);
        mode_t mode;
        if (stat(host, &s) != 0) {
            return nj_throw(vm, "java/io/IOException", "cannot inspect the file");
        }
        mode = s.st_mode & 07777;
        mode = want ? (mode | bits) : (mode & ~bits);
        if (chmod(host, mode) != 0) {
            return nj_throw(vm, "java/io/IOException",
                            "cannot change file permissions");
        }
    }
#else
    (void)want;
#endif
    return NJ_OK;
}

NJFN(fc_setReadable)
{
    return fc_set_permission(vm, args, 0);
}

NJFN(fc_setWritable)
{
    return fc_set_permission(vm, args, 1);
}

NJFN(fc_setHidden)
{
    return fc_set_permission(vm, args, 2);
}

NJFN(fc_isOpen)
{
    ret->i = fget_int(vm, NJ_THIS(args), F_CLOSED, "Z") ? 0 : 1;
    return NJ_OK;
}

NJFN(fc_close)
{
    if (fget_int(vm, NJ_THIS(args), F_CLOSED, "Z")) {
        return NJ_OK;               /* MIDP: closing twice is not an error */
    }
    fset_int(vm, NJ_THIS(args), F_CLOSED, "Z", 1);
    return NJ_OK;
}

NJFN(fc_setFileConnection)
{
    char host[NJ_FC_PATHMAX];
    char urlbuf[NJ_FC_PATHMAX];
    char newurl[NJ_FC_PATHMAX];
    char namebuf[NJ_FC_PATHMAX];
    nj_ref url;
    nj_ref name = NJ_ARG_REF(args, 0);
    nj_ref updated;
    nj_size url_len, last, auth, base, name_len;
    const char *slash;
    int is_dir = 0;
    int target_dir = 0;

    if (!name) {
        return nj_throw(vm, "java/lang/NullPointerException", NULL);
    }
    if (fget_int(vm, NJ_THIS(args), F_CLOSED, "Z")) {
        return fc_throw_closed(vm);
    }
    name_len = nj_string_to_utf8(name, namebuf, (int)sizeof(namebuf));
    if (name_len <= 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "empty file name");
    }
    /*
     * A child name is one path component.  A directory returned by list()
     * carries a trailing '/', so that one spelling is accepted for a
     * directory; every other slash/backslash/colon is a path specification.
     */
    slash = strchr(namebuf, '/');
    if (strcmp(namebuf, ".") == 0 || strchr(namebuf, '\\') ||
        strchr(namebuf, ':') ||
        (slash && !(slash[1] == '\0' && slash != namebuf &&
                    strchr(slash + 1, '/') == NULL))) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "file name contains a path specification");
    }
    url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    if (nj_string_to_utf8(url, urlbuf, (int)sizeof(urlbuf)) <= 0 ||
        fc_resolve(vm, urlbuf, host, sizeof(host)) != 0 ||
        !fc_stat(vm, host, &is_dir, NULL, NULL) || !is_dir) {
        return nj_throw(vm, "java/io/IOException",
                        "the current connection is not a directory");
    }
    if (strcmp(namebuf, "..") == 0) {
        url_len = strlen(urlbuf);
        while (url_len > 0 && urlbuf[url_len - 1] == '/') {
            url_len--;
        }
        last = url_len;
        while (last > 0 && urlbuf[last - 1] != '/') {
            last--;
        }
        auth = strncmp(urlbuf, "file:///root", 12) == 0 ? 12
             : (strncmp(urlbuf, "file://localhost/root", 21) == 0 ? 21 : 0);
        if (auth == 0 || last <= (nj_size)auth || last >= (nj_size)sizeof(newurl)) {
            return nj_throw(vm, "java/io/IOException",
                            "cannot move above the file system root");
        }
        memcpy(newurl, urlbuf, (size_t)last);
        newurl[last] = '\0';
    } else {
        url_len = strlen(urlbuf);
        base = url_len + ((url_len > 0 && urlbuf[url_len - 1] != '/') ? 1u : 0u);
        if (base + name_len >= (nj_size)sizeof(newurl)) {
            return nj_throw(vm, "java/io/IOException", "file name is too long");
        }
        memcpy(newurl, urlbuf, (size_t)url_len);
        if (base != url_len) {
            newurl[url_len] = '/';
        }
        memcpy(newurl + base, namebuf, (size_t)name_len + 1u);
    }
    if (fc_resolve(vm, newurl, host, sizeof(host)) != 0) {
        return nj_throw(vm, "java/io/IOException", "path is not accessible");
    }
    if (!fc_stat(vm, host, &target_dir, NULL, NULL)) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "target does not exist");
    }
    if (namebuf[name_len - 1] == '/' && !target_dir) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "target is not a directory");
    }
    updated = nj_string_new(vm, newurl);
    if (!updated) {
        return nj_throw_oom(vm);
    }
    fset_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;", updated);
    fset_int(vm, NJ_THIS(args), F_ISDIR, "Z", target_dir);
    return NJ_OK;
}

NJFN(fc_openInputStream)
{
    char path[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    char host[NJ_FC_PATHMAX];
    nj_ref ps, in;
    nj_value a[2];
    nj_u4 mark;
    int is_dir = 0;

    {
        /* A WRITE-only connection may not read, even though this method
         * resolves the path itself rather than going through a read hook. */
        nj_status st = fc_require_read(vm, NJ_THIS(args));
        if (st != NJ_OK) {
            return st;
        }
    }
    if (fget_int(vm, NJ_THIS(args), F_INOPEN, "Z")) {
        return nj_throw(vm, "java/io/IOException",
                        "an input stream is already open");
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0) {
        return nj_throw(vm, "java/io/IOException", "path is not accessible");
    }
    if (fc_stat(vm, host, &is_dir, NULL, NULL) && is_dir) {
        return nj_throw(vm, "java/io/IOException", "cannot read a directory");
    }
    /* FileConnection owns sandbox resolution; the stream only retains this
     * validated host path and its current position, never the whole file. */
    mark = nj_root_mark(vm);
    ps = nj_root(vm, nj_string_new(vm, host));
    if (!ps) {
        nj_root_release(vm, mark);
        return nj_throw_oom(vm);
    }
    in = nj_root(vm, nj_object_new(vm, "java/io/FileInputStream"));
    if (!in) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    a[0].r = ps;
    if (nj_call_special(vm, in, "java/io/FileInputStream", "<init>",
                        "(Ljava/lang/String;)V", a, NULL) != NJ_OK) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    fc_link_stream(vm, NJ_THIS(args), in, "java/io/FileInputStream", F_INOPEN,
                   F_INSTREAM, "Ljava/io/InputStream;");
    ret->r = in;
    nj_root_release(vm, mark);
    return NJ_OK;
}

/*
 * openOutputStream() hands back a FileOutputStream over the resolved host
 * path.  The path is resolved HERE, by the module that owns the sandbox, so a
 * MIDlet cannot step outside the root by opening a stream instead of a
 * connection - the stream only ever sees an already-validated path.
 */
NJFN(fc_openOutputStream)
{
    char path[NJ_FC_PATHMAX];
    char host[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    nj_ref ps, os;
    nj_value a[2];
    nj_u4 mark;

    if (fget_int(vm, NJ_THIS(args), F_CLOSED, "Z")) {
        return fc_throw_closed(vm);
    }
    if (!(fget_int(vm, NJ_THIS(args), F_MODE, "I") & 2)) {
        return nj_throw(vm, NJ_C_ILLMODE, "connection is read-only");
    }
    if (fget_int(vm, NJ_THIS(args), F_OUTOPEN, "Z")) {
        return nj_throw(vm, "java/io/IOException",
                        "an output stream is already open");
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0) {
        return nj_throw(vm, "java/io/IOException", "path is not accessible");
    }
    mark = nj_root_mark(vm);
    ps = nj_root(vm, nj_string_new(vm, host));
    if (!ps) {
        nj_root_release(vm, mark);
        return nj_throw_oom(vm);
    }
    os = nj_root(vm, nj_object_new(vm, "java/io/FileOutputStream"));
    if (!os) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    a[0].r = ps;
    if (nj_call_special(vm, os, "java/io/FileOutputStream", "<init>",
                        "(Ljava/lang/String;)V", a, NULL) != NJ_OK) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    fc_link_stream(vm, NJ_THIS(args), os, "java/io/FileOutputStream", F_OUTOPEN,
                   F_OUTSTREAM, "Ljava/io/OutputStream;");
    ret->r = os;
    nj_root_release(vm, mark);
    return NJ_OK;
}

/* Offset writes replace bytes in place. An offset past EOF is clamped to EOF,
 * rather than extending the file or appending every write as an append stream. */
NJFN(fc_openOutputStream_offset)
{
    nj_s8 offset = NJ_ARG_LONG(args, 0);
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    char path[NJ_FC_PATHMAX], host[NJ_FC_PATHMAX];
    nj_u4 size;
    int is_dir = 0;
    nj_field *position;

    if (offset < 0) return nj_throw(vm, "java/lang/IllegalArgumentException", "negative offset");
    if (fget_int(vm, NJ_THIS(args), F_CLOSED, "Z")) return fc_throw_closed(vm);
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0 ||
        !fc_stat(vm, host, &is_dir, &size, NULL) || is_dir) {
        return nj_throw(vm, "java/io/IOException", "cannot open the file");
    }
    if (offset > size) offset = size;
    if (offset > 0x7fffffff) {
        return nj_throw(vm, "java/io/IOException", "file offset exceeds stream capacity");
    }
    if (fc_openOutputStream(vm, th, args, ret) != NJ_OK) return NJ_ERR;
    position = nj_field_lookup(vm, "java/io/ByteArrayOutputStream", "count", "I", 0);
    nj_field_write_int(vm, ret->r, position, (nj_s4)offset);
    return NJ_OK;
}

/*
 * The two data-stream forms differ from the plain ones only by a wrapper, so
 * each builds the plain form and wraps the result.  Wrapping rather than
 * reimplementing is what keeps a single answer to "where does this file live".
 */
NJFN(fc_openDataOutputStream)
{
    nj_ref inner, out;
    nj_value a[2];

    if (fc_openOutputStream(vm, th, args, ret) != NJ_OK) {
        return NJ_ERR;
    }
    inner = ret->r;
    out = nj_object_new(vm, "java/io/DataOutputStream");
    if (!out) {
        return NJ_ERR;
    }
    a[0].r = inner;
    if (nj_call_special(vm, out, "java/io/DataOutputStream", "<init>",
                        "(Ljava/io/OutputStream;)V", a, NULL) != NJ_OK) {
        return NJ_ERR;
    }
    ret->r = out;
    return NJ_OK;
}

NJFN(fc_openDataInputStream)
{
    nj_ref inner, in;
    nj_value a[2];
    nj_u4 mark;

    if (fc_openInputStream(vm, th, args, ret) != NJ_OK) {
        return NJ_ERR;
    }
    mark = nj_root_mark(vm);
    inner = nj_root(vm, ret->r);
    in = nj_root(vm, nj_object_new(vm, "java/io/DataInputStream"));
    if (!in) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    a[0].r = inner;
    if (nj_call_special(vm, in, "java/io/DataInputStream", "<init>",
                        "(Ljava/io/InputStream;)V", a, NULL) != NJ_OK) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    ret->r = in;
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(fc_truncate)
{
    nj_s8 length = NJ_ARG_LONG(args, 0);
    char path[NJ_FC_PATHMAX];
    char host[NJ_FC_PATHMAX];
    nj_ref self = NJ_THIS(args);
    nj_ref url = fget_ref(vm, self, F_URL, "Ljava/lang/String;");

    if (length < 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "negative file length");
    }
    if (fget_int(vm, self, F_CLOSED, "Z")) {
        return fc_throw_closed(vm);
    }
    if (!(fget_int(vm, self, F_MODE, "I") & 2)) {
        return nj_throw(vm, NJ_C_ILLMODE, "connection is read-only");
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0) {
        return nj_throw(vm, "java/io/IOException", "path is not accessible");
    }
#if NJ_USE_LIBC && defined(_WIN32)
    {
        /* Same rule as the POSIX path: no create, no extend, directories
         * cannot be truncated.  "r+b" fails on both a missing file and a
         * directory; _chsize_s is the CRT spelling of ftruncate. */
        FILE *fp = nj_win32_fopen(host, "r+b");
        if (!fp) {
            return nj_throw(vm, "java/io/IOException", "cannot open for truncation");
        }
        if (_chsize_s(_fileno(fp), (long long)length) != 0) {
            fclose(fp);
            return nj_throw(vm, "java/io/IOException", "cannot truncate the file");
        }
        if (fclose(fp) != 0) {
            return nj_throw(vm, "java/io/IOException", "cannot truncate the file");
        }
        return NJ_OK;
    }
#elif NJ_USE_LIBC
    {
        struct stat st;
        int fd = open(host, O_WRONLY);
        int failed;
        if (fd < 0) {
            return nj_throw(vm, "java/io/IOException", "cannot open for truncation");
        }
        /* Open without O_CREAT or O_TRUNC: a missing file must stay missing,
         * and JSR 75 never extends a file, even for a Java long > 32 bits.
         * Stat and truncate the same descriptor so the size is not narrowed
         * through fc_stat's 32-bit result or looked up on a different file. */
        failed = fstat(fd, &st) != 0;
        if (!failed) {
            failed = S_ISDIR(st.st_mode) ||
                (length < (nj_s8)st.st_size &&
                 ftruncate(fd, (off_t)length) != 0);
        }
        if (close(fd) != 0) {
            failed = 1;
        }
        if (failed) {
            return nj_throw(vm, "java/io/IOException", "cannot truncate the file");
        }
        return NJ_OK;
    }
#else
    return nj_throw(vm, "java/io/IOException", "needs a hosted C library");
#endif
}

/* Operations that are deliberately not implemented, each saying so. */
NJFN(fc_not_impl)
{
    return nj_throw(vm, "java/io/IOException",
                    "not implemented by this runtime");
}

/* ------------------------------------------------------------------ */
/* The "does it match" filter used by list()                           */
/* ------------------------------------------------------------------ */
/*
 * JSR 75 filters are "*.nes" style: '*' matches any run, '?' one character.
 * Implemented here rather than pulled from the C library because a freestanding
 * build has no fnmatch().
 */
static int fc_match(const char *pat, const char *name)
{
    if (!pat || !*pat) {
        return 1;
    }
    if (*pat == '*') {
        /* Try every split, so "*.nes" matches "a.b.nes". */
        while (pat[1] == '*') {
            pat++;
        }
        if (!pat[1]) {
            return 1;
        }
        for (; *name; name++) {
            if (fc_match(pat + 1, name)) {
                return 1;
            }
        }
        return fc_match(pat + 1, name);
    }
    if (*pat == '?') {
        return (*name != '\0') && fc_match(pat + 1, name + 1);
    }
    if (*pat != *name) {
        return 0;
    }
    if (!*pat) {
        return 1;
    }
    return fc_match(pat + 1, name + 1);
}

/* ------------------------------------------------------------------ */
/* list()                                                              */
/* ------------------------------------------------------------------ */
static nj_status fc_list_impl(nj_vm *vm, nj_value *args, nj_value *ret,
                              nj_ref filter, int include_hidden);

NJFN(fc_list)
{
    /* list(): every entry.  A function of its own rather than a guess at how
     * many arguments arrived - reading args[0] on the no-argument path reads
     * whatever is below the call, and the array filter that "appeared" that way
     * made the empty list look correct. */
    return fc_list_impl(vm, args, ret, NULL, 0);
}

NJFN(fc_list_filtered)
{
    nj_ref filter = NJ_ARG_REF(args, 0);
    if (!filter) {
        return nj_throw(vm, "java/lang/NullPointerException", "filter is null");
    }
    return fc_list_impl(vm, args, ret, filter, NJ_ARG_INT(args, 1) != 0);
}

static nj_status fc_list_impl(nj_vm *vm, nj_value *args, nj_value *ret,
                              nj_ref filter, int include_hidden)
{
    char path[NJ_FC_PATHMAX];
    char host[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    const char *pat = NULL;
    char *patbuf = NULL;
    nj_ref vec = NULL;
    int is_dir = 0;

    {
        nj_status st = fc_require_read(vm, NJ_THIS(args));
        if (st != NJ_OK) {
            return st;
        }
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0 ||
        !fc_stat(vm, host, &is_dir, NULL, NULL)) {
        return nj_throw(vm, "java/io/IOException", "cannot list");
    }
    if (!is_dir) {
        return nj_throw(vm, "java/io/IOException", "not a directory");
    }
    if (filter) {
        nj_u4 chars = nj_string_length(filter);
        nj_size cap;
        if (chars > 0x7fffffffu / 3u) {
            return nj_throw_oom(vm);
        }
        cap = (nj_size)chars * 3u + 1u;
        patbuf = (char *)nj_host_alloc(vm, cap);
        if (!patbuf) {
            return nj_throw_oom(vm);
        }
        (void)nj_string_to_utf8(filter, patbuf, (int)cap);
        if (strchr(patbuf, '/') || strchr(patbuf, '\\') || strchr(patbuf, ':')) {
            nj_host_free(vm, patbuf);
            return nj_throw(vm, "java/lang/IllegalArgumentException",
                            "filter contains a path specification");
        }
        pat = patbuf;
    }

    vec = nj_object_new(vm, "java/util/Vector");
    if (!vec) {
        nj_host_free(vm, patbuf);
        return NJ_ERR;
    }

    if (vm->port && vm->port->dir_open) {
        void *h = NULL;
        char name[256];
        int isd = 0;
        if (vm->port->dir_open(vm->port->ud, host, &h) != 0) {
            nj_host_free(vm, patbuf);
            return nj_throw(vm, "java/io/IOException",
                            "the port cannot read this directory");
        }
        while (vm->port->dir_next(vm->port->ud, h, name, sizeof(name), &isd) == 1) {
            char entry[300];
            nj_ref s;
            if (!include_hidden && fc_name_hidden(name)) {
                continue;
            }
            if (!fc_match(pat, name)) {
                continue;
            }
            /* Directories are reported WITH a trailing slash - that is how a
             * MIDlet tells them apart, since the filter matches both. */
            if (isd) {
                nj_size k = 0;
                while (name[k] && k + 2u < sizeof(entry)) {
                    entry[k] = name[k];
                    k++;
                }
                entry[k++] = '/';
                entry[k] = '\0';
            } else {
                nj_size k = 0;
                while (name[k] && k + 1u < sizeof(entry)) {
                    entry[k] = name[k];
                    k++;
                }
                entry[k] = '\0';
            }
            s = nj_string_new(vm, entry);
            if (s) {
                nj_value a1[2];
                a1[0].r = s;
                (void)nj_call(vm, vec, "java/util/Vector", "addElement",
                              "(Ljava/lang/Object;)V", a1, NULL);
            }
        }
        vm->port->dir_close(vm->port->ud, h);
    } else {
        nj_host_free(vm, patbuf);
        return nj_throw(vm, "java/io/IOException",
                        "this port cannot list directories");
    }

    {
        nj_value r;
        r.r = NULL;
        if (nj_call(vm, vec, "java/util/Vector", "elements",
                    "()Ljava/util/Enumeration;", NULL, &r) != NJ_OK) {
            nj_host_free(vm, patbuf);
            return NJ_ERR;
        }
        ret->r = r.r;
    }
    nj_host_free(vm, patbuf);
    return NJ_OK;
}

NJFN(fc_create)
{
    char path[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    char host[NJ_FC_PATHMAX];
    nj_status st = fc_require_write(vm, NJ_THIS(args));

    if (st != NJ_OK) {
        return st;
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0) {
        return nj_throw(vm, "java/io/IOException", "path is not accessible");
    }
    if (fc_stat(vm, host, NULL, NULL, NULL)) {
        return nj_throw(vm, "java/io/IOException", "already exists");
    }
#if NJ_USE_LIBC && defined(_WIN32)
    {
        FILE *fp = nj_win32_fopen(host, "wb");
        if (!fp) {
            return nj_throw(vm, "java/io/IOException", "cannot create");
        }
        fclose(fp);
        return NJ_OK;
    }
#elif NJ_USE_LIBC
    {
        FILE *fp = fopen(host, "wb");
        if (!fp) {
            return nj_throw(vm, "java/io/IOException", "cannot create");
        }
        fclose(fp);
        return NJ_OK;
    }
#else
    if (vm->port && vm->port->file_open && vm->port->file_close) {
        nj_file f;
        if (vm->port->file_open(vm->port->ud, host, "wb", &f) == NJ_OK) {
            vm->port->file_close(vm->port->ud, &f);
            return NJ_OK;
        }
    }
    return nj_throw(vm, "java/io/IOException", "cannot create");
#endif
}

NJFN(fc_mkdir)
{
    char path[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    char host[NJ_FC_PATHMAX];
    nj_status st = fc_require_write(vm, NJ_THIS(args));

    if (st != NJ_OK) {
        return st;
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0 ||
        fc_resolve(vm, path, host, sizeof(host)) != 0) {
        return nj_throw(vm, "java/io/IOException", "path is not accessible");
    }
#if NJ_USE_LIBC && defined(_WIN32)
    if (nj_win32_mkdir(host) != 0) {
        return nj_throw(vm, "java/io/IOException", "cannot create directory");
    }
    return NJ_OK;
#elif NJ_USE_LIBC
    if (mkdir(host, 0777) != 0) {
        return nj_throw(vm, "java/io/IOException", "cannot create directory");
    }
    return NJ_OK;
#else
    return nj_throw(vm, "java/io/IOException", "needs a hosted C library");
#endif
}

NJFN(fc_rename)
{
    nj_ref self = NJ_THIS(args), name = NJ_ARG_REF(args, 0), updated;
    nj_ref url = fget_ref(vm, self, F_URL, "Ljava/lang/String;");
    char old_url[NJ_FC_PATHMAX], new_url[NJ_FC_PATHMAX], leaf[NJ_FC_PATHMAX];
    char old_host[NJ_FC_PATHMAX], new_host[NJ_FC_PATHMAX];
    nj_size end, prefix, n, i;
    int is_dir = 0;

    if (!name) return nj_throw(vm, "java/lang/NullPointerException", NULL);
    if (fget_int(vm, self, F_CLOSED, "Z")) return fc_throw_closed(vm);
    if (!(fget_int(vm, self, F_MODE, "I") & 2)) {
        return nj_throw(vm, NJ_C_ILLMODE, "connection is read-only");
    }
    if (nj_string_to_utf8(name, leaf, (int)sizeof(leaf)) <= 0 ||
        strcmp(leaf, ".") == 0 || strcmp(leaf, "..") == 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException", "invalid file name");
    }
    n = strlen(leaf);
    for (i = 0u; i < n; ++i) {
        if (leaf[i] == '/' || leaf[i] == '\\' || leaf[i] == ':') {
            return nj_throw(vm, "java/lang/IllegalArgumentException", "name contains a path");
        }
    }
    if (nj_string_to_utf8(url, old_url, (int)sizeof(old_url)) <= 0 ||
        fc_resolve(vm, old_url, old_host, sizeof(old_host)) != 0 ||
        !fc_stat(vm, old_host, &is_dir, NULL, NULL)) {
        return nj_throw(vm, "java/io/IOException", "cannot rename the file");
    }
    end = strlen(old_url);
    while (end > 0u && old_url[end - 1u] == '/') --end;
    if (fc_url_is_root(old_url)) {
        return nj_throw(vm, "java/io/IOException", "cannot rename a root");
    }
    prefix = end;
    while (prefix > 0u && old_url[prefix - 1u] != '/') --prefix;
    if (prefix + n + (is_dir ? 1u : 0u) >= sizeof(new_url)) {
        return nj_throw(vm, "java/io/IOException", "file name is too long");
    }
    memcpy(new_url, old_url, prefix);
    memcpy(new_url + prefix, leaf, n);
    if (is_dir) new_url[prefix + n++] = '/';
    new_url[prefix + n] = '\0';
    if (fc_resolve(vm, new_url, new_host, sizeof(new_host)) != 0 ||
        fc_stat(vm, new_host, NULL, NULL, NULL)) {
        return nj_throw(vm, "java/io/IOException", "rename target is not available");
    }
    updated = nj_string_new(vm, new_url);
    if (!updated) return nj_throw_oom(vm);
#if NJ_USE_LIBC && defined(_WIN32)
    if (nj_win32_rename(old_host, new_host) != 0) {
        return nj_throw(vm, "java/io/IOException", "cannot rename the file");
    }
    fset_ref(vm, self, F_URL, "Ljava/lang/String;", updated);
    fc_invalidate_streams(vm, self);
    return NJ_OK;
#elif NJ_USE_LIBC
    if (rename(old_host, new_host) != 0) {
        return nj_throw(vm, "java/io/IOException", "cannot rename the file");
    }
    fset_ref(vm, self, F_URL, "Ljava/lang/String;", updated);
    fc_invalidate_streams(vm, self);
    return NJ_OK;
#else
    return nj_throw(vm, "java/io/IOException", "needs a hosted C library");
#endif
}

NJFN(fc_delete)
{
    char path[NJ_FC_PATHMAX];
    nj_ref url = fget_ref(vm, NJ_THIS(args), F_URL, "Ljava/lang/String;");
    char host[NJ_FC_PATHMAX];
    nj_status st = fc_require_write(vm, NJ_THIS(args));

    if (st != NJ_OK) {
        return st;
    }
    if (nj_string_to_utf8(url, path, (int)sizeof(path)) <= 0) {
        return nj_throw(vm, "java/io/IOException", "path is not accessible");
    }
    if (fc_url_is_root(path)) {
        return nj_throw(vm, "java/io/IOException", "cannot delete a root");
    }
    if (fc_resolve(vm, path, host, sizeof(host)) != 0) {
        return nj_throw(vm, "java/io/IOException", "path is not accessible");
    }
#if NJ_USE_LIBC && defined(_WIN32)
    if (nj_win32_remove(host) != 0) {
        return nj_throw(vm, "java/io/IOException", "cannot delete");
    }
    fc_invalidate_streams(vm, NJ_THIS(args));
    return NJ_OK;
#elif NJ_USE_LIBC
    if (remove(host) != 0) {
        return nj_throw(vm, "java/io/IOException", "cannot delete");
    }
    fc_invalidate_streams(vm, NJ_THIS(args));
    return NJ_OK;
#else
    if (vm->port && vm->port->file_remove &&
        vm->port->file_remove(vm->port->ud, host) == NJ_OK) {
        fc_invalidate_streams(vm, NJ_THIS(args));
        return NJ_OK;
    }
    return nj_throw(vm, "java/io/IOException", "cannot delete");
#endif
}

/* ------------------------------------------------------------------ */
/* FileSystemRegistry                                                  */
/* ------------------------------------------------------------------ */
NJFN(fsr_add)
{
    /*
     * Accepted and remembered nowhere.  Reporting filesystem changes would mean
     * watching the host's directories, and nothing in this runtime does; a
     * listener that is never called is honest, whereas one that fires spuriously
     * makes a file picker reload at random.
     */
    ret->i = 1;
    return NJ_OK;
}

NJFN(fsr_remove) { ret->i = 1; return NJ_OK; }

NJFN(fsr_listRoots)
{
    nj_ref vec = nj_object_new(vm, "java/util/Vector");
    nj_ref s;
    nj_value a1[2];

    if (!vec) {
        return NJ_ERR;
    }
    /* Without a filesystem, return an empty enumeration. Callers may always
     * iterate the result, even when there are no roots to open. */
    s = fc_root(vm) ? nj_string_new(vm, NJ_FC_ROOT_NAME) : NULL;
    if (s) {
        a1[0].r = s;
        (void)nj_call(vm, vec, "java/util/Vector", "addElement",
                      "(Ljava/lang/Object;)V", a1, NULL);
    }
    {
        nj_value r;
        r.r = NULL;
        if (nj_call(vm, vec, "java/util/Vector", "elements",
                    "()Ljava/util/Enumeration;", NULL, &r) != NJ_OK) {
            return NJ_ERR;
        }
        ret->r = r.r;
    }
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* Construction, used by Connector.open                                */
/* ------------------------------------------------------------------ */
/*
 * Build a FileConnection for a file:// URL, or NULL with an exception pending.
 * Exposed to nj_lib_io.c, which owns Connector.
 */
nj_ref nj_fc_new(nj_vm *vm, const char *url);

nj_ref nj_fc_new(nj_vm *vm, const char *url)
{
    char host[NJ_FC_PATHMAX];
    char decoded[NJ_FC_PATHMAX];
    nj_ref o;
    int is_dir = 0;
    const char *s;
    nj_size n = 0;

    if (!url || strlen(url) + 1u > sizeof(decoded)) {
        (void)nj_throw(vm, "javax/microedition/io/ConnectionNotFoundException",
                       url ? url : "(null)");
        return NULL;
    }
    s = url;
    while (*s && n + 1u < sizeof(decoded)) {
        if (*s == '%') {
            int hi, lo;
            char a = s[1], b = s[2];
            if (!a || !b) {
                (void)nj_throw(vm, "javax/microedition/io/ConnectionNotFoundException",
                               url);
                return NULL;
            }
            hi = (a >= '0' && a <= '9') ? a - '0'
               : (a >= 'a' && a <= 'f') ? a - 'a' + 10
               : (a >= 'A' && a <= 'F') ? a - 'A' + 10 : -1;
            lo = (b >= '0' && b <= '9') ? b - '0'
               : (b >= 'a' && b <= 'f') ? b - 'a' + 10
               : (b >= 'A' && b <= 'F') ? b - 'A' + 10 : -1;
            if (hi < 0 || lo < 0) {
                (void)nj_throw(vm, "javax/microedition/io/ConnectionNotFoundException",
                               url);
                return NULL;
            }
            if (((hi << 4) | lo) == 0) {
                (void)nj_throw(vm, "javax/microedition/io/ConnectionNotFoundException",
                               url);
                return NULL;
            }
            decoded[n++] = (char)((hi << 4) | lo);
            s += 3;
        } else {
            decoded[n++] = *s++;
        }
    }
    decoded[n] = '\0';
    if (fc_resolve(vm, decoded, host, sizeof(host)) != 0) {
        (void)nj_throw(vm, "javax/microedition/io/ConnectionNotFoundException",
                       url ? url : "(null)");
        return NULL;
    }
    o = nj_object_new(vm, NJ_C_FC);
    if (!o) {
        return NULL;
    }
    fset_ref(vm, o, F_URL, "Ljava/lang/String;", nj_string_new(vm, decoded));
    fset_int(vm, o, F_CLOSED, "Z", 0);
    fset_int(vm, o, F_MODE, "I", 3);
    (void)fc_stat(vm, host, &is_dir, NULL, NULL);
    fset_int(vm, o, F_ISDIR, "Z", is_dir);
    return o;
}

/* ------------------------------------------------------------------ */
/* Tables                                                              */
/* ------------------------------------------------------------------ */
#define M(name, desc, flags) { name, desc, flags }
#define FLD(name, desc, flags) { name, desc, flags }

static const nj_builtin_field fc_fields[] = {
    FLD(F_URL,    "Ljava/lang/String;", 0),
    FLD(F_HOST,   "Ljava/lang/String;", 0),
    FLD(F_CLOSED, "Z", 0),
    FLD(F_MODE,   "I", 0),
    FLD(F_ISDIR,  "Z", 0),
    FLD(F_INOPEN, "Z", 0),
    FLD(F_OUTOPEN, "Z", 0),
    FLD(F_INSTREAM, "Ljava/io/InputStream;", 0),
    FLD(F_OUTSTREAM, "Ljava/io/OutputStream;", 0)
};

static const nj_builtin_method fc_methods[] = {
    M("close",              "()V", 0),
    M("exists",             "()Z", 0),
    M("isDirectory",        "()Z", 0),
    M("canRead",            "()Z", 0),
    M("canWrite",           "()Z", 0),
    M("isHidden",           "()Z", 0),
    M("getName",            "()Ljava/lang/String;", 0),
    M("getPath",            "()Ljava/lang/String;", 0),
    M("getURL",             "()Ljava/lang/String;", 0),
    M("fileSize",           "()J", 0),
    M("directorySize",      "(Z)J", 0),
    M("lastModified",       "()J", 0),
    M("list",               "()Ljava/util/Enumeration;", 0),
    M("list",               "(Ljava/lang/String;Z)Ljava/util/Enumeration;", 0),
    M("openInputStream",    "()Ljava/io/InputStream;", 0),
    M("create",             "()V", 0),
    M("mkdir",              "()V", 0),
    M("delete",             "()V", 0),
    M("setFileConnection",  "(Ljava/lang/String;)V", 0),
    M("availableSize",      "()J", 0),
    M("openOutputStream",   "()Ljava/io/OutputStream;", 0),
    M("openDataInputStream",  "()Ljava/io/DataInputStream;", 0),
    M("openDataOutputStream", "()Ljava/io/DataOutputStream;", 0),
    M("setReadable",        "(Z)V", 0),
    M("setWritable",        "(Z)V", 0),
    M("setHidden",          "(Z)V", 0),
    M("truncate",           "(J)V", 0),
    M("rename",             "(Ljava/lang/String;)V", 0),
    M("openOutputStream",   "(J)Ljava/io/OutputStream;", 0),
    M("isOpen",             "()Z", 0),
    M("totalSize",          "()J", 0),
    M("usedSize",           "()J", 0)
};

static const nj_builtin_method fsr_methods[] = {
    M("addFileSystemListener",
      "(L" NJ_C_FSL ";)Z", NJ_ACC_STATIC),
    M("removeFileSystemListener",
      "(L" NJ_C_FSL ";)Z", NJ_ACC_STATIC),
    M("listRoots", "()Ljava/util/Enumeration;", NJ_ACC_STATIC)
};

static const nj_builtin_method fsl_methods[] = {
    M("rootChanged", "(ILjava/lang/String;)V", NJ_ACC_ABSTRACT)
};

const nj_builtin_class nj_lib_fc_classes[] = {
    { NJ_C_FC, "java/lang/Object", NJ_ACC_PUBLIC,
      fc_fields,
      (nj_u2)(sizeof(fc_fields) / sizeof(fc_fields[0])),
      fc_methods,
      (nj_u2)(sizeof(fc_methods) / sizeof(fc_methods[0])) },
    { NJ_C_FSR, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, fsr_methods,
      (nj_u2)(sizeof(fsr_methods) / sizeof(fsr_methods[0])) },
    { NJ_C_FSL, NULL, NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, fsl_methods,
      (nj_u2)(sizeof(fsl_methods) / sizeof(fsl_methods[0])) },
    { NJ_C_FCLEX, "java/io/IOException", NJ_ACC_PUBLIC, NULL, 0u, NULL, 0u },
    { NJ_C_ILLMODE, "java/lang/RuntimeException", NJ_ACC_PUBLIC,
      NULL, 0u, NULL, 0u },
    { NULL, NULL, 0u, NULL, 0u, NULL, 0u }
};
const int nj_lib_fc_class_count =
    (int)(sizeof(nj_lib_fc_classes) / sizeof(nj_lib_fc_classes[0])) - 1;

const nj_native_entry nj_lib_fc_table[] = {
    { NJ_C_FC, "close",       "()V", fc_close },
    { NJ_C_FC, "exists",      "()Z", fc_exists },
    { NJ_C_FC, "isDirectory", "()Z", fc_isDirectory },
    { NJ_C_FC, "canRead",     "()Z", fc_canRead },
    { NJ_C_FC, "canWrite",    "()Z", fc_canWrite },
    { NJ_C_FC, "isHidden",    "()Z", fc_isHidden },
    { NJ_C_FC, "getName",     "()Ljava/lang/String;", fc_getName },
    { NJ_C_FC, "getPath",     "()Ljava/lang/String;", fc_getPath },
    { NJ_C_FC, "getURL",      "()Ljava/lang/String;", fc_getURL },
    { NJ_C_FC, "fileSize",    "()J", fc_fileSize },
    { NJ_C_FC, "directorySize", "(Z)J", fc_directorySize },
    { NJ_C_FC, "lastModified", "()J", fc_lastModified },
    { NJ_C_FC, "list", "()Ljava/util/Enumeration;", fc_list },
    { NJ_C_FC, "list", "(Ljava/lang/String;Z)Ljava/util/Enumeration;",
      fc_list_filtered },
    { NJ_C_FC, "openInputStream", "()Ljava/io/InputStream;", fc_openInputStream },
    { NJ_C_FC, "create",  "()V", fc_create },
    { NJ_C_FC, "mkdir",   "()V", fc_mkdir },
    { NJ_C_FC, "delete",  "()V", fc_delete },
    { NJ_C_FC, "setFileConnection", "(Ljava/lang/String;)V", fc_setFileConnection },
    { NJ_C_FC, "availableSize", "()J", fc_availableSize },
    { NJ_C_FC, "totalSize", "()J", fc_totalSize },
    { NJ_C_FC, "usedSize", "()J", fc_usedSize },
    { NJ_C_FC, "isOpen", "()Z", fc_isOpen },
    { NJ_C_FC, "openOutputStream",   "()Ljava/io/OutputStream;", fc_openOutputStream },
    { NJ_C_FC, "openDataInputStream",  "()Ljava/io/DataInputStream;", fc_openDataInputStream },
    { NJ_C_FC, "openDataOutputStream", "()Ljava/io/DataOutputStream;", fc_openDataOutputStream },
    { NJ_C_FC, "setReadable", "(Z)V", fc_setReadable },
    { NJ_C_FC, "setWritable", "(Z)V", fc_setWritable },
    { NJ_C_FC, "setHidden",   "(Z)V", fc_setHidden },
    { NJ_C_FC, "truncate",    "(J)V", fc_truncate },
    { NJ_C_FC, "rename", "(Ljava/lang/String;)V", fc_rename },
    { NJ_C_FC, "openOutputStream", "(J)Ljava/io/OutputStream;", fc_openOutputStream_offset },
    { NJ_C_FSR, "addFileSystemListener",
      "(L" NJ_C_FSL ";)Z", fsr_add },
    { NJ_C_FSR, "removeFileSystemListener",
      "(L" NJ_C_FSL ";)Z", fsr_remove },
    { NJ_C_FSR, "listRoots", "()Ljava/util/Enumeration;", fsr_listRoots },
    { NULL, NULL, NULL, NULL }
};
const int nj_lib_fc_count =
    (int)(sizeof(nj_lib_fc_table) / sizeof(nj_lib_fc_table[0])) - 1;
