#pragma once

#include <ft2build.h>
#include FT_FREETYPE_H

#include <vector>

namespace fontaine {

class App {
public:
    App() = default;
    ~App();

    bool init();
    bool run(int argc, char* argv[]);
private:
    FT_Library m_freetype_library = nullptr;
    FT_Face m_font_face = nullptr;

    // don't deallocate before calling FT_Done_Face
    std::vector<unsigned char> m_in_memory_font_file;
};

} // namespace fontaine
