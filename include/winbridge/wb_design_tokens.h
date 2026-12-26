#pragma once
/*
 * WinBridge Design System v1.0 — Canonical Design Tokens & Vector Logo Renderer
 * Author: Ervin (2026) | License: MIT
 *
 * Brand Direction: "Aero-to-Modern Bridge"
 * Layout Grammar:  Bottles / GNOME Libadwaita Dark (clean headerbar, zero sidebar,
 *                  zero bottom bar, centered single-column grouped cards, drill-down rows)
 * Surface System:  Deep Anthracite (#17191D / #1C1E22 / #262930)
 * Signature Accent: Electric Teal (#14B8A6) + Luminous Emerald (#10B981)
 */

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cmath>

namespace WinBridgeDS {

using Gdiplus::Color;
using Gdiplus::Graphics;
using Gdiplus::GraphicsPath;
using Gdiplus::LinearGradientBrush;
using Gdiplus::Pen;
using Gdiplus::PointF;
using Gdiplus::RectF;
using Gdiplus::SolidBrush;

/* ============================================================================
 * 1. Color Tokens (WCAG AA+ Verified on Anthracite Dark Surfaces)
 * ============================================================================ */
namespace Colors {
    /* Canvas & Surfaces */
    static const Color WindowBg       (255,  28,  30,  34); /* #1C1E22 — primary app canvas */
    static const Color HeaderBg       (255,  33,  36,  42); /* #21242A — Adwaita headerbar */
    static const Color CardSurface    (255,  40,  44,  52); /* #282C34 — AdwPreferencesGroup */
    static const Color CardHover      (255,  48,  53,  62); /* #30353E — hovered action row */
    static const Color CardPressed    (255,  55,  61,  71); /* #373D47 — pressed action row */
    static const Color InputWell      (255,  23,  25,  29); /* #17191D — inset field / log well */
    static const Color ModalSheet     (255,  34,  37,  43); /* #22252B — floating dialog sheet */
    static const Color ModalBackdrop  (168,  10,  12,  15); /* 66% scrim behind modal */
    static const Color SwitcherTrack  (255,  25,  27,  32); /* #191B20 — top pill track */
    static const Color SwitcherActive (255,  51,  56,  66); /* #333842 — active tab pill */
    static const Color HeaderBtnBg    (255,  46,  50,  59); /* #2E323B — circular/icon header btn */
    static const Color HeaderBtnHov   (255,  58,  64,  75); /* #3A404B */

    /* Hairlines & Dividers */
    static const Color BorderSubtle   ( 18, 255, 255, 255); /* 7% white hairline */
    static const Color BorderStrong   ( 34, 255, 255, 255); /* 13% white focus/hover border */
    static const Color RowDivider     ( 16, 255, 255, 255); /* 6% internal card row separator */
    static const Color HeaderDivider  ( 24, 255, 255, 255); /* headerbar bottom hairline */
    static const Color OuterRim       ( 32, 255, 255, 255); /* 1px specular window rim */

    /* Typography */
    static const Color TextPrimary    (255, 243, 245, 248); /* #F3F5F8 — 13.8:1 contrast */
    static const Color TextSecondary  (255, 163, 171, 184); /* #A3ABB8 — 6.9:1 contrast */
    static const Color TextMuted      (255, 114, 122, 136); /* #727A88 — metadata / hints */
    static const Color TextOnAccent   (255,  11,  24,  22); /* #0B1816 — crisp dark ink on Teal */

    /* Brand Accent — Electric Teal & Luminous Emerald */
    static const Color BrandTeal      (255,  20, 184, 166); /* #14B8A6 — primary CTA / active */
    static const Color BrandTealHover (255,  45, 212, 191); /* #2DD4BF — primary CTA hover */
    static const Color BrandTealDeep  (255,  13, 148, 136); /* #0D9488 — pressed / gradient end */
    static const Color BrandEmerald   (255,  16, 185, 129); /* #10B981 — verified / active */
    static const Color BrandSky       (255,  56, 189, 248); /* #38BDF8 — Aero legacy bridge tint */

    /* Semantic Status */
    static const Color Success        (255,  16, 185, 129); /* #10B981 */
    static const Color Warning        (255, 245, 158,  11); /* #F59E0B */
    static const Color Danger         (255, 239,  68,  68); /* #EF4444 */
    static const Color DangerHover    (255, 220,  38,  38); /* #DC2626 */
    static const Color CloseRed       (255, 212,  52,  52); /* window close hover */

    /* Soft Tinted Pill Fills */
    static const Color PillTealBg     ( 34,  20, 184, 166);
    static const Color PillEmeraldBg  ( 34,  16, 185, 129);
    static const Color PillSkyBg      ( 34,  56, 189, 248);
    static const Color PillWarnBg     ( 36, 245, 158,  11);
    static const Color PillDangerBg   ( 38, 239,  68,  68);
    static const Color PillNeutralBg  ( 24, 255, 255, 255);

    /* Switch Control */
    static const Color SwitchOffTrack (255,  66,  72,  84); /* #424854 */
    static const Color SwitchKnob     (255, 248, 250, 252); /* #F8FAFC */
}

/* ============================================================================
 * 2. Layout, Spacing & Radius Tokens (4px Base Grid)
 * ============================================================================ */
namespace Layout {
    constexpr int   WindowDefaultW  = 880;
    constexpr int   WindowDefaultH  = 690;
    constexpr int   WindowMinW      = 720;
    constexpr int   WindowMinH      = 560;
    constexpr float HeaderHeight    = 52.0f;
    constexpr float ColumnMaxW      = 640.0f;
    constexpr float ColumnPadX      = 24.0f;
    constexpr float CardRadius      = 12.0f;
    constexpr float ButtonRadius    = 9.0f;
    constexpr float PillRadius      = 999.0f;
    constexpr float RowHeight       = 56.0f;
    constexpr float SectionGap      = 22.0f;
}

/* ============================================================================
 * 3. Geometry Helpers
 * ============================================================================ */
inline void AddRoundedRectPath(GraphicsPath& path, const RectF& r, float radius) {
    float maxR = (r.Width < r.Height ? r.Width : r.Height) * 0.5f;
    float rad  = radius > maxR ? maxR : radius;
    if (rad <= 0.5f) {
        path.AddRectangle(r);
        return;
    }
    float d = rad * 2.0f;
    path.AddArc(r.X,              r.Y,               d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y,              d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d,  0.0f, 90.0f);
    path.AddArc(r.X,              r.Y + r.Height - d, d, d,  90.0f, 90.0f);
    path.CloseFigure();
}

/* ============================================================================
 * 4. Official Vector "Aero-to-Modern Bridge" Logo Renderer (DPI-Independent)
 * ============================================================================ */
inline void DrawWinBridgeLogo(Graphics& g, const RectF& box) {
    float s = (box.Width < box.Height) ? box.Width : box.Height;
    float x0 = box.X + (box.Width  - s) * 0.5f;
    float y0 = box.Y + (box.Height - s) * 0.5f;
    auto px = [&](float u) { return x0 + u * s; };
    auto py = [&](float v) { return y0 + v * s; };

    /* 1. Rounded Anthracite Squircle Base */
    RectF sq(x0, y0, s, s);
    GraphicsPath basePath;
    AddRoundedRectPath(basePath, sq, s * 0.24f);
    LinearGradientBrush bgBr(PointF(x0, y0), PointF(x0 + s, y0 + s),
                             Color(255, 39, 44, 53), Color(255, 20, 23, 29));
    g.FillPath(&bgBr, &basePath);

    /* Subtle luminous teal rim */
    LinearGradientBrush rimBr(PointF(x0, y0), PointF(x0 + s, y0 + s),
                              Color(175, 45, 212, 191), Color(145, 16, 185, 129));
    Pen rimPen(&rimBr, s * 0.032f > 1.0f ? s * 0.032f : 1.0f);
    g.DrawPath(&rimPen, &basePath);

    /* 2. Four Frosted Perspective Glass Window Panes */
    LinearGradientBrush paneBr(PointF(px(0.20f), py(0.22f)), PointF(px(0.80f), py(0.78f)),
                               Color(145, 195, 208, 224), Color(82, 92, 104, 120));
    Pen paneEdge(Color(115, 255, 255, 255), s * 0.014f > 0.75f ? s * 0.014f : 0.75f);

    PointF tl[4] = { {px(0.24f), py(0.30f)}, {px(0.475f), py(0.27f)}, {px(0.475f), py(0.475f)}, {px(0.24f), py(0.48f)} };
    PointF bl[4] = { {px(0.24f), py(0.525f)}, {px(0.475f), py(0.52f)}, {px(0.475f), py(0.73f)}, {px(0.24f), py(0.70f)} };
    PointF tr[4] = { {px(0.525f), py(0.26f)}, {px(0.76f), py(0.23f)}, {px(0.76f), py(0.47f)}, {px(0.525f), py(0.475f)} };
    PointF br[4] = { {px(0.525f), py(0.52f)}, {px(0.76f), py(0.515f)}, {px(0.76f), py(0.76f)}, {px(0.525f), py(0.735f)} };

    g.FillPolygon(&paneBr, tl, 4); g.DrawPolygon(&paneEdge, tl, 4);
    g.FillPolygon(&paneBr, bl, 4); g.DrawPolygon(&paneEdge, bl, 4);
    g.FillPolygon(&paneBr, tr, 4); g.DrawPolygon(&paneEdge, tr, 4);
    g.FillPolygon(&paneBr, br, 4); g.DrawPolygon(&paneEdge, br, 4);

    /* 3. Luminous S-Curve Bridge Ribbon (Connecting Legacy Left -> Modern Right) */
    GraphicsPath archPath;
    archPath.AddBezier(
        PointF(px(0.15f), py(0.57f)),
        PointF(px(0.36f), py(0.72f)),
        PointF(px(0.58f), py(0.24f)),
        PointF(px(0.84f), py(0.44f)));

    /* Dark drop shadow under bridge for crisp figure-ground separation */
    Pen shadowPen(Color(150, 10, 14, 18), s * 0.115f);
    shadowPen.SetStartCap(Gdiplus::LineCapRound);
    shadowPen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawPath(&shadowPen, &archPath);

    /* Main Electric Teal -> Emerald Bridge Ribbon */
    LinearGradientBrush archBr(PointF(px(0.14f), py(0.60f)), PointF(px(0.86f), py(0.40f)),
                               Color(255, 45, 212, 191), Color(255, 16, 185, 129));
    Pen archPen(&archBr, s * 0.072f > 1.8f ? s * 0.072f : 1.8f);
    archPen.SetStartCap(Gdiplus::LineCapRound);
    archPen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawPath(&archPen, &archPath);

    /* Crisp white-cyan specular ridge along ribbon */
    if (s >= 22.0f) {
        Pen specPen(Color(195, 236, 254, 255), s * 0.018f > 0.8f ? s * 0.018f : 0.8f);
        specPen.SetStartCap(Gdiplus::LineCapRound);
        specPen.SetEndCap(Gdiplus::LineCapRound);
        g.DrawPath(&specPen, &archPath);
    }
}

} // namespace WinBridgeDS
