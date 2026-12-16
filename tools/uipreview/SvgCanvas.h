#pragma once

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "ui/Canvas.h"
#include "ui/Icons.h"

namespace caramel::preview {

/// Canvas backend that writes an SVG document.
///
/// It exists so the real UI code can be rendered and looked at on a workstation:
/// every primitive the ImGui backend implements is emitted as vector geometry,
/// so a preview shows the actual layout, colours and typography rather than a
/// mock-up. Text metrics use an average glyph width, which is accurate enough
/// for layout review and never affects the device build.
class SvgCanvas final : public caramel::ui::Canvas {
public:
    explicit SvgCanvas(float width, float height) : width_(width), height_(height) {
        body_ << "<defs>";
        body_ << "<filter id=\"soft\" x=\"-30%\" y=\"-30%\" width=\"160%\" height=\"160%\">"
                 "<feGaussianBlur stdDeviation=\"10\"/></filter>";
        body_ << "</defs>";
    }

    [[nodiscard]] caramel::ui::Rect bounds() const override {
        return caramel::ui::Rect{0.0F, 0.0F, width_, height_};
    }

    void fillRect(const caramel::ui::Rect& rect, const caramel::ui::Color& color,
                  float radius) override {
        body_ << "<rect x=\"" << rect.x << "\" y=\"" << rect.y << "\" width=\"" << rect.w
              << "\" height=\"" << rect.h << "\" rx=\"" << radius << "\" fill=\"" << css(color)
              << "\"/>";
    }

    void strokeRect(const caramel::ui::Rect& rect, const caramel::ui::Color& color, float radius,
                    float thickness) override {
        body_ << "<rect x=\"" << rect.x << "\" y=\"" << rect.y << "\" width=\"" << rect.w
              << "\" height=\"" << rect.h << "\" rx=\"" << radius << "\" fill=\"none\" stroke=\""
              << css(color) << "\" stroke-width=\"" << thickness << "\"/>";
    }

    void fillGradient(const caramel::ui::Rect& rect, const caramel::ui::Color& top,
                      const caramel::ui::Color& bottom, float radius) override {
        const std::string id = "g" + std::to_string(gradients_++);
        body_ << "<linearGradient id=\"" << id << "\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">"
              << "<stop offset=\"0\" stop-color=\"" << css(top) << "\"/>"
              << "<stop offset=\"1\" stop-color=\"" << css(bottom) << "\"/></linearGradient>";
        body_ << "<rect x=\"" << rect.x << "\" y=\"" << rect.y << "\" width=\"" << rect.w
              << "\" height=\"" << rect.h << "\" rx=\"" << radius << "\" fill=\"url(#" << id
              << ")\"/>";
    }

    void fillCircle(float cx, float cy, float radius, const caramel::ui::Color& color) override {
        body_ << "<circle cx=\"" << cx << "\" cy=\"" << cy << "\" r=\"" << radius << "\" fill=\""
              << css(color) << "\"/>";
    }

    void fillShadow(const caramel::ui::Rect& rect, float radius, float spread,
                    const caramel::ui::Color& color) override {
        body_ << "<rect x=\"" << rect.x - spread * 0.25F << "\" y=\"" << rect.y + spread * 0.35F
              << "\" width=\"" << rect.w + spread * 0.5F << "\" height=\"" << rect.h << "\" rx=\""
              << radius << "\" fill=\"" << css(color) << "\" filter=\"url(#soft)\"/>";
    }

    void fillPolygon(const caramel::ui::Vec2* points, std::size_t count,
                     const caramel::ui::Color& color) override {
        body_ << "<polygon points=\"";
        for (std::size_t i = 0; i < count; ++i) {
            body_ << points[i].x << "," << points[i].y << " ";
        }
        body_ << "\" fill=\"" << css(color) << "\"/>";
    }

    void strokePolyline(const caramel::ui::Vec2* points, std::size_t count,
                        const caramel::ui::Color& color, float thickness, bool closed) override {
        body_ << "<polyline points=\"";
        for (std::size_t i = 0; i < count; ++i) {
            body_ << points[i].x << "," << points[i].y << " ";
        }
        body_ << "\" fill=\"none\" stroke=\"" << css(color) << "\" stroke-width=\"" << thickness
              << "\" stroke-linecap=\"round\" stroke-linejoin=\"round\"";
        if (closed) {
            body_ << " stroke-dasharray=\"0\"";
        }
        body_ << "/>";
    }

    void text(const caramel::ui::Rect& box, std::string_view text,
              const caramel::ui::Color& color, float size, caramel::ui::FontStyle style,
              caramel::ui::Align align) override {
        const float width = measure(text, size, style).width;
        float x = box.x;
        std::string anchor = "start";
        if (align == caramel::ui::Align::Center) {
            x = box.x + box.w * 0.5F;
            anchor = "middle";
        } else if (align == caramel::ui::Align::Right) {
            x = box.x + box.w;
            anchor = "end";
        }
        const float baseline = box.y + box.h * 0.5F + size * 0.35F;
        body_ << "<text x=\"" << x << "\" y=\"" << baseline << "\" font-family=\"DejaVu Sans, "
              << "Noto Sans, sans-serif\" font-size=\"" << size << "\" font-weight=\""
              << weight(style) << "\" fill=\"" << css(color) << "\" text-anchor=\"" << anchor
              << "\"";
        if (style == caramel::ui::FontStyle::Display) {
            body_ << " letter-spacing=\"-0.4\"";
        }
        body_ << ">" << escape(text) << "</text>";
        (void)width;
    }

    caramel::ui::TextMetrics measure(std::string_view text, float size,
                                     caramel::ui::FontStyle style) override {
        const float factor = style == caramel::ui::FontStyle::Bold ||
                                     style == caramel::ui::FontStyle::Display
                                 ? 0.56F
                                 : style == caramel::ui::FontStyle::Medium ? 0.53F : 0.51F;
        return caramel::ui::TextMetrics{static_cast<float>(text.size()) * size * factor,
                                        size * 1.25F};
    }

    void icon(const caramel::ui::Rect& box, caramel::ui::IconId id,
              const caramel::ui::Color& color, float thickness) override {
        // Icons are drawn by the shared vector code; route it back through this
        // canvas so the preview shows the same geometry as the device.
        caramel::ui::drawIcon(*this, id, box, color, thickness);
    }

    std::uintptr_t loadImage(const void* data, std::size_t size) override {
        images_.emplace_back(std::string(static_cast<const char*>(data), size));
        return images_.size();
    }

    void releaseImage(std::uintptr_t handle) override { (void)handle; }

    void image(const caramel::ui::Rect& box, std::uintptr_t handle, float radius) override {
        if (handle == 0 || handle > images_.size()) {
            fillRect(box, caramel::ui::Color{0.2F, 0.22F, 0.3F, 1.0F}, radius);
            return;
        }
        const std::string encoded = base64(images_[handle - 1]);
        body_ << "<image x=\"" << box.x << "\" y=\"" << box.y << "\" width=\"" << box.w
              << "\" height=\"" << box.h << "\" preserveAspectRatio=\"xMidYMid slice\" href=\"data:"
              << "image/jpeg;base64," << encoded << "\"/>";
    }

    void pushClip(const caramel::ui::Rect& rect) override {
        const std::string id = "c" + std::to_string(clips_++);
        body_ << "<clipPath id=\"" << id << "\"><rect x=\"" << rect.x << "\" y=\"" << rect.y
              << "\" width=\"" << rect.w << "\" height=\"" << rect.h << "\"/></clipPath>"
              << "<g clip-path=\"url(#" << id << ")\">";
        openGroups_.push_back("</g>");
    }

    void popClip() override {
        if (!openGroups_.empty()) {
            body_ << openGroups_.back();
            openGroups_.pop_back();
        }
    }

    void pushScale(float scale, float originX, float originY) override {
        body_ << "<g transform=\"translate(" << originX << "," << originY << ") scale(" << scale
              << ") translate(" << -originX << "," << -originY << ")\">";
        openGroups_.push_back("</g>");
    }

    void popScale() override { popClip(); }

    /// Starts a fresh document while keeping loaded images and the clock, so a
    /// preview shows exactly one frame instead of every frame it settled through.
    void reset() {
        body_.str("");
        body_.clear();
        openGroups_.clear();
        gradients_ = 0;
        clips_ = 0;
        body_ << "<defs>";
        body_ << "<filter id=\"soft\" x=\"-30%\" y=\"-30%\" width=\"160%\" height=\"160%\">"
                 "<feGaussianBlur stdDeviation=\"10\"/></filter>";
        body_ << "</defs>";
    }

    [[nodiscard]] double now() const override { return now_; }
    void advance(double seconds) { now_ += seconds; }

    [[nodiscard]] std::string svg() const {
        std::ostringstream out;
        out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << width_ << "\" height=\""
            << height_ << "\" viewBox=\"0 0 " << width_ << " " << height_ << "\">";
        out << body_.str();
        for (auto it = openGroups_.rbegin(); it != openGroups_.rend(); ++it) {
            out << *it;
        }
        out << "</svg>";
        return out.str();
    }

    bool write(const std::string& path) const {
        std::FILE* file = std::fopen(path.c_str(), "wb");
        if (file == nullptr) {
            return false;
        }
        const std::string document = svg();
        const std::size_t written = std::fwrite(document.data(), 1, document.size(), file);
        std::fclose(file);
        return written == document.size();
    }

private:
    static std::string css(const caramel::ui::Color& color) {
        char buffer[64]{};
        std::snprintf(buffer, sizeof(buffer), "rgba(%d,%d,%d,%.3f)",
                      static_cast<int>(color.r * 255.0F + 0.5F),
                      static_cast<int>(color.g * 255.0F + 0.5F),
                      static_cast<int>(color.b * 255.0F + 0.5F),
                      static_cast<double>(color.a));
        return buffer;
    }

    static const char* weight(caramel::ui::FontStyle style) {
        switch (style) {
            case caramel::ui::FontStyle::Medium: return "500";
            case caramel::ui::FontStyle::Bold: return "700";
            case caramel::ui::FontStyle::Display: return "800";
            default: return "400";
        }
    }

    static std::string escape(std::string_view text) {
        std::string out;
        out.reserve(text.size());
        for (char c : text) {
            switch (c) {
                case '&': out += "&amp;"; break;
                case '<': out += "&lt;"; break;
                case '>': out += "&gt;"; break;
                default: out += c;
            }
        }
        return out;
    }

    static std::string base64(const std::string& bytes) {
        static const char* kTable =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        out.reserve((bytes.size() + 2) / 3 * 4);
        std::size_t i = 0;
        while (i + 2 < bytes.size()) {
            const auto a = static_cast<unsigned char>(bytes[i]);
            const auto b = static_cast<unsigned char>(bytes[i + 1]);
            const auto c = static_cast<unsigned char>(bytes[i + 2]);
            out += kTable[a >> 2];
            out += kTable[((a & 0x03U) << 4) | (b >> 4)];
            out += kTable[((b & 0x0FU) << 2) | (c >> 6)];
            out += kTable[c & 0x3FU];
            i += 3;
        }
        if (i + 1 == bytes.size()) {
            const auto a = static_cast<unsigned char>(bytes[i]);
            out += kTable[a >> 2];
            out += kTable[(a & 0x03U) << 4];
            out += "==";
        } else if (i + 2 == bytes.size()) {
            const auto a = static_cast<unsigned char>(bytes[i]);
            const auto b = static_cast<unsigned char>(bytes[i + 1]);
            out += kTable[a >> 2];
            out += kTable[((a & 0x03U) << 4) | (b >> 4)];
            out += kTable[(b & 0x0FU) << 2];
            out += "=";
        }
        return out;
    }

    float width_{0.0F};
    float height_{0.0F};
    std::ostringstream body_;
    std::vector<std::string> openGroups_;
    std::vector<std::string> images_;
    std::size_t gradients_{0};
    std::size_t clips_{0};
    double now_{0.0};
};

}  // namespace caramel::preview
