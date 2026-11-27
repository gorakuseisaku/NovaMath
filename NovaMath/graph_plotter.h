#pragma once
#include <vector>
#include <fstream>
#include <cmath>
#include <algorithm>
#include <cstdint>

struct Color {
    uint8_t r, g, b;
};

class GraphPlotter {
    int width, height;
    std::vector<Color> pixels;

    void setPixel(int x, int y, Color c) {
        if (x >= 0 && x < width && y >= 0 && y < height) {
            pixels[y * width + x] = c;
        }
    }

    // ブレゼンハムのアルゴリズム（急な傾きの曲線も途切れずに滑らかに結ぶ）
    void drawLine(int x0, int y0, int x1, int y1, Color c) {
        int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        while (true) {
            setPixel(x0, y0, c);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

public:
    GraphPlotter(int w = 800, int h = 600)
        : width(w), height(h), pixels(w* h, { 255, 255, 255 }) {
    } // 白背景

// 座標軸（X軸・Y軸とグリッド線）を描画
    void drawAxes(double xMin, double xMax, double yMin, double yMax) {
        auto toPxX = [&](double x) { return static_cast<int>((x - xMin) / (xMax - xMin) * (width - 1)); };
        auto toPxY = [&](double y) { return static_cast<int>((1.0 - (y - yMin) / (yMax - yMin)) * (height - 1)); };

        // グリッド線（薄いグレー）
        Color gridColor{ 230, 230, 230 };
        for (int gx = static_cast<int>(std::ceil(xMin)); gx <= static_cast<int>(std::floor(xMax)); ++gx) {
            int px = toPxX(gx);
            drawLine(px, 0, px, height - 1, gridColor);
        }
        for (int gy = static_cast<int>(std::ceil(yMin)); gy <= static_cast<int>(std::floor(yMax)); ++gy) {
            int py = toPxY(gy);
            drawLine(0, py, width - 1, py, gridColor);
        }

        // X軸 (y = 0) と Y軸 (x = 0)（黒）
        Color axisColor{ 40, 40, 40 };
        if (yMin <= 0.0 && yMax >= 0.0) {
            int py0 = toPxY(0.0);
            drawLine(0, py0, width - 1, py0, axisColor);
        }
        if (xMin <= 0.0 && xMax >= 0.0) {
            int px0 = toPxX(0.0);
            drawLine(px0, 0, px0, height - 1, axisColor);
        }
    }

    // VMで評価した関数値配列 ys をグラフにプロット
    void plotCurve(const std::vector<double>& ys, double yMin, double yMax, Color c) {
        auto toPxY = [&](double y) {
            return static_cast<int>((1.0 - (y - yMin) / (yMax - yMin)) * (height - 1));
            };

        int prevPx = 0;
        int prevPy = 0;
        bool hasPrev = false;

        for (int px = 0; px < static_cast<int>(ys.size()) && px < width; ++px) {
            double y = ys[px];
            // NaN や Inf、画面外への極端な発散（tan(x)など）は線を切る
            if (!std::isfinite(y) || y < yMin - (yMax - yMin) || y > yMax + (yMax - yMin)) {
                hasPrev = false;
                continue;
            }
            int py = toPxY(y);
            if (hasPrev) {
                drawLine(prevPx, prevPy, px, py, c);
                drawLine(prevPx, prevPy + 1, px, py + 1, c); // 少し太くして視認性アップ
            }
            prevPx = px;
            prevPy = py;
            hasPrev = true;
        }
    }

    // PPM形式で高速保存（ヘッダ1行＋バイナリ一括書き出しで1ms未満）
    void saveSVG(const std::string& filename, const std::vector<double>& f_ys,
        double xMin, double xMax, double yMin, double yMax, int w = 800, int h = 600) {
        std::ofstream ofs(filename + ".html");
        auto toX = [&](double x) { return (x - xMin) / (xMax - xMin) * w; };
        auto toY = [&](double y) { return (1.0 - (y - yMin) / (yMax - yMin)) * h; };
        ofs << "<!DOCTYPE html><html><body style='margin:20px;background:#f5f5f5'>\n";
        ofs << "<svg width='" << w << "' height='" << h << "' style='background:#fff;border:1px solid #ccc'>\n";

        // X軸・Y軸
        if (yMin <= 0 && yMax >= 0)
            ofs << "<line x1='0' y1='" << toY(0) << "' x2='" << w << "' y2='" << toY(0) << "' stroke='#333' stroke-width='1.5'/>\n";
        if (xMin <= 0 && xMax >= 0)
            ofs << "<line x1='" << toX(0) << "' y1='0' x2='" << toX(0) << "' y2='" << h << "' stroke='#333' stroke-width='1.5'/>\n";

        // 曲線を描画するラムダ
        auto writeCurve = [&](const std::vector<double>& ys, const char* color) {
            ofs << "<polyline fill='none' stroke='" << color << "' stroke-width='2.5' points='";
            for (size_t i = 0; i < ys.size(); ++i) {
                if (!std::isfinite(ys[i]) || ys[i] < yMin - (yMax - yMin) || ys[i] > yMax + (yMax - yMin)) continue;
                double x = xMin + (xMax - xMin) * i / (ys.size() - 1);
                ofs << toX(x) << "," << toY(ys[i]) << " ";
            }
            ofs << "'/>\n";
            };

        writeCurve(f_ys, "#0066ff");  // 元の関数（青）
        ofs << "</svg></body></html>\n";
    }

};
