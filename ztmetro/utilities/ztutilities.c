// SPDX-License-Identifier: GPL-2.0-or-later
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <unistd.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include "zrnmetrocore.h"

enum tool { CALCULATOR, CALENDAR, CLOCK, NOTES, GALLERY };
enum page { MAIN, DETAILS };
enum action {
	CALC_KEY = 1, PREVIOUS, NEXT, TODAY, PICK, EDIT, SAVE, ADD, REMOVE, CANCEL,
	TITLE, BODY, REFRESH
};

static enum tool selected;
static GKeyFile *store;
static char *data_file;
static char notice[144];
static int focus;

static void set_notice(const char *text) {
	g_strlcpy(notice, text, sizeof(notice));
}

static double notice_at(cairo_t *cr, double y) {
	if (!notice[0]) return y;
	zmc_accent(cr);
	return y + zmc_text(cr, notice, FONT_REGULAR, 14, ZMC_MARGIN, y,
		zmc.width - 2 * ZMC_MARGIN) + 10;
}

static double button(cairo_t *cr, double y, const char *label, int action, int arg) {
	return zmc_button(cr, ZMC_MARGIN, y, zmc.width - 2 * ZMC_MARGIN, label, action, arg) + 8;
}

static void set_focus(int action) {
	focus = action;
	zmc_keyboard(action != 0);
}

static void edit_text(GString *value, const char *typed, size_t limit, bool multiline) {
	if (!strcmp(typed, "\b")) {
		char *end = value->str + value->len;
		char *prev = g_utf8_find_prev_char(value->str, end);
		if (prev) g_string_truncate(value, (gsize)(prev - value->str));
		return;
	}
	size_t n = strlen(typed);
	if (n > limit - MIN(limit, value->len) || !g_utf8_validate(typed, -1, NULL)) return;
	if (!multiline && strpbrk(typed, "\r\n")) return;
	g_string_append(value, typed);
}

static bool write_store(void) {
	g_autofree char *dir = g_path_get_dirname(data_file);
	if (g_mkdir_with_parents(dir, 0700) != 0) return false;
	gsize length;
	g_autofree char *contents = g_key_file_to_data(store, &length, NULL);
	return g_file_set_contents_full(data_file, contents, length,
		G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL);
}

static void store_open(const char *name) {
	data_file = g_build_filename(g_get_user_data_dir(), "ztos", name, NULL);
	store = g_key_file_new();
	g_autoptr(GError) error = NULL;
	if (!g_key_file_load_from_file(store, data_file, G_KEY_FILE_NONE, &error) &&
			!g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
		set_notice("Could not read the saved data. Changes are disabled.");
		g_clear_pointer(&data_file, g_free);
	}
}

static bool command(char **argv) {
	gint status = 0;
	return g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL |
		G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL, &status, NULL) &&
		g_spawn_check_wait_status(status, NULL);
}

#include "calculator.h"
#include "organizer.h"
#include "clock.h"
#include "gallery.h"

static double render(cairo_t *cr, int page) {
	switch (selected) {
	case CALCULATOR: return calculator_render(cr);
	case CALENDAR: return calendar_render(cr, page);
	case CLOCK: return clock_render(cr);
	case NOTES: return notes_render(cr, page);
	case GALLERY: return gallery_render(cr, page);
	}
	return 0;
}

static void activate(int action, int arg) {
	switch (selected) {
	case CALCULATOR: calculator_key(arg); break;
	case CALENDAR: calendar_action(action, arg); break;
	case CLOCK: clock_action(action, arg); break;
	case NOTES: notes_action(action, arg); break;
	case GALLERY: gallery_action(action, arg); break;
	}
}

static void typed(const char *text) {
	if (selected == CALCULATOR && strlen(text) == 1) {
		const char *key = strchr(calc_input, text[0]);
		if (key) calculator_key((int)(key - calc_input));
		else if (*text == '\b') calculator_key(1);
		else if (*text == '\n') calculator_key(19);
	} else if (selected == CLOCK && focus == EDIT) {
		edit_text(alarm_time, text, 5, false);
	} else if (focus && (selected == NOTES || selected == CALENDAR)) {
		GString *field = focus == TITLE ? note_title : organizer_text;
		edit_text(field, text, focus == TITLE ? 80 : 8192, focus != TITLE);
	}
	zmc_redraw();
}

static bool back(void) {
	if (focus) {
		set_focus(0);
		zmc_redraw();
		return true;
	}
	if (zmc.page == MAIN) return false;
	if (selected == NOTES && !notes_save(false)) {
		zmc_redraw();
		return true;
	}
	if (selected == CALENDAR && !calendar_save()) {
		zmc_redraw();
		return true;
	}
	zmc_go(MAIN, -1);
	if (selected == GALLERY) {
		zmc_list_lock(true);
		gallery_leave_photo();
		zmc_list_lock(false);
	}
	return true;
}

static void activation_changed(bool active) {
	if (selected == CLOCK) {
		zmc_every(active ? 1000 : 0, active ? zmc_redraw : NULL);
	}
	if (selected == GALLERY && active) gallery_dispatch();
}

static void arrived(int page) {
	if (selected == CLOCK && zmc.active) activation_changed(true);
	if (selected == GALLERY) gallery_dispatch();
}

static const char *const selectors[] = {"calculator", "calendar", "clock", "notes", "gallery"};
static const char *const ids[] = {"ztcalculator", "ztcalendar", "ztclock", "ztnotes", "ztgallery"};
static const char *const titles[] = {"Calculator", "Calendar", "Clock", "Notes", "Gallery"};

int main(int argc, char **argv) {
	if (argc == 3 && !strcmp(argv[1], "--ring")) return alarm_ring(argv[2]);
	if (argc == 3 && !strcmp(argv[1], "--calculate")) {
		double result;
		if (!calculate(argv[2], &result)) return 1;
		printf("%.12g\n", result);
		return 0;
	}
	if (argc < 2) return 2;
	unsigned i;
	for (i = 0; i < G_N_ELEMENTS(selectors); i++)
		if (!strcmp(argv[1], selectors[i])) break;
	if (i == G_N_ELEMENTS(selectors)) return 2;
	selected = (enum tool)i;
	struct zmc_app app = {
		.app_id = ids[i], .title = titles[i], .caps = "ztOS",
		.render = render, .activate = activate, .back = back, .text = typed, .arrived = arrived,
		.activation_changed = activation_changed, .crown_shm = true
	};
	if (selected == CALENDAR || selected == NOTES) {
		store_open(selected == CALENDAR ? "calendar.ini" : "notes.ini");
		organizer_text = g_string_new(NULL);
		note_title = g_string_new(NULL);
		if (selected == CALENDAR) calendar_today();
		if (selected == NOTES) notes_reload();
	} else if (selected == CLOCK) {
		alarm_time = g_string_new(NULL);
		clock_reload();
	}
	if (argc == 4 && !strcmp(argv[2], "--render")) {
		if (selected == GALLERY) gallery_prepare_render();
		zmc.width = 411;
		zmc.scale = 2;
		return zmc_render_png(&app, MAIN, 777, argv[3]);
	}
	if (selected == GALLERY) {
		gallery_start();
		if (argc > 2 && argv[2][0] != '-') gallery_open_path(argv[2]);
		gallery_dispatch();
	}
	return zmc_run(&app, selected == GALLERY && gallery_path ? DETAILS : MAIN);
}
