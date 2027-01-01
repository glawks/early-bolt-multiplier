#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>
#include "../src/mod.c"

static uint8_t ram[0x200000];
static int calls, errors, logs, missing, hook_error, enable_setting;
static uint8_t seen;
static uint32_t flag, received_moby;
static int32_t received_type;
static void log_stub(openrac_mod *m, int level, const char *msg) {(void)m;(void)level;(void)msg;logs++;}
static void fail_stub(openrac_mod *m, const char *msg) {(void)m;(void)msg;errors++;}
static int setting_stub(openrac_mod *m, const char *key) {(void)m;return strcmp(key,"from_start")==0?enable_setting:1;}
static uint32_t relocate_stub(uint32_t a) {return missing?0:a+0x100;}
static void native_stub(uint32_t m, int32_t t) {
    calls++; seen=ram[flag]; received_moby=m; received_type=t;
    if(seen) ram[flag+0x28]++;
}
static void (*replacement)(uint32_t,int32_t);
static int hook_stub(openrac_mod *m,const char *id,const char *sig,void *repl,void **original) {
    (void)m;assert(!strcmp(id,"rac2.combat.count_kill"));assert(!strcmp(sig,"void(u32,i32)"));
    if(hook_error)return 1;
    replacement=(void(*)(uint32_t,int32_t))repl;*original=(void*)native_stub;return 0;
}
int main(void) {
    openrac_mod m={0};openrac_api host={"rac2","ntsc",ram,log_stub,fail_stub,setting_stub,relocate_stub,hook_stub,NULL,NULL,NULL};
    const char *discs[]={"ntsc","ntsc2","pal"};const uint32_t addresses[]={0x1A7A0A,0x1A7A12,0x1A7A92};
    enable_setting=1;
    for(int i=0;i<3;i++) {
        host.version=discs[i];flag=addresses[i]+0x100;memset(ram,0,sizeof(ram));calls=0;
        assert(openrac_mod_load(&host,&m)==0);assert(replacement);
        replacement(123,0);assert(calls==1&&seen==1&&ram[flag]==0&&ram[flag+0x28]==1&&received_moby==123&&received_type==0);
        ram[flag]=2;replacement(456,1);assert(calls==2&&seen==2&&ram[flag]==2&&received_moby==456&&received_type==1);
        ram[flag]=0;missing=1;replacement(789,0);assert(calls==3&&seen==0&&ram[flag]==0);missing=0;
    }
    replacement=NULL;enable_setting=0;assert(openrac_mod_load(&host,&m)==0&&replacement==NULL);
    enable_setting=1;hook_error=1;assert(openrac_mod_load(&host,&m)!=0);hook_error=0;
    host.version="other";assert(openrac_mod_load(&host,&m)!=0);assert(errors==2);
    puts("PASS: three discs, temporary activation, native passthrough, restoration, missing relocation, disabled setting, unavailable hook, unsupported disc");
    return 0;
}
