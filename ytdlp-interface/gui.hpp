#pragma once

#include <thread>
#include <sstream>
#include <algorithm>
#include <unordered_set>
#include <iostream>
#include <atlbase.h> // CComPtr
#include <Shobjidl.h> // ITaskbarList3
#include <nana/gui/timer.hpp>

#include "widgets.hpp"
#include "thumbgrid.hpp"
#include "rail.hpp" // 69 v2.22: side menu + stat boxes
#include <mutex>
#include <set>
#include "themed_form.hpp"
#include "types.hpp"
#include "msgbox.hpp"
#include "util.hpp"

#undef min
#undef max

namespace fs = std::filesystem;
const int YTDLP_DOWNLOAD {0}, YTDLP_POSTPROCESS {1}, ADD_URL {2};
const bool X64 {INTPTR_MAX == INT64_MAX}, win7 {util::is_win7()};
const std::string ytdlp_fname {X64 ? (win7 ? "yt-dlp_win7.exe" : "yt-dlp.exe") : (win7 ? "yt-dlp_x86_win7.exe" : "yt-dlp_x86.exe")};


class GUI : public themed_form, IDropTarget
{
public:

	GUI();

	static settings_t conf;
	static std::unordered_map<std::string, settings_t> conf_presets;
	static nana::internationalization lang;
	fs::path confpath, infopath;
	std::function<bool()> fn_write_conf;
	nlohmann::json unfinished_qitems_data;
	bool items_initialized {false};

private:

	nlohmann::json releases;
	fs::path self_path, appdir;
	std::thread::id main_thread_id;
	std::string inet_error, url_latest_ffmpeg, url_latest_ytdlp, url_latest_deno, url_latest_ytdlp_relnotes, url_latest_deno_relnotes;
	std::wstring drop_cliptext_temp, lbq_url_to_select, lbq_erase_url_to_select;
	std::atomic_int active_info_threads {0}, total_info_threads {0};
	std::wstringstream multiple_url_text;
	long minw {0}, minh {0}; // min frame size
	bool auto_compact {false}, fullscreen {false}; // compact = options panel auto-hidden because the window is short (e.g. snapped to a screen corner)
	WINDOWPLACEMENT wp_fs {sizeof(WINDOWPLACEMENT)};
	LONG_PTR style_fs {0};
	unsigned size_latest_ffmpeg {0}, size_latest_ytdlp {0}, size_latest_deno {0}, number_of_processors {4};
	bool menu_working {false}, thumbthr_working {false}, use_ffmpeg_location {false},
		autostart_next_item {true}, lbq_can_drag {false}, no_draw_freeze {true}, save_queue {false},
		pwr_can_shutdown {false}, pwr_shutdown {false}, pwr_hibernate {false}, pwr_sleep {false}, start_suspend_fm {false}, 
		close_when_finished {false}, bot_showing {false};
	std::thread thr_updater, thr_releases, thr_versions, thr_ver_ffmpeg, thr_thumb, thr_menu_start_stop, thr_releases_ffmpeg, thr_releases_ytdlp,
		thr_qitem_data, thr_queue_remove, thr_ver_deno, thr_releases_deno, thr_updater_deno;
	CComPtr<ITaskbarList3> i_taskbar;
	UINT WM_TASKBAR_BUTTON_CREATED {0};
	const std::string ver_tag {"v2.22.0"}, title {"69-ytdlp-interface " + ver_tag/*.substr(0, 5)*/};
	const unsigned MINW {640}, MINH {480}; // min client area size
	nana::drawerbase::listbox::item_proxy *last_selected {nullptr};
	nana::timer tmsg, tqueue, t_load_qitem_data, t_url_flash;
	std::string tmsg_title, tmsg_text;
	nana::window tmsg_parent;

	struct { nana::menu *m {nullptr}; std::size_t pos {0}; } vidsel_item;

	const std::vector<std::wstring>
		com_res_options {L"none", L"4320", L"2160", L"1440", L"1080", L"720", L"480", L"360", L"240", L"144"},
		com_audio_options {L"none", L"m4a", L"mp3", L"ogg", L"webm", L"flac", L"opus"},
		com_video_options {L"none", L"mp4", L"webm", L"mkv"},
		com_vcodec_options {L"none", L"av01", L"vp9.2", L"vp9", L"h265", L"h264", L"vp8", L"h263", L"theora"},
		com_acodec_options {L"none", L"flac", L"alac", L"wav", L"aiff", L"opus", L"vorbis", L"aac", L"mp4a", 
			L"mp3", L"ac4", L"eac3", L"ac3", L"dts"},
		sblock_cats_mark {L"all", L"sponsor", L"intro", L"outro", L"selfpromo", L"preview", L"filler", L"interaction", L"music_offtopic",
			L"poi_highlight", L"chapter", L"hook"},
		sblock_cats_remove {L"all", L"sponsor", L"intro", L"outro", L"selfpromo", L"preview", L"filler", L"interaction", L"music_offtopic", L"hook"},
		com_cookies_options {L"none", L"brave", L"chrome", L"chromium", L"edge", L"firefox", L"opera", L"safari", L"vivaldi", L"whale"};

	
	version_t ver_ffmpeg, ver_ffmpeg_latest, ver_ytdlp, ver_ytdlp_latest;
	semver_t cur_ver {ver_tag}, ver_deno, ver_deno_latest;

	class gui_bottom
	{
		GUI *pgui {nullptr};

	public:
		gui_bottom(GUI &gui);

		bool is_ytlink {false}, use_strfmt {false}, received_procmsg {false}, info_thread_active {false}, is_gen_playlist {false},
			is_ytplaylist {false}, is_ytchan {false}, is_bcplaylist {false}, is_bclink {false}, is_bcchan {false}, is_yttab {false},
			is_scplaylist {false}, cbtime {false}, cbthumb {false}, cbsubs {false}, cbkeyframes {false}, cbmp3 {false}, cbargs {false};

		std::atomic_bool working {false}, graceful_exit {false}, working_info {true}, started {false};
		std::atomic<double> speed {0}; // 69 v2.22: bytes per second of the running download
		fs::path outpath, outfile, merger_path, download_path, printed_path;
		fs::path custom_outpath; // the item's own download folder (empty = use the default folder)
		int quality {0}; // index into quality_options (0 = use the preference from the settings)
		std::string last_error; // full yt-dlp error line of the last failed download
		struct file_info_t // what the finished/existing file really contains (filled by probe_file_info)
		{
			bool valid {false}, thumb {false};
			std::string path, ext, size, resolution, duration, vcodec, acodec, subs, cut;
		} finfo;
		nlohmann::json vidinfo, playlist_info;
		std::vector<bool> playlist_selection;
		std::vector<std::pair<std::wstring, std::wstring>> sections;
		std::wstring url, strfmt, fmt1, fmt2, playsel_string, cmdinfo, playlist_vid_cmdinfo;
		std::string media_title, argset, rate, progtext, sub_langs, sub_format;
		// 69 v2.20: group (same folder for all its items), English title, subtitles picked by the user
		std::wstring group;
		std::string title_en;
		bool subs_touched {false};
		std::thread dl_thread, info_thread;
		DWORD dl_thread_id {0}, info_thread_id {0};
		unsigned idx_error {0}, ratelim_unit {0}, com_chap {0}, prog_amount {1000}, progval {0}, progval_shadow {0};
		nana::timer timer_proc;

		bool btnfmt_visible() { return pgui->get_place().field_visible("btn_ytfmtlist"); }
		fs::path file_path();
		bool using_custom_fmt() { return cbargs && argset.find("-f ") != -1; }
		bool archive_skip {false}; // 69 v2.21: yt-dlp said "already recorded in the archive"
		int playlist_selected();
		bool vidinfo_contains(std::string key);
		void apply_playsel_string();
		bool browse_for_filename();
		void from_json(const nlohmann::json &j);
		void to_json(nlohmann::json &j);
		bool is_playlist() const noexcept { return is_gen_playlist || is_ytplaylist || is_bcplaylist || is_scplaylist; }
		bool is_unknown() const noexcept { return !is_playlist() && !is_ytlink && !is_ytchan && !is_bclink && !is_yttab; }
	};

	class gui_bottoms
	{
		std::list<std::wstring> insertion_order;
		std::map<std::wstring, std::unique_ptr<gui_bottom>> bottoms;
		GUI *gui {nullptr};

	public:
		gui_bottoms(GUI *g) : gui {g} { add(L""); }
		auto contains(std::wstring key) { return bottoms.contains(key); }
		gui_bottom &at(std::wstring key) { return *bottoms.at(key); }
		gui_bottom &at(std::string key) { return *bottoms.at(nana::to_wstring(key)); }
		gui_bottom &at(int idx);
		gui_bottom &at(int idx) const;
		auto url_at(int idx);
		gui_bottom &current()
		{
			if(bottoms.size() == 1)
				return *bottoms.at(L"");
			return at(gui->qurl); 
		}
		auto begin() noexcept { return bottoms.begin(); }
		const auto begin() const noexcept { return bottoms.begin(); }
		auto rbegin() noexcept { return bottoms.rbegin(); }
		auto end() noexcept { return bottoms.end(); }
		auto rend() noexcept { return bottoms.rend(); }
		const auto end() const noexcept { return bottoms.end(); }
		auto size() const noexcept { return bottoms.size(); }
		gui_bottom *back() const;
		unsigned joinable_dl_threads() const;
		unsigned joinable_info_threads(bool active = false) const;
		unsigned total_threads() const;
		int index(std::wstring url) const;

		void show(std::wstring key);
		gui_bottom &add(std::wstring url);
		void erase(std::wstring url);
		void propagate_cb_options(const gui_bottom &srcbot);
		void propagate_args_options(const gui_bottom &srcbot);
		void propagate_misc_options(const gui_bottom &srcbot);
	};


	class Outbox : public widgets::Textbox
	{
		std::map<std::wstring, std::string> buffers {{L"", ""}};
		std::wstring current_;
		std::thread thr;
		std::thread::id main_thread_id;
		bool working {false};
		GUI *pgui {nullptr};
		nana::timer t_selcopy_flash, t_cmdcopy_flash;

	public:

		std::map<std::wstring, std::string> commands;

		Outbox() : Textbox() {};

		Outbox(GUI *parent, bool visible = true)
		{
			create(parent, visible);
		}

		~Outbox()
		{
			if(thr.joinable())
			{
				working = false;
				thr.join();
			}
		}

		void create(GUI *parent, bool visible = true);
		void show(std::wstring url);
		void erase(std::wstring url);
		void append(std::wstring url, std::string text);
		void caption(std::string text, std::wstring url = L"");
		auto caption() const { return textbox::caption(); }
		const auto &current_buffer() { return buffers[current_]; }
		const auto &buffer(std::wstring url) { return buffers[url]; }
		void buffer(std::wstring url, std::string buf) { buffers[url] = buf; }
		void current(std::wstring url) { current_ = url; }
		auto current() { return current_; }
		void clear(std::wstring url = L"");

		void append(std::wstring url, std::wstring text)
		{
			append(url, nana::to_utf8(text));
		}

		void caption(std::wstring text, std::wstring url = L"")
		{
			caption(nana::to_utf8(text), url);
		}
	};


	gui_bottoms bottoms {this};
	Outbox outbox {this};
	widgets::Overlay overlay {*this, &outbox};
	nana::panel<false> queue_panel {*this};
	nana::place plc_queue {queue_panel};
	widgets::Listbox lbq {queue_panel, &g_exiting};
	thumb_grid tgrid {queue_panel};
	// 69: thumbnail view toolbar: card size, fold / unfold all groups
	widgets::Label l_cardsize {queue_panel, "Card size"};
	widgets::Slider sl_cardsize {queue_panel};
	widgets::Button btn_fold_all {queue_panel, "Collapse all groups", true}, btn_unfold_all {queue_panel, "Expand all groups", true};
	widgets::Button btn_view {*this, "View: List", true};
	nana::timer thumb_timer;
	struct thumb_cache_t
	{
		std::mutex m;
		std::map<std::wstring, std::shared_ptr<nana::paint::image>> imgs;
		std::set<std::wstring> requested;
	};
	std::shared_ptr<thumb_cache_t> thumbs {std::make_shared<thumb_cache_t>()};
	// 69: English titles (Google Translate), filled by background threads
	struct title_cache_t
	{
		std::mutex m;
		std::map<std::wstring, std::string> en; // url -> English title ("" = already English)
		std::set<std::wstring> requested;
		std::atomic_int running {0};
	};
	std::shared_ptr<title_cache_t> titles {std::make_shared<title_cache_t>()};
	void request_title_translation(const std::wstring &url, const std::string &title);
	// 69: groups (playlists, or cards dragged onto each other) share one download folder
	std::vector<std::wstring> group_urls(const std::wstring &group);
	void join_group(std::vector<std::wstring> urls, std::wstring group, const fs::path &folder);
	void ungroup(const std::vector<std::wstring> &urls);
	std::wstring new_group_name(const std::wstring &base);
	void split_playlist(const std::wstring &url, bool remove_playlist_item);
	void auto_pick_subs(gui_bottom &bot);
	widgets::Button btn_qact {*this, "Queue actions", true}, btn_settings {*this, "Settings", true};
	std::wstring qurl;
	widgets::path_label l_url {*this, &qurl};
	// 69 v2.22: new main layout - side menu, "+ Add" button, stat boxes that filter the cards
	nav_rail main_rail {*this};
	kpi_bar kpis {*this};
	widgets::Button btn_add {*this, "+  Add"};
	nana::timer kpi_timer;
	int queue_filter {-1}; // -1 all, 0 downloading, 1 waiting, 2 done, 3 failed
	int item_state(const std::wstring &url, const std::string &status); // same numbers as queue_filter
	void make_main_rail();
	std::unordered_map<std::string, favicon_t> favicons;


/*** bottom ***/

	widgets::Group gpopt {*this, "Download options"};
	nana::place plcopt {*this};
	widgets::Textbox tbrate {gpopt}, tbseg1 {gpopt}, tbseg2 {gpopt};
	widgets::Progress prog {*this, this};
	widgets::Button btn_ytfmtlist {*this, "Select formats"}, btndl {*this, "Start download"}, btnlabel {gpopt}, btnerase {gpopt},
		btnq {*this, "Show output"}, btncopy {*this, "Apply options to all queue items"}, btnclear {*this, "Clear finished"};
	widgets::Label l_out {gpopt, "Download folder:"}, l_rate {gpopt, "Download rate limit:"}, l_chap {gpopt, "Chapters:"},
		l_seg {gpopt, "Segment, from:"}, l_seg_to {gpopt, "to:"}, l_seghint {gpopt, ""};
	widgets::path_label l_outpath {gpopt, &conf.outpath};
	widgets::Combox com_rate {gpopt}, com_args {gpopt}, com_chap {gpopt}, com_quality {gpopt};
	widgets::Label l_quality {gpopt, "Quality:"};
	widgets::cbox cbkeyframes {gpopt, "Force keyframes at cuts"}, cbmp3 {gpopt, "Convert audio to MP3"}, 
		cbsubs {gpopt, "Embed subtitles"}, cbthumb {gpopt, "Embed thumbnail"}, 
		cbtime {gpopt, "File modification time = time of writing"}, cbargs {gpopt, "Custom arguments:"};
	widgets::Separator separator {*this};
	widgets::Textbox minilog {*this}; // last lines of the selected item's output, under the options
	nana::timer minilog_timer;
	std::string minilog_shown;
	std::wstring minilog_url;
	size_t thumb_anchor {static_cast<size_t>(-1)}; // anchor card for Shift+click ranges
	widgets::Expcol expcol {*this};

	void segment_to_ui(const gui_bottom &bot);
	// download folders: conf.outpath is the default folder; an item may have its own (custom_outpath)
	bool pick_folder(const fs::path &start, const std::string &title, fs::path &result);
	void apply_outpath(gui_bottom &bot);
	void apply_outpaths();
	void set_default_folder(const fs::path &path);
	void choose_items_folder(std::vector<std::wstring> urls);
	void reset_items_folder(const std::vector<std::wstring> &urls);
	std::vector<std::wstring> selected_queue_urls();
	void open_logs_folder();
	void apply_to_selection(const std::function<void(gui_bottom &)> &fn);
	void update_options_caption();
	void update_minilog(bool force = false);
	fs::path expected_media_stem(gui_bottom &bot);
	static bool media_exists(const fs::path &stem, fs::path &found);
	void cleanup_failed_download(gui_bottom &bot, const std::string &output, fs::file_time_type started);
	void probe_file_info(gui_bottom &bot, const fs::path &file);
	// per-item folder / quality menus (card buttons and the queue's right-click menu)
	void fill_folder_menu(nana::menu &m, std::vector<std::wstring> urls);
	void fill_quality_menu(nana::menu &m, std::vector<std::wstring> urls);
	void set_items_folder(const std::vector<std::wstring> &urls, const fs::path &folder);
	void set_items_quality(const std::vector<std::wstring> &urls, int quality);
	int quality_target_height(gui_bottom &bot, int quality, bool &fallback); // exact, else next higher, else best lower
	std::wstring quality_label(gui_bottom &bot);
	std::mutex finfo_mtx; // guards gui_bottom::finfo (written by download threads, read by the UI)
	inline static const std::vector<std::string> quality_options
	{
		" Default (settings)", " Best", " 2160p (4K)", " 1440p", " 1080p", " 720p", " 480p", " 360p", " Audio only"
	};
	void show_btncopy(bool show);
	void show_btnfmt(bool show);

/*************/

	widgets::conf_page updater;	
	widgets::Label l_ver, l_ver_ytdlp, l_ver_ffmpeg, l_ver_deno, l_channel, l_ytdlp, l_ffmpeg, l_deno;
	widgets::path_label l_ytdlp_path, l_ffmpeg_path;
	widgets::Text l_vertext, l_ytdlp_text, l_ffmpeg_text, l_deno_text;
	widgets::Button btn_changes, btn_update, btn_update_ytdlp, btn_update_ffmpeg, btn_update_deno;
	widgets::cbox cb_startup, cb_selfonly, cb_chan_stable, cb_chan_nightly, cb_ffplay;
	nana::radio_group rgp_chan;
	widgets::Progress prog_updater, prog_updater_misc, prog_updater_deno;
	widgets::Separator sep1, sep2, sep3;
	nana::timer updater_t0, updater_t1, updater_t2, updater_t3;
	bool updater_working {false}, updater_working_deno {false};

	widgets::Title fm_alert_title;
	widgets::Text fm_alert_text;

	void updater_init_page(nana::window parent_for_msgbox);
	void updater_display_version();
	void updater_display_version_ffmpeg();
	void updater_display_version_ytdlp();
	void updater_display_version_deno();
	void updater_update_self(themed_form &parent);
	void updater_update_deno(themed_form &parent);
	void updater_update_misc(bool ytdlp, fs::path target = "");
	bool updater_check_paths(bool ffmpeg_only);
	void fm_settings();          // 69 v2.21: new Material-style settings (forms/form_settings_m3.cpp)
	void fm_settings_classic();  // the original settings window
	fs::path archive_path() const { return confpath.parent_path() / "download-archive.txt"; } // 69 v2.21
	void update_cbmp3_caption(); // 69 v2.21: "Convert audio to MP3 / M4A / ..."
	// 69 v2.21: start the queue at a set time, stop starting new items after the end time
	nana::timer sched_timer;
	int sched_started_day {-1}, sched_stopped_day {-1};
	void sched_tick();
	bool sched_blocked();
	void fm_settings_info(nana::window owner);
	void fm_changes(nana::window parent);
	void fm_json();
	void fm_sections();
	void fm_playlist();
	void fm_formats();
	void fm_subs();
	void fm_suspend();
	void fm_colors(themed_form &parent);
	void fm_loading(bool saving = false);
	std::unique_ptr<themed_form> fm_alert(std::string main, std::string sub, bool show = true);
	std::pair<bool, std::string> input_box(nana::window owner, std::string caption, std::string prompt, std::string init_text = "");

	void queue_remove_all(size_t cat = 0);
	void queue_remove_items(const nana::listbox::index_pairs &items);
	void queue_make_listbox();
	void queue_setup_thumb_grid();
	void queue_request_thumb(size_t idx);
	void queue_set_view(bool thumbnails, bool save = true);
	std::wstring queue_pop_menu(int x, int y);

	void make_columns_menu(nana::menu *m = nullptr);
	bool process_queue_item(std::wstring url);
	void make_form();
	void update_compact_mode();
	void toggle_fullscreen();
	void make_form_bottom();
	void make_message_handlers();
	bool apply_theme(bool dark);
	void get_releases(nana::window parent_for_msgbox);
	void get_latest_ffmpeg(nana::window parent_for_msgbox);
	void get_latest_ytdlp(nana::window parent_for_msgbox);
	void get_latest_deno(nana::window parent_for_msgbox);
	void get_versions();
	void get_version_ytdlp();
	void get_version_deno();
	std::wstring js_runtime_arg(); // 69: "--js-runtimes ... " for YouTube (Deno unlocks all qualities), or empty
	void get_version_ffmpeg(bool auto_detach = true);
	bool is_ytlink(std::wstring url);
	bool is_ytchan(std::wstring url);
	bool is_scplaylist(std::wstring url);
	void make_updater_page(themed_form &parent);
	bool is_tag_a_new_version(std::string tag_name) { return semver_t {tag_name} > semver_t {ver_tag}; }
	void show_queue(bool freeze_redraw = true);
	void show_output();
	void add_url(std::wstring url, bool refresh = false, bool saveq = true, const size_t cat = 0);
	void taskbar_overall_progress();
	void on_btn_dl(std::wstring url);
	void queue_remove_item(std::wstring url, bool save = true);
	unsigned start_next_urls(std::wstring current_url);
	bool lbq_has_scrollbar();
	void adjust_lbq_headers();
	void write_settings() { events().unload.emit({}, *this); }
	bool ffmpeg_location_in_conf_file();
	bool queue_save();
	void queue_save_data(size_t max_qitems_to_process = -1);

	std::unordered_map<std::string, std::pair<std::string, std::string>> sblock_infos
	{
		{"all", {"All", "Select this to indicate all categories."}},
		{"sponsor", {"Sponsor", "Segments promoting a product or service not directly related to the creator."}},

		{"intro", {"Intermission/Intro Animation", "Segments typically found at the start of a video that include an animation, "
		          "still frame or clip which are also seen in other videos by the same creator. This can include livestream pauses "
		          "with no content\n(looping animations or chat windows) and Copyright / Fair Use disclaimers."}},

		{"outro", {"Endcards/Credits (Outro)", "Typically near or at the end of the video when the credits pop up and/or endcards are shown."}},

		{"selfpromo", {"Unpaid/Self Promotion", "Segments promoting a product or service that is directly related to the creator themselves.\n"
		              "This usually includes merchandise or promotion of monetized platforms."}},

		{"preview", {"Preview/Recap", "Collection of clips that show what is coming up in in this video or other videos in a series."}},

		{"hook", {"Hook/Greetings", "Narrated trailers for the upcoming video, greetings and goodbyes. Does not include conclusions with information."}},

		{"filler", {"Filler Tangent/Jokes", "Tangential scenes added only for filler or humor, that are not required to understand the main "
		           "content of the video. This can also include: Timelapses / B-Roll, Fake Sponsors and slow-motion clips that do not provide "
		           "any context or are used as replays or B-roll."}},

		{"interaction", {"Interaction Reminder (Subscribe)", "Explicit reminders to like, subscribe or interact with them on any paid or "
			            "free platform(s)\n(e.g. click on a video)."}},

		{"music_offtopic", {"Music: Non-Music Section", "Section devoid of music in videos which feature music as the primary content."}},
		{"poi_highlight", {"Highlight", "A point of interest in the video, possibly the most important part of the video."}},
		{"chapter", {"Chapter", "Chapters designated by SponsorBlock (presumably in a video that doesn't have chapters otherwise)."}}
	};

	public:

	gui_bottoms &botref() { return bottoms; }
	unsigned res_options_size() { return com_res_options.size(); }

	void init_qitems()
	{
		if(!conf.unfinished_queue_items.empty())
		{
			lbq.auto_draw(false);
			size_t cat {0};
			for(auto &el : conf.unfinished_queue_items)
			{
				if(!el.first.empty())
				{
					cat++;
					lbq.append(el.first).inline_factory(1, nana::pat::make_factory<inline_widget>());
				}
				for(auto &url : el.second)
					add_url(nana::to_wstring(url), false, false, cat);
			}
			if(unfinished_qitems_data.empty())
				lbq.auto_draw(true);
			adjust_lbq_headers();

			if(conf.cb_queue_autostart)
			{
				size_t cat {0};
				for(; cat < lbq.size_categ(); cat++)
					if(lbq.size_item(cat)) break;
				if(cat < lbq.size_categ())
					on_btn_dl(lbq.at(cat).at(0).value<lbqval_t>());
			}
		}
		else items_initialized = true;
	}


	std::string argset_without_label(const std::string &text)
	{
		if(!text.empty() && text[0] == '[')
		{
			auto pos {text.find(']')};
			if(pos != -1)
			{
				auto pos2 {text.find_first_not_of(" \t", ++pos)};
				if(pos2 != -1)
					return text.substr(pos2);
			}
		}
		return text;
	}


	std::string label_from_argset(const std::string &text)
	{
		if(text.starts_with('['))
		{
			auto pos {text.find(']')};
			if(pos != -1)
				return text.substr(1, pos - 1);
		}
		return "";
	}


	HRESULT STDMETHODCALLTYPE DragEnter(IDataObject*, DWORD, POINTL, DWORD*) override;
	HRESULT STDMETHODCALLTYPE DragLeave() override;
	HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD*) override { return S_OK; }
	HRESULT STDMETHODCALLTYPE Drop(IDataObject*, DWORD, POINTL, DWORD*) override;
	ULONG STDMETHODCALLTYPE AddRef() override { return S_OK; }
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return S_OK; }
	ULONG STDMETHODCALLTYPE Release() override { return S_OK; }
};
