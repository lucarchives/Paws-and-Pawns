#include "audio.hpp"
#include "lang.hpp"
#include "texture_packs.hpp"
#include "threads.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <utility>

namespace {

constexpr int Rate = 48000;
constexpr const char* MusicFile = "valse";
constexpr std::size_t MusicFrames = 2356363;  // 72 temps à 88 par minute : la boucle exacte, sans le bourrage du fichier

// Les fichiers sont enregistrés 2,5 fois plus fort que prévu : le cran 6 les remet à leur niveau, 7 à 10 montent au-delà.
constexpr float EffectGains[VolumeSteps + 1] = {0, 0.05F, 0.1F, 0.14F, 0.2F, 0.28F, 0.4F, 0.53F, 0.7F, 0.92F, 1.2F};
constexpr float MusicGains[VolumeSteps + 1] = {0, 0.02F, 0.04F, 0.057F, 0.08F, 0.11F, 0.15F, 0.2F, 0.27F, 0.35F, 0.45F};

// Les huit sons qu'un skin peut remplacer, et ce qu'ils remplacent ici.
struct Replaced { const char* file; std::vector<const char*> names; };
const std::vector<Replaced>& replaced() {
    static const std::vector<Replaced> list = {
        {"move-self.wav", {"pose"}}, {"capture.wav", {"prise", "mange"}}, {"castle.wav", {"roque"}}, {"move-check.wav", {"echec", "menace"}},
        {"promote.wav", {"couronne", "creneaux", "entaille", "cabriole"}}, {"game-start.wav", {"debut", "depart"}},
        {"game-end.wav", {"victoire", "defaite", "nulle"}}, {"notify.wav", {"message", "juste", "faux"}}};
    return list;
}

bool loadSound(const std::string& path, int channels, std::vector<Sint16>& output, std::string& error) {
    std::error_code fileSizeError;
    const std::uintmax_t fileSize = std::filesystem::file_size(path, fileSizeError);
    if (fileSizeError || fileSize == 0 || fileSize > 16 * 1024 * 1024) {
        error = std::string("Audio clip has an invalid or excessive size: ") + path;
        return false;
    }

    SDL_AudioSpec sourceSpec{};
    Uint8* sourceBuffer = nullptr;
    Uint32 sourceLength = 0;
    if (SDL_LoadWAV(path.c_str(), &sourceSpec, &sourceBuffer, &sourceLength) == nullptr) {
        error = std::string("Unable to load ") + path + ": " + SDL_GetError();
        return false;
    }

    SDL_AudioCVT converter;
    const int conversionRequired = SDL_BuildAudioCVT(
        &converter, sourceSpec.format, sourceSpec.channels, sourceSpec.freq,
        AUDIO_S16SYS, static_cast<Uint8>(channels), Rate);
    if (conversionRequired < 0) {
        error = std::string("Unable to convert ") + path + ": " + SDL_GetError();
        SDL_FreeWAV(sourceBuffer);
        return false;
    }

    const auto store = [&output](const Uint8* bytes, std::size_t length) {
        output.resize(length / sizeof(Sint16));
        std::memcpy(output.data(), bytes, output.size() * sizeof(Sint16));
    };
    if (conversionRequired == 0) {
        store(sourceBuffer, sourceLength);
    } else {
        if (converter.len_mult <= 0 ||
            sourceLength > static_cast<Uint32>(INT_MAX / converter.len_mult) ||
            static_cast<std::uint64_t>(sourceLength) *
                    static_cast<unsigned int>(converter.len_mult) >
                32ULL * 1024 * 1024) {
            error = std::string("Audio clip is too large: ") + path;
            SDL_FreeWAV(sourceBuffer);
            return false;
        }
        converter.len = static_cast<int>(sourceLength);
        converter.buf = static_cast<Uint8*>(
            SDL_malloc(static_cast<std::size_t>(sourceLength) * converter.len_mult));
        if (converter.buf == nullptr) {
            error = std::string("Unable to allocate audio buffer for ") + path;
            SDL_FreeWAV(sourceBuffer);
            return false;
        }
        std::memcpy(converter.buf, sourceBuffer, sourceLength);
        if (SDL_ConvertAudio(&converter) != 0) {
            error = std::string("Unable to convert ") + path + ": " + SDL_GetError();
            SDL_free(converter.buf);
            SDL_FreeWAV(sourceBuffer);
            return false;
        }
        store(converter.buf, static_cast<std::size_t>(converter.len_cvt));
        SDL_free(converter.buf);
    }
    SDL_FreeWAV(sourceBuffer);
    return true;
}

// « pose3 » est une version de « pose » ; « entree-3 » est un son à part entière.
std::string familyOf(std::string name) {
    std::size_t end = name.size();
    while (end > 0 && name[end - 1] >= '0' && name[end - 1] <= '9') --end;
    if (end > 0 && name[end - 1] != '-') name.resize(end);
    return name;
}

// Les bruits qui ne se superposent jamais : deux voix, deux entrées de menu, deux passages. Les autres, chacun avec lui-même.
std::string groupOf(const std::string& name) {
    for (const char* group : {"v-", "entree-", "passage-", "miaou"}) if (name.rfind(group, 0) == 0) return group;
    return name;
}

// Ceux-là se suivent exprès : les étoiles d'un niveau, les dents d'une analyse, les souris croquées.
bool inSeries(const std::string& name) { return name == "etoile" || name == "dent" || name == "croque"; }

struct Lock {
    explicit Lock(SDL_AudioDeviceID device) : device_(device) { SDL_LockAudioDevice(device_); }
    ~Lock() { SDL_UnlockAudioDevice(device_); }
    SDL_AudioDeviceID device_;
};

}  // namespace

bool AudioPlayer::initialize(const std::string& assetDirectory, std::string& error) {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        error = SDL_GetError();
        return false;
    }
    std::error_code ignored;
    std::string musicFile;
    std::vector<std::pair<std::string, std::shared_ptr<Samples>>> files;
    for (const auto& entry : std::filesystem::directory_iterator(assetDirectory + "/audio", ignored)) {
        if (entry.path().extension() != ".wav") continue;
        const std::string name = entry.path().stem().string();
        if (name == MusicFile) {
            musicFile = entry.path().string();
            continue;
        }
        auto samples = std::make_shared<Samples>();
        banks_[familyOf(name)].versions.push_back(samples);
        // Le premier son se joue dès l'ouverture : il est lu tout de suite.
        if (name == "signature") loadSound(entry.path().string(), 1, *samples, error);
        else files.emplace_back(entry.path().string(), std::move(samples));
    }

    SDL_AudioSpec desired{};
    desired.freq = Rate;
    desired.format = AUDIO_S16SYS;
    desired.channels = 2;
    desired.samples = 1024;
    desired.callback = callback;
    desired.userdata = this;
    voices_.reserve(32);
    device_ = SDL_OpenAudioDevice(nullptr, 0, &desired, nullptr, 0);
    if (device_ == 0) {
        error = SDL_GetError();
        return false;
    }
    SDL_PauseAudioDevice(device_, 0);
    loader_ = std::thread([this, files = std::move(files), musicFile] { load(files, musicFile); });
    return true;
}

void AudioPlayer::load(const std::vector<std::pair<std::string, std::shared_ptr<Samples>>>& files, const std::string& musicFile) {
    useCore(2);
    std::string ignored;
    for (const auto& [path, samples] : files) {
        Samples read;
        if (closing_) return;
        if (!loadSound(path, 1, read, ignored)) continue;
        const Lock lock(device_);
        samples->swap(read);
    }
    Samples music;
    if (closing_ || musicFile.empty() || !loadSound(musicFile, 2, music, ignored)) return;
    music.resize(std::min(music.size(), MusicFrames * 2));
    const Lock lock(device_);
    music_.swap(music);
}

void AudioPlayer::applyTexturePack(const TexturePackManager& packs, std::string& warning) {
    custom_.clear();
    for (const Replaced& sound : replaced()) {
        const std::string path = packs.activeAssetPath(std::string("Audio/") + sound.file);
        if (path.empty()) continue;
        std::string error;
        auto samples = std::make_shared<Samples>();
        if (loadSound(path, 1, *samples, error)) {
            for (const char* name : sound.names) custom_[name] = samples;
        } else {
            if (!warning.empty()) warning += " ";
            warning += say("Son illisible : {0}.", {sound.file});
        }
    }
}

bool AudioPlayer::play(const std::string& name, float gain, float rate, int delay) {
    if (heard.size() > 200) heard.erase(heard.begin(), heard.begin() + 100);
    heard.push_back(name);
    const auto bank = banks_.find(name);
    if (bank == banks_.end()) {
        unknown.insert(name);
        return false;
    }
    if (!available()) return false;
    // Des appuis en rafale : un seul son à la fois, sans se bousculer, et plus bas à chaque répétition.
    const std::string group = groupOf(name);
    const bool series = inSeries(name);
    Repeat& repeat = repeats_[group];
    const Uint32 now = SDL_GetTicks(), at = now + static_cast<Uint32>(delay);
    const Sint32 gap = repeat.at == 0 ? INT_MAX : static_cast<Sint32>(at - repeat.at);
    const bool pending = repeat.at != 0 && static_cast<Sint32>(repeat.at - now) > 0;  // le précédent ne s'est pas encore fait entendre
    if (std::abs(gap) < (series || pending ? 40 : 90) && !(pending && group != name)) return false;
    if (!series && !pending) {
        repeat.count = gap < 700 ? std::min(repeat.count + 1, 4) : 0;
    }
    if (!series) gain *= 1 - 0.16F * repeat.count;
    repeat.at = std::max<Uint32>(1, at);

    std::shared_ptr<Samples> samples;
    const auto custom = custom_.find(name);
    if (custom != custom_.end()) {
        samples = custom->second;
        rate = 1;
    } else {
        const std::size_t count = bank->second.versions.size();
        if (count > 1) bank->second.last = (bank->second.last + 1 + random_() % (count - 1)) % count;
        samples = bank->second.versions[bank->second.last];
    }
    Voice voice;
    voice.name = name;
    voice.samples = std::move(samples);
    voice.rate = rate;
    voice.gain = gain;
    voice.delay = delay * (Rate / 1000);
    const Lock lock(device_);
    if (voice.samples->empty()) return false;
    if (!series) {
        for (Voice& other : voices_) {
            if (groupOf(other.name) != group) continue;
            if (other.delay > 0) other.fade = 0;
            else other.fadeStep = std::max(other.fadeStep, 1.0F / (0.045F * Rate));
        }
    }
    if (voices_.size() >= 24) voices_.erase(voices_.begin());
    voices_.push_back(std::move(voice));
    return true;
}

void AudioPlayer::stop(const std::string& prefix) {
    if (!available()) return;
    const Lock lock(device_);
    for (Voice& voice : voices_) {
        if (voice.name.rfind(prefix, 0) != 0) continue;
        if (voice.delay > 0 || voice.position == 0) voice.fade = 0;  // pas encore entendu
        voice.fadeStep = 1.0F / (0.05F * Rate);
    }
}

void AudioPlayer::skipWaiting() {
    if (!available()) return;
    const Lock lock(device_);
    for (Voice& voice : voices_) if (voice.delay > 0) voice.fade = 0;
}

std::size_t AudioPlayer::sounding() const {
    if (!available()) return 0;
    const Lock lock(device_);
    return static_cast<std::size_t>(std::count_if(voices_.begin(), voices_.end(), [](const Voice& voice) { return voice.fade > 0 && voice.fadeStep == 0; }));
}

void AudioPlayer::music(bool wanted) {
    if (wanted == musicWanted_) return;
    if (!available()) {
        musicWanted_ = wanted;
        return;
    }
    const Lock lock(device_);
    musicWanted_ = wanted;
}

void AudioPlayer::setVolumes(int effects, int music) {
    const float effect = EffectGains[std::clamp(effects, 0, VolumeSteps)], tune = MusicGains[std::clamp(music, 0, VolumeSteps)];
    if (available()) SDL_LockAudioDevice(device_);
    effectGain_ = effect;
    musicGain_ = tune;
    if (available()) SDL_UnlockAudioDevice(device_);
}

void AudioPlayer::fadeOut(int milliseconds) {
    if (!available()) return;
    const Lock lock(device_);
    masterStep_ = 1.0F / (static_cast<float>(std::max(1, milliseconds)) / 1000 * Rate);
}

void SDLCALL AudioPlayer::callback(void* self, Uint8* stream, int length) {
    static_cast<AudioPlayer*>(self)->mix(reinterpret_cast<Sint16*>(stream), length / 4);
}

void AudioPlayer::mix(Sint16* output, int frames) {
    buffer_.assign(static_cast<std::size_t>(frames) * 2, 0.0F);
    for (Voice& voice : voices_) {
        const Samples& samples = *voice.samples;
        for (int i = 0; i < frames; ++i) {
            if (voice.delay > 0 && voice.fade > 0) {
                --voice.delay;
                continue;
            }
            const std::size_t at = static_cast<std::size_t>(voice.position);
            if (at + 1 >= samples.size() || voice.fade <= 0) {
                voice.fade = 0;
                break;
            }
            const float part = static_cast<float>(voice.position - static_cast<double>(at));
            const float value = (samples[at] + (samples[at + 1] - samples[at]) * part) * voice.gain * voice.fade * effectGain_;
            buffer_[i * 2] += value;
            buffer_[i * 2 + 1] += value;
            voice.position += voice.rate;
            voice.fade -= voice.fadeStep;
        }
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& voice) { return voice.fade <= 0; }), voices_.end());

    // Le volume de la valse rejoint le sien en un quart de seconde ; silencieuse, elle s'arrête là où elle en est.
    const float wanted = musicWanted_ ? musicGain_ : 0;
    if (!music_.empty() && (wanted > 0 || musicLevel_ > 0)) {
        constexpr float Follow = 1.0F / (0.13F * Rate);
        for (int i = 0; i < frames; ++i) {
            musicLevel_ += (wanted - musicLevel_) * Follow;
            buffer_[i * 2] += music_[musicAt_ * 2] * musicLevel_;
            buffer_[i * 2 + 1] += music_[musicAt_ * 2 + 1] * musicLevel_;
            if (++musicAt_ >= music_.size() / 2) musicAt_ = 0;
        }
        if (wanted <= 0 && musicLevel_ < 0.0005F) musicLevel_ = 0;
    }

    for (int i = 0; i < frames; ++i) {
        for (int side = 0; side < 2; ++side) {
            // Au-delà des quatre cinquièmes, les crêtes s'arrondissent au lieu de saturer.
            float value = buffer_[i * 2 + side] / 32768 * master_;
            const float size = std::fabs(value);
            if (size > 0.8F) value = std::copysign(0.8F + 0.2F * std::tanh((size - 0.8F) / 0.2F), value);
            output[i * 2 + side] = static_cast<Sint16>(value * 32767);
        }
        master_ = std::max(0.0F, master_ - masterStep_);
    }
}

void AudioPlayer::shutdown() {
    closing_ = true;
    if (loader_.joinable()) loader_.join();
    if (device_ != 0) SDL_CloseAudioDevice(device_);
    device_ = 0;
    voices_.clear();
    banks_.clear();
    custom_.clear();
}
