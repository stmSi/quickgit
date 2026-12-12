#include "ui.h"
#include "cache.h"
#include "platform.h"
#include <unistd.h>
#include <limits.h>
#ifdef _WIN32
#define timegm _mkgmtime
static const char *strcasestr(const char *text, const char *part) {
    size_t n = strlen(part);
    if (!n)
        return text;
    for (; *text; text++)
        if (!strncasecmp(text, part, n))
            return text;
    return NULL;
}
#endif
#ifdef __APPLE__
#define MOD_KEY "Cmd"
#else
#define MOD_KEY "Ctrl"
#endif
enum View { LIST, CHANGE, CODE };
enum Modal { NONE, ACCOUNT, NEWPR, REVIEW, COMMENT, BRANCH, CONFIRM };
static const char *events[] = {"COMMENT", "APPROVE", "REQUEST_CHANGES"};
static const char *choices[] = {"Comment", "Approve", "Request changes"};
static const int side = 248, headH = 68;
static J *db[OPS];
static char repo[220], branch[400], defaultBranch[400], dir[1800], sha[64], filename[2000], query[256],
    search[256], filter[200], branchFilter[150];
static int nav = 1, view = LIST, number, selected = -1, sel = -1, endSel = -1, repoY, listY, treeY,
           codeY, codeX, discussionY, branchY, pages[OPS], stateFilter = 0;
static bool smoke, loginPending, rememberSwitch;
static char requestedLogin[128];
static unsigned session;
static int accountScroll, pictures;
static bool busy[OPS], more[OPS], drag, discussion, draft, sending, offline, readOnly;
static char error[OPS][512], writeError[512], title[400], head[400], base[400], body[16384],
    loginPath[PATH_MAX];
static int reviewMode, confirmFrom;
static Doc doc;
static const char *me(void) {
    return s(db[USER], "login");
}
static bool open_pr(void) {
    return eq(s(db[PR], "state"), "open");
}
static J *file(void) {
    return at(db[FILES], selected);
}
static void drop(int op) {
    json_object_put(db[op]);
    db[op] = NULL;
    error[op][0] = 0;
    busy[op] = false;
    more[op] = false;
    pages[op] = 0;
}
static void clear_selection(void) {
    sel = endSel = -1;
    drag = false;
    codeY = codeX = 0;
}
// Increment navigation generation before releasing any data owned by the preceding view.
static void page(int target) {
    cancel_before(++nav);
    for (int i = REPO; i < OPS; i++) {
        if (i == PULLS && target == CHANGE) {
            busy[i] = false;
            continue;
        }
        drop(i);
    }
    view = target;
    modal = NONE;
    focus = 0;
    discussion = false;
    selected = -1;
    treeY = discussionY = branchY = 0;
    clear_doc(&doc);
    clear_selection();
    filename[0] = filter[0] = branchFilter[0] = 0;
}
static bool dispatch(Job *j) {
    int op = j->op;
    if (offline) {
        release(j);
        return false;
    }
    if (op >= USER) {
        j->session = session;
        cp(j->login, op == USER ? requestedLogin : me());
    }
    if (!cached_read(j) && !submit(j)) {
        notify("Please wait for pending requests");
        return false;
    }
    error[op][0] = 0;
    busy[op] = true;
    return true;
}
static void request(enum Op op, const char *pattern, ...) {
    if (busy[op])
        return;
    Job *j = calloc(1, sizeof *j);
    j->op = op;
    j->nav = op <= REPOS ? 0 : nav;
    va_list args;
    va_start(args, pattern);
    int n = vsnprintf(j->path, sizeof j->path, pattern, args);
    va_end(args);
    if (n < 0 || n >= (int)sizeof j->path) {
        release(j);
        notify("Path is too long");
        return;
    }
    dispatch(j);
}
static void request_photo(const char *name, bool reload) {
    if (!*name || offline)
        return;
    Profile *p = profile(name);
    if (!p)
        for (int i = 0; i < LEN(profiles); i++)
            if (!profiles[i].name[0]) {
                p = profiles + i;
                cp(p->name, name);
                break;
            }
    if (!p || p->pending || (!reload && p->image.id))
        return;
    Job *j = calloc(1, sizeof *j);
    j->op = PHOTO;
    cp(j->login, name);
    if (dispatch(j)) {
        p->pending = true;
        pictures++;
    }
}
static void account(const char *name, bool remember) {
    if (sending)
        return;
    cp(requestedLogin, name);
    rememberSwitch = remember;
    change_session(++session);
    reset_cache();
    page(LIST);
    drop(USER);
    drop(REPOS);
    repo[0] = branch[0] = defaultBranch[0] = dir[0] = sha[0] = search[0] = query[0] = 0;
    head[0] = title[0] = base[0] = body[0] = writeError[0] = 0;
    number = stateFilter = confirmFrom = reviewMode = 0;
    repoY = listY = 0;
    until = 0;
    request(USER, "/user");
}
static void update_accounts(void) {
    if (!busy[ACCOUNTS])
        request(ACCOUNTS, "");
}
static void start_session(void) {
    char last[128] = {0};
    if (!smoke)
        pref_read(CFSTR("Login"), last, sizeof last);
    account(last, false);
    update_accounts();
}
static void next_page(int op) {
    int n = pages[op] + 1;
    switch (op) {
    case REPOS:
        request(REPOS, "/user/repos?sort=pushed&per_page=100&page=%d", n);
        break;
    case PULLS:
        request(PULLS, "/repos/%s/pulls?state=%s&sort=updated&direction=desc&per_page=100&page=%d", repo,
                ((const char *[]){"all", "open", "closed"})[stateFilter], n);
        break;
    case FILES:
        request(FILES, "/repos/%s/pulls/%d/files?per_page=100&page=%d", repo, number, n);
        break;
    case COMMENTS:
        request(COMMENTS, "/repos/%s/issues/%d/comments?per_page=100&page=%d", repo, number, n);
        break;
    case INLINE:
        request(INLINE, "/repos/%s/pulls/%d/comments?per_page=100&page=%d", repo, number, n);
        break;
    case REVIEWS:
        request(REVIEWS, "/repos/%s/pulls/%d/reviews?per_page=100&page=%d", repo, number, n);
        break;
    case BRANCHES:
        request(BRANCHES, "/repos/%s/branches?per_page=100&page=%d", repo, n);
        break;
    default:
        break;
    }
}
static void pulls(void) {
    page(LIST);
    listY = 0;
    if (*repo)
        next_page(PULLS);
}
static void back_to_list(void) {
    if (!db[PULLS]) {
        pulls();
        return;
    }
    J *items = db[PULLS];
    db[PULLS] = NULL;
    int prior = pages[PULLS];
    bool next = more[PULLS];
    page(LIST);
    db[PULLS] = items;
    pages[PULLS] = prior;
    more[PULLS] = next;
}
static void choose(const char *name, const char *ref) {
    if (!valid_repo(name)) {
        notify("Enter an owner/repository name");
        return;
    }
    cp(repo, name);
    cp(branch, ref);
    cp(defaultBranch, ref);
    dir[0] = sha[0] = search[0] = 0;
    query[0] = 0;
    stateFilter = 0;
    pulls();
    if (!*branch)
        request(REPO, "/repos/%s", repo);
}
static void detail(int n) {
    if (n <= 0)
        return;
    page(CHANGE);
    number = n;
    if (!*branch)
        request(REPO, "/repos/%s", repo);
    request(PR, "/repos/%s/pulls/%d", repo, n);
    next_page(FILES);
}
static void load_selected(int i) {
    selected = i;
    clear_selection();
    if (!file()) {
        clear_doc(&doc);
        return;
    }
    cp(filename, s(file(), "filename"));
    parse_doc(&doc, s(file(), "patch"), true);
}
static void discussion_load(void) {
    discussion = true;
    for (int i = COMMENTS; i <= INLINE; i++)
        if (!db[i])
            next_page(i);
}
static void content(void) {
    char path[5600];
    if (!escape_path(path, sizeof path, dir, true)) {
        notify("Path too long");
        return;
    }
    request(DIRS, "/repos/%s/contents/%s?ref=%s", repo, path, sha);
}
static void code(bool reset) {
    page(CODE);
    if (reset) {
        sha[0] = dir[0] = 0;
    }
    if (*sha)
        content();
    else {
        char ref[1500];
        escape_path(ref, sizeof ref, *branch ? branch : "HEAD", false);
        request(COMMIT, "/repos/%s/commits/%s", repo, ref);
    }
}
static void open_item(J *item) {
    const char *path = s(item, "path");
    if (strlen(path) >= sizeof dir) {
        notify("Path too long");
        return;
    }
    if (eq(s(item, "type"), "dir")) {
        cp(dir, path);
        code(false);
        return;
    }
    if (!eq(s(item, "type"), "file")) {
        notify("Only regular text files are supported");
        return;
    }
    if (busy[RAW]) {
        cancel_before(++nav);
        busy[BRANCHES] = false;
    }
    drop(RAW);
    clear_doc(&doc);
    clear_selection();
    cp(filename, path);
    char esc[6000];
    escape_path(esc, sizeof esc, path, true);
    request(RAW, "/repos/%s/contents/%s?ref=%s", repo, esc, sha);
}
static void refresh(void) {
    reset_cache();
    if (!*me() || !*repo) {
        account(me(), false);
        return;
    }
    if (view == LIST)
        pulls();
    else if (view == CHANGE)
        detail(number);
    else
        code(true);
}
static void open_modal(int which) {
    modal = which;
    focus = 0;
    writeError[0] = 0;
    if (which == ACCOUNT) {
        accountScroll = 0;
        if (!db[ACCOUNTS])
            update_accounts();
    }
    if (which == NEWPR) {
        head[0] = title[0] = body[0] = 0;
        draft = false;
        cp(base, *defaultBranch ? defaultBranch : branch);
        if (*defaultBranch && !eq(branch, defaultBranch))
            cp(head, branch);
        set_focus(10, title);
    }
    if (which == REVIEW || which == COMMENT) {
        reviewMode = 0;
        body[0] = 0;
        set_focus(13, body);
    }
    if (which == BRANCH) {
        branchFilter[0] = 0;
        branchY = 0;
        set_focus(16, branchFilter);
        if (!db[BRANCHES])
            next_page(BRANCHES);
    }
}
static void post(void) {
    if (sending || readOnly || offline || modal != CONFIRM) {
        notify("Read-only session");
        return;
    }
    Job *j = calloc(1, sizeof *j);
    j->nav = nav;
    j->op = confirmFrom == NEWPR ? CREATE : confirmFrom == REVIEW ? SUBMIT : NOTE;
    cp(j->sha, s(get(db[PR], "head"), "sha"));
    if (j->op == CREATE)
        fmt(j->path, "/repos/%s/pulls", repo);
    else {
        fmt(j->check, "/repos/%s/pulls/%d", repo, number);
        fmt(j->path, "%s/%s", j->check, j->op == SUBMIT ? "reviews" : "comments");
    }
    Line l = {0};
    if (j->op == NOTE)
        l = doc.lines[sel];
    J *data = payload(j->op, title, body, head, base, draft, events[reviewMode], j->sha, filename,
                      l.now ? l.now : l.old, !l.now);
    j->body = strdup(json_object_to_json_string_ext(data, JSON_C_TO_STRING_PLAIN));
    json_object_put(data);
    sending = dispatch(j);
}
static void process(Job *j) {
    int op = j->op;
    if (op == PHOTO) {
        Profile *p = profile(j->login);
        if (p) {
            p->pending = false;
            if (!*j->err && j->bytes == PHOTO_SIZE * PHOTO_SIZE * 4) {
                Image img = {j->data, PHOTO_SIZE, PHOTO_SIZE, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
                Texture2D texture = LoadTextureFromImage(img);
                if (texture.id) {
                    SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
                    if (p->image.id)
                        UnloadTexture(p->image);
                    p->image = texture;
                }
            }
        }
        busy[PHOTO] = --pictures > 0;
        return;
    }
    if (op >= USER && j->session != session)
        return;
    if (j->nav && j->nav != nav)
        return;
    busy[op] = false;
    if (op >= CREATE) {
        sending = false;
        if (*j->err) {
            cp(writeError, j->err);
            modal = confirmFrom;
            notify(j->err);
            return;
        }
        reset_cache();
        notify(op == CREATE   ? "Pull request created"
               : op == SUBMIT ? "Review submitted"
                              : "Line comment posted");
        detail(op == CREATE ? num(j->json, "number") : number);
        return;
    }
    if (*j->err) {
        cp(error[op], j->err);
        notify(j->err);
        return;
    }
    if (op == ACCOUNTS) {
        drop(ACCOUNTS);
        db[ACCOUNTS] = json_object_get(j->json);
        for (int i = 0; i < count(db[ACCOUNTS]); i++)
            request_photo(s(at(db[ACCOUNTS], i), "login"), true);
        return;
    }
    store_read(j);
    if (op == RAW) {
        parse_doc(&doc, j->data, false);
        if (!doc.buf)
            cp(error[RAW], "File exceeds 600,000 lines");
        return;
    }
    if (db[op] && json_object_is_type(j->json, json_type_array)) {
        for (int i = 0; i < count(j->json); i++)
            json_object_array_add(db[op], json_object_get(at(j->json, i)));
    } else if (cacheable(op) && json_object_is_type(j->json, json_type_array)) {
        json_object_put(db[op]);
        db[op] = json_object_new_array();
        for (int i = 0; i < count(j->json); i++)
            json_object_array_add(db[op], json_object_get(at(j->json, i)));
    } else {
        json_object_put(db[op]);
        db[op] = json_object_get(j->json);
    }
    more[op] = j->more;
    pages[op]++;
    switch (op) {
    case USER:
        if (rememberSwitch && !smoke && !offline)
            pref_write(CFSTR("Login"), me());
        request_photo(me(), false);
        next_page(REPOS);
        break;
    case REPOS:
#ifndef __ANDROID__
        if (!*repo && count(db[REPOS])) {
            J *r = at(db[REPOS], 0);
            choose(s(r, "full_name"), s(r, "default_branch"));
        }
#endif
        break;
    case REPO:
        cp(branch, s(db[op], "default_branch"));
        cp(defaultBranch, branch);
        break;
    case PR:
        if (num(db[op], "deletions") && *s(get(db[op], "head"), "sha"))
            request(ANCESTOR, "/repos/%s/compare/%s...%s?per_page=1", repo,
                    s(get(db[op], "base"), "sha"), s(get(db[op], "head"), "sha"));
        break;
    case COMMIT:
        cp(sha, s(db[op], "sha"));
        content();
        break;
    case FILES:
        if (selected < 0 && count(db[op]))
            load_selected(0);
        break;
    default:
        break;
    }
}
static void browse_login(void) {
    if (login_launch(loginPath)) {
        loginPending = true;
        notify("Finish sign-in in Terminal, then choose the new account.");
    } else
        notify("Could not start GitHub CLI");
}
static void logo(int x, int y) {
    box(R(x, y, 35, 35), 10, ACC);
    Color c = PAL.button;
    ln(x + 11, y + 9, x + 11, y + 27, c);
    ln(x + 11, y + 21, x + 24, y + 15, c);
    ln(x + 24, y + 15, x + 24, y + 9, c);
    dot(x + 11, y + 9, 3.4, c);
    dot(x + 11, y + 26, 3.4, c);
    dot(x + 24, y + 9, 3.4, c);
}
static void sidebar(void) {
    fill(R(0, 0, side, H), SIDE);
    fill(R(side - 1, 0, 1, H), BORDER);
    logo(20, 17);
    text(boldFont, 25, 66, 34, INK, "QuickGit");
    text(boldFont, 14, 20, 88, MUTED, "REPOSITORIES");
    small(203, 88, DIM, f("%d", count(db[REPOS])));
    if (edit(1, R(14, 110, side - 29, 36), query, sizeof query, "Find or open owner/repo", false))
        repoY = 0;
    if (focus == 1 && enter) {
        char location[256];
        cp(location, !strncmp(query, "https://github.com/", 19) ? query + 19 : query);
        char *part = strstr(location, "/pull/");
        if (!part)
            part = strchr(location, '#');
        int prnum = 0;
        if (part) {
            prnum = atoi(part + (*part == '#' ? 1 : 6));
            *part = 0;
        }
        if (valid_repo(location)) {
            choose(location, "");
            if (prnum > 0)
                detail(prnum);
        } else
            for (int i = 0; i < count(db[REPOS]); i++) {
                J *r = at(db[REPOS], i);
                if (strcasestr(s(r, "full_name"), query)) {
                    choose(s(r, "full_name"), s(r, "default_branch"));
                    break;
                }
            }
    }
    Rectangle area = R(0, 158, side, H - 231);
    int total = 0;
    for (int i = 0; i < count(db[REPOS]); i++)
        if (strcasestr(s(at(db[REPOS], i), "full_name"), query))
            total++;
    scroll(&repoY, area, total * 54 + (more[REPOS] ? 46 : 0));
    BeginScissorMode(0, area.y, area.width, area.height);
    int y = area.y - repoY;
    for (int i = 0; i < count(db[REPOS]); i++) {
        J *r = at(db[REPOS], i);
        const char *name = s(r, "full_name");
        if (!strcasestr(name, query))
            continue;
        if (y + 52 >= area.y && y < area.y + area.height) {
            Rectangle row = R(10, y, side - 21, 50);
            bool active = eq(name, repo);
            bool over = hot(area) && hot(row);
            if (over || active)
                box(row, 7, active ? SEL : HOVER);
            icon(I_BOOK, 31, y + 25, active ? ACC : MUTED);
            fit(boldFont, 17, 51, y + 16, 175, active ? ACC : INK, s(r, "name"));
            fit(regular, 14, 51, y + 35, 176, MUTED, s(get(r, "owner"), "login"));
            if (over && clicked(row))
                choose(name, s(r, "default_branch"));
        }
        y += 54;
    }
    if (!total)
        small(20, 184, DIM,
              busy[REPOS] ? "Loading repositories..."
              : *query    ? "Enter owner/repo to open"
                          : "No repositories");
    if (more[REPOS] && y < H - 70 && y > 110 &&
        btn(R(16, y + 3, 212, 34), 0, busy[REPOS] ? "Loading..." : "Load more", false, NULL))
        next_page(REPOS);
    EndScissorMode();
    fill(R(0, H - 72, side - 1, 72), SIDE);
    fill(R(0, H - 72, side, 1), BORDER);
    Rectangle profile = R(10, H - 63, side - 21, 54);
    if (hot(profile)) {
        box(profile, 7, HOVER);
        cp(tip, "Accounts and appearance   " MOD_KEY " ,");
    }
    avatar(39, H - 36, me(), 17);
    fit(boldFont, 17, 68, H - 46, 144, INK, me());
    dot(73, H - 25, 3, ACC);
    small(83, H - 25, MUTED, "Connected");
    icon(I_DOWN, 212, H - 36, MUTED);
    if (clicked(profile))
        open_modal(ACCOUNT);
}
static void header(void) {
    fill(R(side, headH - 1, W - side, 1), BORDER);
    int x = side + 26;
    icon(I_BOOK, x + 7, 34, MUTED);
    fit(boldFont, 19, x + 28, 34, W - side - 536, INK, repo);
    int atX = W - 467;
    for (int k = 0; k < 2; k++) {
        bool active = (view == CODE) == k;
        Rectangle r = R(atX, 0, k ? 94 : 150, headH - 1);
        Color col = active ? ACC : hot(r) ? INK : MUTED;
        icon(k ? I_CODE : I_PR, atX + 16, 34, col);
        text(boldFont, 16, atX + 34, 34, col, k ? "Code" : "Pull requests");
        if (active)
            fill(R(atX, headH - 3, r.width - 7, 3), ACC);
        if (clicked(r)) {
            if (k)
                code(false);
            else if (view == CHANGE)
                back_to_list();
            else
                pulls();
        }
        atX += r.width + 6;
    }
    if (btn(R(W - 198, 16, 37, 36), I_REFRESH, "", false, "Refresh   " MOD_KEY " R"))
        refresh();
    if (btn(R(W - 149, 16, 126, 36), I_ADD, "New PR", true, "Create pull request   " MOD_KEY " N"))
        open_modal(NEWPR);
}
static const char *age(const char *iso) {
    struct tm tm = {0};
    if (sscanf(iso, "%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min,
               &tm.tm_sec) != 6)
        return "";
    tm.tm_year -= 1900;
    tm.tm_mon--;
    long secs = time(NULL) - timegm(&tm);
    if (secs < 60)
        return "just now";
    if (secs < 3600)
        return f("%ldm ago", secs / 60);
    if (secs < 86400)
        return f("%ldh ago", secs / 3600);
    if (secs < 30 * 86400)
        return f("%ldd ago", secs / 86400);
    return f("%.10s", iso);
}
static const char *state(J *pr) {
    if (get(pr, "merged_at"))
        return "Merged";
    if (eq(s(pr, "state"), "closed"))
        return "Closed";
    return num(pr, "draft") ? "Draft" : "Open";
}
static Color statusColor(J *pr) {
    const char *st = state(pr);
    return eq(st, "Open") ? ACC : eq(st, "Draft") ? MUTED : eq(st, "Merged") ? VIOLET : RED;
}
static bool match_pr(J *pr) {
    return strcasestr(s(pr, "title"), search) || strcasestr(s(get(pr, "user"), "login"), search) ||
           strcasestr(s(get(pr, "head"), "ref"), search) ||
           strcasestr(f("#%d", num(pr, "number")), search);
}
static void list(void) {
    int x = side + 28, w = W - x - 28;
    text(boldFont, 30, x, 112, INK, "Pull requests");
    int bx = x;
    for (int k = 0; k < 3; k++) {
        Rectangle r = R(bx, 151, k == 0 ? 58 : 83, 35);
        bool active = stateFilter == k;
        if (active || hot(r))
            box(r, 7, active ? SEL : HOVER);
        const char *name = ((const char *[]){"All", "Open", "Closed"})[k];
        text(boldFont, 16, bx + (r.width - width(boldFont, 16, name)) / 2, 168, active ? ACC : MUTED,
             name);
        if (clicked(r)) {
            stateFilter = k;
            pulls();
        }
        bx += r.width + 4;
    }
    if (edit(2, R(W - 366, 149, 338, 38), search, sizeof search, "Filter or jump to #number", false))
        listY = 0;
    if (focus == 2 && enter && atoi(search + (*search == '#')) > 0) {
        detail(atoi(search + (*search == '#')));
        return;
    }
    int matches = 0;
    for (int i = 0; i < count(db[PULLS]); i++)
        if (match_pr(at(db[PULLS], i)))
            matches++;
    pill(x + 187, 113, f("%d%s", matches, more[PULLS] ? "+" : ""), MUTED, HOVER);
    Rectangle area = R(x, 209, w, H - 226);
    if (!matches) {
        int cx = x + w / 2, cy = area.y + area.height * .42;
        dot(cx, cy - 37, 30, SEL);
        icon(I_PR, cx, cy - 37, ACC);
        const char *s1 = busy[PULLS]     ? "Loading pull requests..."
                         : *error[PULLS] ? error[PULLS]
                         : *search       ? "No matching pull requests"
                                         : "No pull requests here";
        fit(boldFont, 20, max(x, cx - width(boldFont, 20, s1) / 2), cy + 20, w, INK, s1);
        if (!busy[PULLS] && !*search && !*error[PULLS] &&
            btn(R(cx - 96, cy + 54, 192, 40), I_ADD, "New pull request", true, NULL))
            open_modal(NEWPR);
        if (!more[PULLS])
            return;
    }
    scroll(&listY, area, matches * 83 + (more[PULLS] ? 56 : 0));
    int y = area.y - listY;
    BeginScissorMode(x, area.y, w, area.height);
    for (int i = 0; i < count(db[PULLS]); i++) {
        J *pr = at(db[PULLS], i);
        if (!match_pr(pr))
            continue;
        if (y + 82 >= area.y && y < H) {
            Rectangle row = R(x, y, w - 10, 78);
            bool over = hot(row) && hot(area);
            if (over)
                box(row, 8, TOP);
            Color c = statusColor(pr);
            icon(I_PR, x + 22, y + 25, c);
            fit(boldFont, 19, x + 47, y + 24, w - 196, INK, s(pr, "title"));
            const char *author = s(get(pr, "user"), "login");
            avatar(x + 57, y + 53, author, 10);
            fit(regular, 15, x + 74, y + 53, w - 230, MUTED,
                f("%s    /    #%d    /    %s", author, num(pr, "number"), s(get(pr, "head"), "ref")));
            pill(x + w - 105, y + 24, state(pr), c, ColorAlphaBlend(BG, Fade(c, .13), WHITE));
            small(x + w - 102, y + 53, DIM, age(s(pr, "updated_at")));
            fill(R(x, y + 81, w - 10, 1), BORDER);
            if (over && clicked(row)) {
                detail(num(pr, "number"));
                break;
            }
        }
        y += 83;
    }
    if (more[PULLS] && y >= 175 && y < H &&
        btn(R(x + 5, y + 8, 152, 35), 0, busy[PULLS] ? "Loading..." : "Load more", false, NULL))
        next_page(PULLS);
    EndScissorMode();
}
static void copy_selection(bool link) {
    int a = min(sel, endSel), b = max(sel, endSel);
    if (a < 0 || b >= doc.n) {
        notify("Select a line or drag across a range first");
        return;
    }
    if (!link) {
        size_t cap = 0;
        for (int i = a; i <= b; i++)
            cap += strlen(doc.lines[i].text) + 1;
        char *str = malloc(cap + 1);
        size_t n = 0;
        for (int i = a; i <= b; i++) {
            if (i > a)
                str[n++] = '\n';
            size_t size = strlen(doc.lines[i].text);
            memcpy(str + n, doc.lines[i].text, size);
            n += size;
        }
        str[n] = 0;
        copy(str);
        free(str);
        return;
    }
    bool left = false, right = false;
    for (int i = a; i <= b; i++) {
        if (doc.lines[i].mark == '@') {
            notify("Select a range inside one diff hunk");
            return;
        }
        if (!doc.lines[i].now)
            left = true;
        if (!doc.lines[i].old)
            right = true;
    }
    if (left && right) {
        notify("Select only added or only deleted lines for a permalink");
        return;
    }
    const char *commit = sha, *path = filename, *slug = repo;
    if (view == CHANGE) {
        J *ref = get(db[PR], left ? "base" : "head");
        commit = s(ref, "sha");
        if (*s(get(ref, "repo"), "full_name"))
            slug = s(get(ref, "repo"), "full_name");
        if (left) {
            // A PR compares against its merge base. The current target tip may have moved.
            const char *ancestor = s(get(db[ANCESTOR], "merge_base_commit"), "sha");
            if (!*ancestor) {
                notify(busy[ANCESTOR] ? "Finding the original commit. Try again shortly."
                                      : "Unable to verify the original commit");
                return;
            }
            commit = ancestor;
        }
        if (left && *s(file(), "previous_filename"))
            path = s(file(), "previous_filename");
    }
    char url[8192];
    if (permalink(url, sizeof url, slug, commit, path, left ? doc.lines[a].old : doc.lines[a].now,
                  left ? doc.lines[b].old : doc.lines[b].now))
        copy(url);
    else
        notify("Cannot build a permalink for that selection");
}
static void draw_code_line(const char *v, int x, int cy, int right, Color plain) {
    int n = 0;
    while (*v && x < right && n < 8192) {
        const char *a = v;
        Color c = plain;
        if (*v == '\t') {
            x += 36;
            v++;
            continue;
        }
        if (*v == ' ') {
            x += 9;
            v++;
            continue;
        }
        if ((*v == '/' && v[1] == '/') || *v == '#') {
            c = PAL.comment;
            while (*v && v - a < 2040)
                v++;
        } else if (*v == '"' || *v == '\'' || *v == 96) {
            char q = *v++;
            c = PAL.string;
            while (*v && v - a < 2039) {
                if (*v == '\\' && v[1])
                    v += 2;
                else if (*v++ == q)
                    break;
            }
        } else if (isalnum((unsigned char)*v) || *v == '_' || *v == '$') {
            while ((isalnum((unsigned char)*v) || *v == '_' || *v == '$') && v - a < 2040)
                v++;
            if (isdigit((unsigned char)*a))
                c = PAL.number;
            else if (*v == '(')
                c = BLUE;
            else if (v - a < 18 &&
                     strstr(
                         " let class import from return struct break if else const static void for int "
                         "char bool async function def var pub fn type true false null await export new "
                         "match pass use enum while switch case default continue try throw interface ",
                         f(" %.*s ", (int)(v - a), a)))
                c = VIOLET;
        } else {
            int len = 1;
            GetCodepointNext(v, &len);
            v += len;
        }
        int len = v - a;
        n += len;
        char token[2050];
        memcpy(token, a, len);
        token[len] = 0;
        for (const char *p = token; *p;) {
            int bytes = 1, codepoint = GetCodepointNext(p, &bytes);
            if (x >= side - 9 && x < right)
                DrawTextCodepoint(mono, codepoint, (Vector2){x, cy - 8}, 17, c);
            p += bytes;
            x += 9;
        }
    }
}
static void viewer(int x, int y) {
    bool diff = view == CHANGE;
    int w = W - x;
    fill(R(x, y, w, 53), SIDE);
    fill(R(x, y + 52, w, 1), BORDER);
    if (!*filename) {
        fit(regular, 17, x + 24, y + 27, w - 46, MUTED,
            diff ? (busy[FILES]     ? "Loading changes..."
                    : *error[FILES] ? error[FILES]
                                    : "No changed files")
                 : "Select a file to read its contents");
        return;
    }
    int right = W - 18;
    if (diff && open_pr()) {
        right -= 40;
        if (btn(R(right, y + 10, 34, 33), I_CHAT, "", false, "Comment on selected line")) {
            if (sel < 0 || sel != endSel || doc.lines[sel].mark == '@')
                notify("Select one changed or context line");
            else
                open_modal(COMMENT);
        }
    }
    right -= 116;
    if (btn(R(right, y + 10, 110, 33), I_LINK, "Copy link", false,
            "Line permalink   " MOD_KEY " Shift C"))
        copy_selection(true);
    right -= 40;
    if (btn(R(right, y + 10, 34, 33), I_COPY, "", false, "Copy selected code   " MOD_KEY " C"))
        copy_selection(false);
    icon(I_FILE, x + 21, y + 26, MUTED);
    fit(boldFont, 16, x + 40, y + 26, right - x - 54, INK, filename);
    if (hot(R(x, y, right - x, 52)))
        cp(tip, filename);
    y += 53;
    int gutter = diff ? 114 : 79, lh = 24;
    Rectangle area = R(x, y, w, H - y - 33);
    if (!doc.n) {
        const char *msg = diff          ? "No patch available. GitHub can omit binary or large diffs."
                          : busy[RAW]   ? "Loading file..."
                          : *error[RAW] ? error[RAW]
                                        : "Empty file";
        fit(regular, 16, x + 20, y + 34, w - 35, MUTED, msg);
        return;
    }
    if (hot(area)) {
        if (shift || wheel.x)
            codeX = clamp(codeX - (int)(38 * (wheel.x ? wheel.x : wheel.y)), 0, 64000);
        if (pressed) {
            int k = clamp((my - y + codeY) / lh, 0, doc.n - 1);
            if (!shift || sel == -1)
                sel = k;
            endSel = k;
            drag = true;
            pressed = false;
            focus = 0;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
            int k = clamp((my - y + codeY) / lh, 0, doc.n - 1);
            if (k < min(sel, endSel) || k > max(sel, endSel))
                sel = endSel = k;
            copy_selection(true);
        }
    }
    if (drag && down && enabled) {
        if (my < y)
            codeY -= lh;
        if (my > y + area.height)
            codeY += lh;
        endSel = clamp((my - y + codeY) / lh, 0, doc.n - 1);
    }
    if (!down)
        drag = false;
    if (!focus && enabled) {
        if (repeat(KEY_DOWN))
            codeY += lh;
        if (repeat(KEY_UP))
            codeY -= lh;
        if (repeat(KEY_RIGHT))
            codeX += 36;
        if (repeat(KEY_LEFT))
            codeX = max(0, codeX - 36);
        if (repeat(KEY_PAGE_DOWN))
            codeY += area.height - lh;
        if (repeat(KEY_PAGE_UP))
            codeY -= area.height - lh;
        if (cmd && IsKeyPressed(KEY_C))
            copy_selection(shift);
    }
    float old = wheel.y;
    if (shift)
        wheel.y = 0;
    scroll(&codeY, area, doc.n * lh);
    wheel.y = old;
    int first = codeY / lh, last = min(doc.n, first + area.height / lh + 2);
    BeginScissorMode(x, y, w - 6, area.height);
    for (int i = first; i < last; i++) {
        Line l = doc.lines[i];
        int top = y + i * lh - codeY, mid = top + lh / 2;
        bool selectedRow = i >= min(sel, endSel) && i <= max(sel, endSel);
        Color bg = l.mark == '+' ? PAL.add : l.mark == '-' ? PAL.del : l.mark == '@' ? PAL.hunk : BG;
        if (selectedRow)
            bg = PAL.selection;
        else if (hot(R(x, top, w, lh)))
            bg = ColorBrightness(bg, resolved == LIGHT_MODE ? -.035f : .04f);
        fill(R(x, top, w, lh), bg);
        if (selectedRow)
            fill(R(x, top, 3, lh), BLUE);
        if (diff && l.old)
            text(mono, 14, x + 6, mid, DIM, f("%5d", l.old));
        if (l.now)
            text(mono, 14, x + (diff ? 50 : 7), mid, l.mark == '+' ? GREEN_TEXT : DIM, f("%5d", l.now));
        if (l.mark == '+' || l.mark == '-')
            text(mono, 16, x + 99, mid, l.mark == '+' ? GREEN_TEXT : RED, f("%c", l.mark));
    }
    EndScissorMode();
    BeginScissorMode(x + gutter, y, w - gutter - 6, area.height);
    for (int i = first; i < last; i++) {
        Line l = doc.lines[i];
        int mid = y + i * lh - codeY + lh / 2;
        if (l.mark == '@')
            fit(mono, 15, x + gutter - codeX, mid, w + codeX - gutter, BLUE, l.text);
        else
            draw_code_line(l.text, x + gutter - codeX, mid, W, INK);
    }
    EndScissorMode();
    fill(R(x, H - 33, w, 33), SIDE);
    fill(R(x, H - 33, w, 1), BORDER);
    small(x + 14, H - 17, MUTED,
          sel < 0 ? "Drag to select   /   Right-click to copy link"
                  : f("%d lines selected    /    " MOD_KEY " C  code     " MOD_KEY " Shift C  link",
                      abs(sel - endSel) + 1));
    if (codeX > 0 && btn(R(W - 94, H - 30, 80, 26), I_BACK, "Start", false, NULL))
        codeX = 0;
}
static void explorer(int y) {
    int x = side, w = clamp((W - side) / 4, 240, 348);
    bool diff = view == CHANGE;
    fill(R(x, y, w, H - y), SIDE);
    int op = diff ? FILES : DIRS;
    if (diff) {
        text(boldFont, 16, x + 17, y + 26, INK, "Changed files");
        small(x + w - 57, y + 26, MUTED, f("%d", num(db[PR], "changed_files")));
    } else {
        if (btn(R(x + 13, y + 11, w - 26, 35), I_BRANCH, f("%.24s", *branch ? branch : "HEAD"), false,
                "Select branch"))
            open_modal(BRANCH);
        y += 49;
        if (*dir) {
            if (btn(R(x + 12, y + 10, 34, 32), I_BACK, "", false, "Parent folder")) {
                char *p = strrchr(dir, '/');
                if (p)
                    *p = 0;
                else
                    *dir = 0;
                code(false);
                return;
            }
            fit(boldFont, 16, x + 56, y + 26, w - 63, INK, dir);
        } else
            strong(x + 18, y + 26, INK, "Repository files");
    }
    y += 52;
    if (edit(3, R(x + 12, y, w - 24, 34), filter, sizeof filter, "Filter files", false))
        treeY = 0;
    y += 46;
    Rectangle area = R(x, y, w, H - y);
    int total = 0;
    for (int i = 0; i < count(db[op]); i++)
        if (strcasestr(s(at(db[op], i), diff ? "filename" : "name"), filter))
            total++;
    int lh = diff ? 54 : 37;
    scroll(&treeY, area, total * lh + (more[op] ? 48 : 0));
    int yy = y - treeY;
    BeginScissorMode(x, y, w, H - y);
    if (!total) {
        const char *err = *error[COMMIT] ? error[COMMIT] : error[op];
        fit(regular, 15, x + 15, y + 18, w - 30, MUTED,
            *err                         ? err
            : (busy[op] || busy[COMMIT]) ? "Loading..."
                                         : "No files found");
    }
    int pick = -1;
    for (int pass = diff ? 1 : 0; pass < 2; pass++) {
        for (int i = 0; i < count(db[op]); i++) {
            J *item = at(db[op], i);
            bool folder = eq(s(item, "type"), "dir");
            if (folder != (pass == 0))
                continue;
            const char *path = s(item, diff ? "filename" : "name");
            if (!strcasestr(path, filter))
                continue;
            if (yy + lh > y && yy < H) {
                Rectangle r = R(x + 7, yy, w - 15, lh - 2);
                bool active = diff ? selected == i : eq(filename, s(item, "path"));
                bool over = hot(area) && hot(r);
                if (over || active)
                    box(r, 6, active ? PAL.hunk : HOVER);
                icon(folder ? I_FOLDER : I_FILE, x + 26, yy + lh / 2, folder || active ? BLUE : MUTED);
                const char *name = strrchr(path, '/');
                name = name ? name + 1 : path;
                fit(active ? boldFont : regular, 16, x + 46, yy + (diff ? 16 : 18), w - 61, INK, name);
                if (diff) {
                    fit(regular, 14, x + 46, yy + 36, w - 147, DIM,
                        name == path ? "root" : f("%.*s", (int)(name - path - 1), path));
                    small(x + w - 95, yy + 36, GREEN_TEXT, f("+%d", num(item, "additions")));
                    small(x + w - 51, yy + 36, RED, f("-%d", num(item, "deletions")));
                }
                if (over && clicked(r))
                    pick = i;
            }
            yy += lh;
        }
    }
    if (more[op] && yy > y - 25 && yy < H &&
        btn(R(x + 12, yy + 4, w - 24, 33), 0, busy[op] ? "Loading..." : "Load more files", false, NULL))
        next_page(op);
    EndScissorMode();
    if (pick != -1) {
        if (diff)
            load_selected(pick);
        else
            open_item(at(db[op], pick));
    }
    fill(R(x + w - 1, diff ? headH + 148 : headH, 1, H - headH), BORDER);
    viewer(x + w, diff ? headH + 148 : headH);
}
static int block_text(const char *v, int x, int y, int w, Color c) {
    int n = strlen(v);
    for (int i = 0; i < n;) {
        int len = wrap(v + i, n - i, w, regular, 17);
        if (y > -10 && y < H)
            text(regular, 17, x, y, c, f("%.*s", len, v + i));
        y += 23;
        i += len;
        if (v[i] == '\n')
            i++;
    }
    return y;
}
static void thread(void) {
    int x = side + 27, w = W - x - 36, top = headH + 148;
    Rectangle area = R(x, top, w, H - top);
    BeginScissorMode(x, top, w, area.height);
    int y = top + 30 - discussionY;
    for (int k = PR; k <= INLINE; k++) {
        if (k == FILES)
            continue;
        for (int i = 0; i < (k == PR ? 1 : count(db[k])); i++) {
            J *item = k == PR ? db[k] : at(db[k], i);
            const char *author = s(get(item, "user"), "login");
            if (y >= top - 22 && y <= H + 20) {
                avatar(x + 17, y, author, 14);
                strong(x + 43, y, INK, author);
                fit(regular, 15, x + 61 + width(boldFont, 17, author), y, w - 260, MUTED,
                    k == PR        ? "Description"
                    : k == INLINE  ? f("%s   L%d", s(item, "path"), num(item, "line"))
                    : k == REVIEWS ? s(item, "state")
                                   : "Comment");
            }
            y = block_text(*s(item, "body") ? s(item, "body") : "No description", x + 43, y + 32, w - 63,
                           INK) +
                12;
            if (y >= top && y < H)
                fill(R(x, y, w, 1), BORDER);
            y += 29;
        }
        if (more[k]) {
            if (y > top && y < H && btn(R(x, y, 195, 32), 0, "Load more entries", false, NULL))
                next_page(k);
            y += 50;
        }
        if (*error[k]) {
            small(x, y, RED, error[k]);
            y += 40;
        }
    }
    EndScissorMode();
    scroll(&discussionY, area, y - top + discussionY);
}
static void changes(void) {
    int x = side + 24, y = headH;
    if (btn(R(x, y + 20, 35, 35), I_BACK, "", false, "Back to pull requests")) {
        back_to_list();
        return;
    }
    if (!db[PR]) {
        txt(x + 52, y + 37, MUTED, *error[PR] ? error[PR] : "Opening pull request...");
        return;
    }
    J *pr = db[PR];
    int n = num(pr, "number");
    fit(boldFont, 24, x + 51, y + 37, W - x - 342, INK, f("%s   #%d", s(pr, "title"), n));
    if (hot(R(x + 50, y + 20, W - x - 340, 35)))
        cp(tip, s(pr, "title"));
    int rx = W - 25;
    if (open_pr()) {
        rx -= 132;
        if (btn(R(rx, y + 20, 132, 36), I_CHECK, "Review", true, NULL))
            open_modal(REVIEW);
    }
    if (btn(R(rx - 119, y + 20, 110, 36), I_LINK, "PR link", false, "Copy pull request URL"))
        copy(s(pr, "html_url"));
    Color c = statusColor(pr);
    pill(x, y + 80, state(pr), c, ColorAlphaBlend(BG, Fade(c, .12), WHITE));
    const char *author = s(get(pr, "user"), "login");
    avatar(x + 100, y + 80, author, 12);
    fit(regular, 16, x + 121, y + 80, W - x - 270, MUTED,
        f("%s    /    %s   ->   %s", author, s(get(pr, "head"), "label"), s(get(pr, "base"), "ref")));
    strong(W - 147, y + 80, GREEN_TEXT, f("+%d", num(pr, "additions")));
    strong(W - 80, y + 80, RED, f("-%d", num(pr, "deletions")));
    for (int k = 0; k < 2; k++) {
        int bx = x + k * 153;
        Rectangle r = R(bx, y + 104, 143, 43);
        Color col = k == discussion ? INK : hot(r) ? INK : MUTED;
        icon(k ? I_CHAT : I_DIFF, bx + 10, y + 125, col);
        text(boldFont, 16, bx + 29, y + 125, col, k ? "Discussion" : "Files changed");
        if (discussion == k)
            fill(R(bx, y + 144, 136, 3), ACC);
        if (clicked(r)) {
            if (k)
                discussion_load();
            else
                discussion = false;
        }
    }
    fill(R(side, y + 147, W - side, 1), BORDER);
    if (enabled && !discussion && !focus && !*filter && !cmd && count(db[FILES]) &&
        (IsKeyPressed(KEY_J) || IsKeyPressed(KEY_K))) {
        int next = clamp(selected + (IsKeyPressed(KEY_J) ? 1 : -1), 0, count(db[FILES]) - 1);
        if (next != selected) {
            load_selected(next);
            treeY = max(0, next * 54 - (H - 365) / 2);
        }
    }
    if (discussion)
        thread();
    else
        explorer(y + 148);
}
static bool blank(const char *a) {
    while (*a && isspace((unsigned char)*a))
        a++;
    return !*a;
}
static void validate(void) {
    writeError[0] = 0;
    if (modal == NEWPR && (blank(title) || blank(head) || blank(base)))
        cp(writeError, "Title, head and base are required.");
    else if (modal == NEWPR && eq(head, base))
        cp(writeError, "Head and base must be different.");
    else if (modal == REVIEW && reviewMode != 0 && eq(me(), s(get(db[PR], "user"), "login")))
        cp(writeError, "You can only comment on your own pull request.");
    else if (modal != NEWPR && !(modal == REVIEW && reviewMode == 1) && blank(body))
        cp(writeError, "Add a comment before continuing.");
    else {
        confirmFrom = modal;
        modal = CONFIRM;
        focus = 0;
    }
}
static void account_panel(int x, int y, int w) {
    small(x, y + 80, MUTED, "GITHUB.COM");
    if (btn(R(x + w - 109, y + 62, 109, 34), I_REFRESH, busy[ACCOUNTS] ? "Checking" : "Refresh", false,
            "Reload accounts and pictures"))
        update_accounts();
    Rectangle area = R(x, y + 109, w, 158);
    int n = count(db[ACCOUNTS]);
    scroll(&accountScroll, area, n * 78);
    int pick = -1;
    BeginScissorMode(x, y + 109, w, 158);
    if (!n)
        fit(regular, 16, x + 4, y + 157, w - 8, MUTED,
            busy[ACCOUNTS]     ? "Looking for saved accounts..."
            : *error[ACCOUNTS] ? error[ACCOUNTS]
                               : "Sign in to add a GitHub account.");
    for (int i = 0; i < n; i++) {
        J *entry = at(db[ACCOUNTS], i);
        const char *name = s(entry, "login");
        bool active = *me() && !strcasecmp(me(), name);
        int top = y + 109 + i * 78 - accountScroll;
        Rectangle r = R(x, top, w - 9, 70);
        bool over = hot(area) && hot(r);
        panel(r, active ? SEL : over ? HOVER : TOP, active ? ACC : over ? DIM : BORDER);
        avatar(x + 34, top + 35, name, 21);
        fit(boldFont, 19, x + 72, top + 24, w - 225, INK, f("@%s", name));
        small(x + 72, top + 47, MUTED,
              !eq(s(entry, "state"), "success") ? "Check sign-in"
              : num(entry, "active")            ? "GitHub CLI default"
                                                : "Saved account");
        if (active) {
            icon(I_CHECK, x + w - 117, top + 35, ACC);
            strong(x + w - 98, top + 35, ACC, "Current");
        } else {
            strong(x + w - 115, top + 35, over ? ACC : MUTED, "Switch");
            icon(I_ARROW, x + w - 39, top + 35, over ? ACC : MUTED);
        }
        if (over && clicked(r))
            pick = i;
    }
    EndScissorMode();
    if (pick >= 0) {
        const char *login = s(at(db[ACCOUNTS], pick), "login");
        if (*me() && !strcasecmp(me(), login))
            modal = NONE;
        else
            account(login, true);
        return;
    }
    if (btn(R(x, y + 281, 178, 38), I_ADD, "Add account", true, "Sign in using GitHub CLI"))
        browse_login();
    if (*me() && btn(R(x + 190, y + 281, 150, 38), I_REFRESH, "Reconnect", false,
                     "Reload this account's credentials")) {
        account(me(), true);
        return;
    }
    small(x, y + 343, MUTED, "Switching here keeps your Terminal account unchanged.");
    fill(R(x, y + 365, w, 1), BORDER);
    small(x, y + 388, MUTED, "APPEARANCE");
    for (int i = 0; i < 4; i++) {
        int bx = x + i * 140, by = y + 408;
        Rectangle r = R(bx, by, 130, 95);
        bool current = theme == i;
        panel(r, current ? SEL : hot(r) ? HOVER : TOP, current ? ACC : BORDER);
        Palette p = palettes[i == SYSTEM_MODE ? LIGHT_MODE : i];
        box(R(bx + 11, by + 10, 108, 48), 5, p.bg);
        fill(R(bx + 15, by + 12, 26, 44), p.side);
        fill(R(bx + 18, by + 19, 19, 4), p.accent);
        for (int k = 0; k < 3; k++) {
            fill(R(bx + 18, by + 28 + k * 8, 17 - k * 3, 3), p.dim);
            fill(R(bx + 48, by + 19 + k * 11, 58 - k * 7, 5), k == 0   ? p.ink
                                                              : k == 1 ? p.blue
                                                                       : p.accent);
        }
        if (i == SYSTEM_MODE) {
            Palette q = palettes[DARK_MODE];
            box(R(bx + 69, by + 10, 50, 48), 4, q.bg);
            for (int k = 0; k < 3; k++)
                fill(R(bx + 69, by + 19 + k * 11, 37 - k * 7, 5), k == 0   ? q.ink
                                                                  : k == 1 ? q.blue
                                                                           : q.accent);
        }
        text(boldFont, 16, bx + 13, by + 75, current ? ACC : INK, themeNames[i]);
        if (current)
            icon(I_CHECK, bx + 106, by + 75, ACC);
        if (clicked(r))
            set_theme(i, true);
    }
}
static void dialog(void) {
    if (!modal)
        return;
    enabled = true;
    fill(R(0, 0, W, H), (Color){5, 8, 12, 184});
    int w = 604, h = modal == ACCOUNT ? 526 : modal == CONFIRM ? 394 : 526;
    int x = (W - w) / 2, y = (H - h) / 2;
    panel(R(x, y, w, h), SIDE, BORDER);
    if (!sending &&
        (IsKeyPressed(KEY_ESCAPE) || btn(R(x + w - 49, y + 16, 32, 32), I_CLOSE, "", false, NULL))) {
        modal = modal == CONFIRM ? confirmFrom : NONE;
        focus = 0;
        return;
    }
    x += 26;
    w -= 52;
    const char *heading =
        ((const char *[]){"", "Accounts & appearance", "New pull request", "Review changes",
                          "Comment on line", "Switch branch", "Confirm submission"})[modal];
    text(boldFont, 24, x, y + 34, INK, heading);
    int bottom = y + h - 60;
    if (modal == ACCOUNT) {
        account_panel(x, y, w);
        return;
    }
    if (modal == BRANCH) {
        if (edit(16, R(x, y + 77, w, 39), branchFilter, sizeof branchFilter,
                 "Search or enter a branch / commit", false))
            branchY = 0;
        if (enter && *branchFilter) {
            cp(branch, branchFilter);
            code(true);
            return;
        }
        Rectangle area = R(x, y + 130, w, 370);
        int yy = area.y - branchY;
        BeginScissorMode(x, area.y, w, area.height);
        int pick = -1;
        for (int i = 0; i < count(db[BRANCHES]); i++) {
            const char *name = s(at(db[BRANCHES], i), "name");
            if (!strcasestr(name, branchFilter))
                continue;
            if (yy + 40 > area.y && yy < area.y + area.height) {
                Rectangle row = R(x, yy, w - 10, 38);
                bool over = hot(area) && hot(row);
                if (over)
                    box(row, 7, HOVER);
                icon(I_BRANCH, x + 17, yy + 19, MUTED);
                fit(regular, 17, x + 40, yy + 19, w - 68, eq(name, branch) ? ACC : INK, name);
                if (over && clicked(row))
                    pick = i;
            }
            yy += 40;
        }
        if (more[BRANCHES]) {
            if (yy > area.y - 20 && yy < area.y + area.height &&
                btn(R(x, yy, 165, 34), 0, "Load more", false, NULL))
                next_page(BRANCHES);
            yy += 44;
        }
        if (busy[BRANCHES])
            small(x, yy + 18, MUTED, "Loading branches...");
        EndScissorMode();
        scroll(&branchY, area, yy + branchY - area.y);
        if (pick >= 0) {
            cp(branch, s(at(db[BRANCHES], pick), "name"));
            code(true);
        }
        return;
    }
    if (modal == CONFIRM) {
        bool create = confirmFrom == NEWPR;
        const char *action = create                   ? (draft ? "Create draft PR" : "Create PR")
                             : confirmFrom == COMMENT ? "Post comment"
                                                      : choices[reviewMode];
        text(boldFont, 20, x, y + 89, ACC, action);
        fit(regular, 17, x, y + 126, w, INK,
            create ? f("%s    /    %s  ->  %s", repo, head, base)
                   : f("%s  #%d    /    %.12s", repo, number, s(get(db[PR], "head"), "sha")));
        fit(boldFont, 17, x, y + 161, w, INK,
            create                   ? title
            : confirmFrom == COMMENT ? filename
                                     : s(db[PR], "title"));
        BeginScissorMode(x, y + 180, w, 90);
        block_text(body, x, y + 194, w, MUTED);
        EndScissorMode();
        small(x, y + 297, MUTED, f("This will publish to GitHub as @%s.", me()));
        if (!sending && btn(R(x, bottom, 98, 37), I_BACK, "Edit", false, NULL))
            modal = confirmFrom;
        if (btn(R(x + w - 204, bottom, 204, 37), I_CHECK,
                sending ? "Submitting..." : "Publish to GitHub", true, NULL) &&
            !sending)
            post();
        return;
    }
    bool create = modal == NEWPR;
    fit(regular, 16, x, y + 71, w, MUTED,
        create ? repo : f("%s   /   #%d   /   %.12s", repo, number, s(get(db[PR], "head"), "sha")));
    if (create) {
        small(x, y + 106, MUTED, "Pull request title");
        edit(10, R(x, y + 120, w, 39), title, sizeof title, "What does this change?", false);
        small(x, y + 182, MUTED, "Head branch");
        small(x + 300, y + 182, MUTED, "Base branch");
        edit(11, R(x, y + 196, 251, 37), head, sizeof head, "feature or owner:branch", false);
        icon(I_ARROW, x + 275, y + 214, MUTED);
        edit(12, R(x + 300, y + 196, 252, 37), base, sizeof base, "main", false);
        edit(13, R(x, y + 249, w, 132), body, sizeof body, "Describe the changes (optional)", true);
        if (btn(R(x, y + 397, 142, 33), draft ? I_CHECK : I_BOX, "Draft PR", false, NULL))
            draft = !draft;
        if (IsKeyPressed(KEY_TAB)) {
            int id = 10 + (focus - 10 + (shift ? 3 : 1)) % 4;
            set_focus(id, id == 10 ? title : id == 11 ? head : id == 12 ? base : body);
        }
    } else {
        if (modal == REVIEW) {
            for (int i = 0; i < 3; i++)
                if (btn(R(x + i * 184, y + 111, 178, 38), 0, choices[i], i == reviewMode, NULL)) {
                    reviewMode = i;
                    set_focus(13, body);
                }
        } else {
            Line l = doc.lines[sel];
            fit(mono, 15, x, y + 128, w, BLUE,
                f("%s:%d   %s", filename, l.now ? l.now : l.old, l.now ? "RIGHT" : "LEFT"));
        }
        edit(13, R(x, y + 175, w, 236), body, sizeof body,
             modal == REVIEW && reviewMode == 1 ? "Optional review summary" : "Write a comment...",
             true);
    }
    fit(regular, 15, x, bottom - 20, w, RED, writeError);
    if (btn(R(x, bottom, 92, 37), 0, "Cancel", false, NULL)) {
        modal = 0;
        focus = 0;
        return;
    }
    if (btn(R(x + w - 156, bottom, 156, 37), I_ARROW, "Continue", true, NULL) || (cmd && enter))
        validate();
}
static void draw(void) {
    W = GetScreenWidth();
    H = GetScreenHeight();
    mx = GetMouseX();
    my = GetMouseY();
    shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    cmd = IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER) || IsKeyDown(KEY_LEFT_CONTROL) ||
          IsKeyDown(KEY_RIGHT_CONTROL);
    enter = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
    wheel = GetMouseWheelMoveV();
    down = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    tip[0] = 0;
    hand = ibeam = false;
    enabled = !modal;
    if (!focus || cmd) {
        while (GetCharPressed()) {
        }
    }
    static bool hadFocus = false;
    bool focused = IsWindowFocused();
    if (focused && !hadFocus) {
        if (theme == SYSTEM_MODE)
            set_theme(SYSTEM_MODE, false);
        if (loginPending) {
            loginPending = false;
            update_accounts();
        }
    }
    hadFocus = focused;
    if (!modal && cmd && IsKeyPressed(KEY_COMMA))
        open_modal(ACCOUNT);
    if (!modal && *me()) {
        if (cmd && IsKeyPressed(KEY_K))
            set_focus(1, query);
        if (cmd && IsKeyPressed(KEY_F)) {
            if (view == LIST)
                set_focus(2, search);
            else
                set_focus(3, filter);
        }
        if (cmd && IsKeyPressed(KEY_N) && *repo)
            open_modal(NEWPR);
        if (cmd && IsKeyPressed(KEY_R))
            refresh();
        if (IsKeyPressed(KEY_ESCAPE)) {
            if (focus)
                focus = 0;
            else if (sel >= 0)
                sel = endSel = -1;
            else if (view == CHANGE)
                back_to_list();
        }
    }
    BeginDrawing();
    ClearBackground(BG);
    if (!*me()) {
        int x = W / 2 - 227, y = H / 2 - 143;
        panel(R(x, y, 454, 286), SIDE, BORDER);
        logo(x + 36, y + 34);
        text(boldFont, 26, x + 85, y + 52, INK, "QuickGit");
        strong(x + 36, y + 114, INK,
               busy[USER] ? "Connecting to GitHub..." : "Connect your GitHub account");
        fit(regular, 16, x + 36, y + 150, 383, MUTED,
            *error[USER]      ? error[USER]
            : *requestedLogin ? f("Signing in as @%s", requestedLogin)
                              : "Using your active GitHub CLI session.");
        if (!busy[USER]) {
            if (btn(R(x + 36, y + 203, 211, 41), I_EXIT, "Sign in with GitHub", true, NULL))
                browse_login();
            if (btn(R(x + 259, y + 203, 157, 41), I_USER, "Accounts", false, NULL))
                open_modal(ACCOUNT);
        }
    } else {
        sidebar();
        if (*repo) {
            header();
            if (view == LIST)
                list();
            else if (view == CODE)
                explorer(headH);
            else
                changes();
        } else
            txt(side + 30, 80, MUTED,
                busy[REPOS]     ? "Loading repositories..."
                : *error[REPOS] ? error[REPOS]
                                : "Open owner/repo from the sidebar.");
    }
    dialog();
    bool loading = false;
    for (int i = 0; i < OPS; i++)
        loading |= busy[i];
    if (loading)
        fill(R(side + (int)(GetTime() * 390) % (W - side), 0, 112, 2), ACC);
    if (pressed)
        focus = 0;
    if (*tip && !modal) {
        int tw = min(width(regular, 15, tip) + 24, W - 35), tx = clamp(mx + 12, 10, W - tw - 8),
            ty = clamp(my + 25, 0, H - 38);
        panel(R(tx, ty, tw, 32), TOP, DIM);
        fit(regular, 15, tx + 12, ty + 16, tw - 18, INK, tip);
    }
    if (GetTime() < until) {
        int tw = min(width(regular, 16, toast) + 42, W - 70);
        panel(R((W - tw) / 2, H - 66, tw, 43), HOVER, DIM);
        fit(regular, 16, (W - tw) / 2 + 20, H - 45, tw - 35, INK, toast);
    }
    static int cursor = -1;
    int wanted = hand ? MOUSE_CURSOR_POINTING_HAND : ibeam ? MOUSE_CURSOR_IBEAM : MOUSE_CURSOR_DEFAULT;
    if (cursor != wanted) {
        SetMouseCursor(wanted);
        cursor = wanted;
    }
    // Sleep inside GLFW when idle. Pending reads and transient notices keep frames flowing.
    static double activeUntil;
    if (loading || down || drag || IsKeyPressed(KEY_J) || IsKeyPressed(KEY_K) ||
        IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER) || wheel.y || wheel.x || GetTime() < until ||
        IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
        activeUntil = GetTime() + .12;
    if (!smoke && !offline && GetTime() > activeUntil)
        EnableEventWaiting();
    else
        DisableEventWaiting();
    EndDrawing();
}
static Font load(const char *name) {
    int cps[256], n = 0;
    for (int i = 32; i < 127; i++)
        cps[n++] = i;
    for (int i = 160; i < 256; i++)
        cps[n++] = i;
    for (int i = 0x2010; i <= 0x2026; i++)
        cps[n++] = i;
    Font ft = LoadFontEx(name, 42, cps, n);
    SetTextureFilter(ft.texture, TEXTURE_FILTER_BILINEAR);
    return ft;
}
#ifdef __ANDROID__
#include "mobile.h"
#elif !defined(UNIT_TEST)
int main(int argc, char **argv) {
    readOnly = argc > 1 && eq(argv[1], "--read-only");
    smoke = readOnly && argc > 2 && eq(argv[2], "--smoke");
    char path[PATH_MAX];
#ifdef __APPLE__
    fmt(path, "%s../Resources", GetApplicationDirectory());
    if (chdir(path) || !realpath("Login.command", loginPath))
        return 1;
#else
    fmt(path, "%sassets", GetApplicationDirectory());
    if (chdir(path))
        return 1;
#endif
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(1376, 850, "QuickGit");
    SetWindowMinSize(1040, 630);
    SetExitKey(KEY_NULL);
    regular = load("dm-sans-500.ttf");
    boldFont = load("dm-sans-700.ttf");
    mono = load("jetbrains-mono-400.ttf");
    restore_theme();
    start_workers();
    start_session();
    int stage = 0;
    bool failure = false;
    while (!WindowShouldClose() || sending) {
        Job *j;
        while ((j = ready())) {
            process(j);
            release(j);
        }
        draw();
        if (smoke) {
            bool working = false;
            for (int i = 0; i < OPS; i++) {
                working |= busy[i];
                if (error[i][0]) {
                    fprintf(stderr, "Read check failed for operation %d\n", i);
                    failure = true;
                }
            }
            if (failure || GetTime() > 60) {
                failure = true;
                break;
            }
            if (!working) {
                if (!stage) {
                    fprintf(stderr, "Read check: login=%d repositories=%d pull requests=%d\n", !!*me(),
                            count(db[REPOS]), count(db[PULLS]));
                    if (!*repo)
                        break;
                    if (count(db[PULLS])) {
                        detail(num(at(db[PULLS], 0), "number"));
                        stage = 1;
                    } else {
                        code(true);
                        stage = 2;
                    }
                } else if (stage == 1) {
                    fprintf(stderr, "PR detail loaded, %d changed files\n", count(db[FILES]));
                    code(true);
                    stage = 2;
                } else if (stage == 2) {
                    fprintf(stderr, "Directory loaded, %d entries\n", count(db[DIRS]));
                    pulls();
                    stage = 3;
                } else {
                    fprintf(stderr, "Cached PR page: %d entries\n", count(db[PULLS]));
                    break;
                }
            }
        }
        if (!IsWindowFocused())
            WaitTime(.04);
    }
    stop_workers();
    reset_cache();
    clear_doc(&doc);
    for (int i = 0; i < OPS; i++)
        drop(i);
    for (int i = 0; i < LEN(profiles); i++)
        if (profiles[i].image.id)
            UnloadTexture(profiles[i].image);
    UnloadFont(regular);
    UnloadFont(boldFont);
    UnloadFont(mono);
    CloseWindow();
    return failure ? 1 : 0;
}
#endif
