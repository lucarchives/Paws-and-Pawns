// Un navigateur n'a pas libcurl : le peu que l'application en utilise passe ici par fetch(). Le code réseau reste le même
// que sur la console, et les en-têtes, le corps et les flux de Lichess aussi.
#pragma once

#include <cstddef>

struct CURL;
struct CURLM;
struct curl_slist {
    char* data;
    curl_slist* next;
};
enum CURLcode { CURLE_OK = 0, CURLE_FAILED_INIT = 2, CURLE_COULDNT_CONNECT = 7, CURLE_WRITE_ERROR = 23, CURLE_OPERATION_TIMEDOUT = 28 };
enum CURLMcode { CURLM_CALL_MULTI_PERFORM = -1, CURLM_OK = 0, CURLM_INTERNAL_ERROR = 4 };
enum CURLMSG { CURLMSG_NONE, CURLMSG_DONE };
struct CURLMsg {
    CURLMSG msg;
    CURL* easy_handle;
    union {
        void* whatever;
        CURLcode result;
    } data;
};
enum CURLINFO { CURLINFO_RESPONSE_CODE, CURLINFO_PRIVATE };
enum CURLoption {
    CURLOPT_ACCEPT_ENCODING, CURLOPT_CONNECTTIMEOUT_MS, CURLOPT_CUSTOMREQUEST, CURLOPT_FOLLOWLOCATION, CURLOPT_HTTPHEADER, CURLOPT_LOW_SPEED_LIMIT,
    CURLOPT_LOW_SPEED_TIME, CURLOPT_MAXREDIRS, CURLOPT_NOSIGNAL, CURLOPT_POST, CURLOPT_POSTFIELDS, CURLOPT_POSTFIELDSIZE, CURLOPT_PRIVATE,
    CURLOPT_REDIR_PROTOCOLS, CURLOPT_REDIR_PROTOCOLS_STR, CURLOPT_TCP_KEEPALIVE, CURLOPT_TIMEOUT_MS, CURLOPT_URL, CURLOPT_USERAGENT,
    CURLOPT_WRITEDATA, CURLOPT_WRITEFUNCTION
};
constexpr long CURL_GLOBAL_DEFAULT = 3, CURLPROTO_HTTPS = 2;
#define LIBCURL_VERSION_NUM 0x080000
using curl_write_callback = std::size_t (*)(char*, std::size_t, std::size_t, void*);

CURLcode curl_global_init(long flags);
void curl_global_cleanup();
CURL* curl_easy_init();
void curl_easy_cleanup(CURL* easy);
CURLcode curl_easy_setopt(CURL* easy, CURLoption option, long value);
CURLcode curl_easy_setopt(CURL* easy, CURLoption option, const char* value);
CURLcode curl_easy_setopt(CURL* easy, CURLoption option, void* value);
CURLcode curl_easy_setopt(CURL* easy, CURLoption option, curl_slist* value);
CURLcode curl_easy_setopt(CURL* easy, CURLoption option, curl_write_callback value);
CURLcode curl_easy_getinfo(CURL* easy, CURLINFO info, long* value);
CURLcode curl_easy_getinfo(CURL* easy, CURLINFO info, void* value);
const char* curl_easy_strerror(CURLcode code);
CURLM* curl_multi_init();
CURLMcode curl_multi_add_handle(CURLM* multi, CURL* easy);
CURLMcode curl_multi_remove_handle(CURLM* multi, CURL* easy);
CURLMcode curl_multi_perform(CURLM* multi, int* running);
CURLMsg* curl_multi_info_read(CURLM* multi, int* remaining);
CURLMcode curl_multi_cleanup(CURLM* multi);
curl_slist* curl_slist_append(curl_slist* list, const char* text);
void curl_slist_free_all(curl_slist* list);
