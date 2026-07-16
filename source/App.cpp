#include "App.hpp"

#include <iostream>
#include <fstream>
#include <cstring>
#include <string>
#include <string_view>
#include <filesystem>
#include <vector>
#include <map>
#include <algorithm>
#include <cstdlib>
#include <utility>
#include "mystdint.hpp"

#ifdef _WIN32
#include "mywindows.h"
#endif // _WIN32

#include "UTF8CPP/utf8.h"
#include "png.h"

#include "MaxRects.hpp"

std::filesystem::path retrieve_executable_directory()
{
#ifdef __linux__
    std::error_code ec;
    std::filesystem::path p = std::filesystem::canonical("/proc/self/exe", ec);
    if (ec)
        return std::filesystem::path();

    p.remove_filename();
    return p;
#endif // __linux__

#ifdef _WIN32
    const int buffer_size = MAX_PATH * 2;
    wchar_t path[buffer_size];

    DWORD length = GetModuleFileNameW(nullptr, path, buffer_size);
    if (length == 0) // check for failure
        return std::filesystem::path();
    else if (length == buffer_size) // check for truncation
        return std::filesystem::path();

    // GetModuleFileNameW ensures path is null-terminated
    std::filesystem::path p(path);
    p.remove_filename();

    return p;
#endif // _WIN32
}

const std::filesystem::path& get_exe_dir()
{
    static const std::filesystem::path p = retrieve_executable_directory();
    return p;
}

/* List of available cli arguments:
-f (font file) [obligatory]
-os (output stem) [obligatory]
-c (characters file)
-fs (font size)
-is (image size)
-vf (verify)
-lvm (load vertical metrics)
-ag (as given)
-mi (multiple images)
-sdf (signed distance fields)
*/

struct CliArgs {
    std::string font_file;
    std::string char_file;
    std::string output_stem;
    int font_size = 32;
    int image_size = 256; // enough for standard ASCII
    bool load_vert_metrics = false;
    bool as_given = false;
    bool multiple_images = false;
    bool sdf = false;
    bool verify = false;
};

// every metric is in pixels
struct CharMetrics {
    int glyph_width = 0;
    int glyph_height = 0;
    int left_bearing = 0;
    int top_bearing = 0;
    int advance_x = 0;
    int advance_y = 0;
};

// a helper
struct CharDimensions {
    char32_t code_point;
    int w, h; // width and height, in pixels
};

struct CharPosition {
    int x, y; // in pixels
    int bin;
};

bool compare_rects(CharDimensions lhs, CharDimensions rhs) noexcept
{
    // -DESCLS
    return lhs.h > rhs.h || (lhs.h == rhs.h && lhs.w > rhs.w);
}

// for the text file that stores the characters' metrics
std::filesystem::path create_output_filepath(std::string_view output_stem)
{
    std::string s("output/");
    s.append(output_stem).append(".txt");

    std::filesystem::path p = get_exe_dir();
    p.append(s);
    return p;
}

// for the images/atlases
std::filesystem::path create_output_filepath(std::string_view output_stem, int bin_instance)
{
    std::string s("output/");
    s.append(output_stem).append(1, '-').append(std::to_string(bin_instance)).append(".png");

    std::filesystem::path p = get_exe_dir();
    p.append(s);
    return p;
}

void place_char_info(std::ofstream& info_file, char32_t character, const CharPosition char_position, const CharMetrics& char_metrics)
{
    std::string info = std::to_string(static_cast<uint32>(character));
    info.append(1, ':').append(std::to_string(char_position.bin));
    info.append(1, ':').append(std::to_string(char_position.x));
    info.append(1, ':').append(std::to_string(char_position.y));
    info.append(1, ':').append(std::to_string(char_metrics.glyph_width));
    info.append(1, ':').append(std::to_string(char_metrics.glyph_height));
    info.append(1, ':').append(std::to_string(char_metrics.left_bearing));
    info.append(1, ':').append(std::to_string(char_metrics.top_bearing));
    info.append(1, ':').append(std::to_string(char_metrics.advance_x));
    info.append(1, ':').append(std::to_string(char_metrics.advance_y));
    info.append(1, '\n');

    info_file << info;
}

void place_pixel_data(uint8* atlas, int atlas_stride, const uint8* glyph, int glyph_stride, int glyph_height, int glyph_x, int glyph_y)
{
    atlas += atlas_stride * glyph_y + glyph_x;

    for (int row = 0; row < glyph_height; ++row) {
        std::memcpy(atlas, glyph, glyph_stride);
        atlas += atlas_stride;
        glyph += glyph_stride;
    }
}

bool create_png_image(int image_width, int image_height, const uint8* pixel_data, std::vector<uint8>& output)
{
    png_image png_descriptor;
    std::memset(&png_descriptor, 0, sizeof(png_image));
    png_descriptor.version = PNG_IMAGE_VERSION;
    png_descriptor.width = image_width;
    png_descriptor.height = image_height;
    png_descriptor.format = PNG_FORMAT_GRAY;

    png_alloc_size_t buffer_size;
    if (!png_image_write_get_memory_size(png_descriptor, buffer_size, 0, pixel_data, 0, NULL)) {
        std::cout << "Internal error: png_image_write_get_memory_size failed.\n";
        png_image_free(&png_descriptor);
        return false;
    }

    std::vector<uint8> the_png_image(buffer_size);
    if (!png_image_write_to_memory(&png_descriptor, the_png_image.data(), &buffer_size, 0, pixel_data, 0, NULL)) {
        std::cout << "Internal error: png_image_write_to_memory failed.\n";
        png_image_free(&png_descriptor);
        return false;
    }

    png_image_free(&png_descriptor);
    output = std::move(the_png_image);
    return true;
}

bool create_png_image(std::string_view output_stem, int current_bin_instance, int image_size, const uint8* pixel_data)
{
    png_image png_descriptor;
    std::memset(&png_descriptor, 0, sizeof(png_image));
    png_descriptor.version = PNG_IMAGE_VERSION;
    png_descriptor.width = image_size;
    png_descriptor.height = image_size;
    png_descriptor.format = PNG_FORMAT_GRAY;

    png_alloc_size_t buffer_size;
    if (not png_image_write_get_memory_size(png_descriptor, buffer_size, 0, pixel_data, 0, NULL)) {
        std::cout << "Internal error: png_image_write_get_memory_size failed.\n";
        png_image_free(&png_descriptor);
        return false;
    }

    std::vector<uint8> the_png_image(buffer_size);
    if (not png_image_write_to_memory(&png_descriptor, the_png_image.data(), &buffer_size, 0, pixel_data, 0, NULL)) {
        std::cout << "Internal error: png_image_write_to_memory failed.\n";
        png_image_free(&png_descriptor);
        return false;
    }

    std::ofstream png_image_file(create_output_filepath(output_stem, current_bin_instance), std::ios_base::binary);
    if (!png_image_file) {
        std::cout << "Internal error: Couldn't open a file stream to write the png image to.\n";
        png_image_free(&png_descriptor);
        return false;
    }

    png_image_file.write(reinterpret_cast<char*>(the_png_image.data()), the_png_image.size());
    if (png_image_file.fail() || png_image_file.bad()) {
        std::cout << "Internal error: Writing a png image to a file failed.\n";
        png_image_free(&png_descriptor);
        return false;
    }

    png_image_free(&png_descriptor);
    return true;
}

namespace fontaine {

App::~App()
{
    if (m_font_face)
        FT_Done_Face(m_font_face);

    if (m_freetype_library)
        FT_Done_FreeType(m_freetype_library);
}

bool App::init()
{
    FT_Error error = FT_Init_FreeType(&m_freetype_library);
    if (error) {
        std::cout << "Internal error: FreeType initialization failed.\n";
        return false;
    }

    return true;
}

bool App::run(int argc, char* argv[])
{
    if (argc < 5) {
        std::cout << "Error: Not enough arguments given.\nFor help with using this program, read Manual.html\n";
        std::cout << "Number of arguments: " << argc << '\n';
        return false;
    }

    const std::filesystem::path exe_dir = get_exe_dir();
    if (exe_dir.empty()) {
        std::cout << "Internal error: Couldn't retrieve the program's executable path.\n";
        return false;
    }

    // parse the given command line arguments

    CliArgs cli_args;
    for (int i = 0; i < argc; ++i) {
        const char* arg = argv[i];
        if (arg[0] != '-') continue;

        const int j = i + 1;
        if (std::strcmp(arg, "-f") == 0) {
            if (j < argc) {
                cli_args.font_file = argv[j];
            }
        }
        else if (std::strcmp(arg, "-fs") == 0) {
            if (j < argc) {
                cli_args.font_size = std::atoi(argv[j]);
            }
        }
        else if (std::strcmp(arg, "-is") == 0) {
            if (j < argc) {
                cli_args.image_size = std::atoi(argv[j]);
            }
        }
        else if (std::strcmp(arg, "-c") == 0) {
            if (j < argc) {
                cli_args.char_file = argv[j];
            }
        }
        else if (std::strcmp(arg, "-vf") == 0) {
            cli_args.verify = true;
        }
        else if (std::strcmp(arg, "-os") == 0) {
            if (j < argc) {
                cli_args.output_stem = argv[j];
            }
        }
        else if (std::strcmp(arg, "-lvm") == 0) {
            cli_args.load_vert_metrics = true;
        }
        else if (std::strcmp(arg, "-ag") == 0) {
            cli_args.as_given = true;
        }
        else if (std::strcmp(arg, "-mi") == 0) {
            cli_args.multiple_images = true;
        }
        else if (std::strcmp(arg, "-sdf") == 0) {
            cli_args.sdf = true;
        }
        else {
            std::cout << "Error: Invalid argument given (" << arg << ").\n";
            return false;
        }
    }

    // validate the given command line arguments

    if (cli_args.font_file.empty()) {
        std::cout << "Error: -f wasn't given a value.\n";
        return false;
    }
    if (cli_args.output_stem.empty() && !cli_args.verify) {
        std::cout << "Error: -os wasn't given a value.\n";
        return false;
    }
    if (cli_args.font_size == 0 && !cli_args.verify) {
        std::cout << "Error: -fs was given an invalid value.\n";
        return false;
    }
    if (cli_args.image_size == 0 && !cli_args.verify) {
        std::cout << "Error: -is was given an invalid value.\n";
        return false;
    }
    if (cli_args.verify && cli_args.char_file.empty()) {
        std::cout << "Error: -vf was specified but -c wasn't given a value.\n";
        return false;
    }
    if (cli_args.as_given && cli_args.char_file.empty()) {
        std::cout << "Error: -ag was specified but -c was not provided.\n";
        return false;
    }

    // validation for -lvm is pending, loading the font file is needed

    std::filesystem::path font_file_path = exe_dir;
    font_file_path.append(cli_args.font_file);

    std::ifstream ifs(font_file_path, std::ios_base::binary | std::ios_base::ate);
    if (!ifs) {
        std::cout << "Error: Failed to open the font file.\n";
        return false;
    }

    const std::streamoff font_file_size = ifs.tellg();
    m_in_memory_font_file.resize(font_file_size);

    ifs.seekg(0, std::ios_base::beg);
    ifs.read(reinterpret_cast<char*>(m_in_memory_font_file.data()), font_file_size);
    if (!ifs.good() && !ifs.eof()) {
        std::cout << "Error: Failed to read the font file.\n";
        return false;
    }

    ifs.close();

    FT_Error error = FT_New_Memory_Face(m_freetype_library, m_in_memory_font_file.data(), font_file_size, 0, &m_font_face);
    if (error) {
        std::cout << "Internal error: FT_New_Memory_Face failed.\n";
        return false;
    }

    error = FT_Select_Charmap(m_font_face, FT_ENCODING_UNICODE);
    if (error) {
        std::cout << "Error: The font file doesn't contain a Unicode character map.\n";
        return false;
    }

    error = FT_Set_Pixel_Sizes(m_font_face, 0, cli_args.font_size);
    if (error) {
        std::cout << "Internal error: FT_Set_Pixel_Sizes failed.\n";
        return false;
    }

    // validate -lvm
    if (cli_args.load_vert_metrics && !FT_HAS_VERTICAL(m_font_face)) {
        std::cout << "Error: The font file doesn't contain vertical metrics.\n";
        return false;
    }

    /* at this point, all command line arguments are validated, so let's work,
    * but first, -vf must be handled */
    if (cli_args.verify) {
        const std::filesystem::path char_file_path = exe_dir / cli_args.char_file;

        std::ifstream char_file(char_file_path);
        if (!char_file) {
            std::cout << "Error: Couldn't open the characters file.\n";
            return false;
        }

        const std::filesystem::path missing_characters_file_path = exe_dir / u8"output/missing-chars.txt";

        // use ios_base::binary to make line endings LF and not CRLF
        std::ofstream missing_characters_file(missing_characters_file_path, std::ios_base::binary);
        if (!missing_characters_file) {
            std::cout << "Internal error: The missing characters file couldn't be created.\n";
            return false;
        }

        std::string line;
        int32 line_number = 1; // just for a better error message
        while (std::getline(char_file, line)) {
            if (line.empty())
                continue;

            if (!utf8::is_valid(line)) {
                std::cout << "Error: Invalid UTF-8 found in the characters file at line #" << line_number << ".\n";
                return false;
            }

            std::u32string code_points = utf8::utf8to32(line);
            for (const char32_t code_point : code_points) {
                // check if the character isn't in the font file
                if (FT_Get_Char_Index(m_font_face, code_point) == 0) {
                    std::u32string u32str(1, code_point);
                    std::u8string u8str = utf8::utf32tou8(u32str);

                    missing_characters_file.write(reinterpret_cast<const char*>(u8str.data()), u8str.size());
                    missing_characters_file.put(static_cast<char>(u8'\n'));
                    if (!missing_characters_file.good()) {
                        std::cout << "Internal error: Writing to the missing characters file failed.\n";
                        return false;
                    }
                }
            }

            ++line_number;
        }

        if (!char_file.eof()) {
            std::cout << "Internal error: An error ocurred while reading the characters file.\n";
            return false;
        }

        std::cout << "Finished the verification. Please check output/missing-chars.txt\n";
        return true;
    }

    // extract the desired characters' metrics

    std::map<char32_t, CharMetrics> characters_metrics;
    std::vector<CharDimensions> glyph_dimensions; // a helper
    glyph_dimensions.reserve(256);

    const FT_Int32 load_flag = cli_args.load_vert_metrics ? FT_LOAD_VERTICAL_LAYOUT : FT_LOAD_DEFAULT;
    const FT_Render_Mode render_mode = cli_args.sdf ? FT_RENDER_MODE_SDF : FT_RENDER_MODE_NORMAL;

    // if there isn't a character file, extract the metrics for all characters in the font file
    if (cli_args.char_file.empty()) {
        FT_ULong charcode = 0;
        FT_UInt glyph_index = 0;

        charcode = FT_Get_First_Char(m_font_face, &glyph_index);
        while (glyph_index != 0) {
            error = FT_Load_Glyph(m_font_face, glyph_index, load_flag);
            if (error) {
                std::cout << "Internal error: Couldn't load the glyph with character code " << charcode << ".\n";
                return false;
            }

            error = FT_Render_Glyph(m_font_face->glyph, render_mode);
            if (error) {
                std::cout << "Internal error: Couldn't render the glyph with character code " << charcode << ".\n";
                return false;
            }

            CharMetrics cm;
            //ci.code_point = charcode;
            cm.glyph_width = m_font_face->glyph->bitmap.width;
            cm.glyph_height = m_font_face->glyph->bitmap.rows;
            cm.left_bearing = m_font_face->glyph->bitmap_left;
            cm.top_bearing = m_font_face->glyph->bitmap_top;
            cm.advance_x = m_font_face->glyph->advance.x >> 6;
            cm.advance_y = m_font_face->glyph->advance.y >> 6;

            characters_metrics.emplace(charcode, cm);

            CharDimensions cd;
            cd.code_point = charcode;
            cd.w = cm.glyph_width;
            cd.h = cm.glyph_height;

            glyph_dimensions.push_back(cd);

            charcode = FT_Get_Next_Char(m_font_face, charcode, &glyph_index);
        }
    }
    // extract the metrics of the characters specified in the characters file
    else {
        std::filesystem::path char_file_path = exe_dir;
        char_file_path.append(cli_args.char_file);

        std::ifstream char_file(char_file_path);
        if (!char_file) {
            std::cout << "Error: Couldn't open the characters file.\n";
            return false;
        }

        std::string line;
        int32 line_number = 1; // just for a better error message

        while (std::getline(char_file, line)) {
            if (line.empty())
                continue;

            if (!utf8::is_valid(line)) {
                std::cout << "Error: Invalid UTF-8 found in the characters file at line #" << line_number << ".\n";
                return false;
            }

            int32 char_number = 1; // just for a better error message
            std::u32string code_points = utf8::utf8to32(line);

            for (const char32_t code_point : code_points) {
                if (characters_metrics.contains(code_point))
                    continue;

                FT_UInt glyph_index = FT_Get_Char_Index(m_font_face, code_point);
                if (glyph_index == 0u) {
                    std::cout << "Error: The font file does not contain the character #" << char_number << " in the line #" << line_number << ".\n";
                    return false;
                }

                error = FT_Load_Glyph(m_font_face, glyph_index, load_flag);
                if (error) {
                    std::cout << "Internal error: Failed to load the character #" << char_number << " in the line #" << line_number << ".\n";
                    return false;
                }

                error = FT_Render_Glyph(m_font_face->glyph, render_mode);
                if (error) {
                    std::cout << "Internal error: Failed to render the character #" << char_number << " in the line #" << line_number << ".\n";
                    return false;
                }

                ++char_number;

                CharMetrics cm;
                //ci.code_point = code_point;
                cm.glyph_width = m_font_face->glyph->bitmap.width;
                cm.glyph_height = m_font_face->glyph->bitmap.rows;
                cm.left_bearing = m_font_face->glyph->bitmap_left;
                cm.top_bearing = m_font_face->glyph->bitmap_top;
                cm.advance_x = m_font_face->glyph->advance.x >> 6;
                cm.advance_y = m_font_face->glyph->advance.y >> 6;

                characters_metrics.emplace(code_point, cm);

                CharDimensions cd;
                cd.code_point = code_point;
                cd.w = cm.glyph_width;
                cd.h = cm.glyph_height;

                glyph_dimensions.push_back(cd);
            }

            ++line_number;
        }

        if (!char_file.eof()) {
            std::cout << "Internal error: An error ocurred while reading the characters file.\n";
            return false;
        }
    }

    // find the optimal places for the glyphs to be put within the image

    if (!cli_args.as_given)
        std::sort(glyph_dimensions.begin(), glyph_dimensions.end(), compare_rects);

    rbp::MaxRectsBin bin(cli_args.image_size, cli_args.image_size);
    int current_bin_instance = 0;

    std::vector<CharPosition> char_positions;
    char_positions.reserve(glyph_dimensions.size());

    for (const auto elem : glyph_dimensions) {
        std::pair<int, int> pos = bin.insert(elem.w, elem.h);

        if (pos.first == -1) {
            bin.reset();
            ++current_bin_instance;

            pos = bin.insert(elem.w, elem.h);
            if (pos.first == -1) {
                std::cout << "Error: The character with code point " << static_cast<uint32>(elem.code_point) << "could not be inserted in an empty bin\n";
                return false;
            }
        }

        CharPosition char_pos;
        char_pos.x = pos.first;
        char_pos.y = pos.second;
        char_pos.bin = current_bin_instance;

        char_positions.push_back(char_pos);
    }

    // pack the glyphs' textures and information

    // use ios_base::binary to make line endings LF and not CRLF
    std::ofstream info_file(create_output_filepath(cli_args.output_stem), std::ios_base::binary);
    if (!info_file) {
        std::cout << "Internal error: Couldn't create the file to store character metrics.\n";
        return false;
    }

    info_file << "atlas-dimensions:" << std::to_string(cli_args.image_size) << '\n';
    info_file << "linespace:" << std::to_string(m_font_face->size->metrics.height >> 6) << '\n';

    // add the information and generate the image of the .notdef glyph before the other glyphs
    error = FT_Load_Glyph(m_font_face, 0u, load_flag);
    if (error) {
        std::cout << "Internal error: Failed to load the .notdef glyph.\n";
        return false;
    }

    error = FT_Render_Glyph(m_font_face->glyph, render_mode);
    if (error) {
        std::cout << "Internal error: Failed to render the .notdef glyph.\n";
        return false;
    }

    // glyph width and height not specified because the .notdef image already has that information
    std::string notdef_info = std::to_string(m_font_face->glyph->bitmap_left);
    notdef_info.append(1, ':').append(std::to_string(m_font_face->glyph->bitmap_top));
    notdef_info.append(1, ':').append(std::to_string(m_font_face->glyph->advance.x >> 6));
    notdef_info.append(1, ':').append(std::to_string(m_font_face->glyph->advance.y >> 6));
    info_file << "notdef:" << notdef_info << '\n';

    std::vector<uint8> notdef_image;
    if (!create_png_image(m_font_face->glyph->bitmap.width, m_font_face->glyph->bitmap.rows, m_font_face->glyph->bitmap.buffer, notdef_image)) {
        return false;
    }

    std::filesystem::path notdef_path = exe_dir;
    notdef_path.append("output/" + cli_args.output_stem + "-notdef.png");

    std::ofstream notdef_image_file(notdef_path, std::ios_base::binary);
    if (!notdef_image_file) {
        std::cout << "Error: Couldn't open a file to write the image for the .notdef glyph.\n";
        return false;
    }

    notdef_image_file.write(reinterpret_cast<char*>(notdef_image.data()), notdef_image.size());
    if (!notdef_image_file.good()) {
        std::cout << "Internal error: Writing a png image file for the .notdef glyph failed.\n";
        return false;
    }
    notdef_image_file.close();

    // generate the atlases

    // the images are grayscale, 1 byte per pixel
    std::vector<uint8> atlas(cli_args.image_size * cli_args.image_size);

    const int32 processed_rectangles = static_cast<int32>(glyph_dimensions.size());
    current_bin_instance = 0;
    for (int32 i = 0; i < processed_rectangles; ++i) {
        /* char_positions and glyph_dimensions have the same number of elements
        * and in the same order */
        const auto cp = char_positions[i];
        const auto gd = glyph_dimensions[i];

        // the bin numeration is in ascending order
        if (cp.bin != current_bin_instance) {
            if (!cli_args.multiple_images)
                break;

            if (!create_png_image(cli_args.output_stem, current_bin_instance, cli_args.image_size, atlas.data())) {
                return false;
            }

            // clear the image/atlas to solid black
            std::memset(atlas.data(), 0, atlas.size());
            ++current_bin_instance;
        }

        error = FT_Load_Char(m_font_face, gd.code_point, load_flag);
        if (error) {
            std::cout << "Internal error: Failed to load the character with code point " << static_cast<uint32>(gd.code_point) << ".\n";
            return false;
        }

        error = FT_Render_Glyph(m_font_face->glyph, render_mode);
        if (error) {
            std::cout << "Internal error: Failed to render the glyph with code point " << static_cast<uint32>(gd.code_point) << ".\n";
            return false;
        }

        place_pixel_data(atlas.data(), cli_args.image_size, m_font_face->glyph->bitmap.buffer, gd.w, gd.h, cp.x, cp.y);
        place_char_info(info_file, gd.code_point, cp, characters_metrics[gd.code_point]);
    }

    // create the image/atlas for the last bin
    if (!create_png_image(cli_args.output_stem, current_bin_instance, cli_args.image_size, atlas.data())) {
        return false;
    }

    std::cout << "Finished generating files.\n";
    return true;
}

} // namespace fontaine
