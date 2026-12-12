// UI-thread-only LRU. Share immutable objects, copy the page container on append.
typedef struct {
    char *key;
    double touched, expires;
    size_t bytes;
    J *obj;
    char *raw;
    bool more;
} Entry;
static Entry cache[64];
static size_t cacheBytes;
static Job *hits;
static void evict(Entry *e) {
    cacheBytes -= e->bytes;
    free(e->key);
    free(e->raw);
    json_object_put(e->obj);
    *e = (Entry){0};
}
static void reset_cache(void) {
    for (int i = 0; i < LEN(cache); i++)
        evict(cache + i);
}
static bool cacheable(int op) {
    return op == PULLS || op == DIRS || op == RAW || op == BRANCHES || op == COMMIT || op == REPO;
}
static void store_read(Job *j) {
    if (!cacheable(j->op) || j->cached || j->bytes > 8 * 1024 * 1024)
        return;
    int bucket = 0;
    for (int i = 0; i < LEN(cache); i++) {
        if (!cache[i].key) {
            bucket = i;
            break;
        }
        if (cache[i].touched < cache[bucket].touched)
            bucket = i;
    }
    evict(cache + bucket);
    while (cacheBytes + j->bytes > 24 * 1024 * 1024) {
        int oldest = -1;
        for (int i = 0; i < LEN(cache); i++)
            if (cache[i].key && (oldest < 0 || cache[i].touched < cache[oldest].touched))
                oldest = i;
        if (oldest < 0)
            break;
        evict(cache + oldest);
    }
    double t = GetTime();
    cache[bucket] = (Entry){strdup(j->path),
                            t,
                            t + ((j->op == DIRS || j->op == RAW) ? 1800 : 45),
                            j->bytes,
                            json_object_get(j->json),
                            j->op == RAW ? strdup(j->data) : NULL,
                            j->more};
    cacheBytes += j->bytes;
}
static bool cached_read(Job *j) {
    if (!cacheable(j->op))
        return false;
    for (int i = 0; i < LEN(cache); i++) {
        Entry *e = cache + i;
        if (!e->key || !eq(e->key, j->path))
            continue;
        if (GetTime() > e->expires) {
            evict(e);
            return false;
        }
        e->touched = GetTime();
        j->cached = true;
        j->more = e->more;
        j->bytes = e->bytes;
        j->json = json_object_get(e->obj);
        j->data = e->raw ? strdup(e->raw) : NULL;
        j->next = hits;
        hits = j;
        return true;
    }
    return false;
}
static Job *ready(void) {
    if (!hits)
        return take();
    Job *j = hits;
    hits = hits->next;
    return j;
}
