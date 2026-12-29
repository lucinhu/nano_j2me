/* ------------------------------------------------------------------ */
/* TextField                                                           */
/* ------------------------------------------------------------------ */
/*
 * The MIDP constraint *values* are not in the order the names are usually
 * listed: ANY=0, EMAILADDR=1, NUMERIC=2, PHONENUMBER=3, URL=4, DECIMAL=5.
 * Getting this order wrong silently swaps URL and PHONENUMBER, which rejects
 * perfectly ordinary text.
 */
static int tf_is_valid_char(nj_s4 constraints, nj_u2 ch)
{
    nj_s4 kind = constraints & 0xFFFF;
    int ascii_printable = (ch >= 0x20u && ch < 0x7Fu);

    switch ((int)kind) {
    case 1:   /* EMAILADDR */
    case 4:   /* URL */
        return ascii_printable && ch != ' ';
    case 2:   /* NUMERIC */
        return (ch >= '0' && ch <= '9') || ch == '-';
    case 3:   /* PHONENUMBER */
        return (ch >= '0' && ch <= '9') || ch == '+' || ch == '*' ||
               ch == '#' || ch == 'p' || ch == 'w' || ch == ' ';
    case 5:   /* DECIMAL */
        return (ch >= '0' && ch <= '9') || ch == '.' || ch == '-';
    default:  /* ANY and the flag bits */
        return 1;
    }
}

/* All defined constraint kinds and modifier flags, no unknown bits. */
static int tf_constraints_ok(nj_s4 constraints)
{
    if (((nj_u4)constraints & ~0x3FFFFFu) != 0u) {
        return 0;
    }
    return (constraints & 0xFFFF) <= 5;
}

static int tf_allowed(nj_s4 constraints, const nj_u2 *s, int n)
{
    int i;
    int kind = constraints & 0xFFFF;

    if (n <= 0) {
        return 1;
    }
    if (kind == 2) {
        i = (s[0] == '-') ? 1 : 0;
        if (i == n) {
            return 0;
        }
        for (; i < n; i++) {
            if (s[i] < '0' || s[i] > '9') {
                return 0;
            }
        }
        return 1;
    }
    if (kind == 5) {
        i = (s[0] == '-') ? 1 : 0;
        if (i == n) {
            return 0;
        }
        if (s[i] == '.') {
            i++;
            if (i == n) {
                return 0;
            }
            for (; i < n; i++) {
                if (s[i] < '0' || s[i] > '9') {
                    return 0;
                }
            }
            return 1;
        }
        for (; i < n && s[i] >= '0' && s[i] <= '9'; i++) {
        }
        if (i < n) {
            if (s[i] != '.') {
                return 0;
            }
            i++;
            for (; i < n; i++) {
                if (s[i] < '0' || s[i] > '9') {
                    return 0;
                }
            }
        }
        return 1;
    }
    for (i = 0; i < n; i++) {
        if (!tf_is_valid_char(constraints, s[i])) {
            return 0;
        }
    }
    return 1;
}

/* Height in pixels for `n` characters at `width` pixels per line. */
static int text_height_for(nj_vm *vm, nj_ref str, int width, const nj_font *f)
{
    int lh = f ? f->height + 2 : UI_ITEM_H;
    NJ_UNUSED(vm);
    if (!str || width <= 0) {
        return lh;
    }
    {
        int lines = 1;
        int w = 0;
        nj_u4 i;
        for (i = 0u; i < nj_string_len(str); i++) {
            int cw = nj_font_char_width(f, nj_string_chars(str)[i]);
            if (w + cw > width) {
                lines++;
                w = 0;
            }
            w += cw;
        }
        return lines * lh;
    }
}

/*
 * MIDP 2.0 documents the initial contents of both TextBox and TextField as
 * "the text content, or null if the text is empty".  三国杀2．2美化版_1347
 * builds its user-creation TextBox with a null text and used to die with
 * NullPointerException in lk.<init> before the first frame was painted.
 */
static nj_ref text_or_empty(nj_vm *vm, nj_ref text)
{
    if (text) {
        return text;
    }
    return nj_string_new_n(vm, "", 0);
}

NJFN(tf_init)
{
    nj_ref self = NJ_THIS(args);
    nj_ref label = NJ_ARG_REF(args, 0);
    nj_ref text = NJ_ARG_REF(args, 1);
    nj_s4 max = NJ_ARG_INT(args, 2);
    nj_s4 constraints = NJ_ARG_INT(args, 3);
    nj_ref chars;

    (void)item_init(vm, th, args, ret);
    text = text_or_empty(vm, text);
    if (!text) {
        return nj_throw_oom(vm);
    }
    if (max <= 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "maxSize must be positive");
    }
    if (!tf_constraints_ok(constraints)) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "unknown constraints");
    }
    if (nj_string_len(text) > (nj_u4)max) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "initial text longer than maxSize");
    }
    if (!tf_allowed(constraints, nj_string_chars(text),
                    (int)nj_string_len(text))) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "initial text violates the constraints");
    }
    chars = nj_char_array_new(vm, (nj_u4)max);
    if (!chars) {
        return nj_throw_oom(vm);
    }
    if (nj_string_len(text) > 0u) {
        memcpy(chars->u.bytes, nj_string_chars(text),
               (nj_size)nj_string_len(text) * sizeof(nj_u2));
    }
    rput(vm, self, NJ_C_TEXTFIELD, "tfLabel", D_STR, label);
    rput(vm, self, NJ_C_TEXTFIELD, "tfText", D_STR, text);
    rput(vm, self, NJ_C_TEXTFIELD, "tfChars", D_CHARR, chars);
    fput(vm, self, NJ_C_TEXTFIELD, "tfMax", D_INT, max);
    fput(vm, self, NJ_C_TEXTFIELD, "tfConstraints", D_INT, constraints);
    fput(vm, self, NJ_C_TEXTFIELD, "tfCursor", D_INT,
         (nj_s4)nj_string_len(text));
    fput(vm, self, NJ_C_TEXTFIELD, "tfSelChar", D_INT, 0);
    fput(vm, self, NJ_C_TEXTFIELD, "tfInputMode", D_INT, -1);
    rput(vm, self, NJ_C_TEXTFIELD, "tfInputModeName", D_STR, NULL);
    return vm->exception ? NJ_ERR : NJ_OK;
}

/* Rebuild tfText/tfChars after any edit. */
static nj_status tf_sync(nj_vm *vm, nj_ref self, const nj_u2 *s, int n)
{
    nj_ref chars = rget(vm, self, NJ_C_TEXTFIELD, "tfChars", D_CHARR);
    nj_ref str;

    if (!chars || (nj_u4)n > chars->length) {
        return NJ_OK;
    }
    if (n > 0) {
        memcpy(chars->u.bytes, s, (nj_size)n * sizeof(nj_u2));
    }
    if ((nj_u4)n < chars->length) {
        memset((nj_u2 *)chars->u.bytes + n, 0,
               (nj_size)(chars->length - (nj_u4)n) * sizeof(nj_u2));
    }
    str = nj_new_string_utf16(vm, s, n);
    if (!str) {
        return nj_throw_oom(vm);
    }
    rput(vm, self, NJ_C_TEXTFIELD, "tfText", D_STR, str);
    return NJ_OK;
}

static nj_status tf_clear_text(nj_vm *vm, nj_ref self)
{
    nj_u2 zero = 0;
    fput(vm, self, NJ_C_TEXTFIELD, "tfCursor", D_INT, 0);
    if (tf_sync(vm, self, &zero, 0) != NJ_OK) {
        return NJ_ERR;
    }
    item_state_changed(vm, self);
    return NJ_OK;
}

NJFN(tf_getString)
{
    ret->r = rget(vm, NJ_THIS(args), NJ_C_TEXTFIELD, "tfText", D_STR);
    return NJ_OK;
}

NJFN(tf_setString)
{
    nj_ref self = NJ_THIS(args);
    nj_ref s = NJ_ARG_REF(args, 0);
    nj_s4 max = fget(vm, self, NJ_C_TEXTFIELD, "tfMax", D_INT);

    if (!s) {
        return tf_clear_text(vm, self);
    }
    if ((nj_s4)nj_string_len(s) > max) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "text longer than maxSize");
    }
    if (!tf_allowed(fget(vm, self, NJ_C_TEXTFIELD, "tfConstraints", D_INT),
                    nj_string_chars(s), (int)nj_string_len(s))) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "text violates the constraints");
    }
    if (tf_sync(vm, self, nj_string_chars(s), (int)nj_string_len(s)) != NJ_OK) {
        return NJ_ERR;
    }
    fput(vm, self, NJ_C_TEXTFIELD, "tfCursor", D_INT,
         (nj_s4)nj_string_len(s));
    item_state_changed(vm, self);
    return NJ_OK;
}

/* getChars(char[]) returns the number of characters copied (MIDP). */
NJFN(tf_getChars)
{
    nj_ref self = NJ_THIS(args);
    nj_ref dst = NJ_ARG_REF(args, 0);
    nj_ref src = rget(vm, self, NJ_C_TEXTFIELD, "tfChars", D_CHARR);
    nj_ref text = rget(vm, self, NJ_C_TEXTFIELD, "tfText", D_STR);
    nj_u4 n = 0u;

    if (!dst) {
        return nj_throw(vm, "java/lang/NullPointerException", NULL);
    }
    if (src && text) {
        n = nj_string_len(text);
        if (n > dst->length) {
            return nj_throw(vm, "java/lang/ArrayIndexOutOfBoundsException", NULL);
        }
        if (n > 0u) {
            memcpy(dst->u.bytes, src->u.bytes, (nj_size)n * sizeof(nj_u2));
        }
    }
    ret->i = (nj_s4)n;
    return NJ_OK;
}

NJFN(tf_setChars)
{
    nj_ref self = NJ_THIS(args);
    nj_ref src = NJ_ARG_REF(args, 0);
    nj_s4 off = NJ_ARG_INT(args, 1);
    nj_s4 len = NJ_ARG_INT(args, 2);
    nj_s4 max = fget(vm, self, NJ_C_TEXTFIELD, "tfMax", D_INT);

    if (!src) {
        return tf_clear_text(vm, self);
    }
    if (off < 0 || len < 0 || (nj_u4)off > src->length ||
        (nj_u4)len > src->length - (nj_u4)off) {
        return nj_throw(vm, "java/lang/ArrayIndexOutOfBoundsException", NULL);
    }
    if (len > max) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "text longer than maxSize");
    }
    if (!tf_allowed(fget(vm, self, NJ_C_TEXTFIELD, "tfConstraints", D_INT),
                    (const nj_u2 *)src->u.bytes + off, (int)len)) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "text violates the constraints");
    }
    if (tf_sync(vm, self, (const nj_u2 *)src->u.bytes + off, (int)len) != NJ_OK) {
        return NJ_ERR;
    }
    fput(vm, self, NJ_C_TEXTFIELD, "tfCursor", D_INT, len);
    item_state_changed(vm, self);
    return NJ_OK;
}

NJFN(tf_size)
{
    nj_ref s = rget(vm, NJ_THIS(args), NJ_C_TEXTFIELD, "tfText", D_STR);
    ret->i = s ? (nj_s4)nj_string_len(s) : 0;
    return NJ_OK;
}

NJFN(tf_getMaxSize)
{
    ret->i = fget(vm, NJ_THIS(args), NJ_C_TEXTFIELD, "tfMax", D_INT);
    return NJ_OK;
}

NJFN(tf_setMaxSize)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 max = NJ_ARG_INT(args, 0);
    nj_ref chars;
    nj_ref text = rget(vm, self, NJ_C_TEXTFIELD, "tfText", D_STR);
    nj_s4 len = text ? (nj_s4)nj_string_len(text) : 0;
    nj_s4 newlen;
    nj_s4 constraints;
    nj_s4 cursor;

    if (max <= 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "maxSize must be positive");
    }
    newlen = len > max ? max : len;
    constraints = fget(vm, self, NJ_C_TEXTFIELD, "tfConstraints", D_INT);
    if (newlen != len &&
        !tf_allowed(constraints, nj_string_chars(text), (int)newlen)) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "truncated text violates the constraints");
    }
    chars = nj_char_array_new(vm, (nj_u4)max);
    if (!chars) {
        return nj_throw_oom(vm);
    }
    if (newlen > 0) {
        memcpy(chars->u.bytes, nj_string_chars(text),
               (nj_size)newlen * sizeof(nj_u2));
    }
    rput(vm, self, NJ_C_TEXTFIELD, "tfChars", D_CHARR, chars);
    fput(vm, self, NJ_C_TEXTFIELD, "tfMax", D_INT, max);
    if (newlen != len) {
        if (tf_sync(vm, self, nj_string_chars(text), (int)newlen) != NJ_OK) {
            return NJ_ERR;
        }
        item_state_changed(vm, self);
    }
    cursor = fget(vm, self, NJ_C_TEXTFIELD, "tfCursor", D_INT);
    if (cursor > newlen) {
        fput(vm, self, NJ_C_TEXTFIELD, "tfCursor", D_INT, newlen);
    }
    ret->i = max;
    return NJ_OK;
}

NJFN(tf_getConstraints)
{
    ret->i = fget(vm, NJ_THIS(args), NJ_C_TEXTFIELD, "tfConstraints", D_INT);
    return NJ_OK;
}

NJFN(tf_setConstraints)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 c = NJ_ARG_INT(args, 0);
    nj_ref text = rget(vm, self, NJ_C_TEXTFIELD, "tfText", D_STR);

    if (!tf_constraints_ok(c)) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "unknown constraints");
    }
    fput(vm, self, NJ_C_TEXTFIELD, "tfConstraints", D_INT, c);
    if (text && !tf_allowed(c, nj_string_chars(text),
                            (int)nj_string_len(text))) {
        return tf_clear_text(vm, self);
    }
    return NJ_OK;
}

NJFN(tf_setInitialInputMode)
{
    nj_ref self = NJ_THIS(args);
    nj_ref s = NJ_ARG_REF(args, 0);
    rput(vm, self, NJ_C_TEXTFIELD, "tfInputModeName", D_STR, s);
    return NJ_OK;
}

NJFN(tf_getInitialInputMode)
{
    ret->r = rget(vm, NJ_THIS(args), NJ_C_TEXTFIELD, "tfInputModeName", D_STR);
    return NJ_OK;
}

static nj_status tf_insert_on(nj_vm *vm, nj_ref self, nj_value *args)
{
    nj_ref src = NJ_ARG_REF(args, 0);
    nj_s4 off = NJ_ARG_INT(args, 1);
    nj_s4 len = NJ_ARG_INT(args, 2);
    nj_s4 at = NJ_ARG_INT(args, 3);
    nj_ref text = rget(vm, self, NJ_C_TEXTFIELD, "tfText", D_STR);
    nj_s4 cur = text ? (nj_s4)nj_string_len(text) : 0;
    nj_s4 max = fget(vm, self, NJ_C_TEXTFIELD, "tfMax", D_INT);
    nj_u2 *buf;
    nj_s4 constraints;
    const nj_u2 *srcp;

    if (!src) {
        return nj_throw(vm, "java/lang/NullPointerException", NULL);
    }
    srcp = (const nj_u2 *)src->u.bytes;
    if (src->kind == NJ_OBJ_STRING) {
        srcp = nj_string_chars(src);
        if (off < 0 || len < 0 || (nj_u4)off > nj_string_len(src) ||
            (nj_u4)len > nj_string_len(src) - (nj_u4)off) {
            return nj_throw(vm, "java/lang/StringIndexOutOfBoundsException", NULL);
        }
    } else if (off < 0 || len < 0 || (nj_u4)off > src->length ||
               (nj_u4)len > src->length - (nj_u4)off) {
        return nj_throw(vm, "java/lang/ArrayIndexOutOfBoundsException", NULL);
    }
    if (at < 0) {
        at = 0;
    } else if (at > cur) {
        at = cur;
    }
    if (len > max - cur) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "text longer than maxSize");
    }
    constraints = fget(vm, self, NJ_C_TEXTFIELD, "tfConstraints", D_INT);
    buf = (nj_u2 *)nj_host_alloc(vm, ((nj_size)cur + (nj_size)len + 1u) *
                                     sizeof(nj_u2));
    if (!buf) {
        return nj_throw_oom(vm);
    }
    if (cur > 0) {
        memcpy(buf, nj_string_chars(text), (nj_size)at * sizeof(nj_u2));
    }
    memcpy(buf + at, srcp + off, (nj_size)len * sizeof(nj_u2));
    if (cur > at) {
        memcpy(buf + at + len, nj_string_chars(text) + at,
               (nj_size)(cur - at) * sizeof(nj_u2));
    }
    if (!tf_allowed(constraints, buf, (int)(cur + len))) {
        nj_host_free(vm, buf);
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "text violates the constraints");
    }
    {
        nj_status st = tf_sync(vm, self, buf, (int)(cur + len));
        nj_host_free(vm, buf);
        if (st != NJ_OK) {
            return st;
        }
    }
    fput(vm, self, NJ_C_TEXTFIELD, "tfCursor", D_INT, at + len);
    return NJ_OK;
}

NJFN(tf_insert)
{
    return tf_insert_on(vm, NJ_THIS(args), args);
}

/* insert(String src, int position) - the MIDP 2.0 String overload. */
NJFN(tf_insert_str)
{
    nj_ref str = NJ_ARG_REF(args, 0);
    nj_s4 at = NJ_ARG_INT(args, 1);
    nj_value a[4];

    if (!str) {
        return nj_throw(vm, "java/lang/NullPointerException", "text is null");
    }
    a[0].r = str;
    a[1].i = 0;
    a[2].i = (nj_s4)nj_string_len(str);
    a[3].i = at;
    return tf_insert_on(vm, NJ_THIS(args), a);
}

NJFN(tf_delete)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 off = NJ_ARG_INT(args, 0);
    nj_s4 len = NJ_ARG_INT(args, 1);
    nj_ref text = rget(vm, self, NJ_C_TEXTFIELD, "tfText", D_STR);
    nj_s4 cur = text ? (nj_s4)nj_string_len(text) : 0;
    nj_u2 *buf;

    if (off < 0 || len < 0 || off > cur || len > cur - off) {
        return nj_throw(vm, "java/lang/StringIndexOutOfBoundsException", NULL);
    }
    if (len == 0) {
        return NJ_OK;
    }
    buf = (nj_u2 *)nj_host_alloc(vm, ((nj_size)cur + 1u) * sizeof(nj_u2));
    if (!buf) {
        return nj_throw_oom(vm);
    }
    if (off > 0) {
        memcpy(buf, nj_string_chars(text), (nj_size)off * sizeof(nj_u2));
    }
    if (cur > off + len) {
        memcpy(buf + off, nj_string_chars(text) + off + len,
               (nj_size)(cur - off - len) * sizeof(nj_u2));
    }
    if (!tf_allowed(fget(vm, self, NJ_C_TEXTFIELD, "tfConstraints", D_INT),
                    buf, (int)(cur - len))) {
        nj_host_free(vm, buf);
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "text violates the constraints");
    }
    {
        nj_status st = tf_sync(vm, self, buf, (int)(cur - len));
        nj_host_free(vm, buf);
        if (st != NJ_OK) {
            return st;
        }
    }
    {
        nj_s4 cursor = fget(vm, self, NJ_C_TEXTFIELD, "tfCursor", D_INT);
        if (cursor > off + len) {
            cursor -= len;
        } else if (cursor > off) {
            cursor = off;
        }
        if (cursor > cur - len) {
            cursor = cur - len;
        }
        fput(vm, self, NJ_C_TEXTFIELD, "tfCursor", D_INT, cursor);
    }
    return NJ_OK;
}

NJFN(tf_njText)
{
    ret->r = rget(vm, NJ_THIS(args), NJ_C_TEXTFIELD, "tfText", D_STR);
    return NJ_OK;
}

/* TextField.getCaretPosition(): the same insertion point, from tfCursor. */
NJFN(tf_getCaretPosition)
{
    ret->i = fget(vm, NJ_THIS(args), NJ_C_TEXTFIELD, "tfCursor", D_INT);
    return NJ_OK;
}

NJFN(tf_njHeight)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 w = NJ_ARG_INT(args, 0);
    nj_ref text = rget(vm, self, NJ_C_TEXTFIELD, "tfText", D_STR);
    nj_s4 pref = fget(vm, self, NJ_C_ITEM, "itPrefH", D_INT);
    const nj_font *f = nj_midp_font_for(vm, NULL);

    if (pref > 0) {
        ret->i = pref;
        return NJ_OK;
    }
    ret->i = text_height_for(vm, text, (int)w, f);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* ChoiceGroup                                                         */
/* ------------------------------------------------------------------ */
/*
 * A ChoiceGroup keeps three parallel arrays (text, image, selected flag) plus
 * the element count and the cursor.  The contract of nj_midp.h says nothing
 * about them, so the names are local to this file - but they are ordinary Java
 * fields, so the GC keeps them alive and there is no side table.
 */
static nj_status cg_append_common(nj_vm *vm, nj_ref self, nj_ref str,
                                  nj_ref img);
static nj_status cg_insert_common(nj_vm *vm, nj_ref self, nj_s4 at,
                                  nj_ref str, nj_ref img);

/* ChoiceGroup(String label, int choiceType) */
static nj_status cg_init_common(nj_vm *vm, nj_ref self, nj_value *args,
                                nj_s4 type)
{
    nj_ref label = NJ_ARG_REF(args, 0);

    item_init_on(vm, self);
    /* ChoiceGroup accepts EXCLUSIVE, MULTIPLE and (MIDP 2.0) POPUP; IMPLICIT
     * is a List-only mode and a real handset rejects it here.  BT INFOx calls
     * `new ChoiceGroup(label, Choice.POPUP)` with the literal 4. */
    if (type != NJ_CHOICE_EXCLUSIVE && type != NJ_CHOICE_MULTIPLE &&
        type != NJ_CHOICE_POPUP) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "choice type must be EXCLUSIVE, MULTIPLE or POPUP");
    }
    rput(vm, self, NJ_C_ITEM, "itLabel", D_STR, label);
    fput(vm, self, NJ_C_CHOICEGROUP, "cgType", D_INT, type);
    rput(vm, self, NJ_C_CHOICEGROUP, "cgLabel", D_STR, label);
    rput(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR, NULL);
    rput(vm, self, NJ_C_CHOICEGROUP, "cgImages", D_IMGARR, NULL);
    rput(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z", NULL);
    rput(vm, self, NJ_C_CHOICEGROUP, "cgFonts", D_FONTARR, NULL);
    rput(vm, self, NJ_C_CHOICEGROUP, "cgFont", D_FONT, NULL);
    fput(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT, 0);
    fput(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT, -1);
    fput(vm, self, NJ_C_CHOICEGROUP, "cgFit", D_INT, 0);
    return vm->exception ? NJ_ERR : NJ_OK;
}

NJFN(cg_init)
{
    return cg_init_common(vm, NJ_THIS(args), args, NJ_ARG_INT(args, 1));
}

/* ChoiceGroup(String label, int type, String[] strings, Image[] images) */
NJFN(cg_init_arrays)
{
    nj_ref self = NJ_THIS(args);
    nj_ref strs = NJ_ARG_REF(args, 2);
    nj_ref imgs = NJ_ARG_REF(args, 3);
    nj_u4 i;

    if (cg_init_common(vm, self, args, NJ_ARG_INT(args, 1)) != NJ_OK) {
        return NJ_ERR;
    }
    /*
     * The image array is optional: MIDP says the constructor throws
     * NullPointerException when stringElements is null, and says nothing of the
     * kind about imageElements ("may be null" - a list without pictures).  A
     * title that passes null images used to die here before its first frame.
     */
    if (!strs) {
        return nj_throw(vm, "java/lang/NullPointerException",
                        "strings must not be null");
    }
    if (imgs && strs->length != imgs->length) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "strings and images differ in length");
    }
    for (i = 0u; i < strs->length; i++) {
        nj_ref str = nj_array_get_ref(strs, i);
        if (!str) {
            return nj_throw(vm, "java/lang/NullPointerException",
                            "element is null");
        }
        if (cg_append_common(vm, self, str,
                             imgs ? nj_array_get_ref(imgs, i) : NULL) != NJ_OK) {
            return NJ_ERR;
        }
    }
    return NJ_OK;
}

/* Grow the parallel arrays so that `need` elements fit. */
static nj_status cg_ensure(nj_vm *vm, nj_ref self, int need)
{
    nj_ref strs = rget(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR);
    nj_ref imgs = rget(vm, self, NJ_C_CHOICEGROUP, "cgImages", D_IMGARR);
    nj_ref sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    nj_ref fonts = rget(vm, self, NJ_C_CHOICEGROUP, "cgFonts", D_FONTARR);
    nj_u4 cur = strs ? strs->length : 0u;

    if ((nj_u4)need <= cur && strs && imgs && sels && fonts) {
        return NJ_OK;
    }
    {
        nj_u4 cap = cur ? cur : 4u;
        nj_ref ns, ni, nf, nof;
        nj_u4 i;
        while (cap < (nj_u4)need) {
            cap *= 2u;
        }
        ns = nj_object_array_new(vm, "java/lang/String", cap);
        ni = nj_object_array_new(vm, NJ_C_IMAGE, cap);
        nf = nj_array_new_of(vm, "[Z", cap);
        nof = nj_object_array_new(vm, "javax/microedition/lcdui/Font", cap);
        if (!ns || !ni || !nf || !nof) {
            return nj_throw_oom(vm);
        }
        for (i = 0u; i < cur; i++) {
            if (strs) { nj_array_set_ref(ns, i, nj_array_get_ref(strs, i)); }
            if (imgs) { nj_array_set_ref(ni, i, nj_array_get_ref(imgs, i)); }
            if (sels) { nf->u.bytes[i] = sels->u.bytes[i]; }
            if (fonts) { nj_array_set_ref(nof, i, nj_array_get_ref(fonts, i)); }
        }
        rput(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR, ns);
        rput(vm, self, NJ_C_CHOICEGROUP, "cgImages", D_IMGARR, ni);
        rput(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z", nf);
        rput(vm, self, NJ_C_CHOICEGROUP, "cgFonts", D_FONTARR, nof);
    }
    return NJ_OK;
}

/* Move every element from `from` to the end one slot right (or left). */
static void cg_shift(nj_vm *vm, nj_ref self, int from, int to)
{
    nj_ref strs = rget(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR);
    nj_ref imgs = rget(vm, self, NJ_C_CHOICEGROUP, "cgImages", D_IMGARR);
    nj_ref sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    nj_ref fonts = rget(vm, self, NJ_C_CHOICEGROUP, "cgFonts", D_FONTARR);
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    int i;

    if (!strs || !imgs || !sels || !fonts || from == to) {
        return;
    }
    if (to > from) {
        for (i = n - 1; i >= from; i--) {
            nj_array_set_ref(strs, (nj_u4)(i + 1), nj_array_get_ref(strs, (nj_u4)i));
            nj_array_set_ref(imgs, (nj_u4)(i + 1), nj_array_get_ref(imgs, (nj_u4)i));
            nj_array_set_ref(fonts, (nj_u4)(i + 1), nj_array_get_ref(fonts, (nj_u4)i));
            sels->u.bytes[i + 1] = sels->u.bytes[i];
        }
        nj_array_set_ref(strs, (nj_u4)from, NULL);
        nj_array_set_ref(imgs, (nj_u4)from, NULL);
        nj_array_set_ref(fonts, (nj_u4)from, NULL);
        sels->u.bytes[from] = 0;
    } else {
        for (i = from; i < n; i++) {
            nj_array_set_ref(strs, (nj_u4)(i - 1), nj_array_get_ref(strs, (nj_u4)i));
            nj_array_set_ref(imgs, (nj_u4)(i - 1), nj_array_get_ref(imgs, (nj_u4)i));
            nj_array_set_ref(fonts, (nj_u4)(i - 1), nj_array_get_ref(fonts, (nj_u4)i));
            sels->u.bytes[i - 1] = sels->u.bytes[i];
        }
        nj_array_set_ref(strs, (nj_u4)(n - 1), NULL);
        nj_array_set_ref(imgs, (nj_u4)(n - 1), NULL);
        nj_array_set_ref(fonts, (nj_u4)(n - 1), NULL);
        sels->u.bytes[n - 1] = 0;
    }
}

static nj_status cg_append_common(nj_vm *vm, nj_ref self, nj_ref str,
                                  nj_ref img)
{
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    return cg_insert_common(vm, self, n, str, img);
}

static nj_status cg_append_result(nj_vm *vm, nj_ref self, nj_ref str,
                                 nj_ref img, nj_value *ret)
{
    nj_status st = cg_append_common(vm, self, str, img);
    if (st != NJ_OK) {
        return st;
    }
    ret->i = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT) - 1;
    return NJ_OK;
}

NJFN(cg_append)
{
    return cg_append_result(vm, NJ_THIS(args), NJ_ARG_REF(args, 0), NULL, ret);
}

/* append(String, Image) exists with an int result (MIDP) and a void result
 * (the compile stubs); both are declared and bound to this native. */
NJFN(cg_append_img)
{
    return cg_append_result(vm, NJ_THIS(args), NJ_ARG_REF(args, 0),
                            NJ_ARG_REF(args, 1), ret);
}

static nj_status cg_insert_common(nj_vm *vm, nj_ref self, nj_s4 at, nj_ref str,
                                  nj_ref img)
{
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    nj_s4 type = fget(vm, self, NJ_C_CHOICEGROUP, "cgType", D_INT);
    nj_s4 idx;
    nj_ref strs;
    nj_ref imgs;
    nj_ref sels;
    nj_ref fonts;

    if (!str) {
        return nj_throw(vm, "java/lang/NullPointerException", "text is null");
    }
    if (at < 0 || at > n) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    if (img && fget(vm, self, NJ_C_CHOICEGROUP, "cgType", D_INT) == 3) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "IMPLICIT ChoiceGroup cannot hold images");
    }
    if (cg_ensure(vm, self, (int)n + 1) != NJ_OK) {
        return NJ_ERR;
    }
    idx = fget(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT);
    cg_shift(vm, self, (int)at, (int)at + 1);
    strs = rget(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR);
    imgs = rget(vm, self, NJ_C_CHOICEGROUP, "cgImages", D_IMGARR);
    sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    fonts = rget(vm, self, NJ_C_CHOICEGROUP, "cgFonts", D_FONTARR);
    nj_array_set_ref(strs, (nj_u4)at, str);
    nj_array_set_ref(imgs, (nj_u4)at, img);
    nj_array_set_ref(fonts, (nj_u4)at, NULL);
    sels->u.bytes[at] = 0;
    fput(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT, n + 1);
    if (n == 0) {
        idx = 0;
    } else if (idx < 0) {
        idx = 0;
    } else if (idx >= at) {
        idx++;
    }
    if (idx >= n + 1) {
        idx = n;
    }
    if (type != NJ_CHOICE_MULTIPLE) {
        /* The selected element travels with the shifted selection flag;
         * an empty group selects the newly inserted first element. */
        memset(sels->u.bytes, 0, sels->length);
        sels->u.bytes[idx] = 1;
    }
    fput(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT, idx);
    return NJ_OK;
}

NJFN(cg_insert)
{
    return cg_insert_common(vm, NJ_THIS(args), NJ_ARG_INT(args, 0),
                            NJ_ARG_REF(args, 1), NULL);
}

NJFN(cg_insert_img)
{
    return cg_insert_common(vm, NJ_THIS(args), NJ_ARG_INT(args, 0),
                            NJ_ARG_REF(args, 1), NJ_ARG_REF(args, 2));
}

/* set(int index, String text, Image image) */
NJFN(cg_set)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_ref str = NJ_ARG_REF(args, 1);
    nj_ref img = NJ_ARG_REF(args, 2);
    nj_ref strs;
    nj_ref imgs;
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);

    if (!str) {
        return nj_throw(vm, "java/lang/NullPointerException", "text is null");
    }
    if (at < 0 || at >= n) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    if (img && fget(vm, self, NJ_C_CHOICEGROUP, "cgType", D_INT) ==
               NJ_CHOICE_IMPLICIT) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "IMPLICIT ChoiceGroup cannot hold images");
    }
    strs = rget(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR);
    imgs = rget(vm, self, NJ_C_CHOICEGROUP, "cgImages", D_IMGARR);
    if (!strs || !imgs || (nj_u4)at >= strs->length) {
        return NJ_OK;
    }
    nj_array_set_ref(strs, (nj_u4)at, str);
    nj_array_set_ref(imgs, (nj_u4)at, img);
    return NJ_OK;
}

NJFN(cg_delete)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    nj_s4 type = fget(vm, self, NJ_C_CHOICEGROUP, "cgType", D_INT);
    nj_s4 idx = fget(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT);
    nj_ref sels;

    if (at < 0 || at >= n) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    cg_shift(vm, self, (int)at + 1, (int)at);
    fput(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT, n - 1);
    if (n - 1 <= 0) {
        idx = -1;
    } else {
        if (idx < 0) {
            idx = 0;
        } else if (idx > at) {
            idx--;
        } else if (idx == at) {
            idx = (at < n - 1) ? at : (n - 2);
        }
        if (idx >= n - 1) {
            idx = n - 2;
        }
    }
    sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    if (sels) {
        if (type != NJ_CHOICE_MULTIPLE) {
            memset(sels->u.bytes, 0, sels->length);
            if (idx >= 0) {
                sels->u.bytes[idx] = 1;
            }
        } else if (idx < 0) {
            memset(sels->u.bytes, 0, sels->length);
        }
    }
    fput(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT, idx);
    return NJ_OK;
}

NJFN(cg_deleteAll)
{
    nj_ref self = NJ_THIS(args);
    nj_ref strs = rget(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR);
    nj_ref imgs = rget(vm, self, NJ_C_CHOICEGROUP, "cgImages", D_IMGARR);
    nj_ref sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    nj_ref fonts = rget(vm, self, NJ_C_CHOICEGROUP, "cgFonts", D_FONTARR);
    nj_u4 i;

    if (strs) {
        for (i = 0u; i < strs->length; i++) {
            nj_array_set_ref(strs, i, NULL);
        }
    }
    if (imgs) {
        for (i = 0u; i < imgs->length; i++) {
            nj_array_set_ref(imgs, i, NULL);
        }
    }
    if (sels) {
        memset(sels->u.bytes, 0, sels->length);
    }
    if (fonts) {
        for (i = 0u; i < fonts->length; i++) {
            nj_array_set_ref(fonts, i, NULL);
        }
    }
    fput(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT, 0);
    fput(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT, -1);
    return NJ_OK;
}

NJFN(cg_size)
{
    ret->i = fget(vm, NJ_THIS(args), NJ_C_CHOICEGROUP, "cgCount", D_INT);
    return NJ_OK;
}

NJFN(cg_getString)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_ref strs = rget(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR);
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);

    if (at < 0 || at >= n || !strs || (nj_u4)at >= strs->length) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    ret->r = nj_array_get_ref(strs, (nj_u4)at);
    return NJ_OK;
}

NJFN(cg_setString)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_ref s = NJ_ARG_REF(args, 1);
    nj_ref strs = rget(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR);
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);

    if (!s) {
        return nj_throw(vm, "java/lang/NullPointerException", "text is null");
    }
    if (at < 0 || at >= n || !strs || (nj_u4)at >= strs->length) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    nj_array_set_ref(strs, (nj_u4)at, s);
    return NJ_OK;
}

NJFN(cg_getImage)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_ref imgs = rget(vm, self, NJ_C_CHOICEGROUP, "cgImages", D_IMGARR);
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);

    if (at < 0 || at >= n || !imgs || (nj_u4)at >= imgs->length) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    ret->r = nj_array_get_ref(imgs, (nj_u4)at);
    return NJ_OK;
}

NJFN(cg_setImage)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_ref img = NJ_ARG_REF(args, 1);
    nj_ref imgs = rget(vm, self, NJ_C_CHOICEGROUP, "cgImages", D_IMGARR);
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);

    if (at < 0 || at >= n || !imgs || (nj_u4)at >= imgs->length) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    nj_array_set_ref(imgs, (nj_u4)at, img);
    return NJ_OK;
}

NJFN(cg_isSelected)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_ref sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);

    if (at < 0 || at >= n || !sels || (nj_u4)at >= sels->length) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    ret->i = sels->u.bytes[at] ? 1 : 0;
    return NJ_OK;
}

static nj_status cg_set_selected(nj_vm *vm, nj_ref self, nj_s4 at, int on)
{
    nj_ref sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    nj_s4 type;

    if (at < 0 || at >= n || !sels || (nj_u4)at >= sels->length) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    type = fget(vm, self, NJ_C_CHOICEGROUP, "cgType", D_INT);
    if (type != NJ_CHOICE_MULTIPLE) {
        if (!on) {
            return NJ_OK;
        }
        nj_u4 i;
        for (i = 0u; i < sels->length; i++) {
            sels->u.bytes[i] = 0;
        }
        sels->u.bytes[at] = 1;
    } else {
        sels->u.bytes[at] = on ? 1 : 0;
    }
    fput(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT, at);
    return NJ_OK;
}

NJFN(cg_setSelectedIndex)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_status st = cg_set_selected(vm, self, at, 1);
    if (st != NJ_OK) {
        return st;
    }
    item_state_changed(vm, self);
    return NJ_OK;
}

/* setSelectedIndex(int index, boolean selected) */
NJFN(cg_setSelectedIndex2)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_s4 on = NJ_ARG_INT(args, 1) ? 1 : 0;
    nj_status st = cg_set_selected(vm, self, at, on);
    if (st != NJ_OK) {
        return st;
    }
    item_state_changed(vm, self);
    return NJ_OK;
}

NJFN(cg_setSelectedFlags)
{
    nj_ref self = NJ_THIS(args);
    nj_ref flags = NJ_ARG_REF(args, 0);
    nj_ref sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    nj_s4 type = fget(vm, self, NJ_C_CHOICEGROUP, "cgType", D_INT);
    nj_u4 i;
    nj_s4 idx = -1;

    if (!flags) {
        return nj_throw(vm, "java/lang/NullPointerException", "flags is null");
    }
    if (flags->length < (nj_u4)n) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "flags is shorter than the group");
    }
    if (n <= 0) {
        fput(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT, -1);
        return NJ_OK;
    }
    if (!sels) {
        if (cg_ensure(vm, self, (int)n) != NJ_OK) {
            return NJ_ERR;
        }
        sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    }
    if (!sels) {
        return NJ_ERR;
    }
    if (type == NJ_CHOICE_MULTIPLE) {
        for (i = 0u; i < (nj_u4)n; i++) {
            sels->u.bytes[i] = flags->u.bytes[i] ? 1u : 0u;
        }
        for (i = (nj_u4)n; i < sels->length; i++) {
            sels->u.bytes[i] = 0u;
        }
        idx = fget(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT);
        if (idx < 0 || idx >= n) {
            idx = 0;
        }
    } else {
        for (i = 0u; i < (nj_u4)n; i++) {
            if (flags->u.bytes[i]) {
                idx = (nj_s4)i;
                break;
            }
        }
        if (idx < 0) {
            idx = 0;
        }
        memset(sels->u.bytes, 0, sels->length);
        sels->u.bytes[idx] = 1u;
    }
    fput(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT, idx);
    return NJ_OK;
}

NJFN(cg_getSelectedFlags)
{
    nj_ref self = NJ_THIS(args);
    nj_ref flags = NJ_ARG_REF(args, 0);
    nj_ref sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    nj_s4 i;
    int count = 0;

    if (!flags) {
        return nj_throw(vm, "java/lang/NullPointerException", "flags is null");
    }
    if (flags->length < (nj_u4)n) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "flags is shorter than the group");
    }
    for (i = 0; i < n; i++) {
        int on = 0;
        if (sels && (nj_u4)i < sels->length) {
            on = sels->u.bytes[i] ? 1 : 0;
        }
        if ((nj_u4)i < flags->length) {
            flags->u.bytes[i] = (nj_u1)on;
        }
        count += on;
    }
    for (i = n; (nj_u4)i < flags->length; i++) {
        flags->u.bytes[i] = 0u;
    }
    ret->i = count;
    return NJ_OK;
}

NJFN(cg_getSelectedIndex)
{
    nj_ref self = NJ_THIS(args);
    nj_ref sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    nj_s4 i;

    if (fget(vm, self, NJ_C_CHOICEGROUP, "cgType", D_INT) ==
            NJ_CHOICE_MULTIPLE || n <= 0 || !sels) {
        ret->i = -1;
        return NJ_OK;
    }
    for (i = 0; i < n && (nj_u4)i < sels->length; i++) {
        if (sels->u.bytes[i]) {
            ret->i = i;
            return NJ_OK;
        }
    }
    ret->i = -1;
    return NJ_OK;
}

NJFN(cg_getFitPolicy)
{
    ret->i = fget(vm, NJ_THIS(args), NJ_C_CHOICEGROUP, "cgFit", D_INT);
    return NJ_OK;
}

NJFN(cg_setFitPolicy)
{
    nj_s4 policy = NJ_ARG_INT(args, 0);
    if (policy < 0 || policy > 2) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "invalid fit policy");
    }
    fput(vm, NJ_THIS(args), NJ_C_CHOICEGROUP, "cgFit", D_INT, policy);
    return NJ_OK;
}

NJFN(cg_setFont)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_ref f = NJ_ARG_REF(args, 1);
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    nj_ref fonts;

    if (at < 0 || at >= n) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    fonts = rget(vm, self, NJ_C_CHOICEGROUP, "cgFonts", D_FONTARR);
    if (!fonts || (nj_u4)at >= fonts->length) {
        if (cg_ensure(vm, self, (int)n) != NJ_OK) {
            return NJ_ERR;
        }
        fonts = rget(vm, self, NJ_C_CHOICEGROUP, "cgFonts", D_FONTARR);
    }
    if (!fonts) {
        return NJ_ERR;
    }
    nj_array_set_ref(fonts, (nj_u4)at, f);
    return NJ_OK;
}

NJFN(cg_getFont)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 at = NJ_ARG_INT(args, 0);
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    nj_ref fonts;
    nj_ref f;

    if (at < 0 || at >= n) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException", NULL);
    }
    fonts = rget(vm, self, NJ_C_CHOICEGROUP, "cgFonts", D_FONTARR);
    f = (fonts && (nj_u4)at < fonts->length)
            ? nj_array_get_ref(fonts, (nj_u4)at) : NULL;
    if (!f) {
        f = rgets(vm, NJ_C_FONT, "sDefault", D_FONT);
        if (!f) {
            f = font_intern(vm, 0, 0, 0);
            if (!f) {
                return vm->exception ? NJ_ERR : nj_throw_oom(vm);
            }
            rputs(vm, NJ_C_FONT, "sDefault", D_FONT, f);
        }
    }
    ret->r = f;
    return NJ_OK;
}

NJFN(cg_njText)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 n = fget(vm, self, NJ_C_CHOICEGROUP, "cgCount", D_INT);
    nj_ref strs = rget(vm, self, NJ_C_CHOICEGROUP, "cgStrings", D_STRARR);
    nj_ref sels = rget(vm, self, NJ_C_CHOICEGROUP, "cgSelected", "[Z");
    nj_s4 idx = fget(vm, self, NJ_C_CHOICEGROUP, "cgIndex", D_INT);
    nj_ref out;
    nj_u2 buf[96];
    int k = 0;
    nj_s4 i;

    if (n <= 0 || !strs) {
        ret->r = NULL;
        return NJ_OK;
    }
    for (i = 0; i < n && k < 80; i++) {
        nj_ref s;
        int mark = 0;
        if ((nj_u4)i >= strs->length) {
            break;
        }
        if (sels && (nj_u4)i < sels->length && sels->u.bytes[i]) {
            mark = 1;
        }
        if (i == idx) {
            buf[k++] = '[';
            buf[k++] = '>';
        } else {
            buf[k++] = ' ';
        }
        buf[k++] = mark ? 'x' : 'o';
        buf[k++] = ' ';
        s = nj_array_get_ref(strs, (nj_u4)i);
        if (s) {
            nj_u4 j;
            nj_u4 sn = nj_string_len(s);
            for (j = 0u; j < sn && k < 80; j++) {
                buf[k++] = nj_string_chars(s)[j];
            }
        }
        if (i != n - 1 && k < 79) {
            buf[k++] = ' ';
            buf[k++] = '|';
            buf[k++] = ' ';
        }
    }
    out = nj_new_string_utf16(vm, buf, k);
    if (!out) {
        return nj_throw_oom(vm);
    }
    ret->r = out;
    return NJ_OK;
}

NJFN(cg_njHeight)
{
    const nj_font *f = nj_midp_font_for(vm, NULL);
    NJ_UNUSED(args);
    ret->i = (f ? f->height : 11) + 2;
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* DateField                                                           */
/* ------------------------------------------------------------------ */
/*
 * Fields of a DateField: dfTime (J, milliseconds since the epoch),
 * dfValid (Z, false until setDate supplies a value), dfMode (I: DATE /
 * TIME / DATE_TIME), dfInputMode (legacy mirror of dfMode), and dfZone
 * (a TimeZone or null for the default zone).
 *
 * Calendar calculations use the fixed raw offset of the TimeZone (the
 * runtime's TimeZone does not model daylight saving), so the value is
 * displayed and rounded in the field's chosen zone without needing
 * java.util.Calendar in trimmed builds.
 */
static nj_s8 df_days_from_civil(int y, int m, int d)
{
    nj_s8 era, yoe, doy, doe;

    y -= (m <= 2);
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = (nj_s8)y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void df_civil_from_days(nj_s8 z, int *year, int *month, int *day)
{
    nj_s8 era, doe, yoe, doy, mp;
    int y, m, d;

    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = (int)yoe + (int)(era * 400);
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    d = (int)(doy - (153 * mp + 2) / 5 + 1);
    m = (int)(mp + (mp < 10 ? 3 : -9));
    y += (m <= 2);
    *year = y;
    *month = m - 1;
    *day = d;
}

/* Raw offset in milliseconds for the field's zone (or the default zone). */
static nj_s4 df_zone_offset(nj_vm *vm, nj_ref self)
{
    nj_ref z = rget(vm, self, NJ_C_DATEFIELD, "dfZone",
                    "Ljava/util/TimeZone;");
    nj_value r;

    r.bits = 0u;
    if (!z) {
        if (nj_call_static(vm, "java/util/TimeZone", "getDefault",
                           "()Ljava/util/TimeZone;", NULL, &r) != NJ_OK ||
            !r.r) {
            return 0;
        }
        z = r.r;
    }
    r.bits = 0u;
    if (nj_call(vm, z, "java/util/TimeZone", "getRawOffset", "()I", NULL,
                &r) != NJ_OK) {
        return 0;
    }
    return r.i;   /* TimeZone.getRawOffset() is already in milliseconds */
}

/* Break a UTC instant into local civil fields. */
static void df_break(nj_s8 t, nj_s4 off, int *year, int *month, int *day,
                     int *hh, int *mm)
{
    nj_s8 local = t + off;
    nj_s8 days = local / 86400000;
    nj_s8 rem = local % 86400000;

    if (rem < 0) {
        rem += 86400000;
        days -= 1;
    }
    df_civil_from_days(days, year, month, day);
    *hh = (int)(rem / 3600000);
    *mm = (int)((rem % 3600000) / 60000);
}

static nj_s8 df_make_local(int year, int month, int day, int hh, int mm,
                           nj_s4 off)
{
    return df_days_from_civil(year, month + 1, day) * 86400000 +
           (nj_s8)hh * 3600000 + (nj_s8)mm * 60000 - off;
}

/* Get the civil fields used by the field's mode (precision: minute). */
static void df_view(nj_vm *vm, nj_ref self, nj_s8 t, int *year, int *month,
                    int *day, int *hh, int *mm, nj_s4 *off)
{
    nj_s4 mode = fget(vm, self, NJ_C_DATEFIELD, "dfMode", D_INT);

    *off = df_zone_offset(vm, self);
    df_break(t, *off, year, month, day, hh, mm);
    if (mode == 2) {          /* TIME: display/return the zero-epoch date */
        *year = 1970;
        *month = 0;
        *day = 1;
    } else if (mode == 1) {   /* DATE: time component is zero */
        *hh = 0;
        *mm = 0;
    }
}

static void df_format(nj_s8 t, nj_s4 mode, nj_s4 off, char *out, int cap)
{
    int year, month, day, hh, mm;
    int n = 0;

    if (cap < 24) {
        out[0] = '\0';
        return;
    }
    df_break(t, off, &year, &month, &day, &hh, &mm);
    if (mode == 2) {
        year = 1970;
        month = 0;
        day = 1;
    } else if (mode == 1) {
        hh = 0;
        mm = 0;
    }
    /* Format YYYY-MM-DD HH:MM (or the part the mode asks for). */
    {
        char tmp[16];
        int k = 0, y = year;
        if (y == 0) { tmp[k++] = '0'; }
        while (y > 0 && k < 10) {
            tmp[k++] = (char)('0' + y % 10);
            y /= 10;
        }
        while (k > 0 && n < cap - 1) { out[n++] = tmp[--k]; }
    }
    if (mode != 2) {
        out[n++] = '-';
        out[n++] = (char)('0' + (month + 1) / 10);
        out[n++] = (char)('0' + (month + 1) % 10);
        out[n++] = '-';
        out[n++] = (char)('0' + day / 10);
        out[n++] = (char)('0' + day % 10);
    }
    if (mode != 1) {
        out[n++] = ' ';
        out[n++] = (char)('0' + hh / 10);
        out[n++] = (char)('0' + hh % 10);
        out[n++] = ':';
        out[n++] = (char)('0' + mm / 10);
        out[n++] = (char)('0' + mm % 10);
    }
    out[n] = '\0';
}

/* The stored millisecond value (<init> arguments are Date / TimeZone refs). */
static nj_s8 df_millis(nj_vm *vm, nj_ref self)
{
    nj_field *f = fld(vm, NJ_C_DATEFIELD, "dfTime", "J", 0);
    return f ? nj_field_read_long(vm, self, f) : 0;
}

static int df_is_valid(nj_vm *vm, nj_ref self)
{
    return fget(vm, self, NJ_C_DATEFIELD, "dfValid", D_BOOL) != 0;
}

static void df_clear_value(nj_vm *vm, nj_ref self)
{
    nj_field *f = fld(vm, NJ_C_DATEFIELD, "dfTime", "J", 0);
    if (f) {
        nj_field_write_long(vm, self, f, 0);
    }
    fput(vm, self, NJ_C_DATEFIELD, "dfValid", D_BOOL, 0);
}

static void df_set_millis(nj_vm *vm, nj_ref self, nj_s8 t)
{
    nj_field *f = fld(vm, NJ_C_DATEFIELD, "dfTime", "J", 0);
    if (f) {
        nj_field_write_long(vm, self, f, t);
    }
    fput(vm, self, NJ_C_DATEFIELD, "dfValid", D_BOOL, 1);
}

/* In TIME mode the value's local date must be the zero epoch (1970-01-01). */
static int df_value_valid(nj_vm *vm, nj_ref self, nj_s8 t)
{
    nj_s4 mode;
    int year, month, day, hh, mm;

    if (!df_is_valid(vm, self)) {
        return 0;
    }
    mode = fget(vm, self, NJ_C_DATEFIELD, "dfMode", D_INT);
    if (mode == 2) {
        df_break(t, df_zone_offset(vm, self), &year, &month, &day, &hh, &mm);
        if (year != 1970 || month != 0 || day != 1) {
            return 0;
        }
    }
    return 1;
}

/* DateField(String label, int mode[, TimeZone zone]) */
static nj_status df_init_common(nj_vm *vm, nj_ref self, nj_value *args,
                                int with_zone)
{
    nj_s4 mode = NJ_ARG_INT(args, 1);

    item_init_on(vm, self);
    if (mode < 1 || mode > 3) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "unknown date field mode");
    }
    rput(vm, self, NJ_C_ITEM, "itLabel", D_STR, NJ_ARG_REF(args, 0));
    rput(vm, self, NJ_C_DATEFIELD, "dfLabel", D_STR, NJ_ARG_REF(args, 0));
    /* MIDP starts a DateField in the uninitialized state. */
    df_clear_value(vm, self);
    fput(vm, self, NJ_C_DATEFIELD, "dfMode", D_INT, mode);
    fput(vm, self, NJ_C_DATEFIELD, "dfInputMode", D_INT, mode);
    rput(vm, self, NJ_C_DATEFIELD, "dfZone", "Ljava/util/TimeZone;",
         with_zone ? NJ_ARG_REF(args, 2) : NULL);
    return vm->exception ? NJ_ERR : NJ_OK;
}

NJFN(df_init)
{
    return df_init_common(vm, NJ_THIS(args), args, 0);
}

NJFN(df_init_zone)
{
    return df_init_common(vm, NJ_THIS(args), args, 1);
}

/* getDate()/setDate() speak java.util.Date, as MIDP specifies. */
NJFN(df_getDate)
{
    nj_ref self = NJ_THIS(args);
    nj_ref d = nj_object_new(vm, "java/util/Date");
    nj_value a[2];
    int year, month, day, hh, mm;
    nj_s4 off;
    nj_s8 t;

    if (!d) {
        return new_failed(vm);
    }
    if (!df_value_valid(vm, self, df_millis(vm, self))) {
        ret->r = NULL;
        return NJ_OK;
    }
    df_view(vm, self, df_millis(vm, self), &year, &month, &day, &hh, &mm,
            &off);
    t = df_make_local(year, month, day, hh, mm, off);
    a[0].j = t;
    a[1].bits = 0u;
    if (nj_call_special(vm, d, "java/util/Date", "<init>", "(J)V", a,
                        NULL) != NJ_OK) {
        return NJ_ERR;
    }
    ret->r = d;
    return NJ_OK;
}

NJFN(df_setDate)
{
    nj_ref self = NJ_THIS(args);
    nj_ref d = NJ_ARG_REF(args, 0);
    nj_s8 t;
    nj_s4 mode, off;
    int year, month, day, hh, mm;

    if (!d) {
        df_clear_value(vm, self);
        item_state_changed(vm, self);
        return NJ_OK;
    }
    {
        nj_value r;
        r.bits = 0u;
        if (nj_call(vm, d, "java/util/Date", "getTime", "()J", NULL,
                    &r) != NJ_OK) {
            return NJ_ERR;
        }
        t = r.j;
    }
    mode = fget(vm, self, NJ_C_DATEFIELD, "dfMode", D_INT);
    off = df_zone_offset(vm, self);
    df_break(t, off, &year, &month, &day, &hh, &mm);
    if (mode == 2) {
        /* TIME fields require the local zero-epoch date. */
        if (year != 1970 || month != 0 || day != 1) {
            df_clear_value(vm, self);
            item_state_changed(vm, self);
            return NJ_OK;
        }
    } else if (mode == 1) {
        hh = 0;
        mm = 0;
    }
    df_set_millis(vm, self, df_make_local(year, month, day, hh, mm, off));
    item_state_changed(vm, self);
    return NJ_OK;
}

NJFN(df_getTimeZone)
{
    ret->r = rget(vm, NJ_THIS(args), NJ_C_DATEFIELD, "dfZone",
                  "Ljava/util/TimeZone;");
    return NJ_OK;
}

NJFN(df_setTimeZone)
{
    nj_ref self = NJ_THIS(args);
    rput(vm, self, NJ_C_DATEFIELD, "dfZone", "Ljava/util/TimeZone;",
         NJ_ARG_REF(args, 0));
    item_state_changed(vm, self);
    return NJ_OK;
}

NJFN(df_setInputMode)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 t = NJ_ARG_INT(args, 0);
    if (t != 1 && t != 2 && t != 3) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "unknown input mode");
    }
    fput(vm, self, NJ_C_DATEFIELD, "dfMode", D_INT, t);
    fput(vm, self, NJ_C_DATEFIELD, "dfInputMode", D_INT, t);
    item_state_changed(vm, self);
    return NJ_OK;
}

NJFN(df_getInputMode)
{
    ret->i = fget(vm, NJ_THIS(args), NJ_C_DATEFIELD, "dfMode", D_INT);
    return NJ_OK;
}

NJFN(df_njText)
{
    nj_ref self = NJ_THIS(args);
    char buf[40];

    if (!df_value_valid(vm, self, df_millis(vm, self))) {
        buf[0] = '-';
        buf[1] = '-';
        buf[2] = '\0';
    } else {
        df_format(df_millis(vm, self),
                  fget(vm, self, NJ_C_DATEFIELD, "dfMode", D_INT),
                  df_zone_offset(vm, self), buf, (int)sizeof(buf));
    }
    ret->r = nj_string_new(vm, buf);
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(df_njHeight)
{
    const nj_font *f = nj_midp_font_for(vm, NULL);
    NJ_UNUSED(args);
    ret->i = (f ? f->height : 11) + 2;
    return NJ_OK;
}
