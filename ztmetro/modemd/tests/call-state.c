/* Offline only. All file opens and shell commands are wrapped below. */
#define main networking_daemon_main
#include "../ztoscorenetworkingd.c"
#undef main
#include <assert.h>
#include <stdarg.h>

static int audio_commands;
static bool audio_fails;
int __wrap_system(const char *command) { (void)command; audio_commands++; return audio_fails; }
FILE *__wrap_fopen(const char *path, const char *mode) {
	(void)path; (void)mode; errno = ENOENT; return NULL;
}
int __wrap_open(const char *path, int flags, ...) {
	(void)path; (void)flags; errno = ENOENT; return -1;
}

int main(void) {
	const unsigned char released[] = {0,0,0,4};
	const unsigned char setup[] = {0,0,0,1};
	const unsigned char connected[] = {0,0,0,3};
	strcpy(now.call, "active"); call_audio_route = 1;
	ipc_message(0x02, 0x05, 3, 0, released, sizeof released);
	assert(!now.call[0] && call_released_by_cp && !call_audio_route);
	char late[] = "+CLCC: 0,0,0,4,0"; on_line(late);
	assert(!now.call[0]);
	ipc_message(0x02, 0x05, 3, 0, connected, sizeof connected);
	assert(!now.call[0] && call_released_by_cp);
	ipc_message(0x02, 0x05, 3, 0, setup, sizeof setup);
	assert(call_released_by_cp); /* A late setup is not a new local/ringing call. */
	char dial[] = "call 5550001"; command(dial);
	assert(!call_released_by_cp);
	char outgoing[] = "+CLCC: 0,0,2,4,0"; on_line(outgoing);
	assert(!strcmp(now.call, "dialing"));
	ipc_message(0x02, 0x05, 3, 0, released, sizeof released);
	assert(!now.call[0] && call_released_by_cp);
	char ring[] = "RING"; on_line(ring);
	assert(!call_released_by_cp && !strcmp(now.call, "incoming"));
	char answer[] = "answer"; command(answer);
	assert(!strcmp(now.call, "active"));
	/* The old call's terminal event must not end a new call. */
	stale_end_until = ms() + 10000; release_since = 0;
	ipc_message(0x02, 0x05, 3, 0, released, sizeof released);
	assert(!strcmp(now.call, "active") && !stale_end_until);
	ipc_message(0x02, 0x05, 3, 0, released, sizeof released);
	assert(!now.call[0] && call_released_by_cp);
	assert(audio_commands > 0);

	/* Local hangup must not resurrect the call at the old 10-second deadline,
	 * even while the modem repeats its stale nonempty list for a minute. */
	char dial2[] = "call 5550002"; command(dial2);
	char end[] = "hangup"; command(end);
	assert(!now.call[0] && call_end_pending && call_released_by_cp && !call_audio_route);
	long ended_at = release_since;
	for (long elapsed = 11000; elapsed <= 71000; elapsed += 10000) {
		release_tick(ended_at + elapsed);
		char stale_list[] = "+CLCC: 0,0,0,4,0"; on_line(stale_list);
		ipc_message(0x02, 0x05, 3, 0, setup, sizeof setup);
		ipc_message(0x02, 0x05, 3, 0, connected, sizeof connected);
		assert(!now.call[0] && !call_audio_route && call_end_pending);
	}
	assert(release_warned);
	char carrier[] = "NO CARRIER"; on_line(carrier);
	assert(!now.call[0] && !call_end_pending && call_released_by_cp);
	char after_end[] = "+CLCC: 0,0,0,4,0"; on_line(after_end);
	assert(!now.call[0] && !call_audio_route);
	char accidental_answer[] = "answer"; command(accidental_answer);
	assert(!now.call[0]);

	/* Remote hangup and two complete empty lists are terminal too. */
	char fresh_ring[] = "RING"; on_line(fresh_ring);
	char accept[] = "answer"; command(accept);
	char remote_end[] = "NO CARRIER"; on_line(remote_end);
	char late_remote[] = "+CLCC: 0,1,0,4,0"; on_line(late_remote);
	assert(!now.call[0] && call_released_by_cp);
	char fresh_again[] = "RING"; on_line(fresh_again);
	char accept_again[] = "answer"; command(accept_again);
	for (int i = 0; i < 2; i++) {
		strcpy(sent, "AT+CLCC"); call_seen = false;
		char ok[] = "OK"; on_line(ok);
	}
	assert(!now.call[0] && call_released_by_cp && !call_audio_route);

	/* A genuinely new ring cancels unsent releases, while a late terminal
	 * report from the previous call cannot immediately kill the new call. */
	char dial3[] = "call 5550003"; command(dial3);
	char end3[] = "hangup"; command(end3);
	release_since = ms() - RELEASE_RING_MS - 1;
	at_first("AT+CHLD=1"); at_first("ATH");
	char new_ring[] = "RING"; on_line(new_ring);
	assert(!strcmp(now.call, "incoming") && !call_end_pending && !release_since);
	for (int i = 0; i < q_len; i++)
		assert(strcmp(queue[(q_head + i) % MAX_QUEUE], "ATH") && strcmp(queue[(q_head + i) % MAX_QUEUE], "AT+CHLD=1"));
	char new_answer[] = "answer"; command(new_answer);
	ipc_message(0x02, 0x05, 3, 0, released, sizeof released);
	assert(!strcmp(now.call, "active") && !stale_end_until);
	ipc_message(0x02, 0x05, 3, 0, released, sizeof released);
	assert(!now.call[0] && !call_audio_route);

	/* A crash/hangup on any modem channel clears the call, proximity's
	 * published input and stale network bars, retaining the data preference. */
	strcpy(now.call, "active"); call_audio_route = 1;
	now.cs_reg = now.ps_reg = now.eps_reg = 1;
	now.data_on = now.data = ctx_up = true;
	strcpy(now.sim, "ready"); strcpy(now.ip, "192.0.2.1");
	call_end_pending = true; release_since = ms();
	pin_pending = true;
	modem_lost();
	assert(!now.call[0] && !call_audio_route && !call_end_pending && call_released_by_cp);
	assert(!now.cs_reg && !now.ps_reg && !now.eps_reg && !now.data && !ctx_up);
	assert(now.data_on && !strcmp(now.ipc, "offline") && !now.ip[0]);
	assert(!pin_pending && !strcmp(pin_result, "modem-lost"));
	assert(modem_hup_is_nonfatal(4));
	assert(modem_hup_is_nonfatal(7) && modem_hup_is_nonfatal(8));
	for (int status = -1; status <= 9; status++)
		if (status != 4 && status != 7 && status != 8) assert(!modem_hup_is_nonfatal(status));
	char ring_for_mute[] = "RING"; on_line(ring_for_mute);
	char answer_for_mute[] = "answer"; command(answer_for_mute);
	char mute[] = "mute on"; command(mute);
	assert(call_muted);
	char end_muted[] = "NO CARRIER"; on_line(end_muted);
	assert(!call_muted && !call_audio_route);
	audio_fails = true;
	call_audio(1);
	assert(!call_audio_route); /* Failed DSP routing cannot enable the CP voice clock. */
	puts("CALL_RELEASE_LATE_LIST_AND_NEW_CALL_REGRESSION_PASSED");
	return 0;
}
