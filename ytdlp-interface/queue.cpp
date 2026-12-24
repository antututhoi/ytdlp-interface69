#include "gui.hpp"
#include <codecvt>
#include <nana/gui/filebox.hpp>
#include <set>
#include <sstream>
#include <algorithm>


void GUI::queue_make_listbox()
{
	using namespace nana;
	using namespace util;
	using ::widgets::theme;

	lbq.sortable(false);
	lbq.hilight_checked(true);
	lbq.column_movable(false);
	lbq.typeface(paint::font_info {"Calibri", 12});
	lbq.scheme().item_height_ex = 8;
	lbq.append_header("#", scale(30));
	lbq.append_header("Website", scale(20 + !conf.col_site_text * 10) * conf.col_site_icon + scale(110) * conf.col_site_text);
	lbq.append_header("Media title", scale(584));
	lbq.append_header("Status", scale(116));
	lbq.append_header("Format", scale(130));
	lbq.append_header("Format note", scale(150));
	lbq.append_header("Ext", scale(60));
	lbq.append_header("Filesize", scale(100));
	lbq.column_movable(false);
	lbq.column_resizable(false);
	lbq.column_at(4).visible(conf.col_format);
	lbq.column_at(5).visible(conf.col_format_note);
	lbq.column_at(6).visible(conf.col_ext);
	lbq.column_at(7).visible(conf.col_fsize);
	lbq.column_at(0).text_align(align::center);
	lbq.at(0).inline_factory(1, pat::make_factory<inline_widget>());

	lbq.events().resized([this](const arg_resized &arg) { adjust_lbq_headers(); });

	lbq.events().dbl_click([this](const arg_mouse &arg)
	{
		if(arg.is_left_button())
		{
			const auto hovered {lbq.cast(point(arg.pos.x, arg.pos.y))};
			if(!hovered.is_category())
			{
				show_output();
				lbq_can_drag = false;
			}
		}
	});

	lbq.events().mouse_down([this](const arg_mouse &arg)
	{
		const auto hovered {lbq.cast(point(arg.pos.x, arg.pos.y))};

		if(!hovered.is_category())
		{
			if(hovered.empty())
			{
				lbq_can_drag = false;
				if(arg.is_left_button() && last_selected)
				{
					if(arg.pos.y > dpi_scale(21)) // if below header
						last_selected = nullptr;
				}
			}
			else
			{
				auto hovitem {lbq.at(hovered)};
				auto url {hovitem.value<lbqval_t>().url};
				if(arg.button == mouse::left_button && !arg.ctrl && !arg.shift && url != qurl)
				{
					bottoms.show(url);
					outbox.current(url);
					qurl = url;
					l_url.update_caption();
				}

				if(lbq.selected().size() == 1)
				{
					lbq_can_drag = true;
					if(last_selected && last_selected->value<lbqval_t>() == url)
					{
						if(!hovitem.selected())
							hovitem.select(true);
					}
				}
				else lbq_can_drag = false;
			}
		}
	});

	lbq.events().selected([this](const arg_listbox &arg)
	{
		static auto item {arg.item};
		auto sel {lbq.selected()};
		if(arg.item.selected())
		{
			if(arg.item.pos() == sel.front())
			{
				item = arg.item;
				last_selected = &item;
				const auto &url {arg.item.value<lbqval_t>().url};
				outbox.current(url);
				if(url != qurl)
				{
					bottoms.show(url);
					qurl = url;
					l_url.update_caption();
				}
			}
		}
		else if(last_selected == nullptr)
			arg.item.select(true);
		update_options_caption(); // "Download options for N selected items"
		tgrid.refresh();
	});

	lbq.set_deselect([&](mouse btn) { return btn == mouse::left_button; });

	static color dragging_color {colors::green};
	static timer scroll_down_timer, scroll_up_timer;
	static bool dragging {false};

	lbq.events().mouse_move([this](const arg_mouse &arg)
	{
		const auto hovered {lbq.cast({arg.pos.x, arg.pos.y})};
		if(!arg.is_left_button() || !lbq_can_drag || hovered.cat != last_selected->pos().cat) return;
		dragging = true;

		const auto lines {3};
		bool autoscroll {true};
		const auto delay {std::chrono::milliseconds{25}};

		dragging_color = ::widgets::theme::is_dark() ? ::widgets::theme::path_link_fg : colors::green;
		lbq.auto_draw(false);
		auto lb {hovered.item != npos ? lbq.at(hovered.cat) : lbq.at(0)};
		auto selection {lbq.selected()};
		if(selection.empty())
		{
			if(hovered.item != npos)
			{
				lbq.at(hovered).select(true);
				selection = lbq.selected();
			}
		}
		if(selection.size() == 1)
		{
			const auto selected {selection[0]};
			if(hovered.item != npos && hovered.item != selected.item)
			{
				std::string seltext0 {lb.at(selected.item).text(0)},
					seltext1 {lb.at(selected.item).text(1)},
					seltext2 {lb.at(selected.item).text(2)},
					seltext3 {lb.at(selected.item).text(3)},
					seltext4 {lb.at(selected.item).text(4)},
					seltext5 {lb.at(selected.item).text(5)},
					seltext6 {lb.at(selected.item).text(6)},
					seltext7 {lb.at(selected.item).text(7)};

				lbqval_t selval {lb.at(selected.item).value<lbqval_t>()};
				std::string sel_favicon_url {lbq.favicon_url_from_value(selval)};
				bool selcheck {lb.at(selected.item).checked()};

				auto hovitem {lb.at(hovered.item)};

				// moving item upward, pushing list downward below insertion point
				if(hovered.item < selected.item)
				{
					for(auto n {selected.item}; n > hovered.item; n--)
					{
						auto item {lb.at(n)}, prev_item {lb.at(n - 1)};
						const auto &val {prev_item.value<lbqval_t>()};
						item.value(val);
						item.text(1, prev_item.text(1));
						item.text(2, prev_item.text(2));
						item.text(3, prev_item.text(3));
						item.text(4, prev_item.text(4));
						item.text(5, prev_item.text(5));
						item.text(6, prev_item.text(6));
						item.text(7, prev_item.text(7));
						item.check(prev_item.checked());
						if(!conf.common_dl_options)
							gpopt.caption("Download options for queue item #" + item.text(0));
						item.fgcolor(item.checked() ? theme::list_check_highlight_fg : lbq.fgcolor());
						item.select(false);
					}
					if(autoscroll)
					{
						if(arg.pos.y / util::scale(27) <= 2)
						{
							if(!scroll_up_timer.started())
							{
								scroll_up_timer.elapse([&arg] {mouse_event(MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_WHEEL, arg.pos.x, arg.pos.y, WHEEL_DELTA, 0); });
								scroll_up_timer.interval(delay);
								if(scroll_down_timer.started()) scroll_down_timer.stop();
								lbq.scheme().mouse_wheel.lines = lines;
								scroll_up_timer.start();
							}
						}
						else
						{
							if(scroll_up_timer.started()) scroll_up_timer.stop();
							if(scroll_down_timer.started()) scroll_down_timer.stop();
							lbq.scheme().mouse_wheel.lines = lines;
						}
					}
				}

				// moving item downward, pushing list upward above insertion point
				else
				{
					for(auto n(selected.item); n < hovered.item; n++)
					{
						auto item {lb.at(n)}, next_item {lb.at(n + 1)};
						const auto &val {next_item.value<lbqval_t>()};
						item.value(val);
						item.text(1, next_item.text(1));
						item.text(2, next_item.text(2));
						item.text(3, next_item.text(3));
						item.text(4, next_item.text(4));
						item.text(5, next_item.text(5));
						item.text(6, next_item.text(6));
						item.text(7, next_item.text(7));
						item.check(next_item.checked());
						if(!conf.common_dl_options)
							gpopt.caption("Download options for queue item #" + item.text(0));
						item.fgcolor(item.checked() ? theme::list_check_highlight_fg : lbq.fgcolor());
						item.select(false);
					}
					if(autoscroll)
					{
						if(arg.pos.y > lbq.size().height - 2 * util::scale(27))
						{
							if(!scroll_down_timer.started())
							{
								scroll_down_timer.elapse([&arg]
								{
									mouse_event(MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_WHEEL, arg.pos.x, arg.pos.y, -WHEEL_DELTA, 0);
								});
								scroll_down_timer.interval(delay);
								if(scroll_up_timer.started()) scroll_up_timer.stop();
								lbq.scheme().mouse_wheel.lines = lines;
								scroll_down_timer.start();
							}
						}
						else
						{
							if(scroll_up_timer.started()) scroll_up_timer.stop();
							if(scroll_down_timer.started()) scroll_down_timer.stop();
							lbq.scheme().mouse_wheel.lines = lines;
						}
					}
				}
				hovitem.value(selval);
				hovitem.check(selcheck);
				hovitem.text(1, seltext1);
				hovitem.text(2, seltext2);
				hovitem.text(3, seltext3);
				hovitem.text(4, seltext4);
				hovitem.text(5, seltext5);
				hovitem.text(6, seltext6);
				hovitem.text(7, seltext7);
				hovitem.select(true);
				hovitem.fgcolor(dragging_color);
				if(!conf.common_dl_options)
					gpopt.caption("Download options for queue item #" + lb.at(lbq.selected().front().item).text(0));
				lbq.auto_draw(true);
			}
		}
	});

	static auto dragstop_fn = [this]
	{
		dragging = lbq_can_drag = false;
		auto sel {lbq.selected()};
		if(sel.empty()) return;
		auto selitem {lbq.at(sel[0])};
		selitem.fgcolor(selitem.checked() ? theme::list_check_highlight_fg : lbq.fgcolor());
		lbq.auto_draw(true);
		if(scroll_up_timer.started()) scroll_up_timer.stop();
		if(scroll_down_timer.started()) scroll_down_timer.stop();
		lbq.scheme().mouse_wheel.lines = 3;
	};

	lbq.events().mouse_up([this](const arg_mouse &arg)
	{
		if(arg.is_left_button() && dragging)
			dragstop_fn();
		else if(arg.button == mouse::right_button)
		{
			auto url {queue_pop_menu(arg.pos.x, arg.pos.y)};
			if(!url.empty())
			{
				lbq.auto_draw(false);
				queue_remove_item(url);
				lbq.auto_draw(true);
			}
		}
	});

	lbq.events().mouse_leave([this]
	{
		if(queue_panel.visible())
			if(GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0xff00)
				dragstop_fn();
	});
}


std::wstring GUI::queue_pop_menu(int x, int y)
{
	using namespace nana;

	std::wstring url_of_item_to_delete;
	::widgets::Menu m;
	m.item_pixels(24);
	auto sel {lbq.selected()};
	if(!sel.empty() && !thr_menu_start_stop.joinable())
	{
		if(sel.size() == 1)
		{
			auto item {lbq.at(sel.front())};
			auto item_name {"item #" + item.text(0)};
			auto url {item.value<lbqval_t>().url};
			auto &bottom {bottoms.current()};
			const auto is_live {bottom.vidinfo_contains("is_live") && bottom.vidinfo["is_live"] ||
							   bottom.vidinfo_contains("live_status") && bottom.vidinfo["live_status"] == "is_live"};
			static std::vector<drawerbase::listbox::item_proxy> stoppable, startable;
			//static std::vector<std::wstring> completed;
			static listbox::index_pairs completed;
			stoppable.clear();
			startable.clear();
			completed.clear();
			for(auto &item : lbq.at(item.pos().cat))
			{
				const auto text {item.text(3)};
				if(text == "done" || text == "already downloaded")
					//completed.push_back(item.value<lbqval_t>().url);
					completed.push_back(item.pos());
				else if(text.find("stopped") == -1 && text.find("queued") == -1 && text.find("error") == -1 && text.find("skip") == -1)
					stoppable.push_back(item);
				else startable.push_back(item);
			}

			if(vidsel_item.m)
				vidsel_item.m = &m;

			auto verb {btndl.caption().substr(0, 5)};
			if(verb.back() == ' ')
				verb.pop_back();
			if(item.text(3).find("stopped") != -1)
				verb = "Resume";
			m.append(verb + " " + item_name, [&, url, this](menu::item_proxy)
			{
				on_btn_dl(url);
				api::refresh_window(btndl);
			});
			m.append("Remove " + item_name, [&, url, this](menu::item_proxy)
			{
				url_of_item_to_delete = url;
			});

			fs::path file;
			if(!bottom.is_ytplaylist && !bottom.is_bcplaylist)
			{
				file = bottom.file_path();
				if(!file.empty())
				{
					if(util::path_exists(file))
						m.append_splitter();
					else file.clear();
				}
			}

			m.append("Open folder of " + item_name, [&, file](menu::item_proxy)
			{
				if(!file.empty())
				{
					auto comres {CoInitialize(0)};
					if(comres == S_OK || comres == S_FALSE)
					{
						auto pidlist {ILCreateFromPathW(file.wstring().data())};
						SHOpenFolderAndSelectItems(pidlist, 0, 0, 0);
						ILFree(pidlist);
						CoUninitialize();
					}
					else ShellExecuteW(NULL, L"open", bottom.outpath.wstring().data(), NULL, NULL, SW_NORMAL);
				}
				else
				{
					if(bottom.is_ytplaylist && util::path_exists(bottom.printed_path))
						ShellExecuteW(NULL, L"open", bottom.printed_path.wstring().data(), NULL, NULL, SW_NORMAL);
					else ShellExecuteW(NULL, L"open", bottom.outpath.wstring().data(), NULL, NULL, SW_NORMAL);
				}
			});

			if(!file.empty()) m.append("Open file of " + item_name, [&, file](menu::item_proxy)
			{
				ShellExecuteW(NULL, L"open", file.wstring().data(), NULL, NULL, SW_NORMAL);
			});

			if(!bottom.started && !bottom.is_ytplaylist && !bottom.is_bcplaylist && !bottom.is_ytchan && 
				!bottom.is_yttab && !bottom.is_bcchan)
			{
				m.append("Set file name of " + item_name, [&](menu::item_proxy)
				{
					bottom.browse_for_filename();
				});
			}

			if(!bottom.outfile.empty())
			{
				m.append("Clear custom filename", [&](menu::item_proxy)
				{
					bottom.outfile.clear();
					l_outpath.tooltip("");
				});
			}

			if(!conf.common_dl_options && !bottom.started)
			{
				fill_folder_menu(*m.create_sub_menu(m.append("Download folder").index()), {url});
				fill_quality_menu(*m.create_sub_menu(m.append("Quality").index()), {url});
			}
			if(!bottom.group.empty()) // 69: groups
			{
				m.append("Remove from group \"" + nana::to_utf8(bottom.group) + "\"", [&, url](menu::item_proxy)
				{
					auto urls {selected_queue_urls()};
					if(std::find(urls.begin(), urls.end(), url) == urls.end())
						urls = {url};
					ungroup(urls);
				});
			}

			if(!item.text(3).starts_with("error") || !bottom.vidinfo.empty())
			{
				m.append_splitter();
				if(bottom.is_ytplaylist || bottom.is_bcplaylist || bottom.is_scplaylist || bottom.is_gen_playlist)
				{
					auto count {bottom.playlist_selection.size()};
					std::string item_text {(bottom.is_ytplaylist || bottom.is_gen_playlist ? "Select videos (" : "Select songs (") + (count && !bottom.playlist_info.empty() ?
						std::to_string(bottom.playlist_selected()) + '/' + std::to_string(count) + ")" : "getting data...)")};

					auto mitem = m.append(item_text, [this](menu::item_proxy)
					{
						fm_playlist();
					}).enabled(count && !bottom.playlist_info.empty());

					if(!count || bottom.playlist_info.empty())
					{
						mitem.enabled(false);
						vidsel_item = {&m, mitem.index()};
					}
					else m.append("Split playlist (add videos to the queue as a group)", [&, url](menu::item_proxy)
					{
						lbq.item_from_value(url).select(false);
						url_of_item_to_delete = url; // removed after the menu closes
						split_playlist(url, false);
					});
				}
				else if(bottom.is_yttab)
				{
					m.append("Treat as playlist", [&, url](menu::item_proxy)
					{
						bottom.is_ytplaylist = true;
						add_url(url, true);
					}).enabled(item.text(2) != "...");
				}
				else if(!bottom.is_ytchan && !bottom.is_bcchan && !is_live && item.text(2).find("[live event scheduled to begin in") != 0)
				{
					m.append("Download sections", [this](menu::item_proxy)
					{
						fm_sections();
					});
				}

				if(item.text(2) == "..." && !bottom.is_ytchan)
				{
					m.append("Select formats", [this](menu::item_proxy) { fm_formats(); }).enabled(false);
					m.append("Select subtitles", [this](menu::item_proxy) { fm_subs(); }).enabled(false);
				}
				else if(bottom.btnfmt_visible())
				{
					m.append("Select formats", [this](menu::item_proxy)
					{
						fm_formats();
					});
					int subcount {0}, selcount {0};
					try
					{
						const auto &jsubs {bottom.vidinfo.at("subtitles")};
						for(auto it {jsubs.begin()}; it != jsubs.end(); it++)
							if(it.key() != "live_chat" && it->is_array() && it->size() && it->front().contains("name"))
								subcount++;
					}
					catch(...) {};
					if(subcount && !bottom.sub_langs.empty())
						selcount = std::ranges::count(bottom.sub_langs, ',') + 1;
					m.append("Select subtitles (" + std::to_string(selcount) + '/' + std::to_string(subcount) + ')', [this](menu::item_proxy)
					{
						fm_subs();
					});
				}

				auto jitem = m.append("View JSON data", [this](menu::item_proxy)
				{
					fm_json();
				});
				jitem.enabled(item.text(2) != "...");
				if(!jitem.enabled())
					vidsel_item = {&m, vidsel_item.pos};				
			}

			if(item.text(2) != "...")
			{
				m.append("Refresh (reacquire data)", [&, url](menu::item_proxy ip)
				{
					vidsel_item = {&m, vidsel_item.pos};
					show_btnfmt(false);
					add_url(url, true, false);
				});
			}

			if(std::find(startable.begin(), startable.end(), item) != startable.end())
				m.append("Do not download", [&](menu::item_proxy)
				{
					item.check(!item.checked());
					if(item.checked())
						item.text(3, "skip");
					else item.text(3, "queued");
					lbq.refresh_theme();
					taskbar_overall_progress();
				}).checked(item.checked());

			if(lbq.at(item.pos().cat).size() > 1)
			{
				m.append_splitter();
				if(!completed.empty())
				{
					m.append("Clear completed", [&](menu::item_proxy)
					{
						queue_remove_items(completed);
					});
				}
				if(!startable.empty())
				{
					m.append("Start all", [&](menu::item_proxy)
					{
						//thr_menu_start_stop = std::thread([&]
						//{
							//menu_working = true;
							autostart_next_item = false;
							for(auto item : startable)
							{
								//if(!menu_working) break;
								auto url {item.value<lbqval_t>().url};
								process_queue_item(url);
							}
						//});
						//if(menu_working)
							//api::refresh_window(btndl);
						autostart_next_item = true;
						//if(thr_menu_start_stop.joinable())
							//thr_menu_start_stop.detach();
					});
				}
				if(!stoppable.empty())
				{
					m.append("Stop all", [&](menu::item_proxy)
					{
						thr_menu_start_stop = std::thread([&]
						{
							menu_working = true;
							autostart_next_item = false;
							for(auto item : stoppable)
							{
								if(!menu_working) break;
								auto url {item.value<lbqval_t>().url};
								//on_btn_dl(url);
								process_queue_item(url);
							}
							if(menu_working)
								api::refresh_window(btndl);
							autostart_next_item = true;
							if(thr_menu_start_stop.joinable())
								thr_menu_start_stop.detach();
						});
					});
				}
				if(completed.size() != lbq.at(item.pos().cat).size())
				{
					const auto cat {lbq.selected().front().cat};
					m.append(cat ? "Remove this playlist" : "Remove all", [this, cat](menu::item_proxy)
					{
						queue_remove_all(cat);
					});
				}
			}
		}
		else
		{
			std::vector<std::wstring> startables, stoppables;
			std::vector<drawerbase::listbox::item_proxy> startables_not_done, skippers;

			for(auto &ip : sel)
			{
				auto item {lbq.at(ip)};
				auto url {item.value<lbqval_t>().url};
				if(bottoms.at(url).started)
					stoppables.push_back(url);
				else if(item.checked())
					skippers.push_back(item);
				else 
				{
					startables.push_back(url);
					if(item.text(3) != "done" && item.text(3) != "already downloaded")
						startables_not_done.push_back(item);
				}
			}

			std::string cmdtext {"Start/stop selected"};
			if(startables.empty())
				cmdtext = "Stop selected";
			if(stoppables.empty())
				cmdtext = "Start selected";

			m.append(cmdtext, [startables, stoppables, this](menu::item_proxy)
			{
				thr_menu_start_stop = std::thread([this, startables, stoppables]
				{
					menu_working = true;
					autostart_next_item = false;
					for(auto url : stoppables)
					{
						if(!menu_working) break;
						process_queue_item(url);
					}
					for(auto url : startables)
					{
						if(!menu_working) break;
						process_queue_item(url);
					}
					if(menu_working)
						api::refresh_window(btndl);
					autostart_next_item = true;
					if(thr_menu_start_stop.joinable())
						thr_menu_start_stop.detach();
				});
			});

			m.append("Remove selected", [this](menu::item_proxy)
			{
				const auto sel {lbq.selected()};
				if(sel.size() == lbq.at(sel.front().cat).size())
					queue_remove_all(sel.front().cat);
				else queue_remove_items(sel);
			});

			m.append("Refresh selected", [&, sel](menu::item_proxy)
			{
				vidsel_item = {&m, sel.front().item};
				for(auto &el : sel)
				{
					auto item {lbq.at(el)};
					auto url {item.value<lbqval_t>().url};
					show_btnfmt(false);
					add_url(url, true);
				}
			});

			if(!skippers.empty() || !startables_not_done.empty())
				m.append_splitter();

			if((startables_not_done.empty() || skippers.empty()) && (!startables_not_done.empty() || !skippers.empty()))
			{
				m.append("Do not download", [skippers, startables_not_done, this](menu::item_proxy)
				{
					bool check {false};
					if(startables_not_done.empty())
						check = true;
					auto &src {check ? skippers : startables_not_done};
					check = !check;
					for(auto item : src)
					{
						item.text(3, check ? "skip" : "queued");
						item.check(check);
					}
					lbq.refresh_theme();
					taskbar_overall_progress();
				}).checked(startables_not_done.empty());
			}
			else
			{
				if(!startables_not_done.empty())
				{
					m.append("Do not download", [startables_not_done, this](menu::item_proxy)
					{
						lbq.auto_draw(false);
						for(auto item : startables_not_done)
						{
							item.text(3, "skip");
							item.check(true);
						}
						lbq.refresh_theme();
					});
				}

				if(!skippers.empty())
				{
					m.append("Make downloadable", [skippers, this](menu::item_proxy)
					{
						lbq.auto_draw(false);
						for(auto item : skippers)
						{
							item.text(3, "queued");
							item.check(false);
						}
						lbq.refresh_theme();
					});
				}

				if(!skippers.empty() && !startables_not_done.empty())
				{
					m.append("Toggle download ability", [startables_not_done, skippers, this](menu::item_proxy)
					{
						lbq.auto_draw(false);
						for(auto item : startables_not_done)
						{
							item.text(3, "skip");
							item.check(true);
						}
						for(auto item : skippers)
						{
							item.text(3, "queued");
							item.check(false);
						}
						lbq.refresh_theme();
					});
				}
			}
		}

		if(sel.size() > 1)
		{
			// shared settings for all selected items
			const auto urls {selected_queue_urls()};
			m.append_splitter();
			fill_folder_menu(*m.create_sub_menu(m.append("Download folder of selected items").index()), urls);
			fill_quality_menu(*m.create_sub_menu(m.append("Quality of selected items").index()), urls);
		}

		m.append_splitter();
	}

	auto update_inline_widgets = [this]
	{
		lbq.auto_draw(false);
		for(auto cat {0}; cat < lbq.size_categ(); cat++)
			for(auto item : lbq.at(cat))
				item.text(1, '%' + std::to_string(conf.col_site_icon + conf.col_site_text * 2) + item.text(1));
		lbq.auto_draw(true);
		adjust_lbq_headers();
	};

	make_columns_menu(m.create_sub_menu(m.append("Extra columns").index()));
	auto m2 {m.create_sub_menu(m.append("Website column").index())};

	m2->append("Favicon", [&](menu::item_proxy)
	{
		conf.col_site_icon = !conf.col_site_icon;
		update_inline_widgets();
	}).checked(conf.col_site_icon);

	m2->append("Text", [&](menu::item_proxy)
	{
		conf.col_site_text = !conf.col_site_text;
		update_inline_widgets();
	}).checked(conf.col_site_text);

	m.append_splitter();
	auto m3 {m.create_sub_menu(m.append("When finished...").index())};

	auto warning_msg = [this](std::string action)
	{
		::widgets::msgbox mbox {*this, title};
		mbox << "The process does not seem to have shutdown privilege, possibly because it's running in a non-administrator "
			"user session. The program will attempt to " << action << ", but it might fail.";
		mbox.icon(MB_ICONEXCLAMATION)();
	};

	m3->append("Shutdown", [&](menu::item_proxy)
	{
		pwr_shutdown = !pwr_shutdown;
		pwr_hibernate = false;
		pwr_sleep = false;
		close_when_finished = false;
		if(pwr_shutdown && !pwr_can_shutdown) warning_msg("shut down the system");
	}).checked(pwr_shutdown);

	m3->append("Hibernate", [&](menu::item_proxy)
	{
		pwr_hibernate = !pwr_hibernate;
		pwr_sleep = false;
		pwr_shutdown = false;
		close_when_finished = false;
		if(pwr_hibernate && !pwr_can_shutdown) warning_msg("initiate hibernation");
	}).checked(pwr_hibernate).enabled(util::pwr_can_hibernate());

	m3->append("Sleep", [&](menu::item_proxy)
	{
		pwr_sleep = !pwr_sleep;
		pwr_hibernate = false;
		pwr_shutdown = false;
		close_when_finished = false;
		if(pwr_sleep && !pwr_can_shutdown) warning_msg("put the system to sleep");
	}).checked(pwr_sleep);

	m3->append("Exit", [&](menu::item_proxy)
	{
		close_when_finished = !close_when_finished;
		pwr_hibernate = false;
		pwr_shutdown = false;
		pwr_sleep = false;
	}).checked(close_when_finished);


	m.popup_await(lbq.visible() ? static_cast<nana::window>(lbq) : static_cast<nana::window>(tgrid), x, y);
	vidsel_item.m = nullptr;
	return url_of_item_to_delete;
}


void GUI::queue_remove_all(size_t cat)
{
	if(!thr_queue_remove.joinable())
	{
		bottoms.show(L"");
		qurl.clear();
		l_url.update_caption();
		auto *pfm {fm_alert("Shutting down active yt-dlp instances", "Please wait...", false).release()};
		activate();
		thr_queue_remove = std::thread([this, cat, pfm]
		{
			if(active_info_threads || bottoms.joinable_dl_threads())
			{
				pfm->show();
				PostMessage(hwnd, WM_REFRESH, reinterpret_cast<WPARAM>(pfm->handle()), 0);
				subclass::eat_mouse = true;
			}
			for(auto &item : lbq.at(cat))
			{
				auto url {item.value<lbqval_t>().url};
				auto &bottom {bottoms.at(url)};
				bottom.working_info = false;
				bottom.working = false;
			}
			lbq.auto_draw(false);
			auto item {lbq.at(cat).begin()};
			while(item != lbq.at(cat).end() && !g_exiting)
			{
				auto url {item.value<lbqval_t>().url};
				auto &bottom {bottoms.at(url)};
				if(bottom.timer_proc.started())
					bottom.timer_proc.stop();

				if(bottom.info_thread.joinable())
				{
					bottom.info_thread.join();
				}
				if(bottom.dl_thread.joinable())
				{
					//fm_alert_text.caption(url);
					bottom.dl_thread.join();
				}
				item = lbq.listbox::erase(item);
				bottoms.erase(url);
				outbox.erase(url);
			}
			if(cat)
			{
				lbq.erase(cat);
				if(lbq.at(cat - 1).size())
					lbq_url_to_select = lbq.at(cat - 1).back().value<lbqval_t>();
			}
			else
			{
				auto vis {lbq.visibles()};
				if(!vis.empty())
					lbq_url_to_select = lbq.at(vis.front().cat).at(0).value<lbqval_t>();
			}
			adjust_lbq_headers();
			lbq.auto_draw(true);
			queue_save();
			pfm->close();
			std::default_delete<themed_form>(pfm);
			subclass::eat_mouse = false;
			if(thr_queue_remove.joinable())
				thr_queue_remove.detach();
		});
	}
}


void GUI::queue_remove_items(const nana::listbox::index_pairs &items)
{
	using namespace nana;

	if(!thr_queue_remove.joinable())
	{
		std::wstring val;
		if(items.back().item < lbq.at(items.back().cat).size() - 1)
			val = lbq.at(listbox::index_pair {items.back().cat, items.back().item + 1}).value<lbqval_t>().url;
		else
		{
			for(auto n {items.back()}; n.item != npos; n.item--)
				if(!lbq.at(n).selected())
				{
					val = lbq.at(n).value<lbqval_t>().url;
					break;
				}
		}
		menu_working = true;
		bottoms.show(to_wstring(val));
		qurl = to_wstring(val);
		l_url.update_caption();

		std::vector<std::wstring> sel_urls;

		for(auto ip : items)
			sel_urls.push_back(lbq.at(ip).value<lbqval_t>().url);

		lbq.auto_draw(false);
		lbq.force_no_thread_safe_ops(true);

		auto *pfm {fm_alert("Shutting down active yt-dlp instances", "Please wait...", false).release()};
		activate();

		thr_queue_remove = std::thread([this, pfm, sel_urls, val]
		{
			if(active_info_threads || bottoms.joinable_dl_threads())
			{
				pfm->show();
				PostMessage(hwnd, WM_REFRESH, reinterpret_cast<WPARAM>(pfm->handle()), 0);
				subclass::eat_mouse = true;
			}

			for(const auto &url : sel_urls)
			{
				auto &bottom {bottoms.at(url)};
				bottom.working_info = false;
				bottom.working = false;
			}

			for(const auto &url : sel_urls)
			{
				auto &bottom {bottoms.at(url)};
				if(bottom.timer_proc.started())
					bottom.timer_proc.stop();
				if(bottom.info_thread.joinable())
				{
					bottom.info_thread.join();
				}
				if(bottom.dl_thread.joinable())
					bottom.dl_thread.join();
				auto item {lbq.item_from_value(url)};
				if(item != lbq.empty_item)
					lbq.erase(item);
				bottoms.erase(url);
				outbox.erase(url);
			}
			lbq.force_no_thread_safe_ops(false);

			if(lbq.size_categ() > 1)
				for(size_t cat_idx {1}; cat_idx < lbq.size_categ(); cat_idx++)
					if(lbq.at(cat_idx).size() == 0)
						lbq.erase(cat_idx);

			if(!val.empty())
			{
				auto item {lbq.item_from_value(val)};
				if(!item.empty())
				{
					//item.select(true);
					lbq_url_to_select = val;
					auto cat {lbq.at(item.pos().cat)};
					int idx {1};
					for(auto ip : cat)
						ip.text(0, std::to_string(idx++));
				}
			}

			adjust_lbq_headers();
			lbq.auto_draw(true);
			queue_save();
			pfm->close();
			std::default_delete<themed_form>(pfm);
			subclass::eat_mouse = false;
			if(thr_queue_remove.joinable())
				thr_queue_remove.detach();
		});
	}
}


void GUI::make_columns_menu(nana::menu *m)
{
	using namespace nana;

	if(m)
	{
		m->append("Format", [this](menu::item_proxy ip)
		{
			conf.col_format = !conf.col_format;
			ip.checked(conf.col_format);
			lbq.auto_draw(false);
			lbq.column_at(4).visible(conf.col_format);
			adjust_lbq_headers();
			lbq.auto_draw(true);
		}).checked(conf.col_format);

		m->append("Format note", [this](menu::item_proxy ip)
		{
			conf.col_format_note = !conf.col_format_note;
			ip.checked(conf.col_format_note);
			lbq.auto_draw(false);
			lbq.column_at(5).visible(conf.col_format_note);
			adjust_lbq_headers();
			lbq.auto_draw(true);
		}).checked(conf.col_format_note);

		m->append("Ext", [this](menu::item_proxy ip)
		{
			conf.col_ext = !conf.col_ext;
			ip.checked(conf.col_ext);
			lbq.auto_draw(false);
			lbq.column_at(6).visible(conf.col_ext);
			adjust_lbq_headers();
			lbq.auto_draw(true);
		}).checked(conf.col_ext);

		m->append("Filesize", [this](menu::item_proxy ip)
		{
			conf.col_fsize = !conf.col_fsize;
			ip.checked(conf.col_fsize);
			lbq.auto_draw(false);
			lbq.column_at(7).visible(conf.col_fsize);
			adjust_lbq_headers();
			lbq.auto_draw(true);
		}).checked(conf.col_fsize);
	}
}


bool GUI::queue_save()
{
	static std::mutex mtx;
	std::lock_guard<std::mutex> lock {mtx};
	if(fn_write_conf && lbq.item_count())
	{
		conf.unfinished_queue_items.clear();
		for(size_t cat {0}; cat < lbq.size_categ(); cat++)
		{
			auto icat {lbq.at(cat)};
			if(icat.size())
			{
				auto &qitems {conf.unfinished_queue_items.emplace_back(icat.text(), std::vector<std::string>{}).second};
				for(auto item : icat)
				{
					auto text {item.text(3)};
					if(text != "done" && text != "already downloaded" && (!text.starts_with("error") || conf.cb_save_errors))
						qitems.push_back(nana::to_utf8(item.value<lbqval_t>().url));
				}
			}
		}
		return fn_write_conf();
	}
	return true;
}


void GUI::queue_save_data(size_t max_qitems_to_process)
{
	conf.unfinished_queue_items.clear();
	unfinished_qitems_data.clear();
	unsigned unfinished_qitems_with_data {0};
	for(size_t cat {0}; cat < lbq.size_categ(); cat++)
	{
		auto icat {lbq.at(cat)};
		if(icat.size())
		{
			for(auto item : icat)
			{
				auto text {item.text(3)};
				if(text != "done" && text != "already downloaded" && (!text.starts_with("error") || conf.cb_save_errors))
				{
					auto &bot {bottoms.at(item.value<lbqval_t>())};
					if(!bot.vidinfo.empty() || !bot.playlist_info.empty())
						unfinished_qitems_with_data++;
				}
			}
		}
	}

	if(unfinished_qitems_with_data <= 50 || max_qitems_to_process != -1)
	{
		size_t qitems_processed {0};
		for(size_t cat {0}; cat < lbq.size_categ() && qitems_processed < max_qitems_to_process; cat++, qitems_processed++)
		{
			auto icat {lbq.at(cat)};
			if(icat.size())
			{
				auto &qitems {conf.unfinished_queue_items.emplace_back(icat.text(), std::vector<std::string>{}).second};
				for(auto item : icat)
				{
					auto text {item.text(3)};
					if(text != "done" && text != "already downloaded" && (!text.starts_with("error") || conf.cb_save_errors))
					{
						const auto wurl {item.value<lbqval_t>().url};
						const auto url {nana::to_utf8(wurl)};
						qitems.push_back(url);
						auto &bottom {bottoms.at(url)};
						if(!bottom.vidinfo.empty() || !bottom.playlist_info.empty())
						{
							if(max_qitems_to_process == -1 || bottom.playlist_info.empty() || bottom.playlist_info["entries"].size() <= 10)
							{
								auto &j {unfinished_qitems_data[url]};
								bottom.to_json(j);
								j["columns"]["website"] = item.text(1);
								j["columns"]["status"] = text;
								j["columns"]["format"] = item.text(4);
								j["columns"]["format_note"] = item.text(5);
								j["columns"]["ext"] = item.text(6);
								j["columns"]["fsize"] = item.text(7);
							}
						}
					}
				}
			}
		}
		if(fs::exists(infopath))
		{
			std::error_code ec;
			fs::remove(infopath, ec);
		}
		if(!unfinished_qitems_data.empty())
			std::ofstream {infopath} << unfinished_qitems_data;
	}
	else fm_loading(true);
}


void GUI::queue_remove_item(std::wstring url, bool save)
{
	if(!thr_queue_remove.joinable())
	{
		auto item {lbq.item_from_value(url)};
		const auto cat {item.pos().cat};
		if(item != lbq.empty_item)
		{
			auto &bottom {bottoms.at(url)};
			if(lbq.at(cat).size() > 1)
				for(auto it {item}; it != lbq.at(cat).end(); it++)
				{
					const auto stridx {std::to_string(std::stoi(it.text(0)) - 1)};
					it.text(0, stridx);
				}

			if(bottom.timer_proc.started())
				bottom.timer_proc.stop();

			thr_queue_remove = std::thread([this, cat, url, save, &bottom, item]
			{
				if(bottom.info_thread.joinable())
				{
					bottom.working_info = false;
					bottom.info_thread.join();
				}
				if(bottom.dl_thread.joinable())
				{
					bottom.working = false;
					bottom.dl_thread.join();
					if(!qurl.empty())
						on_btn_dl(qurl);
				}

				auto prev_idx {std::stoi(item.text(0)) - 1};
				auto next_item {lbq.erase(item)};
				PostMessage(hwnd, WM_REFRESH, reinterpret_cast<WPARAM>(lbq.handle()), 0);
				taskbar_overall_progress();
				adjust_lbq_headers();
				if(next_item != lbq.at(cat).end())
					SendMessage(hwnd, WM_LBQ_SELECT_EX, reinterpret_cast<WPARAM>(&next_item), false);
				else if(lbq.at(cat).size() != 0)
				{
					auto item {lbq.at(cat).at(prev_idx > -1 ? prev_idx : 0)};
					SendMessage(hwnd, WM_LBQ_SELECT_EX, reinterpret_cast<WPARAM>(&item), false);
				}
				else if(cat && lbq.at(cat - 1).size() != 0)
				{
					auto item {lbq.at(cat - 1).back()};
					SendMessage(hwnd, WM_LBQ_SELECT_EX, reinterpret_cast<WPARAM>(&item), true);
				}
				else
				{
					if(lbq_erase_url_to_select.empty())
					{
						bottoms.show(L"");
						qurl.clear();
						l_url.update_caption();
					}
					else
					{
						qurl = lbq_erase_url_to_select;
						l_url.update_caption();
						lbq_erase_url_to_select.clear();
					}
				}
				bottoms.erase(url);
				outbox.erase(url);
				if(cat && !lbq.at(cat).size())
					lbq.erase(cat);
				if(!conf.common_dl_options)
				{
					auto sel {lbq.selected()};
					if(!sel.empty())
					{
						gpopt.caption("Download options for queue item #" + lbq.at(sel.front()).text(0));
						PostMessage(hwnd, WM_REFRESH, reinterpret_cast<WPARAM>(gpopt.handle()), 0);
					}
					else
					{
						gpopt.caption("Download options");
						show_btncopy(false);
						show_btnfmt(false);
					}
				}
				if(save) queue_save();

				if(thr_queue_remove.joinable())
					thr_queue_remove.detach();
			});
		}
	}
}

/*** thumbnail view of the queue ***/

static std::string host_of_url(const std::wstring &wurl)
{
	auto url {nana::to_utf8(wurl)};
	auto pos {url.find("://")};
	if(pos != std::string::npos)
		url.erase(0, pos + 3);
	url = url.substr(0, url.find_first_of("/?#"));
	if(url.starts_with("www."))
		url.erase(0, 4);
	return url;
}


void GUI::queue_setup_thumb_grid()
{
	tgrid.count = [this]() -> size_t { return lbq.at(0).size(); };

	tgrid.card = [this](size_t i) -> thumb_grid::card_t
	{
		thumb_grid::card_t c;
		auto cat {lbq.at(0)};
		if(i >= cat.size())
			return c;
		auto item {cat.at(i)};
		const auto url {item.value<lbqval_t>().url};
		c.num = item.text(0);
		c.title = item.text(2);
		c.status = item.text(3);
		c.format = item.text(4);
		c.note = item.text(5);
		c.ext = item.text(6);
		c.filesize = item.text(7);
		c.site = host_of_url(url);
		c.icon = item.value<lbqval_t>().pimg; // site favicon (same one the list view shows)
		c.selected = item.selected();
		c.checked = item.checked();
		if(bottoms.contains(url))
		{
			auto &bot {bottoms.at(url)};
			if(!bot.info_thread_active && !bot.is_playlist() && bot.vidinfo_contains("duration"))
			{
				try
				{
					const auto &d {bot.vidinfo["duration"]};
					if(d.is_number())
					{
						const long long t {static_cast<long long>(d.get<double>())};
						char buf[32];
						if(t >= 3600)
							snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", t / 3600, (t / 60) % 60, t % 60);
						else snprintf(buf, sizeof buf, "%lld:%02lld", t / 60, t % 60);
						c.duration = buf;
					}
				}
				catch(...) {}
			}
		}
		if(bottoms.contains(url))
		{
			std::lock_guard flock {finfo_mtx};
			const auto &fi {bottoms.at(url).finfo};
			if(fi.valid)
			{
				// "1920x1080 · mp4 · 245.3 MB · 12:34 · h264/aac" and "thumbnail: yes · subtitles: en · cut 1:30 - 3:00"
				const std::string sep {" \xC2\xB7 "};
				c.info1 = (fi.resolution.empty() ? "audio only" : fi.resolution) + sep + fi.ext + sep + (fi.size.empty() ? "?" : fi.size);
				if(!fi.duration.empty())
					c.info1 += sep + fi.duration;
				if(!fi.vcodec.empty() || !fi.acodec.empty())
					c.info1 += sep + (fi.vcodec.empty() ? "-" : fi.vcodec) + "/" + (fi.acodec.empty() ? "-" : fi.acodec);
				if(!fi.resolution.empty() && fi.acodec.empty())
					c.info1 += sep + "NO AUDIO"; // 69: make silent downloads obvious
				c.info2 = std::string {"thumbnail: "} + (fi.thumb ? "yes" : "no");
				c.info2 += sep + "subtitles: " + (fi.subs.empty() ? std::string {"none"} : fi.subs);
				if(!fi.cut.empty())
					c.info2 += sep + "cut " + fi.cut;
			}
		}
		// 69: group, English title, subtitle chips
		if(bottoms.contains(url))
		{
			auto &bot {bottoms.at(url)};
			c.group = bot.group;
			if(conf.cb_translate_titles && !bot.is_playlist() && !c.title.empty() && c.title != "..." && !bot.info_thread_active)
			{
				if(bot.title_en.empty())
				{
					std::string en;
					bool have {false};
					{
						std::lock_guard tlock {titles->m};
						const auto it {titles->en.find(url)};
						if(it != titles->en.end())
						{
							have = true;
							en = it->second;
						}
					}
					if(have)
						bot.title_en = en.empty() ? std::string {"="} : en; // "=" : the title is already English
					else request_title_translation(url, c.title);
				}
				if(!bot.title_en.empty() && bot.title_en != "=" && bot.title_en != c.title)
				{
					c.orig_title = c.title;
					c.title = bot.title_en;
				}
			}
			if(!bot.info_thread_active && !bot.is_playlist())
			{
				try
				{
					std::set<std::string> sel;
					{
						std::stringstream ss {bot.sub_langs};
						std::string code;
						while(std::getline(ss, code, ','))
							if(!code.empty())
								sel.insert(code);
					}
					if(bot.vidinfo_contains("subtitles") && bot.vidinfo["subtitles"].is_object())
						for(auto it {bot.vidinfo["subtitles"].begin()}; it != bot.vidinfo["subtitles"].end(); ++it)
						{
							if(it.key() == "live_chat" || !it->is_array() || it->empty())
								continue;
							std::string name {it.key()};
							if(it->front().contains("name") && it->front()["name"].is_string())
								name = it->front()["name"].get<std::string>();
							c.subs.push_back({it.key(), name});
							if(sel.contains(it.key()))
								c.subs_sel.insert(it.key());
						}
					// picked ones first (in the order of the preferred languages), then the rest
					std::stable_sort(c.subs.begin(), c.subs.end(), [&](const auto &a, const auto &b)
					{
						return c.subs_sel.contains(a.first) > c.subs_sel.contains(b.first);
					});
				}
				catch(...) {}
			}
		}
		if(bottoms.contains(url))
		{
			auto &bot {bottoms.at(url)};
			c.folder_state = bot.custom_outpath.empty() ? 1 : 2;
			c.folder = (bot.custom_outpath.empty() ? conf.outpath : bot.custom_outpath).wstring();
			c.quality = quality_label(bot);
			c.quality_custom = bot.quality != 0;
		}
		{
			static bool logged {false};
			if(!logged)
			{
				logged = true;
				applog::write("ui", "card buttons: folder_state=" + std::to_string(c.folder_state) + ", common options=" + (conf.common_dl_options ? "on" : "off") + ", ui revision 11");
			}
		}
		std::lock_guard lock {thumbs->m};
		const auto it {thumbs->imgs.find(url)};
		if(it != thumbs->imgs.end() && it->second)
			c.thumb = it->second.get();
		return c;
	};

	// the card's folder button: choose this item's own download folder
	// the card's buttons open a menu: folder (default / choose / recent) and quality
	auto card_url = [this](size_t idx) -> std::wstring
	{
		auto cat {lbq.at(0)};
		if(idx >= cat.size())
			return {};
		auto url {cat.at(idx).value<lbqval_t>().url};
		if(!bottoms.contains(url))
			return {};
		if(bottoms.at(url).started)
		{
			applog::write("queue", L"card button ignored, item is downloading: " + url);
			return {};
		}
		return url;
	};
	tgrid.on_folder_click = [this, card_url](size_t idx, int x, int y)
	{
		const auto url {card_url(idx)};
		if(url.empty())
			return;
		::widgets::Menu m;
		m.item_pixels(24);
		fill_folder_menu(m, {url});
		m.popup_await(tgrid, x, y);
		tgrid.refresh();
	};
	// 69: drag a card's folder row onto another card -> that card (or all selected cards, when it is selected) uses the same folder
	tgrid.on_folder_drop = [this](size_t src, size_t dst)
	{
		auto cat {lbq.at(0)};
		if(src >= cat.size() || dst >= cat.size())
			return;
		const auto src_url {cat.at(src).value<lbqval_t>().url};
		if(!bottoms.contains(src_url))
			return;
		const fs::path folder {bottoms.at(src_url).custom_outpath};
		std::vector<std::wstring> urls;
		if(cat.at(dst).selected())
		{
			for(const auto &pos : lbq.selected())
				if(pos.cat == 0 && pos.item != src)
					urls.push_back(lbq.at(pos).value<lbqval_t>().url);
		}
		else urls.push_back(cat.at(dst).value<lbqval_t>().url);
		std::erase_if(urls, [this](const std::wstring &u) { return !bottoms.contains(u) || bottoms.at(u).started; });
		if(urls.empty())
			return;
		if(folder.empty())
			reset_items_folder(urls);
		else set_items_folder(urls, folder);
		applog::write("folder", L"folder dragged from item " + src_url + L" onto " + std::to_wstring(urls.size()) + L" item(s)");
	};
	// 69: groups
	auto url_at = [this](size_t idx) -> std::wstring
	{
		auto cat {lbq.at(0)};
		return idx < cat.size() ? cat.at(idx).value<lbqval_t>().url : std::wstring {};
	};
	// the dragged card, or all selected cards when the dragged one is selected
	auto drag_urls = [this, url_at](size_t src)
	{
		std::vector<std::wstring> urls;
		auto cat {lbq.at(0)};
		if(src < cat.size() && cat.at(src).selected())
		{
			for(const auto &pos : lbq.selected())
				if(pos.cat == 0)
					urls.push_back(lbq.at(pos).value<lbqval_t>().url);
		}
		else urls.push_back(url_at(src));
		std::erase_if(urls, [this](const std::wstring &u) { return u.empty() || !bottoms.contains(u) || bottoms.at(u).started; });
		return urls;
	};
	tgrid.group_of = [this, url_at](size_t idx) -> std::wstring
	{
		const auto url {url_at(idx)};
		return bottoms.contains(url) ? bottoms.at(url).group : std::wstring {};
	};
	tgrid.group_folder = [this](const std::wstring &group) -> std::wstring
	{
		const auto urls {group_urls(group)};
		if(urls.empty())
			return {};
		const auto &bot {bottoms.at(urls.front())};
		return (bot.custom_outpath.empty() ? conf.outpath : bot.custom_outpath).wstring();
	};
	tgrid.on_card_drop = [this, url_at, drag_urls](size_t src, size_t dst)
	{
		const auto dst_url {url_at(dst)};
		if(!bottoms.contains(dst_url))
			return;
		auto &dbot {bottoms.at(dst_url)};
		auto urls {drag_urls(src)};
		std::erase(urls, dst_url);
		if(urls.empty())
			return;
		std::wstring group {dbot.group};
		if(group.empty())
		{
			// new group, named after the card it was dropped on
			std::wstring base {nana::to_wstring(dbot.media_title.empty() ? lbq.at(0).at(dst).text(2) : dbot.media_title)};
			if(base.size() > 60)
				base = base.substr(0, 57) + L"...";
			group = new_group_name(base.empty() || base == L"..." ? std::wstring {L"Group"} : base);
			urls.push_back(dst_url);
		}
		join_group(urls, group, dbot.custom_outpath);
	};
	tgrid.on_group_drop = [this, drag_urls](size_t src, const std::wstring &group)
	{
		auto urls {drag_urls(src)};
		const auto members {group_urls(group)};
		if(urls.empty() || members.empty())
			return;
		join_group(urls, group, bottoms.at(members.front()).custom_outpath);
	};
	tgrid.on_group_folder_click = [this](const std::wstring &group, int x, int y)
	{
		auto urls {group_urls(group)};
		std::erase_if(urls, [this](const std::wstring &u) { return bottoms.at(u).started.load(); });
		if(urls.empty())
			return;
		::widgets::Menu m;
		m.item_pixels(24);
		fill_folder_menu(m, urls);
		m.popup_await(tgrid, x, y);
		tgrid.refresh();
	};
	tgrid.on_group_context = [this](const std::wstring &group, int x, int y)
	{
		::widgets::Menu m;
		m.item_pixels(24);
		m.append("Select all items of this group", [this, group](nana::menu::item_proxy)
		{
			const auto urls {group_urls(group)};
			for(auto item : lbq.at(0))
			{
				const auto u {item.value<lbqval_t>().url};
				item.select(std::find(urls.begin(), urls.end(), u) != urls.end());
			}
			tgrid.refresh();
		});
		m.append("Ungroup (the items stay in the queue)", [this, group](nana::menu::item_proxy)
		{
			ungroup(group_urls(group));
		});
		m.popup_await(tgrid, x, y);
		tgrid.refresh();
	};
	// 69: subtitle chips on the cards: click = use / don't use that language, "+" = all languages
	tgrid.on_sub_click = [this, url_at](size_t idx, int chip, int x, int y)
	{
		const auto url {url_at(idx)};
		if(!bottoms.contains(url) || bottoms.at(url).started)
			return;
		auto &bot {bottoms.at(url)};
		auto toggle = [this, &bot](const std::string &code)
		{
			std::vector<std::string> langs;
			std::stringstream ss {bot.sub_langs};
			std::string s;
			while(std::getline(ss, s, ','))
				if(!s.empty())
					langs.push_back(s);
			if(std::erase(langs, code) == 0)
				langs.push_back(code);
			bot.sub_langs.clear();
			for(const auto &l : langs)
				bot.sub_langs += (bot.sub_langs.empty() ? "" : ",") + l;
			bot.subs_touched = true;
			queue_save();
		};
		const thumb_grid::card_t c = tgrid.card(idx);
		if(chip >= 0 && chip < static_cast<int>(c.subs.size()))
			toggle(c.subs[chip].first);
		else
		{
			::widgets::Menu m;
			m.item_pixels(24);
			for(const auto &[code, name] : c.subs)
			{
				const auto i {m.size()};
				m.append(name + "  (" + code + ")", [toggle, code](nana::menu::item_proxy) { toggle(code); });
				m.check_style(i, nana::menu::checks::highlight);
				m.checked(i, c.subs_sel.contains(code));
			}
			m.popup_await(tgrid, x, y);
		}
		tgrid.refresh();
	};

	tgrid.on_quality_click = [this, card_url](size_t idx, int x, int y)
	{
		const auto url {card_url(idx)};
		if(url.empty())
			return;
		::widgets::Menu m;
		m.item_pixels(24);
		fill_quality_menu(m, {url});
		m.popup_await(tgrid, x, y);
		tgrid.refresh();
	};

	tgrid.on_click = [this](size_t idx, bool ctrl, bool shift)
	{
		auto cat {lbq.at(0)};
		if(idx >= cat.size())
			return;
		auto item {cat.at(idx)};
		const auto url {item.value<lbqval_t>().url};
		// Explorer-style: Ctrl toggles, Shift selects the range from the anchor (Ctrl+Shift adds the range)
		if(shift && (thumb_anchor < cat.size() || last_selected))
		{
			const size_t anchor {thumb_anchor < cat.size() ? thumb_anchor : last_selected->pos().item};
			const auto from {std::min<size_t>(anchor, idx)}, to {std::max<size_t>(anchor, idx)};
			lbq.auto_draw(false);
			if(!ctrl)
				for(auto &sel : lbq.selected())
					if(sel.cat == 0 && (sel.item < from || sel.item > to))
						lbq.at(sel).select(false);
			for(auto p {from}; p <= to && p < cat.size(); p++)
				cat.at(p).select(true);
			lbq.auto_draw(true);
		}
		else if(ctrl)
		{
			item.select(!item.selected());
			thumb_anchor = idx;
		}
		else
		{
			thumb_anchor = idx;
			for(auto &sel : lbq.selected())
				if(sel.item != idx)
					lbq.at(sel).select(false);
			item.select(true);
			if(url != qurl)
			{
				bottoms.show(url);
				outbox.current(url);
				qurl = url;
				l_url.update_caption();
			}
		}
		tgrid.refresh();
	};

	// rubber-band selection and Ctrl+A in the thumbnail view
	tgrid.on_box_select = [this](const std::vector<size_t> &idxs, bool additive)
	{
		auto cat {lbq.at(0)};
		if(idxs.empty())
			return;
		lbq.auto_draw(false);
		std::set<size_t> want(idxs.begin(), idxs.end());
		if(!additive)
			for(auto &sel : lbq.selected())
				if(sel.cat != 0 || !want.contains(sel.item))
					lbq.at(sel).select(false);
		for(auto i : idxs)
			if(i < cat.size() && !cat.at(i).selected())
				cat.at(i).select(true);
		lbq.auto_draw(true);
		thumb_anchor = idxs.front();
		// show the options of the first selected item
		const auto front {lbq.selected()};
		if(!front.empty())
		{
			const auto url {lbq.at(front.front()).value<lbqval_t>().url};
			if(url != qurl && bottoms.contains(url))
			{
				bottoms.show(url);
				outbox.current(url);
				qurl = url;
				l_url.update_caption();
			}
		}
		update_options_caption();
		tgrid.refresh();
	};

	tgrid.on_dblclick = [this](size_t)
	{
		show_output();
		lbq_can_drag = false;
	};

	tgrid.on_context = [this](size_t, int x, int y)
	{
		auto url {queue_pop_menu(x, y)};
		if(!url.empty())
		{
			lbq.auto_draw(false);
			queue_remove_item(url);
			lbq.auto_draw(true);
		}
		tgrid.refresh();
	};

	tgrid.on_need_thumb = [this](size_t idx) { queue_request_thumb(idx); };

	// keeps progress/status text and freshly downloaded thumbnails up to date while the view is showing
	thumb_timer.interval(std::chrono::milliseconds {700});
	thumb_timer.elapse([this]
	{
		if(!g_exiting && tgrid.visible())
			tgrid.refresh();
	});
}


void GUI::queue_request_thumb(size_t idx)
{
	auto cat {lbq.at(0)};
	if(idx >= cat.size())
		return;
	const std::wstring url {cat.at(idx).value<lbqval_t>().url};
	if(!bottoms.contains(url))
		return;
	auto &bot {bottoms.at(url)};
	if(bot.info_thread_active || bot.vidinfo.empty())
		return; // media info not available (yet)

	std::string turl;
	try
	{
		const auto &vi {bot.vidinfo};
		if(vi.contains("thumbnails") && vi["thumbnails"].is_array())
		{
			// prefer a small JPEG (what the decoder supports), e.g. YouTube's mqdefault
			for(auto &el : vi["thumbnails"])
				if(el.contains("url") && el["url"].is_string() && el["url"].get<std::string>().rfind("mqdefault.jpg") != std::string::npos)
					turl = el["url"];
			if(turl.empty())
				for(auto it {vi["thumbnails"].rbegin()}; it != vi["thumbnails"].rend(); ++it)
				{
					if(!it->contains("url") || !(*it)["url"].is_string())
						continue;
					const auto u {(*it)["url"].get<std::string>()};
					if(u.find(".jpg") != std::string::npos || u.find(".jpeg") != std::string::npos || u.find(".png") != std::string::npos)
					{
						turl = u;
						break;
					}
				}
		}
		if(turl.empty() && vi.contains("thumbnail") && vi["thumbnail"].is_string())
			turl = vi["thumbnail"];
	}
	catch(...) { turl.clear(); }

	{
		std::lock_guard lock {thumbs->m};
		if(!thumbs->requested.insert(url).second)
			return;
	}
	if(turl.empty() || !turl.starts_with("http"))
		return;

	auto cache {thumbs};
	const auto hwnd_main {hwnd};
	const auto grid_handle {tgrid.handle()};
	std::thread([cache, url, turl, hwnd_main, grid_handle]
	{
		std::string error;
		const auto data {util::get_inet_res(turl, &error)};
		if(data.empty() || g_exiting)
			return;
		auto img {std::make_shared<nana::paint::image>()};
		img->open(data.data(), data.size());
		if(img->empty()) // unsupported format (e.g. webp): the card keeps its placeholder
			return;
		{
			std::lock_guard lock {cache->m};
			cache->imgs[url] = img;
		}
		if(!g_exiting)
			PostMessage(hwnd_main, WM_REFRESH, reinterpret_cast<WPARAM>(grid_handle), 0);
	}).detach();
}


void GUI::queue_set_view(bool thumbnails, bool save)
{
	if(save)
		conf.queue_thumbs = thumbnails;
	btn_view.caption(thumbnails ? "View: Thumbnails" : "View: List");
	plc_queue.field_display("lbq", !thumbnails);
	plc_queue.field_display("gridbar", thumbnails);
	plc_queue.field_display("tgrid", thumbnails);
	plc_queue.collocate();
	if(thumbnails)
	{
		tgrid.show();
		thumb_timer.start();
		tgrid.refresh();
	}
	else
	{
		thumb_timer.stop();
		tgrid.hide();
		lbq.show();
		nana::api::refresh_window(lbq);
	}
}


/*** 69: groups, playlists split into groups, automatic subtitles, English titles ***/

std::vector<std::wstring> GUI::group_urls(const std::wstring &group)
{
	std::vector<std::wstring> urls;
	if(group.empty())
		return urls;
	for(auto item : lbq.at(0))
	{
		const auto url {item.value<lbqval_t>().url};
		if(bottoms.contains(url) && bottoms.at(url).group == group)
			urls.push_back(url);
	}
	return urls;
}


std::wstring GUI::new_group_name(const std::wstring &base)
{
	auto taken = [this](const std::wstring &name) { return !group_urls(name).empty(); };
	if(!taken(base))
		return base;
	for(int n {2}; n < 1000; n++)
	{
		const auto name {base + L" (" + std::to_wstring(n) + L")"};
		if(!taken(name))
			return name;
	}
	return base;
}


// all these items join the group and use the same download folder (empty folder = the default folder)
void GUI::join_group(std::vector<std::wstring> urls, std::wstring group, const fs::path &folder)
{
	std::erase_if(urls, [this](const std::wstring &u) { return !bottoms.contains(u) || bottoms.at(u).started; });
	if(urls.empty() || group.empty())
		return;
	for(const auto &u : urls)
		bottoms.at(u).group = group;
	set_items_folder(urls, folder);
	applog::write("group", L"group \"" + group + L"\": " + std::to_wstring(urls.size()) + L" item(s) added, folder: " +
		(folder.empty() ? std::wstring {L"(default)"} : folder.wstring()));
	queue_save();
	tgrid.refresh();
}


void GUI::ungroup(const std::vector<std::wstring> &urls)
{
	for(const auto &u : urls)
		if(bottoms.contains(u))
			bottoms.at(u).group.clear();
	queue_save();
	tgrid.refresh();
}


static std::wstring safe_folder_name(std::wstring name)
{
	for(auto &ch : name)
		if(ch < 32 || std::wstring_view {L"<>:\"/\\|?*"}.find(ch) != std::wstring_view::npos)
			ch = L'_';
	while(!name.empty() && (name.back() == L'.' || name.back() == L' '))
		name.pop_back();
	while(!name.empty() && name.front() == L' ')
		name.erase(0, 1);
	if(name.size() > 120)
		name.resize(120);
	return name.empty() ? std::wstring {L"Playlist"} : name;
}


// the playlist's videos become separate queue items in one group (all in the playlist's folder)
void GUI::split_playlist(const std::wstring &url, bool remove_playlist_item)
{
	if(!bottoms.contains(url))
		return;
	auto &pl {bottoms.at(url)};
	if(pl.playlist_info.empty() || !pl.playlist_info.contains("entries") || !pl.playlist_info["entries"].is_array())
		return;
	const nlohmann::json entries = pl.playlist_info["entries"];
	const std::vector<bool> selection = pl.playlist_selection;
	std::string title8;
	if(pl.playlist_info.contains("title") && pl.playlist_info["title"].is_string())
		title8 = pl.playlist_info["title"].get<std::string>();
	else if(pl.playlist_info.contains("id") && pl.playlist_info["id"].is_string())
		title8 = pl.playlist_info["id"].get<std::string>();
	const std::wstring title {title8.empty() ? std::wstring {L"Playlist"} : nana::to_wstring(title8)};
	const auto group {new_group_name(title)};
	fs::path folder {pl.custom_outpath};
	if(conf.cb_playlist_folder)
		folder = (folder.empty() ? conf.outpath : folder) / safe_folder_name(title);

	std::vector<std::wstring> urls;
	lbq.auto_draw(false);
	for(size_t n {0}; n < entries.size(); n++)
	{
		if(n < selection.size() && !selection[n])
			continue;
		const auto &e {entries[n]};
		std::string u;
		if(e.contains("url") && e["url"].is_string())
			u = e["url"].get<std::string>();
		else if(e.contains("webpage_url") && e["webpage_url"].is_string())
			u = e["webpage_url"].get<std::string>();
		if(u.empty())
			continue;
		const auto wu {nana::to_wstring(u)};
		if(lbq.item_from_value(wu) != lbq.empty_item)
			continue; // already in the queue
		add_url(wu, false, false, 0);
		if(bottoms.contains(wu))
		{
			bottoms.at(wu).group = group;
			urls.push_back(wu);
		}
	}
	lbq.auto_draw(true);
	if(!urls.empty())
	{
		set_items_folder(urls, folder);
		lbq_erase_url_to_select = urls.front();
		tgrid.collapsed.insert(group); // imported playlists start folded (click the header to open)
		conf.collapsed_groups = tgrid.collapsed;
	}
	applog::write("group", L"playlist split into group \"" + group + L"\": " + std::to_wstring(urls.size()) + L" item(s)");
	if(remove_playlist_item && !urls.empty())
		queue_remove_item(url);
	else queue_save();
	tgrid.refresh();
}


// preferred subtitle languages (settings, default "en,vi") that the video really has
void GUI::auto_pick_subs(gui_bottom &bot)
{
	if(!conf.cb_auto_subs || bot.subs_touched || !bot.sub_langs.empty() || bot.is_playlist())
		return;
	try
	{
		if(!bot.vidinfo_contains("subtitles") || !bot.vidinfo["subtitles"].is_object())
			return;
		std::vector<std::string> keys;
		for(auto it {bot.vidinfo["subtitles"].begin()}; it != bot.vidinfo["subtitles"].end(); ++it)
			if(it.key() != "live_chat" && it->is_array() && !it->empty())
				keys.push_back(it.key());
		auto lower = [](std::string s) { for(auto &ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); return s; };
		std::string picked;
		std::stringstream ss {conf.sub_pref};
		std::string pref;
		while(std::getline(ss, pref, ','))
		{
			while(!pref.empty() && pref.front() == ' ') pref.erase(0, 1);
			while(!pref.empty() && pref.back() == ' ') pref.pop_back();
			pref = lower(pref);
			if(pref.empty())
				continue;
			std::string found;
			for(const auto &k : keys) // exact code first ("en"), then a variant ("en-GB")
				if(lower(k) == pref)
					found = k;
			if(found.empty())
				for(const auto &k : keys)
					if(lower(k).starts_with(pref + "-"))
					{
						found = k;
						break;
					}
			if(!found.empty() && (',' + picked + ',').find(',' + found + ',') == std::string::npos)
				picked += (picked.empty() ? "" : ",") + found;
		}
		bot.sub_langs = picked;
	}
	catch(...) {}
}


// English title from Google Translate (free endpoint, no key); at most 3 requests at the same time
void GUI::request_title_translation(const std::wstring &url, const std::string &title)
{
	if(title.empty() || title == "..." || g_exiting)
		return;
	if(titles->running >= 3)
		return; // asked again on the next repaint
	{
		std::lock_guard lock {titles->m};
		if(!titles->requested.insert(url).second)
			return;
	}
	titles->running++;
	auto cache {titles};
	const auto hwnd_main {hwnd};
	const auto grid_handle {tgrid.handle()};
	std::thread([cache, url, title, hwnd_main, grid_handle]
	{
		std::string q;
		for(unsigned char ch : title)
		{
			if(std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~')
				q += static_cast<char>(ch);
			else
			{
				char buf[4];
				snprintf(buf, sizeof buf, "%%%02X", ch);
				q += buf;
			}
		}
		std::string error, en;
		bool ok {false};
		const auto res {util::get_inet_res("https://translate.googleapis.com/translate_a/single?client=gtx&sl=auto&tl=en&dt=t&q=" + q, &error)};
		try
		{
			const nlohmann::json j = nlohmann::json::parse(res);
			if(j.is_array() && !j.empty() && j[0].is_array())
			{
				for(const auto &seg : j[0])
					if(seg.is_array() && !seg.empty() && seg[0].is_string())
						en += seg[0].get<std::string>();
				ok = true;
				const std::string src {j.size() > 2 && j[2].is_string() ? j[2].get<std::string>() : std::string {}};
				if(src == "en" || en == title)
					en.clear(); // already English
			}
		}
		catch(...) {}
		{
			std::lock_guard lock {cache->m};
			if(ok)
				cache->en[url] = en;
		}
		if(!ok)
			applog::write("translate", "title translation failed: " + (error.empty() ? res.substr(0, 120) : error));
		cache->running--;
		if(!g_exiting)
			PostMessage(hwnd_main, WM_REFRESH, reinterpret_cast<WPARAM>(grid_handle), 0);
	}).detach();
}



// 69 v2.22: new main layout ------------------------------------------------------------------------------
int GUI::item_state(const std::wstring &url, const std::string &status)
{
	if(bottoms.contains(url) && bottoms.at(url).started)
		return 0;
	if(status == "done" || status == "already downloaded")
		return 2;
	if(status.starts_with("error"))
		return 3;
	return 1;
}


void GUI::make_main_rail()
{
	main_rail.add(L'\uE8FD', "Queue");
	main_rail.add(L'\uE756', "Output");
	main_rail.add(L'\uE8B2', "Formats");
	main_rail.add(L'\uE713', "Settings");
	main_rail.select(0);
	main_rail.on_select = [this](size_t n)
	{
		const bool output_showing {!queue_panel.visible()};
		if(n == 0 && output_showing)
			show_queue();
		else if(n == 1 && !output_showing)
			show_output();
		else if(n == 2)
		{
			main_rail.select(output_showing ? 1 : 0);
			if(btn_ytfmtlist.enabled())
				btn_ytfmtlist.events().click.emit({}, btn_ytfmtlist);
			else (widgets::msgbox {*this, "Formats"} << "Select a queue item first (its formats are read when it is added).")();
		}
		else if(n == 3)
		{
			main_rail.select(output_showing ? 1 : 0);
			fm_settings();
		}
	};

	btn_add.tooltip("Add the link that is in the clipboard (same as clicking the link box).");
	btn_add.events().click([this] { l_url.events().mouse_up.emit({}, l_url); });

	kpis.source = [this]
	{
		int count[4] {0, 0, 0, 0};
		double speed {0};
		for(size_t cat {0}; cat < lbq.size_categ(); cat++)
			for(auto item : lbq.at(cat))
			{
				const std::wstring url {item.value<lbqval_t>().url};
				const int st {item_state(url, item.text(3))};
				count[st]++;
				if(st == 0)
					speed += bottoms.at(url).speed.load();
			}
		auto fmt_speed = [](double b)
		{
			char buf[32];
			if(b >= 1048576)
				snprintf(buf, sizeof buf, "%.1f MB/s", b / 1048576);
			else if(b >= 1024)
				snprintf(buf, sizeof buf, "%.0f KB/s", b / 1024);
			else return std::string {"Idle"};
			return std::string {buf};
		};
		std::vector<kpi_bar::box> v
		{
			{L'\uE896', std::to_string(count[0]), "Downloading", 0},
			{L'\uE823', std::to_string(count[1]), "Waiting", 0},
			{L'\uE73E', std::to_string(count[2]), "Done", 1},
		};
		if(count[3])
			v.push_back({L'\uE711', std::to_string(count[3]), "Failed", 2});
		else v.push_back({L'\uEC4A', count[0] ? fmt_speed(speed) : std::string {"Idle"}, "Speed", 0});
		return v;
	};
	kpis.on_click = [this](int n)
	{
		if(n == 3)
		{
			bool failed {false};
			for(size_t cat {0}; cat < lbq.size_categ() && !failed; cat++)
				for(auto item : lbq.at(cat))
					if(item.text(3).starts_with("error")) { failed = true; break; }
			if(!failed)
				return; // the speed box
		}
		if(!queue_panel.visible())
			show_queue();
		if(conf.queue_thumbs)
		{
			// cards: show only this kind (click again = show everything)
			queue_filter = queue_filter == n ? -1 : n;
			kpis.active = queue_filter;
			tgrid.relayout();
			kpis.update();
		}
		else
		{
			// list: select the items of this kind
			lbq.auto_draw(false);
			for(auto &ip : lbq.selected())
				lbq.at(ip).select(false);
			for(size_t cat {0}; cat < lbq.size_categ(); cat++)
				for(auto item : lbq.at(cat))
					if(item_state(item.value<lbqval_t>().url, item.text(3)) == n)
						item.select(true);
			lbq.auto_draw(true);
		}
	};
	tgrid.filter = [this](size_t i)
	{
		if(queue_filter < 0)
			return true;
		auto cat {lbq.at(0)};
		if(i >= cat.size())
			return true;
		auto item {cat.at(i)};
		return item_state(item.value<lbqval_t>().url, item.text(3)) == queue_filter;
	};
	kpi_timer.interval(std::chrono::milliseconds {800});
	kpi_timer.elapse([this]
	{
		if(g_exiting)
			return;
		kpis.update();
		if(queue_filter >= 0 && conf.queue_thumbs)
		{
			static std::string last;
			std::string sig;
			auto cat {lbq.at(0)};
			for(auto item : cat)
				sig += static_cast<char>('0' + item_state(item.value<lbqval_t>().url, item.text(3)));
			if(sig != last)
			{
				last = sig;
				tgrid.relayout();
			}
		}
	});
	kpi_timer.start();
}
