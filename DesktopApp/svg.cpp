#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "svg.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Matrix {
    double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
};

Matrix Mul(const Matrix& p, const Matrix& q) {
    Matrix r;
    r.a = p.a * q.a + p.c * q.b;
    r.b = p.b * q.a + p.d * q.b;
    r.c = p.a * q.c + p.c * q.d;
    r.d = p.b * q.c + p.d * q.d;
    r.e = p.a * q.e + p.c * q.f + p.e;
    r.f = p.b * q.e + p.d * q.f + p.f;
    return r;
}

Matrix Translated(double x, double y) {
    Matrix m;
    m.e = x;
    m.f = y;
    return m;
}

Matrix Scaled(double x, double y) {
    Matrix m;
    m.a = x;
    m.d = y;
    return m;
}

Matrix Rotated(double degrees) {
    double rad = degrees * kPi / 180.0;
    double co = std::cos(rad);
    double si = std::sin(rad);
    Matrix m;
    m.a = co;
    m.b = si;
    m.c = -si;
    m.d = co;
    return m;
}

void SkipSpace(const char*& s, const char* end) {
    while (s < end && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' || *s == ',')) {
        ++s;
    }
}

bool ReadNumber(const char*& s, const char* end, double& out) {
    SkipSpace(s, end);
    if (s >= end) {
        return false;
    }
    const char* start = s;
    if (*s == '+' || *s == '-') {
        ++s;
    }
    bool digit = false;
    while (s < end && *s >= '0' && *s <= '9') {
        digit = true;
        ++s;
    }
    if (s < end && *s == '.') {
        ++s;
        while (s < end && *s >= '0' && *s <= '9') {
            digit = true;
            ++s;
        }
    }
    if (!digit) {
        s = start;
        return false;
    }
    if (s < end && (*s == 'e' || *s == 'E')) {
        const char* exp = s;
        ++s;
        if (s < end && (*s == '+' || *s == '-')) {
            ++s;
        }
        if (s < end && *s >= '0' && *s <= '9') {
            while (s < end && *s >= '0' && *s <= '9') {
                ++s;
            }
        } else {
            s = exp;
        }
    }
    char buf[64];
    size_t n = static_cast<size_t>(s - start);
    if (n >= sizeof(buf)) {
        n = sizeof(buf) - 1;
    }
    std::memcpy(buf, start, n);
    buf[n] = 0;
    out = std::strtod(buf, nullptr);
    return true;
}

bool ReadFlag(const char*& s, const char* end, bool& out) {
    SkipSpace(s, end);
    if (s >= end || (*s != '0' && *s != '1')) {
        return false;
    }
    out = *s == '1';
    ++s;
    return true;
}

std::string LocalName(const std::string& name) {
    size_t colon = name.rfind(':');
    if (colon == std::string::npos) {
        return name;
    }
    return name.substr(colon + 1);
}

std::string DecodeEntities(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '&') {
            out.push_back(text[i]);
            continue;
        }
        size_t semi = text.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 12) {
            out.push_back('&');
            continue;
        }
        std::string ent = text.substr(i + 1, semi - i - 1);
        if (ent == "amp") out.push_back('&');
        else if (ent == "lt") out.push_back('<');
        else if (ent == "gt") out.push_back('>');
        else if (ent == "quot") out.push_back('"');
        else if (ent == "apos") out.push_back('\'');
        else if (!ent.empty() && ent[0] == '#') {
            int code = 0;
            if (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X')) {
                code = static_cast<int>(std::strtol(ent.c_str() + 2, nullptr, 16));
            } else {
                code = static_cast<int>(std::strtol(ent.c_str() + 1, nullptr, 10));
            }
            if (code > 0 && code < 128) {
                out.push_back(static_cast<char>(code));
            }
        } else {
            out.push_back('&');
            continue;
        }
        i = semi;
    }
    return out;
}

struct Attrs {
    std::vector<std::pair<std::string, std::string>> items;

    const std::string* Get(const char* name) const {
        for (const auto& item : items) {
            if (item.first == name) {
                return &item.second;
            }
        }
        return nullptr;
    }

    bool Number(const char* name, double& out) const {
        const std::string* value = Get(name);
        if (!value) {
            return false;
        }
        const char* s = value->c_str();
        return ReadNumber(s, s + value->size(), out);
    }
};

bool StyleHides(const std::string* style) {
    if (!style) {
        return false;
    }
    std::string compact;
    compact.reserve(style->size());
    for (char ch : *style) {
        if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {
            compact.push_back(ch);
        }
    }
    return compact.find("display:none") != std::string::npos ||
           compact.find("visibility:hidden") != std::string::npos;
}

bool Hidden(const Attrs& attrs) {
    const std::string* display = attrs.Get("display");
    const std::string* visibility = attrs.Get("visibility");
    if ((display && *display == "none") || (visibility && *visibility == "hidden")) {
        return true;
    }
    return StyleHides(attrs.Get("style"));
}

Matrix ParseTransform(const std::string& text) {
    Matrix m;
    const char* s = text.c_str();
    const char* end = s + text.size();
    while (s < end) {
        SkipSpace(s, end);
        if (s >= end) {
            break;
        }
        const char* name = s;
        while (s < end && ((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z'))) {
            ++s;
        }
        std::string fn(name, s);
        SkipSpace(s, end);
        if (s >= end || *s != '(') {
            break;
        }
        ++s;
        double num[6] = {};
        int count = 0;
        while (count < 6 && ReadNumber(s, end, num[count])) {
            ++count;
        }
        SkipSpace(s, end);
        if (s < end && *s == ')') {
            ++s;
        }
        Matrix t;
        if (fn == "matrix" && count == 6) {
            t.a = num[0];
            t.b = num[1];
            t.c = num[2];
            t.d = num[3];
            t.e = num[4];
            t.f = num[5];
        } else if (fn == "translate" && count >= 1) {
            t = Translated(num[0], count > 1 ? num[1] : 0);
        } else if (fn == "scale" && count >= 1) {
            t = Scaled(num[0], count > 1 ? num[1] : num[0]);
        } else if (fn == "rotate" && count >= 1) {
            t = Rotated(num[0]);
            if (count >= 3) {
                t = Mul(Mul(Translated(num[1], num[2]), t), Translated(-num[1], -num[2]));
            }
        } else if (fn == "skewX" && count >= 1) {
            t.c = std::tan(num[0] * kPi / 180.0);
        } else if (fn == "skewY" && count >= 1) {
            t.b = std::tan(num[0] * kPi / 180.0);
        }
        m = Mul(m, t);
    }
    return m;
}

struct Builder {
    Matrix matrix;
    double tol = 0.5;
    std::vector<SvgStroke>* strokes = nullptr;
    SvgStroke current;
    size_t points = 0;

    void Add(double x, double y) {
        if (points > 500000 || current.points.size() > 20000) {
            return;
        }
        double X = matrix.a * x + matrix.c * y + matrix.e;
        double Y = matrix.b * x + matrix.d * y + matrix.f;
        if (!current.points.empty()) {
            const SvgPoint& last = current.points.back();
            if (std::fabs(last.x - X) < 1e-4 && std::fabs(last.y - Y) < 1e-4) {
                return;
            }
        }
        current.points.push_back(SvgPoint{static_cast<float>(X), static_cast<float>(Y)});
        ++points;
    }

    void End(bool close) {
        if (current.points.size() >= 2) {
            if (close) {
                const SvgPoint& first = current.points.front();
                const SvgPoint& last = current.points.back();
                if (std::fabs(first.x - last.x) > 1e-3 || std::fabs(first.y - last.y) > 1e-3) {
                    current.points.push_back(first);
                }
            }
            strokes->push_back(std::move(current));
        }
        current.points.clear();
    }

    void Cubic(double x0, double y0, double x1, double y1, double x2, double y2, double x3, double y3, int depth) {
        double dx = x3 - x0;
        double dy = y3 - y0;
        double len = std::hypot(dx, dy);
        double d1;
        double d2;
        if (len < 1e-9) {
            d1 = std::hypot(x1 - x0, y1 - y0);
            d2 = std::hypot(x2 - x0, y2 - y0);
        } else {
            d1 = std::fabs((x1 - x0) * dy - (y1 - y0) * dx) / len;
            d2 = std::fabs((x2 - x0) * dy - (y2 - y0) * dx) / len;
        }
        if ((d1 <= tol && d2 <= tol) || depth > 12) {
            Add(x3, y3);
            return;
        }
        double x01 = (x0 + x1) * 0.5, y01 = (y0 + y1) * 0.5;
        double x12 = (x1 + x2) * 0.5, y12 = (y1 + y2) * 0.5;
        double x23 = (x2 + x3) * 0.5, y23 = (y2 + y3) * 0.5;
        double x012 = (x01 + x12) * 0.5, y012 = (y01 + y12) * 0.5;
        double x123 = (x12 + x23) * 0.5, y123 = (y12 + y23) * 0.5;
        double xm = (x012 + x123) * 0.5, ym = (y012 + y123) * 0.5;
        Cubic(x0, y0, x01, y01, x012, y012, xm, ym, depth + 1);
        Cubic(xm, ym, x123, y123, x23, y23, x3, y3, depth + 1);
    }

    void Arc(double x1, double y1, double rx, double ry, double phiDeg, bool large, bool sweep, double x2, double y2) {
        if (std::hypot(x2 - x1, y2 - y1) < 1e-9) {
            return;
        }
        rx = std::fabs(rx);
        ry = std::fabs(ry);
        if (rx < 1e-9 || ry < 1e-9) {
            Add(x2, y2);
            return;
        }
        double phi = phiDeg * kPi / 180.0;
        double co = std::cos(phi);
        double si = std::sin(phi);
        double dx = (x1 - x2) * 0.5;
        double dy = (y1 - y2) * 0.5;
        double x1p = co * dx + si * dy;
        double y1p = -si * dx + co * dy;
        double rx2 = rx * rx;
        double ry2 = ry * ry;
        double lam = (x1p * x1p) / rx2 + (y1p * y1p) / ry2;
        if (lam > 1) {
            double grow = std::sqrt(lam);
            rx *= grow;
            ry *= grow;
            rx2 = rx * rx;
            ry2 = ry * ry;
        }
        double num = rx2 * ry2 - rx2 * y1p * y1p - ry2 * x1p * x1p;
        double den = rx2 * y1p * y1p + ry2 * x1p * x1p;
        double coef = std::sqrt(std::max(0.0, num / den));
        if (large == sweep) {
            coef = -coef;
        }
        double cxp = coef * rx * y1p / ry;
        double cyp = coef * -ry * x1p / rx;
        double cx = co * cxp - si * cyp + (x1 + x2) * 0.5;
        double cy = si * cxp + co * cyp + (y1 + y2) * 0.5;
        auto ang = [](double ux, double uy, double vx, double vy) {
            double dot = ux * vx + uy * vy;
            double len = std::hypot(ux, uy) * std::hypot(vx, vy);
            double angle = 0;
            if (len > 1e-12) {
                angle = std::acos(std::max(-1.0, std::min(1.0, dot / len)));
            }
            if (ux * vy - uy * vx < 0) {
                angle = -angle;
            }
            return angle;
        };
        double theta = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry);
        double delta = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry);
        if (!sweep && delta > 0) {
            delta -= 2 * kPi;
        } else if (sweep && delta < 0) {
            delta += 2 * kPi;
        }
        double radius = std::max(rx, ry);
        double step = 0.4;
        if (radius > tol && tol > 0) {
            step = 2 * std::acos(std::max(-1.0, std::min(1.0, 1 - tol / radius)));
        }
        if (step < 0.04) step = 0.04;
        if (step > 0.6) step = 0.6;
        int n = static_cast<int>(std::ceil(std::fabs(delta) / step));
        if (n < 1) n = 1;
        if (n > 720) n = 720;
        for (int i = 1; i <= n; ++i) {
            double t = theta + delta * (static_cast<double>(i) / n);
            double x = co * rx * std::cos(t) - si * ry * std::sin(t) + cx;
            double y = si * rx * std::cos(t) + co * ry * std::sin(t) + cy;
            Add(x, y);
        }
    }
};

enum class CurveKind { None, Cubic, Quad };

void TracePath(const std::string& data, Builder& pen) {
    const char* s = data.c_str();
    const char* end = s + data.size();
    double cx = 0, cy = 0, sx = 0, sy = 0, ctrlx = 0, ctrly = 0;
    CurveKind curve = CurveKind::None;
    char command = 0;

    auto absPair = [&](double& x, double& y, bool rel) {
        if (rel) {
            x += cx;
            y += cy;
        }
    };

    while (s < end) {
        SkipSpace(s, end);
        if (s >= end) {
            break;
        }
        if ((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z')) {
            command = *s++;
        } else if (!command) {
            break;
        }
        bool rel = command >= 'a' && command <= 'z';
        char op = rel ? static_cast<char>(command - 32) : command;
        if (op == 'M') {
            double x = 0, y = 0;
            if (!ReadNumber(s, end, x) || !ReadNumber(s, end, y)) {
                break;
            }
            absPair(x, y, rel);
            pen.End(false);
            cx = sx = x;
            cy = sy = y;
            pen.Add(x, y);
            curve = CurveKind::None;
            while (ReadNumber(s, end, x) && ReadNumber(s, end, y)) {
                absPair(x, y, rel);
                cx = x;
                cy = y;
                pen.Add(x, y);
            }
        } else if (op == 'L') {
            double x = 0, y = 0;
            if (!ReadNumber(s, end, x) || !ReadNumber(s, end, y)) {
                break;
            }
            do {
                absPair(x, y, rel);
                cx = x;
                cy = y;
                pen.Add(x, y);
                curve = CurveKind::None;
            } while (ReadNumber(s, end, x) && ReadNumber(s, end, y));
        } else if (op == 'H') {
            double x = 0;
            if (!ReadNumber(s, end, x)) {
                break;
            }
            do {
                if (rel) x += cx;
                cx = x;
                pen.Add(cx, cy);
                curve = CurveKind::None;
            } while (ReadNumber(s, end, x));
        } else if (op == 'V') {
            double y = 0;
            if (!ReadNumber(s, end, y)) {
                break;
            }
            do {
                if (rel) y += cy;
                cy = y;
                pen.Add(cx, cy);
                curve = CurveKind::None;
            } while (ReadNumber(s, end, y));
        } else if (op == 'C') {
            double x1, y1, x2, y2, x, y;
            if (!ReadNumber(s, end, x1)) break;
            do {
                if (!ReadNumber(s, end, y1) || !ReadNumber(s, end, x2) || !ReadNumber(s, end, y2) ||
                    !ReadNumber(s, end, x) || !ReadNumber(s, end, y)) {
                    s = end;
                    break;
                }
                double ox = cx, oy = cy;
                if (rel) {
                    x1 += ox; y1 += oy; x2 += ox; y2 += oy; x += ox; y += oy;
                }
                pen.Cubic(ox, oy, x1, y1, x2, y2, x, y, 0);
                cx = x;
                cy = y;
                ctrlx = x2;
                ctrly = y2;
                curve = CurveKind::Cubic;
            } while (ReadNumber(s, end, x1));
        } else if (op == 'S') {
            double x2, y2, x, y;
            if (!ReadNumber(s, end, x2)) break;
            do {
                if (!ReadNumber(s, end, y2) || !ReadNumber(s, end, x) || !ReadNumber(s, end, y)) {
                    s = end;
                    break;
                }
                double ox = cx, oy = cy;
                double x1 = curve == CurveKind::Cubic ? 2 * ox - ctrlx : ox;
                double y1 = curve == CurveKind::Cubic ? 2 * oy - ctrly : oy;
                if (rel) {
                    x2 += ox; y2 += oy; x += ox; y += oy;
                }
                pen.Cubic(ox, oy, x1, y1, x2, y2, x, y, 0);
                cx = x;
                cy = y;
                ctrlx = x2;
                ctrly = y2;
                curve = CurveKind::Cubic;
            } while (ReadNumber(s, end, x2));
        } else if (op == 'Q') {
            double x1, y1, x, y;
            if (!ReadNumber(s, end, x1)) break;
            do {
                if (!ReadNumber(s, end, y1) || !ReadNumber(s, end, x) || !ReadNumber(s, end, y)) {
                    s = end;
                    break;
                }
                double ox = cx, oy = cy;
                if (rel) {
                    x1 += ox; y1 += oy; x += ox; y += oy;
                }
                double c1x = ox + (x1 - ox) * (2.0 / 3.0);
                double c1y = oy + (y1 - oy) * (2.0 / 3.0);
                double c2x = x + (x1 - x) * (2.0 / 3.0);
                double c2y = y + (y1 - y) * (2.0 / 3.0);
                pen.Cubic(ox, oy, c1x, c1y, c2x, c2y, x, y, 0);
                cx = x;
                cy = y;
                ctrlx = x1;
                ctrly = y1;
                curve = CurveKind::Quad;
            } while (ReadNumber(s, end, x1));
        } else if (op == 'T') {
            double x, y;
            if (!ReadNumber(s, end, x)) break;
            do {
                if (!ReadNumber(s, end, y)) {
                    s = end;
                    break;
                }
                double ox = cx, oy = cy;
                double x1 = curve == CurveKind::Quad ? 2 * ox - ctrlx : ox;
                double y1 = curve == CurveKind::Quad ? 2 * oy - ctrly : oy;
                if (rel) {
                    x += ox;
                    y += oy;
                }
                double c1x = ox + (x1 - ox) * (2.0 / 3.0);
                double c1y = oy + (y1 - oy) * (2.0 / 3.0);
                double c2x = x + (x1 - x) * (2.0 / 3.0);
                double c2y = y + (y1 - y) * (2.0 / 3.0);
                pen.Cubic(ox, oy, c1x, c1y, c2x, c2y, x, y, 0);
                cx = x;
                cy = y;
                ctrlx = x1;
                ctrly = y1;
                curve = CurveKind::Quad;
            } while (ReadNumber(s, end, x));
        } else if (op == 'A') {
            double rx, ry, angle, x, y;
            bool large = false, sweep = false;
            if (!ReadNumber(s, end, rx)) break;
            do {
                if (!ReadNumber(s, end, ry) || !ReadNumber(s, end, angle) || !ReadFlag(s, end, large) ||
                    !ReadFlag(s, end, sweep) || !ReadNumber(s, end, x) || !ReadNumber(s, end, y)) {
                    s = end;
                    break;
                }
                double ox = cx, oy = cy;
                if (rel) {
                    x += ox;
                    y += oy;
                }
                pen.Arc(ox, oy, rx, ry, angle, large, sweep, x, y);
                cx = x;
                cy = y;
                curve = CurveKind::None;
            } while (ReadNumber(s, end, rx));
        } else if (op == 'Z') {
            pen.Add(sx, sy);
            pen.End(false);
            cx = sx;
            cy = sy;
            curve = CurveKind::None;
        } else {
            break;
        }
    }
    pen.End(false);
}

void AddEllipse(Builder& pen, double cx, double cy, double rx, double ry) {
    if (rx <= 0 || ry <= 0) {
        return;
    }
    double radius = std::max(rx, ry);
    double step = 0.45;
    if (radius > pen.tol && pen.tol > 0) {
        step = 2 * std::acos(std::max(-1.0, std::min(1.0, 1 - pen.tol / radius)));
    }
    if (step < 0.04) step = 0.04;
    if (step > 0.5) step = 0.5;
    int n = static_cast<int>(std::ceil((2 * kPi) / step));
    if (n < 12) n = 12;
    if (n > 720) n = 720;
    for (int i = 0; i < n; ++i) {
        double a = 2 * kPi * i / n;
        pen.Add(cx + rx * std::cos(a), cy + ry * std::sin(a));
    }
    pen.End(true);
}

void AddPoints(Builder& pen, const std::string& text, bool close) {
    const char* s = text.c_str();
    const char* end = s + text.size();
    double x = 0, y = 0;
    while (ReadNumber(s, end, x) && ReadNumber(s, end, y)) {
        pen.Add(x, y);
    }
    pen.End(close);
}

bool IsContainer(const std::string& name) {
    return name == "g" || name == "svg" || name == "a" || name == "symbol";
}

bool IsHiddenContainer(const std::string& name) {
    return name == "defs" || name == "symbol" || name == "clipPath" || name == "mask" ||
           name == "pattern" || name == "marker" || name == "metadata";
}

struct Frame {
    Matrix matrix;
    int restoreHide = 0;
};

void Grow(double& minX, double& minY, double& maxX, double& maxY, bool& any, double x, double y) {
    if (!any) {
        minX = maxX = x;
        minY = maxY = y;
        any = true;
        return;
    }
    minX = std::min(minX, x);
    minY = std::min(minY, y);
    maxX = std::max(maxX, x);
    maxY = std::max(maxY, y);
}

void TransformBox(const Matrix& m, double x, double y, double w, double h,
                  double& minX, double& minY, double& maxX, double& maxY, bool& any) {
    double xs[2] = {x, x + w};
    double ys[2] = {y, y + h};
    for (double px : xs) {
        for (double py : ys) {
            Grow(minX, minY, maxX, maxY, any, m.a * px + m.c * py + m.e, m.b * px + m.d * py + m.f);
        }
    }
}

std::string ReadName(const char*& s, const char* end) {
    const char* start = s;
    while (s < end && *s != '>' && *s != '/' && *s != ' ' && *s != '\t' && *s != '\n' && *s != '\r') {
        ++s;
    }
    return LocalName(std::string(start, s));
}

Attrs ReadAttrs(const char*& s, const char* end, bool& selfClose) {
    Attrs attrs;
    selfClose = false;
    while (s < end && *s != '>') {
        SkipSpace(s, end);
        if (s >= end || *s == '>') {
            break;
        }
        if (*s == '/') {
            selfClose = true;
            ++s;
            continue;
        }
        const char* name = s;
        while (s < end && *s != '=' && *s != '>' && *s != '/' && *s != ' ' && *s != '\t' && *s != '\n' && *s != '\r') {
            ++s;
        }
        std::string key = LocalName(std::string(name, s));
        SkipSpace(s, end);
        if (s >= end || *s != '=') {
            continue;
        }
        ++s;
        SkipSpace(s, end);
        if (s >= end) {
            break;
        }
        char quote = 0;
        if (*s == '"' || *s == '\'') {
            quote = *s++;
        }
        const char* value = s;
        if (quote) {
            while (s < end && *s != quote) {
                ++s;
            }
        } else {
            while (s < end && *s != ' ' && *s != '\t' && *s != '\n' && *s != '\r' && *s != '>' && *s != '/') {
                ++s;
            }
        }
        attrs.items.push_back({key, DecodeEntities(std::string(value, s))});
        if (quote && s < end && *s == quote) {
            ++s;
        }
    }
    if (s < end && *s == '>') {
        ++s;
    }
    return attrs;
}

void DrawElement(const std::string& name, const Attrs& attrs, Builder& pen) {
    if (name == "path") {
        const std::string* d = attrs.Get("d");
        if (d && !d->empty()) {
            TracePath(*d, pen);
        }
    } else if (name == "line") {
        double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        attrs.Number("x1", x1);
        attrs.Number("y1", y1);
        attrs.Number("x2", x2);
        attrs.Number("y2", y2);
        pen.Add(x1, y1);
        pen.Add(x2, y2);
        pen.End(false);
    } else if (name == "rect") {
        double x = 0, y = 0, w = 0, h = 0;
        attrs.Number("x", x);
        attrs.Number("y", y);
        attrs.Number("width", w);
        attrs.Number("height", h);
        if (w > 0 && h > 0) {
            pen.Add(x, y);
            pen.Add(x + w, y);
            pen.Add(x + w, y + h);
            pen.Add(x, y + h);
            pen.End(true);
        }
    } else if (name == "circle") {
        double cx = 0, cy = 0, r = 0;
        attrs.Number("cx", cx);
        attrs.Number("cy", cy);
        attrs.Number("r", r);
        AddEllipse(pen, cx, cy, r, r);
    } else if (name == "ellipse") {
        double cx = 0, cy = 0, rx = 0, ry = 0;
        attrs.Number("cx", cx);
        attrs.Number("cy", cy);
        attrs.Number("rx", rx);
        attrs.Number("ry", ry);
        AddEllipse(pen, cx, cy, rx, ry);
    } else if (name == "polyline" || name == "polygon") {
        const std::string* points = attrs.Get("points");
        if (points) {
            AddPoints(pen, *points, name == "polygon");
        }
    }
}

bool LoadFile(const wchar_t* path, std::string& text, std::wstring& error) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = L"That file could not be opened.";
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 20 * 1024 * 1024) {
        CloseHandle(file);
        error = L"That SVG is too large.";
        return false;
    }
    std::string bytes(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    BOOL ok = bytes.empty() || ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr);
    CloseHandle(file);
    if (!ok) {
        error = L"That file could not be opened.";
        return false;
    }
    bytes.resize(read);
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF) {
        bytes.erase(0, 3);
    } else if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF &&
               static_cast<unsigned char>(bytes[1]) == 0xFE) {
        std::wstring wide(reinterpret_cast<const wchar_t*>(bytes.data() + 2), (bytes.size() - 2) / 2);
        int need = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
        text.assign(static_cast<size_t>(need), '\0');
        if (need > 0) {
            WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), text.data(), need, nullptr, nullptr);
        }
        return true;
    }
    text.swap(bytes);
    return true;
}

double UserLength(const std::string& text, bool& ok) {
    ok = false;
    const char* s = text.c_str();
    const char* end = s + text.size();
    double n = 0;
    if (!ReadNumber(s, end, n)) {
        return 0;
    }
    SkipSpace(s, end);
    std::string unit;
    while (s < end && ((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z'))) {
        unit.push_back(*s >= 'A' && *s <= 'Z' ? static_cast<char>(*s - 'A' + 'a') : *s);
        ++s;
    }
    if (unit.empty() || unit == "mm") {
        ok = true;
        return n;
    }
    if (unit == "cm") {
        ok = true;
        return n * 10.0;
    }
    if (unit == "in") {
        ok = true;
        return n * 25.4;
    }
    if (unit == "pt") {
        ok = true;
        return n * 25.4 / 72.0;
    }
    if (unit == "pc") {
        ok = true;
        return n * 25.4 / 6.0;
    }
    if (unit == "px") {
        ok = true;
        return n * 25.4 / 96.0;
    }
    if (unit == "q") {
        ok = true;
        return n * 0.25;
    }
    return 0;
}

double LengthToMm(const std::string& text, bool& ok) {
    const double n = UserLength(text, ok);
    if (!ok || n <= 0) {
        ok = false;
        return 0;
    }
    return n;
}

// A nested <svg> draws its viewBox into the x/y/width/height rectangle
Matrix SvgViewport(const Attrs& attrs) {
    double x = 0;
    double y = 0;
    bool has = false;
    if (const std::string* value = attrs.Get("x")) {
        x = UserLength(*value, has);
        if (!has) x = 0;
    }
    if (const std::string* value = attrs.Get("y")) {
        y = UserLength(*value, has);
        if (!has) y = 0;
    }
    double vx = 0, vy = 0, vw = 0, vh = 0;
    bool hasBox = false;
    if (const std::string* box = attrs.Get("viewBox")) {
        const char* b = box->c_str();
        const char* bend = b + box->size();
        hasBox = ReadNumber(b, bend, vx) && ReadNumber(b, bend, vy) &&
                 ReadNumber(b, bend, vw) && ReadNumber(b, bend, vh) && vw > 0 && vh > 0;
    }
    if (!hasBox) {
        return Translated(x, y);
    }
    double w = 0, h = 0;
    bool gotW = false, gotH = false;
    if (const std::string* value = attrs.Get("width")) {
        w = UserLength(*value, gotW);
    }
    if (const std::string* value = attrs.Get("height")) {
        h = UserLength(*value, gotH);
    }
    if (!gotW || w <= 0) w = vw;
    if (!gotH || h <= 0) h = vh;

    bool none = false;
    bool slice = false;
    std::string align = "xMidYMid";
    if (const std::string* par = attrs.Get("preserveAspectRatio")) {
        none = par->find("none") != std::string::npos;
        slice = par->find("slice") != std::string::npos;
        const size_t start = par->find_first_not_of(" \t\r\n");
        if (start != std::string::npos) {
            const size_t stop = par->find_first_of(" \t\r\n", start);
            const std::string token = par->substr(start, stop == std::string::npos ? std::string::npos : stop - start);
            if (token != "none") {
                align = token;
            }
        }
    }
    double sx = w / vw;
    double sy = h / vh;
    double ox = 0;
    double oy = 0;
    if (!none) {
        const double fit = slice ? std::max(sx, sy) : std::min(sx, sy);
        sx = sy = fit;
        const double extraX = w - vw * sx;
        const double extraY = h - vh * sy;
        if (align.find("xMax") != std::string::npos) ox = extraX;
        else if (align.find("xMin") == std::string::npos) ox = extraX * 0.5;
        if (align.find("YMax") != std::string::npos) oy = extraY;
        else if (align.find("YMin") == std::string::npos) oy = extraY * 0.5;
    }
    Matrix placed = Scaled(sx, sy);
    placed.e = x + ox - vx * sx;
    placed.f = y + oy - vy * sy;
    return placed;
}

}  // namespace

SvgTrace TraceSvgFile(const wchar_t* path, double toleranceMm, std::wstring& error) {
    SvgTrace trace;
    std::string text;
    if (!LoadFile(path, text, error)) {
        return trace;
    }
    // Finest useful error is the 0.4 mm pen. The rough end is 32 mm
    if (!(toleranceMm >= 0.4)) toleranceMm = 0.4;
    if (toleranceMm > 32.0) toleranceMm = 32.0;

    Builder pen;
    pen.strokes = &trace.strokes;
    double mmPerUnit = 1;
    double baseTol = toleranceMm;
    std::vector<Frame> stack(1);
    int hide = 0;
    bool sawRoot = false;
    bool sawView = false;
    double viewMinX = 0, viewMinY = 0, viewMaxX = 0, viewMaxY = 0;

    const char* s = text.c_str();
    const char* end = s + text.size();
    while (s < end) {
        const char* lt = static_cast<const char*>(std::memchr(s, '<', static_cast<size_t>(end - s)));
        if (!lt) {
            break;
        }
        s = lt + 1;
        if (s >= end) {
            break;
        }
        if (*s == '!') {
            if (s + 2 < end && s[1] == '-' && s[2] == '-') {
                const char* stop = std::strstr(s + 3, "-->");
                s = stop ? stop + 3 : end;
            } else if (s + 7 < end && std::memcmp(s, "![CDATA[", 8) == 0) {
                const char* stop = std::strstr(s + 8, "]]>");
                s = stop ? stop + 3 : end;
            } else {
                const char* stop = static_cast<const char*>(std::memchr(s, '>', static_cast<size_t>(end - s)));
                s = stop ? stop + 1 : end;
            }
            continue;
        }
        if (*s == '?') {
            const char* stop = static_cast<const char*>(std::memchr(s, '>', static_cast<size_t>(end - s)));
            s = stop ? stop + 1 : end;
            continue;
        }
        bool closing = false;
        if (*s == '/') {
            closing = true;
            ++s;
        }
        std::string name = ReadName(s, end);
        if (closing) {
            const char* stop = static_cast<const char*>(std::memchr(s, '>', static_cast<size_t>(end - s)));
            s = stop ? stop + 1 : end;
            if (IsContainer(name) || IsHiddenContainer(name)) {
                if (stack.size() > 1) {
                    hide = stack.back().restoreHide;
                    stack.pop_back();
                }
            }
            continue;
        }
        bool selfClose = false;
        Attrs attrs = ReadAttrs(s, end, selfClose);
        Matrix local;
        if (const std::string* transform = attrs.Get("transform")) {
            local = ParseTransform(*transform);
        }
        if (name == "svg" && sawRoot) {
            local = Mul(local, SvgViewport(attrs));
        }
        Matrix here = Mul(stack.back().matrix, local);
        if (name == "svg" && !sawRoot) {
            sawRoot = true;
            double vx = 0, vy = 0, vw = 0, vh = 0;
            const std::string* box = attrs.Get("viewBox");
            bool parsed = false;
            if (box) {
                const char* b = box->c_str();
                const char* bend = b + box->size();
                parsed = ReadNumber(b, bend, vx) && ReadNumber(b, bend, vy) &&
                         ReadNumber(b, bend, vw) && ReadNumber(b, bend, vh) && vw > 0 && vh > 0;
            }
            if (parsed) {
                TransformBox(here, vx, vy, vw, vh, viewMinX, viewMinY, viewMaxX, viewMaxY, sawView);
                double lengthMm = 0;
                bool got = false;
                if (const std::string* width = attrs.Get("width")) {
                    lengthMm = LengthToMm(*width, got);
                }
                if (got && vw > 0) {
                    mmPerUnit = lengthMm / vw;
                } else if (const std::string* height = attrs.Get("height")) {
                    lengthMm = LengthToMm(*height, got);
                    if (got && vh > 0) {
                        mmPerUnit = lengthMm / vh;
                    }
                }
            }
            if (mmPerUnit < 1e-9) {
                mmPerUnit = 1;
            }
            baseTol = toleranceMm / mmPerUnit;
        }
        if ((IsContainer(name) || IsHiddenContainer(name)) && !selfClose) {
            int extra = (Hidden(attrs) || IsHiddenContainer(name)) ? 1 : 0;
            stack.push_back(Frame{here, hide});
            hide += extra;
            continue;
        }
        if (hide > 0 || Hidden(attrs)) {
            continue;
        }
        pen.matrix = here;
        double scale = std::hypot(here.a, here.b);
        if (scale < 1e-6) scale = 1;
        pen.tol = baseTol / scale;
        DrawElement(name, attrs, pen);
    }

    if (trace.strokes.empty()) {
        error = L"That SVG has no paths to trace.";
        return trace;
    }
    trace.mmPerUnit = mmPerUnit < 1e-9 ? 1.0 : mmPerUnit;
    bool any = false;
    if (sawView) {
        trace.minX = viewMinX;
        trace.minY = viewMinY;
        trace.maxX = viewMaxX;
        trace.maxY = viewMaxY;
        any = true;
    }
    for (const SvgStroke& stroke : trace.strokes) {
        for (const SvgPoint& point : stroke.points) {
            Grow(trace.minX, trace.minY, trace.maxX, trace.maxY, any, point.x, point.y);
        }
    }
    trace.hasView = any;
    return trace;
}
