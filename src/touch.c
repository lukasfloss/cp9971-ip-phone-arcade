#include "runtime.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#ifdef LAB
#define TOUCH_DEV "lab.touch"
#else
#define TOUCH_DEV "/dev/input/touchscreen0"
#endif

void touch_init(Touch *t) {
    memset(t, 0, sizeof *t);
    t->fd = -1;
    t->min_x = 0; t->max_x = 639;
    t->min_y = 0; t->max_y = 479;
}

void touch_open(Touch *t) {
    touch_init(t);
    int fd = open(TOUCH_DEV, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return;
    t->fd = fd;
    // Cisco's touchscreen.ko already applies factory MfgInfo linear calibration
    // to 640x480 coordinates and emits 20-byte TsSample structs; it has no EVIOCGRAB.
    // Drain any stale samples queued before launch (e.g. tap in Cisco Applications menu).
    TsSample stale[16];
    while (read(fd, stale, sizeof stale) > 0) {}
}

void touch_close(Touch *t) {
    if (t->fd >= 0) {
        close(t->fd);
        t->fd = -1;
        t->grabbed = 0;
    }
}

void touch_map(const Touch *t, int rx, int ry, int *lx, int *ly) {
    int px, py;
    if (t->use_cal) {
        long long s = t->cal[6];
        px = (int)(((long long)t->cal[0] * rx + (long long)t->cal[1] * ry + t->cal[2]) / s);
        py = (int)(((long long)t->cal[3] * rx + (long long)t->cal[4] * ry + t->cal[5]) / s);
        px /= 2;
        py /= 2;
    } else {
        int span_x = t->max_x - t->min_x;
        int span_y = t->max_y - t->min_y;
        px = span_x > 0 ? ((rx - t->min_x) * 320) / (span_x + 1) : rx / 2;
        py = span_y > 0 ? ((ry - t->min_y) * 240) / (span_y + 1) : ry / 2;
    }
    if (px < 0) px = 0;
    if (px > 319) px = 319;
    if (py < 0) py = 0;
    if (py > 239) py = 239;
    *lx = px;
    *ly = py;
}

int touch_parse(Touch *t, const Key *ev, int count, uint32_t now_ms, int *tx, int *ty) {
    int tapped = 0;
    for (int i = 0; i < count; i++) {
        uint16_t type = ev[i].type, code = ev[i].code;
        int32_t val = ev[i].value;
        if (type == 3) { // EV_ABS
            if (code == 0) { t->raw_x = val; t->has_x = 1; }
            else if (code == 1) { t->raw_y = val; t->has_y = 1; }
            else if (code == 24) { // ABS_PRESSURE
                if (val > 0) {
                    t->down = 1;
                } else if (t->down) {
                    t->down = 0;
                    if (t->has_x && t->has_y && (uint32_t)(now_ms - t->last_tap_ms) >= 140u) {
                        touch_map(t, t->raw_x, t->raw_y, tx, ty);
                        t->last_tap_ms = now_ms;
                        tapped = 1;
                    }
                    t->has_x = t->has_y = 0;
                }
            }
        } else if (type == 1 && code == 330) { // EV_KEY BTN_TOUCH
            if (val > 0) {
                t->down = 1;
            } else if (t->down) {
                t->down = 0;
                if (t->has_x && t->has_y && (uint32_t)(now_ms - t->last_tap_ms) >= 140u) {
                    touch_map(t, t->raw_x, t->raw_y, tx, ty);
                    t->last_tap_ms = now_ms;
                    tapped = 1;
                }
                t->has_x = t->has_y = 0;
            }
        }
    }
    return tapped;
}

int touch_parse_ts(Touch *t, const TsSample *s, int count, uint32_t now_ms, int *tx, int *ty) {
    int tapped = 0;
    for (int i = 0; i < count; i++) {
        if (s[i].pressure > 0) {
            t->raw_x = s[i].x;
            t->raw_y = s[i].y;
            t->has_x = 1;
            t->has_y = 1;
            t->down = 1;
        } else if (t->down) {
            t->down = 0;
            if (!t->has_x && s[i].x >= 0 && s[i].y >= 0) {
                t->raw_x = s[i].x;
                t->raw_y = s[i].y;
                t->has_x = 1;
                t->has_y = 1;
            }
            if (t->has_x && t->has_y && (uint32_t)(now_ms - t->last_tap_ms) >= 140u) {
                touch_map(t, t->raw_x, t->raw_y, tx, ty);
                t->last_tap_ms = now_ms;
                tapped = 1;
            }
            t->has_x = t->has_y = 0;
        }
    }
    return tapped;
}

int touch_poll(Touch *t, uint32_t now_ms, int *tx, int *ty) {
    if (t->fd < 0) return 0;
    TsSample s[32];
    ssize_t n = read(t->fd, s, sizeof s);
    if (n <= 0 || (n % (ssize_t)sizeof(TsSample)) != 0) return 0;
    return touch_parse_ts(t, s, (int)(n / (ssize_t)sizeof(TsSample)), now_ms, tx, ty);
}

int touch_probe(void) {
    int fd = open("/dev/input/touchscreen0", O_RDONLY | O_NONBLOCK);
    if (fd < 0) { printf("TOUCH_OPEN_ERR=%d\n", errno); return 1; }
    close(fd);
    printf("TOUCH_DEV_OK=1 SAMPLE_BYTES=%u DEFAULT_BOUNDS=0..639x0..479\n",
           (unsigned)sizeof(TsSample));
    return 0;
}
