#pragma once

#include "chess.hpp"

#include <map>
#include <string>
#include <vector>

struct Verdict;
class GameRecord;

// Révision espacée : chaque réussite repousse la prochaine fois, un échec ramène au lendemain.
struct Card {
    static constexpr int Steps = 5;
    static constexpr int Days[Steps] = {1, 3, 7, 16, 35};
    int step = -1;  // -1 : jamais vue
    int due = 0;    // numéro du jour

    void answer(bool success, int day) {
        step = success ? (step + 1 < Steps ? step + 1 : Steps - 1) : 0;
        due = day + Days[step];
    }
};

// Une erreur de la personne, à rejouer comme un problème.
struct Mistake {
    static constexpr int Learned = 4;  // réussites espacées pour la considérer comprise
    std::string position;  // FEN, la personne au trait
    std::string played, best;  // UCI
    int before = 0;        // évaluation avec le meilleur coup, en centipions, vue de la personne
    std::string quality;   // clé du badge
    std::string opponent;  // nom à afficher
    std::string date;
    int seen = 0;          // combien de fois cette erreur a été commise
    Card card{0, 0};       // la commettre vaut un échec : la première réussite compte

    bool learned() const { return card.step >= Learned; }
};

// Un problème de la base raté : il revient lui aussi.
struct FailedPuzzle {
    std::string id, date;
    int seen = 0;  // combien de fois il a été raté
    Card card;

    bool learned() const { return card.step >= Mistake::Learned; }
};

class Revisions {
public:
    static constexpr std::size_t Most = 300;
    static constexpr std::size_t PerGame = 2;  // une partie en laisse une ou deux : assez pour apprendre, pas assez pour lasser

    void load(const std::string& directory);

    // Garde les erreurs les plus instructives d'une partie analysée ; renvoie combien sont nouvelles.
    int collect(const GameRecord& record, const Verdict& verdict, chess::Color human, const std::string& opponent, const std::string& date);
    const std::vector<Mistake>& mistakes() const { return mistakes_; }
    std::vector<std::string> dueMistakes(int day) const;  // positions à revoir, les plus en retard d'abord
    const Mistake* find(const std::string& position) const;
    void answer(const std::string& position, bool success, int day);
    void forget(const std::string& position);
    int learned() const;

    const std::vector<FailedPuzzle>& puzzles() const { return puzzles_; }
    std::vector<std::string> duePuzzles(int day) const;  // les plus en retard d'abord
    bool knows(const std::string& id) const;
    // Raté : il est retenu, ou repart de zéro. Réussi : il ne compte que s'il était à revoir.
    void puzzle(const std::string& id, bool success, int day, const std::string& date);
    void forgetPuzzle(const std::string& id);
    std::size_t due(int day) const { return dueMistakes(day).size() + duePuzzles(day).size(); }

    // Leçons d'ouverture déjà jouées de mémoire, par nom.
    const std::map<std::string, Card>& openings() const { return openings_; }
    std::vector<std::string> dueOpenings(int day) const;
    // Une leçon rejouée avant l'heure ne progresse pas ; ratée, elle revient quand même demain.
    void opening(const std::string& name, bool success, int day);

private:
    void saveMistakes() const;
    void saveOpenings() const;
    void savePuzzles() const;

    std::string directory_;
    std::vector<Mistake> mistakes_;
    std::vector<FailedPuzzle> puzzles_;
    std::map<std::string, Card> openings_;
};
