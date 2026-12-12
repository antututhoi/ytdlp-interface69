#pragma once
#include <functional>
#include <string>
#include <algorithm>
#include <memory>
#include <map>
#include <set>
#include <cmath>
#include <cctype>
#include <cwctype>
#include <vector>
#include <nana/gui.hpp>
#include <nana/gui/drawing.hpp>
#include <nana/gui/widgets/panel.hpp>
#include "widgets.hpp"
#include "util.hpp"

// windows.h (pulled in by the includes above) defines min/max macros that break std::min/std::max;
// the rest of the project removes them in gui.hpp, but that happens after this header is included.
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif


// Card-style "thumbnail view" of the download queue. It owns no data: the GUI supplies the
// number of cards and the contents of each card through callbacks, and handles user actions
// (selection, double click, context menu) through the callbacks too, so the queue listbox
// remains the single source of truth.
// 69 v2.20: cards are shown in sections (items without a group first, then one section per group,
// each with a header that shows the group's folder); cards can be dragged onto a card or a header.
class thumb_grid : public nana::panel<true>
{
public:
	struct card_t
	{
		std::string num, title, status, site, format, note, ext, filesize, duration;
		const nana::paint::image *thumb {nullptr}, *icon {nullptr};
		bool selected {false}, checked {false};
		// per-item download folder button: 0 = hidden (folder shared by all items), 1 = default folder, 2 = own folder
		int folder_state {0};
		std::wstring folder;
		// real file details once the item is downloaded / found on disk (replace the estimated details line)
		std::string info1, info2;
		// per-item quality button text, e.g. "Default", "1080p", "1080p > 1440p" (shown when folder_state != 0)
		std::wstring quality;
		bool quality_custom {false};
		// 69 v2.20
		std::wstring group;                                   // empty = not in a group
		std::string orig_title;                               // original title when `title` is the English translation
		std::vector<std::pair<std::string, std::string>> subs; // available subtitles (code, name)
		std::set<std::string> subs_sel;                       // the ones that will be downloaded
	};

	std::function<size_t()> count;
	std::function<card_t(size_t)> card;
	std::function<void(size_t, bool ctrl, bool shift)> on_click;
	std::function<void(size_t)> on_dblclick;
	std::function<void(size_t, int x, int y)> on_context;
	std::function<void(size_t)> on_need_thumb; // called (from paint) for visible cards that have no thumbnail yet
	// the card's buttons were clicked (x, y: where to pop up a menu, widget coordinates)
	std::function<void(size_t, int x, int y)> on_folder_click, on_quality_click;
	// 69: a card's folder row was dragged onto another card (source index, target index)
	std::function<void(size_t, size_t)> on_folder_drop;
	// rubber-band selection / Ctrl+A: the cards to select (additive = keep the current selection)
	std::function<void(const std::vector<size_t> &, bool additive)> on_box_select;
	// 69 v2.20: groups and subtitle chips
	std::function<std::wstring(size_t)> group_of;                         // cheap: the item's group (empty = none)
	std::function<std::wstring(const std::wstring &)> group_folder;      // the folder the group's items use
	std::function<void(size_t, size_t)> on_card_drop;                     // card dragged onto another card
	std::function<void(size_t, const std::wstring &)> on_group_drop;      // card dragged onto a group header
	std::function<void(const std::wstring &, int x, int y)> on_group_folder_click, on_group_context;
	std::function<void(size_t, int chip, int x, int y)> on_sub_click;     // chip = index into card_t::subs, -1 = "more"
	std::function<void()> on_collapse_changed;                            // a group was folded / unfolded

	// 69: card size (0.55 .. 1.0) and folded groups (only the header is shown)
	std::set<std::wstring> collapsed;
	void zoom(double z) { zoom_ = std::clamp(z, 0.55, 1.0); build_layout(); clamp_scroll(); refresh(); }
	double zoom() const { return zoom_; }
	void toggle_group(const std::wstring &group)
	{
		if(!collapsed.erase(group))
			collapsed.insert(group);
		build_layout();
		clamp_scroll();
		refresh();
		if(on_collapse_changed)
			on_collapse_changed();
	}
	// fold or unfold every group
	void collapse_all(bool fold)
	{
		build_layout();
		if(fold)
		{
			for(const auto &s : layout)
				if(s.header)
					collapsed.insert(s.group);
		}
		else collapsed.clear();
		build_layout();
		clamp_scroll();
		refresh();
		if(on_collapse_changed)
			on_collapse_changed();
	}

	thumb_grid(nana::window parent)
	{
		create(parent, true);
		dw = std::make_unique<nana::drawing>(*this); // must be created after the widget itself
		dw->draw([this](nana::paint::graphics &g) { paint(g); });

		events().mouse_wheel([this](const nana::arg_wheel &arg)
		{
			scroll_by(arg.upwards ? -zs(70) : zs(70));
		});

		events().mouse_move([this](const nana::arg_mouse &arg)
		{
			build_layout();
			if(box_active)
			{
				if(!arg.is_left_button())
				{
					end_box();
					return;
				}
				if(arg.pos.y < 0)
					scroll_by(-zs(24));
				else if(arg.pos.y > static_cast<int>(size().height))
					scroll_by(zs(24));
				box_cur = {arg.pos.x, arg.pos.y + offset};
				update_box_selection();
				nana::api::refresh_window(*this);
				return;
			}
			if(drag_src != npos && arg.is_left_button())
			{
				if(!dragging && (std::abs(arg.pos.x - drag_from.x) > zs(8) || std::abs(arg.pos.y - drag_from.y) > zs(8)))
				{
					dragging = true;
					pending_btn = npos;
					nana::api::set_capture(*this, true);
				}
				if(dragging)
				{
					if(arg.pos.y < 0)
						scroll_by(-zs(24));
					else if(arg.pos.y > static_cast<int>(size().height))
						scroll_by(zs(24));
					hover = hit(arg.pos.x, arg.pos.y);
					hover_header = drag_card ? hit_header(arg.pos.x, arg.pos.y) : std::wstring {};
					hover_btn = npos;
					drag_pos = arg.pos;
					nana::api::refresh_window(*this);
					return;
				}
			}
			const auto idx {hit(arg.pos.x, arg.pos.y)};
			const auto bidx {hit_btn(arg.pos.x, arg.pos.y)};
			const auto hb {hit_header_btn(arg.pos.x, arg.pos.y)};
			if(idx != hover || bidx != hover_btn || hb != hover_hbtn)
			{
				hover = idx;
				hover_btn = bidx;
				hover_hbtn = hb;
				nana::api::refresh_window(*this);
			}
		});

		events().mouse_leave([this]
		{
			if(hover != npos || hover_btn != npos || !hover_hbtn.empty())
			{
				hover = hover_btn = npos;
				hover_hbtn.clear();
				nana::api::refresh_window(*this);
			}
		});

		events().mouse_down([this](const nana::arg_mouse &arg)
		{
			if(!arg.is_left_button() && arg.button != nana::mouse::right_button)
				return;
			build_layout();
			const auto idx {hit(arg.pos.x, arg.pos.y)};
			if(idx != npos && on_click)
			{
				// right click on an already-selected card keeps the multi-selection intact
				if(arg.is_left_button() || !card(idx).selected)
					on_click(idx, arg.ctrl, arg.shift);
			}
			focus();
			pending_hbtn.clear();
			if(arg.is_left_button() && idx != npos)
			{
				const auto key {hit_btn(arg.pos.x, arg.pos.y)};
				if(key != npos && key / keys_per_card == idx)
				{
					pending_btn = key; // acted on in mouse_up, so the menu doesn't open mid-click
					if(key % keys_per_card == 0)
					{
						drag_src = idx; // a folder row can be dragged onto another card (same folder)
						drag_card = false;
						drag_from = arg.pos;
					}
				}
				else
				{
					drag_src = idx; // the card itself can be dragged onto a card or a group header (same group + folder)
					drag_card = true;
					drag_from = arg.pos;
				}
			}
			if(arg.is_left_button() && idx == npos)
			{
				const auto hb {hit_header_btn(arg.pos.x, arg.pos.y)};
				if(!hb.empty())
					pending_hbtn = hb;
				else if(hit_header(arg.pos.x, arg.pos.y).empty() && on_box_select)
				{
					// click on empty space: start a selection box (like Explorer)
					box_active = true;
					box_moved = false;
					box_additive = arg.ctrl;
					box_origin = box_cur = {arg.pos.x, arg.pos.y + offset};
					box_last.clear();
					nana::api::set_capture(*this, true);
				}
			}
		});

		events().key_press([this](const nana::arg_keyboard &arg)
		{
			if(arg.ctrl && (arg.key == 'A' || arg.key == 'a') && on_box_select && count)
			{
				std::vector<size_t> all(count());
				for(size_t i {0}; i < all.size(); i++)
					all[i] = i;
				on_box_select(all, false);
			}
		});

		events().mouse_up([this](const nana::arg_mouse &arg)
		{
			build_layout();
			if(box_active)
			{
				end_box();
				return;
			}
			if(dragging)
			{
				const auto src {drag_src}, dst {hit(arg.pos.x, arg.pos.y)};
				const auto header {drag_card ? hit_header(arg.pos.x, arg.pos.y) : std::wstring {}};
				const bool was_card {drag_card};
				dragging = false;
				drag_src = pending_btn = npos;
				hover_header.clear();
				nana::api::release_capture(*this);
				if(was_card)
				{
					if(!header.empty() && on_group_drop)
						on_group_drop(src, header);
					else if(dst != npos && dst != src && on_card_drop)
						on_card_drop(src, dst);
				}
				else if(dst != npos && dst != src && on_folder_drop)
					on_folder_drop(src, dst);
				nana::api::refresh_window(*this);
				return;
			}
			drag_src = npos;
			if(arg.button == nana::mouse::right_button)
			{
				const auto header {hit_header(arg.pos.x, arg.pos.y)};
				if(!header.empty() && on_group_context)
					on_group_context(header, arg.pos.x, arg.pos.y);
				else if(on_context)
					on_context(hit(arg.pos.x, arg.pos.y), arg.pos.x, arg.pos.y);
			}
			else if(arg.is_left_button() && pending_btn == npos && pending_hbtn.empty() && hit(arg.pos.x, arg.pos.y) == npos)
			{
				const auto header {hit_header(arg.pos.x, arg.pos.y)}; // click on a group header: fold / unfold it
				if(!header.empty())
				{
					toggle_group(header);
					return;
				}
			}
			if(arg.is_left_button() && !pending_hbtn.empty())
			{
				const auto group {pending_hbtn};
				pending_hbtn.clear();
				if(hit_header_btn(arg.pos.x, arg.pos.y) == group && on_group_folder_click)
				{
					const auto &r {header_btns.at(group)};
					on_group_folder_click(group, r.x, r.y + static_cast<int>(r.height));
				}
			}
			else if(arg.is_left_button() && pending_btn != npos)
			{
				const auto key {pending_btn};
				pending_btn = npos;
				if(hit_btn(arg.pos.x, arg.pos.y) == key)
				{
					const auto &r {buttons.at(key)};
					const int mx {r.x}, my {r.y + static_cast<int>(r.height)};
					const size_t idx {key / keys_per_card}, slot {key % keys_per_card};
					if(slot == 0 && on_folder_click)
						on_folder_click(idx, mx, my);
					else if(slot == 1 && on_quality_click)
						on_quality_click(idx, mx, my);
					else if(slot >= 2 && on_sub_click)
						on_sub_click(idx, slot == keys_per_card - 1 ? -1 : static_cast<int>(slot - 2), mx, my);
				}
			}
		});

		events().dbl_click([this](const nana::arg_mouse &arg)
		{
			if(!arg.is_left_button())
				return;
			build_layout();
			const auto idx {hit(arg.pos.x, arg.pos.y)};
			if(idx != npos && on_dblclick && hit_btn(arg.pos.x, arg.pos.y) == npos)
				on_dblclick(idx);
		});

		events().resized([this](const nana::arg_resized &)
		{
			build_layout();
			clamp_scroll();
			nana::api::refresh_window(*this);
		});
	}

	void refresh() { nana::api::refresh_window(*this); }

	// make sure the card of the given index is fully visible
	void reveal(size_t idx)
	{
		build_layout();
		for(const auto &s : layout)
		{
			if(s.header || s.idx != idx)
				continue;
			const int top {s.r.y}, bottom {s.r.y + static_cast<int>(s.r.height)};
			const int view_h {static_cast<int>(size().height)};
			const int m {zs(16)};
			if(top < offset)
				offset = std::max(0, top - m);
			else if(bottom > offset + view_h)
				offset = bottom - view_h + m;
			clamp_scroll();
			refresh();
			return;
		}
	}

private:
	static constexpr size_t npos {static_cast<size_t>(-1)};
	static constexpr size_t keys_per_card {64}; // button key = card index * 64 + slot (0 folder, 1 quality, 2.. subtitle chips, 63 "more")

	std::unique_ptr<nana::drawing> dw;
	int offset {0};
	double zoom_ {1.0};
	int zs(int v) const { return std::max(1, static_cast<int>(std::lround(util::scale(v) * zoom_))); }
	size_t hover {npos}, hover_btn {npos}, pending_btn {npos};
	std::wstring hover_hbtn, pending_hbtn, hover_header;
	// 69: dragging a card (drag_card) or a card's folder row onto another card / a group header
	size_t drag_src {npos};
	bool dragging {false}, drag_card {false};
	nana::point drag_from, drag_pos;
	// buttons of the painted cards (widget coordinates)
	std::map<size_t, nana::rectangle> buttons;
	std::map<std::wstring, nana::rectangle> header_btns; // group -> folder button of its header

	// rubber-band selection state (content coordinates, i.e. including the scroll offset)
	bool box_active {false}, box_moved {false}, box_additive {false};
	nana::point box_origin, box_cur;
	std::vector<size_t> box_last;

	// 69: where every card and group header goes (content coordinates)
	struct slot_t
	{
		nana::rectangle r;
		size_t idx {npos};
		std::wstring group;
		bool header {false};
		size_t members {0}; // headers: number of items in the group
	};
	std::vector<slot_t> layout;
	int content_h {0};

	nana::rectangle box_rect_content() const
	{
		const int x1 {std::min(box_origin.x, box_cur.x)}, y1 {std::min(box_origin.y, box_cur.y)},
			x2 {std::max(box_origin.x, box_cur.x)}, y2 {std::max(box_origin.y, box_cur.y)};
		return {x1, y1, static_cast<unsigned>(x2 - x1), static_cast<unsigned>(y2 - y1)};
	}

	static bool overlap(const nana::rectangle &a, const nana::rectangle &b)
	{
		return a.x < b.x + static_cast<int>(b.width) && b.x < a.x + static_cast<int>(a.width) &&
			a.y < b.y + static_cast<int>(b.height) && b.y < a.y + static_cast<int>(a.height);
	}

	void update_box_selection()
	{
		const auto br {box_rect_content()};
		if(br.width < 4 && br.height < 4)
			return; // still a click, not a drag
		box_moved = true;
		std::vector<size_t> hits;
		for(const auto &s : layout)
			if(!s.header && overlap(s.r, br))
				hits.push_back(s.idx);
		std::sort(hits.begin(), hits.end());
		if(hits != box_last && !hits.empty())
		{
			box_last = hits;
			if(on_box_select)
				on_box_select(hits, box_additive);
		}
	}

	void end_box()
	{
		box_active = false;
		nana::api::release_capture(*this);
		nana::api::refresh_window(*this);
	}

	size_t hit_btn(int x, int y) const
	{
		for(const auto &[key, r] : buttons)
			if(r.is_hit(x, y))
				return key;
		return npos;
	}

	std::wstring hit_header_btn(int x, int y) const
	{
		for(const auto &[group, r] : header_btns)
			if(r.is_hit(x, y))
				return group;
		return {};
	}

	std::wstring hit_header(int x, int y) const
	{
		for(const auto &s : layout)
			if(s.header && s.r.is_hit(x, y + offset))
				return s.group;
		return {};
	}

	// body = thumbnail + details; below it a full-width row with the item's folder.
	// When the window is too narrow for thumbnail and details side by side, the details go under the thumbnail.
	struct geom_t { int cols {1}, card_w {0}, card_h {0}, thumb_w {0}, thumb_h {0}, gap {0}, margin {0}, body_h {0}, path_h {0}, pad {0}, header_h {0}; bool stacked {false}; };

	geom_t geometry() const
	{
		geom_t g;
		g.gap = zs(18);
		g.margin = zs(18);
		g.pad = zs(10);
		g.path_h = zs(38);
		g.header_h = zs(46);
		g.body_h = zs(176);
		g.thumb_h = g.body_h - 2 * g.pad;
		g.thumb_w = g.thumb_h * 16 / 9;
		const int avail {std::max(1, static_cast<int>(size().width) - 2 * g.margin)};
		const int min_card_w {g.thumb_w + zs(340)};
		if(avail < min_card_w)
		{
			g.stacked = true;
			g.cols = 1;
			g.card_w = avail;
			g.thumb_w = std::max(1, avail - 2 * g.pad);
			g.thumb_h = std::min(g.thumb_w * 9 / 16, zs(220));
			g.body_h = g.thumb_h + g.pad + zs(170);
		}
		else
		{
			g.cols = std::max(1, (avail + g.gap) / (min_card_w + g.gap));
			g.card_w = (avail - (g.cols - 1) * g.gap) / g.cols;
		}
		g.card_h = g.body_h + g.path_h;
		return g;
	}

	// cards without a group first, then one section per group (in the order the groups first appear)
	void build_layout()
	{
		layout.clear();
		const auto g {geometry()};
		const size_t n {count ? count() : 0};
		std::vector<size_t> loose;
		std::vector<std::wstring> order;
		std::map<std::wstring, std::vector<size_t>> members;
		for(size_t i {0}; i < n; i++)
		{
			const auto grp {group_of ? group_of(i) : std::wstring {}};
			if(grp.empty())
				loose.push_back(i);
			else
			{
				if(!members.contains(grp))
					order.push_back(grp);
				members[grp].push_back(i);
			}
		}
		int y {g.margin};
		auto place_cards = [&](const std::vector<size_t> &v)
		{
			for(size_t k {0}; k < v.size(); k++)
			{
				const int row {static_cast<int>(k / g.cols)}, col {static_cast<int>(k % g.cols)};
				layout.push_back({nana::rectangle {g.margin + col * (g.card_w + g.gap), y + row * (g.card_h + g.gap),
					static_cast<unsigned>(g.card_w), static_cast<unsigned>(g.card_h)}, v[k], {}, false, 0});
			}
			const int rows {static_cast<int>((v.size() + g.cols - 1) / g.cols)};
			if(rows)
				y += rows * (g.card_h + g.gap);
		};
		place_cards(loose);
		for(const auto &grp : order)
		{
			if(y > g.margin)
				y += zs(6);
			const int w {std::max(1, static_cast<int>(size().width) - 2 * g.margin)};
			layout.push_back({nana::rectangle {g.margin, y, static_cast<unsigned>(w), static_cast<unsigned>(g.header_h)}, npos, grp, true, members[grp].size()});
			y += g.header_h + zs(10);
			if(!collapsed.contains(grp))
				place_cards(members[grp]);
		}
		content_h = layout.empty() ? 0 : y - g.gap + g.margin;
	}

	void clamp_scroll()
	{
		const int maxoff {std::max(0, content_h - static_cast<int>(size().height))};
		offset = std::clamp(offset, 0, maxoff);
	}

	void scroll_by(int delta)
	{
		const auto prev {offset};
		offset += delta;
		clamp_scroll();
		if(offset != prev)
			nana::api::refresh_window(*this);
	}

	size_t hit(int x, int y) const
	{
		for(const auto &s : layout)
			if(!s.header && s.r.is_hit(x, y + offset))
				return s.idx;
		return npos;
	}

	// pixels outside a rounded corner get the colour of what's behind the card
	static void round_mask(nana::paint::graphics &g, const nana::rectangle &r, int rad, const nana::color &outside)
	{
		const int w {static_cast<int>(r.width)}, h {static_cast<int>(r.height)};
		rad = std::min(rad, std::min(w, h) / 2);
		for(int dy {0}; dy < rad; dy++)
		{
			const double yy {rad - dy - 0.5};
			const int dx {rad - static_cast<int>(std::floor(std::sqrt(std::max(0.0, static_cast<double>(rad) * rad - yy * yy)) + 0.5))};
			if(dx <= 0)
				continue;
			const unsigned uw {static_cast<unsigned>(dx)};
			g.rectangle(nana::rectangle {r.x, r.y + dy, uw, 1}, true, outside);
			g.rectangle(nana::rectangle {r.x + w - dx, r.y + dy, uw, 1}, true, outside);
			g.rectangle(nana::rectangle {r.x, r.y + h - 1 - dy, uw, 1}, true, outside);
			g.rectangle(nana::rectangle {r.x + w - dx, r.y + h - 1 - dy, uw, 1}, true, outside);
		}
	}

	// "youtube.com" -> "YOUTUBE"
	static std::wstring site_tag(const std::string &site)
	{
		std::string s {site};
		const auto last {s.rfind('.')};
		if(last != std::string::npos)
		{
			s.erase(last);
			const auto prev {s.rfind('.')};
			if(prev != std::string::npos)
				s.erase(0, prev + 1);
		}
		for(auto &ch : s)
			ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
		return nana::to_wstring(s);
	}

	static std::wstring status_tag(const std::string &status)
	{
		if(status.empty() || status == "queued" || status == "...")
			return L"QUEUED";
		if(status == "done" || status == "complete" || status == "completed")
			return L"DONE";
		if(status == "already downloaded")
			return L"ON DISK";
		if(status.starts_with("error") || status.find("fail") != std::string::npos)
			return L"ERROR";
		if(status.starts_with("stopped"))
			return L"STOPPED";
		if(status == "skip")
			return L"SKIPPED";
		std::string s {status};
		for(auto &ch : s)
			ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
		return nana::to_wstring(s);
	}

	// longest prefix of str (with an ellipsis if cut) that fits in max_w pixels
	static std::wstring fit(nana::paint::graphics &g, const std::wstring &str, int max_w)
	{
		if(str.empty() || static_cast<int>(g.text_extent_size(str).width) <= max_w)
			return str;
		size_t lo {0}, hi {str.size()};
		while(lo < hi)
		{
			const size_t mid {(lo + hi + 1) / 2};
			if(static_cast<int>(g.text_extent_size(str.substr(0, mid) + L"\u2026").width) <= max_w)
				lo = mid;
			else hi = mid - 1;
		}
		return str.substr(0, lo) + L"\u2026";
	}

	// 69: splits str into lines of max_w pixels (prefers to break after dot / bullet separators or spaces)
	static std::vector<std::wstring> wrap(nana::paint::graphics &g, std::wstring str, int max_w)
	{
		std::vector<std::wstring> out;
		while(!str.empty())
		{
			if(static_cast<int>(g.text_extent_size(str).width) <= max_w || max_w < 10)
			{
				out.push_back(str);
				break;
			}
			size_t lo {1}, hi {str.size()};
			while(lo < hi)
			{
				const size_t mid {(lo + hi + 1) / 2};
				if(static_cast<int>(g.text_extent_size(str.substr(0, mid)).width) <= max_w)
					lo = mid;
				else hi = mid - 1;
			}
			size_t cut {lo};
			const auto sep1 {str.rfind(L'\u00B7', cut)}, sep2 {str.rfind(L'\u2022', cut)};
			const auto sep {sep1 == std::wstring::npos ? sep2 : (sep2 == std::wstring::npos ? sep1 : std::max(sep1, sep2))};
			const auto space {str.rfind(L' ', cut)};
			if(sep != std::wstring::npos && sep > cut / 3)
				cut = sep + 1;
			else if(space != std::wstring::npos && space > cut / 2)
				cut = space;
			out.push_back(str.substr(0, cut));
			str.erase(0, cut);
			while(!str.empty() && str.front() == L' ')
				str.erase(0, 1);
		}
		return out;
	}

	// splits str into at most two lines of max_w pixels
	static std::pair<std::wstring, std::wstring> two_lines(nana::paint::graphics &g, const std::wstring &str, int max_w)
	{
		if(static_cast<int>(g.text_extent_size(str).width) <= max_w)
			return {str, L""};
		size_t lo {1}, hi {str.size()};
		while(lo < hi)
		{
			const size_t mid {(lo + hi + 1) / 2};
			if(static_cast<int>(g.text_extent_size(str.substr(0, mid)).width) <= max_w)
				lo = mid;
			else hi = mid - 1;
		}
		size_t cut {lo};
		const auto space {str.rfind(L' ', cut)};
		if(space != std::wstring::npos && space > cut / 2)
			cut = space;
		auto rest {str.substr(cut)};
		while(!rest.empty() && rest.front() == L' ')
			rest.erase(0, 1);
		return {str.substr(0, cut), fit(g, rest, max_w)};
	}

	void paint(nana::paint::graphics &g)
	{
		using namespace nana;
		using ::widgets::theme;

		const bool dark {theme::is_dark()};
		const color bg {theme::lbbg};
		g.rectangle(true, bg);
		if(!count)
			return;

		build_layout();
		buttons.clear();
		header_btns.clear();
		clamp_scroll();
		const auto geo {geometry()};
		const int view_h {static_cast<int>(size().height)};

		const color card_bg {dark ? bg.blend(colors::white, .055) : bg.blend(colors::black, .035)},
			card_hover {dark ? bg.blend(colors::white, .09) : bg.blend(colors::black, .065)},
			text_fg {theme::lbfg},
			dim_fg {theme::lbfg.blend(bg, .45)},
			line_clr {dark ? bg.blend(colors::white, .13) : bg.blend(colors::black, .14)},
			accent {theme::lbselfg},
			on_accent {(accent.r() * 299 + accent.g() * 587 + accent.b() * 114) / 1000 > 150 ? color {"#000"} : color {"#fff"}};

		const paint::font_info f_title {"Segoe UI Semibold", std::max(8.0, 12 * zoom_)}, f_small {"Segoe UI", std::max(7.0, 9 * zoom_)},
			f_badge {"Segoe UI Semibold", std::max(6.5, 8 * zoom_)}, f_group {"Segoe UI Semibold", std::max(9.0, 13 * zoom_)};
		const int pad {geo.pad};
		const int R {zs(14)};

		g.typeface(f_badge);
		const int badge_lh {static_cast<int>(g.text_extent_size(L"Ag").height)};

		// rounded "pill" label; returns its width
		auto pill = [&](const std::wstring &text, int px, int py, const color &fg, const color &border, const color &fill, bool dot) -> int
		{
			g.typeface(f_badge);
			const auto ext {g.text_extent_size(text)};
			const int ph {badge_lh + zs(6)}, dotw {dot ? zs(10) : 0};
			const int pw {static_cast<int>(ext.width) + zs(16) + dotw};
			const rectangle pr {px, py, static_cast<unsigned>(pw), static_cast<unsigned>(ph)};
			g.round_rectangle(pr, ph / 2, ph / 2, border, true, fill);
			if(dot)
			{
				const int ds {zs(6)};
				g.round_rectangle(rectangle {px + zs(8), py + (ph - ds) / 2, static_cast<unsigned>(ds), static_cast<unsigned>(ds)}, ds / 2, ds / 2, fg, true, fg);
			}
			g.string({px + zs(8) + dotw, py + zs(3)}, text, fg);
			return pw;
		};

		for(const auto &slot : layout)
		{
			const rectangle r {slot.r.x, slot.r.y - offset, slot.r.width, slot.r.height};
			if(r.y + static_cast<int>(r.height) < 0)
				continue;
			if(r.y > view_h)
				break;

			// ---------- group header ----------
			if(slot.header)
			{
				const bool drop_target {dragging && drag_card && hover_header == slot.group};
				if(drop_target)
					g.round_rectangle(r, R, R, accent, true, bg.blend(accent, dark ? .16 : .12));
				else g.line(point {r.x, r.y + static_cast<int>(r.height) - 1}, point {r.x + static_cast<int>(r.width) - 1, r.y + static_cast<int>(r.height) - 1}, line_clr);
				int hx {r.x + (drop_target ? pad : 0)};
				{
					// fold / unfold arrow
					const bool folded {collapsed.contains(slot.group)};
					const int a {zs(5)}, cx {hx + zs(8)}, cy {r.y + static_cast<int>(r.height) / 2};
					for(int k {0}; k <= a; k++)
					{
						if(folded) // pointing right
							g.line(point {cx - a / 2 + k, cy - (a - k)}, point {cx - a / 2 + k, cy + (a - k)}, text_fg);
						else // pointing down
							g.line(point {cx - (a - k), cy - a / 2 + k}, point {cx + (a - k), cy - a / 2 + k}, text_fg);
					}
					hx += zs(22);
				}
				const int ph {badge_lh + zs(6)};
				hx += pill(L"GROUP", hx, r.y + (static_cast<int>(r.height) - ph) / 2, accent, accent, drop_target ? bg.blend(accent, .16) : bg, false) + zs(10);
				g.typeface(f_group);
				const int glh {static_cast<int>(g.text_extent_size(L"Ag").height)};
				const std::wstring count_txt {L"  ·  " + std::to_wstring(slot.members) + (slot.members == 1 ? L" item" : L" items")};
				// folder button on the right
				std::wstring folder {group_folder ? group_folder(slot.group) : std::wstring {}};
				g.typeface(f_small);
				const int small_lh {static_cast<int>(g.text_extent_size(L"Ag").height)};
				const int bh {small_lh + zs(10)};
				const int max_bw {static_cast<int>(r.width) * 45 / 100};
				const std::wstring blabel {fit(g, drop_target ? std::wstring {L"Drop: same group and folder"} : folder, max_bw - zs(40))};
				const int bw {static_cast<int>(g.text_extent_size(blabel).width) + zs(42)};
				const rectangle br {r.x + static_cast<int>(r.width) - bw - (drop_target ? pad : 0), r.y + (static_cast<int>(r.height) - bh) / 2, static_cast<unsigned>(bw), static_cast<unsigned>(bh)};
				const bool bhov {hover_hbtn == slot.group};
				g.round_rectangle(br, bh / 2, bh / 2, bhov ? accent : line_clr, true, bhov ? bg.blend(accent, .14) : bg.blend(colors::white, dark ? .05 : 0));
				{
					const int iw {zs(14)}, ih {zs(10)}, ix {br.x + zs(12)}, iy {br.y + (bh - ih) / 2};
					g.rectangle(rectangle {ix, iy, static_cast<unsigned>(iw / 2), static_cast<unsigned>(zs(3))}, true, accent);
					g.round_rectangle(rectangle {ix, iy + zs(2), static_cast<unsigned>(iw), static_cast<unsigned>(ih - zs(2))}, 2, 2, accent, true, accent);
				}
				g.string({br.x + zs(32), br.y + (bh - small_lh) / 2}, blabel, text_fg);
				header_btns[slot.group] = br;
				// group name (bold) + number of items
				g.typeface(f_group);
				const int name_max {br.x - hx - zs(16) - static_cast<int>(g.text_extent_size(count_txt).width)};
				const std::wstring name {fit(g, slot.group, std::max(20, name_max))};
				const int ty {r.y + (static_cast<int>(r.height) - glh) / 2};
				g.string({hx, ty}, name, text_fg);
				const int name_w {static_cast<int>(g.text_extent_size(name).width)};
				g.typeface(f_small);
				g.string({hx + name_w, ty + zs(3)}, count_txt, dim_fg);
				continue;
			}

			// ---------- card ----------
			const size_t i {slot.idx};
			const int x {r.x}, y {r.y};
			auto c {card(i)};

			const int skind {::widgets::status_kind(c.status)};
			const color sclr {skind ? ::widgets::status_color(skind) : accent};
			const bool hot {c.selected || i == hover};
			const color fill {hot ? card_hover : card_bg};
			const bool drop_target {dragging && hover == i && drag_src != i};
			const color edge {drop_target || c.selected ? accent : (skind ? fill.blend(sclr, dark ? .45 : .4) : line_clr)};

			// body + soft glow in the status colour (accent while queued), fading down
			g.rectangle(r, true, fill);
			g.gradual_rectangle(rectangle {r.x, r.y, r.width, static_cast<unsigned>(geo.body_h * 3 / 4)}, fill.blend(sclr, dark ? (skind ? .26 : .14) : .12), fill, true);
			round_mask(g, r, R, bg);
			g.round_rectangle(r, R, R, edge, false, edge);
			if(drop_target)
				g.round_rectangle(rectangle {r.x + 1, r.y + 1, r.width - 2, r.height - 2}, R, R, accent, false, accent);

			// thumbnail (left, or on top when the window is narrow), rounded
			const rectangle tr {x + pad, y + pad, static_cast<unsigned>(geo.thumb_w), static_cast<unsigned>(geo.thumb_h)};
			if(c.thumb && !c.thumb->empty())
			{
				const auto isz {c.thumb->size()};
				rectangle src {0, 0, isz.width, isz.height};
				const long long tw {static_cast<long long>(tr.width)}, th {static_cast<long long>(tr.height)};
				if(isz.width * th > isz.height * tw)
				{
					src.width = static_cast<unsigned>(isz.height * tw / th);
					src.x = static_cast<int>((isz.width - src.width) / 2);
				}
				else
				{
					src.height = static_cast<unsigned>(isz.width * th / tw);
					src.y = static_cast<int>((isz.height - src.height) / 2);
				}
				c.thumb->stretch(src, g, tr);
			}
			else
			{
				g.rectangle(tr, true, dark ? bg.blend(colors::white, .03) : bg.blend(colors::black, .08));
				g.typeface(f_badge);
				const std::wstring label {site_tag(c.site.empty() ? std::string {"video"} : c.site)};
				const auto ext {g.text_extent_size(label)};
				g.string({tr.x + (static_cast<int>(tr.width) - static_cast<int>(ext.width)) / 2,
					tr.y + (static_cast<int>(tr.height) - static_cast<int>(ext.height)) / 2}, label, dim_fg);
			}
			round_mask(g, tr, zs(10), fill.blend(sclr, dark ? (skind ? .2 : .1) : .08));

			// small dark badges on the thumbnail: number (top-left), duration (bottom-right)
			g.typeface(f_badge);
			auto badge = [&](const std::wstring &text, int bx, int by, bool right_align)
			{
				const auto bext {g.text_extent_size(text)};
				const int bw {static_cast<int>(bext.width) + zs(12)}, bh {static_cast<int>(bext.height) + zs(4)};
				const rectangle br {right_align ? bx - bw : bx, by - (right_align ? bh : 0), static_cast<unsigned>(bw), static_cast<unsigned>(bh)};
				g.round_rectangle(br, bh / 2, bh / 2, color {"#000"}, true, color {"#000"});
				g.string({br.x + zs(6), br.y + zs(2)}, text, colors::white);
			};
			badge(L"#" + nana::to_wstring(c.num), tr.x + zs(7), tr.y + zs(7), false);
			if(!c.duration.empty())
				badge(nana::to_wstring(c.duration), tr.x + static_cast<int>(tr.width) - zs(7), tr.y + static_cast<int>(tr.height) - zs(7), true);

			// details area
			const int text_x {geo.stacked ? x + pad + zs(4) : x + pad + geo.thumb_w + zs(14)};
			const int text_w {geo.stacked ? geo.card_w - 2 * pad - zs(8) : geo.card_w - geo.thumb_w - pad - zs(14) - pad - zs(4)};
			const int body_bottom {y + geo.body_h};
			int ty {geo.stacked ? y + pad + geo.thumb_h + zs(10) : y + zs(12)};
			const int btn_h {zs(24)};
			const int btn_y {body_bottom - zs(14) - btn_h};

			if(text_w >= zs(60))
			{
				// pills: status (with a dot) and site
				const int ph {badge_lh + zs(6)};
				int px {text_x};
				const color pfill {fill.blend(sclr, dark ? .1 : .06)};
				px += pill(status_tag(c.status), px, ty, skind ? sclr : dim_fg, skind ? sclr.blend(fill, .35) : line_clr, pfill, true) + zs(6);
				if(c.icon && !c.icon->empty())
				{
					const int isz {zs(14)};
					c.icon->stretch(rectangle {c.icon->size()}, g, rectangle {px + zs(2), ty + (ph - isz) / 2, static_cast<unsigned>(isz), static_cast<unsigned>(isz)});
					px += isz + zs(6);
				}
				if(!c.site.empty())
					pill(fit(g, site_tag(c.site), std::max(10, text_x + text_w - px - zs(20))), px, ty, dim_fg, line_clr, fill, false);
				ty += ph + zs(7);

				// title (bold, two lines) and, when translated, the original title (dim)
				g.typeface(f_title);
				const int title_lh {static_cast<int>(g.text_extent_size(L"Ag").height)};
				auto [l1, l2] {two_lines(g, nana::to_wstring(c.title.empty() ? std::string {"---"} : c.title), text_w)};
				const color title_fg {c.checked ? dim_fg : text_fg}; // "checked" items (done/skipped) are dimmed
				g.string({text_x, ty}, l1, title_fg);
				ty += title_lh;
				if(!l2.empty())
				{
					g.string({text_x, ty}, l2, title_fg);
					ty += title_lh;
				}
				g.typeface(f_small);
				const int small_lh {static_cast<int>(g.text_extent_size(L"Ag").height)};
				if(!c.orig_title.empty())
				{
					g.string({text_x, ty}, fit(g, nana::to_wstring(c.orig_title), text_w), dim_fg.blend(bg, .25));
					ty += small_lh;
				}
				ty += zs(3);

				// subtitle chips (above the buttons): picked = filled accent, others = outline
				const int chip_h {badge_lh + zs(6)};
				const int chips_y {btn_y - chip_h - zs(8)};
				const bool show_chips {!c.subs.empty() && chips_y > ty + zs(4)};
				// format / note / ext / size (or the real file details once downloaded), wrapped above the chips / buttons
				const int lines_bottom {show_chips ? chips_y - zs(4) : (c.folder_state ? btn_y - zs(4) : body_bottom - zs(16))};
				auto draw_wrapped = [&](const std::wstring &text, const color &fg)
				{
					for(const auto &line : wrap(g, text, text_w))
					{
						if(ty + small_lh > lines_bottom)
							break;
						g.string({text_x, ty}, line, fg);
						ty += small_lh + zs(1);
					}
				};
				std::wstring details;
				for(const auto *part : {&c.format, &c.note, &c.ext, &c.filesize})
				{
					if(part->empty() || *part == "---")
						continue;
					if(!details.empty())
						details += L"  •  ";
					details += nana::to_wstring(*part);
				}
				g.typeface(f_small);
				if(!c.info1.empty())
				{
					draw_wrapped(nana::to_wstring(c.info1), text_fg);
					if(!c.info2.empty())
						draw_wrapped(nana::to_wstring(c.info2), dim_fg);
				}
				else if(!details.empty())
					draw_wrapped(details, dim_fg);

				if(show_chips)
				{
					int cx {text_x};
					g.typeface(f_badge);
					g.string({cx, chips_y + zs(3)}, L"CC", dim_fg);
					cx += static_cast<int>(g.text_extent_size(L"CC").width) + zs(8);
					const int right {text_x + text_w};
					const std::wstring more_lbl {L"+" + std::to_wstring(c.subs.size())};
					const int more_w {static_cast<int>(g.text_extent_size(more_lbl).width) + zs(16)};
					size_t shown {0};
					for(size_t k {0}; k < c.subs.size() && k < keys_per_card - 3; k++)
					{
						std::wstring code {nana::to_wstring(c.subs[k].first)};
						for(auto &ch : code)
							ch = static_cast<wchar_t>(std::towupper(ch));
						const int cw {static_cast<int>(g.text_extent_size(code).width) + zs(16)};
						const bool last {k + 1 == c.subs.size()};
						if(cx + cw > right - (last ? 0 : more_w + zs(6)))
							break;
						const bool on {c.subs_sel.contains(c.subs[k].first)};
						const size_t key {i * keys_per_card + 2 + k};
						const bool chov {hover_btn == key};
						pill(code, cx, chips_y, on ? on_accent : (chov ? text_fg : dim_fg), on ? accent : (chov ? accent : line_clr), on ? accent : fill, false);
						buttons[key] = rectangle {cx, chips_y, static_cast<unsigned>(cw), static_cast<unsigned>(chip_h)};
						cx += cw + zs(6);
						shown++;
					}
					if(shown < c.subs.size())
					{
						const std::wstring lbl {L"+" + std::to_wstring(c.subs.size() - shown)};
						const size_t key {i * keys_per_card + keys_per_card - 1};
						const int w {pill(lbl, cx, chips_y, hover_btn == key ? accent : dim_fg, hover_btn == key ? accent : line_clr, fill, false)};
						buttons[key] = rectangle {cx, chips_y, static_cast<unsigned>(w), static_cast<unsigned>(chip_h)};
					}
				}

				// quality button (bottom right of the details)
				if(c.folder_state)
				{
					g.typeface(f_small);
					const int bpad {zs(12)};
					const std::wstring qlabel {fit(g, L"Quality: " + (c.quality.empty() ? std::wstring {L"Default"} : c.quality), text_w - 2 * bpad)};
					const int qw {std::min(text_w, static_cast<int>(g.text_extent_size(qlabel).width) + 2 * bpad)};
					const rectangle qr {text_x + text_w - qw, btn_y, static_cast<unsigned>(qw), static_cast<unsigned>(btn_h)};
					const bool qhov {hover_btn == i * keys_per_card + 1};
					const bool primary {c.quality_custom};
					g.round_rectangle(qr, btn_h / 2, btn_h / 2, primary || qhov ? accent : line_clr, true, primary ? accent : (qhov ? fill.blend(accent, .15) : fill));
					g.string({qr.x + bpad, qr.y + (btn_h - small_lh) / 2}, qlabel, primary ? on_accent : text_fg);
					buttons[i * keys_per_card + 1] = qr;
				}
			}

			// thin progress line along the bottom of the body
			{
				std::string status {c.status};
				double pct {-1};
				const auto ppos {status.find('%')};
				if(ppos != std::string::npos)
				{
					size_t b {ppos};
					while(b > 0 && (std::isdigit(static_cast<unsigned char>(status[b - 1])) || status[b - 1] == '.'))
						b--;
					try { pct = std::stod(status.substr(b, ppos - b)); } catch(...) {}
				}
				if(pct >= 0)
				{
					const int bh {zs(3)};
					const rectangle track {x + R, body_bottom - zs(6), static_cast<unsigned>(std::max(1, geo.card_w - 2 * R)), static_cast<unsigned>(bh)};
					g.round_rectangle(track, 1, 1, line_clr, true, line_clr);
					g.round_rectangle(rectangle {track.x, track.y, static_cast<unsigned>(std::max(1.0, track.width * std::clamp(pct, 0.0, 100.0) / 100.0)), track.height}, 1, 1, sclr, true, sclr);
				}
			}

			// the item's download folder, as a pill under the card body (drag it onto another card to copy it there)
			if(c.folder_state)
			{
				g.typeface(f_small);
				const int small_lh {static_cast<int>(g.text_extent_size(L"Ag").height)};
				const int ppad {zs(10)};
				const int ph {geo.path_h - zs(12)};
				const rectangle pr {x + ppad, body_bottom + zs(2), static_cast<unsigned>(std::max(1, geo.card_w - 2 * ppad)), static_cast<unsigned>(ph)};
				const bool fdrop {dragging && !drag_card && hover == i && drag_src != i};
				const bool custom {c.folder_state == 2};
				const bool fhov {hover_btn == i * keys_per_card};
				const color pborder {fdrop || custom || fhov ? accent : line_clr};
				const color pfill {fdrop || fhov ? fill.blend(accent, .15) : (dark ? fill.blend(colors::black, .45) : fill.blend(colors::white, .5))};
				g.round_rectangle(pr, ph / 2, ph / 2, pborder, true, pfill);
				const color icon_clr {custom || fdrop ? accent : dim_fg};
				const int iw {zs(14)}, ih {zs(10)}, ix {pr.x + zs(12)}, iy {pr.y + (ph - ih) / 2};
				g.rectangle(rectangle {ix, iy, static_cast<unsigned>(iw / 2), static_cast<unsigned>(zs(3))}, true, icon_clr);
				g.round_rectangle(rectangle {ix, iy + zs(2), static_cast<unsigned>(iw), static_cast<unsigned>(ih - zs(2))}, 2, 2, icon_clr, true, icon_clr);
				const int lx {ix + iw + zs(8)};
				const std::wstring prefix {fdrop ? L"Drop here to use this folder:  " : (custom ? L"" : L"Default:  ")};
				const std::wstring label {fit(g, prefix + c.folder, pr.x + static_cast<int>(pr.width) - ppad - lx)};
				g.string({lx, pr.y + (ph - small_lh) / 2}, label, custom || fdrop ? accent : text_fg);
				buttons[i * keys_per_card] = pr;
			}

			// dropping a card here: tell what happens
			if(drop_target && drag_card)
			{
				g.typeface(f_badge);
				const std::wstring t {c.group.empty() ? L"Drop: new group, same folder" : L"Drop: join this group"};
				const auto ext {g.text_extent_size(t)};
				const int bw {static_cast<int>(ext.width) + zs(20)}, bh {static_cast<int>(ext.height) + zs(10)};
				const rectangle br {x + (geo.card_w - bw) / 2, y + (geo.body_h - bh) / 2, static_cast<unsigned>(bw), static_cast<unsigned>(bh)};
				g.round_rectangle(br, bh / 2, bh / 2, accent, true, accent);
				g.string({br.x + zs(10), br.y + zs(5)}, t, on_accent);
			}

			if(!c.thumb && on_need_thumb)
				on_need_thumb(i);
		}

		// dragged card: small label next to the pointer
		if(dragging && drag_card && drag_src != npos)
		{
			g.typeface(f_badge);
			const std::wstring t {L"Move to a group"};
			const auto ext {g.text_extent_size(t)};
			const rectangle br {drag_pos.x + zs(14), drag_pos.y + zs(14), ext.width + zs(16), ext.height + zs(8)};
			g.round_rectangle(br, br.height / 2, br.height / 2, text_fg, true, text_fg);
			g.string({br.x + zs(8), br.y + zs(4)}, t, bg);
		}

		// selection box
		if(box_active && box_moved)
		{
			auto br {box_rect_content()};
			br.y -= offset;
			g.blend(br, accent, .22);
			g.rectangle(br, false, accent);
		}

		// slim scroll indicator
		const int total {content_h};
		if(total > view_h && view_h > 0)
		{
			const int track_h {view_h - 2 * zs(4)};
			const int bar_h {std::max(zs(24), track_h * view_h / total)};
			const int bar_y {zs(4) + (track_h - bar_h) * offset / std::max(1, total - view_h)};
			const int bw {zs(4)};
			const color bar_clr {dark ? bg.blend(colors::white, .35) : bg.blend(colors::black, .35)};
			g.round_rectangle(rectangle {static_cast<int>(size().width) - bw - zs(3), bar_y, static_cast<unsigned>(bw), static_cast<unsigned>(bar_h)},
				2, 2, bar_clr, true, bar_clr);
		}
	}
};
