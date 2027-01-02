#include "falcon/game/key_binds_screen.hpp"

#include "falcon/util/text_util.hpp"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <cmath>
#include <numbers>

namespace falcon {

// The key button's drawn contents: its pieces, centred, scrolled when they do not fit (see KeyButton's declaration).
void KeyButton::renderContents(GuiGraphics& g) {
    drawBackground(g);
    int total = 0;
    for (const KeyLabelPiece& p : pieces) total += g.textWidth(p.text);
    const int left = x + 2;
    const int right = x + width - 2;
    const int textY = (y + (y + height) - Font::kLineHeight) / 2 + 1;
    int start = (left + right) / 2 - total / 2;
    const bool scrolls = total > right - left;
    if (scrolls) {
        // Slide the text so both ends are seen, pausing at each (the game's formula).
        const double overflow = total - (right - left);
        const double seconds = g.timeMillis() / 1000.0;
        const double period = std::max(overflow * 0.5, 3.0);
        const double f = std::sin(std::numbers::pi / 2.0 * std::cos(2.0 * std::numbers::pi * seconds / period)) / 2.0 + 0.5;
        start = left - static_cast<int>(f * overflow);
        g.pushScissor(left, y, right, y + height);
    }
    float tx = static_cast<float>(start);
    for (const KeyLabelPiece& p : pieces) {
        g.text(p.text, tx, static_cast<float>(textY), 0xFF000000u | p.rgb, true, p.underlined);
        tx += static_cast<float>(g.textWidth(p.text));
    }
    if (scrolls) g.popScissor();
}

namespace {

constexpr std::uint32_t kYellow = 0xFFFF55u;  // ChatFormatting.YELLOW: the brackets and arrows
constexpr std::uint32_t kWhite24 = 0xFFFFFFu;
constexpr std::uint32_t kConflictBar = 0xFFFFFF00u;
constexpr int kHeaderHeight = 33;
constexpr int kFooterHeight = 33;

// What a row needs from the screen that owns it.
struct RowContext {
    ScreenServices& services;
    std::function<int()> waiting;     // the action waiting for a key, or -1
    std::function<void(int)> select;  // start waiting for a key for this action
};

// A category title: bold and underlined, centred on the screen.
class CategoryEntry : public ScrollList::Entry {
public:
    CategoryEntry(std::string label, int screenWidth) : Entry(kKeyBindsRowHeight), label_(std::move(label)), screenWidth_(screenWidth) {}

    void render(GuiGraphics& g, const Rect& r, int, int, const ScrollList::RowState&) override {
        const int widgetWidth = g.textWidth(label_, true) + 8;  // FocusableTextWidget: 4 px of padding each side
        const int x = screenWidth_ / 2 - widgetWidth / 2;
        g.text(label_, static_cast<float>(x + 4), static_cast<float>(r.y + 1 + 4), kWhite, true, /*underline=*/true, /*bold=*/true);
    }

private:
    std::string label_;
    int screenWidth_;
};

// One action: its name, the key button and the Reset button.
class KeyEntry : public ScrollList::Entry {
public:
    KeyEntry(std::size_t index, std::shared_ptr<RowContext> context)
        : Entry(kKeyBindsRowHeight),
          index_(index),
          ctx_(std::move(context)),
          name_(keyMappingName(index, ctx_->services.language)),
          reset_(ctx_->services.language.get("controls.reset"), 0, 0, kResetButtonWidth, kKeyBindsRowHeight) {}

    void render(GuiGraphics& g, const Rect& r, int mouseX, int mouseY, const ScrollList::RowState&) override {
        KeyBindings& bindings = ctx_->services.options.keyBindings;
        const Language& lang = ctx_->services.language;
        place(r);

        // The name, left of the buttons (it is not clipped to them).
        g.text(name_, static_cast<float>(r.x + kKeyNameOffset), static_cast<float>(r.y + 6), kWhite);

        reset_.active = !bindings.isDefault(index_);
        reset_.render(g, mouseX, mouseY);

        const std::vector<std::size_t> conflicts = bindings.conflicts(index_);
        const bool conflict = !conflicts.empty();
        change_.pieces = keyButtonLabel(keyDisplayName(bindings.key(index_), lang), conflict, ctx_->waiting() == static_cast<int>(index_));
        change_.tooltip.clear();
        if (conflict) {  // "This key is also used for:" and the other actions, comma-separated
            std::string names;
            for (const std::size_t other : conflicts) names += (names.empty() ? "" : ",") + keyMappingName(other, lang);
            change_.tooltip = formatLanguageString(lang.get("controls.keybinds.duplicateKeybinds"), {names});
        }
        change_.render(g, mouseX, mouseY);
        if (conflict) g.fill(change_.x - 6, r.y + 1, change_.x - 3, r.y + 18, kConflictBar);  // the yellow bar
    }

    ScrollList::ClickOutcome mouseClicked(const Rect& r, double px, double py, int button) override {
        if (button != 0) return {};
        place(r);
        if (change_.contains(px, py)) {
            ctx_->select(static_cast<int>(index_));
            return {true, true};
        }
        if (reset_.contains(px, py) && !ctx_->services.options.keyBindings.isDefault(index_)) {
            ctx_->services.options.keyBindings.reset(index_);
            return {true, true};
        }
        return {};
    }

private:
    void place(const Rect& r) {
        reset_.x = r.x + kResetButtonOffset;
        reset_.y = r.y;
        change_.x = r.x + kKeyButtonOffset;
        change_.y = r.y;
    }

    std::size_t index_;
    std::shared_ptr<RowContext> ctx_;
    std::string name_;
    Button reset_;
    KeyButton change_;
};

}  // namespace

std::vector<KeyLabelPiece> keyButtonLabel(const std::string& keyName, bool conflict, bool waiting) {
    std::vector<KeyLabelPiece> pieces;
    if (conflict) {
        pieces = {{"[", kYellow, false}, {keyName, kWhite24, false}, {" ]", kYellow, false}};
    } else {
        pieces = {{keyName, kWhite24, false}};
    }
    if (!waiting) return pieces;
    for (KeyLabelPiece& p : pieces) p.underlined = true;  // the key (and its brackets) are underlined inside "> <"
    pieces.insert(pieces.begin(), {">", kYellow, false});
    pieces.push_back({" <", kYellow, false});
    return pieces;
}

KeyBindsLayout computeKeyBindsLayout(int width, int height, int titleWidth) {
    KeyBindsLayout l;
    l.titleX = (width - titleWidth) / 2;
    l.titleY = (kHeaderHeight - 9) / 2;  // 12
    l.list = {0, kHeaderHeight, width, height - kHeaderHeight - kFooterHeight};
    const int x = (width - 308) / 2;
    const int y = height - kFooterHeight + (kFooterHeight - 20) / 2;  // H - 27
    l.resetAll = {x, y, 150, 20};
    l.done = {x + 158, y, 150, 20};
    return l;
}

KeyBindsScreen::KeyBindsScreen(ScreenNavigator& navigator, ScreenServices& services) : Screen(navigator), services_(services) {}

void KeyBindsScreen::init() {
    const std::string title = text("controls.keybinds.title");
    const KeyBindsLayout l = computeKeyBindsLayout(width_, height_, font().width(title));
    addLabel(title, l.titleX, l.titleY);

    auto& list = addWidget<ScrollList>(l.list.x, l.list.y, l.list.width, l.list.height, kKeyBindsRowHeight, kKeyBindsRowWidth,
                                       ScrollList::ScrollbarPlacement::RightOfRow,
                                       /*shrinkRowsWhenScrollable=*/false, /*selectable=*/false);

    auto context = std::make_shared<RowContext>(
        RowContext{services_, [this] { return waiting_; }, [this](int index) { waiting_ = index; }});
    // Grouped by category, each group sorted by the names in the current language.
    const auto order = sortedKeyMappingOrder([this](const std::string& key) { return text(key); });
    std::optional<KeyCategory> current;
    std::string currentMod;  // (a mod's keys are listed under the mod's own heading)
    for (const std::size_t index : order) {
        const KeyMappingInfo& info = keyMappingAt(index);
        const KeyCategory category = info.category;
        const std::string mod = info.modCategory != nullptr ? info.modCategory : "";
        if (!current || *current != category || currentMod != mod) {
            current = category;
            currentMod = mod;
            list.addEntry<CategoryEntry>(category == KeyCategory::Mod ? text(mod) : text(keyCategoryLabelKey(category)), width_);
        }
        list.addEntry<KeyEntry>(index, context);
    }

    resetAll_ = &addButton(text("controls.resetAll"), l.resetAll, [this] { bindings().resetAll(); });
    addButton(text("gui.done"), l.done, [this] { onClose(); });
}

bool KeyBindsScreen::mouseClicked(double x, double y, int button) {
    if (waiting_ >= 0) {  // the picker: a tap picks its key; a press outside it binds a mouse button (right/middle) or does nothing
        const KeyPickerHit hit = keyPickerAt(x, y, width_, height_);
        if (hit.kind == KeyPickerHit::Kind::Key) {
            bindings().set(static_cast<std::size_t>(waiting_), hit.key);
            waiting_ = -1;
        } else if (hit.kind == KeyPickerHit::Kind::Unbind) {
            bindings().set(static_cast<std::size_t>(waiting_), KeyId::unbound());
            waiting_ = -1;
        } else if (hit.kind == KeyPickerHit::Kind::Cancel) {
            waiting_ = -1;  // (the old binding stands)
        } else if (button >= 1) {  // a right or middle press outside the picker binds that mouse button, as it did before
            bindings().set(static_cast<std::size_t>(waiting_), KeyId::mouse(button));
            waiting_ = -1;
        }
        return true;  // (nothing reaches the buttons under the picker)
    }
    return Screen::mouseClicked(x, y, button);
}

bool KeyBindsScreen::keyPressed(int key, int mods) {
    constexpr int kEscape = 256;
    if (waiting_ >= 0) {
        if (key == kEscape) {
            bindings().set(static_cast<std::size_t>(waiting_), KeyId::unbound());  // unbinds; the screen stays open
        } else if (KeyId::isBindableKey(key)) {
            bindings().set(static_cast<std::size_t>(waiting_), KeyId::keyboard(key));
        } else {
            return true;  // a key GLFW cannot name: keep waiting
        }
        waiting_ = -1;
        return true;
    }
    return Screen::keyPressed(key, mods);
}

void KeyBindsScreen::render(GuiGraphics& graphics, int mouseX, int mouseY, const FrameTime& time) {
    if (resetAll_ != nullptr) resetAll_->active = bindings().anyChanged();  // greyed while everything is at its default
    ui().drawBackdrop(graphics, width_, height_, time.deltaTicks);
    Screen::render(graphics, mouseX, mouseY, time);
    if (waiting_ >= 0) {
        drawKeyPicker(graphics, width_, height_, mouseX, mouseY, services_.language,
                      keyMappingName(static_cast<std::size_t>(waiting_), services_.language));
    }
}

namespace {

// The picker's keys, as GLFW codes (the values key_mappings.cpp names): one row per line, each key with how
// many columns it spans. The mouse row is GLFW button numbers, as KeyId::mouse takes.
struct PickerKey {
    KeyId key;
    int span;
};
const std::vector<std::vector<PickerKey>>& pickerRows() {
    static const std::vector<std::vector<PickerKey>> rows = {
        {{KeyId::keyboard(49), 1}, {KeyId::keyboard(50), 1}, {KeyId::keyboard(51), 1}, {KeyId::keyboard(52), 1}, {KeyId::keyboard(53), 1},
         {KeyId::keyboard(54), 1}, {KeyId::keyboard(55), 1}, {KeyId::keyboard(56), 1}, {KeyId::keyboard(57), 1}, {KeyId::keyboard(48), 1}},
        {{KeyId::keyboard(81), 1}, {KeyId::keyboard(87), 1}, {KeyId::keyboard(69), 1}, {KeyId::keyboard(82), 1}, {KeyId::keyboard(84), 1},
         {KeyId::keyboard(89), 1}, {KeyId::keyboard(85), 1}, {KeyId::keyboard(73), 1}, {KeyId::keyboard(79), 1}, {KeyId::keyboard(80), 1}},
        {{KeyId::keyboard(65), 1}, {KeyId::keyboard(83), 1}, {KeyId::keyboard(68), 1}, {KeyId::keyboard(70), 1}, {KeyId::keyboard(71), 1},
         {KeyId::keyboard(72), 1}, {KeyId::keyboard(74), 1}, {KeyId::keyboard(75), 1}, {KeyId::keyboard(76), 1}},
        {{KeyId::keyboard(90), 1}, {KeyId::keyboard(88), 1}, {KeyId::keyboard(67), 1}, {KeyId::keyboard(86), 1}, {KeyId::keyboard(66), 1},
         {KeyId::keyboard(78), 1}, {KeyId::keyboard(77), 1}, {KeyId::keyboard(44), 1}, {KeyId::keyboard(46), 1}, {KeyId::keyboard(47), 1}},
        {{KeyId::keyboard(290), 1}, {KeyId::keyboard(291), 1}, {KeyId::keyboard(292), 1}, {KeyId::keyboard(293), 1}, {KeyId::keyboard(294), 1},
         {KeyId::keyboard(295), 1}, {KeyId::keyboard(296), 1}, {KeyId::keyboard(297), 1}, {KeyId::keyboard(298), 1}, {KeyId::keyboard(299), 1},
         {KeyId::keyboard(300), 1}, {KeyId::keyboard(301), 1}},
        {{KeyId::keyboard(32), 4}, {KeyId::keyboard(340), 1}, {KeyId::keyboard(341), 1}, {KeyId::keyboard(342), 1},
         {KeyId::keyboard(258), 1}, {KeyId::keyboard(257), 1}, {KeyId::keyboard(259), 1}},
        {{KeyId::keyboard(263), 1}, {KeyId::keyboard(265), 1}, {KeyId::keyboard(264), 1}, {KeyId::keyboard(262), 1}, {KeyId::keyboard(266), 1},
         {KeyId::keyboard(267), 1}, {KeyId::keyboard(268), 1}, {KeyId::keyboard(269), 1}, {KeyId::keyboard(260), 1}, {KeyId::keyboard(261), 1}},
        {{KeyId::mouse(0), 2}, {KeyId::mouse(1), 2}, {KeyId::mouse(2), 2}, {KeyId::mouse(3), 2}, {KeyId::mouse(4), 2}},
    };
    return rows;
}

constexpr int kPickerGap = 3;
constexpr int kPickerPad = 8;
constexpr int kPickerRowH = 20;
constexpr int kPickerTitleH = 26;
constexpr int kPickerBottomH = 22;

struct PickerLayout {
    Rect panel;
    std::vector<Rect> cells;  // parallel to keys
    std::vector<KeyId> keys;
    Rect unbind;
    Rect cancel;
};

PickerLayout buildKeyPicker(int width, int height) {
    PickerLayout layout;
    const int panelW = std::min(width - 16, 470);
    const int rows = static_cast<int>(pickerRows().size());
    const int gridH = rows * kPickerRowH + (rows - 1) * kPickerGap;
    const int panelH = kPickerPad + kPickerTitleH + gridH + kPickerGap + kPickerBottomH + kPickerPad;
    const int x = (width - panelW) / 2;
    const int y = std::max(4, (height - panelH) / 2);
    layout.panel = {x, y, panelW, panelH};
    const int innerW = panelW - 2 * kPickerPad;
    int cy = y + kPickerPad + kPickerTitleH;
    for (const auto& row : pickerRows()) {
        int cols = 0;
        for (const PickerKey& cell : row) cols += cell.span;
        const int unit = (innerW - (cols - 1) * kPickerGap) / cols;
        int cx = x + kPickerPad;
        for (const PickerKey& cell : row) {
            const int w = unit * cell.span + (cell.span - 1) * kPickerGap;
            layout.cells.push_back({cx, cy, w, kPickerRowH});
            layout.keys.push_back(cell.key);
            cx += w + kPickerGap;
        }
        cy += kPickerRowH + kPickerGap;
    }
    const int pairW = 110;
    const int pairX = x + (panelW - (2 * pairW + 8)) / 2;
    layout.unbind = {pairX, cy + kPickerGap, pairW, kPickerBottomH};
    layout.cancel = {pairX + pairW + 8, layout.unbind.y, pairW, kPickerBottomH};
    return layout;
}

bool pickerInside(const Rect& r, double x, double y) {
    return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

void drawPickerButton(GuiGraphics& g, const Rect& r, const std::string& label, bool hovered) {
    g.blitSprite(hovered ? "widget/button_highlighted" : "widget/button", r.x, r.y, r.width, r.height);
    // Wide names ("Left Shift", "Backspace") are wider than their cell and used to spill into the
    // neighbours' labels; clip to the cell with an ellipsis instead (the key itself is still the
    // cell under the finger, and the binds list shows the full name).
    std::string shown = label;
    while (!shown.empty() && g.textWidth(shown + "...") > r.width - 4) {
        std::size_t cut = shown.size() - 1;
        while (cut > 0 && (static_cast<unsigned char>(shown[cut]) & 0xC0) == 0x80) --cut;  // one UTF-8 sequence
        shown.resize(cut);
    }
    if (shown != label) shown += "...";
    g.text(shown, static_cast<float>(r.x + (r.width - g.textWidth(shown)) / 2),
           static_cast<float>(r.y + (r.height - Font::kLineHeight) / 2 + 1), 0xFFFFFFFFu);
}

}  // namespace

KeyPickerHit keyPickerAt(double x, double y, int width, int height) {
    const PickerLayout layout = buildKeyPicker(width, height);
    for (std::size_t i = 0; i < layout.cells.size(); ++i) {
        if (pickerInside(layout.cells[i], x, y)) return {KeyPickerHit::Kind::Key, layout.keys[i]};
    }
    if (pickerInside(layout.unbind, x, y)) return {KeyPickerHit::Kind::Unbind, KeyId::unbound()};
    if (pickerInside(layout.cancel, x, y)) return {KeyPickerHit::Kind::Cancel, KeyId::unbound()};
    return {};
}

void drawKeyPicker(GuiGraphics& graphics, int width, int height, int mouseX, int mouseY, const Language& language, const std::string& actionName) {
    const PickerLayout layout = buildKeyPicker(width, height);
    const Rect& p = layout.panel;
    graphics.fill(0, 0, width, height, 0xB0000000u);  // (dim the screen behind)
    graphics.fill(p.x, p.y, p.x + p.width, p.y + p.height, 0xF0141414u);
    graphics.fill(p.x, p.y, p.x + p.width, p.y + 1, 0xFF808080u);
    graphics.fill(p.x, p.y + p.height - 1, p.x + p.width, p.y + p.height, 0xFF808080u);
    graphics.fill(p.x, p.y, p.x + 1, p.y + p.height, 0xFF808080u);
    graphics.fill(p.x + p.width - 1, p.y, p.x + p.width, p.y + p.height, 0xFF808080u);
    graphics.text(actionName, static_cast<float>(p.x + (p.width - graphics.textWidth(actionName, true)) / 2),
                  static_cast<float>(p.y + kPickerPad), 0xFFFFFFFFu, true, false, true);
    const char* hint = "Tap a key below, or press one (Escape unbinds)";
    graphics.text(hint, static_cast<float>(p.x + (p.width - graphics.textWidth(hint)) / 2),
                  static_cast<float>(p.y + kPickerPad + 11), 0xFFAAAAAAu);
    for (std::size_t i = 0; i < layout.cells.size(); ++i) {
        drawPickerButton(graphics, layout.cells[i], keyDisplayName(layout.keys[i], language),
                         pickerInside(layout.cells[i], mouseX, mouseY));
    }
    drawPickerButton(graphics, layout.unbind, "Unbind", pickerInside(layout.unbind, mouseX, mouseY));
    drawPickerButton(graphics, layout.cancel, "Cancel", pickerInside(layout.cancel, mouseX, mouseY));
}

}  // namespace falcon
