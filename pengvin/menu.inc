// Heavy Weight's own menu in the game, drawn on PengVIn's overlay (part of host.inc, namespace hwpv).
//
// Kerosene's menu, as the addon fills it (the rows of host.inc), page by page: the same pages, links and rows as on
// Windows, while the game goes on behind it, so the body is seen as it changes. It opens with a hotkey (=, or RB +
// d-pad right; PengVIn's Hotkeys tab changes them). On top: who is shaped and at what stage, always in view.
//
// Threads: keys and the pad come on PengVIn's input thread and are only queued here; the script thread's tick takes
// them, calls the addon's handlers (as Kerosene does, on the game's script fiber) and lays out what is shown; the
// overlay (PengVIn's HUD thread) draws that copy.

std::atomic<bool> g_open{false};
pengvin_action_id_t g_openAction = 0;
std::atomic<uint8_t> g_openKey{PENGVIN_VK_OEM_PLUS};  // the hotkey's key as PengVIn has it bound now (0: none)
std::atomic<uint32_t> g_openPad{PENGVIN_PAD_RIGHT_SHOULDER | PENGVIN_PAD_DPAD_RIGHT};  // its pad buttons
std::atomic<uint8_t> g_openMods{0};                    // and its modifiers (PENGVIN_MOD_*)

enum Cmd : uint8_t { C_TOGGLE, C_UP, C_DOWN, C_LEFT, C_RIGHT, C_BIG_LEFT, C_BIG_RIGHT, C_ENTER, C_BACK, C_PAGE_UP, C_PAGE_DOWN };
struct Queued { Cmd cmd; bool pad; };
std::mutex g_cmdLock;
std::vector<Queued> g_cmds;

void pushCmd(Cmd c, bool pad) {
    std::lock_guard<std::mutex> l(g_cmdLock);
    if (g_cmds.size() < 64) g_cmds.push_back({c, pad});
}

// ---- what is shown (laid out on the script thread, drawn on the HUD thread) ----
struct RowView {
    std::string label, value;
    Kind kind = K_INFO;
    bool on = false;          // a toggle that is on
    bool adjustable = false;  // left and right change it
    float frac = -1;          // a number's place between its lowest and highest (0..1), -1: none
};
struct View {
    bool open = false;
    std::string page;                                         // where we are: "Body Shapes > Belly"
    std::vector<std::pair<std::string, std::string>> status;  // always on top
    std::vector<RowView> rows;                                // the window of rows in view
    int sel = -1;                                             // in rows
    int first = 0, total = 0;                                 // the window's first row of all of them, and their number
    std::string desc, hint;
    // the header of the Heavy Weight style: who, the stage shown (Preview and the body at Max as well), the weight
    std::string who, stageName, other;
    int stage = -1, place = 0, lb = 0;  // place: where the stage is from Min (0) to Max (kAllStages - 1)
    std::vector<std::pair<std::string, std::string>> keys;  // key, what it does
};
std::mutex g_viewLock;
View g_view;

std::atomic<int> g_rowsShown{13};  // rows in view at once (the menu style's)

struct Level { KeroMenu menu; int sel; int first; };
std::vector<Level> g_stack;  // the pages opened, the last in view (script thread)
bool g_padHints = false;     // the last move came from a pad
std::string g_closeKey;      // how the menu is closed, as PengVIn tells the hotkey

KeroMenu menuNamed(const char* t) {
    for (size_t i = 0; i < g_menus.size(); ++i)
        if (g_menus[i] == t) return KeroMenu(i + 1);
    return 0;
}
// The addon's texts name its own pages and rows: here by the names they have in this menu.
std::string plain(std::string t) {
    static const std::pair<const char*, const char*> kSame[] = {
        {"Tools > Preview", "Change Level > Try"}, {"Try Fat", "Try a Fat Level"}, {"Try Muscles and Muscle Level", "Try a Muscle Level"},
        {"Edit Max Fat", "Heaviest Body"}, {"Edit Min Fat", "Thinnest Body"}, {"Edit Max Muscles", "Biggest Muscles"}, {"Edit Stuffed Belly", "Full Belly"},
        {"Unlock Weight Gain After Making Gainz", "Weight Changes After Making Gainz"}, {"Preview Fat", "Try a Fat Level"}, {"Preview Muscles", "Try a Muscle Level"},
        {"Clothes Fit on", "Clothes and Arms Fit on"}, {"Tools > ", "Details and Testing > "}};
    for (const auto& s : kSame)
        for (size_t at = 0; (at = t.find(s.first, at)) != std::string::npos; at += strlen(s.second)) t.replace(at, strlen(s.first), s.second);
    return t;
}
std::string pageName(KeroMenu m) {
    const std::string t = title(m);
    static const std::pair<const char*, const char*> kNames[] = {
        {"Heavy Weight Max Fat", "Heaviest Body"}, {"Heavy Weight Min Fat", "Thinnest Body"}, {"Heavy Weight Max Muscles", "Biggest Muscles"},
        {"Heavy Weight Stuffed Belly", "Full Belly"}, {"Heavy Weight Clothes", "Clothes"}, {"Load Preset", "Ready-Made Bodies"}};
    for (const auto& n : kNames)
        if (t == n.first) return n.second;
    if (const size_t at = t.find(": "); at != std::string::npos) return t.substr(at + 2);  // ("Fat: Chest, Belly and Waist")
    return t;
}
// The rows of the root page that the status on top shows instead.
bool onTop(const Item& it) {
    return it.kind == K_INFO && prefix(it.menu).empty() && (it.label == "Character" || it.label == "Fat" || it.label == "Other Character");
}
bool selectable(const Item& it) {
    return it.kind == K_TOGGLE || it.kind == K_INT || it.kind == K_FLOAT || it.kind == K_LIST || it.kind == K_ACTION || it.kind == K_LINK;
}
std::vector<KeroItem> rowsOf(KeroMenu m) {
    std::vector<KeroItem> out;
    if (m < 1 || m > g_order.size()) return out;
    for (KeroItem h : g_order[m - 1])
        if (const Item* it = item(h); it && it->visible && it->bound && !onTop(*it) && (!it->needs || item(it->needs)->value != 0)) out.push_back(h);
    return out;
}
std::string infoText(const Item& it) {
    char b[256] = "";
    if (it.fn) guarded([&] { reinterpret_cast<KeroTextFn>(it.fn)(it.user, b, sizeof b); });
    return b;
}
// The addon's format for a value ("%d%%", "-%.0f%%", "%.2f cm"): its one conversion decides int or double.
std::string fmtValue(const Item& it) {
    char b[96];
    const std::string f = it.value == 0 && !it.fmt.empty() && (it.fmt[0] == '-' || it.fmt[0] == '+') ? it.fmt.substr(1) : it.fmt;  // (no "-0%")
    char conv = 0;
    for (size_t i = 0; i < f.size(); ++i) {
        if (f[i] != '%') continue;
        if (i + 1 < f.size() && f[i + 1] == '%') { ++i; continue; }
        size_t j = i + 1;
        while (j < f.size() && strchr("-+ #0123456789.", f[j])) ++j;
        if (j < f.size()) conv = f[j];
        break;
    }
    if (conv == 'd' || conv == 'i') snprintf(b, sizeof b, f.c_str(), int(std::lround(it.value)));
    else if (conv == 'f' || conv == 'g' || conv == 'e') snprintf(b, sizeof b, f.c_str(), it.value);
    else if (it.kind == K_INT) snprintf(b, sizeof b, "%d", int(std::lround(it.value)));
    else snprintf(b, sizeof b, "%.2f", it.value);
    return b;
}
std::string valueText(const Item& it) {
    switch (it.kind) {
    case K_TOGGLE: return it.value != 0 ? "On" : "Off";
    case K_INT:
    case K_FLOAT: return fmtValue(it);
    case K_LIST: {
        const long i = std::lround(it.value);
        return i >= 0 && size_t(i) < it.options.size() ? it.options[size_t(i)] : std::string();
    }
    case K_LINK: return ">";
    case K_INFO: return infoText(it);
    default: return "";
    }
}

// ---- a change made in the menu: into the row, PengVIn's setting of it, and the addon's handler ----
void choose(KeroItem h, double v) {
    Item* it = item(h);
    if (!it || !it->bound) return;
    it->value = v;
    toConfig(*it, v);
    if (!it->fn) return;
    guarded([&] {
        switch (it->kind) {
        case K_TOGGLE: reinterpret_cast<KeroToggleFn>(it->fn)(it->user, v != 0 ? 1 : 0); break;
        case K_INT:
        case K_LIST: reinterpret_cast<KeroIntFn>(it->fn)(it->user, int32_t(std::lround(v))); break;
        case K_FLOAT: reinterpret_cast<KeroFloatFn>(it->fn)(it->user, float(v)); break;
        default: break;
        }
    });
}
void adjust(KeroItem h, int dir, bool big) {
    Item* it = item(h);
    if (!it) return;
    switch (it->kind) {
    case K_TOGGLE: choose(h, it->value != 0 ? 0 : 1); break;
    case K_LIST: {
        const int n = int(it->options.size());
        if (n > 0) choose(h, double(((int(std::lround(it->value)) + dir) % n + n) % n));
        break;
    }
    case K_INT:
    case K_FLOAT: {
        const double step = it->step * (big ? 10 : 1);
        double v = it->value + dir * step;
        if (it->kind == K_INT) v = std::round(v);
        else v = std::round(v / it->step) * it->step;  // (no drift from adding steps)
        v = std::min(it->hi, std::max(it->lo, v));
        if (std::fabs(v - it->value) > 1e-9) choose(h, v);
        break;
    }
    default: break;
    }
}
void openMenu() {
    const KeroMenu root = menuNamed("Heavy Weight");
    if (!root) return;
    g_stack.assign(1, Level{root, 0, 0});
    g_open = true;
    if (g_host->size >= offsetof(pengvin_host_api_t, gpu_ext) && g_host->actions_ext.format_binding && g_openAction) {
        char b[64];
        const size_t n = g_host->actions_ext.format_binding(g_host->actions_ext.ctx, g_openAction, reinterpret_cast<uint8_t*>(b), sizeof b);
        g_closeKey.assign(b, std::min(n, sizeof b));
    }
}
void closeMenu() {
    g_open = false;
    g_stack.clear();
}
// The next row that can be chosen from i, going by dir (round the page), or -1.
int nextSelectable(const std::vector<KeroItem>& rows, int i, int dir) {
    const int n = int(rows.size());
    for (int k = 1; k <= n; ++k) {
        const int j = ((i + dir * k) % n + n) % n;
        if (selectable(*item(rows[size_t(j)]))) return j;
    }
    return -1;
}
void apply(Cmd c) {
    if (c == C_TOGGLE) return g_open ? closeMenu() : openMenu();
    if (!g_open || g_stack.empty()) return;
    Level& at = g_stack.back();
    const std::vector<KeroItem> rows = rowsOf(at.menu);
    // (a page just opened, or one whose rows changed: the first row that can be chosen, as the layout would have it)
    if (!rows.empty() && (at.sel < 0 || at.sel >= int(rows.size()) || !selectable(*item(rows[size_t(at.sel)])))) at.sel = std::max(0, nextSelectable(rows, -1, 1));
    const KeroItem h = at.sel >= 0 && at.sel < int(rows.size()) ? rows[size_t(at.sel)] : 0;
    Item* it = item(h);
    switch (c) {
    case C_UP:
    case C_DOWN:
        if (!rows.empty()) at.sel = std::max(0, nextSelectable(rows, at.sel, c == C_UP ? -1 : 1));
        break;
    case C_PAGE_UP:
    case C_PAGE_DOWN: {
        if (rows.empty()) break;
        const int to = std::min(int(rows.size()) - 1, std::max(0, at.sel + (c == C_PAGE_UP ? -g_rowsShown.load() : g_rowsShown.load())));
        at.sel = selectable(*item(rows[size_t(to)])) ? to : std::max(0, nextSelectable(rows, to, c == C_PAGE_UP ? 1 : -1));
        break;
    }
    case C_LEFT:
    case C_RIGHT:
    case C_BIG_LEFT:
    case C_BIG_RIGHT:
        if (it) adjust(h, c == C_LEFT || c == C_BIG_LEFT ? -1 : 1, c == C_BIG_LEFT || c == C_BIG_RIGHT);
        break;
    case C_ENTER:
        if (!it) break;
        if (it->kind == K_LINK && it->target) {
            g_stack.push_back(Level{it->target, -1, 0});
        } else if (it->kind == K_ACTION) {
            if (!it->fn) toast("Heavy Weight: \"" + it->label + "\" isn't there for the character you play now");
            else guarded([&] { reinterpret_cast<KeroActionFn>(it->fn)(it->user); });
        } else if (it->kind == K_TOGGLE || it->kind == K_LIST) {
            adjust(h, 1, false);
        }
        break;
    case C_BACK:
        g_stack.pop_back();
        if (g_stack.empty()) closeMenu();
        break;
    default: break;
    }
}

// Each tick: the moves queued, then (after the addon's own tick) what is shown.
void menuInput() {
    static uint32_t beat = 0;
    if (beat++ % 60 == 0 && g_openAction && g_host->size >= offsetof(pengvin_host_api_t, gpu_ext) && g_host->actions_ext.get_binding) {
        pengvin_key_chord_t k{};
        pengvin_pad_chord_t pad{};
        if (g_host->actions_ext.get_binding(g_host->actions_ext.ctx, g_openAction, &k, &pad)) g_openKey = k.vk, g_openMods = k.modifiers, g_openPad = pad.buttons;
    }
    std::vector<Queued> cmds;
    {
        std::lock_guard<std::mutex> l(g_cmdLock);
        cmds.swap(g_cmds);
    }
    for (const Queued& q : cmds) {
        if (q.cmd != C_TOGGLE) g_padHints = q.pad;
        apply(q.cmd);
    }
}
void menuLayout() {
    View v;
    if (g_open && !g_stack.empty()) {
        v.open = true;
        for (size_t i = 0; i < g_stack.size(); ++i) v.page += (i ? " > " : "") + pageName(g_stack[i].menu);
        if (const KeroMenu root = menuNamed("Heavy Weight"))
            for (KeroItem h : g_order[root - 1])
                if (const Item* it = item(h); it && onTop(*it)) v.status.emplace_back(it->label, infoText(*it));
        Level& at = g_stack.back();
        const std::vector<KeroItem> rows = rowsOf(at.menu);
        const int n = int(rows.size());
        if (at.sel < 0 || at.sel >= n || !selectable(*item(rows[size_t(at.sel)]))) at.sel = n ? std::max(0, nextSelectable(rows, std::max(-1, std::min(at.sel, n - 1)), 1)) : 0;
        if (at.sel < at.first) at.first = at.sel;
        if (n && nextSelectable(rows, -1, 1) == at.sel) at.first = 0;  // (the rows above the first that can be chosen come back too)
        const int kShown = g_rowsShown.load(std::memory_order_relaxed);
        if (at.sel >= at.first + kShown) at.first = at.sel - kShown + 1;
        at.first = std::max(0, std::min(at.first, n - kShown));
        v.first = at.first, v.total = n;
        for (int i = 0; i < n; ++i) {
            const Item& it = *item(rows[size_t(i)]);
            const bool inView = i >= at.first && i < at.first + kShown;
            if (!inView) {
                if (it.kind == K_INFO) infoText(it);  // (as Kerosene asks the rows of the page in view: "Body Shown" keeps the body at Max)
                continue;
            }
            RowView r;
            r.label = it.show.empty() ? it.label : it.show, r.kind = it.kind, r.value = valueText(it), r.on = it.kind == K_TOGGLE && it.value != 0;
            // ("---- Chest ----": a part's heading on the editors' pages, a text row to Kerosene; a section here)
            if (it.kind == K_INFO && it.label.size() > 10 && it.label.compare(0, 5, "---- ") == 0 && it.label.compare(it.label.size() - 5, 5, " ----") == 0)
                r.kind = K_HEADER, r.label = it.label.substr(5, it.label.size() - 10), r.value.clear();
            r.adjustable = it.kind == K_INT || it.kind == K_FLOAT || it.kind == K_LIST || it.kind == K_TOGGLE;
            if ((it.kind == K_INT || it.kind == K_FLOAT) && it.hi > it.lo) r.frac = float(std::min(1.0, std::max(0.0, (it.value - it.lo) / (it.hi - it.lo))));
            if (i == at.sel && selectable(it)) v.sel = int(v.rows.size()), v.desc = plain(it.desc);
            v.rows.push_back(std::move(r));
        }
        const std::string close = g_closeKey.empty() ? std::string() : "   " + g_closeKey + ": close";
        v.hint = g_padHints ? "D-pad: choose and change   LB + Left/Right: bigger steps   A: select   B: back" + close
                            : "Arrows: choose and change   Shift: bigger steps   Enter: select   Backspace: back" + close;
        // the keys that do something on this row
        const Item* cur = at.sel >= 0 && at.sel < n ? item(rows[size_t(at.sel)]) : nullptr;
        const Kind ck = cur ? cur->kind : K_INFO;
        v.keys = {{g_padHints ? "D-pad" : "Arrows", ck == K_INT || ck == K_FLOAT || ck == K_LIST ? "Move, change" : "Move"}};
        if (ck == K_INT || ck == K_FLOAT) v.keys.emplace_back(g_padHints ? "LB" : "Shift", "Faster");
        else if (cur && selectable(*cur)) v.keys.emplace_back(g_padHints ? "A" : "Enter", ck == K_LINK ? "Open" : ck == K_TOGGLE ? "Switch" : ck == K_LIST ? "Next" : "Do it");
        if (g_stack.size() > 1) v.keys.emplace_back(g_padHints ? "B" : "Bksp", "Back");
        if (!g_closeKey.empty()) v.keys.emplace_back(g_closeKey, "Close");
        // who and the stage, as numbers for the header
        const int me = g_pedWho;
        if (me >= 0) {
            v.who = whoName(me);
            v.stage = shownStage(me);
            if (v.stage >= 0) {
                v.stageName = kStageName[v.stage];
                const int game = g_gameLb[me].load(std::memory_order_relaxed);
                // (not seen yet: the story script's own pounds at the game's High, Lucia 134, Jason about 220)
                // At the game's own levels the weight is the game's, by body type: not shown until the pause menu told it.
                v.lb = game <= 0 && !overMax(v.stage) ? 0 : int(std::lround(stageWeight(me, v.stage, float(game > 0 ? game : me == LUCIA ? 134 : 220))));
                v.place = stagePlace(v.stage);
            }
            const int o = 1 - me, os = stageOf(o);
            v.other = std::string(whoName(o)) + ": " + (os < 0 ? "level not known" : kStageName[os]) + (g_others.empty() ? "" : " (here)");
        }
#ifdef HW_MENU_PREVIEW
        else v.who = "Lucia", v.stage = 6, v.place = stagePlace(6), v.stageName = kStageName[6], v.lb = 247, v.other = "Jason: High 3";  // (the offline preview only)
#endif
    }
    std::lock_guard<std::mutex> l(g_viewLock);
    g_view = std::move(v);
}

// ---- input (PengVIn's input thread): only queued ----
std::string keyName(uint8_t vk) {
    if (vk >= PENGVIN_VK_F1 && vk <= PENGVIN_VK_F12) return "F" + std::to_string(vk - PENGVIN_VK_F1 + 1);
    if (vk == PENGVIN_VK_OEM_PLUS) return "=";
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, char(vk));
    char b[8];
    snprintf(b, sizeof b, "0x%02X", vk);
    return b;
}
bool onKey(uintptr_t, uint8_t vk, bool down, uint16_t repeats, uint8_t mods) {
    if (g_down) return false;
    if (vk >= PENGVIN_VK_F1 && vk <= PENGVIN_VK_F12 && down && repeats == 0) {  // which function keys reach the mod at all: once each, in the log
        static std::atomic<uint32_t> seen{0};
        const uint32_t bit = 1u << (vk - PENGVIN_VK_F1);
        if (!(seen.fetch_or(bit) & bit)) {
            char b[120];
            snprintf(b, sizeof b, "keys: F%d reached the mod (the menu's key is %s)", vk - PENGVIN_VK_F1 + 1, keyName(g_openKey.load(std::memory_order_relaxed)).c_str());
            hostLog(PENGVIN_LOG_INFO, b);
        }
    }
    // The menu's key arrives here only when PengVIn's hotkey did not take it (it takes it before any mod): then this opens
    // and closes the menu instead. With the hotkey's own modifiers only: bound to Ctrl+M, a plain M is the game's.
    const uint8_t kMods = PENGVIN_MOD_CTRL | PENGVIN_MOD_SHIFT | PENGVIN_MOD_ALT;
    if (vk == g_openKey.load(std::memory_order_relaxed) && vk != 0 && (mods & kMods) == (g_openMods.load(std::memory_order_relaxed) & kMods)) {
        static std::atomic<bool> told{false};
        if (down && !told.exchange(true)) hostLog(PENGVIN_LOG_INFO, ("keys: the menu's key " + keyName(vk) + " reached the mod without PengVIn's hotkey taking it: the mod opens the menu itself").c_str());
        if (down && repeats == 0) pushCmd(C_TOGGLE, false);
        return true;
    }
    if (!g_open.load(std::memory_order_relaxed) || !tickRuns()) return false;
    const bool big = (mods & PENGVIN_MOD_SHIFT) != 0;
    Cmd c;
    switch (vk) {
    case PENGVIN_VK_UP: c = C_UP; break;
    case PENGVIN_VK_DOWN: c = C_DOWN; break;
    case PENGVIN_VK_LEFT: c = big ? C_BIG_LEFT : C_LEFT; break;
    case PENGVIN_VK_RIGHT: c = big ? C_BIG_RIGHT : C_RIGHT; break;
    case PENGVIN_VK_PRIOR: c = C_PAGE_UP; break;
    case PENGVIN_VK_NEXT: c = C_PAGE_DOWN; break;
    case PENGVIN_VK_RETURN: c = C_ENTER; break;
    case PENGVIN_VK_BACK:
    case PENGVIN_VK_ESCAPE: c = C_BACK; break;
    default: return false;  // (the game keeps the rest: walk round and look while the menu is open)
    }
    if (down) pushCmd(c, false);  // (held keys come again as repeats)
    return true;
}
struct PadSeen { uint32_t held = 0, repeating = 0, swallow = 0; double repeatAt = 0; bool wasOpen = false; };
PadSeen g_padSeen[8];
double nowSeconds() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return double(t.tv_sec) + double(t.tv_nsec) * 1e-9;
}
uint32_t onPad(uintptr_t, uint32_t slot, bool connected, pengvin_pad_t* pad) {
    if (!pad || slot >= 8 || g_down) return 0;
    PadSeen& p = g_padSeen[slot];
    const uint32_t b = connected ? pad->buttons : 0;
    const uint32_t kOurs = PENGVIN_PAD_DPAD_UP | PENGVIN_PAD_DPAD_DOWN | PENGVIN_PAD_DPAD_LEFT | PENGVIN_PAD_DPAD_RIGHT | PENGVIN_PAD_A | PENGVIN_PAD_B | PENGVIN_PAD_LEFT_SHOULDER;
    if (!g_open.load(std::memory_order_relaxed) || !tickRuns()) {  // (what is held as it opens, the hotkey's chord too, is no move)
        // The button that closed the menu (B) is still down: kept from the game until it is let go, or it would act there.
        if (p.wasOpen) p.swallow = b & kOurs, p.wasOpen = false;
        p.swallow &= b;
        p.held = b, p.repeating = 0;
        return p.swallow;
    }
    p.wasOpen = true;
    uint32_t pressed = b & ~p.held;
    // The hotkey's own buttons close the menu (PengVIn sees them after this): no move of theirs in the same press.
    if (const uint32_t chord = g_openPad.load(std::memory_order_relaxed); chord && (b & chord) == chord) {
        pressed &= ~chord;
        if (p.repeating & chord) p.repeating = 0;
    }
    const bool big = (b & PENGVIN_PAD_LEFT_SHOULDER) != 0;
    const double now = nowSeconds();
    auto move = [&](uint32_t button) -> int {
        switch (button) {
        case PENGVIN_PAD_DPAD_UP: return C_UP;
        case PENGVIN_PAD_DPAD_DOWN: return C_DOWN;
        case PENGVIN_PAD_DPAD_LEFT: return big ? C_BIG_LEFT : C_LEFT;
        case PENGVIN_PAD_DPAD_RIGHT: return big ? C_BIG_RIGHT : C_RIGHT;
        case PENGVIN_PAD_A: return C_ENTER;
        case PENGVIN_PAD_B: return C_BACK;
        default: return -1;
        }
    };
    static const uint32_t kButtons[] = {PENGVIN_PAD_DPAD_UP, PENGVIN_PAD_DPAD_DOWN, PENGVIN_PAD_DPAD_LEFT, PENGVIN_PAD_DPAD_RIGHT, PENGVIN_PAD_A, PENGVIN_PAD_B};
    for (uint32_t button : kButtons)
        if (pressed & button) {
            pushCmd(Cmd(move(button)), true);
            if (button & (PENGVIN_PAD_DPAD_UP | PENGVIN_PAD_DPAD_DOWN | PENGVIN_PAD_DPAD_LEFT | PENGVIN_PAD_DPAD_RIGHT)) p.repeating = button, p.repeatAt = now + 0.4;
        }
    if (p.repeating && !(b & p.repeating)) p.repeating = 0;
    if (p.repeating && now >= p.repeatAt) {  // a d-pad direction held: again and again
        pushCmd(Cmd(move(p.repeating)), true);
        p.repeatAt = now + (p.repeating & (PENGVIN_PAD_DPAD_LEFT | PENGVIN_PAD_DPAD_RIGHT) ? 0.06 : 0.09);
    }
    p.held = b;
    // The game keeps the sticks, triggers and the other buttons; the menu's own buttons are kept from it.
    return kOurs;
}
void onOpenAction(uintptr_t, pengvin_action_id_t) { pushCmd(C_TOGGLE, false); }

// ---- drawing (PengVIn's HUD thread) ----
struct Paint {
    const pengvin_overlay_t* o;
    float s;      // pixels for one of 1080p's
    float unit;   // text scale for text 1 pixel high (at 1080p)
    void rect(float x, float y, float w, float h, const float c[4], float r = 0) const { o->rect(o->ctx, x, y, w, h, c[0], c[1], c[2], c[3], r * s); }
    float scaleFor(float px) const { return px * s * unit; }
    float width(const std::string& t, float px) const {
        float w = 0, h = 0;
        o->measure(o->ctx, view(t), scaleFor(px), &w, &h);
        return w;
    }
    void text(float x, float y, float h, const std::string& t, float px, const float c[4], int align = 0) const {
        float w = 0, th = 0;
        o->measure(o->ctx, view(std::string("Hg")), scaleFor(px), &w, &th);
        o->text(o->ctx, x, y + (h - th) * 0.5f, view(t), scaleFor(px), c[0], c[1], c[2], c[3], align);
    }
    // t cut to fit w, with "..." when cut
    std::string fit(const std::string& t, float px, float w) const {
        if (width(t, px) <= w) return t;
        std::string c = t;
        while (!c.empty() && width(c + "...", px) > w) {
            c.pop_back();
            while (!c.empty() && (uint8_t(c.back()) & 0xC0) == 0x80) c.pop_back();  // (whole UTF-8 characters)
        }
        return c + "...";
    }
    std::vector<std::string> wrap(const std::string& t, float px, float w, size_t most) const {
        std::vector<std::string> lines;
        std::string line, word;
        std::istringstream in(t);
        while (in >> word) {
            const std::string tried = line.empty() ? word : line + " " + word;
            if (line.empty() || width(tried, px) <= w) line = tried;
            else lines.push_back(line), line = word;
        }
        if (!line.empty()) lines.push_back(line);
        if (lines.size() > most) lines.resize(most), lines.back() = fit(lines.back() + " ...", px, w);
        return lines;
    }
};
// ---- the looks: Options > Menu Style and Menu Side (kept between sessions) ----
struct Theme {
    const char* name;
    float w, rowH, headH, statusLine, pageH;  // sizes at 1080p
    float title, label, small, hint;          // text heights
    int shown;                                // rows in view at once
    bool glass;                               // one see-through backdrop instead of filled bands
    bool selFill;                             // the chosen row filled with the accent (its text dark)
    float radius;
    float accent[4], head[4], body[4], backdrop[4], sel[4], selText[4], caps[4], on[4], titleText[4];
};
const Theme kThemes[] = {
    {"PengVIn", 440, 30, 0, 0, 0, 20, 15, 14, 12, 13, false, false, 12,  // (drawPengvin has PengVIn's own palette)
     {0.863f, 0.102f, 0.263f, 1}, {0.051f, 0.047f, 0.055f, 0.94f}, {0.051f, 0.047f, 0.055f, 0.94f}, {0, 0, 0, 0}, {0.165f, 0.114f, 0.133f, 1},
     {0.96f, 0.95f, 0.95f, 1}, {1.0f, 0.435f, 0.541f, 1}, {0.863f, 0.102f, 0.263f, 1}, {0.96f, 0.95f, 0.95f, 1}},
    {"Heavy Weight", 500, 38, 0, 0, 30, 22, 16, 15, 13, 11, false, false, 8,
     {0.22f, 0.78f, 0.46f, 1}, {0.07f, 0.08f, 0.09f, 0.92f}, {0.05f, 0.06f, 0.07f, 0.88f}, {0, 0, 0, 0}, {0.22f, 0.78f, 0.46f, 0.20f},
     {0.97f, 0.98f, 0.97f, 1}, {0.55f, 0.88f, 0.66f, 1}, {0.22f, 0.78f, 0.46f, 1}, {0.97f, 0.98f, 0.97f, 1}},
    {"Classic", 470, 34, 46, 25, 32, 21, 16, 15, 13, 13, false, false, 6,
     {0.16f, 0.62f, 0.36f, 1}, {0.10f, 0.11f, 0.14f, 0.94f}, {0.05f, 0.06f, 0.08f, 0.86f}, {0, 0, 0, 0}, {0.16f, 0.62f, 0.36f, 0.30f},
     {0.95f, 0.95f, 0.96f, 1}, {0.50f, 0.84f, 0.60f, 1}, {0.52f, 0.94f, 0.62f, 1}, {0.97f, 0.98f, 0.97f, 1}},
    {"Compact", 400, 27, 36, 21, 26, 17, 14, 13, 12, 18, false, false, 4,
     {0.16f, 0.62f, 0.36f, 1}, {0.09f, 0.10f, 0.12f, 0.90f}, {0.04f, 0.05f, 0.06f, 0.80f}, {0, 0, 0, 0}, {0.16f, 0.62f, 0.36f, 0.32f},
     {0.95f, 0.95f, 0.96f, 1}, {0.50f, 0.84f, 0.60f, 1}, {0.52f, 0.94f, 0.62f, 1}, {0.97f, 0.98f, 0.97f, 1}},
    {"Glass", 460, 34, 50, 25, 30, 22, 16, 15, 13, 13, true, false, 14,
     {0.32f, 0.86f, 0.52f, 1}, {1, 1, 1, 0.05f}, {0, 0, 0, 0}, {0.02f, 0.05f, 0.03f, 0.58f}, {1, 1, 1, 0.10f},
     {1, 1, 1, 1}, {0.55f, 0.90f, 0.66f, 1}, {0.55f, 0.97f, 0.68f, 1}, {0.40f, 0.92f, 0.60f, 1}},
    {"Bold", 540, 42, 56, 30, 36, 26, 20, 18, 15, 11, false, true, 0,
     {0.20f, 0.74f, 0.42f, 1}, {0.02f, 0.02f, 0.03f, 0.96f}, {0, 0, 0, 0.90f}, {0, 0, 0, 0}, {0.20f, 0.74f, 0.42f, 1},
     {0.02f, 0.08f, 0.04f, 1}, {0.45f, 0.88f, 0.58f, 1}, {0.55f, 1.0f, 0.68f, 1}, {0.98f, 0.98f, 0.98f, 1}},
};
constexpr int kThemeCount = int(sizeof kThemes / sizeof kThemes[0]);
std::atomic<int> g_style{0}, g_side{0};  // a kThemes index; 0 left, 1 right
void onStyle(void*, int32_t v) {
    const int i = std::max(0, std::min(kThemeCount - 1, int(v)));
    g_style = i, g_rowsShown = kThemes[i].shown;
}
void onSide(void*, int32_t v) { g_side = v != 0 ? 1 : 0; }
// Its rows on the Tools page (before the settings are sealed).
void addLookRows() {
    const KeroMenu tools = menuNamed("Heavy Weight Tools");
    if (!tools) return;
    static const char* names[kThemeCount];
    for (int i = 0; i < kThemeCount; ++i) names[i] = kThemes[i].name;
    static const char* const sides[] = {"Left", "Right"};
    const KeroItem a = kAddList(nullptr, tools, "Menu Style", "How this menu looks: PengVIn (as PengVIn's own menus), Heavy Weight (green cards), Classic, Compact (more rows, smaller), Glass (see-through) or Bold (large).",
                                names, kThemeCount, 0, onStyle, nullptr);
    const KeroItem b = kAddList(nullptr, tools, "Menu Side", "Which side of the screen this menu opens on.", sides, 2, 0, onSide, nullptr);
    kSetSaved(nullptr, a, 1), kSetSaved(nullptr, b, 1);
}

// ---- the Heavy Weight style: a header with the stage meter, rows as cards, keys as chips ----
void drawCards(const Paint& p, const View& v, const Theme& T) {
    const pengvin_overlay_t* o = p.o;
    const float s = p.s, w = T.w * s, pad = 16 * s, gapY = 4 * s;
    const float x = g_side.load(std::memory_order_relaxed) ? o->width - w - 36 * s : 36 * s;
    static const float kText[4] = {0.96f, 0.97f, 0.96f, 1}, kDim[4] = {0.62f, 0.66f, 0.66f, 1}, kFaint[4] = {1, 1, 1, 0.05f},
                       kTrack[4] = {1, 1, 1, 0.12f}, kOffKnob[4] = {0.70f, 0.72f, 0.74f, 1}, kGame[4] = {0.40f, 0.52f, 0.46f, 1},
                       kEmpty[4] = {1, 1, 1, 0.10f}, kChip[4] = {1, 1, 1, 0.10f};
    const bool circles = o->size >= offsetof(pengvin_overlay_t, circle) + sizeof o->circle && o->circle;
    auto dot = [&](float cx, float cy, float r, const float c[4]) {
        if (circles) o->circle(o->ctx, cx, cy, r, c[0], c[1], c[2], c[3], 0);
        else p.rect(cx - r, cy - r, 2 * r, 2 * r, c, r / s);
    };
    float y = 72 * s;
    // the header: who and the stage, the meter, the weight
    {
        const float h = (v.stage >= 0 ? 132 : 84) * s;
        p.rect(x, y, w, h, T.head, T.radius);
        p.rect(x, y, w, 3 * s, T.accent, 0);
        p.text(x + pad, y + 10 * s, 18 * s, "HEAVY WEIGHT", 13, T.caps);
        p.text(x + pad, y + 28 * s, 34 * s, v.who.empty() ? "Not Jason or Lucia" : v.who, 26, kText);
        if (v.stage >= 0) {
            p.text(x + w - pad, y + 28 * s, 34 * s, v.stageName, 24, T.accent, 2);
            // a segment a stage, from Min to Max: ours below the game's Low, the game's own four, ours above; filled up to the stage shown
            const float my = y + 72 * s, segGap = 3 * s, segW = (w - 2 * pad - segGap * float(kAllStages - 1)) / float(kAllStages);
            for (int i = 0; i < kAllStages; ++i) {
                const float sx = x + pad + float(i) * (segW + segGap);
                const float* c = i <= v.place ? (i >= kLows && i <= kLows + kVanillaMax ? kGame : T.accent) : kEmpty;
                p.rect(sx, my, segW, (i == v.place ? 14 : 10) * s, c, 2);
            }
            p.text(x + pad, my + 18 * s, 18 * s, "Min", 12, kDim);
            p.text(x + w - pad, my + 18 * s, 18 * s, "Max", 12, kDim, 2);
            char b[64];
            snprintf(b, sizeof b, "Level %d of %d", v.place + 1, kAllStages);
            p.text(x + w * 0.5f, my + 18 * s, 18 * s, b, 12, kDim, 1);
            snprintf(b, sizeof b, "%d lb", v.lb);
            if (v.lb > 0) p.text(x + pad, my + 36 * s, 20 * s, b, 16, kText);
            if (!v.other.empty()) p.text(x + w - pad, my + 36 * s, 20 * s, p.fit(v.other, 13, w * 0.6f), 13, kDim, 2);
        } else if (!v.status.empty()) {
            p.text(x + pad, y + 60 * s, 20 * s, p.fit(v.status[0].second, 14, w - 2 * pad), 14, kDim);
        }
        y += h + 8 * s;
    }
    // where we are
    p.rect(x, y, w, T.pageH * s, T.head, T.radius);
    p.text(x + pad, y, T.pageH * s, p.fit(v.page, T.small, w - 2 * pad), T.small, T.caps);
    y += T.pageH * s + gapY;
    // the rows, each a card
    const float rowH = T.rowH * s;
    const float listTop = y;
    if (v.rows.empty()) {
        p.rect(x, y, w, rowH, T.body, T.radius);
        p.text(x + pad, y, rowH, "Nothing here for the character you play now", T.label, kDim);
        y += rowH + gapY;
    }
    for (size_t i = 0; i < v.rows.size(); ++i) {
        const RowView& r = v.rows[i];
        const bool sel = int(i) == v.sel;
        if (r.kind == K_HEADER) {
            const float hh = rowH * 0.75f, lw = p.width(r.label, T.small - 2);
            p.rect(x, y, w, hh, T.head, T.radius);
            p.text(x + pad, y, hh, r.label, T.small - 2, T.caps);
            p.rect(x + pad + lw + 10 * s, y + hh * 0.5f, std::max(0.f, w - 2 * pad - lw - 10 * s), 1 * s, kTrack);
            y += hh + gapY;
            continue;
        }
        p.rect(x, y, w, rowH, T.body, T.radius);
        if (sel) {
            p.rect(x, y, w, rowH, T.sel, T.radius);
            p.rect(x, y + 6 * s, 3 * s, rowH - 12 * s, T.accent, 1.5f);
        } else {
            p.rect(x, y, w, rowH, kFaint, T.radius);
        }
        const bool info = r.kind == K_INFO;
        const float right = x + w - pad, cy = y + rowH * 0.5f;
        float valueLeft = right;  // where the right-hand part starts
        if (r.kind == K_TOGGLE) {  // a switch
            const float tw = 38 * s, th = 20 * s, tx = right - tw, ty = cy - th * 0.5f;
            p.rect(tx, ty, tw, th, r.on ? T.accent : kTrack, 10);
            dot(r.on ? tx + tw - th * 0.5f : tx + th * 0.5f, cy, th * 0.5f - 3 * s, r.on ? kText : kOffKnob);
            valueLeft = tx;
        } else if (r.kind == K_LINK) {
            p.text(right, y, rowH, ">", T.label + 2, sel ? kText : kDim, 2);
            valueLeft = right - 14 * s;
        } else if (r.kind == K_ACTION) {
            if (sel) {
                const std::string k = g_padHints ? "A" : "Enter";
                const float kw = p.width(k, 12) + 14 * s;
                p.rect(right - kw, cy - 11 * s, kw, 22 * s, kChip, 4);
                p.text(right - kw * 0.5f, cy - 11 * s, 22 * s, k, 12, kText, 1);
                valueLeft = right - kw;
            }
        } else if (!r.value.empty()) {
            const float barW = r.frac >= 0 ? 110 * s : 0;
            std::string val = r.value;
            if (sel && r.adjustable) val = "<  " + val + "  >";
            const float vw = std::min(w * 0.5f, p.width(val, T.label) + 2 * s);
            const float vx = right - barW - (barW > 0 ? 12 * s : 0);
            p.text(vx, y, rowH, p.fit(val, T.label, vw), T.label, info || sel ? kText : kDim, 2);
            if (barW > 0) {  // where the number is in its range
                const float by = cy - 2 * s;
                p.rect(right - barW, by, barW, 4 * s, kTrack, 2);
                p.rect(right - barW, by, std::max(4 * s, barW * r.frac), 4 * s, T.accent, 2);
                dot(right - barW + barW * r.frac, cy, sel ? 6 * s : 4.5f * s, sel ? kText : T.accent);
            }
            valueLeft = vx - vw;
        }
        const float labelW = std::max(40 * s, valueLeft - (x + pad) - 12 * s);
        p.text(x + pad, y, rowH, p.fit(r.label, T.label, labelW), T.label, info ? kDim : kText);
        y += rowH + gapY;
    }
    if (v.total > int(v.rows.size()) && v.total > 0) {  // where the window is in the page
        const float listH = y - gapY - listTop, tx = x + w + 6 * s;
        p.rect(tx, listTop, 3 * s, listH, kTrack, 1.5f);
        p.rect(tx, listTop + listH * float(v.first) / float(v.total), 3 * s, listH * float(v.rows.size()) / float(v.total), T.accent, 1.5f);
    }
    // what the row is, and the keys as chips
    const std::vector<std::string> desc = p.wrap(v.desc, T.small - 1, w - 2 * pad, 3);
    const float dl = (T.small + 6) * s, chipH = 22 * s;
    float rowsOfChips = 1, cx = x + pad;
    for (const auto& k : v.keys) {  // (how many lines the chips take)
        const float cw = p.width(k.first, 12) + 12 * s + 6 * s + p.width(k.second, 12) + 14 * s;
        if (cx + cw > x + w - pad) rowsOfChips += 1, cx = x + pad;
        cx += cw;
    }
    const float footH = (desc.empty() ? 0 : dl * float(desc.size()) + 10 * s) + rowsOfChips * (chipH + 6 * s) + 14 * s;
    y += 4 * s;
    p.rect(x, y, w, footH, T.head, T.radius);
    float ly = y + 10 * s;
    for (const std::string& d : desc) p.text(x + pad, ly, dl, d, T.small - 1, kText), ly += dl;
    if (!desc.empty()) ly += 6 * s;
    cx = x + pad;
    for (const auto& k : v.keys) {
        const float kw = p.width(k.first, 12) + 12 * s, lw = p.width(k.second, 12);
        if (cx + kw + 6 * s + lw + 14 * s > x + w - pad) ly += chipH + 6 * s, cx = x + pad;
        p.rect(cx, ly, kw, chipH, kChip, 4);
        p.text(cx + kw * 0.5f, ly, chipH, k.first, 12, kText, 1);
        p.text(cx + kw + 6 * s, ly, chipH, k.second, 12, kDim);
        cx += kw + 6 * s + lw + 14 * s;
    }
}

// ---- the PengVIn style: PengVIn's own overlay look (its launcher's palette and the Cheats menu's card) ----
// One near-black card with a crimson strip on top; grey ink, hairline dividers, crimson the only accent; the header has
// the page and the close key's cap, the chosen row a soft fill with a crimson bar, and the footer the keys.
void drawPengvin(const Paint& p, const View& v, const Theme& T) {
    const pengvin_overlay_t* o = p.o;
    const float s = p.s, w = T.w * s, pad = 16 * s, hair = std::max(1.f, s);
    const float x = g_side.load(std::memory_order_relaxed) ? o->width - w - 36 * s : 36 * s;
    static const float kPage[4] = {0.051f, 0.047f, 0.055f, 0.94f}, kRaised[4] = {0.098f, 0.090f, 0.102f, 1}, kWell[4] = {0.031f, 0.027f, 0.035f, 1},
                       kText[4] = {0.961f, 0.949f, 0.949f, 1}, kRow[4] = {0.863f, 0.835f, 0.843f, 1}, kMuted[4] = {0.706f, 0.671f, 0.682f, 1},
                       kQuiet[4] = {0.486f, 0.455f, 0.467f, 1}, kLine[4] = {0.196f, 0.169f, 0.180f, 1}, kAccent[4] = {0.863f, 0.102f, 0.263f, 1},
                       kSoft[4] = {1.0f, 0.435f, 0.541f, 1}, kSelected[4] = {0.165f, 0.114f, 0.133f, 1}, kControl[4] = {0.133f, 0.122f, 0.137f, 1},
                       kGame[4] = {0.55f, 0.20f, 0.29f, 1}, kWhite[4] = {1, 1, 1, 1};
    const bool circles = o->size >= offsetof(pengvin_overlay_t, circle) + sizeof o->circle && o->circle;
    auto dot = [&](float cx, float cy, float r, const float c[4]) {
        if (circles) o->circle(o->ctx, cx, cy, r, c[0], c[1], c[2], c[3], 0);
        else p.rect(cx - r, cy - r, 2 * r, 2 * r, c, r / s);
    };
    auto stroke = [&](float sx, float sy, float sw, float sh, const float c[4], float alpha, float radius) {
        o->outline(o->ctx, sx, sy, sw, sh, c[0], c[1], c[2], c[3] * alpha, radius * s, hair);
    };
    // A small rounded label; right: its right edge is at px. Its width.
    auto pill = [&](float px, float cy, const std::string& t, const float fill[4], const float* line, const float ink[4], bool right) {
        const float tw = p.width(t, 12), pw = tw + 14 * s, ph = 20 * s, left = right ? px - pw : px;
        p.rect(left, cy - ph * 0.5f, pw, ph, fill, 5);
        if (line) stroke(left, cy - ph * 0.5f, pw, ph, line, 1, 5);
        p.text(left + pw * 0.5f, cy - ph * 0.5f, ph, t, 12, ink, 1);
        return pw;
    };
    // the page: its name, and what it is a page of
    std::string titleText = v.page, parent = "HEAVY WEIGHT";
    if (const size_t at = v.page.rfind(" > "); at != std::string::npos) {
        titleText = v.page.substr(at + 3);
        parent = v.page.substr(0, at);
        if (const size_t up = parent.rfind(" > "); up != std::string::npos) parent = parent.substr(up + 3);
        for (char& c : parent) c = char(toupper(uint8_t(c)));
    }
    // sizes first: the card goes behind all of it
    const float accentH = 3 * s, headH = 56 * s, rowH = T.rowH * s, secH = 24 * s;
    const float statusH = v.stage >= 0 ? 74 * s : v.who.empty() ? 34 * s : 0;
    float bodyH = 14 * s;
    for (const RowView& r : v.rows) bodyH += r.kind == K_HEADER ? secH : rowH;
    if (v.rows.empty()) bodyH += rowH;
    const std::vector<std::string> desc = p.wrap(v.desc, 13, w - 2 * pad, 3);
    const float dl = 19 * s, chipH = 20 * s;
    float chipRows = 1, cx = x + pad;
    for (const auto& k : v.keys) {
        const float cw = p.width(k.first, 12) + 14 * s + 6 * s + p.width(k.second, 12) + 12 * s;
        if (cx + cw > x + w - pad) chipRows += 1, cx = x + pad;
        cx += cw;
    }
    const float footH = (desc.empty() ? 0 : dl * float(desc.size()) + 8 * s) + chipRows * (chipH + 6 * s) + 12 * s;
    const float top = 72 * s, total = accentH + headH + (statusH > 0 ? statusH + 8 * s : 0) + bodyH + footH;
    p.rect(x, top, w, total, kPage, T.radius);
    stroke(x, top, w, total, kLine, 1, T.radius);
    p.rect(x + T.radius * s, top, w - 2 * T.radius * s, accentH, kAccent, 1.5f);
    float y = top + accentH;
    // the header: what it is a page of (small, crimson), the page, the close key
    {
        float rx = x + w - pad;
        const std::string close = v.keys.empty() ? std::string() : v.keys.back().second == "Close" ? v.keys.back().first : std::string();
        if (!close.empty()) rx -= pill(rx, y + headH * 0.5f, close, kRaised, kLine, kMuted, true) + 6 * s;
        if (v.total > 0 && v.sel >= 0) {
            char b[32];
            snprintf(b, sizeof b, "%d/%d", v.first + v.sel + 1, v.total);
            rx -= pill(rx, y + headH * 0.5f, b, kRaised, kLine, kMuted, true) + 6 * s;
        }
        p.text(x + pad, y + 9 * s, 16 * s, parent, 11, kSoft);
        p.text(x + pad, y + 25 * s, 26 * s, p.fit(titleText, T.title, rx - x - pad - 8 * s), T.title, kText);
        p.rect(x + hair, y + headH - hair, w - 2 * hair, hair, kLine);
        y += headH;
    }
    // who and the stage: the meter in a well
    if (statusH > 0) {
        y += 8 * s;
        const float bx = x + pad, bw = w - 2 * pad;
        p.rect(bx, y, bw, statusH, kWell, 6);
        stroke(bx, y, bw, statusH, kLine, 1, 6);
        if (v.stage >= 0) {
            p.text(bx + 12 * s, y + 6 * s, 22 * s, v.who, 16, kText);
            p.text(bx + bw - 12 * s, y + 6 * s, 22 * s, v.stageName, 16, kSoft, 2);
            // from Min to Max: the stages below the game's Low, the game's own four, then the ones above
            const float my = y + 32 * s, segGap = 3 * s, segW = (bw - 24 * s - segGap * float(kAllStages - 1)) / float(kAllStages);
            for (int i = 0; i < kAllStages; ++i)
                p.rect(bx + 12 * s + float(i) * (segW + segGap), my, segW, 8 * s, i <= v.place ? (i >= kLows && i <= kLows + kVanillaMax ? kGame : kAccent) : kLine, 2);
            char b[64];
            snprintf(b, sizeof b, "%d lb", v.lb);
            if (v.lb > 0) p.text(bx + 12 * s, my + 14 * s, 20 * s, b, 13, kMuted);
            snprintf(b, sizeof b, "Level %d of %d", v.place + 1, kAllStages);
            p.text(bx + bw * 0.5f, my + 14 * s, 20 * s, b, 12, kQuiet, 1);
            if (!v.other.empty()) p.text(bx + bw - 12 * s, my + 14 * s, 20 * s, p.fit(v.other, 12, bw * 0.42f), 12, kQuiet, 2);
        } else {
            dot(bx + 12 * s, y + statusH * 0.5f, 3 * s, kQuiet);
            p.text(bx + 22 * s, y, statusH, "Play as Jason or Lucia", 13, kMuted);
        }
        y += statusH;
    }
    // the rows
    y += 6 * s;
    const float listTop = y, scrollW = v.total > int(v.rows.size()) ? 10 * s : 0, right = x + w - pad - scrollW;
    if (v.rows.empty()) p.text(x + pad, y, rowH, "Nothing here for the character you play now", T.label, kQuiet), y += rowH;
    for (size_t i = 0; i < v.rows.size(); ++i) {
        const RowView& r = v.rows[i];
        const bool sel = int(i) == v.sel;
        if (r.kind == K_HEADER) {  // a section: quiet capitals and a rule
            std::string cap = r.label;
            for (char& c : cap) c = char(toupper(uint8_t(c)));
            const float cw = p.width(cap, 11);
            p.text(x + pad, y + 4 * s, secH - 4 * s, cap, 11, kQuiet);
            if (x + pad + cw + 8 * s < right) p.rect(x + pad + cw + 8 * s, y + 4 * s + (secH - 4 * s) * 0.5f, right - (x + pad + cw + 8 * s), hair, kLine);
            y += secH;
            continue;
        }
        if (sel) {
            const float hx = x + 8 * s, hw = w - 16 * s - scrollW;
            p.rect(hx, y, hw, rowH, kSelected, 6);
            stroke(hx, y, hw, rowH, kAccent, 0.33f, 6);
            p.rect(hx + 3 * s, y + 4 * s, 3 * s, rowH - 8 * s, kAccent, 1.5f);
        }
        const bool info = r.kind == K_INFO;
        const float cy = y + rowH * 0.5f;
        float left = right;  // where the row's right-hand part starts
        if (r.kind == K_TOGGLE) {  // PengVIn's switch, with its word
            const float tw = 32 * s, th = 16 * s, tx = right - tw;
            p.rect(tx, cy - th * 0.5f, tw, th, r.on ? kAccent : kControl, 8);
            if (!r.on) stroke(tx, cy - th * 0.5f, tw, th, kLine, 1, 8);
            dot(r.on ? tx + tw - th * 0.5f : tx + th * 0.5f, cy, th * 0.5f - 3 * s, r.on ? kWhite : kMuted);
            p.text(tx - 8 * s, y, rowH, r.on ? "On" : "Off", 12, r.on ? kText : kQuiet, 2);
            left = tx - 8 * s - p.width("Off", 12);
        } else if (r.kind == K_LINK) {
            if (sel) left = right - pill(right, cy, "Open", kAccent, nullptr, kWhite, true);
            else p.text(right - 2 * s, y, rowH, ">", T.label, kMuted, 2), left = right - 14 * s;
        } else if (r.kind == K_ACTION) {
            if (sel) left = right - pill(right, cy, "Do it", kAccent, nullptr, kWhite, true);
            else p.text(right - 2 * s, y, rowH, ">", T.label, kQuiet, 2), left = right - 14 * s;
        } else if (!r.value.empty()) {
            const float barW = r.frac >= 0 ? 96 * s : 0;
            std::string val = r.value;
            if (sel && r.adjustable) val = "<  " + val + "  >";
            const float vw = std::min(w * 0.5f, p.width(val, T.label) + 2 * s), vx = right - barW - (barW > 0 ? 10 * s : 0);
            p.text(vx, y, rowH, p.fit(val, T.label, vw), T.label, info ? kMuted : sel ? kText : kRow, 2);
            if (barW > 0) {  // where the number is in its range
                p.rect(right - barW, cy - 2 * s, barW, 4 * s, kLine, 2);
                p.rect(right - barW, cy - 2 * s, std::max(4 * s, barW * r.frac), 4 * s, kAccent, 2);
                dot(right - barW + barW * r.frac, cy, sel ? 5.5f * s : 4 * s, sel ? kWhite : kAccent);
            }
            left = vx - vw;
        }
        const float lx = x + pad + (sel ? 6 * s : 0);
        p.text(lx, y, rowH, p.fit(r.label, T.label, std::max(40 * s, left - lx - 10 * s)), T.label, info ? kQuiet : sel ? kText : kRow);
        y += rowH;
    }
    if (scrollW > 0 && v.total > 0) {  // where the window is in the page
        const float th = y - listTop, tx = x + w - pad - 3 * s;
        p.rect(tx, listTop, 3 * s, th, kWell, 1.5f);
        p.rect(tx, listTop + th * float(v.first) / float(v.total), 3 * s, std::max(16 * s, th * float(v.rows.size()) / float(v.total)), kAccent, 1.5f);
    }
    y += 8 * s;
    // the footer: what the row is, and the keys as caps
    p.rect(x + hair, y, w - 2 * hair, hair, kLine);
    float ly = y + 8 * s;
    for (const std::string& d : desc) p.text(x + pad, ly, dl, d, 13, kMuted), ly += dl;
    if (!desc.empty()) ly += 4 * s;
    cx = x + pad;
    for (const auto& k : v.keys) {
        const float kw = p.width(k.first, 12) + 14 * s, lw = p.width(k.second, 12);
        if (cx + kw + 6 * s + lw + 12 * s > x + w - pad) ly += chipH + 6 * s, cx = x + pad;
        p.rect(cx, ly, kw, chipH, kRaised, 4);
        stroke(cx, ly, kw, chipH, kLine, 1, 4);
        p.text(cx + kw * 0.5f, ly, chipH, k.first, 12, kMuted, 1);
        p.text(cx + kw + 6 * s, ly, chipH, k.second, 12, kQuiet);
        cx += kw + 6 * s + lw + 12 * s;
    }
}

// ---- the pages as this menu has them ----
// The addon's rows, on five pages by what one wants to do, and in plainer words. Only which page shows a row, and its text: the
// rows stay the addon's own. A row that isn't named here (a newer version's) goes on the last page.
void arrangePages() {
    const KeroMenu root = menuNamed("Heavy Weight"), tools = menuNamed("Heavy Weight Tools"), clothes = menuNamed("Heavy Weight Clothes");
    if (!root || !tools) return;
    std::set<KeroItem> placed;
    struct Row { const char *label, *show, *desc; };  // show, desc: null as the addon has it
    auto rowNamed = [&](KeroMenu from, const char* label) -> KeroItem {
        for (KeroItem h : g_order[from - 1])
            if (item(h)->label == label) return h;
        return 0;
    };
    auto say = [&](KeroItem h, const Row& r) {
        if (r.show) item(h)->show = r.show;
        if (r.desc) item(h)->desc = r.desc;
    };
    auto put = [&](KeroMenu to, KeroMenu from, std::initializer_list<Row> rows) {
        for (const Row& r : rows)
            if (const KeroItem h = rowNamed(from, r.label)) say(h, r), g_order[to - 1].push_back(h), placed.insert(h);
    };
    const KeroMenu level = kMenuCreate(nullptr, "Change Level"), shape = kMenuCreate(nullptr, "Shape the Body"), options = kMenuCreate(nullptr, "Options"), more = kMenuCreate(nullptr, "Details and Testing");
    auto head = [&](KeroMenu m, const char* t) { kAddHeader(nullptr, m, t); };

    head(level, "Fat");
    put(level, tools, {{"Fat +1", "Gain a Level", "One fat level heavier, now. Goes into your next save."}, {"Fat -1", "Lose a Level", "One fat level thinner, now. Goes into your next save."}});
    head(level, "Muscle");
    put(level, tools, {{"Muscle +1", "Gain a Level", "One muscle level stronger, now. Goes into your next save."}, {"Muscle -1", "Lose a Level", "One muscle level weaker, now. Goes into your next save."}});
    head(level, "Just Look (nothing is saved)");
    put(level, tools, {{"Preview Fat", "Try a Fat Level", "Shows the fat level you pick below, until you switch this off."}, {"Fat Stage", "Fat Level Shown", "Left and right go through all of them, from Min to Max."},
                       {"Preview Muscles", "Try a Muscle Level", "Shows the muscle level you pick below, until you switch this off."}, {"Muscle Level", "Muscle Level Shown", nullptr}});
    head(level, "Start Over");
    put(level, tools, {{"Back to the Game's Level", "Remove Added Levels", "Drops every level this mod added, fat and muscle. The game's own level stays."}});
    for (const auto& n : {std::make_pair("Preview Fat", "Fat Stage"), std::make_pair("Preview Muscles", "Muscle Level")})
        if (const KeroItem a = rowNamed(tools, n.first), b = rowNamed(tools, n.second); a && b) item(b)->needs = a;

    put(shape, root, {{"Edit Max Fat", "Heaviest Body", "How the body looks at Max, the heaviest level. The levels from Chubby 1 on grow towards it."},
                      {"Edit Min Fat", "Thinnest Body", "How the body looks at Min, the thinnest level. Low 3 to Low 1 go towards it."},
                      {"Edit Max Muscles", "Biggest Muscles", "How the muscles look at the top level. The added muscle levels grow towards them."},
                      {"Edit Stuffed Belly", "Full Belly", "How the belly looks after a big meal, and how long that lasts."}});

    head(options, "Body");
    put(options, root, {{"Enabled", "Heavy Weight On", "Off: the game's own bodies. Your levels are kept."},
                        {"Stuffed Belly", "Belly Grows When Eating", "Every bite makes the belly bigger for a while. It goes back as the game's time passes."},
                        {"Belly Physics", "Belly Moves", "The belly swings as the body moves, more with every level. Needs Clothes and Arms Fit."},
                        {"Clothes Fit", "Clothes and Arms Fit", "Clothes sit on the bigger body, and shoulders and arms move out with it."},
                        {"Arms Avoid Hips", "Arms Stay Outside the Hips", "Arms are pushed softly off the hips and thighs. Needs Clothes and Arms Fit."}});
    head(options, "Game");
    put(options, root, {{"Stage Names In Fitness App", "Show Levels in Fitness App", "The Fitness app and the pause menu say Chubby 2, not just Max."},
                        {"Unlock Weight Gain After Making Gainz", "Weight Changes After Making Gainz", "After that mission the story locks Lucia's weight for a while. On: she can gain and lose all the same."}});
    head(options, "This Menu");
    put(options, tools, {{"Menu Style", "Menu Style", nullptr}, {"Menu Side", "Menu Side", nullptr}});

    head(more, "Now");
    put(more, root, {{"Muscles", "Muscle Level", nullptr}, {"Save", "Save Slot", nullptr}, {"Game Record", "Game's Own Record", nullptr}, {"Clothes Fit Now", "Clothes Moved By", nullptr}});
    put(more, tools, {{"Current Skin Texture", "Skin Texture", nullptr}});
    head(more, "Testing");
    put(more, tools, {{"Set Game's Fat Level", nullptr, nullptr}, {"Set Game's Muscle Level", nullptr, nullptr}, {"Reload Settings Files", nullptr, "Reads the body and clothes files again after you changed them by hand."}});
    kAddAction(nullptr, more, "Write Status to Log", "For a bug report: what the mod knows now, in .pengvin/logs/heavy-weight.log.", writeStatus, nullptr);

    if (clothes) {
        static const Row kClothes[] = {
            {"Belly Under Top", "Flatten Belly Under It", "Pulls the belly in while this is worn, if it pokes through."}, {"Belly Under Bottoms", "Flatten Belly Under It", "Pulls the belly in while this is worn, if it pokes through."},
            {"Chest Under Top", "Flatten Chest Under It", "Pulls the chest in while this is worn, if it pokes through."}, {"Chest Under Bra", "Flatten Chest Under It", "Pulls the chest in while this is worn, if it pokes through."},
            {"Butt Under Top", "Flatten Butt Under It", "Pulls the butt in while this is worn, if it pokes through."}, {"Butt Under Bottoms", "Flatten Butt Under It", "Pulls the butt in while this is worn, if it pokes through."},
            {"Arms Under Top", "Slim Arms Under It", "Pulls the upper arms in under the sleeves, if they poke through."},
            {"Top Hips", "Tighter at the Hips", "Makes the garment itself narrower at the hips and butt."}, {"Bottoms Hips", "Tighter at the Hips", "Makes the garment itself narrower at the hips and butt."},
            {"Love Handles With Top", "Smaller Love Handles", "Less at the sides of the waist while this is worn."}, {"Love Handles With Bottoms", "Smaller Love Handles", "Less at the sides of the waist while this is worn."},
            {"Top Size", "Bigger All Over", "Makes the garment itself larger everywhere."}, {"Bottoms Size", "Bigger All Over", "Makes the garment itself larger everywhere."}, {"Bra Size", "Bigger All Over", "Makes the garment itself larger everywhere."},
            {"Top Belly", "Bigger at the Belly", "Makes the garment itself larger at the front of the waist."}, {"Bottoms Belly", "Bigger at the Belly", "Makes the garment itself larger at the front of the waist."},
            {"Top", "Wearing", nullptr}, {"Bottoms", "Wearing", nullptr}, {"Bra", "Wearing", nullptr}, {"Back to Defaults", "Reset These Clothes", nullptr}};
        for (const Row& r : kClothes)
            for (KeroItem h : g_order[clothes - 1])
                if (Item* it = item(h); it->label == r.label && it->kind != K_HEADER) say(h, r);
    }
    // what is left over, then the first page: the status on top keeps its rows
    std::vector<KeroItem> first;
    for (KeroItem h : g_order[root - 1])
        if (onTop(*item(h))) first.push_back(h);
        else if (!placed.count(h) && !(item(h)->kind == K_LINK && (item(h)->target == tools || item(h)->target == clothes))) g_order[more - 1].push_back(h);
    for (KeroItem h : g_order[tools - 1])
        if (!placed.count(h)) g_order[more - 1].push_back(h);
    g_order[root - 1] = first;
    kAddLink(nullptr, root, "Change Level", "Gain or lose fat and muscle now, or just try a level on.", level);
    kAddLink(nullptr, root, "Shape the Body", "Make the heaviest, the thinnest and the strongest body yourself.", shape);
    if (clothes) kAddLink(nullptr, root, "Fit the Clothes", "Fix what pokes through or puffs out on the clothes worn now. Remembered for each garment.", clothes);
    kAddLink(nullptr, root, "Options", "Switch parts of the mod on and off, and choose how this menu looks.", options);
    kAddLink(nullptr, root, "Details and Testing", "What the mod knows now, and tools for testing and bug reports.", more);
}

void onOverlay(uintptr_t, const pengvin_overlay_t* o) {
    if (g_down || !tickRuns()) return;
    if (!o || o->size < offsetof(pengvin_overlay_t, canvas_create) || !g_open.load(std::memory_order_relaxed)) return;
    View v;
    {
        std::lock_guard<std::mutex> l(g_viewLock);
        if (!g_view.open) return;
        v = g_view;
    }
    try {
        const int style = std::max(0, std::min(kThemeCount - 1, g_style.load(std::memory_order_relaxed)));
        const Theme& T = kThemes[style];
        Paint p{o, std::max(0.5f, o->height / 1080.f), 1.f};
        float w1 = 0, h1 = 0;
        o->measure(o->ctx, view(std::string("Hg")), 1.f, &w1, &h1);
        p.unit = h1 > 0 ? 1.2f / h1 : 1.f / 14.f;  // (16: a line of text 19 pixels high at 1080p)
        if (style == 0) return drawPengvin(p, v, T);
        if (style == 1) return drawCards(p, v, T);
        static const float kText[4] = {0.95f, 0.95f, 0.96f, 1.f}, kDim[4] = {0.64f, 0.66f, 0.70f, 1.f}, kTrack[4] = {1.f, 1.f, 1.f, 0.10f};
        const float s = p.s, w = T.w * s, pad = 14 * s * (T.w / 470.f > 1 ? 1.15f : 1.f);
        const float x = g_side.load(std::memory_order_relaxed) ? o->width - w - 36 * s : 36 * s;
        const float top = 80 * s;
        // the sizes first: a glass backdrop goes behind all of it
        const float statusH = v.status.empty() ? 0 : T.statusLine * s * float(v.status.size()) + 12 * s;
        const float rowH = T.rowH * s, listH = rowH * float(std::max<size_t>(1, v.rows.size()));
        const std::vector<std::string> desc = p.wrap(v.desc, T.small - 1, w - 2 * pad, 4);
        const std::vector<std::string> hint = p.wrap(v.hint, T.hint, w - 2 * pad, 3);
        const float dl = (T.small + 6) * s, hl = (T.hint + 6) * s;
        const float footH = (desc.empty() ? 0 : dl * float(desc.size()) + 8 * s) + hl * float(hint.size()) + 14 * s;
        const float total = T.headH * s + statusH + T.pageH * s + listH + footH;
        if (T.glass) {
            p.rect(x, top, w, total, T.backdrop, T.radius);
            o->outline(o->ctx, x, top, w, total, T.accent[0], T.accent[1], T.accent[2], 0.45f, T.radius * s, 1.5f * s);
        }
        float y = top;
        // the title
        if (T.glass) {
            p.text(x + pad, y, T.headH * s, "HEAVY WEIGHT", T.title, T.titleText);
            p.rect(x + pad, y + T.headH * s - 2 * s, w - 2 * pad, 2 * s, T.accent);
        } else {
            p.rect(x, y, w, T.headH * s, T.accent, T.radius);
            p.text(x + pad, y, T.headH * s, "HEAVY WEIGHT", T.title, T.titleText);
        }
        y += T.headH * s;
        // who and the stage, always
        if (!v.status.empty()) {
            const float line = T.statusLine * s;
            p.rect(x, y, w, statusH, T.head);
            float ly = y + 6 * s;
            const float lw = w * 0.32f;
            for (const auto& st : v.status) {
                p.text(x + pad, ly, line, st.first, T.small, kDim);
                p.text(x + pad + lw, ly, line, p.fit(st.second, T.label, w - 2 * pad - lw), T.label, kText);
                ly += line;
            }
            y += statusH;
        }
        // where
        p.rect(x, y, w, T.pageH * s, T.head);
        p.text(x + pad, y, T.pageH * s, p.fit(v.page, T.small, w - 2 * pad), T.small, T.caps);
        y += T.pageH * s;
        // the rows
        p.rect(x, y, w, listH, T.body);
        if (v.rows.empty()) p.text(x + pad, y, rowH, "Nothing here for the character you play now", T.label, kDim);
        for (size_t i = 0; i < v.rows.size(); ++i) {
            const RowView& r = v.rows[i];
            const float ry = y + rowH * float(i);
            const bool sel = int(i) == v.sel;
            if (sel) {
                p.rect(x, ry, w, rowH, T.sel);
                if (!T.selFill) p.rect(x, ry, 4 * s, rowH, T.accent);
            }
            if (r.kind == K_HEADER) {
                p.text(x + pad, ry, rowH, r.label, T.small - 1, T.caps);
                continue;
            }
            const bool info = r.kind == K_INFO;
            std::string value = r.value;
            if (sel && r.adjustable && r.kind != K_TOGGLE) value = "<  " + value + "  >";
            const float valueW = value.empty() ? 0 : std::min(w * 0.55f, p.width(value, T.label) + 2 * s);
            const float labelW = w - 2 * pad - valueW - (value.empty() ? 0 : 12 * s) - 6 * s;
            const float* lc = sel && T.selFill ? T.selText : info ? kDim : kText;
            const float* vc = sel && T.selFill ? T.selText : r.kind == K_TOGGLE ? (r.on ? T.on : kDim) : info || sel ? kText : kDim;
            p.text(x + pad, ry, rowH, p.fit(r.label, T.label, labelW), T.label, lc);
            if (!value.empty()) p.text(x + w - pad - 6 * s, ry, rowH, p.fit(value, T.label, valueW), T.label, vc, 2);
        }
        if (v.total > int(v.rows.size()) && v.total > 0) {  // where the window is in the page
            const float tx = x + w - 5 * s, th = listH * float(v.rows.size()) / float(v.total);
            p.rect(tx, y, 3 * s, listH, kTrack);
            p.rect(tx, y + listH * float(v.first) / float(v.total), 3 * s, th, T.accent);
        }
        y += listH;
        // what the row is, and the keys
        p.rect(x, y, w, footH, T.head, 0);
        float ly = y + 7 * s;
        for (const std::string& d : desc) p.text(x + pad, ly, dl, d, T.small - 1, kText), ly += dl;
        if (!desc.empty()) ly += 8 * s;
        for (const std::string& d : hint) p.text(x + pad, ly, hl, d, T.hint, kDim), ly += hl;
    } catch (...) {
    }
}
