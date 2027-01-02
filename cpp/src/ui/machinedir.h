// Mappen med maskinfiler: «maskiner» ved siden av innstillingene. Alle .json-filer der er brukerens egne maskiner.
// Undermappen «standard» er en kopi av maskinene som følger med, til å lese og kopiere fra. Den holdes lik programmet.
#pragma once
#include <string>
#include <vector>

#include "../engine/machines.h"

namespace machinedir {
// Skriver standardmaskinene til undermappen. Har noen endret en fil der, flyttes den opp som egen maskin, så endringen gjelder
// og ikke går tapt. Gir navnene på filene som ble flyttet
std::vector<std::string> sync(const std::string& dir);
std::vector<nc::MachineText> read(const std::string& dir);          // brukerens egne
std::vector<nc::MachineError> load(const std::string& dir);         // leser og tar dem i bruk
bool save(const std::string& dir, const std::string& file, const std::string& text, std::string& err);
bool remove(const std::string& dir, const std::string& file, std::string& err);  // legges i undermappen «slettet»
}  // namespace machinedir
