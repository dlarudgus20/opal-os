#include <stddef.h>

#include <kc/string.h>
#include <kc/ctype.h>

#include <opal/klog.h>
#include <opal/kargs.h>
#include <opal/boot/bootinfo.h>

static struct kargs g_kargs;

static bool key_is(const char *key, size_t key_len, const char *lit) {
    const size_t lit_len = strlen(lit);
    if (key_len != lit_len) {
        return false;
    }
    return memcmp(key, lit, lit_len) == 0;
}

static const struct bootinfo_module *find_module(const char *name, size_t len) {
    const struct bootinfo_module_list *modules = bootinfo_get()->modules;
    for (uint32_t i = 0; i < modules->length; i++) {
        const struct bootinfo_module *module = &modules->modules[i];
        const size_t module_name_len = strnlen_s(module->name, MAX_BOOT_MODULE_NAME);
        if (module_name_len != len) {
            continue;
        }
        if (memcmp(module->name, name, len) != 0) {
            continue;
        }
        return module;
    }
    return NULL;
}

static void opt_start(const char *name, size_t len) {
    const struct bootinfo_module *const module = find_module(name, len);
    if (!module) {
        kwarn("kargs: invalid 'start' option: %.*s", (int)len, name);
        return;
    }

    if (g_kargs.start) {
        kwarn("kargs: duplicate option 'start'; overriding previous value");
    }
    g_kargs.start = module;
}

static void dispatch_option(const char *key, size_t key_len, const char *value, size_t value_len) {
    if (key_is(key, key_len, "start")) {
        opt_start(value, value_len);
        return;
    }

    kwarn("kargs: unknown option: %.*s", (int)key_len, key);
}

static void set_defaults(void) {
    if (!g_kargs.start) {
        g_kargs.start = find_module("start", 5);
    }
}

static void parse(const char *args) {
    char decoded_value[MAX_BOOT_CMDLINE];

    const char *p = args;
    while (*p) {
        while (isspace(*p)) {
            p++;
        }
        if (*p == '\0') {
            break;
        }

        const char *key = p;
        while (*p && !isspace(*p) && *p != '=') {
            p++;
        }
        const size_t key_len = (size_t)(p - key);

        if (key_len == 0 || *p != '=') {
            kwarn("kargs: malformed token near: %s", key);
            while (*p && !isspace(*p)) {
                p++;
            }
            continue;
        }
        p++;

        const char *value = NULL;
        size_t value_len = 0;

        if (*p == '"') {
            p++;
            bool quote_closed = false;

            while (*p) {
                char out;
                if (*p == '"') {
                    quote_closed = true;
                    p++;
                    break;
                }

                if (*p == '\\') {
                    p++;
                    if (*p == '"') {
                        out = '"';
                        p++;
                    } else if (*p == '\\') {
                        out = '\\';
                        p++;
                    } else if (*p == '\0') {
                        out = '\\';
                    } else {
                        if (value_len + 1 >= sizeof(decoded_value)) {
                            kwarn("kargs: quoted value too long");
                            while (*p && !isspace(*p)) {
                                p++;
                            }
                            goto next_token;
                        }
                        decoded_value[value_len++] = '\\';
                        out = *p;
                        p++;
                    }
                } else {
                    out = *p;
                    p++;
                }

                if (value_len + 1 >= sizeof(decoded_value)) {
                    kwarn("kargs: quoted value too long");
                    while (*p && !isspace(*p)) {
                        p++;
                    }
                    goto next_token;
                }
                decoded_value[value_len++] = out;
            }

            if (!quote_closed) {
                kwarn("kargs: unterminated quoted value for option: %.*s", (int)key_len, key);
                break;
            }

            if (*p && !isspace(*p)) {
                kwarn("kargs: malformed token after quoted value");
                while (*p && !isspace(*p)) {
                    p++;
                }
                continue;
            }

            decoded_value[value_len] = '\0';
            value = decoded_value;
        } else {
            value = p;
            while (*p && !isspace(*p)) {
                p++;
            }
            value_len = (size_t)(p - value);
        }

        dispatch_option(key, key_len, value, value_len);
next_token:
        continue;
    }
}

void kargs_init(void) {
    const char *const cmdline = bootinfo_get()->cmdline;

    memset(&g_kargs, 0, sizeof(g_kargs));
    parse(cmdline);
    set_defaults();

    kinfo("boot args: %s", cmdline);
    if (g_kargs.start) {
        kinfo(" start: [%#" PRIphys ", %#" PRIphys ") %s", g_kargs.start->start, g_kargs.start->end,
            g_kargs.start->name);
    } else {
        kinfo(" start: (null)");
    }
}

const struct kargs *kargs_get(void) {
    return &g_kargs;
}
