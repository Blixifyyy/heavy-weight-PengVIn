// SPDX-License-Identifier: GPL-3.0-or-later
// Heavy Weight under PengVIn: which save slot the game loads and writes. PengVIn keeps a title's saves itself, as folders
// (pengvin-hle xgamesave): <root>/<title id>/saves/<user>/<configuration>/SARC000N~<hash>/v<version>/ with blob "0" (the save) and "1"
// (its header). A save writes a whole new v<N+1>.new/ and renames it to v<N+1>; a load reads blob 0.
// From mod interface 1.6 on PengVIn tells its mods of both, and keeps a blob of ours in the save itself: the levels go
// with it wherever it goes (another playthrough or page has the same slot numbers). Before that, both are seen with
// inotify. (Included in heavy_weight.cpp's own namespace.)
std::atomic<bool> g_saveStop{false};
std::atomic<bool> g_saveRunning{false};
std::string g_saveWhere;  // for the log: the folders watched

int sarcSlot(const char* name) {  // "SARC0003~..." -> 3
    if (strncmp(name, "SARC", 4) != 0) return -1;
    int n = 0;
    for (int i = 4; i < 8; ++i) {
        if (name[i] < '0' || name[i] > '9') return -1;
        n = n * 10 + (name[i] - '0');
    }
    return name[8] == '~' || name[8] == 0 ? n : -1;
}
bool isVersion(const char* name) {  // v<digits>, a version committed
    if (name[0] != 'v' || !name[1]) return false;
    for (const char* c = name + 1; *c; ++c)
        if (*c < '0' || *c > '9') return false;
    return true;
}
bool isDir(const std::string& p) {
    struct stat st{};
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
std::vector<std::string> listDirs(const std::string& p) {
    std::vector<std::string> out;
    if (DIR* d = opendir(p.c_str())) {
        while (dirent* e = readdir(d))
            if (e->d_name[0] != '.' && isDir(p + "/" + e->d_name)) out.push_back(e->d_name);
        closedir(d);
    }
    return out;
}
bool hex8(const std::string& n) {
    if (n.size() != 8) return false;
    for (char c : n)
        if (!isxdigit(uint8_t(c))) return false;
    return true;
}
// The folders that hold a title's users' saves: PengVIn's data folder, its profiles, and HEAVY_WEIGHT_SAVES if set.
std::vector<std::string> saveRoots() {
    std::string base;
    const char* x = getenv("XDG_DATA_HOME");
    if (x && x[0] == '/') base = x;
    else if (const char* h = getenv("HOME"); h && h[0]) base = std::string(h) + "/.local/share";
    std::vector<std::string> titles;  // folders that may hold <title id>/saves
    if (!base.empty()) {
        titles.push_back(base + "/PengVIn/saves");  // (paths.saves' default)
        titles.push_back(base + "/PengVIn");
        for (const std::string& prof : listDirs(base + "/PengVIn/profiles")) titles.push_back(base + "/PengVIn/profiles/" + prof + "/saves");
    }
    if (const char* own = getenv("HEAVY_WEIGHT_SAVES"); own && own[0]) titles.push_back(own);
    std::vector<std::string> out;
    for (const std::string& t : titles) {
        if (t.size() > 6 && t.compare(t.size() - 6, 6, "/saves") == 0 && isDir(t) && !isDir(t + "/saves")) {
            bool users = false;  // HEAVY_WEIGHT_SAVES may name <title id>/saves itself
            for (const std::string& u : listDirs(t)) users = users || u.size() == 16;
            if (users) out.push_back(t);
        }
        for (const std::string& id : listDirs(t))
            if (hex8(id) && isDir(t + "/" + id + "/saves")) out.push_back(t + "/" + id + "/saves");
    }
    return out;
}

// level: 0 a root (users in it), 1 a user (configurations in it) or, with slot -2, a configuration (slots in it), 2 a slot (versions in it), 3 a version (blobs in it)
struct Watched { std::string path; int level, slot; };
void watchTree(int fd, std::map<int, Watched>& wd, const std::string& path, int level, int slot) {
    const uint32_t mask = level == 3 ? uint32_t(IN_ACCESS | IN_ONLYDIR) : uint32_t(IN_CREATE | IN_MOVED_TO | IN_ONLYDIR);
    const int w = inotify_add_watch(fd, path.c_str(), mask);
    if (w < 0) return;
    wd[w] = {path, level, slot};
    if (level == 3) return;
    for (const std::string& n : listDirs(path)) {
        if (level == 1) {
            const int s = sarcSlot(n.c_str());
            if (s >= 0) watchTree(fd, wd, path + "/" + n, 2, s);
            else if (slot != -2 && n.find('.') == std::string::npos) watchTree(fd, wd, path + "/" + n, 1, -2);
        } else if (level == 2) {
            if (isVersion(n.c_str())) watchTree(fd, wd, path + "/" + n, 3, slot);
        } else {
            watchTree(fd, wd, path + "/" + n, 1, -1);
        }
    }
}
void saveWatch(int fd) {
    std::map<int, Watched> wd;
    std::set<std::string> roots;
    ULONGLONG lookAt = 0, lastLoad = 0;
    int lastSlot = -1;
    alignas(inotify_event) char buf[16384];
    while (!g_saveStop.load()) {
        if (GetTickCount64() >= lookAt) {  // folders that came since (a first save, another profile)
            lookAt = GetTickCount64() + 10000;
            for (const std::string& r : saveRoots())
                if (roots.insert(r).second) watchTree(fd, wd, r, 0, -1);
        }
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, 500) <= 0) continue;
        const ssize_t got = read(fd, buf, sizeof buf);
        for (ssize_t at = 0; got > 0 && at < got;) {
            const auto* e = reinterpret_cast<const inotify_event*>(buf + at);
            at += ssize_t(sizeof(inotify_event) + e->len);
            if (e->mask & IN_IGNORED) { wd.erase(e->wd); continue; }
            auto it = wd.find(e->wd);
            if (it == wd.end() || !e->len) continue;
            const Watched w = it->second;
            const char* name = e->name;
            if (w.level == 3) {
                // blob 0 read: a load (read again and again as it goes: once is enough)
                if ((e->mask & IN_ACCESS) && strcmp(name, "0") == 0 && (w.slot != lastSlot || GetTickCount64() - lastLoad > 2000)) {
                    pushSaveEvent(true, w.slot);
                    lastSlot = w.slot, lastLoad = GetTickCount64();
                }
                continue;
            }
            if (!(e->mask & IN_ISDIR)) continue;
            const std::string sub = w.path + "/" + name;
            if (w.level == 2) {
                if (isVersion(name)) {  // a version committed: the game saved to this slot
                    pushSaveEvent(false, w.slot, true);  // (its rows go into saves.ini at once: the tick stops in the pause menu)
                    watchTree(fd, wd, sub, 3, w.slot);
                }
            } else if (w.level == 1) {
                const int s = sarcSlot(name);
                if (s >= 0) {
                    watchTree(fd, wd, sub, 2, s);
                    for (const std::string& v : listDirs(sub))  // a slot's first save, committed before the watch was there
                        if (isVersion(v.c_str())) { pushSaveEvent(false, s, true); break; }
                } else if (w.slot != -2 && !strchr(name, '.')) {
                    watchTree(fd, wd, sub, 1, -2);
                }
            } else {
                watchTree(fd, wd, sub, 1, -1);
            }
        }
    }
    close(fd);
    g_saveRunning.store(false);
}
bool hookSaves() {
    if (!g_evLockInit) InitializeCriticalSection(&g_evLock), g_evLockInit = true;
    if (g_saveRunning.load()) return true;
    if (hw_pv_watch_saves()) {
        g_saveWhere = "through PengVIn's saves interface";
        g_saveRunning.store(true);
        return true;
    }
    const std::vector<std::string> roots = saveRoots();
    g_saveWhere.clear();
    for (const std::string& r : roots) g_saveWhere += (g_saveWhere.empty() ? "" : ", ") + r;
    const int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd < 0) return false;
    g_saveStop.store(false);
    g_saveRunning.store(true);
    try {
        std::thread(saveWatch, fd).detach();
    } catch (...) {
        close(fd);
        g_saveRunning.store(false);
        return false;
    }
    return !roots.empty();
}
void unhookSaves() { g_saveStop.store(true); }

// ---- the saves interface (on the title's thread that reads or writes the save) ----
constexpr const char* kStagesBlob = "stages";
// "1 <Jason's six numbers> <Lucia's six>", as the rows of saves.ini have them
bool stagesOf(const char* text, SavedStages& out) {
    int n = 0, ver = 0;
    int* a = out.v[0];
    int* b = out.v[1];
    n = sscanf(text, "%d %d %d %d %d %d %d %d %d %d %d %d %d", &ver, a, a + 1, a + 2, a + 3, a + 4, a + 5, b, b + 1, b + 2, b + 3, b + 4, b + 5);
    out.told = n == 13 && ver == 1 ? 1 : 0;
    return out.told == 1;
}
// What a save of this slot goes with: what the last tick left. "" when it can't be said: another slot's load is under way (this
// slot's own read is one for the writing).
std::string stagesNow(int slot) {
    char b[200] = "";
    EnterCriticalSection(&g_evLock);
    bool sure = g_last.ok || g_last.only == slot;
    for (const SaveEvent& e : g_events) sure = sure && (!e.load || e.slot == slot);
    if (sure) {
        const int *x = g_last.v[0], *y = g_last.v[1];
        snprintf(b, sizeof b, "1 %d %d %d %d %d %d %d %d %d %d %d %d", x[0], x[1], x[2], x[3], x[4], x[5], y[0], y[1], y[2], y[3], y[4], y[5]);
    }
    LeaveCriticalSection(&g_evLock);
    return b;
}
