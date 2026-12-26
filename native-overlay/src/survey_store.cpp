#include "survey_store.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <unordered_map>
#include <utility>
#include "json_mini.h"
#include "update_check.h"

namespace lmap {
namespace {
constexpr const char* kLinks[] = {"aucun", "proche", "appris", "exact"};

std::string hex(uint32_t v) {
    char buf[12];
    std::snprintf(buf, sizeof(buf), "%08X", v);
    return buf;
}
uint32_t fromHex(const std::string& s) { return static_cast<uint32_t>(std::strtoul(s.c_str(), nullptr, 16)); }
}  // namespace

SurveyStore::SurveyStore(std::filesystem::path folder, uint64_t maxPhotoBytes)
    : m_folder(std::move(folder)), m_max(maxPhotoBytes) {}

std::string SurveyStore::toJson(const SurveyRecord& r) {
    char numbers[200];
    std::snprintf(numbers, sizeof(numbers), "\"x\":%.2f,\"y\":%.2f,\"z\":%.2f,\"cap\":%.3f,\"vitesse\":%.2f,\"a_pied\":%s,\"jeu\":%u",
                  r.x, r.y, r.z, r.headingRad, r.speedMs, r.onFoot ? "true" : "false", r.gameBuild);
    std::string out = "{\"id\":" + Json::escape(r.id) + ",\"origine\":\"" + (r.byKey ? "touche" : "auto") + "\",\"objet\":\"" + hex(r.hash) +
                      "\",\"categorie\":\"" + hex(r.category) + "\",\"marqueur\":" + Json::escape(r.marker) + ",\"lien\":\"" +
                      kLinks[static_cast<int>(r.link)] + "\"," + numbers + ",\"mod\":" + Json::escape(kVersion) + ",\"photos\":[";
    for (size_t i = 0; i < r.photos.size(); ++i) {
        if (i) out += ',';
        out += Json::escape(r.photos[i]);
    }
    return out + (r.cancelled ? "],\"annule\":true}" : "]}");
}

bool SurveyStore::parse(const std::string& line, SurveyRecord& out) {
    Json j;
    if (!Json::parse(line, j) || j.type != Json::Type::Object || j.getString("id").empty()) return false;
    out = SurveyRecord{};
    out.id = j.getString("id");
    out.byKey = j.getString("origine") == "touche";
    out.hash = fromHex(j.getString("objet"));
    out.category = fromHex(j.getString("categorie"));
    out.marker = j.getString("marqueur");
    const std::string link = j.getString("lien");
    for (int i = 0; i < 4; ++i) {
        if (link == kLinks[i]) out.link = static_cast<MarkerLink>(i);
    }
    out.x = j.getNumber("x");
    out.y = j.getNumber("y");
    out.z = j.getNumber("z");
    out.headingRad = static_cast<float>(j.getNumber("cap"));
    out.speedMs = static_cast<float>(j.getNumber("vitesse"));
    if (const Json* foot = j.get("a_pied")) out.onFoot = foot->type == Json::Type::Bool && foot->b;
    out.gameBuild = static_cast<uint32_t>(j.getInt("jeu"));
    if (const Json* photos = j.get("photos"); photos && photos->type == Json::Type::Array) {
        for (const auto& p : photos->arr) {
            if (p.isString()) out.photos.push_back(p.str);
        }
    }
    if (const Json* gone = j.get("annule")) out.cancelled = gone->type == Json::Type::Bool && gone->b;
    return true;
}

bool SurveyStore::append(const SurveyRecord& r) {
    std::error_code ec;
    std::filesystem::create_directories(m_folder, ec);
    const auto path = m_folder / "releves.jsonl";
    std::string text = toJson(r) + "\n";
    {   // The last line cut short (power cut): a line of its own all the same
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (in && in.tellg() > 0) {
            in.seekg(-1, std::ios::end);
            char last = '\n';
            in.get(last);
            if (last != '\n') text.insert(text.begin(), '\n');
        }
    }
    std::ofstream f(path, std::ios::binary | std::ios::app);
    if (!f) return false;
    f.write(text.data(), static_cast<std::streamsize>(text.size()));
    f.flush();
    return f.good();
}

std::vector<SurveyRecord> SurveyStore::readAll() const {
    std::vector<SurveyRecord> out;
    std::unordered_map<std::string, size_t> places;
    std::ifstream f(m_folder / "releves.jsonl", std::ios::binary);
    for (std::string line; std::getline(f, line);) {
        SurveyRecord r;
        if (!parse(line, r)) continue;
        const auto [it, isNew] = places.try_emplace(r.id, out.size());
        if (isNew) out.push_back(std::move(r));
        else out[it->second] = std::move(r);
    }
    std::erase_if(out, [](const SurveyRecord& r) { return r.cancelled; });
    return out;
}

bool SurveyStore::photoRoom(uint64_t bytes) {
    if (!m_counted) {
        m_counted = true;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(m_folder / "photos", ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code sizeError;
            const auto size = it->file_size(sizeError);
            if (!sizeError) m_photoBytes += size;
        }
    }
    return m_photoBytes + bytes <= m_max;
}

bool SurveyStore::removePhoto(const std::string& name) {
    if (name.empty() || std::filesystem::path(name).filename() != std::filesystem::path(name) || name.find("..") != std::string::npos) return false;
    photoRoom(0);  // counted before
    std::error_code ec;
    const auto path = m_folder / "photos" / name;
    const auto size = std::filesystem::file_size(path, ec);
    const bool known = !ec;
    if (!std::filesystem::remove(path, ec)) return false;
    if (known) m_photoBytes -= std::min<uint64_t>(m_photoBytes, size);
    return true;
}

std::string SurveyStore::writePhoto(const std::string& id, int n, const std::vector<uint8_t>& jpeg) {
    if (jpeg.empty() || !photoRoom(jpeg.size())) return {};
    std::error_code ec;
    std::filesystem::create_directories(m_folder / "photos", ec);
    const std::string name = id + "-" + std::to_string(n) + ".jpg";
    const auto path = m_folder / "photos" / name;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(jpeg.data()), static_cast<std::streamsize>(jpeg.size()));
    f.close();
    if (!f) {
        std::filesystem::remove(path, ec);
        return {};
    }
    m_photoBytes += jpeg.size();
    return name;
}

}  // namespace lmap
