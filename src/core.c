#include "core.h"
bool valid_repo(const char *name) {
    int n = 0;
    const char *part = name;
    for (const char *p = name;; ++p) {
        if (!*p || *p == '/') {
            if (p == part || p - part > 100 || (p - part == 1 && *part == '.') ||
                (p - part == 2 && !strncmp(part, "..", 2)))
                return false;
            if (!*p)
                return n == 1;
            n++;
            part = p + 1;
        } else if (!isalnum((unsigned char)*p) && !strchr("_.-", *p))
            return false;
    }
}
char *escape_path(char *out, size_t cap, const char *v, bool slash) {
    size_t w = 0;
    for (; *v; v++) {
        unsigned char c = *v;
        bool literal = isalnum(c) || strchr("-_.~", c) || (slash && c == '/');
        if (w + (literal ? 1 : 3) >= cap) {
            out[0] = 0;
            return NULL;
        }
        if (literal)
            out[w++] = c;
        else {
            snprintf(out + w, 4, "%%%02X", c);
            w += 3;
        }
    }
    out[w] = 0;
    return out;
}
void clear_doc(Doc *d) {
    free(d->buf);
    free(d->lines);
    *d = (Doc){0};
}
void parse_doc(Doc *d, const char *text, bool diff) {
    clear_doc(d);
    size_t rows = 1;
    for (const char *p = text; *p; p++)
        if (*p == '\n')
            rows++;
    if (rows > 600000)
        return;
    d->buf = strdup(text);
    d->lines = calloc(rows, sizeof(Line));
    if (!d->buf || !d->lines) {
        clear_doc(d);
        return;
    }
    int a = 0, b = 1;
    for (char *p = d->buf; p && *p;) {
        char *next = strchr(p, '\n');
        if (next) {
            *next = 0;
            if (next > p && next[-1] == '\r')
                next[-1] = 0;
            next++;
        }
        Line *l = &d->lines[d->n++];
        l->text = p;
        l->mark = ' ';
        if (!diff)
            l->now = b++;
        else if (!strncmp(p, "@@ ", 3)) {
            char *plus = strchr(p, '+');
            a = atoi(p + 4);
            b = plus ? atoi(plus + 1) : 0;
            l->mark = '@';
        } else if (*p == ' ' || *p == '-' || *p == '+') {
            l->mark = *p;
            l->text++;
            if (*p != '+')
                l->old = a++;
            if (*p != '-')
                l->now = b++;
        } else
            l->mark = '@';
        p = next;
    }
}
bool permalink(char *out, size_t cap, const char *repo, const char *sha, const char *path, int first,
               int last) {
    char escaped[6144];
    if (!valid_repo(repo) || !sha[0] || !escape_path(escaped, sizeof escaped, path, true) || first < 1 ||
        last < first)
        return false;
    int n = snprintf(out, cap, "https://github.com/%s/blob/%s/%s#L%d", repo, sha, escaped, first);
    if (n < 0 || (size_t)n >= cap)
        return false;
    if (last != first) {
        int size = snprintf(out + n, cap - n, "-L%d", last);
        return size > 0 && (size_t)size < cap - n;
    }
    return true;
}
J *payload(enum Op op, const char *title, const char *body, const char *head, const char *base,
           bool draft, const char *event, const char *sha, const char *path, int line, bool left) {
    J *j = json_object_new_object();
    put(j, "body", body);
    if (op == CREATE) {
        put(j, "title", title);
        put(j, "head", head);
        put(j, "base", base);
        json_object_object_add(j, "draft", json_object_new_boolean(draft));
    } else {
        put(j, "commit_id", sha);
        if (op == SUBMIT)
            put(j, "event", event);
        else {
            put(j, "path", path);
            put(j, "side", left ? "LEFT" : "RIGHT");
            json_object_object_add(j, "line", json_object_new_int(line));
        }
    }
    return j;
}
