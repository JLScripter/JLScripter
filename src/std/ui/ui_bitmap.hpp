#pragma once
#include <string>
#include <vector>

// Internal renderer resource, not a language module or a NativeObject API.
class UIBitmap final
{
public:
    explicit UIBitmap(const std::string &path);
    int width() const { return width_; }
    int height() const { return height_; }
    const std::vector<unsigned char> &rgba() const { return pixels_; }
private:
    int width_ = 0, height_ = 0;
    std::vector<unsigned char> pixels_;
};
