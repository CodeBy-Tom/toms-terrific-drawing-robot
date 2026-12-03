#pragma once

#include <string>
#include <vector>

struct SvgPoint {
    float x = 0;
    float y = 0;
};

struct SvgStroke {
    std::vector<SvgPoint> points;
};

struct SvgTrace {
    std::vector<SvgStroke> strokes;
    double minX = 0;
    double minY = 0;
    double maxX = 0;
    double maxY = 0;
    bool hasView = false;
    double mmPerUnit = 1;
};

// toleranceMm is how far a curve may stray from the pen stroke. SVG coordinates are millimeters unless the file gives a unit
SvgTrace TraceSvgFile(const wchar_t* path, double toleranceMm, std::wstring& error);
