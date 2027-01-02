// Okuma OSP. Linjene oversettes én for én til det motoren kjenner (Fanuc system A for dreiing, G90/G91 for fresing), så
// linjenumrene er de samme. Det som ikke er oversatt, tas bort med en advarsel, så banen aldri blir feil uten at det sies.
#pragma once
#include <string>
#include <vector>

namespace nc {

struct OspNote { int line; std::string msg; };
// turrets: to revolvere i samme program, der G13 og G14 velger revolver
std::vector<std::string> ospLines(const std::vector<std::string>& in, bool mill, bool turrets, std::vector<OspNote>& notes);
// 0: ikke Okuma, 1: dreiebenk, 2: fresemaskin. Ser etter det bare OSP har: CALL O, RTS, NLAP1, G15 H1, VC1=
int ospLooks(const std::vector<std::string>& lines);

}  // namespace nc
