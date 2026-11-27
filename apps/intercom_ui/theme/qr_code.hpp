#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace lvi::ui {

struct QrCode {
    int size = 0;
    int version = 0;
    std::vector<uint8_t> modules;
    bool dark(int x, int y) const {
        if (x < 0 || y < 0 || x >= size || y >= size) return false;
        return modules[size_t(y) * size_t(size) + size_t(x)] != 0;
    }
};

QrCode qr_encode(const std::string& text);
void draw_qr_box(const std::string& text, float box_px);

}  // namespace lvi::ui
