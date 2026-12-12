#define __STDC_WANT_LIB_EXT1__ 1
#include "core.h"
#include <pthread.h>
#include "platform.h"
#ifdef __ANDROID__
#include "bridge.h"
#else
#include <curl/curl.h>
#endif
#include <stdatomic.h>
static void erase(char *p, size_t n) {
    volatile char *v = p;
    while (n--)
        *v++ = 0;
}
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static pthread_t threads[4];
static Job *pending, *finished;
static int queued;
static atomic_bool quitting;
static atomic_int generation;
// A session owns exactly one verified credential. Lists and public images are
// independent of this session and never receive a bearer token.
static atomic_uint current;
static char token[2048], owner[128];
static pthread_mutex_t auth = PTHREAD_MUTEX_INITIALIZER;
void change_session(unsigned id) {
    pthread_mutex_lock(&auth);
    current = id;
    erase(token, sizeof token);
    owner[0] = 0;
    pthread_mutex_unlock(&auth);
}
static bool obsolete(Job *j) {
    return (j->op >= USER && j->session != current) ||
           (j->nav > 0 && j->nav < atomic_load(&generation) && j->op < CREATE);
}
#ifndef __ANDROID__
static void list_accounts(Job *j) {
    char *args[] = {"gh", "auth", "status", "--hostname", "github.com", "--json", "hosts", NULL};
    char buf[65536];
    J *info = run_gh(args, buf, sizeof buf) ? json_tokener_parse(buf) : NULL;
    J *list = get(get(info, "hosts"), "github.com");
    if (list && json_object_is_type(list, json_type_array))
        j->json = json_object_get(list);
    else
        cp(j->err, "Couldn't list accounts. Sign in with GitHub CLI.");
    json_object_put(info);
}
#endif
static bool credential(Job *j, char *dest, size_t cap) {
    if (j->op == USER) {
#ifdef __ANDROID__
        return mobile_credential(j->login, dest, cap);
#else
        char *args[] = {"gh",         "auth",       "token",
                        "--hostname", "github.com", *j->login ? "--user" : NULL,
                        j->login,     NULL};
        if (!run_gh(args, dest, cap))
            return false;
        dest[strcspn(dest, "\r\n")] = 0;
        return *dest != 0;
#endif
    }
    pthread_mutex_lock(&auth);
    bool allowed = j->session == current && *token && *owner && !strcasecmp(owner, j->login);
    if (allowed)
        snprintf(dest, cap, "%s", token);
    pthread_mutex_unlock(&auth);
    return allowed;
}
static void bind_identity(Job *j, const char *key) {
    const char *login = s(j->json, "login");
    if (!*login || strlen(login) >= sizeof owner || (*j->login && strcasecmp(login, j->login))) {
        cp(j->err, "GitHub returned a different account. Please sign in again.");
        return;
    }
    pthread_mutex_lock(&auth);
    if (j->session == current) {
        cp(token, key);
        cp(owner, login);
    }
    pthread_mutex_unlock(&auth);
}
#ifndef __ANDROID__
static int progress(void *ctx, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d) {
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    return quitting || obsolete(ctx);
}
static size_t consume(char *p, size_t a, size_t b, void *ptr) {
    Job *j = ptr;
    size_t n = a * b;
    if (j->bytes + n > (j->op == PHOTO ? 512 * 1024 : 16 * 1024 * 1024))
        return 0;
    char *d = realloc(j->data, j->bytes + n + 1);
    if (!d)
        return 0;
    j->data = d;
    memcpy(d + j->bytes, p, n);
    j->bytes += n;
    d[j->bytes] = 0;
    return n;
}
static size_t headers(char *p, size_t a, size_t b, void *ptr) {
    size_t n = a * b;
    Job *j = ptr;
    if (n > 5 && !strncasecmp(p, "link:", 5))
        for (size_t i = 5; i + 10 <= n; i++)
            if (!memcmp(p + i, "rel=\"next\"", 10))
                j->more = true;
    return n;
}
static void execute(CURL *curl, Job *j, const char *bearer) {
    curl_easy_reset(curl);
#else
static void execute(void *curl, Job *j, const char *bearer) {
    (void)curl;
#endif
    char url[8400];
    if (j->op == PHOTO) {
        if (!*j->login ||
            strspn(j->login, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") !=
                strlen(j->login)) {
            cp(j->err, "Invalid profile");
            return;
        }
        fmt(url, "https://avatars.githubusercontent.com/%s?s=%d", j->login, PHOTO_SIZE);
    } else
        fmt(url, "https://api.github.com%s", j->path);
#ifdef __ANDROID__
    mobile_fetch(j, url, bearer);
    if (j->err[0])
        return;
#else
    struct curl_slist *hs = NULL;
    hs = curl_slist_append(hs, j->op == PHOTO ? "Accept: image/*"
                               : j->op == RAW ? "Accept: application/vnd.github.raw+json"
                                              : "Accept: application/vnd.github+json");
    if (j->body)
        hs = curl_slist_append(hs, "Content-Type: application/json");
#define SET(k, v) curl_easy_setopt(curl, CURLOPT_##k, v)
    SET(URL, url);
#ifdef _WIN32
    SET(CAINFO, NULL);
    SET(SSL_OPTIONS, (long)CURLSSLOPT_NATIVE_CA);
#endif
    SET(HTTPHEADER, hs);
    SET(USERAGENT, "QuickGit/1.0");
    if (bearer) {
        SET(HTTPAUTH, (long)CURLAUTH_BEARER);
        SET(XOAUTH2_BEARER, bearer);
    }
    SET(NOSIGNAL, 1L);
    SET(CONNECTTIMEOUT, 8L);
    SET(TIMEOUT, 32L);
    SET(ACCEPT_ENCODING, "");
    SET(WRITEFUNCTION, consume);
    SET(WRITEDATA, j);
    SET(HEADERFUNCTION, headers);
    SET(HEADERDATA, j);
    SET(NOPROGRESS, 0L);
    SET(XFERINFOFUNCTION, progress);
    SET(XFERINFODATA, j);
    if (j->body)
        SET(POSTFIELDS, j->body);
    CURLcode rc = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &j->status);
    curl_slist_free_all(hs);
    if (rc != CURLE_OK) {
        cp(j->err, rc == CURLE_WRITE_ERROR ? "Response exceeds 16 MiB" : curl_easy_strerror(rc));
        return;
    }
#endif
    if (!j->data)
        j->data = strdup("");
    bool ok = j->status >= 200 && j->status < 300;
    if (j->op == PHOTO) {
        if (!ok || !decode_photo(j))
            cp(j->err, "Picture unavailable");
        return;
    }
    if (j->op != RAW || !ok)
        j->json = json_tokener_parse(j->data);
    if (!ok) {
        J *detail = at(get(j->json, "errors"), 0);
        const char *msg = s(detail, "message");
        if (!msg[0])
            msg = s(j->json, "message");
        fmt(j->err, "GitHub %ld  %s", j->status, *msg ? msg : "Request failed");
    } else if (j->op == RAW) {
        if (memchr(j->data, 0, j->bytes))
            cp(j->err, "Binary file. Text view unavailable.");
    } else if (!j->json)
        cp(j->err, "Unexpected API response");
}
void release(Job *j) {
    if (j) {
        json_object_put(j->json);
        free(j->body);
        free(j->data);
        free(j);
    }
}
static void *worker(void *ctx) {
    (void)ctx;
#ifdef __ANDROID__
    void *curl = NULL;
#else
    CURL *curl = curl_easy_init();
#endif
    for (;;) {
        pthread_mutex_lock(&lock);
        while (!quitting && !pending)
            pthread_cond_wait(&wake, &lock);
        if (quitting) {
            pthread_mutex_unlock(&lock);
            break;
        }
        Job *j = pending;
        pending = j->next;
        j->next = NULL;
        queued--;
        pthread_mutex_unlock(&lock);
        if (obsolete(j)) {
            release(j);
            continue;
        }
        char key[2048] = {0};
        if (j->op == ACCOUNTS)
            list_accounts(j);
        else if (j->op == PHOTO)
            execute(curl, j, NULL);
        else if (!credential(j, key, sizeof key))
            cp(j->err, "Sign in to github.com with GitHub CLI.");
        else {
            if (j->check[0]) {
                Job verify = {.op = PR, .session = j->session};
                cp(verify.path, j->check);
                execute(curl, &verify, key);
                if (verify.err[0])
                    cp(j->err, verify.err);
                else if (!eq(s(get(verify.json, "head"), "sha"), j->sha) ||
                         !eq(s(verify.json, "state"), "open"))
                    cp(j->err, "PR changed or closed. Refresh before submitting.");
                json_object_put(verify.json);
                free(verify.data);
            }
            if (!j->err[0] && !obsolete(j)) {
                execute(curl, j, key);
                if (j->op == USER && !*j->err)
                    bind_identity(j, key);
            }
        }
        erase(key, sizeof key);
        pthread_mutex_lock(&lock);
        j->next = finished;
        finished = j;
        pthread_mutex_unlock(&lock);
    }
#ifndef __ANDROID__
    curl_easy_cleanup(curl);
#endif
    return NULL;
}
void cancel_before(int nav) {
    generation = nav;
}
bool submit(Job *j) {
    pthread_mutex_lock(&lock);
    if (queued >= 48) {
        pthread_mutex_unlock(&lock);
        release(j);
        return false;
    }
    Job **p = &pending;
    while (*p)
        p = &(*p)->next;
    *p = j;
    queued++;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    return true;
}
Job *take(void) {
    pthread_mutex_lock(&lock);
    Job *j = finished;
    if (j)
        finished = j->next;
    pthread_mutex_unlock(&lock);
    return j;
}
void start_workers(void) {
    quitting = false;
    queued = 0;
#ifndef __ANDROID__
    curl_global_init(CURL_GLOBAL_DEFAULT);
#endif
    for (int i = 0; i < LEN(threads); i++)
        pthread_create(&threads[i], NULL, worker, NULL);
}
void stop_workers(void) {
    pthread_mutex_lock(&lock);
    quitting = true;
    pthread_cond_broadcast(&wake);
    pthread_mutex_unlock(&lock);
    for (int i = 0; i < LEN(threads); i++)
        pthread_join(threads[i], NULL);
    Job *j;
    while ((j = take()))
        release(j);
    while (pending) {
        j = pending;
        pending = j->next;
        release(j);
    }
    change_session(0);
#ifndef __ANDROID__
    curl_global_cleanup();
#endif
}
