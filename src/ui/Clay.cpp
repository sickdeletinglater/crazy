#include "ui/Clay.h"

#include <d2d1helper.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

namespace ui {
namespace {

using Microsoft::WRL::ComPtr;

constexpr float kPi = 3.14159265358979f;

D2D1_RECT_F DRect(const Rect& r) { return D2D1::RectF(r.x, r.y, r.R(), r.B()); }

D2D1_ROUNDED_RECT DRound(const Rect& r, float radius) {
  const float rad = std::min(radius, std::min(r.w, r.h) * 0.5f);
  return D2D1::RoundedRect(DRect(r), rad, rad);
}

D2D1_POINT_2F Pt(float x, float y) { return D2D1::Point2F(x, y); }

}  // namespace

void Ctx::Fill(const Rect& r, Col c) {
  if (!gfx) return;
  gfx->Dc()->FillRectangle(DRect(r), gfx->Brush(c));
}

void Ctx::Round(const Rect& r, float radius, Col c) {
  if (!gfx || r.w <= 0 || r.h <= 0) return;
  gfx->Dc()->FillRoundedRectangle(DRound(r, radius), gfx->Brush(c));
}

void Ctx::RoundGrad(const Rect& r, float radius, Col top, Col bottom) {
  if (!gfx || r.w <= 0 || r.h <= 0) return;
  auto* brush = gfx->Gradient(top, bottom, Pt(r.Cx(), r.y), Pt(r.Cx(), r.B()));
  if (brush) gfx->Dc()->FillRoundedRectangle(DRound(r, radius), brush);
}

void Ctx::Stroke(const Rect& r, float radius, Col c, float width) {
  if (!gfx) return;
  gfx->Dc()->DrawRoundedRectangle(DRound(r, radius), gfx->Brush(c), width);
}

void Ctx::Line(float x1, float y1, float x2, float y2, Col c, float width) {
  if (!gfx) return;
  gfx->Dc()->DrawLine(Pt(x1, y1), Pt(x2, y2), gfx->Brush(c), width);
}

void Ctx::Circle(float cx, float cy, float radius, Col c, bool filled, float width) {
  if (!gfx || radius <= 0) return;
  const D2D1_ELLIPSE e = D2D1::Ellipse(Pt(cx, cy), radius, radius);
  if (filled)
    gfx->Dc()->FillEllipse(e, gfx->Brush(c));
  else
    gfx->Dc()->DrawEllipse(e, gfx->Brush(c), width);
}

void Ctx::Arc(float cx, float cy, float radius, float thickness, float startDeg, float sweepDeg,
              Col c) {
  ArcGrad(cx, cy, radius, thickness, startDeg, sweepDeg, c, c);
}

void Ctx::ArcGrad(float cx, float cy, float radius, float thickness, float startDeg,
                  float sweepDeg, Col inner, Col outer) {
  if (!gfx || radius <= 0 || std::fabs(sweepDeg) < 0.2f) return;
  auto* factory = gfx->Factory();
  if (!factory) return;
  ID2D1PathGeometry* geo = nullptr;
  if (FAILED(factory->CreatePathGeometry(&geo)) || !geo) return;
  ID2D1GeometrySink* sink = nullptr;
  if (FAILED(geo->Open(&sink)) || !sink) {
    geo->Release();
    return;
  }
  auto at = [&](float deg) {
    const float a = deg * kPi / 180.f;
    return Pt(cx + radius * std::cos(a), cy + radius * std::sin(a));
  };
  const float endDeg = startDeg + sweepDeg;
  sink->BeginFigure(at(startDeg), D2D1_FIGURE_BEGIN_HOLLOW);
  D2D1_ARC_SEGMENT seg{};
  seg.point = at(endDeg);
  seg.size = D2D1::SizeF(radius, radius);
  seg.rotationAngle = 0.f;
  seg.sweepDirection =
      sweepDeg >= 0.f ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
  seg.arcSize = std::fabs(sweepDeg) > 180.f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;
  sink->AddArc(&seg);
  sink->EndFigure(D2D1_FIGURE_END_OPEN);
  sink->Close();
  sink->Release();

  auto* brush = gfx->Gradient(inner, outer, Pt(cx - radius, cy - radius),
                              Pt(cx + radius, cy + radius));
  if (brush) gfx->Dc()->DrawGeometry(geo, brush, thickness, gfx->Style());
  geo->Release();
}

void Ctx::Shadow(const Rect& r, float radius, float dy, float blur, float alpha) {
  constexpr int kSteps = 5;
  for (int i = kSteps; i >= 1; --i) {
    const float t = static_cast<float>(i) / kSteps;
    const float grow = blur * t;
    Round(Rect(r.x - grow, r.y - grow + dy, r.w + grow * 2, r.h + grow * 2), radius + grow,
          Col(0.f, 0.f, 0.f, alpha * 0.16f));
  }
}

void Ctx::InnerLight(const Rect& r, float radius) {
  if (!gfx) return;
  auto* brush = gfx->Gradient(Col(1.f, 1.f, 1.f, 0.06f), Col(1.f, 1.f, 1.f, 0.f), Pt(r.x, r.y),
                              Pt(r.R(), r.B()));
  if (brush) gfx->Dc()->DrawRoundedRectangle(DRound(r.Inset(0.6f), radius - 0.6f), brush, 1.2f);
}

void Ctx::InnerDark(const Rect& r, float radius) {
  if (!gfx) return;
  auto* brush = gfx->Gradient(Col(0.f, 0.f, 0.f, 0.f), Col(0.f, 0.f, 0.f, 0.45f), Pt(r.x, r.y),
                              Pt(r.R(), r.B()));
  if (brush) gfx->Dc()->DrawRoundedRectangle(DRound(r.Inset(0.6f), radius - 0.6f), brush, 2.f);
}

void Ctx::Text(std::wstring_view s, const Rect& r, float size, Col c, DWRITE_FONT_WEIGHT weight,
               DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign, bool ellipsis) {
  if (!gfx || s.empty()) return;
  auto* fmt = gfx->Format(size, weight, align, valign, false, ellipsis);
  if (!fmt) return;
  gfx->Dc()->DrawTextW(s.data(), static_cast<UINT32>(s.size()), fmt, DRect(r), gfx->Brush(c),
                       D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
}

void Ctx::TextNum(std::wstring_view s, const Rect& r, float size, Col c,
                  DWRITE_FONT_WEIGHT weight, DWRITE_TEXT_ALIGNMENT align,
                  DWRITE_PARAGRAPH_ALIGNMENT valign) {
  if (!gfx || s.empty()) return;
  auto* fmt = gfx->Format(size, weight, align, valign, false, false);
  if (!fmt) return;
  ComPtr<IDWriteTextLayout> layout;
  if (FAILED(gfx->Dw()->CreateTextLayout(s.data(), static_cast<UINT32>(s.size()), fmt, r.w, r.h,
                                         &layout)))
    return;
  if (auto* typo = gfx->Tabular()) {
    layout->SetTypography(typo, DWRITE_TEXT_RANGE{0, static_cast<UINT32>(s.size())});
  }
  gfx->Dc()->DrawTextLayout(Pt(r.x, r.y), layout.Get(), gfx->Brush(c),
                            D2D1_DRAW_TEXT_OPTIONS_NONE);
}

void Ctx::Add(const Rect& r, uint64_t id, std::function<void()> click,
              std::function<void(float, float)> drag, Cursor cursor) {
  Hit h;
  h.rect = r;
  h.id = id;
  h.click = std::move(click);
  h.drag = std::move(drag);
  h.cursor = cursor;
  hits.push_back(std::move(h));
}

// ---------------------------------------------------------------------------
// Widgets
// ---------------------------------------------------------------------------
void ClayCard(Ctx& c, const Rect& r, float radius) {
  c.Shadow(r, radius, 14.f, 30.f, 0.9f);
  c.Shadow(r, radius, 4.f, 10.f, 0.4f);
  c.RoundGrad(r, radius, theme::cardTop, theme::cardBottom);
  // Soft inner top glow.
  c.RoundGrad(Rect(r.x + 2.f, r.y + 1.f, r.w - 4.f, 7.f), 5.f, Col(1.f, 1.f, 1.f, 0.05f),
              Col(1.f, 1.f, 1.f, 0.f));
  c.InnerLight(r, radius);
  c.InnerDark(r, radius);
}

void ClayButton(Ctx& c, uint64_t id, const Rect& box, std::wstring_view label, float squish,
                bool enabled) {
  const bool hover = c.Hovered(id) && enabled;
  const float s = 1.f - 0.028f * squish;
  const Rect r(box.Cx() - box.w * s * 0.5f, box.Cy() - box.h * s * 0.5f + 1.5f * squish,
               box.w * s, box.h * s);

  c.Shadow(r.Offset(0, 5.f * (1.f - squish) + 1.f), r.h * 0.5f, 0.f,
           22.f * (1.f - 0.4f * squish), 0.85f);

  Col top = theme::btnTop;
  Col bottom = theme::btnBottom;
  if (!enabled) {
    top = Hex(0x2A2A31);
    bottom = Hex(0x212127);
  } else if (hover) {
    top = Hex(0xC9D4FF);
    bottom = Hex(0xA3B6FF);
  }
  c.RoundGrad(r, theme::radiusInner, top, bottom);
  c.InnerLight(r, theme::radiusInner);
  c.Stroke(r, theme::radiusInner, Col(0.f, 0.f, 0.f, 0.22f), 1.f);
  c.Text(label, r.Offset(0, -1.f), 13.5f, enabled ? theme::ink : theme::textDim,
         DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
}

void ClayToggle(Ctx& c, uint64_t id, const Rect& box, bool on, bool enabled,
                std::function<void()> click) {
  const float radius = box.h * 0.5f;
  const bool hover = c.Hovered(id) && enabled;

  Col trackCol = on ? theme::mintDeep : theme::inner;
  if (hover) trackCol = trackCol.Mix(Col(1.f, 1.f, 1.f), 0.07f);
  if (!enabled) trackCol = trackCol.WithAlpha(0.5f);

  c.Shadow(box, radius, 2.f, 6.f, 0.5f);
  c.Round(box, radius, trackCol);
  c.Stroke(box.Inset(0.5f), radius - 0.5f, Col(0.f, 0.f, 0.f, 0.45f), 1.f);
  c.RoundGrad(Rect(box.x + 3.f, box.y + 1.5f, box.w - 6.f, 5.f), 3.f, Col(1.f, 1.f, 1.f, 0.07f),
              Col(1.f, 1.f, 1.f, 0.f));

  const float kr = radius - 3.f;
  const float kx = on ? box.R() - radius : box.x + radius;
  c.Circle(kx, box.Cy(), kr, enabled ? theme::knob : Hex(0x8A8A94));

  if (enabled) c.Add(box, id, std::move(click));
}

void ClaySmallButton(Ctx& c, uint64_t id, const Rect& box, std::wstring_view label,
                     std::function<void()> click) {
  const bool hover = c.Hovered(id);
  const float radius = box.h * 0.5f;
  c.Round(box, radius, hover ? theme::innerTop : theme::inner);
  c.Stroke(box.Inset(0.5f), radius - 0.5f, Col(1.f, 1.f, 1.f, hover ? 0.10f : 0.05f), 1.f);
  c.Text(label, box, 10.5f, hover ? theme::text : theme::textSoft,
         DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
  c.Add(box, id, std::move(click));
}

void ClaySlider(Ctx& c, uint64_t id, const Rect& area, float t, bool enabled,
                std::function<void(float)> drag) {
  t = std::clamp(t, 0.f, 1.f);
  const float cy = area.Cy();
  const Rect track(area.x + 8.f, cy - 3.f, area.w - 16.f, 6.f);
  const float alpha = enabled ? 1.f : 0.45f;

  c.Round(track, 3.f, theme::track.WithAlpha(alpha));
  c.Stroke(track.Inset(0.5f), 2.5f, Col(0.f, 0.f, 0.f, 0.45f * alpha), 1.f);

  const float kx = track.x + 3.f + t * (track.w - 6.f);
  if (t > 0.002f) {
    const Rect fill(track.x, track.y, kx - track.x, track.h);
    if (enabled)
      c.RoundGrad(fill, 3.f, theme::peri, theme::periDeep);
    else
      c.Round(fill, 3.f, Hex(0x33333B));
  }

  const bool active = (c.Hovered(id) || c.Held(id)) && enabled;
  const float kr = active ? 8.5f : 7.5f;
  c.Circle(kx, cy, kr, enabled ? theme::knob : Hex(0x8A8A94));

  if (enabled) {
    c.Add(area, id, {},
          [area, drag](float x, float) {
            const float p = (x - area.x - 8.f) / std::max(1.f, area.w - 16.f);
            drag(std::clamp(p, 0.f, 1.f));
          },
          Cursor::SizeWE);
  }
}

void ClayGauge(Ctx& c, float cx, float cy, float radius, float thickness, uint32_t percent,
               float spin) {
  for (int i = 4; i >= 1; --i) {
    const float g = thickness * 0.5f * static_cast<float>(i);
    c.Circle(cx, cy + 7.f, radius + g, Col(0.f, 0.f, 0.f, 0.04f), false, thickness);
  }

  c.ArcGrad(cx, cy, radius, thickness, -90.f, 359.9f, theme::innerTop, Hex(0x17171C));
  // Puffy ring: light outer rim, dark inner rim.
  c.Arc(cx, cy, radius + thickness * 0.5f - 1.f, 1.5f, -170.f, 150.f, Col(1.f, 1.f, 1.f, 0.05f));
  c.Arc(cx, cy, radius - thickness * 0.5f + 1.f, 2.f, -10.f, 170.f, Col(0.f, 0.f, 0.f, 0.30f));

  const float sweep = 359.9f * static_cast<float>(percent) / 100.f;
  if (sweep > 0.5f) {
    const Col accent =
        percent >= 85 ? theme::danger : (percent >= 70 ? theme::amber : theme::mint);
    c.ArcGrad(cx, cy, radius, thickness, -90.f, sweep, accent,
              accent.Mix(Col(0.f, 0.f, 0.f, 1.f), 0.30f));
    c.Arc(cx, cy, radius - thickness * 0.22f, 2.f, -90.f, sweep, Col(1.f, 1.f, 1.f, 0.10f));
  }
  if (spin >= 0.f) {
    const float start = spin * 360.f;
    c.Arc(cx, cy, radius, thickness * 0.42f, start, 64.f, Col(1.f, 1.f, 1.f, 0.22f));
    const float end = (start + 64.f) * kPi / 180.f;
    c.Circle(cx + radius * std::cos(end), cy + radius * std::sin(end), thickness * 0.45f,
             theme::peri);
  }
}

}  // namespace ui
