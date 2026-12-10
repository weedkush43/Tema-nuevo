// SplatHome extras: configurable homebrew shortcuts (Prelude/Nextendo, Bacan Shop, Greeny, Sphaira),
// Greeny achievement stats, DLC/update info, Joy-Con rail state and the full-screen frosted grid.
#include "SplatHomeActivity.hpp"

#include <nxui/Application.hpp>
#include <nxui/core/Input.hpp>

#ifdef __SWITCH__
#include <switch.h>
#endif
#include <switchu/ns_ext.hpp>
#include "news/NewsStore.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace splathome {
namespace {

constexpr const char* kAppCfgPath = "sdmc:/config/SwitchU/splathome_apps.ini";
constexpr const char* kGreenyDir = "sdmc:/config/greeny";

// Grid modal layout (1280x720 logical)
const nxui::Rect kGridPanel{70.f, 50.f, 1140.f, 628.f};
constexpr int kGridCols = 7;
constexpr float kGridIcon = 124.f;
constexpr float kGridGapX = 24.f;
constexpr float kGridGapY = 22.f;
constexpr float kGridTop = 128.f;
constexpr float kGridBottom = 610.f;

float gridX0() {
    const float w = kGridCols * kGridIcon + (kGridCols - 1) * kGridGapX;
    return kGridPanel.x + (kGridPanel.width - w) * 0.5f;
}

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool fileExists(const std::string& p) {
    if (p.empty()) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec);
}

std::string normalizeSdPath(std::string p) {
    p = trim(p);
    if (p.empty()) return p;
    if (p.rfind("sdmc:", 0) == 0) return p;
    if (p[0] == '/') return "sdmc:" + p;
    return "sdmc:/" + p;
}

std::string ellipsizeX(const std::string& s, std::size_t maxChars) {
    if (s.size() <= maxChars) return s;
    std::size_t cut = maxChars > 3 ? maxChars - 3 : maxChars;
    while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
    return s.substr(0, cut) + "...";
}

nxui::Color mixc(const nxui::Color& a, const nxui::Color& b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

std::string tidHex(std::uint64_t tid) {
    char b[20];
    std::snprintf(b, sizeof(b), "%016llX", static_cast<unsigned long long>(tid));
    return b;
}

struct AppDef {
    const char* key;
    std::vector<const char*> candidates;
    // keyword groups: an .nro matches when its lowercased name or path contains every word of a group
    std::vector<std::vector<const char*>> keywords;
};

const std::vector<AppDef>& appDefs() {
    static const std::vector<AppDef> defs = {
        {"news",
         {"sdmc:/switch/nextendo.nro", "sdmc:/switch/Prelude.nro", "sdmc:/switch/prelude.nro",
          "sdmc:/switch/nextendo/nextendo.nro", "sdmc:/switch/Prelude/Prelude.nro",
          "sdmc:/switch/Prelude-Nextendo.nro"},
         {{"nextendo"}, {"prelude"}}},
        {"shop",
         {"sdmc:/switch/Bacan-Shop.nro", "sdmc:/switch/Bacan-Shop/Bacan-Shop.nro", "sdmc:/switch/BacanShop.nro",
          "sdmc:/switch/bacan-shop.nro", "sdmc:/switch/BacanShop/BacanShop.nro"},
         {{"bacan", "shop"}, {"bac\xc3\xa1n", "shop"}}},
        {"achievements",
         {"sdmc:/switch/greeny.nro", "sdmc:/switch/Greeny.nro", "sdmc:/switch/greeny/greeny.nro"},
         {{"greeny"}}},
        {"sphaira",
         {"sdmc:/switch/SwitchU/bin/sphaira.nro", "sdmc:/switch/sphaira.nro", "sdmc:/switch/sphaira/sphaira.nro"},
         {{"sphaira"}}},
    };
    return defs;
}

constexpr int kCfgVersion = 3;

const char* kDefaultCfgHeader =
    "# SplatHome-NX: atajos a homebrew. Si tienes la app en otra carpeta, pon aqui su ruta.\n"
    "# Deja una linea vacia (shop=) para buscarla sola en sdmc:/switch.\n"
    "# *_mode = app (por defecto: modo aplicacion, toda la memoria, como R + un juego)\n"
    "#          o applet (modo applet sobre el Album, memoria limitada).\n"
    "# host = ID (16 cifras hex) del juego instalado que presta su lugar al homebrew en modo app;\n"
    "#        vacio = el primero que se pueda (no un cartucho fisico).\n"
    "# Las Noticias se leen del propio sistema (Nextendo con Prelude en modo Nextendo): ya no abren Prelude.\n";

// The keys this build writes, in order, with their defaults.
const std::vector<std::pair<const char*, const char*>>& cfgDefaults() {
    static const std::vector<std::pair<const char*, const char*>> d = {
        {"shop", "sdmc:/switch/Bacan-Shop.nro"},
        {"shop_mode", "app"},
        {"sphaira", "sdmc:/switch/SwitchU/bin/sphaira.nro"},
        {"sphaira_mode", "app"},
        {"achievements", "sdmc:/switch/greeny.nro"},
        {"achievements_mode", "app"},
        {"news", "sdmc:/switch/nextendo.nro"},
        {"news_mode", "app"},
        {"homebrew_mode", "applet"},
        {"host", ""},
    };
    return d;
}

constexpr const char* kHbRecord = "sdmc:/config/SwitchU/splathome_hb.txt"; // "<host hex> <nro path>"

} // namespace

// ------------------------------------------------------------------ app shortcuts

void SplatHomeActivity::loadSplatAppConfig() {
    m_appCfgLoaded = true;
    m_appCfg.clear();
    {
        std::ifstream in(kAppCfgPath);
        std::string line;
        while (in && std::getline(in, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#' || line[0] == ';') continue;
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            m_appCfg[lower(trim(line.substr(0, eq)))] = trim(line.substr(eq + 1));
        }
    }
    int version = 0;
    if (auto it = m_appCfg.find("config_version"); it != m_appCfg.end()) version = std::atoi(it->second.c_str());
    if (version >= kCfgVersion) return;
    // Older file (or none): build 3 wrote "*_mode=applet" for every shortcut. Application mode
    // is the new default for the shortcuts (the applet path is the one that left a black screen),
    // so those lines are moved to app once; paths the user set are kept. Written only here,
    // the first time a shortcut is used, never at boot.
    for (const char* k : {"shop_mode", "sphaira_mode", "achievements_mode", "news_mode"}) {
        auto it = m_appCfg.find(k);
        if (it == m_appCfg.end() || it->second.empty() || lower(it->second) == "applet") m_appCfg[k] = "app";
    }
    for (const auto& [k, v] : cfgDefaults()) {
        if (m_appCfg.find(k) == m_appCfg.end()) m_appCfg[k] = v;
    }
    m_appCfg["config_version"] = std::to_string(kCfgVersion);
    std::error_code ec;
    std::filesystem::create_directories("sdmc:/config/SwitchU", ec);
    const std::string tmp = std::string(kAppCfgPath) + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return;
        out << kDefaultCfgHeader << "config_version=" << kCfgVersion << "\n";
        for (const auto& [k, v] : cfgDefaults()) out << k << "=" << m_appCfg[k] << "\n";
        for (const auto& [k, v] : m_appCfg) { // anything else the user added
            bool known = (k == "config_version");
            for (const auto& d : cfgDefaults()) known = known || (k == d.first);
            if (!known) out << k << "=" << v << "\n";
        }
        out.flush();
        if (!out.good()) { // SD full / read-only: keep the old file, retry next time
            out.close();
            std::filesystem::remove(tmp, ec);
            return;
        }
    }
    std::filesystem::remove(kAppCfgPath, ec);
    std::filesystem::rename(tmp, kAppCfgPath, ec);
}

std::string SplatHomeActivity::resolveSplatApp(const std::string& key) {
    if (!m_appCfgLoaded) loadSplatAppConfig();
    const auto it = m_appCfg.find(key);
    if (it != m_appCfg.end() && !it->second.empty()) {
        const std::string p = normalizeSdPath(it->second);
        if (fileExists(p)) return p;
    }
    for (const auto& def : appDefs()) {
        if (key != def.key) continue;
        for (const char* c : def.candidates) {
            if (fileExists(c)) return c;
        }
        // Search the homebrew list (sdmc:/switch and one folder below) by name / path.
        for (const auto& g : m_nroApps) {
            const std::string hay = lower(g.name) + "|" + lower(g.path);
            for (const auto& group : def.keywords) {
                bool all = true;
                for (const char* w : group) {
                    if (hay.find(w) == std::string::npos) { all = false; break; }
                }
                if (all && fileExists(g.path)) return g.path;
            }
        }
    }
    return {};
}

bool SplatHomeActivity::launchSplatApp(const std::string& key, const std::string& displayName) {
    if (isBusy() || m_launchLatched || m_actionCooldown > 0.f) return false;
    const std::string path = resolveSplatApp(key);
    if (path.empty()) {
        showToast(displayName + " no encontrado. Ruta en config/SwitchU/splathome_apps.ini", true, 4.5f);
        return false;
    }
    std::string mode = "app";
    if (auto it = m_appCfg.find(key + "_mode"); it != m_appCfg.end() && !it->second.empty()) mode = lower(it->second);
#ifdef SWITCHU_MENU
    if (mode != "applet") return launchSplatNroAsApp(path, displayName);
#endif
    cards::Game g;
    g.path = path;
    g.name = displayName;
    g.id = cards::nroId(path);
    g.homebrew = true;
    launchAppletNro(g);
    return true;
}

// The installed game hbloader borrows: the one in the ini (host=), else the first official
// game that isn't running, isn't a physical card and can launch (as CardsNX picks it).
std::uint64_t SplatHomeActivity::splatHostTitleId() const {
    if (auto it = m_appCfg.find("host"); it != m_appCfg.end() && !it->second.empty()) {
        const std::uint64_t id = std::strtoull(it->second.c_str(), nullptr, 16);
        // Only a game that is really installed (a wrong host= would make the launch fail).
        bool installed = m_rawInstalledGames.empty(); // list not read yet: trust the ini
        for (const cards::Game& g : m_rawInstalledGames) installed = installed || (g.id == id && g.path.empty());
        if (id != 0 && installed && !isTitleRunning(id)) return id;
    }
    for (const bool official : {true, false}) {
        for (const cards::Game& g : m_rawInstalledGames) {
            if (g.id == 0 || !g.path.empty() || g.homebrew || g.isXci() || isTitleRunning(g.id)) continue;
            if (official && (g.id >> 56) != 0x01) continue;
            if ((g.id >> 56) == 0x05) continue; // NRO forwarders are homebrew themselves
#ifdef SWITCHU_MENU
            if (g.flags != 0 && (!(g.flags & switchu::ns::AppViewFlag_CanLaunch) || (g.flags & switchu::ns::AppViewFlag_IsGameCard))) continue;
#endif
            return g.id;
        }
    }
    return 0; // the daemon then looks for one itself
}

void SplatHomeActivity::clearSplatHbRecord() {
    std::error_code ec;
    std::filesystem::remove(kHbRecord, ec);
}

bool SplatHomeActivity::launchSplatNroAsApp(const std::string& path, const std::string& displayName) {
#ifdef SWITCHU_MENU
    // Something already open: the same homebrew comes back; anything else closes first
    // (one application at a time, and the homebrew needs that slot).
    if (const std::uint64_t open = runningTitleId()) {
        std::uint64_t recHost = 0;
        std::string recPath;
        {
            std::ifstream in(kHbRecord);
            std::string hex;
            if (in >> hex) recHost = std::strtoull(hex.c_str(), nullptr, 16);
            std::getline(in >> std::ws, recPath);
        }
        if (recHost != 0 && open == recHost && recPath == path) {
            m_opState = OpState::Launching;
            m_launchLatched = true;
            m_nextendoStop.store(true, std::memory_order_relaxed);
            m_audio.play("launch");
            m_launcher.resumeApplication();
            return true;
        }
        const std::string p = path, n = displayName;
        openConfirmClose(open, n, [this, p, n]() { launchSplatNroAsApp(p, n); });
        return false;
    }
    std::error_code ec;
    if (!std::filesystem::exists("sdmc:/switch/SwitchU/bin/hbl/main", ec)) AppletLauncher::prepareHbl();
    if (!std::filesystem::exists("sdmc:/switch/SwitchU/bin/hbl/main", ec)) {
        showToast("Modo aplicacion no disponible (falta atmosphere/hbl.nsp): se abre como applet", true, 4.f);
        cards::Game g;
        g.path = path;
        g.name = displayName;
        g.id = cards::nroId(path);
        g.homebrew = true;
        launchAppletNro(g);
        return true;
    }
    const std::uint64_t host = splatHostTitleId();
    m_opState = OpState::Launching;
    m_launchLatched = true;
    m_nextendoStop.store(true, std::memory_order_relaxed);
    m_audio.play("launch");
    m_audio.fadeOut(160);
    saveViewState();
    {
        char hex[20];
        std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(host));
        std::ofstream(kHbRecord, std::ios::trunc) << hex << ' ' << path << '\n';
    }
    // hbloader takes the host's place (all the memory, like holding R over a game); the daemon
    // falls back to the Album only if no game at all can be borrowed.
    if (!m_launcher.launchNro(path, host, defaultUserUid(), /*applicationOnly=*/false)) {
        m_opState = OpState::Idle;
        m_launchLatched = false;
        m_nextendoStop.store(false, std::memory_order_relaxed);
        clearSplatHbRecord();
        m_audio.setMusicEnabled(m_musicEnabled, 36);
        const std::string why = AppletLauncher::loaderError();
        showToast(why.empty() ? ("No se pudo abrir " + displayName) : why, true, 4.f);
        return false;
    }
    return true;
#else
    (void)path; (void)displayName;
    return false;
#endif
}

// ------------------------------------------------------------------ Greeny

const SplatHomeActivity::GreenyStats& SplatHomeActivity::greenyStats(std::uint64_t tid) {
    GreenyStats& st = m_greeny[tid];
    if (st.readAt > -900.f && m_time - st.readAt < 15.f) return st;
    st = GreenyStats{};
    st.readAt = m_time;
    if (tid == 0) return st;
    std::error_code ec;
    st.installed = std::filesystem::is_directory(kGreenyDir, ec);
    if (!st.installed) return st;
    const std::string hex = tidHex(tid);

    // info/<TID>.txt: [id] sections with points = N
    std::map<std::string, int> pointsById;
    {
        std::ifstream in(std::string(kGreenyDir) + "/info/" + hex + ".txt");
        if (in) {
            st.hasSet = true;
            std::string line, cur;
            while (std::getline(in, line)) {
                line = trim(line);
                if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
                    cur = line.substr(1, line.size() - 2);
                    pointsById[cur] = 0;
                    ++st.total;
                } else if (!cur.empty()) {
                    const auto eq = line.find('=');
                    if (eq != std::string::npos && lower(trim(line.substr(0, eq))) == "points") {
                        pointsById[cur] = std::atoi(trim(line.substr(eq + 1)).c_str());
                    }
                }
            }
        }
    }
    for (const auto& kv : pointsById) st.totalPoints += kv.second;

    // unlocked/<TID>.txt: id|unix_time|verified
    {
        std::ifstream in(std::string(kGreenyDir) + "/unlocked/" + hex + ".txt");
        std::string line;
        while (in && std::getline(in, line)) {
            line = trim(line);
            if (line.empty()) continue;
            const auto bar = line.find('|');
            const std::string id = bar == std::string::npos ? line : line.substr(0, bar);
            ++st.unlocked;
            bool verified = true;
            const auto bar2 = bar == std::string::npos ? std::string::npos : line.find('|', bar + 1);
            if (bar2 != std::string::npos) verified = line.substr(bar2 + 1) != "0";
            const auto pit = pointsById.find(id);
            if (verified && pit != pointsById.end()) st.points += pit->second;
        }
    }
    if (st.total > 0) st.unlocked = std::min(st.unlocked, st.total);
    return st;
}

// ------------------------------------------------------------------ DLC / update / sizes

const SplatHomeActivity::SplatDlcInfo& SplatHomeActivity::splatDlcInfo(const cards::Game& g) {
    const std::uint64_t key = g.id;
    auto it = m_dlcInfo.find(key);
    if (it != m_dlcInfo.end()) return it->second;
    SplatDlcInfo info{};
    if (g.isXci()) {
        info.known = true;
        info.dlcCount = static_cast<int>(g.xciDlcCount);
        info.hasPatch = g.xciHasUpdate;
        info.sizesKnown = g.xciSizeBytes > 0;
        info.appSize = g.xciSizeBytes;
        return m_dlcInfo.emplace(key, info).first->second;
    }
    if (!g.path.empty() || g.id == 0) return m_dlcInfo.emplace(key, info).first->second;
    // Installed title: read in the background, one at a time; "loading" until then.
    static SplatDlcInfo s_loading = [] { SplatDlcInfo l; l.loading = true; return l; }();
    if (!m_infoJob.valid()) {
        const std::uint64_t tid = g.id;
        m_infoJob = std::async(std::launch::async, [tid]() {
            SplatDlcInfo out{};
#ifdef __SWITCH__
            if (R_SUCCEEDED(nsInitialize())) {
                NsApplicationContentMetaStatus list[64] = {};
                s32 n = 0;
                if (R_SUCCEEDED(nsListApplicationContentMetaStatus(tid, 0, list, 64, &n)) && n >= 0 && n <= 64) {
                    out.known = true;
                    out.dlcCount = 0;
                    for (s32 i = 0; i < n; ++i) {
                        if (list[i].meta_type == NcmContentMetaType_AddOnContent) ++out.dlcCount;
                        else if (list[i].meta_type == NcmContentMetaType_Patch) {
                            out.hasPatch = true;
                            out.patchVersion = std::max(out.patchVersion, list[i].version);
                        } else if (list[i].meta_type == NcmContentMetaType_Application && out.storageId < 0) {
                            out.storageId = list[i].storageID;
                        }
                    }
                }
                NsApplicationOccupiedSize occ{};
                if (R_SUCCEEDED(nsCalculateApplicationOccupiedSize(tid, &occ))) {
                    // 4 entries of 0x20 bytes: u8 storage, pad[7], u64 app, u64 patch, u64 add-on content.
                    std::uint64_t a = 0, p = 0, d = 0;
                    for (int e = 0; e < 4; ++e) {
                        std::uint64_t v[3];
                        std::memcpy(v, occ.unk_x0 + e * 0x20 + 8, sizeof(v));
                        a += v[0]; p += v[1]; d += v[2];
                        if (out.storageId < 0 && v[0] > 0) out.storageId = occ.unk_x0[e * 0x20];
                    }
                    constexpr std::uint64_t kSane = 4ull << 40; // 4 TiB
                    if (a < kSane && p < kSane && d < kSane) {
                        out.sizesKnown = true;
                        out.appSize = a; out.patchSize = p; out.aocSize = d;
                    }
                }
                nsExit();
            }
#endif
            return std::make_pair(tid, out);
        });
    }
    return s_loading;
}

void SplatHomeActivity::pollSplatInfoJob() {
    if (m_infoJob.valid() && m_infoJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto res = m_infoJob.get();
        m_dlcInfo[res.first] = res.second;
        app().requestRedraw();
    }
}

int SplatHomeActivity::splatDlcCount(const cards::Game& g) {
    return splatDlcInfo(g).dlcCount;
}

// ------------------------------------------------------------------ News (system / Nextendo news)

namespace {
std::vector<std::string> wrapText(nxui::Font& f, const std::string& text, float maxW, float scale) {
    std::vector<std::string> out;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        const std::string para = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        std::string line;
        std::size_t i = 0;
        while (i < para.size()) {
            std::size_t sp = para.find(' ', i);
            if (sp == std::string::npos) sp = para.size();
            const std::string word = para.substr(i, sp - i);
            const std::string trial = line.empty() ? word : line + " " + word;
            if (!line.empty() && f.measure(trial).x * scale > maxW) {
                out.push_back(line);
                line = word;
            } else {
                line = trial;
            }
            i = sp + 1;
        }
        out.push_back(line);
        if (nl == std::string::npos) break;
        pos = nl + 1;
        if (out.size() > 400) break;
    }
    return out;
}

const nxui::Rect kNewsPanel{90.f, 46.f, 1100.f, 632.f};
constexpr int kNewsRows = 9; // headlines that fit in the left column
// First headline shown so the selected one stays visible (up to 12 articles are loaded).
int newsListTop(int sel, int n) {
    return std::clamp(sel - (kNewsRows - 1), 0, std::max(0, n - kNewsRows));
}
} // namespace

// Reads the console's saved news on a worker thread (news:a IPC, local, ~1 s for a dozen
// articles). askForFresh also asks the system to download news now (its own detached
// thread, at most every 30 min) - only when the user opens News, never at boot.
void SplatHomeActivity::startNewsLoad(bool askForFresh) {
#ifdef SWITCHU_MENU
    if (m_newsJob.valid()) return;
    m_newsJob = std::async(std::launch::async, [askForFresh]() {
        SplatNewsBatch batch;
        if (askForFresh) requestNewsUpdate(1800);
        Result rc = 0;
        std::vector<NewsArticle> raw = loadNewsArticles(rc, 12);
        batch.rc = rc;
        for (auto& a : raw) {
            SplatNewsItem n;
            n.id = a.id;
            n.topic = a.topic;
            n.subject = a.subject.empty() ? a.topic : a.subject;
            n.body = a.footer.empty() ? a.body : a.body + "\n\n" + a.footer;
            if (a.publishedAt > 0) {
                const std::time_t t = static_cast<std::time_t>(a.publishedAt);
                char when[32];
                std::strftime(when, sizeof(when), "%d/%m/%Y", std::localtime(&t));
                n.when = when;
            }
            if (!a.image.empty()) n.picture = std::make_shared<std::vector<std::uint8_t>>(std::move(a.image));
            batch.items.push_back(std::move(n));
        }
        return batch;
    });
#else
    (void)askForFresh;
#endif
}

void SplatHomeActivity::pollNewsJob() {
    if (m_newsJob.valid() && m_newsJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        SplatNewsBatch b = m_newsJob.get();
        m_newsRc = b.rc;
        m_newsLoaded = true;
        m_newsLoadedAt = m_time;
        if (!b.items.empty() || m_news.empty()) {
            m_news = std::move(b.items);
            m_newsSel = std::clamp(m_newsSel, 0, std::max(0, static_cast<int>(m_news.size()) - 1));
        }
        app().requestRedraw();
    }
}

void SplatHomeActivity::ensureNewsTexture(SplatNewsItem& n) {
    if (n.texTried || !n.picture || n.picture->empty()) return;
    n.texTried = true;
    auto tex = std::make_unique<nxui::Texture>();
    if (tex->loadFromMemory(app().gpu(), app().renderer(), n.picture->data(), n.picture->size(), 480))
        n.tex = std::move(tex);
}

void SplatHomeActivity::openNewsReader(int idx) {
    m_newsReaderOpen = true;
    m_newsAnim = 0.f;
    m_newsScroll = 0.f;
    m_repeatDx = m_repeatDy = 0;
    if (!m_news.empty()) m_newsSel = std::clamp(idx, 0, static_cast<int>(m_news.size()) - 1);
    if (m_time - m_newsLoadedAt > 60.f) startNewsLoad(/*askForFresh=*/true);
    m_audio.play("peel_open");
    app().requestRedraw();
}

void SplatHomeActivity::updateNewsReaderInput(float dt) {
    auto& in = app().input();
    using B = nxui::Button;
    m_newsAnim = std::min(1.f, m_newsAnim + dt * 6.f);
    const int n = static_cast<int>(m_news.size());
    if (in.isDown(B::B) || in.isDown(B::Plus) || in.isDown(B::Minus)) {
        m_newsReaderOpen = false;
        m_audio.play("cancel");
        return;
    }
    if (n > 0 && (in.isDown(B::DLeft) || in.isDown(B::LStickL) || in.isDown(B::L))) {
        if (m_newsSel > 0) { --m_newsSel; m_newsScroll = 0.f; m_audio.play("move"); }
    } else if (n > 0 && (in.isDown(B::DRight) || in.isDown(B::LStickR) || in.isDown(B::R))) {
        if (m_newsSel + 1 < n) { ++m_newsSel; m_newsScroll = 0.f; m_audio.play("move"); }
    }
    const bool up = in.isHeld(B::DUp) || in.isHeld(B::LStickU);
    const bool down = in.isHeld(B::DDown) || in.isHeld(B::LStickD);
    if (up) m_newsScroll = std::max(0.f, m_newsScroll - 520.f * dt);
    if (down) m_newsScroll += 520.f * dt;
    if (in.isDown(B::Y)) startNewsLoad(true);
    if (in.touchUp()) {
        const float tx = in.touchX(), ty = in.touchY();
        if (std::abs(ty - in.touchStartY()) > 24.f) {
            m_newsScroll = std::max(0.f, m_newsScroll - (ty - in.touchStartY()));
            return;
        }
        if (!kNewsPanel.contains(tx, ty)) { m_newsReaderOpen = false; m_audio.play("cancel"); return; }
        // the article list on the left
        const int top = newsListTop(m_newsSel, n);
        for (int k = 0; k < kNewsRows && top + k < n; ++k) {
            const nxui::Rect row{kNewsPanel.x + 22.f, kNewsPanel.y + 86.f + k * 58.f, 330.f, 52.f};
            if (row.contains(tx, ty)) { m_newsSel = top + k; m_newsScroll = 0.f; m_audio.play("move"); return; }
        }
    }
}

void SplatHomeActivity::drawNewsReader(nxui::Renderer& r) {
    if (!m_newsReaderOpen) return;
    const float e = 1.f - std::pow(1.f - std::clamp(m_newsAnim, 0.f, 1.f), 3.f);
    const float al = e;
    r.drawRect({0.f, 0.f, 1280.f, 720.f}, nxui::Color(0.10f, 0.04f, 0.18f, 0.32f * al));
    const float lift = (1.f - e) * 28.f;
    const nxui::Rect pnl{kNewsPanel.x, kNewsPanel.y + lift, kNewsPanel.width, kNewsPanel.height};
    drawSoftShadow(r, pnl, 40.f, al, 26.f, 16.f);
    drawGlass(r, pnl, 40.f, mixc(m_bgA, nxui::Color(1.f, 1.f, 1.f, 1.f), 0.55f), al, 1.25f);

    drawSplatText(r, m_bigFont, "Noticias", pnl.x + 40.f, pnl.y + 22.f, nxui::Color(1.f, 1.f, 1.f, al), 0.82f);
    {
        const char* src = "Noticias del sistema (Nextendo con Prelude en modo Nextendo)";
        drawSplatText(r, m_smallFont, src, pnl.x + 210.f, pnl.y + 38.f, nxui::Color(1.f, 1.f, 1.f, 0.80f * al), 0.9f);
    }
    r.drawRect({pnl.x + 36.f, pnl.y + 74.f, pnl.width - 72.f, 1.2f}, nxui::Color(1.f, 1.f, 1.f, 0.5f * al));

    const int n = static_cast<int>(m_news.size());
    if (n == 0) {
        std::string msg;
        if (m_newsJob.valid() && !m_newsLoaded) msg = "Cargando noticias...";
        else if (R_FAILED(m_newsRc)) {
            char b[96];
            std::snprintf(b, sizeof(b), "No se pudieron leer las noticias de la consola (0x%X).", m_newsRc);
            msg = b;
        } else msg = "Aun no hay noticias guardadas en la consola.";
        drawSplatText(r, m_subFont, msg, pnl.x + 44.f, pnl.y + 120.f, nxui::Color(1.f, 1.f, 1.f, al), 1.f);
        drawSplatText(r, m_smallFont,
                      "Con Prelude en modo Nextendo y conexion a Internet llegan en unos minutos.  (Y) Actualizar",
                      pnl.x + 44.f, pnl.y + 160.f, nxui::Color(1.f, 1.f, 1.f, 0.85f * al), 0.95f);
        drawSplatText(r, m_smallFont, "(B) Cerrar", pnl.right() - 140.f, pnl.bottom() - 42.f,
                      nxui::Color(1.f, 1.f, 1.f, 0.9f * al), 0.95f);
        return;
    }

    // Left: headline list (glass rows); right: the article.
    const int top = newsListTop(m_newsSel, n);
    for (int i = top; i < n && i < top + kNewsRows; ++i) {
        const nxui::Rect row{pnl.x + 22.f, pnl.y + 86.f + (i - top) * 58.f, 330.f, 52.f};
        const bool sel = (i == m_newsSel);
        drawGlass(r, row, 16.f, sel ? nxui::Color(1.f, 1.f, 1.f, 1.f) : mixc(m_bgB, nxui::Color(1.f, 1.f, 1.f, 1.f), 0.5f),
                  al * (sel ? 1.f : 0.75f), sel ? 1.6f : 0.8f);
        r.pushClipRect({row.x + 10.f, row.y, row.width - 20.f, row.height});
        drawSplatText(r, m_smallFont, ellipsizeX(m_news[static_cast<std::size_t>(i)].subject, 40), row.x + 14.f, row.y + 6.f,
                      nxui::Color(1.f, 1.f, 1.f, al), 0.92f);
        const auto& it = m_news[static_cast<std::size_t>(i)];
        drawSplatText(r, m_smallFont, ellipsizeX(it.topic + (it.when.empty() ? "" : "  " + it.when), 44),
                      row.x + 14.f, row.y + 28.f, nxui::Color(1.f, 1.f, 1.f, 0.75f * al), 0.78f);
        r.popClipRect();
        if (sel) r.drawRoundedRectOutline(row, nxui::Color(1.f, 1.f, 1.f, al), 16.f, 2.5f);
    }

    SplatNewsItem& it = m_news[static_cast<std::size_t>(std::clamp(m_newsSel, 0, n - 1))];
    ensureNewsTexture(it);
    const nxui::Rect art{pnl.x + 376.f, pnl.y + 86.f, pnl.width - 404.f, pnl.height - 150.f};
    r.pushClipRect(art);
    float y = art.y - m_newsScroll;
    if (it.tex && it.tex->valid() && it.tex->width() > 0) {
        const float w = art.width;
        const float h = std::min(300.f, w * static_cast<float>(it.tex->height()) / static_cast<float>(it.tex->width()));
        r.drawTextureRounded(it.tex.get(), {art.x, y, w, h}, 18.f, nxui::Color(1.f, 1.f, 1.f, al));
        r.drawRoundedRectOutline({art.x, y, w, h}, nxui::Color(1.f, 1.f, 1.f, 0.6f * al), 18.f, 1.2f);
        y += h + 16.f;
    }
    if (it.lines.empty()) it.lines = wrapText(m_subFont, it.body, art.width - 8.f, 0.9f);
    const auto titleLines = wrapText(m_bigFont, it.subject, art.width - 8.f, 0.62f);
    for (const auto& l : titleLines) {
        drawSplatText(r, m_bigFont, l, art.x, y, nxui::Color(1.f, 1.f, 1.f, al), 0.62f);
        y += 30.f;
    }
    drawSplatText(r, m_smallFont, it.topic + (it.when.empty() ? "" : "   " + it.when), art.x, y + 2.f,
                  nxui::Color(1.f, 1.f, 1.f, 0.78f * al), 0.88f);
    y += 34.f;
    const float lineH = 26.f;
    const float textTop = y + m_newsScroll; // content height bookkeeping
    for (const auto& l : it.lines) {
        if (y > art.bottom()) break;
        if (y + lineH > art.y) drawSplatText(r, m_subFont, l, art.x, y, nxui::Color(1.f, 1.f, 1.f, 0.95f * al), 0.9f);
        y += lineH;
    }
    r.popClipRect();
    const float contentH = (textTop - art.y) + it.lines.size() * lineH;
    m_newsScroll = std::min(m_newsScroll, std::max(0.f, contentH - art.height + 20.f));

    const std::string hints = "(Izq/Der) Noticia    (Arriba/Abajo) Leer    (Y) Actualizar    (B) Cerrar";
    const nxui::Vec2 hs = m_smallFont.measure(hints);
    drawSplatText(r, m_smallFont, hints, pnl.right() - 40.f - hs.x * 0.9f, pnl.bottom() - 44.f,
                  nxui::Color(1.f, 1.f, 1.f, 0.9f * al), 0.9f);
}

// ------------------------------------------------------------------ grid modal

void SplatHomeActivity::openSplatGrid(const std::string& title, const std::vector<cards::Game>& items) {
    m_gridTitle = title;
    m_gridItems = items;
    m_gridSel = 0;
    m_gridScroll = 0.f;
    m_gridAnim = 0.f;
    m_gridOpen = true;
    m_repeatDx = m_repeatDy = 0;
    m_artCache.prefetch(m_gridItems, 0, 28);
    m_audio.play("peel_open");
    app().requestRedraw();
}

void SplatHomeActivity::closeSplatGrid() {
    m_gridOpen = false;
    m_audio.play("cancel");
    app().requestRedraw();
}

void SplatHomeActivity::updateSplatGridInput(float dt) {
    auto& in = app().input();
    using B = nxui::Button;
    m_gridAnim = std::min(1.f, m_gridAnim + dt * 6.f);
    const int n = static_cast<int>(m_gridItems.size());

    if (in.isDown(B::B) || in.isDown(B::Plus) || in.isDown(B::Minus)) { closeSplatGrid(); return; }

    int dx = 0, dy = 0;
    const bool lDown = in.isDown(B::DLeft)  || in.isDown(B::LStickL);
    const bool rDown = in.isDown(B::DRight) || in.isDown(B::LStickR);
    const bool uDown = in.isDown(B::DUp)    || in.isDown(B::LStickU);
    const bool dDown = in.isDown(B::DDown)  || in.isDown(B::LStickD);
    const bool lHeld = in.isHeld(B::DLeft)  || in.isHeld(B::LStickL);
    const bool rHeld = in.isHeld(B::DRight) || in.isHeld(B::LStickR);
    const bool uHeld = in.isHeld(B::DUp)    || in.isHeld(B::LStickU);
    const bool dHeld = in.isHeld(B::DDown)  || in.isHeld(B::LStickD);
    if (lDown)      { dx = -1; m_repeatDx = -1; m_repeatDy = 0; m_repeatTimer = 0.30f; }
    else if (rDown) { dx = +1; m_repeatDx = +1; m_repeatDy = 0; m_repeatTimer = 0.30f; }
    else if (uDown) { dy = -1; m_repeatDx = 0; m_repeatDy = -1; m_repeatTimer = 0.30f; }
    else if (dDown) { dy = +1; m_repeatDx = 0; m_repeatDy = +1; m_repeatTimer = 0.30f; }
    else if ((m_repeatDx < 0 && lHeld) || (m_repeatDx > 0 && rHeld) ||
             (m_repeatDy < 0 && uHeld) || (m_repeatDy > 0 && dHeld)) {
        m_repeatTimer -= dt;
        if (m_repeatTimer <= 0.f) { dx = m_repeatDx; dy = m_repeatDy; m_repeatTimer = 0.10f; }
    } else {
        m_repeatDx = m_repeatDy = 0;
    }

    if (n > 0 && (dx != 0 || dy != 0)) {
        int s = m_gridSel;
        if (dx != 0) s = std::clamp(s + dx, 0, n - 1);
        if (dy != 0) {
            const int t = s + dy * kGridCols;
            if (t >= 0 && t < n) s = t;
            else if (dy > 0 && (s / kGridCols) < ((n - 1) / kGridCols)) s = n - 1;
        }
        if (s != m_gridSel) {
            m_gridSel = s;
            m_audio.play("move");
            m_artCache.prefetch(m_gridItems, m_gridSel, 21);
        }
    }
    if ((in.isDown(B::L) || in.isDown(B::R)) && n > 0) {
        m_gridSel = std::clamp(m_gridSel + (in.isDown(B::L) ? -kGridCols * 3 : kGridCols * 3), 0, n - 1);
        m_audio.play("move");
    }

    if (in.isDown(B::A) && n > 0 && m_actionCooldown <= 0.f) {
        const cards::Game g = m_gridItems[static_cast<std::size_t>(m_gridSel)];
        m_gridOpen = false;
        splatLaunchGame(g);
        return;
    }

    if (in.touchUp()) {
        const float tx = in.touchX(), ty = in.touchY();
        if (std::abs(tx - in.touchStartX()) > 24.f || std::abs(ty - in.touchStartY()) > 24.f) {
            // vertical swipe scrolls by rows
            const float dyT = ty - in.touchStartY();
            const int rows = static_cast<int>(std::round(-dyT / (kGridIcon + kGridGapY)));
            if (rows != 0 && n > 0) {
                m_gridSel = std::clamp(m_gridSel + rows * kGridCols, 0, n - 1);
                m_audio.play("move");
            }
            return;
        }
        if (!kGridPanel.contains(tx, ty)) { closeSplatGrid(); return; }
        const float x0 = gridX0();
        for (int i = 0; i < n; ++i) {
            const float x = x0 + (i % kGridCols) * (kGridIcon + kGridGapX);
            const float y = kGridTop + (i / kGridCols) * (kGridIcon + kGridGapY) - m_gridScroll;
            if (y + kGridIcon < kGridTop - 4.f || y > kGridBottom) continue;
            if (nxui::Rect{x, y, kGridIcon, kGridIcon}.contains(tx, ty)) {
                if (i == m_gridSel) {
                    const cards::Game g = m_gridItems[static_cast<std::size_t>(i)];
                    m_gridOpen = false;
                    splatLaunchGame(g);
                } else {
                    m_gridSel = i;
                    m_audio.play("move");
                }
                return;
            }
        }
    }
}

void SplatHomeActivity::drawSplatGrid(nxui::Renderer& r) {
    if (!m_gridOpen) return;
    const float e = 1.f - std::pow(1.f - std::clamp(m_gridAnim, 0.f, 1.f), 3.f);
    const float al = e;
    const int n = static_cast<int>(m_gridItems.size());

    // Dim the HOME behind, then a milky frosted sheet tinted with the Joy-Con colours.
    r.drawRect({0.f, 0.f, 1280.f, 720.f}, nxui::Color(0.12f, 0.05f, 0.20f, 0.30f * al));
    const float lift = (1.f - e) * 30.f;
    const nxui::Rect pnl{kGridPanel.x, kGridPanel.y + lift, kGridPanel.width, kGridPanel.height};
    // Liquid glass sheet tinted with the Joy-Con colours. The colour sweep is drawn as strips that
    // follow the rounded corners (build 3 clipped plain strips to the panel's bounding box, which
    // left square "spikes" sticking out of the four rounded corners).
    const nxui::Color white(1.f, 1.f, 1.f, 1.f);
    const nxui::Color tA = mixc(m_bgA, white, 0.62f);
    const nxui::Color tB = mixc(m_bgB, white, 0.62f);
    drawSoftShadow(r, pnl, 40.f, al, 26.f, 16.f);
    drawGlass(r, pnl, 40.f, mixc(tA, tB, 0.5f), al, 1.1f);
    fillRoundedHGradient(r, pnl, 40.f, nxui::Color(tA.r, tA.g, tA.b, 0.42f * al), nxui::Color(tB.r, tB.g, tB.b, 0.42f * al));
    r.drawRoundedRectOutline(pnl, nxui::Color(1.f, 1.f, 1.f, 0.80f * al), 40.f, 1.6f);

    // Title + count
    const std::string title = ellipsizeX(m_gridTitle, 40) + "  (" + std::to_string(n) + ")";
    drawSplatText(r, m_bigFont, title, pnl.x + 44.f, pnl.y + 24.f, nxui::Color(1.f, 1.f, 1.f, al), 0.82f);
    // small grid glyph at the top right
    for (int i = 0; i < 4; ++i) {
        r.drawRoundedRect({pnl.right() - 70.f + (i % 2) * 14.f, pnl.y + 30.f + (i / 2) * 14.f, 11.f, 11.f},
                          nxui::Color(1.f, 1.f, 1.f, 0.95f * al), 3.f);
    }
    r.drawRect({pnl.x + 40.f, pnl.y + 70.f, pnl.width - 80.f, 1.2f}, nxui::Color(1.f, 1.f, 1.f, 0.55f * al));

    // Keep the focused row in view.
    const float rowStep = kGridIcon + kGridGapY;
    const float viewH = kGridBottom - kGridTop;
    const int rows = (n + kGridCols - 1) / kGridCols;
    const float selTop = (m_gridSel / kGridCols) * rowStep;
    float target = m_gridScroll;
    if (selTop < target) target = selTop;
    if (selTop + kGridIcon > target + viewH) target = selTop + kGridIcon - viewH;
    target = std::clamp(target, 0.f, std::max(0.f, rows * rowStep - kGridGapY - viewH));
    m_gridScroll += (target - m_gridScroll) * (1.f - std::exp(-14.f / 60.f));

    const float x0 = gridX0();
    r.pushClipRect({pnl.x + 8.f, kGridTop - 14.f + lift, pnl.width - 16.f, viewH + 26.f});
    for (int i = 0; i < n; ++i) {
        const float x = x0 + (i % kGridCols) * (kGridIcon + kGridGapX);
        const float y = kGridTop + (i / kGridCols) * rowStep - m_gridScroll + lift;
        if (y > kGridBottom + 20.f || y + kGridIcon < kGridTop - 20.f) continue;
        const bool sel = (i == m_gridSel);
        const float grow = sel ? 1.07f : 1.f;
        const float w = kGridIcon * grow;
        const nxui::Rect rc{x + (kGridIcon - w) * 0.5f, y + (kGridIcon - w) * 0.5f, w, w};
        r.drawRoundedRect({rc.x + 2.f, rc.y + 6.f, rc.width, rc.height}, nxui::Color(0.15f, 0.04f, 0.22f, 0.16f * al), 24.f);
        drawSplatIcon(r, m_gridItems[static_cast<std::size_t>(i)], rc, 24.f, al);
        r.drawRoundedRectOutline(rc, nxui::Color(1.f, 1.f, 1.f, (sel ? 1.f : 0.45f) * al), 24.f, sel ? 4.f : 1.2f);
        if (sel) {
            r.drawRoundedRectOutline({rc.x - 5.f, rc.y - 5.f, rc.width + 10.f, rc.height + 10.f},
                                     nxui::Color(1.f, 1.f, 1.f, 0.45f * al), 28.f, 2.f);
        }
    }
    r.popClipRect();

    // Scroll indicator
    if (rows * rowStep - kGridGapY > viewH + 1.f) {
        const float trackY = kGridTop + lift, trackH = viewH;
        const float total = rows * rowStep - kGridGapY;
        const float thumbH = std::max(40.f, trackH * viewH / total);
        const float thumbY = trackY + (trackH - thumbH) * (m_gridScroll / std::max(1.f, total - viewH));
        r.drawRoundedRect({pnl.right() - 22.f, trackY, 6.f, trackH}, nxui::Color(1.f, 1.f, 1.f, 0.25f * al), 3.f);
        r.drawRoundedRect({pnl.right() - 22.f, thumbY, 6.f, thumbH}, nxui::Color(1.f, 1.f, 1.f, 0.9f * al), 3.f);
    }

    // Footer: focused name + hints (one line, clipped so nothing spills)
    const float fy = pnl.bottom() - 46.f;
    r.drawRect({pnl.x + 40.f, fy - 10.f, pnl.width - 80.f, 1.2f}, nxui::Color(1.f, 1.f, 1.f, 0.45f * al));
    if (n > 0) {
        const cards::Game& g = m_gridItems[static_cast<std::size_t>(std::clamp(m_gridSel, 0, n - 1))];
        r.pushClipRect({pnl.x + 40.f, fy - 6.f, pnl.width - 380.f, 36.f});
        drawSplatText(r, m_subFont, ellipsizeX(g.name.empty() ? std::string("(sin nombre)") : g.name, 56),
                      pnl.x + 44.f, fy, nxui::Color(1.f, 1.f, 1.f, al), 0.95f);
        r.popClipRect();
    } else {
        drawSplatText(r, m_subFont, "Carpeta vacia", pnl.x + 44.f, fy, nxui::Color(1.f, 1.f, 1.f, al), 0.95f);
    }
    const std::string hints = "(A) Abrir    (B) Cerrar    L/R Pagina";
    const nxui::Vec2 hs = m_smallFont.measure(hints);
    drawSplatText(r, m_smallFont, hints, pnl.right() - 44.f - hs.x * 0.95f, fy + 3.f,
                  nxui::Color(1.f, 1.f, 1.f, 0.92f * al), 0.95f);
}

} // namespace splathome
