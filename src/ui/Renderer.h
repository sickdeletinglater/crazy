// Renderer.h - D3D11 flip swapchain composited with DirectComposition, drawn
// through Direct2D. One device, one context, cached formats and gradients.
#pragma once

#include "ui/Theme.h"

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite.h>
#include <dxgi1_3.h>
#include <wrl/client.h>

#include <string>
#include <unordered_map>

namespace ui {

using Microsoft::WRL::ComPtr;

class Renderer {
 public:
  Renderer() = default;
  ~Renderer();
  Renderer(const Renderer&) = delete;
  Renderer& operator=(const Renderer&) = delete;

  bool Init(HWND hwnd);
  void Shutdown();

  bool Resize(int pixelWidth, int pixelHeight);
  void OnDpiChanged(UINT dpi);
  void Begin();
  bool End();

  ID2D1DeviceContext* Dc() const { return dc_.Get(); }
  IDWriteFactory* Dw() const { return dwrite_.Get(); }
  ID2D1Factory1* Factory() const { return factory_.Get(); }
  IDWriteTypography* Tabular() const { return typo_.Get(); }
  ID2D1SolidColorBrush* Brush(Col c);
  ID2D1StrokeStyle* Style();
  ID2D1LinearGradientBrush* Gradient(Col a, Col b, D2D1_POINT_2F p0, D2D1_POINT_2F p1);
  float DpiScale() const { return dpiScale_; }
  bool Ready() const { return ok_; }

  IDWriteTextFormat* Format(float size, DWRITE_FONT_WEIGHT weight, DWRITE_TEXT_ALIGNMENT align,
                            DWRITE_PARAGRAPH_ALIGNMENT valign, bool wrap, bool ellipsis);

 private:
  bool CreateDeviceResources();
  bool CreateSwapChain();
  void ReleaseSizeResources();

  HWND hwnd_ = nullptr;
  int width_ = 0;
  int height_ = 0;
  float dpiScale_ = 1.f;
  bool ok_ = false;

  ComPtr<ID3D11Device> d3d_;
  ComPtr<IDXGIDevice> dxgiDevice_;
  ComPtr<IDXGISwapChain1> swap_;
  ComPtr<IDCompositionDevice> comp_;
  ComPtr<IDCompositionTarget> compTarget_;
  ComPtr<IDCompositionVisual> compVisual_;
  ComPtr<ID2D1Factory1> factory_;
  ComPtr<ID2D1Device> d2dDevice_;
  ComPtr<ID2D1DeviceContext> dc_;
  ComPtr<ID2D1Bitmap1> target_;
  ComPtr<ID2D1SolidColorBrush> brush_;
  ComPtr<ID2D1StrokeStyle> stroke_;
  ComPtr<IDWriteFactory> dwrite_;
  ComPtr<IDWriteTypography> typo_;

  struct FormatKey {
    int size10;
    int weight;
    int align;
    int valign;
    bool wrap;
    bool ellipsis;
    bool operator==(const FormatKey& o) const {
      return size10 == o.size10 && weight == o.weight && align == o.align && valign == o.valign &&
             wrap == o.wrap && ellipsis == o.ellipsis;
    }
  };
  struct FormatKeyHash {
    size_t operator()(const FormatKey& k) const {
      size_t h = 1469598103934665603ull;
      auto mix = [&h](int v) {
        h ^= static_cast<size_t>(v);
        h *= 1099511628211ull;
      };
      mix(k.size10);
      mix(k.weight);
      mix(k.align);
      mix(k.valign);
      mix(k.wrap ? 7 : 13);
      mix(k.ellipsis ? 17 : 19);
      return h;
    }
  };
  std::unordered_map<FormatKey, ComPtr<IDWriteTextFormat>, FormatKeyHash> formats_;
  std::unordered_map<uint64_t, ComPtr<ID2D1LinearGradientBrush>> gradients_;
};

}  // namespace ui
