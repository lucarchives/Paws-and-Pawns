"""Habillage sonore de Paws and Pawns : la voix du chat est enregistrée, le reste est calculé. usage : sons.py dossier [nom...]"""
import json, os, struct, sys, wave
from multiprocessing import Pool
from outils import *
from vrai import cri, ronron, feule, surpris, moqueur, decu, glisse_cri

# ---------- briques communes ----------
def patte(p=1, force=1, wood=1, seed=1):
    """Un coussinet posé sur le bois."""
    b = modes(.16, [(152 * p, .030, .8), (338 * p, .021, .8), (640 * p, .014, .7 * wood), (1080 * p, .009, .5 * wood), (1890 * p, .005, .28 * wood), (3100 * p, .003, .1 * wood)], .0016)
    return gain(mix((0, b), (0, air(.03, 900 * p, .6, [(0, 0), (.003, .55), (.028, 0)], seed))), force)
def os_(p=1, force=1):
    """Deux dents qui se touchent."""
    return gain(mix((0, modes(.09, [(1180 * p, .010, .8), (2140 * p, .008, .7), (3420 * p, .005, .45), (5100 * p, .003, .22), (420 * p, .012, .6)], .0004)), (0, air(.008, 3500, .7, [(0, .5), (.007, 0)], 4))), force)
def flap(d, f, amp, q=.8, seed=1): return air(d, f, q, amp, seed)
def suite(notes, pas, inst=celesta, vel=1, **k): return mix(*[(i * pas if not isinstance(pas, (list, tuple)) else pas[i], inst(n, vel=vel, **k), 1) for i, n in enumerate(notes)])
def griffes(d=.11, n=3, ecart=.024, f1=5600, f2=2300, seed=11): return mix(*[(i * ecart, scratch(d * (1 + .1 * i), f1 * (1 - .07 * i), f2, seed + 3 * i, 300 + 40 * i), 1 - .1 * i) for i in range(n)])
def bip(n, d=.07): f = hz(n); return gain([math.sin(TAU * f * i / RATE) + .28 * math.sin(TAU * 3 * f * i / RATE) for i in range(int(RATE * d))], [(0, 0), (.004, 1), (d - .02, .8), (d, 0)])
def glisse(d, f1, f2, amp, h=.25):
    out = []; ph = 0.0
    for i in range(int(RATE * d)): ph += TAU * kf(i / RATE, [(0, f1), (d, f2)]) / RATE; out.append(math.sin(ph) + h * math.sin(2 * ph))
    return gain(out, amp)
def bois(d, f, amp, seed=1, grain=46):
    """Du bois qui glisse sur du bois."""
    x = svf(noise(d, seed), f, 1.2); y = svf(noise(d, seed + 1), 2100, .7); r = random.Random(seed); e = .5; nxt = 0; out = []
    for i in range(len(x)):
        if i >= nxt: e = r.uniform(.6, 1); nxt = i + int(RATE / grain * r.uniform(.5, 1.5))
        e *= .9996; out.append((x[i] + .16 * y[i]) * (.45 + .55 * e))
    return gain(out, amp)

# Tout est en sol majeur, comme la valse, dont la mélodie commence par si, ré, fa dièse, la. Un pas : un quart de son temps.
PAS = 60 / 88 / 4
MOTIF = ['B4', 'D5', 'F#5', 'A5']
# nom : (famille, intitulé, quand, niveau, fabrication)
SONS = {
 # le jeu
 'leve': ('Le jeu', 'Prendre une pièce', 'Quand vous choisissez une pièce', -36, lambda: mix((0, patte(1.7, .5)), (.012, flap(.07, [(0, 900), (.07, 2100)], [(0, 0), (.03, .5), (.07, 0)])))),
 'pattes': ('Le jeu', 'Les coups possibles', 'Quand les pattes apparaissent', -37, lambda: mix(*[(i * .055, patte(1.45 + .13 * i, 1 - .12 * i, .5, i)) for i in range(5)])),
 'pose1': ('Le jeu', 'Un coup', 'À chaque coup, en trois versions', -29, lambda: patte(1, seed=1)),
 'pose2': ('Le jeu', 'Un coup, deuxième version', '', -29, lambda: patte(.94, 1, .85, 2)),
 'pose3': ('Le jeu', 'Un coup, troisième version', '', -29, lambda: patte(1.07, 1, 1.1, 3)),
 'bond': ('Le jeu', 'Le cavalier saute', 'Juste avant de se poser', -37, lambda: flap(.22, [(0, 500), (.12, 1500), (.22, 700)], [(0, 0), (.1, 1), (.22, 0)], 1.1)),
 'prise': ('Le jeu', 'Une prise', 'Le coup de griffe', -27, lambda: mix((0, griffes(), .8), (.05, patte(.86, 2.2)))),
 'roque': ('Le jeu', 'Le roque', 'Le roi, puis la tour', -28, lambda: mix((0, patte(1)), (.12, patte(.84, 1.1, .8, 5)))),
 'echec': ('Le jeu', 'Échec', 'Il feule', -30, lambda: mix((0, patte(.92, .35)), (.02, feule(.48), .4))),
 'choix': ('Le jeu', 'Choisir la promotion', "Quand le choix s'ouvre", -33, lambda: mix((0, flap(.16, [(0, 700), (.16, 1900)], [(0, 0), (.09, .7), (.16, 0)])), (.07, piano('A4', .5, .8)), (.155, celesta('D5', .6, .7)))),
 'couronne': ('Le jeu', 'Promotion en dame', 'La couronne tombe sur le pion', -26, lambda: mix((0, patte(.95, 1.3)), (0, celesta('G5', 1.1)), (.085, celesta('B5', 1.1)), (.17, celesta('D6', 1.4), 1.05), (.17, piano('G4', 1.1, .7), .5))),
 'creneaux': ('Le jeu', 'Promotion en tour', "Les créneaux s'emboîtent", -27, lambda: mix(*[(t, modes(.22, [(118 * p, .04, 1), (262 * p, .03, .8), (610 * p, .018, .6), (1420 * p, .008, .35)], .001), v) for t, p, v in ((0, 1.12, .8), (.1, .94, 1.1))], (.1, piano('G4', .8, .9), .8))),
 'entaille': ('Le jeu', 'Promotion en fou', 'Un seul coup de griffe', -28, lambda: mix((0, scratch(.17, 6200, 1900, 21, 280), .9), (.13, celesta('D5', .8, .9), .55))),
 'cabriole': ('Le jeu', 'Promotion en cavalier', 'Il bondit et retombe', -27, lambda: mix((0, glisse(.3, hz('D4'), hz('A5'), [(0, 0), (.02, .5), (.3, 0)])), (.02, flap(.3, [(0, 600), (.3, 1900)], [(0, 0), (.14, .5), (.3, 0)])), (.36, patte(.9, 1.7)), (.36, celesta('B5', .7, .8), .5))),
 'annule': ('Le jeu', 'Annuler un coup', 'La pièce revient', -34, lambda: mix((0, flap(.2, [(0, 1900), (.2, 600)], [(0, 0), (.13, .8), (.2, 0)])), (.17, patte(1.12, .9)))),
 'tourne': ('Le jeu', 'Le plateau tourne', 'À deux, entre les coups', -35, lambda: mix((0, bois(1.02, [(0, 420), (.5, 900), (1.02, 400)], [(0, 0), (.5, 1), (.98, .1), (1.02, 0)], 6)), (.99, patte(1, .9)))),
 'croque': ('Le jeu', 'La pendule presse', 'Chaque seconde, sous dix secondes', -32, lambda: mix((0, os_(.9)), (.03, os_(.74, .6)))),
 'tombe': ('Le jeu', 'Le roi tombe', 'Échec et mat', -26, lambda: mix((0, patte(.78, 1.7)), (.2, patte(.92, .7, 1, 5)), (.31, patte(1.0, .32, 1, 6)))),
 'mange': ('Le jeu', 'Une prise, pièces classiques', 'Sans griffe : bois contre bois', -27, lambda: mix((0, patte(1.25, 1, 1.3, 4)), (.045, patte(.86, 1.6)))),
 'menace': ('Le jeu', 'Échec, pièces classiques', 'Sans feulement', -28, lambda: mix((0, patte(.92, 1.5)), (.02, piano('F#5', .4, .9), .6), (.105, piano('F#5', .7, .9), .6))),
 # début, fin
 'debut': ('Début et fin de partie', 'La partie commence', 'Le chat vous salue', -31, lambda: mix((0, cri('p4', 'B4'), .8), (.5, celesta('D5', .6, .6), .22), (.585, celesta('G5', .8, .6), .22))),
 'debut2': ('Début et fin de partie', '', '', -31, lambda: mix((0, cri('p5', 'A4'), .8), (.5, celesta('D5', .6, .6), .22), (.585, celesta('G5', .8, .6), .22))),
 'depart': ('Début et fin de partie', 'Contre un bot', 'Deux notes après son salut', -34, lambda: mix((0, celesta('D5', .6, .6), .5), (.085, celesta('G5', .8, .6), .5))),
 'victoire': ('Début et fin de partie', 'Vous gagnez', 'Il miaule de joie, puis ronronne', -23, lambda: mix((0, suite(MOTIF, PAS, d=1.1, vel=.8), .5), (PAS * 5, celesta('G5', 1.5, .8), .5), (PAS * 5, celesta('B5', 1.5, .5), .4), (0, basse('G2', 1), .4), (PAS * 3, basse('D3', .7), .3), (PAS * 5, piano('G3', 1.6, .7), .4), (PAS * 5, piano('D4', 1.6, .6), .35), (1.05, cri('p3', 'B4'), .8), (2.0, ronron(1.7, [(0, .6), (1.7, .7)]), .5))),
 'victoire2': ('Début et fin de partie', '', '', -23, lambda: mix((0, suite(MOTIF, PAS, d=1.1, vel=.8), .5), (PAS * 5, celesta('G5', 1.5, .8), .5), (PAS * 5, celesta('B5', 1.5, .5), .4), (0, basse('G2', 1), .4), (PAS * 3, basse('D3', .7), .3), (PAS * 5, piano('G3', 1.6, .7), .4), (PAS * 5, piano('D4', 1.6, .6), .35), (1.05, cri('p2', 'B4'), .8), (2.0, ronron(1.7, [(0, .6), (1.7, .7)]), .5))),
 'defaite': ('Début et fin de partie', 'Vous perdez', 'Un miaulement déçu', -26, lambda: mix((0, suite(['E5', 'D#5', 'D5', 'B4'], [0, .25, .5, .9], d=1.2, vel=.6), .4), (0, piano('C4', .7, .6), .3), (.5, piano('G3', 1.3, .6), .35), (.95, cri('p3', 'A4'), .75))),
 'nulle': ('Début et fin de partie', 'Partie nulle', "Il hausse les épaules", -28, lambda: mix((0, piano('D5', .5, .7), .4), (.255, piano('D5', .8, .6), .4), (.55, cri('p5', 'A4'), .6))),
 # exercices
 'juste': ('Problèmes et leçons', 'Bonne réponse', '', -28, lambda: mix((0, celesta('D5', .6, .8), .6), (.085, celesta('G5', .9, .8), .6))),
 'faux': ('Problèmes et leçons', 'Mauvaise réponse', '', -30, lambda: mix((0, patte(.8, 1.2, .5)), (0, piano('D#5', .35, .6), .6), (.13, piano('D5', .6, .6), .6))),
 'indice': ('Problèmes et leçons', 'Un indice', 'Il a une idée', -32, lambda: mix((0, piano('D4', .5, .5), .6), (.085, celesta('F#5', .5, .6), .5), (.17, celesta('A5', .9, .6), .5))),
 'etoile': ('Problèmes et leçons', 'Une étoile gagnée', 'Trois notes qui montent', -30, lambda: mix((0, os_(.8, .5)), (0, celesta('G5', 1.1), .9))),
 'niveau': ('Problèmes et leçons', 'Un niveau débloqué', 'La dent pousse', -27, lambda: mix((0, glisse(.24, hz('G3'), hz('D5'), [(0, 0), (.03, .8), (.24, 0)])), (.22, os_(.85, .8)), (.24, celesta('D5', .7), .5), (.325, celesta('B5', 1), .5))),
 # menus
 'cran1': ('Les menus', "Passer d'une ligne à l'autre", 'Deux versions qui alternent', -38, lambda: patte(2.1, 1, .7, 7)),
 'cran2': ('Les menus', "D'une ligne à l'autre, deuxième version", '', -38, lambda: patte(2.35, 1, .7, 8)),
 'valide': ('Les menus', 'Valider', '', -34, lambda: mix((0, patte(1.3, 1)), (.015, celesta('G4', .5, .7), .45), (.1, celesta('D5', .7, .7), .45))),
 'retour': ('Les menus', 'Revenir', '', -35, lambda: mix((0, patte(1.15, 1)), (.015, celesta('D5', .4, .5), .4), (.1, celesta('G4', .6, .6), .4))),
 'marche': ('Les menus', 'Réglage allumé', "L'œil s'ouvre", -35, lambda: mix((0, glisse(.09, hz('G4'), hz('G5'), [(0, 0), (.02, .7), (.09, 0)])), (.05, celesta('D5', .6, .7), .5))),
 'arret': ('Les menus', 'Réglage coupé', "L'œil se ferme", -35, lambda: mix((0, glisse(.1, hz('D5'), hz('D4'), [(0, 0), (.02, .7), (.1, 0)])), (.07, patte(1.3, .7)))),
 'message': ('Les menus', 'Un message', 'Invitation, partie en ligne', -27, lambda: mix((0, celesta('A4', .8, .7), .5), (.085, celesta('D5', .8, .7), .5), (.17, celesta('F#5', 1.1, .7), .5), (.4, cri('p4', 'B4'), .5))),
 # les entrées du menu
 'entree1': ('Les entrées du menu', 'Contre un bot', 'Le robot', -36, lambda: mix((0, bip('D5')), (.1, bip('A5', .09)))),
 'entree2': ('Les entrées du menu', 'À deux', 'Une note noire, une note blanche', -36, lambda: mix((0, piano('G4', .6, .8)), (.17, celesta('G5', .7), .8))),
 'entree3': ('Les entrées du menu', 'En ligne', 'Le casque', -36, lambda: mix((0, celesta('D5', .8, .7)), (.17, celesta('D5', .7, .5), .5), (.34, celesta('D5', .6, .4), .25))),
 'entree4': ('Les entrées du menu', 'Entraînement', 'Le bandeau', -36, lambda: mix((0, patte(1.2)), (.085, patte(1.35)), (.17, celesta('D5', .6, 1), .8))),
 'entree5': ('Les entrées du menu', 'Problèmes', 'La loupe', -36, lambda: mix((0, glisse(.2, hz('G4'), hz('D5'), [(0, 0), (.03, .8), (.16, .6), (.2, 0)], .4)), (.18, celesta('B5', .7, .6), .5))),
 'entree6': ('Les entrées du menu', 'Leçons', 'Les lunettes, une page tourne', -36, lambda: mix((0, flap(.2, [(0, 2200), (.1, 4200), (.2, 2600)], [(0, 0), (.05, .8), (.12, .3), (.15, .9), (.2, 0)], .7)), (.17, piano('B4', .6, .8), .5))),
 'entree7': ('Les entrées du menu', 'Ouvertures', 'Le pion', -36, lambda: mix((0, patte(1)), (.04, piano('G4', .6, .9), .5), (.17, patte(1.12, .7)))),
 'entree8': ('Les entrées du menu', 'Chess.com', 'La casquette', -36, lambda: mix((0, flap(.09, 1100, [(0, 0), (.02, 1), (.09, 0)], .7)), (.05, piano('G4', .5, .9), .6), (.135, piano('B4', .6, .9), .5))),
 'entree9': ('Les entrées du menu', 'Réglages', 'Les engrenages', -36, lambda: mix(*[(i * .06, os_(1.15 + .08 * (i % 2), .8 - .1 * i)) for i in range(5)])),
 # transitions
 'tete': ("Les changements d'écran", 'La tête de chat passe', "Depuis le menu, avec un « miaou »", -31, lambda: mix((0, flap(1.25, [(0, 350), (.6, 1000), (1.25, 380)], [(0, 0), (.6, .3), (1.25, 0)], .8)), (.24, cri('p4', 'A4'), .8))),
 'tete2': ("Les changements d'écran", '', '', -31, lambda: mix((0, flap(1.25, [(0, 350), (.6, 1000), (1.25, 380)], [(0, 0), (.6, .3), (1.25, 0)], .8)), (.24, cri('p5', 'B4'), .8))),
 'tete3': ("Les changements d'écran", '', '', -31, lambda: mix((0, flap(1.25, [(0, 350), (.6, 1000), (1.25, 380)], [(0, 0), (.6, .3), (1.25, 0)], .8)), (.24, cri('p1', 'B4'), .8))),
 'passe': ("Les changements d'écran", 'La tête repasse', 'En revenant, sans « miaou »', -38, lambda: flap(1.25, [(0, 350), (.6, 1100), (1.25, 380)], [(0, 0), (.6, 1), (1.25, 0)], .8)),
 'machoire': ("Les changements d'écran", 'La mâchoire', 'Au début et à la fin d’une partie', -28, lambda: mix((0, flap(.46, [(0, 240), (.46, 900)], [(0, 0), (.42, .6), (.46, 0)], .9)), (.45, os_(.62, 1.5)), (.45, patte(.62, 1.9)), (.47, os_(.8, .7)), (.7, flap(.5, [(0, 800), (.5, 260)], [(0, 0), (.1, .4), (.5, 0)], .9)))),
 'portes': ("Les changements d'écran", 'Les portes à deux', 'Deux chats miaulent ensemble', -31, lambda: mix((0, bois(.53, [(0, 300), (.53, 460)], [(0, 0), (.3, .5), (.53, .15)], 8)), (.52, patte(.7, 1.1)), (.535, patte(.98, .7)), (.56, cri('p3', 'B4'), .6), (.66, cri('h1', 'D5'), .42), (1.03, bois(.55, [(0, 460), (.55, 280)], [(0, 0), (.25, .5), (.55, 0)], 9)))),
 'tire': ("Les changements d'écran", 'La patte tire', "D'un onglet à l'autre", -34, lambda: mix((.24, patte(1.2, 1)), (.28, bois(.8, [(0, 600), (.4, 1200), (.8, 560)], [(0, 0), (.3, .7), (.8, 0)], 12, 60)), (.28, flap(.8, [(0, 700), (.35, 1700), (.8, 600)], [(0, 0), (.35, .5), (.8, 0)])))),
 'lambeaux': ("Les changements d'écran", 'Les griffes', 'Au problème suivant', -30, lambda: mix(*[(.03 + i * .11, scratch(.17, 5400 - 500 * i, 1700, 31 + i, 260), 1) for i in range(3)], (.42, flap(.6, [(0, 2600), (.6, 900)], [(0, 0), (.08, .45), (.2, .22), (.28, .4), (.6, 0)], .7, 9)))),
 'velours': ("Les changements d'écran", 'Problème suivant, en douceur', 'La patte de velours pousse', -34, lambda: mix((.2, patte(1.1, .8, .4)), (.27, flap(.62, [(0, 500), (.32, 1200), (.62, 480)], [(0, 0), (.3, .7), (.62, 0)], .8)), (.27, bois(.6, [(0, 600), (.3, 1000), (.6, 560)], [(0, 0), (.3, .3), (.6, 0)], 14, 60)))),
 'empreinte': ("Les changements d'écran", 'Problème suivant, la signature', 'Une empreinte, puis la page glisse', -33, lambda: mix((.02, patte(1.25, 1.1, .7)), (.05, patte(1.4, .4, .5, 5)), (.62, flap(.8, [(0, 500), (.4, 1400), (.8, 520)], [(0, 0), (.38, .5), (.8, 0)], .8)))),
 'queue': ("Les changements d'écran", 'Problème suivant, la queue', 'Un seul grand balayage', -34, lambda: mix((.1, flap(1.15, [(0, 380), (.58, 1500), (1.15, 420)], [(0, 0), (.55, .8), (1.15, 0)], .7)), (.1, flap(1.15, 3200, [(0, 0), (.6, .12), (1.15, 0)], .6, 5)))),
 'griffe': ("Les changements d'écran", 'Problème suivant, une griffe', "L'écran s'ouvre en deux", -31, lambda: mix((.04, scratch(.27, 6000, 1500, 41, 240), 1), (.36, flap(.6, [(0, 1900), (.6, 700)], [(0, 0), (.2, .4), (.6, 0)], .8, 9)))),
 'feroce': ("Les changements d'écran", 'Problème suivant, féroce', "L'écran vole en miettes", -27, lambda: mix((0, feule(.7), .3), *[(.03 + i * .065 + (.05 if i > 2 else 0), scratch(.15, 5600 - 350 * i, 1400, 51 + i, 250), 1) for i in range(6)], (.56, flap(.7, [(0, 2600), (.7, 700)], [(0, 0), (.06, .6), (.2, .25), (.28, .45), (.4, .2), (.7, 0)], .7, 13)), *[(.6 + .085 * i, patte(1.5 - .08 * i, .8 - .09 * i, 1.2, i)) for i in range(6)])),
 'pupille': ("Les changements d'écran", 'La pupille', 'Vers le bilan', -33, lambda: mix((.0, glisse(.38, hz('D5'), hz('A3'), [(0, 0), (.1, .35), (.38, 0)])), (.36, patte(1, .8)), (.52, glisse(.22, hz('D4'), hz('D5'), [(0, 0), (.06, .5), (.22, 0)])), (1.02, flap(.6, [(0, 260), (.6, 1500)], [(0, 0), (.4, .9), (.6, 0)], .9)), (1.2, piano('G3', 1, .8), .6))),
 'robe': ("Les changements d'écran", 'Changer de pelage', 'Un coup de brosse', -34, lambda: mix((0, flap(.85, [(0, 1600), (.5, 3400), (.85, 2200)], [(0, 0), (.25, .5), (.4, .3), (.6, .55), (.85, 0)], .6)), *[(.08 + .13 * i, piano(n, .9, .6), .5) for i, n in enumerate(['G3', 'B3', 'D4', 'F#4'])])),
 # attente et bilan
 'compte': ('Le bilan', 'La précision monte', '', -38, lambda: mix(*[(1.7 * (1 - (1 - i / 24) ** (1 / 3)), patte(1.7 + i * .05, .5 + i / 48, .8, i)) for i in range(24)])),
 'pastille': ('Le bilan', 'Une pastille tombe', 'De plus en plus aigu', -35, lambda: mix((0, patte(1.5, .7)), (0, celesta('G4', .6, .8), .55))),
 'dent': ('Le bilan', 'Une dent pousse', "Pendant l'analyse", -35, lambda: mix((0, glisse(.07, hz('D4'), hz('D5'), [(0, 0), (.012, 1), (.07, 0)])), (.05, os_(1, .25)))),
 # le chat
 'signature': ('Le chat', "L'ouverture", 'Les quatre premières notes de la valse', -24, lambda: mix((0, patte(1, .8)), (PAS, patte(1.12, .8)), (0, suite(MOTIF, PAS, d=1.2, vel=.8), .45), (0, basse('G2', 1.1), .4), (PAS * 3, basse('D3', 1), .3), (.72, cri('p2', 'B4'), .8))),
 'yeux': ('Le chat', "Les yeux s'ouvrent", "Dans le noir, au lancement", -35, lambda: mix((0, piano('D4', .5, .4)), (.085, piano('G4', .6, .4)))),
 'aurevoir': ('Le chat', 'La fermeture', "Les mêmes notes à l'envers, et un ronron", -31, lambda: mix((0, suite(MOTIF[::-1], [0, .13, .26, .42], d=1.1, vel=.6), .35), (.42, basse('G2', 1), .2), (.35, ronron(1.7, [(0, .3), (.4, 1), (1.7, .6)], 1.2), .7))),
 'ronron': ('Le chat', 'Il ronronne', 'Quand on lui caresse le front', -31, lambda: ronron(3.0, [(0, .5), (.4, 1), (3, .8)])),
 'atchoum': ('Le chat', 'Il éternue', 'Quand on touche son nez', -29, lambda: mix((0, air(.34, [(0, 900), (.34, 1700)], 1.2, [(0, 0), (.24, .2), (.34, 0)], 3)), (.55, air(.4, [(0, 900), (.4, 1900)], 1.2, [(0, 0), (.3, .25), (.4, 0)], 4)), (1.08, air(.26, [(0, 3400), (.26, 1500)], .55, [(0, 0), (.008, 1.2), (.07, .8), (.26, 0)], 75)), (1.6, cri('p4', 'B4'), .3))),
 'quoi': ('Le chat', 'Il tourne une oreille', "Quand on touche l'oreille", -31, lambda: cri('p4', 'A4')),
 'quoi2': ('Le chat', '', '', -31, lambda: cri('p5', 'B4')),
 'quoi3': ('Le chat', '', '', -31, lambda: cri('p2', 'B4')),
 'proteste': ('Le chat', 'Il proteste', "Quand on touche l'œil", -29, lambda: cri('p1', 'D5')),
 'proteste2': ('Le chat', '', '', -29, lambda: cri('p3', 'B4')),
 'rit': ('Le chat', 'Il rit', 'Quand on touche ses moustaches : un miaou et un ronron', -31, lambda: mix((0, cri('p5', 'B4')), (.62, ronron(1.3, [(0, .3), (.4, 1), (1.3, .4)], 2), .7))),
 'rit2': ('Le chat', '', '', -31, lambda: mix((0, cri('p2', 'B4')), (.62, ronron(1.3, [(0, .3), (.4, 1), (1.3, .4)], 2), .7))),
 'mord': ('Le chat', 'Il mord, puis se régale', 'Quand on touche sa bouche', -31, lambda: mix(*[(t, os_(p, .7)) for t, p in ((0, .8), (.24, .92), (.48, .84), (.72, .95))], (.98, cri('p1', 'B4'), .6))),
 'grogne': ('Le chat', 'Il se fâche', 'Quand on insiste : il grogne, puis feule', -30, lambda: mix((0, cri('n1', 'D3', [(0, 0), (.12, 1), (1.0, .9), (1.35, 0)])[:int(1.36 * RATE)], .8), (1.0, feule(.7), .5))),
 'baille': ('Le chat', 'Il bâille', 'Après une minute sans rien toucher', -32, lambda: mix((0, air(.5, [(0, 600), (.5, 1400)], 1.1, [(0, 0), (.35, .35), (.5, 0)], 3)), (.4, svf(cri('p3', 'A4', [(0, .4), (.5, 1), (1.3, .5)]), 2400, .7, 'lp'), .8))),
 'dort': ('Le chat', 'Il dort', 'Un souffle régulier', -38, lambda: mix((0, air(1.2, [(0, 333), (.6, 500), (1.2, 333)], 1.6, [(0, 0), (.6, 1), (1.2, 0)], 8)), (0, svf(ronron(1.2, [(0, 0), (.6, 1), (1.2, 0)], 3), 700, .7, 'lp'), .5), (1.45, air(1.1, [(0, 400), (1.1, 233)], 1.6, [(0, 0), (.35, .66), (1.1, 0)], 9)))),
 'reveil': ('Le chat', 'Il se réveille', 'En sursaut', -31, lambda: cri('p4', 'B4')),
 'miaou': ('Le chat', 'Il miaule', 'Cinq miaulements, tirés au hasard', -28, lambda: cri('p1', 'B4')),
 'miaou2': ('Le chat', '', '', -28, lambda: cri('p2', 'B4')),
 'miaou3': ('Le chat', '', '', -28, lambda: cri('p3', 'B4')),
 'miaou4': ('Le chat', '', '', -28, lambda: cri('p4', 'A4')),
 'miaou5': ('Le chat', '', '', -28, lambda: cri('p5', 'B4')),
}
# Les bots : chacun son chat et sa note. Quatre intonations : il salue, il est surpris, il ricane, il est déçu.
BOTS = [('malo', 'Malo', 'o3', 'E5'), ('mina', 'Mina', 'g1', 'D5'), ('gaspard', 'Gaspard', 'b5', 'E4'), ('zoe', 'Zoé', 'l1', 'E5'), ('basile', 'Basile', 's1', 'B3'), ('nora', 'Nora', 'i1', 'D5'),
        ('hugo', 'Hugo', 'b3', 'D4'), ('ines', 'Inès', 'o2', 'D5'), ('malik', 'Malik', 'b4', 'E4'), ('anna', 'Anna', 'h1', 'D5'), ('sacha', 'Sacha', 'i2', 'D5'), ('yuki', 'Yuki', 'l1', 'D5'),
        ('viktor', 'Viktor', 's1', 'A3'), ('elena', 'Elena', 'h4', 'D5'), ('raphael', 'Raphaël', 'b5', 'F#4'), ('iris', 'Iris', 'h3', 'D5'), ('magnar', 'Magnar', 'b2', 'E4'), ('caissa', 'Caïssa', 'h2', 'B4')]
for cle, nom, voix, note in BOTS:
    SONS['v-' + cle] = ('La voix des bots', nom, 'Il salue', -33, lambda v=voix, n=note: cri(v, n))
    SONS[f'v-{cle}-surpris'] = ('La voix des bots', nom, 'Surpris', -31, lambda v=voix, n=note: surpris(v, n))
    SONS[f'v-{cle}-ricane'] = ('La voix des bots', nom, 'Il ricane', -31, lambda v=voix, n=note: moqueur(v, n))
    SONS[f'v-{cle}-decu'] = ('La voix des bots', nom, 'Déçu', -31, lambda v=voix, n=note: decu(v, n))
# Certains cris supportent mal le réglage commun : chacun a le sien, gardé quand on reconnaît encore bien un chat.
A_PART = {'v-malo-surpris': lambda: cri('o1', 'D5'), 'v-malo-ricane': lambda: mix((0, cri('o3', 'E5')), (.5, cri('o1', 'D5'), .85)),
          'v-mina-surpris': lambda: glisse_cri('g1', 'D5', [(0, .98), (.7, 1.03)]), 'v-mina-ricane': lambda: moqueur('g1', 'D5', .8, .7, .85, .9), 'v-mina-decu': lambda: glisse_cri('g1', 'B4', [(0, 1.03), (.35, 1), (1.1, .87)]),
          'v-basile-ricane': lambda: moqueur('s1', 'B3', .8, .7, .85, .9), 'v-nora-ricane': lambda: moqueur('i1', 'D5', .65, .7, 1, .94), 'v-hugo-ricane': lambda: moqueur('b3', 'D4', .65, 1.1, .85, .9),
          'v-ines-ricane': lambda: moqueur('o2', 'D5', .65, .7, .85, .9), 'v-viktor-ricane': lambda: moqueur('s1', 'A3', 1.02, 1.02, .95, 1),
          'v-magnar-surpris': lambda: surpris('b2', 'E4', .8, .97, 1.06), 'v-magnar-ricane': lambda: moqueur('b2', 'E4', .65, 1.1, .85, .9), 'v-magnar-decu': lambda: decu('b2', 'E4', 1.35, 1, 0),
          'v-caissa-surpris': lambda: surpris('h2', 'B4', .95, .97, 1.06), 'v-caissa-decu': lambda: decu('h2', 'B4', 1.7, .93, 0)}
for cle, fabrique in A_PART.items(): SONS[cle] = SONS[cle][:4] + (fabrique,)
def ecrire(path, chans):
    n = len(chans[0]); w = wave.open(path, 'wb'); w.setparams((len(chans), 2, RATE, 0, 'NONE', '')); w.writeframes(struct.pack(f'<{n * len(chans)}h', *[int(32767 * max(-1, min(1, c[i]))) for i in range(n) for c in chans])); w.close()
def faire(name):
    fam, _, _, level, make = SONS[name]; dry = fam in ('Les menus',) or name.startswith(('pose', 'cran', 'leve', 'pattes'))
    ecrire(f'{sys.argv[1]}/{name}.wav', [finish(room(make(), .05 if dry else .11), level)])
if __name__ == '__main__':
    os.makedirs(sys.argv[1], exist_ok=True); todo = sys.argv[2:] or [*SONS]
    with Pool(8) as p: p.map(faire, todo, 1)
    json.dump([[k, *v[:3]] for k, v in SONS.items()], open(sys.argv[1] + '/liste.json', 'w'), ensure_ascii=False)
    print(len(todo), 'sons')
