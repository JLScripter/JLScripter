#include "std/ui/ui_bitmap.hpp"
#include "diagnostics/runtime_error.hpp"
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv)
{
    if (argc != 4) return 2;
    try
    {
        for (int i = 1; i < argc; ++i)
        {
            UIBitmap bitmap(argv[i]);
            if (bitmap.width() <= 0 || bitmap.height() <= 0 ||
                bitmap.rgba().size() != static_cast<std::size_t>(bitmap.width()) * bitmap.height() * 4)
                throw std::runtime_error("Invalid real RGBA bitmap");
            if (i > 1 && (bitmap.width() != 3 || bitmap.height() != 2))
                throw std::runtime_error("JPEG/BMP fixture dimensions were not decoded");
        }
        try { UIBitmap invalid("nonexistent-ui-bitmap.png"); return 3; }
        catch (const JLRuntimeError &failure)
        { if (failure.code != JLErrorCode::UI_RENDERER) throw; }
        std::cout << "UI_BITMAP_PNG_JPEG_BMP_OK\n";
        return 0;
    }
    catch (const std::exception &failure) { std::cerr << failure.what() << '\n'; return 1; }
}
