#include "arcade.h"
#ifdef TEST
#include <assert.h>
#endif

// Fixed-point 16-angle sine table (scaled by 256)
static const int16_t sin16[16] = {
    0, 98, 181, 237, 256, 237, 181, 98,
    0, -98, -181, -237, -256, -237, -181, -98
};
static int cos_a(int a) { return sin16[(a + 4) & 15]; }
static int sin_a(int a) { return sin16[a & 15]; }

// ============================================================================
// 1. MAMPFER (Pac-Man-Stil)
// ============================================================================
enum { PM_W=19, PM_H=15 };
static const char pm_template[PM_H][PM_W+1] = {
    "###################",
    "#O.......#.......O#",
    "#.##.###.#.###.##.#",
    "#.................#",
    "#.##.#.#####.#.##.#",
    "#....#...#...#....#",
    "####.### # ###.####",
    "   #.#       #.#   ",
    "####.# ## ## #.####",
    "#....  #   #  ....#",
    "####.# ##### #.####",
    "#....#...#...#....#",
    "#.##.###.#.###.##.#",
    "#O.......P.......O#",
    "###################",
};
static char pm_map[PM_H][PM_W];
static int pm_x, pm_y, pm_dx, pm_dy, pm_wx, pm_wy;
static int pm_lives, pm_dots, pm_fright, pm_level, pm_step;
static struct { int x, y, dx, dy, color; } pm_g[4];

static void pm_reset_pos(void) {
    pm_x = 9; pm_y = 13; pm_dx = -1; pm_dy = 0; pm_wx = -1; pm_wy = 0;
    static const int gc[4] = { RED, PINK, CYAN, ORANGE };
    for (int i = 0; i < 4; i++) {
        pm_g[i].x = 8 + (i % 3);
        pm_g[i].y = 7 + (i == 3 ? 2 : 0);
        pm_g[i].dx = (i % 2) ? 1 : -1;
        pm_g[i].dy = 0;
        pm_g[i].color = gc[i];
    }
}
static void pm_load(int lvl) {
    pm_level = lvl; pm_dots = 0; pm_fright = 0; pm_step = 0;
    for (int y = 0; y < PM_H; y++) {
        for (int x = 0; x < PM_W; x++) {
            char c = pm_template[y][x];
            if (c == 'P') c = ' ';
            pm_map[y][x] = c;
            if (c == '.' || c == 'O') pm_dots++;
        }
    }
    pm_reset_pos();
    statline("LIVES", pm_lives);
}
static void pm_start(void) {
    pm_lives = 3;
    pm_load(1);
}
static int pm_passable(int x, int y) {
    if (y < 0 || y >= PM_H) return 0;
    x = (x + PM_W) % PM_W;
    return pm_map[y][x] != '#';
}
static void pm_tick(unsigned p, unsigned h) {
    unsigned k = p | h;
    if (k & UP) { pm_wx = 0; pm_wy = -1; }
    else if (k & DOWN) { pm_wx = 0; pm_wy = 1; }
    else if (k & LEFT) { pm_wx = -1; pm_wy = 0; }
    else if (k & RIGHT) { pm_wx = 1; pm_wy = 0; }

    if (pm_fright > 0) pm_fright--;
    pm_step++;
    int speed = pm_level >= 3 ? 6 : (pm_level == 2 ? 7 : 8);
    if (pm_step % speed == 0) {
        if (pm_passable(pm_x + pm_wx, pm_y + pm_wy)) {
            pm_dx = pm_wx; pm_dy = pm_wy;
        }
        if (pm_passable(pm_x + pm_dx, pm_y + pm_dy)) {
            pm_x = (pm_x + pm_dx + PM_W) % PM_W;
            pm_y += pm_dy;
        }
        char *cell = &pm_map[pm_y][pm_x];
        if (*cell == '.') {
            *cell = ' '; pm_dots--; score += 10;
            sound(520 + (pm_step & 3) * 40, 20);
        } else if (*cell == 'O') {
            *cell = ' '; pm_dots--; score += 50; pm_fright = HZ * 7;
            sound(880, 90);
        }
        if (pm_dots <= 0) {
            score += 200;
            if (pm_level >= 3) { finish(1); return; }
            pm_load(pm_level + 1);
            sound(760, 120);
            return;
        }
    }
    int gspeed = pm_fright ? 12 : (pm_level >= 3 ? 7 : (pm_level == 2 ? 8 : 10));
    if (pm_step % gspeed == 0) {
        static const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
        for (int i = 0; i < 4; i++) {
            int best_d = -1, best_val = pm_fright ? -9999 : 9999;
            for (int d = 0; d < 4; d++) {
                int ndx = dirs[d][0], ndy = dirs[d][1];
                if (ndx == -pm_g[i].dx && ndy == -pm_g[i].dy) continue;
                int nx = (pm_g[i].x + ndx + PM_W) % PM_W, ny = pm_g[i].y + ndy;
                if (!pm_passable(nx, ny)) continue;
                int dist = abs(nx - pm_x) + abs(ny - pm_y) + rnd(3);
                if (pm_fright ? (dist > best_val) : (dist < best_val)) {
                    best_val = dist; best_d = d;
                }
            }
            if (best_d < 0) { pm_g[i].dx = -pm_g[i].dx; pm_g[i].dy = -pm_g[i].dy; }
            else { pm_g[i].dx = dirs[best_d][0]; pm_g[i].dy = dirs[best_d][1]; }
            if (pm_passable(pm_g[i].x + pm_g[i].dx, pm_g[i].y + pm_g[i].dy)) {
                pm_g[i].x = (pm_g[i].x + pm_g[i].dx + PM_W) % PM_W;
                pm_g[i].y += pm_g[i].dy;
            }
        }
    }
    for (int i = 0; i < 4; i++) {
        if (pm_g[i].x == pm_x && pm_g[i].y == pm_y) {
            if (pm_fright > 0) {
                score += 150;
                pm_g[i].x = 9; pm_g[i].y = 7;
                sound(960, 80);
            } else {
                pm_lives--;
                statline("LIVES", pm_lives);
                sound(180, 180);
                if (pm_lives <= 0) { finish(0); return; }
                pm_reset_pos();
                return;
            }
        }
    }
}
static void pm_draw(void) {
    int ox = X + 9, oy = Y + 17;
    for (int y = 0; y < PM_H; y++) {
        for (int x = 0; x < PM_W; x++) {
            int px = ox + x * 10, py = oy + y * 10;
            char c = pm_map[y][x];
            if (c == '#') {
                rect(px, py, 10, 10, 0x1b3a6b);
                frame(px, py, 10, 10, BLUE);
            } else if (c == '.') {
                rect(px + 4, py + 4, 2, 2, WHITE);
            } else if (c == 'O') {
                disk(px + 5, py + 5, (ticks / 8) % 2 ? 3 : 2, GOLD);
            }
        }
    }
    int px = ox + pm_x * 10 + 5, py = oy + pm_y * 10 + 5;
    disk(px, py, 4, GOLD);
    if ((ticks / 6) % 2) rect(px + pm_dx * 2 - 1, py + pm_dy * 2 - 1, 3, 3, INK);
    for (int i = 0; i < 4; i++) {
        int gx = ox + pm_g[i].x * 10 + 5, gy = oy + pm_g[i].y * 10 + 5;
        int col = pm_fright ? ((pm_fright < 80 && (ticks / 6) % 2) ? WHITE : BLUE) : pm_g[i].color;
        disk(gx, gy - 1, 4, col);
        rect(gx - 4, gy - 1, 9, 5, col);
        pixel(gx - 2, gy - 2, WHITE); pixel(gx + 2, gy - 2, WHITE);
    }
}
const Game pacman = { "CHOMPER", GOLD, { "DPAD MOVE", "O = POWER", "3 LEVELS" }, pm_start, pm_tick, pm_draw, NULL };

// ============================================================================
// 2. FLUSS-SPRINT (Frogger-Stil)
// ============================================================================
enum { FR_ROWS=12, FR_COLS=13 };
static int fr_x, fr_y, fr_lives, fr_goals[5], fr_done;
typedef struct { int pos, speed, len, gap, color; } FrLane;
static FrLane fr_lane[FR_ROWS];

static void fr_init_lanes(void) {
    memset(fr_lane, 0, sizeof fr_lane);
    // Rows 1..4: river logs (pos in fixed 16th pixels, wrap W*16)
    fr_lane[1] = (FrLane){ 0,  10, 44, 72, ORANGE };
    fr_lane[2] = (FrLane){ 400,-12, 38, 68, GOLD };
    fr_lane[3] = (FrLane){ 800, 14, 48, 76, ORANGE };
    fr_lane[4] = (FrLane){ 200, -9, 42, 66, GOLD };
    // Rows 6..9: road cars
    fr_lane[6] = (FrLane){ 100,-16, 22, 64, RED };
    fr_lane[7] = (FrLane){ 500, 12, 32, 74, PINK };
    fr_lane[8] = (FrLane){ 300,-14, 24, 62, CYAN };
    fr_lane[9] = (FrLane){ 700, 11, 28, 70, LILAC };
}
static void fr_reset(void) { fr_x = 6 * 16 + 8; fr_y = 11; }
static void fr_start(void) {
    fr_lives = 3; fr_done = 0;
    memset(fr_goals, 0, sizeof fr_goals);
    fr_init_lanes();
    fr_reset();
    statline("GOALS", 0);
}
static int fr_on_obj(int row, int px) {
    int period = fr_lane[row].len + fr_lane[row].gap;
    if (period <= 0) return 0;
    int off = ((px - fr_lane[row].pos / 16) % period + period) % period;
    return off < fr_lane[row].len;
}
static void fr_die(void) {
    fr_lives--;
    sound(170, 160);
    if (fr_lives <= 0) { finish(0); return; }
    fr_reset();
}
static void fr_tick(unsigned p, unsigned h) {
    (void)h;
    for (int r = 1; r <= 9; r++) {
        if (fr_lane[r].speed) {
            fr_lane[r].pos += fr_lane[r].speed;
            int lim = (fr_lane[r].len + fr_lane[r].gap) * 16;
            if (fr_lane[r].pos < 0) fr_lane[r].pos += lim;
            if (fr_lane[r].pos >= lim) fr_lane[r].pos -= lim;
        }
    }
    if (p & UP) { if (fr_y > 0) { fr_y--; score += 5; sound(620, 25); } }
    else if (p & DOWN) { if (fr_y < 11) { fr_y++; sound(460, 25); } }
    else if (p & LEFT) { fr_x -= 16; if (fr_x < 8) fr_x = 8; sound(520, 20); }
    else if (p & RIGHT) { fr_x += 16; if (fr_x > W - 8) fr_x = W - 8; sound(520, 20); }

    if (fr_y == 0) {
        int slot = (fr_x - 8) / 40;
        if (slot < 0) slot = 0;
        if (slot > 4) slot = 4;
        if (fr_goals[slot]) { fr_die(); return; }
        fr_goals[slot] = 1; fr_done++; score += 150;
        statline("GOALS", fr_done);
        sound(880, 120);
        if (fr_done >= 5) { finish(1); return; }
        fr_reset();
        return;
    }
    if (fr_y >= 1 && fr_y <= 4) {
        if (!fr_on_obj(fr_y, fr_x)) { fr_die(); return; }
        fr_x += fr_lane[fr_y].speed / 16;
        if (ticks % 2 == 0) fr_x += (fr_lane[fr_y].speed > 0 ? 1 : -1) * ((abs(fr_lane[fr_y].speed) & 15) >= 8);
        if (fr_x < 4 || fr_x > W - 4) { fr_die(); return; }
    } else if (fr_y >= 6 && fr_y <= 9) {
        if (fr_on_obj(fr_y, fr_x - 4) || fr_on_obj(fr_y, fr_x + 4)) { fr_die(); return; }
    }
}
static void fr_draw(void) {
    int oy = Y + 8, rh = 14;
    // Goal bank
    rect(X, oy, W, rh, 0x16422d);
    for (int i = 0; i < 5; i++) {
        int gx = X + 12 + i * 40;
        rect(gx, oy + 2, 24, rh - 4, fr_goals[i] ? MINT : NIGHT);
        if (fr_goals[i]) disk(gx + 12, oy + 7, 4, LIME);
    }
    // River
    rect(X, oy + rh, W, rh * 4, 0x123864);
    // Safe banks
    rect(X, oy + rh * 5, W, rh, 0x203b32);
    rect(X, oy + rh * 10, W, rh * 2, 0x203b32);
    // Road
    rect(X, oy + rh * 6, W, rh * 4, 0x222836);
    for (int r = 7; r <= 9; r++)
        for (int x = 4; x < W; x += 16) rect(X + x, oy + r * rh, 8, 1, GRID);

    for (int r = 1; r <= 9; r++) {
        if (!fr_lane[r].speed) continue;
        int period = fr_lane[r].len + fr_lane[r].gap;
        int base = (fr_lane[r].pos / 16) % period;
        for (int x = base - period; x < W; x += period) {
            rect(X + x, oy + r * rh + 2, fr_lane[r].len, rh - 4, fr_lane[r].color);
            if (r >= 6) rect(X + x + 3, oy + r * rh + 4, 4, rh - 8, WHITE);
        }
    }
    int fx = X + fr_x, fy = oy + fr_y * rh + 7;
    disk(fx, fy, 5, LIME);
    pixel(fx - 2, fy - 2, NIGHT); pixel(fx + 2, fy - 2, NIGHT);
    for (int i = 0; i < fr_lives; i++) disk(X + 8 + i * 10, oy + rh * 11 + 8, 3, MINT);
}
const Game frogger = { "RIVER RUSH", LIME, { "DPAD HOP", "RIDE LOGS", "5 GOALS TOP" }, fr_start, fr_tick, fr_draw, NULL };

// ============================================================================
// 3. LAGERMEISTER (Sokoban, 12 Level + Undo)
// ============================================================================
enum { SK_N=12, SK_SZ=8, SK_UNDO=32 };
static const char *const sk_lvl[SK_N][SK_SZ] = {
    { "########","#  .   #","#  $   #","#  @   #","#  $   #","#  .   #","#      #","########" },
    { "########","# .  . #","#  $$  #","#  @   #","#      #","#      #","#      #","########" },
    { "########","# .    #","# #$   #","#  @$. #","#  #   #","#      #","#      #","########" },
    { "########","#  .   #","# .#$  #","#  @$  #","#  #   #","#      #","#      #","########" },
    { "########","# . .  #","#  $$# #","#  @ # #","#    # #","#      #","#      #","########" },
    { "########","# .#   #","#  $ . #","# @$ # #","#  #   #","#      #","#      #","########" },
    { "########","# . .  #","# #$$# #","#  @   #","#  ##  #","#      #","#      #","########" },
    { "########","#  ..  #","# #$ # #","# @$   #","#  ##  #","#      #","#      #","########" },
    { "########","# .  . #","# #$ $#","#  @   #","#  #   #","#      #","#      #","########" },
    { "########","#  . . #","# #$$  #","#  @#  #","#   $ .#","#      #","#      #","########" },
    { "########","# .#.  #","#  $$  #","# #@#  #","#  $ . #","#      #","#      #","########" },
    { "########","# . . .#","#  $$$ #","#  @   #","#  ### #","#      #","#      #","########" },
};
static char sk_wall[SK_SZ][SK_SZ], sk_goal[SK_SZ][SK_SZ], sk_box[SK_SZ][SK_SZ];
static int sk_px, sk_py, sk_cur, sk_moves;
static struct { char box[SK_SZ][SK_SZ]; int px, py; } sk_hist[SK_UNDO];
static int sk_hcnt;

static void sk_load(int idx) {
    sk_cur = idx; sk_moves = 0; sk_hcnt = 0;
    memset(sk_wall, 0, sizeof sk_wall);
    memset(sk_goal, 0, sizeof sk_goal);
    memset(sk_box, 0, sizeof sk_box);
    for (int y = 0; y < SK_SZ; y++) {
        for (int x = 0; x < SK_SZ; x++) {
            char c = sk_lvl[idx][y][x];
            if (c == '#') sk_wall[y][x] = 1;
            else if (c == '.') sk_goal[y][x] = 1;
            else if (c == '$') sk_box[y][x] = 1;
            else if (c == '@') { sk_px = x; sk_py = y; }
        }
    }
    statline("LEVEL", idx + 1);
}
static void sk_start(void) { sk_load(0); }
static int sk_solved(void) {
    for (int y = 0; y < SK_SZ; y++)
        for (int x = 0; x < SK_SZ; x++)
            if (sk_goal[y][x] && !sk_box[y][x]) return 0;
    return 1;
}
static void sk_tick(unsigned p, unsigned h) {
    (void)h;
    if (p & ALT) {
        if (sk_hcnt > 0) {
            sk_hcnt--;
            memcpy(sk_box, sk_hist[sk_hcnt].box, sizeof sk_box);
            sk_px = sk_hist[sk_hcnt].px; sk_py = sk_hist[sk_hcnt].py;
            sound(360, 40);
        }
        return;
    }
    if (p & AUX) { sk_load(sk_cur); sound(280, 60); return; }
    int dx = 0, dy = 0;
    if (p & UP) dy = -1;
    else if (p & DOWN) dy = 1;
    else if (p & LEFT) dx = -1;
    else if (p & RIGHT) dx = 1;
    if (!dx && !dy) return;

    int nx = sk_px + dx, ny = sk_py + dy;
    if (nx < 0 || ny < 0 || nx >= SK_SZ || ny >= SK_SZ || sk_wall[ny][nx]) return;
    if (sk_box[ny][nx]) {
        int bx = nx + dx, by = ny + dy;
        if (bx < 0 || by < 0 || bx >= SK_SZ || by >= SK_SZ || sk_wall[by][bx] || sk_box[by][bx]) return;
        if (sk_hcnt < SK_UNDO) {
            memcpy(sk_hist[sk_hcnt].box, sk_box, sizeof sk_box);
            sk_hist[sk_hcnt].px = sk_px; sk_hist[sk_hcnt].py = sk_py;
            sk_hcnt++;
        }
        sk_box[ny][nx] = 0; sk_box[by][bx] = 1;
        sound(540, 35);
    } else {
        if (sk_hcnt < SK_UNDO) {
            memcpy(sk_hist[sk_hcnt].box, sk_box, sizeof sk_box);
            sk_hist[sk_hcnt].px = sk_px; sk_hist[sk_hcnt].py = sk_py;
            sk_hcnt++;
        }
        sound(420, 20);
    }
    sk_px = nx; sk_py = ny; sk_moves++;
    if (sk_solved()) {
        score += 150 + (sk_moves < 40 ? (40 - sk_moves) * 2 : 0);
        sound(880, 120);
        if (sk_cur + 1 >= SK_N) { finish(1); return; }
        sk_load(sk_cur + 1);
    }
}
static void sk_draw(void) {
    int cell = 20, ox = X + (W - SK_SZ * cell) / 2, oy = Y + (H - SK_SZ * cell) / 2;
    for (int y = 0; y < SK_SZ; y++) {
        for (int x = 0; x < SK_SZ; x++) {
            int px = ox + x * cell, py = oy + y * cell;
            if (sk_wall[y][x]) {
                rect(px, py, cell, cell, 0x2b3c58);
                frame(px, py, cell, cell, GRID);
            } else {
                rect(px, py, cell, cell, NIGHT);
                if (sk_goal[y][x]) {
                    frame(px + 4, py + 4, cell - 8, cell - 8, MINT);
                    disk(px + cell / 2, py + cell / 2, 2, MINT);
                }
                if (sk_box[y][x]) {
                    int col = sk_goal[y][x] ? GOLD : ORANGE;
                    rect(px + 2, py + 2, cell - 4, cell - 4, col);
                    frame(px + 2, py + 2, cell - 4, cell - 4, WHITE);
                    line(px + 4, py + 4, px + cell - 5, py + cell - 5, NIGHT);
                }
            }
        }
    }
    int cx = ox + sk_px * cell + cell / 2, cy = oy + sk_py * cell + cell / 2;
    disk(cx, cy, 6, CYAN);
    pixel(cx - 2, cy - 2, NIGHT); pixel(cx + 2, cy - 2, NIGHT);
}
const Game sokoban = { "BOX PUSHER", ORANGE, { "DPAD PUSH", "BACK/7 UNDO", "9 RESTART" }, sk_start, sk_tick, sk_draw, NULL };

// ============================================================================
// 4. TURBO-SPUR (OutRun-Style Retro-Racer)
// ============================================================================
enum { RC_CARS=5 };
static int rc_x, rc_speed, rc_dist, rc_shield, rc_curve, rc_inv;
static struct { int lane, z, color; } rc_cars[RC_CARS];

static void rc_start(void) {
    rc_x = 0; rc_speed = 20; rc_dist = 0; rc_shield = 3; rc_curve = 0; rc_inv = 0;
    static const int cols[RC_CARS] = { CYAN, GOLD, PINK, LIME, LILAC };
    for (int i = 0; i < RC_CARS; i++) {
        rc_cars[i].lane = (i % 3) - 1;
        rc_cars[i].z = 120 + i * 90;
        rc_cars[i].color = cols[i];
    }
    statline("SHIELD", rc_shield);
}
static void rc_tick(unsigned p, unsigned h) {
    (void)p;
    int nitro = (h & ACT) != 0;
    int target = nitro ? 96 : 62;
    if (rc_speed < target) rc_speed += nitro ? 3 : 2;
    else if (rc_speed > target) rc_speed -= 2;

    rc_curve = sin_a((rc_dist / 260) & 15) / 8;
    rc_x -= (rc_curve * rc_speed) / 380;
    if (h & LEFT) rc_x -= 4;
    if (h & RIGHT) rc_x += 4;
    if (rc_x < -95) rc_x = -95;
    if (rc_x > 95) rc_x = 95;
    if (abs(rc_x) > 78 && rc_speed > 36) rc_speed -= 3;

    rc_dist += rc_speed / 8;
    score = rc_dist / 2;
    if (rc_inv > 0) rc_inv--;
    if (nitro && ticks % 8 == 0) sound(260 + rc_speed * 3, 25);

    for (int i = 0; i < RC_CARS; i++) {
        rc_cars[i].z -= (rc_speed - 24) / 6;
        if (rc_cars[i].z <= 0) {
            rc_cars[i].z = 360 + rnd(180);
            rc_cars[i].lane = rnd(3) - 1;
        }
        if (rc_cars[i].z < 24 && rc_cars[i].z > 4 && rc_inv == 0) {
            int car_x = rc_cars[i].lane * 46;
            if (abs(rc_x - car_x) < 26) {
                rc_shield--; rc_speed = 18; rc_inv = HZ;
                statline("SHIELD", rc_shield);
                sound(140, 180);
                if (rc_shield <= 0) { finish(0); return; }
            }
        }
    }
    if (rc_dist >= 3000) { score += rc_shield * 200; finish(1); return; }
}
static void rc_draw(void) {
    int hor = Y + 58;
    // Sky & horizon hills
    rect(X, Y, W, hor - Y, 0x101c38);
    disk(X + 165, Y + 22, 12, ORANGE);
    for (int i = 0; i < W; i += 2) {
        int mh = 8 + ((sin_a(((i / 14) + (rc_dist / 80)) & 15) + 256) * 14) / 512;
        rect(X + i, hor - mh, 2, mh, 0x1d2b4f);
    }
    // Pseudo-3D road scanlines
    for (int sy = hor; sy < Y + H; sy++) {
        int dy = sy - hor + 1;
        int z = (1600) / dy;
        int stripe = ((z + rc_dist) / 14) & 1;
        int grass = stripe ? 0x164a2e : 0x113a24;
        int road = stripe ? 0x2b3344 : 0x242c3b;
        int curb = stripe ? RED : WHITE;
        int half = 12 + (dy * 76) / (Y + H - hor);
        int cx = X + W / 2 - (rc_x * dy) / (Y + H - hor) + (rc_curve * (Y + H - sy) * (Y + H - sy)) / 18000;
        rect(X, sy, W, 1, grass);
        rect(cx - half - 4, sy, 4, 1, curb);
        rect(cx + half, sy, 4, 1, curb);
        rect(cx - half, sy, half * 2, 1, road);
        if (stripe) {
            rect(cx - half / 3, sy, 2, 1, GOLD);
            rect(cx + half / 3, sy, 2, 1, GOLD);
        }
    }
    // Traffic cars (back to front)
    for (int zbin = 360; zbin >= 10; zbin -= 20) {
        for (int i = 0; i < RC_CARS; i++) {
            int z = rc_cars[i].z;
            if (z < zbin - 19 || z > zbin) continue;
            int dy = 1600 / (z + 12);
            if (dy < 4 || hor + dy >= Y + H) continue;
            int half = 12 + (dy * 76) / (Y + H - hor);
            int cx = X + W / 2 - (rc_x * dy) / (Y + H - hor) + (rc_curve * (Y + H - (hor + dy)) * (Y + H - (hor + dy))) / 18000;
            int cw = 4 + (dy * 24) / (Y + H - hor);
            int ch = 3 + (dy * 14) / (Y + H - hor);
            int ex = cx + (rc_cars[i].lane * half * 2) / 3;
            rect(ex - cw / 2, hor + dy - ch, cw, ch, rc_cars[i].color);
            rect(ex - cw / 3, hor + dy - ch + 1, (cw * 2) / 3, ch / 3 + 1, NIGHT);
        }
    }
    // Player car
    if (rc_inv == 0 || (ticks / 4) % 2) {
        int px = X + W / 2, py = Y + H - 22;
        rect(px - 15, py, 30, 14, RED);
        rect(px - 10, py - 5, 20, 6, CYAN);
        rect(px - 17, py + 4, 4, 9, NIGHT);
        rect(px + 13, py + 4, 4, 9, NIGHT);
        rect(px - 11, py + 9, 5, 3, GOLD);
        rect(px + 6, py + 9, 5, 3, GOLD);
    }
}
const Game racer = { "TURBO LANE", RED, { "DPAD STEER", "OK/5 NITRO", "3000M GOAL" }, rc_start, rc_tick, rc_draw, NULL };

// ============================================================================
// 5. RAUMFELS (Asteroids-Stil)
// ============================================================================
enum { AS_ROCKS=18, AS_SHOTS=5 };
static int as_x, as_y, as_vx, as_vy, as_ang, as_lives, as_wave, as_inv, as_cd;
static struct { int x, y, vx, vy, r, active; } as_r[AS_ROCKS];
static struct { int x, y, vx, vy, life; } as_s[AS_SHOTS];

static void as_spawn_wave(int w) {
    as_wave = w;
    memset(as_r, 0, sizeof as_r);
    int cnt = 3 + w;
    if (cnt > 8) cnt = 8;
    for (int i = 0; i < cnt; i++) {
        int side = rnd(4);
        as_r[i].x = (side == 0 ? 12 : side == 1 ? W - 12 : rnd(W)) << 8;
        as_r[i].y = (side == 2 ? 12 : side == 3 ? H - 12 : rnd(H)) << 8;
        int a = rnd(16), spd = 110 + w * 25;
        as_r[i].vx = (cos_a(a) * spd) >> 8;
        as_r[i].vy = (sin_a(a) * spd) >> 8;
        as_r[i].r = 12;
        as_r[i].active = 1;
    }
    statline("WAVE", w);
}
static void as_start(void) {
    as_x = (W / 2) << 8; as_y = (H / 2) << 8;
    as_vx = as_vy = 0; as_ang = 12; as_lives = 3; as_inv = HZ; as_cd = 0;
    memset(as_s, 0, sizeof as_s);
    as_spawn_wave(1);
}
static int as_wrap(int v, int lim) {
    int L = lim << 8;
    if (v < 0) v += L;
    if (v >= L) v -= L;
    return v;
}
static void as_tick(unsigned p, unsigned h) {
    if ((p & LEFT) || ((h & LEFT) && ticks % 4 == 0)) as_ang = (as_ang + 15) & 15;
    if ((p & RIGHT) || ((h & RIGHT) && ticks % 4 == 0)) as_ang = (as_ang + 1) & 15;
    if (h & UP) {
        as_vx += cos_a(as_ang) / 14;
        as_vy += sin_a(as_ang) / 14;
        if (ticks % 6 == 0) sound(180, 18);
    }
    if (p & ALT) {
        as_x = (16 + rnd(W - 32)) << 8;
        as_y = (16 + rnd(H - 32)) << 8;
        as_vx = as_vy = 0; as_inv = 25;
        sound(740, 60);
    }
    as_vx = (as_vx * 98) / 100;
    as_vy = (as_vy * 98) / 100;
    as_x = as_wrap(as_x + as_vx, W);
    as_y = as_wrap(as_y + as_vy, H);
    if (as_inv > 0) as_inv--;
    if (as_cd > 0) as_cd--;

    if (((p & ACT) || (h & ACT)) && as_cd == 0) {
        for (int i = 0; i < AS_SHOTS; i++) {
            if (!as_s[i].life) {
                as_s[i].x = as_x; as_s[i].y = as_y;
                as_s[i].vx = (cos_a(as_ang) * 760) >> 8;
                as_s[i].vy = (sin_a(as_ang) * 760) >> 8;
                as_s[i].life = 38;
                as_cd = 9;
                sound(860, 28);
                break;
            }
        }
    }
    for (int i = 0; i < AS_SHOTS; i++) {
        if (!as_s[i].life) continue;
        as_s[i].life--;
        as_s[i].x = as_wrap(as_s[i].x + as_s[i].vx, W);
        as_s[i].y = as_wrap(as_s[i].y + as_s[i].vy, H);
    }
    int alive = 0;
    for (int i = 0; i < AS_ROCKS; i++) {
        if (!as_r[i].active) continue;
        alive++;
        as_r[i].x = as_wrap(as_r[i].x + as_r[i].vx, W);
        as_r[i].y = as_wrap(as_r[i].y + as_r[i].vy, H);
        int rx = as_r[i].x >> 8, ry = as_r[i].y >> 8, rr = as_r[i].r;

        for (int s = 0; s < AS_SHOTS; s++) {
            if (!as_s[s].life) continue;
            int dx = (as_s[s].x >> 8) - rx, dy = (as_s[s].y >> 8) - ry;
            if (dx * dx + dy * dy <= (rr + 2) * (rr + 2)) {
                as_s[s].life = 0;
                as_r[i].active = 0;
                score += rr >= 10 ? 40 : (rr >= 7 ? 70 : 100);
                sound(320, 50);
                if (rr > 6) {
                    int spawned = 0;
                    for (int k = 0; k < AS_ROCKS && spawned < 2; k++) {
                        if (!as_r[k].active) {
                            as_r[k].active = 1;
                            as_r[k].x = as_r[i].x; as_r[k].y = as_r[i].y;
                            int a = rnd(16), spd = 190 + as_wave * 25;
                            as_r[k].vx = (cos_a(a) * spd) >> 8;
                            as_r[k].vy = (sin_a(a) * spd) >> 8;
                            as_r[k].r = rr - 4;
                            spawned++;
                        }
                    }
                }
                break;
            }
        }
        if (as_r[i].active && as_inv == 0) {
            int dx = (as_x >> 8) - rx, dy = (as_y >> 8) - ry;
            if (dx * dx + dy * dy <= (rr + 4) * (rr + 4)) {
                as_lives--;
                sound(140, 180);
                if (as_lives <= 0) { finish(0); return; }
                as_x = (W / 2) << 8; as_y = (H / 2) << 8;
                as_vx = as_vy = 0; as_inv = HZ * 2;
            }
        }
    }
    if (alive == 0) {
        score += 200;
        if (as_wave >= 4) { finish(1); return; }
        as_spawn_wave(as_wave + 1);
    }
}
static void as_draw(void) {
    for (int i = 0; i < AS_ROCKS; i++) {
        if (!as_r[i].active) continue;
        int rx = X + (as_r[i].x >> 8), ry = Y + (as_r[i].y >> 8), rr = as_r[i].r;
        disk(rx, ry, rr, 0x3b4963);
        disk(rx - rr / 3, ry - rr / 3, rr / 3 + 1, DIM);
    }
    for (int i = 0; i < AS_SHOTS; i++) {
        if (as_s[i].life) disk(X + (as_s[i].x >> 8), Y + (as_s[i].y >> 8), 2, GOLD);
    }
    if (as_inv == 0 || (ticks / 4) % 2) {
        int sx = X + (as_x >> 8), sy = Y + (as_y >> 8);
        int nx = sx + (cos_a(as_ang) * 8) / 256, ny = sy + (sin_a(as_ang) * 8) / 256;
        int lx = sx + (cos_a((as_ang + 6) & 15) * 6) / 256, ly = sy + (sin_a((as_ang + 6) & 15) * 6) / 256;
        int rx = sx + (cos_a((as_ang + 10) & 15) * 6) / 256, ry = sy + (sin_a((as_ang + 10) & 15) * 6) / 256;
        line(nx, ny, lx, ly, WHITE);
        line(nx, ny, rx, ry, WHITE);
        line(lx, ly, rx, ry, CYAN);
    }
    for (int i = 0; i < as_lives; i++) disk(X + 8 + i * 9, Y + 8, 2, CYAN);
}
const Game asteroids = { "ASTRO ROCK", CYAN, { "DPAD FLY", "OK/5 FIRE", "BACK/7 WARP" }, as_start, as_tick, as_draw, NULL };

#ifdef TEST
void test_classics(void) {
    pm_start(); assert(pm_dots > 50 && pm_lives == 3);
    fr_start(); assert(fr_y == 11 && fr_lives == 3);
    sk_start(); assert(!sk_solved());
    // Solve Sokoban level 0: push bottom box down, then top box up
    sk_tick(DOWN, 0); sk_tick(UP, 0); sk_tick(UP, 0);
    assert(sk_cur == 1);
    rc_start(); assert(rc_shield == 3);
    as_start(); assert(as_wave == 1 && as_lives == 3);
}
#endif
