/* Local JAD descriptors. Never turn descriptor values into network requests
 * or allow them to select a parent directory, drive or absolute path. */
static int lr_extension(const char *path, const char *suffix)
{
    const char *p = strrchr(lr_basename(path), '.');
    if (!p) return 0;
    for (++p; *p && *suffix; ++p, ++suffix) {
        int c = (unsigned char)*p;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != *suffix) return 0;
    }
    return !*p && !*suffix;
}

static int lr_hex_digit(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int lr_read_jad(nj_lr *s, const char *path, char jar_path[LR_PATH_MAX])
{
    unsigned char *raw;
    size_t len, i = 0, n = 0, pos = (size_t)(lr_basename(path) - path);
    char url[LR_PATH_MAX + 1], size[32];
    if (!lr_read_file(path, &raw, &len, 65535)) return 0;
    s->jad = (char *)raw;
    if (memchr(raw, 0, len)) return 0;
    if (len >= 3 && !memcmp(raw, "\xef\xbb\xbf", 3)) i = 3;
    /* Normalize CR, LF and CRLF, omitting blank lines so the JAR manifest
     * appended by the loader stays in the same attribute section. */
    for (; i < len; ++i) {
        if (raw[i] == '\r' || raw[i] == '\n') {
            if (n && raw[n - 1] != '\n') raw[n++] = '\n';
        } else raw[n++] = raw[i];
    }
    if (n && raw[n - 1] == '\n') --n;
    s->jad_size = (nj_u4)n;
    if (nj_manifest_get(s->jad, s->jad_size, "MIDlet-Jar-URL", url, sizeof url) != NJ_OK ||
        strlen(url) >= LR_PATH_MAX) return 0;
    memcpy(jar_path, path, pos);
    i = !strncmp(url, "./", 2) ? 2 : 0;
    for (; url[i]; ++i) {
        int c = (unsigned char)url[i];
        if (c == '%') {
            int a = lr_hex_digit(url[i + 1]);
            if (a < 0) return 0;
            int b = lr_hex_digit(url[i + 2]);
            if (b < 0) return 0;
            c = a * 16 + b;
            i += 2;
        }
        if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':' ||
            c == '?' || c == '#' || pos >= LR_PATH_MAX - 1) return 0;
        jar_path[pos++] = (char)c;
    }
    jar_path[pos] = '\0';
    if (!lr_extension(jar_path, "jar") ||
        !lr_read_file(jar_path, &s->jar, &s->jar_size, 64L * 1024 * 1024)) return 0;
    if (nj_manifest_get(s->jad, s->jad_size, "MIDlet-Jar-Size", size, sizeof size) == NJ_OK) {
        size_t bytes = 0;
        if (!size[0] || strlen(size) >= sizeof(size) - 1) return 0;
        for (i = 0; size[i]; ++i) {
            if (size[i] < '0' || size[i] > '9') return 0;
            bytes = bytes * 10 + (size_t)(size[i] - '0');
            if (bytes > s->jar_size) return 0;
        }
        if (bytes != s->jar_size) return 0;
    }
    return 1;
}

static int lr_read_content(nj_lr *s, const struct retro_game_info *info)
{
    const char *path = info->path;
    char jar_path[LR_PATH_MAX];
    if (path && strlen(path) >= sizeof s->game_path) return 0;
    if (path) memcpy(s->game_path, path, strlen(path) + 1);
    if (lr_extension(path, "jad")) {
        if (!lr_read_jad(s, path, jar_path)) return 0;
        path = jar_path;
    } else if (!lr_read_file(path, &s->jar, &s->jar_size, 64L * 1024 * 1024)) {
        if (!info->data || !info->size || info->size > 64u * 1024 * 1024) return 0;
        s->jar = (unsigned char *)malloc(info->size);
        if (!s->jar) return 0;
        memcpy(s->jar, info->data, info->size);
        s->jar_size = info->size;
    }
    /* Reset reopens the original descriptor. RMS follows the actual JAR. */
    lr_stem_from_path(s, path && *path ? path : "game.jar");
    return 1;
}

static nj_app *lr_open_suite(nj_lr *s, nj_vm *vm)
{
    return nj_app_open_with_jad(vm, s->jar, (nj_u4)s->jar_size, s->jad, s->jad_size);
}
