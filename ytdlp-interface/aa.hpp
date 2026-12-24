#pragma once
// 69 v2.21: smooth (anti-aliased) rounded shapes with GDI+.
// nana's round_rectangle draws hard pixel steps, which made the round buttons and cards look jagged.
// aa::rr() has the same parameters as nana::paint::graphics::round_rectangle, so it is a drop-in replacement.

#include <algorithm>
#include <windows.h>
#include <objidl.h>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#include <nana/paint/graphics.hpp>

namespace aa
{
	inline void init()
	{
		static ULONG_PTR token {[]
		{
			Gdiplus::GdiplusStartupInput in;
			ULONG_PTR t {0};
			Gdiplus::GdiplusStartup(&t, &in, nullptr);
			return t;
		}()};
		(void)token;
	}

	// the first member of nana's drawable on Windows is the HDC it draws into
	inline HDC dc(nana::paint::graphics &g)
	{
		auto h {g.handle()};
		return h ? *reinterpret_cast<HDC *>(h) : nullptr;
	}

	inline Gdiplus::Color col(const nana::color &c)
	{
		return Gdiplus::Color(255, static_cast<BYTE>(std::clamp(c.r(), 0.0, 255.0)), static_cast<BYTE>(std::clamp(c.g(), 0.0, 255.0)),
			static_cast<BYTE>(std::clamp(c.b(), 0.0, 255.0)));
	}

	inline void add_rr(Gdiplus::GraphicsPath &p, float x, float y, float w, float h, float rad)
	{
		rad = (std::min)(rad, (std::min)(w, h) / 2.f);
		if(rad <= .5f)
		{
			p.AddRectangle(Gdiplus::RectF {x, y, w, h});
			return;
		}
		const float d {rad * 2};
		p.StartFigure();
		p.AddArc(x, y, d, d, 180, 90);
		p.AddArc(x + w - d, y, d, d, 270, 90);
		p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
		p.AddArc(x, y + h - d, d, d, 90, 90);
		p.CloseFigure();
	}

	inline void setup(Gdiplus::Graphics &gr)
	{
		gr.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		gr.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
	}

	// same as graphics::round_rectangle(r, rx, ry, border, solid, fill), but smooth
	inline void rr(nana::paint::graphics &g, const nana::rectangle &r, unsigned rx, unsigned /*ry*/,
		const nana::color &border, bool solid, const nana::color &fill)
	{
		HDC h {dc(g)};
		if(!h || r.width < 3 || r.height < 3)
		{
			g.round_rectangle(r, rx, rx, border, solid, fill);
			return;
		}
		init();
		Gdiplus::Graphics gr {h};
		setup(gr);
		const float x {static_cast<float>(r.x)}, y {static_cast<float>(r.y)}, w {static_cast<float>(r.width)}, hh {static_cast<float>(r.height)};
		if(solid)
		{
			Gdiplus::GraphicsPath p;
			add_rr(p, x, y, w, hh, static_cast<float>(rx));
			Gdiplus::SolidBrush b {col(fill)};
			gr.FillPath(&b, &p);
		}
		if(!solid || !(border == fill))
		{
			Gdiplus::GraphicsPath p;
			add_rr(p, x + .5f, y + .5f, w - 1, hh - 1, static_cast<float>(rx) - .5f);
			Gdiplus::Pen pen {col(border), 1.f};
			gr.DrawPath(&pen, &p);
		}
	}

	// paints what is outside the rounded corners of r with "outside" (for pictures drawn into a rounded card)
	inline void round_mask(nana::paint::graphics &g, const nana::rectangle &r, int rad, const nana::color &outside)
	{
		HDC h {dc(g)};
		const float x {static_cast<float>(r.x)}, y {static_cast<float>(r.y)}, w {static_cast<float>(r.width)}, hh {static_cast<float>(r.height)};
		const float R {(std::min)(static_cast<float>(rad), (std::min)(w, hh) / 2.f)};
		if(!h || R < 1)
			return;
		init();
		Gdiplus::Graphics gr {h};
		setup(gr);
		const float d {R * 2};
		Gdiplus::GraphicsPath p;
		// top left
		p.StartFigure(); p.AddLine(x, y + R, x, y); p.AddLine(x, y, x + R, y); p.AddArc(x, y, d, d, 270, -90); p.CloseFigure();
		// top right
		p.StartFigure(); p.AddLine(x + w - R, y, x + w, y); p.AddLine(x + w, y, x + w, y + R); p.AddArc(x + w - d, y, d, d, 0, -90); p.CloseFigure();
		// bottom right
		p.StartFigure(); p.AddLine(x + w, y + hh - R, x + w, y + hh); p.AddLine(x + w, y + hh, x + w - R, y + hh); p.AddArc(x + w - d, y + hh - d, d, d, 90, -90); p.CloseFigure();
		// bottom left
		p.StartFigure(); p.AddLine(x + R, y + hh, x, y + hh); p.AddLine(x, y + hh, x, y + hh - R); p.AddArc(x, y + hh - d, d, d, 180, -90); p.CloseFigure();
		Gdiplus::SolidBrush b {col(outside)};
		gr.FillPath(&b, &p);
	}
}
