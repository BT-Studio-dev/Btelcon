#pragma once

#include "auth.hpp"
#include "game_files.hpp"
#include "http.hpp"
#include "mods.hpp"
#include "setup.hpp"

#include <nlohmann/json.hpp>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace launcher {

struct AppOptions {
    std::string gameVersion = "26.4";  // the Minecraft version the bundled client is made for
    DataTablesSource tables = builtinDataTables();  // where Falcon's data tables are downloaded from (tests point it at a fake)
    std::string clientId;              // the Microsoft application (client) id; defaults to the Minecraft launcher's public one; empty: sign-in is off
    // Development and tests. `mock`: no network and no disk, the flows are acted out with delays. `mockState` (implies mock): the UI is put
    // in one frozen state, for screenshots and for working on the UI: setup, signin, waiting (device is the same), home, missing, notowned, noprofile, offline, installing,
    // running, error.
    bool mock = false;
    std::string mockState;
};

// What the controller needs from the window around it.
struct AppHooks {
    std::function<void(const std::string& json)> emit;  // an event for the UI. Called from worker threads: the window marshals it.
    std::function<void(bool running)> gameRunning;       // the game started / stopped (the window minimises itself meanwhile)
    std::function<void()> quit;                          // the UI asked to close
    std::function<void()> minimize;
    std::function<void()> maximize;                      // the UI asked to minimize
    std::function<void()> startDrag;                     // titlebar drag started
    std::function<void(const std::string& path, const std::string& which)> openFolder;  // show a folder and identify its originating card
    // Microsoft's sign-in page in a window of the launcher: opens startUrl, and calls done(address, "") with the first address that begins with
    // redirectPrefix (the window is closed), or done("", "cancelled") when the player closes the window, or done("", reason) when it cannot be
    // shown. done runs on the window's thread.
    std::function<void(const std::string& startUrl, const std::string& redirectPrefix, std::function<void(const std::string& redirectedUrl, const std::string& error)> done)> beginSignIn;
    std::function<void()> cancelSignIn;                  // close that window (the player cancelled in the UI)
    // Set where the game is not a program of its own to run (Android: it is a part of the app): called with the arguments the client would have been given
    // and the account's Minecraft token (empty for a local offline profile). The launcher then installs no bundled client and does not wait for the game.
    std::function<void(const std::vector<std::string>& arguments, const std::string& token)> startGame;
};

// Everything the launcher does, behind one door: the UI sends JSON messages (handleMessage) and is sent the whole state as JSON
// whenever it changes. No window code in here, so the logic runs and is tested without one.
//
//   phase  setup -> signin -> home          setup: the first-run installation (and again after an update that changes what it does)
//                                            signin: Microsoft account (its own page in a window of the launcher); home: signed in, ownership checked, Launch
//
// Messages (JSON {"id", "method", "params"}; the answer is {"id", "ok", "result" | "error"}):
//   uiReady, getState, setGameRunning{running}, signIn, startOffline{name}, cancelSignIn, signOut, recheck, launch, cancelLaunch, retrySetup, openUrl{url}, openFolder{which}, selectFolder{which,path}, setSetting{key,value}, minimize, maximize, quit
//   searchMods{query,loader,offset}, installMod{projectId,title,loader}: the Mods tab (Modrinth). They need the network, which the window's thread must not wait for, so handleMessage returns
//   at once with an empty string and the answer ({"id", "ok", ...}, the same form) is sent through hooks.emit when it is there. state.mods holds the mods that are installed.
class App {
public:
    App(HttpClient& http, AppOptions options, AppHooks hooks, Blob bundledClient);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    [[nodiscard]] std::string handleMessage(const std::string& message);
    [[nodiscard]] std::string stateJson() const;
    [[nodiscard]] static bool autoUpdate();
    void shutdown();
    void waitIdle();  // until the current background job (if any) has finished: for tests

private:
    void uiReady();
    void readGameOptions();
    void beginBoot();
    bool restoreOfflineAccount();
    // The folder the client is given as --data: this version's own when its tables are installed, else another complete
    // version's folder already in this launcher's game directory (the 26.4 assets with the 26.3 world data while 26.4's
    // tables have not been exported).
    std::optional<std::filesystem::path> usableGameData() const;

    bool startJob(const char* name, std::function<void()> fn);
    void setupJob();
    void signInJob();
    void silentSignInJob();
    void finishSignIn(const MicrosoftTokens& tokens);
    [[nodiscard]] std::string fetchAvatar(const std::string& skinUrl);
    void launchJob();
    void mockJob(const std::string& which);
    void applyMockState(const std::string& which);

    // The Mods tab: its own worker, so that a search or a download never waits for (or holds up) the game's own jobs.
    // Every queued job carries the id of the message that asked for it, so a dropped or failed job still
    // answers instead of leaving the page's spinner (or an "already being installed" busy flag) stuck.
    struct ModsTask {
        std::function<void()> work;
        nlohmann::json id;
        std::function<void()> cleanup;  // called if the job never runs or throws
    };
    void enqueueMods(std::function<void()> task, const nlohmann::json& id = {}, std::function<void()> cleanup = {});
    void modsLoop();
    void answerLater(const nlohmann::json& id, bool ok, const nlohmann::json& resultOrError);
    void searchModsTask(const nlohmann::json& id, int generation, std::string text, std::string loader, int offset, std::string gameVersion, std::string sort);
    void installModTask(const nlohmann::json& id, std::string projectId, std::string title, std::string loader);
    // Shader packs
    void searchShadersTask(const nlohmann::json& id, int generation, std::string text, int offset, std::string sort);
    void installShaderTask(const nlohmann::json& id, std::string projectId, std::string title);
    void removeShaderTask(const nlohmann::json& id, std::string packId);
    // Resource packs (the client's <game>/resourcepacks folder, switched on through falcon_options.txt)
    void searchPacksTask(const nlohmann::json& id, int generation, std::string text, int offset, std::string gameVersion, std::string sort);
    void installResourcePackTask(const nlohmann::json& id, std::string projectId, std::string title);
    void removeResourcePackTask(const nlohmann::json& id, std::string packId);
    [[nodiscard]] nlohmann::json mockShaderSearch(const std::string& text, int offset, int limit) const;
    [[nodiscard]] nlohmann::json loadInstalledMods() const;
    [[nodiscard]] nlohmann::json loadInstalledShaders() const;
    [[nodiscard]] nlohmann::json loadInstalledResourcePacks() const;
    [[nodiscard]] std::vector<std::string> enabledResourcePacks() const;
    [[nodiscard]] std::filesystem::path modsDir() const;
    [[nodiscard]] std::filesystem::path modsIndexFile() const;
    // The folder the client plays from (options and shader packs live there): the same one the client picks when
    // the launcher starts it, ~/.minecraft, or Falcon's own data folder when there is no home. Android uses the
    // FALCON_GAME_DIR selected by its activities, and the versioned downloads live under it as <version> folders.
    [[nodiscard]] std::filesystem::path clientGameDir() const;
    [[nodiscard]] std::filesystem::path shaderpacksDir() const;
    [[nodiscard]] std::filesystem::path shaderpacksIndexFile() const;
    [[nodiscard]] std::filesystem::path resourcepacksDir() const;
    [[nodiscard]] std::filesystem::path resourcepacksIndexFile() const;
    // Worlds, for the Saves page: downloaded into the client's saves folder, listed from what is there.
    void searchWorldsTask(const nlohmann::json& id, int generation, std::string text, int offset, std::string gameVersion, std::string sort);
    void getProjectTask(const nlohmann::json& id, std::string query);
    void installWorldTask(const nlohmann::json& id, std::string projectId, std::string title);
    [[nodiscard]] nlohmann::json loadInstalledWorlds() const;
    [[nodiscard]] std::filesystem::path savesDir() const;
    bool modsSleep(int milliseconds);

    bool sleepUnlessCancelled(int milliseconds);
    void mutate(const std::function<void(nlohmann::json&)>& change);
    void setStep(const std::string& id, const std::string& status, const std::string& detail = {});
    void setAuthError(const Error& error);
    void setGameError(const Error& error);
    void setGameProgress(const std::string& status, const InstallProgress& p);
    [[nodiscard]] std::string gameIdleStatus() const;

    [[nodiscard]] static nlohmann::json loadConfig();
    bool saveConfig(const nlohmann::json& config) const;
    [[nodiscard]] std::filesystem::path accountFile() const;

    HttpClient& http_;
    AppOptions options_;
    AppHooks hooks_;
    Blob client_;
    AuthService auth_;
    GameFiles files_;
    Modrinth modrinth_;

    mutable std::mutex mutex_;
    nlohmann::json state_;
    std::atomic<bool> cancel_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<bool> busy_{false};
    std::atomic<bool> booted_{false};
    std::thread job_;
    std::string avatar_;  // the signed-in player's head as a data address (guarded by mutex_, like state_)

    std::mutex modsMutex_;
    std::condition_variable modsWake_;
    std::deque<ModsTask> modsQueue_;
    std::thread modsThread_;
    bool modsStop_ = false;           // (guarded by modsMutex_)
    std::atomic<int> modsPending_{0};  // tasks queued or running
    std::atomic<int> modsSearchGeneration_{0};
    std::atomic<int> shadersSearchGeneration_{0};
    std::atomic<int> packsSearchGeneration_{0};
    std::atomic<int> worldsSearchGeneration_{0};
    std::atomic<bool> modsCancel_{false};
};

}  // namespace launcher
