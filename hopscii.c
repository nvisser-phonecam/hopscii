// hopscii: a 3D platformer drawn in ASCII, with random levels. Windows console.
// Build: see build.cmd next to this file.
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- maths, rng
typedef struct { float x, y, z; } V;
static V v3(float x, float y, float z) { V r = {x, y, z}; return r; }
static V add(V a, V b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V sub(V a, V b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V mul(V a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V norm(V a) { float l = sqrtf(dot(a, a)); return l > 1e-6f ? mul(a, 1 / l) : a; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static V mixv(V a, V b, float t) { return add(mul(a, 1 - t), mul(b, t)); }
static float hypot2(float a, float b) { return sqrtf(a * a + b * b); }
#define PI 3.14159265f

static uint32_t rng_state = 1;
static uint32_t rnd(void) { // splitmix-style
  uint32_t z = (rng_state += 0x9E3779B9u);
  z = (z ^ (z >> 16)) * 0x85EBCA6Bu; z = (z ^ (z >> 13)) * 0xC2B2AE35u;
  return z ^ (z >> 16);
}
static float frnd(float a, float b) { return a + (b - a) * (rnd() / 4294967296.0f); }

// ---------------------------------------------------------------- world
enum { STATIC, MOVING, CRUMBLE, BOUNCE, CHECK, GOAL };
#define MAXP 64
#define MAXC 160
#define MAXR 24
#define DT (1 / 120.0f)
#define GRAV 30.0f
#define JUMPV 11.5f
#define BOUNCEV 18.0f
#define SPEED 7.5f
#define RADIUS 0.35f
#define HEIGHT 1.1f
#define SEA -7.0f

typedef struct { V c, h, axis; float amp, per, ph, ct; int type; } Plat;
typedef struct { V p; int got; } Coin;
typedef struct { int plat, dead; float per, ph; } Roller;
typedef struct { V p, v, face; int ground, last, dead, won; float coyote, buffer, deadt, wont, squash; } Player;
typedef struct {
  Plat pl[MAXP]; Coin co[MAXC]; Roller ro[MAXR]; int np, nc, nr;
  Player me; int cp, coins, deaths, ev; float t, hue;
} Game;
enum { EV_JUMP = 1, EV_LAND = 2, EV_COIN = 4, EV_DIE = 8, EV_STOMP = 16, EV_WIN = 32, EV_BOUNCE = 64, EV_CHECK = 128 };

static V platpos(const Plat *p, float t) {
  return p->amp ? add(p->c, mul(p->axis, p->amp * sinf(2 * PI * t / p->per + p->ph))) : p->c;
}
static int solid(const Plat *p) { return p->ct < 0.8f; }
static V rollerpos(const Game *g, int i) {
  const Roller *r = &g->ro[i]; const Plat *p = &g->pl[r->plat];
  float s = sinf(2 * PI * g->t / r->per + r->ph); int alongx = p->h.x > p->h.z;
  V c = platpos(p, g->t);
  return v3(c.x + (alongx ? s * (p->h.x - .5f) : 0), c.y + p->h.y + .45f, c.z + (alongx ? 0 : s * (p->h.z - .5f)));
}
static V goalpos(const Game *g) { V c = g->pl[g->np - 1].c; c.y += g->pl[g->np - 1].h.y + 1.1f; return c; }

static void respawn(Game *g) {
  const Plat *p = &g->pl[g->cp]; Player *m = &g->me;
  V f = m->face; memset(m, 0, sizeof *m); m->face = f;
  m->p = v3(p->c.x, p->c.y + p->h.y + 0.02f, p->c.z); m->last = g->cp;
  for (int i = 0; i < g->np; i++) g->pl[i].ct = 0;
}

static int overlap(V p, V c, V h) {
  const float e = 0.001f;
  return fabsf(p.x - c.x) < h.x + RADIUS - e && fabsf(p.z - c.z) < h.z + RADIUS - e &&
         p.y < c.y + h.y - e && p.y + HEIGHT > c.y - h.y + e;
}

// Advances the world one tick. ix/iz: wanted direction, length up to 1.
static void step(Game *g, float ix, float iz, int press, int hold) {
  Player *m = &g->me; g->ev = 0;
  V pos[MAXP], old[MAXP];
  for (int i = 0; i < g->np; i++) old[i] = platpos(&g->pl[i], g->t);
  g->t += DT;
  for (int i = 0; i < g->np; i++) {
    Plat *p = &g->pl[i]; pos[i] = platpos(p, g->t);
    if (p->ct > 0) { p->ct += DT; if (p->ct > 3.5f) p->ct = 0; }
  }
  if (m->squash > 0) m->squash -= DT * 5;
  if (m->won) { m->wont += DT; return; }
  if (m->dead) { m->deadt += DT; if (m->deadt > 0.9f) respawn(g); return; }

  if (m->ground) m->p = add(m->p, sub(pos[m->last], old[m->last])); // ride along
  float acc = (m->ground ? 60 : 36) * DT, dx = ix * SPEED - m->v.x, dz = iz * SPEED - m->v.z, dl = hypot2(dx, dz);
  if (dl > acc) { dx *= acc / dl; dz *= acc / dl; }
  m->v.x += dx; m->v.z += dz;
  if (hypot2(ix, iz) > 0.1f) m->face = norm(v3(ix, 0, iz));

  m->coyote = m->ground ? 0.1f : m->coyote - DT;
  m->buffer = press ? 0.12f : m->buffer - DT;
  if (m->buffer > 0 && m->coyote > 0) { m->v.y = JUMPV; m->buffer = m->coyote = 0; g->ev |= EV_JUMP; }
  // Letting go early makes a shorter hop (but does not cut a bounce pad's launch).
  if (!hold && m->v.y > 4 && m->v.y <= JUMPV) m->v.y -= 45 * DT;
  m->v.y -= GRAV * DT; if (m->v.y < -28) m->v.y = -28;

  for (int ax = 0; ax < 2; ax++) { // sideways, one axis at a time
    float *q = ax ? &m->p.z : &m->p.x, *vel = ax ? &m->v.z : &m->v.x;
    *q += *vel * DT;
    for (int i = 0; i < g->np; i++) {
      Plat *p = &g->pl[i];
      if (!solid(p) || !overlap(m->p, pos[i], p->h)) continue;
      float top = pos[i].y + p->h.y;
      if (m->p.y > top - 0.3f) { if (m->v.y <= 0.5f) m->p.y = top; else continue; } // forgiving ledges
      else {
        float c = ax ? pos[i].z : pos[i].x, h = (ax ? p->h.z : p->h.x) + RADIUS;
        *q = *q < c ? c - h : c + h; *vel = 0;
      }
    }
  }
  int was = m->ground; float fall = m->v.y; m->ground = 0;
  m->p.y += m->v.y * DT;
  for (int i = 0; i < g->np; i++) {
    Plat *p = &g->pl[i];
    if (!solid(p) || !overlap(m->p, pos[i], p->h)) continue;
    if (m->v.y <= 0) {
      m->p.y = pos[i].y + p->h.y; m->ground = 1; m->last = i; m->v.y = 0;
      if (!was && fall < -3) { m->squash = 1; g->ev |= EV_LAND; }
      if (p->type == CRUMBLE && p->ct == 0) p->ct = DT;
      if (p->type == BOUNCE) { m->v.y = BOUNCEV; m->ground = 0; m->coyote = 0; m->squash = 1; g->ev |= EV_BOUNCE; }
      if (p->type == CHECK && i > g->cp) { g->cp = i; g->ev |= EV_CHECK; }
    } else if (m->p.y < pos[i].y - p->h.y) { m->p.y = pos[i].y - p->h.y - HEIGHT; m->v.y = 0; }
  }
  V mid = add(m->p, v3(0, .55f, 0));
  for (int i = 0; i < g->nc; i++) {
    V d = sub(g->co[i].p, mid);
    if (!g->co[i].got && dot(d, d) < 0.8f) { g->co[i].got = 1; g->coins++; g->ev |= EV_COIN; }
  }
  for (int i = 0; i < g->nr; i++) {
    if (g->ro[i].dead) continue;
    V r = rollerpos(g, i), d = sub(r, mid);
    if (hypot2(d.x, d.z) < .75f && fabsf(d.y) < .95f) {
      if (m->v.y < -1 && m->p.y > r.y - .1f) { g->ro[i].dead = 1; m->v.y = 9; m->ground = 0; g->ev |= EV_STOMP; }
      else { m->dead = 1; g->deaths++; g->ev |= EV_DIE; return; }
    }
  }
  if (m->p.y < SEA) { m->dead = 1; g->deaths++; g->ev |= EV_DIE; return; }
  V d = sub(goalpos(g), mid);
  if (dot(d, d) < 1.4f) { m->won = 1; g->ev |= EV_WIN; }
}

// ---------------------------------------------------------------- bot
// Plays by simulating its next jump. Used to prove levels and for --demo.
typedef struct { int jumping, tgt, wait; float gx, gz; } Bot;

static void steer(const Game *g, float tx, float tz, float *ix, float *iz) {
  float dx = tx - g->me.p.x, dz = tz - g->me.p.z, d = hypot2(dx, dz), k = d * 5 / SPEED;
  if (d < 0.02f) { *ix = *iz = 0; return; }
  if (k > 1) k = 1;
  *ix = dx / d * k; *iz = dz / d * k;
}
static int jumpworks(const Game *g, int tgt) {
  static _Thread_local Game s; s = *g;
  for (int i = 0; i < 260; i++) {
    float ix, iz; V c = platpos(&s.pl[tgt], s.t);
    steer(&s, c.x, c.z, &ix, &iz); step(&s, ix, iz, i == 0, 1);
    if (s.me.dead) return 0;
    if (s.me.last >= tgt) { // landed: also survive the first moments there
      if (s.pl[tgt].type == BOUNCE) return 1;
      for (int k = 0; k < 30; k++) { step(&s, 0, 0, 0, 0); if (s.me.dead) return 0; }
      return 1;
    }
    if (i > 5 && s.me.ground) return 0;
  }
  return 0;
}
static int walksafe(const Game *g, float x, float z, int jump) {
  static _Thread_local Game s; s = *g; int cur = g->me.last;
  for (int i = 0; i < 80; i++) {
    float ix, iz; V c = platpos(&s.pl[cur], s.t);
    steer(&s, c.x + x, c.z + z, &ix, &iz); step(&s, ix, iz, jump && i == 0, 1);
    if (s.me.dead || s.me.p.y < c.y + s.pl[cur].h.y - 1) return 0;
  }
  return 1;
}
static void botplay(const Game *g, Bot *b, float *ix, float *iz, int *press) {
  *press = 0; *ix = *iz = 0;
  if (g->me.dead || g->me.won) { b->jumping = 0; b->wait = 0; return; }
  int cur = g->me.last, last = g->np - 1; const Plat *p = &g->pl[cur]; V c = platpos(p, g->t);
  if (cur >= last) { steer(g, c.x, c.z, ix, iz); return; }
  V n = platpos(&g->pl[cur + 1], g->t);
  if (!g->me.ground) { steer(g, n.x, n.z, ix, iz); b->wait = 0; return; }
  if (b->wait-- <= 0) {
    b->wait = 6;
    if (jumpworks(g, cur + 1)) { *press = 1; steer(g, n.x, n.z, ix, iz); return; }
    float mx = p->h.x - .1f, mz = p->h.z - .1f, ex = clampf(n.x - c.x, -mx, mx), ez = clampf(n.z - c.z, -mz, mz);
    float opt[5][3] = {{ex, ez, 0}, {g->me.p.x - c.x, g->me.p.z - c.z, 0}, {ex, ez, 1}, {-ex, -ez, 0}, {0, 0, 1}};
    int k = 0; while (k < 4 && !walksafe(g, opt[k][0], opt[k][1], (int)opt[k][2])) k++;
    b->gx = opt[k][0]; b->gz = opt[k][1]; *press = (int)opt[k][2];
  }
  steer(g, c.x + b->gx, c.z + b->gz, ix, iz);
}
// Returns seconds needed, or 0 if the bot could not finish.
static float prove(const Game *g, int *deaths) {
  static _Thread_local Game s; s = *g; Bot b = {0}; int seen = 0, since = 0;
  for (int i = 0; i < 120 * 120; i++) {
    float ix, iz; int pr; botplay(&s, &b, &ix, &iz, &pr); step(&s, ix, iz, pr, 1);
    if (s.me.won) { if (deaths) *deaths = s.deaths; return s.t - g->t; }
    if (s.me.last > seen) { seen = s.me.last; since = i; }
    if (s.deaths > 6 || i - since > 120 * 25) break; // stuck: reject this level
  }
  return 0;
}

// ---------------------------------------------------------------- random levels
static float edge(const Plat *p, float ux, float uz) { // centre to rim along a direction
  float a = fabsf(ux) > 1e-3f ? p->h.x / fabsf(ux) : 1e9f, b = fabsf(uz) > 1e-3f ? p->h.z / fabsf(uz) : 1e9f;
  return a < b ? a : b;
}
static void coin(Game *g, V p) { if (g->nc < MAXC) { g->co[g->nc].p = p; g->co[g->nc++].got = 0; } }

static void build(Game *g, int level) {
  memset(g, 0, sizeof *g);
  float hard = 1 - expf(-(level - 1) / 5.0f), th = frnd(-.5f, .5f);
  g->hue = frnd(0, 1); g->np = 12 + 3 * level; if (g->np > 48) g->np = 48;
  int since = 0;
  for (int i = 0; i < g->np; i++) {
    Plat *p = &g->pl[i], *q = p - 1;
    float r = frnd(0, 1), s = mixf(1, .68f, hard);
    p->h = v3(frnd(1.3f, 2.6f) * s, frnd(.25f, .8f), frnd(1.3f, 2.6f) * s);
    since++;
    if (i == 0) { p->type = CHECK; p->h = v3(3, .6f, 3); p->c = v3(0, 0, 0); since = 0; }
    else if (i == g->np - 1) { p->type = GOAL; p->h = v3(3, .6f, 3); }
    else if (since >= 7) { p->type = CHECK; p->h = v3(2.2f, .5f, 2.2f); since = 0; }
    else if (i < 3) p->type = STATIC;
    else if (r < .16f + .12f * hard) p->type = MOVING;
    else if (r < .26f + .28f * hard) p->type = CRUMBLE;
    else if (r < .40f + .28f * hard && q->type != BOUNCE) { p->type = BOUNCE; p->h = v3(1.3f, .3f, 1.3f); }
    if (i == 0) continue;

    th = clampf(th + frnd(-.9f, .9f), -1.15f, 1.15f);
    float ux = sinf(th), uz = cosf(th), top = q->c.y + q->h.y;
    float vy = q->type == BOUNCE ? BOUNCEV : JUMPV, lo = -2, hi = 1.4f;
    if (q->type == BOUNCE) { lo = 2.2f; hi = 4; }
    if (p->type == BOUNCE) hi = .3f;
    float dy = frnd(lo, hi);
    if (top + dy > 13) dy = frnd(-2, -.5f);
    if (top + dy < -2) dy = frnd(.4f, 1.3f);
    float reach = SPEED * (vy + sqrtf(vy * vy - 2 * GRAV * dy)) / GRAV;
    float gap = reach * frnd(.32f, mixf(.52f, .74f, hard));
    if (p->type == MOVING) {
      int k = rnd() % 3; p->amp = frnd(1.2f, 2.3f); p->per = frnd(3.2f, 5) - hard; p->ph = frnd(0, 6.28f);
      p->axis = k == 0 ? v3(uz, 0, -ux) : k == 1 ? v3(0, 1, 0) : v3(ux, 0, uz);
      if (k == 1) p->amp *= .6f;
      if (k == 2) gap += p->amp * .5f;
    }
    if (q->type == MOVING) gap *= .8f;
    float d = edge(q, ux, uz) + gap + edge(p, ux, uz);
    p->c = v3(q->c.x + ux * d, top + dy - p->h.y, q->c.z + uz * d);

    if (frnd(0, 1) < .55f) { // coins along the jump arc
      for (int k = 1; k <= 3; k++) {
        float f = k / 4.0f, a = edge(q, ux, uz) + gap * f, lift = q->type == BOUNCE ? 3.2f : 1.7f;
        coin(g, v3(q->c.x + ux * a, top + dy * f + 0.7f + lift * 4 * f * (1 - f), q->c.z + uz * a));
      }
    } else if (p->type == STATIC || p->type == CHECK) {
      for (int k = 0; k < 4; k++)
        coin(g, v3(p->c.x + (k & 1 ? .6f : -.6f), p->c.y + p->h.y + .6f, p->c.z + (k & 2 ? .6f : -.6f)));
    }
    if (p->type == STATIC && i > 3 && g->nr < MAXR && frnd(0, 1) < .12f + .35f * hard) {
      if (p->h.x > p->h.z) { p->h.x = fmaxf(p->h.x, 2.2f); p->h.z = fmaxf(p->h.z, 1.4f); }
      else { p->h.z = fmaxf(p->h.z, 2.2f); p->h.x = fmaxf(p->h.x, 1.4f); }
      Roller *ro = &g->ro[g->nr++]; ro->plat = i; ro->per = frnd(2.8f, 4.2f) - .8f * hard; ro->ph = frnd(0, 6.28f);
    }
  }
  g->me.face = v3(0, 0, 1); respawn(g);
}
// Keeps rolling until the bot can finish the level. Returns attempts used.
static int generate(Game *g, uint32_t seed, int level) {
  for (int a = 1;; a++) {
    rng_state = seed * 2654435761u ^ (uint32_t)level * 40503u ^ (uint32_t)a * 7919u; rnd();
    build(g, a > 40 ? 1 : level); // easier fallback, never needed in practice
    if (prove(g, NULL) > 0) return a;
  }
}

// ---------------------------------------------------------------- renderer
#define MAXW 220
#define MAXH 70
typedef struct { char ch; uint8_t f[3], b[3]; } Cell;
typedef struct { float d; V n, p; int id; } Hit; // id: 0 none, 1.. platforms, 1000+ others
static Cell fb[MAXH][MAXW], prev[MAXH][MAXW];
static Hit hits[MAXH][MAXW];
static int W, H, full = 1, repaint = 0;
static struct { V p, F, R, U; float yaw, manual, sx, sy; } cam;
static const V SUN = {0.42f, 0.80f, -0.42f};
typedef struct { V p, v, col; float life; } Part;
static Part parts[200]; static int npart;

static V hsv(float h, float s, float v) {
  h = (h - floorf(h)) * 6; float a = fabsf(h - 3) - 1, b = 2 - fabsf(h - 2), c = 2 - fabsf(h - 4);
  return mul(v3(mixf(1, clampf(a, 0, 1), s), mixf(1, clampf(b, 0, 1), s), mixf(1, clampf(c, 0, 1), s)), v);
}
static uint8_t q8(float v) { int i = (int)(clampf(v, 0, 1) * 51 + .5f) * 5; return i; }
static void put(int x, int y, char ch, V f, V b) {
  Cell *c = &fb[y][x]; c->ch = ch;
  c->f[0] = q8(f.x); c->f[1] = q8(f.y); c->f[2] = q8(f.z); c->b[0] = q8(b.x); c->b[1] = q8(b.y); c->b[2] = q8(b.z);
}
static void text(int x, int y, const char *s, V f) {
  if (y < 0 || y >= H) return;
  for (; *s; s++, x++) if (x >= 0 && x < W) put(x, y, *s, f, v3(.03f, .03f, .07f));
}
static void centre(int y, const char *s, V f) { text((W - (int)strlen(s)) / 2, y, s, f); }

static int project(V p, float *x, float *y, float *z) {
  V d = sub(p, cam.p); *z = dot(d, cam.F); if (*z < .3f) return 0;
  *x = (dot(d, cam.R) / *z / cam.sx + 1) * .5f * W; *y = (1 - dot(d, cam.U) / *z / cam.sy) * .5f * H;
  return 1;
}
static V rayat(int x, int y) {
  float nx = (2 * (x + .5f) / W - 1) * cam.sx, ny = (1 - 2 * (y + .5f) / H) * cam.sy;
  return add(cam.F, add(mul(cam.R, nx), mul(cam.U, ny))); // not normalised: d is view depth
}
static int raybox(V o, V d, V c, V h, float *tn, V *n) {
  float a = -1e9f, b = 1e9f; int ax = 0;
  const float *op = &o.x, *dp = &d.x, *cp = &c.x, *hp = &h.x;
  for (int i = 0; i < 3; i++) {
    float inv = 1 / (fabsf(dp[i]) < 1e-7f ? 1e-7f : dp[i]);
    float t1 = (cp[i] - hp[i] - op[i]) * inv, t2 = (cp[i] + hp[i] - op[i]) * inv;
    if (t1 > t2) { float s = t1; t1 = t2; t2 = s; }
    if (t1 > a) { a = t1; ax = i; }
    if (t2 < b) b = t2;
  }
  if (a > b || a < .05f) return 0;
  *tn = a;
  if (n) { *n = v3(0, 0, 0); (&n->x)[ax] = dp[ax] > 0 ? -1 : 1; }
  return 1;
}
static void drawbox(V c, V h, int id, V eye, float eyed) {
  float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f; int behind = 0;
  for (int i = 0; i < 8; i++) {
    float x, y, z; V k = add(c, v3(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z));
    if (!project(k, &x, &y, &z)) { behind++; continue; }
    x0 = fminf(x0, x); x1 = fmaxf(x1, x); y0 = fminf(y0, y); y1 = fmaxf(y1, y);
  }
  if (behind == 8) return;
  if (behind) { x0 = y0 = 0; x1 = W; y1 = H; }
  int ax = (int)clampf(x0 - 1, 0, W), bx = (int)clampf(x1 + 2, 0, W), ay = (int)clampf(y0 - 1, 0, H), by = (int)clampf(y1 + 2, 0, H);
  for (int y = ay; y < by; y++) for (int x = ax; x < bx; x++) {
    V d = rayat(x, y), n; float t;
    if (!raybox(cam.p, d, c, h, &t, &n) || t >= hits[y][x].d) continue;
    if (t < eyed - 1.2f) { // do not let scenery hide the player
      V k = sub(add(cam.p, mul(d, eyed)), eye);
      if (dot(k, k) < 3.2f) continue;
    }
    Hit *q = &hits[y][x]; q->d = t; q->n = n; q->id = id; q->p = add(cam.p, mul(d, t));
  }
}
static void drawball(V c, float r, float squash, int id) {
  float x, y, z; if (!project(c, &x, &y, &z)) return;
  float rx = r / z / cam.sx * W * .5f + 2, ry = r / z / cam.sy * H * .5f + 2;
  for (int j = (int)fmaxf(0, y - ry); j < H && j <= y + ry; j++)
    for (int i = (int)fmaxf(0, x - rx); i < W && i <= x + rx; i++) {
      V d = rayat(i, j), o = sub(cam.p, c); V d2 = d; o.y /= squash; d2.y /= squash;
      float a = dot(d2, d2), b = dot(o, d2), k = b * b - a * (dot(o, o) - r * r);
      if (k < 0) continue;
      float t = (-b - sqrtf(k)) / a; if (t < .3f || t >= hits[j][i].d) continue;
      Hit *q = &hits[j][i]; q->d = t; q->p = add(cam.p, mul(d, t)); q->id = id;
      V n = sub(q->p, c); n.y /= squash; q->n = norm(n);
    }
}

static V typecolor(const Game *g, int i) {
  switch (g->pl[i].type) {
    case MOVING: return v3(.25f, .75f, 1);
    case CRUMBLE: return v3(.95f, .55f, .25f);
    case BOUNCE: return v3(1, .35f, .8f);
    case CHECK: return i <= g->cp ? v3(.35f, 1, .45f) : v3(.55f, .7f, .55f);
    case GOAL: return v3(1, .85f, .3f);
  }
  return hsv(g->hue + (i % 5) * .025f, .45f, .85f);
}
static float hash2(int a, int b) { uint32_t h = a * 374761393u + b * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return (h ^ (h >> 16)) / 4294967296.0f; }

static void sky(const Game *g, int x, int y, V *f, V *b, char *ch) {
  V d = norm(rayat(x, y)), hor = hsv(g->hue + .45f, .5f, .30f), up = hsv(g->hue + .55f, .7f, .07f);
  *ch = ' ';
  if (d.y < -.015f) { // the sea far below
    float t = (SEA - cam.p.y) / d.y; V p = add(cam.p, mul(d, t));
    float w = sinf(p.x * .55f + g->t * 1.1f + sinf(p.z * .3f) * 2) + sinf(p.z * .8f - g->t * .8f);
    V deep = hsv(g->hue + .52f, .75f, .16f); float fog = 1 - expf(-t * .012f);
    *b = mixv(deep, hor, fog); *f = mixv(hsv(g->hue + .5f, .5f, .55f), hor, fog);
    if (t < 140) *ch = w > 1.35f ? '~' : w > .8f ? '-' : ' ';
    return;
  }
  *b = mixv(hor, up, clampf(d.y * 2.2f, 0, 1)); *f = v3(.7f, .7f, .8f);
  int sx = (int)floorf(atan2f(d.x, d.z) * 38), sy = (int)floorf(d.y * 45);
  float fx = atan2f(d.x, d.z) * 38 - sx, fy = d.y * 45 - sy;
  if (hash2(sx, sy) > .93f && fabsf(fx - .5f) < .22f && fabsf(fy - .5f) < .4f) *ch = hash2(sy, sx) > .6f ? '*' : '.';
}

static void render(const Game *g) {
  static const char ramp[] = ".:-=+*#%@";
  static V pos[MAXP]; int np = g->np;
  V me = add(g->me.p, v3(0, .55f, 0)); float ed = dot(sub(me, cam.p), cam.F);
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { hits[y][x].d = 1e9f; hits[y][x].id = 0; }
  for (int i = 0; i < np; i++) {
    const Plat *p = &g->pl[i]; pos[i] = platpos(p, g->t);
    if (p->ct > 0 && p->ct < .8f) { pos[i].x += sinf(g->t * 70) * .05f; pos[i].z += cosf(g->t * 61) * .05f; }
    if (p->ct >= .8f) { float k = p->ct - .8f; pos[i].y -= 15 * k * k; if (k > 1.6f) { pos[i].y = -1e4f; continue; } }
    drawbox(pos[i], p->h, i + 1, me, i == g->me.last ? 0 : ed);
    if (p->type == STATIC || p->type == CHECK || p->type == GOAL) { // pillar down into the sea
      float top = pos[i].y - p->h.y, hh = (top - SEA + 2) / 2;
      if (hh > 0) drawbox(v3(pos[i].x, top - hh, pos[i].z), v3(p->h.x * .45f, hh, p->h.z * .45f), 500 + i, me, i == g->me.last ? 0 : ed);
    }
  }
  for (int i = 0; i < g->nr; i++) if (!g->ro[i].dead) drawball(rollerpos(g, i), .5f, 1, 1100 + i);
  const Player *m = &g->me;
  if (!m->dead) {
    float sq = 1 - .35f * clampf(m->squash, 0, 1) + clampf(m->v.y, -4, 9) * .018f, run = hypot2(m->v.x, m->v.z);
    V side = v3(m->face.z, 0, -m->face.x); float st = m->ground && run > 1 ? sinf(g->t * 17) * .28f : 0;
    drawball(add(m->p, v3(0, .62f * sq, 0)), .5f, sq, 1000);
    drawball(add(add(m->p, mul(side, .24f)), add(mul(m->face, st), v3(0, .12f, 0))), .19f, .8f, 1001);
    drawball(add(add(m->p, mul(side, -.24f)), add(mul(m->face, -st), v3(0, .12f, 0))), .19f, .8f, 1001);
  }

  V hor = hsv(g->hue + .45f, .5f, .30f);
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
    Hit *q = &hits[y][x]; V f, b; char ch;
    if (!q->id) { sky(g, x, y, &f, &b, &ch); put(x, y, ch, f, b); continue; }
    V col; float tex = 1, light = .34f + .75f * fmaxf(0, dot(q->n, SUN)); char glyph = 0; int i = q->id - 1;
    if (q->id < 1000) {
      int pillar = q->id >= 500; if (pillar) i = q->id - 500;
      const Plat *p = &g->pl[i]; V l = sub(q->p, pos[i]);
      col = pillar ? hsv(g->hue + .05f, .3f, .45f) : typecolor(g, i);
      if (!pillar && q->n.y > .5f) {
        float rim = fminf(p->h.x - fabsf(l.x), p->h.z - fabsf(l.z));
        int chk = ((int)floorf(l.x + 100) + (int)floorf(l.z + 100)) & 1;
        tex = chk ? 1 : .8f;
        if (rim < .16f) tex = 1.3f;
        else if (p->type == BOUNCE) { glyph = '^'; tex = .8f + .3f * sinf(hypot2(l.x, l.z) * 6 - g->t * 9); }
        else if (p->type == CRUMBLE) { if (hash2((int)floorf(l.x * 2.5f), (int)floorf(l.z * 2.5f) + i * 9) > .6f) { tex = .5f; glyph = 'x'; } }
        else if (p->type == MOVING) glyph = fabsf(p->axis.y) > .5f ? '|' : chk ? '<' : '>';
      } else if (q->n.y > -.5f) tex = pillar ? (((int)floorf(q->p.y * 1.5f + 100)) & 1 ? .9f : .7f) : .9f;
      // Sun shadows, plus a dark spot straight below the player to judge landings.
      if (dot(q->n, SUN) > 0) {
        V o = add(q->p, mul(q->n, .03f)); int dark = 0; float t;
        for (int k = 0; k < np && !dark; k++)
          if (k != i && pos[k].y + g->pl[k].h.y > q->p.y && raybox(o, SUN, pos[k], g->pl[k].h, &t, NULL)) dark = 1;
        if (dark) light = .4f;
      }
      if (q->n.y > .5f && !m->dead && q->p.y < m->p.y + .1f) {
        float r = hypot2(q->p.x - m->p.x, q->p.z - m->p.z);
        if (r < .5f) { light *= .25f; glyph = 0; } else if (!m->ground && r < .68f) { light = 1.5f; glyph = 'o'; }
      }
    } else if (q->id == 1000) {
      col = v3(1, 1, 1);
      V side = v3(m->face.z, 0, -m->face.x); float fr = dot(q->n, m->face), sd = dot(q->n, side);
      if (fr > .6f && q->n.y > .0f && q->n.y < .55f && fabsf(fabsf(sd) - .33f) < .17f) { col = v3(.05f, .05f, .1f); glyph = '@'; light = 1; }
      else if (fabsf(q->n.y + .15f) < .16f) col = v3(1, .25f, .25f); // belt
      light = .75f + .5f * light;
    } else if (q->id == 1001) { col = v3(1, .35f, .3f); light = fmaxf(light, .6f); }
    else { // roller
      col = v3(1, .2f, .25f); glyph = q->n.y > .55f ? '^' : 0;
      if (sinf(q->n.x * 9 + g->t * 8) > .5f) col = v3(.35f, .05f, .1f); }
    float lum = light * tex, fog = 1 - expf(-fmaxf(0, q->d - 14) * .022f);
    // Outlines: brighten where a nearer surface meets something else.
    int l = x ? hits[y][x - 1].id : q->id, r = x < W - 1 ? hits[y][x + 1].id : q->id, u = y ? hits[y - 1][x].id : q->id;
    if (!glyph && q->id < 500) {
      if (u != q->id && hits[y - 1][x].d > q->d) { glyph = '='; lum *= 1.25f; }
      else if ((l != q->id && hits[y][x - 1].d > q->d) || (r != q->id && hits[y][x + 1].d > q->d)) { glyph = '|'; lum *= 1.15f; }
    }
    ch = glyph ? glyph : ramp[(int)clampf(lum * 7.2f, 0, 8)];
    V base = mul(col, lum);
    f = mixv(mul(base, 1.1f), hor, fog); b = mixv(mul(base, .48f), hor, fog); put(x, y, ch, f, b);
  }

  // Coins, goal gem, checkpoint flags and particles as flat sprites.
  for (int i = 0; i < g->nc; i++) {
    if (g->co[i].got) continue;
    float x, y, z, s = fabsf(cosf(g->t * 3 + i * .4f)); V p = g->co[i].p; p.y += sinf(g->t * 2.5f + i * .5f) * .1f;
    if (!project(p, &x, &y, &z) || z > 60 || z < 4) continue;
    float rx = fmaxf(.5f, .32f * s / z / cam.sx * W * .5f), ry = fmaxf(.5f, .34f / z / cam.sy * H * .5f);
    for (int j = (int)ceilf(y - ry - .5f); j <= y + ry - .5f; j++) for (int k = (int)ceilf(x - rx - .5f); k <= x + rx - .5f; k++) {
      if (j < 0 || k < 0 || j >= H || k >= W || hits[j][k].d < z) continue;
      float a = (k + .5f - x) / rx, c = (j + .5f - y) / ry; if (a * a + c * c > 1.2f) continue;
      put(k, j, s < .35f ? '|' : z > 22 ? 'o' : '$', v3(1, .95f, .45f), z > 22 ? v3(.35f, .28f, .05f) : v3(.7f, .52f, .08f)); hits[j][k].d = z;
    }
  }
  V gp = goalpos(g); float x, y, z;
  if (project(gp, &x, &y, &z)) {
    float s = .6f * (1 + .1f * sinf(g->t * 4)), rx = fmaxf(1, s / z / cam.sx * W * .5f), ry = fmaxf(1, 1.3f * s / z / cam.sy * H * .5f);
    for (int j = 0; j < H; j++) for (int k = (int)fmaxf(0, x - rx); k <= x + rx && k < W; k++) {
      if (hits[j][k].d < z) continue;
      float e = fabsf(k + .5f - x) / rx + fabsf(j + .5f - y) / ry;
      if (e < 1.05f) put(k, j, "*+#%"[(k + j + (int)(g->t * 8)) & 3], v3(1, 1, .85f), v3(.95f, .65f, .15f));
      else if (j < y && fabsf(k + .5f - x) < fmaxf(.6f, rx * .3f)) { Cell *c = &fb[j][k]; put(k, j, ':', v3(1, .9f, .5f), v3(c->b[0] / 255.f + .25f, c->b[1] / 255.f + .2f, c->b[2] / 255.f + .05f)); }
    }
  }
  for (int i = 1; i < np; i++) {
    if (g->pl[i].type != CHECK) continue;
    V c = pos[i]; float tp = c.y + g->pl[i].h.y, x2, y2, z2; int on = i <= g->cp;
    V foot = v3(c.x + g->pl[i].h.x - .3f, tp, c.z + g->pl[i].h.z - .3f);
    if (!project(foot, &x, &y, &z) || !project(add(foot, v3(0, 2.2f, 0)), &x2, &y2, &z2)) continue;
    int fw = (int)fmaxf(2, 1.1f / z / cam.sx * W * .5f), fh = (int)fmaxf(1, (y - y2) * .35f), px = (int)x;
    for (int j = (int)y2; j <= (int)y; j++) for (int k = px; k <= px + fw; k++) {
      if (j < 0 || k < 0 || j >= H || k >= W || hits[j][k].d < z || (k > px && j >= (int)y2 + fh)) continue;
      if (k == px) put(k, j, '|', v3(.9f, .9f, .9f), v3(.25f, .25f, .25f));
      else put(k, j, on ? '#' : '-', on ? v3(.6f, 1, .6f) : v3(.7f, .7f, .7f), on ? v3(.1f, .6f, .2f) : v3(.3f, .3f, .3f));
    }
  }
  for (int i = 0; i < npart; i++) {
    if (!project(parts[i].p, &x, &y, &z)) continue;
    int k = (int)x, j = (int)y; if (k < 0 || j < 0 || k >= W || j >= H || hits[j][k].d < z - .5f) continue;
    fb[j][k].ch = parts[i].life > .35f ? '*' : '.'; fb[j][k].f[0] = q8(parts[i].col.x); fb[j][k].f[1] = q8(parts[i].col.y); fb[j][k].f[2] = q8(parts[i].col.z);
  }
}

static void burst(V p, V col, int n, float sp) {
  for (int i = 0; i < n && npart < 200; i++) {
    float a = (float)rand() / RAND_MAX * 2 * PI, u = (float)rand() / RAND_MAX;
    parts[npart++] = (Part){p, v3(cosf(a) * sp * u, sp * (1 - u) + 1, sinf(a) * sp * u), col, .4f + .4f * u};
  }
}
static V foc; // smoothed point the camera follows
static void aim(V from, V at) {
  cam.p = from; cam.F = norm(sub(at, from)); cam.R = norm(v3(cam.F.z, 0, -cam.F.x));
  cam.U = norm(sub(v3(0, 1, 0), mul(cam.F, cam.F.y)));
}
static void camera(const Game *g, float dt, float turn, int snap) {
  static float idle, fy; const Player *m = &g->me;
  V jump = sub(m->p, foc); if (hypot2(jump.x, jump.z) > 5) snap = 1; // respawned: cut, do not sweep
  int a = m->last, b = a + 2 < g->np ? a + 2 : g->np - 1; V d = sub(g->pl[b].c, g->pl[a].c);
  float want = a == b ? cam.yaw : atan2f(d.x, d.z);
  idle = turn ? 0 : idle + dt; cam.yaw += turn * 2.4f * dt;
  float k = snap ? 1 : idle > 1.5f ? 1 - expf(-dt * 1.1f) : 0, diff = remainderf(want - cam.yaw, 2 * PI);
  cam.yaw += diff * k;
  float ks = snap ? 1 : 1 - expf(-dt * 10), kv = snap ? 1 : 1 - expf(-dt * (m->ground || m->p.y < fy || m->p.y > fy + 1.6f ? 7 : 2.5f));
  foc.x = mixf(foc.x, m->p.x, ks); foc.z = mixf(foc.z, m->p.z, ks); fy = mixf(fy, m->p.y, kv); foc.y = fy;
  V f = v3(sinf(cam.yaw), 0, cosf(cam.yaw));
  cam.p = add(foc, add(mul(f, -6.8f), v3(0, 4.7f, 0)));
  cam.F = norm(sub(add(foc, add(mul(f, 3), v3(0, .6f, 0))), cam.p));
  cam.R = v3(f.z, 0, -f.x); cam.U = norm(sub(v3(0, 1, 0), mul(cam.F, cam.F.y)));
  cam.sy = .60f; cam.sx = cam.sy * W / (2.0f * H);
}

// Film angles for demo mode; runs after camera(), which keeps foc and yaw fresh.
enum { CHASE, ORBIT, SIDE, ABOVE, FRONT, TRACKSIDE, ANGLES };
static struct { int kind, sign; float t, len, phase; V spot; } film;
static void cut(int kind) {
  V f = v3(sinf(cam.yaw), 0, cosf(cam.yaw)), s = v3(f.z, 0, -f.x);
  film.kind = kind; film.sign = rand() & 1 ? 1 : -1; film.t = 0; film.len = 4 + rand() % 30 / 10.0f; film.phase = rand() % 628 / 100.0f;
  film.spot = add(foc, add(mul(f, 10), add(mul(s, 6.0f * film.sign), v3(0, 4.5f, 0))));
}
static void demofilm(float dt) {
  V f = v3(sinf(cam.yaw), 0, cosf(cam.yaw)), s = mul(v3(f.z, 0, -f.x), (float)film.sign), body = add(foc, v3(0, .8f, 0));
  film.t += dt;
  V away = sub(film.spot, foc); int lost = film.kind == TRACKSIDE && dot(away, away) > 20 * 20;
  if (film.t > film.len || lost) { cut((film.kind + 1 + rand() % (ANGLES - 1)) % ANGLES); demofilm(0); return; }
  switch (film.kind) {
    case ORBIT: { float a = film.phase + film.t * .6f * film.sign; aim(add(foc, v3(sinf(a) * 7, 3.6f, cosf(a) * 7)), body); break; }
    case SIDE: aim(add(foc, add(mul(s, 9), v3(0, 2.6f, 0))), add(body, mul(f, 1.5f))); break;
    case ABOVE: aim(add(foc, add(mul(f, -3), v3(0, 14, 0))), add(foc, mul(f, 2.5f))); break;
    case FRONT: aim(add(foc, add(mul(f, 6.5f), add(mul(s, 1.5f), v3(0, 2.4f, 0)))), body); break;
    case TRACKSIDE: aim(film.spot, body); break;
  }
}

// ---------------------------------------------------------------- console
static HANDLE hin, hout; static DWORD oldin, oldout; static char *out; static int alive = 0;
static uint8_t down[256], hit[256]; static int anykey; static float until[256]; static float downat[256];

static void restore(void) {
  if (!alive) return;
  alive = 0; DWORD n;
  const char *s = "\x1b[?2026l\x1b[0m\x1b[?25h\x1b[?1049l"; WriteFile(hout, s, (DWORD)strlen(s), &n, NULL);
  SetConsoleMode(hin, oldin); SetConsoleMode(hout, oldout); timeEndPeriod(1);
}
static BOOL WINAPI onclose(DWORD t) { (void)t; restore(); return FALSE; }
static int start(void) {
  hin = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  hout = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  if (!GetConsoleMode(hin, &oldin) || !GetConsoleMode(hout, &oldout)) return 0;
  SetConsoleMode(hin, ENABLE_EXTENDED_FLAGS | ENABLE_WINDOW_INPUT | ENABLE_MOUSE_INPUT);
  SetConsoleMode(hout, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN);
  timeBeginPeriod(1); alive = 1; atexit(restore); SetConsoleCtrlHandler(onclose, TRUE);
  DWORD n; const char *s = "\x1b[?1049h\x1b[?25l\x1b[2J\x1b]0;hopscii\x07"; WriteFile(hout, s, (DWORD)strlen(s), &n, NULL);
  return 1;
}
static double clockf(void);
static void size(void) {
  CONSOLE_SCREEN_BUFFER_INFO i; if (!GetConsoleScreenBufferInfo(hout, &i)) return;
  int w = i.srWindow.Right - i.srWindow.Left + 1, h = i.srWindow.Bottom - i.srWindow.Top + 1;
  if (w > MAXW) w = MAXW;
  if (h > MAXH) h = MAXH;
  if (w != W || h != H) { W = w; H = h; full = 1; }
  static float next, resized; float now = (float)clockf();
  if (full) resized = now + 1;
  if (now > next || now < resized) { repaint = 1; next = now + 2; }
}
static void input(float now) {
  INPUT_RECORD r[64]; DWORD n;
  memset(hit, 0, sizeof hit); anykey = 0;
  while (GetNumberOfConsoleInputEvents(hin, &n) && n && ReadConsoleInputW(hin, r, 64, &n)) for (DWORD i = 0; i < n; i++) {
    if (r[i].EventType == FOCUS_EVENT && !r[i].Event.FocusEvent.bSetFocus) memset(down, 0, sizeof down);
    if (r[i].EventType == MOUSE_EVENT && !r[i].Event.MouseEvent.dwEventFlags && r[i].Event.MouseEvent.dwButtonState) anykey = 1;
    if (r[i].EventType != KEY_EVENT) continue;
    int k = r[i].Event.KeyEvent.wVirtualKeyCode & 255;
    if (r[i].Event.KeyEvent.bKeyDown) {
      if (k == 'C' && (r[i].Event.KeyEvent.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED))) hit[VK_ESCAPE] = 1;
      if (k != VK_CONTROL && k != VK_MENU && k != VK_SHIFT && k != VK_LWIN && k != VK_RWIN) anykey = 1;
      if (!down[k]) { hit[k] = 1; downat[k] = now; }
      down[k] = 1; until[k] = 0;
    } else if (now - downat[k] < .012f || until[k]) {
      // Some terminals fake the release right after the press. Hold briefly, and
      // for as long as the key really is down.
      until[k] = now + .14f;
    } else down[k] = 0;
  }
  for (int k = 0; k < 256; k++) if (until[k] && now > until[k]) {
    if (GetAsyncKeyState(k) & 0x8000) continue;
    down[k] = 0; until[k] = 0;
  }
}
static int num(char *p, int v) { // decimal, no sprintf in the hot loop
  int n = 0; if (v >= 100) p[n++] = '0' + v / 100;
  if (v >= 10) p[n++] = '0' + v / 10 % 10;
  p[n++] = '0' + v % 10; return n;
}
static int encode(char *o) { // only the cells that changed since the last frame
  char *p = o; int cx = -1, cy = -1; uint8_t cf[3], cb[3]; int have = 0;
  p += sprintf(p, "\x1b[?2026h%s", full ? "\x1b[0m\x1b[2J" : "");
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
    Cell *c = &fb[y][x]; if (!full && !repaint && !memcmp(c, &prev[y][x], sizeof *c)) continue;
    prev[y][x] = *c;
    if (cx != x || cy != y) p += sprintf(p, "\x1b[%d;%dH", y + 1, x + 1);
    int nf = !have || (c->ch != ' ' && memcmp(cf, c->f, 3)), nb = !have || memcmp(cb, c->b, 3);
    if (nf || nb) {
      *p++ = 27; *p++ = '[';
      if (nf) { memcpy(p, "38;2;", 5); p += 5; for (int i = 0; i < 3; i++) { p += num(p, c->f[i]); *p++ = ';'; } memcpy(cf, c->f, 3); }
      if (nb) { memcpy(p, "48;2;", 5); p += 5; for (int i = 0; i < 3; i++) { p += num(p, c->b[i]); *p++ = ';'; } memcpy(cb, c->b, 3); }
      p[-1] = 'm'; have = 1;
    }
    *p++ = c->ch; cx = x + 1; cy = y;
  }
  full = repaint = 0; p += sprintf(p, "\x1b[?2026l"); return (int)(p - o);
}
static void hud(const Game *g, int level, uint32_t seed, float time, int demo) {
  char s[256]; V white = v3(.95f, .95f, 1);
  snprintf(s, sizeof s, " Level %d   $ %d/%d   Falls %d   %d:%02d   Seed %u%s ", level, g->coins, g->nc, g->deaths, (int)time / 60, (int)time % 60, seed, demo ? "   DEMO" : "");
  text(1, 0, s, white);
  int w = W / 3; if (w > 40) w = 40;
  if ((int)strlen(s) + w + 6 < W) {
    char b[64]; int k = g->me.last * (w - 1) / (g->np - 1);
    for (int i = 0; i < w; i++) b[i] = i == k ? 'o' : i < k ? '=' : '.';
    b[w - 1] = k == w - 1 ? 'o' : '*'; b[w] = 0; text(W - w - 2, 0, b, v3(1, .85f, .4f));
  }
}

static double clockf(void) { static LARGE_INTEGER f, s; LARGE_INTEGER n; QueryPerformanceCounter(&n); if (!f.QuadPart) { QueryPerformanceFrequency(&f); s = n; } return (double)(n.QuadPart - s.QuadPart) / f.QuadPart; }

static void effects(const Game *g) {
  V p = g->me.p;
  if (g->ev & EV_COIN) burst(add(p, v3(0, .8f, 0)), v3(1, .9f, .3f), 6, 3);
  if (g->ev & EV_LAND) burst(p, v3(.8f, .8f, .8f), 6, 2);
  if (g->ev & EV_BOUNCE) burst(p, v3(1, .5f, .9f), 14, 5);
  if (g->ev & (EV_STOMP | EV_DIE)) burst(p, v3(1, .4f, .3f), 26, 6);
  if (g->ev & EV_CHECK) burst(add(p, v3(0, 1, 0)), v3(.4f, 1, .5f), 24, 6);
  if (g->ev & EV_WIN) burst(add(p, v3(0, 1, 0)), v3(1, .9f, .4f), 70, 8);
}
static void partstep(float dt) {
  for (int i = 0; i < npart; i++) {
    parts[i].life -= dt; parts[i].v.y -= 9 * dt; parts[i].p = add(parts[i].p, mul(parts[i].v, dt));
    if (parts[i].life <= 0) parts[i--] = parts[--npart];
  }
}

#define IDLE_SECONDS 15
static int selftest(int level, int n, uint32_t base) {
  int rolls = 0, worst = 0, fell = 0; float tmin = 1e9f, tmax = 0; double slow = 0; static Game g;
  for (int i = 0; i < n; i++) {
    double t0 = clockf(); int a = generate(&g, base + i, level); double dt = clockf() - t0; if (dt > slow) slow = dt;
    int d = 0; float t = prove(&g, &d); rolls += a; if (a > worst) worst = a; fell += d;
    if (t <= 0) { printf("level %d seed %u: NOT BEATEN\n", level, base + i); return 1; }
    tmin = fminf(tmin, t); tmax = fmaxf(tmax, t);
  }
  printf("level %2d: %d/%d beaten, %.2f rolls avg (max %d), bot %.0f-%.0fs, %.2f falls, slowest generation %.0f ms\n", level, n, n, (float)rolls / n, worst, tmin, tmax, (float)fell / n, slow * 1000);
  return 0;
}

int main(int argc, char **argv) {
  uint32_t seed = 0; int level = 1, demo = 0, seeded = 0, mylevel; uint32_t myseed; static Game g;
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
    if (!strcmp(a, "--seed") && i + 1 < argc) { seed = strtoul(argv[++i], NULL, 10); seeded = 1; }
    else if (!strcmp(a, "--level") && i + 1 < argc) { level = atoi(argv[++i]); if (level < 1) level = 1; }
    else if (!strcmp(a, "--demo")) demo = 1;
    else if (!strcmp(a, "--selftest")) return selftest(level, i + 1 < argc ? atoi(argv[i + 1]) : 100, seed ? seed : 1);
    else if (!strcmp(a, "--shot") && i + 3 < argc) { // bot plays N ticks, dump one frame: char + colours
      W = atoi(argv[i + 1]); H = atoi(argv[i + 2]); int n = atoi(argv[i + 3]); Bot b = {0};
      if (W < 20 || W > MAXW || H < 10 || H > MAXH) return 1;
      generate(&g, seed, level); camera(&g, 0, 0, 1);
      for (int k = 0; k < n && !g.me.won; k++) { float x, z; int p; botplay(&g, &b, &x, &z, &p); step(&g, x, z, p, 1); effects(&g); if (k % 3 == 0) { camera(&g, DT * 3, 0, 0); partstep(DT * 3); } }
      if (i + 4 < argc) { cut(atoi(argv[i + 4])); film.len = 99; demofilm(.5f); }
      double t0 = clockf(); render(&g); double t1 = clockf(); out = malloc(W * H * 60 + 99); full = 1; int len = encode(out);
      hud(&g, level, seed, g.t, 0); fprintf(stderr, "render %.2f ms, full frame %d KB\n", (t1 - t0) * 1000, len / 1024);
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { Cell *c = &fb[y][x]; printf("%d %d %d %d %d %d %d\n", c->ch, c->f[0], c->f[1], c->f[2], c->b[0], c->b[1], c->b[2]); }
      return 0;
    } else {
      printf("hopscii - a 3D ASCII platformer with random levels\n\nUsage: hopscii [--seed N] [--level N] [--demo]\n\n"
             "Move   WASD or arrow keys        Jump    Space (hold for a higher jump)\nCamera Q / E                     Pause   P\n"
             "Retry  R (last checkpoint)       Skip    N (new random level)\nQuit   Esc or Ctrl-C\n\n"
             "--seed N   replay the levels of a seed (shown at the top while playing)\n--level N  start at a harder level\n--demo     start in demo mode: the bot plays until you press a key\n\nLeave a level untouched for 15 seconds and the game starts playing itself.\nPress any key or click to get your own level back.\n");
      return strcmp(a, "--help") && strcmp(a, "-h") ? 1 : 0;
    }
  }
  if (!seeded) { LARGE_INTEGER q; QueryPerformanceCounter(&q); seed = (uint32_t)((q.QuadPart ^ GetTickCount64() * 2654435761u ^ GetCurrentProcessId() * 7919u) % 1000000); }
  if (!start()) { fprintf(stderr, "hopscii needs a real terminal window (Windows Terminal, PowerShell or cmd).\n"); return 1; }
  out = malloc(MAXW * MAXH * 60 + 99);
  // Attract mode (demo): the bot plays random levels until someone touches a key.
  // The player's own level waits in myseed/mylevel and restarts untouched.
  myseed = seed; mylevel = level; srand(seed);
  generate(&g, seed, level);
  int pause = 0, moved = 0, snap = 1; float idle = 0; float acc = 0, time = 0, msgt = 0; const char *msg = ""; Bot bot = {0}; double lastt = clockf();
  for (;;) {
    double now = clockf(); float dt = (float)(now - lastt); lastt = now; if (dt > .1f) dt = .1f;
    input((float)now); size();
    if (hit[VK_ESCAPE]) break;
    if (W < 40 || H < 15) {
      if (W > 0 && H > 0) { memset(fb, 0, sizeof fb); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) fb[y][x].ch = ' '; centre(H / 2, "Make the window bigger", v3(1, 1, 1)); DWORD n; WriteFile(hout, out, encode(out), &n, NULL); }
      Sleep(50); continue;
    }
    int fresh = 0;
    if (demo && anykey) { // hand over to the player; this key press only wakes the game
      demo = 0; seed = myseed; level = mylevel; fresh = 1; memset(hit, 0, sizeof hit);
    }
    idle = anykey || moved || pause ? 0 : idle + dt;
    if (!demo && idle > IDLE_SECONDS) {
      demo = 1; idle = 0; myseed = seed; mylevel = level; fresh = 1;
      seed = (uint32_t)(rand() * 31 + rand()) % 1000000; level = 1 + rand() % 6;
    }
    if (hit['P']) pause = !pause;
    if (hit['R'] && !g.me.won) respawn(&g);
    int next = g.me.won && g.me.wont > (demo ? 2.5f : .8f) && (demo || hit[VK_SPACE] || hit[VK_RETURN]);
    if (next || hit['N'] || fresh) {
      if (fresh) ; else if (demo) { seed = (uint32_t)(rand() * 31 + rand()) % 1000000; level = 1 + rand() % 6; }
      else if (next) level++; else { seed = (seed * 48271u + 11) % 1000000; }
      generate(&g, seed, level); time = 0; npart = 0; snap = 1; acc = 0; memset(&bot, 0, sizeof bot); hit[VK_SPACE] = 0; pause = 0; moved = 0; msgt = 0; lastt = clockf();
    }
    float turn = (float)(down['E'] - down['Q']);
    float mx = (float)((down['D'] | down[VK_RIGHT]) - (down['A'] | down[VK_LEFT])), mz = (float)((down['W'] | down[VK_UP]) - (down['S'] | down[VK_DOWN]));
    float l = hypot2(mx, mz); if (l > 1) { mx /= l; mz /= l; }
    if (!demo && (l > 0 || hit[VK_SPACE])) moved = 1;
    float ix = sinf(cam.yaw) * mz + cosf(cam.yaw) * mx, iz = cosf(cam.yaw) * mz - sinf(cam.yaw) * mx;
    int press = hit[VK_SPACE];
    if (!pause) {
      if (!g.me.won) time += dt;
      acc += dt;
      if (acc < DT && press && !demo) g.me.buffer = .12f;
      while (acc >= DT) {
        acc -= DT; int p = press, h = down[VK_SPACE]; press = 0;
        if (demo) { botplay(&g, &bot, &ix, &iz, &p); h = 1; }
        step(&g, ix, iz, p, h); effects(&g);
        if (g.ev & EV_CHECK) { msg = "Checkpoint!"; msgt = 1.5f; }
        if (g.ev & EV_STOMP) { msg = "Stomp!"; msgt = .8f; }
      }
      partstep(dt); msgt -= dt;
    }
    camera(&g, dt, turn, snap);
    if (demo) { if (snap) cut(rand() % ANGLES); demofilm(pause ? 0 : dt); }
    snap = 0;
    render(&g); hud(&g, level, seed, time, demo);
    if (pause) centre(H / 2, "  PAUSED - press P to continue  ", v3(1, 1, 1));
    else if (g.me.won) {
      char s[120]; snprintf(s, sizeof s, "  LEVEL %d CLEAR!   %d/%d coins   %d falls   %d:%02d  ", level, g.coins, g.nc, g.deaths, (int)time / 60, (int)time % 60);
      centre(H / 3, s, v3(1, .9f, .4f)); if (!demo) centre(H / 3 + 1, "  Space: next level  ", v3(.8f, .8f, .9f));
    } else if (msgt > 0) centre(H / 4, msg, v3(.6f, 1, .6f));
    if (demo && fmodf((float)now, 1.2f) < .8f) {
      centre(H / 4 + 2, "                                  ", v3(1, 1, 1)); centre(H / 4 + 3, "   D E M O  -  PRESS ANY KEY      ", v3(1, .9f, .4f)); centre(H / 4 + 4, "                                  ", v3(1, 1, 1));
    }
    if (!demo && (!moved || time < 6) && !g.me.won) centre(H - 1, " WASD move | Space jump | Q/E camera | R retry | N new | P pause | Esc quit ", v3(.75f, .75f, .85f));
    DWORD n; WriteFile(hout, out, encode(out), &n, NULL);
    double used = clockf() - now; if (used < 1 / 60.0) Sleep((DWORD)((1 / 60.0 - used) * 1000));
  }
  restore(); return 0;
}
