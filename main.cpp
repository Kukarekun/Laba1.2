#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include "constants.h"

struct Settings {
    int x = StartX, y = StartY;
    int thickness = StartThickness, index = StartIndex;
};

struct Ray {
    sf::Vector3f air, glass, exit;
    sf::Vector3f front, back, grid;
};

const sf::Color Background(245, 248, 251), Ink(29, 42, 55);
const sf::Color VerticalAxis(22, 89, 180), HorizontalAxis(194, 75, 35);

sf::Vector3f hit(sf::Vector3f point, sf::Vector3f direction, float z) {
    return point + direction * ((z - point.z) / direction.z);
}

sf::Vector3f refract(sf::Vector3f direction, float ratio) {
    // The tangential components are scaled by n1/n2.
    direction.x *= ratio;
    direction.y *= ratio;
    direction.z = std::sqrt(1.f - direction.x * direction.x - direction.y * direction.y);
    return direction;
}

Ray trace(sf::Vector3f camera, sf::Vector3f air, float thickness, float n) {
    Ray ray{};
    ray.air = air;
    ray.front = hit(camera, air, GlassZ);
    ray.glass = refract(air, 1.f / n);
    ray.back = hit(ray.front, ray.glass, GlassZ + thickness);
    ray.exit = refract(ray.glass, n);
    ray.grid = hit(ray.back, ray.exit, GridZ);
    return ray;
}

sf::Vector3f direction(sf::Vector3f camera, int u, int v) {
    const float x = u / FocalLength - camera.x / GridZ;
    const float y = v / FocalLength - camera.y / GridZ;
    return sf::Vector3f(x, y, 1.f) / std::sqrt(x * x + y * y + 1.f);
}

sf::Color gridColor(sf::Vector3f point) {
    if (std::abs(point.x) <= 4.f) return VerticalAxis;
    if (std::abs(point.y) <= 4.f) return HorizontalAxis;
    if (std::abs(std::remainder(point.x, GridStep)) <= 2.f ||
        std::abs(std::remainder(point.y, GridStep)) <= 2.f) return {124, 149, 171};
    return {230, 239, 247};
}

void buildImages(sf::Image& left, sf::Image& right, const Settings& settings) {
    const sf::Vector3f camera(float(settings.x), float(settings.y), 0.f);
    const float n = settings.index / 100.f;
    left.create(GridWidth, GridHeight);
    right.create(GridWidth, GridHeight);
    for (unsigned y = 0; y < GridHeight; ++y) {
        for (unsigned x = 0; x < GridWidth; ++x) {
            const auto air = direction(camera, int(x) - CenterX, int(y) - CenterY);
            const auto direct = hit(camera, air, GridZ);
            const auto bent = trace(camera, air, float(settings.thickness), n);
            left.setPixel(x, y, gridColor(direct));
            // Use the same sample at n = 1 to avoid raster differences from rounding.
            right.setPixel(x, y, gridColor(n == 1.f ? direct : bent.grid));
        }
    }
}

float axisPixel(const sf::Image& image) {
    int first = GridWidth, last = 0;
    for (unsigned x = 0; x < GridWidth; ++x) {
        if (image.getPixel(x, CenterY) == VerticalAxis) {
            first = std::min(first, int(x));
            last = int(x);
        }
    }
    return (first + last) / 2.f;
}

float theoreticalShift(const Settings& settings) {
    const float n = settings.index / 100.f;
    if (n == 1.f || settings.x == 0) return 0.f;
    const float d = float(settings.thickness);
    const float sy = -settings.y / GridZ;
    float left = -float(CenterX), right = float(CenterX);
    // Solve x = 0 on the grid plane for the horizontal pixel coordinate.
    for (int step = 0; step < 24; ++step) {
        const float u = (left + right) / 2.f;
        const float sx = u / FocalLength - settings.x / GridZ;
        const float insideSlope = sx / std::sqrt(n * n + (n * n - 1.f) * (sx * sx + sy * sy));
        const float x = settings.x + (GridZ - d) * sx + d * insideSlope;
        if (x < 0.f) left = u;
        else right = u;
    }
    return (left + right) / 2.f;
}

std::wstring number(float value) {
    std::wostringstream stream;
    stream << std::fixed << std::setprecision(2) << value;
    return stream.str();
}

void label(sf::RenderWindow& window, const sf::Font& font, const std::wstring& value,
           float x, float y, unsigned size = 17) {
    sf::Text text(value, font, size);
    text.setPosition(x, y);
    text.setFillColor(Ink);
    window.draw(text);
}

void line(sf::RenderWindow& window, sf::Vector2f a, sf::Vector2f b, sf::Color color) {
    const sf::Vertex vertices[] = {{a, color}, {b, color}};
    window.draw(vertices, 2, sf::Lines);
}

void arrow(sf::RenderWindow& window, sf::Vector2f a, sf::Vector2f b) {
    const sf::Color color(177, 64, 30);
    const auto delta = b - a;
    const auto forward = delta / std::hypot(delta.x, delta.y);
    const sf::Vector2f side(-forward.y, forward.x);
    line(window, a, b, color);
    line(window, b, b - 8.f * forward + 4.f * side, color);
    line(window, b, b - 8.f * forward - 4.f * side, color);
}

float rayAngle(sf::Vector3f v) {
    return std::atan2(std::hypot(v.x, v.y), v.z);
}

void angleArc(sf::RenderWindow& window, sf::Vector2f point, float angle, float radius) {
    sf::Vertex arc[17];
    for (int i = 0; i <= 16; ++i) {
        const float a = angle * i / 16.f;
        arc[i] = {point + radius * sf::Vector2f(std::sin(a), std::cos(a)), Ink};
    }
    window.draw(arc, 17, sf::LineStrip);
}

void drawDiagram(sf::RenderWindow& window, const sf::Font& font, const Ray& ray, int thickness) {
    const float a1 = rayAngle(ray.air), a2 = rayAngle(ray.glass), a3 = rayAngle(ray.exit);
    // Orient the section along X, or along Y when the ray has no X component.
    const float transverse = ray.air.x != 0.f ? ray.air.x : ray.air.y;
    const float side = transverse < 0.f ? -1.f : 1.f;
    const float labelOffset = side < 0.f ? -17.f : 0.f;
    const float gap = 30.f + 0.16f * thickness;
    const sf::Vector2f front(306.f, 472.f), back(front.x + side * gap * std::tan(a2), front.y + gap);
    const sf::Color boundary(95, 140, 171);
    sf::RectangleShape glass({640.f, gap});
    glass.setPosition(16.f, front.y);
    glass.setFillColor({216, 233, 246});
    window.draw(glass);
    line(window, {16.f, front.y}, {656.f, front.y}, boundary);
    line(window, {16.f, back.y}, {656.f, back.y}, boundary);

    for (const auto point : {front, back}) {
        const float start = point.y == front.y ? -57.f : -gap / 2.f;
        const float end = point.y == front.y ? gap / 2.f : 57.f;
        for (float dy = start; dy < end; dy += 7.f)
            line(window, {point.x, point.y + dy}, {point.x, point.y + std::min(dy + 4.f, end)}, Ink);
    }
    arrow(window, front - sf::Vector2f(side * 48.f * std::tan(a1), 48.f), front);
    arrow(window, front, back);
    arrow(window, back, back + sf::Vector2f(side * 48.f * std::tan(a3), 48.f));
    angleArc(window, front, side * a1, -28.f);
    angleArc(window, front, side * a2, 20.f);
    angleArc(window, back, side * a2, -20.f);
    angleArc(window, back, side * a3, 28.f);
    label(window, font, L"θ1", front.x - side * 56.f + labelOffset, front.y - 28.f, 16);
    label(window, font, L"θ2", front.x + side * 26.f + labelOffset, front.y + 3.f, 16);
    label(window, font, L"θ2", back.x - side * 45.f + labelOffset, back.y - 22.f, 16);
    label(window, font, L"θ3", back.x + side * 30.f + labelOffset, back.y + 10.f, 16);
    label(window, font, L"Воздух", 24.f, front.y - 27.f);
    label(window, font, L"Стекло", 24.f, front.y + gap / 2.f - 11.f);
    label(window, font, L"Воздух", 24.f, back.y + 5.f);

    label(window, font, L"Вход   θ1 " + number(a1 * Degrees) + L"°   →   θ2 " + number(a2 * Degrees) + L"°", 704.f, 430.f);
    label(window, font, L"Выход   θ2 " + number(a2 * Degrees) + L"°   →   θ3 " + number(a3 * Degrees) + L"°", 704.f, 455.f);
}

void change(Settings& s, sf::Keyboard::Key key) {
    switch (key) {
    case sf::Keyboard::Left:  s.x -= CameraStep; break;
    case sf::Keyboard::Right: s.x += CameraStep; break;
    case sf::Keyboard::Up:    s.y -= CameraStep; break;
    case sf::Keyboard::Down:  s.y += CameraStep; break;
    case sf::Keyboard::Q: s.thickness -= ThicknessStep; break;
    case sf::Keyboard::E: s.thickness += ThicknessStep; break;
    case sf::Keyboard::A: s.index -= IndexStep; break;
    case sf::Keyboard::D: s.index += IndexStep; break;
    case sf::Keyboard::R: s = {}; break;
    default: break;
    }
    s.x = std::clamp(s.x, -MaxX, MaxX);
    s.y = std::clamp(s.y, -MaxY, MaxY);
    s.thickness = std::clamp(s.thickness, MinThickness, MaxThickness);
    s.index = std::clamp(s.index, MinIndex, MaxIndex);
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    char windowsPath[MAX_PATH]{};
    sf::Font font;
    if (!GetWindowsDirectoryA(windowsPath, MAX_PATH) ||
        !font.loadFromFile(std::string(windowsPath) + "/Fonts/arial.ttf")) {
        MessageBoxW(nullptr, L"Не удалось загрузить системный шрифт Arial.", L"Оптика", MB_OK | MB_ICONERROR);
        return 1;
    }

    sf::RenderWindow window(sf::VideoMode(1170, 650), L"Преломление света — вариант 2",
                            sf::Style::Titlebar | sf::Style::Close);
    window.setFramerateLimit(30);
    window.setKeyRepeatEnabled(false);
    sf::Texture leftTexture, rightTexture;
    if (!leftTexture.create(GridWidth, GridHeight) || !rightTexture.create(GridWidth, GridHeight)) return 1;

    sf::Sprite left(leftTexture), right(rightTexture);
    left.setPosition(16.f, 46.f);
    right.setPosition(593.f, 46.f);
    Settings settings, previous;
    previous.thickness = 0;
    Ray central{};
    float measured = 0.f, theory = 0.f;
    while (window.isOpen()) {
        sf::Event event{};
        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed ||
                (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Escape)) window.close();
            else if (event.type == sf::Event::KeyPressed) change(settings, event.key.code);
        }
        if (!window.isOpen()) break;
        if (settings.x != previous.x || settings.y != previous.y ||
            settings.thickness != previous.thickness || settings.index != previous.index) {
            sf::Image leftImage, rightImage;
            buildImages(leftImage, rightImage, settings);
            leftTexture.update(leftImage);
            rightTexture.update(rightImage);
            const sf::Vector3f camera(float(settings.x), float(settings.y), 0.f);
            central = trace(camera, direction(camera, 0, 0), float(settings.thickness), settings.index / 100.f);
            theory = theoreticalShift(settings);
            measured = axisPixel(rightImage) - axisPixel(leftImage);
            previous = settings;
        }

        window.clear(Background);
        label(window, font, L"Без стекла", 16.f, 13.f, 22);
        label(window, font, L"Через стекло", 593.f, 13.f, 22);
        window.draw(left);
        window.draw(right);
        for (float x : {16.5f + CenterX, 593.5f + CenterX})
            line(window, {x, 347.f}, {x, 354.f}, Ink);
        label(window, font, L"Толщина d = " + std::to_wstring(settings.thickness) +
              L" у. е.     n = " + number(settings.index / 100.f) + L"     Камера (X, Y) = (" +
              std::to_wstring(settings.x) + L", " + std::to_wstring(settings.y) + L")", 16.f, 366.f, 19);
        label(window, font, L"Ход центрального луча", 16.f, 401.f, 21);
        drawDiagram(window, font, central, settings.thickness);
        label(window, font, L"Сдвиг синей оси на средней строке", 704.f, 492.f, 19);
        label(window, font, L"Расчёт     " + number(theory) + L" пикс.", 704.f, 520.f);
        label(window, font, L"По кадру  " + number(measured) + L" пикс.", 704.f, 545.f);
        label(window, font, L"Стрелки — камера     Q/E — толщина     A/D — показатель     R — сброс     Esc — выход",
              16.f, 620.f);
        window.display();
    }
    return 0;
}
