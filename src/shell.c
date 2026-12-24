#include "shell.h"
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>

const Game *const games[GAMES] = {
    &snake,&rally,&blocks,&mines,&merge,&tones,&bricks,&orbit,
    &pacman,&frogger,&sokoban,&racer,&asteroids,&chess,&cables,&pktloss,&helpdesk,
    &ray3d
};
GbcTitle gbc_titles[GBC_MAX];
int gbc_count = 0;

static size_t rom_ext_len(const char *s, int *is_cgb) {
    static const struct { const char *suf; int cgb; } exts[] = {
        {".gbc.xz", 1}, {".gbc.gz", 1}, {".gbc", 1},
        {".gb.xz",  0}, {".gb.gz",  0}, {".gb",  0},
    };
    size_t ls = strlen(s);
    for (size_t e = 0; e < sizeof(exts)/sizeof(exts[0]); e++) {
        size_t lf = strlen(exts[e].suf);
        if (ls <= lf) continue;
        const char *p = s + (ls - lf);
        int match = 1;
        for (size_t i = 0; i < lf; i++) {
            if (tolower((unsigned char)p[i]) != exts[e].suf[i]) { match = 0; break; }
        }
        if (match) {
            if (is_cgb) *is_cgb = exts[e].cgb;
            return lf;
        }
    }
    return 0;
}
typedef struct { char file[64]; int is_cgb; size_t ext_len; } RomEntry;
static int cmp_rom_entry(const void *a, const void *b) {
    return strcmp(((const RomEntry *)a)->file, ((const RomEntry *)b)->file);
}
void gbc_scan_roms(const char *dir) {
    static const int palette[GBC_MAX] = { CYAN, RED, GOLD, LILAC, MINT, ORANGE, BLUE, PINK };
    gbc_count = 0;
    if (!dir || !*dir) return;
    DIR *d = opendir(dir);
    if (!d) return;
    RomEntry found[64];
    int nfound = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && nfound < 64) {
        const char *fn = de->d_name;
        size_t flen = strlen(fn);
        if (fn[0] == '.' || flen >= sizeof(found[0].file)) continue;
        int is_cgb = 0;
        size_t elen = rom_ext_len(fn, &is_cgb);
        if (!elen) continue;
        // Skip directories and symlinks; accept regular files only.
        char full[320];
        if ((size_t)snprintf(full, sizeof full, "%s/%s", dir, fn) >= sizeof full) continue;
        struct stat st;
        if (lstat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        memcpy(found[nfound].file, fn, flen + 1);
        found[nfound].is_cgb = is_cgb;
        found[nfound].ext_len = elen;
        nfound++;
    }
    closedir(d);
    if (nfound > 1) qsort(found, (size_t)nfound, sizeof(RomEntry), cmp_rom_entry);
    int take = nfound < GBC_MAX ? nfound : GBC_MAX;
    for (int idx = 0; idx < take; idx++) {
        GbcTitle *t = &gbc_titles[gbc_count++];
        memset(t, 0, sizeof *t);
        const char *fn = found[idx].file;
        size_t flen = strlen(fn);
        memcpy(t->file, fn, flen + 1);
        size_t stem = flen - found[idx].ext_len;
        // Build safe save stem (preserve existing simple stems; strip path/control chars)
        size_t sl = 0;
        for (size_t i = 0; i < stem && sl < sizeof(t->save) - 5; i++) {
            unsigned char ch = (unsigned char)fn[i];
            if (ch == '/' || ch == '\\' || ch < 32 || ch == 127) continue;
            t->save[sl++] = (char)ch;
        }
        while (sl > 0 && (t->save[sl - 1] == ' ' || t->save[sl - 1] == '.')) sl--;
        t->save[sl] = '\0';
        if (!sl) {
            t->save[0] = 'r'; t->save[1] = 'o'; t->save[2] = 'm';
            t->save[3] = (char)('0' + (gbc_count & 15)); t->save[4] = '\0';
            sl = 4;
        }
        // Disambiguate colliding save stems (e.g. game.gb and game.gbc)
        for (int dup = 2; dup <= 16; dup++) {
            int clash = 0;
            for (int prev = 0; prev < gbc_count - 1; prev++) {
                if (strcmp(gbc_titles[prev].save, t->save) == 0) { clash = 1; break; }
            }
            if (!clash) break;
            size_t base = sl;
            if (base > sizeof(t->save) - 4) base = sizeof(t->save) - 4;
            t->save[base] = '_';
            t->save[base + 1] = (char)('0' + (dup % 10));
            t->save[base + 2] = '\0';
        }
        size_t nl = 0;
        for (size_t i = 0; i < stem && nl < 12; i++) {
            unsigned char ch = (unsigned char)fn[i];
            if (ch == '_' || ch == '-' || ch == '.') t->name[nl++] = ' ';
            else if (isalnum(ch) || ch == ' ') t->name[nl++] = (char)toupper(ch);
        }
        while (nl > 0 && t->name[nl - 1] == ' ') nl--;
        t->name[nl] = '\0';
        if (!nl) {
            t->name[0] = 'R'; t->name[1] = 'O'; t->name[2] = 'M'; t->name[3] = ' ';
            t->name[4] = (char)('0' + (gbc_count & 15)); t->name[5] = '\0';
        }
        snprintf(t->subtitle, sizeof t->subtitle, "%s", found[idx].is_cgb ? "GBC ROM + .SAV" : "GB ROM + .SAV");
        t->color = palette[idx % GBC_MAX];
    }
}
enum Mode mode;
int chosen, won, record, leave, fps, show_fps, volume=2, storage_error;
int score, ticks, fd_audio, has_audio, gbc_result;
int doom_map=1, doom_skill=2, mine_flag_mode, hook_paused;
uint32_t sys_flash_kb, sys_ram_kb, sys_uptime_s;
enum FdResult fd_result;
static const char *doom_skill_name(void) {
    static const char *const sk[]={"1 BABY","2 EASY","3 NORM","4 HARD","5 NIGHT"};
    int i = doom_skill - 1;
    return sk[(i >= 0 && i < 5) ? i : 1];
}
const char *fd_audio_text(void) {
    static const char *const names[]={"MUSIC + FX","FX ONLY","MUTED"};
    return names[fd_sound()];
}
uint32_t best[GAMES];
static int stat_value, clock_ui, saved_vol=2, vol_hud, opt_row;
static char stat_name[14];
static uint32_t seed;
static unsigned start_key;
void gallery(unsigned timer);

int rnd(int n) {
    seed ^= seed<<13; seed ^= seed>>17; seed ^= seed<<5;
    return n>1 ? (int)(seed%(unsigned)n) : 0;
}
void init_arcade(unsigned s) {
    seed=s?s:13;
    mode=LOBBY; chosen=FREEDOOM; leave=clock_ui=score=ticks=record=0;
    fd_result=FD_DONE;
    start_key=0;
}
void statline(const char *caption,int n) {
    snprintf(stat_name,sizeof stat_name,"%.12s",caption);
    stat_value=n;
}
void finish(int success) {
    won=success; mode=SUMMARY;
    record=chosen<GAMES && (unsigned)score>best[chosen];
    if(record) best[chosen]=score;
    sound(success?990:160,230);
}
static void play(void) {
    silence();
    if(chosen==FREEDOOM) { mode=LOAD_FD; return; }
    if(is_gbc(chosen)) { mode=LOAD_GBC; return; }
    mode=PLAY; ticks=score=record=won=0;
    statline("STAGE",1);
    games[chosen]->start();
}
void update(unsigned p,unsigned held) {
    clock_ui=(clock_ui+1)%360000;
    // Holding the shortcut must not also move a piece in the new game.
    start_key &= held & ~p;
    if(p&END) { leave=1; return; }
    if(p&K0) show_fps=!show_fps;
    if(vol_hud>0) vol_hud--;
    if(p&VOL_UP) {
        if(volume<4) volume++;
        saved_vol=volume;
        vol_hud=HZ*2;
        sound(620+volume*45,55);
    } else if(p&VOL_DN) {
        if(volume>0) volume--;
        if(volume>0) { saved_vol=volume; sound(540+volume*40,55); }
        else silence();
        vol_hud=HZ*2;
    } else if(p&MUTE) {
        if(volume>0) { saved_vol=volume; volume=0; silence(); }
        else { volume=saved_vol>0?saved_vol:2; sound(660,65); }
        vol_hud=HZ*2;
    }
    if(mode==LOBBY) {
        if(p&STAR) leave=1;
        else if(p&HASH) { opt_row=0; mode=OPTIONS; }
        else if(p&DIGIT) {
            int page=slot_of(chosen)/9;
            for(int i=0;i<9;i++) {
                if(p&(2u<<i)) {
                    int target=page*9+i;
                    if(target<tiles_total()) {
                        chosen=tile_id(target);
                        start_key=p&0x3feu;
                        play();
                    }
                    break;
                }
            }
        } else if(p&ACT) { start_key=ACT; play(); }
        else {
            int total=tiles_total(), pages=pages_total();
            int pos=slot_of(chosen), page=pos/9, local=pos%9, col=local%3, row=local/3;
            int next=pos;
            if(p&LEFT) {
                if(col>0) next=pos-1;
                else {
                    int np=(page+pages-1)%pages;
                    next=np*9+row*3+2;
                    if(next>=total) next=total-1;
                }
            } else if(p&RIGHT) {
                if(col<2 && pos+1<total) next=pos+1;
                else {
                    int np=(page+1)%pages;
                    next=np*9+row*3;
                    if(next>=total) next=np*9;
                }
            } else if(p&UP) {
                int count=total-page*9; if(count>9) count=9;
                int rows=(count+2)/3;
                int nr=(row+rows-1)%rows;
                next=page*9+nr*3+col;
                if(next>=page*9+count) next=page*9+count-1;
            } else if(p&DOWN) {
                int count=total-page*9; if(count>9) count=9;
                int rows=(count+2)/3;
                int nr=(row+1)%rows;
                next=page*9+nr*3+col;
                if(next>=page*9+count) next=page*9+count-1;
            }
            if(pos!=next) sound(350+(next%9)*66,50);
            chosen=tile_id(next);
        }
    } else if(mode==FD_ERROR || mode==LOAD_FD || mode==GBC_ERROR || mode==LOAD_GBC) {
        if(p&(STAR|ACT|BACK)) mode=LOBBY;
    } else if(mode==OPTIONS) {
        if(p&(STAR|HASH|BACK)) { mode=LOBBY; sound(440,45); }
        else if(p&UP) { opt_row=(opt_row+6)%7; sound(420,35); }
        else if(p&DOWN) { opt_row=(opt_row+1)%7; sound(420,35); }
        else if(p&(LEFT|RIGHT)) {
            int dir=(p&RIGHT)?1:-1;
            if(opt_row==0) {
                volume=(volume+(dir>0?1:4))%5;
                sound(660,80);
            } else if(opt_row==1 && has_audio && volume) {
                fd_audio=(fd_audio+(dir>0?1:2))%3;
                sound(560,65);
            } else if(opt_row==2) {
                doom_map=dir>0?(doom_map<32?doom_map+1:1):(doom_map>1?doom_map-1:32);
                sound(500,50);
            } else if(opt_row==3) {
                doom_skill=dir>0?(doom_skill<5?doom_skill+1:1):(doom_skill>1?doom_skill-1:5);
                sound(540,50);
            } else if(opt_row==4) {
                show_fps=!show_fps;
                sound(520,50);
            }
        } else if(p&ACT) {
            if(opt_row==0) { volume=(volume+1)%5; sound(660,80); }
            else if(opt_row==1 && has_audio && volume) { fd_audio=(fd_audio+1)%3; sound(560,65); }
            else if(opt_row==2) { doom_map=doom_map<32?doom_map+1:1; sound(500,50); }
            else if(opt_row==3) { doom_skill=doom_skill<5?doom_skill+1:1; sound(540,50); }
            else if(opt_row==4) { show_fps=!show_fps; sound(520,50); }
            else if(opt_row==5) { mode=SYSINFO; sound(560,50); }
            else { mode=LOBBY; sound(440,45); }
        }
    } else if(mode==SYSINFO) {
        if(p&(STAR|HASH|ACT|BACK)) { mode=LOBBY; sound(440,45); }
    } else if(p&STAR) {
        hook_paused=0; mode=LOBBY; silence();
    } else if(mode==SUMMARY) {
        if(p&ACT) play();
        else if(p&BACK) { mode=LOBBY; silence(); }
    } else if(p&HASH || (mode==PAUSED && (p&(ACT|BACK)))) {
        hook_paused=0;
        mode=mode==PAUSED?PLAY:PAUSED;
    } else if(mode==PLAY) {
        ticks++;
        unsigned gp=(p&0x3feu) | ((p&BACK)?ALT:0u);
        unsigned gh=((held&0x3feu) | ((held&BACK)?ALT:0u)) & ~start_key;
        games[chosen]->step(gp,gh);
    }
}

void touch_tap(int tx,int ty) {
    if(tx<0 || tx>=320 || ty<0 || ty>=240) return;
    if(mode==LOBBY) {
        int page=slot_of(chosen)/9, pages=pages_total();
        for(int i=0;i<9;i++) {
            int x=9+(i%3)*103, y=30+(i/3)*60;
            if(tx>=x && tx<x+96 && ty>=y && ty<y+53) {
                int slot=page*9+i;
                if(slot<tiles_total()) {
                    chosen=tile_id(slot);
                    start_key=0;
                    play();
                }
                return;
            }
        }
        if(ty>=205 && ty<=223) {
            if(tx>=136 && tx<188) {
                int np=(page+pages-1)%pages;
                chosen=tile_id(np*9);
                sound(420,45);
            } else if(tx>=188 && tx<242) {
                int np=(page+1)%pages;
                chosen=tile_id(np*9);
                sound(520,45);
            } else if(tx>=242 && tx<=315) {
                start_key=0;
                play();
            }
            return;
        }
        if(ty>=224) {
            if(tx<90) { mode=SYSINFO; sound(520,45); }
            else if(tx<180) { opt_row=0; mode=OPTIONS; sound(500,45); }
            else if(tx<258) { show_fps=!show_fps; sound(480,40); }
            else { leave=1; }
        }
    } else if(mode==OPTIONS) {
        if(ty>=58 && ty<=82) {
            opt_row=0;
            if(tx>=156 && tx<272) {
                int v=(tx-156)/29+1;
                if(v<1) v=1;
                if(v>4) v=4;
                volume=(v==volume && v==1)?0:v;
            } else {
                volume=0;
            }
            sound(660,80);
        } else if(ty>=83 && ty<=101) {
            opt_row=1;
            if(has_audio && volume) { fd_audio=(fd_audio+1)%3; sound(560,70); }
        } else if(ty>=102 && ty<=120) {
            opt_row=2;
            if(tx<215) doom_map = doom_map > 1 ? doom_map - 1 : 32;
            else doom_map = doom_map < 32 ? doom_map + 1 : 1;
            sound(500,50);
        } else if(ty>=121 && ty<=139) {
            opt_row=3;
            if(tx<215) doom_skill = doom_skill > 1 ? doom_skill - 1 : 5;
            else doom_skill = doom_skill < 5 ? doom_skill + 1 : 1;
            sound(540,50);
        } else if(ty>=140 && ty<=158) {
            opt_row=4;
            show_fps=!show_fps; sound(520,50);
        } else if(ty>=160 && ty<=182) {
            opt_row=5;
            mode=SYSINFO; sound(560,50);
        } else if(ty>=184) {
            mode=LOBBY; sound(440,50);
        }
    } else if(mode==SYSINFO) {
        mode=LOBBY; sound(440,45);
    } else if(mode==FD_ERROR || mode==GBC_ERROR) {
        mode=LOBBY; sound(440,45);
    } else if(mode==PAUSED) {
        if(ty>=216 && tx<80) { hook_paused=0; mode=LOBBY; silence(); }
        else if((tx>=42 && tx<=182 && ty>=96 && ty<=144) || (ty>=216 && tx>=80 && tx<164)) {
            hook_paused=0; mode=PLAY; sound(520,40);
        }
    } else if(mode==SUMMARY) {
        if(ty>=216 && tx<80) { mode=LOBBY; silence(); }
        else if(tx>=222 && ty>=176 && ty<=214) { play(); }
    } else if(mode==PLAY) {
        if(ty>=216) {
            if(tx<80) { hook_paused=0; mode=LOBBY; silence(); }
            else if(tx<164) { hook_paused=0; mode=PAUSED; }
            else if(tx<224) { show_fps=!show_fps; }
        } else if(chosen<GAMES && games[chosen]->touch) {
            games[chosen]->touch(tx,ty);
        }
    }
}

static void hint(int x,int y,const char *s,int key,int fg) {
    rect(x,y-3,12,13,key);
    label(x+3,y,s,1,fg);
}
static void hud_number(int y,const char *name,int val,int accent) {
    char buf[16];
    label(229,y,name,1,DIM);
    snprintf(buf,sizeof buf,"%d",val);
    label(229,y+11,buf,strlen(buf)>6?1:2,accent);
}
static void in_game(void) {
    const Game *g=games[chosen];
    const int c=g->color;
    rect(0,0,320,240,NIGHT);
    rect(8,6,3,14,c);
    label(17,6,g->name,2,WHITE);
    frame(6,26,212,188,GRID);
    rect(X,Y,W,H,INK);
    clip_game(1);
    g->draw();
    clip_game(0);
    rect(222,26,92,188,INK);
    rect(222,26,92,2,c);
    hud_number(35,"SCORE",score,WHITE);
    hud_number(69,"BEST",best[chosen],GOLD);
    hud_number(103,stat_name,stat_value,c);
    rect(229,135,78,1,GRID);
    if(mode==SUMMARY) {
        center(268,146,won?"WIN!":"OVER",2,won?MINT:ORANGE);
        center(268,169,record?"NEW RECORD":"ROUND OVER",1,record?GOLD:DIM);
        rect(227,185,82,20,c);
        center(268,192,"OK PLAY AGAIN",1,NIGHT);
    } else {
        for(int i=0;i<3;i++) label(229,141+i*11,g->hints[i],1,WHITE);
        if(mode==PAUSED) {
            rect(X+34,Y+68,140,48,NIGHT);
            frame(X+34,Y+68,140,48,c);
            center(112,Y+77,"PAUSE",2,c);
            center(112,Y+99,hook_paused?"HANDSET LIFTED":"OK RESUME",1,WHITE);
        }
        char buf[24];
        int secs=ticks/HZ;
        snprintf(buf,sizeof buf,"%02d:%02d",secs/60,secs%60);
        label(229,198,buf,1,DIM);
    }
    hint(8,224,"*",PANEL,WHITE); label(25,224,"MENU",1,DIM);
    if(mode!=SUMMARY) {
        hint(86,224,"#",PANEL,WHITE);
        label(103,224,mode==PAUSED?"RESUME":"PAUSE",1,DIM);
    }
    hint(170,224,"0",PANEL,WHITE); label(187,224,"FPS",1,DIM);
    if(storage_error) label(221,224,"SAVE ERROR",1,RED);
}
static void options(void) {
    char buf[24];
    rect(0,0,320,240,NIGHT);
    frame(16,23,288,196,GRID);
    rect(18,25,284,192,INK);
    center(160,33,"SETTINGS",2,WHITE);
    static const int ry[7]={60,83,102,121,140,162,188};
    static const int rh[7]={18,17,17,17,17,18,16};
    rect(24,ry[opt_row],272,rh[opt_row],PANEL);
    frame(24,ry[opt_row],272,rh[opt_row],GOLD);
    label(28,ry[opt_row]+5,">",1,GOLD);
    label(38,65,"VOLUME",1,opt_row==0?WHITE:CYAN);
    for(int j=0;j<4;j++) rect(160+j*29,63,25,12,j<volume?MINT:GRID);
    if(!volume) label(278,65,"OFF",1,RED);
    label(38,88,"FREEDOOM SFX",1,opt_row==1?WHITE:CYAN);
    label(160,88,fd_audio_text(),1,has_audio && volume ? WHITE : DIM);
    label(38,107,"FREEDOOM MAP",1,opt_row==2?WHITE:CYAN);
    snprintf(buf,sizeof buf,"< MAP%02d >",doom_map);
    label(160,107,buf,1,GOLD);
    label(38,126,"FREEDOOM SKL",1,opt_row==3?WHITE:CYAN);
    snprintf(buf,sizeof buf,"< %s >",doom_skill_name());
    label(160,126,buf,1,ORANGE);
    label(38,145,"FPS COUNTER",1,opt_row==4?WHITE:CYAN);
    label(160,145,show_fps?"ON":"OFF",1,WHITE);
    center(160,167,"SCORES & SYSTEM INFO",1,opt_row==5?GOLD:CYAN);
    center(160,192,storage_error?"SAVE ERROR":"BACK TO MENU",1,storage_error?RED:(opt_row==6?GOLD:WHITE));
    center(160,224,"DPAD: SELECT/VALUE   OK: ACTIVATE   BACK/*: MENU",1,DIM);
}
static void sysinfo_draw(void) {
    char buf[36];
    rect(0,0,320,240,NIGHT);
    frame(8,22,304,200,GRID);
    rect(10,24,300,196,INK);
    center(160,29,"SCORES & SYSTEM",1,GOLD);
    rect(16,40,288,1,GRID);
    uint32_t total=0;
    for(int i=0;i<GAMES;i++) {
        total += best[i];
        int col = i / 9, row = i % 9;
        int bx = col ? 164 : 16;
        int by = 45 + row * 12;
        snprintf(buf,sizeof buf,"%.11s",games[i]->name);
        label(bx,by,buf,1,games[i]->color);
        snprintf(buf,sizeof buf,"%6u",(unsigned)best[i]);
        label(bx+96,by,buf,1,best[i]?WHITE:DIM);
    }
    rect(16,156,288,1,GRID);
    snprintf(buf,sizeof buf,"TOTAL: %u PTS",(unsigned)total);
    label(16,162,buf,1,MINT);
    snprintf(buf,sizeof buf,"FLASH FREE: %u KB",(unsigned)sys_flash_kb);
    label(16,176,buf,1,CYAN);
    snprintf(buf,sizeof buf,"RAM FREE: %u MB",(unsigned)(sys_ram_kb/1024u));
    label(168,176,buf,1,CYAN);
    snprintf(buf,sizeof buf,"UPTIME: %02u:%02u",(unsigned)(sys_uptime_s/3600u),(unsigned)((sys_uptime_s/60u)%60u));
    label(16,190,buf,1,DIM);
    center(236,190,"OK / TAP: BACK",1,GOLD);
}
static void external(void) {
    rect(0,0,320,240,NIGHT);
    rect(31,40,258,160,INK);
    if(mode==LOAD_GBC || mode==GBC_ERROR) {
        const GbcTitle *gt = is_gbc(chosen) ? &gbc_titles[chosen - GBC_FIRST] : &gbc_titles[0];
        frame(31,40,258,160,mode==LOAD_GBC?gt->color:RED);
        center(160,64,gt->name,2,gt->color);
        if(mode==LOAD_GBC) {
            center(160,112,"LOADING...",1,GOLD);
            center(160,136,"DPAD=PAD  6/OK=A  4/BACK=B",1,WHITE);
            center(160,152,"9=START  7=SEL  1=LOAD  #=SAVE",1,CYAN);
            center(160,172,"* OR RED SAVES + RETURNS TO MENU",1,DIM);
        } else {
            const char *why=gbc_result==10?"ROM NOT FOUND":
                            gbc_result==127?"EMULATOR NOT INSTALLED":"LAUNCH FAILED";
            center(160,118,why,1,ORANGE);
            center(160,164,"OK  BACK TO MENU",1,WHITE);
        }
        return;
    }
    frame(31,40,258,160,mode==LOAD_FD?ORANGE:RED);
    skyline(113,54,clock_ui);
    center(160,101,"FREEDOOM",2,WHITE);
    if(mode==LOAD_FD) {
        char dbuf[32];
        snprintf(dbuf,sizeof dbuf,"MAP%02d  %s  %s",doom_map,doom_skill_name(),fd_audio_text());
        center(160,126,dbuf,1,GOLD);
        center(160,144,"DPAD=MOVE  6/5=FIRE  4=USE",1,WHITE);
        center(160,159,"1/3=WEAP  9=RUN  7=MAP  BACK=ESC",1,CYAN);
        center(160,178,"*/RED = RETURN (LOADS ~25 SEC)",1,DIM);
    } else {
        const char *why=fd_result==FD_MISSING?"LAUNCHER NOT AVAILABLE":
                        fd_result==FD_BUSY?"GAME ALREADY RUNNING":"LAUNCH FAILED";
        center(160,133,why,1,ORANGE);
        center(160,169,"OK  BACK TO MENU",1,WHITE);
    }
}
void render(void) {
    if(mode==LOBBY) gallery(clock_ui);
    else if(mode==OPTIONS) options();
    else if(mode==SYSINFO) sysinfo_draw();
    else if(mode==LOAD_FD || mode==FD_ERROR || mode==LOAD_GBC || mode==GBC_ERROR) external();
    else in_game();
    if(show_fps && mode!=LOAD_FD && mode!=LOAD_GBC) {
        char buf[20];
        if(fps>0) snprintf(buf,sizeof buf,"%d FPS",fps);
        else snprintf(buf,sizeof buf,"-- FPS");
        // Keep clear of the phone's loading spinner in the upper right.
        int x=mode==LOBBY?258:196;
        rect(x-18,7,37,13,NIGHT);
        center(x,10,buf,1,MINT);
    }
    if(vol_hud>0 && mode!=LOAD_FD && mode!=LOAD_GBC) {
        rect(116,5,88,16,NIGHT);
        frame(116,5,88,16,volume?MINT:RED);
        if(!volume) {
            center(160,10,"MUTE",1,RED);
        } else {
            label(122,10,"VOL",1,WHITE);
            for(int j=0;j<4;j++) rect(145+j*14,9,11,8,j<volume?MINT:GRID);
        }
    }
}
