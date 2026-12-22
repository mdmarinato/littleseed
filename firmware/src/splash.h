#pragma once
#include <stdint.h>
#include <initializer_list>

namespace seed {

// One pass on the existing LCD sprite. A slow display skips frames.
class Splash {
    uint32_t start_ = 0;
    int previous_ = -1;
    bool done_ = false;
public:
    static constexpr int finished = -1, hold = -2;
    int advance(uint32_t now, bool input) {
        if (done_) return finished;
        if (previous_ < 0) start_ = now;
        const auto elapsed = now - start_;
        if (input || elapsed >= 960) {
            done_ = true;
            return finished;
        }
        const int frame = elapsed >= 480 ? 12 : elapsed / 40;
        if (frame == previous_) return hold;
        return previous_ = frame;
    }

    template<class Canvas>
    static void draw(Canvas& c, int frame) {
        constexpr int x = 46, ground = 112, copyX = 92;
        // Ease the stem into its final position using the same frame budget.
        constexpr uint8_t rise[] = {0, 3, 8, 15, 23, 29, 33, 35, 35, 35, 35, 35, 35};
        const int y = ground - rise[frame];
        c.fillScreen(0);
        c.drawFastHLine(x - 40, ground, 81, 0x3963);
        c.fillCircle(x, ground + 3, 4, 0xe6ad);
        if (y < ground) c.fillRect(x - 1, y, 3, ground - y + 1, 0x8d89);

        // Each leaflet grows along its vein. The outer pair opens last.
        const auto blade = [&](int dx, int dy, int width, int delay) {
            const int growth = frame - delay;
            if (growth <= 0) return;
            const int scale = growth >= 6 ? 36 : growth * (12 - growth);
            const int tx = x + dx * scale / 36, ty = y + dy * scale / 36;
            constexpr int edge[] = {0, 6, 4, 9, 6, 10, 7, 9, 6, 7, 4, 5, 0};
            const int span = (dy < 0 ? -dy : dy) + (dx < 0 ? -dx : dx);
            for (int side : {-1, 1}) {
                int px = x, py = y;
                for (int i = 1; i <= 12; ++i) {
                    const int w = edge[i] * width * side;
                    const int qx = x + (tx - x) * i / 12 - (ty - y) * w / (span * 10);
                    const int qy = y + (ty - y) * i / 12 + (tx - x) * w / (span * 10);
                    c.fillTriangle(x, y, px, py, qx, qy, side < 0 ? 0x2d67 : 0x36a9);
                    px = qx;
                    py = qy;
                }
            }
            c.drawLine(x, y, tx, ty, 0xa78e);
        };
        for (int side : {-1, 1}) {
            blade(side * 21, 9, 5, 6);
            blade(side * 43, -12, 8, 6);
            blade(side * 37, -44, 12, 5);
        }
        blade(0, -64, 10, 4);

        c.setTextColor(0xf7de);
        c.setTextSize(2);
        c.setCursor(copyX, 46);
        c.print("littleseed");
        c.setTextSize(1);
        if (frame >= 7) {
            c.setTextColor(0xa78e);
            c.setCursor(copyX, 69);
            c.print("it's just a little seed.");
        }
        if (frame >= 9) {
            c.drawFastHLine(copyX, 84, 18, 0x3963);
            c.setTextColor(0xa514);
            c.setCursor(copyX, 91);
            c.print("by mdmarinato");
        }
    }
};

} // namespace seed
