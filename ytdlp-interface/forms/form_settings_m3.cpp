// 69 v2.21: new settings window in a Material-You (Android 14/15) style:
// navigation rail on the left, pages of rounded cards with switches, segmented buttons, sliders, quality cards,
// theme preview tiles, accent colour dots and SponsorBlock chips. Values are written to conf at once.
// Extra options from YTDLnis: embed metadata, square cover, description file, audio format + quality,
// audio language, fragments, retries, IPv4, download archive, scheduled start / end.

#include "../gui.hpp"
#include "../settings_view.hpp"
#include <regex>
#include <ctime>
#include <fstream>
#include <cctype>
#include <nana/gui/filebox.hpp>
#include <nana/system/platform.hpp>

namespace
{
	const std::vector<std::pair<std::string, std::string>> accent_list
	{
		{"Violet", "#8b7cf6"}, {"Blue", "#4f8cff"}, {"Teal", "#2bc4b0"}, {"Green", "#3fcf6e"}, {"Lime", "#b8e000"},
		{"Yellow", "#f5c542"}, {"Orange", "#ff8a3d"}, {"Pink", "#ff5ca8"}, {"Red", "#ff5468"}, {"White", "#e8e8ee"}
	};

	// official SponsorBlock colours
	nana::color sblock_color(const std::string &key)
	{
		static const std::map<std::string, std::string> colors
		{
			{"all", "#9a9aa6"}, {"sponsor", "#00d400"}, {"intro", "#00ffff"}, {"outro", "#0202ed"}, {"selfpromo", "#ffff00"},
			{"preview", "#008fd6"}, {"filler", "#7300ff"}, {"interaction", "#cc00ff"}, {"music_offtopic", "#ff9900"},
			{"poi_highlight", "#ff1684"}, {"chapter", "#ffd679"}, {"hook", "#395699"}
		};
		const auto it {colors.find(key)};
		return nana::color {it == colors.end() ? std::string {"#888888"} : it->second};
	}

	// "1:5", "01:05", "0105" -> minutes after midnight, -1 if not a time
	int parse_hhmm(const std::string &s)
	{
		std::string d;
		for(char c : s)
			if(c >= '0' && c <= '9')
				d += c;
			else if(c != ':' && c != '.' && c != ' ' && c != 'h')
				return -1;
		if(d.empty() || d.size() > 4)
			return -1;
		int h {0}, m {0};
		if(s.find_first_of(":.h") != std::string::npos)
		{
			const auto p {s.find_first_of(":.h")};
			try
			{
				h = std::stoi(s.substr(0, p));
				const auto rest {s.substr(p + 1)};
				m = rest.empty() ? 0 : std::stoi(rest);
			}
			catch(...) { return -1; }
		}
		else if(d.size() <= 2)
			h = std::stoi(d);
		else
		{
			h = std::stoi(d.substr(0, d.size() - 2));
			m = std::stoi(d.substr(d.size() - 2));
		}
		if(h < 0 || h > 23 || m < 0 || m > 59)
			return -1;
		return h * 60 + m;
	}

	std::string fmt_hhmm(int mins)
	{
		char buf[8];
		snprintf(buf, sizeof buf, "%02d:%02d", mins / 60, mins % 60);
		return buf;
	}

	std::tm local_now()
	{
		std::time_t t {std::time(nullptr)};
		std::tm tm {};
		localtime_s(&tm, &t);
		return tm;
	}

	void open_url(const std::wstring &url)
	{
		ShellExecuteW(nullptr, L"open", url.data(), nullptr, nullptr, SW_SHOWNORMAL);
	}
}


bool GUI::sched_blocked()
{
	if(!conf.cb_schedule || !conf.cb_sched_end)
		return false;
	const int s {parse_hhmm(conf.sched_start)}, e {parse_hhmm(conf.sched_end)};
	if(s < 0 || e < 0 || s == e)
		return false;
	const auto tm {local_now()};
	const int now {tm.tm_hour * 60 + tm.tm_min};
	const bool inside {s < e ? (now >= s && now < e) : (now >= s || now < e)};
	return !inside;
}


void GUI::sched_tick()
{
	if(!conf.cb_schedule || g_exiting)
		return;
	const auto tm {local_now()};
	const int day {tm.tm_year * 400 + tm.tm_yday}, now {tm.tm_hour * 60 + tm.tm_min};
	const int s {parse_hhmm(conf.sched_start)}, e {parse_hhmm(conf.sched_end)};

	auto startable = [&](auto &item)
	{
		const auto status {item.text(3)};
		return !bottoms.at(item.value<lbqval_t>().url).started &&
			(status == "queued" || status.find("stopped") == 0 || status.find('%') != std::string::npos);
	};

	// start time: start the first waiting item (on_btn_dl also starts the next ones, up to the limit)
	if(s >= 0 && now >= s && now < s + 2 && sched_started_day != day)
	{
		sched_started_day = day;
		for(size_t cat {0}; cat < lbq.size_categ(); cat++)
			for(auto item : lbq.at(cat))
				if(startable(item))
				{
					const std::wstring url {item.value<lbqval_t>().url};
					applog::write("schedule", L"start time reached, starting the queue <- " + url);
					autostart_next_item = true;
					on_btn_dl(url);
					return;
				}
		applog::write("schedule", "start time reached, nothing waiting in the queue");
	}

	// end time: optionally stop what is running (yt-dlp resumes the .part files next time)
	if(conf.cb_sched_end && conf.cb_sched_stop && e >= 0 && now >= e && now < e + 2 && sched_stopped_day != day)
	{
		sched_stopped_day = day;
		std::vector<std::wstring> running;
		for(size_t cat {0}; cat < lbq.size_categ(); cat++)
			for(auto item : lbq.at(cat))
			{
				const std::wstring url {item.value<lbqval_t>().url};
				if(bottoms.at(url).started)
					running.push_back(url);
			}
		if(!running.empty())
			applog::write("schedule", "end time reached, stopping " + std::to_string(running.size()) + " download(s)");
		for(const auto &url : running)
			if(bottoms.contains(url) && bottoms.at(url).started)
				process_queue_item(url);
	}
}


void GUI::update_cbmp3_caption()
{
	static const char *names[] {"MP3", "M4A", "Opus", "FLAC", "WAV"};
	const int f {std::clamp(conf.audio_conv, 0, 5)};
	if(f == 5)
	{
		cbmp3.caption("Extract audio (keep format)");
		cbmp3.tooltip("Keep only the sound, in the format the site sends it (no re-encoding).\n"
			"Change the format in Settings > Video & audio.");
	}
	else
	{
		cbmp3.caption(std::string {"Convert audio to "} + names[f]);
		cbmp3.tooltip(std::string {"Keep only the sound and convert it to "} + names[f] + ".\n"
			"Change the format and quality in Settings > Video & audio.");
	}
}


void GUI::fm_settings()
{
	using widgets::theme;
	using sv = settings_view;
	static size_t start_page {0};
	const unsigned initial_maxdl {conf.max_concurrent_downloads};
	bool open_classic {false};

	themed_form fm {nullptr, *this, {}, appear::decorate<appear::minimize, appear::maximize, appear::sizable>{}};
	fm.center(1000, 780);
	fm.caption(title + " - settings");
	fm.bgcolor(theme::fmbg);
	fm.snap(conf.cbsnap);
	fm.div("<rail weight=100> <switchable <view> <upd margin=[18,28,18,28]>>");

	fm.subclass_after(WM_KEYDOWN, [&](UINT, WPARAM wparam, LPARAM, LRESULT *)
	{
		if(wparam == 'S' && (GetAsyncKeyState(VK_CONTROL) & 0xff00))
			fm.close();
		return true;
	});

	nav_rail rail {fm};
	settings_view view {fm};
	updater.create(fm);
	make_updater_page(fm);
	fm["rail"] << rail;
	fm["view"] << view;
	fm["upd"] << updater.actual_handle();

	// ------------------------------------------------------------------ helpers
	auto curbot = [this]() -> gui_bottom & { return bottoms.current(); };

	// options that also live in the main window's "Download options" box
	auto link_cb = [&](widgets::cbox &cb, bool &confval, bool gui_bottom::*member, bool v)
	{
		confval = v;
		bot_showing = true;
		cb.check(v);
		bot_showing = false;
		auto &cur {curbot()};
		cur.*member = v;
		if(conf.common_dl_options)
			bottoms.propagate_cb_options(cur);
	};
	auto set_chapters = [&](int v)
	{
		conf.com_chap = v;
		bot_showing = true;
		com_chap.option(v);
		bot_showing = false;
		auto &cur {curbot()};
		cur.com_chap = v;
		if(conf.common_dl_options)
			bottoms.propagate_misc_options(cur);
	};
	auto set_rate = [&](double val, unsigned unit)
	{
		conf.ratelim = val;
		conf.ratelim_unit = unit;
		bot_showing = true;
		tbrate.caption(val > 0 ? util::format_double(val, 1) : std::string {});
		com_rate.option(unit);
		bot_showing = false;
		auto &cur {curbot()};
		cur.rate = tbrate.text();
		cur.ratelim_unit = unit;
		if(conf.common_dl_options)
			bottoms.propagate_misc_options(cur);
	};
	auto retheme = [&]
	{
		if(conf.cbtheme == 2)
		{
			system_theme(true);
			fm.system_theme(true);
		}
		else
		{
			dark_theme(conf.cbtheme == 0);
			fm.dark_theme(conf.cbtheme == 0);
		}
		nana::api::refresh_window(gpopt);
		tgrid.refresh();
	};
	auto set_common = [&](bool own_options)
	{
		if(conf.common_dl_options != own_options)
			return; // already like that
		auto &cur {curbot()};
		conf.common_dl_options = !own_options;
		l_outpath.source_path(&conf.outpath);
		apply_outpaths();
		if(conf.common_dl_options)
		{
			bottoms.propagate_cb_options(cur);
			bottoms.propagate_args_options(cur);
			bottoms.propagate_misc_options(cur);
		}
		show_btncopy(!conf.common_dl_options);
		std::string cap {"Download options"};
		auto sel {lbq.selected()};
		if(!sel.empty())
			gpopt.caption(conf.common_dl_options ? cap : cap + " for queue item #" + lbq.at(sel.front()).text(0));
		nana::api::refresh_window(gpopt);
	};
	auto popup_here = [&](widgets::Menu &m)
	{
		auto pos {nana::api::cursor_position()};
		nana::api::calc_window_point(view, pos);
		m.popup_await(view, pos.x, pos.y);
	};

	// aria2c presence, checked when the window gets the focus
	std::string aria_state;
	auto check_aria = [&]
	{
		if(fs::exists(conf.ytdlp_path.parent_path() / "aria2c.exe"))
			aria_state = "Found in the yt-dlp folder";
		else if(util::is_file_in_sys_path(L"aria2c.exe"))
			aria_state = "Found in the %PATH% system variable";
		else aria_state = "Not found (put aria2c.exe in the yt-dlp folder)";
	};
	check_aria();

	const auto &bot0 {bottoms.current()};
	const bool bctemplate {bot0.is_bcplaylist || bot0.is_bcchan};
	auto &output_template {bctemplate ? conf.output_template_bandcamp : conf.output_template};
	auto &output_template_default {bctemplate ? conf.output_template_default_bandcamp : conf.output_template_default};

	std::function<void(size_t, bool)> show_page;
	bool keep_scroll_now {false};

	// ------------------------------------------------------------------ pages
	auto page_downloads = [&]
	{
		std::vector<sv::item> v;
		v.push_back(sv::caption("Quality"));
		{
			sv::item it;
			it.k = sv::K::cards;
			it.options = {"Best available", "4320p", "2160p", "1440p", "1080p", "720p", "480p", "360p", "240p", "144p"};
			it.option_badges = {"BEST", "8K", "4K", "2K", "FHD", "HD", "SD", "360", "240", "144"};
			it.per_row = 5;
			it.get_i = [&] { return static_cast<int>(conf.pref_res); };
			it.set_i = [&](int n) { conf.pref_res = n; };
			v.push_back(it);
		}
		v.push_back(sv::note("The highest quality a download may have (the video's smaller side, so vertical videos work too). "
			"Each card in the queue can still pick its own quality.", L'\uE946'));
		v.push_back(sv::toggle(L'\uE916', "Prefer a higher frame rate", "When several formats have the same resolution, take the smoothest one (60 fps).",
			[&] { return conf.pref_fps; }, [&](bool b) { conf.pref_fps = b; }));
		{
			auto it {sv::toggle(L'\uE734', "YouTube 1080p Premium", "Prefer the 1080p format with the higher bitrate (format 616) when the video has it.",
				[&] { return conf.cb_premium; }, [&](bool b) { conf.cb_premium = b; })};
			it.visible = [&] { return !(conf.pref_res > 4 || conf.pref_vcodec == 0 || conf.pref_vcodec == 3); };
			v.push_back(it);
		}

		v.push_back(sv::caption("Format"));
		v.push_back(sv::segmented(L'\uE714', "File type", "The container of the finished file. MP4 plays everywhere.",
			{"Any", "MP4", "WebM", "MKV"}, [&] { return static_cast<int>(conf.pref_video); }, [&](int n) { conf.pref_video = n; }));
		v.push_back(sv::choice(L'\uE8D6', "Audio file type", "Used for the audio part. With MP4 pick m4a, or the file becomes MKV.",
			{"Any", "m4a", "mp3", "ogg", "webm", "flac", "opus"}, [&] { return static_cast<int>(conf.pref_audio); }, [&](int n) { conf.pref_audio = n; }));
		v.push_back(sv::choice(L'\uE8B2', "Video codec", "Prefer formats compressed with this codec. H.264 is the most compatible, AV1 the smallest.",
			{"Any", "AV1", "VP9.2 (HDR)", "VP9", "H.265", "H.264", "VP8", "H.263", "Theora"},
			[&] { return static_cast<int>(conf.pref_vcodec); }, [&](int n) { conf.pref_vcodec = n; }));
		v.push_back(sv::choice(L'\uE8D6', "Audio codec", "Prefer audio compressed with this codec.",
			{"Any", "FLAC", "ALAC", "WAV", "AIFF", "Opus", "Vorbis", "AAC", "MP4A", "MP3", "AC-4", "E-AC-3", "AC-3", "DTS"},
			[&] { return static_cast<int>(conf.pref_acodec); }, [&](int n) { conf.pref_acodec = n; }));
		v.push_back(sv::link(L'\uE897', "How these preferences work", [] { return std::string {"Opens a short explanation"}; },
			[&] { fm_settings_info(fm); }));

		v.push_back(sv::caption("File names"));
		v.push_back(sv::text(L'\uE8AC', "File name template", bctemplate ? "Used for Bandcamp albums and artists" : "How downloaded files are named",
			[&] { return nana::to_utf8(output_template); }, [&](const std::string &s) { output_template = nana::to_wstring(s); },
			nana::to_utf8(output_template_default), true));
		{
			auto it {sv::text(L'\uE8EF', "Playlist numbering", "Put in front of the file name for playlist videos. Empty = no numbers.",
				[&] { return nana::to_utf8(conf.playlist_indexing); }, [&](const std::string &s) { conf.playlist_indexing = nana::to_wstring(s); },
				"(no numbers)", true)};
			it.enabled = [bctemplate] { return !bctemplate; };
			v.push_back(it);
		}
		{
			sv::item it;
			it.k = sv::K::buttons;
			it.options = {"Reset file name", "Reset numbering", "Template help"};
			it.on_index = [&](int n)
			{
				if(n == 0)
					output_template = output_template_default;
				else if(n == 1 && !bctemplate)
					conf.playlist_indexing = conf.playlist_indexing_default;
				else if(n == 2)
					open_url(L"https://github.com/yt-dlp/yt-dlp#output-template");
			};
			v.push_back(it);
		}
		{
			auto it {sv::toggle(L'\uE8EF', "Pad numbers with zeros", "\"02 - name\" sorts before \"14 - name\" in a file manager.",
				[&] { return conf.cb_zeropadding; }, [&](bool b) { conf.cb_zeropadding = b; })};
			it.enabled = [bctemplate] { return !bctemplate; };
			v.push_back(it);
		}
		v.push_back(sv::toggle(L'\uE8B7', "Playlists in their own folder", "Uses the playlist title as the folder name (also channels and Bandcamp albums).",
			[&] { return conf.cb_playlist_folder; }, [&](bool b) { conf.cb_playlist_folder = b; }));
		view.page("Downloads", "What to download and how the files are named.", std::move(v), keep_scroll_now);
	};

	auto page_media = [&]
	{
		std::vector<sv::item> v;
		v.push_back(sv::caption("Put into the file"));
		v.push_back(sv::segmented(L'\uE8FD', "Chapters", "Split = one file per chapter.",
			{"Ignore", "Embed", "Split"}, [&] { return static_cast<int>(conf.com_chap); }, [&](int n) { set_chapters(n); }));
		v.push_back(sv::toggle(L'\uE7F0', "Embed subtitles", "The subtitles chosen on each card (CC chips) go into the video.",
			[&] { return conf.cbsubs; }, [&](bool b) { link_cb(cbsubs, conf.cbsubs, &gui_bottom::cbsubs, b); }));
		v.push_back(sv::toggle(L'\uEB9F', "Embed thumbnail", "The video picture becomes the file's cover.",
			[&] { return conf.cbthumb; }, [&](bool b) { link_cb(cbthumb, conf.cbthumb, &gui_bottom::cbthumb, b); }));
		v.push_back(sv::toggle(L'\uE8EC', "Embed metadata", "Title, artist, date and description are written into the file's tags.",
			[&] { return conf.cb_embed_meta; }, [&](bool b) { conf.cb_embed_meta = b; }));
		v.push_back(sv::toggle(L'\uE8A5', "Save the description", "Writes the video description to a .description text file next to the video.",
			[&] { return conf.cb_write_desc; }, [&](bool b) { conf.cb_write_desc = b; }));
		v.push_back(sv::toggle(L'\uE787', "File date = download date", "Off = the file gets the video's upload date.",
			[&] { return conf.cbtime; }, [&](bool b) { link_cb(cbtime, conf.cbtime, &gui_bottom::cbtime, b); }));
		v.push_back(sv::toggle(L'\uE8C6', "Exact cuts (force keyframes)", "Cleaner cuts for sections and SponsorBlock, but slower.",
			[&] { return conf.cbkeyframes; }, [&](bool b) { link_cb(cbkeyframes, conf.cbkeyframes, &gui_bottom::cbkeyframes, b); }));
		v.push_back(sv::note("These switches are the same as the \"Download options\" in the main window.", L'\uE946'));

		v.push_back(sv::caption("Cover picture"));
		{
			static const std::vector<std::pair<int, int>> sizes {{0, 0}, {320, 240}, {480, 360}, {640, 480}, {1280, 720}};
			std::vector<std::string> opts {"Original size", "320 x 240", "480 x 360", "640 x 480", "1280 x 720"};
			bool custom {true};
			for(const auto &s : sizes)
				if(s.first == conf.embed_thumb_w && s.second == conf.embed_thumb_h || (s.first == 0 && (conf.embed_thumb_w == 0 || conf.embed_thumb_h == 0)))
					custom = false;
			if(custom)
				opts.push_back("Custom " + std::to_string(conf.embed_thumb_w) + " x " + std::to_string(conf.embed_thumb_h));
			auto it {sv::choice(L'\uE740', "Cover size", "The cover is made smaller to fit inside this size (the shape stays the same).", opts,
				[&, custom] {
					if(conf.embed_thumb_w == 0 || conf.embed_thumb_h == 0)
						return 0;
					for(size_t n {1}; n < sizes.size(); n++)
						if(sizes[n].first == conf.embed_thumb_w && sizes[n].second == conf.embed_thumb_h)
							return static_cast<int>(n);
					return custom ? 5 : 0;
				},
				[&](int n) {
					if(n >= 0 && n < static_cast<int>(sizes.size()))
					{
						conf.embed_thumb_w = sizes[n].first;
						conf.embed_thumb_h = sizes[n].second;
					}
				})};
			it.enabled = [&] { return conf.cbthumb; };
			v.push_back(it);
		}
		{
			auto it {sv::toggle(L'\uE7C3', "Square cover for audio", "Crops the cover to a square, like a music album, when only the sound is downloaded.",
				[&] { return conf.cb_square_cover; }, [&](bool b) { conf.cb_square_cover = b; })};
			it.enabled = [&] { return conf.cbthumb; };
			v.push_back(it);
		}

		v.push_back(sv::caption("Audio"));
		v.push_back(sv::toggle(L'\uE8D6', "Audio only", "Keeps only the sound and converts it (same as the main window checkbox).",
			[&] { return conf.cbmp3; }, [&](bool b) { link_cb(cbmp3, conf.cbmp3, &gui_bottom::cbmp3, b); }));
		v.push_back(sv::segmented(L'\uE93C', "Audio format", "\"Original\" keeps what the site sends (no re-encoding).",
			{"MP3", "M4A", "Opus", "FLAC", "WAV", "Original"}, [&] { return conf.audio_conv; }, [&](int n) { conf.audio_conv = n; update_cbmp3_caption(); }));
		{
			auto it {sv::segmented(L'\uE9D9', "Audio quality", "Best = the highest variable bitrate.",
				{"Best", "320k", "256k", "192k", "128k"}, [&] { return conf.audio_kbps; }, [&](int n) { conf.audio_kbps = n; })};
			it.enabled = [&] { return conf.audio_conv <= 2; };
			v.push_back(it);
		}
		v.push_back(sv::text(L'\uE774', "Preferred audio language", "For videos with several audio tracks (dubbed). A language code like en, vi or ja. Empty = original.",
			[&] { return conf.audio_lang; }, [&](const std::string &s)
			{
				std::string t;
				for(char c : s)
					if(std::isalnum(static_cast<unsigned char>(c)) || c == '-')
						t += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				conf.audio_lang = t;
			}, "any (original)"));

		v.push_back(sv::caption("Subtitles"));
		v.push_back(sv::toggle(L'\uE7F0', "Pick subtitles automatically", "Only real subtitles, not the automatic captions. Change it per video with the CC chips on a card.",
			[&] { return conf.cb_auto_subs; }, [&](bool b) { conf.cb_auto_subs = b; }));
		{
			auto it {sv::text(L'\uE8C1', "Subtitle languages, in order", "First = main language. Example: en,vi",
				[&] { return conf.sub_pref; }, [&](const std::string &s)
				{
					std::string t;
					for(char c : s)
						if(c != ' ')
							t += c;
					conf.sub_pref = t;
				}, "en,vi")};
			it.enabled = [&] { return conf.cb_auto_subs; };
			v.push_back(it);
		}
		view.page("Video & audio", "What goes into the file, cover picture, audio and subtitles.", std::move(v), keep_scroll_now);
	};

	auto page_queue = [&]
	{
		std::vector<sv::item> v;
		v.push_back(sv::caption("Running"));
		v.push_back(sv::slider(L'\uE896', "Downloads at the same time", "The queue keeps this many downloads running.",
			1, 10, [&] { return static_cast<int>(conf.max_concurrent_downloads); }, [&](int n) { conf.max_concurrent_downloads = n; }));
		v.push_back(sv::slider(L'\uE721', "Links checked at the same time", "When you add many links. Higher is faster, but uses more CPU and YouTube may block you for a while.",
			1, static_cast<int>(std::max(1u, number_of_processors)), [&] { return static_cast<int>(conf.max_data_threads); }, [&](int n) { conf.max_data_threads = n; }));
		v.push_back(sv::toggle(L'\uE768', "Start the queue when the program opens", "",
			[&] { return conf.cb_queue_autostart; }, [&](bool b) { conf.cb_queue_autostart = b; }));
		v.push_back(sv::toggle(L'\uE893', "Start the next item when you stop one", "",
			[&] { return conf.cb_autostart; }, [&](bool b) { conf.cb_autostart = b; }));
		v.push_back(sv::toggle(L'\uE916', "Don't wait for slow processing", "Start the next item when merging or converting takes longer than 3 seconds.",
			[&] { return conf.cb_lengthyproc; }, [&](bool b) { conf.cb_lengthyproc = b; }));

		v.push_back(sv::caption("Adding links"));
		v.push_back(sv::toggle(L'\uE77F', "Add the copied link", "When the window becomes active, a link in the clipboard is added by itself.",
			[&] { return conf.cb_add_on_focus; }, [&](bool b) { conf.cb_add_on_focus = b; }));
		v.push_back(sv::toggle(L'\uE902', "Playlists as a group", "Every video gets its own card, together in one group that downloads to one folder.",
			[&] { return conf.cb_auto_split; }, [&](bool b) { conf.cb_auto_split = b; }));
		v.push_back(sv::toggle(L'\uE8C1', "English titles", "Cards show the title translated to English (Google Translate). File names stay the same.",
			[&] { return conf.cb_translate_titles; }, [&](bool b) { conf.cb_translate_titles = b; tgrid.refresh(); }));

		v.push_back(sv::caption("Items"));
		v.push_back(sv::toggle(L'\uE71D', "Each item has its own options", "Off = the main window's Download options and folder apply to every item.",
			[&] { return !conf.common_dl_options; }, [&](bool b) { set_common(b); }));
		v.push_back(sv::toggle(L'\uE74D', "Remove finished items by themselves", "The files stay on the disk.",
			[&] { return conf.cb_clear_done; }, [&](bool b) { conf.cb_clear_done = b; }));
		v.push_back(sv::toggle(L'\uE7BA', "Keep failed items when closing", "Items with the \"error\" status are saved too, so you can try them again later.",
			[&] { return conf.cb_save_errors; }, [&](bool b) { conf.cb_save_errors = b; }));
		v.push_back(sv::toggle(L'\uE8AC', "Show custom file names", "Items you renamed (F2) show that name instead of the title.",
			[&] { return conf.cb_display_custom_filenames; }, [&](bool b) { conf.cb_display_custom_filenames = b; }));
		view.page("Queue", "How the queue starts, adds and keeps items.", std::move(v), keep_scroll_now);
	};

	auto page_schedule = [&]
	{
		std::vector<sv::item> v;
		v.push_back(sv::caption("Skip what you already have"));
		v.push_back(sv::toggle(L'\uE73E', "Remember downloaded videos", "yt-dlp keeps a list (download archive) and skips every video on it, "
			"even after you moved or deleted the file.",
			[&] { return conf.cb_archive; }, [&](bool b) { conf.cb_archive = b; }));
		{
			auto it {sv::link(L'\uE8A5', "The list", [this]
			{
				std::error_code ec;
				const auto p {archive_path()};
				if(!fs::exists(p, ec))
					return std::string {"Empty - nothing recorded yet"};
				size_t n {0};
				std::ifstream f {p};
				std::string line;
				while(std::getline(f, line))
					if(!line.empty())
						n++;
				return std::to_string(n) + (n == 1 ? " video" : " videos") + " recorded. Click to open it.";
			}, [this]
			{
				std::error_code ec;
				if(fs::exists(archive_path(), ec))
					ShellExecuteW(nullptr, L"open", L"notepad.exe", (L'\"' + archive_path().wstring() + L'\"').data(), nullptr, SW_SHOWNORMAL);
			})};
			it.visible = [&] { return conf.cb_archive; };
			v.push_back(it);
		}
		{
			auto it {sv::button(L'\uE74D', "Forget all", "Videos on the list can be downloaded again.", "Clear list", [&, this]
			{
				std::error_code ec;
				if(fs::exists(archive_path(), ec) &&
					(widgets::msgbox {fm, "Clear the download archive", MB_YESNO} << "Forget every video on the list?\nThey can then be downloaded again.")() == IDYES)
					fs::remove(archive_path(), ec);
			})};
			it.visible = [&] { return conf.cb_archive; };
			v.push_back(it);
		}

		v.push_back(sv::caption("Time window"));
		v.push_back(sv::toggle(L'\uE823', "Start the queue at a set time", "Every day the queue starts by itself (the program must be open).",
			[&] { return conf.cb_schedule; }, [&](bool b) { conf.cb_schedule = b; sched_started_day = sched_stopped_day = -1; }));
		auto time_setter = [](std::string &target)
		{
			return [&target](const std::string &s)
			{
				const int m {parse_hhmm(s)};
				if(m >= 0)
					target = fmt_hhmm(m);
			};
		};
		{
			auto it {sv::text(L'\uE768', "Start time", "24-hour clock, like 01:00 or 23:30", [&] { return conf.sched_start; }, time_setter(conf.sched_start), "01:00")};
			it.enabled = [&] { return conf.cb_schedule; };
			v.push_back(it);
		}
		{
			auto it {sv::toggle(L'\uE71A', "End time", "Outside the hours the queue doesn't start new items by itself (you can still start one by hand).",
				[&] { return conf.cb_sched_end; }, [&](bool b) { conf.cb_sched_end = b; })};
			it.enabled = [&] { return conf.cb_schedule; };
			v.push_back(it);
		}
		{
			auto it {sv::text(L'\uE71A', "End at", "24-hour clock", [&] { return conf.sched_end; }, time_setter(conf.sched_end), "07:00")};
			it.enabled = [&] { return conf.cb_schedule && conf.cb_sched_end; };
			v.push_back(it);
		}
		{
			auto it {sv::toggle(L'\uE769', "Also stop running downloads at the end", "They continue from where they stopped the next time.",
				[&] { return conf.cb_sched_stop; }, [&](bool b) { conf.cb_sched_stop = b; })};
			it.enabled = [&] { return conf.cb_schedule && conf.cb_sched_end; };
			v.push_back(it);
		}
		{
			auto it {sv::link(L'\uE946', "Status", [&, this]() -> std::string
			{
				if(!conf.cb_schedule)
					return "Off";
				const int s {parse_hhmm(conf.sched_start)};
				if(s < 0)
					return "The start time is not valid";
				const auto tm {local_now()};
				const int now {tm.tm_hour * 60 + tm.tm_min};
				std::string str {"Next start: " + std::string {s > now ? "today" : "tomorrow"} + " at " + fmt_hhmm(s)};
				if(conf.cb_sched_end)
					str += sched_blocked() ? ". Right now: outside the hours (no new items start by themselves)" : ". Right now: inside the hours";
				return str;
			}, {})};
			v.push_back(it);
		}
		view.page("Skip & schedule", "Don't download the same video twice, and download at night.", std::move(v), keep_scroll_now);
	};

	auto page_network = [&]
	{
		std::vector<sv::item> v;
		v.push_back(sv::caption("Speed"));
		v.push_back(sv::text(L'\uEC4A', "Speed limit", "Empty or 0 = no limit (same as the main window box)",
			[&] { return conf.ratelim > 0 ? util::format_double(conf.ratelim, 1) : std::string {}; },
			[&](const std::string &s)
			{
				double d {0};
				try { d = s.empty() ? 0 : std::stod(s); }
				catch(...) { return; }
				set_rate(std::clamp(d, 0.0, 99999.0), conf.ratelim_unit);
			}, "no limit"));
		v.push_back(sv::segmented(L'\uEC4A', "Limit unit", "", {"KB/s", "MB/s"},
			[&] { return static_cast<int>(conf.ratelim_unit); }, [&](int n) { set_rate(conf.ratelim, n); }));
		v.push_back(sv::slider(L'\uE945', "Pieces at the same time", "Downloads several pieces (fragments) of a video at once. Helps on slow servers. 1 = normal.",
			1, 16, [&] { return conf.frag_threads; }, [&](int n) { conf.frag_threads = n; }, [](int n) { return n == 1 ? std::string {"Off"} : std::to_string(n); }));
		v.push_back(sv::slider(L'\uE72C', "Retries", "How many times a failed download or piece is tried again.",
			0, 30, [&] { return conf.retries; }, [&](int n) { conf.retries = n; }));
		v.push_back(sv::toggle(L'\uE968', "Use IPv4 only", "Can fix \"HTTP Error 403\" and slow speed on networks with a broken IPv6.",
			[&] { return conf.cb_ipv4; }, [&](bool b) { conf.cb_ipv4 = b; }));

		v.push_back(sv::caption("Proxy"));
		v.push_back(sv::toggle(L'\uE909', "Use a proxy", "",
			[&] { return conf.cb_proxy; }, [&](bool b) { conf.cb_proxy = b; }));
		{
			auto it {sv::text(L'\uE71B', "Proxy address", "HTTP: IP:PORT   SOCKS: socks5://IP:PORT   with sign-in: socks5://USER:PASS@IP:PORT",
				[&] { return nana::to_utf8(conf.proxy); }, [&](const std::string &s) { conf.proxy = nana::to_wstring(s); }, "IP:PORT", true)};
			it.enabled = [&] { return conf.cb_proxy; };
			v.push_back(it);
		}

		v.push_back(sv::caption("Cookies (sign-in)"));
		v.push_back(sv::choice(L'\uE72E', "Cookies from a browser", "yt-dlp uses your browser sign-in (age-restricted or members videos). Chrome may not work.",
			{"Off", "Brave", "Chrome", "Chromium", "Edge", "Firefox", "Opera", "Safari", "Vivaldi", "Whale"},
			[&] { return static_cast<int>(conf.com_cookies); }, [&](int n) { conf.com_cookies = n; if(n) conf.cb_cookies = false; }));
		{
			auto it {sv::text(L'\uE713', "Browser options", "Optional, in the form :PROFILE::CONTAINER (passed as it is)",
				[&] { return conf.cookie_options; }, [&](const std::string &s) { conf.cookie_options = s; }, ":PROFILE::CONTAINER", true)};
			it.enabled = [&] { return conf.com_cookies != 0; };
			v.push_back(it);
		}
		auto pick_cookies = [&, this]
		{
			nana::filebox fb {fm, true};
			if(!conf.cookies_path.empty())
			{
				if(conf.cookies_path.string().find(".\\") == 0)
					fb.init_file(appdir / conf.cookies_path.filename());
				else fb.init_file(conf.cookies_path);
			}
			else fb.init_path(appdir);
			fb.allow_multi_select(false);
			fb.add_filter("Cookies file", "*.txt;*.*");
			fb.title("Select a text file with cookies exported from a browser");
			auto res {fb()};
			if(res.size())
				conf.cookies_path = util::to_relative_path(res.front());
		};
		{
			sv::item it {sv::toggle(L'\uE8E5', "Cookies from a file", "", [&] { return conf.cb_cookies; }, [&, pick_cookies](bool b)
			{
				conf.cb_cookies = b;
				if(b)
				{
					conf.com_cookies = 0;
					if(conf.cookies_path.empty())
						pick_cookies();
				}
			})};
			it.sub_fn = [&] { return conf.cookies_path.empty() ? std::string {"No file chosen"} : conf.cookies_path.string(); };
			v.push_back(it);
		}
		v.push_back(sv::button(L'\uE8B7', "Cookies file", "A cookies.txt exported from the browser (Netscape format).", "Choose...", pick_cookies));

		v.push_back(sv::caption("aria2c"));
		v.push_back(sv::link(L'\uE946', "aria2c.exe", [&] { return aria_state; }, {}));
		v.push_back(sv::toggle(L'\uE896', "Download with aria2c", "An external downloader that can be faster on some sites (--downloader aria2c).",
			[&] { return conf.cb_aria; }, [&](bool b) { conf.cb_aria = b; }));
		{
			auto it {sv::text(L'\uE943', "aria2c options", "Passed with --downloader-args",
				[&] { return conf.aria_options; }, [&](const std::string &s) { conf.aria_options = s; }, "-x 16 -s 16 -k 1M", true)};
			it.enabled = [&] { return conf.cb_aria; };
			v.push_back(it);
		}
		view.page("Network", "Speed, retries, proxy and sign-in.", std::move(v), keep_scroll_now);
	};

	auto page_sblock = [&]
	{
		std::vector<sv::item> v;
		v.push_back(sv::note("SponsorBlock is a list made by viewers that marks parts of YouTube videos, like sponsor messages. "
			"Pick what to turn into chapters and what to cut out.", L'\uEA18'));
		auto chips = [&](const std::vector<std::wstring> &cats, std::vector<int> &list, bool &on)
		{
			sv::item it;
			it.k = sv::K::chips;
			for(const auto &c : cats)
			{
				const auto key {nana::to_utf8(c)};
				it.options.push_back(sblock_infos.contains(key) ? sblock_infos[key].first : key);
				it.colors.push_back(sblock_color(key));
			}
			it.get_m = [&list](int n) { return std::find(list.begin(), list.end(), n) != list.end(); };
			it.set_m = [&list](int n, bool b)
			{
				list.erase(std::remove(list.begin(), list.end(), n), list.end());
				if(b)
				{
					if(n == 0)
						list.clear();             // "All" replaces the single categories
					else list.erase(std::remove(list.begin(), list.end(), 0), list.end());
					list.push_back(n);
				}
				std::sort(list.begin(), list.end());
			};
			it.enabled = [&on] { return on; };
			return it;
		};
		v.push_back(sv::caption("Mark as chapters"));
		v.push_back(sv::toggle(L'\uE8FD', "Mark these parts", "They become chapters you can skip in the player (--sponsorblock-mark).",
			[&] { return conf.cb_sblock_mark; }, [&](bool b) { conf.cb_sblock_mark = b; }));
		v.push_back(chips(sblock_cats_mark, conf.sblock_mark, conf.cb_sblock_mark));
		v.push_back(sv::caption("Cut out of the video"));
		v.push_back(sv::toggle(L'\uE8C6', "Remove these parts", "They are cut out of the file (--sponsorblock-remove).",
			[&] { return conf.cb_sblock_remove; }, [&](bool b) { conf.cb_sblock_remove = b; }));
		v.push_back(chips(sblock_cats_remove, conf.sblock_remove, conf.cb_sblock_remove));
		v.push_back(sv::link(L'\uE897', "What the categories mean", [] { return std::string {"wiki.sponsor.ajay.app"}; },
			[] { open_url(L"https://wiki.sponsor.ajay.app/w/Segment_Categories"); }));
		view.page("SponsorBlock", "Only for YouTube links.", std::move(v), keep_scroll_now);
	};

	auto page_look = [&]
	{
		std::vector<sv::item> v;
		v.push_back(sv::caption("Theme"));
		{
			sv::item it;
			it.k = sv::K::tiles;
			it.options = {"Light", "Dark", "AMOLED black"};
			if(system_supports_darkmode())
				it.options.push_back("Follow Windows");
			it.get_i = [&] { return conf.cbtheme == 2 ? 3 : (conf.cbtheme == 1 ? 0 : (conf.amoled ? 2 : 1)); };
			it.set_i = [&](int n)
			{
				if(n == 0)
					conf.cbtheme = 1;
				else if(n == 1 || n == 2)
				{
					conf.cbtheme = 0;
					conf.amoled = n == 2;
				}
				else conf.cbtheme = 2;
				retheme();
			};
			it.draw_tile = [&](nana::paint::graphics &g, const nana::rectangle &r, int n)
			{
				const nana::color acc {conf.accent};
				auto mini = [&](const nana::rectangle &w, const nana::color &bg, const nana::color &card, const nana::color &line)
				{
					const int u {util::scale(1)};
					g.round_rectangle(w, util::scale(10), util::scale(10), line, true, bg);
					// rail
					g.round_rectangle(nana::rectangle {w.x + 6 * u, w.y + 8 * u, static_cast<unsigned>(10 * u), static_cast<unsigned>(10 * u)}, 5 * u, 5 * u, acc, true, acc);
					for(int k {0}; k < 2; k++)
						g.round_rectangle(nana::rectangle {w.x + 6 * u, w.y + (24 + k * 14) * u, static_cast<unsigned>(10 * u), static_cast<unsigned>(8 * u)}, 4 * u, 4 * u, line, true, line);
					// cards
					const int cx {w.x + 24 * u}, cw {static_cast<int>(w.width) - 30 * u};
					for(int k {0}; k < 2; k++)
					{
						const int cy {w.y + (8 + k * 22) * u};
						if(cy + 18 * u > w.y + static_cast<int>(w.height))
							break;
						g.round_rectangle(nana::rectangle {cx, cy, static_cast<unsigned>(std::max(10, cw)), static_cast<unsigned>(18 * u)}, 6 * u, 6 * u, card, true, card);
						g.round_rectangle(nana::rectangle {cx + 6 * u, cy + 6 * u, static_cast<unsigned>(std::max(4, cw / 3)), static_cast<unsigned>(6 * u)}, 3 * u, 3 * u, line, true, line);
						g.round_rectangle(nana::rectangle {cx + cw - 22 * u, cy + 5 * u, static_cast<unsigned>(16 * u), static_cast<unsigned>(8 * u)}, 4 * u, 4 * u, acc, true, acc);
					}
				};
				const nana::color lbg {"#f4f3f8"}, lcard {"#ffffff"}, lline {"#d8d6e0"},
					dbg {"#1c1b22"}, dcard {"#2a2932"}, dline {"#3b3a45"}, abg {"#000000"}, acard {"#141418"}, aline {"#2a2a30"};
				if(n == 0)
					mini(r, lbg, lcard, lline);
				else if(n == 1)
					mini(r, dbg, dcard, dline);
				else if(n == 2)
					mini(r, abg, acard, aline);
				else
				{
					const unsigned half {r.width / 2};
					mini(nana::rectangle {r.x, r.y, half - util::scale(3), r.height}, lbg, lcard, lline);
					mini(nana::rectangle {r.x + static_cast<int>(half) + util::scale(3), r.y, half - util::scale(3), r.height}, dbg, dcard, dline);
				}
			};
			v.push_back(it);
		}
		v.push_back(sv::caption("Accent colour"));
		{
			sv::item it;
			it.k = sv::K::swatches;
			for(const auto &a : accent_list)
				it.colors.push_back(nana::color {a.second});
			it.get_i = [&]
			{
				for(size_t n {0}; n < accent_list.size(); n++)
					if(accent_list[n].second == conf.accent)
						return static_cast<int>(n);
				return -1;
			};
			it.set_i = [&](int n)
			{
				if(n < 0 || n >= static_cast<int>(accent_list.size()))
					return;
				conf.accent = accent_list[n].second;
				retheme();
			};
			v.push_back(it);
		}
		v.push_back(sv::caption("Fine tuning"));
		v.push_back(sv::slider(L'\uE706', "Contrast", "Makes the surfaces stand out more from each other.",
			0, 30, [&] { return static_cast<int>(std::lround(conf.contrast * 100)); }, [&](int n)
			{
				conf.contrast = n / 100.0;
				apply_theme(theme::is_dark());
				fm.bgcolor(theme::fmbg);
				updater.refresh_theme();
				nana::api::refresh_window(gpopt);
			}));
		v.push_back(sv::toggle(L'\uE790', "Use my own colours", "Your custom colours for the current light or dark theme.",
			[&] { return theme::is_dark() ? conf.cb_custom_dark_theme : conf.cb_custom_light_theme; },
			[&](bool b) { (theme::is_dark() ? conf.cb_custom_dark_theme : conf.cb_custom_light_theme) = b; retheme(); }));
		v.push_back(sv::button(L'\uE70F', "Edit my colours", "Change every colour of the program by hand.", "Edit...", [&] { fm_colors(fm); retheme(); }));
		v.push_back(sv::slider(L'\uE8B9', "Card size", "Size of the cards in the thumbnail view (same as the slider above the queue).",
			55, 100, [&] { return conf.card_zoom; }, [&](int n)
			{
				conf.card_zoom = n;
				sl_cardsize.value(n - 55);
				tgrid.zoom(n / 100.0);
			}, [](int n) { return std::to_string(n) + "%"; }));

		v.push_back(sv::caption("Windows"));
		v.push_back(sv::toggle(L'\uE740', "Snap windows to the screen edges", "",
			[&] { return conf.cbsnap; }, [&](bool b) { conf.cbsnap = b; fm.snap(b); snap(b); }));
		v.push_back(sv::toggle(L'\uE73F', "No minimum width for the main window", "",
			[&] { return conf.cbminw; }, [&](bool b)
			{
				conf.cbminw = b;
				if(!b)
				{
					auto sz {nana::api::window_outline_size(*this)};
					if(sz.width < static_cast<unsigned>(minw))
					{
						sz.width = minw;
						nana::api::window_outline_size(*this, sz);
					}
				}
			}));
		v.push_back(sv::segmented(L'\uE8B7', "The folder picker starts in", "", {"Program folder", "Current folder"},
			[&] { return conf.open_dialog_origin ? 1 : 0; }, [&](int n) { conf.open_dialog_origin = n == 1; }));
		v.push_back(sv::toggle(L'\uE8EF', "Exact file sizes in the formats window", "Shows the full number of bytes.",
			[&] { return conf.cb_formats_fsize_bytes; }, [&](bool b) { conf.cb_formats_fsize_bytes = b; }));
		v.push_back(sv::button(L'\uE81C', "Logs and crash reports", "Send these when you report a problem.", "Open folder", [this] { open_logs_folder(); }));
		view.page("Look", "Theme, colours and windows.", std::move(v), keep_scroll_now);
	};

	auto page_presets = [&]
	{
		std::vector<sv::item> v;
		v.push_back(sv::note("A preset is a snapshot of the download settings (Downloads, Video & audio, Queue, SponsorBlock, Network) "
			"and of the main window's Download options. Load one to switch everything at once.", L'\uE8F1'));
		v.push_back(sv::text(L'\uE710', "New preset from the current settings", "Type a name and press Enter",
			[] { return std::string {}; }, [&](const std::string &name)
			{
				if(name.empty())
					return;
				if(conf_presets.contains(name))
				{
					(widgets::msgbox {fm, "Duplicate name"}.icon(MB_ICONERROR) << "A preset named \"" << name << "\" already exists.")();
					return;
				}
				for(const auto &el : conf_presets)
					if(conf.equals_preset(el.second))
					{
						(widgets::msgbox {fm, "Duplicate preset"}.icon(MB_ICONERROR) << "The preset \"" << el.first << "\" already has the current settings.")();
						return;
					}
				conf_presets[name] = conf;
				show_page(rail.selected(), true);
			}, "My preset"));
		v.push_back(sv::caption("Your presets"));
		if(conf_presets.empty())
			v.push_back(sv::note("No presets yet."));
		for(auto &el : conf_presets)
		{
			const std::string name {el.first};
			v.push_back(sv::link(L'\uE728', name.empty() ? "(no name)" : name, [&, name]
			{
				return conf_presets.contains(name) && conf.equals_preset(conf_presets[name]) ?
					std::string {"\xE2\x9C\x93 Matches the current settings"} : std::string {"Click to load, save, rename or delete"};
			}, [&, name]
			{
				if(!conf_presets.contains(name))
					return;
				widgets::Menu m;
				m.item_pixels(util::scale(28));
				const bool same {conf.equals_preset(conf_presets[name])};
				m.append("Load this preset", [&, name](nana::menu::item_proxy)
				{
					conf.from_preset(conf_presets[name]);
					bottoms.current().argset = conf.argset;
					// show the loaded values in the main window
					bot_showing = true;
					com_args.caption(conf.argset);
					com_chap.option(conf.com_chap);
					com_rate.option(conf.ratelim_unit);
					cbsubs.check(conf.cbsubs);
					cbthumb.check(conf.cbthumb);
					cbtime.check(conf.cbtime);
					cbkeyframes.check(conf.cbkeyframes);
					cbmp3.check(conf.cbmp3);
					cbargs.check(conf.cbargs);
					tbrate.caption(conf.ratelim ? util::format_double(conf.ratelim, 1) : std::string {});
					bot_showing = false;
					apply_outpaths();
					if(conf.common_dl_options)
					{
						auto &cur {bottoms.current()};
						cur.cbsubs = conf.cbsubs;
						cur.cbthumb = conf.cbthumb;
						cur.cbtime = conf.cbtime;
						cur.cbkeyframes = conf.cbkeyframes;
						cur.cbmp3 = conf.cbmp3;
						cur.cbargs = conf.cbargs;
						cur.com_chap = conf.com_chap;
						cur.ratelim_unit = conf.ratelim_unit;
						cur.rate = tbrate.text();
						bottoms.propagate_args_options(cur);
						bottoms.propagate_cb_options(cur);
						bottoms.propagate_misc_options(cur);
					}
				});
				m.append("Save the current settings into it", [&, name](nana::menu::item_proxy)
				{
					for(const auto &e : conf_presets)
						if(e.first != name && conf.equals_preset(e.second))
						{
							(widgets::msgbox {fm, "Duplicate preset"}.icon(MB_ICONERROR) << "The preset \"" << e.first << "\" already has the current settings.")();
							return;
						}
					conf_presets[name].from_preset(conf);
				});
				m.enabled(0, !same);
				m.enabled(1, !same);
				m.append_splitter();
				m.append("Rename...", [&, name](nana::menu::item_proxy)
				{
					const auto res {input_box(fm, "Rename preset", "New name for the preset:", name)};
					if(!res.first || res.second == name)
						return;
					if(conf_presets.contains(res.second))
					{
						(widgets::msgbox {fm, "Duplicate name"}.icon(MB_ICONERROR) << "A preset named \"" << res.second << "\" already exists.")();
						return;
					}
					auto node {conf_presets.extract(name)};
					node.key() = res.second;
					conf_presets.insert(std::move(node));
				});
				m.append("Delete", [&, name](nana::menu::item_proxy)
				{
					if((widgets::msgbox {fm, "Delete preset", MB_YESNO} << "Delete the preset \"" << name << "\"?")() == IDYES)
						conf_presets.erase(name);
				});
				popup_here(m);
				show_page(rail.selected(), true);
			}));
		}
		view.page("Presets", "Save and switch between sets of settings.", std::move(v), keep_scroll_now);
	};

	auto page_about = [&]
	{
		std::vector<sv::item> v;
		v.push_back(sv::link(L'\uE946', "69-ytdlp-interface " + ver_tag + (X64 ? " (64-bit)" : " (32-bit)"),
			[] { return std::string {"Based on ytdlp-interface by ErrorFlynn. Click to open the original project page."}; },
			[] { open_url(L"https://github.com/ErrorFlynn/ytdlp-interface"); }));
		v.push_back(sv::link(L'\uE713', "Classic settings window", [] { return std::string {"The old settings window with the same options (plus tooltips)"}; },
			[&] { open_classic = true; fm.close(); }));
		v.push_back(sv::caption("Libraries"));
		const std::vector<std::pair<std::string, std::string>> libs
		{
			{"Nana C++ GUI library", "v1.8 (custom)"}, {"JSON for Modern C++", "v3.12.0"}, {"libjpeg-turbo", "v3.1.2"},
			{"libpng", "v1.6.37"}, {"bit7z", "v3.1.3"}
		};
		for(const auto &l : libs)
			v.push_back(sv::link(L'\uE943', l.first, [s = l.second] { return s; }, {}));
		v.push_back(sv::caption("Keyboard shortcuts"));
		const std::vector<std::pair<std::string, std::string>> keys
		{
			{"Ctrl+S", "Settings"}, {"Ctrl+F", "Formats"}, {"Ctrl+C", "Copy the selected links"}, {"Ctrl+Tab", "Switch view (queue / output)"},
			{"F2", "Set the file name of a queue item"}, {"Delete", "Delete queue items"}, {"Ctrl+Num0", "Reset the window size and position"},
			{"Esc", "Close a window"}
		};
		for(const auto &k : keys)
			v.push_back(sv::link(L'\uE765', k.first, [s = k.second] { return s; }, {}));
		view.page("About", "", std::move(v), keep_scroll_now);
	};

	auto updater_shown = [&]
	{
		updater_check_paths(false);
		if(!cb_chan_stable.checked() && !cb_chan_nightly.checked())
			updater_init_page(fm);
		else updater_display_version_ffmpeg();
		const bool red {conf.ytdlp_path.filename().string() == "ytdl-patched-red.exe"};
		cb_chan_stable.enabled(!red);
		cb_chan_nightly.enabled(!red);
		nana::api::refresh_window(updater);
	};

	enum { P_DL, P_MEDIA, P_QUEUE, P_SCHED, P_NET, P_SBLOCK, P_LOOK, P_UPD, P_PRESETS, P_ABOUT };
	rail.add(L'\uE896', "Downloads");
	rail.add(L'\uE8B2', "Video & audio");
	rail.add(L'\uE8FD', "Queue");
	rail.add(L'\uE823', "Schedule");
	rail.add(L'\uE774', "Network");
	rail.add(L'\uEA18', "SponsorBlock");
	rail.add(L'\uE790', "Look");
	rail.add(L'\uE895', "Updates");
	rail.add(L'\uE8F1', "Presets");
	rail.add(L'\uE946', "About");

	show_page = [&](size_t n, bool keep_scroll)
	{
		auto &plc {fm.get_place()};
		if(n == P_UPD)
		{
			view.commit();
			plc.field_display("upd", true);
			plc.collocate();
			updater_shown();
			return;
		}
		plc.field_display("view", true);
		plc.collocate();
		keep_scroll_now = keep_scroll;
		switch(n)
		{
		case P_DL: page_downloads(); break;
		case P_MEDIA: page_media(); break;
		case P_QUEUE: page_queue(); break;
		case P_SCHED: page_schedule(); break;
		case P_NET: page_network(); break;
		case P_SBLOCK: page_sblock(); break;
		case P_LOOK: page_look(); break;
		case P_PRESETS: page_presets(); break;
		default: page_about(); break;
		}
		keep_scroll_now = false;
	};
	rail.on_select = [&](size_t n) { show_page(n, false); };

	// the Updates page reads its own widgets; keep the tooltips of the old window
	const auto ffmpeg_tip {"Where the program puts the FFmpeg files when it updates FFmpeg.\n"
		"<bold>.\\ </>means the program folder (where ytdlp-interface.exe is located)."};
	l_ffmpeg.tooltip(ffmpeg_tip);
	l_ffmpeg_path.tooltip(ffmpeg_tip);
	l_ytdlp.tooltip("<bold>.\\ </>means the program folder (where ytdlp-interface.exe is located).");

	fm.events().focus([&](const nana::arg_focus &arg)
	{
		if(arg.getting)
		{
			check_aria();
			view.refresh();
		}
	});

	fm.events().unload([&]
	{
		view.commit();
		start_page = rail.selected();

		if(conf.max_concurrent_downloads > initial_maxdl && lbq.item_count() > 1)
		{
			for(size_t cat(0); cat < lbq.size_categ(); cat++)
				for(auto item : lbq.at(cat))
				{
					auto url {item.value<lbqval_t>().url};
					if(bottoms.at(url).started)
					{
						start_next_urls(url);
						cat = lbq.size_categ();
						break;
					}
				}
		}

		updater_working = false;
		if(thr_updater.joinable())
			thr_updater.join();
		if(thr_updater_deno.joinable())
			thr_updater_deno.join();
		if(thr_releases.joinable())
			thr_releases.detach();
		if(thr_releases_ffmpeg.joinable())
			thr_releases_ffmpeg.detach();
		if(thr_releases_ytdlp.joinable())
			thr_releases_ytdlp.detach();
		if(thr_versions.joinable())
			thr_versions.detach();
		if(thr_ver_ffmpeg.joinable())
			thr_ver_ffmpeg.detach();

		conf.unfinished_queue_items.clear();
		lbq.auto_draw(false);
		for(size_t cat {0}; cat < lbq.size_categ(); cat++)
		{
			auto icat {lbq.at(cat)};
			if(icat.size())
			{
				auto &qitems {conf.unfinished_queue_items.emplace_back(icat.text(), std::vector<std::string>{}).second};
				for(auto item : icat)
				{
					const auto &bottom {bottoms.at(item.value<lbqval_t>().url)};
					const auto outfile {bottom.outfile.filename().string()};
					if(conf.cb_display_custom_filenames)
					{
						if(!bottom.outfile.empty())
							item.text(2, outfile);
					}
					else if(item.text(2).size() == outfile.size())
					{
						std::string media_title {bottom.media_title};
						if(!nana::is_utf8(media_title))
						{
							std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t> u16conv;
							auto u16str {u16conv.from_bytes(media_title)};
							std::wstring wstr(u16str.size(), L'\0');
							memcpy(&wstr.front(), &u16str.front(), wstr.size() * 2);
							std::wstring_convert<std::codecvt_utf8<wchar_t>> u8conv;
							media_title = u8conv.to_bytes(wstr);
						}
						item.text(2, media_title);
					}

					const auto text {item.text(3)};
					if(text != "done" && text != "already downloaded" && (!text.starts_with("error") || conf.cb_save_errors))
						qitems.push_back(nana::to_utf8(item.value<lbqval_t>().url));
				}
			}
		}
		lbq.auto_draw(true);
		tgrid.refresh();

		if(!fn_write_conf() && errno)
		{
			std::string error {std::strerror(errno)};
			widgets::msgbox mbox {fm, "69-ytdlp-interface - error writing settings file"};
			mbox.icon(MB_ICONERROR);
			(mbox << confpath.string() << "\n\nAn error occured when trying to save the settings file:\n\n" << error)();
		}
	});

	fm.theme_callback([&](bool dark)
	{
		apply_theme(dark);
		fm.bgcolor(theme::fmbg);
		updater_display_version_deno();
		updater_display_version_ytdlp();
		updater_display_version_ffmpeg();
		updater.refresh_theme();
		view.refresh();
		nana::api::refresh_window(rail);
		return true;
	});

	if(conf.cbtheme == 2)
	{
		if(system_supports_darkmode())
			fm.system_theme(true);
		else
		{
			conf.cbtheme = 1;
			fm.dark_theme(false);
		}
	}
	else fm.dark_theme(conf.cbtheme == 0);

	fm.collocate();
	if(start_page > P_ABOUT)
		start_page = 0;
	rail.select(start_page);
	show_page(start_page, false);
	fm.modality();

	if(open_classic)
		fm_settings_classic();
}
