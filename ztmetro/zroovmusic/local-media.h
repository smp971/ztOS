// SPDX-License-Identifier: GPL-2.0-or-later

enum local_kind { LOCAL_OTHER, LOCAL_AUDIO, LOCAL_VIDEO };

/* Bounds an SD scan and keeps its result small enough to paint and sort. */
#define LOCAL_VISITS 24000
#define LOCAL_TRACKS 1600

static enum local_kind local_kind(const char *name) {
	static const char *const audio[] = {
		"mp3", "flac", "m4a", "aac", "wav", "opus", "ogg", "oga", "wma", "aiff", "alac"
	};
	static const char *const video[] = {
		"mp4", "m4v", "mov", "mkv", "webm", "avi", "3gp", "mpeg", "mpg"
	};
	const char *ext = strrchr(name, '.');
	if (!ext) return LOCAL_OTHER;
	ext++;
	for (size_t i = 0; i < G_N_ELEMENTS(audio); i++)
		if (!strcasecmp(ext, audio[i])) return LOCAL_AUDIO;
	for (size_t i = 0; i < G_N_ELEMENTS(video); i++)
		if (!strcasecmp(ext, video[i])) return LOCAL_VIDEO;
	return LOCAL_OTHER;
}

static void add_local_track(struct tracks *list, const char *path, enum local_kind kind) {
	const char *name = strrchr(path, '/') + 1;
	const char *ext = strrchr(name, '.');
	g_autofree char *stem = g_strndup(name, (size_t)(ext - name));
	g_autofree char *title = g_filename_display_name(stem);
	g_autofree char *dir = g_path_get_dirname(path);
	g_autofree char *album = g_filename_display_basename(dir);
	g_autofree char *cover = NULL;
	if (kind == LOCAL_AUDIO) {
		static const char *const covers[] = { "cover.jpg", "cover.png", "folder.jpg" };
		for (size_t i = 0; i < G_N_ELEMENTS(covers); i++) {
			cover = g_build_filename(dir, covers[i], NULL);
			struct stat st;
			if (stat(cover, &st) == 0 && S_ISREG(st.st_mode) && st.st_size < 8 * 1024 * 1024)
				break;
			g_clear_pointer(&cover, g_free);
		}
	}
	/* The path is sent verbatim to the engine. JSON requires valid UTF-8. */
	if (!g_utf8_validate(path, -1, NULL)) return;
	struct track track = { .uri = (char *)path, .title = title, .album = album, .art = cover };
	tracks_add(list, &track);
}

static struct {
	pthread_t thread;
	int pipe[2];
	bool running;
	struct tracks audio, video;
} media_scan;

static void scan_dir(const char *path, unsigned depth, unsigned *visits) {
	if (!path || depth == 0 || !*visits) return;
	DIR *dir = opendir(path);
	if (!dir) return;
	struct dirent *entry;
	while (*visits && (entry = readdir(dir))) {
		--*visits;
		if (entry->d_name[0] == '.') continue;
		g_autofree char *file = g_build_filename(path, entry->d_name, NULL);
		struct stat st;
		if (fstatat(dirfd(dir), entry->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			scan_dir(file, depth - 1, visits);
		} else if (S_ISREG(st.st_mode)) {
			enum local_kind kind = local_kind(entry->d_name);
			struct tracks *list = kind == LOCAL_VIDEO ? &media_scan.video : &media_scan.audio;
			if (kind != LOCAL_OTHER && list->n < LOCAL_TRACKS && tracks_find(list, file) < 0)
				add_local_track(list, file, kind);
		}
	}
	closedir(dir);
}

static void *scan_media(void *unused) {
	g_autofree char *music = g_build_filename(g_get_home_dir(), "Music", NULL);
	g_autofree char *videos = g_build_filename(g_get_home_dir(), "Videos", NULL);
	g_autofree char *clips = g_build_filename(g_get_home_dir(), "Pictures", "ztCamera", NULL);
	const char *roots[] = { g_get_user_special_dir(G_USER_DIRECTORY_MUSIC),
		g_get_user_special_dir(G_USER_DIRECTORY_VIDEOS), music, videos, clips, "/media/sdcard" };
	for (size_t i = 0; i < G_N_ELEMENTS(roots); i++) {
		if (!roots[i]) continue;
		bool duplicate = false;
		for (size_t earlier = 0; earlier < i; earlier++)
			if (!g_strcmp0(roots[earlier], roots[i])) duplicate = true;
		if (duplicate) continue;
		unsigned visits = LOCAL_VISITS;
		scan_dir(roots[i], 9, &visits);
	}
	while (write(media_scan.pipe[1], "x", 1) < 0 && errno == EINTR) {}
	return NULL;
}

static void scan_ready(int fd, void *unused) {
	char byte;
	if (read(fd, &byte, 1) != 1) return;
	pthread_join(media_scan.thread, NULL);
	zmc_watch_fd(fd, NULL, NULL);
	close(media_scan.pipe[0]);
	close(media_scan.pipe[1]);
	media_scan.running = false;
	zmc_list_lock(true);
	tracks_clear(&local_audio);
	tracks_clear(&local_video);
	local_audio = media_scan.audio;
	local_video = media_scan.video;
	media_scan.audio = media_scan.video = (struct tracks){0};
	qsort(local_video.v, (size_t)local_video.n, sizeof(*local_video.v), by_title);
	local_video_rev++;
	zmc_list_lock(false);
	lib_rebuild();
	zmc_redraw();
}

static void scan_start(void) {
	if (shot || media_scan.running || pipe2(media_scan.pipe, O_CLOEXEC | O_NONBLOCK) != 0)
		return;
	if (pthread_create(&media_scan.thread, NULL, scan_media, NULL) != 0) {
		close(media_scan.pipe[0]);
		close(media_scan.pipe[1]);
		return;
	}
	media_scan.running = true;
	zmc_watch_fd(media_scan.pipe[0], scan_ready, NULL);
}

static bool play_video(const char *path) {
	struct stat st;
	if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return false;
	char *argv[] = { "mpv", "--player-operation-mode=pseudo-gui", "--osc=yes",
		"--", (char *)path, NULL };
	return g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}
