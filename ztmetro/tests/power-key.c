#include <assert.h>
#include <stdio.h>
#include "../core/power-key.h"
int main(void) {
 struct power_key_state s={0};
 assert(power_key_up(&s,0)==POWER_KEY_NONE);
 assert(power_key_down(&s,100,true)==POWER_KEY_NONE);
 assert(power_key_held(&s,999)==POWER_KEY_NONE);
 assert(power_key_up(&s,999)==POWER_KEY_TOGGLE);
 assert(power_key_down(&s,2000,false)==POWER_KEY_WAKE);
 assert(power_key_up(&s,2050)==POWER_KEY_NONE);
 power_key_down(&s,3000,true);
 assert(power_key_down(&s,3800,true)==POWER_KEY_NONE && s.started==3000);
 assert(power_key_held(&s,3899)==POWER_KEY_NONE);
 assert(power_key_held(&s,3900)==POWER_KEY_MENU);
 assert(power_key_held(&s,4000)==POWER_KEY_NONE);
 assert(power_key_up(&s,4001)==POWER_KEY_NONE);
 assert(power_key_down(&s,5000,false)==POWER_KEY_WAKE);
 assert(power_key_held(&s,5900)==POWER_KEY_MENU);
 assert(power_key_up(&s,6000)==POWER_KEY_NONE);
 power_key_down(&s,6000,true);
 assert(power_key_up(&s,7100)==POWER_KEY_MENU); /* late timer dispatch */
 power_key_down(&s,6000,true);power_key_cancel(&s);
 assert(power_key_held(&s,8000)==POWER_KEY_NONE && power_key_up(&s,8000)==POWER_KEY_NONE);
 power_key_down(&s,UINT32_MAX-400,true);
 assert(power_key_held(&s,499)==POWER_KEY_MENU);
 assert(power_menu_hit(100,160,360,140,40)==0);
 assert(power_menu_hit(100,212,360,140,40)==1);
 assert(power_menu_hit(100,264,360,140,40)==2);
 assert(power_menu_hit(100,185,360,140,40)==-1);
 assert(power_menu_hit(10,160,360,140,40)==-1);
 assert(power_menu_hit(100,100,360,140,40)==-1);
 for(int down=-1;down<4;down++) for(int up=-1;up<4;up++) {
  assert(power_menu_commit(down,up,false)==(down>=0&&down<3&&down==up));
  assert(!power_menu_commit(down,up,true));
 }
 puts("PASS: short/wake/held/repeat/cancel/wrap and deliberate menu release");
 return 0;
}
