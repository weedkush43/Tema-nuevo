#pragma once

#include "Library.hpp"
#include "SplatArtCache.hpp"
#include "SplatAudio.hpp"
#include "SplatBubbleGrid.hpp"
#include "SplatLiveAreaCard.hpp"
#include "SplatStatusBar.hpp"
#include "SplatWaveBackground.hpp"
#include "XciManager.hpp"

#include <nxui/Activity.hpp>
#include <nxui/Theme.hpp>
#include <nxui/core/Font.hpp>
#include <nxui/core/Renderer.hpp>
#include <nxui/core/Texture.hpp>
#include <nxui/core/Types.hpp>

#include "launcher/AppletLauncher.hpp"
#include "settings/SettingsScreen.hpp"
#include "widgets/OverlayDialog.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace splathome {

// Crash watchdog counter for the SplatHome theme (same safety pattern as CardsNX, XCIFlow & PS Vita:
// 2 consecutive early crashes fall back to HomeNX's default HOME until the next reboot).
inline constexpr const char* kSplatHomeStarting = "sdmc:/config/SwitchU/splathome_starting";

// SplatHome: concept-art style HOME (Joy-Con coloured gradient, frosted sidebar, "Playing" card,
// big game row, focused-game panel and folders). Forked from the PS Vita activity: it reuses its
// app listing, art cache, launching, users, status, overlays and HomeNX's AppletLauncher/Settings.
class SplatHomeActivity final : public nxui::Activity {
public:
    explicit SplatHomeActivity(std::uint64_t suspendedId = 0, bool appRunning = false,
                              bool atBoot = true, bool fromApplet = false);
    ~SplatHomeActivity() override = default;

    bool onCreate() override;
    void onDestroy() override;
    void onUpdate(float dt) override;
    void onRender(nxui::Renderer& r) override;
    bool wantsFullRate() const override;
    bool supportsDeepIdle() const override { return false; }
    nxui::Widget* focusRoot() override;

private:
    enum class OpState {
        Idle,
        Mounting,
        Ejecting,
        Launching,
    };

    struct QuickOption {
        std::string label;
        std::function<void()> run;
        bool danger = false;
    };

    struct UserProfile {
        AccountUid uid{};
        std::string name;
        std::vector<std::uint8_t> jpeg;
        std::unique_ptr<nxui::Texture> avatarTex;
        bool avatarTried = false;
    };

    struct LoadedLists {
        std::vector<cards::Game> rawGames;
        std::vector<cards::Game> nroApps;
    };

    struct UsbEnterAnim {
        float delay = 0.f;
        float elapsed = 0.f;
        float duration = 0.34f;
        bool sfxPlayed = false;
    };

    struct TitleUserPolicy {
        std::uint8_t account = 1;
        std::uint8_t option = 0;
        bool known = false;
    };

    struct NextendoBatchResult {
        bool ok = false;
        std::map<std::uint64_t, int> counts;
    };

    struct NextendoSingleResult {
        std::uint64_t titleId = 0;
        bool ok = false;
        bool supported = false;
        int players = -1;
    };

    static constexpr int kCatCount = static_cast<int>(SplatCategory::Count);

    std::vector<cards::Game>& activeList() { return m_lists[static_cast<std::size_t>(m_category)]; }
    const std::vector<cards::Game>& activeList() const { return m_lists[static_cast<std::size_t>(m_category)]; }
    int& activeSel() { return m_sel[static_cast<std::size_t>(m_category)]; }
    int activeSel() const { return m_sel[static_cast<std::size_t>(m_category)]; }
    float& activePageScroll() { return m_pageScroll[static_cast<std::size_t>(m_category)]; }
    float activePageScroll() const { return m_pageScroll[static_cast<std::size_t>(m_category)]; }
    const cards::Game* focusedItem() const;

    // Catalog building & navigation
    void applyXciListUpdate(std::vector<cards::Game> newList, bool animateUsbDelta, bool preserveFocus);
    void rebuildAllLists(bool preserveFocus);
    void switchCategory(int delta);
    void setCategory(SplatCategory cat);
    void selectIndex(int idx, bool playSfx = true, bool pageChangedSfx = false);
    void jumpPage(int delta);
    void activateBubble(const cards::Game& g, bool titleOverride = false);

    // Async scans & telemetry
    void startInitialScans();
    void startXciScan(bool forceRefresh);
    void startInstalledRefresh();
    void startStorageRefresh();
    void loadNextendoDiskCache();
    bool ensureNextendoNetworkReady();
    void startNextendoGridPoll();
    void startNextendoLivePoll(std::uint64_t titleId);
    void updateNextendoPolling();
    SplatLiveAreaCard::NextendoStatus buildLiveAreaNextendoStatus(const cards::Game& g) const;
    void updateLocalClock();
    void updateSystemStatus();
    void updateOperationMode();
    int findMountedIndexIn(const std::vector<cards::Game>& list) const;
    int findRunningIndexIn(const std::vector<cards::Game>& list) const;
    bool isBusy() const { return m_opState != OpState::Idle; }
    bool hasMountedCartridge() const;

    // XCI & app launch flow
    void beginMount(const cards::Game& g);
    void beginEject(const std::string& thenMountPath = {});
    void launchMountedCartridge(const cards::Game& g);
    void launchMountedCartridgeWithUser(const cards::Game& g, AccountUid uid);
    void launchInstalledApp(const cards::Game& g, bool titleOverride);
    void launchInstalledAppWithUser(const cards::Game& g, AccountUid uid, bool titleOverride);
    void launchAppletNro(const cards::Game& g);

    // User profile selection (Switch NACP policy compliant)
    TitleUserPolicy queryTitleUserPolicy(std::uint64_t titleId) const;
    void resolveUserAndLaunch(std::uint64_t titleId, const std::string& displayName,
                              std::function<void(AccountUid)> launchWithUid);
    void initDefaultUserFast();
    void ensureUsersLoaded();
    void ensureUserAvatarTextures();
    AccountUid defaultUserUid() const;
    void saveSelectedUserPreference(AccountUid uid) const;
    void openUserPicker(const std::string& subtitle, std::function<void(AccountUid)> onPicked);
    void closeUserPicker();
    void confirmUserPickerSelection(int idx);
    void updateUserPickerInput();
    void drawUserPicker(nxui::Renderer& r);

    // LiveArea Card input & actions
    void handleLiveAreaAction(SplatLiveAreaCard::Action action);
    void updateLiveAreaInput();

    // Quick Menu (+), Console Settings & Dialogs
    void openQuickMenu();
    void openThemeSwitchMenu();
    void openConfirmClose(std::uint64_t runningTid, const std::string& nextName,
                          std::function<void()> onClosed);
    void openConfirmCloseOnly(std::uint64_t runningTid, const std::string& appName);
    void closeOverlay();
    void updateOverlayInput();
    void drawOverlay(nxui::Renderer& r);
    void ensureConsoleSettings();
    void openConsoleSettings();
    void launchControllerSync();
    void saveFrontendAndPromptReboot(const char* styleId, const char* displayName);

    // Drawing helpers
    void drawBottomGuide(nxui::Renderer& r);
    void drawEmptyState(nxui::Renderer& r);
    void drawToast(nxui::Renderer& r);
    void showToast(const std::string& msg, bool isError = false, float durationSec = 2.8f);

    // ---- SplatHome layout ----
    enum class Region { Sidebar = 0, Row = 1, Panel = 2, Folders = 3 };
    struct SplatFolder {
        std::string name;
        std::vector<cards::Game> games;
    };
    static constexpr int kSideCount = 7;

    void rebuildSplatModel();
    void updateJoyconColors(float dt);
    void updateSplatInput(float dt);
    void splatActivateSidebar(int idx);
    void splatLaunchGame(const cards::Game& g);
    void splatOpenFolder(int idx);
    void openPowerMenu();
    void prefetchSplatArt();
    const cards::Game* splatFocusedGame() const;
    int splatDlcCount(const cards::Game& g);

    // DLC / update / size info read from ns (cached per title).
    struct SplatDlcInfo {
        bool known = false;
        int dlcCount = -1;
        bool hasPatch = false;
        std::uint32_t patchVersion = 0;
        bool sizesKnown = false;
        std::uint64_t appSize = 0, patchSize = 0, aocSize = 0;
        int storageId = -1;       // NcmStorageId of the base game (4 = NAND, 5 = microSD, 2 = card)
        bool loading = false;     // still being read on the worker thread
    };
    // Never blocks the screen: a miss starts one background read (ns IPC) and
    // returns a "loading" placeholder until it lands.
    const SplatDlcInfo& splatDlcInfo(const cards::Game& g);
    void pollSplatInfoJob();
    std::map<std::uint64_t, SplatDlcInfo> m_dlcInfo;
    std::future<std::pair<std::uint64_t, SplatDlcInfo>> m_infoJob;

    // News tab: the console's own HOME-menu news (Nextendo's when Prelude is in
    // Nextendo mode), read through news:a on a worker thread. Shown in the panel
    // and in a frosted reader; never launches Prelude.
    struct SplatNewsItem {
        std::string id, topic, subject, body, when;
        std::shared_ptr<std::vector<std::uint8_t>> picture;
        std::unique_ptr<nxui::Texture> tex;
        bool texTried = false;
        std::vector<std::string> lines;   // body wrapped for the reader (lazy)
    };
    struct SplatNewsBatch {
        std::vector<SplatNewsItem> items;
        Result rc = 0;
    };
    void startNewsLoad(bool askForFresh);
    void pollNewsJob();
    void ensureNewsTexture(SplatNewsItem& n);
    void openNewsReader(int idx);
    void updateNewsReaderInput(float dt);
    void drawNewsReader(nxui::Renderer& r);
    std::vector<SplatNewsItem> m_news;
    std::future<SplatNewsBatch> m_newsJob;
    bool m_newsLoaded = false;
    Result m_newsRc = 0;
    float m_newsLoadedAt = -1000.f;
    bool m_newsReaderOpen = false;
    int m_newsSel = 0;
    float m_newsScroll = 0.f;
    float m_newsAnim = 0.f;

    // Liquid-glass helpers (blurred backdrop copy + tint + specular rim).
    void drawGlass(nxui::Renderer& r, const nxui::Rect& rc, float radius, const nxui::Color& tint,
                   float alpha, float strength = 1.f);
    void drawSoftShadow(nxui::Renderer& r, const nxui::Rect& rc, float radius, float alpha,
                        float spread = 18.f, float offsetY = 12.f);
    void fillRoundedHGradient(nxui::Renderer& r, const nxui::Rect& rc, float radius,
                              const nxui::Color& a, const nxui::Color& b);
    nxui::Color backgroundAt(float x, float y) const;
    bool m_frosted = false;       // a blurred copy of the background is ready this frame
    bool m_glassBackdrop = true;  // panels may show that copy (off for HOME under a modal)
    int m_blurAge = 1000;
    bool m_lastModal = false;
    float m_slowFrameTime = 0.f;
    bool m_gpuSlow = false;

    // Homebrew shortcuts in application mode (all the memory, like R + a game):
    // hbloader runs as an installed game (the "host"); the daemon serves it.
    std::uint64_t splatHostTitleId() const;
    bool launchSplatNroAsApp(const std::string& path, const std::string& displayName);
    bool m_launchLatched = false; // a launch was sent: ignore further presses until HOME closes
    float m_launchWait = 0.f;     // time spent "launching" without the menu closing (watchdog)
    void clearSplatHbRecord();    // forget which game hosts the shortcut homebrew

    // Greeny achievements (sdmc:/config/greeny, read-only; "Achievements by Greeny").
    struct GreenyStats {
        bool installed = false;   // sdmc:/config/greeny exists
        bool hasSet = false;      // info/<TID>.txt exists
        int unlocked = 0;
        int total = 0;
        int points = 0;
        int totalPoints = 0;
        float readAt = -1000.f;
    };
    const GreenyStats& greenyStats(std::uint64_t tid);
    std::map<std::uint64_t, GreenyStats> m_greeny;

    // Configurable homebrew shortcuts (sdmc:/config/SwitchU/splathome_apps.ini).
    void loadSplatAppConfig();
    std::string resolveSplatApp(const std::string& key);
    bool launchSplatApp(const std::string& key, const std::string& displayName);
    std::map<std::string, std::string> m_appCfg;
    bool m_appCfgLoaded = false;

    // Joy-Con rail state for the status icon: 0 = none, 1 = attached to the rails, 2 = wireless.
    int m_joyLeftState = 0;
    int m_joyRightState = 0;
    void drawJoyconStatusIcon(nxui::Renderer& r, float x, float cy, float alpha);
    void drawWifiIcon(nxui::Renderer& r, float cx, float bottomY, float alpha);
    void drawGameCardIcon(nxui::Renderer& r, const nxui::Rect& rc, const cards::Game* g, float alpha);
    void drawSplatPlayCard(nxui::Renderer& r);

    // Full-screen frosted grid (folders and "all items").
    void openSplatGrid(const std::string& title, const std::vector<cards::Game>& items);
    void closeSplatGrid();
    void updateSplatGridInput(float dt);
    void drawSplatGrid(nxui::Renderer& r);
    bool m_gridOpen = false;
    std::string m_gridTitle;
    std::vector<cards::Game> m_gridItems;
    int m_gridSel = 0;
    float m_gridScroll = 0.f;
    float m_gridAnim = 0.f;

    void drawSplatBackground(nxui::Renderer& r);
    void drawSplatSidebar(nxui::Renderer& r);
    void drawSplatStatus(nxui::Renderer& r);
    void drawSplatRow(nxui::Renderer& r);
    void drawSplatGamePanel(nxui::Renderer& r);
    void drawSplatFolders(nxui::Renderer& r);
    void drawSplatIcon(nxui::Renderer& r, const cards::Game& g, const nxui::Rect& rc, float radius, float alpha);
    void drawSidebarGlyph(nxui::Renderer& r, int idx, float cx, float cy, const nxui::Color& c);
    void drawFrostPanel(nxui::Renderer& r, const nxui::Rect& rc, float radius, float alpha, float strength = 1.f);
    void drawSplatText(nxui::Renderer& r, nxui::Font& f, const std::string& s, float x, float y,
                       const nxui::Color& c, float scale = 1.f);

    Region m_region = Region::Row;
    int m_sideSel = 0;
    int m_rowSel = 0;
    int m_panelTab = 1;   // 0 Achievements, 1 News, 2 Inf (game information)
    int m_folderSel = 0;
    float m_rowScroll = 0.f;
    float m_folderScroll = 0.f;
    float m_focusPulse = 0.f;
    float m_selAnim[64] = {};
    std::vector<cards::Game> m_row;
    std::vector<SplatFolder> m_folders;
    std::map<std::uint64_t, int> m_dlcCounts;
    nxui::Color m_joyLeft{0.176f, 0.271f, 0.910f, 1.f};   // #2D45E8
    nxui::Color m_joyRight{0.784f, 0.941f, 0.f, 1.f};     // #C8F000
    nxui::Color m_bgA{0.176f, 0.271f, 0.910f, 1.f};
    nxui::Color m_bgB{0.784f, 0.941f, 0.f, 1.f};
    float m_joyTimer = 10.f;
    float m_artTimer = 0.f;
    nxui::Font m_bigFont;
    nxui::Font m_smallFont;

    // State persistence & daemon events
    void loadViewState();
    void saveViewState() const;
    void pumpDaemon();
    void handleHomeButton();
    std::uint64_t runningTitleId() const;
    bool isTitleRunning(std::uint64_t tid) const;

    // Startup flags
    std::uint64_t m_startSuspended = 0;
    bool m_startRunning = false;
    bool m_atBoot = true;
    bool m_fromApplet = false;
    bool m_startedOk = false;
    bool m_asleep = false;
    bool m_menuReadySent = false;
    bool m_audioStarted = false;
    bool m_initialScansStarted = false;
    bool m_skipAutoXciScan = false;
    bool m_skipAutoInstalledRefresh = false;
    bool m_isTvMode = false;

    // PS Vita visual & audio modules
    SplatWaveBackground m_waveBg;
    SplatStatusBar m_statusBar;
    SplatBubbleGrid m_bubbleGrid;
    SplatLiveAreaCard m_liveArea;
    SplatArtCache m_artCache;
    SplatAudio m_audio;

    // Shared HomeNX data & system bridges
    cards::XciManager m_xci;
    AppletLauncher m_launcher;

    nxui::Font m_titleFont;
    nxui::Font m_subFont;
    nxui::Font m_badgeFont;
    nxui::Font m_menuFont;

    // Console settings overlay (lazy-initialized on demand)
    nxui::Theme m_settingsTheme = nxui::Theme::dark();
    std::shared_ptr<SettingsScreen> m_settings;
    std::shared_ptr<OverlayDialog> m_dialog;
    bool m_i18nReady = false;

    // Raw & categorized item lists
    std::vector<cards::Game> m_xciGames;
    std::vector<cards::Game> m_rawInstalledGames;
    std::vector<cards::Game> m_installedApps;
    std::vector<cards::Game> m_nroApps;

    SplatCategory m_category = SplatCategory::Games;
    std::array<std::vector<cards::Game>, kCatCount> m_lists{};
    std::array<int, kCatCount> m_sel{0, 0, 0};
    std::array<float, kCatCount> m_pageScroll{0.f, 0.f, 0.f};
    std::array<float, kCatCount> m_pageScrollVel{0.f, 0.f, 0.f};
    float m_edgeBounceY = 0.f;
    float m_edgeBounceVel = 0.f;
    float m_preferredX = 0.f;

    // Sequential randomized USB hot-plug Zoom-In / Zoom-Out animations
    bool m_hasUsbBaseline = false;
    std::unordered_map<std::string, UsbEnterAnim> m_usbEnterAnims;
    std::vector<SplatBubbleGrid::UsbExitBubble> m_usbExitingBubbles;
    float m_lastUsbPopSfxTime = -10.f;

    // Theme preferences persisted in splathome_state.json
    int m_wavePaletteIdx = 0;
    bool m_musicEnabled = false;
    bool m_nextendoEnabled = true;

    // Nextendo online player tracking (shared disk cache + async grid & LiveArea polling)
    std::map<std::uint64_t, int> m_nextendoPlayers;
    bool m_nextendoHasData = false;
    float m_nextendoLastUpdateTime = -1000.f;
    float m_nextendoNextGridPollAt = 6.0f;
    float m_nextendoNextLivePollAt = 0.f;
    std::uint64_t m_nextendoLiveLastTid = 0;
    float m_nextendoLiveLastUpdateTime = -1000.f;
    bool m_wasWifiConnected = false;
    std::atomic<bool> m_nextendoStop{false};
    std::mutex m_netMu;
    bool m_netStarted = false;

    // State machine & timers
    OpState m_opState = OpState::Idle;
    float m_time = 0.f;
    float m_introAlpha = 0.f;
    float m_actionCooldown = 0.f;
    float m_hotplugTimer = 0.f;
    float m_clockTimer = 0.f;
    float m_sysStatusTimer = 0.f;
    bool m_nifmReady = false;

    std::string m_pendingMountPath;
    std::function<void()> m_pendingAfterClose;

    // Input repeat & R+A Title Override handling
    int m_repeatDx = 0;
    int m_repeatDy = 0;
    float m_repeatTimer = 0.f;
    bool m_rDown = false;
    bool m_rConsumed = false;
    float m_rPressedAt = 0.f;

    // Touchscreen vertical swipe state (authentic PS Vita vertical page swipe)
    bool m_touchOnGrid = false;
    bool m_touchSwiping = false;
    float m_touchStartPageScroll = 0.f;

    // Background async jobs
    std::future<void> m_xciScanJob;
    std::future<LoadedLists> m_listsJob;
    std::future<cards::XciStorageSummary> m_storageJob;
    std::future<std::vector<cards::User>> m_usersJob;
    std::future<cards::XciMountResult> m_mountJob;
    std::future<std::string> m_ejectJob;
    std::future<bool> m_usbPollJob;
    std::future<NextendoBatchResult> m_nextendoGridJob;
    std::future<NextendoSingleResult> m_nextendoLiveJob;
    bool m_xciScanWasForced = false;

    // Telemetry
    SplatStatusBar::ClockState m_clock{};
    SplatStatusBar::SystemStatus m_sysStatus{};
    cards::XciStorageSummary m_storageSummary{};

    // Overlay quick menu / confirmation dialog
    bool m_overlayOpen = false;
    std::string m_overlayTitle;
    std::vector<QuickOption> m_overlayItems;
    int m_overlaySel = 0;

    // User Picker modal
    bool m_userPickerOpen = false;
    bool m_userPickerClosing = false;
    bool m_userPickerConfirmPending = false;
    AccountUid m_userPickerConfirmUid{};
    float m_userPickerAnim = 0.f;
    std::string m_userPickerSubtitle;
    std::function<void(AccountUid)> m_userPickerOnPick;
    int m_userPickerSel = 0;
    std::vector<UserProfile> m_users;
    bool m_usersLoaded = false;

    // Toast banner
    std::string m_toastMsg;
    bool m_toastError = false;
    float m_toastTimer = 0.f;

    // Active Switch user profile
    AccountUid m_selectedUid{};
    std::string m_selectedUserName;
};

} // namespace splathome
