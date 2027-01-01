#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>
#include "../src/mod.c"

enum { SHIFT = 0x100, BOLTS = 0x142660 + SHIFT, HERO = 0x1A4BE0 + SHIFT,
       HERO_MOBY = 0x1000, ENEMY = 0x2000, CLASS = 0x3000 };
static uint8_t ram[0x200000];
static int enable_setting, missing, refuse, no_function, errors, deaths, hits, died, counted;
static uint8_t mode_in_death;
static const char *wanted, *shield_name;

static void log_stub(openrac_mod *m, int l, const char *t) {(void)m;(void)l;(void)t;}
static void fail_stub(openrac_mod *m, const char *t) {(void)m;(void)t;errors++;}
static int setting_stub(openrac_mod *m, const char *k) {(void)m;return strcmp(k,"from_start")==0?enable_setting:1;}
static uint32_t relocate_stub(uint32_t a) {return missing?0:a+SHIFT;}

/* challenge_mult_kill as rac3-decomp has it. */
static void mult_kill_stub(void) {
    uint8_t *b = ram + BOLTS;
    counted++;
    if (b[0x32] && b[0x5A] + 1 < 0x14) {
        b[0x5B]++;
        if ((b[0x5B] << 1) >= b[0x5A] + 1) { b[0x5B] = 0; b[0x5A]++; }
    }
}
static float shield;static int level=1,no_shield;
static float shield_stub(void) {assert(level>0);return shield;}
static void (*frame)(void *);
static int frame_stub(openrac_mod *m,void (*fn)(void *),void *user) {(void)m;(void)user;frame=fn;return 0;}
static int level_stub(void) {return level;}
static void *function_stub(const char *name) {
    if(!strcmp(name,shield_name))return no_shield?NULL:(void*)shield_stub;
    assert(!strcmp(name,wanted));return no_function?NULL:(void*)mult_kill_stub;}
/* The game marks the enemy dead on its way; eligibility must have been read before. */
static void death_stub(uint32_t m,int32_t h,int32_t k) {(void)h;(void)k;deaths++;mode_in_death=ram[BOLTS+0x32];ram[m+0xB1]|=0x80;}
static void hit_stub(int32_t amount) {(void)amount;hits++;}
static void died_stub(void) {died++;}
static void (*death)(uint32_t,int32_t,int32_t);
static void (*hit)(int32_t);
static void (*done)(void);
static int hook_stub(openrac_mod *m,const char *id,const char *sig,void *repl,void **original) {
    (void)m;
    if(refuse)return 1;
    if(!strcmp(id,"rac3.moby.record_death")){assert(!strcmp(sig,"void(u32,i32,i32)"));death=(void(*)(uint32_t,int32_t,int32_t))repl;*original=(void*)death_stub;}
    else if(!strcmp(id,"rac3.player.take_damage")){assert(!strcmp(sig,"void(i32)"));hit=(void(*)(int32_t))repl;*original=(void*)hit_stub;}
    else {assert(!strcmp(id,"rac3.player.death_done"));assert(!strcmp(sig,"void()"));done=(void(*)(void))repl;*original=(void*)died_stub;}
    return 0;
}
static void put32(uint32_t a,uint32_t v) {memcpy(ram+a,&v,4);}
static void kill_enemy(void) {ram[ENEMY+0xB1]=0;death(ENEMY,0,3);}
static void setup(void) {
    memset(ram,0,sizeof(ram));
    put32(ENEMY+0x24,CLASS);ram[CLASS+0x46]=5;
    put32(HERO+0x25C0,HERO_MOBY);
    ram[HERO_MOBY+0xA8]=3;
}
static void x6(void) {ram[BOLTS+0x5A]=5;ram[BOLTS+0x5B]=1;}
static int was_reset(void) {return ram[BOLTS+0x5A]==0&&ram[BOLTS+0x5B]==0;}
/* One hit with the multiplier at x6: whether it was reset. */
static int resets(int32_t amount) {x6();hit(amount);return was_reset();}
/* The same for a frame that leaves the shield with `points`. */
static int shield_resets(float points) {x6();shield=points;frame(NULL);return was_reset();}

int main(void) {
    openrac_mod m={0};
    openrac_api host={"rac3","pal",ram,log_stub,fail_stub,setting_stub,relocate_stub,hook_stub,function_stub,frame_stub,level_stub};
    const char *discs[]={"pal","ntsc"},*names[]={"func_L01_00444200","func_L01_004410E8"},*shields[]={"func_L01_004C93D8","func_L01_004C5828"};
    enable_setting=1;
    for(int i=0;i<2;i++) {
        host.version=discs[i];wanted=names[i];shield_name=shields[i];shield=0;frame=NULL;setup();
        assert(openrac_mod_load(&host,&m)==0);

        /* Kills build the multiplier to x20 and no further; the mode byte never leaks. */
        kill_enemy();assert(ram[BOLTS+0x5A]==1&&ram[BOLTS+0x32]==0&&mode_in_death==0);
        for(int k=0;k<500;k++)kill_enemy();
        assert(ram[BOLTS+0x5A]==19&&ram[BOLTS+0x32]==0);

        /* Not counted: an already dead enemy, a moby without a place, another class, no class. */
        counted=0;deaths=0;
        ram[ENEMY+0xB1]=0x80;death(ENEMY,0,3);
        ram[ENEMY+0xB3]=0xFF;kill_enemy();ram[ENEMY+0xB3]=0;
        ram[CLASS+0x46]=4;kill_enemy();ram[CLASS+0x46]=5;
        put32(ENEMY+0x24,0);kill_enemy();put32(ENEMY+0x24,CLASS);
        assert(deaths==4&&counted==0);

        /* Real Challenge Mode is the game's own: no second count, no reset by the mod. */
        ram[BOLTS+0x32]=2;kill_enemy();assert(counted==0&&ram[BOLTS+0x32]==2&&!resets(10));
        shield=9;frame(NULL);assert(!shield_resets(5));shield=0;frame(NULL);
        ram[BOLTS+0x5A]=5;done();assert(ram[BOLTS+0x5A]==5);ram[BOLTS+0x32]=0;

        /* Hits, with the hit still pending or already taken. */
        assert(resets(10)&&!resets(0));
        ram[HERO_MOBY+0xA8]=0xFF;assert(resets(1));
        ram[HERO+0x1470]=0x11;assert(!resets(12)); /* the hazard floor */
        ram[HERO_MOBY+0xA8]=3;assert(resets(10));ram[HERO+0x1470]=0;
        ram[HERO+0x25E4]=5;assert(!resets(10));ram[HERO+0x25E4]=0;

        /* The shield: put up, hit, idle, hit, ended, put up again; no level loaded. */
        assert(!shield_resets(225)&&shield_resets(200)&&!shield_resets(200)&&shield_resets(1)&&!shield_resets(0)&&!shield_resets(300));
        level=-1;assert(!shield_resets(100));level=1;

        /* Death. */
        ram[BOLTS+0x5A]=5;ram[BOLTS+0x5B]=1;died=0;done();assert(died==1&&ram[BOLTS+0x5A]==0&&ram[BOLTS+0x5B]==0);

        /* No address: the originals still run, nothing is written. */
        missing=1;counted=deaths=hits=0;kill_enemy();hit(10);done();
        assert(deaths==1&&hits==1&&died==2&&counted==0);missing=0;
    }
    death=NULL;enable_setting=0;assert(openrac_mod_load(&host,&m)==0&&death==NULL);enable_setting=1;
    errors=0;
    no_shield=1;frame=NULL;assert(openrac_mod_load(&host,&m)==0&&frame==NULL&&errors==0);no_shield=0;
    no_function=1;assert(openrac_mod_load(&host,&m)!=0);no_function=0;
    refuse=1;assert(openrac_mod_load(&host,&m)!=0);refuse=0;
    host.version="ntsc2";assert(openrac_mod_load(&host,&m)!=0);
    assert(errors==3);
    puts("PASS: RAC3 kills, cap, exclusions, Challenge Mode untouched, hit, shield and death resets, missing address, load failures");
    return 0;
}
