#include "paint.hpp"

#include "../util.hpp"
#include "art.hpp"
#include "xp.hpp"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <tuple>

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <unordered_map>

namespace launcher::ui {

namespace sk {

bool load(const std::filesystem::path& skia, const std::filesystem::path& harfbuzz) {
    static bool loaded = false;
    if (loaded) return true;
    const HMODULE s = LoadLibraryW(skia.c_str());
    const HMODULE h = LoadLibraryW(harfbuzz.c_str());
    if (s == nullptr || h == nullptr) {
        logLine("the drawing libraries could not be loaded");
        return false;
    }
    bool all = true;
    if (legacy) xp::setUpThreadStorage(s);
#define FALCON_LOAD(module, name)                                                             \
    name = reinterpret_cast<decltype(name)>(reinterpret_cast<void*>(GetProcAddress(module, #name))); \
    if (name == nullptr && !(legacy && module == s)) { /* (the old Skia has no fonts to offer: those are not used) */ \
        logLine("missing from the drawing libraries: " #name);                                 \
        all = false;                                                                          \
    }
#define FALCON_SK(result, name, args) FALCON_LOAD(s, name)
#define FALCON_HB(result, name, args) FALCON_LOAD(h, name)
    FALCON_SKIA(FALCON_SK)
    if (legacy) {
        FALCON_SKIA_LEGACY(FALCON_SK)
    }
    FALCON_HARFBUZZ(FALCON_HB)
#undef FALCON_SK
#undef FALCON_HB
#undef FALCON_LOAD
    loaded = all;
    return all;
}

}  // namespace sk

namespace {

using FaceMap = std::map<std::tuple<int, int, int>, Face>;
using ShapeMap = std::unordered_map<std::string, Glyphs>;

sk::HbBlob* tableOf(sk::HbFace*, std::uint32_t tag, void* typeface) {
    sk::Data* data = sk::sk_typeface_copy_table_data(static_cast<sk::Typeface*>(typeface), tag);
    if (data == nullptr) return nullptr;
    // (the blob keeps the Skia data alive for as long as HarfBuzz reads it: these live as long as the program)
    return sk::hb_blob_create(static_cast<const char*>(sk::sk_data_get_data(data)), static_cast<unsigned>(sk::sk_data_get_size(data)), 1 /* read only */, nullptr, nullptr);
}

constexpr float kShapeScale = 65536.0f;  // HarfBuzz positions are whole numbers: this many to a pixel

// XP: the font's bytes handed to HarfBuzz, which measures it and gives each letter's outline.
sk::HbFont* legacyShaper(const TextStyle& style) {
    const unsigned char* bytes = kInterRegular;
    std::size_t size = kInterRegularSize;
    if (style.heading) bytes = kMontserratExtraBold, size = kMontserratExtraBoldSize;
    else if (style.weight >= 700) bytes = kInterBold, size = kInterBoldSize;
    else if (style.weight >= 500) bytes = kInterSemiBold, size = kInterSemiBoldSize;
    if (style.mono) {
        static const std::string console = [] {
            std::ifstream in("C:\\Windows\\Fonts\\consola.ttf", std::ios::binary);
            if (!in) in.open("C:\\Windows\\Fonts\\lucon.ttf", std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }();
        if (!console.empty()) bytes = reinterpret_cast<const unsigned char*>(console.data()), size = console.size();
    }
    sk::HbBlob* blob = sk::hb_blob_create(reinterpret_cast<const char*>(bytes), static_cast<unsigned>(size), 1 /* read only */, nullptr, nullptr);
    return sk::hb_font_create(sk::hb_face_create(blob, 0));
}

// The outline of one letter at its font's size, y downwards.
sk::Path* letter(sk::HbFont* font, std::uint16_t glyph) {
    static std::map<std::pair<sk::HbFont*, std::uint16_t>, sk::Path*> made;
    sk::Path*& path = made[{font, glyph}];
    if (path != nullptr) return path;
    static sk::HbDrawFuncs* funcs = [] {
        sk::HbDrawFuncs* f = sk::hb_draw_funcs_create();
        sk::hb_draw_funcs_set_move_to_func(f, [](sk::HbDrawFuncs*, void* p, void*, float x, float y, void*) { sk::sk_path_move_to(static_cast<sk::Path*>(p), x / kShapeScale, -y / kShapeScale); }, nullptr, nullptr);
        sk::hb_draw_funcs_set_line_to_func(f, [](sk::HbDrawFuncs*, void* p, void*, float x, float y, void*) { sk::sk_path_line_to(static_cast<sk::Path*>(p), x / kShapeScale, -y / kShapeScale); }, nullptr, nullptr);
        sk::hb_draw_funcs_set_quadratic_to_func(f, [](sk::HbDrawFuncs*, void* p, void*, float cx, float cy, float x, float y, void*) {
            sk::sk_path_quad_to(static_cast<sk::Path*>(p), cx / kShapeScale, -cy / kShapeScale, x / kShapeScale, -y / kShapeScale);
        }, nullptr, nullptr);
        sk::hb_draw_funcs_set_cubic_to_func(f, [](sk::HbDrawFuncs*, void* p, void*, float ax, float ay, float bx, float by, float x, float y, void*) {
            sk::sk_path_cubic_to(static_cast<sk::Path*>(p), ax / kShapeScale, -ay / kShapeScale, bx / kShapeScale, -by / kShapeScale, x / kShapeScale, -y / kShapeScale);
        }, nullptr, nullptr);
        sk::hb_draw_funcs_set_close_path_func(f, [](sk::HbDrawFuncs*, void* p, void*, void*) { sk::sk_path_close(static_cast<sk::Path*>(p)); }, nullptr, nullptr);
        return f;
    }();
    path = sk::sk_path_new();
    sk::hb_font_draw_glyph(font, glyph, funcs, path);
    return path;
}

}  // namespace

const Face& Fonts::face(const TextStyle& style) {
    if (faces_ == nullptr) {
        if (!sk::legacy) manager_ = sk::sk_fontmgr_create_default();
        faces_ = new FaceMap();
        shaped_ = new ShapeMap();
    }
    auto& faces = *static_cast<FaceMap*>(faces_);
    const auto key = std::make_tuple(static_cast<int>(style.size * 100), style.weight, static_cast<int>(style.mono) + 2 * static_cast<int>(style.arial) + 4 * static_cast<int>(style.heading));
    if (const auto found = faces.find(key); found != faces.end()) return found->second;
    Face face;
    if (sk::legacy) {
        face.shaper = legacyShaper(style);
        sk::hb_ot_font_set_funcs(face.shaper);
        const int size = static_cast<int>(style.size * kShapeScale);
        sk::hb_font_set_scale(face.shaper, size, size);
        sk::HbExtents extents{};
        sk::hb_font_get_h_extents(face.shaper, &extents);
        face.ascent = std::round(static_cast<float>(extents.ascender) / kShapeScale);
        face.descent = std::round(static_cast<float>(-extents.descender) / kShapeScale);
        return faces.emplace(key, face).first->second;
    }
    sk::FontStyle* fontStyle = sk::sk_fontstyle_new(style.weight, 5, 0);
    if (style.arial) face.typeface = sk::sk_fontmgr_match_family_style(manager_, "Arial", fontStyle);
    if (style.mono) {
        face.typeface = sk::sk_fontmgr_match_family_style(manager_, "Cascadia Mono", fontStyle);
        if (face.typeface == nullptr) face.typeface = sk::sk_fontmgr_match_family_style(manager_, "Consolas", fontStyle);
    }
    sk::sk_fontstyle_delete(fontStyle);
    if (face.typeface == nullptr) {  // the fonts the program carries (the data lives as long as the faces: as long as the program)
        const unsigned char* bytes = kInterRegular;
        std::size_t size = kInterRegularSize;
        if (style.heading) bytes = kMontserratExtraBold, size = kMontserratExtraBoldSize;
        else if (style.weight >= 700) bytes = kInterBold, size = kInterBoldSize;
        else if (style.weight >= 500) bytes = kInterSemiBold, size = kInterSemiBoldSize;
        face.typeface = sk::sk_fontmgr_create_from_data(manager_, sk::sk_data_new_with_copy(bytes, size), 0);
    }
    face.font = sk::sk_font_new_with_values(face.typeface, style.size, 1.0f, 0.0f);
    sk::sk_font_set_subpixel(face.font, subpixelPositions);
    sk::sk_font_set_edging(face.font, 2 /* subpixel antialiasing: ClearType */);
    sk::sk_font_set_hinting(face.font, 2);
    sk::sk_font_set_embedded_bitmaps(face.font, false);
    sk::FontMetrics metrics{};
    sk::sk_font_get_metrics(face.font, &metrics);
    face.ascent = std::round(-metrics.ascent);
    face.descent = std::round(metrics.descent);
    sk::HbFace* hbFace = sk::hb_face_create_for_tables(tableOf, face.typeface, nullptr);
    sk::hb_face_set_upem(hbFace, static_cast<unsigned>(sk::sk_typeface_get_units_per_em(face.typeface)));
    face.shaper = sk::hb_font_create(hbFace);
    sk::hb_ot_font_set_funcs(face.shaper);
    const int scale = static_cast<int>(style.size * kShapeScale);
    sk::hb_font_set_scale(face.shaper, scale, scale);
    return faces.emplace(key, face).first->second;
}

const Glyphs& Fonts::shape(const TextStyle& style, std::string_view text) {
    const Face& f = face(style);
    auto& shaped = *static_cast<ShapeMap*>(shaped_);
    std::string key = std::to_string(static_cast<int>(style.size * 100)) + ',' + std::to_string(style.weight) + (style.mono ? 'm' : style.arial ? 'a' : style.heading ? 'h' : 'p') + std::to_string(static_cast<int>(style.spacing * 1000)) + ':';
    key += text;
    if (const auto found = shaped.find(key); found != shaped.end()) return found->second;
    if (shaped.size() > 6000) shaped.clear();
    Glyphs out;
    float pen = 0;
    // The browser shapes a sentence put together from several pieces (JSX's "a {b} c") piece by piece, and rounds each piece's width
    // up to a 64th of a pixel; kPiece marks where one ends.
    for (std::size_t from = 0; from <= text.size();) {
    const std::size_t to = std::min(text.find(kPiece, from), text.size());
    const std::string_view piece = text.substr(from, to - from);
    if (from > 0) pen = std::ceil(pen * 64.0f) / 64.0f;
    from = to + 1;
    sk::HbBuffer* buffer = sk::hb_buffer_create();
    sk::hb_buffer_add_utf8(buffer, piece.data(), static_cast<int>(piece.size()), 0, static_cast<int>(piece.size()));
    sk::hb_buffer_guess_segment_properties(buffer);
    // (Letter spacing switches ligatures off in a browser; none of the UI's text has any that would form.)
    sk::hb_shape(f.shaper, buffer, nullptr, 0);
    unsigned count = 0;
    const sk::GlyphInfo* infos = sk::hb_buffer_get_glyph_infos(buffer, &count);
    const sk::GlyphPosition* positions = sk::hb_buffer_get_glyph_positions(buffer, &count);
    for (unsigned i = 0; i < count; ++i) {
        out.ids.push_back(static_cast<std::uint16_t>(infos[i].codepoint));
        out.x.push_back(pen + static_cast<float>(positions[i].xOffset) / kShapeScale);
        out.y.push_back(-static_cast<float>(positions[i].yOffset) / kShapeScale);
        pen += static_cast<float>(positions[i].xAdvance) / kShapeScale + style.spacing;
    }
    sk::hb_buffer_destroy(buffer);
    }
    out.width = pen;
    return shaped.emplace(std::move(key), std::move(out)).first->second;
}

sk::SurfaceProps* textProps(bool grey) {
    sk::SurfaceProps* props = sk::sk_surfaceprops_new(0, grey ? 0 /* stripes unknown */ : 1 /* RGB stripes: ClearType */);
    // The text contrast and gamma Chromium gives Skia here. Skia's C interface has no setter: they are the two floats that follow the
    // flags and the pixel geometry in SkSurfaceProps (the library's version is pinned by hash, so its layout is too).
    auto* tuning = reinterpret_cast<float*>(props);
    tuning[2] = 0.5f;
    tuning[3] = 2.2f;
    return props;
}

Painter::Painter(sk::Canvas* target, Fonts& fontSet) : canvas(target), fonts(fontSet), paint_(sk::sk_paint_new()), rrect_(sk::sk_rrect_new()), inner_(sk::sk_rrect_new()) {
    sk::sk_paint_set_antialias(paint_, true);
}

Painter::~Painter() {
    sk::sk_paint_delete(paint_);
    sk::sk_rrect_delete(rrect_);
    sk::sk_rrect_delete(inner_);
}

namespace {
sk::Rect toRect(const Box& b) { return {b.x, b.y, b.x + b.w, b.y + b.h}; }
}  // namespace

namespace {
// Skia's quick 8-bit blitters round translucent colours a level away from what the graphics card does, and lose a bit of the green in
// ClearType text. A blend shader has no quick blitter, and the
// Luminosity mode has no 8-bit pipeline either, so Skia does the whole draw in floats.
class Precise {
public:
    Precise(sk::Paint* paint, Color color, bool text = false) : paint_(paint) {
        if (sk::legacy || (!text && (color >> 24) == 255)) {  // (opaque colours come out the same from the quick 8-bit pipeline)
            sk::sk_paint_set_color(paint_, color);
            return;
        }
        one_ = flat(color);
        none_ = flat(0);
        both_ = sk::sk_shader_new_blend(text ? 1 /* Src */ : 28 /* Luminosity: over nothing it is the colour itself */, text ? one_ : none_, one_);
        sk::sk_paint_set_color(paint_, text ? color | 0xff000000u : 0xff000000);  // (text: its gamma follows the paint's colour)
        sk::sk_paint_set_shader(paint_, both_);
    }
    ~Precise() {
        if (both_ == nullptr) return;
        sk::sk_paint_set_shader(paint_, nullptr);
        sk::sk_shader_unref(both_);
        sk::sk_shader_unref(none_);
        sk::sk_shader_unref(one_);
    }
    Precise(const Precise&) = delete;
    Precise& operator=(const Precise&) = delete;

private:
    static void* flat(Color color) {
        const float parts[4] = {static_cast<float>((color >> 16) & 255) / 255.0f, static_cast<float>((color >> 8) & 255) / 255.0f, static_cast<float>(color & 255) / 255.0f, static_cast<float>(color >> 24) / 255.0f};
        return sk::sk_shader_new_color4f(parts, nullptr);
    }
    sk::Paint* paint_;
    void* one_ = nullptr;
    void* none_ = nullptr;
    void* both_ = nullptr;
};
}  // namespace

void Painter::rect(const Box& box, Color color, float) {
    if ((color >> 24) == 0 || box.w <= 0 || box.h <= 0) return;
    const Precise precise(paint_, color);
    const sk::Rect r = toRect(box);
    sk::sk_canvas_draw_rect(canvas, &r, paint_);
}

void Painter::border(const Box& box, Color color, float width, float, bool dashed) {
    if ((color >> 24) == 0 || width <= 0) return;
    if (!dashed) {
        rect({box.x, box.y, box.w, width}, color);
        rect({box.x, box.y + box.h - width, box.w, width}, color);
        rect({box.x, box.y + width, width, box.h - 2 * width}, color);
        rect({box.x + box.w - width, box.y + width, width, box.h - 2 * width}, color);
        return;
    }
    for (float x = 0; x < box.w; x += 5 * width) {
        rect({box.x + x, box.y, std::min(3 * width, box.w - x), width}, color);
        rect({box.x + x, box.y + box.h - width, std::min(3 * width, box.w - x), width}, color);
    }
    for (float y = 0; y < box.h; y += 5 * width) {
        rect({box.x, box.y + y, width, std::min(3 * width, box.h - y)}, color);
        rect({box.x + box.w - width, box.y + y, width, std::min(3 * width, box.h - y)}, color);
    }
}

// A CSS box-shadow: how much of a Gaussian around each pixel lies in the box moved down by `offsetY`. Worked out here in floats, as the
// graphics card does (Skia's own blur goes through an 8-bit mask, a level out here and there).
void Painter::shadow(const Box& box, float radius, float offsetY, float blur, Color color) {
    if (pixels_ == nullptr) {
        sk::MaskFilter* filter = sk::sk_maskfilter_new_blur(0, blur * 0.288675f + 0.5f);  // (Skia's sigma for a CSS blur radius)
        save();
        const sk::Rect r = toRect(box);
        sk::sk_rrect_set_rect_xy(rrect_, &r, radius, radius);
        sk::sk_canvas_clip_rrect_with_operation(canvas, rrect_, 0 /* everywhere but the box */, true);
        sk::sk_paint_set_maskfilter(paint_, filter);
        rect({box.x, box.y + offsetY, box.w, box.h}, color, radius);
        sk::sk_paint_set_maskfilter(paint_, nullptr);
        restore();
        sk::sk_maskfilter_unref(filter);
        return;
    }
    const float sigma = blur / 2;
    const float top = box.y + offsetY, reach = 3 * sigma;
    static std::unordered_map<std::string, std::vector<float>> made;  // one mask for each size of card
    char key[96];
    std::snprintf(key, sizeof key, "%g|%g|%g|%g|%g|%g|%d|%d", static_cast<double>(box.x), static_cast<double>(box.y), static_cast<double>(box.w), static_cast<double>(box.h), static_cast<double>(offsetY),
                  static_cast<double>(blur), width_, height_);
    const int left = std::max(0, static_cast<int>(box.x - reach)), right = std::min(width_, static_cast<int>(std::ceil(box.x + box.w + reach)));
    const int first = std::max(0, static_cast<int>(top - reach)), last = std::min(height_, static_cast<int>(std::ceil(top + box.h + reach)));
    if (right <= left || last <= first) return;
    const int w = right - left;
    std::vector<float>& mask = made[key];
    if (mask.empty()) {
        mask.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(last - first), 0.0f);
        const float scale = 1 / (sigma * 1.41421356f);
        std::vector<float> table(4097);  // erf from -4 to 4
        for (int i = 0; i <= 4096; ++i) table[static_cast<std::size_t>(i)] = std::erf(static_cast<float>(i - 2048) / 512.0f);
        const auto cumulative = [&](float d) {
            const float at = std::clamp(d * scale * 512.0f + 2048.0f, 0.0f, 4095.0f);
            const int i = static_cast<int>(at);
            return 0.5f * (table[static_cast<std::size_t>(i)] + (table[static_cast<std::size_t>(i) + 1] - table[static_cast<std::size_t>(i)]) * (at - static_cast<float>(i)));
        };
        for (int row = first; row < last; ++row) {
            const float py = static_cast<float>(row) + 0.5f;
            float* out = mask.data() + static_cast<std::size_t>(row - first) * static_cast<std::size_t>(w);
            // The columns the box itself covers on this row need nothing.
            const bool covered = py > box.y + radius && py < box.y + box.h - radius;
            const bool between = py > box.y && py < box.y + box.h;
            const int hiddenFrom = between ? std::max(0, static_cast<int>(std::ceil(box.x + (covered ? 0 : radius))) - left) : w;
            const int hiddenTo = between ? std::max(hiddenFrom, static_cast<int>(std::floor(box.x + box.w - (covered ? 0 : radius))) - left) : w;
            // Strips of the moved box, one pixel tall (half that in the round corners).
            for (float y = top; y < top + box.h;) {
                const float into = std::min(y - top, top + box.h - y);
                const float step = std::min(into < radius + 0.5f ? 0.5f : 1.0f, top + box.h - y);
                const float mid = y + step / 2;
                y += step;
                const float weight = cumulative(mid + step / 2 - py) - cumulative(mid - step / 2 - py);
                if (weight < 0.0002f) continue;
                const float depth = radius - std::min(mid - top, top + box.h - mid);
                const float inset = depth > 0 ? radius - std::sqrt(std::max(0.0f, radius * radius - depth * depth)) : 0.0f;
                for (int column = 0; column < w; ++column) {
                    if (column == hiddenFrom) column = hiddenTo;
                    if (column >= w) break;
                    const float px = static_cast<float>(left + column) + 0.5f;
                    out[column] += weight * (cumulative(box.x + box.w - inset - px) - cumulative(box.x + inset - px));
                }
            }
        }
    }
    const float alpha = static_cast<float>(color >> 24) / 255.0f;
    for (int row = std::max(first, static_cast<int>(clip_.y)); row < std::min(last, static_cast<int>(clip_.y + clip_.h)); ++row) {
        const float py = static_cast<float>(row) + 0.5f;
        for (int column = left; column < right; ++column) {
            const float px = static_cast<float>(column) + 0.5f;
            // Outside the box itself only: its rounded outline, softened over a pixel.
            const float dx = std::max({box.x + radius - px, px - (box.x + box.w - radius), 0.0f}), dy = std::max({box.y + radius - py, py - (box.y + box.h - radius), 0.0f});
            const bool within = px > box.x && px < box.x + box.w && py > box.y && py < box.y + box.h;
            const float outside = dx > 0 && dy > 0 ? std::clamp(std::sqrt(dx * dx + dy * dy) - radius + 0.5f, 0.0f, 1.0f) : within ? 0.0f : 1.0f;
            if (outside <= 0) continue;
            const float keep = 1 - alpha * mask[static_cast<std::size_t>(row - first) * static_cast<std::size_t>(w) + static_cast<std::size_t>(column - left)] * outside;
            std::uint8_t* out = pixels_ + (static_cast<std::size_t>(row) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(column)) * 4;
            for (int c = 0; c < 3; ++c) out[c] = static_cast<std::uint8_t>(static_cast<float>(out[c]) * keep + static_cast<float>((color >> (8 * c)) & 255) * (1 - keep) + 0.5f);
        }
    }
}

void Painter::outline(const Box& box, Color color, float width, float radius) { border(box, color, width, radius); }

void Painter::icon(const char* path, float x, float y, float size, Color color, bool filled, float degrees, float viewBox) {
    static std::unordered_map<std::string, sk::Path*> paths;
    sk::Path*& parsed = paths[path];
    if (parsed == nullptr) {
        parsed = sk::sk_path_new();
        sk::sk_path_parse_svg_string(parsed, path);
    }
    save();
    sk::sk_canvas_translate(canvas, std::round(x), std::round(y));
    sk::sk_canvas_scale(canvas, size / viewBox, size / viewBox);
    if (degrees != 0) {
        sk::sk_canvas_translate(canvas, 12, 12);
        sk::sk_canvas_rotate_degrees(canvas, degrees);
        sk::sk_canvas_translate(canvas, -12, -12);
    }
    const Precise precise(paint_, color);
    if (!filled) {
        sk::sk_paint_set_style(paint_, 1 /* stroke */);
        sk::sk_paint_set_stroke_width(paint_, 2);
        sk::sk_paint_set_stroke_cap(paint_, 1 /* round */);
        sk::sk_paint_set_stroke_join(paint_, 1 /* round */);
    }
    sk::sk_canvas_draw_path(canvas, parsed, paint_);
    sk::sk_paint_set_style(paint_, 0);
    restore();
}

void Painter::image(const sk::Image* picture, const Box& box, float, bool pixelated, bool cover, bool grayscale, float alpha) {
    if (picture == nullptr) return;
    const float w = static_cast<float>(sk::sk_image_get_width(picture));
    const float h = static_cast<float>(sk::sk_image_get_height(picture));
    Box to = box;
    sk::Rect from{0, 0, w, h};
    const float scale = cover ? std::max(box.w / w, box.h / h) : std::min(box.w / w, box.h / h);
    if (cover) {  // the middle of the picture, as much of it as the box's shape takes
        const float cw = box.w / scale, ch = box.h / scale;
        from = {(w - cw) / 2, (h - ch) / 2, (w + cw) / 2, (h + ch) / 2};
    } else {
        to = {box.x + (box.w - w * scale) / 2, box.y + (box.h - h * scale) / 2, w * scale, h * scale};
    }
    save();
    sk::Sampling sampling{0, false, 0, 0, pixelated ? 0 : 1, pixelated ? 0 : 1};
    sk::ColorFilter* gray = nullptr;
    if (grayscale) {
        const float m[20] = {0.2126f, 0.7152f, 0.0722f, 0, 0, 0.2126f, 0.7152f, 0.0722f, 0, 0, 0.2126f, 0.7152f, 0.0722f, 0, 0, 0, 0, 0, 1, 0};
        gray = sk::sk_colorfilter_new_color_matrix(m);
        sk::sk_paint_set_colorfilter(paint_, gray);
    }
    sk::sk_paint_set_color(paint_, static_cast<Color>(alpha * 255.0f + 0.5f) << 24);
    const sk::Rect destination = toRect(to);
    if (sk::legacy) {
        using Old = void (*)(sk::Canvas*, const sk::Image*, const sk::Rect*, const sk::Rect*, const sk::Paint*);
        sk::sk_paint_set_filter_quality(paint_, pixelated ? 0 : 2);
        reinterpret_cast<Old>(reinterpret_cast<void*>(sk::sk_canvas_draw_image_rect))(canvas, picture, &from, &destination, paint_);
        sk::sk_paint_set_filter_quality(paint_, 0);
    } else {
        sk::sk_canvas_draw_image_rect(canvas, picture, &from, &destination, &sampling, paint_);
    }
    if (gray != nullptr) {
        sk::sk_paint_set_colorfilter(paint_, nullptr);
        sk::sk_colorfilter_unref(gray);
    }
    restore();
}

void Painter::text(const TextStyle& style, std::string_view content, float x, float baseline) {
    const Glyphs& glyphs = fonts.shape(style, content);
    if (glyphs.ids.empty()) return;
    const Face& f = fonts.face(style);
    if (sk::legacy) {  // each letter as a filled shape
        sk::sk_paint_set_color(paint_, style.color);
        for (std::size_t i = 0; i < glyphs.ids.size(); ++i) {
            sk::sk_canvas_save(canvas);
            sk::sk_canvas_translate(canvas, x + glyphs.x[i], std::round(baseline) + glyphs.y[i]);
            sk::sk_canvas_draw_path(canvas, letter(f.shaper, glyphs.ids[i]), paint_);
            sk::sk_canvas_restore(canvas);
        }
        return;
    }
    sk::BlobBuilder* builder = sk::sk_textblob_builder_new();
    sk::RunBuffer run{};
    sk::sk_textblob_builder_alloc_run_pos(builder, f.font, static_cast<int>(glyphs.ids.size()), nullptr, &run);
    auto* ids = static_cast<std::uint16_t*>(run.glyphs);
    auto* positions = static_cast<sk::Point*>(run.pos);
    for (std::size_t i = 0; i < glyphs.ids.size(); ++i) {
        ids[i] = glyphs.ids[i];
        positions[i] = {glyphs.x[i], glyphs.y[i]};
    }
    sk::TextBlob* blob = sk::sk_textblob_builder_make(builder);
    if (!blendText(style, glyphs, x, std::round(baseline))) {
        const Precise precise(paint_, style.color, true);
        sk::sk_canvas_draw_text_blob(canvas, blob, x, std::round(baseline), paint_);
    }
    sk::sk_textblob_unref(blob);
    sk::sk_textblob_builder_delete(builder);
}

void Painter::target(void* pixels, int width, int height) {
    pixels_ = static_cast<std::uint8_t*>(pixels);
    width_ = width, height_ = height;
    clip_ = {0, 0, static_cast<float>(width), static_cast<float>(height)};
}

namespace {
// How much of each subpixel one letter covers, as Skia rasterises it for the graphics card.
struct GlyphMask {
    int left = 0, top = 0, width = 0, height = 0;  // from the letter's origin
    std::vector<std::uint8_t> coverage;            // blue, green, red for each pixel
};

// Skia keeps 5, 6 and 5 bits of coverage for red, green and blue; the browser's shader widens them to 8 and blends once. They are read back
// by drawing the letter on black or on white (whichever shows the colour better) and undoing Skia's own blend.
GlyphMask rasterise(sk::Paint* paint, sk::Font* font, std::uint16_t glyph, float size, float phase, Color color, bool grey) {
    GlyphMask mask;
    const int pad = static_cast<int>(std::ceil(size)) / 2 + 3;
    mask.width = static_cast<int>(std::ceil(size * 2)) + 2 * pad, mask.height = static_cast<int>(std::ceil(size * 2)) + 6;
    mask.left = -pad, mask.top = -static_cast<int>(std::ceil(size * 1.4f)) - 2;
    sk::BlobBuilder* builder = sk::sk_textblob_builder_new();
    sk::RunBuffer run{};
    sk::sk_textblob_builder_alloc_run_pos(builder, font, 1, nullptr, &run);
    *static_cast<std::uint16_t*>(run.glyphs) = glyph;
    *static_cast<sk::Point*>(run.pos) = {0, 0};
    sk::TextBlob* blob = sk::sk_textblob_builder_make(builder);
    sk::sk_textblob_builder_delete(builder);
    const std::size_t count = static_cast<std::size_t>(mask.width) * static_cast<std::size_t>(mask.height);
    mask.coverage.assign(count * 3, 0);
    const sk::ImageInfo info{nullptr, mask.width, mask.height, 6 /* BGRA */, 1 /* opaque */};
    std::vector<std::uint8_t> drawn(count * 4);
    for (const int ground : {0, 255}) {
        bool wanted = false;
        for (int c = 0; c < 3; ++c) wanted |= (static_cast<int>((color >> (8 * c)) & 255) >= 128) == (ground == 0);
        if (!wanted) continue;
        std::fill(drawn.begin(), drawn.end(), static_cast<std::uint8_t>(ground));
        sk::SurfaceProps* props = textProps(grey);
        sk::Surface* surface = sk::sk_surface_new_raster_direct(&info, drawn.data(), static_cast<std::size_t>(mask.width) * 4, nullptr, nullptr, props);
        sk::sk_surfaceprops_delete(props);
        if (surface == nullptr) break;
        {
            const Precise precise(paint, color, true);
            sk::sk_canvas_draw_text_blob(sk::sk_surface_get_canvas(surface), blob, static_cast<float>(-mask.left) + phase, static_cast<float>(-mask.top), paint);
        }
        sk::sk_surface_unref(surface);
        for (int c = 0; c < 3; ++c) {
            const int ink = static_cast<int>((color >> (8 * c)) & 255);
            if ((ink >= 128) != (ground == 0)) continue;
            // What Skia writes for each coverage it has; a value in between gets the nearest.
            std::uint8_t of[256];
            for (int v = 0; v < 256; ++v) of[v] = static_cast<std::uint8_t>(std::clamp(((v - ground) * 255 + (ink - ground) / 2) / (ink - ground), 0, 255));
            const int levels = grey ? 256 : c == 1 ? 64 : 32;
            for (int k = 0; k < levels; ++k) {
                const int m = grey ? k : c == 1 ? (k << 2 | k >> 4) : (k << 3 | k >> 2);
                of[(ground * (255 - m) + ink * m + 255) / 256] = static_cast<std::uint8_t>(m);
            }
            of[ground] = 0;
            for (std::size_t i = 0; i < count; ++i) mask.coverage[i * 3 + static_cast<std::size_t>(c)] = of[drawn[i * 4 + static_cast<std::size_t>(c)]];
        }
    }
    return mask;
}
}  // namespace

// ClearType as the graphics card blends it: each letter by itself, from its own coverage (Skia's blitters round twice, or drop a bit of
// the green).
bool Painter::blendText(const TextStyle& style, const Glyphs& glyphs, float x, float baseline) {
    if (pixels_ == nullptr) return false;
    // In a see-through group the browser smooths text in shades of grey: it cannot know what will show through.
    const bool grey = std::any_of(saved_.begin(), saved_.end(), [](const Saved& s) { return !s.under.empty(); });
    sk::Font* font = fonts.face(style).font;
    static std::map<std::tuple<sk::Font*, std::uint16_t, int, Color, bool>, GlyphMask> cache;
    if (cache.size() > 8000) cache.clear();
    for (std::size_t i = 0; i < glyphs.ids.size(); ++i) {
        const int quarters = static_cast<int>(std::floor((x + glyphs.x[i] + 0.125f) * 4));
        const int phase = quarters & 3, origin = (quarters - phase) / 4;
        const auto key = std::make_tuple(font, glyphs.ids[i], phase, style.color, grey);
        auto found = cache.find(key);
        if (found == cache.end()) found = cache.emplace(key, rasterise(paint_, font, glyphs.ids[i], style.size, static_cast<float>(phase) / 4, style.color, grey)).first;
        const GlyphMask& mask = found->second;
        const int left = origin + mask.left, top = static_cast<int>(std::round(baseline + glyphs.y[i])) + mask.top;
        const int fromX = std::max({left, static_cast<int>(std::ceil(clip_.x)), 0}), toX = std::min({left + mask.width, static_cast<int>(std::floor(clip_.x + clip_.w)), width_});
        const int fromY = std::max({top, static_cast<int>(std::ceil(clip_.y)), 0}), toY = std::min({top + mask.height, static_cast<int>(std::floor(clip_.y + clip_.h)), height_});
        for (int row = fromY; row < toY; ++row) {
            const std::uint8_t* m = mask.coverage.data() + (static_cast<std::size_t>(row - top) * static_cast<std::size_t>(mask.width) + static_cast<std::size_t>(fromX - left)) * 3;
            std::uint8_t* out = pixels_ + (static_cast<std::size_t>(row) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(fromX)) * 4;
            for (int column = fromX; column < toX; ++column, m += 3, out += 4) {
                for (int c = 0; c < 3; ++c) {
                    if (m[c] != 0) out[c] = static_cast<std::uint8_t>((out[c] * (255 - m[c]) + static_cast<int>((style.color >> (8 * c)) & 255) * m[c] + 127) / 255);
                }
            }
        }
    }
    return true;
}

void Painter::clip(const Box& box, float) {
    const float right = std::min(clip_.x + clip_.w, box.x + box.w), bottom = std::min(clip_.y + clip_.h, box.y + box.h);
    clip_.x = std::max(clip_.x, box.x), clip_.y = std::max(clip_.y, box.y);
    clip_.w = std::max(0.0f, right - clip_.x), clip_.h = std::max(0.0f, bottom - clip_.y);
    const sk::Rect r = toRect(box);
    sk::sk_canvas_clip_rect_with_operation(canvas, &r, 1 /* intersect */, true);
}

void Painter::save() {
    saved_.push_back({clip_, 1, {}});
    sk::sk_canvas_save(canvas);
}

void Painter::layer(float alpha) {
    if (pixels_ != nullptr) {  // drawn straight on the window, and faded back towards what was under it when the group ends
        sk::sk_canvas_save(canvas);
        saved_.push_back({clip_, alpha, std::vector<std::uint8_t>(pixels_, pixels_ + static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4)});
        return;
    }
    sk::Paint* layerPaint = sk::sk_paint_new();
    sk::sk_paint_set_color(layerPaint, static_cast<Color>(alpha * 255.0f + 0.5f) << 24);
    sk::sk_canvas_save_layer(canvas, nullptr, layerPaint);
    sk::sk_paint_delete(layerPaint);
    saved_.push_back({clip_, 1, {}});
}

void Painter::restore() {
    if (!saved_.empty()) {
        clip_ = saved_.back().clip;
        if (const auto& under = saved_.back().under; !under.empty()) {
            const unsigned a = static_cast<unsigned>(saved_.back().alpha * 255.0f + 0.5f);
            const std::size_t line = static_cast<std::size_t>(width_) * 4;
            for (std::size_t i = 0; i < under.size(); ++i) {
                if (i % line == 0 && std::memcmp(pixels_ + i, under.data() + i, line) == 0) {  // (nothing was drawn on this row)
                    i += line - 1;
                    continue;
                }
                if (pixels_[i] != under[i]) pixels_[i] = static_cast<std::uint8_t>((under[i] * (255u - a) + pixels_[i] * a + 126u) / 255u);
            }
        }
        saved_.pop_back();
    }
    sk::sk_canvas_restore(canvas);
}

sk::Image* decodeImage(const std::string& bytes) {
    if (bytes.empty()) return nullptr;
    sk::Data* data = sk::sk_data_new_with_copy(bytes.data(), bytes.size());
    using Old = sk::Image* (*)(const sk::Data*, const void*);  // (the old library takes a part of the picture too)
    sk::Image* image = sk::legacy ? reinterpret_cast<Old>(reinterpret_cast<void*>(sk::sk_image_new_from_encoded))(data, nullptr) : sk::sk_image_new_from_encoded(data);
    sk::sk_data_unref(data);
    return image;
}

std::string dataUriBytes(std::string_view uri) {
    const std::size_t comma = uri.find(',');
    if (uri.rfind("data:", 0) != 0 || comma == std::string_view::npos || uri.substr(0, comma).find(";base64") == std::string_view::npos) return {};
    std::string out;
    std::uint32_t bits = 0;
    int have = 0;
    for (const char c : uri.substr(comma + 1)) {
        int value = -1;
        if (c >= 'A' && c <= 'Z') value = c - 'A';
        else if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
        else if (c >= '0' && c <= '9') value = c - '0' + 52;
        else if (c == '+') value = 62;
        else if (c == '/') value = 63;
        else continue;
        bits = (bits << 6) | static_cast<std::uint32_t>(value);
        have += 6;
        if (have >= 8) {
            have -= 8;
            out += static_cast<char>((bits >> have) & 0xff);
        }
    }
    return out;
}

}  // namespace launcher::ui
