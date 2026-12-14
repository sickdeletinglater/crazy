// Clay.h - immediate-mode drawing surface plus the claymorphic widgets.
//
// A frame is built and hit-tested in one pass: painting records a Hit list, and
// the mouse handlers replay it, so what the user sees and clicks never diverge.
#pragma once

#include "core/MemoryCleaner.h"
#include "ui/Renderer.h"
#include "ui/Theme.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace ui {

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  Rect() = default;
  Rect(float xx, float yy, float ww, float hh) : x(xx), y(yy), w(ww), h(hh) {}
  float R() const { return x + w; }
  float B() const { return y + h; }
  float Cx() const { return x + w * 0.5f; }
  float Cy() const { return y + h * 0.5f; }
  bool Contains(float px, float py) const {
    return px >= x && py >= y && px < x + w && py < y + h;
  }
  Rect Inset(float d) const { return Rect(x + d, y + d, w - 2 * d, h - 2 * d); }
  Rect Offset(float dx, float dy) const { return Rect(x + dx, y + dy, w, h); }
};

enum class Cursor { Arrow, Hand, SizeWE };

struct Hit {
  Rect rect;
  uint64_t id = 0;
  std::function<void()> click;
  std::function<void(float x, float y)> drag;
  Cursor cursor = Cursor::Arrow;
};

class Ctx {
 public:
  Renderer* gfx = nullptr;
  std::vector<Hit> hits;
  uint64_t hover = 0;
  uint64_t pressed = 0;

  void Fill(const Rect& r, Col c);
  void Round(const Rect& r, float radius, Col c);
  void RoundGrad(const Rect& r, float radius, Col top, Col bottom);
  void Stroke(const Rect& r, float radius, Col c, float width = 1.f);
  void Line(float x1, float y1, float x2, float y2, Col c, float width = 1.f);
  void Circle(float cx, float cy, float radius, Col c, bool filled = true, float width = 1.f);
  void Arc(float cx, float cy, float radius, float thickness, float startDeg, float sweepDeg,
           Col c);
  void ArcGrad(float cx, float cy, float radius, float thickness, float startDeg, float sweepDeg,
               Col inner, Col outer);
  void Shadow(const Rect& r, float radius, float dy, float blur, float alpha);
  void InnerLight(const Rect& r, float radius);
  void InnerDark(const Rect& r, float radius);

  void Text(std::wstring_view s, const Rect& r, float size, Col c,
            DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
            DWRITE_PARAGRAPH_ALIGNMENT valign = DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
            bool ellipsis = false);
  // Same, with tabular figures so live numbers keep their width.
  void TextNum(std::wstring_view s, const Rect& r, float size, Col c,
               DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL,
               DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
               DWRITE_PARAGRAPH_ALIGNMENT valign = DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

  void Add(const Rect& r, uint64_t id, std::function<void()> click,
           std::function<void(float x, float y)> drag = {}, Cursor cursor = Cursor::Hand);
  bool Hovered(uint64_t id) const { return hover == id; }
  bool Held(uint64_t id) const { return pressed == id; }
};

// ---- widgets -------------------------------------------------------------
void ClayCard(Ctx& c, const Rect& r, float radius);
void ClayButton(Ctx& c, uint64_t id, const Rect& box, std::wstring_view label, float squish,
                bool enabled);
void ClayToggle(Ctx& c, uint64_t id, const Rect& box, bool on, bool enabled,
                std::function<void()> click);
// Flat pill button for secondary actions ("Add game").
void ClaySmallButton(Ctx& c, uint64_t id, const Rect& box, std::wstring_view label,
                     std::function<void()> click);
void ClaySlider(Ctx& c, uint64_t id, const Rect& area, float t, bool enabled,
                std::function<void(float t)> drag);
void ClayGauge(Ctx& c, float cx, float cy, float radius, float thickness, uint32_t percent,
               float spin);

}  // namespace ui
