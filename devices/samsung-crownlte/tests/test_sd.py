"""SD timer, write protection and exact module identity, without real card I/O."""
import hashlib
import importlib.machinery
import importlib.util
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).parents[3]
SD = ROOT/'devices/samsung-crownlte/modules/sd'
loader = importlib.machinery.SourceFileLoader('crown_sd', str(SD.parents[1]/'tools/crown-sd'))
spec = importlib.util.spec_from_loader(loader.name, loader)
module = importlib.util.module_from_spec(spec); loader.exec_module(module)


class IdentityTests(unittest.TestCase):
    def test_incomplete_or_wrong_kernel_payload_is_rejected(self):
        config='CONFIG_MMC=y\nCONFIG_COMPAT=y\n'
        canonical='CONFIG_COMPAT=y\nCONFIG_MMC=y\n'
        data=b'\x7fELF'+b'\0'*14+b'\xb7\0'+b'fixture'
        build={'release':'test','config_sha256':hashlib.sha256(canonical.encode()).hexdigest(),
               'module_sha256':hashlib.sha256(data).hexdigest()}
        module.verify_module(config,'test',build,data)
        for cfg,release,payload in ((config,'wrong',data),('CONFIG_MMC=y\n','test',data),
                                    (config,'test',b''),(config,'test',data[:-1])):
            with self.assertRaises(ValueError): module.verify_module(cfg,release,build,payload)


@unittest.skipUnless(shutil.which('cc'), 'requires a C compiler')
class NativeSdTests(unittest.TestCase):
    def compile_run(self, code):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);(root/'test.c').write_text(code,encoding='utf-8')
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-I',str(SD),
                            str(root/'test.c'),'-o',str(root/'test')],check=True)
            subprocess.run([str(root/'test')],check=True)

    def test_read_only_blocks_data_and_media_programming_requests(self):
        self.compile_run('''#include <assert.h>
#include <stdbool.h>
#include "crown-sd-policy.h"
int main(void) {
 const unsigned int blocked[]={24,25,26,27,32,33,35,36,38};
 for(unsigned int op=0;op<64;op++) {
  bool expected=false;
  for(unsigned int i=0;i<sizeof(blocked)/sizeof(blocked[0]);i++) if(op==blocked[i]) expected=true;
  assert(crown_sd_request_denied(true,op,false)==expected);
  assert(crown_sd_request_denied(true,op,true));
  assert(!crown_sd_request_denied(false,op,true));
 }
 return 0;
}
''')

    def test_exynos_timer_encoding_preserves_the_extension_field(self):
        source=(SD/'board.c').read_text()
        start=source.index('static void crown_sd_set_data_timeout(')
        end=source.index('static const struct dw_mci_drv_data sd_data',start)
        functions=source[start:end]
        self.compile_run('''#include <assert.h>
#include <stdint.h>
typedef uint32_t u32; typedef uint64_t u64;
struct dw_mci { unsigned long bus_hz; u32 regs[2]; };
#define CLKDIV 0
#define TMOUT 1
#define NSEC_PER_SEC 1000000000ULL
#define DIV_ROUND_UP_ULL(a,b) (((a)+(b)-1)/(b))
#define mci_readl(h,r) ((h)->regs[r])
#define mci_writel(h,r,v) ((h)->regs[r]=(v))
#define dev_dbg(...) ((void)0)
'''+functions+'''
int main(void) {
 struct dw_mci h={.bus_hz=6500000};
 crown_sd_set_data_timeout(&h,100000000);
 assert((h.regs[TMOUT]&0xff)==0xff);
 assert(((h.regs[TMOUT]>>8)&7)==1);
 assert(crown_sd_get_drto_clks(&h)==650000);
 unsigned int ns[]={1,1000,1000000,100000000,500000000,1000000000};
 for(unsigned int div=0;div<=13;div++) for(unsigned int i=0;i<sizeof(ns)/sizeof(ns[0]);i++) {
  h.regs[CLKDIV]=div;
  u64 cycles=DIV_ROUND_UP_ULL((u64)ns[i]*h.bus_hz,NSEC_PER_SEC);
  cycles=DIV_ROUND_UP_ULL(cycles,div?div*2:1);
  crown_sd_set_data_timeout(&h,ns[i]);
  u32 decoded=crown_sd_get_drto_clks(&h);
  assert(decoded<=cycles && cycles-decoded<8);
  assert(((h.regs[TMOUT]>>8)&7)!=0);
 }
 crown_sd_set_data_timeout(&h,0); assert(h.regs[TMOUT]==0xffffffffU);
 return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
