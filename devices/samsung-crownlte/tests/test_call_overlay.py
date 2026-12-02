"""Exercise the compositor's real call cleanup without a display or modem."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).parents[3]


@unittest.skipUnless(shutil.which('cc'), 'requires a C compiler')
class CallOverlayTests(unittest.TestCase):
    def test_idle_phone_releases_cover_after_outro_in_either_event_order(self):
        source = (ROOT / 'ztmetro/ztmetro.c').read_text(encoding='utf-8')
        start = source.index('static void call_update(struct zt_server *server, bool again) {')
        end = source.index('\n/* "call-active APP', start)
        function = source[start:end]
        code = r'''
#include <assert.h>
#include <stdbool.h>
#include <string.h>
#define WLR_INFO 0
#define wlr_log(...) ((void)0)
struct zt_server {
 bool active, call_end_waiting, call_over_lock, locked;
 int call_told, released;
 char bd_app[32];
};
static bool call_active(struct zt_server *s) { return s->active; }
static void pipe_tell(const char *path, const char *line) { (void)path; (void)line; }
static void prox_blank_set(struct zt_server *s, bool on) { (void)s; assert(!on); }
static void call_end_begin(struct zt_server *s, bool close_after) {
 assert(!close_after); /* returning to Start/lock must not kill ordinary Phone */
 s->call_end_waiting = s->call_over_lock = false; s->released++;
}
'''
        code += function + r'''
int main(void) {
 struct zt_server s = { .call_over_lock=true, .call_end_waiting=true, .locked=true };
 strcpy(s.bd_app,"ztphone");
 call_update(&s,false); assert(!s.released && s.call_over_lock);
 s.bd_app[0]=0; call_update(&s,false);
 assert(s.released==1 && !s.call_over_lock && !s.call_end_waiting && s.locked);
 call_update(&s,true); assert(s.released==1);
 /* The app's outro may finish before the final modem status arrives. */
 s=(struct zt_server){ .active=true, .call_over_lock=true, .call_end_waiting=true };
 call_update(&s,false); assert(!s.released && s.call_over_lock);
 s.active=false; call_update(&s,true); assert(s.released==1 && !s.call_over_lock);
 /* Neither an idle emergency dialer nor ordinary Phone is an ended call. */
 s=(struct zt_server){ .call_over_lock=true, .locked=true };
 call_update(&s,false); assert(!s.released && s.call_over_lock && s.locked);
 s=(struct zt_server){0}; call_update(&s,false); assert(!s.released);
 /* A fresh call cancels the previous end latch; it must stay reachable. */
 s=(struct zt_server){ .active=true, .call_over_lock=true };
 strcpy(s.bd_app,"ztphone"); call_update(&s,false);
 assert(!s.released && s.call_over_lock);
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path/'overlay.c').write_text(code, encoding='utf-8')
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                            str(path/'overlay.c'), '-o', str(path/'overlay')], check=True)
            subprocess.run([str(path/'overlay')], check=True)


if __name__ == '__main__':
    unittest.main()
