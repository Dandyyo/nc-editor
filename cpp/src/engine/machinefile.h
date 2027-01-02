// Filformatet for maskiner: JSON, der // og /* */ er kommentarer. Ukjente felt og verdier er feil, med forslag til det riktige navnet.
#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "machines.h"

namespace nc {

struct MachineFile {
  std::string file, id, based;
  std::shared_ptr<void> json;  // det som er lest (nlohmann::json), så overskriften slipper å ta med biblioteket
};
bool readMachineFile(const std::string& file, const std::string& text, MachineFile& out, std::string& err);
// Legger feltene i filen over d. words får (norsk, engelsk) for tekster som er gitt på begge språk
bool applyMachineFile(const MachineFile& f, MachineDef& d, std::string& err, std::vector<std::pair<std::string, std::string>>* words = nullptr);
// Skriver maskinen som en fil. Med base skrives bare det som er ulikt den, og «based_on» settes til base->id
std::string writeMachineFile(const MachineDef& d, const MachineDef* base = nullptr);
bool validMachineId(const std::string& id);          // a–z, 0–9, - og _
std::string machineIdFrom(const std::string& name);  // «Haas ST-20Y» gir haas-st-20y

}  // namespace nc
