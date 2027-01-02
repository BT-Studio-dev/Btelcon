#include "falcon/game/touch_controls.hpp"

#include "falcon/game/game_options.hpp"
#include "falcon/platform/window.hpp"
#include "falcon/ui/gui_graphics.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

namespace falcon {

namespace {

constexpr int kGlfwEscape = 256;
constexpr int kHotbarWidth = 182, kHotbarHeight = 22;

struct Look {
    const char* name;    // in falcon_touch.txt
    const char* label;   // on the button
    const char* action;  // the key binding it holds ("" for the ones handled by hand)
    TouchControls::Control place;
};

constexpr std::array<Look, TouchControls::kCount> kLooks{{
    {"move", "", "", {0.13f, 0.70f, 76}},
    {"jump", "Jump", "key.jump", {0.91f, 0.70f, 36}},
    {"sneak", "Sneak", "key.sneak", {0.91f, 0.48f, 32}},
    {"attack", "Hit", "key.attack", {0.80f, 0.82f, 36}},
    {"use", "Use", "key.use", {0.80f, 0.58f, 36}},
    {"inventory", "Inv", "key.inventory", {0.94f, 0.09f, 26}},
    {"chat", "Chat", "key.chat", {0.43f, 0.08f, 26}},
    {"pause", "Menu", "", {0.53f, 0.08f, 26}},
    {"debug", "F3", "key.debug.overlay", {0.06f, 0.08f, 26}},
    {"view", "F5", "key.togglePerspective", {0.14f, 0.08f, 26}},
    {"drop", "Drop", "key.drop", {0.86f, 0.09f, 26}},
    {"zoom", "Zoom", "key.zoom", {0.91f, 0.34f, 32, true}},  // (hidden until HUD Settings unhides it: Falcon Extras' zoom, held while touched)
    // The keys that had no button at all, likewise hidden until unhidden in HUD Settings: sprint and the player
    // list are held while touched; the command key ("/") and the hotbar numbers are one press each.
    {"sprint", "Sprint", "key.sprint", {0.13f, 0.50f, 32, true}},
    {"playerlist", "Tab", "key.playerlist", {0.24f, 0.08f, 26, true}},
    {"command", "/", "key.command", {0.34f, 0.08f, 26, true}},
    {"hotbar1", "1", "key.hotbar.1", {0.32f, 0.86f, 24, true}},
    {"hotbar2", "2", "key.hotbar.2", {0.365f, 0.86f, 24, true}},
    {"hotbar3", "3", "key.hotbar.3", {0.41f, 0.86f, 24, true}},
    {"hotbar4", "4", "key.hotbar.4", {0.455f, 0.86f, 24, true}},
    {"hotbar5", "5", "key.hotbar.5", {0.50f, 0.86f, 24, true}},
    {"hotbar6", "6", "key.hotbar.6", {0.545f, 0.86f, 24, true}},
    {"hotbar7", "7", "key.hotbar.7", {0.59f, 0.86f, 24, true}},
    {"hotbar8", "8", "key.hotbar.8", {0.635f, 0.86f, 24, true}},
    {"hotbar9", "9", "key.hotbar.9", {0.68f, 0.86f, 24, true}},
}};

unsigned scaleAlpha(unsigned argb, float alpha) {
    const unsigned scaled = static_cast<unsigned>((argb >> 24) * alpha);
    return (scaled << 24) | (argb & 0x00FFFFFFu);
}

void drawButton(GuiGraphics& g, int cx, int cy, int size, const char* label, bool held, float alpha = 1.0f) {
    const int x = cx - size / 2, y = cy - size / 2;
    g.fill(x, y, x + size, y + size, scaleAlpha(held ? 0x90FFFFFFu : 0x60000000u, alpha));
    g.fill(x, y, x + size, y + 1, scaleAlpha(0x80FFFFFFu, alpha));
    g.fill(x, y + size - 1, x + size, y + size, scaleAlpha(0x80FFFFFFu, alpha));
    g.fill(x, y + 1, x + 1, y + size - 1, scaleAlpha(0x80FFFFFFu, alpha));
    g.fill(x + size - 1, y + 1, x + size, y + size - 1, scaleAlpha(0x80FFFFFFu, alpha));
    if (*label != '\0') g.text(label, static_cast<float>(cx - g.textWidth(label) / 2), static_cast<float>(cy - 4), scaleAlpha(0xFFFFFFFFu, alpha));
}

}  // namespace

TouchControls::TouchControls(Window& window, const GameOptions& options, std::filesystem::path file) : window_(window), options_(options), file_(std::move(file)) {
    reset();
    // One line per fact (`name x y`, `name.size n 0`, `name.hidden 1 0`, `opacity 0.85 0`), so a layout
    // written by this build still reads (with defaults for the rest) in an older one, and vice versa.
    std::ifstream in(file_);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string name;
        float x = 0.0f, y = 0.0f;
        if (!(fields >> name >> x >> y)) continue;
        if (name == "visible") {
            visible_ = x != 0.0f;
            continue;
        }
        if (name == "opacity") {
            setOpacity(x);
            continue;
        }
        std::string base = name;
        int suffix = 0;  // 0: position, 1: size, 2: hidden
        if (name.ends_with(".size")) {
            base = name.substr(0, name.size() - 5);
            suffix = 1;
        } else if (name.ends_with(".hidden")) {
            base = name.substr(0, name.size() - 7);
            suffix = 2;
        }
        for (std::size_t i = 0; i < kLooks.size(); ++i) {
            if (base != kLooks[i].name) continue;
            if (suffix == 1)
                controls_[i].size = std::clamp(static_cast<int>(x), 14, 160);
            else if (suffix == 2)
                controls_[i].hidden = x != 0.0f;
            else
                place(static_cast<int>(i), x, y);
        }
    }
}

void TouchControls::reset() {
    for (std::size_t i = 0; i < kLooks.size(); ++i) controls_[i] = kLooks[i].place;
    opacity_ = 1.0f;
}

void TouchControls::setSize(int id, int size) {
    controls_[static_cast<std::size_t>(id)].size = std::clamp(size, 14, 160);
}

void TouchControls::setHidden(int id, bool hidden) {
    controls_[static_cast<std::size_t>(id)].hidden = hidden;
}

void TouchControls::setOpacity(float opacity) {
    opacity_ = std::clamp(opacity, 0.25f, 1.0f);
}

void TouchControls::place(int id, float x, float y) {
    Control& c = controls_[static_cast<std::size_t>(id)];
    c.x = std::clamp(x, 0.02f, 0.98f);
    c.y = std::clamp(y, 0.04f, 0.96f);
}

void TouchControls::save() const {
    std::ofstream out(file_, std::ios::trunc);
    out << "visible " << (visible_ ? 1 : 0) << ' ' << 0.0f << ' ' << 0.0f << '\n';
    out << "opacity " << opacity_ << ' ' << 0.0f << '\n';
    for (std::size_t i = 0; i < kLooks.size(); ++i) {
        out << kLooks[i].name << ' ' << controls_[i].x << ' ' << controls_[i].y << '\n';
        out << kLooks[i].name << ".size " << controls_[i].size << ' ' << 0.0f << '\n';
        out << kLooks[i].name << ".hidden " << (controls_[i].hidden ? 1 : 0) << ' ' << 0.0f << '\n';
    }
}

int TouchControls::controlAt(double x, double y, int guiWidth, int guiHeight, bool includeHidden) const {
    for (std::size_t i = 0; i < controls_.size(); ++i) {
        const Control& c = controls_[i];
        if (c.hidden && !includeHidden) continue;
        const double half = c.size / 2.0;
        if (std::abs(x - c.x * guiWidth) <= half && std::abs(y - c.y * guiHeight) <= half) return static_cast<int>(i);
    }
    return -1;
}

bool TouchInputState::press(const KeyId& key) {
    const int keyId = id(key);
    int& holds = holds_[keyId];
    if (holds == 0) {
        pending_.erase(std::remove_if(pending_.begin(), pending_.end(), [&](const KeyId& pending) { return id(pending) == keyId; }), pending_.end());
    }
    return ++holds == 1;
}

bool TouchInputState::release(const KeyId& key) {
    const int keyId = id(key);
    auto it = holds_.find(keyId);
    if (it == holds_.end() || it->second == 0) return false;
    if (--it->second > 0) return false;
    holds_.erase(it);
    pending_.push_back(key);
    return true;
}

std::vector<KeyId> TouchInputState::takeReleases() {
    std::vector<KeyId> out;
    for (const KeyId& key : pending_) {
        if (!holds_.contains(id(key))) out.push_back(key);
    }
    pending_.clear();
    return out;
}

// Holds or lets go whatever the action is bound to, the way the window would have reported the real key or button.
bool TouchControls::hold(const char* action, bool down) {
    const std::size_t index = keyMappingIndex(action);
    if (index >= kKeyMappingCount) return false;
    const KeyId key = options_.keyBindings.key(index);
    if (key.isUnbound()) return false;
    if (down) {
        if (!input_.press(key)) return false;  // another finger already holds this binding
    } else {
        return input_.release(key);  // the last release is deferred until the next frame's input poll
    }
    if (key.type == KeyId::Type::Keyboard) {
        window_.setSimulatedKey(key.code, true);
        if (window_.onKey) window_.onKey(key.code, 1, 0);
    } else {
        window_.setSimulatedButton(key.code, true);
        if (window_.onWorldButton) window_.onWorldButton(key.code, 1);
    }
    return true;
}

void TouchControls::tap(const char* action) {
    // press() also counts additional holders when it returns false. Always pair that press with a release,
    // but let hold() emit key-down only for the first holder; the release is deferred until after this frame's poll.
    hold(action, true);
    hold(action, false);
}

void TouchControls::tapKey(int code) {
    const KeyId key = KeyId::keyboard(code);
    const bool firstHolder = input_.press(key);
    if (firstHolder) {
        window_.setSimulatedKey(code, true);
        if (window_.onKey) window_.onKey(code, 1, 0);
    }
    // Balance every press, including a press on a binding another finger already holds.
    input_.release(key);
}

void TouchControls::releaseTaps() {
    for (const KeyId& key : input_.takeReleases()) {
        if (key.type == KeyId::Type::Keyboard) {
            window_.setSimulatedKey(key.code, false);
            if (window_.onKey) window_.onKey(key.code, 0, 0);
        } else {
            window_.setSimulatedButton(key.code, false);
            if (window_.onWorldButton) window_.onWorldButton(key.code, 0);
        }
    }
}

void TouchControls::steer(Finger& finger, double x, double y) {
    const Control& c = controls_[kMove];
    const double radius = c.size / 2.0;
    const double dx = (x - c.x * guiWidth_) / radius, dy = (y - c.y * guiHeight_) / radius;
    const auto set = [&](bool& now, bool want, const char* action) {
        if (now == want) return;
        now = want;
        hold(action, want);
    };
    set(finger.forward, dy < -0.35, "key.forward");
    set(finger.back, dy > 0.35, "key.back");
    set(finger.left, dx < -0.35, "key.left");
    set(finger.right, dx > 0.35, "key.right");
    set(finger.sprint, dy < -1.35, "key.sprint");  // pushed well past the top of the stick
}

void TouchControls::down(int id, double x, double y, int guiWidth, int guiHeight) {
    guiWidth_ = guiWidth;
    guiHeight_ = guiHeight;
    up(id);
    Finger finger;
    finger.x = x;
    finger.y = y;
    finger.control = visible_ ? controlAt(x, y, guiWidth, guiHeight) : -1;
    const int hotbarLeft = (guiWidth - kHotbarWidth) / 2;
    if (visible_ && finger.control < 0 && y >= guiHeight - kHotbarHeight && x >= hotbarLeft && x < hotbarLeft + kHotbarWidth) {
        const int slot = std::clamp(static_cast<int>((x - hotbarLeft - 1) / 20), 0, 8);
        const std::string action = "key.hotbar." + std::to_string(slot + 1);
        tap(action.c_str());
        return;
    }
    if (finger.control == kMove) {
        steer(fingers_[id] = finger, x, y);
        return;
    }
    if (finger.control == kPause) {
        tapKey(kGlfwEscape);
        return;
    }
    if (finger.control == kSneak) {  // stays down until touched again: two thumbs are busy enough
        sneaking_ = !sneaking_;
        hold("key.sneak", sneaking_);
    } else if (finger.control == kInventory || finger.control == kChat || finger.control == kDebug || finger.control == kView || finger.control == kDrop ||
               finger.control == kCommand || (finger.control >= kHotbar1 && finger.control <= kHotbar9)) {  // one press each (zoom, sprint and player list are held instead)
        tap(kLooks[static_cast<std::size_t>(finger.control)].action);
        return;
    } else if (finger.control >= 0) {
        hold(kLooks[static_cast<std::size_t>(finger.control)].action, true);
    }
    fingers_[id] = finger;
}

void TouchControls::move(int id, double x, double y) {
    const auto it = fingers_.find(id);
    if (it == fingers_.end()) return;
    Finger& finger = it->second;
    if (finger.control == kMove) {
        steer(finger, x, y);
    } else if (finger.control < 0 || finger.control == kAttack) {  // (the thumb that hits can aim at the same time)
        constexpr double kPixelsPerGuiUnit = 3.0;  // a turn of the same size on every screen
        window_.addCursorDelta((x - finger.x) * kPixelsPerGuiUnit, (y - finger.y) * kPixelsPerGuiUnit);
    }
    finger.x = x;
    finger.y = y;
}

void TouchControls::up(int id) {
    const auto it = fingers_.find(id);
    if (it == fingers_.end()) return;
    const Finger finger = it->second;
    fingers_.erase(it);
    if (finger.control == kMove) {
        if (finger.forward) hold("key.forward", false);
        if (finger.back) hold("key.back", false);
        if (finger.left) hold("key.left", false);
        if (finger.right) hold("key.right", false);
        if (finger.sprint) hold("key.sprint", false);
    } else if (finger.control == kJump || finger.control == kAttack || finger.control == kUse || finger.control == kZoom || finger.control == kSprint || finger.control == kPlayerList) {
        hold(kLooks[static_cast<std::size_t>(finger.control)].action, false);
    }
}

void TouchControls::releaseAll() {
    while (!fingers_.empty()) up(fingers_.begin()->first);
    if (sneaking_) {
        sneaking_ = false;
        hold("key.sneak", false);
    }
    // A menu or a hidden control must not leave a movement key held behind it.
    releaseTaps();
}

void TouchControls::toggleVisible() {
    releaseAll();
    visible_ = !visible_;
    save();
}

void TouchControls::render(GuiGraphics& graphics, bool editorMode, int selected) const {
    const int width = graphics.guiWidth(), height = graphics.guiHeight();
    if (visible_) {
        for (std::size_t i = 0; i < controls_.size(); ++i) {
        const Control& c = controls_[i];
        if (c.hidden && !editorMode) continue;
        const float alpha = opacity_ * (c.hidden ? 0.35f : 1.0f);
        const int cx = static_cast<int>(c.x * width), cy = static_cast<int>(c.y * height);
        bool held = i == kSneak && sneaking_;
        const Finger* stick = nullptr;
        for (const auto& [id, finger] : fingers_) {
            if (finger.control != static_cast<int>(i)) continue;
            if (i == kMove) stick = &finger;
            else if (i != kSneak) held = true;
        }
        drawButton(graphics, cx, cy, c.size, kLooks[i].label, held, alpha);
        if (i == kMove) {
            int kx = cx, ky = cy;
            if (stick != nullptr) {
                const int reach = c.size / 2;
                kx = std::clamp(static_cast<int>(stick->x), cx - reach, cx + reach);
                ky = std::clamp(static_cast<int>(stick->y), cy - reach, cy + reach);
            }
            drawButton(graphics, kx, ky, c.size / 3, "", stick != nullptr, alpha);
        }
        if (editorMode && static_cast<int>(i) == selected) {
            // The control the Size / Hide buttons act on, outlined so the target is never in doubt.
            const int half = c.size / 2 + 3;
            graphics.fill(cx - half, cy - half, cx + half, cy - half + 2, 0xFFFFC94Du);
            graphics.fill(cx - half, cy + half - 2, cx + half, cy + half, 0xFFFFC94Du);
            graphics.fill(cx - half, cy - half, cx - half + 2, cy + half, 0xFFFFC94Du);
            graphics.fill(cx + half - 2, cy - half, cx + half, cy + half, 0xFFFFC94Du);
        }
        }
    }
    // Keep a small way back when the controls are hidden; it is outside the look/drag area's important controls.
    drawButton(graphics, width - 18, 72, 30, visible_ ? "Hide" : "Show", false);
}

bool TouchControls::onVisibilityButton(double x, double y, int guiWidth) {
    return x >= guiWidth - 36 && x <= guiWidth && y >= 54 && y <= 90;
}

void TouchControls::renderClose(GuiGraphics& graphics) { drawButton(graphics, graphics.guiWidth() - 14, 14, 24, "X", false); }
void TouchControls::renderKeyboardButton(GuiGraphics& graphics) { drawButton(graphics, graphics.guiWidth() - 14, 42, 24, "Aa", false); }
bool TouchControls::onKeyboardButton(double x, double y, int guiWidth) { return x >= guiWidth - 26 && y > 28 && y <= 54; }

namespace {
constexpr double kSlop = 6.0;           // GUI units a finger may wander and still be a tap
constexpr double kLongPressMillis = 450.0;
constexpr double kUnitsPerNotch = 12.0;
}  // namespace

void MenuTouch::down(double x, double y, double millis, bool dragAtOnce) {
    cancel();
    startX_ = x;
    startY_ = lastY_ = y;
    since_ = millis;
    actions_.point(x, y);
    if (dragAtOnce) {
        state_ = State::Dragging;
        actions_.button(0, true);
    } else {
        state_ = State::Undecided;
    }
}

void MenuTouch::move(double x, double y) {
    if (state_ == State::Undecided) {
        const double dx = std::abs(x - startX_), dy = std::abs(y - startY_);
        if (dx <= kSlop && dy <= kSlop) return;
        if (dx >= dy) {  // (pressed where the finger started: that is the slider it took hold of)
            state_ = State::Dragging;
            actions_.point(startX_, startY_);
            actions_.button(0, true);
        } else {
            state_ = State::Scrolling;
        }
    }
    if (state_ == State::Dragging) {
        actions_.point(x, y);
    } else if (state_ == State::Scrolling) {
        actions_.point(x, y);
        const double notches = std::trunc((y - lastY_) / kUnitsPerNotch);
        if (notches != 0.0) {  // (the list follows the finger)
            lastY_ += notches * kUnitsPerNotch;
            actions_.scroll(notches);
        }
    }
}

void MenuTouch::up(double x, double y) {
    if (state_ == State::Undecided) {
        actions_.point(startX_, startY_);
        actions_.button(0, true);
        actions_.button(0, false);
    } else if (state_ == State::Dragging) {
        actions_.point(x, y);
        actions_.button(0, false);
    }
    state_ = State::Idle;
}

void MenuTouch::tick(double millis) {
    if (state_ != State::Undecided || millis - since_ < kLongPressMillis) return;
    state_ = State::Done;
    actions_.point(startX_, startY_);
    actions_.button(1, true);
    actions_.button(1, false);
}

void MenuTouch::cancel() {
    if (state_ == State::Dragging) actions_.button(0, false);
    state_ = State::Idle;
}

bool TouchControls::onClose(double x, double y, int guiWidth) { return x >= guiWidth - 26 && y <= 26; }

TouchLayoutScreen::TouchLayoutScreen(ScreenNavigator& navigator, TouchControls& controls, const Font& font) : Screen(navigator), controls_(controls), font_(font) {}

namespace {

// The opacity slider runs 0..1; the controls themselves stay between these two opacities.
double opacityToSlider(float opacity) {
    return (static_cast<double>(std::clamp(opacity, 0.25f, 1.0f)) - 0.25) / 0.75;
}

float sliderToOpacity(double value) {
    return static_cast<float>(0.25 + 0.75 * std::clamp(value, 0.0, 1.0));
}

}  // namespace

void TouchLayoutScreen::init() {
    const int cx = width_ / 2, cy = height_ / 2;
    addButton("Reset", Rect{cx - 104, cy, 100, 20}, [this] {
        controls_.reset();
        selected_ = -1;
        syncEditorWidgets();
    });
    addButton("Done", Rect{cx + 4, cy, 100, 20}, [this] { onClose(); });
    // What happens to the tapped control: resize it, or take it off the screen (it stays reachable here).
    addButton("Size -", Rect{cx - 104, cy + 24, 66, 20}, [this] { resizeSelected(-4); });
    addButton("Size +", Rect{cx - 34, cy + 24, 66, 20}, [this] { resizeSelected(4); });
    toggleButton_ = &addButton("Hide", Rect{cx + 36, cy + 24, 68, 20}, [this] { toggleSelectedHidden(); });
    snapButton_ = &addButton("Snap: Off", Rect{cx - 104, cy + 48, 100, 20}, [this] {
        snap_ = !snap_;
        syncEditorWidgets();
    });
    opacitySlider_ = &addSlider(Rect{cx + 4, cy + 48, 100, 20}, opacityToSlider(controls_.opacity()),
                                [](double value) { return "Opacity " + std::to_string(static_cast<int>(std::lround(sliderToOpacity(value) * 100.0f))) + "%"; },
                                [this](double value) { controls_.setOpacity(sliderToOpacity(value)); });
    syncEditorWidgets();
}

void TouchLayoutScreen::resizeSelected(int delta) {
    if (selected_ < 0) return;
    controls_.setSize(selected_, controls_.control(selected_).size + delta);
}

void TouchLayoutScreen::toggleSelectedHidden() {
    if (selected_ < 0) return;
    controls_.setHidden(selected_, !controls_.control(selected_).hidden);
    syncEditorWidgets();
}

void TouchLayoutScreen::syncEditorWidgets() {
    if (toggleButton_ != nullptr) {
        const bool hidden = selected_ >= 0 && controls_.control(selected_).hidden;
        toggleButton_->setMessage(hidden ? "Show" : "Hide");
    }
    if (snapButton_ != nullptr) snapButton_->setMessage(snap_ ? "Snap: On" : "Snap: Off");
    if (opacitySlider_ != nullptr) opacitySlider_->syncValue(opacityToSlider(controls_.opacity()));
}

void TouchLayoutScreen::render(GuiGraphics& graphics, int mouseX, int mouseY, const FrameTime& time) {
    ui().drawBackdrop(graphics, width_, height_, time.deltaTicks);
    controls_.render(graphics, true, selected_);
    Screen::render(graphics, mouseX, mouseY, time);
    const char* hint = "Drag the controls where you want them";
    graphics.text(hint, static_cast<float>((width_ - graphics.textWidth(hint)) / 2), static_cast<float>(height_ / 2 - 16), 0xFFFFFFFFu);
    if (selected_ >= 0) {
        const std::string label = kLooks[static_cast<std::size_t>(selected_)].name;
        const std::string text = label + " selected: Size / Hide act on it";
        graphics.text(text.c_str(), static_cast<float>((width_ - graphics.textWidth(text.c_str())) / 2), static_cast<float>(height_ / 2 + 76), 0xFFFFC94Du);
    }
}

bool TouchLayoutScreen::mouseClicked(double x, double y, int button) {
    if (Screen::mouseClicked(x, y, button)) return true;
    // Hidden controls can still be tapped here: they are drawn ghosted so they can be moved or shown again.
    dragged_ = controls_.controlAt(x, y, width_, height_, true);
    selected_ = dragged_;
    syncEditorWidgets();
    return dragged_ >= 0;
}

void TouchLayoutScreen::mouseReleased(double x, double y, int button) {
    dragged_ = -1;
    Screen::mouseReleased(x, y, button);
}

void TouchLayoutScreen::mouseDragged(double x, double y) {
    if (dragged_ >= 0) {
        float fx = static_cast<float>(x / width_), fy = static_cast<float>(y / height_);
        if (snap_) {  // the grid is 1/50 of the screen either way
            fx = std::round(fx / 0.02f) * 0.02f;
            fy = std::round(fy / 0.02f) * 0.02f;
        }
        controls_.place(dragged_, fx, fy);
    } else
        Screen::mouseDragged(x, y);
}

void TouchLayoutScreen::onClose() {
    controls_.save();
    Screen::onClose();
}

}  // namespace falcon
