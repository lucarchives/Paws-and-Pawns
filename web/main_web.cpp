// Démarrage dans un navigateur : c'est lui qui appelle l'app à chaque image.
#include "app.hpp"

#include <SDL.h>
#include <emscripten.h>

#include <cstdio>
#include <filesystem>

namespace {
App* app = nullptr;
void image() {
    // « Quitter » n'a pas de sens dans une page : l'app reste ouverte.
    if (!app->tick()) app->stay();
}
}  // namespace

int main() {
    AppPaths paths{"/assets", "/sauvegarde/donnees", "/sauvegarde/skins", ""};
    std::error_code ignored;
    std::filesystem::create_directories(paths.data, ignored);
    std::filesystem::create_directories(paths.skins, ignored);
    app = new App;
    std::string error;
    if (!app->initialize(paths, false, true, error)) {
        std::fprintf(stderr, "Démarrage impossible : %s\n", error.c_str());
        return 1;
    }
    EM_ASM({ document.body.classList.add("pret"); });
    emscripten_set_main_loop(image, 0, false);
    return 0;
}
