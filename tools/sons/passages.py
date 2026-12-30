"""Les sons des passages d'une page à l'autre : un seul souffle, puis le chat se pose. usage : python3 passages.py dossier
aller (quitter le menu) et retour, 0,86 s ; leger, entre deux autres pages, sous le bruit de la touche ; robe, quand il change de pelage. L'app alterne les trois versions."""
import os, sys
from sons import *

def fourrure(d, f, amp, seed):
    """La main dans le poil : un souffle sans sifflement, qui accroche un peu, jamais régulier."""
    x = svf(svf(noise(d, seed), 2600, .6, 'lp'), f, .62); r = random.Random(seed); pts = [(0, .8)]; t = 0
    while t < d: t += r.uniform(.016, .042); pts.append((t, r.uniform(.55, 1)))
    return gain(gain(x, pts), amp)
def coussin(p, force, seed):
    """Un coussinet : plus rond que « patte », sans le claquement, jamais deux fois tout à fait pareil."""
    r = random.Random(seed); v = lambda: r.uniform(.975, 1.025)
    b = modes(.2, [(168 * p * v(), .034, .9), (322 * p * v(), .026, 1), (560 * p * v(), .016, .55), (930 * p * v(), .009, .22), (1500 * p * v(), .005, .07)], .0035)
    return gain(mix((0, b), (0, air(.05, 620 * p, .6, [(0, 0), (.006, .5), (.05, 0)], seed))), force)

ECART = [.078, .088, .070]  # des pattes avant aux pattes arrière
def aller(s): return mix((.01, fourrure(.60, [(0, 330), (.34, 1050), (.60, 480)], [(0, 0), (.30, 1.0), (.44, .55), (.60, 0)], 40 + s)), (.560, coussin(1.10, .62, 3 + s)), (.560 + ECART[s], coussin(.84, 1, 6 + s)))
def retour(s): return mix((.01, fourrure(.76, [(0, 420), (.30, 1000), (.76, 320)], [(0, 0), (.26, .95), (.52, .50), (.76, 0)], 50 + s)), (.700, coussin(1.02, .62, 3 + s)), (.700 + ECART[s], coussin(.78, 1.05, 6 + s)))
def leger(s): return mix((0, fourrure(.27, [(0, 420), (.13, 950), (.27, 480)], [(0, 0), (.12, .5), (.27, 0)], 60 + s)), (.215, coussin(.98, .55, 60 + s)))
# Son pelage change : le même souffle, plus court, et rien d'autre. Aucune note : la valse continue dessous.
def robe(s): return mix((0, fourrure(.40, [(0, 360), (.22, 980), (.40, 430)], [(0, 0), (.20, .7), (.40, 0)], 70 + s)), (.345, coussin(.92, .45, 70 + s)))

if __name__ == '__main__':
    os.makedirs(sys.argv[1], exist_ok=True)
    for make, level in ((aller, -33), (retour, -34), (leger, -39), (robe, -40)):
        for s in range(3): ecrire(f"{sys.argv[1]}/{'' if make is robe else 'passage-'}{make.__name__}{s + 1}.wav", [finish(room(make(s), .10), level)])
