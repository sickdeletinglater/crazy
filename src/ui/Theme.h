// Theme.h - claymorphism design tokens for the dark surface.
#pragma once

#include <d2d1.h>
#include <dwrite.h>

namespace ui {

struct Col {
  float r = 0, g = 0, b = 0, a = 1;
  constexpr Col() = default;
  constexpr Col(float rr, float gg, float bb, float aa = 1.f) : r(rr), g(gg), b(bb), a(aa) {}
  Col WithAlpha(float alpha) const { return Col(r, g, b, alpha); }
  Col Mix(const Col& o, float t) const {
    return Col(r + (o.r - r) * t, g + (o.g - g) * t, b + (o.b - b) * t, a + (o.a - a) * t);
  }
  D2D1_COLOR_F ToD2D() const { return D2D1::ColorF(r, g, b, a); }
};

constexpr Col Hex(unsigned rgb, float a = 1.f) {
  return Col(((rgb >> 16) & 0xFF) / 255.f, ((rgb >> 8) & 0xFF) / 255.f, (rgb & 0xFF) / 255.f, a);
}

namespace theme {

// Base: deep matte neutral, no tinted gradients.
inline const Col bg = Hex(0x09090B);

// Clay surfaces
inline const Col cardTop = Hex(0x16161A);
inline const Col cardBottom = Hex(0x121215);
inline const Col inner = Hex(0x1C1C21);
inline const Col innerTop = Hex(0x202026);
inline const Col track = Hex(0x1C1C21);
inline const Col knob = Hex(0xE9E9EF);

// Text
inline const Col text = Hex(0xF4F4F7);
inline const Col textSoft = Hex(0xA9A9B4);
inline const Col textDim = Hex(0x70707C);
inline const Col textFaint = Hex(0x4E4E58);
inline const Col ink = Hex(0x0E0E12);

// Accents
inline const Col peri = Hex(0x9FB4FF);
inline const Col periDeep = Hex(0x7C93F0);
inline const Col mint = Hex(0x6EE7B7);
inline const Col mintDeep = Hex(0x3FCB98);
inline const Col amber = Hex(0xF5C97B);
inline const Col danger = Hex(0xF58A8A);
inline const Col btnTop = Hex(0xB7C6FF);
inline const Col btnBottom = Hex(0x8FA6FF);

// Strokes
inline const Col stroke = Col(1.f, 1.f, 1.f, 0.05f);
inline const Col strokeSoft = Col(1.f, 1.f, 1.f, 0.03f);

// Geometry (device-independent pixels)
constexpr float radiusCard = 22.f;
constexpr float radiusInner = 12.f;
constexpr float pad = 16.f;
constexpr float topH = 44.f;

// Type scale
constexpr float fsHeadline = 24.f;
constexpr float fsBody = 11.5f;
constexpr float fsSmall = 10.5f;
constexpr float fsTiny = 9.5f;

}  // namespace theme
}  // namespace ui
