#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cstdio>

namespace {

std::string megabytes(std::size_t bytes) { return decimal(static_cast<double>(bytes) / 1e6); }

class UpdateScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        Updater& updater = app.updater;
        if (first_) {
            first_ = false;
            if (updater.state() != Updater::State::Available) updater.check();
        }
        if (input.action == Action::Back) return app.pop();
        if (focus_.update(app, input) != 1) return;
        switch (updater.state()) {
            case Updater::State::Available:
                if (!updater.possible()) return app.toast("Sur ordinateur, téléchargez la nouvelle version sur GitHub");
                return updater.download();
            case Updater::State::Ready:
                app.restart = true;
                return app.quit();
            case Updater::State::UpToDate:
            case Updater::State::Failed: return updater.check();
            default: return;
        }
    }

    void draw(App& app) override {
        using State = Updater::State;
        const Theme& t = app.theme();
        const Updater& updater = app.updater;
        const State state = updater.state();
        std::string headline, detail, action;
        switch (state) {
            case State::Idle:
            case State::Checking: headline = "Recherche d'une nouvelle version..."; break;
            case State::UpToDate:
                headline = "Paws and Pawns est à jour";
                detail = "Vous avez déjà la dernière version publiée.";
                action = "Vérifier à nouveau";
                break;
            case State::Available:
                headline = say("La version {0} est disponible", {updater.version()});
                detail = say("Téléchargement de {0} Mo depuis GitHub. Réglages, parties et progression sont conservés.", {megabytes(updater.size())});
                action = "Télécharger et installer";
                break;
            case State::Downloading:
                headline = say("Téléchargement de la version {0}", {updater.version()});
                detail = say("{0} Mo sur {1}. Vous pouvez continuer à jouer pendant ce temps.", {megabytes(updater.received()), megabytes(updater.size())});
                break;
            case State::Installing: headline = "Installation..."; break;
            case State::Ready:
                headline = say("La version {0} est prête", {updater.version()});
                detail = "Elle sera mise en place à la fermeture de l'application. N'éteignez pas la console à ce moment-là.";
                action = "Redémarrer Paws and Pawns";
                break;
            case State::Failed:
                headline = "Mise à jour impossible";
                detail = updater.error();
                action = "Réessayer";
                break;
        }
        const bool newer = state == State::Available || state == State::Downloading || state == State::Installing || state == State::Ready;
        const std::string word = state == State::Failed ? upper(tr("Raté")) : state == State::Checking || state == State::Idle ? upper(tr("Hum...")) : newer ? updater.version() : update::currentVersion();
        column(app, state == State::Failed ? "chat/las" : newer ? "chat/cote" : state == State::UpToDate ? "chat/joi" : "chat/bas",
               {word, state == State::Failed ? Jaw::Pout : state == State::Checking || state == State::Idle ? Jaw::Flat : Jaw::Grin},
               newer ? "Nouvelle version" : state == State::UpToDate ? "Dernière version" : "Mise à jour", say("Version installée : {0}", {update::currentVersion()}));
        title(app, "Mise à jour", Content.x);

        const SDL_Rect box{Content.x, 108, Content.w, 300};
        const SDL_Color ink = tile(app, box, t.card);
        const int used = app.gfx.paragraph(headline, box.x + 34, box.y + 34, box.w - 68, 84, ink, 160, Align::Left, Title);
        app.gfx.paragraph(detail, box.x + 34, box.y + 54 + used, box.w - 68, 20, ink, 84);
        static const std::pair<const char*, const char*> kept[3] = {{"Réglages", "conservés"}, {"Parties", "conservées"}, {"Progression", "conservée"}};
        for (int i = 0; i < 3; ++i) {
            const SDL_Rect rect{Content.x + i * 280, 418, 270, 104};
            const SDL_Color word2 = tile(app, rect, t.deep);
            eye(app, {rect.x + 22, rect.y + 32, 58, 40}, true, t.accent, t.deep);
            app.gfx.middle(kept[i].first, rect.x + 98, rect.y + 38, 32, word2, Align::Left, Title, 160);
            app.gfx.middle(kept[i].second, rect.x + 98, rect.y + 70, 17, t.soft, Align::Left, Plain, 160);
        }
        const SDL_Rect go{Content.x, 532, Content.w, 124};
        if (state == State::Downloading) {
            tile(app, go, t.deep);
            const double part = updater.size() == 0 ? 0 : std::min(1.0, static_cast<double>(updater.received()) / updater.size());
            app.gfx.fill({go.x, go.y, static_cast<int>(app.motion.glide("recu", static_cast<float>(go.w * part), 400)), go.h}, t.accent);
            app.gfx.middle(percent(static_cast<int>(part * 100)), go.x + 34, go.y + 62, 70, part > 0.2 ? t.onAccent : t.onDeep);
        }
        if (action.empty()) return footer(app, {{Action::Back, "Retour"}}, Content.x);
        const SDL_Color verb = tile(app, go, t.accent);
        app.gfx.middle(action, go.x + 34, go.y + 62, 62, verb, Align::Left, Title, 660);
        key(app, "A", go.x + go.w - 62, go.y + 62, 28, t.deep, t.onDeep);
        app.zone(go, 1);
        footer(app, {{Action::Confirm, action}, {Action::Back, "Retour"}}, Content.x);
    }

private:
    Focus focus_{1};
    bool first_ = true;
};

}  // namespace

std::unique_ptr<Screen> makeUpdateScreen() { return std::make_unique<UpdateScreen>(); }
