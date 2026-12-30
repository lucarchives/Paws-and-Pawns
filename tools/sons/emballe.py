"""Range les sons de l'application dans assets/audio, en WAV IMA ADPCM (quatre fois plus petits, lus par SDL).
usage : python3 sons.py wav ; python3 passages.py wav ; swiftc -O musique.swift -o musique && ./musique 3 valse.wav
        python3 emballe.py wav valse.wav ../../assets/audio"""
import array, os, struct, sys, wave
from multiprocessing import Pool

FORT = 2.5  # voir EffectGains dans src/audio.cpp
SONS = '''leve pose1 pose2 pose3 bond prise roque echec choix couronne creneaux entaille cabriole annule croque tombe mange menace
debut debut2 depart victoire victoire2 defaite nulle juste faux indice etoile niveau cran1 cran2 valide retour passage-aller1 passage-aller2 passage-aller3 passage-retour1 passage-retour2 passage-retour3 passage-leger1 passage-leger2 passage-leger3 marche arret message
entree1 entree2 entree3 entree4 entree5 entree6 entree7 entree8 entree9 robe1 robe2 robe3 dent signature aurevoir miaou miaou2 miaou3 miaou4 miaou5'''.split()
PAS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
RANG = [-1, -1, -1, -1, 2, 4, 6, 8] * 2

def code(x, etat):
    """Un échantillon devient quatre bits ; etat : [valeur retrouvée, rang du pas]."""
    p = PAS[etat[1]]; d = x - etat[0]; n = 8 if d < 0 else 0; d = abs(d); e = p >> 3
    if d >= p: n |= 4; d -= p; e += p
    if d >= p >> 1: n |= 2; d -= p >> 1; e += p >> 1
    if d >= p >> 2: n |= 1; e += p >> 2
    etat[0] = max(-32768, min(32767, etat[0] + (-e if n & 8 else e))); etat[1] = max(0, min(88, etat[1] + RANG[n])); return n

def range_(t):
    source, cible, force = t; w = wave.open(source); c = w.getnchannels(); assert w.getframerate() == 48000 and w.getsampwidth() == 2
    x = array.array('h', w.readframes(w.getnframes())); n = len(x) // c; crete = max(map(abs, x)) * force; assert crete < 32767, (source, crete)
    v = [[round(s * force) for s in x[k::c]] for k in range(c)]; bloc = 1024 * c; par = (bloc // c - 4) * 2 + 1
    for s in v: s += [0] * (-len(s) % par)
    etats = [[0, 0] for _ in v]; d = bytearray()
    for o in range(0, len(v[0]), par):
        for s, e in zip(v, etats): e[0] = s[o]; d += struct.pack('<hBB', s[o], e[1], 0)
        for q in range(o + 1, o + par, 8):
            for s, e in zip(v, etats):
                q4 = [code(y, e) for y in s[q:q + 8]]; d += bytes(q4[i] | q4[i + 1] << 4 for i in range(0, 8, 2))
    fmt = struct.pack('<HHIIHHHH', 0x11, c, 48000, 48000 * bloc // par, bloc, 4, 2, par)
    corps = b'WAVEfmt ' + struct.pack('<I', len(fmt)) + fmt + b'fact' + struct.pack('<II', 4, n) + b'data' + struct.pack('<I', len(d)) + d
    open(cible, 'wb').write(b'RIFF' + struct.pack('<I', len(corps)) + corps); return len(corps)

if __name__ == '__main__':
    dossier, musique, sortie = sys.argv[1:4]; noms = SONS + sorted(f[:-4] for f in os.listdir(dossier) if f.startswith('v-'))
    # « entree-3 » : le chiffre fait partie du nom, ce n'est pas une troisième version.
    T = [(musique, f'{sortie}/valse.wav', 1)] + [(f'{dossier}/{k}.wav', f'{sortie}/{k.replace("entree", "entree-")}.wav', FORT) for k in noms]
    with Pool(8) as p: tailles = p.map(range_, T, 1)
    print(len(T), 'fichiers,', round(sum(tailles) / 1e6, 1), 'Mo')
