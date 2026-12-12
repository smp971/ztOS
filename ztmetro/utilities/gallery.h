// SPDX-License-Identifier: GPL-2.0-or-later

#define PHOTO_BATCH 15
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

static void photo_scan(const char *path, unsigned depth, unsigned *visits) {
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
			photo_scan(full, depth - 1, visits);
		} else if (S_ISREG(st.st_mode) && photo_type(full)) {
			struct photo *p = g_new(struct photo, 1);
			*p = (struct photo){.path = g_steal_pointer(&full), .modified = st.st_mtime};
			g_ptr_array_add(photos, p);
		}
	}
	closedir(dir);
}

static int by_capture(gconstpointer a, gconstpointer b) {
	const struct photo *p = *(const struct photo *const *)a, *q = *(const struct photo *const *)b;
	if (p->modified != q->modified) return p->modified > q->modified ? -1 : 1;
	return strcmp(p->path, q->path);
}

static void gallery_reload(void) {
	if (!photos) photos = g_ptr_array_new_with_free_func(photo_free);
	if (!thumbs) thumbs = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)cairo_surface_destroy);
	g_hash_table_remove_all(thumbs);
	g_ptr_array_set_size(photos, 0);
	gallery_offset = 0;
	g_autofree char *pictures = g_build_filename(g_get_home_dir(), "Pictures", NULL);
	g_autofree char *dcim = g_build_filename(g_get_home_dir(), "DCIM", NULL);
	const char *special = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
	const char *dirs[] = {special, pictures, dcim, "/media/sdcard/DCIM", "/media/sdcard/Pictures"};
	for (size_t i = 0; i < G_N_ELEMENTS(dirs); i++) {
		if (!dirs[i] || (i == 1 && !g_strcmp0(special, pictures))) continue;
		unsigned visits = 12000;
		photo_scan(dirs[i], 7, &visits);
	}
	g_ptr_array_sort(photos, by_capture);
	for (guint i = 1; i < photos->len;) {
		const struct photo *previous = g_ptr_array_index(photos, i - 1);
		const struct photo *current = g_ptr_array_index(photos, i);
		if (!strcmp(previous->path, current->path)) g_ptr_array_remove_index(photos, i);
		else i++;
	}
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

static bool gallery_open_path(const char *path) {
	struct stat st;
	if (!photo_type(path) || stat(path, &st) || !S_ISREG(st.st_mode)) {
		set_notice("This photo is unavailable.");
		return false;
	}
	cairo_surface_t *full = photo_load(path, 1600);
	if (!full) {
		set_notice("This image could not be decoded.");
		return false;
	}
	cairo_surface_destroy(gallery_image);
	gallery_image = full;
	g_free(gallery_path);
	gallery_path = g_strdup(path);
	gallery_index = -1;
	for (guint i = 0; i < photos->len; i++) {
		const struct photo *p = g_ptr_array_index(photos, i);
		if (!strcmp(p->path, path)) { gallery_index = (int)i; break; }
	}
	set_notice("");
	return true;
}

static double gallery_render(cairo_t *cr, int page) {
	double y = zmc_header(cr, "gallery");
	y = notice_at(cr, y);
	if (page == DETAILS && gallery_image) {
		g_autofree char *name = g_filename_display_basename(gallery_path);
		y = zmc_field(cr, y, "photo", name);
		double h = fmax(80, zmc.height - y - 64);
		photo_paint(cr, gallery_image, 0, y, zmc.width, h, false);
		y += h + 8;
		if (gallery_index >= 0) {
			if (gallery_index > 0) zmc_button(cr, ZMC_MARGIN, y, 108, "previous", PREVIOUS, 0);
			if (gallery_index + 1 < (int)photos->len)
				zmc_button(cr, zmc.width - ZMC_MARGIN - 108, y, 108, "next", NEXT, 0);
		}
		return y + 46;
	}
	y = button(cr, y, "refresh", REFRESH, 0);
	if (!photos->len) return zmc_field(cr, y, "photos", "Add photos to Pictures or DCIM.");
	double side = (zmc.width - 2*ZMC_MARGIN - 8) / 3;
	guint shown = MIN(PHOTO_BATCH, photos->len - gallery_offset);
	for (guint i = 0; i < shown; i++) {
		guint at = gallery_offset + i;
		const struct photo *p = g_ptr_array_index(photos, at);
		cairo_surface_t *img = g_hash_table_lookup(thumbs, p->path);
		if (!g_hash_table_contains(thumbs, p->path)) {
			img = photo_load(p->path, 220);
			if (img) g_hash_table_insert(thumbs, g_strdup(p->path), img);
		}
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
		gallery_reload();
		set_notice("");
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
		g_hash_table_remove_all(thumbs);
		zmc.scroll = 0;
	}
}
