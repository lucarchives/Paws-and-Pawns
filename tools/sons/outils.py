"""Briques de synthèse : aucun enregistrement, tout est calculé. 48 kHz, mono."""
import math, random
RATE = 48000
TAU = 2 * math.pi
NOTE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
def hz(n):
    if isinstance(n, (int, float)): return 440 * 2 ** ((n - 69) / 12)
    m = NOTE[n[0]] + (1 if '#' in n else 0) + 12 * (int(n[-1]) + 1)
    return 440 * 2 ** ((m - 69) / 12)

def kf(t, p, smooth=True):
    """Valeur au temps t d'une liste de points (temps, valeur)."""
    if not isinstance(p, (list, tuple)): return p
    if t <= p[0][0]: return p[0][1]
    for (a, x), (b, y) in zip(p, p[1:]):
        if t < b:
            q = (t - a) / (b - a)
            if smooth: q = q * q * (3 - 2 * q)
            return x + (y - x) * q
    return p[-1][1]

def mix(*parts):
    """mix((quand, son, volume), ...)"""
    n = max(int(RATE * p[0]) + len(p[1]) for p in parts); out = [0.0] * n
    for p in parts:
        o, g = int(RATE * p[0]), p[2] if len(p) > 2 else 1
        for i, v in enumerate(p[1]): out[o + i] += v * g
    return out

def gain(x, p):
    if not isinstance(p, (list, tuple)): return [v * p for v in x]
    out = [0.0] * len(x)
    for i in range(0, len(x), 32):
        a, b = kf(i / RATE, p), kf((i + 32) / RATE, p)
        for j in range(i, min(i + 32, len(x))): out[j] = x[j] * (a + (b - a) * (j - i) / 32)
    return out

def modes(d, table, attack=.0006):
    """Corps frappé : des modes (fréquence, amortissement en s, force) qui s'éteignent."""
    n = int(RATE * d); out = [0.0] * n
    for f, tau, amp in table:
        if f > RATE * .45: continue
        r = math.exp(-1 / (tau * RATE)); c = 2 * r * math.cos(TAU * f / RATE); r2 = r * r; y1, y2 = 0.0, -amp * math.sin(TAU * f / RATE) / r
        m = min(n, int(tau * RATE * 9))
        y1, y2 = 0.0, -amp * math.sin(TAU * f / RATE) / r
        for i in range(m):
            y = c * y1 - r2 * y2; y2 = y1; y1 = y; out[i] += y
    k = int(attack * RATE)
    for i in range(min(k, n)): out[i] *= i / k
    return out

def svf(x, f, q=.7, kind='bp'):
    """Filtre à variables d'état ; f et q peuvent bouger dans le temps."""
    out = [0.0] * len(x); a = b = 0.0
    for i in range(0, len(x), 24):
        t = i / RATE; g = math.tan(math.pi * min(kf(t, f), RATE * .45) / RATE); k = 1 / kf(t, q); a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2
        for j in range(i, min(i + 24, len(x))):
            v3 = x[j] - b; v1 = a1 * a + a2 * v3; v2 = b + a2 * a + a3 * v3; a = 2 * v1 - a; b = 2 * v2 - b
            out[j] = k * v1 if kind == 'bp' else v2 if kind == 'lp' else x[j] - k * v1 - v2
    return out

def noise(d, seed=1):
    r = random.Random(seed); return [r.uniform(-1, 1) for _ in range(int(RATE * d))]
def air(d, f, q, amp, seed=1, kind='bp'): return gain(svf(noise(d, seed), f, q, kind), amp)

# Les instruments de la valse : célesta, piano étouffé, contrebasse.
def celesta(n, d=.8, vel=1, soft=1):
    f = hz(n); q = min(1.1, d * .5) * (440 / f) ** .35; v = vel * soft
    return gain(modes(d, [(f, q, 1), (f * 2, q * .5, .05), (f * 4, q * .24, .15 * v), (f * 8, .05, .025 * v)], .003), [(0, vel), (max(.02, d - .14), vel), (d, 0)])
def piano(n, d=.8, vel=.6):
    f = hz(n); t = []
    for k in range(1, 10):
        g = f * k * math.sqrt(1 + .0004 * k * k)
        if g < 5000: t += [(g * .9997, 1.7 / (1 + .45 * k) * (261 / f) ** .5, .5 * math.exp(-.62 * (k - 1))), (g * 1.0003, 1.7 / (1 + .45 * k) * (261 / f) ** .5, .5 * math.exp(-.62 * (k - 1)))]
    x = mix((0, modes(d, t, .007)), (0, air(.05, 260, .7, [(0, 0), (.004, .2), (.04, 0)], int(f)))); return gain(svf(x, 1500 + 1100 * vel, .7, 'lp'), [(0, vel), (max(.02, d - .16), vel), (d, 0)])
def basse(n, d=.9, vel=.8):
    f = hz(n); a = [1, .62, .42, .24, .15, .09, .05, .03]; x = modes(d, [(f * (k + 1), 1 / (1.1 + .95 * k), a[k]) for k in range(8)], .011); return gain(mix((0, svf(x, 1300, .7, 'lp')), (0, air(.03, 480, .7, [(0, .2), (.028, 0)], int(f)))), [(0, vel), (d - .1, vel), (d, 0)])

def marimba(n, d=.7, vel=1, soft=1):
    f = hz(n); tau = .24 * (330 / f) ** .55
    body = modes(d, [(f, tau, 1), (f * 3.93, tau * .22, .3 * vel * soft), (f * 9.4, tau * .07, .1 * vel * soft)], .0012)
    click = air(.012, 1800, .7, [(0, .22 * vel * soft), (.009, 0)], int(f))
    return mix((0, body), (0, click))

def bell(n, d=1.1, bright=1):
    f = hz(n); return modes(d, [(f, .34, 1), (f * 2.0, .22, .3), (f * 3.01, .12, .2 * bright), (f * 5.4, .05, .12 * bright)], .0015)

def pizz(n, d=.8, damp=.5, seed=3, tone=.5):
    """Corde pincée (Karplus-Strong)."""
    f = hz(n); p = RATE / f - .5; N = int(p); frac = p - N; r = random.Random(seed + int(f)); buf = [r.uniform(-1, 1) for _ in range(N + 1)]
    for _ in range(2): buf = [buf[i] * .5 + buf[i - 1] * .5 for i in range(N + 1)]
    m = sum(buf) / len(buf); buf = [v - m for v in buf]; g = math.exp(-1 / (f * damp)); out = []; last = 0.0; L = N + 1
    for i in range(int(RATE * d)):
        a, b = buf[i % L], buf[(i + 1) % L]; v = a + (b - a) * (1 - frac) if False else b * (1 - frac) + a * frac
        y = g * (v * (1 - tone * .5) + last * tone * .5); last = v; out.append(b); buf[i % L] = y
    return mix((0, gain(svf(out, 3200, .6, 'lp'), [(0, 0), (.002, 1), (d - .06, 1), (d, 0)])))

# La voix du chat. Formants d'une gorge deux fois plus courte que la nôtre.
VOWEL = {
    'm': [(430, 200, 1), (1500, 500, .05), (4200, 900, .02)],
    'i': [(560, 260, .8), (3500, 480, .8), (5000, 800, .4)],
    'e': [(820, 320, 1), (3000, 480, .75), (4700, 800, .35)],
    'a': [(1250, 420, 1), (2250, 460, .8), (4500, 800, .35)],
    'o': [(860, 300, 1), (1650, 380, .5), (4100, 800, .16)],
    'u': [(560, 220, 1), (1250, 320, .3), (3800, 800, .07)],
}
def voice(d, f0, vowels, amp, tilt=1.05, breath=.05, vib=0, vibhz=6, rough=0, roll=None, seed=1, size=1.0):
    """f0, amp : points dans le temps. vowels : [(temps, 'a'), ...]. roll : (Hz, profondeur) pour le roulement."""
    n = int(RATE * d); out = [0.0] * n; r = random.Random(seed); STEP = 96; H = 40; prev = None; ph = 0.0; jit = 0.0; pts = [(t, VOWEL[v]) for t, v in vowels]
    def shape(t):
        for (a, x), (b, y) in zip(pts, pts[1:]):
            if t < b:
                q = max(0, (t - a) / (b - a)); q = q * q * (3 - 2 * q); return [tuple(u + (w - u) * q for u, w in zip(p, s)) for p, s in zip(x, y)]
        return pts[-1][1]
    env = []; phase = [0.0]; sub = r.random()
    for b in range(0, n, STEP):
        t = b / RATE; fm = shape(t); jit = jit * .9 + r.gauss(0, .0025 + .02 * rough); f = kf(t, f0) * (1 + vib * math.sin(TAU * vibhz * t) + jit); a = kf(t, amp) * (1 + (.03 + .25 * rough) * r.gauss(0, 1))
        if roll: a *= 1 - roll[1] * (.5 + .5 * math.cos(TAU * roll[0] * t)) ** 2
        tl = kf(t, tilt); row = []
        for k in range(1, H + 1):
            x = k * f
            if x > 11000: row.append(0.0); continue
            h = sum(A / math.sqrt(1 + ((x - F * size) / (B * size * .5)) ** 2) for F, B, A in fm) + .015
            row.append(a * h / k ** (tl - 1) * (1 / k ** .55))
        if prev is None: prev = [0.0] * H; pf = f
        end = min(STEP, n - b)
        for j in range(end):
            q = j / STEP; ph += TAU * (pf + (f - pf) * q) / RATE; s = 0.0; c1 = math.cos(ph) * 2; s0, s1 = 0.0, math.sin(ph)
            for k in range(H):
                v = prev[k]; w = row[k]
                if v or w: s += (v + (w - v) * q) * s1
                elif k * f > 11000: break
                s0, s1 = s1, c1 * s1 - s0
            if rough: s *= 1 + rough * math.sin(ph * .5 + sub)
            out[b + j] = s
        prev, pf = row, f; env.append((t, a))
    if breath:
        nz = noise(d, seed + 9); wet = [0.0] * n
        for i in range(3):
            fp = [(t, v[i][0] * size) for t, v in pts]; w = svf(nz, fp, 3); g = [1, .7, .5][i]
            for j in range(n): wet[j] += w[j] * g
        wet = gain(wet, amp)
        out = [o + breath * 6 * w for o, w in zip(out, wet)]
    return out

def purr(d, amp=1, rate=25.5, seed=5):
    """Ronronnement : une rafale de petits souffles, qui change de couleur à l'inspiration."""
    n = int(RATE * d); r = random.Random(seed); out = [0.0] * n; t = 0.0
    while t < d - .05:
        cyc = (t % 1.5) / 1.5; into = cyc > .58; hz_ = rate * (1.1 if into else 1); edge = min(1, (cyc if not into else cyc - .58) * 14 + .15, ((.58 - cyc) if not into else (1 - cyc)) * 14 + .15); force = edge * (.55 if into else 1) * r.uniform(.8, 1.15)
        f = 1.25 if into else 1
        burst = modes(.06, [(88 * f, .011, 1), (210 * f, .008, .85), (430 * f, .0055, .65), (760 * f, .004, .42), (1350 * f, .0028, .25)], .0015); puff = air(.03, 900 * f, .6, [(0, 0), (.004, .5), (.024, 0)], r.randrange(9999))
        o = int(t * RATE)
        for x in (burst, puff):
            for i, v in enumerate(x):
                if o + i < n: out[o + i] += v * force
        t += 1 / hz_ * r.uniform(.96, 1.04)
    return gain(out, amp)

def scratch(d, f1, f2, seed=1, grain=330):
    """Un coup de griffe : souffle râpeux qui accroche le bois."""
    x = svf(noise(d, seed), [(0, f1), (d, f2)], 1.3); y = svf(noise(d, seed + 1), [(0, f1 * .45), (d, f2 * .45)], 2); r = random.Random(seed); out = []; e = 0.0; nxt = 0
    for i in range(len(x)):
        if i >= nxt: e = r.uniform(.6, 1); nxt = i + int(RATE / grain * r.uniform(.6, 1.4))
        e *= .9965; out.append((x[i] + .8 * y[i]) * (.25 + e))
    return gain(out, [(0, 0), (d * .12, 1), (d * .5, .7), (d, 0)])

def room(x, wet=.1, size=1.0, tail=.35):
    """Une petite pièce, pour lier les sons entre eux."""
    n = len(x) + int(RATE * tail); src = svf(x + [0.0] * (n - len(x)), 5200, .6, 'lp'); acc = [0.0] * n
    for ms, g in ((21.3, .62), (25.7, .6), (29.9, .57), (34.1, .54)):
        L = int(RATE * ms * size / 1000); buf = [0.0] * L; lp = 0.0
        for i in range(n):
            y = buf[i % L]; lp = lp * .35 + y * .65; buf[i % L] = src[i] + lp * g; acc[i] += y
    for ms in (4.1, 1.7):
        L = int(RATE * ms / 1000); buf = [0.0] * L
        for i in range(n): b = buf[i % L]; v = acc[i] + b * .5; buf[i % L] = v; acc[i] = b - v * .5
    return [(x[i] if i < len(x) else 0) + acc[i] * wet * .4 for i in range(n)]

# ---- mesure : pondération K (ITU BS.1770), niveau le plus fort sur 100 ms ----
def biq(x, b0, b1, b2, a1, a2):
    o = []; x1 = x2 = y1 = y2 = 0.0
    for v in x: y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2, x1, y2, y1 = x1, v, y1, y; o.append(y)
    return o
def kweight(x): return biq(biq(x, 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, .73248077421585), 1, -2, 1, -1.99004745483398, .99007225036621)
def loud(x, win=.1):
    k = kweight(x + [0.0] * int(RATE * win)); h = int(RATE * .01); e = [sum(v * v for v in k[i:i + h]) for i in range(0, len(k), h)]; w = int(win / .01); best = max(sum(e[i:i + w]) for i in range(max(1, len(e) - w + 1))) / (win * RATE)
    return -.691 + 10 * math.log10(best + 1e-12)
def finish(x, target, peak=.82):
    """Règle le niveau, arrondit les crêtes, éteint la fin sans clic."""
    end = len(x) - 1; top = max(abs(v) for v in x)
    while end > 500 and abs(x[end]) < top * .0012: end -= 1
    x = x[:end + 1]; f = min(len(x) // 4, int(.012 * RATE)); x = [v * (1 - i / f if False else 1) for i, v in enumerate(x)]
    for i in range(f): x[-1 - i] *= i / f
    for i in range(min(24, len(x))): x[i] *= i / 24
    for _ in range(2):
        g = 10 ** ((target - loud(x)) / 20); x = [v * g for v in x]; x = [v if abs(v) < peak * .75 else math.copysign(peak * .75 + peak * .25 * math.tanh((abs(v) - peak * .75) / (peak * .25)), v) for v in x]
    return x
