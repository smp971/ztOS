// SPDX-License-Identifier: GPL-2.0-or-later

#define PHOTO_BATCH 15
#define THUMB_BATCH 3

struct photo {
	char *path;
	time_t modified;
};
static GPtrArray *photos;
static GHashTable *thumbs;
static cairo_surface_t *gallery_image;
static char *gallery_path;
static int gallery_index = -1;
static guint gallery_offset;
static guint gallery_generation;
static bool gallery_scanning, gallery_busy, gallery_loading;
static char *pending_preview;
static GAsyncQueue *gallery_jobs;
static GAsyncQueue *gallery_results;
static int gallery_event = -1;

enum gallery_job { SCAN_PHOTOS, LOAD_THUMBS, LOAD_PHOTO };

struct gallery_work {
	enum gallery_job job;
	guint generation;
	GPtrArray *files;
	char *paths[THUMB_BATCH];
	cairo_surface_t *images[THUMB_BATCH];
};

static void photo_free(void *data) {
	struct photo *p = data;
	g_free(p->path);
	g_free(p);
}

static bool photo_type(const char *file) {
	static const char *const types[] = {".jpg", ".jpeg", ".png", ".webp", ".gif", ".bmp", ".tiff"};
	const char *ext = strrchr(file, '.');
	if (ext) for (size_t i = 0; i < G_N_ELEMENTS(types); i++)
		if (!g_ascii_strcasecmp(ext, types[i])) return true;
	return false;
}

static void photo_scan(GPtrArray *found, const char *path, unsigned depth, unsigned *visits) {
	if (!path || !depth || !*visits) return;
	DIR *dir = opendir(path);
	if (!dir) return;
	struct dirent *entry;
	while (*visits && (entry = readdir(dir))) {
		--*visits;
		if (entry->d_name[0] == '.') continue;
		struct stat st;
		if (fstatat(dirfd(dir), entry->d_name, &st, AT_SYMLINK_NOFOLLOW)) continue;
		g_autofree char *full = g_build_filename(path, entry->d_name, NULL);
		if (S_ISDIR(st.st_mode)) {
			photo_scan(found, full, depth - 1, visits);
		} else if (S_ISREG(st.st_mode) && photo_type(full)) {
			struct photo *p = g_new(struct photo, 1);
			*p = (struct photo){.path = g_steal_pointer(&full), .modified = st.st_mtime};
			g_ptr_array_add(found, p);
		}
	}
	closedir(dir);
}

static int by_capture(gconstpointer a, gconstpointer b) {
	const struct photo *p = *(const struct photo *const *)a, *q = *(const struct photo *const *)b;
	if (p->modified != q->modified) return p->modified > q->modified ? -1 : 1;
	return strcmp(p->path, q->path);
}

static GPtrArray *gallery_scan(void) {
	GPtrArray *found = g_ptr_array_new_with_free_func(photo_free);
	g_autofree char *pictures = g_build_filename(g_get_home_dir(), "Pictures", NULL);
	g_autofree char *dcim = g_build_filename(g_get_home_dir(), "DCIM", NULL);
	const char *special = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
	const char *dirs[] = {special, pictures, dcim, "/media/sdcard/DCIM", "/media/sdcard/Pictures"};
	for (size_t i = 0; i < G_N_ELEMENTS(dirs); i++) {
		if (!dirs[i] || (i == 1 && !g_strcmp0(special, pictures))) continue;
		unsigned visits = 12000;
		photo_scan(found, dirs[i], 7, &visits);
	}
	g_ptr_array_sort(found, by_capture);
	for (guint i = 1; i < found->len;) {
		const struct photo *previous = g_ptr_array_index(found, i - 1);
		const struct photo *current = g_ptr_array_index(found, i);
		if (!strcmp(previous->path, current->path)) g_ptr_array_remove_index(found, i);
		else i++;
	}
	return found;
}

static cairo_surface_t *photo_load(const char *path, int size) {
	int w, h;
	if (!gdk_pixbuf_get_file_info(path, &w, &h) || w <= 0 || h <= 0 || w > 16000 || h > 16000)
		return NULL;
	g_autoptr(GdkPixbuf) raw = gdk_pixbuf_new_from_file_at_scale(path, size, size, true, NULL);
	if (!raw) return NULL;
	g_autoptr(GdkPixbuf) image = gdk_pixbuf_apply_embedded_orientation(raw);
	if (!image) return NULL;
	w = gdk_pixbuf_get_width(image);
	h = gdk_pixbuf_get_height(image);
	cairo_surface_t *out = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
	if (cairo_surface_status(out) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(out);
		return NULL;
	}
	const guchar *pixels = gdk_pixbuf_read_pixels(image);
	int channels = gdk_pixbuf_get_n_channels(image);
	int from_stride = gdk_pixbuf_get_rowstride(image), to_stride = cairo_image_surface_get_stride(out);
	unsigned char *dst = cairo_image_surface_get_data(out);
	for (int y = 0; y < h; y++) {
		const guchar *src = pixels + (size_t)y * from_stride;
		uint32_t *row = (uint32_t *)(dst + (size_t)y * to_stride);
		for (int x = 0; x < w; x++, src += channels) {
			unsigned alpha = channels == 4 ? src[3] : 255;
			row[x] = ((src[0] * alpha / 255) << 16) | ((src[1] * alpha / 255) << 8) | (src[2] * alpha / 255);
		}
	}
	cairo_surface_mark_dirty(out);
	return out;
}

static int gallery_find(const char *path) {
	if (path) for (guint i = 0; i < photos->len; i++) {
		const struct photo *p = g_ptr_array_index(photos, i);
		if (!strcmp(p->path, path)) return (int)i;
	}
	return -1;
}

static void gallery_work_free(struct gallery_work *work) {
	g_clear_pointer(&work->files, g_ptr_array_unref);
	for (guint i = 0; i < THUMB_BATCH; i++) {
		g_free(work->paths[i]);
		cairo_surface_destroy(work->images[i]);
	}
	g_free(work);
}

static gpointer gallery_read(gpointer queue) {
	/* This worker lives with the process. Closing Gallery never waits on I/O. */
	for (;;) {
		struct gallery_work *work = g_async_queue_pop(queue);
		if (work->job == SCAN_PHOTOS) {
			work->files = gallery_scan();
		} else {
			int size = work->job == LOAD_PHOTO ? 1600 : 220;
			for (guint i = 0; i < THUMB_BATCH && work->paths[i]; i++) {
				struct stat st;
				if (stat(work->paths[i], &st) == 0 && S_ISREG(st.st_mode))
					work->images[i] = photo_load(work->paths[i], size);
			}
		}
		g_async_queue_push(gallery_results, work);
		while (eventfd_write(gallery_event, 1) < 0 && errno == EINTR) {}
	}
	return NULL;
}

static void gallery_dispatch(void) {
	if (!gallery_jobs || gallery_busy) return;
	struct gallery_work *work = g_new0(struct gallery_work, 1);
	work->generation = gallery_generation;
	if (pending_preview) {
		work->job = LOAD_PHOTO;
		work->paths[0] = g_steal_pointer(&pending_preview);
	} else if (gallery_scanning) {
		work->job = SCAN_PHOTOS;
	} else if (zmc.active && zmc.page == MAIN) {
		work->job = LOAD_THUMBS;
		guint queued = 0;
		for (guint i = gallery_offset; i < photos->len && i < gallery_offset + PHOTO_BATCH && queued < THUMB_BATCH; i++) {
			const struct photo *p = g_ptr_array_index(photos, i);
			if (!g_hash_table_contains(thumbs, p->path)) work->paths[queued++] = g_strdup(p->path);
		}
	} else {
		gallery_work_free(work);
		return;
	}
	if (work->job == LOAD_THUMBS && !work->paths[0]) {
		gallery_work_free(work);
		return;
	}
	gallery_busy = true;
	g_async_queue_push(gallery_jobs, work);
}

static void gallery_result_ready(int fd, void *unused) {
	eventfd_t count;
	if (eventfd_read(fd, &count) < 0) return;
	struct gallery_work *work = g_async_queue_try_pop(gallery_results);
	if (!work) return;
	gallery_busy = false;
	zmc_list_lock(true);
	if (work->job == SCAN_PHOTOS) {
		g_ptr_array_unref(photos);
		photos = g_steal_pointer(&work->files);
		gallery_scanning = false;
		gallery_index = gallery_find(gallery_path);
		gallery_offset = 0;
		gallery_generation++;
		g_hash_table_remove_all(thumbs);
		zmc.scroll = 0;
	} else if (work->job == LOAD_THUMBS && work->generation == gallery_generation) {
		for (guint i = 0; i < THUMB_BATCH && work->paths[i]; i++) {
			g_hash_table_insert(thumbs, g_steal_pointer(&work->paths[i]), g_steal_pointer(&work->images[i]));
		}
	} else if (work->job == LOAD_PHOTO && !pending_preview && !g_strcmp0(gallery_path, work->paths[0])) {
		gallery_image = g_steal_pointer(&work->images[0]);
		gallery_loading = false;
		if (!gallery_image) set_notice("This image could not be decoded.");
	}
	zmc_list_lock(false);
	gallery_work_free(work);
	zmc_redraw();
	gallery_dispatch();
}

static void gallery_start(void) {
	photos = g_ptr_array_new_with_free_func(photo_free);
	thumbs = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)cairo_surface_destroy);
	gallery_event = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
	if (gallery_event >= 0) {
		gallery_jobs = g_async_queue_new();
		gallery_results = g_async_queue_new();
		GThread *worker = g_thread_try_new("gallery-reader", gallery_read, gallery_jobs, NULL);
		if (worker) {
			g_thread_unref(worker);
			gallery_scanning = true;
			zmc_watch_fd(gallery_event, gallery_result_ready, NULL);
			return;
		}
		g_clear_pointer(&gallery_jobs, g_async_queue_unref);
		g_clear_pointer(&gallery_results, g_async_queue_unref);
		close(gallery_event);
	}
	set_notice("Could not start the photo reader.");
}

static void gallery_prepare_render(void) {
	photos = gallery_scan();
	thumbs = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)cairo_surface_destroy);
	for (guint i = 0; i < MIN(PHOTO_BATCH, photos->len); i++) {
		const struct photo *p = g_ptr_array_index(photos, i);
		g_hash_table_insert(thumbs, g_strdup(p->path), photo_load(p->path, 220));
	}
}

static void photo_paint(cairo_t *cr, cairo_surface_t *img, double x, double y, double w, double h, bool crop) {
	double iw = cairo_image_surface_get_width(img), ih = cairo_image_surface_get_height(img);
	double zoom = crop ? fmax(w / iw, h / ih) : fmin(w / iw, h / ih);
	cairo_save(cr);
	cairo_rectangle(cr, x, y, w, h);
	cairo_clip(cr);
	cairo_translate(cr, x + (w - iw * zoom) / 2, y + (h - ih * zoom) / 2);
	cairo_scale(cr, zoom, zoom);
	cairo_set_source_surface(cr, img, 0, 0);
	cairo_paint(cr);
	cairo_restore(cr);
}

static void gallery_leave_photo(void) {
	g_clear_pointer(&gallery_image, cairo_surface_destroy);
	g_clear_pointer(&gallery_path, g_free);
	g_clear_pointer(&pending_preview, g_free);
	gallery_loading = false;
	gallery_index = -1;
	set_notice("");
}

static bool gallery_open_path(const char *path) {
	if (!gallery_jobs) return false;
	if (!photo_type(path)) {
		set_notice("This photo is unavailable.");
		return false;
	}
	gallery_leave_photo();
	gallery_path = g_strdup(path);
	gallery_index = gallery_find(path);
	pending_preview = g_strdup(path);
	gallery_loading = true;
	gallery_dispatch();
	return true;
}

static double gallery_render(cairo_t *cr, int page) {
	double y = zmc_header(cr, "gallery");
	y = notice_at(cr, y);
	if (page == DETAILS && gallery_path) {
		g_autofree char *name = g_filename_display_basename(gallery_path);
		y = zmc_field(cr, y, "photo", name);
		double h = fmax(80, zmc.height - y - 64);
		if (gallery_image) photo_paint(cr, gallery_image, 0, y, zmc.width, h, false);
		else if (gallery_loading) zmc_field(cr, y, "loading", "Opening photo…");
		y += h + 8;
		if (gallery_index >= 0) {
			if (gallery_index > 0) zmc_button(cr, ZMC_MARGIN, y, 108, "previous", PREVIOUS, 0);
			if (gallery_index + 1 < (int)photos->len)
				zmc_button(cr, zmc.width - ZMC_MARGIN - 108, y, 108, "next", NEXT, 0);
		}
		return y + 46;
	}
	y = button(cr, y, gallery_scanning ? "scanning…" : "refresh", REFRESH, 0);
	if (gallery_scanning && !photos->len) return zmc_field(cr, y, "photos", "Looking in device and SD card folders.");
	if (!photos->len) return zmc_field(cr, y, "photos", "Add photos to Pictures or DCIM.");
	double side = (zmc.width - 2*ZMC_MARGIN - 8) / 3;
	guint shown = MIN(PHOTO_BATCH, photos->len - gallery_offset);
	for (guint i = 0; i < shown; i++) {
		guint at = gallery_offset + i;
		const struct photo *p = g_ptr_array_index(photos, at);
		cairo_surface_t *img = g_hash_table_lookup(thumbs, p->path);
		double x = ZMC_MARGIN + (i % 3) * (side + 4), top = y + (i / 3) * (side + 4);
		if (img) photo_paint(cr, img, x, top, side, side, true);
		else {
			zmc_set_rgb(cr, 0x474747);
			cairo_rectangle(cr, x, top, side, side);
			cairo_fill(cr);
		}
		zmc_add_hit(x, top, side, side, PICK, (int)at);
	}
	y += ((shown + 2) / 3) * (side + 4) + 10;
	if (gallery_offset) zmc_button(cr, ZMC_MARGIN, y, 108, "newer", PREVIOUS, 0);
	if (gallery_offset + PHOTO_BATCH < photos->len)
		zmc_button(cr, zmc.width - ZMC_MARGIN - 108, y, 108, "older", NEXT, 0);
	return y + 50;
}

static void gallery_action(int action, int arg) {
	if (action == REFRESH) {
		if (gallery_jobs && !gallery_scanning) {
			gallery_scanning = true;
			set_notice("");
			gallery_dispatch();
		}
		return;
	}
	if (zmc.page == DETAILS) {
		if (action != PREVIOUS && action != NEXT) return;
		int target = gallery_index + (action == PREVIOUS ? -1 : 1);
		if (gallery_index >= 0 && target >= 0 && target < (int)photos->len) {
			const struct photo *p = g_ptr_array_index(photos, target);
			gallery_open_path(p->path);
		}
	} else if (action == PICK && arg >= 0 && (guint)arg < photos->len) {
		const struct photo *p = g_ptr_array_index(photos, arg);
		if (gallery_open_path(p->path)) zmc_go(DETAILS, 1);
	} else if (action == PREVIOUS || action == NEXT) {
		if (action == PREVIOUS && gallery_offset) gallery_offset -= PHOTO_BATCH;
		if (action == NEXT && gallery_offset + PHOTO_BATCH < photos->len) gallery_offset += PHOTO_BATCH;
		gallery_generation++;
		g_hash_table_remove_all(thumbs);
		zmc.scroll = 0;
		gallery_dispatch();
	}
}
