// Portrait layout. Navigation, network jobs, review validation and diffs are shared with desktop.
enum Screen { ACCS, PROJECTS, PRS, CHANGES, THREAD, TREE, SOURCE, DIFF, REFS };
static int screen, offsetY, offsetX, extent;
static float scale, speed;
static bool extendRange;
static const int top = 166;
static void navigate(int target) {
    screen = target;
    offsetY = offsetX = 0;
    speed = 0;
    extendRange = false;
}
static void form(const char *kind, const char *heading, const char *fields) {
    J *form = json_object_new_object();
    put(form, "kind", kind);
    put(form, "title", heading);
    json_object_object_add(form, "fields", json_tokener_parse(fields));
    if (eq(kind, "account"))
        put(form, "hint",
            "Use a GitHub token for private repos and reviews. Leave it blank to browse a public "
            "profile. Tokens stay in memory until you remove the account or close this session.");
    if (eq(kind, "create")) {
        put(form, "value1", head);
        put(form, "value2", base);
    }
    mobile_form(form);
}
static void switch_login(const char *login) {
    readOnly = true;
    account(login, false);
    update_accounts();
    navigate(PROJECTS);
}
static const char *answer(J *arr, int n) {
    const char *v = json_object_get_string(at(arr, n));
    return v ? v : "";
}
static void reply(J *result) {
    const char *kind = answer(result, 0), *value = answer(result, 1);
    if (eq(kind, "account"))
        switch_login(value);
    else if (eq(kind, "open")) {
        if (valid_repo(value)) {
            choose(value, "");
            navigate(PRS);
        } else
            notify("Enter owner/repository");
    } else {
        if (eq(kind, "create")) {
            if (strlen(value) >= sizeof title || strlen(answer(result, 2)) >= sizeof head ||
                strlen(answer(result, 3)) >= sizeof base) {
                notify("Title or branch name too long");
                return;
            }
            cp(title, value);
            cp(head, answer(result, 2));
            cp(base, answer(result, 3));
            value = answer(result, 4);
            modal = NEWPR;
        } else
            modal = eq(kind, "line") ? COMMENT : REVIEW;
        if (strlen(value) >= sizeof body) {
            modal = NONE;
            notify("Message too long");
            return;
        }
        cp(body, value);
        validate();
        if (modal != CONFIRM) {
            notify(writeError);
            modal = NONE;
        }
    }
}
static void back(void) {
    if (sending)
        return;
    if (modal) {
        modal = NONE;
        return;
    }
    switch (screen) {
    case ACCS:
        if (*me())
            navigate(PROJECTS);
        break;
    case PROJECTS:
        navigate(ACCS);
        break;
    case PRS:
        navigate(PROJECTS);
        break;
    case DIFF:
    case THREAD:
        navigate(CHANGES);
        break;
    case REFS:
    case SOURCE:
        navigate(TREE);
        break;
    case TREE:
        if (*dir) {
            char *slash = strrchr(dir, '/');
            if (slash)
                *slash = 0;
            else
                dir[0] = 0;
            code(false);
            navigate(TREE);
            break;
        }
        pulls();
        navigate(PRS);
        break;
    case CHANGES:
        back_to_list();
        navigate(PRS);
        break;
    }
}
static void touch(void) {
    static float startX, startY, lastX, lastY;
    static bool moved;
    bool touching = GetTouchPointCount() > 0;
    Vector2 p = GetTouchPosition(0);
    float x = p.x / scale, y = p.y / scale;
    pressed = false;
    if (touching && !down) {
        startX = lastX = x;
        startY = lastY = y;
        moved = false;
        speed = 0;
    }
    if (touching) {
        if (fabsf(x - startX) > 7 || fabsf(y - startY) > 7)
            moved = true;
        if (moved && !modal) {
            speed = (lastY - y) * .75f + speed * .25f;
            offsetY += roundf(lastY - y);
            if (screen == SOURCE || screen == DIFF)
                offsetX = max(0, offsetX + roundf(lastX - x));
        }
        lastX = x;
        lastY = y;
    } else {
        if (down && !moved) {
            pressed = true;
            mx = lastX;
            my = lastY;
        }
        if (!down && IsGestureDetected(GESTURE_TAP | GESTURE_DOUBLETAP)) {
            pressed = true;
            mx = x;
            my = y;
        }
        offsetY += roundf(speed);
        speed *= .89f;
    }
    down = touching;
    if (!pressed)
        mx = my = -1;
    offsetY = clamp(offsetY, 0, max(0, extent - H + top + 55));
    if (IsKeyPressed(KEY_BACK))
        back();
}
static bool action(int col, int n, const char *label, bool primary) {
    int w = (W - 24) / n;
    return btn(R(15 + col * w, 106, w - 6, 46), 0, label, primary, NULL);
}
static void begin_list(void) {
    BeginScissorMode(0, top * scale, GetScreenWidth(), (H - top - 40) * scale);
    enabled = my >= top && my < H - 40;
}
static void end_list(int height) {
    extent = height;
    enabled = true;
    EndScissorMode();
}
static void accounts_page(void) {
    int y = 104 - offsetY;
    bool signedIn = *me();
    BeginScissorMode(0, 94 * scale, GetScreenWidth(), (H - 129) * scale);
    enabled = my >= 94 && my < H - 35;
    text(boldFont, 26, 20, y + 23, INK, "Accounts");
    y += 54;
    if (!count(db[ACCOUNTS])) {
        y = block_text("Browse public code or sign in to review changes and create pull requests.", 20,
                       y + 15, W - 40, MUTED) +
            12;
    }
    for (int i = 0; i < count(db[ACCOUNTS]); i++) {
        J *row = at(db[ACCOUNTS], i);
        const char *name = s(row, "login");
        bool active = !strcasecmp(me(), name);
        box(R(16, y, W - 32, 68), 10, active ? SEL : SIDE);
        avatar(49, y + 34, name, 19);
        fit(boldFont, 18, 84, y + 23, W - 155, active ? ACC : INK, name);
        small(84, y + 46, MUTED, num(row, "public") ? "Public profile" : "GitHub token");
        icon(I_CLOSE, W - 45, y + 34, MUTED);
        if (clicked(R(W - 72, y, 56, 68))) {
            mobile_remove(name);
            if (active || !strcasecmp(requestedLogin, name)) {
                offline = true;
                account("", false);
                offline = false;
            }
            update_accounts();
        } else if (clicked(R(16, y, W - 88, 68)))
            switch_login(name);
        y += 76;
    }
    if (btn(R(16, y, W - 32, 52), I_ADD, signedIn ? "Add account" : "Connect to GitHub", true, NULL))
        form("account", "GitHub account", "[\"Username\",\"Personal access token (optional)\"]");
    y += 100;
    text(boldFont, 21, 20, y, INK, "Appearance");
    y += 28;
    for (int i = 0; i < 4; i++) {
        Rectangle r = R(16 + (i % 2) * (W - 24) / 2, y + 58 * (i / 2), (W - 40) / 2, 50);
        if (btn(r, 0, themeNames[i], theme == i, NULL))
            set_theme(i, true);
    }
    end_list(y + offsetY + 120 - 94);
}
static void show_items(int op) {
    int rowH = op == PULLS ? 78 : 65;
    begin_list();
    int n = count(db[op]);
    for (int i = offsetY / rowH; i < n; i++) {
        int y = top + i * rowH - offsetY;
        if (y > H - 40)
            break;
        J *r = at(db[op], i);
        const char *label = s(r, "name"), *sub = "";
        int glyph = I_BRANCH;
        Color color = ACC;
        if (op == REPOS) {
            glyph = I_BOOK;
            sub = s(get(r, "owner"), "login");
        } else if (op == PULLS) {
            label = s(r, "title");
            glyph = I_PR;
            color = statusColor(r);
            sub = f("#%d   %s   %s", num(r, "number"), state(r), s(get(r, "user"), "login"));
        } else if (op == FILES) {
            label = s(r, "filename");
            glyph = I_DIFF;
            sub = f("+%d    -%d    %s", num(r, "additions"), num(r, "deletions"), s(r, "status"));
        } else if (op == DIRS) {
            glyph = eq(s(r, "type"), "dir") ? I_FOLDER : I_FILE;
        }
        icon(glyph, 29, y + rowH / 2, color);
        fit(boldFont, 18, 54, y + rowH / 2 - (*sub ? 11 : 0), W - 74, INK, label);
        if (*sub)
            fit(regular, 15, 54, y + rowH / 2 + 12, W - 74, op == PULLS ? color : MUTED, sub);
        fill(R(53, y + rowH - 1, W - 68, 1), BORDER);
        if (clicked(R(0, y, W, rowH))) {
            if (op == REPOS) {
                choose(s(r, "full_name"), s(r, "default_branch"));
                navigate(PRS);
            } else if (op == PULLS) {
                detail(num(r, "number"));
                navigate(CHANGES);
            } else if (op == FILES) {
                load_selected(i);
                navigate(DIFF);
            } else if (op == BRANCHES) {
                cp(branch, label);
                code(true);
                navigate(TREE);
            } else {
                bool leaf = eq(s(r, "type"), "file");
                if (!busy[RAW]) {
                    open_item(r);
                    navigate(leaf ? SOURCE : TREE);
                }
            }
            break;
        }
    }
    int y = top + n * rowH - offsetY;
    if (busy[op] || busy[USER] || busy[COMMIT])
        small(20, y + 32, MUTED, "Loading...");
    else if (*error[op])
        block_text(error[op], 20, y + 32, W - 40, RED);
    else if (!n)
        small(20, y + 32, MUTED, "Nothing here yet");
    else if (more[op] && btn(R(16, y + 8, W - 32, 48), 0, "Load more", false, NULL))
        next_page(op);
    end_list(n * rowH + 70);
}
static void source_page(void) {
    if (action(0, 4, "Copy", false))
        copy_selection(false);
    if (action(1, 4, "Link", true))
        copy_selection(true);
    if (action(2, 4, "Range", extendRange))
        extendRange = sel >= 0 && !extendRange;
    if (screen == DIFF && open_pr() && !readOnly && action(3, 4, "Note", false)) {
        if (sel < 0 || sel != endSel || doc.lines[sel].mark == '@')
            notify("Select one changed line");
        else
            form("line", "Comment on line", "[\"Message\"]");
    }
    if (!doc.n) {
        block_text(busy[RAW]     ? "Loading..."
                   : *error[RAW] ? error[RAW]
                                 : "No text preview available",
                   20, top + 25, W - 40, MUTED);
        return;
    }
    begin_list();
    for (int i = offsetY / 31; i < doc.n; i++) {
        int y = top + i * 31 - offsetY;
        if (y > H - 40)
            break;
        Line l = doc.lines[i];
        bool selected = i >= min(sel, endSel) && i <= max(sel, endSel);
        Color bg = selected        ? PAL.selection
                   : l.mark == '+' ? PAL.add
                   : l.mark == '-' ? PAL.del
                   : l.mark == '@' ? PAL.hunk
                                   : BG;
        fill(R(0, y, W, 31), bg);
        text(mono, 15, 66 - offsetX, y + 15, INK, f("%c %s", l.mark, l.text));
        fill(R(0, y, 65, 31), bg);
        text(mono, 13, 6, y + 15, MUTED, l.mark == '@' ? "" : f("%d", l.now ? l.now : l.old));
        if (clicked(R(0, y, W, 31))) {
            if (!extendRange)
                sel = i;
            endSel = i;
            extendRange = false;
        }
    }
    end_list(doc.n * 31);
}
static void thread_page(void) {
    begin_list();
    int y = top + 20 - offsetY;
    for (int op = PR; op <= INLINE; op++) {
        if (op == FILES)
            continue;
        for (int i = 0; i < (op == PR ? 1 : count(db[op])); i++) {
            J *item = op == PR ? db[PR] : at(db[op], i);
            fit(boldFont, 16, 20, y, W - 40, ACC,
                f("%s   %s", s(get(item, "user"), "login"), s(item, "state")));
            y = block_text(s(item, "body"), 20, y + 28, W - 40, INK) + 28;
        }
        if (more[op]) {
            if (btn(R(16, y, W - 32, 46), 0, "Load more", false, NULL))
                next_page(op);
            y += 62;
        }
    }
    end_list(y + offsetY - top);
}
static void mobile_draw(void) {
    touch();
    BeginDrawing();
    ClearBackground(BG);
    BeginMode2D((Camera2D){.zoom = scale});
    if (modal == CONFIRM) {
        text(boldFont, 24, 20, 100, INK,
             confirmFrom == NEWPR     ? "Create pull request?"
             : confirmFrom == COMMENT ? "Post comment?"
                                      : f("%s?", choices[reviewMode]));
        fit(boldFont, 18, 20, 146, W - 40, ACC, f("%s  /  %s", me(), repo));
        fit(regular, 17, 20, 182, W - 40, INK,
            confirmFrom == NEWPR ? title : f("#%d   %s", number, s(db[PR], "title")));
        if (confirmFrom == NEWPR)
            fit(regular, 16, 20, 214, W - 40, MUTED, f("%s  ->  %s", head, base));
        block_text(body, 20, 254, W - 40, MUTED);
        fill(R(0, H - 130, W, 130), BG);
        if (!sending && btn(R(16, H - 118, 110, 52), 0, "Cancel", false, NULL))
            modal = NONE;
        if (btn(R(138, H - 118, W - 154, 52), 0, sending ? "Sending..." : "Confirm", true, NULL) &&
            !sending)
            post();
    } else {
        bool overlayTap = modal == REVIEW && pressed;
        if (modal == REVIEW)
            pressed = false;
        bool root = screen == ACCS ? !*me() : screen == PROJECTS;
        if (root)
            logo(18, 47);
        else {
            icon(I_BACK, 34, 64, ACC);
            if (clicked(R(0, 30, 62, 68)))
                back();
        }
        const char *heading = screen == PROJECTS ? "Repositories"
                              : screen == ACCS   ? "QuickGit"
                              : screen == CHANGES || screen == THREAD
                                  ? f("#%d   %s", number, s(db[PR], "title"))
                              : screen == SOURCE || screen == DIFF ? filename
                              : screen == TREE && *dir             ? dir
                              : screen == REFS                     ? "Branches"
                                                                   : repo;
        fit(boldFont, 22, 68, 65, W - 144, INK, heading);
        if (*me()) {
            avatar(W - 37, 65, me(), 19);
            if (clicked(R(W - 70, 30, 70, 68)))
                navigate(ACCS);
        }
        switch (screen) {
        case ACCS:
            accounts_page();
            break;
        case PROJECTS:
            if (*me() && action(0, 2, "Open repo", true))
                form("open", "Open repository", "[\"owner/repository\"]");
            if (action(1, 2, "Refresh", false) && *me())
                account(me(), false);
            show_items(REPOS);
            break;
        case PRS:
            if (action(0, 3, "Code", true)) {
                code(true);
                navigate(TREE);
                break;
            }
            if (action(1, 3, "Refresh", false))
                refresh();
            if (!readOnly && action(2, 3, "New PR", false)) {
                open_modal(NEWPR);
                modal = NONE;
                form("create", "New pull request",
                     "[\"Title\",\"Head branch\",\"Base branch\",\"Message\"]");
            }
            show_items(PULLS);
            break;
        case TREE:
            if (action(0, 2, "Branches", false)) {
                if (!db[BRANCHES])
                    next_page(BRANCHES);
                navigate(REFS);
                break;
            }
            if (action(1, 2, "Pull requests", false)) {
                pulls();
                navigate(PRS);
                break;
            }
            show_items(DIRS);
            break;
        case REFS:
            fit(regular, 17, 20, 130, W - 40, MUTED, branch);
            show_items(BRANCHES);
            break;
        case CHANGES:
        case THREAD:
            if (action(0, 3, screen == THREAD ? "Files" : "Discussion", false)) {
                if (screen == THREAD)
                    navigate(CHANGES);
                else {
                    discussion_load();
                    navigate(THREAD);
                }
            }
            if (!readOnly && open_pr() && action(1, 3, "Review", true))
                modal = REVIEW;
            if (action(2, 3, "Refresh", false)) {
                refresh();
                navigate(CHANGES);
            }
            if (screen == CHANGES)
                show_items(FILES);
            else
                thread_page();
            break;
        default:
            source_page();
            break;
        }
        if (modal == REVIEW) {
            pressed = overlayTap;
            fill(R(0, 0, W, H), Fade(BLACK, .65f));
            for (int i = 0; i < 4; i++) {
                if (btn(R(20, H - 326 + i * 66, W - 40, 54), 0, i == 3 ? "Cancel" : choices[i], i == 1,
                        NULL)) {
                    modal = NONE;
                    if (i < 3) {
                        reviewMode = i;
                        form("review", choices[i], "[\"Message\"]");
                    }
                    break;
                }
            }
        }
    }
    if (until > GetTime()) {
        box(R(12, H - 140, W - 24, 94), 10, TOP);
        block_text(toast, 25, H - 118, W - 50, INK);
    }
    EndMode2D();
    EndDrawing();
}
int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(0, 0, "QuickGit");
    SetTargetFPS(60);
    W = 420;
    scale = (float)GetScreenWidth() / W;
    H = GetScreenHeight() / scale;
    regular = load("dm-sans-500.ttf");
    boldFont = load("dm-sans-700.ttf");
    mono = load("jetbrains-mono-400.ttf");
    restore_theme();
    start_workers();
    navigate(ACCS);
    while (!WindowShouldClose()) {
        J *result = mobile_poll();
        if (result) {
            reply(result);
            json_object_put(result);
        }
        Job *j;
        while ((j = ready())) {
            bool active = j->session == session;
            process(j);
            if (active && j->op == USER) {
                if (*j->err)
                    navigate(ACCS);
                else {
                    char key[2048] = {0};
                    readOnly = !mobile_credential(requestedLogin, key, sizeof key) || eq(key, "public");
                    for (volatile char *p = key; *p; p++)
                        *p = 0;
                }
            } else if (active && j->op >= CREATE) {
                modal = NONE;
                if (!*j->err)
                    navigate(CHANGES);
            }
            release(j);
        }
        mobile_draw();
    }
    stop_workers();
    reset_cache();
    clear_doc(&doc);
    for (int i = 0; i < OPS; i++)
        drop(i);
    for (int i = 0; i < LEN(profiles); i++) {
        if (profiles[i].image.id)
            UnloadTexture(profiles[i].image);
        profiles[i] = (Profile){0};
    }
    pictures = 0;
    modal = NONE;
    sending = down = false;
    UnloadFont(regular);
    UnloadFont(boldFont);
    UnloadFont(mono);
    CloseWindow();
    return 0;
}
