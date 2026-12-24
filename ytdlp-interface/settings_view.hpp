#pragma once
#include <functional>
#include <string>
#include <vector>
#include <memory>
#include <algorithm>
#include <cmath>
#include <nana/gui.hpp>
#include <nana/gui/drawing.hpp>
#include <nana/gui/widgets/panel.hpp>
#include "widgets.hpp"
#include "util.hpp"

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif


// 69 v2.21: Material-You style settings, drawn by hand (like the card view).
// A page is a list of items: section captions, option rows (icon + title + short explanation + a control on the right:
// switch, segmented buttons, drop-down, slider, text field, button), and visual pickers (quality cards, theme tiles,
// colour dots, chips). Every item reads and writes its value through callbacks, so the page is always in sync with conf.
// Icons are glyphs of the "Segoe MDL2 Assets" font that comes with Windows 10 and 11.
class settings_view : public nana::panel<true>
{
public:
	enum class K { caption, row, cards, tiles, swatches, chips, note, buttons, hero };
	enum class C { none, toggle, segmented, choice, slider, text, button };

	struct item
	{
		K k {K::row};
		C c {C::none};
		wchar_t icon {0};
		std::string title, sub;
		std::function<std::string()> sub_fn;                 // supporting text computed on paint (e.g. current folder)
		// toggle
		std::function<bool()> get_b;
		std::function<void(bool)> set_b;
		// segmented / choice / cards / tiles / swatches / buttons
		std::vector<std::string> options;
		std::vector<wchar_t> option_icons;
		std::vector<std::string> option_badges;              // cards: big text instead of an icon ("4K", "HD")
		int per_row {0};                                     // cards: how many per row (0 = as many as fit)
		std::function<int()> get_i;
		std::function<void(int)> set_i;
		// slider
		int lo {0}, hi {10};
		std::function<std::string(int)> fmt;
		// text
		std::function<std::string()> get_s;
		std::function<void(const std::string &)> set_s;
		std::string placeholder;
		bool mono {false};
		// button (row) / buttons (row of pills)
		std::string btn;
		std::function<void()> on_click;
		std::function<void(int)> on_index;
		// swatches / chips
		std::vector<nana::color> colors;
		std::function<bool(int)> get_m;
		std::function<void(int, bool)> set_m;
		// tiles: draws the preview of tile n in the rectangle
		std::function<void(nana::paint::graphics &, const nana::rectangle &, int)> draw_tile;
		std::function<bool()> visible, enabled;
	};

	// helpers to build items
	static item caption(std::string text) { item i; i.k = K::caption; i.title = std::move(text); return i; }
	static item note(std::string text, wchar_t icon = 0) { item i; i.k = K::note; i.title = std::move(text); i.icon = icon; return i; }
	static item toggle(wchar_t icon, std::string title, std::string sub, std::function<bool()> get, std::function<void(bool)> set)
	{
		item i; i.c = C::toggle; i.icon = icon; i.title = std::move(title); i.sub = std::move(sub); i.get_b = std::move(get); i.set_b = std::move(set); return i;
	}
	static item segmented(wchar_t icon, std::string title, std::string sub, std::vector<std::string> opts, std::function<int()> get, std::function<void(int)> set)
	{
		item i; i.c = C::segmented; i.icon = icon; i.title = std::move(title); i.sub = std::move(sub); i.options = std::move(opts);
		i.get_i = std::move(get); i.set_i = std::move(set); return i;
	}
	static item choice(wchar_t icon, std::string title, std::string sub, std::vector<std::string> opts, std::function<int()> get, std::function<void(int)> set)
	{
		item i {segmented(icon, std::move(title), std::move(sub), std::move(opts), std::move(get), std::move(set))}; i.c = C::choice; return i;
	}
	static item slider(wchar_t icon, std::string title, std::string sub, int lo, int hi, std::function<int()> get, std::function<void(int)> set,
		std::function<std::string(int)> fmt = {})
	{
		item i; i.c = C::slider; i.icon = icon; i.title = std::move(title); i.sub = std::move(sub); i.lo = lo; i.hi = hi;
		i.get_i = std::move(get); i.set_i = std::move(set); i.fmt = std::move(fmt); return i;
	}
	static item text(wchar_t icon, std::string title, std::string sub, std::function<std::string()> get, std::function<void(const std::string &)> set,
		std::string placeholder = {}, bool mono = false)
	{
		item i; i.c = C::text; i.icon = icon; i.title = std::move(title); i.sub = std::move(sub); i.get_s = std::move(get); i.set_s = std::move(set);
		i.placeholder = std::move(placeholder); i.mono = mono; return i;
	}
	static item button(wchar_t icon, std::string title, std::string sub, std::string btn, std::function<void()> click)
	{
		item i; i.c = C::button; i.icon = icon; i.title = std::move(title); i.sub = std::move(sub); i.btn = std::move(btn); i.on_click = std::move(click); return i;
	}
	static item link(wchar_t icon, std::string title, std::function<std::string()> sub, std::function<void()> click)
	{
		item i; i.c = C::none; i.icon = icon; i.title = std::move(title); i.sub_fn = std::move(sub); i.on_click = std::move(click); return i;
	}

	std::function<void()> on_changed; // after any value was changed by the user

	settings_view(nana::window parent)
	{
		create(parent, true);
		edit.create(*this, false);
		edit.multi_lines(false);
		edit.padding(0, util::scale(8), 0, util::scale(8));
		edit.events().key_press([this](const nana::arg_keyboard &arg)
		{
			if(arg.key == nana::keyboard::enter)
				commit_edit();
			else if(arg.key == nana::keyboard::escape)
			{
				edit_idx = npos;
				edit.hide();
				focus();
			}
		});
		edit.events().focus([this](const nana::arg_focus &arg)
		{
			if(!arg.getting)
				commit_edit();
		});

		dw = std::make_unique<nana::drawing>(*this);
		dw->draw([this](nana::paint::graphics &g) { paint(g); });

		events().mouse_wheel([this](const nana::arg_wheel &arg)
		{
			commit_edit();
			scroll_by(arg.upwards ? -util::scale(90) : util::scale(90));
		});
		events().mouse_move([this](const nana::arg_mouse &arg)
		{
			if(slider_drag != npos && arg.is_left_button())
			{
				slide_to(slider_drag, arg.pos.x);
				return;
			}
			const auto h {hit(arg.pos)};
			if(h.idx != hot.idx || h.part != hot.part)
			{
				hot = h;
				refresh();
			}
		});
		events().mouse_leave([this]
		{
			if(hot.idx != npos)
			{
				hot = {};
				refresh();
			}
		});
		events().mouse_down([this](const nana::arg_mouse &arg)
		{
			if(!arg.is_left_button())
				return;
			focus();
			const auto h {hit(arg.pos)};
			if(h.idx != npos && items[h.idx].c == C::slider && h.part == 0 && is_enabled(items[h.idx]))
			{
				slider_drag = h.idx;
				nana::api::set_capture(*this, true);
				slide_to(h.idx, arg.pos.x);
			}
			else press = h;
		});
		events().mouse_up([this](const nana::arg_mouse &arg)
		{
			if(slider_drag != npos)
			{
				slider_drag = npos;
				nana::api::release_capture(*this);
				return;
			}
			const auto h {hit(arg.pos)};
			if(arg.is_left_button() && h.idx != npos && h.idx == press.idx && h.part == press.part)
				activate(h, arg.pos);
			press = {};
		});
		events().resized([this](const nana::arg_resized &)
		{
			commit_edit();
			clamp_scroll();
			refresh();
		});
	}

	void page(std::string title, std::string subtitle, std::vector<item> list, bool keep_scroll = false)
	{
		commit_edit();
		page_title = std::move(title);
		page_sub = std::move(subtitle);
		items = std::move(list);
		if(!keep_scroll)
			offset = 0;
		hot = press = {};
		refresh();
	}

	void refresh() { nana::api::refresh_window(*this); }
	void commit() { commit_edit(); } // save the text field that is being edited

private:
	static constexpr size_t npos {static_cast<size_t>(-1)};
	struct hit_t { size_t idx {npos}; int part {-1}; };
	struct zone_t { nana::rectangle r; size_t idx; int part; }; // r in content coordinates

	std::unique_ptr<nana::drawing> dw;
	std::vector<item> items;
	std::string page_title, page_sub;
	std::vector<zone_t> zones;
	std::vector<nana::rectangle> value_rects; // per item: where the text field / slider track is (content coordinates)
	int offset {0}, content_h {0};
	hit_t hot, press;
	size_t slider_drag {npos}, edit_idx {npos};
	::widgets::Textbox edit;

	static bool is_visible(const item &i) { return !i.visible || i.visible(); }
	static bool is_enabled(const item &i) { return !i.enabled || i.enabled(); }

	int S(int v) const { return util::scale(v); }

	void changed()
	{
		if(on_changed)
			on_changed();
		refresh();
	}

	hit_t hit(const nana::point &p) const
	{
		for(const auto &z : zones)
			if(z.r.is_hit(p.x, p.y + offset))
				return {z.idx, z.part};
		return {};
	}

	void clamp_scroll()
	{
		offset = std::clamp(offset, 0, std::max(0, content_h - static_cast<int>(size().height)));
	}

	void scroll_by(int d)
	{
		const auto prev {offset};
		offset += d;
		clamp_scroll();
		if(prev != offset)
			refresh();
	}

	void slide_to(size_t idx, int x)
	{
		auto &it {items[idx]};
		if(idx >= value_rects.size())
			return;
		const auto &r {value_rects[idx]};
		const double t {std::clamp((x - r.x) / std::max(1.0, static_cast<double>(r.width)), 0.0, 1.0)};
		const int v {it.lo + static_cast<int>(std::lround(t * (it.hi - it.lo)))};
		if(it.get_i && it.get_i() != v && it.set_i)
		{
			it.set_i(v);
			changed();
		}
	}

	void commit_edit()
	{
		if(edit_idx == npos)
			return;
		const auto idx {edit_idx};
		edit_idx = npos;
		if(idx < items.size() && items[idx].set_s)
		{
			const auto text {edit.caption()};
			if(!items[idx].get_s || items[idx].get_s() != text)
			{
				auto fn {items[idx].set_s}; // the call may rebuild the page
				fn(text);
				if(on_changed)
					on_changed();
			}
		}
		edit.hide();
		refresh();
	}

	void activate(const hit_t &h, const nana::point &p)
	{
		auto &it {items[h.idx]};
		if(!is_enabled(it))
			return;
		commit_edit();
		if(it.k == K::row)
		{
			switch(it.c)
			{
			case C::toggle:
				if(it.set_b && it.get_b)
				{
					it.set_b(!it.get_b());
					changed();
				}
				break;
			case C::segmented:
				if(h.part >= 0 && it.set_i)
				{
					it.set_i(h.part);
					changed();
				}
				break;
			case C::choice:
			{
				::widgets::Menu m;
				m.item_pixels(S(26));
				const int cur {it.get_i ? it.get_i() : -1};
				for(size_t n {0}; n < it.options.size(); n++)
				{
					m.append(it.options[n], [this, &it, n](nana::menu::item_proxy)
					{
						if(it.set_i)
						{
							it.set_i(static_cast<int>(n));
							changed();
						}
					});
					m.check_style(n, nana::menu::checks::option);
					m.checked(n, static_cast<int>(n) == cur);
				}
				const auto &r {value_rects[h.idx]};
				m.popup_await(*this, r.x, r.y - offset + static_cast<int>(r.height));
				refresh();
				break;
			}
			case C::text:
			{
				const auto &r {value_rects[h.idx]};
				edit.move(nana::rectangle {r.x, r.y - offset, r.width, r.height});
				edit.typeface(nana::paint::font_info {it.mono ? "Consolas" : "Segoe UI", 10});
				edit.caption(it.get_s ? it.get_s() : std::string {});
				edit.bgcolor(::widgets::theme::is_dark() ? ::widgets::theme::fmbg.blend(nana::colors::white, .08) : nana::color {"#ffffff"});
				edit.fgcolor(::widgets::theme::tbfg);
				edit_idx = h.idx;
				edit.show();
				edit.focus();
				edit.select(true);
				break;
			}
			case C::button:
			case C::none:
				if(it.on_click)
				{
					auto fn {it.on_click}; // the call may rebuild the page (and destroy "it")
					fn();
				}
				refresh();
				break;
			default:
				break;
			}
		}
		else if(it.k == K::cards || it.k == K::tiles || it.k == K::swatches)
		{
			if(h.part >= 0 && it.set_i)
			{
				it.set_i(h.part);
				changed();
			}
		}
		else if(it.k == K::chips)
		{
			if(h.part >= 0 && it.set_m && it.get_m)
			{
				it.set_m(h.part, !it.get_m(h.part));
				changed();
			}
		}
		else if(it.k == K::buttons)
		{
			if(h.part >= 0 && it.on_index)
			{
				auto fn {it.on_index};
				fn(h.part);
				refresh();
			}
		}
		(void)p;
	}

	// ------------------------------------------------------------------ drawing
	void paint(nana::paint::graphics &g)
	{
		using namespace nana;
		using ::widgets::theme;
		zones.clear();
		value_rects.assign(items.size(), {});

		const bool dark {theme::is_dark()};
		const color bg {theme::fmbg};
		const color card {dark ? bg.blend(colors::white, .06) : bg.blend(colors::black, .04)};
		const color card_hot {dark ? bg.blend(colors::white, .09) : bg.blend(colors::black, .065)};
		const color text {dark ? color {"#ececf1"} : color {"#1b1b1f"}};
		const color dim {text.blend(bg, .42)};
		const color line {dark ? bg.blend(colors::white, .1) : bg.blend(colors::black, .1)};
		const color outline {dark ? bg.blend(colors::white, .3) : bg.blend(colors::black, .35)};
		const color accent {theme::nimbus};
		const color tonal {bg.blend(accent, dark ? .24 : .16)};
		const color on_tonal {dark ? accent.blend(colors::white, .45) : accent.blend(colors::black, .35)};
		const color on_accent {(accent.r() * 299 + accent.g() * 587 + accent.b() * 114) / 1000 > 150 ? color {"#111"} : color {"#fff"}};

		g.rectangle(true, bg);

		const paint::font_info f_page {"Segoe UI Semibold", 17}, f_pagesub {"Segoe UI", 10}, f_cap {"Segoe UI Semibold", 9.5},
			f_title {"Segoe UI", 10.5}, f_sub {"Segoe UI", 9}, f_ctl {"Segoe UI", 9.5}, f_ctl_b {"Segoe UI Semibold", 9.5},
			f_icon {"Segoe MDL2 Assets", 12}, f_icon_s {"Segoe MDL2 Assets", 9}, f_icon_l {"Segoe MDL2 Assets", 15}, f_badge {"Segoe UI Semibold", 13};

		const int W {static_cast<int>(size().width)};
		const int margin {S(28)};
		const int cw {std::min(W - 2 * margin, S(860))};
		const int x0 {std::max(margin, (W - cw) / 2)};
		int y {S(22)};

		auto ext = [&](const std::wstring &s) { return g.text_extent_size(s); };
		auto str = [&](int x, int yy, const std::wstring &s, const color &c) { g.string({x, yy - offset}, s, c); };
		auto glyph = [&](int cx, int cy, wchar_t ch, const color &c, const paint::font_info &f)
		{
			g.typeface(f);
			const std::wstring s(1, ch);
			const auto e {ext(s)};
			g.string({cx - static_cast<int>(e.width) / 2, cy - static_cast<int>(e.height) / 2 - offset}, s, c);
		};
		auto rr = [&](const rectangle &r, int rad, const color &border, bool solid, const color &fill)
		{
			const rectangle d {r.x, r.y - offset, r.width, r.height};
			g.round_rectangle(d, rad, rad, border, solid, fill);
		};
		auto fit = [&](const std::wstring &s, int maxw) -> std::wstring
		{
			if(static_cast<int>(ext(s).width) <= maxw)
				return s;
			std::wstring t {s};
			while(!t.empty() && static_cast<int>(ext(t + L"\u2026").width) > maxw)
				t.pop_back();
			return t + L"\u2026";
		};
		auto wrap = [&](const std::wstring &s, int maxw)
		{
			std::vector<std::wstring> lines;
			std::wstring cur, word;
			auto flush_word = [&]
			{
				if(word.empty())
					return;
				std::wstring test {cur.empty() ? word : cur + L' ' + word};
				if(!cur.empty() && static_cast<int>(ext(test).width) > maxw)
				{
					lines.push_back(cur);
					cur = word;
				}
				else cur = test;
				word.clear();
			};
			for(wchar_t ch : s)
			{
				if(ch == L'\n')
				{
					flush_word();
					lines.push_back(cur);
					cur.clear();
				}
				else if(ch == L' ')
					flush_word();
				else word += ch;
			}
			flush_word();
			if(!cur.empty())
				lines.push_back(cur);
			return lines;
		};

		// page title
		g.typeface(f_page);
		str(x0 + S(4), y, nana::to_wstring(page_title), text);
		y += static_cast<int>(ext(L"Ag").height) + S(2);
		if(!page_sub.empty())
		{
			g.typeface(f_pagesub);
			for(const auto &l : wrap(nana::to_wstring(page_sub), cw - S(8)))
			{
				str(x0 + S(4), y, l, dim);
				y += static_cast<int>(ext(L"Ag").height);
			}
		}
		y += S(8);

		// rows are grouped into rounded cards: a card runs from one non-row item to the next
		size_t i {0};
		while(i < items.size())
		{
			auto &it {items[i]};
			if(!is_visible(it))
			{
				i++;
				continue;
			}
			const bool en {is_enabled(it)};
			const color tx {en ? text : dim.blend(bg, .3)}, dx {en ? dim : dim.blend(bg, .4)};

			if(it.k == K::caption)
			{
				y += S(14);
				g.typeface(f_cap);
				str(x0 + S(6), y, nana::to_wstring(it.title), accent);
				y += static_cast<int>(ext(L"Ag").height) + S(8);
				i++;
				continue;
			}

			if(it.k == K::note || it.k == K::hero)
			{
				g.typeface(f_sub);
				const int lh {static_cast<int>(ext(L"Ag").height)};
				const int tx0 {x0 + S(it.icon ? 40 : 6)};
				const auto lines {wrap(nana::to_wstring(it.title), cw - (tx0 - x0) - S(10))};
				if(it.icon)
					glyph(x0 + S(18), y + lh / 2 + S(2), it.icon, dim, f_icon_s);
				for(const auto &l : lines)
				{
					str(tx0, y, l, dim);
					y += lh;
				}
				y += S(8);
				i++;
				continue;
			}

			if(it.k == K::cards)
			{
				const int n {static_cast<int>(it.options.size())};
				const int gap {S(10)};
				const int per_row {it.per_row > 0 ? std::min(n, it.per_row) : std::max(1, std::min(n, (cw + gap) / (S(104) + gap)))};
				const int w {(cw - (per_row - 1) * gap) / per_row}, h {S(84)};
				const int sel {it.get_i ? it.get_i() : -1};
				for(int k {0}; k < n; k++)
				{
					const rectangle r {x0 + (k % per_row) * (w + gap), y + (k / per_row) * (h + gap), static_cast<unsigned>(w), static_cast<unsigned>(h)};
					const bool on {k == sel}, hv {hot.idx == i && hot.part == k};
					rr(r, S(16), on ? accent : (hv ? outline : line), true, on ? bg.blend(accent, dark ? .16 : .1) : (hv ? card_hot : card));
					if(on)
						rr(rectangle {r.x + 1, r.y + 1, r.width - 2, r.height - 2}, S(15), accent, false, accent);
					const int cx {r.x + w / 2};
					if(k < static_cast<int>(it.option_badges.size()) && !it.option_badges[k].empty())
					{
						g.typeface(f_badge);
						const std::wstring b {nana::to_wstring(it.option_badges[k])};
						const auto e {ext(b)};
						str(cx - static_cast<int>(e.width) / 2, r.y + S(14), b, on ? on_tonal : tx);
					}
					else if(k < static_cast<int>(it.option_icons.size()))
						glyph(cx, r.y + S(28), it.option_icons[k], on ? on_tonal : tx, f_icon_l);
					g.typeface(on ? f_ctl_b : f_ctl);
					const std::wstring lbl {fit(nana::to_wstring(it.options[k]), w - S(10))};
					const auto e {ext(lbl)};
					str(cx - static_cast<int>(e.width) / 2, r.y + h - S(30), lbl, on ? text : dx);
					zones.push_back({r, i, k});
				}
				y += ((n + per_row - 1) / per_row) * (h + gap) + S(4);
				i++;
				continue;
			}

			if(it.k == K::tiles)
			{
				const int n {static_cast<int>(it.options.size())};
				const int gap {S(12)};
				const int w {(cw - (n - 1) * gap) / std::max(1, n)}, h {S(112)};
				const int sel {it.get_i ? it.get_i() : -1};
				for(int k {0}; k < n; k++)
				{
					const rectangle r {x0 + k * (w + gap), y, static_cast<unsigned>(w), static_cast<unsigned>(h)};
					const bool on {k == sel}, hv {hot.idx == i && hot.part == k};
					rr(r, S(16), on ? accent : (hv ? outline : line), true, hv && !on ? card_hot : card);
					if(on)
						rr(rectangle {r.x + 1, r.y + 1, r.width - 2, r.height - 2}, S(15), accent, false, accent);
					const rectangle pv {r.x + S(10), r.y + S(10) - offset, static_cast<unsigned>(w - S(20)), static_cast<unsigned>(h - S(44))};
					if(it.draw_tile)
						it.draw_tile(g, pv, k);
					g.typeface(on ? f_ctl_b : f_ctl);
					std::wstring lbl {nana::to_wstring(it.options[k])};
					if(on)
						lbl = std::wstring(1, L'\u2713') + L" " + lbl;
					lbl = fit(lbl, w - S(12));
					const auto e {ext(lbl)};
					str(r.x + (w - static_cast<int>(e.width)) / 2, r.y + h - S(28), lbl, on ? text : dx);
					zones.push_back({r, i, k});
				}
				y += h + S(8);
				i++;
				continue;
			}

			if(it.k == K::swatches)
			{
				const int d {S(32)}, gap {S(14)};
				const int sel {it.get_i ? it.get_i() : -1};
				int x {x0 + S(6)};
				for(int k {0}; k < static_cast<int>(it.colors.size()); k++)
				{
					const rectangle r {x, y, static_cast<unsigned>(d), static_cast<unsigned>(d)};
					const bool on {k == sel}, hv {hot.idx == i && hot.part == k};
					if(on || hv)
						rr(rectangle {x - S(4), y - S(4), static_cast<unsigned>(d + S(8)), static_cast<unsigned>(d + S(8))}, (d + S(8)) / 2, on ? it.colors[k] : outline, false, bg);
					rr(r, d / 2, it.colors[k], true, it.colors[k]);
					if(on)
					{
						const auto &c {it.colors[k]};
						const color ck {(c.r() * 299 + c.g() * 587 + c.b() * 114) / 1000 > 150 ? color {"#111"} : color {"#fff"}};
						glyph(x + d / 2, y + d / 2, L'\uE73E', ck, f_icon_s);
					}
					zones.push_back({r, i, k});
					x += d + gap;
					if(x + d > x0 + cw)
					{
						x = x0 + S(6);
						y += d + gap;
					}
				}
				y += d + S(12);
				i++;
				continue;
			}

			if(it.k == K::chips || it.k == K::buttons)
			{
				g.typeface(f_ctl);
				const int h {S(32)}, gap {S(8)};
				int x {x0 + (it.k == K::buttons ? 0 : S(2))};
				for(int k {0}; k < static_cast<int>(it.options.size()); k++)
				{
					const std::wstring lbl {nana::to_wstring(it.options[k])};
					const bool on {it.k == K::chips && it.get_m && it.get_m(k)}, hv {hot.idx == i && hot.part == k};
					const bool has_dot {k < static_cast<int>(it.colors.size())};
					const int w {static_cast<int>(ext(lbl).width) + S(26) + (has_dot ? S(18) : 0) + (on ? S(18) : 0)};
					if(x + w > x0 + cw)
					{
						x = x0 + S(2);
						y += h + gap;
					}
					const rectangle r {x, y, static_cast<unsigned>(w), static_cast<unsigned>(h)};
					const color fill {on ? bg.blend(has_dot ? it.colors[k] : accent, dark ? .22 : .14) : (hv ? card_hot : (it.k == K::buttons ? card : bg))};
					rr(r, it.k == K::buttons ? h / 2 : S(10), on ? (has_dot ? it.colors[k] : accent) : (hv ? outline : line), true, fill);
					int tx0 {x + S(13)};
					if(on)
					{
						glyph(tx0 + S(6), y + h / 2, L'\uE73E', text, f_icon_s);
						tx0 += S(18);
					}
					if(has_dot)
					{
						rr(rectangle {tx0, y + (h - S(10)) / 2, static_cast<unsigned>(S(10)), static_cast<unsigned>(S(10))}, S(5), it.colors[k], true, it.colors[k]);
						tx0 += S(18);
					}
					g.typeface(f_ctl);
					str(tx0, y + (h - static_cast<int>(ext(lbl).height)) / 2, lbl, en ? text : dx);
					zones.push_back({r, i, k});
					x += w + gap;
				}
				y += h + S(14);
				i++;
				continue;
			}

			// ---- a card of consecutive rows
			size_t j {i};
			std::vector<std::pair<size_t, int>> rows; // item, height
			g.typeface(f_sub);
			const int sub_lh {static_cast<int>(ext(L"Ag").height)};
			while(j < items.size() && (items[j].k == K::row || !is_visible(items[j])))
			{
				if(is_visible(items[j]))
				{
					const auto &r {items[j]};
					const std::string sub {r.sub_fn ? r.sub_fn() : r.sub};
					int h {sub.empty() ? S(54) : S(68)};
					if(r.c == C::text && !r.title.empty())
						h = S(96); // title on top, wide text field under it
					else if(!sub.empty())
					{
						const int sub_w {cw - S(76) - control_width(r)};
						const auto n {wrap(nana::to_wstring(sub), std::max(S(120), sub_w)).size()};
						if(n > 1)
							h += static_cast<int>(n - 1) * sub_lh;
					}
					rows.push_back({j, h});
				}
				j++;
			}
			int total {0};
			for(const auto &r : rows)
				total += r.second;
			rr(rectangle {x0, y, static_cast<unsigned>(cw), static_cast<unsigned>(total)}, S(20), card, true, card);
			int ry {y};
			for(size_t n {0}; n < rows.size(); n++)
			{
				const auto idx {rows[n].first};
				const int h {rows[n].second};
				auto &r {items[idx]};
				const bool ren {is_enabled(r)};
				const color rtx {ren ? text : dim.blend(bg, .3)}, rdx {ren ? dim : dim.blend(bg, .4)};
				const rectangle rowr {x0, ry, static_cast<unsigned>(cw), static_cast<unsigned>(h)};
				const bool hv {hot.idx == idx};
				const bool whole_row_clicks {r.c == C::toggle || r.c == C::choice || r.c == C::none || r.c == C::button};
				if(hv && ren && whole_row_clicks)
				{
					const int top_r {n == 0 ? S(20) : 0}, bot_r {n + 1 == rows.size() ? S(20) : 0};
					const int rad {std::max(top_r, bot_r)};
					if(rad)
						rr(rowr, rad, card_hot, true, card_hot);
					else g.rectangle(rectangle {rowr.x, rowr.y - offset, rowr.width, rowr.height}, true, card_hot);
					// keep the other corners square when only one end is rounded
					if(top_r && !bot_r)
						g.rectangle(rectangle {rowr.x, rowr.y + h / 2 - offset, rowr.width, static_cast<unsigned>(h - h / 2)}, true, card_hot);
					if(bot_r && !top_r)
						g.rectangle(rectangle {rowr.x, rowr.y - offset, rowr.width, static_cast<unsigned>(h / 2)}, true, card_hot);
				}
				if(n)
					g.line(point {x0 + S(70), ry - offset}, point {x0 + cw - S(18), ry - offset}, line);

				// leading icon in a tonal circle
				int tx0 {x0 + S(18)};
				const bool text_row {r.c == C::text && !r.title.empty()};
				const int icy {text_row ? ry + S(30) : ry + h / 2};
				if(r.icon)
				{
					const int d {S(38)};
					rr(rectangle {x0 + S(16), icy - d / 2, static_cast<unsigned>(d), static_cast<unsigned>(d)}, d / 2, ren ? tonal : line, true, ren ? tonal : line);
					glyph(x0 + S(16) + d / 2, icy, r.icon, ren ? on_tonal : rdx, f_icon);
					tx0 = x0 + S(70);
				}
				const int ctl_w {text_row ? 0 : control_width(r)};
				const int text_w {cw - (tx0 - x0) - ctl_w - S(24)};
				const std::string sub {r.sub_fn ? r.sub_fn() : r.sub};
				g.typeface(f_title);
				const int title_lh {static_cast<int>(ext(L"Ag").height)};
				std::vector<std::wstring> sublines;
				if(!sub.empty())
				{
					g.typeface(f_sub);
					sublines = wrap(nana::to_wstring(sub), std::max(S(120), text_w));
				}
				const int block_h {title_lh + static_cast<int>(sublines.size()) * sub_lh};
				int ty {text_row ? ry + S(12) : ry + (h - block_h) / 2};
				g.typeface(f_title);
				str(tx0, ty, fit(nana::to_wstring(r.title), text_w), rtx);
				ty += title_lh;
				g.typeface(f_sub);
				for(const auto &l : sublines)
				{
					str(tx0, ty, text_row ? fit(l, cw - (tx0 - x0) - S(24)) : l, rdx);
					ty += sub_lh;
				}

				// control on the right
				const int right {x0 + cw - S(20)};
				const int cy {ry + h / 2};
				switch(r.c)
				{
				case C::toggle:
				{
					const bool on {r.get_b && r.get_b()};
					const int tw {S(48)}, th {S(28)};
					const rectangle tr {right - tw, cy - th / 2, static_cast<unsigned>(tw), static_cast<unsigned>(th)};
					if(on)
					{
						rr(tr, th / 2, ren ? accent : dim, true, ren ? accent : dim);
						const int d {S(20)};
						rr(rectangle {tr.x + tw - d - S(4), cy - d / 2, static_cast<unsigned>(d), static_cast<unsigned>(d)}, d / 2, on_accent, true, on_accent);
						glyph(tr.x + tw - d / 2 - S(4), cy, L'\uE73E', ren ? accent : dim, paint::font_info {"Segoe MDL2 Assets", 7});
					}
					else
					{
						rr(tr, th / 2, outline, true, dark ? bg.blend(colors::white, .1) : bg.blend(colors::black, .06));
						const int d {S(14)};
						rr(rectangle {tr.x + S(7), cy - d / 2, static_cast<unsigned>(d), static_cast<unsigned>(d)}, d / 2, outline, true, outline);
					}
					zones.push_back({rowr, idx, 0});
					break;
				}
				case C::segmented:
				{
					g.typeface(f_ctl);
					const int sh {S(32)};
					std::vector<int> ws;
					int tot {0};
					const int cur {r.get_i ? r.get_i() : -1};
					for(size_t k {0}; k < r.options.size(); k++)
					{
						const int w {static_cast<int>(ext(nana::to_wstring(r.options[k])).width) + S(28) + (static_cast<int>(k) == cur ? S(16) : 0)};
						ws.push_back(w);
						tot += w;
					}
					int sx {right - tot};
					const rectangle whole {sx, cy - sh / 2, static_cast<unsigned>(tot), static_cast<unsigned>(sh)};
					rr(whole, sh / 2, outline, true, card);
					for(size_t k {0}; k < r.options.size(); k++)
					{
						const rectangle sr {sx, cy - sh / 2, static_cast<unsigned>(ws[k]), static_cast<unsigned>(sh)};
						const bool on {static_cast<int>(k) == cur}, shv {hot.idx == idx && hot.part == static_cast<int>(k)};
						if(on || shv)
						{
							const color f {on ? tonal : card_hot};
							const rectangle inner {sr.x + 1, sr.y + 1, sr.width - 2, sr.height - 2};
							if(k == 0 || k + 1 == r.options.size())
							{
								rr(inner, (sh - 2) / 2, f, true, f);
								// square the inner side
								const int half {static_cast<int>(inner.width) / 2};
								g.rectangle(rectangle {k == 0 ? inner.x + half : inner.x, inner.y - offset, static_cast<unsigned>(inner.width - half), inner.height}, true, f);
								if(k == 0 && r.options.size() == 1)
									rr(inner, (sh - 2) / 2, f, true, f);
							}
							else g.rectangle(rectangle {inner.x, inner.y - offset, inner.width, inner.height}, true, f);
						}
						if(k)
							g.line(point {sx, cy - sh / 2 + 1 - offset}, point {sx, cy + sh / 2 - 2 - offset}, outline);
						int lx {sx + S(14)};
						if(on)
						{
							glyph(lx + S(5), cy, L'\uE73E', on_tonal, f_icon_s);
							lx += S(16);
						}
						g.typeface(on ? f_ctl_b : f_ctl);
						const std::wstring lbl {nana::to_wstring(r.options[k])};
						str(lx, cy - static_cast<int>(ext(lbl).height) / 2, lbl, on ? on_tonal : rtx);
						zones.push_back({sr, idx, static_cast<int>(k)});
						sx += ws[k];
					}
					rr(whole, sh / 2, outline, false, outline);
					break;
				}
				case C::choice:
				{
					g.typeface(f_ctl);
					const int cur {r.get_i ? r.get_i() : -1};
					const std::wstring lbl {cur >= 0 && cur < static_cast<int>(r.options.size()) ? nana::to_wstring(r.options[cur]) : std::wstring {L"-"}};
					const int bw {std::min(S(240), static_cast<int>(ext(lbl).width) + S(48))}, bh {S(34)};
					const rectangle br {right - bw, cy - bh / 2, static_cast<unsigned>(bw), static_cast<unsigned>(bh)};
					rr(br, S(10), hv ? accent : outline, true, card);
					str(br.x + S(14), cy - static_cast<int>(ext(lbl).height) / 2, fit(lbl, bw - S(42)), rtx);
					glyph(br.x + bw - S(18), cy, L'\uE70D', rdx, f_icon_s);
					value_rects[idx] = br;
					zones.push_back({rowr, idx, 0});
					break;
				}
				case C::slider:
				{
					const int tw {S(230)}, vw {S(64)};
					const int v {r.get_i ? r.get_i() : r.lo};
					const double t {r.hi > r.lo ? std::clamp((v - r.lo) / static_cast<double>(r.hi - r.lo), 0.0, 1.0) : 0.0};
					const rectangle track {right - tw, cy - S(3), static_cast<unsigned>(tw - vw), static_cast<unsigned>(S(6))};
					value_rects[idx] = track;
					const int px {track.x + static_cast<int>(std::lround(t * track.width))};
					rr(track, S(3), line, true, dark ? bg.blend(colors::white, .16) : bg.blend(colors::black, .12));
					if(px > track.x)
						rr(rectangle {track.x, track.y, static_cast<unsigned>(px - track.x), track.height}, S(3), ren ? accent : dim, true, ren ? accent : dim);
					// stop marks for small ranges
					if(r.hi - r.lo <= 16)
						for(int s {r.lo}; s <= r.hi; s++)
						{
							const int mx {track.x + static_cast<int>(std::lround((s - r.lo) / static_cast<double>(r.hi - r.lo) * track.width))};
							rr(rectangle {mx - 1, cy - 1, 2u, 2u}, 1, s <= v ? on_accent : outline, true, s <= v ? on_accent : outline);
						}
					const int hd {S(slider_drag == idx ? 22 : 20)};
					rr(rectangle {px - S(2), cy - hd / 2, static_cast<unsigned>(S(4)), static_cast<unsigned>(hd)}, S(2), ren ? accent : dim, true, ren ? accent : dim);
					g.typeface(f_ctl_b);
					const std::wstring val {nana::to_wstring(r.fmt ? r.fmt(v) : std::to_string(v))};
					const auto e {ext(val)};
					const rectangle vr {right - vw + S(12), cy - S(14), static_cast<unsigned>(vw - S(12)), static_cast<unsigned>(S(28))};
					rr(vr, S(14), tonal, true, tonal);
					str(vr.x + (static_cast<int>(vr.width) - static_cast<int>(e.width)) / 2, cy - static_cast<int>(e.height) / 2, val, on_tonal);
					zones.push_back({rectangle {track.x - S(8), cy - S(16), track.width + S(16), static_cast<unsigned>(S(32))}, idx, 0});
					break;
				}
				case C::text:
				{
					const int fx {text_row ? tx0 : right - S(260)};
					const rectangle fr {fx, text_row ? ry + h - S(46) : cy - S(17), static_cast<unsigned>(right - fx), static_cast<unsigned>(S(34))};
					value_rects[idx] = fr;
					if(edit_idx == idx)
					{
						if(!edit.visible() || edit.size().height == 0)
							edit.move(rectangle {fr.x, fr.y - offset, fr.width, fr.height});
					}
					else
					{
						const bool fhv {hot.idx == idx};
						rr(fr, S(10), fhv ? accent : outline, true, dark ? bg.blend(colors::white, .03) : bg);
						g.typeface(paint::font_info {r.mono ? "Consolas" : "Segoe UI", 10});
						std::wstring val {nana::to_wstring(r.get_s ? r.get_s() : std::string {})};
						const bool empty {val.empty()};
						if(empty)
							val = nana::to_wstring(r.placeholder);
						val = fit(val, static_cast<int>(fr.width) - S(40));
						str(fr.x + S(12), fr.y + (static_cast<int>(fr.height) - static_cast<int>(ext(L"Ag").height)) / 2, val, empty ? rdx.blend(bg, .3) : rtx);
						glyph(fr.x + static_cast<int>(fr.width) - S(18), fr.y + static_cast<int>(fr.height) / 2, L'\uE70F', rdx, f_icon_s);
					}
					zones.push_back({fr, idx, 0});
					break;
				}
				case C::button:
				{
					g.typeface(f_ctl_b);
					const std::wstring lbl {nana::to_wstring(r.btn)};
					const int bw {static_cast<int>(ext(lbl).width) + S(36)}, bh {S(36)};
					const rectangle br {right - bw, cy - bh / 2, static_cast<unsigned>(bw), static_cast<unsigned>(bh)};
					rr(br, bh / 2, hv ? accent : tonal, true, hv ? accent : tonal);
					str(br.x + S(18), cy - static_cast<int>(ext(lbl).height) / 2, lbl, hv ? on_accent : on_tonal);
					zones.push_back({rowr, idx, 0});
					break;
				}
				case C::none:
					if(r.on_click)
					{
						glyph(right - S(8), cy, L'\uE76C', rdx, f_icon_s);
						zones.push_back({rowr, idx, 0});
					}
					break;
				}
				ry += h;
			}
			y += total + S(6);
			i = j;
		}
		content_h = y + S(30);
		clamp_scroll();

		// slim scroll indicator
		const int view_h {static_cast<int>(size().height)};
		if(content_h > view_h && view_h > 0)
		{
			const int track_h {view_h - S(8)};
			const int bar_h {std::max(S(30), track_h * view_h / content_h)};
			const int bar_y {S(4) + (track_h - bar_h) * offset / std::max(1, content_h - view_h)};
			g.round_rectangle(rectangle {W - S(7), bar_y, static_cast<unsigned>(S(4)), static_cast<unsigned>(bar_h)}, 2, 2, outline, true, outline);
		}
	}

	int control_width(const item &r)
	{
		switch(r.c)
		{
		case C::toggle: return S(56);
		case C::slider: return S(240);
		case C::choice: return S(200);
		case C::text: return S(270);
		case C::button: return S(150);
		case C::segmented:
		{
			nana::paint::graphics g {nana::size {1, 1}};
			g.typeface(nana::paint::font_info {"Segoe UI Semibold", 9.5});
			int tot {0};
			for(const auto &o : r.options)
				tot += static_cast<int>(g.text_extent_size(nana::to_wstring(o)).width) + S(28);
			return tot + S(24);
		}
		default: return S(30);
		}
	}
};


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
				g.round_rectangle(pill, ph / 2, ph / 2, on ? tonal : bg.blend(text, .08), true, on ? tonal : bg.blend(text, .08));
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
