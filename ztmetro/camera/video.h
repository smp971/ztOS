// SPDX-License-Identifier: GPL-2.0-or-later

/* Encoding and pipe backpressure stay off the UI thread. One queued frame
 * bounds memory and lets preview keep moving if the encoder falls behind. */
static struct {
	pthread_mutex_t lock;
	pthread_cond_t ready;
	pthread_t thread;
	bool running, closing, done, saved, sound;
	int fd, width, height;
	pid_t child;
	cairo_surface_t *queued;
	char path[384], partial[384];
} video = { .lock = PTHREAD_MUTEX_INITIALIZER, .ready = PTHREAD_COND_INITIALIZER };

extern char **environ;

static bool encoder_finished(pid_t child) {
	uint32_t start = zmc_now_ms();
	for (;;) {
		int status;
		pid_t result = waitpid(child, &status, WNOHANG);
		if (result == child) return WIFEXITED(status) && WEXITSTATUS(status) == 0;
		if (result < 0 && errno != EINTR) return false;
		if (zmc_now_ms() - start > 10000) {
			kill(child, SIGKILL);
			while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
			return false;
		}
		struct timespec delay = { .tv_nsec = 50000000 };
		nanosleep(&delay, NULL);
	}
}

static void *video_write(void *unused) {
	bool ok = true;
	unsigned frames = 0;
	while (ok) {
		pthread_mutex_lock(&video.lock);
		while (!video.queued && !video.closing)
			pthread_cond_wait(&video.ready, &video.lock);
		cairo_surface_t *image = video.queued;
		video.queued = NULL;
		pthread_mutex_unlock(&video.lock);
		if (!image) break;

		const uint8_t *data = cairo_image_surface_get_data(image);
		size_t left = (size_t)video.width * video.height * 4;
		while (left) {
			ssize_t n = send(video.fd, data, left, MSG_NOSIGNAL);
			if (n < 0 && errno == EINTR) continue;
			if (n <= 0) {
				ok = false;
				break;
			}
			data += n;
			left -= n;
		}
		cairo_surface_destroy(image);
		if (ok) frames++;
	}
	close(video.fd);
	bool encoded = encoder_finished(video.child);
	bool saved = ok && frames && encoded && link(video.partial, video.path) == 0;
	unlink(video.partial);
	pthread_mutex_lock(&video.lock);
	video.saved = saved;
	video.done = true;
	pthread_mutex_unlock(&video.lock);
	return NULL;
}

static void record_start(void) {
	if (video.running) {
		note("finishing previous video");
		return;
	}
	if (!src.frame || (src.kind == SRC_RAW && !raw.seq)) {
		note("wait for the camera preview");
		return;
	}
	double scale = fmin(1.0, 720.0 / fmax(src.w, src.h));
	video.width = (int)(src.w * scale) & ~1;
	video.height = (int)(src.h * scale) & ~1;
	if (video.width < 2 || video.height < 2) return;

	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	char stamp[24];
	strftime(stamp, sizeof(stamp), "%y%m%d_%H%M%S", &tm);
	snprintf(video.partial, sizeof(video.partial), "%s/.video-XXXXXX", roll_dir);
	int file = mkstemp(video.partial);
	if (file < 0) {
		note("cannot create video: %s", strerror(errno));
		return;
	}
	close(file);
	const char *suffix = video.partial + strlen(video.partial) - 6;
	snprintf(video.path, sizeof(video.path), "%s/VID_%s_%s.mp4", roll_dir, stamp, suffix);
	int fds[2];
	if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) != 0) {
		unlink(video.partial);
		note("cannot open video encoder input");
		return;
	}
	struct timeval limit = { .tv_sec = 4 };
	setsockopt(fds[0], SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
	char size[24];
	snprintf(size, sizeof(size), "%dx%d", video.width, video.height);
	video.sound = ui.microphone;
	const char *source = getenv("ZT_CAMERA_AUDIO_SOURCE");
	char *input[] = { "ffmpeg", "-nostdin", "-v", "error", "-f", "rawvideo",
		"-pixel_format", "bgra", "-video_size", size, "-framerate", "30",
		"-use_wallclock_as_timestamps", "1", "-i", "pipe:0" };
	char *audio[] = { "-f", "pulse", "-name", "ztCamera",
		"-i", (char *)(source && source[0] ? source : "default"),
		"-map", "0:v:0", "-map", "1:a:0", "-c:a", "aac", "-b:a", "96k", "-shortest" };
	char *output[] = { "-fps_mode", "vfr", "-c:v", "libx264", "-threads", "2",
		"-preset", "ultrafast", "-pix_fmt", "yuv420p", "-maxrate", "3M",
		"-bufsize", "6M", "-movflags", "+faststart", "-f", "mp4",
		"-y", video.partial, NULL };
	char *argv[G_N_ELEMENTS(input) + G_N_ELEMENTS(audio) + G_N_ELEMENTS(output)];
	memcpy(argv, input, sizeof(input));
	size_t count = G_N_ELEMENTS(input);
	if (video.sound) {
		memcpy(&argv[count], audio, sizeof(audio));
		count += G_N_ELEMENTS(audio);
	}
	memcpy(&argv[count], output, sizeof(output));
	posix_spawn_file_actions_t actions;
	int err = posix_spawn_file_actions_init(&actions);
	if (!err) {
		err = posix_spawn_file_actions_adddup2(&actions, fds[1], STDIN_FILENO);
		if (!err) err = posix_spawnp(&video.child, argv[0], &actions, NULL, argv, environ);
		posix_spawn_file_actions_destroy(&actions);
	}
	close(fds[1]);
	if (err) {
		close(fds[0]);
		unlink(video.partial);
		note("cannot start FFmpeg: %s", strerror(err));
		return;
	}
	video.fd = fds[0];
	video.closing = video.done = video.saved = false;
	if (pthread_create(&video.thread, NULL, video_write, NULL) != 0) {
		close(video.fd);
		encoder_finished(video.child);
		unlink(video.partial);
		note("cannot start video writer");
		return;
	}
	video.running = ui.recording = true;
	if (src.kind == SRC_RAW) {
		/* Develop at the encoder's size before readback; the sensor's axes
		 * are rotated relative to the output frame. */
		raw.video_w = video.height;
		raw.video_h = video.width;
	}
	ui.rec_start = ui.rec_last_write = zmc_now_ms();
	zmc_haptic("heavy");
	chrome_redraw_mark();
}

static void record_stop(void) {
	if (!ui.recording) return;
	ui.recording = false;
	raw.video_w = raw.video_h = 0;
	pthread_mutex_lock(&video.lock);
	video.closing = true;
	pthread_cond_signal(&video.ready);
	pthread_mutex_unlock(&video.lock);
	note("saving video");
	chrome_redraw_mark();
}

static void record_finish(bool wait) {
	if (!video.running) return;
	pthread_mutex_lock(&video.lock);
	bool done = video.done;
	pthread_mutex_unlock(&video.lock);
	if (!done && !wait) return;
	pthread_join(video.thread, NULL);
	if (video.queued) cairo_surface_destroy(video.queued);
	video.queued = NULL;
	video.running = ui.recording = false;
	raw.video_w = raw.video_h = 0;
	if (!wait) {
		if (video.saved) note("saved %s", strrchr(video.path, '/') + 1);
		else note(video.sound ? "could not save video with microphone" : "video could not be saved");
		chrome_redraw_mark();
	}
}

static void record_frame(uint32_t now) {
	if (now - ui.rec_last_write < 1000 / REC_FPS) return;
	ui.rec_last_write = now;
	pthread_mutex_lock(&video.lock);
	bool ready = !video.queued && !video.done;
	pthread_mutex_unlock(&video.lock);
	if (!ready) return;

	cairo_surface_t *source = src.frame;
	if (src.kind == SRC_RAW) {
		/* Read only the regular preview. Switching to full still capture would
		 * stop the hardware stream between every two video frames. */
		if (!raw_gl()) return;
		raw_develop_preview();
		source = raw_read_surface(raw.cam == RAW_FRONT);
		if (!source) return;
	}
	cairo_surface_t *image = source;
	if (src.kind != SRC_RAW) {
		image = cairo_image_surface_create(CAIRO_FORMAT_RGB24, video.width, video.height);
		cairo_t *cr = cairo_create(image);
		cairo_scale(cr, (double)video.width / cairo_image_surface_get_width(source),
			(double)video.height / cairo_image_surface_get_height(source));
		cairo_set_source_surface(cr, source, 0, 0);
		cairo_paint(cr);
		cairo_destroy(cr);
	}
	if (cairo_surface_status(image) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(image);
		record_stop();
		return;
	}
	cairo_surface_flush(image);
	pthread_mutex_lock(&video.lock);
	video.queued = image;
	pthread_cond_signal(&video.ready);
	pthread_mutex_unlock(&video.lock);
}
