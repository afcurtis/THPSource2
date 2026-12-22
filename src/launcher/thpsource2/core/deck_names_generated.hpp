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

// the pictures' files (without .bmp; the board in play is the same name with 'g' for its third letter)
inline constexpr std::array<std::array<const char*, 8>, 20> kDeckSetFiles = {{
    {"s2dbi01a", "s2dbi02a", "s2dbi03a", "s2dbi04a", "s2dbi05a", "s2dbi06a", "s2dbi07a", "s2dbi08a"},
    {"s2dfi01b", "s2dfi02b", "s2dfi03b", "s2dfi04b", "s2dfi05b", "s2dfi06b", "s2dfi07b", "s2dfi08b"},
    {"s2dpo01c", "s2dpo02c", "s2dpo03c", "s2dpo04c", "s2dpo05c", "s2dpo06c", "s2dpo07c", "s2dpo08c"},
    {"s2dci01d", "s2dci02d", "s2dci03d", "s2dci04d", "s2dci05d", "s2dci06d", "s2dci07d", "s2dci08d"},
    {"s2dfl01e", "s2dfl02e", "s2dfl03e", "s2dfl04e", "s2dfl07e", "s2dfl06e", "s2dfl05e", "s2dfl08e"},
    {"s2dgi01f", "s2dgi02f", "s2dgi03f", "s2dgi04f", "s2dgi05f", "s2dgi06f", "s2dgi07f", "s2dgi08f"},
    {"s2dbi01g", "s2dbi02g", "s2dbi03g", "s2dbi04g", "s2dbi05g", "s2dbi06g", "s2dbi07g", "s2dbi08g"},
    {"s2dat01h", "s2dat02h", "s2dat03h", "s2dat04h", "s2dat05h", "s2dat06h", "s2dat08h", "s2dat07h"},
    {"s2dsh01i", "s2dsh08i", "s2dsh06i", "s2dsh03i", "s2dsh05i", "s2dsh04i", "s2dsh07i", "s2dsh02i"},
    {"s2dbi01j", "s2dbi02j", "s2dbi03j", "s2dbi04j", "s2dbi05j", "s2dbi07j", "s2dbi08j", "s2dbi06j"},
    {"s2dfl01k", "s2dfl02k", "s2dfl08k", "s2dfl04k", "s2dfl05k", "s2dfl06k", "s2dfl07k", "s2dfl03k"},
    {"s2dto01l", "s2dto02l", "s2dto03l", "s2dto04l", "s2dto05l", "s2dto06l", "s2dto07l", "s2dto08l"},
    {"s2dze01m", "s2dze02m", "s2dze03m", "s2dze04m", "s2dze05m", "s2dze06m", "s2dze07m", "s2dze08m"},
    {"s2dcr01u", "s2dcr02u", "s2dcr03u", "s2dcr04u", "s2dcr05u", "s2dcr06u", "s2dcr07u", "s2dcr08u"},
    {"s2dcr01u", "s2dcr02u", "s2dcr03u", "s2dcr04u", "s2dcr05u", "s2dcr06u", "s2dcr07u", "s2dcr08u"},
    {"s2dcr01u", "s2dcr02u", "s2dcr03u", "s2dcr04u", "s2dcr05u", "s2dcr06u", "s2dcr07u", "s2dcr08u"},
    {"s2dcr01u", "s2dcr02u", "s2dcr03u", "s2dcr04u", "s2dcr05u", "s2dcr06u", "s2dcr07u", "s2dcr08u"},
    {"s2ddi01t", "s2ddi02t", "s2ddi03t", "s2ddi04t", "s2ddi05t", "s2ddi06t", "s2ddi07t", "s2ddi08t"},
    {"s2dpv01v", "s2dpv02v", "s2dpv03v", "s2dpv04v", "s2dpv05v", "s2dpv06v", "s2dpv07v", "s2dpv08v"},
    {"s2dsp01s", "s2dsp02s", "s2dsp03s", "s2dsp04s", "s2dsp05s", "s2dsp06s", "s2dsp07s", "s2dsp08s"},
}};

inline constexpr std::array<const char*, 12> kExtraDeckFiles = {
    "s2dcr09u", "s2dcr10u", "s2dcr11u", "s2dcr12u",
    "s2dcr13u", "s2dcr14u", "s2dcr15u", "s2dcr16u",
    "s2dcr17u", "s2dcr18u", "s2dcr19u", "s2dcr20u",
};

}  // namespace thpsource2
