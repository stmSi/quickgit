// Live GET-only session isolation check. No auth switch or credential storage.
#define UNIT_TEST
#include "../src/app.c"
#include <assert.h>
static void wait_ready(enum Op op) {
    double start = GetTime();
    while (busy[op]) {
        Job *j;
        while ((j = ready())) {
            assert(!j->body);
            process(j);
            release(j);
        }
        assert(GetTime() - start < 60);
        WaitTime(.01);
    }
    assert(!*error[op]);
}
int main(void) {
    readOnly = true;
    smoke = true;
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(640, 400, "QuickGit tests");
    restore_theme();
    start_workers();
    start_session();
    wait_ready(USER);
    wait_ready(ACCOUNTS);
    char original[128];
    cp(original, me());
    assert(*original && count(db[ACCOUNTS]) >= 2);
    const char *second = NULL;
    for (int i = 0; i < count(db[ACCOUNTS]); i++) {
        J *entry = at(db[ACCOUNTS], i);
        if (strcasecmp(original, s(entry, "login")) && eq(s(entry, "state"), "success"))
            second = s(entry, "login");
    }
    assert(second);
    account(second, false);
    wait_ready(USER);
    assert(!strcasecmp(second, me()));
    wait_ready(REPOS);
    printf("Verified second account with %d repositories\n", count(db[REPOS]));
    account(original, false);
    wait_ready(USER);
    assert(!strcasecmp(original, me()));
    wait_ready(REPOS);
    wait_ready(PHOTO);
    assert(profile(second) && profile(second)->image.id && profile(original) &&
           profile(original)->image.id);
    printf("Verified return to initial account with %d repositories and both profile textures\n",
           count(db[REPOS]));
    stop_workers();
    reset_cache();
    clear_doc(&doc);
    for (int i = 0; i < OPS; i++)
        drop(i);
    for (int i = 0; i < LEN(profiles); i++)
        if (profiles[i].image.id)
            UnloadTexture(profiles[i].image);
    CloseWindow();
}
