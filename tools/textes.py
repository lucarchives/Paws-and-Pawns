#!/usr/bin/env python3
"""Textes à traduire : extrait les phrases françaises de src/ et contrôle assets/lang.

  tools/textes.py liste              affiche toutes les phrases, une par ligne
  tools/textes.py verifie            échoue s'il manque une traduction ou un {0}
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
# Fichiers sans texte visible.
SKIPPED = {"json.cpp", "chess.cpp", "strong_engine.cpp", "main.cpp", "ai.cpp", "notation.cpp", "lang.cpp", "lang.hpp", "input.cpp"}
SKIPPED |= {"history.cpp", "history.hpp", "revisions.cpp", "revisions.hpp", "files.hpp", "settings.cpp", "settings.hpp", "joycon.hpp", "saved_game.cpp"}
MOVE = r"(?:O-O(?:-O)?|[KQRBN]?[a-h]?[1-8]?x?[a-h][1-8](?:=[QRBN])?)[+#]?"
TECHNICAL = re.compile(
    r"(?!\{)[^ {}]*[/_=&%.][^ {}]*[^ .{}!]"            # chemins, adresses, formats
    r"|.*/.*/.* [wb] .*"                           # FEN
    rf"|{MOVE}(?:[ |,]+{MOVE})*"                   # coups
    r"|[a-z0-9-]+|[A-Z]{2}|[a-z]+[A-Z][A-Za-z]*"   # clés
    r"|(?=.*[0-9A-Z].*[0-9A-Z])[A-Za-z0-9]{8}"     # études Lichess
    r"|(?:\\n)?[a-z]+\\t|[a-z]+/"               # champs des fichiers, préfixes des dessins
    r"|[KQRBNP]+(?: [KQRBNP]+)?|[KQRBNP](?:[a-h][1-8] ?)+"  # matériel et pièces d'une position
    r"|(?:promotion with|draw in) \d+(?:cp)?")    # but d'une finale
LOWERCASE = set("""janvier février mars avril mai juin juillet août septembre octobre novembre décembre abandon pat coup coups
partie parties victoire victoires nulle nulles langue langues ligne lignes exercice exercices variante variantes skin skins invalide invalides correspondance jour jours
position positions finale finales""".split())
# Noms propres, mots anglais des formats lus en ligne, polices et variantes réservées au français.
NAMES = set("""Malo Mina Gaspard Zoé Basile Nora Hugo Inès Malik Anna Sacha Yuki Viktor Elena Raphaël Iris Magnar Caïssa
Chess Lichess LICHESS Chess.com CHESS.COM chess.com OLED Bullet Blitz Chess960 Language ChapterMode ChapterURL ChapterName
Termination FEN GET POST DELETE Grmtwuft mateIn1 mateIn2 mateIn3 zh-Hans zh-Hant Pieces/ pieces/ boards/ blanc/ bot/ court/ medaille/ piece/ Audio/ Exchange Advance Classical""".split()) | {
    "0123456789ABCDEF", " in ", "with ", "Main Line", "[Event ", "Elo ", "  ·  Language", "Audio is not initialized.",
    "/System/Library/Fonts/Supplemental/Arial Unicode.ttf", ", with ", ", avec ", " Variation", " Accepted", " Declined", " accepté",
    " refusé", "variante d'échange", "variante d'avance", "variante classique", "ligne principale",
    "PawsAndPawns/1.0 (Nintendo Switch homebrew)", "PawsAndPawns/1.0 (Lichess Board API)", "Lichess game state synchronized.",
    "Lichess game state updated.", "Move accepted by Lichess.", "Lichess request completed.", "Authorization: Bearer ",
    "Stockfish 11", "Green Chess", "Alumni Sans, Onest", "MIT", "GPLv3", "CC0", "CC BY-SA, BY", "CC BY-SA 3.0", "OFL 1.1",
    "Paws and Pawns", "Chesshire", "Liren", "Gotham", " / Language", "dent|", "Onest-Bold", "Onest-SemiBold", "AlumniSans-Black",
    "Dessins introuvables : ", r"\xC5\x92", r"\xD0\x81", "NRO0", "PawsAndPawns-", "Content-Type: application/x-www-form-urlencoded", "Accept: application/x-ndjson",
    # polices et mesures du navigateur
    "Top", "Bottom", "px ", "#fff", "Hiragino Sans", "Yu Gothic", "Apple SD Gothic Neo", "Malgun Gothic", "PingFang SC", "PingFang TC",
    "Microsoft YaHei", "Microsoft JhengHei", "Noto Sans CJK SC"}


def shown(text):
    return text in LOWERCASE or text in ("J1", "J2") or not (text in NAMES or TECHNICAL.fullmatch(text))


def phrases():
    found = {}
    for path in sorted((ROOT / "src").glob("*.[ch]pp")):
        if path.name in SKIPPED:
            continue
        code = re.sub(r"^\s*(//|#include).*$|(?<=[;{},)]) +//.*$", "", path.read_text(), flags=re.M)
        # Chaînes collées par le compilateur.
        code = re.sub(r'(?<!\\)"\s*\n\s*"', "", code)
        if path.name == "openings.cpp":  # noms anglais de la base Lichess
            code = re.sub(r'\{"[^"]+", ("[^"]+")\}', r"\1", code)
        for match in LITERAL.finditer(code):
            text = match.group(1).replace('\\"', '"')
            if (text in ("J1", "J2") or re.search(r"[A-Za-zÀ-ÿ]{2}", text) or re.search(r"\{\d\}", text)) and shown(text) and not text.startswith(("Audio clip", "Unable to")):
                found.setdefault(text, path.name)
    # Les phrases que la version web dit autrement.
    touched = (ROOT / "src/lang.cpp").read_text().split("touched = {")[1].split("\n};")[0]
    for text in re.findall(r'\{"[^"]*", "([^"]*)"\}', touched):
        found.setdefault(text, "lang.cpp")
    return found


def table(code):
    lines = (ROOT / f"assets/lang/{code}.tsv").read_text().splitlines()
    return dict(line.split("\t", 1) for line in lines if line)


def verify():
    keys, bad = phrases(), 0
    for path in sorted((ROOT / "assets/lang").glob("*.tsv")):
        words = table(path.stem)
        missing = [] if path.stem == "pt-BR" else [key for key in keys if key not in words]
        stale = [key for key in words if key not in keys]
        holes = [key for key, value in words.items() if set(re.findall(r"\{\d\}", key)) - set(re.findall(r"\{\d\}", value))]
        for label, items in ("manque", missing), ("inutile", stale), ("{} perdu", holes):
            for item in items:
                print(f"{path.stem}: {label} : {item}")
                bad += 1
    print("Traductions complètes" if bad == 0 else f"{bad} problèmes")
    return bad != 0


if __name__ == "__main__":
    if sys.argv[1:] == ["verifie"]:
        sys.exit(verify())
    print("\n".join(phrases()))
