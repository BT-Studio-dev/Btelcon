#include "art.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace launcher::ui {

namespace {

struct Shape {
    sk::Path* path = nullptr;
    Color color = 0;
    // (the wordmark's letters are font outlines: placed by "scale(s) translate(x y) scale(1 -1)")
    float scale = 1, x = 0, y = 0;
    bool flipped = false;
};
struct Drawing {
    float left = 0, top = 0, width = 1, height = 1;
    bool smooth = false;  // curves are antialiased; the pixel art's squares stay hard-edged
    std::vector<Shape> shapes;
};

std::string attribute(std::string_view tag, const std::string& name) {
    const std::size_t at = tag.find(" " + name + "=\"");
    if (at == std::string_view::npos) return "";
    const std::size_t from = at + name.size() + 3, to = tag.find('"', from);
    return to == std::string_view::npos ? std::string() : std::string(tag.substr(from, to - from));
}

Color hex(const std::string& value) { return value.size() == 7 ? rgb(static_cast<std::uint32_t>(std::strtoul(value.c_str() + 1, nullptr, 16))) : 0; }

Drawing parse(const unsigned char* data, std::size_t size) {
    const std::string_view svg(reinterpret_cast<const char*>(data), size);
    Drawing out;
    const std::size_t root = svg.find("<svg");
    const std::string_view head = svg.substr(root, svg.find('>', root) - root);
    const std::string box = attribute(head, "viewBox");
    char* at = const_cast<char*>(box.c_str());
    out.left = std::strtof(at, &at), out.top = std::strtof(at, &at), out.width = std::strtof(at, &at), out.height = std::strtof(at, &at);
    const Color common = hex(attribute(head, "fill"));
    for (std::size_t from = svg.find("<path"); from != std::string_view::npos; from = svg.find("<path", from + 5)) {
        const std::string_view tag = svg.substr(from, svg.find("/>", from) - from);
        Shape shape;
        const std::string fill = attribute(tag, "fill");
        shape.color = fill.empty() ? common : hex(fill);
        const std::string transform = attribute(tag, "transform");
        if (const std::size_t t = transform.find("translate("); t != std::string::npos) {
            char* number = const_cast<char*>(transform.c_str()) + t + 10;
            shape.x = std::strtof(number, &number);
            shape.y = std::strtof(number, &number);
            shape.scale = std::strtof(transform.c_str() + 6, nullptr);
            shape.flipped = true;
            out.smooth = true;
        }
        shape.path = sk::sk_path_new();
        sk::sk_path_parse_svg_string(shape.path, attribute(tag, "d").c_str());
        out.shapes.push_back(shape);
    }
    return out;
}

const Drawing& drawing(Picture picture) {
    static const Drawing all[] = {parse(kIconSvg, kIconSvgSize), parse(kWordmarkSvg, kWordmarkSvgSize), parse(kLandscapeSvg, kLandscapeSvgSize),
                                  parse(kLandscapeSideSvg, kLandscapeSideSvgSize)};
    return all[static_cast<int>(picture)];
}

}  // namespace

float aspect(Picture picture) { return drawing(picture).width / drawing(picture).height; }

void drawPicture(Painter& painter, Picture picture, const Box& box, float ax, float ay) {
    const Drawing& d = drawing(picture);
    const float scale = std::max(box.w / d.width, box.h / d.height);
    painter.save();
    painter.clip(box);
    sk::Canvas* canvas = painter.canvas;
    sk::sk_canvas_translate(canvas, box.x + (box.w - d.width * scale) * ax, box.y + (box.h - d.height * scale) * ay);
    sk::sk_canvas_scale(canvas, scale, scale);
    sk::sk_canvas_translate(canvas, -d.left, -d.top);
    sk::Paint* paint = sk::sk_paint_new();
    sk::sk_paint_set_antialias(paint, d.smooth);
    for (const Shape& shape : d.shapes) {
        sk::sk_canvas_save(canvas);
        if (shape.flipped) {
            sk::sk_canvas_scale(canvas, shape.scale, shape.scale);
            sk::sk_canvas_translate(canvas, shape.x, shape.y);
            sk::sk_canvas_scale(canvas, 1, -1);
        }
        sk::sk_paint_set_color(paint, shape.color);
        sk::sk_canvas_draw_path(canvas, shape.path, paint);
        sk::sk_canvas_restore(canvas);
    }
    sk::sk_paint_delete(paint);
    painter.restore();
}

}  // namespace launcher::ui
