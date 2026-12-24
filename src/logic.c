#include "arcade.h"

enum { COLS = 11, ROWS = 9, CELLS = COLS * ROWS, BOMBS = 14, SAFE = CELLS - BOMBS };
typedef struct {
    unsigned char bomb, flag, open, count;
} Tile;
static struct {
    Tile tiles[CELLS];
    int cursor, flags, opened, planted, since, blast, repeat;
} field;

static int neighbors(int at, int *out)
{
    int n = 0, x = at % COLS, y = at / COLS;
    for (int j = y - 1; j <= y + 1; ++j)
        for (int i = x - 1; i <= x + 1; ++i)
            if (i >= 0 && i < COLS && j >= 0 && j < ROWS && j * COLS + i != at)
                out[n++] = j * COLS + i;
    return n;
}

static void plant(int start)
{
    int pool[CELLS], n = 0;
    for (int i = 0; i < CELLS; ++i)
        if (abs(start % COLS - i % COLS) > 1 || abs(start / COLS - i / COLS) > 1)
            pool[n++] = i;
    for (int i = 0; i < BOMBS; ++i) {
        int pick = rnd(n), at = pool[pick], near[8];
        pool[pick] = pool[--n];
        field.tiles[at].bomb = 1;
        int count = neighbors(at, near);
        for (int k = 0; k < count; ++k)
            ++field.tiles[near[k]].count;
    }
    field.since = ticks;
    field.planted = 1;
}

static void reveal(int at)
{
    int queue[CELLS], tail = 0;
    Tile *tile = &field.tiles[at];
    if (tile->flag || tile->open || field.blast >= 0) return;
    if (tile->bomb) {
        field.blast = at;
        return;
    }
    // Mark on insertion so each cell can occupy at most one queue slot.
    tile->open = 1;
    queue[tail++] = at;
    for (int head = 0; head < tail; ++head) {
        int here = queue[head], near[8];
        if (field.tiles[here].count) continue;
        int count = neighbors(here, near);
        for (int i = 0; i < count; ++i) {
            Tile *next = &field.tiles[near[i]];
            if (next->flag || next->open) continue;
            next->open = 1;
            queue[tail++] = near[i];
        }
    }
    field.opened += tail;
    score += 10 * tail;
}

static void mine_start(void)
{
    memset(&field, 0, sizeof field);
    field.cursor = CELLS / 2;
    field.blast = -1;
    mine_flag_mode = 0;
    statline("FLAGS", BOMBS);
}

static void mine_step(unsigned pressed, unsigned held)
{
    unsigned dirs = UP | DOWN | LEFT | RIGHT;
    unsigned move = pressed & dirs;
    if (move) field.repeat = 13;
    else if (!(held & dirs)) field.repeat = 0;
    else if (--field.repeat <= 0) {
        move = held & dirs;
        field.repeat = 5;
    }
    int at = field.cursor;
    if ((move & UP) && at >= COLS) at -= COLS;
    if ((move & DOWN) && at < CELLS - COLS) at += COLS;
    if ((move & LEFT) && at % COLS) --at;
    if ((move & RIGHT) && at % COLS < COLS - 1) ++at;
    field.cursor = at;
    Tile *tile = &field.tiles[at];
    if (pressed & (ALT | AUX)) {
        if (!tile->open && (tile->flag || field.flags < BOMBS)) {
            tile->flag ^= 1;
            field.flags += tile->flag ? 1 : -1;
            statline("FLAGS", BOMBS - field.flags);
            sound(tile->flag ? 990 : 440, 60);
        }
        return;
    }
    if (!(pressed & ACT) || tile->flag) return;
    if (!field.planted) plant(at);
    int before = field.opened;
    if (tile->open) {
        int near[8], n = neighbors(at, near), flags = 0;
        for (int i = 0; i < n; ++i) flags += field.tiles[near[i]].flag;
        if (flags != tile->count) return;
        for (int i = 0; i < n; ++i) reveal(near[i]);
    } else {
        reveal(at);
    }
    if (field.blast >= 0) {
        sound(96, 330);
        finish(0);
        return;
    }
    if (field.opened == SAFE) {
        int seconds = (ticks - field.since) / HZ;
        score += 50 + (seconds < 550 ? 550 - seconds : 0);
        statline("FLAGS", 0);
        sound(1320, 250);
        finish(1);
        return;
    }
    if (field.opened > before) sound(field.opened - before > 1 ? 740 : 530, 55);
}

static void draw_flag(int x, int y)
{
    rect(x + 5, y + 3, 2, 11, WHITE);
    rect(x + 3, y + 13, 7, 2, DIM);
    for (int i = 0; i < 4; ++i) {
        rect(x + 7, y + 3 + i, 1 + 2 * i, 1, GOLD);
        rect(x + 7, y + 9 - i, 1 + 2 * i, 1, ORANGE);
    }
}

static void draw_tile(int i)
{
    static const int colors[] = { DIM, CYAN, MINT, RED, LILAC, ORANGE, PINK, LIME, GOLD };
    int x = X + 5 + (i % COLS) * 18, y = Y + 19 + (i / COLS) * 18;
    const Tile *t = &field.tiles[i];
    int lost = field.blast >= 0;
    if (t->open) {
        rect(x, y, 17, 17, INK);
        if (t->count) {
            char num[] = { (char)('0' + t->count), 0 };
            label(x + 4, y + 2, num, 2, colors[t->count]);
        } else pixel(x + 8, y + 8, GRID);
    } else if (lost && t->bomb && !t->flag) {
        rect(x, y, 17, 17, i == field.blast ? RED : 0x61253f);
        line(x + 2, y + 8, x + 14, y + 8, WHITE);
        line(x + 8, y + 2, x + 8, y + 14, WHITE);
        line(x + 4, y + 4, x + 12, y + 12, WHITE);
        line(x + 4, y + 12, x + 12, y + 4, WHITE);
        disk(x + 8, y + 8, 4, NIGHT);
        rect(x + 6, y + 6, 2, 2, WHITE);
    } else {
        rect(x, y, 17, 17, PANEL);
        rect(x, y, 16, 15, 0x304c70);
        rect(x, y, 16, 1, 0x567ca0);
        rect(x, y, 1, 15, 0x42678c);
        if (t->flag || field.opened == SAFE) draw_flag(x, y);
        if (lost && t->flag && !t->bomb) {
            line(x + 2, y + 2, x + 14, y + 14, RED);
            line(x + 14, y + 2, x + 2, y + 14, RED);
        }
    }
    if (field.cursor == i && !lost && field.opened != SAFE) {
        frame(x - 1, y - 1, 19, 19, GOLD);
        int c = ticks % HZ < HZ / 2 ? WHITE : GOLD;
        for (int j = 0; j < 4; ++j) {
            rect(x + (j & 1 ? 13 : 0), y + (j & 2 ? 15 : 0), 4, 2, c);
            rect(x + (j & 1 ? 15 : 0), y + (j & 2 ? 13 : 0), 2, 4, c);
        }
    }
}

static void mine_draw(void)
{
    rect(X, Y, W, H, NIGHT);
    char info[32];
    int secs = field.planted ? (ticks - field.since) / HZ : 0;
    if (secs > 5999) secs = 5999;
    snprintf(info, sizeof info, "%02d:%02d", secs / 60, secs % 60);
    label(X + 6, Y + 5, info, 1, GOLD);
    snprintf(info, sizeof info, "%02d/%d", field.opened, SAFE);
    label(X + 173, Y + 5, info, 1, WHITE);
    rect(X + 43, Y + 5, 122, 7, PANEL);
    int progress = 120 * field.opened / SAFE;
    if (progress) rect(X + 44, Y + 6, progress, 5, MINT);
    for (int x = 10; x < 120; x += 10) rect(X + 43 + x, Y + 6, 1, 5, NIGHT);
    frame(X + 3, Y + 17, 201, 165, GRID);
    for (int i = 0; i < CELLS; ++i) draw_tile(i);
}

static void mine_touch(int tx, int ty)
{
    if (field.blast >= 0 || field.opened == SAFE) return;
    int ox = X + 5, oy = Y + 19;
    if (tx < ox || ty < oy) return;
    int col = (tx - ox) / 18, row = (ty - oy) / 18;
    if (col < 0 || col >= COLS || row < 0 || row >= ROWS) return;
    field.cursor = row * COLS + col;
    mine_step(ACT, 0);
}

const Game mines = {
    "MINESWEEPER", GOLD, {"DPAD / TOUCH", "OK REVEAL", "BACK/7 FLAG"},
    mine_start, mine_step, mine_draw, mine_touch
};

enum { ROUNDS = 12 };
enum Phase { READY, PLAY, GAP, REPLY, MATCH, MISS };
static struct {
    enum Phase phase;
    int digits[ROUNDS], length, index, timer, key, glow;
} echo;

static void tone_start(void)
{
    memset(&echo, 0, sizeof echo);
    echo.length = 1;
    for (int i = 0; i < ROUNDS; ++i) echo.digits[i] = 1 + rnd(9);
    echo.phase = READY;
    echo.timer = 35;
    statline("ROUND", 1);
}

static void play_key(int digit, int duration)
{
    static const int low[] = {697, 770, 852};
    static const int high[] = {1209, 1336, 1477};
    echo.key = digit;
    echo.glow = duration;
    dual(low[(digit - 1) / 3], high[(digit - 1) % 3], duration * 1000 / HZ);
}

static void tone_step(unsigned pressed, unsigned held)
{
    (void)held;
    if (echo.glow) --echo.glow;
    if (echo.phase == REPLY) {
        for (int d = 1; d <= 9; ++d) {
            if (!(pressed & (1u << d))) continue;
            play_key(d, 9);
            if (d != echo.digits[echo.index]) {
                echo.phase = MISS;
                finish(0);
                return;
            }
            score += 10;
            if (++echo.index == echo.length) {
                score += 25;
                echo.phase = MATCH;
                echo.timer = 38;
                if (echo.length == ROUNDS) {
                    finish(1);
                    return;
                }
            }
            return;
        }
        return;
    }
    if (echo.phase == MISS || --echo.timer > 0) return;
    switch (echo.phase) {
    case MATCH:
        statline("ROUND", ++echo.length);
        echo.index = 0;
        echo.phase = READY;
        echo.timer = 20;
        break;
    case READY:
    case GAP:
        echo.phase = PLAY;
        echo.timer = 22 - echo.length / 2;
        play_key(echo.digits[echo.index], echo.timer);
        break;
    case PLAY:
        if (++echo.index == echo.length) {
            echo.phase = REPLY;
            echo.index = 0;
        } else {
            echo.phase = GAP;
            echo.timer = 9;
        }
        break;
    default: break;
    }
}

static void draw_key(int digit, int accent)
{
    static const char *const letters[] = {
        "", "", "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ"
    };
    int x = X + 15 + (digit - 1) % 3 * 61;
    int y = Y + 48 + (digit - 1) / 3 * 36;
    int lit = echo.key == digit && echo.glow;
    int correct = echo.phase == MISS && echo.digits[echo.index] == digit;
    char num[] = { (char)('0' + digit), 0 };
    rect(x, y + 2, 56, 30, NIGHT);
    if (lit) y += 2;
    rect(x + 2, y, 52, 29, lit ? accent : PANEL);
    rect(x, y + 2, 56, 25, lit ? accent : PANEL);
    rect(x + 2, y, 52, 1, lit ? WHITE : 0x49608a);
    if (correct) frame(x, y, 56, 29, MINT);
    label(x + 8, y + 7, num, 2, lit ? NIGHT : correct ? MINT : WHITE);
    if (digit > 1)
        center(x + 37, y + 11, letters[digit], 1, lit ? INK : DIM);
    else {
        for (int i = 0; i < 5; ++i)
            rect(x + 28 + i * 4, y + 13 - i, 2, 3 + 2 * i, lit ? INK : DIM);
    }
}

static void tone_draw(void)
{
    int accent = LILAC;
    const char *status = "WATCH";
    char info[32];
    if (echo.phase == REPLY) { accent = CYAN; status = "REPEAT"; }
    if (echo.phase == MATCH) { accent = MINT; status = "GOOD!"; }
    if (echo.phase == MISS) { accent = RED; status = "MISS"; }
    rect(X, Y, W, H, NIGHT);
    rect(X + 6, Y + 3, 196, 178, INK);
    frame(X + 6, Y + 3, 196, 178, GRID);
    for (int i = 0; i < 10; ++i) rect(X + 80 + i * 5, Y + 8, 3, 3, NIGHT);
    disk(X + 189, Y + 9, 2, echo.glow ? WHITE : accent);
    rect(X + 15, Y + 15, 178, 28, NIGHT);
    label(X + 21, Y + 22, status, 2, accent);
    if (echo.phase == MISS) {
        snprintf(info, sizeof info, "WANT %d", echo.digits[echo.index]);
        label(X + 149, Y + 26, info, 1, MINT);
    } else {
        snprintf(info, sizeof info, "%02d/%02d", echo.length, ROUNDS);
        label(X + 155, Y + 26, info, 1, DIM);
    }
    for (int i = 0; i < 9; ++i) {
        int h = echo.glow ? (i * 7 + ticks / 2 + echo.key) % 9 : 0;
        rect(X + 111 + i * 4, Y + 29 - h, 2, 1 + 2 * h, accent);
    }
    for (int d = 1; d <= 9; ++d) draw_key(d, accent);
    int count = echo.index + (echo.phase == PLAY);
    for (int i = 0; i < ROUNDS; ++i) {
        int c = i < count ? accent : i < echo.length ? DIM : GRID;
        rect(X + 15 + 15 * i, Y + 163, 13, 5, c);
    }
}

static void tone_touch(int tx, int ty)
{
    if (echo.phase != REPLY) return;
    for (int d = 1; d <= 9; ++d) {
        int kx = X + 15 + (d - 1) % 3 * 61;
        int ky = Y + 48 + (d - 1) / 3 * 36;
        if (tx >= kx && tx < kx + 56 && ty >= ky && ty < ky + 30) {
            tone_step(1u << d, 0);
            return;
        }
    }
}

const Game tones = {
    "DTMF ECHO", LILAC, {"WATCH SEQ", "1-9 / TOUCH", "12 ROUNDS"},
    tone_start, tone_step, tone_draw, tone_touch
};

#ifdef TEST
#include <assert.h>

void test_logic(void)
{
    score = ticks = 0;
    mine_start();
    mine_step(LEFT, LEFT);
    int mark = field.cursor;
    mine_step(ALT, 0);
    mine_step(ACT, 0);
    assert(!field.planted && field.flags == 1);
    mine_step(RIGHT, RIGHT);
    mine_step(ACT, 0);
    assert(field.tiles[field.cursor].count == 0 && field.opened >= 8);
    assert(!field.tiles[mark].open && score == 10 * field.opened);
    int bombs = 0, mine = -1;
    for (int i = 0; i < CELLS; ++i) {
        if (field.tiles[i].bomb) {
            ++bombs;
            mine = i;
            assert(!field.tiles[i].open);
        }
        int near[8], count = neighbors(i, near), n = 0;
        for (int k = 0; k < count; ++k) n += field.tiles[near[k]].bomb;
        assert(field.tiles[i].count == n);
    }
    assert(bombs == BOMBS);
    mine_draw();
    field.cursor = mine;
    mine_step(ACT, 0);
    assert(field.blast == mine);
    mine_draw();

    // A number only opens its neighbors when the flag count matches.
    score = ticks = 0;
    mine_start();
    field.cursor = 0;
    mine_step(LEFT | UP, 0);
    assert(field.cursor == 0);
    field.planted = 1;
    field.tiles[1].bomb = 1;
    field.tiles[0].count = field.tiles[COLS].count = field.tiles[COLS + 1].count = 1;
    mine_step(ACT, 0);
    mine_step(ACT, 0);
    assert(field.opened == 1 && field.blast == -1);
    mine_step(RIGHT | AUX, 0);
    mine_step(LEFT | ACT, 0);
    assert(field.opened == 3 && field.blast == -1 && score == 30);
    mine_step(RIGHT | ALT, 0);
    assert(field.flags == 0);

    score = ticks = 0;
    mine_start();
    field.cursor = 0;
    mine_step(ACT, 0);
    assert(field.tiles[0].count == 0);
    for (int i = 0; i < CELLS; ++i) {
        if (field.tiles[i].bomb || field.tiles[i].open) continue;
        field.cursor = i;
        mine_step(ACT, 0);
    }
    assert(field.opened == SAFE && score == SAFE * 10 + 600);
    mine_draw();

    score = ticks = 0;
    tone_start();
    echo.digits[0] = 1;
    for (; ticks < 80 && echo.phase != REPLY; ++ticks) tone_step(K3, K3);
    assert(echo.phase == REPLY && score == 0 && echo.key == 1);
    tone_step(K3, 0);
    assert(echo.phase == MISS && !score);
    tone_draw();

    score = ticks = 0;
    tone_start();
    for (int round = 1; round <= ROUNDS; ++round) {
        for (int i = 0; i < 600 && echo.phase != REPLY; ++i) {
            ++ticks;
            tone_step(0, 0);
        }
        assert(echo.phase == REPLY && echo.length == round);
        for (int i = 0; i < round; ++i) {
            ++ticks;
            tone_step(1u << echo.digits[i], 0);
        }
        assert(echo.phase == MATCH);
    }
    assert(score == 10 * ROUNDS * (ROUNDS + 1) / 2 + 25 * ROUNDS);
    tone_draw();
    score = ticks = 0;
}
#endif
