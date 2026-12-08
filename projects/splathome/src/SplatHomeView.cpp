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
#include <map>
#include <string>
#include <unordered_set>

namespace splathome {
namespace {

// ---- Layout (1280x720 logical) ----
const nxui::Rect kSidebar{22.f, 100.f, 70.f, 552.f};
constexpr float kSideIconStep = 78.f;
const nxui::Rect kPlayCard{168.f, 26.f, 214.f, 330.f};
constexpr float kRowX = 404.f;
constexpr float kRowY = 104.f;
constexpr float kRowIcon = 186.f;
constexpr float kRowGap = 16.f;
constexpr float kRowViewRight = 1262.f;
const nxui::Rect kGamePanel{140.f, 338.f, 658.f, 334.f};
const nxui::Rect kFolderPanel{816.f, 338.f, 424.f, 334.f};
constexpr float kFolderX = 834.f;
constexpr float kFolderY = 356.f;
constexpr float kFolderW = 140.f;
constexpr float kFolderH = 140.f;
constexpr float kFolderGapX = 16.f;
constexpr float kFolderGapY = 18.f;
const nxui::Rect kScrollStrip{1150.f, 356.f, 70.f, 298.f};

const char* kSideNames[7] = {"Usuario", "Noticias", "Nintendo eShop", "Album", "Mandos", "Ajustes", "Apagado"};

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

int SplatHomeActivity::splatDlcCount(const cards::Game& g) {
    if (g.isXci()) return static_cast<int>(g.xciDlcCount);
    if (!g.path.empty() || g.id == 0) return -1;
    const auto it = m_dlcCounts.find(g.id);
    if (it != m_dlcCounts.end()) return it->second;
    int count = -1;
#ifdef __SWITCH__
    if (R_SUCCEEDED(nsInitialize())) {
        NsApplicationContentMetaStatus list[64] = {};
        s32 n = 0;
        if (R_SUCCEEDED(nsListApplicationContentMetaStatus(g.id, 0, list, 64, &n)) && n >= 0 && n <= 64) {
            count = 0;
            for (s32 i = 0; i < n; ++i) {
                if (list[i].meta_type == NcmContentMetaType_AddOnContent) ++count;
            }
        }
        nsExit();
    }
#endif
    m_dlcCounts[g.id] = count;
    return count;
}

void SplatHomeActivity::updateJoyconColors(float dt) {
    m_joyTimer += dt;
    if (m_joyTimer >= 1.0f) {
        m_joyTimer = 0.f;
#ifdef __SWITCH__
        if (hidGetSharedmemAddr() != nullptr) {
            const HidNpadIdType ids[2] = {HidNpadIdType_Handheld, HidNpadIdType_No1};
            bool got = false;
            for (const HidNpadIdType id : ids) {
                HidNpadControllerColor left{}, right{};
                if (R_SUCCEEDED(hidGetNpadControllerColorSplit(id, &left, &right)) &&
                    (left.main != 0 || right.main != 0)) {
                    m_joyLeft = left.main ? fromNpadRgba(left.main) : nxui::Color(0.176f, 0.271f, 0.910f, 1.f);
                    m_joyRight = right.main ? fromNpadRgba(right.main) : nxui::Color(0.784f, 0.941f, 0.f, 1.f);
                    got = true;
                    break;
                }
                HidNpadControllerColor single{};
                if (R_SUCCEEDED(hidGetNpadControllerColorSingle(id, &single)) && single.main != 0) {
                    m_joyLeft = fromNpadRgba(single.main);
                    m_joyRight = (single.sub != 0 && single.sub != single.main)
                        ? fromNpadRgba(single.sub)
                        : mixc(fromNpadRgba(single.main), nxui::Color(0.784f, 0.941f, 0.f, 1.f), 0.5f);
                    got = true;
                    break;
                }
            }
            if (!got) {
                m_joyLeft = nxui::Color(0.176f, 0.271f, 0.910f, 1.f);
                m_joyRight = nxui::Color(0.784f, 0.941f, 0.f, 1.f);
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
        case 1:
            showToast("Noticias: todavia no disponible en SplatHome");
            break;
        case 2:
#ifdef SWITCHU_MENU
            saveViewState();
            if (R_FAILED(m_launcher.launchEshop(defaultUserUid()))) showToast("No se pudo abrir la eShop", true);
#else
            showToast("La eShop solo se abre con SplatHome como HOME", true);
#endif
            break;
        case 3:
            saveViewState();
            m_launcher.launchAlbum();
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
    m_overlayTitle = f.name + " (" + std::to_string(f.games.size()) + ")";
    m_overlayItems.clear();
    const std::size_t maxItems = 10;
    for (std::size_t i = 0; i < f.games.size() && i < maxItems; ++i) {
        const cards::Game g = f.games[i];
        m_overlayItems.push_back({ellipsize(g.name.empty() ? std::string("(sin nombre)") : g.name, 40),
                                  [this, g]() { closeOverlay(); splatLaunchGame(g); }, false});
    }
    if (f.games.size() > maxItems) {
        m_overlayItems.push_back({"(+" + std::to_string(f.games.size() - maxItems) + " mas en la fila superior)",
                                  [this]() { closeOverlay(); }, false});
    }
    m_overlayItems.push_back({"Cerrar carpeta", [this]() { closeOverlay(); }, false});
    m_overlaySel = 0;
    m_overlayOpen = true;
    m_audio.play("peel_open");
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
            case Region::Panel:
                if (const cards::Game* g = splatFocusedGame()) splatLaunchGame(*g);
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
            const float cy = kSidebar.y + 42.f + i * kSideIconStep;
            if (std::abs(tx - (kSidebar.x + kSidebar.width * 0.5f)) < 30.f && std::abs(ty - cy) < 30.f) {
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

void SplatHomeActivity::drawFrostPanel(nxui::Renderer& r, const nxui::Rect& rc, float radius, float alpha,
                                       float strength) {
    // Soft shadow, milky glass body, bright rim and an inner top highlight.
    r.drawRoundedRect({rc.x, rc.y + 5.f, rc.width, rc.height}, nxui::Color(0.25f, 0.10f, 0.35f, 0.08f * alpha), radius);
    r.drawRoundedRect(rc, nxui::Color(1.f, 1.f, 1.f, 0.24f * strength * alpha), radius);
    r.drawGradientRect({rc.x + radius * 0.6f, rc.y + 2.f, rc.width - radius * 1.2f, std::min(40.f, rc.height * 0.3f)},
                       nxui::Color(1.f, 1.f, 1.f, 0.10f * strength * alpha), nxui::Color(1.f, 1.f, 1.f, 0.f));
    r.drawRoundedRectOutline(rc, nxui::Color(1.f, 1.f, 1.f, 0.55f * alpha), radius, 1.5f);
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
        case 3: { // album (picture)
            r.drawRoundedRectOutline({cx - 11.f, cy - 9.f, 22.f, 18.f}, c, 3.f, 2.f);
            r.drawTriangle({cx - 8.f, cy + 6.f}, {cx - 2.f, cy - 1.f}, {cx + 3.f, cy + 6.f}, c);
            r.drawCircle({cx + 5.f, cy - 3.f}, 2.5f, c, 12);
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
    drawFrostPanel(r, kSidebar, kSidebar.width * 0.5f, al, 0.9f);
    const float cx = kSidebar.x + kSidebar.width * 0.5f;
    for (int i = 0; i < kSideCount; ++i) {
        const float cy = kSidebar.y + 42.f + i * kSideIconStep;
        const bool focus = (m_region == Region::Sidebar && m_sideSel == i);
        const float rad = focus ? 26.f : 23.f;
        r.drawCircle({cx, cy}, rad, nxui::Color(1.f, 1.f, 1.f, (focus ? 0.92f : 0.30f) * al), 40);
        r.drawRoundedRectOutline({cx - rad, cy - rad, rad * 2.f, rad * 2.f},
                                 nxui::Color(1.f, 1.f, 1.f, (focus ? 1.f : 0.55f) * al), rad, focus ? 2.5f : 1.2f);
        const nxui::Color glyph = focus ? nxui::Color(0.38f, 0.22f, 0.52f, al) : nxui::Color(1.f, 1.f, 1.f, 0.95f * al);
        if (i == 0 && m_users.size() > 0) {
            // Avatar of the active user when it is loaded.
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
            // green "online" dot
            r.drawCircle({cx + 17.f, cy - 17.f}, 6.f, nxui::Color(1.f, 1.f, 1.f, al), 16);
            r.drawCircle({cx + 17.f, cy - 17.f}, 4.5f,
                         m_sysStatus.wifiConnected ? nxui::Color(0.20f, 0.85f, 0.45f, al)
                                                   : nxui::Color(0.65f, 0.65f, 0.70f, al), 16);
        } else {
            drawSidebarGlyph(r, i, cx, cy, glyph);
        }
        if (focus) {
            const std::string label = kSideNames[i];
            const nxui::Vec2 sz = m_smallFont.measure(label);
            const nxui::Rect tip{kSidebar.right() + 10.f, cy - 15.f, sz.x + 22.f, 30.f};
            r.drawRoundedRect(tip, nxui::Color(0.20f, 0.10f, 0.30f, 0.55f * al), 15.f);
            r.drawText(label, {tip.x + 11.f, tip.y + (30.f - sz.y) * 0.5f}, &m_smallFont,
                       nxui::Color(1.f, 1.f, 1.f, al), 1.f);
        }
    }
}

void SplatHomeActivity::drawSplatStatus(nxui::Renderer& r) {
    const float al = m_introAlpha;
    const nxui::Color white(1.f, 1.f, 1.f, 0.95f * al);
    const float cy = 40.f;

    // Clock
    char clk[16] = "--:--";
    if (m_clock.valid) std::snprintf(clk, sizeof(clk), "%d:%02d", m_clock.hour12, m_clock.minute);
    const nxui::Vec2 csz = m_subFont.measure(clk);
    const float clockX = 1108.f - csz.x;
    drawSplatText(r, m_subFont, clk, clockX, cy - csz.y * 0.5f, white, 1.f);

    // Wi-Fi (fan of 3 arcs drawn as bars of growing height)
    {
        const float wx = 1124.f;
        if (m_sysStatus.airplaneMode) {
            r.drawLine({wx, cy}, {wx + 18.f, cy}, white, 2.2f);
            r.drawLine({wx + 9.f, cy - 7.f}, {wx + 9.f, cy + 7.f}, white, 2.2f);
        } else {
            for (int i = 0; i < 3; ++i) {
                const float bh = 5.f + i * 4.f;
                const bool on = m_sysStatus.wifiConnected &&
                                (m_sysStatus.wifiStrength >= i + 1 || (m_sysStatus.wifiStrength == 0 && i == 0));
                r.drawRoundedRect({wx + i * 6.f, cy + 7.f - bh, 4.f, bh},
                                  on ? white : nxui::Color(1.f, 1.f, 1.f, 0.35f * al), 1.5f);
            }
        }
    }

    // Battery
    {
        const float bx = 1164.f, bw = 40.f, bh = 18.f;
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
            drawSplatText(r, m_smallFont, pb, bx + bw + 10.f, cy - psz.y * 0.5f, white, 0.9f);
        }
    }
}

void SplatHomeActivity::drawSplatRow(nxui::Renderer& r) {
    const float al = m_introAlpha;
    const float dt = 1.f / 60.f;

    // Header: grid icon + "Recent" sort label
    {
        const float gx = kRowX + 2.f, gy = 56.f;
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
        drawFrostPanel(r, kPlayCard, 26.f, al, 0.8f);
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

    // Row icons (clipped to the row's view)
    r.pushClipRect({kRowX - 14.f, kRowY - 16.f, kRowViewRight - kRowX + 30.f, kRowIcon + 34.f});
    for (int i = 1; i < n; ++i) {
        const float x = kRowX + (i - 1) * (kRowIcon + kRowGap) - m_rowScroll;
        if (x > kRowViewRight + 10.f || x + kRowIcon < kRowX - 20.f) continue;
        const float s = (i < 64) ? m_selAnim[i] : 0.f;
        const float grow = 1.f + 0.06f * s;
        const float w = kRowIcon * grow;
        const nxui::Rect rc{x + (kRowIcon - w) * 0.5f, kRowY + (kRowIcon - w) * 0.5f, w, w};
        r.drawRoundedRect({rc.x + 2.f, rc.y + 6.f, rc.width, rc.height}, nxui::Color(0.2f, 0.05f, 0.3f, 0.12f * al), 30.f);
        drawSplatIcon(r, m_row[static_cast<std::size_t>(i)], rc, 30.f, al);
        if (s > 0.02f) {
            const float pad = 5.f;
            r.drawRoundedRectOutline({rc.x - pad, rc.y - pad, rc.width + pad * 2.f, rc.height + pad * 2.f},
                                     nxui::Color(1.f, 1.f, 1.f, s * al), 34.f, 4.f);
        }
        const auto& g = m_row[static_cast<std::size_t>(i)];
        const std::uint64_t tid = gameTid(g);
        if (g.path.empty() && tid != 0 && isTitleRunning(tid)) {
            r.drawRoundedRect({rc.x + rc.width * 0.25f, rc.bottom() - 12.f, rc.width * 0.5f, 5.f},
                              nxui::Color(1.f, 1.f, 1.f, 0.9f * al), 2.5f);
        }
    }
    r.popClipRect();

    // Tall "Playing" card (running game, else the most recent one)
    {
        const cards::Game& g = m_row[0];
        const float s = m_selAnim[0];
        const float grow = 1.f + 0.04f * s;
        const nxui::Rect rc{kPlayCard.x - kPlayCard.width * (grow - 1.f) * 0.5f,
                            kPlayCard.y - kPlayCard.height * (grow - 1.f) * 0.5f,
                            kPlayCard.width * grow, kPlayCard.height * grow};
        r.drawRoundedRect({rc.x + 3.f, rc.y + 8.f, rc.width, rc.height}, nxui::Color(0.2f, 0.05f, 0.3f, 0.16f * al), 28.f);
        drawSplatIcon(r, g, rc, 28.f, al);
        r.drawGradientRect({rc.x + 14.f, rc.y + 2.f, rc.width - 28.f, 60.f},
                           nxui::Color(0.f, 0.f, 0.f, 0.22f * al), nxui::Color(0.f, 0.f, 0.f, 0.f));
        r.drawRoundedRectOutline(rc, nxui::Color(1.f, 1.f, 1.f, (0.75f + 0.25f * s) * al), 28.f, 2.f + 2.5f * s);

        const bool running = g.path.empty() && gameTid(g) != 0 && isTitleRunning(gameTid(g));
        const std::string pill = running ? "Playing" : "Recent";
        const nxui::Vec2 psz = m_smallFont.measure(pill);
        const nxui::Rect pr{rc.x + (rc.width - (psz.x + 34.f)) * 0.5f, rc.y + 14.f, psz.x + 34.f, 26.f};
        r.drawRoundedRect(pr, nxui::Color(0.15f, 0.10f, 0.20f, 0.55f * al), 13.f);
        r.drawRoundedRectOutline(pr, nxui::Color(1.f, 1.f, 1.f, 0.85f * al), 13.f, 1.4f);
        r.drawText(pill, {pr.x + 17.f, pr.y + (26.f - psz.y) * 0.5f}, &m_smallFont, nxui::Color(1.f, 1.f, 1.f, al), 1.f);
    }
}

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

    // Title (big bold)
    const float tx = 176.f;
    const std::string title = g ? ellipsize(g->name.empty() ? std::string("(sin nombre)") : g->name, 30)
                                : std::string("SplatHome");
    drawSplatText(r, m_bigFont, title, tx, 362.f, white, 0.95f);

    // Small tag icon (top-right of the panel)
    {
        const nxui::Rect tag{kGamePanel.right() - 58.f, kGamePanel.y + 18.f, 28.f, 32.f};
        r.drawRoundedRect(tag, nxui::Color(1.f, 1.f, 1.f, 0.92f * al), 7.f);
        r.drawRoundedRect({tag.x + 6.f, tag.bottom() - 10.f, 16.f, 4.f}, nxui::Color(0.55f, 0.35f, 0.60f, 0.8f * al), 2.f);
    }

    // Left column: tabs
    const char* tabs[3] = {"Achievements", "News", "DLC"};
    for (int i = 0; i < 3; ++i) {
        const float y = 430.f + i * 32.f;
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
    r.drawRect({tx - 4.f, 532.f, 220.f, 1.2f}, nxui::Color(1.f, 1.f, 1.f, 0.6f * al));

    // Hints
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
    hint("A", "Open", 550.f, true);
    hint("X", "Close", 582.f, true);
    hint("+", "Options", 614.f, false);

    // Vertical divider
    r.drawRect({412.f, 428.f, 1.2f, 214.f}, nxui::Color(1.f, 1.f, 1.f, 0.5f * al));

    // 2x2 thumbnail tiles
    std::string labels[4];
    if (g) {
        if (m_panelTab == 0) {
            char b0[48], b1[48];
            const unsigned long long hrs = static_cast<unsigned long long>(g->playSeconds / 3600ull);
            const unsigned long long mins = static_cast<unsigned long long>((g->playSeconds / 60ull) % 60ull);
            std::snprintf(b0, sizeof(b0), "Jugado %lluh %02llum", hrs, mins);
            std::snprintf(b1, sizeof(b1), "Abierto %u veces", static_cast<unsigned>(g->launches));
            labels[0] = g->playSeconds ? b0 : "Sin tiempo de juego";
            labels[1] = g->launches ? b1 : "Logros (pronto)";
            labels[2] = g->version.empty() ? "Version: -" : ("Version " + g->version);
            labels[3] = g->author.empty() ? "Logros (pronto)" : ellipsize(g->author, 22);
        } else if (m_panelTab == 1) {
            labels[0] = "Noticias (pronto)";
            labels[1] = "Novedades";
            labels[2] = g->xciHasAvailableUpdate ? ("Nueva version " + g->xciLatestVersion) : "Al dia";
            labels[3] = "Eventos";
        } else {
            const int dlc = splatDlcCount(*g);
            labels[0] = dlc < 0 ? "DLC: desconocido" : (dlc == 0 ? "Sin DLC instalado" : ("DLC instalados: " + std::to_string(dlc)));
            labels[1] = "Contenido extra";
            labels[2] = "Pase de expansion";
            labels[3] = "eShop";
        }
    }
    const nxui::Rect tiles[4] = {
        {430.f, 428.f, 166.f, 100.f}, {610.f, 428.f, 166.f, 100.f},
        {430.f, 542.f, 166.f, 100.f}, {610.f, 542.f, 166.f, 100.f},
    };
    float fade = 0.f;
    const nxui::Texture* tex = g ? m_artCache.find(g->id, m_time, fade) : nullptr;
    for (int i = 0; i < 4; ++i) {
        const nxui::Rect& t = tiles[i];
        r.drawRoundedRect({t.x + 1.f, t.y + 4.f, t.width, t.height}, nxui::Color(0.2f, 0.05f, 0.3f, 0.10f * al), 14.f);
        if (tex && tex->valid() && tex->width() > 0) {
            // A different crop of the game's art per tile (zoomed quadrants), so the grid feels varied.
            const float tw = static_cast<float>(tex->width());
            const float th = static_cast<float>(tex->height());
            const float cw = tw * 0.62f;
            const float ch = cw * (t.height / t.width);
            const float ox = (i % 2) ? (tw - cw) : 0.f;
            const float oy = (i / 2) ? std::max(0.f, th - ch) : 0.f;
            r.drawTextureSubRounded(tex, {ox, oy, cw, std::min(ch, th)}, t, 14.f,
                                    nxui::Color(1.f, 1.f, 1.f, al * std::max(0.2f, fade)));
        } else {
            r.drawRoundedRect(t, nxui::Color(1.f, 1.f, 1.f, 0.28f * al), 14.f);
        }
        r.drawGradientRect({t.x, t.bottom() - 30.f, t.width, 30.f},
                           nxui::Color(0.f, 0.f, 0.f, 0.f), nxui::Color(0.08f, 0.02f, 0.12f, 0.55f * al));
        r.drawRoundedRectOutline(t, nxui::Color(1.f, 1.f, 1.f, 0.55f * al), 14.f, 1.2f);
        if (!labels[i].empty()) {
            r.drawText(ellipsize(labels[i], 24), {t.x + 9.f, t.bottom() - 22.f}, &m_smallFont,
                       nxui::Color(1.f, 1.f, 1.f, al), 0.82f);
        }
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
        const char* msg = "Sin carpetas";
        drawSplatText(r, m_subFont, msg, kFolderX + 10.f, kFolderY + 120.f, nxui::Color(1.f, 1.f, 1.f, 0.85f * al), 0.9f);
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
        // folder tab + body
        r.drawRoundedRect({rc.x + 8.f, rc.y - 2.f, rc.width * 0.42f, 18.f}, nxui::Color(1.f, 1.f, 1.f, 0.40f * al), 7.f);
        r.drawRoundedRect({rc.x, rc.y + 8.f, rc.width, rc.height - 8.f}, nxui::Color(1.f, 1.f, 1.f, 0.30f * al), 18.f);
        r.drawRoundedRectOutline({rc.x, rc.y + 8.f, rc.width, rc.height - 8.f},
                                 nxui::Color(1.f, 1.f, 1.f, (focus ? 1.f : 0.6f) * al), 18.f, focus ? 3.5f : 1.2f);
        // 2x2 mini grid
        const auto& games = m_folders[static_cast<std::size_t>(f)].games;
        const float pad = 12.f, gap = 8.f;
        const float cell = (rc.width - pad * 2.f - gap) * 0.5f;
        const float gy0 = rc.y + 8.f + (rc.height - 8.f - (cell * 2.f + gap)) * 0.5f;
        for (int k = 0; k < 4; ++k) {
            const nxui::Rect cr{rc.x + pad + (k % 2) * (cell + gap), gy0 + (k / 2) * (cell + gap), cell, cell};
            if (k < static_cast<int>(games.size())) drawSplatIcon(r, games[static_cast<std::size_t>(k)], cr, 10.f, al);
            else r.drawRoundedRect(cr, nxui::Color(1.f, 1.f, 1.f, 0.18f * al), 10.f);
        }
        if (focus) {
            const std::string name = ellipsize(m_folders[static_cast<std::size_t>(f)].name, 18) + " (" +
                                     std::to_string(games.size()) + ")";
            const nxui::Vec2 sz = m_smallFont.measure(name);
            const float w = sz.x * 0.85f + 18.f;
            const nxui::Rect tip{rc.x + (rc.width - w) * 0.5f, rc.bottom() - 14.f, w, 24.f};
            r.drawRoundedRect(tip, nxui::Color(0.20f, 0.10f, 0.30f, 0.72f * al), 12.f);
            r.drawText(name, {tip.x + 9.f, tip.y + (24.f - sz.y * 0.85f) * 0.5f}, &m_smallFont,
                       nxui::Color(1.f, 1.f, 1.f, al), 0.85f);
        }
    }
    r.popClipRect();

    // Vertical scroll strip: up arrow, grid icon, down arrow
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
