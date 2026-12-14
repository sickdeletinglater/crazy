// AppPaint.cpp - every pixel of the window.
//
// One pass builds the frame and the hit list, so what the user sees is exactly
// what the mouse handlers can click.
#include "ui/App.h"

#include "core/Settings.h"

#include <algorithm>

namespace ui {
namespace {

constexpr float kSettingsH = 172.f;
constexpr float kGamesH = 184.f;
constexpr float kHeroGap = 12.f;
constexpr float kBottomPad = 20.f;

constexpr int kMinMinutes = 5;
constexpr int kMaxMinutes = 240;
constexpr int kMinPercent = 60;
constexpr int kMaxPercent = 95;

constexpr int kGameRows = 4;  // rows the games card can show at once

// Rows are clickable as a whole, so they need their own ids.
uint64_t RowId(uint64_t id) { return id + 100; }

}  // namespace

void App::Paint() {
  if (!gfxReady_ || !hwnd_) return;
  RECT rc{};
  GetClientRect(hwnd_, &rc);
  const float w = rc.right / dpi_;
  const float h = rc.bottom / dpi_;
  if (w < 200.f || h < 200.f) return;

  Ctx c;
  c.gfx = &gfx_;
  c.hover = hover_;
  c.pressed = pressed_;

  gfx_.Begin();
  gfx_.Dc()->Clear(theme::bg.ToD2D());

  // The hero card takes whatever is left over when the window grows.
  const float heroY = theme::topH + 6.f;
  const float heroH =
      std::max(196.f, h - heroY - kHeroGap - kSettingsH - kHeroGap - kGamesH - kBottomPad);
  const float settingsY = heroY + heroH + kHeroGap;

  PaintTitle(c, w);
  PaintHero(c, w, heroY, heroH);
  PaintSettings(c, w, settingsY);
  PaintGames(c, w, settingsY + kSettingsH + kHeroGap);

  gfx_.End();
  hits_ = std::move(c.hits);
  paintedPercent_ = stats_.percent;
}

void App::PaintTitle(Ctx& c, float w) {
  c.Text(L"crazy", Rect(18, 10, 120, 24), 15.f, theme::text, DWRITE_FONT_WEIGHT_SEMI_BOLD);

  closeBtn_ = Rect(w - theme::pad - 28.f, 8.f, 28.f, 28.f);
  minBtn_ = Rect(closeBtn_.x - 4.f - 28.f, 8.f, 28.f, 28.f);

  auto chrome = [&](const Rect& r, uint64_t id, bool close) {
    if (c.Hovered(id))
      c.Round(r, 9.f, close ? Col(0.96f, 0.54f, 0.54f, 0.16f) : Col(1.f, 1.f, 1.f, 0.06f));
    const Col col = c.Hovered(id) ? theme::text : theme::textDim;
    if (close) {
      c.Line(r.Cx() - 4.5f, r.Cy() - 4.5f, r.Cx() + 4.5f, r.Cy() + 4.5f, col, 1.4f);
      c.Line(r.Cx() + 4.5f, r.Cy() - 4.5f, r.Cx() - 4.5f, r.Cy() + 4.5f, col, 1.4f);
    } else {
      c.Line(r.Cx() - 5.f, r.Cy(), r.Cx() + 5.f, r.Cy(), col, 1.4f);
    }
  };
  chrome(minBtn_, kMinId, false);
  chrome(closeBtn_, kCloseId, true);
  c.Add(minBtn_, kMinId, [this] { HideToTray(); });
  c.Add(closeBtn_, kCloseId, [this] { HideToTray(); });
}

void App::PaintHero(Ctx& c, float w, float y, float h) {
  const Rect hero(theme::pad, y, w - theme::pad * 2.f, h);
  ClayCard(c, hero, theme::radiusCard);

  const float cx = hero.x + 104.f;
  const float cy = hero.Cy();
  const float r = std::min(h * 0.5f - 22.f, 78.f);
  ClayGauge(c, cx, cy, r, 14.f, stats_.percent, cleaning_ ? spin_ : -1.f);
  c.TextNum(stats_.total ? Wfmt(L"%u%%", stats_.percent) : L"--",
            Rect(cx - 70.f, cy - 26.f, 140.f, 36.f), 28.f, theme::text,
            DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_ALIGNMENT_CENTER);
  c.TextNum(stats_.total ? Wfmt(L"%s / %s", FormatBytes(stats_.used).c_str(),
                                FormatBytes(stats_.total).c_str())
                         : L"reading",
            Rect(cx - 80.f, cy + 10.f, 160.f, 14.f), 9.f, theme::textDim,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER);

  const float rx = hero.x + 208.f;
  const float rw = hero.R() - 20.f - rx;
  const float top = hero.y + (hero.h - 148.f) * 0.5f;

  c.TextNum(Wfmt(L"%s used", FormatBytes(stats_.used).c_str()),
            Rect(rx, top, rw, 32.f), 24.f, theme::text,
            DWRITE_FONT_WEIGHT_SEMI_BOLD);

  auto chip = [&](float x, float cw, Col dot, const std::wstring& label) {
    const Rect box(x, top + 42.f, cw, 30.f);
    c.RoundGrad(box, 15.f, theme::innerTop, theme::inner);
    c.InnerDark(box, 15.f);
    c.Stroke(box, 15.f, Col(1.f, 1.f, 1.f, 0.04f), 1.f);
    c.Circle(box.x + 14.f, box.Cy(), 3.f, dot);
    c.TextNum(label, Rect(box.x + 24.f, box.y, box.w - 30.f, box.h), 10.5f, theme::text,
              DWRITE_FONT_WEIGHT_SEMI_BOLD);
  };
  chip(rx, 146.f, theme::mint, Wfmt(L"%s free", FormatBytes(stats_.avail).c_str()));
  chip(rx + 154.f, 136.f, theme::peri, Wfmt(L"%u processes", stats_.processes));

  const Rect btn(rx, top + 84.f, rw, 40.f);
  ClayButton(c, kCleanId, btn, cleaning_ ? L"Cleaning..." : L"Clean memory", press_,
             !cleaning_);
  c.Add(btn, kCleanId, [this] { StartClean(false); });

  if (hasLast_) {
    const std::wstring line =
        last_.freed ? Wfmt(L"Freed %s - %u trimmed", FormatBytes(last_.freed).c_str(),
                           last_.trimmed)
                    : Wfmt(L"%u processes trimmed", last_.trimmed);
    c.TextNum(line, Rect(rx, top + 134.f, rw, 16.f), 10.f,
              last_.freed ? theme::mint : theme::textDim);
  }
}

void App::ToggleRow(Ctx& c, float x, float y, float w, uint64_t id, std::wstring_view label,
                    bool on, std::function<void()> action) {
  const Rect row(x, y, w, 40.f);
  c.Text(label, Rect(row.x, row.y, row.w - 58.f, row.h), 11.5f, theme::text);
  const Rect box(row.R() - 44.f, row.Cy() - 12.f, 44.f, 24.f);
  ClayToggle(c, id, box, on, true, action);
  // The label is part of the target, not only the switch.
  c.Add(Rect(row.x, row.y, row.w - 50.f, row.h), RowId(id), action);
}

void App::PaintSettings(Ctx& c, float w, float top) {
  Settings& s = cfg::Get();
  const float gap = 12.f;
  const float cardW = (w - theme::pad * 2.f - gap) * 0.5f;
  const Rect left(theme::pad, top, cardW, kSettingsH);
  const Rect right(left.R() + gap, top, cardW, kSettingsH);
  ClayCard(c, left, 20.f);
  ClayCard(c, right, 20.f);

  c.Text(L"Startup", Rect(left.x + 18.f, left.y + 14.f, 120.f, 16.f), 11.f, theme::textSoft,
         DWRITE_FONT_WEIGHT_SEMI_BOLD);
  ToggleRow(c, left.x + 18.f, left.y + 44.f, left.w - 36.f, kStartupId, L"Launch on startup",
            s.launchOnStartup, [this] { SetLaunchOnStartup(!cfg::Get().launchOnStartup); });
  ToggleRow(c, left.x + 18.f, left.y + 96.f, left.w - 36.f, kHiddenId, L"Start hidden",
            s.startHidden, [this] { SetStartHidden(!cfg::Get().startHidden); });

  c.Text(L"Auto-clean", Rect(right.x + 18.f, right.y + 14.f, 120.f, 16.f), 11.f,
         theme::textSoft, DWRITE_FONT_WEIGHT_SEMI_BOLD);

  // Interval
  {
    ToggleRow(c, right.x + 18.f, right.y + 38.f, right.w - 36.f, kIntervalId,
              Wfmt(L"Clean every %s", cfg::DescribeInterval(s).c_str()),
              s.autoIntervalEnabled, [this] { ToggleInterval(); });

    const float t = static_cast<float>(s.autoIntervalMinutes - kMinMinutes) /
                    static_cast<float>(kMaxMinutes - kMinMinutes);
    ClaySlider(c, kIntervalSliderId, Rect(right.x + 18.f, right.y + 80.f, right.w - 36.f, 18.f),
               t, s.autoIntervalEnabled, [this](float v) {
                 auto& st = cfg::Get();
                 int mins = kMinMinutes + static_cast<int>(std::lround(
                                              v * (kMaxMinutes - kMinMinutes) / 5.f)) * 5;
                 mins = std::clamp(mins, kMinMinutes, kMaxMinutes);
                 if (mins == st.autoIntervalMinutes) return;
                 st.autoIntervalMinutes = mins;
                 ResetSchedule();
                 sliderDirty_ = true;
                 Invalidate();
               });
  }

  // Threshold
  {
    ToggleRow(c, right.x + 18.f, right.y + 104.f, right.w - 36.f, kThresholdId,
              Wfmt(L"Clean at %s", cfg::DescribeThreshold(s).c_str()),
              s.autoThresholdEnabled, [this] { ToggleThreshold(); });

    const float t = static_cast<float>(s.autoThresholdPercent - kMinPercent) /
                    static_cast<float>(kMaxPercent - kMinPercent);
    ClaySlider(c, kThresholdSliderId,
               Rect(right.x + 18.f, right.y + 146.f, right.w - 36.f, 18.f), t,
               s.autoThresholdEnabled, [this](float v) {
                 auto& st = cfg::Get();
                 int pct = kMinPercent + static_cast<int>(std::lround(
                                              v * (kMaxPercent - kMinPercent) / 5.f)) * 5;
                 pct = std::clamp(pct, kMinPercent, kMaxPercent);
                 if (pct == st.autoThresholdPercent) return;
                 st.autoThresholdPercent = pct;
                 sliderDirty_ = true;
                 Invalidate();
               });
  }
}

void App::PaintGames(Ctx& c, float w, float top) {
  Settings& s = cfg::Get();
  const Rect card(theme::pad, top, w - theme::pad * 2.f, kGamesH);
  ClayCard(c, card, 20.f);

  c.Text(L"Games", Rect(card.x + 18.f, card.y + 14.f, 120.f, 16.f), 11.f, theme::textSoft,
         DWRITE_FONT_WEIGHT_SEMI_BOLD);

  ToggleRow(c, card.x + 18.f, card.y + 48.f, 300.f, kGameGuardId,
            L"Don't clean during a game", s.gameGuard, [this] {
              auto& st = cfg::Get();
              st.gameGuard = !st.gameGuard;
              cfg::Save();
              Invalidate();
            });
  ToggleRow(c, card.x + 18.f, card.y + 100.f, 300.f, kCleanAfterGameId,
            L"Clean after game close", s.cleanAfterGame, [this] {
              auto& st = cfg::Get();
              st.cleanAfterGame = !st.cleanAfterGame;
              cfg::Save();
              Invalidate();
            });

  // Right column: the executables the user added by hand.
  const float rx = card.x + 336.f;
  const float rw = card.R() - 18.f - rx;
  c.Text(L"Your games", Rect(rx, card.y + 14.f, 120.f, 16.f), 11.f, theme::textSoft,
         DWRITE_FONT_WEIGHT_SEMI_BOLD);
  ClaySmallButton(c, kAddGameId, Rect(rx + rw - 96.f, card.y + 10.f, 96.f, 24.f), L"Add game",
                  [this] { AddGameFiles(); });

  const auto& games = gameguard::UserGames();
  const int shown = std::min<int>(kGameRows, static_cast<int>(games.size()));
  float y = card.y + 44.f;
  for (int i = 0; i < shown; ++i) {
    const std::wstring name = games[i];
    const uint64_t id = kRemoveGameId + static_cast<uint64_t>(i);
    const Rect row(rx, y, rw, 22.f);
    c.Text(name, Rect(row.x, row.y, row.w - 26.f, row.h), 10.5f,
           c.Hovered(id) ? theme::text : theme::textSoft, DWRITE_FONT_WEIGHT_NORMAL,
           DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true);

    const Rect del(row.R() - 20.f, row.y + 3.f, 18.f, 18.f);
    if (c.Hovered(id)) c.Round(del, 6.f, Col(1.f, 1.f, 1.f, 0.06f));
    const Col ink = c.Hovered(id) ? theme::text : theme::textDim;
    c.Line(del.Cx() - 3.5f, del.Cy() - 3.5f, del.Cx() + 3.5f, del.Cy() + 3.5f, ink, 1.2f);
    c.Line(del.Cx() + 3.5f, del.Cy() - 3.5f, del.Cx() - 3.5f, del.Cy() + 3.5f, ink, 1.2f);
    c.Add(del, id, [this, name] {
      gameguard::RemoveUserGame(name);
      Invalidate();
    });

    y += 26.f;
  }
  if (static_cast<int>(games.size()) > shown) {
    c.TextNum(Wfmt(L"+%d more", static_cast<int>(games.size()) - shown),
              Rect(rx, y, rw, 14.f), 9.5f, theme::textDim);
  }
}

}  // namespace ui
