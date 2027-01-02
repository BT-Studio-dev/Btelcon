#include "app.hpp"

#include "falcon/platform/dirs.hpp"
#include "falcon/worldgen/random.hpp"
#include "falcon/shaderpacks/shader_packs.hpp"
#include "falcon/assets/zip_archive.hpp"
#include "falcon/mods/mod_info.hpp"
#include "falcon/util/options_file.hpp"
#include "avatar.hpp"
#include "secure_store.hpp"
#include "util.hpp"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#elif !defined(__ANDROID__)
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <vector>

extern char** environ;
#endif

#include <algorithm>
#include <chrono>
#include <fstream>
#include <condition_variable>
#include <cstdlib>

#ifndef FALCON_LAUNCHER_VERSION
#define FALCON_LAUNCHER_VERSION "0.0.0"
#endif
// The publisher named when the launcher is built (-DFALCON_LAUNCHER_PUBLISHER=...): the client's signature must then be from it. Empty (the default,
// and every build made before a certificate exists) means any valid signature is accepted, and an unsigned client is reported and allowed.
#ifndef FALCON_LAUNCHER_PUBLISHER
#define FALCON_LAUNCHER_PUBLISHER ""
#endif

namespace launcher {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

#ifdef _WIN32
std::string clipboardText() {
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    if (const HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* text = static_cast<const wchar_t*>(GlobalLock(data))) {
            out = narrow(std::wstring(text, wcsnlen(text, 8192)));
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    while (!out.empty() && static_cast<unsigned char>(out.back()) <= ' ') out.pop_back();
    return out;
}
#endif

constexpr int kSetupVersion = 1;  // raise it when setup does something new: it then runs again once


json errorJson(const Error& e) { return json{{"code", e.code}, {"message", e.message}}; }

json stepJson(const char* id, const char* label) { return json{{"id", id}, {"label", label}, {"status", "pending"}, {"detail", ""}}; }

// How long a full check of the account is good for (the token refreshed, and the entitlements and the profile read from Microsoft): a start inside that window goes straight
// on. The check used to be made on every start, which is what made starting the game slow; the client is still given a fresh token, which it needs for its own check.
constexpr std::int64_t kAccountCheckSeconds = 24 * 60 * 60;

std::int64_t nowSeconds() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

// What the launcher keeps between starts (account.bin, encrypted): the refresh token that renews the sign-in, and the Minecraft access token the client is started with, so that
// starting the game asks Microsoft for nothing at all while that token is still good. A file from an older launcher (the refresh token alone) is still read.
struct SavedSignIn {
    std::string refresh;
    std::string access;            // for api.minecraftservices.com, what the client is given
    std::int64_t accessAt = 0;     // when it was issued (seconds since the epoch)
    std::int64_t accessLife = 0;   // how long it lasts
};

// The access token is renewed this long before it runs out, so the client is never handed one with seconds left.
constexpr std::int64_t kAccessTokenMarginSeconds = 10 * 60;

SavedSignIn readSignIn(const std::filesystem::path& file) {
    SavedSignIn out;
    const auto text = unprotectFromFile(file);
    if (!text) return out;
    const json j = json::parse(*text, nullptr, false);
    if (j.is_object() && j.contains("refresh")) {
        out.refresh = j.value("refresh", std::string());
        out.access = j.value("access", std::string());
        out.accessAt = j.value("accessAt", static_cast<std::int64_t>(0));
        out.accessLife = j.value("accessLife", static_cast<std::int64_t>(0));
        return out;
    }
    out.refresh = *text;  // (an older file: the refresh token alone)
    return out;
}

void writeSignIn(const std::filesystem::path& file, const SavedSignIn& signIn) {
    const json j{{"refresh", signIn.refresh}, {"access", signIn.access}, {"accessAt", signIn.accessAt}, {"accessLife", signIn.accessLife}};
    protectToFile(file, j.dump());
}

bool accessStillGood(const SavedSignIn& signIn) {
    return !signIn.access.empty() && signIn.accessLife > 0 && nowSeconds() < signIn.accessAt + signIn.accessLife - kAccessTokenMarginSeconds;
}

// The account the last full check found, while that check is still fresh: what the home screen shows and what a launch goes with.
bool freshAccount(const json& config, json& account) {
    if (!config.contains("accountCheck") || !config["accountCheck"].is_object()) return false;
    const json& cached = config["accountCheck"];
    if (!cached.value("owns", false) || !cached.value("hasProfile", false)) return false;
    if (nowSeconds() - cached.value("at", static_cast<std::int64_t>(0)) > kAccountCheckSeconds) return false;
    account = json{{"name", cached.value("name", std::string())}, {"uuid", cached.value("uuid", std::string())}, {"owns", true}, {"hasProfile", true},
                   {"avatar", cached.value("avatar", std::string()).empty() ? steveAvatar() : cached.value("avatar", std::string())}, {"offline", false}};
    return !account["name"].get<std::string>().empty();
}

json accountJson(const MinecraftAccount& a, const std::string& avatar) {
    return json{{"name", a.name}, {"uuid", a.uuid}, {"owns", a.ownsGame}, {"hasProfile", a.hasProfile}, {"avatar", avatar.empty() ? steveAvatar() : avatar}, {"offline", false}};
}

bool validOfflineName(const std::string& name) {
    if (name.empty() || name.size() > 16) return false;
    for (const unsigned char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

bool validOfflineUuid(const std::string& uuid) {
    if (uuid.size() != 32) return false;
    for (const unsigned char c : uuid) {
        if (!((c >= 'a' && c <= 'f') || (c >= '0' && c <= '9'))) return false;
    }
    return true;
}

std::string offlineUuid(const std::string& name) {
    // Java's UUID.nameUUIDFromBytes("OfflinePlayer:" + name), as used by offline Minecraft servers.
    const std::string input = "OfflinePlayer:" + name;
    auto hash = falcon::worldgen::md5(input.data(), input.size());
    hash[6] = static_cast<std::uint8_t>((hash[6] & 0x0fu) | 0x50u);  // version 3 (MD5)
    hash[8] = static_cast<std::uint8_t>((hash[8] & 0x3fu) | 0x80u);  // RFC 4122 variant
    return toHex(hash.data(), hash.size());
}

json makeOfflineAccount(const std::string& name) {
    return json{{"name", name}, {"uuid", offlineUuid(name)}, {"owns", false}, {"hasProfile", true}, {"avatar", steveAvatar()}, {"offline", true}};
}

bool readOfflineAccount(const json& config, json& account) {
    if (!config.contains("offlineAccount") || !config["offlineAccount"].is_object()) return false;
    const json& saved = config["offlineAccount"];
    const std::string name = saved.value("name", std::string()), uuid = saved.value("uuid", std::string());
    if (!validOfflineName(name) || !validOfflineUuid(uuid) || uuid != offlineUuid(name)) return false;
    account = json{{"name", name}, {"uuid", uuid}, {"owns", false}, {"hasProfile", true}, {"avatar", steveAvatar()}, {"offline", true}};
    return true;
}

// The demo mode and accounts without a downloaded skin use the same blocky Steve-like face.
std::string mockAvatar() { return steveAvatar(); }

std::string dump(const json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }

std::string stringParam(const json& params, const char* key) {
    if (params.is_object() && params.contains(key) && params[key].is_string()) return params[key].get<std::string>();
    return {};
}

#ifdef _WIN32
// "a" "b c" -> "a" "b c" quoted for CreateProcess.
std::wstring quoteArg(const std::wstring& arg) {
    std::wstring out = L"\"";
    for (const wchar_t c : arg) {
        if (c == L'"') out += L'\\';
        out += c;
    }
    return out + L"\"";
}

constexpr const char* kPlatform = "windows";
constexpr const char* kRuntimeStep = "Checking the web runtime";
constexpr const char* kShortcutStep = "Adding a Start menu shortcut";
constexpr const char* kRuntimeDone = "Microsoft Edge WebView2 is installed";
#elif defined(__APPLE__)
constexpr const char* kPlatform = "macos";
constexpr const char* kRuntimeStep = "Checking the web view";
constexpr const char* kShortcutStep = "Preparing the launcher";
constexpr const char* kRuntimeDone = "WKWebView is available";
#elif defined(__ANDROID__)
constexpr const char* kPlatform = "android";
constexpr const char* kRuntimeStep = "Checking the web view";
constexpr const char* kShortcutStep = "Preparing the app";
constexpr const char* kRuntimeDone = "The system web view is available";
#else
constexpr const char* kPlatform = "linux";
constexpr const char* kRuntimeStep = "Checking the web view";
constexpr const char* kShortcutStep = "Adding an application menu entry";
constexpr const char* kRuntimeDone = "WebKitGTK is installed";
#endif

// The client's log for the Logs tab (the game writes it, see docs/LOGS.md in the repository): latest.log while a run is in progress, else the newest log of a run that ended, which
// is named by the time it started (2026-11-17_22-40-57.log; -crash and -unclean when it did not end cleanly). The launcher's own log (launcher.log) and the crash reports are not it.
fs::path clientLogFile() {
    const fs::path dir = dataRoot() / "logs";
    std::error_code ec;
    if (fs::exists(dir / "latest.log", ec)) return dir / "latest.log";
    fs::path best;
    std::string bestName;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        const std::string name = narrow(entry.path().filename().wstring());
        const bool dated = name.size() >= 23 && name.compare(name.size() - 4, 4, ".log") == 0 && name[4] == '-' && name[7] == '-' && name[10] == '_' && name[13] == '-' && name[16] == '-' &&
                           name[0] >= '0' && name[0] <= '9';
        if (dated && name > bestName) {
            bestName = name;
            best = entry.path();
        }
    }
    return best;
}

}  // namespace

// Where the downloaded game files live (<root>/<version>/...). On Android that is the selected
// game folder (FALCON_GAME_DIR: the visible btelcon/games when all-files access was granted, else
// the app-private game folder), so LauncherActivity's folder migration and this root can never
// disagree — disagreeing is what orphaned finished downloads in the other folder while the Game
// files card said "Not downloaded yet". Elsewhere it stays Falcon's own game folder, apart from
// the client's ~/.minecraft.
fs::path gameFilesRoot() {
#ifdef __ANDROID__
    return falcon::minecraftDir().value_or(dataRoot() / "game");
#else
    return dataRoot() / "game";
#endif
}

App::App(HttpClient& http, AppOptions options, AppHooks hooks, Blob bundledClient)
    : http_(http), options_(std::move(options)), hooks_(std::move(hooks)), client_(bundledClient), auth_(http, options_.clientId), files_(http, gameFilesRoot(), options_.tables), modrinth_(http) {
    const bool mock = options_.mock || !options_.mockState.empty();
    // The shader pack the client last had on (it keeps the choice in falcon_options.txt). Read now so the
    // Shaders tab starts on the truth instead of showing every installed pack as enabled.
    std::string enabledShader;
    std::vector<std::string> enabledPacks;
    int defaultSkin = -1;
    std::string palette = "crimson";
    if (!mock) {
        const falcon::OptionsFile gameOptions = falcon::OptionsFile::load(clientGameDir() / "falcon_options.txt");
        enabledShader = gameOptions.getString("shaderPack");
        // The resource packs the client has on (falcon_options.txt keeps them as one '|' joined list of ids).
        const std::string packList = gameOptions.getString("resourcePacks");
        std::size_t at = 0;
        while (at <= packList.size()) {
            const std::size_t bar = packList.find('|', at);
            std::string packId = packList.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
            if (!packId.empty()) enabledPacks.push_back(packId);
            if (bar == std::string::npos) break;
            at = bar + 1;
        }
        // The launcher color theme (Settings), kept to the named palettes the UI offers.
        {
            const json savedPalette = loadConfig().value("palette", json("crimson"));
            if (savedPalette.is_string()) palette = savedPalette.get<std::string>();
            static const char* paletteChoices[] = {"crimson", "embermire", "velvet-rose", "mistwave", "glacier", "verdant", "urban-ash", "forest-dawn"};
            bool paletteKnown = false;
            for (const char* choice : paletteChoices) paletteKnown = paletteKnown || palette == choice;
            if (!paletteKnown) palette = "crimson";
        }
        const int savedSkin = gameOptions.getInt("defaultSkin", -1);
        defaultSkin = savedSkin >= -1 && savedSkin <= 17 ? savedSkin : -1;
    }
#ifdef __ANDROID__
    // Android keeps downloaded version files apart from the player's options and saves.
    const fs::path shownGameDir = clientGameDir();
#else
    const fs::path shownGameDir = files_.versionDir(options_.gameVersion);
#endif
    state_ = json{{"phase", "boot"},
                  {"app", {{"version", FALCON_LAUNCHER_VERSION}, {"mock", mock}, {"gameVersion", options_.gameVersion}, {"clientBundled", !client_.empty() || static_cast<bool>(hooks_.startGame)}, {"gameDir", narrow(shownGameDir.wstring())}, {"logsDir", narrow((dataRoot() / "logs").wstring())}, {"platform", kPlatform}}},
                  {"setup", {{"steps", json::array()}, {"error", nullptr}}},
                  {"auth", {{"configured", auth_.configured() || mock}, {"status", "signedOut"}, {"message", ""}, {"error", nullptr}}},
                  {"account", nullptr},
                  {"game", {{"status", gameIdleStatus()}, {"phase", ""}, {"label", ""}, {"done", 0}, {"total", 0}, {"error", nullptr}, {"version", options_.gameVersion}, {"data", mock || usableGameData().has_value()}}},
                  {"settings", {{"keepOpen", true}, {"autoUpdate", true}, {"darkTheme", !mock && loadConfig().value("darkTheme", false)}, {"palette", palette}, {"fullscreen", false}, {"vsync", true}, {"defaultSkin", defaultSkin}}},
                  {"mods", {{"dir", narrow(modsDir().wstring())}, {"gameVersion", options_.gameVersion}, {"installed", json::object()}, {"busy", json::object()}}},
                  {"shaders", {{"dir", narrow(shaderpacksDir().wstring())}, {"gameVersion", options_.gameVersion}, {"installed", json::object()}, {"busy", json::object()}, {"enabled", enabledShader}}},
                  {"resourcepacks", {{"dir", narrow(resourcepacksDir().wstring())}, {"gameVersion", options_.gameVersion}, {"installed", json::object()}, {"busy", json::object()}, {"enabled", json(enabledPacks)}}},
                  {"worlds", {{"dir", narrow(savesDir().wstring())}, {"busy", json::object()}, {"installed", json::array()}}}};
}

App::~App() { shutdown(); }

void App::shutdown() {
    stopping_ = true;
    cancel_ = true;
    modsCancel_ = true;
    {
        std::lock_guard<std::mutex> lock(modsMutex_);
        modsStop_ = true;
    }
    modsWake_.notify_all();
    if (modsThread_.joinable()) modsThread_.join();
    if (job_.joinable()) job_.join();
}

void App::waitIdle() {
    while (busy_.load() || modsPending_.load() > 0) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (job_.joinable()) job_.join();
}

std::string App::stateJson() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return dump(state_);
}

void App::mutate(const std::function<void(json&)>& change) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        change(state_);
        text = dump(state_);
    }
    if (hooks_.emit) hooks_.emit("{\"event\":\"state\",\"state\":" + text + "}");
}

void App::setStep(const std::string& id, const std::string& status, const std::string& detail) {
    mutate([&](json& s) {
        for (json& step : s["setup"]["steps"]) {
            if (step["id"] == id) {
                step["status"] = status;
                step["detail"] = detail;
            }
        }
    });
}

void App::setAuthError(const Error& error) {
    logLine("sign-in problem: " + error.code + ": " + error.message);
    mutate([&](json& s) {
        s["phase"] = "signin";
        s["auth"]["status"] = "signedOut";
        s["auth"]["message"] = "";
        s["auth"]["error"] = errorJson(error);
    });
}

void App::setGameError(const Error& error) {
    logLine("game problem: " + error.code + ": " + error.message);
    const std::string idle = gameIdleStatus();
    mutate([&](json& s) {
        s["game"]["status"] = idle;
        s["game"]["error"] = errorJson(error);
    });
}

void App::setGameProgress(const std::string& status, const InstallProgress& p) {
    mutate([&](json& s) {
        s["game"]["status"] = status;
        s["game"]["phase"] = p.phase;
        s["game"]["label"] = p.label;
        s["game"]["done"] = p.done;
        s["game"]["total"] = p.total;
        s["game"]["error"] = nullptr;
    });
}

std::string App::gameIdleStatus() const { return files_.isInstalled(options_.gameVersion) ? "ready" : "missing"; }

std::optional<fs::path> App::usableGameData() const {
    if (const auto own = files_.findGameData(options_.gameVersion)) return own;
    return files_.findOtherGameData(options_.gameVersion);
}

fs::path App::accountFile() const { return dataRoot() / "account.bin"; }

json App::loadConfig() {
    std::string text;
    if (readFile(dataRoot() / "launcher.json", text)) {
        json j = json::parse(text, nullptr, false);
        if (j.is_object()) return j;
    }
    return json::object();
}

bool App::autoUpdate() {
    const json config = loadConfig();
    return !config.contains("autoUpdate") || config["autoUpdate"] != false;
}

bool App::saveConfig(const json& config) const { return writeFileAtomic(dataRoot() / "launcher.json", dump(config)); }

bool App::sleepUnlessCancelled(int milliseconds) {
    for (int waited = 0; waited < milliseconds; waited += 100) {
        if (cancel_.load() || stopping_.load()) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(100, milliseconds - waited)));
    }
    return !(cancel_.load() || stopping_.load());
}

bool App::startJob(const char* name, std::function<void()> fn) {
    bool expected = false;
    if (!busy_.compare_exchange_strong(expected, true)) return false;
    if (job_.joinable()) job_.join();
    cancel_ = false;
    job_ = std::thread([this, name = std::string(name), fn = std::move(fn)] {
        try {
            fn();
        } catch (const std::exception& e) {
            logLine("job '" + name + "' failed: " + e.what());
        }
        busy_ = false;
    });
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Messages from the UI
// ---------------------------------------------------------------------------------------------------------------------------

std::string App::handleMessage(const std::string& message) {
    const json request = json::parse(message, nullptr, false);
    if (request.is_discarded() || !request.is_object()) return dump(json{{"id", nullptr}, {"ok", false}, {"error", {{"code", "bad_message"}, {"message", "not JSON"}}}});
    const json id = request.contains("id") ? request["id"] : json(nullptr);
    const std::string method = request.contains("method") && request["method"].is_string() ? request["method"].get<std::string>() : std::string();
    const json params = request.contains("params") ? request["params"] : json::object();
    const auto ok = [&](json result = json::object()) { return dump(json{{"id", id}, {"ok", true}, {"result", std::move(result)}}); };
    const auto fail = [&](const char* code, const std::string& text) { return dump(json{{"id", id}, {"ok", false}, {"error", {{"code", code}, {"message", text}}}}); };

    if (method == "uiReady") {
        uiReady();
        return ok();
    }
    if (method == "getState") return ok(json::parse(stateJson()));
    if (method == "setGameRunning") {
        if (!params.is_object() || !params.contains("running") || !params["running"].is_boolean()) return fail("bad_state", "The running state must be true or false.");
        const bool running = params["running"].get<bool>();
        const std::string idle = running ? std::string() : gameIdleStatus();
        mutate([&](json& s) {
            const std::string status = s["game"]["status"].get<std::string>();
            const std::string phase = s["game"]["phase"].get<std::string>();
            const bool starting = status == "working" && phase == "start";
            if (running) {
                // A late running event must not interrupt an active download.
                if (status == "working" && !starting) return;
                s["game"]["status"] = "running";
                s["game"]["phase"] = "running";
                s["game"]["label"] = "Btelcon New is running";
                s["game"]["done"] = 0;
                s["game"]["total"] = 0;
                s["game"]["error"] = nullptr;
            } else {
                // GameActivity also reports a failed start as stopped. Do not let a stale stopped
                // event erase a newer download's progress.
                if (status != "running" && !starting) return;
                s["game"]["status"] = idle;
                s["game"]["phase"] = "";
                s["game"]["label"] = "";
                s["game"]["done"] = 0;
                s["game"]["total"] = 0;
            }
        });
        return ok();
    }
    if (method == "signIn") {
        if (!startJob("signin", [this] { options_.mock ? mockJob("signIn") : signInJob(); })) return fail("busy", "Something else is in progress.");
        return ok();
    }
    if (method == "startOffline") {
        if (busy_.load()) return fail("busy", "Something else is in progress.");
        const std::string name = stringParam(params, "name");
        if (!validOfflineName(name)) {
            const Error error{"bad_name", "Use 1-16 letters, numbers, or underscores for the offline player name."};
            return fail(error.code.c_str(), error.message);
        }
        if (hooks_.cancelSignIn) hooks_.cancelSignIn();
        json account = makeOfflineAccount(name);
        if (!options_.mock && options_.mockState.empty()) {
            json config = loadConfig();
            config.erase("signInSuppressed");
            config["offlineAccount"] = json{{"name", name}, {"uuid", account["uuid"]}};
            if (!saveConfig(config)) {
                const Error error{"disk", "Could not save the offline player profile."};
                setAuthError(error);
                return fail(error.code.c_str(), error.message);
            }
        }
        avatar_.clear();
        const std::string idle = gameIdleStatus();
        mutate([&](json& s) {
            s["phase"] = "home";
            s["auth"]["status"] = "signedIn";
            s["auth"]["message"] = "";
            s["auth"]["error"] = nullptr;
            s["account"] = account;
            s["game"]["status"] = idle;
            s["game"]["data"] = usableGameData().has_value();
            s["game"]["error"] = nullptr;
        });
        logLine("using a local offline player profile; no Microsoft token or ownership check (offline-mode servers only)");
        return ok(account);
    }
    if (method == "cancelSignIn" || method == "cancelLaunch") {
        cancel_ = true;
        return ok();
    }
    if (method == "signOut") {
        cancel_ = true;
        if (hooks_.cancelSignIn) hooks_.cancelSignIn();
        bool offline = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            offline = state_["account"].is_object() && state_["account"].value("offline", false);
        }
        std::error_code ec;
        // Removing an offline profile must not erase a Microsoft sign-in that was saved before it.
        if (!offline) fs::remove(accountFile(), ec);
        if (!options_.mock && options_.mockState.empty()) {
            json config = loadConfig();
            config["signInSuppressed"] = true;
            config.erase("offlineAccount");
            if (!saveConfig(config)) logLine("could not save the signed-out state");
        }
        mutate([&](json& s) {
            avatar_.clear();
            s["phase"] = "signin";
            s["account"] = nullptr;
            s["auth"]["status"] = "signedOut";
            s["auth"]["error"] = nullptr;
            s["auth"]["message"] = "";
        });
        return ok();
    }
    if (method == "recheck") {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_["account"].is_object() && state_["account"].value("offline", false))
                return fail("offline", "An offline profile has no Microsoft account to recheck. Remove the offline profile to use Microsoft sign-in.");
        }
        if (!startJob("recheck", [this] { options_.mock ? mockJob("signIn") : silentSignInJob(); })) return fail("busy", "Something else is in progress.");
        return ok();
    }
    if (method == "launch") {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!state_["account"].is_object()) return fail("not_signed_in", "Sign in first.");
        }
        if (!startJob("launch", [this] { options_.mock ? mockJob("launch") : launchJob(); })) return fail("busy", "Something else is in progress.");
        return ok();
    }
    if (method == "retrySetup") {
        if (!startJob("setup", [this] { options_.mock ? mockJob("boot") : setupJob(); })) return fail("busy", "Something else is in progress.");
        return ok();
    }
    if (method == "openUrl") {
        const std::string url = stringParam(params, "url");
        if (!isSafeWebUrl(url)) return fail("bad_url", "Only https addresses can be opened.");
        openInBrowser(url);
        return ok();
    }
    if (method == "searchMods") {
        const std::string text = stringParam(params, "query");
        const std::string loader = stringParam(params, "loader");
        const std::string gameVersion = params.is_object() && params.contains("gameVersion") && params["gameVersion"].is_string() ? params["gameVersion"].get<std::string>() : options_.gameVersion;
        const std::string sort = stringParam(params, "sort");
        const int offset = params.is_object() && params.contains("offset") && params["offset"].is_number_integer() ? std::max(0, params["offset"].get<int>()) : 0;
        const int generation = ++modsSearchGeneration_;
        enqueueMods([this, id, generation, text, loader, offset, gameVersion, sort] { searchModsTask(id, generation, text, loader, offset, gameVersion, sort); }, id);
        return {};  // (the answer comes through hooks_.emit when the network has answered)
    }
    if (method == "installMod") {
        const std::string projectId = stringParam(params, "projectId");
        if (!Modrinth::isProjectId(projectId)) return fail("bad_project", "That is not a Modrinth project.");
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_["mods"]["busy"].contains(projectId)) return fail("busy", "That mod is already being installed.");
        }
        const std::string title = stringParam(params, "title").substr(0, 200);
        const std::string loader = stringParam(params, "loader");
        mutate([&](json& s) { s["mods"]["busy"][projectId] = "Looking for the file…"; });
        enqueueMods([this, id, projectId, title, loader] { installModTask(id, projectId, title, loader); }, id,
                    [this, projectId] { mutate([&](json& s) { s["mods"]["busy"].erase(projectId); }); });
        return {};
    }
    if (method == "searchShaders") {
        const std::string text = stringParam(params, "query");
        const int offset = params.is_object() && params.contains("offset") && params["offset"].is_number_integer() ? std::max(0, params["offset"].get<int>()) : 0;
        const std::string sort = stringParam(params, "sort");
        const int generation = ++shadersSearchGeneration_;
        enqueueMods([this, id, generation, text, offset, sort] { searchShadersTask(id, generation, text, offset, sort); }, id);
        return {};  // (the answer comes through hooks_.emit when the network has answered)
    }
    if (method == "installShader") {
        const std::string projectId = stringParam(params, "projectId");
        if (!Modrinth::isProjectId(projectId)) return fail("bad_project", "That is not a Modrinth project.");
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_["shaders"]["busy"].contains(projectId)) return fail("busy", "That shader pack is already being installed.");
        }
        const std::string title = stringParam(params, "title").substr(0, 200);
        mutate([&](json& s) { s["shaders"]["busy"][projectId] = "Downloading…"; });
        enqueueMods([this, id, projectId, title] { installShaderTask(id, projectId, title); }, id,
                    [this, projectId] { mutate([&](json& s) { s["shaders"]["busy"].erase(projectId); }); });
        return {};
    }
    if (method == "getProject") {
        const std::string query = stringParam(params, "id").substr(0, 64);
        enqueueMods([this, id, query] { getProjectTask(id, query); }, id);
        return {};
    }
    if (method == "searchResourcePacks") {
        const std::string text = stringParam(params, "query");
        const int offset = params.is_object() && params.contains("offset") && params["offset"].is_number_integer() ? std::max(0, params["offset"].get<int>()) : 0;
        const std::string gameVersion = params.is_object() && params.contains("gameVersion") && params["gameVersion"].is_string() ? params["gameVersion"].get<std::string>() : options_.gameVersion;
        const std::string sort = stringParam(params, "sort");
        const int generation = ++packsSearchGeneration_;
        enqueueMods([this, id, generation, text, offset, gameVersion, sort] { searchPacksTask(id, generation, text, offset, gameVersion, sort); }, id);
        return {};  // (the answer comes through hooks_.emit when the network has answered)
    }
    if (method == "installResourcePack") {
        const std::string projectId = stringParam(params, "projectId");
        if (!Modrinth::isProjectId(projectId)) return fail("bad_project", "That is not a Modrinth project.");
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_["resourcepacks"]["busy"].contains(projectId)) return fail("busy", "That resource pack is already being installed.");
        }
        const std::string title = stringParam(params, "title").substr(0, 200);
        mutate([&](json& s) { s["resourcepacks"]["busy"][projectId] = "Downloading…"; });
        enqueueMods([this, id, projectId, title] { installResourcePackTask(id, projectId, title); }, id,
                    [this, projectId] { mutate([&](json& s) { s["resourcepacks"]["busy"].erase(projectId); }); });
        return {};
    }
    if (method == "removeResourcePack") {
        const std::string packId = stringParam(params, "id");
        if (packId.empty()) return fail("bad_pack", "No resource pack id.");
        enqueueMods([this, id, packId] { removeResourcePackTask(id, packId); }, id);
        return {};
    }
    if (method == "enableResourcePack") {
        const std::string file = stringParam(params, "id");
        const bool enabled = params.is_object() && params.contains("enabled") && params["enabled"].is_boolean() ? params["enabled"].get<bool>() : true;
        // Only a pack this page lists may be switched: the id sent is its file name in the resourcepacks folder.
        bool listed = false;
        for (const auto& [projectId, entry] : loadInstalledResourcePacks().items()) {
            (void)projectId;
            if (entry.value("file", "") == file) listed = true;
        }
        if (!listed) return fail("not_found", "No resource pack called " + file + ".");
        std::vector<std::string> ids = enabledResourcePacks();
        const std::string packId = "file/" + file;
        ids.erase(std::remove(ids.begin(), ids.end(), packId), ids.end());
        if (enabled) ids.push_back(packId);
        std::string joined;
        for (const std::string& one : ids) joined += (joined.empty() ? "" : "|") + one;
        falcon::OptionsFile options = falcon::OptionsFile::load(clientGameDir() / "falcon_options.txt");
        options.set("resourcePacks", joined);
        if (!options.save(clientGameDir() / "falcon_options.txt")) return fail("disk", "The resource pack choice could not be saved.");
        mutate([&](json& s) { s["resourcepacks"]["enabled"] = json(ids); });
        return ok();
    }
    if (method == "searchWorlds") {
        const std::string text = stringParam(params, "query");
        const int offset = params.is_object() && params.contains("offset") && params["offset"].is_number_integer() ? std::max(0, params["offset"].get<int>()) : 0;
        const std::string gameVersion = params.is_object() && params.contains("gameVersion") && params["gameVersion"].is_string() ? params["gameVersion"].get<std::string>() : options_.gameVersion;
        const std::string sort = stringParam(params, "sort");
        const int generation = ++worldsSearchGeneration_;
        enqueueMods([this, id, generation, text, offset, gameVersion, sort] { searchWorldsTask(id, generation, text, offset, gameVersion, sort); }, id);
        return {};
    }
    if (method == "installWorld") {
        const std::string projectId = stringParam(params, "projectId");
        if (!Modrinth::isProjectId(projectId)) return fail("bad_project", "That is not a Modrinth project.");
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_["worlds"]["busy"].contains(projectId)) return fail("busy", "That world is already being installed.");
        }
        const std::string title = stringParam(params, "title").substr(0, 200);
        mutate([&](json& s) { s["worlds"]["busy"][projectId] = "Downloading…"; });
        enqueueMods([this, id, projectId, title] { installWorldTask(id, projectId, title); }, id,
                    [this, projectId] { mutate([&](json& s) { s["worlds"]["busy"].erase(projectId); }); });
        return {};
    }
    if (method == "enableShader") {
        const std::string packId = stringParam(params, "id");
        if (packId.empty()) return fail("bad_shader", "No shader pack id.");
        // The id is the pack's file name, the name the client looks it up by.
        const falcon::ShaderPacks shaderPacks(shaderpacksDir());
        if (shaderPacks.find(packId) == nullptr) return fail("bad_shader", "No shader pack called " + packId + ".");
        mutate([&](json& s) { s["shaders"]["enabled"] = packId; });
        // The client reads its shader choice from falcon_options.txt (key "shaderPack", no space after the colon:
        // its parser keeps the text after ':' exactly). Written through the same reader/writer the game uses, so the
        // rest of the player's settings survive.
        falcon::OptionsFile options = falcon::OptionsFile::load(clientGameDir() / "falcon_options.txt");
        options.set("shaderPack", packId);
        if (!options.save(clientGameDir() / "falcon_options.txt")) logLine("could not save the shader choice to falcon_options.txt");
        answerLater(id, true, nlohmann::json{});
        return {};
    }
    if (method == "removeShader") {
        const std::string packId = stringParam(params, "id");
        if (packId.empty()) return fail("bad_shader", "No shader pack id.");
        bool wasEnabled = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            wasEnabled = state_["shaders"]["enabled"] == packId;
        }
        if (wasEnabled) {
            mutate([&](json& s) { s["shaders"]["enabled"] = ""; });
            falcon::OptionsFile options = falcon::OptionsFile::load(clientGameDir() / "falcon_options.txt");
            options.set("shaderPack", std::string());
            options.save(clientGameDir() / "falcon_options.txt");
        }
        enqueueMods([this, id, packId] { removeShaderTask(id, packId); }, id);
        return {};
    }
    if (method == "selectFolder") {
        const std::string which = stringParam(params, "which");
        const std::string path = stringParam(params, "path");
        if (path.empty() || !fs::path(path).is_absolute()) return fail("bad_folder", "Choose an absolute folder path.");
        // FolderActivity's result is display-only. Launch and install operations deliberately keep
        // using clientGameDir(), modsDir(), and shaderpacksDir(), not these display fields.
        if (which == "game") {
            mutate([&](json& s) { s["app"]["gameDir"] = path; });
        } else if (which == "logs") {
            mutate([&](json& s) { s["app"]["logsDir"] = path; });
        } else if (which == "mods") {
            mutate([&](json& s) { s["mods"]["dir"] = path; });
        } else if (which == "shaderpacks") {
            mutate([&](json& s) { s["shaders"]["dir"] = path; });
        } else {
            return fail("bad_folder", "Unknown folder card.");
        }
        return ok(json{{"path", path}, {"which", which}});
    }
    if (method == "openFolder") {
        const std::string which = stringParam(params, "which");
        fs::path folder = dataRoot();
        if (which == "logs") folder /= "logs";
        else if (which == "mods") folder = modsDir();
        else if (which == "shaderpacks") folder = shaderpacksDir();
        else if (which == "resourcepacks") folder = resourcepacksDir();
        else if (which == "saves") folder = savesDir();
        else if (which == "game") {
#ifdef __ANDROID__
            folder = clientGameDir();
#else
            folder = files_.versionDir(options_.gameVersion);
#endif
        }
        std::error_code ec;
        fs::create_directories(folder, ec);
        if (ec) return fail("disk", "Cannot create " + narrow(folder.wstring()) + ": " + ec.message());
        if (hooks_.openFolder) hooks_.openFolder(narrow(folder.wstring()), which);
        else openFolder(folder);
        return ok();
    }
    if (method == "setSetting") {
        const std::string key = stringParam(params, "key");
        if (key == "defaultSkin" && params.contains("value") && params["value"].is_number_integer()) {
            const int value = params["value"].get<int>();
            if (value < -1 || value > 17) return fail("bad_setting", "Default skin must be Automatic or one of the 18 default skins.");
            if (!options_.mock && options_.mockState.empty()) {
                falcon::OptionsFile gameOptions = falcon::OptionsFile::load(clientGameDir() / "falcon_options.txt");
                gameOptions.set("defaultSkin", value);
                if (!gameOptions.save(clientGameDir() / "falcon_options.txt")) return fail("disk", "Could not save the game's settings.");
            }
            mutate([&](json& s) { s["settings"]["defaultSkin"] = value; });
            return ok();
        }
        // Fullscreen and VSync are the game's own options: the switches write its falcon_options.txt, which it reads when it starts.
        if ((key == "fullscreen" || key == "vsync") && params.contains("value") && params["value"].is_boolean()) {
            const bool value = params["value"].get<bool>();
            if (!options_.mock && options_.mockState.empty()) {
                falcon::OptionsFile gameOptions = falcon::OptionsFile::load(clientGameDir() / "falcon_options.txt");
                gameOptions.set(key == "vsync" ? "enableVsync" : "fullscreen", value);
                if (!gameOptions.save(clientGameDir() / "falcon_options.txt")) return fail("disk", "Could not save the game's settings.");
            }
            mutate([&](json& s) { s["settings"][key] = value; });
            return ok();
        }
        if ((key == "keepOpen" || key == "autoUpdate" || key == "darkTheme") && params.contains("value") && params["value"].is_boolean()) {
            const bool value = params["value"].get<bool>();
            json config = loadConfig();
            config[key] = value;
            if (!saveConfig(config)) return fail("disk", "Could not save launcher settings.");
            mutate([&](json& s) { s["settings"][key] = value; });
            return ok();
        }
        if (key == "palette" && params.contains("value") && params["value"].is_string()) {
            const std::string value = params["value"].get<std::string>();
            static const char* paletteChoices[] = {"crimson", "embermire", "velvet-rose", "mistwave", "glacier", "verdant", "urban-ash", "forest-dawn"};
            bool known = false;
            for (const char* choice : paletteChoices) known = known || value == choice;
            if (!known) return fail("bad_setting", "Unknown color theme.");
            json config = loadConfig();
            config["palette"] = value;
            if (!saveConfig(config)) return fail("disk", "Could not save launcher settings.");
            mutate([&](json& s) { s["settings"]["palette"] = value; });
            return ok();
        }
        return fail("bad_setting", "Unknown setting.");
    }
    if (method == "quit" || method == "close") {
        if (hooks_.quit) hooks_.quit();
        return ok();
    }
    if (method == "maximize") {
        if (hooks_.maximize) hooks_.maximize();
        return ok();
    }
    if (method == "minimize") {
        if (hooks_.minimize) hooks_.minimize();
        return ok();
    }
    if (method == "getLog") {
        // The end of the client's log, for the page's Logs tab: the game's own log (the launcher's is not shown here). That is latest.log while the game runs, and when it does not,
        // the newest log of a run that ended (named by the time it started).
        std::string text;
        if (options_.mock || !options_.mockState.empty()) {
            text =
                "2026-11-14 18:02:19.150 INFO  [client] ---- Btelcon New 1.3.1 (Minecraft Java 26.4) ----\n"
                "2026-11-14 18:02:19.188 INFO  [gpu] vendor AMD; renderer Radeon RX 580; version 4.5.0 Core Profile Context\n"
                "2026-11-14 18:02:19.241 INFO  [options] render distance 8, simulation 6, LODs on (64 chunks, detail 2)\n"
                "2026-11-14 18:02:21.598 INFO  [world] playing world 'New World' (hills, seed 12345)\n"
                "2026-11-14 18:02:22.912 INFO  [world] spawn area loaded in 1.19 s\n"
                "2026-11-14 18:02:31.377 INFO  [render] 240 fps (4.2 ms); chunks 377, sections 310 of 1967 drawn\n";
        } else {
            const fs::path file = clientLogFile();
            if (file.empty() || !readFile(file, text)) {
                text = "The game has not been run yet: its log shows here, and is kept in the logs folder.";
            } else if (text.size() > 64 * 1024) {
                text.erase(0, text.size() - 64 * 1024);
                const std::size_t lineStart = text.find('\n');
                if (lineStart != std::string::npos) text.erase(0, lineStart + 1);  // (starts on a whole line)
            }
        }
        return ok(json{{"text", text}});
    }
    if (method == "startDrag") {
        if (hooks_.startDrag) hooks_.startDrag();
        return ok();
    }
    return fail("unknown_method", "Unknown method: " + method);
}

// What the game's options file says now (the game rewrites it as it runs).
void App::readGameOptions() {
    if (options_.mock || !options_.mockState.empty()) return;
    const falcon::OptionsFile gameOptions = falcon::OptionsFile::load(clientGameDir() / "falcon_options.txt");
    const bool fullscreen = gameOptions.getBool("fullscreen", false), vsync = gameOptions.getBool("enableVsync", true);
    const int savedSkin = gameOptions.getInt("defaultSkin", -1);
    const int defaultSkin = savedSkin >= -1 && savedSkin <= 17 ? savedSkin : -1;
    mutate([&](json& s) {
        s["settings"]["fullscreen"] = fullscreen;
        s["settings"]["vsync"] = vsync;
        s["settings"]["defaultSkin"] = defaultSkin;
    });
}

void App::uiReady() {
    readGameOptions();
    logLine("the UI is ready after " + std::to_string(static_cast<int>(millisSinceStart())) + " ms");
    const json installed = loadInstalledMods();
    if (!booted_.exchange(true)) {
        mutate([&](json& s) {
            s["settings"]["keepOpen"] = loadConfig().value("keepOpen", true);
            s["settings"]["autoUpdate"] = autoUpdate();
            s["settings"]["darkTheme"] = loadConfig().value("darkTheme", false);
            s["settings"]["palette"] = loadConfig().value("palette", "crimson");
            s["mods"]["installed"] = installed;
        });
        beginBoot();
    } else {
        mutate([&](json& s) {  // (the page was reloaded: it gets the state again)
            s["mods"]["installed"] = installed;
        });
    }
}

bool App::restoreOfflineAccount() {
    json account;
    if (!readOfflineAccount(loadConfig(), account)) return false;
    avatar_.clear();
    const std::string idle = gameIdleStatus();
    mutate([&](json& s) {
        s["phase"] = "home";
        s["auth"]["status"] = "signedIn";
        s["auth"]["message"] = "";
        s["auth"]["error"] = nullptr;
        s["account"] = account;
        s["game"]["status"] = idle;
        s["game"]["data"] = usableGameData().has_value();
        s["game"]["error"] = nullptr;
    });
    return true;
}

void App::beginBoot() {
    if (!options_.mockState.empty()) {
        applyMockState(options_.mockState);
        return;
    }
    if (options_.mock) {
        startJob("mock", [this] { mockJob("boot"); });
        return;
    }
    const json config = loadConfig();
    const bool setupDone = config.value("setupVersion", 0) >= kSetupVersion && (hooks_.startGame || bundledClientInstalled(dataRoot(), client_));
    if (setupDone) {
        if (config.value("signInSuppressed", false)) {
            silentSignInJob();
            return;
        }
        if (restoreOfflineAccount()) return;
        json account;
        if (freshAccount(config, account) && !readSignIn(accountFile()).refresh.empty()) {  // (checked in the last day: no request to Microsoft at all before the home screen)
            const std::string idle = gameIdleStatus();
            const bool dataFound = usableGameData().has_value();
            logLine("the account was checked less than a day ago: going straight to the home screen");
            avatar_ = account.value("avatar", std::string());
            if (avatar_.empty()) {
                avatar_ = steveAvatar();
                account["avatar"] = avatar_;
            }
            mutate([&](json& s) {
                s["phase"] = "home";
                s["auth"]["status"] = "signedIn";
                s["auth"]["message"] = "";
                s["auth"]["error"] = nullptr;
                s["account"] = account;
                s["game"]["status"] = idle;
                s["game"]["data"] = dataFound;
                s["game"]["error"] = nullptr;
            });
            return;
        }
        startJob("signin", [this] { silentSignInJob(); });
    } else {
        startJob("setup", [this] { setupJob(); });
    }
}

// ---------------------------------------------------------------------------------------------------------------------------
// Jobs
// ---------------------------------------------------------------------------------------------------------------------------

void App::setupJob() {
    mutate([&](json& s) {
        s["phase"] = "setup";
        s["setup"]["error"] = nullptr;
        s["setup"]["steps"] = json::array({stepJson("runtime", kRuntimeStep), stepJson("folders", "Creating the launcher's folders"),
                                           stepJson("client", "Installing the Btelcon New client"), stepJson("shortcut", kShortcutStep),
                                           stepJson("finish", "Finishing up")});
    });
    const auto pause = [&] { std::this_thread::sleep_for(std::chrono::milliseconds(140)); };  // (so each step can be read)
    const auto failStep = [&](const char* id, const Error& e) {
        logLine(std::string("setup step '") + id + "' failed: " + e.message);
        setStep(id, "error", e.message);
        mutate([&](json& s) { s["setup"]["error"] = errorJson(e); });
    };

    setStep("runtime", "active");
    pause();
    // (Without WebView2, as on Windows 7, Microsoft's sign-in page opens in the player's own browser: nothing is missing.)
    setStep("runtime", "done", webView2RuntimeInstalled() ? kRuntimeDone : "No WebView2: you sign in with your browser");

    setStep("folders", "active");
    pause();
    std::error_code ec;
    for (const char* sub : {"client", "game", "logs", "webview"}) fs::create_directories(dataRoot() / sub, ec);
    if (ec) return failStep("folders", {"disk", "Cannot create " + narrow(dataRoot().wstring()) + ": " + ec.message()});
    setStep("folders", "done", narrow(dataRoot().wstring()));

    setStep("client", "active");
    if (!hooks_.startGame) {  // (a game that is part of the app is already installed)
        const auto exe = installBundledClient(dataRoot(), client_);
        if (!exe) return failStep("client", exe.error);
    }
    pause();
    setStep("client", "done");

    setStep("shortcut", "active");
    pause();
    // (A launcher started with its own data folder, as the tests and development do, leaves the Start menu alone.)
    setStep("shortcut", std::getenv("FALCON_LAUNCHER_HOME") == nullptr && createStartMenuShortcut() ? "done" : "skipped");

    setStep("finish", "active");
    json config = loadConfig();
    config["setupVersion"] = kSetupVersion;
    saveConfig(config);
    pause();
    setStep("finish", "done");

    if (loadConfig().value("signInSuppressed", false) || !restoreOfflineAccount()) silentSignInJob();  // and straight on to the saved account
}

void App::silentSignInJob() {
    if (loadConfig().value("signInSuppressed", false)) {
        mutate([&](json& s) {
            s["phase"] = "signin";
            s["auth"]["status"] = "signedOut";
            s["auth"]["message"] = "";
            s["auth"]["error"] = nullptr;
        });
        return;
    }
    mutate([&](json& s) {
        s["phase"] = "signin";
        s["auth"]["error"] = nullptr;
    });
    const SavedSignIn saved = readSignIn(accountFile());
    if (saved.refresh.empty()) {
        mutate([&](json& s) {
            s["auth"]["status"] = "signedOut";
            s["auth"]["message"] = "";
        });
        return;
    }
    if (!auth_.configured()) return setAuthError({"not_configured", "This launcher has no Microsoft application id, so it cannot check your account."});
    mutate([&](json& s) {
        s["auth"]["status"] = "working";
        s["auth"]["message"] = "Signing you in…";
    });
    const auto tokens = auth_.refresh(saved.refresh);
    if (tokens) return finishSignIn(*tokens);
    if (tokens.error.code == "invalid_grant") {
        std::error_code ec;
        fs::remove(accountFile(), ec);
        mutate([&](json& s) {
            s["auth"]["status"] = "signedOut";
            s["auth"]["message"] = "Your sign-in has expired. Please sign in again.";
        });
        return;
    }
    setAuthError(tokens.error);
}

void App::signInJob() {
    if (!auth_.configured()) return setAuthError({"not_configured", "This launcher has no Microsoft application id, so it cannot sign anyone in. See launcher/README.md."});
    mutate([&](json& s) {
        s["auth"]["error"] = nullptr;
        s["auth"]["message"] = "";
    });
    // An earlier sign-in that is still good makes the window unnecessary.
    if (const SavedSignIn saved = readSignIn(accountFile()); !saved.refresh.empty()) {
        mutate([&](json& s) {
            s["auth"]["status"] = "working";
            s["auth"]["message"] = "Signing you in…";
        });
        const auto tokens = auth_.refresh(saved.refresh);
        if (tokens) return finishSignIn(*tokens);
        if (tokens.error.code != "invalid_grant") return setAuthError(tokens.error);
        std::error_code ec;
        fs::remove(accountFile(), ec);
    }
    bool inBrowser = false;
#ifdef _WIN32
    // Without the web view (Windows 7, some cut-down Windows 10) the page opens in the player's own browser. (The variable is for trying it.)
    inBrowser = std::getenv("FALCON_BROWSER_SIGNIN") != nullptr || !webView2RuntimeInstalled();
#endif
    if (!inBrowser && !hooks_.beginSignIn) return setAuthError({"window", "There is no window to sign in with."});

    // Microsoft's own page, in a window of the launcher. It ends at the redirect address with a code, which the window hands back here.
    struct Wait {
        std::mutex mutex;
        std::condition_variable changed;
        bool done = false;
        std::string url, error;
    };
    const auto wait = std::make_shared<Wait>();
    const std::string state = randomHex(16);
    mutate([&](json& s) {
        s["auth"]["status"] = "waiting";
        s["auth"]["message"] = "Finish signing in in the Microsoft window.";
        s["auth"]["browser"] = inBrowser;
        s["auth"]["url"] = inBrowser ? auth_.authorizeUrl(state) : std::string();
    });
#ifdef _WIN32
    if (inBrowser) {
        // This client id only redirects to Microsoft's own blank page, never back to the launcher, so the player copies that page's address:
        // the clipboard is watched while waiting, and only an address of that page carrying this attempt's state is taken.
        openInBrowser(auth_.authorizeUrl(state));
        while (!cancel_.load() && !stopping_.load()) {
            const std::string copied = clipboardText();
            const AuthRedirect seen = AuthService::parseRedirect(copied);
            if (seen.state == state && (!seen.code.empty() || !seen.error.empty())) {
                wait->url = copied;
                wait->done = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
        if (!wait->done) {
            return mutate([&](json& s) {
                s["auth"]["status"] = "signedOut";
                s["auth"]["message"] = "";
            });
        }
    } else
#endif
    hooks_.beginSignIn(auth_.authorizeUrl(state), kRedirectUri, [wait](const std::string& url, const std::string& error) {
        std::lock_guard<std::mutex> lock(wait->mutex);
        wait->url = url;
        wait->error = error;
        wait->done = true;
        wait->changed.notify_all();
    });
    {
        std::unique_lock<std::mutex> lock(wait->mutex);
        while (!wait->done && !cancel_.load() && !stopping_.load()) wait->changed.wait_for(lock, std::chrono::milliseconds(100));
        if (!wait->done) {  // cancelled in the UI, or the launcher is closing: the window goes away
            lock.unlock();
            if (hooks_.cancelSignIn) hooks_.cancelSignIn();
            return mutate([&](json& s) {
                s["auth"]["status"] = "signedOut";
                s["auth"]["message"] = "";
            });
        }
    }
    if (wait->error == "cancelled") {
        return mutate([&](json& s) {
            s["auth"]["status"] = "signedOut";
            s["auth"]["message"] = "";
        });
    }
    if (!wait->error.empty()) return setAuthError({"window", "The sign-in window could not be shown: " + wait->error});

    const AuthRedirect redirect = AuthService::parseRedirect(wait->url);
    if (!redirect.error.empty()) {
        if (redirect.error == "access_denied") return setAuthError({"declined", "The sign-in was declined."});
        return setAuthError({"service", "Microsoft stopped the sign-in (" + redirect.error + ")" + (redirect.errorDescription.empty() ? "" : ": " + redirect.errorDescription.substr(0, 200))});
    }
    if (redirect.code.empty() || redirect.state != state) return setAuthError({"bad_response", "Microsoft's answer to the sign-in was not understood. Please try again."});

    mutate([&](json& s) {
        s["auth"]["status"] = "working";
        s["auth"]["message"] = "Signing you in…";
    });
    const auto tokens = auth_.exchangeCode(redirect.code);
    if (!tokens) return setAuthError(tokens.error);
    if (!tokens->refreshToken.empty()) protectToFile(accountFile(), tokens->refreshToken);
    else logLine("Microsoft sent no refresh token: the player will have to sign in again next time");
    finishSignIn(*tokens);
}

std::string App::fetchAvatar(const std::string& skinUrl) {
    if (!isSkinUrl(skinUrl)) return {};
    std::string url = skinUrl;
    if (url.rfind("http://", 0) == 0) url.insert(4, "s");  // (the profile lists the address with http; the server speaks https)
    const HttpResponse r = http_.get(url, {{"Accept", "image/png"}});
    if (!r.ok() || r.body.empty() || r.body.size() > 1024 * 1024) return {};
    return avatarFromSkin(r.body);
}

void App::finishSignIn(const MicrosoftTokens& tokens) {
    mutate([&](json& s) {
        s["auth"]["status"] = "working";
        s["auth"]["message"] = "Checking your Minecraft account…";
    });
    const auto account = auth_.minecraftAccount(tokens.accessToken);
    if (!account) return setAuthError(account.error);
    {   // both tokens are kept: the refresh token renews the sign-in, the Minecraft one starts the game without asking again while it lasts
        SavedSignIn signIn;
        signIn.refresh = tokens.refreshToken;
        signIn.access = account->accessToken;
        signIn.accessAt = nowSeconds();
        signIn.accessLife = account->expiresInSeconds;
        writeSignIn(accountFile(), signIn);
    }
    logLine(std::string("signed in; owns Java Edition: ") + (account->ownsGame ? "yes" : "no") + "; profile: " + (account->hasProfile ? "yes" : "no"));
    const std::string avatar = account->hasProfile ? fetchAvatar(account->skinUrl) : std::string();
    {   // what was just checked is good for kAccountCheckSeconds: the next starts skip the entitlements and the profile
        json config = loadConfig();
        config.erase("offlineAccount");
        config.erase("signInSuppressed");
        config["accountCheck"] = json{{"at", nowSeconds()}, {"name", account->name}, {"uuid", account->uuid}, {"avatar", avatar}};
        saveConfig(config);
    }
    const bool dataFound = usableGameData().has_value();
    const std::string idle = gameIdleStatus();
    mutate([&](json& s) {
        avatar_ = avatar;
        s["phase"] = "home";
        s["auth"]["status"] = "signedIn";
        s["auth"]["message"] = "";
        s["auth"]["error"] = nullptr;
        s["account"] = accountJson(*account, avatar_);
        s["game"]["status"] = idle;
        s["game"]["data"] = dataFound;
        s["game"]["error"] = nullptr;
    });
}

void App::launchJob() {
    // 1. the bundled client is in place
    setGameProgress("working", {"client", "Preparing the Btelcon New client", 0, 0});
    fs::path exe;
    if (!hooks_.startGame) {
        const auto installed = installBundledClient(dataRoot(), client_);
        if (!installed) return setGameError(installed.error);
        exe = *installed;
    }

    // 2. Resolve the active account. An offline profile is local and never asks Microsoft for a token or ownership.
    MinecraftAccount account;
    bool offline = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        offline = state_["account"].is_object() && state_["account"].value("offline", false);
        if (offline) {
            account.name = state_["account"].value("name", std::string());
            account.uuid = state_["account"].value("uuid", std::string());
        }
    }
    if (offline && (!validOfflineName(account.name) || account.uuid != offlineUuid(account.name)))
        return setGameError({"offline", "The saved offline player profile is invalid. Remove it and choose Play offline again."});
    setGameProgress("working", {"account", offline ? "Using your offline profile" : "Checking your account", 0, 0});
    if (offline) {
        account.ownsGame = false;
        account.hasProfile = true;
        account.accessToken.clear();
        logLine("starting with the local offline profile; no Microsoft account check");
    } else {
    SavedSignIn signIn = readSignIn(accountFile());
    if (signIn.refresh.empty()) {
        mutate([&](json& s) {
            s["phase"] = "signin";
            s["account"] = nullptr;
            s["auth"]["status"] = "signedOut";
        });
        return;
    }
    // The sign-in is not renewed when it does not have to be. The Minecraft access token the client is started with is kept beside the refresh token and lasts about a day:
    // while it is still good, starting the game asks Microsoft nothing at all. (Renewing here on every launch was what made a launch fail on a sign-in that was perfectly good:
    // Microsoft rotates the refresh token on every use, so a renewal that races another one, or one that follows a rotated-away token, comes back as an expired sign-in.)
    json cached;
    const bool accountFresh = freshAccount(loadConfig(), cached);
    if (accountFresh && accessStillGood(signIn)) {
        account.name = cached.value("name", std::string());
        account.uuid = cached.value("uuid", std::string());
        account.ownsGame = true;
        account.hasProfile = true;
        account.accessToken = signIn.access;
        logLine("the sign-in is still good: starting the game without asking Microsoft again");
    } else {
        auto tokens = auth_.refresh(signIn.refresh);
        if (!tokens && tokens.error.code == "invalid_grant") tokens = auth_.refresh(signIn.refresh);  // (a renewal can be refused once when two of them race: one more try)
        if (!tokens) {
            if (tokens.error.code == "invalid_grant") {
                std::error_code ec;
                fs::remove(accountFile(), ec);
                mutate([&](json& s) {
                    s["phase"] = "signin";
                    s["account"] = nullptr;
                    s["auth"]["status"] = "signedOut";
                    s["auth"]["message"] = "Your sign-in has expired. Please sign in again.";
                });
                return;
            }
            return setGameError(tokens.error);
        }
        const auto checked = auth_.minecraftAccount(tokens->accessToken);
        if (!checked) return setGameError(checked.error);
        account = *checked;
        signIn.refresh = tokens->refreshToken.empty() ? signIn.refresh : tokens->refreshToken;  // (Microsoft rotates it on every use)
        signIn.access = account.accessToken;
        signIn.accessAt = nowSeconds();
        signIn.accessLife = account.expiresInSeconds;
        writeSignIn(accountFile(), signIn);
        json config = loadConfig();
        config["accountCheck"] = json{{"at", nowSeconds()}, {"name", account.name}, {"uuid", account.uuid}, {"avatar", avatar_}};
        saveConfig(config);
    }
    }  // !offline: the Microsoft account path above
    mutate([&](json& s) {
        s["account"] = accountJson(account, avatar_);
        s["account"]["offline"] = offline;
    });
    if (!offline && (!account.ownsGame || !account.hasProfile)) {
        mutate([&](json& s) { s["game"]["status"] = gameIdleStatus(); });
        return;
    }

    // 3. the game's files, from Mojang
    if (!files_.isInstalled(options_.gameVersion)) {
        const auto installed = files_.install(options_.gameVersion, [&](const InstallProgress& p) { setGameProgress("working", p); }, cancel_);
        if (!installed) {
            if (installed.error.code == "cancelled") {
                mutate([&](json& s) {
                    s["game"]["status"] = "missing";
                    s["game"]["error"] = nullptr;
                });
                return;
            }
            return setGameError(installed.error);
        }
    }
    // The client's own version may have no tables yet (26.4 has none), and then it reads an older version's data folder. A PC that has
    // never run Btelcon New has no such folder, so it is fetched here: that version's game data and the tables, without its sounds.
    if (const std::string older = files_.tablesVersion(); !usableGameData() && !older.empty()) {
        const auto fetched = files_.install(older, [&](const InstallProgress& p) { setGameProgress("working", p); }, cancel_, true);
        if (!fetched) {
            if (fetched.error.code == "cancelled") {
                mutate([&](json& s) {
                    s["game"]["status"] = gameIdleStatus();
                    s["game"]["error"] = nullptr;
                });
                return;
            }
            return setGameError(fetched.error);
        }
    }
    if (cancel_.load()) return mutate([&](json& s) { s["game"]["status"] = gameIdleStatus(); });

    // 4. start it
    setGameProgress("working", {"start", "Starting Btelcon New", 0, 0});
    // (Btelcon New's data tables were downloaded into the game folder with the game's files, which is where the client looks. While
    // this version's tables have not been exported, an older version's complete data folder stands in beside its assets.)
    const std::optional<fs::path> exportedData = usableGameData();
    if (hooks_.startGame) {
        std::vector<std::string> arguments = {"--assets", narrow(files_.assetsDir(options_.gameVersion).wstring()), "--username", account.name, "--uuid", account.uuid};
#ifdef __ANDROID__
        // Keep options, saves and shader packs in the selected game folder (the versioned downloads
        // live under it too, as <version> folders), while retaining the launcher's existing mods folder.
        arguments.push_back("--game-dir");
        arguments.push_back(narrow(clientGameDir().wstring()));
        arguments.push_back("--mods-dir");
        arguments.push_back(narrow(modsDir().wstring()));
#endif
        if (offline) arguments.push_back("--offline");
        if (exportedData && *exportedData != files_.versionDir(options_.gameVersion)) {
            arguments.push_back("--data");
            arguments.push_back(narrow(exportedData->wstring()));
        }
        logLine("starting the game inside the app");
        hooks_.startGame(arguments, account.accessToken);
        return mutate([&](json& s) {
            s["game"]["data"] = exportedData.has_value();
#ifndef __ANDROID__
            s["game"]["status"] = gameIdleStatus();
#else
            // GameActivity reports running/stopped through its ResultReceiver. Keep the
            // "Starting Btelcon New" state until that callback instead of prematurely showing idle.
#endif
            s["game"]["error"] = nullptr;
        });
    }
#ifdef __ANDROID__
    return setGameError({"spawn", "There is no way to start the game."});
#else
#ifdef _WIN32
    std::wstring command = quoteArg(exe.wstring()) + L" --assets " + quoteArg(files_.assetsDir(options_.gameVersion).wstring()) + L" --username " + quoteArg(widen(account.name)) + L" --uuid " +
                           quoteArg(widen(account.uuid));
    if (offline) command += L" --offline";
    if (exportedData && *exportedData != files_.versionDir(options_.gameVersion)) command += L" --data " + quoteArg(exportedData->wstring());
    command += L" --size 1280x720";  // (an ordinary window with its system title bar, of a good size)
    logLine("starting the client; game data: " + (exportedData ? narrow(exportedData->wstring()) : std::string("none found")));
    mutate([&](json& s) { s["game"]["data"] = exportedData.has_value(); });
    // The client is checked once more immediately before it runs: a valid Authenticode signature, and when the launcher was built naming a publisher
    // (FALCON_LAUNCHER_PUBLISHER) the signer must be that publisher. A development build has no certificate; that is reported and allowed. A signature
    // that is present but does not verify, or one from somebody else, stops the launch: the file on disk is then not the client this launcher carries.
    const FileSignature clientSignature = verifyFileSignature(exe, FALCON_LAUNCHER_PUBLISHER);
    if (clientSignature.state == FileSignature::State::Invalid) {
        return setGameError({"untrusted", "The Btelcon New client could not be verified (" + clientSignature.error + "). Nothing was started."});
    }
    logLine(clientSignature.state == FileSignature::State::Signed ? "client signed by " + clientSignature.publisher : std::string("client is unsigned (a development build)"));
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring mutableCommand = command;
    // The client asks Mojang itself whether this account owns the game, with the account's Minecraft access token: it gets the token in its environment, for this
    // one start only (the variable is gone from the launcher again at once).
    SetEnvironmentVariableW(L"FALCON_MC_TOKEN", widen(account.accessToken).c_str());
    // A client file Windows cannot start (damaged or not a program) must make CreateProcess fail, not raise a hidden hard-error dialog that hangs the launch.
    const UINT previousErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    const BOOL started = CreateProcessW(nullptr, mutableCommand.data(), nullptr, nullptr, FALSE, 0, nullptr, exe.parent_path().c_str(), &si, &pi);
    const DWORD startError = GetLastError();
    SetErrorMode(previousErrorMode);
    SetEnvironmentVariableW(L"FALCON_MC_TOKEN", nullptr);
    if (!started) {
        return setGameError({"spawn", "The game could not be started (error " + std::to_string(startError) + ")."});
    }
    CloseHandle(pi.hThread);
    logLine("started the client, process " + std::to_string(pi.dwProcessId));
    mutate([&](json& s) {
        s["game"]["status"] = "running";
        s["game"]["label"] = "Btelcon New is running";
        s["game"]["error"] = nullptr;
    });
    if (hooks_.gameRunning) hooks_.gameRunning(true);
    while (WaitForSingleObject(pi.hProcess, 500) == WAIT_TIMEOUT) {
        if (stopping_.load()) break;  // (the launcher is closing: the game is left running)
    }
    CloseHandle(pi.hProcess);
#else
    std::vector<std::string> arguments = {exe.string(), "--assets", files_.assetsDir(options_.gameVersion).string(), "--username", account.name, "--uuid", account.uuid};
    if (offline) arguments.push_back("--offline");
    if (exportedData && *exportedData != files_.versionDir(options_.gameVersion)) {
        arguments.push_back("--data");
        arguments.push_back(exportedData->string());
    }
    arguments.push_back("--size");
    arguments.push_back("1280x720");  // (an ordinary window with its system title bar, of a good size)
    logLine("starting the client; game data: " + (exportedData ? exportedData->string() : std::string("none found")));
    mutate([&](json& s) { s["game"]["data"] = exportedData.has_value(); });
    // The client asks Mojang itself whether this account owns the game, with the account's Minecraft access token: the child gets it in its own environment for this one start
    // (the launcher's own environment is never changed, and the child wipes it from its memory as soon as it has read it).
    std::vector<std::string> environment;
    for (char** entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
        if (std::strncmp(*entry, "FALCON_MC_TOKEN=", 16) != 0) environment.emplace_back(*entry);
    }
    environment.push_back("FALCON_MC_TOKEN=" + account.accessToken);
    std::vector<char*> argv, envp;
    for (std::string& a : arguments) argv.push_back(a.data());
    argv.push_back(nullptr);
    for (std::string& e : environment) envp.push_back(e.data());
    envp.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    const std::string workingDirectory = exe.parent_path().string();
    posix_spawn_file_actions_addchdir_np(&actions, workingDirectory.c_str());
    pid_t child = 0;
    const int startError = posix_spawn(&child, exe.c_str(), &actions, nullptr, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&actions);
    std::fill(environment.back().begin(), environment.back().end(), '\0');  // (the copy of the token in this process)
    if (startError != 0) {
        return setGameError({"spawn", "The game could not be started (error " + std::to_string(startError) + ": " + std::strerror(startError) + ")."});
    }
    logLine("started the client, process " + std::to_string(child));
    mutate([&](json& s) {
        s["game"]["status"] = "running";
        s["game"]["label"] = "Btelcon New is running";
        s["game"]["error"] = nullptr;
    });
    if (hooks_.gameRunning) hooks_.gameRunning(true);
    for (;;) {
        int status = 0;
        const pid_t done = waitpid(child, &status, WNOHANG);
        if (done == child || (done < 0 && errno != EINTR)) break;
        if (stopping_.load()) break;  // (the launcher is closing: the game is left running)
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
#endif
    readGameOptions();
    if (hooks_.gameRunning) hooks_.gameRunning(false);
    mutate([&](json& s) { s["game"]["status"] = gameIdleStatus(); });
#endif  // __ANDROID__
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pretend flows (no network, no disk): for working on the UI and for tests of the state machine
// ---------------------------------------------------------------------------------------------------------------------------

void App::mockJob(const std::string& which) {
    // FALCON_LAUNCHER_MOCK_SPEED=0.05 plays the pretend flows twenty times faster (the tests).
    static const double speed = [] {
        const char* s = std::getenv("FALCON_LAUNCHER_MOCK_SPEED");
        return s != nullptr ? std::max(std::atof(s), 0.001) : 1.0;
    }();
    const auto wait = [&](int ms) { return sleepUnlessCancelled(std::max(1, static_cast<int>(ms * speed))); };
    if (which == "boot") {
        mutate([&](json& s) {
            s["phase"] = "setup";
            s["setup"]["error"] = nullptr;
            s["setup"]["steps"] = json::array({stepJson("runtime", kRuntimeStep), stepJson("folders", "Creating the launcher's folders"),
                                               stepJson("client", "Installing the Btelcon New client"), stepJson("shortcut", kShortcutStep),
                                               stepJson("finish", "Finishing up")});
        });
        for (const char* id : {"runtime", "folders", "client", "shortcut", "finish"}) {
            setStep(id, "active");
            if (!wait(350)) return;
            setStep(id, "done");
        }
        mutate([&](json& s) { s["phase"] = "signin"; });
    } else if (which == "signIn") {
        mutate([&](json& s) {
            s["auth"]["error"] = nullptr;
            s["auth"]["status"] = "waiting";
            s["auth"]["message"] = "Finish signing in in the Microsoft window.";
        });
        if (!wait(3500)) {
            mutate([&](json& s) {
                s["auth"]["status"] = "signedOut";
            });
            return;
        }
        mutate([&](json& s) {
            s["auth"]["status"] = "working";
            s["auth"]["message"] = "Checking your Minecraft account…";
        });
        wait(900);
        mutate([&](json& s) {
            s["phase"] = "home";
            s["auth"]["status"] = "signedIn";
            s["auth"]["message"] = "";
            avatar_ = mockAvatar();
            s["account"] = json{{"name", "FalconPlayer"}, {"uuid", "069a79f444e94726a5befca90e38aaf5"}, {"owns", true}, {"hasProfile", true}, {"avatar", avatar_}, {"offline", false}};
            s["game"]["status"] = "missing";
        });
    } else if (which == "launch") {
        for (int i = 0; i <= 20; ++i) {
            setGameProgress("working", {"assets", "Downloading sounds and languages", static_cast<std::uint64_t>(i) * 18'000'000, 360'000'000});
            if (!wait(150)) {
                mutate([&](json& s) { s["game"]["status"] = "missing"; });
                return;
            }
        }
        setGameProgress("working", {"start", "Starting Btelcon New", 0, 0});
        wait(500);
        mutate([&](json& s) { s["game"]["status"] = "running"; });
        if (hooks_.gameRunning) hooks_.gameRunning(true);
        wait(4000);
        if (hooks_.gameRunning) hooks_.gameRunning(false);
        mutate([&](json& s) { s["game"]["status"] = "ready"; });
    }
}

void App::applyMockState(const std::string& which) {
    const json steps = json::array({stepJson("runtime", "Checking the web runtime"), stepJson("folders", "Creating the launcher's folders"), stepJson("client", "Installing the Btelcon New client"),
                                    stepJson("shortcut", "Adding a Start menu shortcut"), stepJson("finish", "Finishing up")});
    const json owner = {{"name", "FalconPlayer"}, {"uuid", "069a79f444e94726a5befca90e38aaf5"}, {"owns", true}, {"hasProfile", true}, {"avatar", mockAvatar()}, {"offline", false}};
    mutate([&](json& s) {
        if (which == "setup") {
            s["phase"] = "setup";
            s["setup"]["steps"] = steps;
            const char* status[] = {"done", "done", "active", "pending", "pending"};
            for (int i = 0; i < 5; ++i) s["setup"]["steps"][static_cast<std::size_t>(i)]["status"] = status[i];
            s["setup"]["steps"][1]["detail"] = "C:\\Users\\you\\AppData\\Local\\Falcon";
        } else if (which == "signin" || which == "waiting" || which == "device" || which == "error" || which == "browser") {
            s["phase"] = "signin";
            if (which == "browser") {
                s["auth"]["status"] = "waiting";
                s["auth"]["browser"] = true;
                s["auth"]["url"] = "https://login.live.com/oauth20_authorize.srf";
            } else if (which == "waiting" || which == "device") {
                s["auth"]["status"] = "waiting";
                s["auth"]["message"] = "Finish signing in in the Microsoft window.";
            } else if (which == "error") {
                s["auth"]["error"] = json{{"code", "xbox_no_account"}, {"message", "This Microsoft account has no Xbox profile yet. Sign in once at xbox.com to create one, then try again."}};
            }
        } else {
            s["phase"] = "home";
            s["auth"]["status"] = "signedIn";
            s["account"] = owner;
            s["game"]["status"] = which == "missing" ? "missing" : "ready";
            if (which == "offline") s["account"] = makeOfflineAccount("FalconPlayer");
            if (which == "notowned") s["account"]["owns"] = false;
            if (which == "nodata") s["game"]["data"] = false;
            if (which == "noprofile") s["account"]["hasProfile"] = false;
            if (which == "installing") {
                s["game"]["status"] = "working";
                s["game"]["phase"] = "assets";
                s["game"]["label"] = "Downloading sounds and languages";
                s["game"]["done"] = 151'000'000;
                s["game"]["total"] = 360'000'000;
            }
            if (which == "running") {
                s["game"]["status"] = "running";
                s["game"]["label"] = "Btelcon New is running";
            }
        }
    });
}

// ---------------------------------------------------------------------------------------------------------------------------
// The Mods tab (Modrinth)
// ---------------------------------------------------------------------------------------------------------------------------

namespace {

constexpr int kModsPageSize = 20;

// How the demo mode's mods look: made up, so that nothing of Modrinth is needed to work on the page (and nobody's real mod is shown).
struct MockMod {
    const char* id;
    const char* title;
    const char* description;
    const char* author;
    long long downloads;
    const char* color;
    const char* categories;  // comma separated
};
const MockMod kMockMods[] = {
    {"mock0001", "Sample Lighting", "Soft, smooth lighting for caves and nights. A made-up mod, shown in the launcher's demo mode.", "someone", 4'200'000, "#e0a33d", "fabric,neoforge,optimization"},
    {"mock0002", "Sample Minimap", "A small map of what is round you, with waypoints. Made up for the demo mode.", "somebody", 2'750'000, "#3d8fe0", "fabric,forge,utility"},
    {"mock0003", "Sample Zoom", "Hold a key to look far away, with a smooth field of view. Made up for the demo mode.", "someone", 1'900'000, "#9b59e0", "fabric,quilt"},
    {"mock0004", "Sample Inventory Tweaks", "Sort the inventory with one click and keep tools stocked. Made up for the demo mode.", "tinker", 980'000, "#3dbd6a", "neoforge,forge,utility"},
    {"mock0005", "Sample Sounds", "Quieter footsteps and a gentler rain. Made up for the demo mode.", "sound", 410'000, "#e0603d", "fabric,decoration"},
    {"mock0006", "Sample Fog", "Fog that follows the biome you are in. Made up for the demo mode.", "someone", 233'000, "#4dc4c4", "fabric,neoforge,quilt"},
    {"mock0007", "Sample Compass", "A compass that points at your spawn and your bed. Made up for the demo mode.", "somebody", 87'000, "#c4a14d", "forge,utility"},
};

std::string mockModIcon(const MockMod& mod) {
    const std::string svg = std::string("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 64 64\"><rect width=\"64\" height=\"64\" rx=\"14\" fill=\"") + mod.color +
                            "\"/><text x=\"32\" y=\"44\" font-size=\"34\" font-weight=\"700\" font-family=\"sans-serif\" text-anchor=\"middle\" fill=\"#ffffff\">" + std::string(1, mod.title[7]) + "</text></svg>";
    return "data:image/svg+xml;base64," + base64(svg);
}

json mockSearch(const std::string& text, const std::string& loader, int offset) {
    const std::string needle = lowerCase(text);
    json hits = json::array();
    int total = 0;
    for (const MockMod& mod : kMockMods) {
        if (!needle.empty() && lowerCase(std::string(mod.title) + " " + mod.description).find(needle) == std::string::npos) continue;
        if (!loader.empty() && (std::string(",") + mod.categories + ",").find("," + loader + ",") == std::string::npos) continue;
        if (total++ < offset) continue;
        json categories = json::array();
        const std::string rest = mod.categories;
        for (std::size_t from = 0; from < rest.size();) {
            const std::size_t comma = rest.find(',', from);
            categories.push_back(rest.substr(from, comma == std::string::npos ? std::string::npos : comma - from));
            if (comma == std::string::npos) break;
            from = comma + 1;
        }
        hits.push_back(json{{"projectId", mod.id}, {"slug", ""}, {"title", mod.title}, {"description", mod.description}, {"author", mod.author}, {"icon", mockModIcon(mod)}, {"downloads", mod.downloads}, {"categories", categories}});
    }
    return json{{"hits", hits}, {"offset", offset}, {"limit", kModsPageSize}, {"total", total}, {"query", text}};
}

double mockSpeed() {
    static const double speed = [] {
        const char* s = std::getenv("FALCON_LAUNCHER_MOCK_SPEED");
        return s != nullptr ? std::max(std::atof(s), 0.001) : 1.0;
    }();
    return speed;
}

}  // namespace

fs::path App::modsDir() const { return dataRoot() / "mods"; }

fs::path App::modsIndexFile() const { return dataRoot() / "mods.json"; }

fs::path App::shaderpacksDir() const { return clientGameDir() / "shaderpacks"; }

fs::path App::shaderpacksIndexFile() const { return dataRoot() / "shaderpacks.json"; }

fs::path App::resourcepacksDir() const { return clientGameDir() / "resourcepacks"; }

fs::path App::resourcepacksIndexFile() const { return dataRoot() / "resourcepacks.json"; }

fs::path App::savesDir() const { return clientGameDir() / "saves"; }

fs::path App::clientGameDir() const {
#ifdef __ANDROID__
    // The versioned downloads live under this same selected folder (as <version> subfolders:
    // GameFiles is rooted here on Android, see gameFilesRoot), so a folder migration moves
    // options, saves and downloads together and the install check always looks in the right place.
    return falcon::minecraftDir().value_or(dataRoot() / "game");
#else
    return falcon::minecraftDir().value_or(dataRoot());
#endif
}

// The mods this launcher installed, as it noted them (mods.json), those whose file is still in the mods folder.
json App::loadInstalledMods() const {
    json out = json::object();
    if (options_.mock || !options_.mockState.empty()) return out;
    std::string text;
    if (!readFile(modsIndexFile(), text)) return out;
    const json index = json::parse(text, nullptr, false);
    if (!index.is_object()) return out;
    std::error_code ec;
    for (const auto& [projectId, entry] : index.items()) {
        if (!entry.is_object() || !entry.contains("file") || !entry["file"].is_string()) continue;
        if (fs::exists(modsDir() / fs::path(widen(entry["file"].get<std::string>())), ec)) out[projectId] = entry;
    }
    return out;
}

// The shader packs this launcher installed, as it noted them (shaderpacks.json), those whose file is still in the shaderpacks folder.
// Each entry carries what the Shaders page draws (name, author, whether it is an Iris pack) and `id`: the name the
// client knows the pack by (its file name), which is what Enable and Remove send back.
json App::loadInstalledShaders() const {
    json out = json::object();
    if (options_.mock || !options_.mockState.empty()) return out;
    std::string text;
    if (!readFile(shaderpacksIndexFile(), text)) return out;
    const json index = json::parse(text, nullptr, false);
    if (!index.is_object()) return out;
    const falcon::ShaderPacks packs(shaderpacksDir());
    for (const auto& [projectId, entry] : index.items()) {
        if (!entry.is_object() || !entry.contains("file") || !entry["file"].is_string()) continue;
        const std::string file = entry["file"].get<std::string>();
        const falcon::ShaderPackInfo* pack = packs.find(file);
        if (pack == nullptr) continue;  // (the file was deleted by hand: it is no longer installed)
        out[projectId] = json{{"id", pack->id},
                              {"projectId", projectId},
                              {"name", pack->name},
                              {"description", pack->description},
                              {"author", pack->author},
                              {"version", pack->version.empty() ? entry.value("version", "") : pack->version},
                              {"file", file},
                              {"icon", ""},
                              {"iris", pack->iris},
                              {"native", pack->native}};
    }
    return out;
}

// The resource packs this launcher installed, as it noted them (resourcepacks.json), those whose file is still in the resourcepacks folder.
// Each entry carries `id`: the name the client knows the pack by ("file/<file>"), which is what Enable sends back.
json App::loadInstalledResourcePacks() const {
    json out = json::object();
    if (options_.mock || !options_.mockState.empty()) return out;
    std::string text;
    if (!readFile(resourcepacksIndexFile(), text)) return out;
    const json index = json::parse(text, nullptr, false);
    if (!index.is_object()) return out;
    std::error_code ec;
    for (const auto& [projectId, entry] : index.items()) {
        if (!entry.is_object() || !entry.contains("file") || !entry["file"].is_string()) continue;
        const std::string file = entry["file"].get<std::string>();
        if (!fs::exists(resourcepacksDir() / fs::path(widen(file)), ec)) continue;  // (deleted by hand: no longer installed)
        const std::string name = entry.value("title", "");
        out[projectId] = json{{"id", "file/" + file},
                              {"projectId", projectId},
                              {"name", name.empty() ? file : name},
                              {"version", entry.value("version", "")},
                              {"file", file}};
    }
    return out;
}

// The resource pack ids the client has on, as falcon_options.txt keeps them (one '|' joined list).
std::vector<std::string> App::enabledResourcePacks() const {
    std::vector<std::string> ids;
    if (options_.mock || !options_.mockState.empty()) return ids;
    const falcon::OptionsFile gameOptions = falcon::OptionsFile::load(clientGameDir() / "falcon_options.txt");
    const std::string list = gameOptions.getString("resourcePacks");
    std::size_t at = 0;
    while (at <= list.size()) {
        const std::size_t bar = list.find('|', at);
        std::string id = list.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
        if (!id.empty()) ids.push_back(id);
        if (bar == std::string::npos) break;
        at = bar + 1;
    }
    return ids;
}

// The worlds in the client's saves folder (a folder with a level.dat in it), which is what the Saves page lists.
// Only the folder name is read here; the world's own name lives inside level.dat, shown by the game's world list.
json App::loadInstalledWorlds() const {
    json out = json::array();
    if (options_.mock || !options_.mockState.empty()) return out;
    std::error_code ec;
    std::vector<std::string> folders;
    for (const auto& entry : fs::directory_iterator(savesDir(), ec)) {
        if (!entry.is_directory(ec)) continue;
        if (fs::exists(entry.path() / "level.dat", ec)) folders.push_back(narrow(entry.path().filename().wstring()));
    }
    std::sort(folders.begin(), folders.end());
    for (const std::string& folder : folders) out.push_back(json{{"folder", folder}, {"name", folder}});
    return out;
}

bool App::modsSleep(int milliseconds) {
    const int scaled = std::max(1, static_cast<int>(milliseconds * mockSpeed()));
    for (int waited = 0; waited < scaled; waited += 50) {
        if (modsCancel_.load() || stopping_.load()) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(50, scaled - waited)));
    }
    return !(modsCancel_.load() || stopping_.load());
}

void App::enqueueMods(std::function<void()> task, const json& id, std::function<void()> cleanup) {
    ++modsPending_;
    bool dropped = false;
    {
        std::lock_guard<std::mutex> lock(modsMutex_);
        if (modsStop_) {
            dropped = true;
            --modsPending_;
        } else {
            modsQueue_.push_back({std::move(task), id, std::move(cleanup)});
            if (!modsThread_.joinable()) modsThread_ = std::thread([this] { modsLoop(); });
        }
    }
    if (dropped) {
        if (cleanup) cleanup();
        return answerLater(id, false, errorJson(Error{"cancelled", "The launcher is closing."}));
    }
    modsWake_.notify_one();
}

void App::modsLoop() {
    for (;;) {
        ModsTask task;
        {
            std::unique_lock<std::mutex> lock(modsMutex_);
            modsWake_.wait(lock, [this] { return modsStop_ || !modsQueue_.empty(); });
            if (modsStop_) {  // (closing: what was still waiting is dropped, but every caller gets an answer)
                const std::deque<ModsTask> dropped = std::move(modsQueue_);
                modsQueue_.clear();
                modsPending_ -= static_cast<int>(dropped.size());
                lock.unlock();
                for (const ModsTask& waiting : dropped) {
                    if (waiting.cleanup) waiting.cleanup();
                    answerLater(waiting.id, false, errorJson(Error{"cancelled", "The launcher is closing."}));
                }
                return;
            }
            task = std::move(modsQueue_.front());
            modsQueue_.pop_front();
        }
        try {
            task.work();
        } catch (const std::exception& e) {
            logLine(std::string("a mods task failed: ") + e.what());
            try {
                if (task.cleanup) task.cleanup();
            } catch (...) {
            }
            answerLater(task.id, false, errorJson(Error{"task_failed", "That request could not be completed. Try again."}));
        } catch (...) {
            logLine("a mods task failed with an unknown exception");
            try {
                if (task.cleanup) task.cleanup();
            } catch (...) {
            }
            answerLater(task.id, false, errorJson(Error{"task_failed", "That request could not be completed. Try again."}));
        }
        --modsPending_;
    }
}

void App::answerLater(const json& id, bool ok, const json& resultOrError) {
    if (!hooks_.emit) return;
    json message = {{"id", id}, {"ok", ok}};
    message[ok ? "result" : "error"] = resultOrError;
    hooks_.emit(dump(message));
}

void App::searchModsTask(const json& id, int generation, std::string text, std::string loader, int offset, std::string gameVersion, std::string sort) {
    // A search that a newer one has replaced (the player kept typing) is not made: the page drops its answer anyway.
    const auto superseded = [&] { return generation != modsSearchGeneration_.load() || stopping_.load(); };
    if (superseded()) return answerLater(id, true, json{{"superseded", true}});
    if (options_.mock || !options_.mockState.empty()) {
        if (!modsSleep(450)) return answerLater(id, true, json{{"superseded", true}});
        return answerLater(id, true, mockSearch(text, loader, offset));
    }
    ModQuery query;
    query.text = text;
    query.gameVersion = gameVersion;
    query.loader = loader;
    query.sort = sort;
    query.offset = offset;
    query.limit = kModsPageSize;
    {  // (the mods folder is the truth about what is installed: a file deleted by hand stops showing, and a restarted launcher knows)
        const json installed = loadInstalledMods();
        mutate([&](json& s) { s["mods"]["installed"] = installed; });
    }
    auto page = modrinth_.search(query);
    if (!page) return answerLater(id, false, errorJson(page.error));
    // New game versions often have no mods filed under them yet. Rather than an empty "no mods found" page,
    // look once without the version facet; the installed .jar is still chosen by version when installing.
    if (page->hits.empty() && !query.gameVersion.empty()) {
        ModQuery anyVersion = query;
        anyVersion.gameVersion.clear();
        const auto wider = modrinth_.search(anyVersion);
        if (wider && !wider->hits.empty()) page = wider;
    }
    if (superseded()) return answerLater(id, true, json{{"superseded", true}});
    std::vector<std::string> urls, fallbackUrls;
    for (const ModHit& hit : page->hits) {
        urls.push_back(hit.iconUrl);
        fallbackUrls.push_back(hit.fallbackIconUrl);
    }
    const std::vector<std::string> icons = modrinth_.icons(urls, fallbackUrls);
    json hits = json::array();
    for (std::size_t i = 0; i < page->hits.size(); ++i) {
        const ModHit& hit = page->hits[i];
        hits.push_back(json{{"projectId", hit.projectId}, {"slug", hit.slug}, {"title", hit.title}, {"description", hit.description}, {"author", hit.author}, {"icon", icons[i]}, {"downloads", hit.downloads}, {"categories", hit.categories}});
    }
    answerLater(id, true, json{{"hits", hits}, {"offset", page->offset}, {"limit", page->limit}, {"total", page->total}, {"query", text}});
}

void App::installModTask(const json& id, std::string projectId, std::string title, std::string loader) {
    const auto finish = [&](const json& installedEntry, const Error* error) {
        mutate([&](json& s) {
            s["mods"]["busy"].erase(projectId);
            if (error == nullptr) s["mods"]["installed"][projectId] = installedEntry;
        });
        if (error != nullptr) {
            logLine("the mod " + projectId + " was not installed: " + error->code + ": " + error->message);
            answerLater(id, false, errorJson(*error));
        } else {
            answerLater(id, true, json{{"projectId", projectId}, {"file", installedEntry["file"]}, {"version", installedEntry["version"]}, {"loader", installedEntry["loader"]}});
        }
    };
    if (options_.mock || !options_.mockState.empty()) {  // (pretend: no network and no disk)
        if (!modsSleep(900)) {
            const Error closing{"cancelled", "The launcher is closing."};
            return finish(json::object(), &closing);
        }
        const json entry = {{"title", title}, {"version", "1.0.0"}, {"file", "sample-" + projectId + "-1.0.0.jar"}, {"loader", loader.empty() ? "fabric" : loader}};
        return finish(entry, nullptr);
    }
    const auto file = modrinth_.chooseFile(projectId, options_.gameVersion, loader);
    if (!file) {
        const Error error = file.error;
        return finish(json::object(), &error);
    }
    mutate([&](json& s) { s["mods"]["busy"][projectId] = "Downloading " + file->filename + "…"; });
    const auto done = modrinth_.install(*file, title.empty() ? projectId : title, modsDir(), modsCancel_);
    if (!done) {
        const Error error = done.error;
        return finish(json::object(), &error);
    }
    // Noted, so that the page can say "Installed" next time (the folder itself is the truth: a file that was deleted by hand stops showing).
    std::string text;
    json index = readFile(modsIndexFile(), text) ? json::parse(text, nullptr, false) : json::object();
    if (!index.is_object()) index = json::object();
    const json entry = {{"title", done->title}, {"version", done->versionNumber}, {"file", done->file}, {"loader", done->loader}};
    if (index.contains(projectId) && index[projectId].is_object() && index[projectId].value("file", "") != done->file) {
        std::error_code ec;
        fs::remove(modsDir() / fs::path(widen(index[projectId].value("file", ""))), ec);  // (an older version of the same mod: replaced, not kept beside it)
    }
    index[projectId] = entry;
    writeFileAtomic(modsIndexFile(), dump(index));
    finish(entry, nullptr);
}

// Shader pack tasks ---------------------------------------------------------------

void App::searchShadersTask(const json& id, int generation, std::string text, int offset, std::string sort) {
    // As on the Mods page: a search the player has replaced must still answer, so no spinner is left waiting.
    const auto superseded = [&] { return generation != shadersSearchGeneration_.load() || stopping_.load(); };
    if (superseded()) return answerLater(id, true, json{{"superseded", true}});
    if (options_.mock || !options_.mockState.empty()) {
        if (!modsSleep(450)) return answerLater(id, true, json{{"superseded", true}});
        return answerLater(id, true, mockShaderSearch(text, offset, kModsPageSize));
    }
    ShaderQuery query;
    query.text = text;
    // Shader packs are not filed under a game version in Modrinth's catalogue, so no "versions" facet: the
    // install already falls back to "newest pack of any version" for the same reason.
    query.offset = offset;
    query.sort = sort;
    query.limit = kModsPageSize;  // same page size as mods
    {  // (the shaderpacks folder is the truth about what is installed)
        const json installed = loadInstalledShaders();
        mutate([&](json& s) { s["shaders"]["installed"] = installed; });
    }
    const auto page = modrinth_.searchShaders(query);
    if (!page) return answerLater(id, false, errorJson(page.error));
    if (superseded()) return answerLater(id, true, json{{"superseded", true}});
    std::vector<std::string> urls, fallbackUrls;
    for (const ShaderListing& hit : page->hits) {
        urls.push_back(hit.iconUrl);
        fallbackUrls.push_back(hit.fallbackIconUrl);
    }
    const std::vector<std::string> icons = modrinth_.icons(urls, fallbackUrls);
    json hits = json::array();
    for (std::size_t i = 0; i < page->hits.size(); ++i) {
        const ShaderListing& hit = page->hits[i];
        hits.push_back(json{{"projectId", hit.projectId}, {"slug", hit.slug}, {"title", hit.title}, {"description", hit.description}, {"author", hit.author}, {"icon", icons[i]}, {"downloads", hit.downloads}, {"categories", hit.categories}});
    }
    answerLater(id, true, json{{"hits", hits}, {"offset", page->offset}, {"limit", page->limit}, {"total", page->total}, {"query", text}});
}

void App::installShaderTask(const json& id, std::string projectId, std::string title) {
    const bool mock = options_.mock || !options_.mockState.empty();
    const auto finish = [&](const json& installedEntry, const Error* error) {
        mutate([&](json& s) {
            s["shaders"]["busy"].erase(projectId);
            if (error == nullptr) {
                // The folder is the truth: read it back so the card shows the pack's own name/author/iris.
                if (mock) s["shaders"]["installed"][projectId] = installedEntry;
                else s["shaders"]["installed"] = loadInstalledShaders();
            }
        });
        if (error != nullptr) {
            logLine("the shader pack " + projectId + " was not installed: " + error->code + ": " + error->message);
            answerLater(id, false, errorJson(*error));
        } else {
            answerLater(id, true, json{{"projectId", projectId}, {"file", installedEntry.value("file", "")}, {"version", installedEntry.value("version", "")}});
        }
    };
    if (mock) {
        if (!modsSleep(900)) {
            const Error closing{"cancelled", "The launcher is closing."};
            return finish(json::object(), &closing);
        }
        const std::string file = "sample-" + projectId + "-1.0.0.zip";
        const json entry = {{"id", file},          {"projectId", projectId},
                            {"name", title.empty() ? projectId : title}, {"description", "Mock shader pack."},
                            {"author", "Mock Author"}, {"version", "1.0.0"},
                            {"file", file},         {"icon", ""},
                            {"iris", true},         {"native", false}};
        return finish(entry, nullptr);
    }
    // Shader packs are .zip files. They seldom care about the game version and are often not listed under the newest one: then the newest pack of any version.
    auto file = modrinth_.chooseFile(projectId, options_.gameVersion, "", ".zip");
    if (!file && file.error.code == "no_file") file = modrinth_.chooseFile(projectId, "", "", ".zip");
    if (!file) {
        const Error error = file.error;
        return finish(json::object(), &error);
    }
    // No dependency checking for shader packs
    mutate([&](json& s) { s["shaders"]["busy"][projectId] = "Downloading " + file->filename + "…"; });
    const auto done = modrinth_.install(*file, title.empty() ? projectId : title, shaderpacksDir(), modsCancel_);
    if (!done) {
        const Error error = done.error;
        return finish(json::object(), &error);
    }
    std::string text;
    json index = readFile(shaderpacksIndexFile(), text) ? json::parse(text, nullptr, false) : json::object();
    if (!index.is_object()) index = json::object();
    const json entry = {{"title", done->title}, {"version", done->versionNumber}, {"file", done->file}};
    if (index.contains(projectId) && index[projectId].is_object() && index[projectId].value("file", "") != done->file) {
        std::error_code ec;
        fs::remove(shaderpacksDir() / fs::path(widen(index[projectId].value("file", ""))), ec);
    }
    index[projectId] = entry;
    writeFileAtomic(shaderpacksIndexFile(), dump(index));
    finish(entry, nullptr);
}

void App::removeShaderTask(const json& id, std::string packId) {
    falcon::ShaderPacks shaderPacks(shaderpacksDir());
    if (shaderPacks.find(packId) == nullptr) {
        answerLater(id, false, errorJson(Error{"not_found", "No shader pack called " + packId + "."}));
        return;
    }
    std::string error;
    if (!shaderPacks.remove(packId, error)) {
        answerLater(id, false, errorJson(Error{"remove_failed", error}));
        return;
    }
    // Forget it in the index too (the entry is keyed by Modrinth project, not by the file it removed).
    std::string text;
    json index = readFile(shaderpacksIndexFile(), text) ? json::parse(text, nullptr, false) : json::object();
    if (index.is_object()) {
        for (auto it = index.begin(); it != index.end();) {
            if (it->is_object() && it->value("file", "") == packId) it = index.erase(it);
            else ++it;
        }
        writeFileAtomic(shaderpacksIndexFile(), dump(index));
    }
    const json installed = loadInstalledShaders();
    mutate([&](json& s) { s["shaders"]["installed"] = installed; });
    answerLater(id, true, json{});
}

void App::searchPacksTask(const json& id, int generation, std::string text, int offset, std::string gameVersion, std::string sort) {
    // As on the Mods and Shaders pages: a search the player has replaced must still answer, so no spinner is left waiting.
    const auto superseded = [&] { return generation != packsSearchGeneration_.load() || stopping_.load(); };
    if (superseded()) return answerLater(id, true, json{{"superseded", true}});
    if (options_.mock || !options_.mockState.empty()) {
        if (!modsSleep(450)) return answerLater(id, true, json{{"superseded", true}});
        return answerLater(id, true, json{{"hits", json::array()}, {"offset", offset}, {"limit", kModsPageSize}, {"total", 0}, {"query", text}});
    }
    ModQuery query;
    query.text = text;
    query.gameVersion = gameVersion;
    query.sort = sort;
    query.offset = offset;
    query.limit = kModsPageSize;
    {  // (the resourcepacks folder is the truth about what is installed)
        const json installed = loadInstalledResourcePacks();
        mutate([&](json& s) { s["resourcepacks"]["installed"] = installed; });
    }
    auto page = modrinth_.searchPacks(query);
    if (!page) return answerLater(id, false, errorJson(page.error));
    if (page->hits.empty() && !query.gameVersion.empty()) {  // (as on the Mods page: look once without the version facet)
        ModQuery anyVersion = query;
        anyVersion.gameVersion.clear();
        const auto wider = modrinth_.searchPacks(anyVersion);
        if (wider && !wider->hits.empty()) page = wider;
    }
    if (superseded()) return answerLater(id, true, json{{"superseded", true}});
    std::vector<std::string> urls, fallbackUrls;
    for (const ModHit& hit : page->hits) {
        urls.push_back(hit.iconUrl);
        fallbackUrls.push_back(hit.fallbackIconUrl);
    }
    const std::vector<std::string> icons = modrinth_.icons(urls, fallbackUrls);
    json hits = json::array();
    for (std::size_t i = 0; i < page->hits.size(); ++i) {
        const ModHit& hit = page->hits[i];
        hits.push_back(json{{"projectId", hit.projectId}, {"slug", hit.slug}, {"title", hit.title}, {"description", hit.description}, {"author", hit.author}, {"icon", icons[i]}, {"downloads", hit.downloads}, {"categories", hit.categories}});
    }
    answerLater(id, true, json{{"hits", hits}, {"offset", page->offset}, {"limit", page->limit}, {"total", page->total}, {"query", text}});
}

void App::installResourcePackTask(const json& id, std::string projectId, std::string title) {
    const bool mock = options_.mock || !options_.mockState.empty();
    const auto finish = [&](const json& installedEntry, const Error* error) {
        mutate([&](json& s) {
            s["resourcepacks"]["busy"].erase(projectId);
            if (error == nullptr) {
                if (mock) s["resourcepacks"]["installed"][projectId] = installedEntry;
                else s["resourcepacks"]["installed"] = loadInstalledResourcePacks();
            }
        });
        if (error != nullptr) {
            logLine("the resource pack " + projectId + " was not installed: " + error->code + ": " + error->message);
            answerLater(id, false, errorJson(*error));
        } else {
            answerLater(id, true, json{{"projectId", projectId}, {"file", installedEntry.value("file", "")}, {"version", installedEntry.value("version", "")}});
        }
    };
    if (mock) {
        if (!modsSleep(900)) {
            const Error closing{"cancelled", "The launcher is closing."};
            return finish(json::object(), &closing);
        }
        const std::string file = "sample-" + projectId + "-1.0.0.zip";
        const json entry = {{"id", "file/" + file}, {"projectId", projectId}, {"name", title.empty() ? projectId : title}, {"version", "1.0.0"}, {"file", file}};
        return finish(entry, nullptr);
    }
    // Resource packs are .zip files, filed under a game version; when none is filed under this one, the newest of any version.
    auto file = modrinth_.chooseFile(projectId, options_.gameVersion, "", ".zip");
    if (!file && file.error.code == "no_file") file = modrinth_.chooseFile(projectId, "", "", ".zip");
    if (!file) {
        const Error error = file.error;
        return finish(json::object(), &error);
    }
    mutate([&](json& s) { s["resourcepacks"]["busy"][projectId] = "Downloading " + file->filename + "…"; });
    const auto done = modrinth_.install(*file, title.empty() ? projectId : title, resourcepacksDir(), modsCancel_);
    if (!done) {
        const Error error = done.error;
        return finish(json::object(), &error);
    }
    std::string text;
    json index = readFile(resourcepacksIndexFile(), text) ? json::parse(text, nullptr, false) : json::object();
    if (!index.is_object()) index = json::object();
    const json entry = {{"title", done->title}, {"version", done->versionNumber}, {"file", done->file}};
    if (index.contains(projectId) && index[projectId].is_object() && index[projectId].value("file", "") != done->file) {
        std::error_code ec;
        fs::remove(resourcepacksDir() / fs::path(widen(index[projectId].value("file", ""))), ec);
    }
    index[projectId] = entry;
    writeFileAtomic(resourcepacksIndexFile(), dump(index));
    finish(entry, nullptr);
}

void App::removeResourcePackTask(const json& id, std::string packId) {
    if (packId.find_first_of("/\\") != std::string::npos || packId.find("..") != std::string::npos) {
        answerLater(id, false, errorJson(Error{"bad_pack", "That is not a resource pack name."}));
        return;
    }
    const fs::path target = resourcepacksDir() / fs::path(widen(packId));
    std::error_code ec;
    if (!fs::exists(target, ec)) {
        answerLater(id, false, errorJson(Error{"not_found", "No resource pack called " + packId + "."}));
        return;
    }
    // Forget it in the index and in the client's enabled list too, so nothing points at a file that is gone.
    std::string text;
    json index = readFile(resourcepacksIndexFile(), text) ? json::parse(text, nullptr, false) : json::object();
    if (index.is_object()) {
        for (auto it = index.begin(); it != index.end();) {
            if (it->is_object() && it->value("file", "") == packId) it = index.erase(it);
            else ++it;
        }
        writeFileAtomic(resourcepacksIndexFile(), dump(index));
    }
    std::vector<std::string> ids = enabledResourcePacks();
    const std::string enabledId = "file/" + packId;
    ids.erase(std::remove(ids.begin(), ids.end(), enabledId), ids.end());
    std::string joined;
    for (const std::string& oneId : ids) joined += (joined.empty() ? "" : "|") + oneId;
    falcon::OptionsFile options = falcon::OptionsFile::load(clientGameDir() / "falcon_options.txt");
    options.set("resourcePacks", joined);
    options.save(clientGameDir() / "falcon_options.txt");
    if (fs::is_directory(target, ec)) fs::remove_all(target, ec);
    else fs::remove(target, ec);
    if (ec) {
        answerLater(id, false, errorJson(Error{"remove_failed", "The resource pack could not be removed: " + ec.message() + "."}));
        return;
    }
    const json installed = loadInstalledResourcePacks();
    mutate([&](json& s) {
        s["resourcepacks"]["installed"] = installed;
        s["resourcepacks"]["enabled"] = json(ids);
    });
    answerLater(id, true, json{});
}

void App::searchWorldsTask(const json& id, int generation, std::string text, int offset, std::string gameVersion, std::string sort) {
    const auto superseded = [&] { return generation != worldsSearchGeneration_.load() || stopping_.load(); };
    if (superseded()) return answerLater(id, true, json{{"superseded", true}});
    if (options_.mock || !options_.mockState.empty()) {
        if (!modsSleep(450)) return answerLater(id, true, json{{"superseded", true}});
        return answerLater(id, true, json{{"hits", json::array()}, {"offset", offset}, {"limit", kModsPageSize}, {"total", 0}, {"query", text}});
    }
    ModQuery query;
    query.text = text;
    query.gameVersion = gameVersion;
    query.sort = sort;
    query.offset = offset;
    query.limit = kModsPageSize;
    {  // (the saves folder is the truth about what worlds are there)
        const json installed = loadInstalledWorlds();
        mutate([&](json& s) { s["worlds"]["installed"] = installed; });
    }
    auto page = modrinth_.searchWorlds(query);
    if (!page) return answerLater(id, false, errorJson(page.error));
    if (page->hits.empty() && !query.gameVersion.empty()) {
        ModQuery anyVersion = query;
        anyVersion.gameVersion.clear();
        const auto wider = modrinth_.searchWorlds(anyVersion);
        if (wider && !wider->hits.empty()) page = wider;
    }
    if (superseded()) return answerLater(id, true, json{{"superseded", true}});
    std::vector<std::string> urls, fallbackUrls;
    for (const ModHit& hit : page->hits) {
        urls.push_back(hit.iconUrl);
        fallbackUrls.push_back(hit.fallbackIconUrl);
    }
    const std::vector<std::string> icons = modrinth_.icons(urls, fallbackUrls);
    json hits = json::array();
    for (std::size_t i = 0; i < page->hits.size(); ++i) {
        const ModHit& hit = page->hits[i];
        hits.push_back(json{{"projectId", hit.projectId}, {"slug", hit.slug}, {"title", hit.title}, {"description", hit.description}, {"author", hit.author}, {"icon", icons[i]}, {"downloads", hit.downloads}, {"categories", hit.categories}});
    }
    answerLater(id, true, json{{"hits", hits}, {"offset", page->offset}, {"limit", page->limit}, {"total", page->total}, {"query", text}});
}

void App::installWorldTask(const json& id, std::string projectId, std::string title) {
    const bool mock = options_.mock || !options_.mockState.empty();
    const auto finish = [&](const std::string& folder, const Error* error) {
        mutate([&](json& s) {
            s["worlds"]["busy"].erase(projectId);
            if (error == nullptr) s["worlds"]["installed"] = loadInstalledWorlds();
        });
        if (error != nullptr) {
            logLine("the world " + projectId + " was not installed: " + error->code + ": " + error->message);
            answerLater(id, false, errorJson(*error));
        } else {
            answerLater(id, true, json{{"projectId", projectId}, {"folder", folder}});
        }
    };
    if (mock) {
        if (!modsSleep(900)) {
            const Error closing{"cancelled", "The launcher is closing."};
            return finish("", &closing);
        }
        return finish(title.empty() ? projectId : title, nullptr);
    }
    auto finishError = [&](std::string code, std::string message) {
        const Error error{code, message};
        return finish("", &error);
    };
    // Worlds are .zip files, filed under a game version; when none is filed under this one, the newest of any version.
    auto file = modrinth_.chooseFile(projectId, options_.gameVersion, "", ".zip");
    if (!file && file.error.code == "no_file") file = modrinth_.chooseFile(projectId, "", "", ".zip");
    if (!file) return finish("", &file.error);
    mutate([&](json& s) { s["worlds"]["busy"][projectId] = "Downloading " + file->filename + "…"; });
    const fs::path temporary = dataRoot() / "world-downloads" / (projectId + ".zip");
    const auto done = modrinth_.downloadTo(*file, temporary, modsCancel_);
    std::error_code ignored;
    if (!done) {
        fs::remove(temporary, ignored);
        return finish("", &done.error);
    }
    const auto zip = falcon::ZipArchive::open(temporary);
    if (!zip) {
        fs::remove(temporary, ignored);
        return finishError("bad_world", "That download is not a zip a world can be unpacked from.");
    }
    // The world folder is the one holding level.dat (a download may wrap the world in a folder of its name, or hold it at the root).
    std::string root;
    bool rooted = false;
    for (const std::string& name : zip->names()) {
        if (name == "level.dat") {
            root.clear();
            rooted = true;
            break;
        }
        if (name.size() > 11 && name.ends_with("/level.dat")) {
            root = name.substr(0, name.find('/'));
            rooted = true;
            break;
        }
    }
    if (!rooted) {
        fs::remove(temporary, ignored);
        return finishError("bad_world", "That download is not a world (it has no level.dat).");
    }
    std::string folderName = root;
    if (folderName.empty()) {
        folderName = title.empty() ? projectId : title;
        for (char& c : folderName) {
            const bool alnum = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
            if (!alnum && c != '-' && c != '_') c = '-';
        }
        while (folderName.size() > 1 && folderName.front() == '-') folderName.erase(folderName.begin());
        if (folderName.empty() || folderName == "-") folderName = projectId;
    }
    const fs::path target = savesDir() / folderName;
    std::error_code ec;
    if (fs::exists(target, ec)) {
        fs::remove(temporary, ignored);
        return finishError("already_installed", "A world called " + folderName + " is already in your saves folder.");
    }
    fs::create_directories(target, ec);
    if (ec) {
        fs::remove(temporary, ignored);
        return finishError("disk", "The saves folder could not be made: " + ec.message() + ".");
    }
    // Unpack, staying inside the new world folder whatever the entry names claim.
    bool unpacked = true;
    for (const std::string& name : zip->names()) {
        std::string rel = name;
        if (!root.empty()) {
            if (name == root || name.rfind(root + "/", 0) != 0) continue;
            rel = name.substr(root.size() + 1);
        }
        if (rel.empty() || rel.back() == '/') continue;  // (a folder entry: its files make it)
        bool safe = rel.front() != '/';
        for (std::size_t segmentAt = 0; safe && segmentAt <= rel.size();) {
            const std::size_t slash = rel.find('/', segmentAt);
            const std::string part = rel.substr(segmentAt, slash == std::string::npos ? std::string::npos : slash - segmentAt);
            if (part.empty() || part == "..") safe = false;
            if (slash == std::string::npos) break;
            segmentAt = slash + 1;
        }
        const auto bytes = safe ? zip->read(name) : std::nullopt;
        if (!bytes) {
            unpacked = false;
            break;
        }
        const fs::path out = target / fs::path(widen(rel));
        if (out.has_parent_path()) fs::create_directories(out.parent_path(), ec);
        std::ofstream fileOut(out, std::ios::binary | std::ios::trunc);
        if (ec || !fileOut) {
            unpacked = false;
            break;
        }
        fileOut.write(reinterpret_cast<const char*>(bytes->data()), static_cast<std::streamsize>(bytes->size()));
        if (!fileOut) {
            unpacked = false;
            break;
        }
    }
    fs::remove(temporary, ignored);
    if (!unpacked) {
        fs::remove_all(target, ec);
        return finishError("bad_world", "That world could not be unpacked, so it was not installed.");
    }
    logLine("installed the world " + (title.empty() ? projectId : title) + " as " + folderName);
    finish(folderName, nullptr);
}

void App::getProjectTask(const json& id, std::string query) {
    if (options_.mock || !options_.mockState.empty()) {
        if (!modsSleep(450)) return answerLater(id, false, errorJson(Error{"cancelled", "The launcher is closing."}));
        return answerLater(id, true, json{{"projectId", query}, {"slug", query}, {"type", "mod"}, {"title", query}, {"description", "Mock project."}, {"author", ""}, {"icon", ""}, {"downloads", 0}, {"categories", json::array()}});
    }
    const auto project = modrinth_.project(query);
    if (!project) return answerLater(id, false, errorJson(project.error));
    std::vector<std::string> urls{project->iconUrl}, fallbackUrls{project->rawIconUrl};
    const std::vector<std::string> icons = modrinth_.icons(urls, fallbackUrls);
    answerLater(id, true, json{{"projectId", project->id},
                               {"slug", project->slug},
                               {"type", project->projectType},
                               {"title", project->title},
                               {"description", project->description},
                               {"author", ""},
                               {"icon", icons.empty() ? "" : icons[0]},
                               {"downloads", project->downloads},
                               {"categories", project->categories}});
}

// Helper for mock shader search
struct MockShader {
    std::string title;
    std::string slug;
    std::string description;
    std::int64_t downloads;
    std::string iconUrl;
};

json App::mockShaderSearch(const std::string& text, int offset, int limit) const {
    // Return a few mock shader packs
    json hits = json::array();
    const std::vector<MockShader> mockShaders = {
        {"Complementary Shaders", "complementary_shaders", "A beautiful shader pack with realistic lighting and shadows.", 125000, "https://example.com/icon.png"},
        {"BSL Shaders", "bsl_shaders", "High quality shader pack with customizable options.", 98000, "https://example.com/icon2.png"},
        {"SEUS PTGI", "seus_ptgi", "Path traced global illumination for Minecraft.", 87000, "https://example.com/icon3.png"},
    };
    for (const auto& s : mockShaders) {
        if (!text.empty() && s.title.find(text) == std::string::npos && s.slug.find(text) == std::string::npos) continue;
        json entry;
        entry["projectId"] = s.slug;
        entry["slug"] = s.slug;
        entry["title"] = s.title;
        entry["description"] = s.description;
        entry["author"] = "Mock Author";
        entry["icon"] = "";
        entry["downloads"] = s.downloads;
        entry["categories"] = json::array({"shader"});
        hits.push_back(std::move(entry));
    }
    // A page of the mock catalogue, so "Show more" behaves as it does against Modrinth.
    json page = json::array();
    const int start = std::min(std::max(offset, 0), static_cast<int>(hits.size()));
    const int end = std::min(start + std::max(limit, 1), static_cast<int>(hits.size()));
    for (int i = start; i < end; ++i) page.push_back(hits[i]);
    return json{{"hits", page}, {"offset", start}, {"limit", limit}, {"total", static_cast<int>(hits.size())}, {"query", text}};
}

}  // namespace launcher
