// The CO-OP entry of the game's own main menu: host, join, address, password and invites.
// Included by dinput8proxy.c.
//
// The main menu is a Flash movie filled by script: OLUIFrontEnd_MainMenu.PopulateButtons gives the
// button bar a list of labels and remembers which place each button got; a click arrives as
// OnButtonClick(place). So a button of our own needs no change to the game's files: put it in the
// list, move the remembered places behind it up by one, and take the clicks on it. The co-op pages
// are the same bar with other labels. Everything is found by name in the engine's reflection data.

#define UFIELD_NEXT_OFF      0x68
#define USTRUCT_CHILDREN_OFF 0x88
#define UPROPERTY_FLAGS_OFF  0x78
#define UPROPERTY_OFFSET_OFF 0x94           /* not 8-aligned */
#define CPF_PARM             0x080u
#define CPF_RETURN           0x400u
#define EVENT_INDEX_OFF      0x2C           /* GFxClikWidget.EventData.Index */
#define KEY_NAME_OFF         4              /* FilterButtonInput(int controller, name key, byte event), returns bool */
#define KEY_EVENT_OFF        12
#define KEY_RETURN_OFF       16
#define KEY_RELEASED         1
#define MENU_ROWS            16
#define MENU_TEXT            80
#define MENU_ADDRESSES       8

enum { MENU_STATUS = 1, MENU_NEW = 2 };
enum { PAGE_GAME, PAGE_COOP, PAGE_HOST, PAGE_JOIN };
enum { DO_NOTHING, DO_HOST_PAGE, DO_JOIN_PAGE, DO_BACK, DO_ADDRESS, DO_PASSWORD, DO_COPY, DO_PASTE, DO_START, DO_STOP,
       DO_GAME };                           /* DO_GAME + place = a button of the game itself. DO_NOTHING = text, not a button */

static struct {
    BYTE *view, *movie, *bar;               // checked again on every tick, NULL = main menu not on screen
    void *clickFn, *keyFn;
    int   page, rows, action[MENU_ROWS], selected;
    int   place;                            // of our button in the game's list, -1 = not there
    WORD  game[MENU_ROWS][MENU_TEXT];       // the game's own labels, without ours
    int   grey[MENU_ROWS];
    int   clicked;                          // row, -1 = none
    int   editing;                          // DO_ADDRESS or DO_PASSWORD while typing
    int   shift, ctrl;
    int   dirty;                            // MENU_NEW: show the page; MENU_STATUS: same page, other status
    char  own[MENU_ADDRESSES][16];          // this PC's addresses
    int   ownCount, ownPick;
    char  hostAddress[16];                  // the last one chosen for hosting
    char  address[16], port[6], password[COOP_PASSWORD_MAX + 1];
    char  hostPassword[COOP_PASSWORD_MAX + 1];
    char  status[MENU_TEXT], note[MENU_TEXT];
} g_menu = { NULL, NULL, NULL, NULL, NULL, PAGE_GAME, 0, { 0 }, 0, -1, -1 };

// ---- reflection ---------------------------------------------------------------------------
static BYTE* MenuMember(BYTE* cls, const char* name)
{
    char n[64];
    for (int depth = 0; depth < 32 && Readable(cls, USTRUCT_CHILDREN_OFF + 8); depth++, cls = *(BYTE**)(cls + USTRUCT_SUPER_OFF)) {
        BYTE* m = *(BYTE**)(cls + USTRUCT_CHILDREN_OFF);
        for (int i = 0; i < 5000 && Readable(m, UPROPERTY_OFFSET_OFF + 4); i++, m = *(BYTE**)(m + UFIELD_NEXT_OFF))
            if (ObjName(m, n, sizeof(n)) && StrEq(n, name)) return m;
    }
    return NULL;
}

// Same, remembered: the menu asks for the same few names again and again.
static BYTE* MenuFind(const BYTE* obj, const char* name)
{
    static struct { BYTE *cls, *member; const char* name; } seen[64];
    static int next = 0;
    BYTE* cls = *(BYTE* const*)(obj + UOBJECT_CLASS_OFF);
    for (int i = 0; i < 64; i++) if (seen[i].cls == cls && seen[i].name && StrEq(seen[i].name, name)) return seen[i].member;
    BYTE* m = MenuMember(cls, name);
    if (!m) return NULL;
    seen[next].cls = cls; seen[next].member = m; seen[next].name = name;
    next = (next + 1) & 63;
    return m;
}

// The address of a property inside obj, NULL if there is no such property.
static BYTE* MenuField(BYTE* obj, const char* name)
{
    if (!Readable(obj, UOBJECT_CLASS_OFF + 8)) return NULL;
    const BYTE* p = MenuFind(obj, name);
    BYTE* at = p ? obj + *(const int*)(p + UPROPERTY_OFFSET_OFF) : NULL;
    return ReadableSpan(at, 16) ? at : NULL;
}

static BYTE* MenuObject(BYTE* obj, const char* name)
{
    BYTE** at = (BYTE**)MenuField(obj, name);
    return at && Readable(*at, UOBJECT_CLASS_OFF + 8) ? *at : NULL;
}

typedef struct { const void* data; int size; } MenuArg;

static const char* g_menuFailed = "nothing";                 /* what to name in the log */

// Calls a script function; the arguments go in the order of its parameters. Returns 0 if there is none.
static int MenuCall(BYTE* obj, const char* name, const MenuArg* args, int count, void* ret, int retSize)
{
    __declspec(align(8)) BYTE parms[256];
    BYTE* fn = obj ? MenuFind(obj, name) : NULL;
    int retAt = -1;
    g_menuFailed = name;                                     /* the last one tried is the one that failed */
    if (!fn) return 0;
    memset(parms, 0, sizeof(parms));
    for (int a = 0, after = -1; a <= count; a++) {           /* the next parameter is the one with the next offset */
        int best = -1;
        const BYTE* m = *(BYTE**)(fn + USTRUCT_CHILDREN_OFF);
        for (int i = 0; i < 64 && Readable(m, UPROPERTY_OFFSET_OFF + 4); i++, m = *(BYTE* const*)(m + UFIELD_NEXT_OFF)) {
            int off = *(const int*)(m + UPROPERTY_OFFSET_OFF);
            DWORD flags = *(const DWORD*)(m + UPROPERTY_FLAGS_OFF);
            if (!(flags & CPF_PARM)) continue;
            if (flags & CPF_RETURN) { retAt = off; continue; }
            if (off > after && (best < 0 || off < best)) best = off;
        }
        if (a == count) break;
        if (best < 0 || best + args[a].size > (int)sizeof(parms)) return 0;
        memcpy(parms + best, args[a].data, (size_t)args[a].size);
        after = best;
    }
    if (ret && (retAt < 0 || retAt + retSize > (int)sizeof(parms))) return 0;
    g_originalProcessEvent(obj, fn, parms, NULL);
    if (ret) memcpy(ret, parms + retAt, (size_t)retSize);
    return 1;
}

static FStr MenuStr(const char* s, WORD* buf, int cap)
{
    int n = 0;
    while (s[n] && n < cap - 1) { buf[n] = (BYTE)s[n]; n++; }
    buf[n++] = 0;
    FStr r = { buf, n, n };
    return r;
}

// The highlighted row, -1 if unknown.
static int MenuAt(void)
{
    WORD w[16];
    FStr index = MenuStr("selectedIndex", w, 16);
    MenuArg get = { &index, 16 };
    float at = -1.0f;
    return MenuCall(g_menu.bar, "GetFloat", &get, 1, &at, 4) && at >= 0.0f && at < MENU_ROWS ? (int)at : -1;
}

static int MenuPoint(int row)
{
    WORD w[16];
    float at = (float)row;
    FStr index = MenuStr("selectedIndex", w, 16);
    MenuArg set[2] = { { &index, 16 }, { &at, 4 } };
    return MenuCall(g_menu.bar, "SetFloat", set, 2, NULL, 0);
}

// ---- the button bar -----------------------------------------------------------------------
static int MenuShow(const FStr* labels, const int* disabled, int count, int selected)   /* disabled may be NULL */
{
    WORD w1[16], w2[16], w3[16];
    BYTE *list = NULL, *item;
    FStr object = MenuStr("Object", w1, 16), label = MenuStr("label", w2, 16), grey = MenuStr("disabled", w3, 16);
    if (!MenuCall(g_menu.movie, "CreateArray", NULL, 0, &list, 8) || !list) return 0;
    for (int i = 0; i < count; i++) {
        MenuArg make = { &object, 16 }, text[2] = { { &label, 16 }, { &labels[i], 16 } };
        if (!MenuCall(g_menu.movie, "CreateObject", &make, 1, &item, 8) || !item) return 0;
        MenuArg put2[2] = { { &i, 4 }, { &item, 8 } }, off[2] = { { &grey, 16 }, { &disabled[i], 4 } };
        if (disabled && disabled[i] && !MenuCall(item, "SetBool", off, 2, NULL, 0)) return 0;
        if (!MenuCall(item, "SetString", text, 2, NULL, 0) || !MenuCall(list, "SetElementObject", put2, 2, NULL, 0)) return 0;
    }
    FStr provider = MenuStr("dataProvider", w1, 16);
    MenuArg give[2] = { { &provider, 16 }, { &list, 8 } };
    return MenuCall(g_menu.bar, "SetObject", give, 2, NULL, 0) && MenuPoint(selected);
}

static const char* const kPlaces[9] = { "ContinueButtonIndex", "StartButtonIndex", "StartDLCButtonIndex", "ChaptersButtonIndex", "LoadButtonIndex",
                                        "RecordingButtonIndex", "OptionsButtonIndex", "CreditsButtonIndex", "ExitButtonIndex" };
#define OPTIONS_BUTTON 6
#define EXIT_BUTTON    8

// Is our button in the list the game made last? Its own places start at 0 without a gap, so
// a game button on our place means the game has filled the list again.
static int MenuHasPlace(void)
{
    int options = 0;
    for (int k = 0; k < 9; k++) {
        const int* at = (const int*)MenuField(g_menu.view, kPlaces[k]);
        if (!at || *at == g_menu.place) return 0;
        if (k == OPTIONS_BUTTON) options = *at;
    }
    return g_menu.place >= 0 && options == g_menu.place + 1;
}

// The game's own list with CO-OP in front of Options. The labels are read back from the bar: for a
// button the game does not show, the remembered place is an old or never set one.
static int MenuShowGame(void)
{
    static int count = 0;
    int disabled[MENU_ROWS + 1];
    FStr labels[MENU_ROWS + 1];
    WORD wide[MENU_TEXT];
    if (!MenuHasPlace()) {
        int* places[9];
        WORD w[16], w2[16];
        BYTE *list = NULL, *item;
        for (int k = 0; k < 9; k++) if (!(places[k] = (int*)MenuField(g_menu.view, kPlaces[k]))) return 0;
        int options = *places[OPTIONS_BUTTON], last = *places[EXIT_BUTTON];
        if (options < 0 || last <= options) return 1;        /* not filled yet */
        if (last >= MENU_ROWS) return 0;
        FStr name = MenuStr("dataProvider", w, 16);
        MenuArg get = { &name, 16 };
        if (!MenuCall(g_menu.bar, "GetObject", &get, 1, &list, 8) || !list) return 0;
        name = MenuStr("label", w, 16);
        FStr off = MenuStr("disabled", w2, 16);
        MenuArg getOff = { &off, 16 };
        for (int i = 0; i <= last; i++) {
            MenuArg at = { &i, 4 };
            FStr text = { NULL, 0, 0 };
            if (!MenuCall(list, "GetElementObject", &at, 1, &item, 8) || !item || !MenuCall(item, "GetString", &get, 1, &text, 16) ||
                !MenuCall(item, "GetBool", &getOff, 1, &g_menu.grey[i], 4)) return 0;
            int n = 0;
            for (; n < text.Num && n < MENU_TEXT - 1 && Readable(text.Data, (uintptr_t)text.Num * 2) && text.Data[n]; n++) g_menu.game[i][n] = text.Data[n];
            g_menu.game[i][n] = 0;
            if (n == 5 && g_menu.game[i][0] == 'C' && g_menu.game[i][1] == 'O' && g_menu.game[i][2] == '-') log_write("[MENU ERROR] CO-OP is in the list twice");
        }
        count = last + 1;
        g_menu.place = options;
        for (int k = 0; k < 9; k++) if (*places[k] >= options) ++*places[k];
    }
    char line[MENU_TEXT] = "CO-OP";
    if (g_menu.status[0]) { str_cat(line, ": ", sizeof(line)); str_cat(line, g_menu.status, sizeof(line)); }
    for (int i = 0; i < count; i++) {
        int n = 0;
        while (g_menu.game[i][n]) n++;
        FStr text = { g_menu.game[i], n + 1, n + 1 };
        int at = i < g_menu.place ? i : i + 1;
        labels[at] = text;
        disabled[at] = g_menu.grey[i] & 1;
    }
    labels[g_menu.place] = MenuStr(line, wide, MENU_TEXT);
    disabled[g_menu.place] = 0;
    return MenuShow(labels, disabled, count + 1, g_menu.selected);
}

static void MenuRow(WORD rows[][MENU_TEXT], int action, const char* a, const char* b, const char* c)
{
    char row[MENU_TEXT] = "";
    if (g_menu.rows >= MENU_ROWS) return;
    str_cat(row, a, MENU_TEXT); str_cat(row, b, MENU_TEXT); str_cat(row, c, MENU_TEXT);
    MenuStr(row, rows[g_menu.rows], MENU_TEXT);
    g_menu.action[g_menu.rows++] = action;
}

static const char* MenuNetwork(const char* ip)               /* which kind of network an address of this PC is on */
{
    if (ip[0] == '2' && ip[1] == '6' && ip[2] == '.') return "  (Radmin VPN)";
    if (ip[0] == '1' && ip[1] == '0' && ip[2] == '0' && ip[3] == '.' && ip[4] != '.' && ip[5] != '.' && ip[5]) return "  (Tailscale)";
    if ((ip[0] == '1' && ip[1] == '9' && ip[2] == '2' && ip[3] == '.') || (ip[0] == '1' && ip[1] == '0' && ip[2] == '.')) return "  (home network)";
    return "";
}

// The first button from a row on; text is no button. Turns round at the end of the list.
static int MenuButton(int row, int step)
{
    for (int turn = 0; turn < 2; turn++, step = -step)
        for (int i = row; i >= 0 && i < g_menu.rows; i += step) if (g_menu.action[i] != DO_NOTHING) return i;
    return row;
}

static int MenuShowCoop(void)
{
    static WORD rows[MENU_ROWS][MENU_TEXT];
    FStr labels[MENU_ROWS];
    int text[MENU_ROWS];
    const char* cursor = "_";
    g_menu.rows = 0;
    if (g_menu.page == PAGE_COOP) {
        if (g_game.relay.started) {
            if (g_game.relay.is_host) {
                const int* recordings = (const int*)MenuField(g_menu.view, "RecordingButtonIndex");
                MenuRow(rows, DO_COPY, "Copy Invite", "", "");
                for (int i = 0; i < g_menu.place && g_menu.rows < MENU_ROWS; i++) {   /* what is above Options starts a game */
                    if (recordings && i == *recordings) continue;
                    memcpy(rows[g_menu.rows], g_menu.game[i], sizeof(rows[0]));
                    g_menu.action[g_menu.rows++] = g_menu.grey[i] & 1 ? DO_NOTHING : DO_GAME + i;
                }
            }
            MenuRow(rows, DO_STOP, "Stop Co-op", g_game.relay.is_host ? "" : " (back to your own saves)", "");
        } else {
            MenuRow(rows, DO_HOST_PAGE, "Host a Game", "", "");
            MenuRow(rows, DO_JOIN_PAGE, "Join a Friend", "", "");
        }
    } else if (g_menu.page == PAGE_HOST) {
        const char* own = g_menu.own[g_menu.ownPick];
        if (g_menu.ownCount > 1) MenuRow(rows, DO_ADDRESS, "Address: ", own, MenuNetwork(own));
        MenuRow(rows, DO_PASSWORD, "Password: ", g_menu.hostPassword, g_menu.editing ? cursor : "");
        MenuRow(rows, DO_START, "Start Hosting", "", "");
    } else {
        MenuRow(rows, DO_PASTE, "Paste Invite", "", "");
        MenuRow(rows, DO_ADDRESS, "Address: ", g_menu.address, g_menu.editing == DO_ADDRESS ? cursor : "");
        MenuRow(rows, DO_PASSWORD, "Password: ", g_menu.password, g_menu.editing == DO_PASSWORD ? cursor : "");
        MenuRow(rows, DO_START, "Join", "", "");
    }
    MenuRow(rows, DO_BACK, "Back", "", "");
    /* Text comes last: the buttons stay where they are, and the movie loses the highlight on a first row that was text before. */
    const char* only = g_menu.page != PAGE_HOST || g_menu.ownCount > 1 ? "" : g_menu.ownCount ? g_menu.own[0] : "none, turn on your VPN";
    if (g_menu.note[0] || g_menu.status[0] || only[0]) MenuRow(rows, DO_NOTHING, " ", "", "");
    if (only[0]) MenuRow(rows, DO_NOTHING, "Your address: ", only, MenuNetwork(only));
    if (g_menu.note[0]) MenuRow(rows, DO_NOTHING, g_menu.note, "", "");
    if (g_menu.status[0]) MenuRow(rows, DO_NOTHING, g_menu.status, "", "");
    if (g_menu.selected >= g_menu.rows) g_menu.selected = 0;
    g_menu.selected = MenuButton(g_menu.selected, 1);
    for (int i = 0; i < g_menu.rows; i++) {
        int n = 0;
        while (rows[i][n]) n++;
        labels[i].Data = rows[i]; labels[i].Num = labels[i].Max = n + 1;
        text[i] = g_menu.action[i] == DO_NOTHING;
    }
    return MenuShow(labels, text, g_menu.rows, g_menu.selected);
}

// ---- clipboard ----------------------------------------------------------------------------
static char g_menuTestClipboard[128];                        /* test runs leave the owner's clipboard alone */

static int MenuCopy(const char* text)
{
    size_t n = str_len(text) + 1;
    if (IsTestRun()) { g_menuTestClipboard[0] = '\0'; str_cat(g_menuTestClipboard, text, sizeof(g_menuTestClipboard)); return 1; }
    if (!OpenClipboard(GetActiveWindow())) return 0;         /* without an owner, SetClipboardData may fail */
    HANDLE mem = GlobalAlloc(GMEM_MOVEABLE, n);
    void* to = mem ? GlobalLock(mem) : NULL;
    int ok = 0;
    if (to) {
        memcpy(to, text, n);
        GlobalUnlock(mem);
        ok = EmptyClipboard() && SetClipboardData(CF_TEXT, mem) != NULL;   /* Windows owns the memory from here */
    }
    if (mem && !ok) GlobalFree(mem);
    CloseClipboard();
    return ok;
}

static void MenuReadClipboard(char* out, int cap)
{
    int n = 0;
    out[0] = '\0';
    if (IsTestRun()) { str_cat(out, g_menuTestClipboard, (size_t)cap); return; }
    if (!OpenClipboard(NULL)) return;
    HANDLE mem = GetClipboardData(CF_TEXT);
    const char* from = mem ? (const char*)GlobalLock(mem) : NULL;
    if (from) {
        size_t size = GlobalSize(mem);
        while (n < cap - 1 && (size_t)n < size && from[n]) { out[n] = from[n]; n++; }
        out[n] = '\0';
        GlobalUnlock(mem);
    }
    CloseClipboard();
}

// ---- actions ------------------------------------------------------------------------------
static void MenuNote(const char* text) { g_menu.note[0] = '\0'; str_cat(g_menu.note, text, MENU_TEXT); g_menu.dirty = MENU_NEW; }

static void MenuGo(int page)
{
    g_menu.page = page;
    g_menu.selected = g_menu.editing = 0;
    MenuNote("");
}

static void MenuPaste(void)
{
    char text[128];
    MenuReadClipboard(text, sizeof(text));
    MenuNote(coop_invite_read(text, g_menu.address, g_menu.port, g_menu.password) ? "Invite pasted, now choose Join" : "Copy your friend's invite first");
}

static void MenuCopyInvite(void)
{
    char text[128], address[16], password[COOP_PASSWORD_MAX + 1];
    if (!GetEnvironmentVariableA("COOP_ADDRESS", address, sizeof(address))) address[0] = '\0';   /* what is really in use */
    if (!GetEnvironmentVariableA("COOP_PASSWORD", password, sizeof(password))) password[0] = '\0';
    MenuNote(coop_invite_write(text, sizeof(text), address, g_menu.port, password) && MenuCopy(text) ? "Invite copied, now send it to your friends" : "Could not copy the invite");
}

static void MenuStop(void)
{
    coop_game_stop(&g_game);
    SetEnvironmentVariableA("COOP_ROLE", NULL);
    if (!UseSaveFolder(0)) log_write("[SAVES ERROR] saves stay in SaveCoop until the game is started again");
    MenuCall(g_menu.view, "PopulateButtons", NULL, 0, NULL, 0);   /* Continue may belong to the other saves now */
    log_write("[COOP] stopped from the menu");
}

static void MenuStart(int host)
{
    const char* address = host ? (g_menu.ownCount ? g_menu.own[g_menu.ownPick] : "") : g_menu.address;
    const char* password = host ? g_menu.hostPassword : g_menu.password;
    if (!address[0]) { MenuNote(host ? "No network found, turn on your VPN" : "Paste the invite first"); return; }
    if (host && !password[0]) { MenuNote("Type a password first"); return; }
    if (g_game.relay.started) MenuStop();
    if (!UseSaveFolder(!host)) { MenuNote("Could not keep your saves apart"); return; }
    SetEnvironmentVariableA("COOP_ROLE", host ? "host" : "client");
    SetEnvironmentVariableA("COOP_ADDRESS", address);
    SetEnvironmentVariableA("COOP_PORT", g_menu.port);
    SetEnvironmentVariableA("COOP_PASSWORD", password[0] ? password : NULL);
    if (coop_game_start_from_env(&g_game, &kCoopCalls) != 0) {
        MenuStop();
        MenuNote(host ? "Could not start, try another address" : "That address does not work");
        return;
    }
    if (host) { g_menu.hostAddress[0] = '\0'; str_cat(g_menu.hostAddress, address, sizeof(g_menu.hostAddress)); }
    if (coop_config_save(g_configPath, address, g_menu.port, password) != 0) log_write("[MENU] settings could not be saved");
    MenuCall(g_menu.view, "PopulateButtons", NULL, 0, NULL, 0);
    MenuGo(PAGE_COOP);
    MenuNote(host ? "Send the invite, then start the game here" : "You are taken into the game when the host starts it");
}

static void MenuFindOwn(void)
{
    g_menu.ownCount = coop_net_local_addresses(g_menu.own, MENU_ADDRESSES);
    if (IsTestRun()) { memcpy(g_menu.own[0], "127.0.0.1", 10); g_menu.ownCount = 1; }   /* no firewall question on the owner's screen */
    g_menu.ownPick = 0;
    for (int i = 0; i < g_menu.ownCount; i++) if (StrEq(g_menu.own[i], g_menu.hostAddress)) g_menu.ownPick = i;
}

// The settings file holds one address and password: of the last game, hosted or joined.
static void MenuLoad(void)
{
    char invite[COOP_INVITE_MAX];
    if (!GetEnvironmentVariableA("COOP_ADDRESS", g_menu.address, sizeof(g_menu.address))) g_menu.address[0] = '\0';
    if (!GetEnvironmentVariableA("COOP_PASSWORD", g_menu.password, sizeof(g_menu.password))) g_menu.password[0] = '\0';
    if (!GetEnvironmentVariableA("COOP_PORT", g_menu.port, sizeof(g_menu.port)) ||
        !coop_invite_write(invite, sizeof(invite), "127.0.0.1", g_menu.port, "")) memcpy(g_menu.port, "27777", 6);
    memcpy(g_menu.hostAddress, g_menu.address, sizeof(g_menu.address));
    MenuFindOwn();
    if (!g_menu.ownCount || !StrEq(g_menu.own[g_menu.ownPick], g_menu.address)) return;   /* a friend's: hosting gets a new password */
    memcpy(g_menu.hostPassword, g_menu.password, sizeof(g_menu.password));
    if (!IsTestRun()) g_menu.address[0] = g_menu.password[0] = '\0';
}

static void MenuDo(int action)
{
    if (action >= DO_GAME) {                                 /* the game does the rest; backing out of its next screen leads here again */
        BYTE ev[EVENT_INDEX_OFF + 4] = { 0 };
        MenuArg give = { ev, sizeof(ev) };
        *(int*)(ev + EVENT_INDEX_OFF) = action - DO_GAME;
        MenuNote("");
        MenuCall(g_menu.view, "OnButtonClick", &give, 1, NULL, 0);
        return;
    }
    switch (action) {
    case DO_HOST_PAGE:
        MenuFindOwn();
        if (!g_menu.hostPassword[0]) coop_auth_make_password(g_menu.hostPassword, 8);
        MenuGo(PAGE_HOST);
        break;
    case DO_JOIN_PAGE: MenuGo(PAGE_JOIN); break;
    case DO_BACK:
        MenuGo(g_menu.page == PAGE_COOP ? PAGE_GAME : PAGE_COOP);
        break;
    case DO_ADDRESS:
        if (g_menu.page == PAGE_HOST) { if (g_menu.ownCount) g_menu.ownPick = (g_menu.ownPick + 1) % g_menu.ownCount; }
        else g_menu.editing = DO_ADDRESS;
        break;
    case DO_PASSWORD: g_menu.editing = DO_PASSWORD; break;
    case DO_COPY:  MenuCopyInvite(); break;
    case DO_PASTE: MenuPaste(); break;
    case DO_START: MenuStart(g_menu.page == PAGE_HOST); break;
    case DO_STOP:  MenuStop(); MenuGo(PAGE_COOP); break;
    }
    g_menu.shift = g_menu.ctrl = 0;                          /* a key let go while another window was in front */
    g_menu.dirty = MENU_NEW;
}

// ---- typing -------------------------------------------------------------------------------
static char MenuChar(const char* key)                        /* the engine names keys, it does not say what they type */
{
    static const char* const digits[10] = { "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine" };
    char k[24];
    int n = 0;
    for (; key[n] && n < 23; n++) k[n] = key[n] >= 'A' && key[n] <= 'Z' ? (char)(key[n] + 32) : key[n];
    k[n] = '\0';
    if (n == 1 && k[0] >= 'a' && k[0] <= 'z') return g_menu.shift ? (char)(k[0] - 32) : k[0];
    const char* digit = k[0] == 'n' && k[1] == 'u' && k[2] == 'm' && k[3] == 'p' && k[4] == 'a' && k[5] == 'd' ? k + 6 : k;
    for (int d = 0; d < 10; d++) if (StrEq(digit, digits[d])) return (char)('0' + d);   /* also with Shift: that is how French keyboards type them */
    if (StrEq(k, "period") || StrEq(k, "decimal")) return '.';
    if (StrEq(k, "hyphen") || StrEq(k, "underscore") || StrEq(k, "subtract")) return '-';
    return 0;
}

static void MenuType(const char* key)
{
    int address = g_menu.editing == DO_ADDRESS;
    char* text = address ? g_menu.address : g_menu.page == PAGE_HOST ? g_menu.hostPassword : g_menu.password;
    int max = address ? 15 : COOP_PASSWORD_MAX, n = (int)str_len(text);
    char c = MenuChar(key);
    g_menu.dirty = MENU_NEW;
    if (StrEq(key, "Enter") || StrEq(key, "Escape") || StrEq(key, "Tab")) { g_menu.editing = 0; return; }
    if (StrEq(key, "BackSpace")) {
        if (n) text[n - 1] = '\0';
        if (n && address) memcpy(g_menu.port, "27777", 6);   /* a port from an old invite is not this friend's */
        return;
    }
    if (g_menu.ctrl) {
        char pasted[128];
        int from = 0;
        if (!StrEq(key, "V") && !StrEq(key, "v")) return;
        MenuReadClipboard(pasted, sizeof(pasted));
        if (address) {                                       /* a whole invite, or an address alone */
            char ip[16], port[6], password[COOP_PASSWORD_MAX + 1];
            if (!coop_invite_read(pasted, ip, port, password)) return;
            memcpy(g_menu.address, ip, sizeof(ip)); memcpy(g_menu.port, port, sizeof(port));
            if (password[0]) memcpy(g_menu.password, password, sizeof(password));
            return;
        }
        while (pasted[from] == ' ') from++;
        for (n = 0; n < max && pasted[from + n] > ' ' && pasted[from + n] < 0x7F; n++) text[n] = pasted[from + n];
        text[n] = '\0';
        return;
    }
    if (!c || n >= max || (address && c != '.' && (c < '0' || c > '9'))) return;
    text[n] = c;
    text[n + 1] = '\0';
    if (address) memcpy(g_menu.port, "27777", 6);
}

// Called for every script event. Returns 1 when it was ours and the game must not see it.
static int MenuEvent(void* obj, void* fn, BYTE* parms)
{
    char key[24];
    if (!fn) return 0;
    if (g_menu.view && fn == g_menu.clickFn && obj == g_menu.view) {
        int place = *(const int*)(parms + EVENT_INDEX_OFF);
        if (IsTestRun()) { Line l; l.n = 0; put(&l, "[MENU] click event:"); for (int i = 0; i < 14; i++) { put(&l, " "); put_hex(&l, ((const DWORD*)parms)[i], 8); } log_line(&l); }
        if (g_menu.page == PAGE_GAME && (place != g_menu.place || !MenuHasPlace())) return 0;
        if (place >= 0) g_menu.clicked = place;                              /* the next tick acts: not while the movie is running */
        return 1;
    }
    if (fn != g_menu.keyFn || obj != g_menu.movie) return 0;
    if (!NameByIndex(*(const int*)(parms + KEY_NAME_OFF), key, sizeof(key))) return 0;
    int up = parms[KEY_EVENT_OFF] == KEY_RELEASED;
    if (IsTestRun()) { Line l; l.n = 0; put(&l, "[MENU] key "); put(&l, key); put(&l, " event="); put_int(&l, parms[KEY_EVENT_OFF]); log_line(&l); }
    if (StrEq(key, "LeftShift") || StrEq(key, "RightShift")) g_menu.shift = !up;
    if (StrEq(key, "LeftControl") || StrEq(key, "RightControl")) g_menu.ctrl = !up;
    if (!g_menu.view || g_menu.page == PAGE_GAME) return 0;
    int back = StrEq(key, "Escape") || StrEq(key, "XboxTypeS_B");
    int mouse = StrEq(key, "LeftMouseButton") || StrEq(key, "MouseX") || StrEq(key, "MouseY");
    if (!back && (!g_menu.editing || mouse)) return 0;
    if (!up) {
        if (g_menu.editing) MenuType(back ? "Escape" : key);
        else if (parms[KEY_EVENT_OFF] == 0) g_menu.clicked = -2;   /* back */
    }
    *(int*)(parms + KEY_RETURN_OFF) = 1;
    return 1;
}

// ---- every tick ---------------------------------------------------------------------------
static void MenuSetStatus(void)
{
    char now[MENU_TEXT] = "";
    const CoopRelay* r = &g_game.relay;
    if (r->started && r->is_host) {
        int n = coop_relay_player_count(r);
        char count[2] = { (char)('0' + n), 0 };
        str_cat(now, n ? "hosting, " : "hosting, waiting for friends", sizeof(now));
        if (n) { str_cat(now, count, sizeof(now)); str_cat(now, n == 1 ? " friend here" : " friends here", sizeof(now)); }
    } else if (r->started) {
        str_cat(now, r->slot >= 0 ? "connected, waiting for the host" : r->answer == COOP_JOIN_WRONG_PASSWORD ? "wrong password" :
                     r->answer == COOP_JOIN_FULL ? "the game is full" : r->answer == COOP_JOIN_VERSION ? "not the same mod version" : "looking for the host...", sizeof(now));
    }
    if (StrEq(now, g_menu.status)) return;
    memcpy(g_menu.status, now, sizeof(now));
    if (g_menu.page <= PAGE_COOP) g_menu.dirty |= MENU_STATUS;
}

// The main menu, when it is on screen with no other screen above it.
static int MenuLook(void)
{
    BYTE* controller = *(BYTE**)(g_moduleBase + LOCAL_CONTROLLER_RVA);
    BYTE* hud = Readable(controller, CONTROLLER_HERO_OFF + 8) ? MenuObject(controller, "HUD") : NULL;
    BYTE* movie = hud ? MenuObject(hud, "MenuManager") : NULL;
    BYTE* view = movie ? MenuObject(movie, "MainMenuView") : NULL;
    const CoopTArray* stack = view ? (const CoopTArray*)MenuField(movie, "ViewStack") : NULL;
    BYTE* bar = view ? MenuObject(view, "ButtonBar") : NULL;
    if (!bar || !stack || stack->Num < 1 || stack->Num > 16 || !Readable(stack->Data, (uintptr_t)stack->Num * 8) || stack->Data[stack->Num - 1] != view) return 0;
    if (view != g_menu.view || bar != g_menu.bar) {
        g_menu.view = view; g_menu.movie = movie; g_menu.bar = bar;
        g_menu.clickFn = MenuFind(view, "OnButtonClick");
        g_menu.keyFn = MenuFind(movie, "FilterButtonInput");
        g_menu.dirty = MENU_NEW;                                    /* the place stays: it may be the same list, with our button in it */
        log_write(g_menu.clickFn && g_menu.keyFn ? "[MENU] main menu found" : "[MENU ERROR] main menu without its functions");
    }
    return g_menu.clickFn && g_menu.keyFn;
}

static void MenuTick(void)
{
    static int failed = 0, loaded = 0;
    static DWORD failedAt = 0;
    if (failed && GetTickCount() - failedAt < 500) return;
    if (!MenuLook()) {
        g_menu.view = NULL;
        if (!WldAtMainMenu()) g_menu.page = PAGE_GAME;       /* else a screen of the game is on top, and may be closed again */
        g_menu.editing = g_menu.shift = g_menu.ctrl = 0;
        g_menu.clicked = -1;
        return;
    }
    if (!loaded) {                                           /* what coop_config_load found in the settings file */
        loaded = 1;
        MenuLoad();
    }
    if (g_menu.clicked != -1) {
        int row = g_menu.clicked;
        g_menu.clicked = -1;
        g_menu.editing = 0;
        if (g_menu.page == PAGE_GAME) { if (row >= 0) MenuGo(PAGE_COOP); }
        else if (row == -2) MenuDo(DO_BACK);
        else if (row < g_menu.rows) { g_menu.selected = row; MenuDo(g_menu.action[row]); }
    }
    MenuSetStatus();
    if (!(g_menu.dirty & MENU_NEW)) {                        /* follow the player; keys also stop on text, so go on from there */
        int at = MenuAt();
        if (at >= 0 && g_menu.page != PAGE_GAME && at < g_menu.rows && g_menu.action[at] == DO_NOTHING) {
            at = MenuButton(at, at < g_menu.selected ? -1 : 1);
            MenuPoint(at);
        }
        if (at >= 0) g_menu.selected = at;
    }
    if (!g_menu.dirty && MenuHasPlace()) return;
    int again = g_menu.dirty;
    g_menu.dirty = 0;
    if (!MenuShowGame() || (g_menu.page != PAGE_GAME && !MenuShowCoop())) {
        g_menu.dirty = again;
        failedAt = GetTickCount();
        if (++failed != 1 && failed != 10) return;           /* it keeps trying; the game's own menu works all the while */
        Line l;
        l.n = 0;
        put(&l, failed == 1 ? "[MENU] trying again, last call: " : "[MENU ERROR] cannot fill the menu, last call: "); put(&l, g_menuFailed);
        log_line(&l);
    } else {
        if (failed) log_write("[MENU] filled after all");
        failed = 0;
    }
}

// Called for every script event. The controller's own tick is a moment when neither the movie nor
// its scripts are half-way through something.
static void MenuOnEvent(const void* obj, const void* fn)
{
    static DWORD last = 0;
    BYTE* controller = *(BYTE**)(g_moduleBase + LOCAL_CONTROLLER_RVA);
    if (!obj || obj != controller || fn != MenuFind(controller, "PlayerTick") || GetTickCount() - last < 30) return;
    last = GetTickCount();
    MenuTick();
}

// ================= Test `menu` (at the main menu) =========================================
// Presses real keys: posted to the game's own window, so they take the player's whole way
// through the engine, the movie and the script, without touching the owner's keyboard.
static void MenuTestKey(int vk)
{
    HANDLE window = GetActiveWindow();
    Line l;
    l.n = 0;
    put(&l, "[TEST] key "); put_int(&l, vk); put(&l, window ? "" : " (no window)");
    put(&l, " page="); put_int(&l, g_menu.page); put(&l, " selected="); put_int(&l, g_menu.selected); put(&l, " place="); put_int(&l, g_menu.place);
    log_line(&l);
    PostMessageA(window, WM_KEYDOWN, vk, 1);
    PostMessageA(window, WM_KEYUP, vk, (long long)0xC0000001);
}

static void MenuCheck(const char* what, int ok)
{
    Line l;
    l.n = 0;
    put(&l, ok ? "[TEST] menu ok: " : "[TEST ERROR] menu: "); put(&l, what);
    log_line(&l);
}

// One letter per step. c = down to CO-OP, d = down, e = Enter, b = back, S = screenshot, * = BackSpace, 7 and k = typed,
// @ and a letter of kGoTo = down to that button, the other capitals are checks.
static const char kGoTo[] = "-HJBAPCVSTN";                   /* in the order of DO_NOTHING...; N = New Game */

static int MenuPlay(BYTE* hero, const char* steps)           /* one step a call; 1 = all done, ready for other steps */
{
    static DWORD at = 0, pressed = 0;
    static int step = 0, down = 0, n = 0;
    static char was[COOP_PASSWORD_MAX + 1];
    DWORD now = GetTickCount();
    char role[8];
    if (!g_menu.view || !MenuHasPlace()) {                   /* a new profile starts with the brightness screen on top */
        if (now - pressed > 1500) {
            if (pressed) MenuTestKey(n++ & 1 ? VK_RETURN : VK_DOWN);
            pressed = now;
        }
        at = now;
        down = 0;
        return 0;
    }
    if (now - at < (step ? 400u : 3000u)) return 0;
    at = now;
    if (!GetEnvironmentVariableA("COOP_ROLE", role, sizeof(role))) role[0] = '\0';
    int started = g_game.relay.started;
    switch (steps[step]) {
    case 'S': if (hero) TakeScreenshot(hero); break;
    case 'c':
        if (!down) { down = 1; g_menu.selected = 0; g_menu.dirty = MENU_NEW; return 0; }   /* from the top, wherever the mouse or another screen left it */
        if (down <= g_menu.place) { down++; MenuTestKey(VK_DOWN); return 0; }
        down = 0;
        break;
    case '@': {
        int want = 0;
        const int* start = (const int*)MenuField(g_menu.view, "StartButtonIndex");
        while (kGoTo[want] && kGoTo[want] != steps[step + 1]) want++;
        if (steps[step + 1] == 'N' && start) want = DO_GAME + *start;
        if (g_menu.action[g_menu.selected] != want && down++ < MENU_ROWS) { MenuTestKey(VK_DOWN); return 0; }
        if (g_menu.action[g_menu.selected] != want) MenuCheck("found the button", 0);
        down = 0; step++;
        break;
    }
    case 'L': {                                              /* only after pressing Down at the end of the list */
        int last = g_menu.rows - 1;
        while (last > 0 && g_menu.action[last] == DO_NOTHING) last--;
        MenuCheck("the highlight stays on the last button, not on the text below", g_menu.rows - 1 > last && MenuAt() == last);
        break;
    }
    case 'd': MenuTestKey(VK_DOWN); break;
    case 'e': MenuTestKey(VK_RETURN); break;
    case 'b': MenuTestKey(VK_ESCAPE); break;
    case '*': MenuTestKey(VK_BACK); break;
    case '7': MenuTestKey('7'); break;
    case 'k': MenuTestKey('K'); break;
    case 'P': MenuCheck("CO-OP page is open", g_menu.page == PAGE_COOP); break;
    case 'Q': MenuCheck("host page with an address and a password", g_menu.page == PAGE_HOST && g_menu.ownCount && str_len(g_menu.hostPassword) >= 8); break;
    case 'I': MenuCheck("invite copied", str_len(g_menuTestClipboard) > 15); break;
    case 'F':                                                /* a status change must keep this highlight */
        MenuCheck("the highlight is where the keys moved it", MenuAt() == g_menu.selected && g_menu.action[g_menu.selected] == DO_STOP);
        g_menu.status[0] = '?';                              /* makes the next tick see a change */
        break;
    case 'H': MenuCheck("hosting", started && g_game.relay.is_host && g_game.relay.has_password && StrEq(role, "host") && g_menu.page == PAGE_COOP); break;
    case 'M': MenuCheck("back at the main menu", g_menu.page == PAGE_GAME && MenuHasPlace()); break;
    case 'O': MenuCheck("co-op stopped", !started && !role[0] && g_menu.page == PAGE_COOP); break;
    case 'V': MenuCheck("invite pasted", g_menu.page == PAGE_JOIN && StrEq(g_menu.address, "127.0.0.1") && StrEq(g_menu.password, g_menu.hostPassword)); memcpy(was, g_menu.password, sizeof(was)); break;
    case 'W': { size_t len = str_len(was); MenuCheck("password typed", len && str_len(g_menu.password) == len + 1 && g_menu.password[len - 1] == '7' && g_menu.password[len] == 'k' && !g_menu.editing); break; }
    case 'J': MenuCheck("joining", started && !g_game.relay.is_host && StrEq(role, "client") && (StrEq(g_menu.status, "looking for the host...") || StrEq(g_menu.status, "connected, waiting for the host"))); break;
    }
    if (steps[++step]) return 0;
    step = 0;
    return 1;
}

static void MenuTest(BYTE* hero)
{
    static int done = 0;
    if (done || !MenuPlay(hero, "S" "ce" "PS" "e" "QS" "@Se" "HS" "@Ce" "IS" "@BddLS" "b" "MS" "ce" "@TFFe" "OS"   /* host, back to the menu, stop */
                                "@Je" "@Ve" "VS" "@Pe*7ke" "WS" "@Se" "JS" "@Te" "O" "b" "MS")) return;    /* join: paste, change the password */
    done = 1;
    log_write("[TEST] menu done");
}

// ================= Test `menupair` (-Pair, no -Map) =======================================
// Nobody has a role at the start; COOP_TEST_SIDE says who hosts first. The host starts a new game after
// hosting, the client only joins and must arrive there by itself. Then both quit to the menu, stop, and do
// the same with the roles swapped.
static void MenuPairTest(BYTE* hero)
{
    static int step = 0, round = 0, host = -1, cp = -1;
    static DWORD at = 0;
    DWORD now = GetTickCount();
    char side[8];
    if (host < 0) host = GetEnvironmentVariableA("COOP_TEST_SIDE", side, sizeof(side)) && StrEq(side, "host");
    if (!at) at = now;
    if (step < 0) return;
    if (now - at > 60000) { MenuCheck("the next step came in time", 0); step = -1; return; }
    BYTE* pc = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
    BYTE* game = WldGame();
    const WldName* cps = WldCheckpoints();
    if (!Readable(pc, 8)) return;
    int menu = WldAtMainMenu(), here = game && cps ? WldCheckpointHere(game, cps) : -1, other = host ? 1 : COOP_HOST_SLOT;
    int coopSaves = ((const WORD*)(g_moduleBase + 0x019C0ABC))[4] == 'C';   /* L"SaveCoop\\" */
    CoopPlayerState s;
    int together = !menu && g_wld.resumed && coop_interp_sample(&g_game.interp, other, now, &s) && s.level == LevelId() &&
                   ActorListed(World(), (BYTE*)g_game.puppets[other]);
    switch (step) {
    case 0:                                                  /* the second time co-op is still on, and its page has a Stop */
        if (!menu) { at = now; return; }
        if (round && !host && !MenuPlay(hero, "ce" "@Te" "O" "@Je" "@Se" "J" "S")) return;            /* was the host */
        if (round && host && !g_game.left[COOP_HOST_SLOT] && g_game.relay.slot >= 0) return;          /* its address is still in use */
        if (round && host && !MenuPlay(hero, "ce" "@Te" "O" "e" "@Se" "H" "b" "M")) return;            /* was the client */
        if (!round && !MenuPlay(hero, host ? "ce" "e" "Q" "@Se" "H" "b" "M" : "ce" "@Je" "@Se" "J" "S")) return;
        if (host) {
            WORD wide[24];
            /* the second time where the first session ended: what was agreed there must not come along */
            FStr first = Wide(round ? "CP_Crash2_PostSlide" : "CP_Crash_ToLynn", wide, 24);
            log_write("[TEST] starting a new game");
            VTBL_CALL(fn_StartAtCheckpoint, pc, START_AT_VTBL)(pc, &first, 1);
        }
        break;
    case 1:
        if (!together || (host && now - at < 14000)) return;   /* time for the client to load */
        MenuCheck(host ? "a client who joined from its menu is here" : "taken to the host's level without starting a game", g_wld.checkpoint == here);
        MenuCheck(host ? "the host saves in SaveData" : "the client saves in SaveCoop", coopSaves == !host);
        MenuCheck("the story flag of an earlier session is not on", !(WldFlags()[WT_FLAG_A].bits & WLD_FLAG_ACTIVE) && !g_wld.flagOn[WT_FLAG_A]);
        cp = here;
        if (host && !round) {
            WldName flag = WldFlags()[WT_FLAG_A].name;
            ((fn_WldSetFlag)(g_moduleBase + WLD_FLAG_ON_RVA))(&flag);
        }
        if (host) (*(fn_WldCpReached*)(*(BYTE**)game + WLD_CP_REACHED_VTBL))(game, cps[cp + 1]);   /* both save */
        break;
    case 2:
        if (!together || here != cp + 1 || g_wld.flagOn[WT_FLAG_A] == round) return;
        MenuCheck("both at the next checkpoint, with the story flag of this session", 1);
        break;
    default:
        if (now - at < 5000) return;
        if (round) { log_write("[TEST] menupair passed"); step = -1; return; }
        WldQuitToMenu(hero);
        round = 1; host = !host; step = 0; at = now;
        return;
    }
    step++;
    at = now;
}

// ================= Test `menustart` (-Pair, no -Map; also with more guests) ===============
// The whole way a player goes, by keys only: the host hosts, opens New Game on the CO-OP page, goes back, opens it
// again and starts; the guests join from their menu. Passed once everybody stands in the host's level.
static void MenuStartTest(BYTE* hero)
{
    static int step = 0, host = -1, guests = 1;
    static DWORD at = 0, started = 0;
    DWORD now = GetTickCount();
    char text[8];
    if (host < 0) {
        host = GetEnvironmentVariableA("COOP_TEST_SIDE", text, sizeof(text)) && StrEq(text, "host");
        if (GetEnvironmentVariableA("COOP_TEST_PLAYERS", text, sizeof(text)) == 1) guests = text[0] - '1';
        started = now;
    }
    if (step < 0) return;
    if (now - started > 110000) { MenuCheck("everybody is in the host's level in time", 0); step = -1; return; }
    int menu = WldAtMainMenu();
    switch (step) {
    case 0:
        if (!MenuPlay(hero, host ? "ce" "e" "@Se" "HS" "@Ne" : "ce" "@Je" "@Se" "J")) return;
        step = host ? 1 : 3;
        break;
    case 1:                                                  /* the difficulty screen is open: close it */
        if (now - at < 2500) return;
        MenuCheck("New Game opens the game's own screen", !g_menu.view && menu);
        TakeScreenshot(hero);
        MenuTestKey(VK_ESCAPE);
        step = 2;
        break;
    case 2:
        if (now - at < 1500 || !MenuPlay(hero, "HS" "@Ne")) return;
        step = 3;
        break;
    case 3: {
        int here = 0;
        if (host && menu && now - at > 2000) {   /* difficulty, save slot, "overwrite?" with No chosen */
            TakeScreenshot(hero); MenuTestKey(VK_LEFT); MenuTestKey(VK_RETURN); break;
        }
        for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
            CoopPlayerState s;
            here += g_game.puppets[i] && ActorListed(World(), (BYTE*)g_game.puppets[i]) && coop_interp_sample(&g_game.interp, i, now, &s) && s.level == LevelId();
        }
        if (menu || !g_wld.resumed || here < guests) return;
        MenuCheck("everybody is in the host's level", 1);
        TakeScreenshot(hero);
        step = 4;
        break;
    }
    default:
        if (now - at < 8000) return;
        log_write("[TEST] menustart passed");
        step = -1;
        return;
    }
    at = now;
}
