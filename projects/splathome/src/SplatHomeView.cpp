// SplatHome: concept-art style HOME layout for HomeNX/SwitchU (forked from the PS Vita activity).
// Layout is authored in 1280x720 logical units; nxui scales it to the 1080p framebuffer.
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
#include <ctime>
#include <map>
#include <string>
#include <unordered_set>

namespace splathome {
namespace {

// ---- Layout (1280x720 logical), matched to the concept image ----
// Sidebar: a tall frosted pill attached flush to the left screen edge (its left side is off-screen).
const nxui::Rect kSidebar{-44.f, 104.f, 124.f, 516.f};
constexpr float kSideCx = 40.f;
constexpr float kSideIconY0 = 150.f;
constexpr float kSideIconStep = 71.f;
// Tall "Playing" card: drawn ON TOP of the game panel, overlapping its top edge.
const nxui::Rect kPlayCard{150.f, 34.f, 196.f, 300.f};
constexpr float kRowX = 372.f;
constexpr float kRowY = 112.f;
constexpr float kRowIcon = 172.f;
constexpr float kRowGap = 18.f;
constexpr float kRowViewRight = 1262.f;
const nxui::Rect kGamePanel{120.f, 314.f, 676.f, 362.f};
const nxui::Rect kFolderPanel{812.f, 314.f, 444.f, 362.f};
constexpr float kFolderX = 830.f;
constexpr float kFolderY = 336.f;
constexpr float kFolderW = 140.f;
constexpr float kFolderH = 146.f;
constexpr float kFolderGapX = 16.f;
constexpr float kFolderGapY = 18.f;
const nxui::Rect kScrollStrip{1170.f, 334.f, 70.f, 322.f};

bool sameUidLocal(AccountUid a, AccountUid b) {
    return a.uid[0] == b.uid[0] && a.uid[1] == b.uid[1];
}

nxui::Color mixc(const nxui::Color& a, const nxui::Color& b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

nxui::Color pastel(const nxui::Color& c) {
    return mixc(c, nxui::Color(1.f, 1.f, 1.f, 1.f), 0.45f);
}

#ifdef __SWITCH__
nxui::Color fromNpadRgba(u32 v) {
    // HidNpadControllerColor.main is RGBA8 in byte order R,G,B,(A).
    return {static_cast<float>(v & 0xFF) / 255.f,
            static_cast<float>((v >> 8) & 0xFF) / 255.f,
            static_cast<float>((v >> 16) & 0xFF) / 255.f, 1.f};
}
#endif

std::string ellipsize(const std::string& s, std::size_t maxChars) {
    if (s.size() <= maxChars) return s;
    std::size_t cut = maxChars > 3 ? maxChars - 3 : maxChars;
    // do not cut in the middle of a UTF-8 sequence
    while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
    return s.substr(0, cut) + "...";
}

float approach(float cur, float target, float rate, float dt) {
    const float k = 1.f - std::exp(-rate * dt);
    return cur + (target - cur) * k;
}

std::uint64_t gameTid(const cards::Game& g) {
    return g.isXci() ? g.xciTitleId : g.id;
}

} // namespace

// ------------------------------------------------------------------ model

void SplatHomeActivity::rebuildSplatModel() {
    std::uint64_t prevId = 0;
    if (!m_row.empty()) {
        prevId = m_row[static_cast<std::size_t>(std::clamp(m_rowSel, 0, static_cast<int>(m_row.size()) - 1))].id;
    }

    std::vector<cards::Game> games = m_installedApps;
    std::stable_sort(games.begin(), games.end(), [](const cards::Game& a, const cards::Game& b) {
        return a.lastPlayed > b.lastPlayed; // most recent first (0 = never: keeps the system order)
    });
    for (const auto& x : m_xciGames) games.push_back(x);

    // The running game (or the most recent one) leads the row as the tall "Playing" card.
    const std::uint64_t running = runningTitleId();
    if (running != 0) {
        for (std::size_t i = 0; i < games.size(); ++i) {
            if (games[i].path.empty() && gameTid(games[i]) == running) {
                if (i != 0) {
                    cards::Game g = games[i];
                    games.erase(games.begin() + static_cast<long>(i));
                    games.insert(games.begin(), std::move(g));
                }
                break;
            }
        }
    }
    m_row = std::move(games);

    m_rowSel = 0;
    if (prevId != 0) {
        for (std::size_t i = 0; i < m_row.size(); ++i) {
            if (m_row[i].id == prevId) { m_rowSel = static_cast<int>(i); break; }
        }
    }
    if (m_rowSel >= static_cast<int>(m_row.size())) m_rowSel = 0;

    // Folders: automatic groups (no user-made folders yet).
    m_folders.clear();
    if (!m_row.empty()) m_folders.push_back({"Todos los juegos", m_row});
    if (!m_xciGames.empty()) m_folders.push_back({"Cartuchos XCI", m_xciGames});
    if (!m_nroApps.empty()) m_folders.push_back({"Homebrew", m_nroApps});

    std::map<std::string, std::vector<cards::Game>> byPublisher;
    for (const auto& g : m_installedApps) {
        if (!g.author.empty()) byPublisher[g.author].push_back(g);
    }
    std::vector<std::pair<std::string, std::vector<cards::Game>>> pubs;
    for (auto& kv : byPublisher) {
        if (kv.second.size() >= 2) pubs.push_back({kv.first, kv.second});
    }
    std::stable_sort(pubs.begin(), pubs.end(), [](const auto& a, const auto& b) {
        return a.second.size() > b.second.size();
    });
    for (auto& p : pubs) {
        if (m_folders.size() >= 12) break;
        m_folders.push_back({p.first, std::move(p.second)});
    }
    if (pubs.empty() && m_installedApps.size() >= 4) {
        // No publisher info: alphabetical groups.
        const char* names[4] = {"0-9 / A-F", "G-L", "M-R", "S-Z"};
        std::vector<cards::Game> buckets[4];
        for (const auto& g : m_installedApps) {
            const char c = g.name.empty() ? '0'
                : static_cast<char>(std::toupper(static_cast<unsigned char>(g.name[0])));
            int b = 0;
            if (c >= 'G' && c <= 'L') b = 1;
            else if (c >= 'M' && c <= 'R') b = 2;
            else if (c >= 'S' && c <= 'Z') b = 3;
            buckets[b].push_back(g);
        }
        for (int b = 0; b < 4; ++b) {
            if (!buckets[b].empty() && m_folders.size() < 12) m_folders.push_back({names[b], buckets[b]});
        }
    }
    if (m_folderSel >= static_cast<int>(m_folders.size())) m_folderSel = 0;
    if (m_region == Region::Folders && m_folders.empty()) m_region = Region::Row;
}

const cards::Game* SplatHomeActivity::splatFocusedGame() const {
    if (m_row.empty()) return nullptr;
    const int idx = std::clamp(m_rowSel, 0, static_cast<int>(m_row.size()) - 1);
    return &m_row[static_cast<std::size_t>(idx)];
}

void SplatHomeActivity::prefetchSplatArt() {
    if (!m_row.empty()) m_artCache.prefetch(m_row, m_rowSel, 14);
    // First 4 icons of the visible folders (mini grids).
    const int firstRow = std::max(0, static_cast<int>(std::floor(m_folderScroll)));
    for (int f = firstRow * 2; f < static_cast<int>(m_folders.size()) && f < firstRow * 2 + 6; ++f) {
        const auto& games = m_folders[static_cast<std::size_t>(f)].games;
        if (games.empty()) continue;
        std::vector<cards::Game> head(games.begin(), games.begin() + std::min<std::size_t>(4, games.size()));
        m_artCache.prefetch(head, 0, 4);
    }
}

void SplatHomeActivity::updateJoyconColors(float dt) {
    m_joyTimer += dt;
    if (m_joyTimer >= 0.4f) {   // polled ~2.5x per second so attach / detach shows up live
        m_joyTimer = 0.f;
#ifdef __SWITCH__
        if (hidGetSharedmemAddr() != nullptr) {
            const nxui::Color defL(0.176f, 0.271f, 0.910f, 1.f), defR(0.784f, 0.941f, 0.f, 1.f);
            int lState = 0, rState = 0;
            bool gotL = false, gotR = false;
            nxui::Color newL = m_joyLeft, newR = m_joyRight;

            // On the rails: the handheld npad reports HandheldLeft / HandheldRight devices.
            const u32 hh = hidGetNpadDeviceType(HidNpadIdType_Handheld);
            if (hh & (HidDeviceTypeBits_HandheldLeft | HidDeviceTypeBits_HandheldRight)) {
                HidNpadControllerColor cl{}, cr{};
                const bool ok = R_SUCCEEDED(hidGetNpadControllerColorSplit(HidNpadIdType_Handheld, &cl, &cr));
                if (hh & HidDeviceTypeBits_HandheldLeft) {
                    lState = 1;
                    if (ok && cl.main) { newL = fromNpadRgba(cl.main); gotL = true; }
                }
                if (hh & HidDeviceTypeBits_HandheldRight) {
                    rState = 1;
                    if (ok && cr.main) { newR = fromNpadRgba(cr.main); gotR = true; }
                }
            }
            // Detached (wireless): dual or single Joy-Con on player npads.
            const HidNpadIdType players[4] = {HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3, HidNpadIdType_No4};
            for (const HidNpadIdType id : players) {
                const u32 dtp = hidGetNpadDeviceType(id);
                const bool hasL = (dtp & HidDeviceTypeBits_JoyLeft) != 0;
                const bool hasR = (dtp & HidDeviceTypeBits_JoyRight) != 0;
                if (!hasL && !hasR) continue;
                HidNpadControllerColor cl{}, cr{};
                if (hasL && hasR && R_SUCCEEDED(hidGetNpadControllerColorSplit(id, &cl, &cr))) {
                    if (lState == 0) { lState = 2; if (cl.main) { newL = fromNpadRgba(cl.main); gotL = true; } }
                    if (rState == 0) { rState = 2; if (cr.main) { newR = fromNpadRgba(cr.main); gotR = true; } }
                } else {
                    HidNpadControllerColor single{};
                    const bool ok = R_SUCCEEDED(hidGetNpadControllerColorSingle(id, &single)) && single.main;
                    if (hasL && lState == 0) { lState = 2; if (ok) { newL = fromNpadRgba(single.main); gotL = true; } }
                    if (hasR && rState == 0) { rState = 2; if (ok) { newR = fromNpadRgba(single.main); gotR = true; } }
                }
            }
            // Fallback (device types unavailable): old colour probe, assumed on the rails.
            if (lState == 0 && rState == 0) {
                const HidNpadIdType ids[2] = {HidNpadIdType_Handheld, HidNpadIdType_No1};
                for (const HidNpadIdType id : ids) {
                    HidNpadControllerColor left{}, right{};
                    if (R_SUCCEEDED(hidGetNpadControllerColorSplit(id, &left, &right)) &&
                        (left.main != 0 || right.main != 0)) {
                        const int st = (hidGetNpadStyleSet(id) != 0) ? (id == HidNpadIdType_Handheld ? 1 : 2) : 0;
                        if (left.main)  { newL = fromNpadRgba(left.main);  gotL = true; lState = st; }
                        if (right.main) { newR = fromNpadRgba(right.main); gotR = true; rState = st; }
                        break;
                    }
                }
            }
            m_joyLeftState = lState;
            m_joyRightState = rState;
            // Background keeps the last known colours; defaults only before any Joy-Con was ever seen.
            if (gotL) m_joyLeft = newL;
            if (gotR) m_joyRight = newR;
            if (!gotL && !gotR && lState == 0 && rState == 0 && m_time < 2.f) {
                m_joyLeft = defL;
                m_joyRight = defR;
            }
        }
#endif
    }
    // Smooth colour changes (e.g. swapping Joy-Con).
    const float k = 1.f - std::exp(-3.f * std::min(dt, 0.1f));
    m_bgA = mixc(m_bgA, m_joyLeft, k);
    m_bgB = mixc(m_bgB, m_joyRight, k);
}

// ------------------------------------------------------------------ actions

void SplatHomeActivity::splatLaunchGame(const cards::Game& g) {
    if (isBusy() || m_actionCooldown > 0.f) return;
    if (g.isXci()) {
        if (m_xci.isMounted(g)) launchMountedCartridge(g);
        else beginMount(g);
    } else if (!g.path.empty()) {
        // Homebrew tiles: applet by default; homebrew_mode=app in splathome_apps.ini opens them
        // in application mode like the sidebar shortcuts.
        if (!m_appCfgLoaded) loadSplatAppConfig();
        const auto it = m_appCfg.find("homebrew_mode");
        if (it != m_appCfg.end() && (it->second == "app" || it->second == "application"))
            launchSplatNroAsApp(g.path, g.name);
        else
            launchAppletNro(g);
    } else {
        launchInstalledApp(g, /*titleOverride=*/false);
    }
}

void SplatHomeActivity::splatActivateSidebar(int idx) {
    m_audio.play("select");
    switch (idx) {
        case 0:
            openUserPicker("Perfil predeterminado", [this](AccountUid uid) {
                m_selectedUid = uid;
                for (const auto& u : m_users) {
                    if (sameUidLocal(u.uid, uid)) { m_selectedUserName = u.name; break; }
                }
                saveSelectedUserPreference(uid);
                showToast("Perfil activo: " + m_selectedUserName);
            });
            break;
        case 1:  // News: the console's own news (Nextendo's with Prelude in Nextendo mode); no Prelude
            startNewsLoad(false);
            openNewsReader(0);
            break;
        case 2:  // Shop: Bacan Shop homebrew (the Nintendo eShop does not work on emuMMC)
            launchSplatApp("shop", "Bacan Shop");
            break;
        case 3:  // Sphaira, in application mode by default (replaces the Album entry)
            launchSplatApp("sphaira", "Sphaira");
            break;
        case 4:
            launchControllerSync();
            break;
        case 5:
            openConsoleSettings();
            break;
        case 6:
            openPowerMenu();
            break;
        default:
            break;
    }
}

void SplatHomeActivity::openPowerMenu() {
    m_overlayTitle = "Opciones de energia";
    m_overlayItems.clear();
#ifdef SWITCHU_MENU
    m_overlayItems.push_back({"Suspender consola", [this]() { closeOverlay(); m_launcher.enterSleep(); }, false});
    m_overlayItems.push_back({"Reiniciar consola", [this]() { closeOverlay(); m_launcher.reboot(); }, false});
    m_overlayItems.push_back({"Apagar consola", [this]() { closeOverlay(); m_launcher.shutdown(); }, true});
#endif
    m_overlayItems.push_back({"Mas opciones...", [this]() { closeOverlay(); openQuickMenu(); }, false});
    m_overlayItems.push_back({"Cancelar", [this]() { closeOverlay(); }, false});
    m_overlaySel = 0;
    m_overlayOpen = true;
    m_audio.play("peel_open");
}

void SplatHomeActivity::splatOpenFolder(int idx) {
    if (idx < 0 || idx >= static_cast<int>(m_folders.size())) return;
    const SplatFolder& f = m_folders[static_cast<std::size_t>(idx)];
    openSplatGrid(f.name, f.games);
}

// ------------------------------------------------------------------ input

void SplatHomeActivity::updateSplatInput(float dt) {
    auto& in = app().input();
    using B = nxui::Button;

    const int rowN = static_cast<int>(m_row.size());
    const int folderN = static_cast<int>(m_folders.size());

    // Directional input with repeat (d-pad or stick).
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
        if (m_repeatTimer <= 0.f) { dx = m_repeatDx; dy = m_repeatDy; m_repeatTimer = 0.11f; }
    } else {
        m_repeatDx = 0;
        m_repeatDy = 0;
    }

    auto moved = [this]() { m_audio.play("move"); app().requestRedraw(); };

    if (dx != 0 || dy != 0) {
        switch (m_region) {
            case Region::Sidebar:
                if (dy != 0) {
                    const int n = std::clamp(m_sideSel + dy, 0, kSideCount - 1);
                    if (n != m_sideSel) { m_sideSel = n; moved(); }
                } else if (dx > 0 && rowN > 0) {
                    m_region = Region::Row; moved();
                }
                break;
            case Region::Row:
                if (dx != 0 && rowN > 0) {
                    const int n = m_rowSel + dx;
                    if (n < 0) { m_region = Region::Sidebar; moved(); }
                    else if (n < rowN) { m_rowSel = n; moved(); }
                } else if (dy > 0) {
                    if (rowN > 0) { m_region = Region::Panel; m_panelTab = 0; moved(); }
                    else if (folderN > 0) { m_region = Region::Folders; moved(); }
                }
                break;
            case Region::Panel:
                if (dy < 0) {
                    if (m_panelTab > 0) { --m_panelTab; moved(); }
                    else { m_region = Region::Row; moved(); }
                } else if (dy > 0) {
                    if (m_panelTab < 2) { ++m_panelTab; moved(); }
                } else if (dx < 0) {
                    m_region = Region::Sidebar; moved();
                } else if (dx > 0 && folderN > 0) {
                    m_region = Region::Folders; m_folderSel = std::clamp(m_folderSel, 0, folderN - 1); moved();
                }
                break;
            case Region::Folders: {
                const int col = m_folderSel % 2;
                if (dx < 0) {
                    if (col == 0) { m_region = rowN > 0 ? Region::Panel : Region::Sidebar; moved(); }
                    else { --m_folderSel; moved(); }
                } else if (dx > 0) {
                    if (col == 0 && m_folderSel + 1 < folderN) { ++m_folderSel; moved(); }
                } else if (dy < 0) {
                    if (m_folderSel >= 2) { m_folderSel -= 2; moved(); }
                    else if (rowN > 0) { m_region = Region::Row; moved(); }
                } else if (dy > 0) {
                    if (m_folderSel + 2 < folderN) { m_folderSel += 2; moved(); }
                    else if (m_folderSel / 2 < (folderN - 1) / 2) { m_folderSel = folderN - 1; moved(); }
                }
                break;
            }
        }
    }

    // L / R: jump through the game row.
    if ((in.isDown(B::L) || in.isDown(B::R)) && rowN > 0) {
        const int n = std::clamp(m_rowSel + (in.isDown(B::L) ? -4 : 4), 0, rowN - 1);
        if (n != m_rowSel) { m_rowSel = n; m_region = Region::Row; moved(); }
    }

    if (in.isDown(B::A) && m_actionCooldown <= 0.f) {
        switch (m_region) {
            case Region::Sidebar: splatActivateSidebar(m_sideSel); break;
            case Region::Row:
                if (const cards::Game* g = splatFocusedGame()) splatLaunchGame(*g);
                break;
            case Region::Panel:
                if (m_panelTab == 0) launchSplatApp("achievements", "Greeny");
                else if (m_panelTab == 1) { startNewsLoad(false); openNewsReader(0); }
                else if (const cards::Game* g = splatFocusedGame()) splatLaunchGame(*g);
                break;
            case Region::Folders: splatOpenFolder(m_folderSel); break;
        }
        return;
    }

    if (in.isDown(B::X)) {
        // Close the running software (focused one first, else whatever is open).
        if (const cards::Game* g = splatFocusedGame()) {
            const std::uint64_t tid = gameTid(*g);
            if (tid != 0 && g->path.empty() && isTitleRunning(tid)) {
                openConfirmCloseOnly(tid, g->name);
                return;
            }
        }
        if (const std::uint64_t open = runningTitleId()) {
            std::string name = "el juego abierto";
            for (const auto& g : m_row) {
                if (g.path.empty() && gameTid(g) == open) { name = g.name; break; }
            }
            openConfirmCloseOnly(open, name);
        } else {
            showToast("No hay ningun programa abierto");
        }
        return;
    }

    if (in.isDown(B::Y)) {
        startXciScan(true);
        startInstalledRefresh();
        m_audio.play("select");
        showToast("Actualizando la lista de juegos...");
        return;
    }

    if (in.isDown(B::B) && m_actionCooldown <= 0.f) {
        if (m_region != Region::Row && rowN > 0) {
            m_region = Region::Row;
            m_audio.play("cancel");
        } else if (const cards::Game* g = splatFocusedGame(); g && g->isXci() && m_xci.isMounted(*g)) {
            beginEject();
        }
        return;
    }

    if (in.isDown(B::Plus) || in.isDown(B::Minus)) {
        openQuickMenu();
        return;
    }

    // Touch: tap the sidebar, the playing card, a game icon or a folder.
    if (in.touchUp()) {
        const float tx = in.touchX(), ty = in.touchY();
        if (std::abs(in.touchX() - in.touchStartX()) > 24.f || std::abs(ty - in.touchStartY()) > 24.f) return;
        for (int i = 0; i < kSideCount; ++i) {
            const float cy = kSideIconY0 + i * kSideIconStep;
            if (tx < kSidebar.right() + 4.f && std::abs(ty - cy) < 32.f) {
                m_region = Region::Sidebar;
                m_sideSel = i;
                splatActivateSidebar(i);
                return;
            }
        }
        if (rowN > 0 && kPlayCard.contains(tx, ty)) {
            if (m_rowSel == 0 && m_region == Region::Row) splatLaunchGame(m_row[0]);
            else { m_rowSel = 0; m_region = Region::Row; moved(); }
            return;
        }
        if (ty >= kRowY && ty <= kRowY + kRowIcon && tx >= kRowX) {
            const int i = 1 + static_cast<int>((tx - kRowX + m_rowScroll) / (kRowIcon + kRowGap));
            if (i >= 1 && i < rowN) {
                if (i == m_rowSel && m_region == Region::Row) splatLaunchGame(m_row[static_cast<std::size_t>(i)]);
                else { m_rowSel = i; m_region = Region::Row; moved(); }
            }
            return;
        }
        for (int f = 0; f < folderN; ++f) {
            const float fx = kFolderX + (f % 2) * (kFolderW + kFolderGapX);
            const float fy = kFolderY + (f / 2 - m_folderScroll) * (kFolderH + kFolderGapY);
            if (fy < kFolderPanel.y - 10.f || fy + kFolderH > kFolderPanel.bottom() + 10.f) continue;
            if (nxui::Rect{fx, fy, kFolderW, kFolderH}.contains(tx, ty)) {
                if (f == m_folderSel && m_region == Region::Folders) splatOpenFolder(f);
                else { m_folderSel = f; m_region = Region::Folders; moved(); }
                return;
            }
        }
        if (rowN > 0 && kGamePanel.contains(tx, ty)) {
            // Tabs (left column) select; tiles (right) open what the tab is about.
            if (tx < 400.f) {
                for (int i = 0; i < 3; ++i) {
                    const float y = 404.f + i * 34.f;
                    if (ty >= y - 6.f && ty <= y + 28.f) {
                        m_region = Region::Panel;
                        if (m_panelTab != i) { m_panelTab = i; moved(); }
                        return;
                    }
                }
            } else if (ty > 392.f) {
                m_region = Region::Panel;
                if (m_panelTab == 0) launchSplatApp("achievements", "Greeny");
                else if (m_panelTab == 1) {
                    const int tile = (tx >= 600.f ? 1 : 0) + (ty >= 526.f ? 2 : 0);
                    openNewsReader(tile);
                }
                return;
            }
        }
        if (kScrollStrip.contains(tx, ty) && ty > kScrollStrip.y + 80.f && ty < kScrollStrip.bottom() - 80.f) {
            // Grid button: everything (games, apps and homebrew) in one frosted grid.
            std::vector<cards::Game> all = m_row;
            all.insert(all.end(), m_nroApps.begin(), m_nroApps.end());
            openSplatGrid("Todo", all);
            return;
        }
        if (kScrollStrip.contains(tx, ty) && folderN > 0) {
            if (ty < kScrollStrip.y + 70.f) m_folderSel = std::max(0, m_folderSel - 2);
            else if (ty > kScrollStrip.bottom() - 70.f) m_folderSel = std::min(folderN - 1, m_folderSel + 2);
            m_region = Region::Folders;
            moved();
        }
    }
}

// ------------------------------------------------------------------ drawing helpers

void SplatHomeActivity::drawSplatText(nxui::Renderer& r, nxui::Font& f, const std::string& s, float x, float y,
                                      const nxui::Color& c, float scale) {
    if (s.empty()) return;
    r.drawText(s, {x + 1.f, y + 1.5f}, &f, nxui::Color(0.12f, 0.05f, 0.20f, 0.22f * c.a), scale);
    r.drawText(s, {x, y}, &f, c, scale);
}

nxui::Color SplatHomeActivity::backgroundAt(float x, float y) const {
    // Same gradient drawSplatBackground paints (without the faint blooms).
    const nxui::Color a = pastel(m_bgA);
    const nxui::Color b = pastel(m_bgB);
    const nxui::Color mid = mixc(mixc(a, b, 0.5f), nxui::Color(1.f, 0.78f, 0.90f, 1.f), 0.18f);
    const float t = std::clamp((x / 1280.f) * 0.68f + (y / 720.f) * 0.32f, 0.f, 1.f);
    return t < 0.5f ? mixc(a, mid, t * 2.f) : mixc(mid, b, (t - 0.5f) * 2.f);
}

void SplatHomeActivity::drawSoftShadow(nxui::Renderer& r, const nxui::Rect& rc, float radius, float alpha,
                                       float spread, float offsetY) {
    // A real soft drop shadow: many faint, growing rounded layers. Where more layers overlap
    // (next to the card) it is darker, fading linearly to nothing `spread` px away - no hard
    // dark band like build 3's four heavy layers.
    constexpr int kLayers = 12;
    for (int i = kLayers - 1; i >= 0; --i) {
        const float t = static_cast<float>(i + 1) / kLayers;
        const float g = spread * t;
        r.drawRoundedRect({rc.x - g, rc.y - g * 0.7f + offsetY * (0.55f + 0.45f * t), rc.width + g * 2.f,
                           rc.height + g * 1.7f},
                          nxui::Color(0.10f, 0.03f, 0.17f, 0.034f * alpha), radius + g);
    }
}

void SplatHomeActivity::fillRoundedHGradient(nxui::Renderer& r, const nxui::Rect& rc, float radius,
                                             const nxui::Color& ca, const nxui::Color& cb) {
    // Left-to-right colour sweep that stays INSIDE the rounded rectangle: each vertical strip is
    // shortened to the corner circle at its outer side (fine 3 px strips in the corners).
    radius = std::min(radius, std::min(rc.width, rc.height) * 0.5f);
    float x = rc.x;
    const float right = rc.right();
    while (x < right - 0.01f) {
        const float distL = x - rc.x;
        const bool inCorner = distL < radius || (right - x) <= radius + 0.01f;
        const float w = std::min(inCorner ? 3.f : 24.f, right - x);
        const float x1 = x + w;
        // distance from the strip's outer side to the nearest vertical edge
        const float dEdge = std::min(x - rc.x, right - x1);
        float inset = 0.f;
        if (dEdge < radius) {
            const float k = radius - dEdge;
            inset = radius - std::sqrt(std::max(0.f, radius * radius - k * k));
        }
        if (rc.height - inset * 2.f > 0.5f) {
            const float t = ((x + x1) * 0.5f - rc.x) / std::max(1.f, rc.width);
            r.drawRect({x, rc.y + inset, w, rc.height - inset * 2.f}, mixc(ca, cb, t));
        }
        x = x1;
    }
}

void SplatHomeActivity::drawGlass(nxui::Renderer& r, const nxui::Rect& rc, float radius, const nxui::Color& tint,
                                  float alpha, float strength) {
    // Apple-style liquid glass within the GPU budget: the blurred background copy (when the
    // GPU made one this frame) seen through the shape, a light tint, a milky body, a lens-like
    // top sheen, an inner refraction rim and specular highlights on the top-left / bottom-right.
    if (alpha <= 0.005f) return;
    radius = std::min(radius, std::min(rc.width, rc.height) * 0.5f);
    const bool backdrop = m_frosted && m_glassBackdrop;
    if (backdrop) r.drawOffscreenRounded(0, rc, radius, nxui::Color(1.f, 1.f, 1.f, alpha));
    r.drawRoundedRect(rc, nxui::Color(tint.r, tint.g, tint.b, (backdrop ? 0.14f : 0.20f) * strength * alpha), radius);
    r.drawRoundedRect(rc, nxui::Color(1.f, 1.f, 1.f, (backdrop ? 0.10f : 0.14f) * strength * alpha), radius);
    // lens sheen: brighter upper half with a soft rounded lower edge
    const float sheenH = std::min(rc.height * 0.48f, 120.f);
    r.drawRoundedRect({rc.x + 1.5f, rc.y + 1.5f, rc.width - 3.f, sheenH}, nxui::Color(1.f, 1.f, 1.f, 0.055f * strength * alpha),
                      std::max(2.f, radius - 1.5f));
    r.drawGradientRect({rc.x + radius * 0.55f, rc.y + 2.f, rc.width - radius * 1.1f, std::min(rc.height * 0.30f, 56.f)},
                       nxui::Color(1.f, 1.f, 1.f, 0.13f * strength * alpha), nxui::Color(1.f, 1.f, 1.f, 0.f));
    // faint darker floor (gives the glass thickness)
    const float floorH = std::min(rc.height * 0.22f, 40.f);
    r.drawGradientRect({rc.x + radius * 0.55f, rc.bottom() - floorH - 1.f, rc.width - radius * 1.1f, floorH},
                       nxui::Color(0.20f, 0.06f, 0.30f, 0.f), nxui::Color(0.20f, 0.06f, 0.30f, 0.05f * alpha));
    // inner refraction rim + outer edge
    if (rc.width > 8.f && rc.height > 8.f) {
        r.drawRoundedRectOutline({rc.x + 2.5f, rc.y + 2.5f, rc.width - 5.f, rc.height - 5.f},
                                 nxui::Color(1.f, 1.f, 1.f, 0.16f * alpha), std::max(2.f, radius - 2.5f), 1.f);
    }
    r.drawRoundedRectOutline(rc, nxui::Color(1.f, 1.f, 1.f, 0.48f * alpha), radius, 1.3f);
    // specular highlights: bright top-left corner arc + edges fading in, softer bottom-right arc
    auto arc = [&](float cx, float cy, float rad, float a0, float a1, const nxui::Color& c, float th) {
        constexpr int kSeg = 10;
        for (int k = 0; k < kSeg; ++k) {
            const float t0 = a0 + (a1 - a0) * k / kSeg, t1 = a0 + (a1 - a0) * (k + 1) / kSeg;
            r.drawLine({cx + std::cos(t0) * rad, cy + std::sin(t0) * rad},
                       {cx + std::cos(t1) * rad, cy + std::sin(t1) * rad}, c, th);
        }
    };
    const float rr = std::max(1.f, radius - 0.8f);
    arc(rc.x + radius, rc.y + radius, rr, 3.1416f, 4.7124f, nxui::Color(1.f, 1.f, 1.f, 0.85f * alpha), 1.8f);
    r.drawLine({rc.x + radius, rc.y + 0.8f}, {rc.x + radius + rc.width * 0.30f, rc.y + 0.8f},
               nxui::Color(1.f, 1.f, 1.f, 0.70f * alpha), 1.6f);
    r.drawLine({rc.x + 0.8f, rc.y + radius}, {rc.x + 0.8f, rc.y + radius + rc.height * 0.22f},
               nxui::Color(1.f, 1.f, 1.f, 0.45f * alpha), 1.4f);
    arc(rc.right() - radius, rc.bottom() - radius, rr, 0.f, 1.5708f, nxui::Color(1.f, 1.f, 1.f, 0.40f * alpha), 1.4f);
}

void SplatHomeActivity::drawFrostPanel(nxui::Renderer& r, const nxui::Rect& rc, float radius, float alpha,
                                       float strength) {
    drawSoftShadow(r, rc, radius, alpha * 0.55f, 14.f, 8.f);
    drawGlass(r, rc, radius, mixc(backgroundAt(rc.x + rc.width * 0.5f, rc.y + rc.height * 0.5f),
                                  nxui::Color(1.f, 1.f, 1.f, 1.f), 0.35f),
              alpha, strength);
}

void SplatHomeActivity::drawSplatIcon(nxui::Renderer& r, const cards::Game& g, const nxui::Rect& rc, float radius,
                                      float alpha) {
    float fade = 0.f;
    const nxui::Texture* tex = m_artCache.find(g.id, m_time, fade);
    if (tex && tex->valid() && tex->width() > 0 && tex->height() > 0) {
        // Center-crop the square artwork to the destination aspect.
        const float tw = static_cast<float>(tex->width());
        const float th = static_cast<float>(tex->height());
        const float aspect = rc.width / std::max(1.f, rc.height);
        nxui::Rect src{0.f, 0.f, tw, th};
        if (aspect < tw / th) { src.width = th * aspect; src.x = (tw - src.width) * 0.5f; }
        else { src.height = tw / aspect; src.y = (th - src.height) * 0.5f; }
        if (fade < 1.f) r.drawRoundedRect(rc, nxui::Color(1.f, 1.f, 1.f, 0.30f * alpha), radius);
        r.drawTextureSubRounded(tex, src, rc, radius, nxui::Color(1.f, 1.f, 1.f, alpha * std::max(0.f, fade)));
    } else {
        r.drawRoundedRect(rc, nxui::Color(1.f, 1.f, 1.f, 0.32f * alpha), radius);
        const std::string initial = g.name.empty() ? std::string("?") : g.name.substr(0, 1);
        const float sc = std::clamp(rc.height / 90.f, 0.5f, 1.6f);
        const nxui::Vec2 sz = m_bigFont.measure(initial);
        r.drawText(initial, {rc.x + (rc.width - sz.x * sc) * 0.5f, rc.y + (rc.height - sz.y * sc) * 0.5f},
                   &m_bigFont, nxui::Color(1.f, 1.f, 1.f, 0.85f * alpha), sc);
    }
}

void SplatHomeActivity::drawSidebarGlyph(nxui::Renderer& r, int idx, float cx, float cy, const nxui::Color& c) {
    switch (idx) {
        case 0: { // user
            r.drawCircle({cx, cy - 5.f}, 5.5f, c, 24);
            r.drawRoundedRect({cx - 9.f, cy + 2.f, 18.f, 9.f}, c, 4.5f);
            break;
        }
        case 1: { // news (newspaper)
            r.drawRoundedRectOutline({cx - 11.f, cy - 9.f, 22.f, 18.f}, c, 3.f, 2.f);
            r.drawLine({cx - 7.f, cy - 3.f}, {cx + 7.f, cy - 3.f}, c, 2.f);
            r.drawLine({cx - 7.f, cy + 2.f}, {cx + 7.f, cy + 2.f}, c, 2.f);
            break;
        }
        case 2: { // eShop bag
            r.drawRoundedRectOutline({cx - 10.f, cy - 5.f, 20.f, 16.f}, c, 3.f, 2.f);
            r.drawLine({cx - 5.f, cy - 5.f}, {cx - 5.f, cy - 9.f}, c, 2.f);
            r.drawLine({cx + 5.f, cy - 5.f}, {cx + 5.f, cy - 9.f}, c, 2.f);
            r.drawLine({cx - 5.f, cy - 10.f}, {cx + 5.f, cy - 10.f}, c, 2.f);
            break;
        }
        case 3: { // sphaira: a ring with a rising "hill" (its logo)
            constexpr int kSeg = 24;
            for (int k = 0; k < kSeg; ++k) {
                const float a0 = 6.2832f * k / kSeg, a1 = 6.2832f * (k + 1) / kSeg;
                r.drawLine({cx + std::cos(a0) * 11.f, cy + std::sin(a0) * 11.f},
                           {cx + std::cos(a1) * 11.f, cy + std::sin(a1) * 11.f}, c, 2.2f);
            }
            for (int k = 0; k < 12; ++k) { // lower half filled (0..pi, y down)
                const float a0 = 3.1416f * k / 12.f, a1 = 3.1416f * (k + 1) / 12.f;
                r.drawTriangle({cx, cy + 1.f}, {cx + std::cos(a0) * 9.f, cy + 1.f + std::sin(a0) * 8.f},
                               {cx + std::cos(a1) * 9.f, cy + 1.f + std::sin(a1) * 8.f}, c);
            }
            break;
        }
        case 4: { // controllers (two joy-con)
            r.drawRoundedRectOutline({cx - 11.f, cy - 10.f, 9.f, 20.f}, c, 4.f, 2.f);
            r.drawRoundedRectOutline({cx + 2.f, cy - 10.f, 9.f, 20.f}, c, 4.f, 2.f);
            r.drawCircle({cx - 6.5f, cy - 3.f}, 1.8f, c, 10);
            r.drawCircle({cx + 6.5f, cy + 3.f}, 1.8f, c, 10);
            break;
        }
        case 5: { // settings gear
            for (int i = 0; i < 8; ++i) {
                const float a = static_cast<float>(i) * 0.785398f;
                r.drawLine({cx + std::cos(a) * 6.f, cy + std::sin(a) * 6.f},
                           {cx + std::cos(a) * 11.f, cy + std::sin(a) * 11.f}, c, 3.f);
            }
            r.drawCircle({cx, cy}, 8.f, c, 24);
            r.drawCircle({cx, cy}, 3.5f, nxui::Color(1.f, 1.f, 1.f, 0.9f * c.a), 16);
            break;
        }
        case 6: { // power: ring open at the top + vertical bar
            constexpr int kSeg = 20;
            const float start = -1.0472f;  // -60 deg (y down: -90 deg is the top)
            const float sweep = 5.2360f;   // 300 deg
            for (int k = 0; k < kSeg; ++k) {
                const float a0 = start + sweep * static_cast<float>(k) / kSeg;
                const float a1 = start + sweep * static_cast<float>(k + 1) / kSeg;
                r.drawLine({cx + std::cos(a0) * 9.f, cy + std::sin(a0) * 9.f},
                           {cx + std::cos(a1) * 9.f, cy + std::sin(a1) * 9.f}, c, 2.2f);
            }
            r.drawLine({cx, cy - 12.f}, {cx, cy - 2.f}, c, 2.4f);
            break;
        }
        default:
            break;
    }
}

// ------------------------------------------------------------------ drawing

void SplatHomeActivity::drawSplatBackground(nxui::Renderer& r) {
    // Diagonal two-colour gradient from the Joy-Con body colours, pastel (45% white).
    const nxui::Color a = pastel(m_bgA);
    const nxui::Color b = pastel(m_bgB);
    const nxui::Color mid = mixc(mixc(a, b, 0.5f), nxui::Color(1.f, 0.78f, 0.90f, 1.f), 0.18f); // soft pink middle
    auto at = [&](float x, float y) {
        const float t = std::clamp((x / 1280.f) * 0.68f + (y / 720.f) * 0.32f, 0.f, 1.f);
        return t < 0.5f ? mixc(a, mid, t * 2.f) : mixc(mid, b, (t - 0.5f) * 2.f);
    };
    constexpr int kStrips = 40;
    constexpr float kW = 1280.f / kStrips;
    for (int i = 0; i < kStrips; ++i) {
        const float x = i * kW;
        const float cx = x + kW * 0.5f;
        // Split each strip at mid-height so the 3-stop gradient stays smooth vertically.
        r.drawGradientRect({x, 0.f, kW + 0.6f, 360.f}, at(cx, 0.f), at(cx, 360.f));
        r.drawGradientRect({x, 360.f, kW + 0.6f, 360.f}, at(cx, 360.f), at(cx, 720.f));
    }
    // Frosted haze: a few big, very soft light blooms that drift slowly.
    const float t = m_time * 0.05f;
    r.drawCircle({300.f + std::sin(t) * 40.f, 180.f}, 260.f, nxui::Color(1.f, 1.f, 1.f, 0.06f), 64);
    r.drawCircle({980.f, 520.f + std::cos(t * 1.3f) * 30.f}, 300.f, nxui::Color(1.f, 1.f, 1.f, 0.05f), 64);
    r.drawCircle({760.f + std::cos(t) * 50.f, 120.f}, 180.f, nxui::Color(1.f, 0.92f, 0.98f, 0.05f), 48);
    r.drawGradientRect({0.f, 0.f, 1280.f, 90.f}, nxui::Color(1.f, 1.f, 1.f, 0.10f), nxui::Color(1.f, 1.f, 1.f, 0.f));
}

void SplatHomeActivity::drawSplatSidebar(nxui::Renderer& r) {
    const float al = m_introAlpha;
    // Flush with the left screen edge (the pill's left half is off-screen), like the concept image.
    drawFrostPanel(r, kSidebar, 46.f, al, 0.9f);
    const float cx = kSideCx;
    for (int i = 0; i < kSideCount; ++i) {
        const float cy = kSideIconY0 + i * kSideIconStep;
        const bool focus = (m_region == Region::Sidebar && m_sideSel == i);
        const float rad = focus ? 25.f : 22.f;
        r.drawCircle({cx, cy}, rad, nxui::Color(1.f, 1.f, 1.f, (focus ? 0.92f : 0.30f) * al), 40);
        r.drawRoundedRectOutline({cx - rad, cy - rad, rad * 2.f, rad * 2.f},
                                 nxui::Color(1.f, 1.f, 1.f, (focus ? 1.f : 0.55f) * al), rad, focus ? 2.5f : 1.2f);
        const nxui::Color glyph = focus ? nxui::Color(0.38f, 0.22f, 0.52f, al) : nxui::Color(1.f, 1.f, 1.f, 0.95f * al);
        if (i == 0 && m_users.size() > 0) {
            const UserProfile* up = nullptr;
            for (const auto& u : m_users) {
                if (u.uid.uid[0] == m_selectedUid.uid[0] && u.uid.uid[1] == m_selectedUid.uid[1]) { up = &u; break; }
            }
            if (up && up->avatarTex && up->avatarTex->valid()) {
                const float ar = rad - 3.f;
                r.drawTextureRounded(up->avatarTex.get(), {cx - ar, cy - ar, ar * 2.f, ar * 2.f}, ar,
                                     nxui::Color(1.f, 1.f, 1.f, al));
            } else {
                drawSidebarGlyph(r, i, cx, cy, glyph);
            }
        } else {
            drawSidebarGlyph(r, i, cx, cy, glyph);
        }
        if (i == 0) {
            // green "online" dot
            r.drawCircle({cx + 16.f, cy - 16.f}, 6.f, nxui::Color(1.f, 1.f, 1.f, al), 16);
            r.drawCircle({cx + 16.f, cy - 16.f}, 4.5f,
                         m_sysStatus.wifiConnected ? nxui::Color(0.20f, 0.85f, 0.45f, al)
                                                   : nxui::Color(0.65f, 0.65f, 0.70f, al), 16);
        }
        // No text labels next to / under the icons (they spilled over the panels).
    }
}

void SplatHomeActivity::drawJoyconStatusIcon(nxui::Renderer& r, float x, float cy, float al) {
    // Minimal white Switch like the system's own status bar: a rounded outline, the screen as
    // an inner outline and two tiny dots per Joy-Con. A Joy-Con off the rails is drawn slid out
    // (with a gap); one that isn't connected is a faint ghost.
    const float h = 19.f, w = 40.f, jw = 8.5f, rad = 6.f;
    const float y = cy - h * 0.5f;
    const nxui::Color on(1.f, 1.f, 1.f, 0.96f * al);
    const nxui::Color ghost(1.f, 1.f, 1.f, 0.36f * al);
    const float sx = x + jw, sw = w - jw * 2.f;
    r.drawRectOutline({sx, y, sw, h}, on, 1.6f);                       // console body
    r.drawRectOutline({sx + 3.2f, y + 3.2f, sw - 6.4f, h - 6.4f}, on, 1.1f); // screen
    auto joy = [&](bool left, int state) {
        const float slide = state == 2 ? 3.5f : 0.f;
        const nxui::Color c = state == 0 ? ghost : on;
        const float jx = left ? x - slide : sx + sw + slide;          // the Joy-Con's own box
        // rounded on the outer side only: draw a wider rounded outline, clipped to the box
        r.pushClipRect({jx - 1.f, y - 2.f, jw + 1.f, h + 4.f});
        r.drawRoundedRectOutline({left ? jx : jx - rad, y, jw + rad, h}, c, rad, 1.6f);
        r.popClipRect();
        if (slide > 0.f) { // close its inner side (it is not touching the console)
            const float lx = left ? jx + jw - 0.8f : jx + 0.8f;
            r.drawLine({lx, y + 0.8f}, {lx, y + h - 0.8f}, c, 1.6f);
        }
        const float dx = jx + jw * 0.5f;
        r.drawCircle({dx, y + h * (left ? 0.30f : 0.70f)}, 1.35f, c, 8);
        r.drawCircle({dx, y + h * (left ? 0.70f : 0.30f)}, 1.0f, c, 8);
    };
    joy(true, m_joyLeftState);
    joy(false, m_joyRightState);
}

void SplatHomeActivity::drawWifiIcon(nxui::Renderer& r, float cx, float by, float al) {
    // Wi-Fi fan: a dot and three arcs (lit by signal strength).
    const nxui::Color on(1.f, 1.f, 1.f, 0.95f * al), off(1.f, 1.f, 1.f, 0.32f * al);
    if (m_sysStatus.airplaneMode) {
        r.drawLine({cx - 9.f, by - 6.f}, {cx + 9.f, by - 6.f}, on, 2.2f);
        r.drawLine({cx, by - 14.f}, {cx, by + 1.f}, on, 2.2f);
        return;
    }
    const bool conn = m_sysStatus.wifiConnected;
    const int strength = conn ? std::max(1, m_sysStatus.wifiStrength) : 0;
    r.drawCircle({cx, by - 1.5f}, 2.3f, conn ? on : off, 12);
    constexpr float kA0 = -2.356f, kA1 = -0.785f; // -135..-45 deg (y down: up-facing fan)
    for (int i = 0; i < 3; ++i) {
        const float rad = 6.f + i * 4.6f;
        const nxui::Color c = (conn && strength >= i + 1) ? on : off;
        constexpr int kSeg = 8;
        for (int k = 0; k < kSeg; ++k) {
            const float a0 = kA0 + (kA1 - kA0) * k / kSeg, a1 = kA0 + (kA1 - kA0) * (k + 1) / kSeg;
            r.drawLine({cx + std::cos(a0) * rad, by - 1.5f + std::sin(a0) * rad},
                       {cx + std::cos(a1) * rad, by - 1.5f + std::sin(a1) * rad}, c, 2.2f);
        }
    }
}

void SplatHomeActivity::drawSplatStatus(nxui::Renderer& r) {
    const float al = m_introAlpha;
    const nxui::Color white(1.f, 1.f, 1.f, 0.95f * al);
    const float cy = 40.f;

    // Battery (rightmost)
    const float bx = 1184.f, bw = 36.f, bh = 17.f;
    {
        const nxui::Rect body{bx, cy - bh * 0.5f, bw, bh};
        r.drawRoundedRectOutline(body, white, 4.f, 1.8f);
        r.drawRoundedRect({bx + bw + 1.f, cy - 4.f, 3.f, 8.f}, white, 1.f);
        const int pct = m_sysStatus.batteryPercent;
        const float fill = pct >= 0 ? std::clamp(pct / 100.f, 0.f, 1.f) : 0.6f;
        const nxui::Color fc = (pct >= 0 && pct <= 15) ? nxui::Color(1.f, 0.35f, 0.35f, al)
                             : m_sysStatus.charging ? nxui::Color(0.40f, 0.95f, 0.55f, al) : white;
        r.drawRoundedRect({bx + 3.f, cy - bh * 0.5f + 3.f, (bw - 6.f) * fill, bh - 6.f}, fc, 2.f);
        if (pct >= 0) {
            char pb[8];
            std::snprintf(pb, sizeof(pb), "%d%%", pct);
            const nxui::Vec2 psz = m_smallFont.measure(pb);
            drawSplatText(r, m_smallFont, pb, bx + bw + 9.f, cy - psz.y * 0.45f, white, 0.85f);
        }
    }

    // Wi-Fi
    drawWifiIcon(r, 1158.f, cy + 8.f, al);

    // Clock
    char clk[16] = "--:--";
    if (m_clock.valid) std::snprintf(clk, sizeof(clk), "%d:%02d", m_clock.hour12, m_clock.minute);
    const nxui::Vec2 csz = m_subFont.measure(clk);
    const float clockX = 1134.f - csz.x;
    drawSplatText(r, m_subFont, clk, clockX, cy - csz.y * 0.5f, white, 1.f);

    // Switch + Joy-Con icon, before the clock
    drawJoyconStatusIcon(r, clockX - 58.f, cy, al);
}

void SplatHomeActivity::drawSplatRow(nxui::Renderer& r) {
    const float al = m_introAlpha;
    const float dt = 1.f / 60.f;

    // Header: grid icon + "Recent" sort label
    {
        const float gx = kRowX + 2.f, gy = 62.f;
        for (int i = 0; i < 4; ++i) {
            r.drawRoundedRect({gx + (i % 2) * 12.f, gy + (i / 2) * 12.f, 10.f, 10.f},
                              nxui::Color(1.f, 1.f, 1.f, 0.95f * al), 2.5f);
        }
        const float sx = gx + 40.f;
        r.drawTriangle({sx, gy + 8.f}, {sx + 8.f, gy + 8.f}, {sx + 4.f, gy + 2.f}, nxui::Color(1.f, 1.f, 1.f, al));
        r.drawTriangle({sx, gy + 14.f}, {sx + 8.f, gy + 14.f}, {sx + 4.f, gy + 20.f}, nxui::Color(1.f, 1.f, 1.f, al));
        const nxui::Vec2 ts = m_subFont.measure("Recent");
        drawSplatText(r, m_subFont, "Recent", sx + 14.f, gy + 11.f - ts.y * 0.5f, nxui::Color(1.f, 1.f, 1.f, al), 0.95f);
    }

    if (m_row.empty()) {
        const char* msg = m_listsJob.valid() ? "Buscando juegos..." : "No hay juegos instalados";
        const nxui::Vec2 sz = m_subFont.measure(msg);
        drawSplatText(r, m_subFont, msg, kRowX, kRowY + kRowIcon * 0.5f - sz.y * 0.5f,
                      nxui::Color(1.f, 1.f, 1.f, al), 1.f);
        return;
    }

    // Selection springs (index 0 = playing card)
    const int n = static_cast<int>(m_row.size());
    for (int i = 0; i < 64; ++i) {
        const bool sel = (m_region == Region::Row && i == m_rowSel);
        m_selAnim[i] = approach(m_selAnim[i], sel ? 1.f : 0.f, 14.f, dt);
    }

    // Smooth horizontal scroll so the focused icon stays in view.
    if (m_rowSel >= 1) {
        const float left = (m_rowSel - 1) * (kRowIcon + kRowGap);
        const float viewW = kRowViewRight - kRowX;
        float target = m_rowScroll;
        if (left - target < 0.f) target = left;
        if (left + kRowIcon - target > viewW - 12.f) target = left + kRowIcon - (viewW - 12.f);
        m_rowScroll = approach(m_rowScroll, std::max(0.f, target), 12.f, dt);
    } else {
        m_rowScroll = approach(m_rowScroll, 0.f, 12.f, dt);
    }

    r.pushClipRect({kRowX - 14.f, kRowY - 16.f, kRowViewRight - kRowX + 30.f, kRowIcon + 36.f});
    for (int i = 1; i < n; ++i) {
        const float x = kRowX + (i - 1) * (kRowIcon + kRowGap) - m_rowScroll;
        if (x > kRowViewRight + 10.f || x + kRowIcon < kRowX - 20.f) continue;
        const float s = (i < 64) ? m_selAnim[i] : 0.f;
        const float grow = 1.f + 0.06f * s;
        const float w = kRowIcon * grow;
        const nxui::Rect rc{x + (kRowIcon - w) * 0.5f, kRowY + (kRowIcon - w) * 0.5f, w, w};
        r.drawRoundedRect({rc.x + 2.f, rc.y + 6.f, rc.width, rc.height}, nxui::Color(0.15f, 0.04f, 0.25f, 0.16f * al), 28.f);
        drawSplatIcon(r, m_row[static_cast<std::size_t>(i)], rc, 28.f, al);
        if (s > 0.02f) {
            const float pad = 5.f;
            r.drawRoundedRectOutline({rc.x - pad, rc.y - pad, rc.width + pad * 2.f, rc.height + pad * 2.f},
                                     nxui::Color(1.f, 1.f, 1.f, s * al), 32.f, 4.f);
        }
        const auto& g = m_row[static_cast<std::size_t>(i)];
        const std::uint64_t tid = gameTid(g);
        if (g.path.empty() && tid != 0 && isTitleRunning(tid)) {
            r.drawRoundedRect({rc.x + rc.width * 0.25f, rc.bottom() - 12.f, rc.width * 0.5f, 5.f},
                              nxui::Color(1.f, 1.f, 1.f, 0.9f * al), 2.5f);
        }
    }
    r.popClipRect();
}

void SplatHomeActivity::drawSplatPlayCard(nxui::Renderer& r) {
    if (m_row.empty()) return;
    const float al = m_introAlpha;
    const cards::Game& g = m_row[0];
    const float s = m_selAnim[0];
    const float grow = 1.f + 0.04f * s;
    const nxui::Rect rc{kPlayCard.x - kPlayCard.width * (grow - 1.f) * 0.5f,
                        kPlayCard.y - kPlayCard.height * (grow - 1.f) * 0.5f,
                        kPlayCard.width * grow, kPlayCard.height * grow};
    constexpr float kRad = 26.f;

    // Soft drop shadow (blurred-looking falloff, offset down) so the card floats over the panel.
    drawSoftShadow(r, rc, kRad, al * (1.f + 0.3f * s), 24.f, 14.f + 4.f * s);

    float fade = 0.f;
    const nxui::Texture* tex = m_artCache.find(g.id, m_time, fade);
    if (tex && tex->valid() && tex->width() > 0 && tex->height() > 0) {
        const float tw = static_cast<float>(tex->width());
        const float th = static_cast<float>(tex->height());
        const float aspect = rc.width / rc.height;
        nxui::Rect src{0.f, 0.f, tw, th};
        if (aspect < tw / th) { src.width = th * aspect; src.x = (tw - src.width) * 0.5f; }
        else { src.height = tw / aspect; src.y = (th - src.height) * 0.5f; }
        const float a = al * std::max(0.f, fade);
        if (tw / th > 0.8f) {
            // Square icon art: a dimmed, zoomed backdrop + the WHOLE icon (no cropped logos).
            r.drawTextureSubRounded(tex, src, rc, kRad, nxui::Color(0.55f, 0.52f, 0.60f, a));
            r.drawRoundedRect(rc, nxui::Color(0.06f, 0.02f, 0.10f, 0.25f * a), kRad);
            const float side = rc.width - 22.f;
            const nxui::Rect art{rc.x + 11.f, rc.y + (rc.height - side) * 0.5f + 12.f, side, side};
            r.drawRoundedRect({art.x + 1.f, art.y + 5.f, art.width, art.height}, nxui::Color(0.f, 0.f, 0.f, 0.30f * a), 18.f);
            r.drawTextureRounded(tex, art, 18.f, nxui::Color(1.f, 1.f, 1.f, a));
            r.drawRoundedRectOutline(art, nxui::Color(1.f, 1.f, 1.f, 0.45f * a), 18.f, 1.2f);
        } else {
            r.drawTextureSubRounded(tex, src, rc, kRad, nxui::Color(1.f, 1.f, 1.f, a));
        }
    } else {
        drawSplatIcon(r, g, rc, kRad, al);
    }
    r.drawGradientRect({rc.x + 14.f, rc.y + 2.f, rc.width - 28.f, 56.f},
                       nxui::Color(0.f, 0.f, 0.f, 0.22f * al), nxui::Color(0.f, 0.f, 0.f, 0.f));
    r.drawRoundedRectOutline(rc, nxui::Color(1.f, 1.f, 1.f, (0.80f + 0.20f * s) * al), kRad, 2.f + 2.5f * s);

    const bool running = g.path.empty() && gameTid(g) != 0 && isTitleRunning(gameTid(g));
    const std::string pill = running ? "Playing" : "Recent";
    const nxui::Vec2 psz = m_smallFont.measure(pill);
    const nxui::Rect pr{rc.x + (rc.width - (psz.x + 34.f)) * 0.5f, rc.y + 14.f, psz.x + 34.f, 26.f};
    r.drawRoundedRect(pr, nxui::Color(0.15f, 0.10f, 0.20f, 0.60f * al), 13.f);
    r.drawRoundedRectOutline(pr, nxui::Color(1.f, 1.f, 1.f, 0.85f * al), 13.f, 1.4f);
    r.drawText(pill, {pr.x + 17.f, pr.y + (26.f - psz.y) * 0.5f}, &m_smallFont, nxui::Color(1.f, 1.f, 1.f, al), 1.f);
}

void SplatHomeActivity::drawGameCardIcon(nxui::Renderer& r, const nxui::Rect& rc, const cards::Game* g, float al) {
    // Minimal game card like the reference: a plain white rounded card with a small downward
    // triangle notch near the bottom (the panel colour showing through). No art, no ridges.
    (void)g;
    const float w = rc.height * 0.74f, h = rc.height;
    const float x = rc.x + (rc.width - w) * 0.5f, y = rc.y;
    const float rad = w * 0.20f;
    r.drawRoundedRect({x + 0.5f, y + 2.f, w, h}, nxui::Color(0.15f, 0.04f, 0.22f, 0.12f * al), rad);
    r.drawRoundedRect({x, y, w, h}, nxui::Color(1.f, 1.f, 1.f, 0.96f * al), rad);
    const nxui::Color notch = mixc(backgroundAt(x + w * 0.5f, y + h * 0.8f), nxui::Color(0.55f, 0.25f, 0.40f, 1.f), 0.45f);
    const float tw = w * 0.36f, th = h * 0.13f, ty = y + h * 0.70f;
    r.drawTriangle({x + w * 0.5f - tw * 0.5f, ty}, {x + w * 0.5f + tw * 0.5f, ty}, {x + w * 0.5f, ty + th},
                   nxui::Color(notch.r, notch.g, notch.b, 0.85f * al));
}

namespace {
std::string fmtSize(std::uint64_t b) {
    char buf[32];
    const double gb = static_cast<double>(b) / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1.0) std::snprintf(buf, sizeof(buf), "%.1f GB", gb);
    else std::snprintf(buf, sizeof(buf), "%.0f MB", static_cast<double>(b) / (1024.0 * 1024.0));
    return buf;
}

// Small white glyphs for the info tiles.
void tileGlyph(nxui::Renderer& r, int kind, float cx, float cy, const nxui::Color& c) {
    switch (kind) {
        case 0: { // clock
            for (int k = 0; k < 20; ++k) {
                const float a0 = 6.2832f * k / 20.f, a1 = 6.2832f * (k + 1) / 20.f;
                r.drawLine({cx + std::cos(a0) * 11.f, cy + std::sin(a0) * 11.f},
                           {cx + std::cos(a1) * 11.f, cy + std::sin(a1) * 11.f}, c, 2.2f);
            }
            r.drawLine({cx, cy}, {cx, cy - 7.f}, c, 2.2f);
            r.drawLine({cx, cy}, {cx + 5.f, cy + 2.f}, c, 2.2f);
            break;
        }
        case 1: { // trophy
            r.drawRoundedRect({cx - 8.f, cy - 11.f, 16.f, 13.f}, c, 5.f);
            r.drawRoundedRectOutline({cx - 13.f, cy - 9.f, 7.f, 8.f}, c, 3.f, 1.8f);
            r.drawRoundedRectOutline({cx + 6.f, cy - 9.f, 7.f, 8.f}, c, 3.f, 1.8f);
            r.drawRect({cx - 1.5f, cy + 2.f, 3.f, 5.f}, c);
            r.drawRoundedRect({cx - 7.f, cy + 7.f, 14.f, 4.f}, c, 1.5f);
            break;
        }
        case 2: { // tag (version)
            r.drawRoundedRectOutline({cx - 11.f, cy - 7.f, 22.f, 14.f}, c, 4.f, 2.f);
            r.drawCircle({cx - 5.f, cy}, 2.2f, c, 10);
            r.drawLine({cx, cy}, {cx + 6.f, cy}, c, 2.f);
            break;
        }
        case 3: { // studio (building)
            r.drawRoundedRectOutline({cx - 9.f, cy - 11.f, 18.f, 22.f}, c, 2.f, 2.f);
            for (int k = 0; k < 4; ++k) r.drawRect({cx - 5.f + (k % 2) * 7.f, cy - 6.f + (k / 2) * 7.f, 3.f, 3.f}, c);
            break;
        }
        case 4: { // news
            r.drawRoundedRectOutline({cx - 11.f, cy - 9.f, 22.f, 18.f}, c, 3.f, 2.f);
            r.drawLine({cx - 7.f, cy - 3.f}, {cx + 7.f, cy - 3.f}, c, 2.f);
            r.drawLine({cx - 7.f, cy + 2.f}, {cx + 3.f, cy + 2.f}, c, 2.f);
            break;
        }
        case 5: { // players
            r.drawCircle({cx - 5.f, cy - 4.f}, 4.f, c, 14);
            r.drawCircle({cx + 6.f, cy - 4.f}, 4.f, c, 14);
            r.drawRoundedRect({cx - 12.f, cy + 2.f, 12.f, 8.f}, c, 4.f);
            r.drawRoundedRect({cx + 1.f, cy + 2.f, 12.f, 8.f}, c, 4.f);
            break;
        }
        case 6: { // download arrow
            r.drawLine({cx, cy - 11.f}, {cx, cy + 4.f}, c, 2.4f);
            r.drawTriangle({cx - 7.f, cy + 1.f}, {cx + 7.f, cy + 1.f}, {cx, cy + 9.f}, c);
            r.drawLine({cx - 11.f, cy + 11.f}, {cx + 11.f, cy + 11.f}, c, 2.2f);
            break;
        }
        case 7: { // play
            r.drawTriangle({cx - 6.f, cy - 9.f}, {cx - 6.f, cy + 9.f}, {cx + 9.f, cy}, c);
            break;
        }
        case 8: { // DLC puzzle/box with plus
            r.drawRoundedRectOutline({cx - 11.f, cy - 10.f, 22.f, 20.f}, c, 4.f, 2.f);
            r.drawLine({cx - 5.f, cy}, {cx + 5.f, cy}, c, 2.2f);
            r.drawLine({cx, cy - 5.f}, {cx, cy + 5.f}, c, 2.2f);
            break;
        }
        default: { // storage (stack of disks)
            for (int k = 0; k < 3; ++k) r.drawRoundedRect({cx - 11.f, cy - 10.f + k * 7.f, 22.f, 5.f}, c, 2.5f);
            break;
        }
    }
}
} // namespace

void SplatHomeActivity::drawSplatGamePanel(nxui::Renderer& r) {
    const float al = m_introAlpha;
    drawFrostPanel(r, kGamePanel, 30.f, al, 1.f);
    if (m_region == Region::Panel) {
        r.drawRoundedRectOutline({kGamePanel.x - 3.f, kGamePanel.y - 3.f, kGamePanel.width + 6.f, kGamePanel.height + 6.f},
                                 nxui::Color(1.f, 1.f, 1.f, 0.65f * al), 33.f, 2.f);
    }
    const cards::Game* g = splatFocusedGame();
    const nxui::Color white(1.f, 1.f, 1.f, al);
    const nxui::Color soft(1.f, 1.f, 1.f, 0.85f * al);

    // Title (big bold), clipped to the panel so long names never spill.
    const float tx = 150.f;
    const std::string title = g ? ellipsize(g->name.empty() ? std::string("(sin nombre)") : g->name, 28)
                                : std::string("SplatHome");
    r.pushClipRect({kGamePanel.x + 10.f, kGamePanel.y + 20.f, kGamePanel.width - 100.f, 56.f});
    drawSplatText(r, m_bigFont, title, tx, kGamePanel.y + 30.f, white, 0.9f);
    r.popClipRect();

    // Game card (real Switch cartridge look) at the top right of the panel.
    drawGameCardIcon(r, {kGamePanel.right() - 56.f, kGamePanel.y + 24.f, 30.f, 36.f}, g, al);

    // Left column: tabs
    const char* tabs[3] = {"Achievements", "News", "Inf"};
    for (int i = 0; i < 3; ++i) {
        const float y = 404.f + i * 34.f;
        const bool sel = (m_panelTab == i);
        const nxui::Vec2 sz = m_subFont.measure(tabs[i]);
        if (sel) {
            const nxui::Rect pill{tx - 10.f, y - 3.f, sz.x * 0.82f + 22.f, sz.y * 0.82f + 8.f};
            r.drawRoundedRect(pill, nxui::Color(1.f, 1.f, 1.f, 0.95f * al), pill.height * 0.5f);
            if (m_region == Region::Panel) {
                r.drawRoundedRectOutline({pill.x - 3.f, pill.y - 3.f, pill.width + 6.f, pill.height + 6.f},
                                         nxui::Color(1.f, 1.f, 1.f, 0.7f * al), pill.height * 0.5f + 3.f, 1.5f);
            }
            r.drawText(tabs[i], {tx + 1.f, y + 1.f}, &m_subFont, nxui::Color(0.55f, 0.30f, 0.55f, al), 0.82f);
        } else {
            drawSplatText(r, m_subFont, tabs[i], tx, y, soft, 0.82f);
        }
    }
    r.drawRect({tx - 4.f, 512.f, 230.f, 1.2f}, nxui::Color(1.f, 1.f, 1.f, 0.6f * al));

    // Hints (A depends on the tab)
    auto hint = [&](const char* btn, const char* label, float y, bool circle) {
        if (circle) {
            r.drawCircle({tx + 6.f, y + 9.f}, 8.f, nxui::Color(1.f, 1.f, 1.f, 0.95f * al), 20);
            const nxui::Vec2 bs = m_smallFont.measure(btn);
            r.drawText(btn, {tx + 6.f - bs.x * 0.35f, y + 9.f - bs.y * 0.35f}, &m_smallFont,
                       nxui::Color(0.55f, 0.30f, 0.55f, al), 0.7f);
        } else {
            r.drawLine({tx, y + 9.f}, {tx + 12.f, y + 9.f}, soft, 2.f);
            r.drawLine({tx + 6.f, y + 3.f}, {tx + 6.f, y + 15.f}, soft, 2.f);
        }
        drawSplatText(r, m_subFont, label, tx + 22.f, y, soft, 0.78f);
    };
    const char* aLabel = m_panelTab == 0 ? "Open Greeny" : (m_panelTab == 1 ? "Read news" : "Open");
    hint("A", aLabel, 528.f, true);
    hint("X", "Close", 560.f, true);
    hint("+", "Options", 592.f, false);

    // Vertical divider
    r.drawRect({402.f, 400.f, 1.2f, 250.f}, nxui::Color(1.f, 1.f, 1.f, 0.5f * al));

    // 2x2 tiles in liquid glass (no flat colour fills): Achievements = play stats + Greeny,
    // News = the console's own news (Nextendo's with Prelude in Nextendo mode), Inf = game info.
    struct Tile { std::string label, value, sub; int glyph = 0; bool icon = false; };
    Tile tiles[4];
    const nxui::Rect rects[4] = {
        {420.f, 400.f, 172.f, 118.f}, {604.f, 400.f, 172.f, 118.f},
        {420.f, 530.f, 172.f, 118.f}, {604.f, 530.f, 172.f, 118.f},
    };
    auto fmtDate = [](std::uint64_t posix) {
        if (posix == 0) return std::string("Nunca");
        const std::time_t t = static_cast<std::time_t>(posix);
        char b[24];
        std::strftime(b, sizeof(b), "%d/%m/%Y", std::localtime(&t));
        return std::string(b);
    };
    if (g) {
        const std::uint64_t tid = gameTid(*g);
        char play[48];
        std::snprintf(play, sizeof(play), "%lluh %02llum", static_cast<unsigned long long>(g->playSeconds / 3600ull),
                      static_cast<unsigned long long>((g->playSeconds / 60ull) % 60ull));
        if (m_panelTab == 0) {
            tiles[0] = {"Tiempo de juego", g->playSeconds ? play : "Sin datos", "", 0, true};
            const GreenyStats& gs = greenyStats(g->path.empty() ? tid : 0);
            std::string gv;
            if (!g->path.empty()) gv = "Homebrew";
            else if (!gs.installed) gv = "Instala Greeny";
            else if (!gs.hasSet) gv = gs.unlocked > 0 ? std::to_string(gs.unlocked) + " logros" : "Sin logros aun";
            else {
                gv = std::to_string(gs.unlocked) + "/" + std::to_string(gs.total);
                if (gs.points > 0) gv += "  " + std::to_string(gs.points) + "pt";
            }
            tiles[1] = {"Achievements by Greeny", gv, "", 1, false};
            tiles[2] = {"Veces abierto", g->launches ? std::to_string(g->launches) : std::string("Sin datos"), "", 7, false};
            tiles[3] = {"Ultima vez", fmtDate(g->lastPlayed), "", 0, false};
        } else if (m_panelTab == 1) {
            if (!m_newsLoaded && !m_newsJob.valid() && m_time > 4.f) startNewsLoad(false);
            for (int i = 0; i < 4; ++i) {
                if (i < static_cast<int>(m_news.size())) {
                    const auto& n = m_news[static_cast<std::size_t>(i)];
                    tiles[i] = {n.topic.empty() ? std::string("Noticias") : n.topic, n.subject, n.when, 4, false};
                } else if (i == 0) {
                    tiles[0] = {"Noticias", m_newsJob.valid() ? std::string("Cargando...")
                                          : std::string("Sin noticias"), "Nextendo / sistema", 4, false};
                } else {
                    tiles[i] = {"", "", "", -1, false};
                }
            }
        } else {
            const SplatDlcInfo& di = splatDlcInfo(*g);
            char tidBuf[24];
            std::snprintf(tidBuf, sizeof(tidBuf), "%016llX", static_cast<unsigned long long>(tid));
            tiles[0] = {"Desarrollador", g->author.empty() ? std::string("Desconocido") : g->author,
                        tid ? std::string("ID ") + tidBuf : std::string(), 3, true};
            std::string where = "-";
            if (g->isXci()) where = "Cartucho XCI";
            else if (!g->path.empty()) where = "microSD (.nro)";
            else if (di.storageId == 5) where = "microSD";
            else if (di.storageId == 4 || di.storageId == 3) where = "Memoria consola";
            else if (di.storageId == 2) where = "Cartucho";
            else if (di.loading) where = "...";
            std::string ver = g->version.empty() ? std::string("-") : ("v" + g->version);
            if (di.hasPatch) ver += "  (upd #" + std::to_string(di.patchVersion >> 16) + ")";
            tiles[1] = {"Version", ver, "En: " + where, 2, false};
            std::string size = di.loading ? std::string("Leyendo...") : (di.sizesKnown ? fmtSize(di.appSize + di.patchSize + di.aocSize) : std::string("-"));
            std::string sub;
            if (di.sizesKnown) sub = "Upd " + fmtSize(di.patchSize) + "  DLC " + (di.dlcCount > 0 ? std::to_string(di.dlcCount) : std::string("0"));
            else if (di.dlcCount >= 0) sub = "DLC: " + std::to_string(di.dlcCount);
            tiles[2] = {"Tamano", size, sub, 9, false};
            tiles[3] = {"Tiempo de juego", g->playSeconds ? play : "Sin datos", "Ultima vez: " + fmtDate(g->lastPlayed), 0, false};
        }
    }

    nxui::Color accent = m_bgA;
    if (g) m_artCache.findAccentColor(g->id, accent);
    const nxui::Color tints[4] = {
        accent,
        mixc(accent, nxui::Color(0.98f, 0.72f, 0.30f, 1.f), 0.55f),
        mixc(accent, m_bgB, 0.55f),
        mixc(accent, nxui::Color(0.55f, 0.40f, 0.95f, 1.f), 0.55f),
    };
    float fade = 0.f;
    const nxui::Texture* tex = g ? m_artCache.find(g->id, m_time, fade) : nullptr;
    for (int i = 0; i < 4; ++i) {
        const nxui::Rect& t = rects[i];
        if (tiles[i].glyph < 0) { // empty news slot: just a faint glass well
            drawGlass(r, t, 16.f, nxui::Color(1.f, 1.f, 1.f, 1.f), al * 0.45f, 0.6f);
            continue;
        }
        drawSoftShadow(r, t, 16.f, al * 0.6f, 10.f, 6.f);
        // News tiles carry the article's picture under the glass
        bool pictured = false;
        if (g && m_panelTab == 1 && i < static_cast<int>(m_news.size())) {
            SplatNewsItem& n = m_news[static_cast<std::size_t>(i)];
            ensureNewsTexture(n);
            if (n.tex && n.tex->valid() && n.tex->width() > 0) {
                const float tw = static_cast<float>(n.tex->width()), th = static_cast<float>(n.tex->height());
                const float aspect = t.width / t.height;
                nxui::Rect src{0.f, 0.f, tw, th};
                if (aspect < tw / th) { src.width = th * aspect; src.x = (tw - src.width) * 0.5f; }
                else { src.height = tw / aspect; src.y = (th - src.height) * 0.5f; }
                r.drawTextureSubRounded(n.tex.get(), src, t, 16.f, nxui::Color(1.f, 1.f, 1.f, al));
                pictured = true;
            }
        }
        if (pictured) {
            // glass caption band over the picture
            const nxui::Rect band{t.x + 4.f, t.y + t.height - 52.f, t.width - 8.f, 48.f};
            drawGlass(r, band, 12.f, tints[i], al, 1.3f);
            r.drawRoundedRectOutline(t, nxui::Color(1.f, 1.f, 1.f, 0.65f * al), 16.f, 1.3f);
            r.pushClipRect({band.x + 6.f, band.y, band.width - 12.f, band.height});
            drawSplatText(r, m_smallFont, ellipsize(tiles[i].value, 24), band.x + 8.f, band.y + 5.f,
                          nxui::Color(1.f, 1.f, 1.f, al), 0.86f);
            drawSplatText(r, m_smallFont, ellipsize(tiles[i].label + (tiles[i].sub.empty() ? "" : "  " + tiles[i].sub), 30),
                          band.x + 8.f, band.y + 26.f, nxui::Color(1.f, 1.f, 1.f, 0.78f * al), 0.72f);
            r.popClipRect();
            continue;
        }
        drawGlass(r, t, 16.f, tints[i], al, 1.0f);
        // coloured glass (tinted, still see-through) so white text keeps its contrast
        r.drawRoundedRect(t, nxui::Color(tints[i].r, tints[i].g, tints[i].b, 0.26f * al), 16.f);
        if (!g) continue;
        r.pushClipRect(t);
        // glyph badge (a small glass bead)
        r.drawCircle({t.x + 26.f, t.y + 28.f}, 17.f, nxui::Color(1.f, 1.f, 1.f, 0.20f * al), 28);
        r.drawRoundedRectOutline({t.x + 9.f, t.y + 11.f, 34.f, 34.f}, nxui::Color(1.f, 1.f, 1.f, 0.55f * al), 17.f, 1.f);
        tileGlyph(r, tiles[i].glyph, t.x + 26.f, t.y + 28.f, nxui::Color(1.f, 1.f, 1.f, 0.97f * al));
        if (tiles[i].icon && tex && tex->valid()) {
            const nxui::Rect ic{t.right() - 50.f, t.y + 10.f, 40.f, 40.f};
            r.drawRoundedRect({ic.x, ic.y + 2.f, ic.width, ic.height}, nxui::Color(0.f, 0.f, 0.f, 0.18f * al), 10.f);
            r.drawTextureRounded(tex, ic, 10.f, nxui::Color(1.f, 1.f, 1.f, al * std::max(0.2f, fade)));
            r.drawRoundedRectOutline(ic, nxui::Color(1.f, 1.f, 1.f, 0.7f * al), 10.f, 1.f);
        }
        const bool hasSub = !tiles[i].sub.empty();
        drawSplatText(r, m_smallFont, ellipsize(tiles[i].label, 22), t.x + 12.f, t.y + (hasSub ? 50.f : 56.f),
                      nxui::Color(1.f, 1.f, 1.f, 0.88f * al), 0.80f);
        drawSplatText(r, m_subFont, ellipsize(tiles[i].value, hasSub ? 17 : 15), t.x + 12.f, t.y + (hasSub ? 68.f : 78.f),
                      nxui::Color(1.f, 1.f, 1.f, al), hasSub ? 0.88f : 0.98f);
        if (hasSub) {
            drawSplatText(r, m_smallFont, ellipsize(tiles[i].sub, 26), t.x + 12.f, t.y + 94.f,
                          nxui::Color(1.f, 1.f, 1.f, 0.80f * al), 0.70f);
        }
        r.popClipRect();
    }
}

void SplatHomeActivity::drawSplatFolders(nxui::Renderer& r) {
    const float al = m_introAlpha;
    const float dt = 1.f / 60.f;
    drawFrostPanel(r, kFolderPanel, 30.f, al, 1.f);

    const int n = static_cast<int>(m_folders.size());
    const int rows = (n + 1) / 2;
    const int selRow = m_folderSel / 2;
    float target = m_folderScroll;
    if (selRow < target) target = static_cast<float>(selRow);
    if (selRow > target + 1.f) target = static_cast<float>(selRow - 1);
    target = std::clamp(target, 0.f, static_cast<float>(std::max(0, rows - 2)));
    m_folderScroll = approach(m_folderScroll, target, 12.f, dt);

    if (n == 0) {
        drawSplatText(r, m_subFont, "Sin carpetas", kFolderX + 10.f, kFolderY + 120.f,
                      nxui::Color(1.f, 1.f, 1.f, 0.85f * al), 0.9f);
    }

    r.pushClipRect({kFolderPanel.x + 4.f, kFolderPanel.y + 4.f, kFolderPanel.width - 8.f, kFolderPanel.height - 8.f});
    for (int f = 0; f < n; ++f) {
        const float fx = kFolderX + (f % 2) * (kFolderW + kFolderGapX);
        const float fy = kFolderY + (f / 2 - m_folderScroll) * (kFolderH + kFolderGapY);
        if (fy > kFolderPanel.bottom() || fy + kFolderH < kFolderPanel.y) continue;
        const bool focus = (m_region == Region::Folders && f == m_folderSel);
        const float grow = focus ? 1.04f : 1.f;
        const nxui::Rect rc{fx - kFolderW * (grow - 1.f) * 0.5f, fy - kFolderH * (grow - 1.f) * 0.5f,
                            kFolderW * grow, kFolderH * grow};
        // Folder like the concept: a frosted pastel body with a tab on its top-left (holding a
        // white label pill), 2x2 rounded icons inside. Painted in one opaque frosted colour taken
        // from the background behind it, so tab and body join seamlessly (no double-alpha seam).
        const nxui::Color bgc = backgroundAt(rc.x + rc.width * 0.5f, rc.y + rc.height * 0.5f);
        const nxui::Color body = mixc(bgc, nxui::Color(1.f, 0.96f, 0.98f, 1.f), 0.40f);
        const nxui::Color bodyA(body.r, body.g, body.b, al);
        constexpr float kTabH = 16.f, kBodyR = 20.f;
        const float tabW = rc.width * 0.46f;
        const nxui::Rect bodyRc{rc.x, rc.y + kTabH, rc.width, rc.height - kTabH};
        drawSoftShadow(r, bodyRc, kBodyR, al * 0.45f, 9.f, 5.f);
        r.drawRoundedRect(bodyRc, bodyA, kBodyR);
        // tab: rounded top corners, flush with the body's left edge, a soft shoulder on its right
        r.drawRoundedRect({rc.x, rc.y, tabW, kTabH + kBodyR}, bodyA, 10.f);
        r.drawRect({rc.x, rc.y + kTabH, kBodyR, kBodyR}, bodyA); // square the body's top-left under the tab
        r.drawTriangle({rc.x + tabW - 6.f, rc.y + 2.5f}, {rc.x + tabW + 12.f, rc.y + kTabH + 0.5f},
                       {rc.x + tabW - 6.f, rc.y + kTabH + 0.5f}, bodyA);
        // white label pill in the tab
        r.drawRoundedRect({rc.x + 12.f, rc.y + 4.5f, tabW - 26.f, 7.5f}, nxui::Color(1.f, 1.f, 1.f, 0.95f * al), 3.75f);
        // glass sheen + rim on the body
        r.drawGradientRect({bodyRc.x + 12.f, bodyRc.y + 2.f, bodyRc.width - 24.f, 26.f},
                           nxui::Color(1.f, 1.f, 1.f, 0.16f * al), nxui::Color(1.f, 1.f, 1.f, 0.f));
        r.drawRoundedRectOutline(bodyRc, nxui::Color(1.f, 1.f, 1.f, (focus ? 1.f : 0.42f) * al), kBodyR,
                                 focus ? 3.5f : 1.1f);
        if (focus) {
            r.drawRoundedRectOutline({rc.x - 1.5f, rc.y - 1.5f, tabW + 3.f, kTabH + 6.f}, nxui::Color(1.f, 1.f, 1.f, al),
                                     11.f, 2.f);
        }
        // 2x2 mini grid
        const auto& games = m_folders[static_cast<std::size_t>(f)].games;
        const float pad = 13.f, gap = 9.f;
        const float cell = std::min((bodyRc.width - pad * 2.f - gap) * 0.5f, (bodyRc.height - pad * 2.f - gap) * 0.5f);
        const float gx0 = bodyRc.x + (bodyRc.width - (cell * 2.f + gap)) * 0.5f;
        const float gy0 = bodyRc.y + (bodyRc.height - (cell * 2.f + gap)) * 0.5f;
        for (int k = 0; k < 4; ++k) {
            const nxui::Rect cr{gx0 + (k % 2) * (cell + gap), gy0 + (k / 2) * (cell + gap), cell, cell};
            if (k < static_cast<int>(games.size())) drawSplatIcon(r, games[static_cast<std::size_t>(k)], cr, cell * 0.22f, al);
            else r.drawRoundedRect(cr, nxui::Color(1.f, 1.f, 1.f, 0.22f * al), cell * 0.22f);
        }
        // item count badge in the folder tab (no name label spilling under the folder)
        if (games.size() > 4) {
            const std::string cnt = std::to_string(games.size());
            const nxui::Vec2 cs = m_smallFont.measure(cnt);
            const float bw = cs.x * 0.75f + 12.f;
            r.drawRoundedRect({rc.right() - bw - 6.f, rc.y + 1.f, bw, 18.f}, nxui::Color(0.25f, 0.12f, 0.35f, 0.55f * al), 9.f);
            r.drawText(cnt, {rc.right() - bw, rc.y + 1.f + (18.f - cs.y * 0.75f) * 0.5f}, &m_smallFont,
                       nxui::Color(1.f, 1.f, 1.f, al), 0.75f);
        }
    }
    r.popClipRect();

    // Vertical scroll strip: up arrow, grid icon ("all items"), down arrow
    drawFrostPanel(r, kScrollStrip, 30.f, al, 0.8f);
    const float cx = kScrollStrip.x + kScrollStrip.width * 0.5f;
    const bool canUp = m_folderScroll > 0.05f;
    const bool canDown = m_folderScroll < static_cast<float>(std::max(0, rows - 2)) - 0.05f;
    const nxui::Color on(1.f, 1.f, 1.f, 0.95f * al), off(1.f, 1.f, 1.f, 0.40f * al);
    r.drawTriangle({cx - 10.f, kScrollStrip.y + 36.f}, {cx + 10.f, kScrollStrip.y + 36.f}, {cx, kScrollStrip.y + 24.f},
                   canUp ? on : off);
    r.drawTriangle({cx - 10.f, kScrollStrip.bottom() - 36.f}, {cx + 10.f, kScrollStrip.bottom() - 36.f},
                   {cx, kScrollStrip.bottom() - 24.f}, canDown ? on : off);
    const float gy = kScrollStrip.y + kScrollStrip.height * 0.5f - 11.f;
    for (int i = 0; i < 4; ++i) {
        r.drawRoundedRect({cx - 11.f + (i % 2) * 12.f, gy + (i / 2) * 12.f, 10.f, 10.f}, on, 2.5f);
    }
}

} // namespace splathome
