// Oppslagsverk: G/M-koder, adresser og sykluser fra data.json
#pragma once
#include <optional>
#include <string>
#include "../../third_party/json/json.hpp"
namespace lang {
void init(const nlohmann::json& data);
void english(const char* text);  // leser data/en.json. Kalles én gang
bool fits(const std::string& title, const std::string& ctl);
std::optional<nlohmann::json> code(const std::string& c, const std::string& ctl);  // [kode, tittel, forklaring, innsetting]
std::optional<nlohmann::json> ownCodes(const std::string& ctl);  // gruppen fra «codes» i maskinfilen, i samme form som i data.json
std::string adr(char L);
}
