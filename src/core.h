#pragma once
#include <json-c/json.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
typedef struct json_object J;
static inline J *get(J *a, const char *k) {
    return a ? json_object_object_get(a, k) : NULL;
}
static inline const char *s(J *a, const char *k) {
    J *v = get(a, k);
    return v ? json_object_get_string(v) : "";
}
static inline int num(J *a, const char *k) {
    return json_object_get_int(get(a, k));
}
static inline int count(J *v) {
    return v && json_object_is_type(v, json_type_array) ? (int)json_object_array_length(v) : 0;
}
static inline J *at(J *a, int i) {
    return i >= 0 && i < count(a) ? json_object_array_get_idx(a, i) : NULL;
}
static inline void put(J *a, const char *k, const char *v) {
    json_object_object_add(a, k, json_object_new_string(v));
}
#define fmt(dest, ...) snprintf(dest, sizeof(dest), __VA_ARGS__)
#define cp(dest, val) fmt(dest, "%s", val)
#define eq(a, b) (!strcmp((a), (b)))
#define LEN(a) (int)(sizeof(a) / sizeof((a)[0]))
enum Op {
    ACCOUNTS,
    PHOTO,
    USER,
    REPOS,
    REPO,
    PULLS,
    PR,
    FILES,
    COMMENTS,
    REVIEWS,
    INLINE,
    ANCESTOR,
    COMMIT,
    DIRS,
    RAW,
    BRANCHES,
    CREATE,
    SUBMIT,
    NOTE,
    OPS
};
typedef struct Job {
    enum Op op;
    int nav;
    unsigned session;
    char login[128];
    char path[8192], check[512], sha[64], err[512];
    char *body, *data;
    size_t bytes;
    J *json;
    long status;
    bool more, cached;
    struct Job *next;
} Job;
void release(Job *j);
void start_workers(void);
void stop_workers(void);
bool submit(Job *j);
Job *take(void);
void cancel_before(int nav);
void change_session(unsigned id);
#define PHOTO_SIZE 96
bool decode_photo(Job *j);
bool valid_repo(const char *name);
char *escape_path(char *out, size_t cap, const char *v, bool slash);
typedef struct {
    char *text;
    int old, now;
    char mark;
} Line;
typedef struct {
    char *buf;
    Line *lines;
    int n;
} Doc;
void parse_doc(Doc *d, const char *text, bool diff);
void clear_doc(Doc *d);
bool permalink(char *out, size_t cap, const char *repo, const char *sha, const char *path, int first,
               int last);
J *payload(enum Op op, const char *title, const char *body, const char *head, const char *base,
           bool draft, const char *event, const char *sha, const char *path, int line, bool left);
