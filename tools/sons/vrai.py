"""La voix des chats : de vrais enregistrements, entiers, nettoyés, joués à la vitesse qui les pose sur une note de la valse."""
import array, functools, math, os, random, wave
from outils import *
ICI = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'voix')
# cri : (hauteur où il passe le plus de temps, en Hz)
CRIS = {
 # le chat du menu, un seul chat, cinq cris (Tobias Puderer)
 'p1': 521, 'p2': 499, 'p3': 492, 'p4': 445, 'p5': 466,
 # une British Shorthair, grave et posée (PantheraLeo1359531)
 'b2': 330, 'b3': 314, 'b4': 332, 'b5': 340,
 # une siamoise, très grave (freemaster2) ; une petite chatte vive (Tsester) ; Silas, bref (Dcrosby)
 's1': 247, 'g1': 541, 'l1': 626,
 # le chat qui veut sortir, insistant (Heismark)
 'h1': 589, 'h2': 511, 'h3': 620, 'h4': 583, 'i1': 600, 'i2': 595, 'o1': 605, 'o2': 594, 'o3': 638,
 'n1': 140}
@functools.lru_cache(None)
def prise(nom):
    w = wave.open(f'{ICI}/{nom}.wav'); return [v / 32768 for v in array.array('h', w.readframes(w.getnframes()))]
def lire(s, vitesse, o=0, n=None):
    n = min(int((len(s) - o - 3) / vitesse), n or 10 ** 9); out = []
    for i in range(n):
        p = o + i * vitesse; j = int(p); t = p - j; a, b, c, d = s[max(0, j - 1)], s[j], s[j + 1], s[j + 2]
        out.append(b + .5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a))))
    return out
def cri(nom, note, amp=None):
    """Un cri entier, posé sur une note. Au-delà de 12 % de vitesse un chat sonne faux : refusé."""
    v = hz(note) / CRIS[nom]; assert .87 < v < 1.13, (nom, note, round(v, 3)); x = lire(prise(nom), v); return gain(x, amp) if amp else x
def ronron(d, amp=1, debut=0):
    x = prise('ronron')[int(debut * RATE):int((debut + d) * RATE)]; d = len(x) / RATE; return gain(gain(x, [(0, 0), (.12, 1), (d - .25, 1), (d, 0)]), amp)
def feule(d, amp=None):
    x = prise('feule')[:int(d * RATE)]; d = len(x) / RATE; x = gain(x, [(0, 0), (.03, 1), (d - .22, 1), (d, 0)]); return gain(x, amp) if amp else x
# Trois intonations d'un même cri : le chat garde sa voix, seule la mélodie change. Le cri reste entier, sinon on n'entend plus un chat.
@functools.lru_cache(None)
def bref(nom, d):
    """Le cri entier, resserré à d secondes sans changer sa hauteur (recouvrement de fenêtres semblables)."""
    s = list(prise(nom)); top = max(map(abs, s)); i = next(i for i, x in enumerate(s) if abs(x) > .06 * top); j = len(s) - next(i for i, x in enumerate(reversed(s)) if abs(x) > .06 * top); s = s[max(0, i - 300):j + 300]
    k = len(s) / (d * RATE)
    if k <= 1.05: return s
    N, H, S = 1536, 768, 480; w = [.5 - .5 * math.cos(TAU * i / N) for i in range(N)]; out = [0.0] * (int(d * RATE) + N); s += [0.0] * (N + S); p = 0
    for o in range(0, int(d * RATE), H):
        cible = int(o * k)
        if o:  # la fenêtre qui prolonge le mieux la précédente
            suite_ = s[p + H:p + H + H:6]; lo, hi = max(0, cible - S), min(len(s) - N - 1, cible + S); note = lambda q: sum(a * b for a, b in zip(suite_, s[q:q + H:6])) / math.sqrt(1e-9 + sum(b * b for b in s[q:q + H:6]))
            q = max(range(lo, max(lo + 1, hi), 8), key=note); p = max(range(max(0, q - 7), q + 8), key=note)
        for i in range(N):
            if p + i < len(s): out[o + i] += s[p + i] * w[i]
    return out
def glisse_cri(nom, note, profil, d=None):
    """profil : [(instant, multiplicateur de hauteur)] ; sans durée, le cri tel qu'il est."""
    s = bref(nom, d) if d else prise(nom); v = hz(note) / CRIS[nom]; out = []; p = 0.0
    while p < len(s) - 4:
        w = min(1.2, max(.79, v * kf(len(out) / RATE, profil))); j = int(p); t = p - j; a, b, c, e = s[max(0, j - 1)], s[j], s[j + 1], s[j + 2]
        out.append(b + .5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - e + t * (3 * (b - c) + e - a)))); p += w
    return out
def surpris(nom, note, d=.6, bas=.93, haut=1.12):
    """« Miaou ? » : bref, et la voix monte."""
    return glisse_cri(nom, note, [(0, bas), (.2, .98), (.5, haut)], d)
def moqueur(nom, note, d1=.42, d2=.6, pas=.95, fin=.88):
    """Un cri bref, puis un autre qui redescend : il se moque."""
    return mix((0, glisse_cri(nom, note, [(0, 1.07), (.45, 1.01)], d1), .85), (d1 * pas, glisse_cri(nom, note, [(0, 1.01), (.3, .98), (.8, fin)], d2)))
def decu(nom, note, d=1.25, bas=.87, voile=3600):
    """Il traîne, et la voix tombe."""
    x = glisse_cri(nom, note, [(0, 1.03), (.35, 1.0), (1.1, bas)], d); d = len(x) / RATE; x = gain(x, [(0, 1), (d * .6, .92), (d, 0)])
    return svf(x, voile, .7, 'lp') if voile else x
