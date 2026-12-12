#include "bridge.h"
#include "platform.h"
#include <android_native_app_glue.h>
extern struct android_app *GetAndroidApp(void);

static jbyteArray bytes(JNIEnv *e, const char *str) {
    size_t n = str ? strlen(str) : 0;
    jbyteArray a = (*e)->NewByteArray(e, n);
    if (n && a)
        (*e)->SetByteArrayRegion(e, a, 0, n, (const jbyte *)str);
    return a;
}
// A local frame keeps JNI references bounded even on the long-lived render thread.
static char *call(const char *action, const char *a, const char *b, const char *c, size_t *size) {
    ANativeActivity *activity = GetAndroidApp()->activity;
    JavaVM *vm = activity->vm;
    JNIEnv *e;
    bool attach = (*vm)->GetEnv(vm, (void **)&e, JNI_VERSION_1_6) != JNI_OK;
    if (attach && (*vm)->AttachCurrentThread(vm, &e, NULL) != JNI_OK)
        return NULL;
    char *result = NULL;
    if ((*e)->PushLocalFrame(e, 12) == JNI_OK) {
        jclass cl = (*e)->GetObjectClass(e, activity->clazz);
        jmethodID method = (*e)->GetMethodID(e, cl, "call", "(Ljava/lang/String;[B[B[B)[B");
        jstring command = (*e)->NewStringUTF(e, action);
        jbyteArray first = bytes(e, a), second = bytes(e, b), third = bytes(e, c);
        if (method && !(*e)->ExceptionCheck(e)) {
            jbyteArray raw =
                (*e)->CallObjectMethod(e, activity->clazz, method, command, first, second, third);
            if (!(*e)->ExceptionCheck(e) && raw) {
                size_t n = (*e)->GetArrayLength(e, raw);
                result = calloc(n + 1, 1);
                if (result && n)
                    (*e)->GetByteArrayRegion(e, raw, 0, n, (jbyte *)result);
                if (size)
                    *size = n;
            }
        }
        (*e)->PopLocalFrame(e, NULL);
    }
    if ((*e)->ExceptionCheck(e))
        (*e)->ExceptionClear(e);
    if (attach)
        (*vm)->DetachCurrentThread(vm);
    return result;
}
static J *read_json(const char *action) {
    char *p = call(action, NULL, NULL, NULL, NULL);
    J *data = p ? json_tokener_parse(p) : NULL;
    free(p);
    return data;
}
J *mobile_poll(void) {
    return read_json("poll");
}
void list_accounts(Job *j) {
    j->json = read_json("accounts");
}
bool mobile_credential(const char *login, char *out, size_t cap) {
    char *key = call("credential", login, NULL, NULL, NULL);
    if (!key)
        return false;
    snprintf(out, cap, "%s", key);
    for (volatile char *p = key; *p; p++)
        *p = 0;
    free(key);
    return !!*out;
}
void mobile_fetch(Job *j, const char *url, const char *key) {
    char path[1024];
    if (key && eq(key, "public")) {
        key = NULL;
        if (j->body) {
            cp(j->err, "A token is required to post.");
            return;
        }
        if (j->op == USER || j->op == REPOS) {
            fmt(path, "https://api.github.com/users/%s%s", j->login, j->path + 5);
            url = path;
        }
    }
    char *raw = call(j->op == PHOTO ? "photo"
                     : j->op == RAW ? "raw"
                                    : "json",
                     url, key, j->body, &j->bytes);
    if (!raw || j->bytes < 3) {
        free(raw);
        cp(j->err, "Connection failed or response too large");
        return;
    }
    j->status = 256 * (unsigned char)raw[0] + (unsigned char)raw[1];
    j->more = raw[2];
    j->bytes -= 3;
    memmove(raw, raw + 3, j->bytes + 1);
    j->data = raw;
}
void mobile_copy(const char *text) {
    free(call("copy", text, NULL, NULL, NULL));
}
void mobile_remove(const char *login) {
    free(call("remove", login, NULL, NULL, NULL));
}
void mobile_form(J *fields) {
    free(call("form", json_object_to_json_string(fields), NULL, NULL, NULL));
    json_object_put(fields);
}
void platform_read(const char *name, char *out, int cap) {
    char *p = eq(name, "Theme") ? call("theme", NULL, NULL, NULL, NULL) : NULL;
    snprintf(out, cap, "%s", p ? p : "");
    free(p);
}
void platform_write(const char *name, const char *value) {
    if (eq(name, "Theme"))
        free(call("save", value, NULL, NULL, NULL));
}
bool platform_dark(void) {
    char *p = call("dark", NULL, NULL, NULL, NULL);
    bool dark = p && *p == '1';
    free(p);
    return dark;
}
