// SplatHome extras: configurable homebrew shortcuts (Prelude/Nextendo, Bacan Shop, Greeny, Sphaira),
// Greeny achievement stats, DLC/update info, Joy-Con rail state and the full-screen frosted grid.
#include "SplatHomeActivity.hpp"

#include <nxui/Application.hpp>
#include <nxui/core/Input.hpp>

#ifdef __SWITCH__
#include <switch.h>
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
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

const char* kDefaultCfg =
    "# SplatHome-NX: atajos a homebrew. Si tienes la app en otra carpeta, pon aqui su ruta.\n"
    "# Deja una linea vacia (news=) para buscarla sola en sdmc:/switch.\n"
    "# *_mode = applet (por defecto, se abre como applet) o app (modo aplicacion con un juego).\n"
    "#\n"
    "# Barra lateral > Noticias: Prelude de Nextendo Network (nextendo.nro)\n"
    "news=sdmc:/switch/nextendo.nro\n"
    "news_mode=applet\n"
    "# Barra lateral > Tienda: Bacan Shop (Oh! Que Bacan)\n"
    "shop=sdmc:/switch/Bacan-Shop.nro\n"
    "shop_mode=applet\n"
    "# Panel del juego > Achievements: Greeny (github.com/JhondyDario/Greeny)\n"
    "achievements=sdmc:/switch/greeny.nro\n"
    "achievements_mode=applet\n"
    "# Barra lateral > Sphaira (en lugar del Album)\n"
    "sphaira=sdmc:/switch/SwitchU/bin/sphaira.nro\n"
    "sphaira_mode=applet\n";

} // namespace

// ------------------------------------------------------------------ app shortcuts

void SplatHomeActivity::loadSplatAppConfig() {
    m_appCfgLoaded = true;
    m_appCfg.clear();
    std::ifstream in(kAppCfgPath);
    if (!in) {
        std::error_code ec;
        std::filesystem::create_directories("sdmc:/config/SwitchU", ec);
        std::ofstream out(kAppCfgPath, std::ios::trunc);
        if (out) out << kDefaultCfg;
        in.open(kAppCfgPath);
        if (!in) return;
    }
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        m_appCfg[lower(trim(line.substr(0, eq)))] = trim(line.substr(eq + 1));
    }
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
    if (isBusy() || m_actionCooldown > 0.f) return false;
    const std::string path = resolveSplatApp(key);
    if (path.empty()) {
        showToast(displayName + " no encontrado. Ruta en config/SwitchU/splathome_apps.ini", true, 4.5f);
        return false;
    }
    std::string mode = "applet";
    const auto it = m_appCfg.find(key + "_mode");
    if (it != m_appCfg.end()) mode = lower(it->second);
#ifdef SWITCHU_MENU
    if (mode == "app" || mode == "application") {
        m_nextendoStop.store(true, std::memory_order_relaxed);
        m_audio.play("launch");
        m_audio.fadeOut(160);
        saveViewState();
        if (!m_launcher.launchNro(path)) {
            m_nextendoStop.store(false, std::memory_order_relaxed);
            showToast("No se pudo abrir " + displayName, true);
            return false;
        }
        return true;
    }
#endif
    cards::Game g;
    g.path = path;
    g.name = displayName;
    g.id = cards::nroId(path);
    g.homebrew = true;
    launchAppletNro(g);
    return true;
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
    } else if (g.path.empty() && g.id != 0) {
#ifdef __SWITCH__
        if (R_SUCCEEDED(nsInitialize())) {
            NsApplicationContentMetaStatus list[64] = {};
            s32 n = 0;
            if (R_SUCCEEDED(nsListApplicationContentMetaStatus(g.id, 0, list, 64, &n)) && n >= 0 && n <= 64) {
                info.known = true;
                info.dlcCount = 0;
                for (s32 i = 0; i < n; ++i) {
                    if (list[i].meta_type == NcmContentMetaType_AddOnContent) ++info.dlcCount;
                    else if (list[i].meta_type == NcmContentMetaType_Patch) {
                        info.hasPatch = true;
                        info.patchVersion = std::max(info.patchVersion, list[i].version);
                    }
                }
            }
            NsApplicationOccupiedSize occ{};
            if (R_SUCCEEDED(nsCalculateApplicationOccupiedSize(g.id, &occ))) {
                // 4 entries of 0x20 bytes: u8 storage, pad[7], u64 app, u64 patch, u64 add-on content.
                std::uint64_t a = 0, p = 0, d = 0;
                for (int e = 0; e < 4; ++e) {
                    std::uint64_t v[3];
                    std::memcpy(v, occ.unk_x0 + e * 0x20 + 8, sizeof(v));
                    a += v[0]; p += v[1]; d += v[2];
                }
                constexpr std::uint64_t kSane = 4ull << 40; // 4 TiB
                if (a < kSane && p < kSane && d < kSane) {
                    info.sizesKnown = true;
                    info.appSize = a; info.patchSize = p; info.aocSize = d;
                }
            }
            nsExit();
        }
#endif
    }
    return m_dlcInfo.emplace(key, info).first->second;
}

int SplatHomeActivity::splatDlcCount(const cards::Game& g) {
    return splatDlcInfo(g).dlcCount;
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
    auto mixc = [](const nxui::Color& a, const nxui::Color& b, float t) {
        return nxui::Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1.f);
    };
    const nxui::Color white(1.f, 1.f, 1.f, 1.f);
    const nxui::Color tA = mixc(m_bgA, white, 0.62f);
    const nxui::Color tB = mixc(m_bgB, white, 0.62f);
    r.drawRoundedRect({pnl.x + 4.f, pnl.y + 12.f, pnl.width, pnl.height}, nxui::Color(0.10f, 0.03f, 0.16f, 0.18f * al), 40.f);
    r.drawRoundedRect(pnl, nxui::Color(tA.r, tA.g, tA.b, 0.78f * al), 40.f);
    r.pushClipRect(pnl);
    constexpr int kStrips = 24;
    for (int i = 0; i < kStrips; ++i) {
        const float t = static_cast<float>(i) / (kStrips - 1);
        const nxui::Color c = mixc(tA, tB, t);
        r.drawRect({pnl.x + pnl.width * i / kStrips, pnl.y, pnl.width / kStrips + 1.f, pnl.height},
                   nxui::Color(c.r, c.g, c.b, 0.55f * al));
    }
    r.popClipRect();
    r.drawRoundedRect(pnl, nxui::Color(1.f, 1.f, 1.f, 0.20f * al), 40.f);
    r.drawGradientRect({pnl.x + 30.f, pnl.y + 2.f, pnl.width - 60.f, 50.f},
                       nxui::Color(1.f, 1.f, 1.f, 0.22f * al), nxui::Color(1.f, 1.f, 1.f, 0.f));
    r.drawRoundedRectOutline(pnl, nxui::Color(1.f, 1.f, 1.f, 0.85f * al), 40.f, 2.f);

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
