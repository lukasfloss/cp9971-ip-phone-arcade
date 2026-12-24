#include "arcade.h"
#ifdef TEST
#include <assert.h>
#endif

// ============================================================================
// 6. MINI-SCHACH (8x8 Schach gegen native 2-Ply Alpha-Beta CPU)
// ============================================================================
// Positive = White (player), Negative = Black (CPU)
// 1=P, 2=N, 3=B, 4=R, 5=Q, 6=K
static int8_t ch_b[8][8];
static int ch_cx, ch_cy, ch_sx, ch_sy, ch_cpu_wait, ch_moves;
static const int ch_val[7] = { 0, 100, 320, 330, 500, 900, 10000 };

static void ch_start(void) {
    static const int8_t back[8] = { 4, 2, 3, 5, 6, 3, 2, 4 };
    memset(ch_b, 0, sizeof ch_b);
    for (int x = 0; x < 8; x++) {
        ch_b[0][x] = -back[x]; ch_b[1][x] = -1;
        ch_b[6][x] =  1;       ch_b[7][x] =  back[x];
    }
    ch_cx = 4; ch_cy = 6; ch_sx = -1; ch_sy = -1; ch_cpu_wait = 0; ch_moves = 0;
    statline("MOVES", 0);
}
static int ch_legal_dest(int fx, int fy, int tx, int ty) {
    if (tx < 0 || ty < 0 || tx >= 8 || ty >= 8 || (fx == tx && fy == ty)) return 0;
    int p = ch_b[fy][fx], dst = ch_b[ty][tx];
    if (p == 0 || (p > 0 && dst > 0) || (p < 0 && dst < 0)) return 0;
    int ap = p > 0 ? p : -p, dx = tx - fx, dy = ty - fy, adx = abs(dx), ady = abs(dy);
    if (ap == 1) {
        int dir = p > 0 ? -1 : 1;
        if (dx == 0 && dst == 0) {
            if (dy == dir) return 1;
            if (dy == 2 * dir && ((p > 0 && fy == 6) || (p < 0 && fy == 1)) && ch_b[fy + dir][fx] == 0) return 1;
        }
        if (adx == 1 && dy == dir && dst != 0) return 1;
        return 0;
    }
    if (ap == 2) return (adx == 1 && ady == 2) || (adx == 2 && ady == 1);
    if (ap == 6) return adx <= 1 && ady <= 1;
    if (ap == 3 && adx != ady) return 0;
    if (ap == 4 && dx != 0 && dy != 0) return 0;
    if (ap == 5 && dx != 0 && dy != 0 && adx != ady) return 0;
    int sx = dx ? (dx > 0 ? 1 : -1) : 0, sy = dy ? (dy > 0 ? 1 : -1) : 0;
    for (int x = fx + sx, y = fy + sy; x != tx || y != ty; x += sx, y += sy)
        if (ch_b[y][x] != 0) return 0;
    return 1;
}
static int ch_eval(void) {
    int s = 0;
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            int p = ch_b[y][x];
            if (!p) continue;
            int ap = p > 0 ? p : -p;
            int center = (x >= 2 && x <= 5 && y >= 2 && y <= 5) ? 12 : 0;
            int v = ch_val[ap] + center;
            s += p < 0 ? v : -v; // positive favors Black (CPU)
        }
    }
    return s;
}
static int ch_has_king(int side) {
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            if (ch_b[y][x] == side * 6) return 1;
    return 0;
}
static void ch_cpu_move(void) {
    int best_sc = -999999, bfx = -1, bfy = -1, btx = -1, bty = -1;
    for (int fy = 0; fy < 8; fy++) for (int fx = 0; fx < 8; fx++) {
        if (ch_b[fy][fx] >= 0) continue;
        for (int ty = 0; ty < 8; ty++) for (int tx = 0; tx < 8; tx++) {
            if (!ch_legal_dest(fx, fy, tx, ty)) continue;
            int8_t sav_f = ch_b[fy][fx], sav_t = ch_b[ty][tx];
            ch_b[ty][tx] = (sav_f == -1 && ty == 7) ? -5 : sav_f;
            ch_b[fy][fx] = 0;
            // 1-ply white counter-best (fast minimax)
            int worst = 999999;
            if (!ch_has_king(1)) {
                worst = 90000;
            } else {
                for (int wy = 0; wy < 8; wy++) for (int wx = 0; wx < 8; wx++) {
                    if (ch_b[wy][wx] <= 0) continue;
                    for (int ny = 0; ny < 8; ny++) for (int nx = 0; nx < 8; nx++) {
                        if (!ch_legal_dest(wx, wy, nx, ny)) continue;
                        int8_t wf = ch_b[wy][wx], wt = ch_b[ny][nx];
                        ch_b[ny][nx] = (wf == 1 && ny == 0) ? 5 : wf;
                        ch_b[wy][wx] = 0;
                        int ev = ch_eval();
                        ch_b[wy][wx] = wf; ch_b[ny][nx] = wt;
                        if (ev < worst) worst = ev;
                        if (worst <= best_sc) goto prune;
                    }
                }
            }
        prune:
            ch_b[fy][fx] = sav_f; ch_b[ty][tx] = sav_t;
            int jitter = rnd(5);
            if (worst + jitter > best_sc) {
                best_sc = worst + jitter; bfx = fx; bfy = fy; btx = tx; bty = ty;
            }
        }
    }
    if (bfx < 0) { score += 500; finish(1); return; }
    int8_t mv = ch_b[bfy][bfx];
    ch_b[bty][btx] = (mv == -1 && bty == 7) ? -5 : mv;
    ch_b[bfy][bfx] = 0;
    sound(340, 50);
    if (!ch_has_king(1)) { finish(0); return; }
}
static void ch_tick(unsigned p, unsigned h) {
    (void)h;
    if (ch_cpu_wait > 0) {
        ch_cpu_wait--;
        if (ch_cpu_wait == 0) ch_cpu_move();
        return;
    }
    if (p & UP) ch_cy = (ch_cy + 7) & 7;
    else if (p & DOWN) ch_cy = (ch_cy + 1) & 7;
    else if (p & LEFT) ch_cx = (ch_cx + 7) & 7;
    else if (p & RIGHT) ch_cx = (ch_cx + 1) & 7;
    else if (p & ALT) { ch_sx = ch_sy = -1; sound(280, 25); }
    else if (p & ACT) {
        if (ch_sx < 0) {
            if (ch_b[ch_cy][ch_cx] > 0) { ch_sx = ch_cx; ch_sy = ch_cy; sound(540, 30); }
        } else if (ch_sx == ch_cx && ch_sy == ch_cy) {
            ch_sx = ch_sy = -1; sound(320, 25);
        } else if (ch_legal_dest(ch_sx, ch_sy, ch_cx, ch_cy)) {
            int cap = ch_b[ch_cy][ch_cx];
            if (cap < 0) score += ch_val[-cap] / 4;
            int8_t mv = ch_b[ch_sy][ch_sx];
            ch_b[ch_cy][ch_cx] = (mv == 1 && ch_cy == 0) ? 5 : mv;
            ch_b[ch_sy][ch_sx] = 0;
            ch_sx = ch_sy = -1;
            ch_moves++; statline("MOVES", ch_moves);
            sound(680, 45);
            if (!ch_has_king(-1)) { score += 500; finish(1); return; }
            ch_cpu_wait = 12;
        } else if (ch_b[ch_cy][ch_cx] > 0) {
            ch_sx = ch_cx; ch_sy = ch_cy; sound(540, 30);
        }
    }
}
static void ch_draw(void) {
    static const char *const sym[7] = { "", "P", "N", "B", "R", "Q", "K" };
    int cell = 22, ox = X + (W - 8 * cell) / 2, oy = Y + (H - 8 * cell) / 2;
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            int px = ox + x * cell, py = oy + y * cell;
            int bg = (x + y) % 2 ? 0x243652 : 0x3b5276;
            if (ch_sx == x && ch_sy == y) bg = 0x1b5a52;
            rect(px, py, cell, cell, bg);
            if (ch_sx >= 0 && ch_legal_dest(ch_sx, ch_sy, x, y)) {
                if (ch_b[y][x] < 0) frame(px + 1, py + 1, cell - 2, cell - 2, RED);
                else disk(px + cell / 2, py + cell / 2, 3, MINT);
            }
            int p = ch_b[y][x];
            if (p) {
                int ap = p > 0 ? p : -p;
                int pc = p > 0 ? WHITE : GOLD;
                int ring = p > 0 ? NIGHT : 0x4a2511;
                disk(px + cell / 2, py + cell / 2, 8, ring);
                center(px + cell / 2, py + cell / 2 - 3, sym[ap], 1, pc);
            }
        }
    }
    frame(ox + ch_cx * cell, oy + ch_cy * cell, cell, cell, CYAN);
    frame(ox + ch_cx * cell + 1, oy + ch_cy * cell + 1, cell - 2, cell - 2, CYAN);
}
static void ch_touch(int tx, int ty) {
    if (ch_cpu_wait > 0) return;
    int cell = 22, ox = X + (W - 8 * cell) / 2, oy = Y + (H - 8 * cell) / 2;
    if (tx < ox || ty < oy || tx >= ox + 8 * cell || ty >= oy + 8 * cell) return;
    ch_cx = (tx - ox) / cell;
    ch_cy = (ty - oy) / cell;
    ch_tick(ACT, 0);
}
const Game chess = { "MINI CHESS", WHITE, { "DPAD / TOUCH", "OK PICK/MOVE", "BACK/7 CANCEL" }, ch_start, ch_tick, ch_draw, ch_touch };

// ============================================================================
// 7. CABLE CHAOS (Homelab Net-Puzzle, 6x6 garantierter Spanning-Tree)
// ============================================================================
enum { CC_SZ=6 };
// Bitmask: 1=N, 2=E, 4=S, 8=W
static uint8_t cc_tile[CC_SZ][CC_SZ], cc_lit[CC_SZ][CC_SZ];
static int cc_cx, cc_cy, cc_lvl, cc_rot;

static uint8_t cc_turn(uint8_t m) {
    return (uint8_t)(((m & 1) << 1) | ((m & 2) << 1) | ((m & 4) << 1) | ((m & 8) >> 3));
}
static int cc_recalc(void) {
    memset(cc_lit, 0, sizeof cc_lit);
    int qx[36], qy[36], qh = 0, qt = 0;
    qx[qt] = CC_SZ / 2; qy[qt] = CC_SZ / 2; qt++;
    cc_lit[CC_SZ / 2][CC_SZ / 2] = 1;
    static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
    static const uint8_t opp[4] = { 4, 8, 1, 2 };
    while (qh < qt) {
        int x = qx[qh], y = qy[qh]; qh++;
        for (int d = 0; d < 4; d++) {
            if (!(cc_tile[y][x] & (1u << d))) continue;
            int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || ny < 0 || nx >= CC_SZ || ny >= CC_SZ) continue;
            if (!cc_lit[ny][nx] && (cc_tile[ny][nx] & opp[d])) {
                cc_lit[ny][nx] = 1;
                qx[qt] = nx; qy[qt] = ny; qt++;
            }
        }
    }
    return qt;
}
static void cc_gen(int lvl) {
    cc_lvl = lvl; cc_rot = 0;
    memset(cc_tile, 0, sizeof cc_tile);
    uint8_t vis[CC_SZ][CC_SZ]; memset(vis, 0, sizeof vis);
    int sx[36], sy[36], cnt = 1;
    sx[0] = CC_SZ / 2; sy[0] = CC_SZ / 2; vis[CC_SZ / 2][CC_SZ / 2] = 1;
    static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
    static const uint8_t opp[4] = { 4, 8, 1, 2 };
    while (cnt < CC_SZ * CC_SZ) {
        int pick = rnd(cnt), x = sx[pick], y = sy[pick];
        int cand[4], nc = 0;
        for (int d = 0; d < 4; d++) {
            int nx = x + dx[d], ny = y + dy[d];
            if (nx >= 0 && ny >= 0 && nx < CC_SZ && ny < CC_SZ && !vis[ny][nx]) cand[nc++] = d;
        }
        if (!nc) continue;
        int d = cand[rnd(nc)], nx = x + dx[d], ny = y + dy[d];
        cc_tile[y][x] |= (uint8_t)(1u << d);
        cc_tile[ny][nx] |= opp[d];
        vis[ny][nx] = 1;
        sx[cnt] = nx; sy[cnt] = ny; cnt++;
    }
    // Scramble rotations
    for (int y = 0; y < CC_SZ; y++)
        for (int x = 0; x < CC_SZ; x++)
            for (int r = rnd(4); r > 0; r--) cc_tile[y][x] = cc_turn(cc_tile[y][x]);
    if (cc_recalc() == CC_SZ * CC_SZ) cc_tile[0][0] = cc_turn(cc_tile[0][0]);
    cc_recalc();
    cc_cx = CC_SZ / 2; cc_cy = CC_SZ / 2;
    statline("SWITCH", lvl);
}
static void cc_start(void) { cc_gen(1); }
static void cc_tick(unsigned p, unsigned h) {
    (void)h;
    if (p & UP) cc_cy = (cc_cy + CC_SZ - 1) % CC_SZ;
    else if (p & DOWN) cc_cy = (cc_cy + 1) % CC_SZ;
    else if (p & LEFT) cc_cx = (cc_cx + CC_SZ - 1) % CC_SZ;
    else if (p & RIGHT) cc_cx = (cc_cx + 1) % CC_SZ;
    else if (p & ACT) {
        cc_tile[cc_cy][cc_cx] = cc_turn(cc_tile[cc_cy][cc_cx]);
        cc_rot++;
        int linked = cc_recalc();
        sound(420 + linked * 10, 30);
        if (linked == CC_SZ * CC_SZ) {
            score += 200 + (cc_rot < 50 ? (50 - cc_rot) * 3 : 0);
            sound(900, 120);
            if (cc_lvl >= 6) { finish(1); return; }
            cc_gen(cc_lvl + 1);
        }
    }
}
static void cc_draw(void) {
    int cell = 28, ox = X + (W - CC_SZ * cell) / 2, oy = Y + (H - CC_SZ * cell) / 2;
    for (int y = 0; y < CC_SZ; y++) {
        for (int x = 0; x < CC_SZ; x++) {
            int px = ox + x * cell, py = oy + y * cell, cx = px + cell / 2, cy = py + cell / 2;
            rect(px + 1, py + 1, cell - 2, cell - 2, NIGHT);
            uint8_t m = cc_tile[y][x];
            int col = cc_lit[y][x] ? MINT : DIM;
            if (m & 1) rect(cx - 2, py + 1, 4, cell / 2, col);
            if (m & 2) rect(cx - 1, cy - 2, cell / 2, 4, col);
            if (m & 4) rect(cx - 2, cy - 1, 4, cell / 2, col);
            if (m & 8) rect(px + 1, cy - 2, cell / 2, 4, col);
            if (x == CC_SZ / 2 && y == CC_SZ / 2) {
                rect(cx - 6, cy - 6, 12, 12, GOLD);
                rect(cx - 3, cy - 3, 6, 6, NIGHT);
            } else if ((m & (m - 1)) == 0) {
                // Endpoint server
                rect(cx - 5, cy - 5, 10, 10, cc_lit[y][x] ? CYAN : PANEL);
                frame(cx - 5, cy - 5, 10, 10, col);
            } else {
                disk(cx, cy, 3, col);
            }
        }
    }
    frame(ox + cc_cx * cell, oy + cc_cy * cell, cell, cell, GOLD);
    frame(ox + cc_cx * cell + 1, oy + cc_cy * cell + 1, cell - 2, cell - 2, GOLD);
}
static void cc_touch(int tx, int ty) {
    int cell = 28, ox = X + (W - CC_SZ * cell) / 2, oy = Y + (H - CC_SZ * cell) / 2;
    if (tx < ox || ty < oy || tx >= ox + CC_SZ * cell || ty >= oy + CC_SZ * cell) return;
    cc_cx = (tx - ox) / cell;
    cc_cy = (ty - oy) / cell;
    cc_tick(ACT, 0);
}
const Game cables = { "CABLE CHAOS", CYAN, { "DPAD / TOUCH", "OK ROTATE", "LINK SWITCH" }, cc_start, cc_tick, cc_draw, cc_touch };

// ============================================================================
// 8. PACKET LOSS (Homelab: Datenpaket durch Firewalls & Switches zum Gateway)
// ============================================================================
enum { PL_W=16, PL_H=12, PL_FW=6 };
static int pl_x, pl_y, pl_ttl, pl_lvl, pl_got, pl_need;
static struct { int x, y, dx, dy, minv, maxv, horiz; } pl_fw[PL_FW];
static struct { int x, y, taken; } pl_cp[4];

static void pl_load(int lvl) {
    pl_lvl = lvl; pl_x = 12; pl_y = H / 2; pl_ttl = HZ * (24 - lvl); pl_got = 0; pl_need = 3;
    for (int i = 0; i < pl_need; i++) {
        pl_cp[i].x = 50 + i * 48;
        pl_cp[i].y = 26 + ((i + lvl) % 3) * 60;
        pl_cp[i].taken = 0;
    }
    int nfw = 2 + lvl;
    if (nfw > PL_FW) nfw = PL_FW;
    for (int i = 0; i < PL_FW; i++) {
        pl_fw[i].horiz = i % 2;
        if (i < nfw) {
            if (pl_fw[i].horiz) {
                pl_fw[i].x = 40 + (i * 30) % 120; pl_fw[i].y = 24 + i * 26;
                pl_fw[i].dx = (i % 4 == 1 ? 1 : -1) * (1 + lvl / 2); pl_fw[i].dy = 0;
                pl_fw[i].minv = 26; pl_fw[i].maxv = W - 26;
            } else {
                pl_fw[i].x = 42 + i * 28; pl_fw[i].y = 20 + (i * 29) % 120;
                pl_fw[i].dx = 0; pl_fw[i].dy = (i % 4 == 0 ? 1 : -1) * (1 + lvl / 2);
                pl_fw[i].minv = 14; pl_fw[i].maxv = H - 14;
            }
        } else {
            pl_fw[i].dx = pl_fw[i].dy = 0; pl_fw[i].x = -50;
        }
    }
    statline("TTL SEK", pl_ttl / HZ);
}
static void pl_start(void) { pl_load(1); }
static void pl_tick(unsigned p, unsigned h) {
    (void)p;
    int spd = 2;
    if (h & UP) pl_y -= spd;
    if (h & DOWN) pl_y += spd;
    if (h & LEFT) pl_x -= spd;
    if (h & RIGHT) pl_x += spd;
    if (pl_x < 6) pl_x = 6;
    if (pl_x > W - 6) pl_x = W - 6;
    if (pl_y < 6) pl_y = 6;
    if (pl_y > H - 6) pl_y = H - 6;

    pl_ttl--;
    if (pl_ttl % HZ == 0) statline("TTL SEK", pl_ttl / HZ);
    if (pl_ttl <= 0) { finish(0); return; }

    for (int i = 0; i < pl_need; i++) {
        if (!pl_cp[i].taken && abs(pl_x - pl_cp[i].x) < 10 && abs(pl_y - pl_cp[i].y) < 10) {
            pl_cp[i].taken = 1; pl_got++; score += 80;
            sound(760, 60);
        }
    }
    for (int i = 0; i < PL_FW; i++) {
        if (pl_fw[i].x < 0) continue;
        pl_fw[i].x += pl_fw[i].dx; pl_fw[i].y += pl_fw[i].dy;
        if (pl_fw[i].horiz) {
            if (pl_fw[i].x < pl_fw[i].minv || pl_fw[i].x > pl_fw[i].maxv) pl_fw[i].dx = -pl_fw[i].dx;
            if (abs(pl_x - pl_fw[i].x) < 15 && abs(pl_y - pl_fw[i].y) < 6) {
                pl_x = 12; pl_y = H / 2; pl_ttl -= HZ * 2; sound(160, 140);
                if (pl_ttl <= 0) { finish(0); return; }
            }
        } else {
            if (pl_fw[i].y < pl_fw[i].minv || pl_fw[i].y > pl_fw[i].maxv) pl_fw[i].dy = -pl_fw[i].dy;
            if (abs(pl_x - pl_fw[i].x) < 6 && abs(pl_y - pl_fw[i].y) < 15) {
                pl_x = 12; pl_y = H / 2; pl_ttl -= HZ * 2; sound(160, 140);
                if (pl_ttl <= 0) { finish(0); return; }
            }
        }
    }
    // Gateway on right side
    if (pl_got == pl_need && pl_x >= W - 18 && abs(pl_y - H / 2) < 16) {
        score += 150 + (pl_ttl / HZ) * 10;
        sound(940, 120);
        if (pl_lvl >= 5) { finish(1); return; }
        pl_load(pl_lvl + 1);
    }
}
static void pl_draw(void) {
    // Background circuit grid
    for (int gx = 16; gx < W; gx += 24) line(X + gx, Y, X + gx, Y + H - 1, 0x15253e);
    for (int gy = 16; gy < H; gy += 24) line(X, Y + gy, X + W - 1, Y + gy, 0x15253e);
    // Gateway
    int gw = pl_got == pl_need ? MINT : GRID;
    rect(X + W - 18, Y + H / 2 - 14, 14, 28, gw);
    center(X + W - 11, Y + H / 2 - 3, "GW", 1, NIGHT);
    // Switch checkpoints
    for (int i = 0; i < pl_need; i++) {
        if (!pl_cp[i].taken) {
            rect(X + pl_cp[i].x - 6, Y + pl_cp[i].y - 6, 12, 12, GOLD);
            rect(X + pl_cp[i].x - 3, Y + pl_cp[i].y - 3, 6, 6, NIGHT);
        }
    }
    // Firewall bars
    for (int i = 0; i < PL_FW; i++) {
        if (pl_fw[i].x < 0) continue;
        if (pl_fw[i].horiz) rect(X + pl_fw[i].x - 13, Y + pl_fw[i].y - 3, 26, 6, RED);
        else rect(X + pl_fw[i].x - 3, Y + pl_fw[i].y - 13, 6, 26, RED);
    }
    // Data packet
    rect(X + pl_x - 5, Y + pl_y - 4, 10, 8, PINK);
    frame(X + pl_x - 5, Y + pl_y - 4, 10, 8, WHITE);
}
const Game pktloss = { "PACKET LOSS", PINK, { "DPAD ROUTE", "3 SWITCHES", "REACH GW" }, pl_start, pl_tick, pl_draw, NULL };

// ============================================================================
// 9. HELPDESK (Homelab: 9 Server-Racks auf Ziffern 1-9 retten)
// ============================================================================
static const char *const hd_err[9] = {
    "DHCP", "BGP", "VLAN", "DNS", "POE", "SSH", "NFS", "UPS", "FAN"
};
static int hd_sla[9], hd_max[9], hd_lives, hd_solved, hd_cd;

static void hd_start(void) {
    memset(hd_sla, 0, sizeof hd_sla);
    memset(hd_max, 0, sizeof hd_max);
    hd_lives = 3; hd_solved = 0; hd_cd = 25;
    statline("TICKETS", 0);
}
static void hd_press_rack(int i) {
    if (i < 0 || i >= 9) return;
    if (hd_sla[i] > 0) {
        score += 40 + (hd_sla[i] * 40) / (hd_max[i] ? hd_max[i] : 1);
        hd_sla[i] = 0; hd_solved++;
        statline("TICKETS", hd_solved);
        sound(600 + i * 45, 50);
        if (hd_solved >= 30) { score += hd_lives * 150; finish(1); }
    } else {
        if (score >= 15) score -= 15;
        sound(180, 60);
    }
}
static void hd_tick(unsigned p, unsigned h) {
    (void)h;
    hd_cd--;
    if (hd_cd <= 0) {
        int free_slots[9], nf = 0;
        for (int i = 0; i < 9; i++) if (hd_sla[i] == 0) free_slots[nf++] = i;
        if (nf > 0) {
            int s = free_slots[rnd(nf)];
            int dur = HZ * 4 - hd_solved * 4;
            if (dur < 80) dur = 80;
            hd_sla[s] = dur; hd_max[s] = dur;
            dual(440, 480, 70);
        }
        hd_cd = 65 - hd_solved;
        if (hd_cd < 22) hd_cd = 22;
    }
    // Check keypad 1..9 (bits 1..9 in p)
    for (int i = 0; i < 9; i++) {
        if (p & (2u << i)) {
            hd_press_rack(i);
            if (hd_solved >= 30) return;
        }
    }
    for (int i = 0; i < 9; i++) {
        if (hd_sla[i] > 0) {
            hd_sla[i]--;
            if (hd_sla[i] == 0) {
                hd_lives--;
                sound(140, 180);
                if (hd_lives <= 0) { finish(0); return; }
            }
        }
    }
}
static void hd_draw(void) {
    int cw = 64, ch = 52, ox = X + 8, oy = Y + 14;
    for (int i = 0; i < 9; i++) {
        int gx = ox + (i % 3) * cw, gy = oy + (i / 3) * ch;
        int active = hd_sla[i] > 0;
        int urgent = active && hd_sla[i] < hd_max[i] / 3;
        int bg = active ? (urgent && (ticks / 5) % 2 ? RED : 0x56232d) : PANEL;
        rect(gx, gy, cw - 6, ch - 6, bg);
        frame(gx, gy, cw - 6, ch - 6, active ? ORANGE : GRID);
        char num[2] = { (char)('1' + i), 0 };
        label(gx + 4, gy + 4, num, 1, active ? WHITE : DIM);
        center(gx + (cw - 6) / 2, gy + 16, hd_err[i], 1, active ? GOLD : DIM);
        if (active) {
            int bw = ((cw - 14) * hd_sla[i]) / (hd_max[i] ? hd_max[i] : 1);
            rect(gx + 4, gy + 32, cw - 14, 6, NIGHT);
            rect(gx + 4, gy + 32, bw, 6, urgent ? RED : MINT);
        } else {
            center(gx + (cw - 6) / 2, gy + 31, "OK", 1, MINT);
        }
    }
    for (int i = 0; i < hd_lives; i++) disk(X + 12 + i * 11, Y + 6, 3, MINT);
}
static void hd_touch(int tx, int ty) {
    int cw = 64, ch = 52, ox = X + 8, oy = Y + 14;
    if (tx < ox || ty < oy || tx >= ox + 3 * cw || ty >= oy + 3 * ch) return;
    int col = (tx - ox) / cw, row = (ty - oy) / ch;
    int lx = (tx - ox) % cw, ly = (ty - oy) % ch;
    if (lx >= cw - 6 || ly >= ch - 6) return;
    hd_press_rack(row * 3 + col);
}
const Game helpdesk = { "HELPDESK", ORANGE, { "1-9 / TOUCH", "WATCH SLA", "30 TICKETS" }, hd_start, hd_tick, hd_draw, hd_touch };

// ============================================================================
// 10. SERVERRAUM 3D (Wolfenstein-Style Integer DDA Raycaster)
// ============================================================================
enum { R3_N=12 };
// 1=Blue Rack, 2=Hot Rack (cool with 5), 3=Exit Door (opens when all hot cooled)
static const char r3_tpl[R3_N][R3_N+1] = {
    "111111111111",
    "100001000021",
    "101101011001",
    "101000001001",
    "100011000001",
    "120000011001",
    "110110000001",
    "100000101201",
    "101100100001",
    "100200001001",
    "100001000031",
    "111111111111",
};
static char r3_map[R3_N][R3_N];
// 64-angle sine table (scaled by 256)
static const int16_t sin64[64] = {
    0,25,50,74,98,121,142,162,181,198,213,226,237,245,251,255,
    256,255,251,245,237,226,213,198,181,162,142,121,98,74,50,25,
    0,-25,-50,-74,-98,-121,-142,-162,-181,-198,-213,-226,-237,-245,-251,-255,
    -256,-255,-251,-245,-237,-226,-213,-198,-181,-162,-142,-121,-98,-74,-50,-25
};
static int r3_px, r3_py, r3_ang, r3_hot, r3_spray; // pos in 8.8 fixed point

static void r3_start(void) {
    r3_hot = 0; r3_spray = 0;
    for (int y = 0; y < R3_N; y++) {
        for (int x = 0; x < R3_N; x++) {
            r3_map[y][x] = r3_tpl[y][x];
            if (r3_map[y][x] == '2') r3_hot++;
        }
    }
    r3_px = (1 << 8) + 128; r3_py = (1 << 8) + 128; r3_ang = 0;
    statline("HOT RACKS", r3_hot);
}
static int r3_solid(int x, int y) {
    int mx = x >> 8, my = y >> 8;
    if (mx < 0 || my < 0 || mx >= R3_N || my >= R3_N) return 1;
    char c = r3_map[my][mx];
    if (c == '3' && r3_hot == 0) return 0;
    return c != '0';
}
static void r3_tick(unsigned p, unsigned h) {
    if (h & LEFT) r3_ang = (r3_ang + 63) & 63;
    if (h & RIGHT) r3_ang = (r3_ang + 1) & 63;
    int cs = sin64[(r3_ang + 16) & 63], sn = sin64[r3_ang];
    int move = 0;
    if (h & UP) move = 18;
    else if (h & DOWN) move = -14;
    if (move) {
        int nx = r3_px + (cs * move) / 256;
        int ny = r3_py + (sn * move) / 256;
        if (!r3_solid(nx + (cs > 0 ? 48 : -48), r3_py)) r3_px = nx;
        if (!r3_solid(r3_px, ny + (sn > 0 ? 48 : -48))) r3_py = ny;
        if (r3_map[r3_py >> 8][r3_px >> 8] == '3' && r3_hot == 0) {
            score += 400; finish(1); return;
        }
    }
    if (r3_spray > 0) r3_spray--;
    if (p & ACT) {
        r3_spray = 12;
        sound(540, 45);
        // Check 1.3 tiles ahead for a hot rack
        for (int d = 128; d <= 360; d += 64) {
            int tx = (r3_px + (cs * d) / 256) >> 8;
            int ty = (r3_py + (sn * d) / 256) >> 8;
            if (tx >= 0 && ty >= 0 && tx < R3_N && ty < R3_N && r3_map[ty][tx] == '2') {
                r3_map[ty][tx] = '1';
                r3_hot--; score += 150;
                statline("HOT RACKS", r3_hot);
                sound(880, 100);
                break;
            }
        }
    }
}
static void r3_draw(void) {
    // Ceiling & floor
    rect(X, Y, W, H / 2, 0x10182b);
    rect(X, Y + H / 2, W, H / 2, 0x1c2536);

    int cols = W / 2; // 104 rays, 2px wide
    for (int col = 0; col < cols; col++) {
        // Ray angle across ~60 deg FOV (~11 units in 64-angle space)
        int off = ((col - cols / 2) * 11) / cols;
        int ra = (r3_ang + off + 64) & 63;
        int rdx = sin64[(ra + 16) & 63], rdy = sin64[ra];
        int rx = r3_px, ry = r3_py;
        char hit = '1';
        int dist = 256, side = 0;
        for (int step = 1; step <= 64; step++) {
            int nx = rx + (rdx >> 3), ny = ry + (rdy >> 3);
            int mx = nx >> 8, my = ny >> 8;
            if (mx < 0 || my < 0 || mx >= R3_N || my >= R3_N) { dist = step * 32; break; }
            if (r3_map[my][mx] != '0') {
                hit = r3_map[my][mx];
                side = ((rx >> 8) != mx);
                dist = step * 32;
                break;
            }
            rx = nx; ry = ny;
        }
        // Fisheye correction
        int cdiff = sin64[((off & 63) + 16) & 63];
        int corr = (dist * cdiff) >> 8;
        if (corr < 48) corr = 48;
        int wh = (H * 220) / corr;
        if (wh > H) wh = H;
        int top = Y + (H - wh) / 2;
        int c = side ? 0x224472 : 0x2e5b96;
        if (hit == '2') c = side ? ORANGE : RED;
        else if (hit == '3') c = r3_hot == 0 ? MINT : GOLD;
        rect(X + col * 2, top, 2, wh, c);
        // Blinking server rack LEDs on normal blue racks
        if (hit == '1' && wh > 24 && ((col + ticks / 12) % 7 == 0)) {
            pixel(X + col * 2, top + wh / 3, MINT);
            pixel(X + col * 2, top + (wh * 2) / 3, CYAN);
        }
    }
    // Cooling spray effect
    if (r3_spray > 0) {
        for (int i = 0; i < 6; i++)
            disk(X + W / 2 + rnd(26) - 13, Y + H - 24 - rnd(30), 3, CYAN);
    }
    // Mini-map top-left
    int ms = 3, mx0 = X + 4, my0 = Y + 4;
    rect(mx0 - 1, my0 - 1, R3_N * ms + 2, R3_N * ms + 2, NIGHT);
    for (int y = 0; y < R3_N; y++) for (int x = 0; x < R3_N; x++) {
        char c = r3_map[y][x];
        if (c == '1') rect(mx0 + x * ms, my0 + y * ms, ms, ms, BLUE);
        else if (c == '2') rect(mx0 + x * ms, my0 + y * ms, ms, ms, RED);
        else if (c == '3') rect(mx0 + x * ms, my0 + y * ms, ms, ms, r3_hot ? GOLD : MINT);
    }
    rect(mx0 + (r3_px >> 8) * ms, my0 + (r3_py >> 8) * ms, ms, ms, WHITE);
}
const Game ray3d = { "SERVER ROOM", BLUE, { "DPAD MOVE", "OK/5 COOL", "FIND EXIT" }, r3_start, r3_tick, r3_draw, NULL };

#ifdef TEST
void test_homelab(void) {
    ch_start(); assert(ch_has_king(1) && ch_has_king(-1));
    assert(ch_legal_dest(4, 6, 4, 4) && !ch_legal_dest(4, 6, 4, 3));
    cc_start(); assert(cc_lvl == 1);
    pl_start(); assert(pl_lvl == 1 && pl_need == 3);
    hd_start(); assert(hd_lives == 3);
    r3_start(); assert(r3_hot == 4);
}
#endif
