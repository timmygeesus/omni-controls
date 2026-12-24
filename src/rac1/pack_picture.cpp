// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: a picture from the player's own OpenRAC texture pack (pack_picture.h).
#include "rac1/pack_picture.h"
#include "rac1/mod_files.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

namespace omni_controls::rac1::pack_picture {

namespace {
namespace fs = std::filesystem;

struct Stop {
    float at;
    float rgb[3];  // 0..1
    float opacity;
};
struct Gradient {
    std::vector<Stop> stops;
    std::string href;  // where its stops are, when it has none of its own
    float cx = 0.0f, cy = 0.0f, r = 0.0f;              // radial
    float x1 = 0.0f, y1 = 0.0f, x2 = 1.0f, y2 = 0.0f;  // linear (in the picture's units: userSpaceOnUse)
    float inv[6] = {1, 0, 0, 1, 0, 0};  // its transform's inverse (a b c d e f, as SVG's matrix)
    bool radial = false;
};
struct Point {
    float x, y;
};
struct Shape {
    std::vector<std::vector<Point>> rings;
    float rgb[3] = {0, 0, 0};
    float opacity = 1.0f;
    std::string gradient;  // its fill's gradient id, empty for a colour
};

// The value of attribute `name` in a tag's text, "" when it has none.
std::string attr(const std::string& tag, const std::string& name) {
    std::size_t at = 0;
    const std::string key = name + "=\"";
    while ((at = tag.find(key, at)) != std::string::npos) {
        if (at > 0 && std::isspace(static_cast<unsigned char>(tag[at - 1]))) {
            const std::size_t start = at + key.size();
            const std::size_t end = tag.find('"', start);
            return end == std::string::npos ? std::string() : tag.substr(start, end - start);
        }
        at += key.size();
    }
    return std::string();
}

// A style's `name` ("fill:#808080;fill-opacity:1"), "" when it has none.
std::string style_of(const std::string& style, const std::string& name) {
    std::stringstream in(style);
    std::string part;
    while (std::getline(in, part, ';')) {
        const std::size_t colon = part.find(':');
        if (colon != std::string::npos && part.substr(0, colon) == name) {
            return part.substr(colon + 1);
        }
    }
    return std::string();
}
// The style's, else the attribute's.
std::string paint_of(const std::string& tag, const std::string& name) {
    const std::string s = style_of(attr(tag, "style"), name);
    return s.empty() ? attr(tag, name) : s;
}

bool colour(const std::string& text, float rgb[3]) {
    if (text.size() == 7 && text[0] == '#') {
        for (int i = 0; i < 3; ++i) {
            rgb[i] = static_cast<float>(std::strtol(text.substr(1 + 2 * i, 2).c_str(), nullptr, 16)) / 255.0f;
        }
        return true;
    }
    if (text.size() == 4 && text[0] == '#') {
        for (int i = 0; i < 3; ++i) {
            rgb[i] = static_cast<float>(std::strtol(text.substr(1 + i, 1).c_str(), nullptr, 16)) * 17.0f / 255.0f;
        }
        return true;
    }
    return false;
}

float number(const std::string& text, float otherwise) {
    if (text.empty()) {
        return otherwise;
    }
    const float v = std::strtof(text.c_str(), nullptr);
    if (!std::isfinite(v)) {
        return otherwise;
    }
    return text.back() == '%' ? v / 100.0f : v;
}

// The path reader's numbers: skips separators, reads one (false at the end or on something else). An arc's flags
// may be written with no separator ("a 5 5 0 01 10 10"): `flag` reads one digit.
bool next_number(const char*& s, float& out, bool flag = false) {
    while (*s == ' ' || *s == ',' || *s == '\n' || *s == '\r' || *s == '\t') {
        ++s;
    }
    if (flag && (*s == '0' || *s == '1')) {
        out = static_cast<float>(*s++ - '0');
        return true;
    }
    char* end = nullptr;
    out = std::strtof(s, &end);
    if (end == s || !std::isfinite(out)) {  // ("nan", "inf" or a number too big: not a place on the picture)
        return false;
    }
    s = end;
    return true;
}

// A curve's points along it, into the ring (its start already there): cubic Bezier p0 c1 c2 p3.
void add_cubic(std::vector<Point>& ring, Point p0, Point c1, Point c2, Point p3) {
    constexpr int kSteps = 16;
    for (int i = 1; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps, u = 1.0f - t;
        ring.push_back({u * u * u * p0.x + 3 * u * u * t * c1.x + 3 * u * t * t * c2.x + t * t * t * p3.x,
                        u * u * u * p0.y + 3 * u * u * t * c1.y + 3 * u * t * t * c2.y + t * t * t * p3.y});
    }
}

// An elliptical arc from p0 to p1 (SVG's endpoint form: radii, the x axis's turn in degrees, the two flags), into
// the ring as points along it (SVG 1.1, appendix F.6.5: its centre and angles from the endpoints).
void add_arc(std::vector<Point>& ring, Point p0, float rx, float ry, float turn_deg, bool large, bool sweep, Point p1) {
    rx = std::fabs(rx);
    ry = std::fabs(ry);
    if (rx < 1e-6f || ry < 1e-6f || (p0.x == p1.x && p0.y == p1.y)) {
        ring.push_back(p1);
        return;
    }
    const double phi = turn_deg * 3.14159265358979 / 180.0, c = std::cos(phi), s = std::sin(phi);
    const double hx = (p0.x - p1.x) / 2.0, hy = (p0.y - p1.y) / 2.0;
    const double x1 = c * hx + s * hy, y1 = -s * hx + c * hy;
    double a = rx, b = ry;
    const double fit = x1 * x1 / (a * a) + y1 * y1 / (b * b);
    if (fit > 1.0) {  // radii too small to reach: grown just enough
        a *= std::sqrt(fit);
        b *= std::sqrt(fit);
    }
    const double num = a * a * b * b - a * a * y1 * y1 - b * b * x1 * x1;
    const double den = a * a * y1 * y1 + b * b * x1 * x1;
    double k = den > 0.0 && num > 0.0 ? std::sqrt(num / den) : 0.0;
    if (large == sweep) {
        k = -k;
    }
    const double cx1 = k * a * y1 / b, cy1 = -k * b * x1 / a;
    const double cx = c * cx1 - s * cy1 + (p0.x + p1.x) / 2.0, cy = s * cx1 + c * cy1 + (p0.y + p1.y) / 2.0;
    const double t0 = std::atan2((y1 - cy1) / b, (x1 - cx1) / a);
    double dt = std::atan2((-y1 - cy1) / b, (-x1 - cx1) / a) - t0;
    const double two_pi = 2.0 * 3.14159265358979;
    if (sweep && dt < 0.0) {
        dt += two_pi;
    } else if (!sweep && dt > 0.0) {
        dt -= two_pi;
    }
    const int steps = std::max(4, static_cast<int>(std::ceil(std::fabs(dt) / (two_pi / 64.0))));
    for (int i = 1; i < steps; ++i) {
        const double t = t0 + dt * i / steps;
        const double ex = a * std::cos(t), ey = b * std::sin(t);
        ring.push_back({static_cast<float>(c * ex - s * ey + cx), static_cast<float>(s * ex + c * ey + cy)});
    }
    ring.push_back(p1);
}

// A path's d into rings (lines; curves and arcs as points along them); false for a command it can't follow.
bool rings_of(const std::string& d, std::vector<std::vector<Point>>& rings) {
    std::vector<Point> ring;
    Point pen{0, 0}, start{0, 0}, last_ctrl{0, 0};
    char cmd = 0, prev = 0;
    const char* s = d.c_str();
    auto close = [&] {
        if (ring.size() >= 3) {
            rings.push_back(ring);
        }
        ring.clear();
    };
    for (;;) {
        while (*s == ' ' || *s == ',' || *s == '\n' || *s == '\r' || *s == '\t') {
            ++s;
        }
        if (*s == '\0') {
            break;
        }
        if (std::isalpha(static_cast<unsigned char>(*s))) {
            cmd = *s++;
            if (cmd == 'Z' || cmd == 'z') {
                close();
                pen = start;
                prev = cmd;
                continue;
            }
            if (std::strchr("MmLlHhVvCcSsQqTtAa", cmd) == nullptr) {
                return false;
            }
        }
        if (cmd == 0 || cmd == 'Z' || cmd == 'z') {
            return false;  // a number with no command
        }
        const bool rel = std::islower(static_cast<unsigned char>(cmd)) != 0;
        const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(cmd)));
        auto pt = [&](Point& p) {
            float x = 0, y = 0;
            if (!next_number(s, x) || !next_number(s, y)) {
                return false;
            }
            p = rel ? Point{pen.x + x, pen.y + y} : Point{x, y};
            return true;
        };
        if (ring.empty() && up != 'M') {
            ring.push_back(pen);  // drawing on after a close starts from the pen
        }
        Point p = pen;
        if (up == 'M') {
            if (!pt(p)) {
                return false;
            }
            close();
            start = p;
            ring.push_back(p);
            cmd = rel ? 'l' : 'L';  // more pairs after a move are lines
        } else if (up == 'L' || up == 'T') {  // (T, a smooth quadratic, as a line: none in the reticles)
            if (!pt(p)) {
                return false;
            }
            ring.push_back(p);
        } else if (up == 'H' || up == 'V') {
            float v = 0;
            if (!next_number(s, v)) {
                return false;
            }
            (up == 'H' ? p.x : p.y) = rel ? (up == 'H' ? pen.x : pen.y) + v : v;
            ring.push_back(p);
        } else if (up == 'C' || up == 'S') {
            Point c1{}, c2{};
            if (up == 'S') {  // its first control: the last one's mirror (else the pen)
                const bool smooth = prev == 'C' || prev == 'c' || prev == 'S' || prev == 's';
                c1 = smooth ? Point{2 * pen.x - last_ctrl.x, 2 * pen.y - last_ctrl.y} : pen;
            } else if (!pt(c1)) {
                return false;
            }
            if (!pt(c2) || !pt(p)) {
                return false;
            }
            add_cubic(ring, pen, c1, c2, p);
            last_ctrl = c2;
        } else if (up == 'Q') {
            Point q{};
            if (!pt(q) || !pt(p)) {
                return false;
            }
            add_cubic(ring, pen, {pen.x + 2.0f / 3.0f * (q.x - pen.x), pen.y + 2.0f / 3.0f * (q.y - pen.y)},
                      {p.x + 2.0f / 3.0f * (q.x - p.x), p.y + 2.0f / 3.0f * (q.y - p.y)}, p);
        } else {  // A
            float rx = 0, ry = 0, turn = 0, large = 0, sweep = 0;
            if (!next_number(s, rx) || !next_number(s, ry) || !next_number(s, turn) || !next_number(s, large, true)
                || !next_number(s, sweep, true) || !pt(p)) {
                return false;
            }
            add_arc(ring, pen, rx, ry, turn, large != 0.0f, sweep != 0.0f, p);
        }
        prev = cmd;
        pen = p;
    }
    close();
    return true;
}

// Every <tag ...> of a name, its text from '<' to '>'.
std::vector<std::string> tags(const std::string& svg, const std::string& name) {
    std::vector<std::string> out;
    std::size_t at = 0;
    const std::string key = "<" + name;
    while ((at = svg.find(key, at)) != std::string::npos) {
        const char next = at + key.size() < svg.size() ? svg[at + key.size()] : '\0';
        const std::size_t end = svg.find('>', at);
        if (end == std::string::npos) {
            break;
        }
        if (std::isspace(static_cast<unsigned char>(next)) || next == '>' || next == '/') {
            out.push_back(svg.substr(at, end - at + 1));
        }
        at = end;
    }
    return out;
}

void read_gradients(const std::string& svg, std::map<std::string, Gradient>& out) {
    for (const char* kind : {"linearGradient", "radialGradient"}) {
        std::size_t at = 0;
        const std::string key = std::string("<") + kind;
        while ((at = svg.find(key, at)) != std::string::npos) {
            const std::size_t head_end = svg.find('>', at);
            if (head_end == std::string::npos) {
                break;
            }
            const std::string head = svg.substr(at, head_end - at + 1);
            Gradient g;
            g.radial = kind[0] == 'r';
            g.href = attr(head, "xlink:href");
            if (g.href.empty()) {
                g.href = attr(head, "href");
            }
            if (!g.href.empty() && g.href[0] == '#') {
                g.href.erase(0, 1);
            }
            g.cx = number(attr(head, "cx"), 0.0f);
            g.cy = number(attr(head, "cy"), 0.0f);
            g.r = number(attr(head, "r"), 0.0f);
            g.x1 = number(attr(head, "x1"), 0.0f);
            g.y1 = number(attr(head, "y1"), 0.0f);
            g.x2 = number(attr(head, "x2"), 1.0f);
            g.y2 = number(attr(head, "y2"), 0.0f);
            const std::string t = attr(head, "gradientTransform");
            float m[6] = {1, 0, 0, 1, 0, 0};
            bool all_numbers = true;  // (a matrix with "nan" or "inf" in it moves nothing)
            if (t.rfind("matrix(", 0) == 0) {
                const char* s = t.c_str() + 7;
                for (float& v : m) {
                    char* end = nullptr;
                    v = std::strtof(s, &end);
                    all_numbers = all_numbers && std::isfinite(v);
                    s = end;
                    while (*s == ',' || *s == ' ') {
                        ++s;
                    }
                }
            }
            const float det = m[0] * m[3] - m[1] * m[2];
            if (all_numbers && std::fabs(det) > 1e-9f) {  // the inverse of x' = a x + c y + e, y' = b x + d y + f
                g.inv[0] = m[3] / det;
                g.inv[1] = -m[1] / det;
                g.inv[2] = -m[2] / det;
                g.inv[3] = m[0] / det;
                g.inv[4] = (m[2] * m[5] - m[3] * m[4]) / det;
                g.inv[5] = (m[1] * m[4] - m[0] * m[5]) / det;
            }
            const bool closed = head.size() >= 2 && head[head.size() - 2] == '/';
            const std::size_t body_end = closed ? head_end : svg.find(std::string("</") + kind, head_end);
            if (!closed && body_end != std::string::npos) {
                for (const std::string& stop : tags(svg.substr(head_end, body_end - head_end), "stop")) {
                    Stop st{};
                    st.at = number(attr(stop, "offset"), 0.0f);
                    colour(paint_of(stop, "stop-color"), st.rgb);
                    st.opacity = number(paint_of(stop, "stop-opacity"), 1.0f);
                    g.stops.push_back(st);
                }
            }
            const std::string id = attr(head, "id");
            if (!id.empty()) {
                out[id] = g;
            }
            at = head_end;
        }
    }
}

// A gradient's colour and opacity at a point, its transform undone (radial: by the distance from its centre;
// linear: along its line from x1 y1 to x2 y2).
void shade(const std::map<std::string, Gradient>& all, const Gradient& g, float x, float y, float rgb[3], float& op) {
    const Gradient* with_stops = &g;
    for (int hops = 0; with_stops->stops.empty() && hops < 4; ++hops) {
        const auto it = all.find(with_stops->href);
        if (it == all.end()) {
            break;
        }
        with_stops = &it->second;
    }
    const std::vector<Stop>& stops = with_stops->stops;
    if (stops.empty()) {
        rgb[0] = rgb[1] = rgb[2] = 0.0f;
        op = 0.0f;
        return;
    }
    float t = 0.0f;
    const float u = g.inv[0] * x + g.inv[2] * y + g.inv[4];
    const float v = g.inv[1] * x + g.inv[3] * y + g.inv[5];
    if (g.radial && g.r > 0.0f) {
        t = std::min(1.0f, std::hypot(u - g.cx, v - g.cy) / g.r);
    } else if (!g.radial) {
        const float lx = g.x2 - g.x1, ly = g.y2 - g.y1, len2 = lx * lx + ly * ly;
        t = len2 > 0.0f ? std::clamp(((u - g.x1) * lx + (v - g.y1) * ly) / len2, 0.0f, 1.0f) : 0.0f;
    }
    const Stop* a = &stops.front();
    const Stop* b = a;
    for (const Stop& s : stops) {
        if (s.at <= t) {
            a = &s;
        }
        if (s.at >= t) {
            b = &s;
            break;
        }
        b = &s;
    }
    const float k = b->at > a->at ? (t - a->at) / (b->at - a->at) : 0.0f;
    for (int i = 0; i < 3; ++i) {
        rgb[i] = a->rgb[i] + (b->rgb[i] - a->rgb[i]) * k;
    }
    op = a->opacity + (b->opacity - a->opacity) * k;
}

// Each pixel's share covered by the rings (nonzero fill), 4 x 4 samples a pixel.
void coverage(const std::vector<std::vector<Point>>& rings, int side, std::vector<float>& cov) {
    constexpr int kSub = 4;
    cov.assign(static_cast<std::size_t>(side) * side, 0.0f);
    struct Edge {
        float x0, y0, x1, y1;
        int up;
    };
    std::vector<Edge> edges;
    for (const auto& ring : rings) {
        for (std::size_t i = 0; i < ring.size(); ++i) {
            const Point a = ring[i];
            const Point b = ring[(i + 1) % ring.size()];
            if (a.y != b.y) {
                edges.push_back({a.x, a.y, b.x, b.y, b.y > a.y ? 1 : -1});
            }
        }
    }
    std::vector<std::pair<float, int>> xs;
    for (int py = 0; py < side; ++py) {
        for (int sy = 0; sy < kSub; ++sy) {
            const float y = static_cast<float>(py) + (static_cast<float>(sy) + 0.5f) / kSub;
            xs.clear();
            for (const Edge& e : edges) {
                if ((e.y0 <= y && y < e.y1) || (e.y1 <= y && y < e.y0)) {
                    const float x = e.x0 + (y - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0);
                    if (std::isfinite(x)) {  // (the sort below needs every x to be a number)
                        xs.emplace_back(x, e.up);
                    }
                }
            }
            std::sort(xs.begin(), xs.end());
            int winding = 0;
            for (std::size_t j = 0; j + 1 < xs.size(); ++j) {
                winding += xs[j].second;
                if (winding == 0) {
                    continue;
                }
                const float a = xs[j].first, b = xs[j + 1].first;
                for (int px = std::max(0, static_cast<int>(a)); px < side && static_cast<float>(px) <= b; ++px) {
                    for (int sx = 0; sx < kSub; ++sx) {
                        const float x = static_cast<float>(px) + (static_cast<float>(sx) + 0.5f) / kSub;
                        if (a <= x && x < b) {
                            cov[static_cast<std::size_t>(py) * side + px] += 1.0f / (kSub * kSub);
                        }
                    }
                }
            }
        }
    }
}

// Finds the file: `file` in `folder` of the first pack (by name) that has it, else the first SVG there.
fs::path find(const fs::path& packs, const std::string& folder, const std::string& file) {
    std::error_code ec;
    std::vector<fs::path> dirs;
    for (const auto& e : fs::directory_iterator(packs, ec)) {
        if (e.is_directory(ec)) {
            dirs.push_back(e.path());
        }
    }
    std::sort(dirs.begin(), dirs.end());
    for (const fs::path& d : dirs) {
        const fs::path p = d / fs::u8path(folder) / fs::u8path(file);
        if (fs::is_regular_file(p, ec)) {
            return p;
        }
    }
    for (const fs::path& d : dirs) {
        std::vector<fs::path> svgs;
        for (const auto& e : fs::directory_iterator(d / fs::u8path(folder), ec)) {
            if (e.path().extension() == ".svg") {
                svgs.push_back(e.path());
            }
        }
        if (!svgs.empty()) {
            std::sort(svgs.begin(), svgs.end());
            return svgs.front();
        }
    }
    return fs::path();
}
}  // namespace

bool rasterise(const std::string& svg, int side, std::vector<std::uint8_t>& rgba, std::string& why) {
    if (side < 1 || side > 4096) {
        why = "a size out of range";
        return false;
    }
    // Its view box: what the picture spans.
    const std::vector<std::string> heads = tags(svg, "svg");
    float box[4] = {0, 0, 0, 0};
    if (!heads.empty()) {
        std::stringstream vb(attr(heads.front(), "viewBox"));
        vb >> box[0] >> box[1] >> box[2] >> box[3];
        if (box[2] <= 0.0f || box[3] <= 0.0f) {
            box[2] = number(attr(heads.front(), "width"), 0.0f);
            box[3] = number(attr(heads.front(), "height"), 0.0f);
        }
    }
    if (box[2] <= 0.0f || box[3] <= 0.0f) {
        why = "no size";
        return false;
    }
    std::map<std::string, Gradient> gradients;
    read_gradients(svg, gradients);
    std::vector<Shape> shapes;
    for (const std::string& tag : tags(svg, "path")) {
        if (style_of(attr(tag, "style"), "display") == "none" || paint_of(tag, "fill") == "none") {
            continue;
        }
        if (!attr(tag, "transform").empty()) {
            why = "a shape with a transform";
            return false;
        }
        Shape s;
        if (!rings_of(attr(tag, "d"), s.rings)) {
            why = "a shape it can't read";
            return false;
        }
        for (auto& ring : s.rings) {  // into pixels
            for (Point& p : ring) {
                p.x = (p.x - box[0]) * static_cast<float>(side) / box[2];
                p.y = (p.y - box[1]) * static_cast<float>(side) / box[3];
            }
        }
        const std::string fill = paint_of(tag, "fill");
        if (fill.rfind("url(#", 0) == 0) {
            s.gradient = fill.substr(5, fill.find(')') - 5);
        } else if (!colour(fill, s.rgb)) {
            s.rgb[0] = s.rgb[1] = s.rgb[2] = 0.0f;  // SVG's default fill: black
        }
        s.opacity = number(paint_of(tag, "fill-opacity"), 1.0f) * number(paint_of(tag, "opacity"), 1.0f);
        shapes.push_back(std::move(s));
    }
    if (shapes.empty()) {
        why = "no shapes";
        return false;
    }

    // Painted in order, each over the last (premultiplied), then kept as the PS2 tints it.
    const std::size_t n = static_cast<std::size_t>(side) * side;
    std::vector<float> c(3 * n, 0.0f), a(n, 0.0f), cov;
    for (const Shape& s : shapes) {
        coverage(s.rings, side, cov);
        const auto g = gradients.find(s.gradient);
        for (std::size_t i = 0; i < n; ++i) {
            if (cov[i] <= 0.0f) {
                continue;
            }
            float rgb[3] = {s.rgb[0], s.rgb[1], s.rgb[2]};
            float op = 1.0f;
            if (!s.gradient.empty()) {
                if (g == gradients.end()) {
                    continue;
                }
                const float x = box[0] + (static_cast<float>(i % side) + 0.5f) * box[2] / static_cast<float>(side);
                const float y = box[1] + (static_cast<float>(i / side) + 0.5f) * box[3] / static_cast<float>(side);
                shade(gradients, g->second, x, y, rgb, op);
            }
            const float k = std::min(1.0f, cov[i]) * s.opacity * op;
            for (int j = 0; j < 3; ++j) {
                c[3 * i + j] = rgb[j] * k + c[3 * i + j] * (1.0f - k);
            }
            a[i] = k + a[i] * (1.0f - k);
        }
    }
    rgba.assign(4 * n, 0);
    for (std::size_t i = 0; i < n; ++i) {
        for (int j = 0; j < 3; ++j) {
            const float straight = a[i] > 0.0f ? c[3 * i + j] / a[i] : 0.0f;
            rgba[4 * i + j] = static_cast<std::uint8_t>(std::lround(std::min(1.0f, straight * 2.0f) * 255.0f));
        }
        rgba[4 * i + 3] = static_cast<std::uint8_t>(std::lround(std::min(1.0f, a[i]) * 255.0f));
    }
    return true;
}

int load(openrac::Mod& mod, const std::string& folder, const std::string& file, int side, bool upside_down,
         std::string& why) {
    std::string data;
    if (!mod.has_game_data() || mod.api().game_data_dir == nullptr || mod.game_data_dir("rac1", data) <= 0) {
        why = "OpenRAC doesn't say where the game's data folder is";
        return 0;
    }
    const fs::path path = find(fs::u8path(data) / "texture_packs", folder, file);
    if (path.empty()) {
        why = "no texture pack has " + folder;
        return 0;
    }
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    const std::string svg = text.str();
    if (svg.empty()) {
        why = "can't read " + mod_files::for_log(path.u8string());
        return 0;
    }

    std::vector<std::uint8_t> rgba;
    std::string no;
    if (!rasterise(svg, side, rgba, no)) {
        why = no + " in " + mod_files::for_log(path.u8string());
        return 0;
    }
    if (upside_down) {
        const std::size_t row = 4u * static_cast<std::size_t>(side);
        for (int top = 0, bottom = side - 1; top < bottom; ++top, --bottom) {
            std::swap_ranges(rgba.begin() + static_cast<std::ptrdiff_t>(row * top),
                             rgba.begin() + static_cast<std::ptrdiff_t>(row * (top + 1)),
                             rgba.begin() + static_cast<std::ptrdiff_t>(row * bottom));
        }
    }
    const int id = mod.overlay_image_create(side, side, rgba.data(), true);
    if (id == 0) {
        why = "OpenRAC took no picture (it needs on-screen pictures, OpenRAC 1.41 or newer)";
    }
    return id;
}

}  // namespace omni_controls::rac1::pack_picture
