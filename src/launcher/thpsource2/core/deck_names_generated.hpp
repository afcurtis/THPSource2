// Written by scripts/play/qs/deck_names.py from the Value exe's deck records: each character's eight decks (0x0053a3fc), then the twelve more a created
// skater's set offers (0x0053c078). Regenerate rather than edit by hand.
#pragma once

#include <array>

namespace thpsource2 {

inline constexpr std::array<std::array<const char*, 8>, 20> kDeckSetNames = {{
    {"Full Skull 99", "Falcon3", "Falcon 2", "Pterodactyl", "Birdman Head", "Falcon", "Hawk", "Birdman"},
    {"Stamp", "Stencil Enforcer", "Shadow", "Cigar", "Can't Stop", "Maestro", "Can't Stop Bob", "Football"},
    {"Original Dragon '80", "Chinese '86", "Bats '87", "Animal Chin '88", "Mask '89", "Guitar '90", "Gundam '95", "Brigade '00"},
    {"CityStars.com", "Dwella", "Splash", "Silhoette", "Needle to the Record", "Rapper", "Performance", "Biker"},
    {"New Wave", "Smiley Face", "Multi", "Mother Earth", "Euro-Flair", "King of Copenhagen", "Dragon", "Red Elephant"},
    {"Old Man", "Flag Series", "Dog", "Baseball", "Luche Libre", "Basketball", "Boombox", "OG 2000"},
    {"Flame Bird", "Giant B", "Eatin' Bird", "The End", "Bird", "Bucky and the Bird", "Cat Killer", "Bucky 1"},
    {"Scope", "3D Bunny", "Bunny Crest", "3D Bar Logo", "I.D. Series", "Stealth", "Bar Logo", "Hunny Bunny"},
    {"Kamakazi Large", "Team XXL", "Team Large", "Kamakazi XL", "Large Red", "Team Small", "Team XL", "Kamakazi Medium"},
    {"Executioner", "Kosickutioner", "Monkey", "Razor", "Reaper", "Mummy", "Toy Logo", "Reaper 3"},
    {"Pop Cat", "Smiley Face", "Direction", "Death Metal", "Modern", "Guilty As Charged", "New Wave", "Red Death"},
    {"Mon-Star", "Blood Stains", "Cry Wolf", "Poo Poo Head", "Pushing Up", "Tenth Try", "Dead Monster", "Skull"},
    {"Power", "Wolves", "Overspray", "Red Bold", "Eagle", "Smith Grind", "American Zero", "American Punk"},
    {"A-Team A5", "B Logo", "Degrees", "Stencil Logo", "Multi-Start", "Jumbo Girl Logo", "Powell Logo", "Team Medium"},
    {"A-Team A5", "B Logo", "Degrees", "Stencil Logo", "Multi-Start", "Jumbo Girl Logo", "Powell Logo", "Large Red"},
    {"A-Team A5", "B Logo", "Degrees", "Stencil Logo", "Multi-Start", "Jumbo Girl Logo", "Powell Logo", "Large Red"},
    {"A-Team A5", "B Logo", "Degrees", "Stencil Logo", "Multi-Start", "Jumbo Girl Logo", "Powell Logo", "Large Red"},
    {"Breakfast of Champions", "Sweetheart", "The Other Night Stick", "Dick's Wieners", "Search Warrant", "D.O.A.", "Code Red", "Chester"},
    {"Stiff Competition", "JoyStick", "I Balled", "Hard At Work", "On top of it", "Brass", "Slippery when Wet", "2 on 1"},
    {"38 Years of Spidey", "Black Cat", "Rhino's Rampage", "Web Head", "Symbiotes", "Mary Jane", "Enter Venom", "Spidey Sense Tingling"},
}};

inline constexpr std::array<const char*, 12> kExtraDeckNames = {
    "Transmissionator 2000", "Zero Team", "A-Team Team Deck", "Birdhouse Team Seal",
    "Team Silhouette", "17th/21st Lancers", "Flip New Wave", "Race",
    "Powell Logo 2", "Medium Shortys", "Monster", "Bloody Nose",
};

}  // namespace thpsource2
