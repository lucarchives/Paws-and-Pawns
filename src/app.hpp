#pragma once

#include "lang.hpp"
#include "audio.hpp"
#include "chesscom.hpp"
#include "daily.hpp"
#include "skills.hpp"
#include "achievements.hpp"
#include "gfx.hpp"
#include "history.hpp"
#include "http_client.hpp"
#include "input.hpp"
#include "lichess_client.hpp"
#include "online.hpp"
#include "motion.hpp"
#include "openings.hpp"
#include "passage.hpp"
#include "practice.hpp"
#include "puzzles.hpp"
#include "revisions.hpp"
#include "saved_game.hpp"
#include "settings.hpp"
#include "texture_packs.hpp"
#include "updater.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

class App;
class GameRecord;

class Screen {
public:
    virtual ~Screen() = default;
    virtual void update(App& app, const Input& input) = 0;
    virtual bool twoPads() const { return false; }  // une manette par joueur tant que cet écran est ouvert
    virtual void draw(App& app) = 0;
    virtual void resumed(App&) {}  // redevient l'écran du dessus
    virtual const GameRecord* record() const { return nullptr; }  // partie en cours, pour les tests
    virtual bool acceptsOnlineGame() const { return false; }
    // La séance du jour : appelé quand l'exercice va au bout, à la place de son enchaînement habituel.
    std::function<void()> onDone;
    bool quiet = false;  // un échiquier s'y est montré : la valse se tait tant que cet écran est ouvert
};

struct AppPaths {
    std::string assets;
    std::string data;
    std::string skins;
    std::string program;  // fichier à remplacer lors d'une mise à jour, vide sur ordinateur
};

// Une nouvelle à fêter : un succès, une compétence, un bot battu pour la première fois.
struct News {
    std::string text;         // la phrase du menu principal
    std::string label, name;  // les deux lignes de l'affiche ; sans nom, elle n'y paraît pas
    int success = -1, skill = -1;
    std::string bot;
};

class App {
public:
    bool initialize(const AppPaths& paths, bool hidden, bool network, std::string& error);
    void shutdown();
    // Traite une image ; false quand l'application doit se fermer.
    bool frame(const Input& input);
    void run();
    bool tick() { return frame(reader_.poll()); }  // une image, quand c'est le navigateur qui les demande
    void stay() { running_ = true, leaving_ = false; }

    void push(std::unique_ptr<Screen> screen);
    void pop();
    void replace(std::unique_ptr<Screen> screen, bool back = false);  // back : on revient sur ses pas
    void home();  // referme tout jusqu'au menu principal
    bool nested() const { return screens_.size() > 2; }  // la page d'avant n'est pas le menu
    // Quitter un exercice, une leçon ou un bilan : dit où l'on peut aller.
    void leave(const std::string& question, const std::string& message = "Revenir à la page précédente, ou aller au menu principal ?");
    void completed();  // l'exercice est allé au bout : le ferme et prévient la séance du jour
    void quit() { running_ = false, leaving_ = true; }
    void toggled(bool on);  // le son d'un réglage qui s'allume ou s'éteint, à la place de celui de l'appui

    // Zones tactiles déclarées pendant draw() et utilisées à l'image suivante.
    // Un identifiant négatif déclenche l'action de bouton correspondante.
    void zone(const SDL_Rect& rect, int id) {
        SDL_Rect seen{rect.x, rect.y + down_, rect.w, rect.h};
        if (sheetView.h > 0 && !SDL_IntersectRect(&seen, &sheetView, &seen)) return;
        zones_.push_back({seen, id});
    }
    SDL_Rect sheetView{};  // page qui défile : ses boutons s'arrêtent à son bord
    // La suite de la page se dessine et se touche plus bas.
    void lower(int down) { down_ = down, gfx.shift(down); }
    int lowered() const { return down_; }
    std::optional<SDL_Point> middleOf(int id) const;  // milieu de la zone la plus haute portant ce numéro, pour les tests
    void actionZone(const SDL_Rect& rect, Action action) { zone(rect, -static_cast<int>(action)); }
    // Une manette par joueur : à demander avant d'ouvrir un écran twoPads().
    bool pairPads() { return reader_.pair(); }
    bool padsReady() const { return reader_.ready(); }
    bool dialogOpen() const { return dialog_ != nullptr; }
    bool sureTaps = true;  // un double appui ne déclenche pas ce qui vient d'apparaître sous le doigt
    bool lively = true;  // le chat cligne des yeux et s'endort ; pas pendant les contrôles, qui comparent des images
    int hit(int x, int y) const;
    // Déplace le focus vers la zone la plus proche dans la direction demandée.
    int navigate(int focus, Action direction) const;

    // Une réponse à un geste, sur la ligne des touches.
    void toast(const std::string& message);
    // Une nouvelle à fêter : elle attend l'affiche de fin de partie ou le menu principal, seuls endroits où elle se montre.
    void announce(News one);
    std::vector<News> news;
    bool toasting() const { return static_cast<Sint32>(toastUntil_ - now_) > 0; }
    using Choice = std::function<void(int)>;
    // B ou un appui à côté des propositions ferme sans appeler le retour.
    void ask(const std::string& title, const std::string& message,
             std::vector<std::string> options, Choice choice, bool danger = false);
    using TextResult = std::function<void(const std::string&)>;
    void askText(const std::string& title, const std::string& guide, const std::string& initial,
                 std::size_t maxBytes, bool secret, TextResult result);

    std::string san(const std::string& value) const {
        return settings.localNotation ? localSan(value) : value;
    }
    const Theme& theme() const { return gfx.theme(); }
    void applyTheme();
    void applyLanguage();  // langue des réglages : textes et polices
    void applySkin();
    Uint32 now() const { return now_; }

    Gfx gfx;
    Motion motion;
    Pose pose;  // le chat de la page, relevé pendant draw()
    // Ce que le chat de la page ressent, un instant : il sursaute, ricane, s'affaisse, ou saute de joie.
    enum class Mood { None, Startled, Laughing, Sorry, Happy };
    void feel(Mood mood, int delay = 0) { mood_ = mood, moodAt_ = now_ + static_cast<Uint32>(delay); }
    void think() { thoughtAt_ = now_; }  // à chaque image où il réfléchit
    SDL_FPoint gesture();                // de combien il penche sur le côté, pour un dessin de 200 de large, et de combien il se dresse
    bool eyesShut() const;       // il cligne des yeux de temps en temps, et dort quand plus rien ne se passe
    bool asleep() const { return lively && !motion.still && now_ - touchedAt_ > 45000; }
    Uint32 bitAt = 0;            // la dernière seconde croquée par la pendule
    Passage passage;
    Uint32 step = 0;  // contrôles : chaque image avance l'horloge d'autant, au lieu du temps réel
    struct { SDL_Rect rect{}, clip{}; } moving;  // cadre du curseur en chemin : rect vide sinon
    AudioPlayer audio;
    Settings settings;
    SavedGames saved;
    History history;
    Revisions revisions;
    Daily daily;
    Skills skills;
    Achievements achievements;
    OpeningBook openings;
    PuzzleSet puzzles;
    HttpClient http;
    Updater updater;
    bool restart = false;  // relancer après la fermeture
    chesscom::Client chesscom{http};
    LichessLibrary library{http};
    std::unique_ptr<lichess::LichessClient> lichess;
    Online online;
    std::unique_ptr<TexturePackManager> skins;
    std::mt19937 random{std::random_device{}()};

    void paint();  // la page du dessus, chaque chose à sa place
    Screen* top() const { return screens_.empty() ? nullptr : screens_.back().get(); }

private:
    std::string assets_;
    int down_ = 0;
    struct Zone {
        SDL_Rect rect;
        int id;
    };
    struct Dialog {
        std::string title, message;
        std::vector<std::string> options;
        Choice choice;
        bool danger = false;
        int focus = 0;
        bool text = false, secret = false;
        TextResult result;
        bool closable() const;  // aucune proposition ne dit qu'on renonce : il faut une autre sortie
    };
    bool stray(const Input& input);  // le deuxième appui d'un double appui, sur autre chose que le premier
    void updateDialog(const Input& input);
    void drawDialog();
    void drawTallDialog();
    float noticeOpen() const;  // 0 : pas de notification, 1 : ouverte
    void drawToast(bool home);
    void applyPending();

    std::vector<std::unique_ptr<Screen>> screens_;
    std::vector<std::function<void()>> pending_;
    std::vector<Zone> zones_;
    std::unique_ptr<Dialog> dialog_;
    InputReader reader_;
    std::string toast_;
    Uint32 toastAt_ = 0, slideAt_ = 0;  // slideAt_ : son entrée ; un message qui en remplace un autre reste en place
    Uint32 toastUntil_ = 0;
    struct { int x = 0, y = 0, id = 0; Uint32 at = 0; const void* on = nullptr; } tap_;  // le dernier appui
    Uint32 achievementsAt_ = 0;  // dernière vérification des succès
    Uint32 now_ = 0, openedAt_ = 0;
    void drawFace(float eyes, float smile);  // deux yeux et un sourire dans le noir : l'ouverture et la fermeture
    Mood mood_ = Mood::None;
    Uint32 moodAt_ = 0, thoughtAt_ = 0, touchedAt_ = 0;
    const Theme* coat_ = nullptr;  // la robe d'avant, tant que la nouvelle se répand
    Uint32 coatAt_ = 0;
    const void* asked_ = nullptr;  // le dialogue affiché, et l'instant où il s'est ouvert ou fermé
    Uint32 askedAt_ = 0, answeredAt_ = 0;
    bool backwards_ = false;  // la page suivante est celle d'avant
    bool running_ = true, leaving_ = false;  // leaving_ : le joueur a demandé à quitter
};
