// supernova_web.cpp - see supernova_web.h.
#include "supernova_web.h"

#include <string.h>

#include <algorithm>
#include <memory>
#include <string>

#include "esp_timer.h"
#include "my_web.h"
#include "supernova_library.h"
#include "supernova_live.h"
#include "supernova_stream.h"
#include "web_util.h"

namespace SupernovaWeb {

namespace {

constexpr long DEF_LIMIT = 100, MAX_LIMIT = 200;
constexpr size_t MAX_VALUE = 280;   // Filter value; folder names (Parent>Child) can be long
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
using SupernovaPlaylists::Err;

const char *stringField(const cJSON *j, const char *name)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(j, name);
    return cJSON_IsString(value) && value->valuestring ? value->valuestring : "";
}

const char *errText(Err e)
{
    switch (e) {
    case Err::BAD_NAME: return "bad name (1-48 characters)";
    case Err::BAD_FOLDER: return "bad song";
    case Err::NO_LIST: return "playlist missing";
    case Err::NO_SONG: return "song not in playlist";
    case Err::FULL: return "playlist limit reached";
    case Err::DUPLICATE_NAME: return "name already used";
    default: return "error";
    }
}

// The cache is loaded on first use; the page may be opened before the device menu.
void ensureLibrary()
{
    if (SupernovaLibrary::generation() == 0 && !SupernovaLibrary::scanning()) SupernovaLibrary::start(false);
}

esp_err_t songsGet(httpd_req_t *r)
{
    MyWeb::Req q(r);
    char qBuf[96] = "", sortBuf[12] = "";
    q.get("q", qBuf, sizeof(qBuf));
    q.get("sort", sortBuf, sizeof(sortBuf));
    long offset = 0, limit = DEF_LIMIT;
    bool bad = false;
    q.getInt("offset", 0, (long)SupernovaIndex::MAX_SONGS, offset, bad);
    q.getInt("limit", 1, MAX_LIMIT, limit, bad);
    if (bad) return MyWeb::sendError(r, 400, "bad offset/limit");
    SupernovaIndex::Query query;
    query.text = qBuf;
    query.sort = !strcmp(sortBuf, "title") ? SupernovaIndex::Sort::TITLE :
                 !strcmp(sortBuf, "year") ? SupernovaIndex::Sort::YEAR : SupernovaIndex::Sort::ARTIST;
    char kindBuf[12] = "", valBuf[MAX_VALUE] = "", facets[4] = "";
    q.get("kind", kindBuf, sizeof(kindBuf));
    q.get("value", valBuf, sizeof(valBuf));
    q.get("facets", facets, sizeof(facets));
    using FK = SupernovaIndex::FilterKind;
    query.kind = !strcmp(kindBuf, "genre") ? FK::GENRE : !strcmp(kindBuf, "language") ? FK::LANGUAGE :
                 !strcmp(kindBuf, "decade") ? FK::DECADE : !strcmp(kindBuf, "folder") ? FK::COLLECTION : FK::NONE;
    query.value = valBuf;
    ensureLibrary();

    std::string o;
    o.reserve(8192);
    if (facets[0]) {
        // Filter choices for the "Sing in the browser" dropdown: kind -> [{name,key,count}]
        o += "{\"ok\":true,\"facets\":{";
        const struct { const char *name; FK kind; } kinds[] = {{"folder", FK::COLLECTION}, {"genre", FK::GENRE},
                                                              {"language", FK::LANGUAGE}, {"decade", FK::DECADE}};
        SupernovaLibrary::withLibrary([&](const SupernovaIndex::Library &lib) {
            bool firstKind = true;
            for (const auto &k : kinds) {
                if (!firstKind) o += ',';
                firstKind = false;
                o += '"';
                o += k.name;
                o += "\":[";
                bool first = true;
                for (const SupernovaIndex::Value &v : lib.values(k.kind)) {
                    if (!first) o += ',';
                    first = false;
                    o += "{\"name\":";
                    WebUtil::appendStr(o, v.name.c_str());
                    o += ",\"key\":";
                    WebUtil::appendStr(o, v.key.c_str());
                    o += ",\"count\":";
                    WebUtil::appendNum(o, v.count);
                    o += '}';
                }
                o += ']';
            }
        });
        o += "}}";
        return WebUtil::sendJsonText(r, o);
    }
    o += "{\"ok\":true,\"scanning\":";
    o += SupernovaLibrary::scanning() ? "true" : "false";
    SupernovaLibrary::withLibrary([&](const SupernovaIndex::Library &lib) {
        const std::vector<uint16_t> view = lib.view(query);
        o += ",\"total\":";
        WebUtil::appendNum(o, lib.size());
        o += ",\"count\":";
        WebUtil::appendNum(o, view.size());
        o += ",\"offset\":";
        WebUtil::appendNum(o, (unsigned long long)offset);
        o += ",\"songs\":[";
        const size_t to = std::min(view.size(), (size_t)(offset + limit));
        for (size_t k = (size_t)offset; k < to; k++) {
            const uint16_t i = view[k];
            if (k != (size_t)offset) o += ',';
            o += "{\"folder\":";
            WebUtil::appendStr(o, lib.folder(i));
            o += ",\"artist\":";
            WebUtil::appendStr(o, lib.artist(i));
            o += ",\"title\":";
            WebUtil::appendStr(o, lib.title(i));
            o += ",\"year\":";
            WebUtil::appendNum(o, lib.year(i));
            o += ",\"genre\":";
            WebUtil::appendStr(o, lib.genre(i));
            o += '}';
        }
        o += ']';
    });
    o += '}';
    return WebUtil::sendJsonText(r, o);
}

esp_err_t playlistsGet(httpd_req_t *r)
{
    MyWeb::Req q(r);
    long id = 0, offset = 0, limit = DEF_LIMIT;
    bool bad = false;
    q.getInt("id", 1, UINT16_MAX, id, bad);
    q.getInt("offset", 0, (long)SupernovaPlaylists::MAX_SONGS, offset, bad);
    q.getInt("limit", 1, MAX_LIMIT, limit, bad);
    if (bad) return MyWeb::sendError(r, 400, "bad id/offset");
    ensureLibrary();

    std::string o = "{\"ok\":true,\"playlists\":[";
    bool found = id == 0;
    SupernovaLibrary::readPlaylists([&](const SupernovaPlaylists::Store &store) {
        bool first = true;
        for (const SupernovaPlaylists::Playlist &p : store.lists()) {
            if (id && p.id != id) continue;
            found = true;
            if (!first) o += ',';
            first = false;
            o += "{\"id\":";
            WebUtil::appendNum(o, p.id);
            o += ",\"name\":";
            WebUtil::appendStr(o, p.name.c_str());
            o += ",\"count\":";
            WebUtil::appendNum(o, p.folders.size());
            if (id) {
                o += ",\"songs\":[";
                const size_t to = std::min(p.folders.size(), (size_t)(offset + limit));
                SupernovaLibrary::withLibrary([&](const SupernovaIndex::Library &lib) {
                    for (size_t k = (size_t)offset; k < to; k++) {
                        const int i = lib.find(p.folders[k].c_str());
                        if (k != (size_t)offset) o += ',';
                        o += "{\"folder\":";
                        WebUtil::appendStr(o, p.folders[k].c_str());
                        o += ",\"artist\":";
                        WebUtil::appendStr(o, i >= 0 ? lib.artist((size_t)i) : "");
                        o += ",\"title\":";
                        WebUtil::appendStr(o, i >= 0 ? lib.title((size_t)i) : p.folders[k].c_str());
                        o += ",\"missing\":";
                        o += i >= 0 ? "false" : "true";
                        o += '}';
                    }
                });
                o += ']';
            }
            o += '}';
        }
    });
    o += "]}";
    if (!found) return MyWeb::sendError(r, 404, "playlist missing");
    return WebUtil::sendJsonText(r, o);
}

esp_err_t playlistsPost(httpd_req_t *r)
{
    Json j(WebUtil::readJson(r, 2048), cJSON_Delete);
    if (!j || !cJSON_IsObject(j.get())) return MyWeb::sendError(r, 400, "bad JSON");
    const std::string action = stringField(j.get(), "action");
    const cJSON *idItem = cJSON_GetObjectItemCaseSensitive(j.get(), "id");
    const double idValue = cJSON_IsNumber(idItem) ? idItem->valuedouble : 0;
    const uint16_t listId = idValue >= 1 && idValue <= UINT16_MAX ? (uint16_t)idValue : 0;
    const std::string name = stringField(j.get(), "name"), folder = stringField(j.get(), "folder");
    static const char *const ACTIONS[] = {"create", "rename", "delete", "add", "remove", "up", "down"};
    if (std::none_of(std::begin(ACTIONS), std::end(ACTIONS), [&](const char *a) { return action == a; }))
        return MyWeb::sendError(r, 400, "bad action");
    if (action != "create" && !listId) return MyWeb::sendError(r, 400, "bad id");

    Err err = Err::OK;
    uint16_t resultId = listId;
    bool saved = true;
    SupernovaLibrary::editPlaylists([&](SupernovaPlaylists::Store &s) {
        if (action == "create") err = s.create(name, resultId);
        else if (action == "rename") err = s.rename(listId, name);
        else if (action == "delete") err = s.remove(listId);
        else if (action == "add") err = s.add(listId, folder);
        else if (action == "remove") err = s.removeSong(listId, folder);
        else err = s.move(listId, folder, action == "up" ? -1 : 1);
        return err == Err::OK;
    }, saved);
    if (err != Err::OK) return MyWeb::sendError(r, err == Err::NO_LIST ? 404 : 400, errText(err));
    if (!saved) return MyWeb::sendError(r, 503, "could not save to the SD card");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    cJSON_AddNumberToObject(o, "id", resultId);
    return MyWeb::sendJson(r, 200, o);
}

const char *stateName(SupernovaLive::State s)
{
    switch (s) {
    case SupernovaLive::State::BROWSE: return "browse";
    case SupernovaLive::State::PLAYING: return "playing";
    case SupernovaLive::State::PAUSED: return "paused";
    default: return "off";
    }
}

esp_err_t nowGet(httpd_req_t *r)
{
    const SupernovaLive::Status s = SupernovaLive::get();
    std::string o = "{\"ok\":true,\"version\":";
    WebUtil::appendNum(o, s.version);
    o += ",\"state\":\"";
    o += stateName(s.state);
    o += "\",\"folder\":";
    WebUtil::appendStr(o, s.folder.c_str());
    o += ",\"artist\":";
    WebUtil::appendStr(o, s.artist.c_str());
    o += ",\"title\":";
    WebUtil::appendStr(o, s.title.c_str());
    o += ",\"line\":";
    WebUtil::appendStr(o, s.line.c_str());
    o += ",\"next\":";
    WebUtil::appendStr(o, s.next.c_str());
    o += ",\"pos\":";
    WebUtil::appendNum(o, s.posMs);
    o += ",\"dur\":";
    WebUtil::appendNum(o, s.durMs);
    o += ",\"volume\":";
    WebUtil::appendNum(o, s.volume);
    o += ",\"instrumental\":";
    o += s.instrumental ? "true" : "false";
    o += '}';
    return WebUtil::sendJsonText(r, o);
}

esp_err_t controlPost(httpd_req_t *r)
{
    Json j(WebUtil::readJson(r, 512), cJSON_Delete);
    if (!j || !cJSON_IsObject(j.get())) return MyWeb::sendError(r, 400, "bad JSON");
    const std::string action = stringField(j.get(), "action");
    const cJSON *argItem = cJSON_GetObjectItemCaseSensitive(j.get(), "value");
    const double argValue = cJSON_IsNumber(argItem) ? argItem->valuedouble : 0;
    SupernovaLive::Cmd c;
    using T = SupernovaLive::CmdType;
    if (action == "play") {
        c.type = T::PLAY;
        c.folder = stringField(j.get(), "folder");
        c.arg = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j.get(), "instrumental")) ? 1 : 0;
        if (c.folder.empty() || c.folder.size() > 200 || c.folder.find_first_of("/\\") != std::string::npos ||
            c.folder == "." || c.folder == "..")
            return MyWeb::sendError(r, 400, "bad song");
        if (SupernovaLive::get().state != SupernovaLive::State::BROWSE)
            return MyWeb::sendError(r, 409, "open the song list on the device first");
    } else if (action == "pause") {
        c.type = T::PAUSE;
    } else if (action == "resume") {
        c.type = T::RESUME;
    } else if (action == "stop") {
        c.type = T::STOP;
    } else if (action == "seek") {
        c.type = T::SEEK;
        c.arg = (int32_t)std::max(-60000.0, std::min(60000.0, argValue));
    } else if (action == "volume") {
        c.type = T::VOLUME;
        c.arg = (int32_t)std::max(0.0, std::min(100.0, argValue));
    } else {
        return MyWeb::sendError(r, 400, "bad action");
    }
    if (!SupernovaLive::push(c)) return MyWeb::sendError(r, 503, "busy");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    return MyWeb::sendJson(r, 200, o);
}

// Browser player heartbeat: stores its state and returns the commands queued by the device UI.
esp_err_t webStatePost(httpd_req_t *r)
{
    Json j(WebUtil::readJson(r, 1024), cJSON_Delete);
    if (!j || !cJSON_IsObject(j.get())) return MyWeb::sendError(r, 400, "bad JSON");
    auto num = [&](const char *k) {
        const cJSON *i = cJSON_GetObjectItemCaseSensitive(j.get(), k);
        return cJSON_IsNumber(i) && i->valuedouble > 0 ? (uint32_t)std::min(i->valuedouble, 4e9) : 0u;
    };
    const std::string state = stringField(j.get(), "state");
    SupernovaLive::WebStatus s;
    s.state = state == "playing" ? SupernovaLive::State::PLAYING :
              state == "paused" ? SupernovaLive::State::PAUSED : SupernovaLive::State::BROWSE;
    s.folder = stringField(j.get(), "folder");
    s.title = stringField(j.get(), "title");
    s.artist = stringField(j.get(), "artist");
    s.posMs = num("pos");
    s.durMs = num("dur");
    SupernovaLive::webReport(s, (uint32_t)(esp_timer_get_time() / 1000));

    std::string o = "{\"ok\":true,\"cmds\":[";
    SupernovaLive::WebCmd c;
    bool first = true;
    static const char *const NAMES[] = {"play", "random", "list", "pause", "resume", "stop", "next"};
    while (SupernovaLive::webPop(c)) {
        if (!first) o += ',';
        first = false;
        o += "{\"type\":\"";
        o += NAMES[(int)c.type];
        o += "\",\"folder\":";
        WebUtil::appendStr(o, c.folder.c_str());
        o += ",\"list\":";
        WebUtil::appendNum(o, c.list);
        o += ",\"shuffle\":";
        o += c.shuffle ? "true" : "false";
        o += '}';
    }
    o += "]}";
    return WebUtil::sendJsonText(r, o);
}

}  // namespace

bool registerRoutes()
{
    bool ok = MyWeb::on("/api/supernova/songs", HTTP_GET, songsGet);
    ok &= MyWeb::on("/api/supernova/web/state", HTTP_POST, webStatePost);
    ok &= MyWeb::on("/api/supernova/now", HTTP_GET, nowGet);
    ok &= MyWeb::on("/api/supernova/control", HTTP_POST, controlPost);
    ok &= SupernovaStream::registerRoutes();
    ok &= MyWeb::on("/api/supernova/playlists", HTTP_GET, playlistsGet);
    ok &= MyWeb::on("/api/supernova/playlists", HTTP_POST, playlistsPost);
    return ok;
}

}  // namespace SupernovaWeb
