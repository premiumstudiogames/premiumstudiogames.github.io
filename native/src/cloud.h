#pragma once
// Premium Cloud: the only door from the engine to the outside (accounts, the store's data, files, live editing).
// Today it is Firebase (Auth, Firestore, Storage, Realtime Database) reached over HTTPS with the system's curl
// (Windows 10+, macOS and Linux all have it); later our own servers, and only this file changes.
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace pge::cloud {
using json = nlohmann::json;

struct Http { int status = 0; std::string body, err; bool ok() const { return status >= 200 && status < 300; } };
// one HTTPS request. body: sent as is (or uploadFile: a file sent as the body); downloadFile: the answer goes there
Http request(const std::string& method, const std::string& url, const std::vector<std::string>& headers = {}, const std::string& body = "",
             const std::string& uploadFile = "", const std::string& downloadFile = "", std::atomic<double>* progress = nullptr);
// a long answer read as it comes (Server-Sent Events from the Realtime Database); stop: set true to end it
bool stream(const std::string& url, const std::vector<std::string>& headers, const std::function<void(const std::string& line)>& onLine, std::atomic<bool>& stop);

std::string sha256File(const std::string& file);
std::string sha256(const std::string& data);
std::string urlEncode(const std::string& s);
// a player's message (Arabic) for an error from the service; unknown ones: "an unknown problem, try again"
std::string userError(const Http& h);

// ---- the account (Premium Games)
struct Session {
  std::string uid, email, username, idToken, refreshToken; double expires = 0;   // expires: seconds (time(nullptr))
  bool signedIn() const { return !uid.empty() && !refreshToken.empty(); }
};
bool signIn(const std::string& email, const std::string& password, Session& s, std::string* err);
bool refresh(Session& s, std::string* err);           // a fresh idToken (they last an hour)
bool fresh(Session& s, std::string* err);             // refresh if it ends in the next 5 minutes
std::string lookupUsername(Session& s);               // the account's name in the store (profiles/{uid}.username)
bool uidOfUsername(Session& s, const std::string& name, std::string& uid, std::string* err);

// ---- data (Firestore): plain JSON in and out (converted to / from Firestore's typed values here)
json toFs(const json& v);                             // {"a":1} -> {"mapValue":{"fields":{"a":{"integerValue":"1"}}}}
json fromFs(const json& v);
json docFields(const json& doc);                      // a Firestore document -> plain JSON of its fields
bool docGet(Session& s, const std::string& path, json& out, std::string* err, bool* missing = nullptr);
bool docSet(Session& s, const std::string& path, const json& fields, std::string* err, const std::vector<std::string>& mask = {}, bool mustNotExist = false);
bool docDelete(Session& s, const std::string& path, std::string* err);
bool query(Session& s, const std::string& parent, const json& structuredQuery, std::vector<std::pair<std::string, json>>& out, std::string* err);   // (id, fields)
// several writes at once (all or none): each {"set": path, "fields": {...}} or {"delete": path} (+ "mustNotExist": true)
bool commit(Session& s, const json& writes, std::string* err);

// ---- files (Storage)
bool upload(Session& s, const std::string& object, const std::string& file, const std::string& contentType, std::string* err, std::atomic<double>* progress = nullptr);
bool download(Session& s, const std::string& object, const std::string& file, std::string* err, std::atomic<double>* progress = nullptr);
bool exists(Session& s, const std::string& object);
std::string publicUrl(const std::string& object);     // for files that anyone may read (published builds and pictures)

// ---- live editing (Realtime Database)
bool rtPut(Session& s, const std::string& path, const json& v, std::string* err);     // set (null deletes)
bool rtPatch(Session& s, const std::string& path, const json& v, std::string* err);
bool rtGet(Session& s, const std::string& path, json& out, std::string* err);
// listen to a path: onEvent(event, path, data) for "put" / "patch"; runs until stop is set (call from a thread)
bool rtListen(Session& s, const std::string& path, const std::function<void(const std::string&, const std::string&, const json&)>& onEvent, std::atomic<bool>& stop);

// the project's ids
extern const char* API_KEY;
extern const char* PROJECT;
extern const char* BUCKET;
extern const char* RTDB;
}  // namespace pge::cloud
