// Les demandes au réseau, confiées à fetch(). Tout se passe sur le fil de l'affichage : les morceaux reçus attendent
// dans la page, et curl_multi_perform() les relève à chaque image.
#include <curl/curl.h>

#include <emscripten.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

struct CURL {
    std::string url, method, body, agent;
    long bodySize = -1, timeout = 0, status = 0;
    bool post = false, follow = false, done = false;
    curl_slist* headers = nullptr;
    curl_write_callback write = nullptr;
    void* target = nullptr;
    void* mine = nullptr;
    int id = 0;  // 0 : pas partie
};
struct CURLM {
    std::vector<CURL*> handles;
    std::vector<CURLMsg> finished;
    CURLMsg last{};
};

EM_JS(int, webStart, (const char* url, const char* method, const char* headers, const char* body, int bodySize, int timeout, int follow), {
    const all = Module.demandes = Module.demandes || {suivante: 1};
    const id = all.suivante++, one = all[id] = {morceaux: [], fini: 0, statut: 0, erreur: 0, stop: new AbortController()};
    const entetes = {};
    for (const line of UTF8ToString(headers).split("\n")) {
        const at = line.indexOf(":");
        if (at > 0) entetes[line.slice(0, at)] = line.slice(at + 1).trim();
    }
    const options = {method: UTF8ToString(method), headers: entetes, credentials: "omit", referrerPolicy: "no-referrer", signal: one.stop.signal,
                     redirect: follow || !entetes["Authorization"] ? "follow" : "error"};  // un jeton ne suit pas une redirection
    if (bodySize > 0) options.body = HEAPU8.slice(body, body + bodySize);
    const clock = timeout > 0 ? setTimeout(() => { one.erreur = 28; one.stop.abort(); }, timeout) : 0;
    (async () => {
        const answer = await fetch(UTF8ToString(url), options);
        one.statut = answer.status;
        const reader = answer.body && answer.body.getReader();
        while (reader) {
            const {done, value} = await reader.read();
            if (done) break;
            if (value.length > 0) one.morceaux.push(value);
        }
    })().catch(() => { one.erreur = one.erreur || 7; }).then(() => { clearTimeout(clock); one.fini = 1; });
    return id;
});
EM_JS(void, webStop, (int id), {
    const one = Module.demandes && Module.demandes[id];
    if (!one) return;
    delete Module.demandes[id];
    one.stop.abort();
});
EM_JS(int, webStatus, (int id), { return Module.demandes[id].statut; });
EM_JS(int, webDone, (int id), { const one = Module.demandes[id]; return one.fini && one.morceaux.length == 0 ? 1 : 0; });
EM_JS(int, webError, (int id), { return Module.demandes[id].erreur; });
EM_JS(int, webNext, (int id), { const one = Module.demandes[id]; return one.morceaux.length ? one.morceaux[0].length : 0; });
EM_JS(void, webTake, (int id, char* out), { HEAPU8.set(Module.demandes[id].morceaux.shift(), out); });

CURLcode curl_global_init(long) { return CURLE_OK; }
void curl_global_cleanup() {}
CURL* curl_easy_init() { return new CURL; }
void curl_easy_cleanup(CURL* easy) {
    if (easy == nullptr) return;
    if (easy->id != 0) webStop(easy->id);
    delete easy;
}

CURLcode curl_easy_setopt(CURL* easy, CURLoption option, long value) {
    if (option == CURLOPT_TIMEOUT_MS) easy->timeout = value;
    else if (option == CURLOPT_POST) easy->post = value != 0;
    else if (option == CURLOPT_POSTFIELDSIZE) easy->bodySize = value;
    else if (option == CURLOPT_FOLLOWLOCATION) easy->follow = value != 0;
    return CURLE_OK;
}
CURLcode curl_easy_setopt(CURL* easy, CURLoption option, const char* value) {
    if (option == CURLOPT_URL) easy->url = value;
    else if (option == CURLOPT_CUSTOMREQUEST) easy->method = value;
    else if (option == CURLOPT_POSTFIELDS) easy->body = value;
    return CURLE_OK;  // le navigateur garde son propre nom et sa propre compression
}
CURLcode curl_easy_setopt(CURL* easy, CURLoption option, void* value) {
    if (option == CURLOPT_WRITEDATA) easy->target = value;
    else if (option == CURLOPT_PRIVATE) easy->mine = value;
    return CURLE_OK;
}
CURLcode curl_easy_setopt(CURL* easy, CURLoption, curl_slist* value) { return easy->headers = value, CURLE_OK; }
CURLcode curl_easy_setopt(CURL* easy, CURLoption, curl_write_callback value) { return easy->write = value, CURLE_OK; }

CURLcode curl_easy_getinfo(CURL* easy, CURLINFO, long* value) { return *value = easy->status, CURLE_OK; }
CURLcode curl_easy_getinfo(CURL* easy, CURLINFO, void* value) { return *static_cast<void**>(value) = easy->mine, CURLE_OK; }

const char* curl_easy_strerror(CURLcode code) {
    switch (code) {
        case CURLE_OPERATION_TIMEDOUT: return "Timeout was reached";
        case CURLE_WRITE_ERROR: return "Response too large";
        default: return "Could not connect to server";
    }
}

CURLM* curl_multi_init() { return new CURLM; }
CURLMcode curl_multi_cleanup(CURLM* multi) { return delete multi, CURLM_OK; }

CURLMcode curl_multi_add_handle(CURLM* multi, CURL* easy) {
    std::string headers;
    for (const curl_slist* one = easy->headers; one != nullptr; one = one->next) headers += std::string(one->data) + "\n";
    const std::string method = !easy->method.empty() ? easy->method : easy->post || !easy->body.empty() ? "POST" : "GET";
    easy->id = webStart(easy->url.c_str(), method.c_str(), headers.c_str(), easy->body.data(), static_cast<int>(easy->body.size()), static_cast<int>(easy->timeout), easy->follow);
    std::fill(headers.begin(), headers.end(), '\0');
    multi->handles.push_back(easy);
    return CURLM_OK;
}

CURLMcode curl_multi_remove_handle(CURLM* multi, CURL* easy) {
    multi->handles.erase(std::remove(multi->handles.begin(), multi->handles.end(), easy), multi->handles.end());
    multi->finished.erase(std::remove_if(multi->finished.begin(), multi->finished.end(), [&](const CURLMsg& one) { return one.easy_handle == easy; }), multi->finished.end());
    if (easy->id != 0) webStop(easy->id);
    easy->id = 0;
    return CURLM_OK;
}

CURLMcode curl_multi_perform(CURLM* multi, int* running) {
    const auto held = [&](CURL* easy) { return std::find(multi->handles.begin(), multi->handles.end(), easy) != multi->handles.end(); };
    const auto finish = [&](CURL* easy, CURLcode result) {
        CURLMsg message{CURLMSG_DONE, easy, {}};
        message.data.result = result;
        easy->done = true;
        multi->finished.push_back(message);
    };
    const std::vector<CURL*> now = multi->handles;
    for (CURL* easy : now) {
        if (!held(easy) || easy->done) continue;
        easy->status = webStatus(easy->id);
        bool refused = false;
        for (int size = webNext(easy->id); size > 0; size = webNext(easy->id)) {
            std::vector<char> part(static_cast<std::size_t>(size));
            webTake(easy->id, part.data());
            refused = easy->write != nullptr && easy->write(part.data(), 1, part.size(), easy->target) != part.size();
            if (refused || !held(easy)) break;  // la réponse a pu faire fermer ce flux
        }
        if (!held(easy)) continue;
        if (refused) finish(easy, CURLE_WRITE_ERROR);
        else if (webDone(easy->id)) finish(easy, static_cast<CURLcode>(webError(easy->id)));
    }
    if (running != nullptr) *running = static_cast<int>(std::count_if(multi->handles.begin(), multi->handles.end(), [](const CURL* one) { return !one->done; }));
    return CURLM_OK;
}

CURLMsg* curl_multi_info_read(CURLM* multi, int* remaining) {
    if (multi->finished.empty()) return remaining != nullptr ? (*remaining = 0, nullptr) : nullptr;
    multi->last = multi->finished.front();
    multi->finished.erase(multi->finished.begin());
    if (remaining != nullptr) *remaining = static_cast<int>(multi->finished.size());
    return &multi->last;
}

curl_slist* curl_slist_append(curl_slist* list, const char* text) {
    auto* one = new curl_slist{strdup(text), nullptr};
    if (list == nullptr) return one;
    curl_slist* end = list;
    while (end->next != nullptr) end = end->next;
    end->next = one;
    return list;
}
void curl_slist_free_all(curl_slist* list) {
    while (list != nullptr) {
        curl_slist* next = list->next;
        std::free(list->data);
        delete list;
        list = next;
    }
}
