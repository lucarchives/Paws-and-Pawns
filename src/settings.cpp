#include "settings.hpp"
#include "audio.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

std::string packed(const Pace& pace) {
    return std::to_string(pace.mode) + std::to_string(pace.clock) + std::to_string(pace.blitz);
}

Pace unpacked(const std::string& value) {
    const auto digit = [&](std::size_t i, int count) {
        const int read = i < value.size() ? value[i] - '0' : 0;
        return read >= 0 && read < count ? read : 0;
    };
    return {digit(0, 3), digit(1, ClockChoices), digit(2, BlitzChoices)};
}

}  // namespace

void Settings::load(const std::string& directory) {
    directory_ = directory;
    std::error_code ignored;
    std::filesystem::create_directories(directory_, ignored);
    std::ifstream file(directory_ + "/reglages.ini");
    std::string line;
    if (file) tutorialSeen = true;  // l'application a déjà servi
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t equal = line.find('=');
        if (equal == std::string::npos) continue;
        const std::string key = line.substr(0, equal);
        const std::string value = line.substr(equal + 1);
        const int number = std::atoi(value.c_str());
        if (key == "theme") theme = value;
        else if (key == "sons" && number == 0) effects = music = 0;  // l'ancien réglage, tout ou rien
        else if (key == "effets") effects = std::clamp(2 * number, 0, VolumeSteps);  // du temps des cinq barres
        else if (key == "musique") music = std::clamp(2 * number, 0, VolumeSteps);
        else if (key == "volume_effets") effects = std::clamp(number, 0, VolumeSteps);
        else if (key == "volume_musique") music = std::clamp(number, 0, VolumeSteps);
        else if (key == "notation_fr") localNotation = number != 0;
        else if (key == "langue") language = value;
        else if (key == "tutoriel") tutorialSeen = number != 0;
        else if (key == "coordonnees") coordinates = number != 0;
        else if (key == "chesscom") chesscomUser = value;
        else if (key == "plateau") board = value;
        else if (key == "pieces") pieces = value;
        else if (key == "coups_possibles") legalMoves = number != 0;
        else if (key == "animations") animations = number != 0;
        else if (key == "bot") bot = value;
        else if (key == "bots_battus") {
            std::istringstream names(value);
            for (std::string name; std::getline(names, name, ',');) if (!name.empty()) beatenBots.insert(name);
        }
        else if (key == "lecons") {
            std::istringstream names(value);
            for (std::string name; std::getline(names, name, ',');) if (!name.empty()) coursesDone.insert(name);
        }
        else if (key == "chrono") {
            std::istringstream values(value);
            for (int& best : rushBest) if (!(values >> best) || best < 0) best = 0;
        }
        else if (key == "celebres") {
            std::istringstream items(value);
            for (std::string item; std::getline(items, item, ',');) {
                const std::size_t colon = item.find(':');
                if (colon != std::string::npos) famousBest[item.substr(0, colon)] = std::clamp(std::atoi(item.c_str() + colon + 1), 0, 100);
            }
        }
        else if (key == "finales") {
            std::istringstream items(value);
            for (std::string item; std::getline(items, item, ',');) {
                const std::size_t colon = item.find(':');
                if (colon != std::string::npos) endgameBest[item.substr(0, colon)] = std::max(0, std::atoi(item.c_str() + colon + 1));
            }
        }
        else if (key == "themes_parties") {  // « themes » venait des problèmes : il ne compte plus
            std::istringstream items(value);
            for (std::string item; std::getline(items, item, ',');) {
                const std::size_t colon = item.find(':');
                if (colon == std::string::npos) continue;
                for (const char c : item.substr(colon + 1)) if (c == '0' || c == '1') noteTheme(item.substr(0, colon), c == '1');
            }
        }
        else if (key == "parcours") {
            for (const char c : value) if (c >= '0' && c <= '3' && pathStars.size() < 100) pathStars += c;
        }
        else if (key == "bot_couleur") botColor = std::clamp(number, 0, 2);
        else if (key == "bot_cadence") botPace = unpacked(value);
        else if (key == "a_deux_cadence") hotseatPace = unpacked(value);
        else if (key == "entrainement_camp") trainSide = std::clamp(number, 0, 3);
        else if (key == "a_deux_couleur") hotseatSide = std::clamp(number, 0, 2);
        else if (key == "a_deux_manettes") twoPads = number != 0;
        else if (key == "entrainement_aides") {
            for (std::size_t i = 0; i < trainAids.size() && i < value.size(); ++i) trainAids[i] = value[i] == '1';
        }
        else if (key == "rotation") autoRotate = number != 0;
        else if (key == "problemes_niveau") puzzleRating = std::clamp(number, 400, 3000);
        else if (key == "problemes_difficulte") puzzleLevel = std::clamp(number, 1, 3);
        else if (key == "tri") sorting = std::clamp(number, 0, 2);
        else if (key == "difficultes") {
            for (std::size_t i = 0; i < shownLevels.size() && i < value.size(); ++i) shownLevels[i] = value[i] == '1';
        }
        else if (key == "problemes_reussis") puzzlesSolved = std::max(0, number);
        else if (key == "problemes_rates") puzzlesFailed = std::max(0, number);
        else if (key == "serie") puzzleStreak = std::max(0, number);
        else if (key == "meilleure_serie") bestStreak = std::max(0, number);
    }
    std::ifstream solved(directory_ + "/problemes_resolus.txt");
    while (std::getline(solved, line)) {
        if (!line.empty()) solvedIds.insert(line);
    }
}

bool Settings::save() const {
    // Écriture dans un fichier voisin puis renommage : une coupure ne vide pas les réglages.
    const std::string path = directory_ + "/reglages.ini";
    const std::string temporary = path + ".tmp";
    {
        std::ofstream file(temporary, std::ios::trunc);
        file << "langue=" << language << "\ntheme=" << theme << "\nvolume_effets=" << effects << "\nvolume_musique=" << music << "\nnotation_fr=" << localNotation
             << "\ncoordonnees=" << coordinates << "\nchesscom=" << chesscomUser
             << "\nbot=" << bot << "\nplateau=" << board << "\npieces=" << pieces
             << "\nbot_cadence=" << packed(botPace) << "\na_deux_cadence=" << packed(hotseatPace)
             << "\nanimations=" << animations << "\ntutoriel=" << tutorialSeen << "\ncoups_possibles=" << legalMoves << "\nbot_couleur=" << botColor
             << "\nrotation=" << autoRotate << "\nproblemes_niveau=" << puzzleRating
             << "\nproblemes_reussis=" << puzzlesSolved << "\nproblemes_rates=" << puzzlesFailed
             << "\nserie=" << puzzleStreak << "\nmeilleure_serie=" << bestStreak << "\nbots_battus=";
        for (const std::string& name : beatenBots) file << name << ',';
        file << "\na_deux_manettes=" << twoPads << "\na_deux_couleur=" << hotseatSide << "\nentrainement_camp=" << trainSide << "\nentrainement_aides=";
        for (const bool on : trainAids) file << on;
        file << "\nproblemes_difficulte=" << puzzleLevel << "\ntri=" << sorting << "\ndifficultes=";
        for (const bool on : shownLevels) file << on;
        file << "\nlecons=";
        for (const std::string& name : coursesDone) file << name << ',';
        file << "\nchrono=" << rushBest[0] << ' ' << rushBest[1] << ' ' << rushBest[2] << "\ncelebres=";
        for (const auto& [key, best] : famousBest) file << key << ':' << best << ',';
        file << "\nfinales=";
        for (const auto& [key, best] : endgameBest) file << key << ':' << best << ',';
        file << "\nthemes_parties=";
        for (const auto& [key, results] : themeResults) file << key << ':' << results << ',';
        file << "\nparcours=" << pathStars << '\n';
        file.flush();
        if (!file) return false;
    }
    std::error_code error;
    std::filesystem::remove(path, error);  // FAT32 : rename n'écrase pas toujours
    std::filesystem::rename(temporary, path, error);
    return !error;
}

void Settings::markSolved(const std::string& id) {
    if (id.empty() || !solvedIds.insert(id).second) return;
    std::ofstream file(directory_ + "/problemes_resolus.txt", std::ios::app);
    file << id << '\n';
}

void Settings::noteTheme(const std::string& theme, bool solved) {
    std::string& results = themeResults[theme];
    results += solved ? '1' : '0';
    if (results.size() > ThemeMemory) results.erase(0, results.size() - ThemeMemory);
}

int Settings::themePercent(const std::string& theme) const {
    const auto known = themeResults.find(theme);
    if (known == themeResults.end() || known->second.size() < ThemeNeeded) return -1;
    return static_cast<int>(std::count(known->second.begin(), known->second.end(), '1') * 100 / static_cast<long>(known->second.size()));
}

void Settings::setLevelStars(int level, int stars) {
    if (static_cast<int>(pathStars.size()) <= level) pathStars.resize(level + 1, '0');
    if (stars > levelStars(level)) pathStars[level] = static_cast<char>('0' + stars);
}
