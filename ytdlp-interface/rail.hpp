#pragma once
// 69 v2.21/2.22: navigation rail (settings window + main window) and the stat boxes of the main window
#include "aa.hpp"
#include <functional>
#include <string>
#include <vector>
#include <memory>
#include <nana/gui.hpp>
#include <nana/gui/drawing.hpp>
#include <nana/gui/widgets/panel.hpp>
#include "widgets.hpp"
#include "util.hpp"


// 69 v2.21: Material-You navigation rail (icon in a pill + label under it)
class nav_rail : public nana::panel<true>
{
public:
	struct dest { wchar_t icon; std::string label; };
	std::function<void(size_t)> on_select;

	nav_rail(nana::window parent)
	{
		create(parent, true);
		dw = std::make_unique<nana::drawing>(*this);
		dw->draw([this](nana::paint::graphics &g) { paint(g); });
		events().mouse_move([this](const nana::arg_mouse &arg)
		{
			const auto h {hit(arg.pos.y)};
			if(h != hot)
			{
				hot = h;
				nana::api::refresh_window(*this);
			}
		});
		events().mouse_leave([this] { hot = npos; nana::api::refresh_window(*this); });
		events().mouse_up([this](const nana::arg_mouse &arg)
		{
			const auto h {hit(arg.pos.y)};
			if(arg.is_left_button() && h != npos)
				select(h, true);
		});
	}

	void add(wchar_t icon, std::string label) { dests.push_back({icon, std::move(label)}); }
	size_t selected() const { return sel; }
	void select(size_t n, bool notify = false)
	{
		if(n >= dests.size())
			return;
		sel = n;
		nana::api::refresh_window(*this);
		if(notify && on_select)
			on_select(n);
	}

private:
	static constexpr size_t npos {static_cast<size_t>(-1)};
	std::vector<dest> dests;
	size_t sel {0}, hot {npos};
	std::unique_ptr<nana::drawing> dw;

	int item_h() const { return util::scale(66); }
	int top() const { return util::scale(18); }

	size_t hit(int y) const
	{
		if(y < top())
			return npos;
		const size_t n {static_cast<size_t>((y - top()) / item_h())};
		return n < dests.size() ? n : npos;
	}

	void paint(nana::paint::graphics &g)
	{
		using namespace nana;
		using ::widgets::theme;
		const bool dark {theme::is_dark()};
		const color bg {dark ? theme::fmbg.blend(colors::white, .03) : theme::fmbg.blend(colors::black, .025)};
		const color text {dark ? color {"#ececf1"} : color {"#1b1b1f"}};
		const color dim {text.blend(bg, .4)};
		const color accent {theme::nimbus};
		const color tonal {bg.blend(accent, dark ? .28 : .18)};
		const color on_tonal {dark ? accent.blend(colors::white, .45) : accent.blend(colors::black, .35)};
		g.rectangle(true, bg);
		const int W {static_cast<int>(size().width)};
		const paint::font_info fi {"Segoe MDL2 Assets", 13}, fl {"Segoe UI", 8.5}, flb {"Segoe UI Semibold", 8.5};
		for(size_t n {0}; n < dests.size(); n++)
		{
			const int y {top() + static_cast<int>(n) * item_h()};
			const bool on {n == sel}, hv {n == hot};
			const int pw {util::scale(56)}, ph {util::scale(32)};
			const rectangle pill {(W - pw) / 2, y + util::scale(4), static_cast<unsigned>(pw), static_cast<unsigned>(ph)};
			if(on || hv)
				aa::rr(g, pill, ph / 2, ph / 2, on ? tonal : bg.blend(text, .08), true, on ? tonal : bg.blend(text, .08));
			g.typeface(fi);
			const std::wstring ic(1, dests[n].icon);
			const auto e {g.text_extent_size(ic)};
			g.string({pill.x + (pw - static_cast<int>(e.width)) / 2, pill.y + (ph - static_cast<int>(e.height)) / 2}, ic, on ? on_tonal : dim);
			g.typeface(on ? flb : fl);
			const std::wstring lbl {nana::to_wstring(dests[n].label)};
			const auto le {g.text_extent_size(lbl)};
			g.string({(W - static_cast<int>(le.width)) / 2, pill.y + ph + util::scale(4)}, lbl, on ? text : dim);
		}
		g.line(point {W - 1, 0}, point {W - 1, static_cast<int>(size().height)}, dark ? bg.blend(colors::white, .08) : bg.blend(colors::black, .08));
	}
};


// 69 v2.22: row of stat boxes (Downloading / Waiting / Done / Failed or Speed); a box can be clicked
class kpi_bar : public nana::panel<true>
{
public:
	struct box { wchar_t icon; std::string value, label; int tone {0}; }; // tone: 0 accent, 1 green, 2 red
	std::function<std::vector<box>()> source;
	std::function<void(int)> on_click;
	int active {-1}; // highlighted box (a filter is on)

	kpi_bar(nana::window parent)
	{
		create(parent, true);
		dw = std::make_unique<nana::drawing>(*this);
		dw->draw([this](nana::paint::graphics &g) { paint(g); });
		events().mouse_move([this](const nana::arg_mouse &arg)
		{
			const int h {hit(arg.pos.x)};
			if(h != hot) { hot = h; nana::api::refresh_window(*this); }
		});
		events().mouse_leave([this] { hot = -1; nana::api::refresh_window(*this); });
		events().mouse_up([this](const nana::arg_mouse &arg)
		{
			const int h {hit(arg.pos.x)};
			if(arg.is_left_button() && h >= 0 && on_click)
				on_click(h);
		});
	}

	// repaints only when a number changed
	void update()
	{
		if(!source)
			return;
		auto now {source()};
		std::string sig;
		for(const auto &b : now)
			sig += b.value + '|' + b.label + '|';
		sig += std::to_string(active);
		if(sig != last_sig)
		{
			last_sig = sig;
			boxes = std::move(now);
			nana::api::refresh_window(*this);
		}
	}

private:
	std::unique_ptr<nana::drawing> dw;
	std::vector<box> boxes;
	std::string last_sig;
	int hot {-1};

	int box_w() const
	{
		const int n {static_cast<int>(boxes.empty() ? 4 : boxes.size())};
		return (static_cast<int>(size().width) - (n - 1) * util::scale(12)) / n;
	}
	int hit(int x) const
	{
		const int w {box_w()}, gap {util::scale(12)};
		if(w <= 0)
			return -1;
		const int n {x / (w + gap)};
		return (n >= 0 && n < static_cast<int>(boxes.size()) && x - n * (w + gap) <= w) ? n : -1;
	}

	void paint(nana::paint::graphics &g)
	{
		using namespace nana;
		using ::widgets::theme;
		const bool dark {theme::is_dark()};
		const color bg {theme::fmbg};
		g.rectangle(true, bg);
		const color card {dark ? bg.blend(colors::white, .06) : bg.blend(colors::black, .04)};
		const color card_hot {dark ? bg.blend(colors::white, .09) : bg.blend(colors::black, .07)};
		const color text {dark ? color {"#ececf1"} : color {"#1b1b1f"}};
		const color dim {text.blend(bg, .42)};
		const int H {static_cast<int>(size().height)}, w {box_w()}, gap {util::scale(12)}, R {util::scale(16)};
		const paint::font_info fv {"Segoe UI Semibold", 15}, fl {"Segoe UI", 9}, fi {"Segoe MDL2 Assets", 12};
		for(size_t n {0}; n < boxes.size(); n++)
		{
			const auto &b {boxes[n]};
			const color tone {b.tone == 1 ? color {"#3fcf6e"} : b.tone == 2 ? color {"#ff5468"} : theme::nimbus};
			const rectangle r {static_cast<int>(n) * (w + gap), 0, static_cast<unsigned>((std::max)(10, w)), static_cast<unsigned>(H)};
			const bool on {static_cast<int>(n) == active}, hv {static_cast<int>(n) == hot};
			const color fill {on ? bg.blend(tone, dark ? .2 : .12) : hv ? card_hot : card};
			aa::rr(g, r, R, R, on ? tone : fill, true, fill);
			const int d {(std::min)(H - util::scale(20), util::scale(40))};
			const rectangle ic {r.x + util::scale(14), (H - d) / 2, static_cast<unsigned>(d), static_cast<unsigned>(d)};
			const color circ {bg.blend(tone, dark ? .26 : .18)};
			aa::rr(g, ic, d / 2, d / 2, circ, true, circ);
			g.typeface(fi);
			const std::wstring gl(1, b.icon);
			const auto ge {g.text_extent_size(gl)};
			g.string({ic.x + (d - static_cast<int>(ge.width)) / 2, ic.y + (d - static_cast<int>(ge.height)) / 2}, gl, dark ? tone.blend(colors::white, .35) : tone.blend(colors::black, .25));
			const int tx {ic.x + d + util::scale(12)};
			g.typeface(fv);
			const auto ve {g.text_extent_size(nana::to_wstring(b.value))};
			g.typeface(fl);
			const auto le {g.text_extent_size(nana::to_wstring(b.label))};
			const int ty {(H - static_cast<int>(ve.height + le.height)) / 2};
			g.typeface(fv);
			g.string({tx, ty}, nana::to_wstring(b.value), text);
			g.typeface(fl);
			g.string({tx, ty + static_cast<int>(ve.height)}, nana::to_wstring(b.label), dim);
		}
	}
};
