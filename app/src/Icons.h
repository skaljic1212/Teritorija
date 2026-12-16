#pragma once
// Building icons as polygons around (0,0) with radius 1 (scaled when drawn).
// Shared by the map (GameCanvas) and the shop cards (BuildBar).
#include <gui/Shape.h>
#include <cmath>

namespace icons
{
// City: a house with a pitched roof, a chimney and a door (windows drawn on top, see drawDetails)
inline void createHouse(gui::Shape& s, float lw)
{
    gui::Point p[] = {{-0.72, 1}, {-0.72, -0.12}, {-1, -0.12}, {0, -1}, {0.42, -0.62}, {0.42, -0.9}, {0.64, -0.9},
                      {0.64, -0.42}, {1, -0.12}, {0.72, -0.12}, {0.72, 1}, {0.2, 1}, {0.2, 0.38}, {-0.2, 0.38}, {-0.2, 1}};
    s.createPolygon(p, 15, lw);
}
// Factory: hall with a saw-tooth roof and a tall chimney
inline void createFactory(gui::Shape& s, float lw)
{
    gui::Point p[] = {{-1, 1}, {-1, -0.1}, {-0.55, -0.5}, {-0.55, -0.1}, {-0.1, -0.5}, {-0.1, -0.1}, {0.42, -0.1},
                      {0.42, -1}, {0.74, -1}, {0.74, -0.1}, {1, -0.1}, {1, 1}};
    s.createPolygon(p, 12, lw);
}
// Shield: heater shield with a curved bottom and a notched top
inline void createShield(gui::Shape& s, float lw)
{
    gui::Point p[] = {{-0.85, -1}, {0, -0.82}, {0.85, -1}, {0.85, 0.05}, {0.72, 0.45}, {0.42, 0.76}, {0, 1},
                      {-0.42, 0.76}, {-0.72, 0.45}, {-0.85, 0.05}};
    s.createPolygon(p, 10, lw);
}
// the cross drawn on top of the shield
inline void drawShieldCross(const gui::Point& c, double r, td::ColorID color, float lw)
{
    gui::Shape::drawLine(gui::Point(c.x, c.y - 0.62 * r), gui::Point(c.x, c.y + 0.7 * r), color, lw);
    gui::Shape::drawLine(gui::Point(c.x - 0.55 * r, c.y - 0.15 * r), gui::Point(c.x + 0.55 * r, c.y - 0.15 * r), color, lw);
}
// small dark windows on the house / factory (r = icon radius)
inline void drawHouseWindows(const gui::Point& c, double r, td::ColorID color)
{
    gui::Shape::drawRect(gui::Rect(c.x - 0.55 * r, c.y + 0.08 * r, c.x - 0.3 * r, c.y + 0.33 * r), color);
    gui::Shape::drawRect(gui::Rect(c.x + 0.3 * r, c.y + 0.08 * r, c.x + 0.55 * r, c.y + 0.33 * r), color);
}
inline void drawFactoryWindows(const gui::Point& c, double r, td::ColorID color)
{
    for (int i = 0; i < 3; ++i)
    {
        double x = c.x + (-0.75 + i * 0.55) * r;
        gui::Shape::drawRect(gui::Rect(x, c.y + 0.25 * r, x + 0.32 * r, c.y + 0.55 * r), color);
    }
}
// Sword with the tip up, turned by `angle` (radians, clockwise on the screen)
inline void createSword(gui::Shape& s, float lw, double angle)
{
    const double P[][2] = {{0, -1}, {0.14, -0.78}, {0.14, 0.34}, {0.46, 0.34}, {0.46, 0.52}, {0.1, 0.52}, {0.1, 0.8}, {0.18, 0.88}, {0.18, 1},
                           {-0.18, 1}, {-0.18, 0.88}, {-0.1, 0.8}, {-0.1, 0.52}, {-0.46, 0.52}, {-0.46, 0.34}, {-0.14, 0.34}, {-0.14, -0.78}};
    gui::Point p[17];
    const double c = std::cos(angle), n = std::sin(angle);
    for (int i = 0; i < 17; ++i) p[i] = gui::Point(P[i][0] * c - P[i][1] * n, P[i][0] * n + P[i][1] * c);
    s.createPolygon(p, 17, lw);
}
// One quarter of the round menu around direction `mid` (radians), radius 1, hole `inner`, `gap` = half the space between two quarters
inline void createWedge(gui::Shape& s, double mid, double inner, double gap)
{
    constexpr int N = 14;
    constexpr double Q = 3.14159265358979 / 4;
    gui::Point p[2 * N];
    const double o = Q - std::asin(gap), i = Q - std::asin(gap / inner);
    for (int k = 0; k < N; ++k)
    {
        const double t = -1.0 + 2.0 * k / (N - 1);
        p[k] = gui::Point(std::cos(mid + t * o), std::sin(mid + t * o));
        p[2 * N - 1 - k] = gui::Point(inner * std::cos(mid + t * i), inner * std::sin(mid + t * i));
    }
    s.createPolygon(p, 2 * N, 0.015f);
}
// letter: a rectangle with the flap lines
inline void drawLetter(const gui::Point& c, double r, td::ColorID fill, td::ColorID line, float lw)
{
    const gui::Rect b(c.x - r, c.y - 0.68 * r, c.x + r, c.y + 0.68 * r);
    gui::Shape::drawRect(b, fill, line, lw);
    const gui::Point m(c.x, c.y + 0.12 * r);
    gui::Shape::drawLine(gui::Point(b.left, b.top), m, line, lw);
    gui::Shape::drawLine(gui::Point(b.right, b.top), m, line, lw);
}
inline void drawCross(const gui::Point& c, double r, td::ColorID line, float lw)
{
    gui::Shape::drawLine(gui::Point(c.x - r, c.y - r), gui::Point(c.x + r, c.y + r), line, lw);
    gui::Shape::drawLine(gui::Point(c.x + r, c.y - r), gui::Point(c.x - r, c.y + r), line, lw);
}
inline void drawCheck(const gui::Point& c, double r, td::ColorID line, float lw)
{
    gui::Shape::drawLine(gui::Point(c.x - r, c.y), gui::Point(c.x - 0.25 * r, c.y + 0.75 * r), line, lw);
    gui::Shape::drawLine(gui::Point(c.x - 0.25 * r, c.y + 0.75 * r), gui::Point(c.x + r, c.y - 0.75 * r), line, lw);
}
} // namespace icons
