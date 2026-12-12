// SPDX-License-Identifier: GPL-2.0-or-later

static char expression[128];
static bool have_result;
/* Indices also drive the keypad's labels. */
static const char *const calc_labels[] = {
	"clear", "⌫", "(", ")",
	"7", "8", "9", "÷",
	"4", "5", "6", "×",
	"1", "2", "3", "−",
	"0", ".", "+", "="
};
static const char calc_input[] = "CB()789/456*123-0.+=";

struct math_input {
	const char *at;
	bool bad;
};

static char math_peek(struct math_input *p) {
	while (*p->at == ' ' || *p->at == '\t') p->at++;
	return *p->at;
}

static double math_sum(struct math_input *p, unsigned depth);

static double math_atom(struct math_input *p, unsigned depth) {
	if (depth == 32) {
		p->bad = true;
		return 0;
	}
	char key = math_peek(p);
	if (key == '+' || key == '-') {
		p->at++;
		double value = math_atom(p, depth + 1);
		return key == '-' ? -value : value;
	}
	if (key == '(') {
		p->at++;
		double value = math_sum(p, depth + 1);
		if (math_peek(p) == ')') p->at++;
		else p->bad = true;
		return value;
	}
	const char *start = p->at;
	if (g_ascii_isdigit(key) || key == '.') {
		char *end;
		errno = 0;
		double value = g_ascii_strtod(start, &end);
		if (end != start && !errno && isfinite(value)) {
			p->at = end;
			return value;
		}
	}
	p->bad = true;
	return 0;
}

static double math_product(struct math_input *p, unsigned depth) {
	double value = math_atom(p, depth);
	char key;
	while (!p->bad && ((key = math_peek(p)) == '*' || key == '/')) {
		p->at++;
		double right = math_atom(p, depth);
		if (key == '/' && right == 0) p->bad = true;
		else value = key == '*' ? value * right : value / right;
	}
	return value;
}

static double math_sum(struct math_input *p, unsigned depth) {
	double value = math_product(p, depth);
	char key;
	while (!p->bad && ((key = math_peek(p)) == '+' || key == '-')) {
		p->at++;
		double right = math_product(p, depth);
		value = key == '+' ? value + right : value - right;
	}
	return value;
}

static bool calculate(const char *text, double *value) {
	struct math_input p = { .at = text };
	*value = math_sum(&p, 0);
	return !p.bad && !math_peek(&p) && isfinite(*value);
}

static void calculator_key(int index) {
	if (index < 0 || index >= (int)G_N_ELEMENTS(calc_labels)) return;
	set_notice("");
	size_t n = strlen(expression);
	char key = calc_input[index];
	switch (key) {
	case 'C': expression[0] = 0; have_result = false; break;
	case 'B': if (n) expression[n - 1] = 0; have_result = false; break;
	case '=': {
		double value;
		if (calculate(expression, &value)) {
			g_ascii_formatd(expression, sizeof(expression), "%.12g", value);
			have_result = true;
		} else set_notice("Check the expression. Division by zero is undefined.");
		break;
	}
	default:
		if (have_result && (g_ascii_isdigit(key) || key == '.' || key == '(')) n = 0;
		have_result = false;
		if (n + 1 < sizeof(expression)) {
			expression[n] = key;
			expression[n + 1] = 0;
		}
	}
}

static double calculator_render(cairo_t *cr) {
	double y = zmc_header(cr, "calculator");
	y = notice_at(cr, y);
	zmc_fg(cr);
	y += zmc_text(cr, expression[0] ? expression : "0", FONT_LIGHT, 42,
		ZMC_MARGIN, y + 8, zmc.width - 2 * ZMC_MARGIN) + 27;
	double cell = (zmc.width - 2 * ZMC_MARGIN - 18) / 4;
	for (unsigned i = 0; i < G_N_ELEMENTS(calc_labels); i++) {
		double x = ZMC_MARGIN + (i % 4) * (cell + 6);
		zmc_button(cr, x, y + 49 * (i / 4), cell, calc_labels[i], CALC_KEY, (int)i);
	}
	return y + 250;
}
