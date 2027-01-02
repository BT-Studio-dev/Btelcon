#pragma once

#include "falcon/game/key_mappings.hpp"
#include "falcon/ui/screen.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <vector>

namespace falcon {

class GameOptions;
class Window;

// The press/release state shared by the on-screen controls. It deliberately has no Window dependency, so the one-frame
// tap behavior can be tested without a graphics context. A key stays down until the last holder releases it.
class TouchInputState {
public:
    // True only for the first holder of a key; additional holders are tracked without another press event.
    bool press(const KeyId& key);
    // True when the last holder released it and a release should be queued for the next frame.
    bool release(const KeyId& key);
    // Releases due now. A newer press cancels its older queued release.
    [[nodiscard]] std::vector<KeyId> takeReleases();

private:
    [[nodiscard]] static int id(const KeyId& key) { return (static_cast<int>(key.type) << 16) | key.code; }
    std::map<int, int> holds_;
    std::vector<KeyId> pending_;
};

// The controls drawn on the screen of a phone (Android, and FALCON_TOUCH on a desktop to try them with the mouse). A finger on a control holds the key or
// mouse button that control is bound to, so the game hears the same input as from a keyboard; a finger anywhere else turns the view. Positions are fractions
// of the screen, so one layout fits every size, and HUD Settings (TouchLayoutScreen) moves them.
class TouchControls {
public:
    enum Id { kMove, kJump, kSneak, kAttack, kUse, kInventory, kChat, kPause, kDebug, kView, kDrop, kZoom, kSprint, kPlayerList, kCommand,
              kHotbar1, kHotbar2, kHotbar3, kHotbar4, kHotbar5, kHotbar6, kHotbar7, kHotbar8, kHotbar9, kCount };
    struct Control {
        float x = 0.0f, y = 0.0f;  // the centre, as fractions of the GUI's width and height
        int size = 32;             // GUI units across
        bool hidden = false;       // not drawn and not touchable in game (the editor still shows it, ghosted)
    };

    TouchControls(Window& window, const GameOptions& options, std::filesystem::path file);

    // A finger, in GUI units. `id` tells the fingers apart.
    void down(int id, double x, double y, int guiWidth, int guiHeight);
    void move(int id, double x, double y);
    void up(int id);
    // Lets everything go: a menu opened over the world, or the app lost the screen.
    void releaseAll();
    // Releases are held through the current gameplay tick and delivered before the next frame's new input.
    void releaseTaps();

    // In the editor (editorMode) hidden controls are drawn ghosted and `selected` gets an outline.
    void render(GuiGraphics& graphics, bool editorMode = false, int selected = -1) const;
    // The small Show/Hide button remains available when the rest of the controls are hidden.
    [[nodiscard]] bool visible() const { return visible_; }
    void toggleVisible();
    [[nodiscard]] static bool onVisibilityButton(double x, double y, int guiWidth);
    // The buttons of a menu, at the right edge: leave it (a phone has no Escape key), and bring up the keyboard where the game cannot tell it is wanted.
    static void renderClose(GuiGraphics& graphics);
    static void renderKeyboardButton(GuiGraphics& graphics);
    [[nodiscard]] static bool onClose(double x, double y, int guiWidth);
    [[nodiscard]] static bool onKeyboardButton(double x, double y, int guiWidth);

    [[nodiscard]] const Control& control(int id) const { return controls_[static_cast<std::size_t>(id)]; }
    void setSize(int id, int size);    // clamped to a finger-friendly range
    void setHidden(int id, bool hidden);
    [[nodiscard]] float opacity() const { return opacity_; }
    void setOpacity(float opacity);    // clamped to 0.25..1
    [[nodiscard]] int controlAt(double x, double y, int guiWidth, int guiHeight, bool includeHidden = false) const;  // -1: none
    void place(int id, float x, float y);
    void reset();
    void save() const;

private:
    struct Finger {
        int control = -1;  // -1: turning the view
        double x = 0.0, y = 0.0;
        bool forward = false, back = false, left = false, right = false, sprint = false;
    };

    bool hold(const char* action, bool down);  // down returns true only when this caller acquired the hold
    void tap(const char* action);
    void tapKey(int code);
    void steer(Finger& finger, double x, double y);

    Window& window_;
    const GameOptions& options_;
    std::filesystem::path file_;
    std::array<Control, kCount> controls_{};
    std::map<int, Finger> fingers_;
    int guiWidth_ = 0;
    int guiHeight_ = 0;
    bool sneaking_ = false;
    bool visible_ = true;
    float opacity_ = 1.0f;
    TouchInputState input_;
};

// What one finger on a menu means: a tap clicks, a sideways drag holds the button (sliders), an up or down drag scrolls, and a finger held still is
// the right button (taking half a stack).
class MenuTouch {
public:
    struct Actions {
        std::function<void(double x, double y)> point;        // where the cursor is now, in GUI units
        std::function<void(int button, bool down)> button;
        std::function<void(double notches)> scroll;          // > 0 is up
    };
    explicit MenuTouch(Actions actions) : actions_(std::move(actions)) {}

    // `dragAtOnce`: the screen is one where every drag moves something (HUD Settings).
    void down(double x, double y, double millis, bool dragAtOnce = false);
    void move(double x, double y);
    void up(double x, double y);
    void tick(double millis);
    void cancel();

private:
    enum class State { Idle, Undecided, Dragging, Scrolling, Done };
    Actions actions_;
    State state_ = State::Idle;
    double startX_ = 0.0, startY_ = 0.0, lastY_ = 0.0, since_ = 0.0;
};

// Options > HUD Settings: drag each control to where the thumb wants it.
class TouchLayoutScreen final : public Screen {
public:
    TouchLayoutScreen(ScreenNavigator& navigator, TouchControls& controls, const Font& font);
    void render(GuiGraphics& graphics, int mouseX, int mouseY, const FrameTime& time) override;
    bool mouseClicked(double x, double y, int button) override;
    void mouseReleased(double x, double y, int button) override;
    void mouseDragged(double x, double y) override;
    void onClose() override;

protected:
    void init() override;

private:
    void resizeSelected(int delta);
    void toggleSelectedHidden();
    void syncEditorWidgets();

    TouchControls& controls_;
    const Font& font_;
    int dragged_ = -1;
    int selected_ = -1;
    bool snap_ = false;
    Button* toggleButton_ = nullptr;
    Button* snapButton_ = nullptr;
    SliderWidget* opacitySlider_ = nullptr;
};

}  // namespace falcon
