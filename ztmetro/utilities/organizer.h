// SPDX-License-Identifier: GPL-2.0-or-later

static GString *organizer_text, *note_title;
static GDateTime *month;
static int selected_day;
static char day_key[16], note_id[32];
static char **note_ids;
static gsize note_count;
static gsize note_offset;
static bool remove_note;

static void calendar_today(void) {
	g_autoptr(GDateTime) now = g_date_time_new_now_local();
	if (month) g_date_time_unref(month);
	month = g_date_time_new_local(g_date_time_get_year(now), g_date_time_get_month(now), 1, 12, 0, 0);
	selected_day = g_date_time_get_day_of_month(now);
}

static void month_step(int delta) {
	GDateTime *next = g_date_time_add_months(month, delta);
	if (!next) return;
	g_date_time_unref(month);
	month = next;
	selected_day = 1;
}

static void date_key(char *out, size_t size, int day) {
	snprintf(out, size, "%04d-%02d-%02d", g_date_time_get_year(month),
		g_date_time_get_month(month), day);
}

static bool calendar_save(void) {
	g_autofree char *old = g_key_file_get_string(store, "events", day_key, NULL);
	if (!g_strcmp0(old ? old : "", organizer_text->str)) return true;
	if (organizer_text->len) g_key_file_set_string(store, "events", day_key, organizer_text->str);
	else g_key_file_remove_key(store, "events", day_key, NULL);
	if (data_file && write_store()) {
		set_notice("");
		return true;
	}
	if (old) g_key_file_set_string(store, "events", day_key, old);
	else g_key_file_remove_key(store, "events", day_key, NULL);
	set_notice("Could not save this event.");
	return false;
}

static double organizer_editor(cairo_t *cr, double y, const char *label) {
	y = zmc_textbox(cr, y, label, organizer_text->str, focus == BODY, BODY, 0);
	if (organizer_text->len) {
		zmc_fg(cr);
		y += zmc_text(cr, organizer_text->str, FONT_REGULAR, 18, ZMC_MARGIN, y + 6,
			zmc.width - 2 * ZMC_MARGIN) + 22;
	}
	return y;
}

static double calendar_render(cairo_t *cr, int page) {
	double y = zmc_header(cr, "calendar");
	y = notice_at(cr, y);
	if (page == DETAILS) {
		y = zmc_field(cr, y, "date", day_key);
		y = organizer_editor(cr, y, "event");
		return button(cr, y, "save", SAVE, 0);
	}
	g_autofree char *label = g_date_time_format(month, "%B %Y");
	double edge = ZMC_MARGIN, width = zmc.width - 2 * edge;
	zmc_button(cr, edge, y, 48, "‹", PREVIOUS, 0);
	zmc_button(cr, edge + width - 48, y, 48, "›", NEXT, 0);
	zmc_fg(cr);
	zmc_text_centred(cr, label, FONT_SEMILIGHT, 24, zmc.width / 2.0, y + 4);
	y += 63;
	const char *const days[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
	double col = width / 7;
	for (int i = 0; i < 7; i++)
		zmc_text_centred(cr, days[i], FONT_REGULAR, 12, edge + (i + .5) * col, y);
	y += 25;
	g_autoptr(GDateTime) now = g_date_time_new_now_local();
	int days_count = g_date_get_days_in_month(g_date_time_get_month(month), g_date_time_get_year(month));
	int first = g_date_time_get_day_of_week(month) - 1;
	for (int day = 1; day <= days_count; day++) {
		int cell = first + day - 1;
		double x = edge + (cell % 7) * col, row = y + (cell / 7) * 43;
		char number[4], key[16];
		snprintf(number, sizeof(number), "%d", day);
		date_key(key, sizeof(key), day);
		if (g_date_time_get_year(now) == g_date_time_get_year(month) &&
				g_date_time_get_month(now) == g_date_time_get_month(month) &&
				g_date_time_get_day_of_month(now) == day) zmc_accent(cr);
		else zmc_fg(cr);
		zmc_text_centred(cr, number, FONT_SEMILIGHT, 20, x + col / 2, row + 3);
		if (g_key_file_has_key(store, "events", key, NULL)) {
			zmc_accent(cr);
			cairo_arc(cr, x + col / 2, row + 32, 2.5, 0, 2 * M_PI);
			cairo_fill(cr);
		}
		zmc_add_hit(x, row, col, 43, PICK, day);
	}
	y += ((first + days_count + 6) / 7) * 43 + 10;
	return button(cr, y, "today", TODAY, 0);
}

static void calendar_action(int action, int arg) {
	switch (action) {
	case PREVIOUS: month_step(-1); break;
	case NEXT: month_step(1); break;
	case TODAY: calendar_today(); break;
	case PICK: {
		selected_day = arg;
		date_key(day_key, sizeof(day_key), selected_day);
		g_autofree char *event = g_key_file_get_string(store, "events", day_key, NULL);
		g_string_assign(organizer_text, event ? event : "");
		set_notice("");
		zmc_go(DETAILS, 1);
		break;
	}
	case BODY: set_focus(BODY); break;
	case SAVE:
		if (calendar_save()) { set_focus(0); zmc_go(MAIN, -1); }
		break;
	default: break;
	}
}

static int by_recent(const void *a, const void *b) {
	const char *const *left = a, *const *right = b;
	return strcmp(*right, *left);
}

static void notes_reload(void) {
	g_strfreev(note_ids);
	note_ids = g_key_file_get_groups(store, &note_count);
	qsort(note_ids, note_count, sizeof(*note_ids), by_recent);
	if (note_offset && note_offset >= note_count) note_offset -= 32;
}

static bool notes_save(bool explicit_save) {
	if (!note_id[0]) return true;
	g_autofree char *old_title = g_key_file_get_string(store, note_id, "title", NULL);
	g_autofree char *old_body = g_key_file_get_string(store, note_id, "body", NULL);
	if (!old_title && !note_title->len && !organizer_text->len && !explicit_save) return true;
	if (!g_strcmp0(old_title, note_title->str) && !g_strcmp0(old_body, organizer_text->str)) return true;
	g_key_file_set_string(store, note_id, "title", note_title->str);
	g_key_file_set_string(store, note_id, "body", organizer_text->str);
	if (data_file && write_store()) {
		notes_reload();
		set_notice("");
		return true;
	}
	if (old_title) g_key_file_set_string(store, note_id, "title", old_title);
	else g_key_file_remove_key(store, note_id, "title", NULL);
	if (old_body) g_key_file_set_string(store, note_id, "body", old_body);
	else g_key_file_remove_key(store, note_id, "body", NULL);
	set_notice("Could not save this note.");
	return false;
}

static void notes_open(const char *id) {
	if (id) g_strlcpy(note_id, id, sizeof(note_id));
	else snprintf(note_id, sizeof(note_id), "%019" G_GINT64_FORMAT, g_get_real_time());
	g_autofree char *title = g_key_file_get_string(store, note_id, "title", NULL);
	g_autofree char *body = g_key_file_get_string(store, note_id, "body", NULL);
	g_string_assign(note_title, title ? title : "");
	g_string_assign(organizer_text, body ? body : "");
	remove_note = false;
	set_notice("");
	zmc_go(DETAILS, 1);
}

static double notes_render(cairo_t *cr, int page) {
	double y = zmc_header(cr, "notes");
	y = notice_at(cr, y);
	if (page == DETAILS) {
		if (remove_note) {
			y = button(cr, y, "delete this note", REMOVE, 0);
			return button(cr, y, "cancel", CANCEL, 0);
		}
		y = zmc_textbox(cr, y, "title", note_title->str, focus == TITLE, TITLE, 0);
		y = organizer_editor(cr, y, "note");
		y = button(cr, y, "save", SAVE, 0);
		if (g_key_file_has_group(store, note_id)) y = button(cr, y, "delete", REMOVE, 0);
		return y;
	}
	y = button(cr, y, "new note", ADD, 0);
	for (gsize i = note_offset; i < note_count && i < note_offset + 32; i++) {
		g_autofree char *title = g_key_file_get_string(store, note_ids[i], "title", NULL);
		g_autofree char *body = g_key_file_get_string(store, note_ids[i], "body", NULL);
		if (body) g_strdelimit(body, "\r\n\t", ' ');
		y = zmc_entry(cr, y, title && title[0] ? title : "Untitled", body ? body : "", PICK, (int)i);
	}
	if (note_offset) y = button(cr, y, "newer notes", PREVIOUS, 0);
	if (note_offset + 32 < note_count) y = button(cr, y, "older notes", NEXT, 0);
	return y + 12;
}

static void notes_action(int action, int arg) {
	switch (action) {
	case PICK: if (arg >= 0 && (gsize)arg < note_count) notes_open(note_ids[arg]); break;
	case ADD: notes_open(NULL); break;
	case PREVIOUS: if (note_offset) note_offset -= 32; zmc.scroll = 0; break;
	case NEXT: if (note_offset + 32 < note_count) note_offset += 32; zmc.scroll = 0; break;
	case TITLE: case BODY: set_focus(action); break;
	case CANCEL: remove_note = false; break;
	case SAVE:
		if (notes_save(true)) { set_focus(0); zmc_go(MAIN, -1); }
		break;
	case REMOVE:
		set_focus(0);
		if (!remove_note) {
			remove_note = true;
		} else {
			g_autofree char *old_title = g_key_file_get_string(store, note_id, "title", NULL);
			g_autofree char *old_body = g_key_file_get_string(store, note_id, "body", NULL);
			g_key_file_remove_group(store, note_id, NULL);
			if (data_file && write_store()) {
				notes_reload();
				zmc_go(MAIN, -1);
			} else {
				g_key_file_set_string(store, note_id, "title", old_title ? old_title : "");
				g_key_file_set_string(store, note_id, "body", old_body ? old_body : "");
				set_notice("Could not delete the note.");
			}
		}
		break;
	default: break;
	}
}
