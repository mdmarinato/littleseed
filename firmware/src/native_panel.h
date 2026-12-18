#pragma once

#include <M5GFX.h>
#include <lgfx/v1/panel/Panel_ST7789.hpp>

namespace seed {

class NativePanel : public lgfx::LGFX_Device {
public:
    bool begin() {
        auto busConfig = bus_.config();
        busConfig.spi_host = SPI2_HOST;
        busConfig.dma_channel = 0;
        busConfig.pin_sclk = 36;
        busConfig.pin_mosi = 35;
        busConfig.pin_miso = -1;
        busConfig.pin_dc = 34;
        bus_.config(busConfig);
        panel_.bus(&bus_);

        auto panelConfig = panel_.config();
        panelConfig.pin_cs = 37;
        panelConfig.pin_rst = 33;
        panelConfig.panel_width = 135;
        panelConfig.panel_height = 240;
        panelConfig.offset_x = 52;
        panelConfig.offset_y = 40;
        panelConfig.invert = true;
        panelConfig.rgb_order = true;  // The virtual ST7789 takes RGB pixel data.
        panelConfig.readable = false;
        panel_.config(panelConfig);
        setPanel(&panel_);
        if (!init()) return false;
        setRotation(1);
        return true;
    }

private:
    lgfx::Bus_SPI bus_;
    lgfx::Panel_ST7789 panel_;
};

} // namespace seed
