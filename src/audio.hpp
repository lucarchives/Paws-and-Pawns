#pragma once

#include <SDL.h>

#include <atomic>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

class TexturePackManager;

constexpr int VolumeSteps = 10;  // 0 : coupé
// On joue des dizaines de coups par partie : leur bruit reste au fond. Ce qui change la partie s'entend un peu mieux.
constexpr float Quiet = 0.38F, Telling = 0.58F;

// Les effets se superposent ; la valse des menus tourne en boucle, en fondu. Deux volumes séparés.
class AudioPlayer {
public:
    bool initialize(const std::string& assetDirectory, std::string& error);
    void applyTexturePack(const TexturePackManager& packs, std::string& warning);
    // Un son par son nom dans assets/audio. « pose », « pose2 », « pose3 » : une version au hasard, jamais
    // deux fois de suite. rate change la hauteur ; delay attend, en millisecondes.
    // Répété, un son ne s'empile pas : le nouveau remplace l'ancien, et se fait de plus en plus discret.
    bool play(const std::string& name, float gain = 1, float rate = 1, int delay = 0);
    void stop(const std::string& prefix);  // fait taire, sans clic, les sons dont le nom commence ainsi
    void skipWaiting();  // oublie les sons programmés pour plus tard : l'écran a changé
    void music(bool wanted);
    std::size_t sounding() const;  // combien d'effets s'entendent ou attendent leur tour
    void setVolumes(int effects, int music);
    void fadeOut(int milliseconds);  // tout s'éteint, avant de fermer
    void shutdown();
    bool available() const { return device_ != 0; }

    // Pour les tests : les derniers noms demandés, et ceux qui n'existent pas.
    std::vector<std::string> heard;
    std::set<std::string> unknown;
    bool musicOn() const { return musicWanted_; }

private:
    using Samples = std::vector<Sint16>;  // mono pour les effets, stéréo pour la musique ; vide tant qu'il n'est pas lu
    struct Bank {
        std::vector<std::shared_ptr<Samples>> versions;
        std::size_t last = 0;
    };
    struct Voice {
        std::string name;
        std::shared_ptr<Samples> samples;
        double position = 0, rate = 1;
        float gain = 1, fade = 1, fadeStep = 0;
        int delay = 0;
    };
    struct Repeat { Uint32 at = 0; int count = 0; };  // la dernière demande d'un son, et combien se sont suivies de près
    static void SDLCALL callback(void* self, Uint8* stream, int length);
    void mix(Sint16* output, int frames);
    void load(const std::vector<std::pair<std::string, std::shared_ptr<Samples>>>& files, const std::string& musicFile);

    SDL_AudioDeviceID device_ = 0;
    std::map<std::string, Bank> banks_;
    std::map<std::string, Repeat> repeats_;
    std::map<std::string, std::shared_ptr<Samples>> custom_;  // sons d'un skin, par nom de fichier
    std::mt19937 random_{std::random_device{}()};
    std::thread loader_;  // lire tous les sons prend une seconde : l'accueil ne l'attend pas
    std::atomic<bool> closing_{false};

    // Partagé avec le fil du son : à toucher sous SDL_LockAudioDevice.
    std::vector<Voice> voices_;
    Samples music_;
    std::size_t musicAt_ = 0;
    float effectGain_ = 0, musicGain_ = 0, musicLevel_ = 0, master_ = 1, masterStep_ = 0;
    bool musicWanted_ = false;
    std::vector<float> buffer_;
};
