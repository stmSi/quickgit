#define UNIT_TEST
#define submit fake_send
#define SetClipboardText fake_clipboard
#define take fake_take
#include "../src/app.c"
#include <assert.h>
static const char *hash = "ab341fe5346c22f3789120000000000000000000";
static Job *captured;
static char clipboard[8192];
void fake_clipboard(const char *value) {
    cp(clipboard, value);
}
bool fake_send(Job *j) {
    assert(!captured);
    captured = j;
    return true;
}
Job *fake_take(void) {
    return NULL;
}
static void check_post(enum Op type, const char *endpoint, const char *key, const char *value) {
    offline = false;
    post();
    offline = true;
    assert(sending && captured && captured->op == type);
    assert(eq(captured->path, endpoint));
    assert(eq(captured->login, me()) && captured->session == session);
    if (type != CREATE)
        assert(eq(captured->sha, hash) && eq(captured->check, "/repos/northstar/relay/pulls/284"));
    J *result = json_tokener_parse(captured->body);
    assert(eq(s(result, key), value));
    json_object_put(result);
    release(captured);
    captured = NULL;
    sending = false;
    busy[type] = false;
}
static void snapshot(const char *path) {
    draw();
    draw();
    Image img = LoadImageFromScreen();
    if (img.width > 1380)
        ImageResize(&img, 1376, 850);
    ExportImage(img, path);
    UnloadImage(img);
}

static const char *mockPatch =
    "@@ -17,10 +17,18 @@ static void handle_request(Request *req) {\n     const char *path = "
    "request_path(req);\n-    Result value = fetch_remote(path);\n+    Result value = "
    "cache_read(path);\n+    if (!value.found) {\n+        value = fetch_remote(path);\n+        "
    "cache_write(path, value);\n+    }\n     return value;\n }\n \n-static const int TIMEOUT = "
    "1000;\n+static const int TIMEOUT = 2500;\n+static const int MAX_CONNECTIONS = 32;\n \n static void "
    "close_client(Client *client) {\n     free(client->buffer);\n }\n@@ -65 +75 @@\n // Clean up "
    "pending connections\n+shutdown_pool();";
static void fixture(void) {
    offline = true;
    db[USER] = json_tokener_parse("{\"login\":\"kaia\"}");
    db[REPOS] = json_object_new_array();
    db[PULLS] = json_object_new_array();
    db[FILES] = json_object_new_array();
    const char *names[] = {"relay",         "web-client", "graphql-kit", "infra",
                           "map-workbench", "notes",      "dotfiles",    "rust-playground",
                           "desktop",       "docs",       "cmd-kit",     "status"};
    const char *titles[] = {"Add a read-through cache for remote requests",
                            "Fix request cancellation during shutdown",
                            "Refactor connection pool lifecycle",
                            "Support streaming responses in the CLI",
                            "Update the integration test suite",
                            "Document local configuration overrides",
                            "Handle large response bodies incrementally",
                            "Prepare release 1.9.2",
                            "Use shared sizing tokens in settings"};
    const char *files[] = {"src/client.c", "src/cache.c",        "include/cache.h", "include/client.h",
                           "src/main.c",   "tests/cache_test.c", "README.md"};
    for (int i = 0; i < LEN(names); i++) {
        const char *owner = i < 5 ? "northstar" : "kaia";
        json_object_array_add(
            db[REPOS],
            json_tokener_parse(f("{\"name\":\"%s\",\"full_name\":\"%s/"
                                 "%s\",\"owner\":{\"login\":\"%s\"},\"default_branch\":\"main\"}",
                                 names[i], owner, names[i], owner)));
    }
    for (int i = 0; i < LEN(titles); i++) {
        json_object_array_add(
            db[PULLS],
            json_tokener_parse(
                f("{\"number\":%d,\"title\":\"%s\",\"user\":{\"login\":\"%s\"},\"state\":\"%s\","
                  "\"head\":{\"ref\":\"feature/cache\",\"label\":\"northstar:feature/"
                  "cache\",\"sha\":\"%s\"},\"base\":{\"ref\":\"main\",\"sha\":\"%s\"},\"changed_files\":"
                  "7,\"updated_at\":\"2026-12-12T13:20:00Z\",\"additions\":154,\"deletions\":38%s}",
                  284 - i, titles[i], ((const char *[]){"olivia", "liam", "jiho", "nick"})[i % 4],
                  i % 4 == 3 ? "closed" : "open", hash, hash,
                  i % 4 == 3 ? ",\"merged_at\":\"2026\"" : "")));
    }
    for (int i = 0; i < LEN(files); i++) {
        J *entry = json_tokener_parse(
            f("{\"filename\":\"%s\",\"additions\":%d,\"deletions\":%d}", files[i], 28 - i * 3, 10 - i));
        put(entry, "patch", mockPatch);
        json_object_array_add(db[FILES], entry);
    }
    cp(repo, "northstar/relay");
    cp(branch, "main");
    number = 284;
    db[PR] = json_object_get(at(db[PULLS], 0));
}
int main(void) {
    Doc d = {0};
    char url[8192];
    assert(valid_repo("northstar/core.client") && !valid_repo("foo/../x") && !valid_repo("foo/..") &&
           !valid_repo("a/b?"));
    parse_doc(&d, mockPatch, true);
    assert(d.lines[1].old == 17 && d.lines[1].now == 17);
    assert(d.lines[2].old == 18 && !d.lines[2].now);
    assert(!d.lines[3].old && d.lines[3].now == 18);
    assert(d.lines[d.n - 1].now == 76);
    assert(permalink(url, sizeof url, "org/repo", "012345", "client/a #b.c", 3, 12));
    assert(eq(url, "https://github.com/org/repo/blob/012345/client/a%20%23b.c#L3-L12"));
    assert(!permalink(url, 5, "org/repo", "abc", "src.c", 5, 6));
    parse_doc(&d, "a\r\nb\n\n", false);
    assert(d.n == 3 && eq(d.lines[0].text, "a") && d.lines[2].now == 3);
    clear_doc(&d);
    for (int i = 0; i < 3; i++) {
        J *review = payload(SUBMIT, "", "Looks right", "", "", false, events[i], hash, "", 0, 0);
        assert(eq(s(review, "commit_id"), hash) && eq(s(review, "event"), events[i]));
        json_object_put(review);
    }
    J *line = payload(NOTE, "", "Deleted", "", "", false, "", hash, "dir/a.c", 19, true);
    assert(num(line, "line") == 19 && eq(s(line, "side"), "LEFT") && eq(s(line, "path"), "dir/a.c"));
    json_object_put(line);
    J *pr = payload(CREATE, "A \"new\" PR", "More\ninfo", "me:feat", "main", true, "", "", "", 0, false);
    assert(num(pr, "draft") && eq(s(pr, "base"), "main") && eq(s(pr, "head"), "me:feat"));
    json_object_put(pr);
    if (getenv("QUICKGIT_HEADLESS")) {
        puts("Core and request tests passed");
        return 0;
    }
    fixture();
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIGHDPI | FLAG_MSAA_4X_HINT);
    InitWindow(1376, 850, "QuickGit - offline UI tests");
    regular = load("assets/dm-sans-500.ttf");
    boldFont = load("assets/dm-sans-700.ttf");
    mono = load("assets/jetbrains-mono-400.ttf");
    restore_theme();
    set_theme(DARK_MODE, false);
    db[ACCOUNTS] = json_tokener_parse("[{\"login\":\"kaia\",\"state\":\"success\",\"active\":true},{"
                                      "\"login\":\"casey\",\"state\":\"success\"}]");
    open_modal(ACCOUNT);
    snapshot("/tmp/qd-accounts.png");
    modal = NONE;
    snapshot("/tmp/qd-list.png");
    view = CHANGE;
    load_selected(0);
    snapshot("/tmp/qd-review.png");
    set_theme(LIGHT_MODE, true);
    snapshot("/tmp/qd-light.png");
    set_theme(MIDNIGHT_MODE, true);
    snapshot("/tmp/qd-midnight.png");
    set_theme(DARK_MODE, false);
    sel = 3;
    endSel = 5;
    copy_selection(true);
    assert(strstr(clipboard, "#L18-L20"));
    copy_selection(false);
    assert(strstr(clipboard, "cache_read(path);\n"));
    sel = endSel = 2;
    db[ANCESTOR] = json_tokener_parse("{\"merge_base_commit\":{\"sha\":\"0101\"}}");
    copy_selection(true);
    assert(eq(clipboard, "https://github.com/northstar/relay/blob/0101/src/client.c#L18"));
    open_modal(COMMENT);
    cp(body, "check");
    validate();
    check_post(NOTE, "/repos/northstar/relay/pulls/284/comments", "side", "LEFT");
    until = 0;
    open_modal(REVIEW);
    reviewMode = 1;
    validate();
    assert(modal == CONFIRM && confirmFrom == REVIEW);
    check_post(SUBMIT, "/repos/northstar/relay/pulls/284/reviews", "event", "APPROVE");
    modal = REVIEW;
    snapshot("/tmp/qd-modal.png");
    open_modal(NEWPR);
    validate();
    assert(*writeError && modal == NEWPR);
    cp(title, "My PR");
    cp(head, "feature/cache");
    validate();
    assert(modal == CONFIRM);
    check_post(CREATE, "/repos/northstar/relay/pulls", "head", "feature/cache");
    modal = NEWPR;
    snapshot("/tmp/qd-create.png");
    modal = 0;
    view = CODE;
    db[DIRS] = json_tokener_parse("[{\"type\":\"file\",\"name\":\"cache.c\",\"path\":\"src/cache.c\"}]");
    cp(filename, "src/cache.c");
    cp(dir, "src");
    parse_doc(&doc, "#include <stdio.h>\n\nint main(void) {\n    return 0;\n}\n", false);
    snapshot("/tmp/qd-code.png");
    Job read = {.op = DIRS, .json = db[DIRS], .bytes = 64};
    cp(read.path, "/cache-test");
    store_read(&read);
    drop(DIRS);
    Job *hit = calloc(1, sizeof *hit);
    cp(hit->path, "/cache-test");
    hit->op = DIRS;
    assert(cached_read(hit));
    assert(ready() == hit);
    process(hit);
    release(hit);
    assert(count(db[DIRS]) == 1);
    unsigned before = session;
    Job late = {.op = REPOS, .session = before, .json = json_tokener_parse("[{}]")};
    account("casey", false);
    process(&late);
    assert(!db[REPOS] && !db[USER] && !*repo && !*body && !cacheBytes && !doc.n);
    assert(!eq(requestedLogin, "kaia") && session != before);
    json_object_put(late.json);
    smoke = true;
    start_session();
    reset_cache();
    for (int i = 0; i < OPS; i++)
        drop(i);
    clear_doc(&doc);
    UnloadFont(regular);
    UnloadFont(boldFont);
    UnloadFont(mono);
    CloseWindow();
    puts("Core, review payload, PR validation and offline rendering tests passed");
}
