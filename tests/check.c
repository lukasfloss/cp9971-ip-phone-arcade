#include "runtime.h"
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>

static void dump(int id){
    char path[40];
    snprintf(path,sizeof path,"frame-%d.raw",id);
    FILE *f=fopen(path,"wb");
    assert(f && fwrite(canvas,sizeof canvas,1,f)==1 && fclose(f)==0);
}
static void launcher(void) {
    memset(best,0,sizeof best);
    gbc_count=0;
    init_arcade(123);
    assert(mode==LOBBY && chosen==FREEDOOM && tiles_total()==19 && pages_total()==3);
    assert(fd_sound()==FD_SILENT);
    has_audio=1;
    update(LEFT,0); assert(chosen==17); // wraps to last tile on page 3 (Serverraum)
    update(RIGHT,0); assert(chosen==FREEDOOM);
    update(DOWN,0); assert(chosen==2); // slot 3 -> Farbfunk
    update(UP,0); assert(chosen==FREEDOOM);
    update(UP,0); assert(chosen==5); // slot 6 -> Echo 123
    update(DOWN,0); assert(chosen==FREEDOOM);
    render();dump(0);
    update(ACT,0);assert(mode==LOAD_FD && fd_sound()==FD_MUSIC);
    render();dump(10);
    mode=FD_ERROR; render();
    update(ACT,0);assert(mode==LOBBY);
    update(HASH,0);assert(mode==OPTIONS);
    // Row 0 = volume (default 2)
    update(LEFT,0);assert(volume==1);
    update(LEFT,0);assert(!volume && fd_sound()==FD_SILENT);
    update(RIGHT,0);assert(volume==1 && fd_sound()==FD_MUSIC);
    // Row 1 = DOOM audio
    update(DOWN,0);
    update(RIGHT,0);assert(fd_sound()==FD_EFFECTS);
    update(LEFT,0);assert(fd_sound()==FD_MUSIC);
    // Row 2 = DOOM level, Row 3 = DOOM skill
    update(DOWN,0); update(RIGHT,0); assert(doom_map==2);
    update(LEFT,0); assert(doom_map==1);
    update(DOWN,0); update(RIGHT,0); assert(doom_skill==3);
    update(LEFT,0); assert(doom_skill==2);
    update(K0,0);assert(show_fps);
    render(); dump(9);
    update(BACK,0);assert(mode==LOBBY);
    update(K0,0);assert(!show_fps);
    for(int id=0;id<GAMES;id++){
        int slot=slot_of(id), page=slot/9, local=slot%9;
        // Navigate to the right page
        chosen=tile_id(page*9);
        update(DIGIT | (2u<<local),0);
        assert(chosen==id && mode==PLAY);
        update(STAR,0);
        assert(strlen(games[id]->name)<=12);
        for(int i=0;i<3;i++)assert(strlen(games[id]->hints[i])<=13);
        update(ACT,0);assert(mode==PLAY && !score && !ticks);
        render();
        update(HASH,0);assert(mode==PAUSED);
        int was=ticks;
        for(int j=0;j<20;j++)update(LEFT,LEFT);
        assert(ticks==was);
        update(ACT,0);assert(mode==PLAY);
        update(id==4?UP:ACT,ACT);
        for(int i=0;i<44;i++)update(0,id==7?ACT:0);
        render();
        for(int j=0;j<240;j++)
            for(int i=0;i<320;i++)assert((canvas[j][i]>>24)==255);
        if(id<8) dump(1+id);
        score=777;
        finish(1);
        assert(won && mode==SUMMARY && best[id]==777);
        update(ACT,0);assert(mode==PLAY && score==0);
        update(STAR,0);assert(mode==LOBBY);
    }
    update(END,0);assert(leave);
    puts("PASS 18 games, 3 pages, hints, pause, replay, menu, keypad and alpha");
}
static void shortcut_test(void) {
    static uint32_t reference[240][320];
    gbc_count=0;
    for(int hold=0;hold<2;hold++){
        init_arcade(465);
        chosen=tile_id(0); // Page 1, slot 0
        // Page 1, slot 3 (digit 4 -> LEFT) is Farbfunk (id=2, uses LEFT)
        update(DIGIT|LEFT,LEFT);
        assert(chosen==2 && mode==PLAY);
        for(int i=0;i<15;i++) update(0,hold?LEFT:0);
        render();
        if(!hold) memcpy(reference,canvas,sizeof canvas);
        else assert(!memcmp(reference,canvas,sizeof canvas));
    }
    update(0,0);
    update(DIGIT|LEFT,LEFT);
    render();
    assert(memcmp(reference,canvas,sizeof canvas));
    puts("PASS held shortcut suppressed until released");
}
static void key_test(void) {
    Input in={0};
    unsigned p,h;
    Key batch[]={{0,0,1,0x206,1},{0,0,1,0x206,0},{0,0,1,0x207,1}};
    take_input(&in,batch,3,&p,&h);
    assert(p==(DIGIT|ACT) && h==ACT);
    take_input(&in,NULL,0,&p,&h);
    assert(p==(DIGIT|RIGHT) && h==RIGHT);
    Key release[]={{0,0,1,0x207,2},{0,0,1,0x207,0}};
    take_input(&in,release,2,&p,&h);
    assert(!p && !h);
    Key stop[]={{0,0,1,0x206,1},{0,0,1,0x22b,1}};
    take_input(&in,stop,2,&p,&h);
    assert(p==END && !h);
    puts("PASS ordered events and priority hangup");
}
static void persistence(void) {
    char dir[]="test-record-XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir));
    load_state();
    volume=3;show_fps=0;best[0]=29;
    save_state();assert(!storage_error);
    best[0]=0;volume=1;show_fps=1;load_state();
    assert(best[0]==29 && volume==3 && !show_fps && !storage_error);
    fd_audio=FD_EFFECTS;save_state();
    fd_audio=FD_MUSIC;load_state();
    assert(fd_audio==FD_EFFECTS && best[0]==29 && !storage_error);
    FILE *f=fopen("arcade.sav","wb");assert(f);
    fputs("bad",f);fclose(f);
    load_state();assert(storage_error);
    best[1]=100;save_state();assert(!storage_error);
    assert(!unlink("arcade.sav"));
    assert(!chdir("..") && !rmdir(dir));
    puts("PASS records, settings, truncated record recovery");
}
static void audio_test(void){
    int16_t pcm[160];
    uint8_t bytes[173];
    volume=3;mode=PLAY;
    dual(697,1209,40);
    synth(pcm,160);
    assert(!pcm[0] && pcm[45]!=0);
    packet(bytes+1,pcm,0x7812,160,1);
    assert(bytes[1]==128 && bytes[2]==0 && bytes[3]==0x78 && bytes[4]==0x12);
    assert(bytes[8]==160 && bytes[12]==1 && bytes[13]==255);
    synth(pcm,160);synth(pcm,160);
    for(int i=0;i<160;i++)assert(!pcm[i]);
    volume=0;sound(660,500);synth(pcm,160);
    for(int i=0;i<160;i++)assert(!pcm[i]);
    puts("PASS 8 kHz, G.711, unaligned packet, volume, silence");
}
static void touch_test(void) {
    Touch ts;
    touch_init(&ts);
    ts.min_x = 0; ts.max_x = 4095; ts.min_y = 0; ts.max_y = 4095;
    int tx = -1, ty = -1;
    // Simulate EV_ABS touch down + release at center (2048, 2048) -> ~(160, 120)
    Key ev[] = {
        {0,0,3,0,2048}, {0,0,3,1,2048}, {0,0,3,24,100}, {0,0,3,24,0}
    };
    assert(touch_parse(&ts, ev, 4, 500, &tx, &ty) == 1);
    assert(tx >= 158 && tx <= 162 && ty >= 118 && ty <= 122);
    // Debounce rejects rapid second tap within 140 ms
    assert(touch_parse(&ts, ev, 4, 550, &tx, &ty) == 0);
    // Accepted after 140 ms
    assert(touch_parse(&ts, ev, 4, 700, &tx, &ty) == 1);
    // Test Cisco touchscreen.ko 20-byte TsSample format (640x480 calibrated -> 320x240)
    Touch ts20;
    touch_init(&ts20);
    TsSample cs[] = {
        {300, 100, 1, 10, 1000},
        {302, 102, 1, 10, 2000},
        {302, 102, 0, 10, 3000}
    };
    assert(touch_parse_ts(&ts20, cs, 3, 500, &tx, &ty) == 1);
    assert(tx == 151 && ty == 51);
    assert(touch_parse_ts(&ts20, cs, 3, 550, &tx, &ty) == 0);
    assert(touch_parse_ts(&ts20, cs, 3, 700, &tx, &ty) == 1);
    // Test dynamic GBC ROM directory scanner:
    // - >8 ROMs (sorted deterministically, first 8 kept)
    // - dots in filenames preserved in save stems (no collision)
    // - identical stem with different extensions disambiguated (_2)
    // - subdirectories with .gbc suffix and >63-byte filenames ignored
    char rdir[] = "test-roms-XXXXXX";
    assert(mkdtemp(rdir));
    const char *rfiles[] = {
        "z_ninth.gbc",
        "hero.gbc",
        "hero.gb",
        "dr.beta.gb.xz",
        "dr.alpha.gb.xz",
        "c_tile.gbc.xz",
        "d_tile.gbc.gz",
        "e_tile.gb.gz",
        "f_tile.gbc",
        "ignore.txt",
        "this_filename_is_intentionally_longer_than_sixty_three_bytes_rom.gbc",
    };
    char rp[256];
    for (size_t i = 0; i < sizeof(rfiles)/sizeof(rfiles[0]); i++) {
        snprintf(rp, sizeof rp, "%s/%s", rdir, rfiles[i]);
        FILE *rf = fopen(rp, "wb"); assert(rf); fclose(rf);
    }
    snprintf(rp, sizeof rp, "%s/fake_dir.gbc", rdir);
    assert(mkdir(rp, 0700) == 0);
    gbc_scan_roms(rdir);
    assert(gbc_count == 8);
    // Alphabetical order: c_tile, d_tile, dr.alpha, dr.beta, e_tile, f_tile, hero.gb, hero.gbc (z_ninth excluded)
    assert(strcmp(gbc_titles[0].file, "c_tile.gbc.xz") == 0 && strcmp(gbc_titles[0].name, "C TILE") == 0);
    assert(strcmp(gbc_titles[2].save, "dr.alpha") == 0);
    assert(strcmp(gbc_titles[3].save, "dr.beta") == 0);
    assert(strcmp(gbc_titles[6].save, "hero") == 0);
    assert(strcmp(gbc_titles[7].save, "hero_2") == 0);
    // Test menu taps with 8 scanned ROMs:
    // Slot 0 = Freedoom, Slots 1..8 = 8 ROMs on page 1, Slot 9 (page 2 tile 1) = Kabelwurm
    init_arcade(77);
    // Tap first scanned GBC tile (page 1 tile 2 -> col 1, row 0 -> x=150, y=50)
    touch_tap(150, 50); assert(mode == LOAD_GBC && chosen == GBC_FIRST);
    render();
    mode = LOBBY;
    // Tap next page (right half of < SEITE 1/3 >) -> page 2 (slot 9 = Kabelwurm)
    touch_tap(205, 212); assert(slot_of(chosen) == 9);
    // Tap tile 1 on page 2 -> start Kabelwurm (id=0)
    touch_tap(50, 50); assert(mode == PLAY && chosen == 0);
    // Tap pause bar, then resume, then menu bar
    touch_tap(110, 226); assert(mode == PAUSED);
    touch_tap(110, 110); assert(mode == PLAY);
    touch_tap(30, 226);  assert(mode == LOBBY);
    // Tap prev page -> back to page 1
    touch_tap(155, 212); assert(slot_of(chosen) == 0);
    // Clean up temporary ROM test directory
    for (size_t i = 0; i < sizeof(rfiles)/sizeof(rfiles[0]); i++) {
        snprintf(rp, sizeof rp, "%s/%s", rdir, rfiles[i]); unlink(rp);
    }
    snprintf(rp, sizeof rp, "%s/fake_dir.gbc", rdir); rmdir(rp);
    rmdir(rdir);
    gbc_count = 0;
    // Tap options, change volume via bar, return
    touch_tap(130, 230); assert(mode == OPTIONS);
    touch_tap(250, 75);  assert(volume == 4);
    touch_tap(160, 194); assert(mode == LOBBY);
    // Tap exit
    touch_tap(290, 230); assert(leave == 1);
    // Test hardware Volume +, Volume - and Mute keys
    volume = 2;
    update(VOL_UP, 0); assert(volume == 3);
    update(VOL_UP, 0); assert(volume == 4);
    update(VOL_UP, 0); assert(volume == 4);
    update(MUTE, 0);   assert(volume == 0);
    update(MUTE, 0);   assert(volume == 4);
    update(VOL_DN, 0); assert(volume == 3);
    update(VOL_DN, 0); assert(volume == 2);
    // Test DOOM level/skill options via cursor rows and SYSINFO screen via touch & BACK
    mode = LOBBY; doom_map = 1; doom_skill = 2;
    update(HASH, 0); assert(mode == OPTIONS);
    update(DOWN, 0); update(DOWN, 0); // row 2: DOOM LEVEL
    update(RIGHT, 0); assert(doom_map == 2);
    update(LEFT, 0); assert(doom_map == 1);
    update(DOWN, 0); // row 3: DOOM SKILL
    update(RIGHT, 0); assert(doom_skill == 3);
    update(LEFT, 0); assert(doom_skill == 2);
    touch_tap(160, 170); assert(mode == SYSINFO);
    render();
    update(BACK, 0); assert(mode == LOBBY);
    // BACK in LOBBY must NOT quit Arcade accidentally
    leave = 0;
    update(BACK, 0); assert(leave == 0 && mode == LOBBY);
    // Test in-game touch: Minesweeper (direct cell tap + BACK flag), Cable Chaos, Helpdesk, Chess
    chosen = 3; update(ACT, 0); assert(mode == PLAY);
    update(LEFT, 0); update(BACK, 0); // flag cell (4,4) via BACK key
    touch_tap(X + 5 + 5*18 + 8, Y + 19 + 4*18 + 8); // open center cell (5,4) via touch
    assert(score > 0);
    chosen = 14; update(STAR, 0); update(ACT, 0); assert(mode == PLAY); // Cable Chaos
    touch_tap(160, 120); // rotate tile via touch
    chosen = 13; update(STAR, 0); update(ACT, 0); assert(mode == PLAY); // Mini-Schach
    touch_tap(24 + 4*22 + 10, 32 + 6*22 + 10); // select white pawn e2
    touch_tap(24 + 4*22 + 10, 32 + 4*22 + 10); // move pawn to e4
    render();
    puts("PASS touch driver, debounce, calibration mapping and menu/in-game hitboxes");
}
int main(void){
    init_arcade(42);
    assert(keymask(0x201)==K0 && keymask(0x206)==ACT && keymask(0x22b)==END);
    assert(keymask(0x221)==ACT && keymask(0x20b)==STAR && keymask(0x20c)==HASH);
    assert(keymask(0x21e)==VOL_UP && keymask(0x21f)==VOL_DN && keymask(0x22a)==MUTE && keymask(0x20d)==BACK);
    test_grid();test_logic();test_action();test_classics();test_homelab();
    puts("PASS game rules");
    key_test();launcher();touch_test();shortcut_test();persistence();audio_test();
    for(int g=0;g<GAMES;g++) {
        init_arcade(300+g); chosen=g; update(ACT,0);
        unsigned held=0;
        for(int t=0;t<15000;t++) {
            if(mode==SUMMARY)update(ACT,0);
            unsigned p=(t%7==0)?1u<<(1+rnd(9)):0;
            if(t%7==0)held=p;
            update(p,held);
            assert(score>=0 && !leave);
            if(t%137==0) render();
        }
    }
    puts("PASS 270000 simulated ticks across 18 games");
    return 0;
}
