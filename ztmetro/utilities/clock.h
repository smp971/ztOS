// SPDX-License-Identifier: GPL-2.0-or-later

#define ALARM_PREFIX "ztos-alarm-"
static GString *alarm_time;
static GArray *alarms;

static bool alarm_valid(int time) {
	return time >= 0 && time / 100 < 24 && time % 100 < 60;
}

static int parse_alarm_time(const char *text) {
	if (strlen(text) != 5 || text[2] != ':' || !g_ascii_isdigit(text[0]) ||
		!g_ascii_isdigit(text[1]) || !g_ascii_isdigit(text[3]) || !g_ascii_isdigit(text[4])) return -1;
	int value = (text[0]-'0') * 1000 + (text[1]-'0') * 100 + (text[3]-'0') * 10 + text[4]-'0';
	return alarm_valid(value) ? value : -1;
}

static char *timer_name(int time) {
	return g_strdup_printf(ALARM_PREFIX "%04d.timer", time);
}

static char *user_units(void) {
	return g_build_filename(g_get_user_config_dir(), "systemd", "user", NULL);
}

static int by_time(gconstpointer a, gconstpointer b) {
	return *(const int *)a - *(const int *)b;
}

static void clock_reload(void) {
	if (!alarms) alarms = g_array_new(false, false, sizeof(int));
	g_array_set_size(alarms, 0);
	g_autofree char *dir = user_units();
	GDir *d = g_dir_open(dir, 0, NULL);
	if (!d) return;
	const char *file;
	while ((file = g_dir_read_name(d))) {
		size_t prefix = strlen(ALARM_PREFIX);
		if (!g_str_has_prefix(file, ALARM_PREFIX) || strlen(file) != prefix + 10 ||
				strcmp(file + prefix + 4, ".timer")) continue;
		char text[6] = {file[prefix], file[prefix+1], ':', file[prefix+2], file[prefix+3], 0};
		int time = parse_alarm_time(text);
		if (time >= 0) g_array_append_val(alarms, time);
	}
	g_dir_close(d);
	g_array_sort(alarms, by_time);
}

static bool timer_ctl(const char *verb, char *name) {
	char *argv[] = {"systemctl", "--user", (char *)verb, "--now", name, NULL};
	return command(argv);
}

static bool clock_change(int time, bool add) {
	g_autofree char *name = timer_name(time);
	g_autofree char *dir = user_units();
	g_autofree char *path = g_build_filename(dir, name, NULL);
	char *reload[] = {"systemctl", "--user", "daemon-reload", NULL};
	if (!add) {
		if (!timer_ctl("disable", name)) return false;
		if (g_unlink(path) == 0) {
			command(reload);
			return true;
		}
		timer_ctl("enable", name);
		return false;
	}
	if (g_mkdir_with_parents(dir, 0700) != 0) return false;
	if (g_file_test(path, G_FILE_TEST_EXISTS)) return timer_ctl("enable", name);
	g_autofree char *body = g_strdup_printf(
		"[Unit]\nDescription=ztOS daily alarm %02d:%02d\n\n"
		"[Timer]\nOnCalendar=*-*-* %02d:%02d:00\nAccuracySec=1s\nUnit=ztos-alarm@%04d.service\n\n"
		"[Install]\nWantedBy=timers.target\n", time / 100, time % 100, time / 100, time % 100, time);
	if (!g_file_set_contents_full(path, body, -1,
			G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL)) return false;
	if (timer_ctl("enable", name)) return true;
	timer_ctl("disable", name);
	g_unlink(path);
	command(reload);
	return false;
}

static int alarm_ring(const char *id) {
	if (strlen(id) != 4) return 2;
	char time[6] = {id[0], id[1], ':', id[2], id[3], 0};
	if (parse_alarm_time(time) < 0) return 2;
	char *notify[] = {"notify-send", "--app-name=Clock", "--urgency=critical", "Alarm", time, NULL};
	command(notify);
	char *chime[] = {"pw-play", "/usr/share/sounds/freedesktop/stereo/alarm-clock-elapsed.oga", NULL};
	if (!command(chime)) {
		char *fallback[] = {"pw-play", "/usr/local/share/sounds/ztos/system/notify.wav", NULL};
		return command(fallback) ? 0 : 1;
	}
	return 0;
}

static double clock_render(cairo_t *cr) {
	double y = zmc_header(cr, "clock");
	y = notice_at(cr, y);
	g_autoptr(GDateTime) now = g_date_time_new_now_local();
	g_autofree char *time = g_date_time_format(now, "%H:%M:%S");
	g_autofree char *day = g_date_time_format(now, "%A, %d %B");
	zmc_fg(cr);
	zmc_text(cr, time, FONT_LIGHT, 42, ZMC_MARGIN, y, zmc.width - 2*ZMC_MARGIN);
	zmc_text(cr, day, FONT_REGULAR, 17, ZMC_MARGIN, y + 60, zmc.width - 2*ZMC_MARGIN);
	y = zmc_textbox(cr, y + 105, "daily alarm (HH:MM)", alarm_time->str, focus == EDIT, EDIT, 0);
	y = button(cr, y, "add alarm", ADD, 0);
	for (guint i = 0; i < alarms->len; i++) {
		int value = g_array_index(alarms, int, i);
		char label[32];
		snprintf(label, sizeof(label), "remove %02d:%02d", value / 100, value % 100);
		y = button(cr, y, label, REMOVE, value);
	}
	return y + 12;
}

static void clock_action(int action, int arg) {
	if (action == EDIT) {
		set_focus(EDIT);
		return;
	}
	if (action != ADD && action != REMOVE) return;
	int time = action == ADD ? parse_alarm_time(alarm_time->str) : arg;
	if (!alarm_valid(time)) {
		set_notice("Enter a time from 00:00 to 23:59.");
		return;
	}
	if (!clock_change(time, action == ADD)) {
		set_notice("The alarm schedule could not be updated.");
		return;
	}
	set_focus(0);
	set_notice(action == ADD ? "Daily alarm scheduled." : "Alarm removed.");
	if (action == ADD) g_string_truncate(alarm_time, 0);
	clock_reload();
}
