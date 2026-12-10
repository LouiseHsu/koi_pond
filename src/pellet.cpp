#include "pellet.hpp"

void Pellet::draw(LGFX_Sprite &canvas) {
    int posX = (int)position.x, posY = (int)position.y;
    static constexpr int8_t ring[8][2] = {
        { 0, -1}, { 1, -1},   // top
        { 0,  2}, { 1,  2},   // bottom
        {-1,  0}, {-1,  1},   // left
        { 2,  0}, { 2,  1},   // right
    };
    for (auto [dx, dy] : ring) {
        uint16_t under = canvas.readPixel(posX + dx, posY + dy);
        canvas.drawPixel(posX + dx, posY + dy, lerp565(under, TFT_WHITE, 0.5f));
    }
    canvas.fillRect(posX, posY, 2, 2, lgfx::color565(185, 130, 70));
}