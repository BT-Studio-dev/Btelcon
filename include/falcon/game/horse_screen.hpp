#pragma once

// The window of a horse, a donkey, a mule or a llama (HorseInventoryMenu and AbstractMountInventoryScreen): its saddle and armour, what its chests
// hold, and the player's own slots under them.

#include "falcon/game/container_screen.hpp"
#include "falcon/world/inventory.hpp"
#include "falcon/world/menu.hpp"

#include <functional>
#include <string>

namespace falcon {

class HorseMenu final : public ContainerMenu {
public:
    // `saddle` and `armor`: whether the animal has those slots; `columns`: the width of its chest, 0 with none (three rows of it). `carpet`: the
    // armour slot is a llama's, which takes a carpet. The slots are numbered as the game numbers them whichever of the two the animal has: 0 the
    // saddle, 1 the body armour, then the chest and the player's own.
    HorseMenu(MenuPlayer player, bool saddle, bool armor, int columns, bool carpet = false);

    // AbstractMountInventoryScreen's picture of the animal, drawn into the box by whoever opened the window (mouse in GUI units).
    std::function<void(GuiGraphics&, int x0, int y0, int x1, int y1, float mouseX, float mouseY)> drawMount;
    // A server's window: what it says a slot holds. The number of that slot in the Inventory when it is one of the player's, else -1.
    int setFromServer(int menuSlot, ItemStack stack);

    ItemStack quickMoveStack(int index) override;

    [[nodiscard]] SimpleContainer& gear() { return gear_; }    // 0 the saddle, 1 the body armour
    [[nodiscard]] SimpleContainer& chest() { return chest_; }  // row by row
    [[nodiscard]] bool hasSaddleSlot() const { return saddle_; }
    [[nodiscard]] bool hasArmorSlot() const { return armor_; }
    [[nodiscard]] int columns() const { return columns_; }

private:
    SimpleContainer gear_{2};
    SimpleContainer chest_;
    bool saddle_;
    bool armor_;
    int columns_;
};

class HorseScreen final : public ContainerScreen {
public:
    HorseScreen(ScreenNavigator& navigator, ScreenServices& services, HorseMenu& menu, std::string title);

protected:
    ContainerMenu& menu() override { return menu_; }
    std::vector<SlotView> slotViews() override;
    void drawBackground(GuiGraphics& graphics, int mouseX, int mouseY) override;
    void drawLabels(GuiGraphics& graphics, int mouseX, int mouseY) override;

private:
    HorseMenu& menu_;
    std::string title_;
};

}  // namespace falcon
